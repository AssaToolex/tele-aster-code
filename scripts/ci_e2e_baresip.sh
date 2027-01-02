#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euxo pipefail

# Minimal E2E: baresip calls Asterisk/ASRTiny, mock webhook receives recognized text.
# Expected env: TINYASR_ASR_PATH, TINYASR_VAD_PATH, ASR_MODULE_SO

mkdir -p /work/dist/e2e || true
collect_artifacts() {
  cp /tmp/test16.wav /work/dist/e2e/test16.wav 2>/dev/null || true
  cp /tmp/test8k.wav /work/dist/e2e/test8k.wav 2>/dev/null || true
  cp /tmp/webhooks.jsonl /work/dist/e2e/webhooks.jsonl 2>/dev/null || true
  cp /tmp/mock.log /work/dist/e2e/mock.log 2>/dev/null || true
  cp /tmp/asterisk.log /work/dist/e2e/asterisk.log 2>/dev/null || true
}
trap collect_artifacts EXIT

ASR_MODULE_SO="${ASR_MODULE_SO:-/work/dist/app_asr_tiny.so}"
MOCK_PORT="${MOCK_PORT:-8089}"
WEBHOOK_OUT="${WEBHOOK_OUT:-/tmp/webhooks.jsonl}"

apt-get update
apt-get install -y --no-install-recommends \
  asterisk baresip ffmpeg espeak-ng python3 ca-certificates curl

# mock webhook
python3 /work/scripts/ci_mock_webhook.py "$WEBHOOK_OUT" "$MOCK_PORT" >/tmp/mock.log 2>&1 &
MOCK_PID=$!

# asterisk config
cat >/etc/asterisk/pjsip.conf <<'CONF'
[transport-udp]
type=transport
protocol=udp
bind=127.0.0.1:5060

[1001]
type=endpoint
context=from-internal
disallow=all
allow=ulaw,alaw
auth=1001
aors=1001
direct_media=no
dtmf_mode=rfc4733

[1001]
type=auth
auth_type=userpass
username=1001
password=1001

[1001]
type=aor
max_contacts=5
CONF

cat >/etc/asterisk/extensions.conf <<'DIAL'
[from-internal]
exten => 7499,1,NoOp(ASR E2E)
 same => n,Answer()
 same => n,Set(WH_URL=http://127.0.0.1:8089/webhook?text=${URLENCODE(${ASR_TEXT})}&turn=${ASR_TURN})
 same => n,ASRTiny(30,0,${WH_URL},)
 same => n,NoOp(TEXT=${ASR_TEXT})
 same => n,NoOp(ALL=${ASR_TEXT_ALL})
 same => n,Hangup()
DIAL

cat >/etc/asterisk/modules.conf <<'MOD'
[modules]
autoload=yes
noload => chan_sip.so
MOD

# install module
MODDIR=$(dpkg -L asterisk-modules 2>/dev/null | sed -n "s#/app_dial.so##p" | head -n1 || true)
if [ -z "$MODDIR" ]; then MODDIR=$(find /usr/lib -type d -path "*/asterisk/modules" 2>/dev/null | head -n1 || true); fi
MODDIR="${MODDIR:-/usr/lib/asterisk/modules}"
cp "$ASR_MODULE_SO" "$MODDIR/app_asr_tiny.so"

# start asterisk
(asterisk -rx "core stop now" || true) >/dev/null 2>&1 || true
asterisk -U root -G root
for i in $(seq 1 30); do asterisk -rx "core show version" >/dev/null 2>&1 && break; sleep 1; done
asterisk -rx "core show version"
asterisk -rx "module load app_asr_tiny"
asterisk -rx "module show like asrtiny" | tee /tmp/module-load.txt
grep -q app_asr_tiny /tmp/module-load.txt

# generate test speech audio
mkdir -p /tmp/bs /work/dist/e2e
espeak-ng -ven-us+m3 -s150 "hello hello this is a test call" -w /tmp/test16.wav
ffmpeg -y -i /tmp/test16.wav -ac 1 -ar 8000 -c:a pcm_s16le /tmp/test8k.wav
cp /tmp/test16.wav /work/dist/e2e/test16.wav || true
cp /tmp/test8k.wav /work/dist/e2e/test8k.wav || true
printf '%s
' "hello hello this is a test call" > /work/dist/e2e/expected_text.txt

# baresip config
cat >/tmp/bs/accounts <<'ACC'
<sip:1001@127.0.0.1>;auth_pass=1001;transport=udp;answermode=auto
ACC
cat >/tmp/bs/config <<'CFG'
module_path             /usr/lib/baresip/modules
module                  stdio.so
module                  g711.so
module                  auconv.so
module                  auresamp.so
module                  aufile.so
module                  portaudio.so
module                  auloop.so
module                  nullaudio.so
audio_player            aufile,/tmp/test8k.wav
audio_source            aufile,/tmp/test8k.wav
audio_alert             aufile,/tmp/test8k.wav
CFG

# place call (best effort flags; baresip versions differ)
# send DTMF '*' after dialing to exercise ASRTiny star-interrupt path (best effort)
timeout 60 baresip -f /tmp/bs -e "d7499@127.0.0.1" -e "/ausrc aufile,/tmp/test8k.wav" -e "/sndcode *" || true

sleep 5
curl -s http://127.0.0.1:${MOCK_PORT}/ >/dev/null || true

echo "== webhook payloads =="
cat "$WEBHOOK_OUT" || true
cp "$WEBHOOK_OUT" /work/dist/e2e/webhooks.jsonl || true
cp /tmp/mock.log /work/dist/e2e/mock.log || true
asterisk -rx "pjsip show endpoints" > /work/dist/e2e/pjsip-endpoints.txt || true
asterisk -rx "module show like asrtiny" > /work/dist/e2e/module.txt || true

python3 - <<'PY'
import json, sys, pathlib
p = sys.argv[1]
rows = []
try:
    for line in open(p, encoding='utf-8'):
        line=line.strip()
        if line:
            rows.append(json.loads(line))
except FileNotFoundError:
    rows = []
print('webhook_count=', len(rows))
texts=[]
for r in rows:
    body=r.get('body','')
    try:
        obj=json.loads(body)
    except Exception:
        continue
    if 'text' in obj and 'turn' in obj:
        texts.append(obj.get('text',''))
        print('sample=', obj)
pathlib.Path('/work/dist/e2e/recognized_texts.json').write_text(json.dumps(texts, ensure_ascii=False, indent=2), encoding='utf-8')
pathlib.Path('/work/dist/e2e/recognized_text.txt').write_text("\n".join(texts), encoding='utf-8')
if not rows:
    raise SystemExit('no webhook received')
if not texts:
    raise SystemExit('webhook payload missing expected fields')
PY "$WEBHOOK_OUT"

kill $MOCK_PID || true
asterisk -rx "core stop now" || true

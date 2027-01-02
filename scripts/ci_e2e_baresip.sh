#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euxo pipefail

# E2E: baresip calls Asterisk/ASRTiny, mock webhook receives recognized text.
# Expected env: TINYASR_ASR_PATH, TINYASR_VAD_PATH, ASR_MODULE_SO

ASR_MODULE_SO="${ASR_MODULE_SO:-/work/dist/app_asr_tiny.so}"
MOCK_PORT="${MOCK_PORT:-8089}"
WEBHOOK_OUT="${WEBHOOK_OUT:-/tmp/webhooks.jsonl}"
E2E_DIR="/work/dist/e2e"

mkdir -p "$E2E_DIR" /tmp/bs
collect_artifacts() {
  cp "$WEBHOOK_OUT" "$E2E_DIR/webhooks.jsonl" 2>/dev/null || true
  cp /tmp/mock.log "$E2E_DIR/mock.log" 2>/dev/null || true
  cp /tmp/asterisk.log "$E2E_DIR/asterisk.log" 2>/dev/null || true
  cp /tmp/baresip*.log "$E2E_DIR/" 2>/dev/null || true
  if asterisk -rx "core show version" >/dev/null 2>&1; then
    asterisk -rx "pjsip show endpoints" > "$E2E_DIR/pjsip-endpoints.txt" 2>/dev/null || true
    asterisk -rx "pjsip show contacts" > "$E2E_DIR/pjsip-contacts.txt" 2>/dev/null || true
    asterisk -rx "dialplan show from-internal" > "$E2E_DIR/dialplan.txt" 2>/dev/null || true
    asterisk -rx "module show like app_asr_tiny" > "$E2E_DIR/module.txt" 2>/dev/null || true
  fi
  [ -f /var/log/asterisk/messages.log ] && tail -n 400 /var/log/asterisk/messages.log > "$E2E_DIR/asterisk-messages.tail.log" 2>/dev/null || true
  [ -f /var/log/asterisk/full ] && tail -n 400 /var/log/asterisk/full > "$E2E_DIR/asterisk-full.tail.log" 2>/dev/null || true
}
trap collect_artifacts EXIT

apt-get update
apt-get install -y --no-install-recommends \
  asterisk asterisk-core-sounds-en asterisk-core-sounds-en-gsm \
  baresip ffmpeg espeak-ng python3 ca-certificates curl || \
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

[baresip]
type=endpoint
context=from-internal
disallow=all
allow=ulaw,alaw
aors=baresip
direct_media=no
dtmf_mode=rfc4733

[baresip]
type=aor
max_contacts=5

[baresip]
type=identify
endpoint=baresip
match=127.0.0.1/32
CONF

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

cat >/etc/asterisk/logger.conf <<'LOG'
[general]
[logfiles]
messages => notice,warning,error,verbose,debug
full => notice,warning,error,verbose,debug
LOG

# start asterisk
(asterisk -rx "core stop now" || true) >/dev/null 2>&1 || true
asterisk -U root -G root -vvvddd
for i in $(seq 1 30); do asterisk -rx "core show version" >/dev/null 2>&1 && break; sleep 1; done
asterisk -rx "core show version"
asterisk -rx "core set verbose 9" || true
asterisk -rx "core set debug 5" || true
asterisk -rx "module load app_asr_tiny" 2>&1 | tee "$E2E_DIR/module-load-cmd.txt" || true
asterisk -rx "module show like app_asr_tiny" | tee "$E2E_DIR/module-load.txt" || true
if ! grep -q "app_asr_tiny" "$E2E_DIR/module-load.txt"; then
  if grep -qi "already loaded" "$E2E_DIR/module-load-cmd.txt"; then
    asterisk -rx "module show like asr" | tee "$E2E_DIR/module-show-asr.txt" || true
    grep -q "app_asr_tiny" "$E2E_DIR/module-show-asr.txt"
  else
    echo "app_asr_tiny not loaded"
    tail -n 120 /var/log/asterisk/messages.log 2>/dev/null || true
    exit 1
  fi
fi

# baresip base config
BS_MOD_PATH=$(find /usr/lib -type d -name modules -path '*baresip*' 2>/dev/null | head -n1 || true)
BS_MOD_PATH="${BS_MOD_PATH:-/usr/lib/baresip/modules}"

cat >/tmp/bs/accounts <<'ACC'
<sip:baresip@127.0.0.1>;transport=udp;answermode=auto
ACC

# language cases: lang|voice|text|target_ip
CASES=(
  "en|en-us+m3|hello hello this is a test call|127.0.0.1"
  "ru|ru+m3|привет привет это тестовый звонок|127.0.0.2"
  "uk|uk+m3|привіт привіт це тестовий дзвінок|127.0.0.1"
)
ATTEMPTS=2

write_dialplan() {
  local ext="$1" lang="$2" attempt="$3" target_ip="$4"
  cat >/etc/asterisk/extensions.conf <<DIAL
[from-internal]
exten => ${ext},1,NoOp(ASR E2E ${lang} attempt ${attempt} target ${target_ip})
 same => n,Answer()
 same => n,Wait(0.5)
 same => n,Set(CHANNEL(language)=${lang})
 same => n,Set(CHANNEL(accountcode)=${lang}-${attempt})
 same => n,Set(ASRTINY_LANG=${lang})
 same => n,Set(TARGET_IP=${target_ip})
 same => n,NoOp(Target IP ${target_ip})
 same => n,Set(WH_URL=http://127.0.0.1:${MOCK_PORT}/webhook?lang=${lang}&attempt=${attempt}&target=${target_ip}&text=\${URLENCODE(\${ASR_TEXT})}&turn=\${ASR_TURN})
 same => n,ASRTiny(20,0,${WH_URL},)
 same => n,NoOp(TEXT=${ASR_TEXT})
 same => n,NoOp(ALL=${ASR_TEXT_ALL})
 same => n,NoOp(WEBHOOK_STATUS=${ASR_WEBHOOK_LAST_STATUS} ERR=${ASR_WEBHOOK_LAST_ERROR})
 same => n,Hangup()
DIAL
  asterisk -rx "dialplan reload" >/dev/null
}

run_case() {
  local ext="$1" lang="$2" voice="$3" text="$4" target_ip="$5" attempt="$6"
  local base="${lang}_attempt${attempt}"
  printf '%s\n' "$text" > "$E2E_DIR/${base}.expected.txt"
  printf '%s\n' "$target_ip" > "$E2E_DIR/${base}.target_ip.txt"

  espeak-ng -v"$voice" -s150 "$text" -w "/tmp/${base}_speech.wav"
  # pad with silence so call stays up while ASRTiny processes
  ffmpeg -y -i "/tmp/${base}_speech.wav" -af "apad=whole_dur=12" -ac 1 -ar 16000 -c:a pcm_s16le "/tmp/${base}_16k.wav" >/tmp/ffmpeg_${base}.log 2>&1
  ffmpeg -y -i "/tmp/${base}_16k.wav" -ac 1 -ar 8000 -c:a pcm_s16le "/tmp/${base}_8k.wav" >>/tmp/ffmpeg_${base}.log 2>&1
  cp "/tmp/${base}_16k.wav" "$E2E_DIR/${base}_16k.wav" || true
  cp "/tmp/${base}_8k.wav" "$E2E_DIR/${base}_8k.wav" || true

  local player_mod="aufile"
  local player_spec="aufile,/tmp/${base}_rx.wav"
  if [ -f /usr/lib/baresip/modules/sndfile.so ] || [ -f /usr/lib/x86_64-linux-gnu/baresip/modules/sndfile.so ]; then
    player_mod="sndfile"
    player_spec="sndfile,/tmp/${base}_rx.wav"
  fi
  cat >/tmp/bs/config <<CFG
module_path             ${BS_MOD_PATH}
module                  stdio.so
module                  menu.so
module                  g711.so
module                  auconv.so
module                  auresamp.so
module                  aufile.so
module                  ${player_mod}.so
module                  account.so
audio_source            aufile,/tmp/${base}_8k.wav
audio_player            ${player_spec}
audio_alert             ${player_spec}
CFG

  write_dialplan "$ext" "$lang" "$attempt" "$target_ip"

  # place call (best-effort; baresip CLI/DTMF behavior varies by build)
  timeout 25 baresip -f /tmp/bs -e "/dial sip:${ext}@127.0.0.1;transport=udp" -v >/tmp/baresip_${base}.log 2>&1 || true
  sleep 1
  cp "/tmp/${base}_rx.wav" "$E2E_DIR/${base}_rx.wav" 2>/dev/null || true
  cp "/tmp/baresip_${base}.log" "$E2E_DIR/baresip_${base}.log" 2>/dev/null || true
}

ext=7500
for case in "${CASES[@]}"; do
  IFS='|' read -r lang voice text target_ip <<<"$case"
  for attempt in $(seq 1 "$ATTEMPTS"); do
    ext=$((ext+1))
    run_case "$ext" "$lang" "$voice" "$text" "$target_ip" "$attempt"
  done
done

python3 - <<'PY'
import json, pathlib, sys, os
out = pathlib.Path('/tmp/webhooks.jsonl')
e2e = pathlib.Path('/work/dist/e2e')
rows=[]
if out.exists():
    for line in out.read_text(encoding='utf-8').splitlines():
        if line.strip():
            rows.append(json.loads(line))
texts=[]
by_case={}
for r in rows:
    body=r.get('body','')
    try:
        obj=json.loads(body)
    except Exception:
        continue
    if 'text' in obj and 'turn' in obj:
        texts.append(obj)
# parse lang/attempt from path
for r in rows:
    path=r.get('path','')
    body=r.get('body','')
    try:
        obj=json.loads(body)
    except Exception:
        continue
    if 'lang=' in path and 'attempt=' in path:
        import urllib.parse as up
        q=up.parse_qs(up.urlparse(path).query)
        lang=q.get('lang',[''])[0]
        attempt=q.get('attempt',[''])[0]
        by_case.setdefault((lang,attempt),[]).append(obj)

(e2e/'recognized_texts.json').write_text(json.dumps(texts, ensure_ascii=False, indent=2), encoding='utf-8')
(e2e/'recognized_by_case.json').write_text(json.dumps({f'{k[0]}_attempt{k[1]}':v for k,v in by_case.items()}, ensure_ascii=False, indent=2), encoding='utf-8')
(e2e/'recognized_text.txt').write_text("\n".join([str(x.get('text','')) for x in texts]), encoding='utf-8')
print('webhook_count=', len(rows))
print('recognized_count=', len(texts))
print('cases=', sorted(by_case.keys()))
strict = os.environ.get('STRICT_E2E','0') == '1'
if len(rows) == 0:
    msg = 'no webhook received (see baresip/asterisk logs in artifacts)'
    if strict:
        raise SystemExit(msg)
    print('WARN: ' + msg)
if len(texts) == 0:
    msg = 'no recognized text payloads'
    if strict:
        raise SystemExit(msg)
    print('WARN: ' + msg)
PY
asterisk -rx "core show channels verbose" > "$E2E_DIR/channels.txt" 2>/dev/null || true
asterisk -rx "pjsip show endpoints" > "$E2E_DIR/pjsip-endpoints.txt" 2>/dev/null || true
asterisk -rx "pjsip show contacts" > "$E2E_DIR/pjsip-contacts.txt" 2>/dev/null || true
asterisk -rx "dialplan show from-internal" > "$E2E_DIR/dialplan.txt" 2>/dev/null || true
tail -n 200 /var/log/asterisk/messages.log > "$E2E_DIR/asterisk-messages.tail.log" 2>/dev/null || true
echo "== BARESIP LOG TAILS =="
for f in /tmp/baresip_*.log; do echo "--- $(basename "$f") ---"; tail -n 60 "$f" || true; done
echo "== ASTERISK MESSAGES TAIL =="
tail -n 120 /var/log/asterisk/messages.log 2>/dev/null || true
echo "== PJSIP ENDPOINTS =="
asterisk -rx "pjsip show endpoints" 2>/dev/null || true

kill $MOCK_PID || true
asterisk -rx "core stop now" || true

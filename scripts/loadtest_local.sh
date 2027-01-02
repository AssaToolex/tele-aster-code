#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

# Local Docker load test for app_asr_tiny.
# Requires: docker, models in TINYASR_MODELS_DIR.

CALLS_TOTAL="${CALLS_TOTAL:-50}"
CONCURRENCY="${CONCURRENCY:-12}"
DUR_MIN_SEC="${DUR_MIN_SEC:-20}"
DUR_MAX_SEC="${DUR_MAX_SEC:-40}"
MOCK_MODE="${MOCK_MODE:-mixed}"   # ok|mixed|slow|fail500
MOCK_SLOW_MS_MIN="${MOCK_SLOW_MS_MIN:-200}"
MOCK_SLOW_MS_MAX="${MOCK_SLOW_MS_MAX:-2000}"
MOCK_FAIL_PCT="${MOCK_FAIL_PCT:-30}"
MOCK_SLOW_PCT="${MOCK_SLOW_PCT:-50}"
TINYASR_MODELS_DIR="${TINYASR_MODELS_DIR:-/tmp/tinyasr-test/models}"
IMAGE="${IMAGE:-ubuntu:24.04}"
OUT_HOST="${OUT_HOST:-/tmp/asr-loadtest-$(date +%Y%m%d-%H%M%S)}"

mkdir -p "$OUT_HOST"
echo "OUT_HOST=$OUT_HOST"

docker run --rm \
  -v "$PWD:/work" \
  -v "$TINYASR_MODELS_DIR:/models:ro" \
  -v "$OUT_HOST:/out" \
  -e CALLS_TOTAL="$CALLS_TOTAL" \
  -e CONCURRENCY="$CONCURRENCY" \
  -e DUR_MIN_SEC="$DUR_MIN_SEC" \
  -e DUR_MAX_SEC="$DUR_MAX_SEC" \
  -e MOCK_MODE="$MOCK_MODE" \
  -e MOCK_SLOW_MS_MIN="$MOCK_SLOW_MS_MIN" \
  -e MOCK_SLOW_MS_MAX="$MOCK_SLOW_MS_MAX" \
  -e MOCK_FAIL_PCT="$MOCK_FAIL_PCT" \
  -e MOCK_SLOW_PCT="$MOCK_SLOW_PCT" \
  "$IMAGE" bash -lc '
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
apt-get update >/tmp/apt.log 2>&1
apt-get install -y --no-install-recommends \
  build-essential pkg-config ca-certificates curl git \
  libjansson-dev libcurl4-openssl-dev asterisk-dev asterisk \
  baresip ffmpeg espeak-ng python3 >/tmp/apt2.log 2>&1

# build module with stub tinyasr? no, need real tinyasr for real test.
# Build tinyasr from source (cached in /out if exists)
if [ ! -f /out/libtinyasr.a ] || [ ! -f /out/tinyasr.h ]; then
  apt-get install -y --no-install-recommends cargo rustc >/tmp/apt-rust.log 2>&1 || true
fi

# Use prebuilt tinyasr if present in /work/dist or build stub? We need real recognition.
# Fallback: build real tinyasr
if [ ! -d /tmp/tinyasr ]; then
  git clone --depth 1 https://github.com/dkaraush/tinyasr.git /tmp/tinyasr >/tmp/tinyasr-clone.log 2>&1
fi
if [ ! -f /tmp/tinyasr/target/release/libtinyasr.a ]; then
  (cd /tmp/tinyasr && cargo build --release -p tinyasr-c >/tmp/tinyasr-build.log 2>&1)
fi
mkdir -p dist
TINYASR_DIR=/tmp/tinyasr OUT_DIR=/work/dist ./scripts/build_module_ci.sh >/tmp/build-module.log 2>&1

# prepare models
mkdir -p /tmp/models
gzip -dc /models/en-ru-uk.tzf.gz > /tmp/models/en-ru-uk.tzf
gzip -dc /models/silero_vad.onnx.gz > /tmp/models/silero_vad.onnx
export TINYASR_ASR_PATH=/tmp/models/en-ru-uk.tzf
export TINYASR_VAD_PATH=/tmp/models/silero_vad.onnx

# install module
MODDIR=$(dpkg -L asterisk-modules 2>/dev/null | sed -n "s#/app_dial.so##p" | head -n1 || true)
[ -z "$MODDIR" ] && MODDIR=$(find /usr/lib -type d -path "*/asterisk/modules" 2>/dev/null | head -n1 || true)
MODDIR="${MODDIR:-/usr/lib/asterisk/modules}"
cp /work/dist/app_asr_tiny.so "$MODDIR/app_asr_tiny.so"

# mock webhook
python3 /work/scripts/ci_mock_webhook.py /out/webhooks.jsonl 8089 >/out/mock.log 2>&1 &
MOCK_PID=$!

# asterisk configs
cat >/etc/asterisk/pjsip.conf <<CONF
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

[baresip]
type=aor
max_contacts=100

[baresip]
type=identify
endpoint=baresip
match=127.0.0.1/32
CONF

cat >/etc/asterisk/modules.conf <<MOD
[modules]
autoload=yes
noload => chan_sip.so
MOD

cat >/etc/asterisk/logger.conf <<LOG
[general]
[logfiles]
messages => notice,warning,error
LOG

cat >/etc/asterisk/extensions.conf <<DIAL
[from-internal]
exten => _9XXX,1,NoOp(LOADTEST ${EXTEN})
 same => n,Answer()
 same => n,Wait(0.2)
 same => n,Set(WH_URL=http://127.0.0.1:8089/webhook?exten=${EXTEN}&callid=${UNIQUEID})
 same => n,ASRTiny('"$DUR_MAX_SEC"',0,${WH_URL},)
 same => n,NoOp(TEXT=${ASR_TEXT})
 same => n,NoOp(WEBHOOK_STATUS=${ASR_WEBHOOK_LAST_STATUS} ERR=${ASR_WEBHOOK_LAST_ERROR})
 same => n,Hangup()
DIAL

(asterisk -rx "core stop now" || true) >/dev/null 2>&1 || true
asterisk -U root -G root
for i in $(seq 1 30); do asterisk -rx "core show version" >/dev/null 2>&1 && break; sleep 1; done
asterisk -rx "dialplan reload" || true
asterisk -rx "module load app_asr_tiny" >/out/module-load.txt 2>&1 || true
asterisk -rx "module show like app_asr_tiny" >>/out/module-load.txt 2>&1 || true

BS_MOD_PATH=$(find /usr/lib -type d -name modules -path "*baresip*" 2>/dev/null | head -n1 || true)
BS_MOD_PATH="${BS_MOD_PATH:-/usr/lib/baresip/modules}"

mkdir -p /tmp/audio /tmp/bsbase
cat >/tmp/bsbase/accounts <<ACC
<sip:load@127.0.0.1>;transport=udp;answermode=auto
ACC

# generate 16-bit 16k source audio files by duration bucket
step=20
[ "$((DUR_MAX_SEC-DUR_MIN_SEC))" -gt 120 ] && step=60
for dur in $(seq "$DUR_MIN_SEC" "$step" "$DUR_MAX_SEC"); do
  espeak-ng -ven-us+m3 -s150 "load test call duration ${dur} seconds. hello hello this is an automated test." -w /tmp/audio/speech_${dur}.wav >/dev/null 2>&1
  ffmpeg -y -i /tmp/audio/speech_${dur}.wav -af "apad=whole_dur=${dur}" -ac 1 -ar 16000 -c:a pcm_s16le /tmp/audio/call_${dur}_16k.wav >/dev/null 2>&1
  ffmpeg -y -i /tmp/audio/call_${dur}_16k.wav -ac 1 -ar 8000 -c:a pcm_s16le /tmp/audio/call_${dur}_8k.wav >/dev/null 2>&1
done
# ensure min bucket exists
if [ ! -f "/tmp/audio/call_${DUR_MIN_SEC}_8k.wav" ]; then
  espeak-ng -ven-us+m3 -s150 "load test call duration ${DUR_MIN_SEC} seconds. hello hello this is an automated test." -w /tmp/audio/speech_${DUR_MIN_SEC}.wav >/dev/null 2>&1
  ffmpeg -y -i /tmp/audio/speech_${DUR_MIN_SEC}.wav -af "apad=whole_dur=${DUR_MIN_SEC}" -ac 1 -ar 16000 -c:a pcm_s16le /tmp/audio/call_${DUR_MIN_SEC}_16k.wav >/dev/null 2>&1
  ffmpeg -y -i /tmp/audio/call_${DUR_MIN_SEC}_16k.wav -ac 1 -ar 8000 -c:a pcm_s16le /tmp/audio/call_${DUR_MIN_SEC}_8k.wav >/dev/null 2>&1
fi

run_one() {
  local i="$1" dur="$2" ext="$3"
  local dir="/tmp/bs_$i"
  mkdir -p "$dir"
  cp /tmp/bsbase/accounts "$dir/accounts"
  cat >"$dir/config" <<CFG
module_path             ${BS_MOD_PATH}
module                  stdio.so
module                  menu.so
module                  g711.so
module                  aufile.so
module                  account.so
audio_source            aufile,/tmp/audio/call_${dur}_8k.wav
audio_player            aufile,/tmp/audio/rx_${i}.wav
audio_alert             aufile,/tmp/audio/rx_${i}.wav
sip_listen              127.0.0.1:$(printf "%d" $((15060 + i)))
CFG
  timeout $((dur + 30)) baresip -f "$dir" -e "/dial sip:${ext}@127.0.0.1;transport=udp" >/out/baresip_${i}.log 2>&1 || true
}

# worker pool
pids=()
running=0
ok=0
step=20
[ "$((DUR_MAX_SEC-DUR_MIN_SEC))" -gt 120 ] && step=60
for i in $(seq 1 "$CALLS_TOTAL"); do
  # pick duration
  dur=$(( DUR_MIN_SEC + (RANDOM % (DUR_MAX_SEC - DUR_MIN_SEC + 1)) ))
  # snap to generated bucket
  snapped=$(( DUR_MIN_SEC + (( (dur-DUR_MIN_SEC) / step ) * step) ))
  dur=$snapped
  [ "$dur" -lt "$DUR_MIN_SEC" ] && dur="$DUR_MIN_SEC"
  [ ! -f "/tmp/audio/call_${dur}_8k.wav" ] && dur="$DUR_MIN_SEC"
  ext=$(printf "9%03d" "$i")
  run_one "$i" "$dur" "$ext" &
  pids+=("$!")
  running=$((running+1))
  if [ "$running" -ge "$CONCURRENCY" ]; then
    wait -n || true
    running=$((running-1))
  fi
done
wait || true

# collect
asterisk -rx "core show channels verbose" > /out/channels.txt 2>/dev/null || true
asterisk -rx "module show like app_asr_tiny" > /out/module.txt 2>/dev/null || true
tail -n 200 /var/log/asterisk/messages.log > /out/asterisk-messages.tail.log 2>/dev/null || true
python3 - <<PY2
import json, os
rows=[]
p="/out/webhooks.jsonl"
if os.path.exists(p):
  for line in open(p):
    line=line.strip()
    if not line: continue
    try: rows.append(json.loads(line))
    except: pass
statuses={}
for r in rows: statuses[r.get("response_status")]=statuses.get(r.get("response_status"),0)+1
print("webhook_rows=",len(rows))
print("statuses=",statuses)
open("/out/summary.json","w").write(json.dumps({"webhook_rows":len(rows),"statuses":statuses},ensure_ascii=False,indent=2))
PY2
kill "$MOCK_PID" || true
asterisk -rx "core stop now" || true
'
echo "DONE. See $OUT_HOST"

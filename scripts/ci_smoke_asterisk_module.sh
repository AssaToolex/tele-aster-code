#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euxo pipefail

# Requires: dist/app_asr_tiny.so built, tinyasr models present.
TINYASR_MODELS_DIR="${TINYASR_MODELS_DIR:-/tmp/tinyasr/models}"
DIST_DIR="${DIST_DIR:-/work/dist}"

mkdir -p /tmp/models
gzip -dc "$TINYASR_MODELS_DIR/en-ru-uk.tzf.gz" > /tmp/models/en-ru-uk.tzf
gzip -dc "$TINYASR_MODELS_DIR/silero_vad.onnx.gz" > /tmp/models/silero_vad.onnx
MODDIR=$(dpkg -L asterisk-modules 2>/dev/null | sed -n "s#/app_dial.so##p" | head -n1 || true)
if [ -z "$MODDIR" ]; then MODDIR=$(find /usr/lib -type d -path "*/asterisk/modules" 2>/dev/null | head -n1 || true); fi
MODDIR="${MODDIR:-/usr/lib/asterisk/modules}"
cp "$DIST_DIR/app_asr_tiny.so" "$MODDIR/app_asr_tiny.so"
ldd "$MODDIR/app_asr_tiny.so" | tee "$DIST_DIR/ldd.txt" || true
export TINYASR_ASR_PATH=/tmp/models/en-ru-uk.tzf
export TINYASR_VAD_PATH=/tmp/models/silero_vad.onnx
(asterisk -rx "core stop now" || true) >/dev/null 2>&1 || true
asterisk -U root -G root -vvvddd > "$DIST_DIR/asterisk-console.log" 2>&1 || true
for i in $(seq 1 30); do asterisk -rx "core show version" >/dev/null 2>&1 && break; sleep 1; done
asterisk -rx "core show version" || true
set +e
asterisk -rx "module load app_asr_tiny" 2>&1 | tee "$DIST_DIR/module-load-cmd.txt"
set -e
asterisk -rx "module show like app_asr_tiny" | tee "$DIST_DIR/module-load.txt" || true
echo "== asterisk messages tail =="
tail -n 200 /var/log/asterisk/messages.log 2>/dev/null || true
echo "== asterisk grep =="
grep -R "ASRTiny\|app_asr_tiny\|tinyasr\|Unable to load" /var/log/asterisk /var/log/syslog 2>/dev/null | tail -120 || true
echo "== end asterisk messages =="
if grep -q "app_asr_tiny" "$DIST_DIR/module-load.txt"; then
  echo "module is loaded"
elif grep -qi "already loaded" "$DIST_DIR/module-load-cmd.txt"; then
  asterisk -rx "module show like asr" | tee "$DIST_DIR/module-show-asr.txt" || true
  grep -q "app_asr_tiny" "$DIST_DIR/module-show-asr.txt"
else
  echo "module load failed"
  exit 1
fi
asterisk -rx "module unload app_asr_tiny" || true
asterisk -rx "core stop now" || true

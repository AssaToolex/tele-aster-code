#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euxo pipefail

OUT_DIR="${OUT_DIR:-dist/agi-ip}"
mkdir -p "$OUT_DIR"

# mock opencode API on two different loopback IPs
python3 scripts/ci_mock_opencode.py 127.0.0.1 4096 ses_ip1 "Session IP1" >"$OUT_DIR/mock1.log" 2>&1 & PID1=$!
python3 scripts/ci_mock_opencode.py 127.0.0.2 4096 ses_ip2 "Session IP2" >"$OUT_DIR/mock2.log" 2>&1 & PID2=$!
trap 'kill $PID1 $PID2 2>/dev/null || true' EXIT
sleep 1

# ip_normalize checks
printf 'agi_arg_1: 127*000*000*001\n\n' | ./agi/ip_normalize > "$OUT_DIR/ip_normalize_1.out"
printf 'agi_arg_1: 127*000*000*002\n\n' | ./agi/ip_normalize > "$OUT_DIR/ip_normalize_2.out"
grep -q 'SET VARIABLE NORMALIZED_IP "127.0.0.1"' "$OUT_DIR/ip_normalize_1.out"
grep -q 'SET VARIABLE NORMALIZED_IP "127.0.0.2"' "$OUT_DIR/ip_normalize_2.out"

# opencode_select against different IP targets
# Feed AGI env + enough dummy AGI responses; final GET DATA answer "1" selects first session.
{
  printf 'agi_arg_1: 127.0.0.1\nagi_arg_2: testpass\n\n'
  for i in $(seq 1 30); do printf '200 result=1\n'; done
} | ./agi/opencode_select > "$OUT_DIR/select_1.out" || true

{
  printf 'agi_arg_1: 127.0.0.2\nagi_arg_2: testpass\n\n'
  for i in $(seq 1 30); do printf '200 result=1\n'; done
} | ./agi/opencode_select > "$OUT_DIR/select_2.out" || true

grep -q 'SET VARIABLE SESSION_ID "ses_ip1"' "$OUT_DIR/select_1.out"
grep -q 'SET VARIABLE SESSION_ID "ses_ip2"' "$OUT_DIR/select_2.out"

python3 - <<'PY'
import json, pathlib, os
out = pathlib.Path(os.environ.get('OUT_DIR','dist/agi-ip'))
summary = {
  'ip1_normalized': '127.0.0.1',
  'ip2_normalized': '127.0.0.2',
  'ip1_session': 'ses_ip1',
  'ip2_session': 'ses_ip2',
}
(out/'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps(summary))
PY

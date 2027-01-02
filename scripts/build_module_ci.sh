#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# CI/local build: compile app_asr_tiny.so (no install).
# Requires: asterisk headers (asterisk-dev), tinyasr C API build artifacts.
set -euo pipefail

TINYASR_DIR="${1:-${TINYASR_DIR:-$HOME/tinyasr}}"
OUT_DIR="${OUT_DIR:-dist}"
OUT_SO="${OUT_DIR}/app_asr_tiny.so"

if [ ! -d /usr/include/asterisk ]; then
    echo "ERROR: /usr/include/asterisk not found. Install asterisk-dev." >&2
    exit 1
fi
if [ ! -d "$TINYASR_DIR" ]; then
    echo "ERROR: tinyasr directory not found: $TINYASR_DIR" >&2
    exit 1
fi
if [ ! -f "$TINYASR_DIR/target/release/libtinyasr.a" ]; then
    echo "==> Building libtinyasr.a..."
    (cd "$TINYASR_DIR" && cargo build --release --features c-api)
fi
[ -f "$TINYASR_DIR/include/tinyasr.h" ] || { echo "ERROR: tinyasr.h not found" >&2; exit 1; }

mkdir -p "$OUT_DIR"
echo "==> Building ${OUT_SO}"
gcc -O2 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
    -I/usr/include -Iapp -Iagi -I"$TINYASR_DIR/include" \
    -DAST_MODULE_SELF_SYM=__internal_app_asr_tiny_self \
    -DAST_MODULE=\"app_asr_tiny\" \
    -o "$OUT_SO" \
    app/app_asr_tiny.c app/webhook.c agi/asr_tiny_lib.c \
    -L"$TINYASR_DIR/target/release" \
    -ltinyasr -ljansson -lm -lcurl -lpthread

echo "==> Built:"
file "$OUT_SO" || true
ls -lh "$OUT_SO"

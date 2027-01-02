#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Сборка app_asr_tiny.so против системного Asterisk (asterisk-dev).
# Usage: ./scripts/build_tiny_system.sh [/path/to/tinyasr]
set -euo pipefail

TINYASR_DIR="${1:-$HOME/tinyasr}"
AST_MODDIR="${AST_MODDIR:-$(asterisk -rx 'core show settings' 2>/dev/null | awk -F': ' '/Module directory/{print $2; exit}')}"
AST_MODDIR="${AST_MODDIR:-/usr/lib/asterisk/modules}"

if ! command -v asterisk >/dev/null 2>&1 && [ ! -d /usr/include/asterisk ]; then
    echo "ERROR: Asterisk/asterisk-dev not found. Install: sudo apt-get install asterisk asterisk-dev" >&2
    exit 1
fi
if [ ! -d /usr/include/asterisk ]; then
    echo "ERROR: /usr/include/asterisk not found. Install: sudo apt-get install asterisk-dev" >&2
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
[ -f "$TINYASR_DIR/include/tinyasr.h" ] || {
    echo "ERROR: tinyasr.h not found" >&2; exit 1; }

echo "==> Building app_asr_tiny.so (system asterisk-dev)"
gcc -O2 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
    -I/usr/include -Iapp -Iagi -I"$TINYASR_DIR/include" \
    -DAST_MODULE_SELF_SYM=__internal_app_asr_tiny_self \
    -DAST_MODULE=\"app_asr_tiny\" \
    -o /tmp/app_asr_tiny.so \
    app/app_asr_tiny.c app/webhook.c agi/asr_tiny_lib.c \
    -L"$TINYASR_DIR/target/release" \
    -ltinyasr -ljansson -lm -lcurl -lpthread

echo "==> Installing to $AST_MODDIR"
sudo install -m 755 /tmp/app_asr_tiny.so "$AST_MODDIR/app_asr_tiny.so"

sudo asterisk -rx "module reload app_asr_tiny" 2>/dev/null || \
    sudo asterisk -rx "module load app_asr_tiny" || true
sudo asterisk -rx "module show like asrtiny"

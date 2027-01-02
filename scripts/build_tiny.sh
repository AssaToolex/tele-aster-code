#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
SRC_DIR="${1:-}"
TINYASR_DIR="${2:-$HOME/tinyasr}"

if [ -z "$SRC_DIR" ] || [ ! -d "$SRC_DIR" ]; then
    echo "Usage: $0 /path/to/asterisk-sources [/path/to/tinyasr]" >&2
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

cp -v app/app_asr_tiny.c   "$SRC_DIR/apps/"
cp -v app/webhook.c        "$SRC_DIR/apps/"
cp -v app/webhook.h        "$SRC_DIR/apps/"
cp -v agi/asr_tiny_lib.c   "$SRC_DIR/apps/"
cp -v agi/asr_tiny_lib.h   "$SRC_DIR/apps/"
cp -v "$TINYASR_DIR/include/tinyasr.h" "$SRC_DIR/apps/"
cp -v "$TINYASR_DIR/target/release/libtinyasr.a" "$SRC_DIR/apps/"

MK="$SRC_DIR/apps/Makefile"
grep -q "app_asr_tiny.so: LIBS" "$MK" || \
    printf '\napp_asr_tiny.so: LIBS += -ltinyasr -ljansson -lm -lcurl -lpthread\n' >> "$MK"
grep -q "app_asr_tiny.so: LDFLAGS" "$MK" || \
    printf 'app_asr_tiny.so: LDFLAGS += -L. -L$(ASTTOPDIR)/apps\n' >> "$MK"

cd "$SRC_DIR"
make -j"$(nproc)"
sudo make install

sudo asterisk -rx "module reload app_asr_tiny" 2>/dev/null || \
    sudo asterisk -rx "module load app_asr_tiny" || true
sudo asterisk -rx "module show like asrtiny"

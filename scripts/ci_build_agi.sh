#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euxo pipefail
mkdir -p "${OUT_DIR:-dist}"
gcc -O2 -Wall -Wextra -D_GNU_SOURCE -Iagi \
  -o "${OUT_DIR:-dist}/opencode_select" agi/opencode_select.c agi/opencode_select_lib.c \
  -ljansson -lcurl
gcc -O2 -Wall -Wextra -D_GNU_SOURCE -Iagi \
  -o "${OUT_DIR:-dist}/ip_normalize" agi/ip_normalize.c agi/opencode_select_lib.c \
  -ljansson -lcurl

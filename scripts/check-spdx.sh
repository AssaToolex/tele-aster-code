#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
EXPECTED="SPDX-License-Identifier: GPL-2.0-only"
MAX_LINES=5
failed=0
for file in "$@"; do
    [ -f "$file" ] || continue
    if ! head -n "$MAX_LINES" "$file" | grep -Fq "$EXPECTED"; then
        echo "ERROR: no SPDX header in $file" >&2
        failed=1
    fi
done
exit $failed

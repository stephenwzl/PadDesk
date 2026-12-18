#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
export PADDEBUG_OUT
PADDEBUG_OUT=$(mktemp -d "${TMPDIR:-/tmp}/paddebug.XXXXXXXX")
trap 'rm -rf "$PADDEBUG_OUT"' EXIT
"$here/debug.sh" "$here/Count.swift" --batch \
  -o 'breakpoint set -f Count.swift -l 4' -o continue -o 'frame variable result' \
  -o 'bt 2' -o next -o continue -o 'frame variable result' -o 'breakpoint disable 1' \
  -o continue 2>&1 | tee "$PADDEBUG_OUT/record"
for text in 'stop reason = breakpoint' '(Int) result = 1' 'main at Count.swift:9' \
            'stop reason = step over' 'at Count.swift:5:' '(Int) result = 2' \
            '1 breakpoints disabled' 'exited with status = 0'; do
  grep -qF "$text" "$PADDEBUG_OUT/record" || { echo "Missing $text" >&2; exit 1; }
done
echo 'PadDebug self-test passed'

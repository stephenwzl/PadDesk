#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build a single Swift file with main-thread stops and open the guest LLDB.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="${1:?usage: debug.sh main.swift [lldb options]}"
shift
out="${PADDEBUG_OUT:-$PWD/build/PadDebug}"
export DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}"
"$here/build.sh" "$src" "$out"
exec "$out/launch" "$DEVELOPER_DIR/usr/bin/lldb" "$out/PadDebug" "$@"

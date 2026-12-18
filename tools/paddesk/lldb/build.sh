#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="${1:?usage: build.sh path/to/main.swift [output directory]}"
out="${2:-build/PadDebug}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
export DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}"
B="$DEVELOPER_DIR/Toolchains/XcodeDefault.xctoolchain/usr/bin"
S="$DEVELOPER_DIR/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk"
clang=("$B/clang" -target arm64-apple-macos14 -isysroot "$S" -Wall -Wextra -Werror -O2)
swift=("$B/swiftc" -target arm64-apple-macos14.0 -sdk "$S" -tools-directory "$B" -module-cache-path "$out/cache")
"${clang[@]}" "$here/launch.c" -o "$out/launch"
"${clang[@]}" -c "$here/points.c" -o "$out/points.o"
"${clang[@]}" -c "$here/hook.S" -o "$out/hook.o"
"${swift[@]}" -module-name PadDebug -g -Onone -emit-module-path "$out/PadDebug.swiftmodule" \
    -emit-assembly "$src" -o "$out/program.s"
awk -f "$here/lines.awk" "$out/program.s" > "$out/debug.s"
"${clang[@]}" -c "$out/debug.s" -o "$out/debug.o"
"${swift[@]}" -ld-path="$B/ld" "$out/"{debug,points,hook}.o -framework AppKit \
    -Xlinker -add_ast_path -Xlinker "$out/PadDebug.swiftmodule" -o "$out/PadDebug"

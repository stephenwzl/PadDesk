#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Place next to Sources and PadLLDB, or in the guest's Downloads folder.
set -euo pipefail
cd "$(dirname "$0")"
if [[ ! -f PadLLDB/debug.sh ]]; then cd "$HOME/Developer/PadHello"; fi
src="$PWD/Sources/main.swift"
# Import only line numbers. Never turn breakpoint actions or expressions
# from project metadata into debugger commands.
lines() {
  local user path file query
  user="$(id -un)"
  path="PadHello.xcodeproj"
  query="//BreakpointProxy[@BreakpointExtensionID='Xcode.Breakpoint.FileBreakpoint']/BreakpointContent[@shouldBeEnabled='Yes' and @filePath='Sources/main.swift']/@startingLineNumber"
  for file in "$path/xcuserdata/$user.xcuserdatad/xcdebugger/Breakpoints_v2.xcbkptlist" \
              "$path/xcshareddata/xcdebugger/Breakpoints_v2.xcbkptlist"; do
    [[ -f "$file" ]] || continue
    /usr/bin/xmllint --nonet --xpath "$query" "$file" 2>/dev/null |
      grep -Eo 'startingLineNumber="[1-9][0-9]{0,6}"' | cut -d '"' -f 2 || true
  done
}
args=()
count=0
counter=$(awk '/total[.]stringValue = String\(count\)/ {print NR; exit}' "$src")
first=$(awk '/func increment\(/ {print NR; exit}' "$src")
last=$(awk '/func increment\(/ {inside=1} inside && /^    }/ {print NR; exit}' "$src")
add_line() {
  local line="$1"
  [[ "$line" =~ ^[1-9][0-9]{0,6}$ ]] || return 1
  count=$((count+1))
  args+=(-o "breakpoint set -f main.swift -l $line")
  if [[ -n "$first" && -n "$last" && "$line" -gt "$first" && "$line" -lt "$last" ]]; then
    args+=(-o "breakpoint command add $count -o \"frame variable -d no-dynamic-values self.count\"")
  fi
}
for line in $(lines | sort -nu); do
  echo "Xcode 断点 main.swift:$line"
  add_line "$line"
done
if ((count == 0)); then
  if [[ ! "$counter" ]]; then
    echo '在 LLDB 里用 breakpoint set -f main.swift -l 行号设置断点，然后输入 c 运行。'
    exec ./PadLLDB/debug.sh "$src"
  fi
  echo "使用示例断点 main.swift:$counter"
  add_line "$counter"
fi
echo '正在编译 PadHello。运行后点击「加一」，切回终端查看断点。'
echo 'n 单步，c 继续，bt 查看调用栈，process detach 结束调试并让窗口继续响应。'
exec ./PadLLDB/debug.sh "$src" "${args[@]}" -o continue

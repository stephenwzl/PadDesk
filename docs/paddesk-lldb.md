<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Swift source breakpoints on PadDesk

Tested on PadDesk 24, Xiaomi Pad 9 Pro Max, macOS 27.2.1, Xcode 27.0.
Install the [developer tools](../tools/paddesk/lldb/) in the guest.
The APK supplies the kernel fixes. The Swift build scripts travel with
the sample project.

## PadHello

1. Open `~/Developer/PadHello/PadHello.xcodeproj` and select **PadLLDB → My Mac**.
2. Click the gutter beside an executable statement in `Sources/main.swift`,
   for example the print in `increment()`. Press Run. Xcode builds PadHello
   and opens `Debug.command` in Terminal. The command builds a separate
   debug executable with the same Swift source. Build also runs the action.
3. Click **加一**. Select Terminal while the app's main thread is stopped.
   The first connection may show a SIGTRAP before LLDB installs the
   breakpoints and continues. Wait for `stop reason = breakpoint`.
4. Type `bt 3` for a short backtrace, `frame variable -d no-dynamic-values self.count`
   to inspect the counter, `n` for a source step and `c` to resume. The window
   repaints once the app returns to its event loop. At a stop, use
   `process detach` to resume without further stops. Close the app and
   enter `quit` in LLDB before another debug build.

The sample launcher imports enabled line numbers for `Sources/main.swift`
from the current user's and shared Xcode project breakpoints at launch.
It ignores conditions, actions, hit counts, workspace-wide switches and
changes made during the session. With no saved enabled lines it chooses
the counter update as a demo. The debugger runs in Terminal. Xcode's
normal debugserver attach, variables pane, Stop and step buttons are
outside this path. Use **PadRun** for Xcode-managed Run and Stop.

To recreate the sample integration, copy `tools/paddesk/lldb` beside the
project as `PadLLDB` and copy `PadLLDB/PadHello.command` to `Debug.command`.
Use a duplicate scheme with **Run → Info → Executable → None**, **Debug
executable** cleared, and this **Build → Post-actions** script with build
settings from PadHello. Leave running the action on failure disabled.

```sh
/usr/bin/open -a Terminal "$PROJECT_DIR/Debug.command"
```

## Try a different single-file program

From a local checkout inside the guest, run the self-test or start an
interactive session. Keep the working directory and build output writable.
One session owns its build directory at a time. Set `PADDEBUG_OUT` to
use a different directory.

```sh
tools/paddesk/lldb/test.sh
tools/paddesk/lldb/debug.sh tools/paddesk/lldb/Count.swift
```

At the initial LLDB prompt enter these commands one at a time.

```text
breakpoint set --file Count.swift --line 4
continue
frame variable result
next
continue
frame variable result
continue
quit
```

The test checks a two-frame Swift stack, the stop on line 5 after
`next`, values 1 and 2, disabling a breakpoint and normal completion.

## How it works and where it stops

* Swift emits Darwin arm64 assembly with debug information at `-Onone`.
  The build inserts calls at primary-file statement locations after
  the prologue. The hook saves the original PC, general and SIMD registers,
  status flags and stack position, including room for the Darwin red zone.
  It restores the snapshot before executing the original instruction.
  Keep this instrumentation in development builds only.
* The launcher starts the opt-in executable with one end of a private
  socketpair. Xcode's LLDB uses its gdb-remote plugin on the other end.
  The target can stop itself at registered statement addresses. LLDB
  inspects registers and reads the target's own memory via Mach. The
  loaded images and Swift module provide the type information. No network
  listener or attach to another process is involved.
* The supported scope is one Swift source file, the main thread, and
  compiler-emitted statement sites. A line without a matching site may
  never fire. LLDB can warn about Objective-C runtime helpers. Prefer
  static Swift values. Arbitrary expression execution, register or memory
  writes, hardware watchpoints, instruction stepping, background threads,
  asynchronous interrupts and native crash handling are unsupported.
  The exit notification represents normal teardown only. Use the
  program's own output to check application-specific results.
* On the tablet we verified the line 42 counter stop twice, step to
  line 43, continue, detach, and a second launch using line 43 picked
  in Xcode. The AppKit stack included sendAction:to:from:. The debugger
  read `self.count` before the screen repaint.

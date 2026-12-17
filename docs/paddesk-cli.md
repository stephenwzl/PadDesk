<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Command-line tools on PadDesk

Tested on Xiaomi Pad 9 Pro Max, Android 17 and macOS 27.2.1 with the
[PadDesk build](gpu/pad-9-pro-max.md). The APK contains the kernel change.
The developer tools are separate user installations.

**Use disposable workspaces and keep credentials off the guest.** The
v0.9 kernel records sandbox state without evaluating Seatbelt profiles.
A [read-only command](https://learn.chatgpt.com/docs/permissions) could
create a test file in the guest. The same command with the same CLI version
on a native Mac returned `Operation not permitted`. The sandbox summary in
`codex doctor` describes the requested configuration. It does not establish
enforcement on PadDesk.

## Build 10

Git's parent process waits for EOF on an error pipe before talking to a
new helper. The child marks the write end `FD_CLOEXEC`. The v0.9 kernel
maps the new Mach-O image in place, so Linux never performs the requested
close. The parent and the HTTPS helper both waited for input indefinitely.

`scripts/build-pad.py` now hooks both exec paths in the pinned source.
It closes marked pipe descriptors after spawn actions, while preserving
ordinary inherited pipes and the target of a dup to a different descriptor.
The fix covers FIFO descriptors below the host-private range. Other types
of descriptor still require separate handling of kernel-owned resources.

Build the regression probe on an Apple Silicon Mac and run the same binary
in Terminal on each system. The following transfer targets a running guest
and uses the Android debug build.

```sh
xcrun clang -arch arm64 -Wall -Wextra -Werror tools/paddesk/pipe-exec.c -o build/pipe-exec
build/pipe-exec
adb shell -T 'run-as dev.paddesk.app sh -c "cd files/mac/root/private/tmp && cat > padpipe && chmod 755 padpipe"' < build/pipe-exec
# In the guest
/tmp/padpipe
```

| Environment | fork + exec | posix_spawn |
| --- | ---: | ---: |
| Native macOS | 0 | 0 |
| PadDesk build 8 | 13 | 13 |
| PadDesk build 10 | 0 | 0 |

Exit code 13 from a child means it found the original pipe on the marked
descriptor. The probe also checks the unmarked and explicitly duplicated
ends. A public GitHub `git ls-remote` and a depth-one `git fetch` with
`--filter=tree:0` both returned successfully after the fix.

## Guest checks

* Android supplies connectivity through Ethernet `en0`. Check `scutil --nwi`
  and `curl -I https://example.com/`. Safari loaded that page as well.
  Wi-Fi selection stays on Android.
* The guest's stock `/usr/bin/git` requested developer tools. We installed
  Git 2.54.0 built from source under `~/.local` and put `~/.local/bin` on
  the login shell PATH. Local init, commit and status passed.
* Codex CLI 0.172.0 used the signed `aarch64-apple-darwin` standalone
  package with its companion binaries, resources and ripgrep 15.2.0.
  On build 8 the shared daemon stalled during startup. We ran
  `codex features disable daemon_auto_start` in the guest. With this setting
  the Terminal UI reached the sign-in choices again after upgrading to build 10.
* Two ephemeral `codex exec` runs used a temporary CODEX_HOME and a loopback
  Responses test fixture. It sent a fixed tool call and checked the returned
  command output. The CLI ran zsh, searched a sample file, created an output
  file and reported its Git status. Both runs returned 0. The first took
  tens of seconds to exit. The repeat with analytics disabled finished within
  one second. The timing difference needs more samples.
* A signed-out network check reached the HTTP endpoints. The WebSocket
  handshake returned HTTP 401 on both the tablet and a signed-out native
  control run. Authentication, live inference and streaming remain untested.

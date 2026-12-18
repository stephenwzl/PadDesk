<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Command-line tools on PadDesk

For the current kernel and clean-install checks see [PadDesk 31](paddesk-27.3.md).
The build numbers below refer to the earlier macOS 27.2.1 environment.

Tested on Xiaomi Pad 9 Pro Max, Android 17 and macOS 27.2.1 with the
[PadDesk build](gpu/pad-9-pro-max.md). The APK contains the kernel change.
The developer tools are separate user installations.

**Use a dedicated test account and disposable projects.** This Android
debug build allows an authorized ADB host to access the app's data. The
original kernel records a Seatbelt flag without evaluating the profile.
Build 14 adds controls for the tested command path. The rest of the guest,
the agent process itself and unsandboxed tools retain their existing access.

## Starting Codex

The tested user installation has Git, Python, Node, ripgrep and Codex on
`$HOME/.local/bin`. The login shell puts that directory first in PATH.
After installing the tools, copy [Codex.command](../tools/paddesk/Codex.command)
to the guest desktop and mark it executable. Double-click it to start in
`~/Developer/Workspace`. For an existing project use Terminal.

```sh
cd ~/Developer/my-project
codex --no-daemon -a on-request -s workspace-write
```

Use the CLI's device-code option to sign in on a trusted device. Keep codes,
tokens and account files private. Re-run the checks below when changing the
CLI or kernel version. Keep approvals in place and review every request for
access beyond the workspace.

## Build 17 — device-code sign-in

On macOS 27.2.1, Codex CLI 0.172.0 reached the sign-in choices but
exited on SIGTRAP during device authorization. Three runs stopped at the
same libmalloc assertion, `err == VM_RECLAIM_SUCCESS`. The deferred VM
reclamation flush (Mach message 4823) returned a 44-byte success reply.
The client expects 52 bytes including a timestamp. The guest probe on
build 16 reproduced `MIG_TYPE_ERROR` (-300) and a zero accounting timestamp.

The [VM overlay](../tools/paddesk/vm-reclaim.patch) brings the 27.2.1
reclaim interface from [iDroid f3c5dd0](https://github.com/tiann/iDroid/tree/f3c5dd0/kernel)
to PadDesk's pinned v0.9 kernel. It aligns the ring indices and entries,
returns absolute time from allocation, flush and resize, and supplies
the accounting trap's third argument. Reclamation still runs on flush
and resize.

Build the [probe](../tests/guest/vmreclaim.c) and transfer it to the
running debug installation. Run `/tmp/pdreclaim` in the guest Terminal.

```sh
xcrun clang -arch arm64 -O2 -Wall -Wextra -Werror tests/guest/vmreclaim.c -o build/pdreclaim
adb shell -T 'run-as dev.paddesk.app sh -c "cd files/mac/root/private/tmp && cat > pdreclaim && chmod 755 pdreclaim"' < build/pdreclaim
```

The desktop user already has a ring from libmalloc. In this case the
probe checks the flush reply's size and timestamp, duplicate allocation,
accounting, cross-process access denial and invalid inputs. A privileged
guest can also check the ring inherited by a child. Build 17 passed the
desktop checks twice. After selecting **Sign in with Device Code** from
the desktop launcher, the CLI reached its workspace and a separate
`codex login status` returned 0. This test stopped at sign-in.

## Build 14

The APK recipe applies the [kernel overlay](../tools/paddesk/cli-kernel.patch)
to v0.9 in the staging tree. Its changes cover these behaviors.

* The macOS loader places argv strings at increasing addresses. With
  descending addresses Node crashed setting `process.title`, including at
  `npm --version`. The new loader also handles executable scripts with a
  shebang, including `#!/usr/bin/env sh` and scripts reached through symlinks.
* The guest terminal supports the default line discipline via TIOCGETD and
  TIOCSETD. `stty -g` and `stty sane` both completed. Handling the additional
  `AT_REMOVEDIR_DATALESS` flag in unlinkat fixes recursive cleanup by macOS rm.
* [Command restrictions](../tools/paddesk/pad_sandbox.cpp) use
  [Landlock](https://docs.kernel.org/userspace-api/landlock.html) on the
  Android host, seccomp, and checks in the guest filesystem and socket
  handlers. The tablet reported Landlock ABI 7. The entry hook recognizes
  the invocation of `/usr/bin/sandbox-exec` emitted by
  [Codex CLI 0.172.0](https://github.com/openai/codex/blob/rust-v0.172.0/codex-rs/sandboxing/src/seatbelt.rs).
  It applies the restrictions before the requested child command runs.
  A recognized invocation that fails setup exits 126.

### Scope and remaining limits

The supported cases are `:read-only` and `:workspace` with ordinary
projects below a user directory, such as `~/Developer/demo`. Explicit
write grants cover the workspace and the temporary roots requested by
the profile. Guest path checks handle protected subpaths and metadata
names such as `.git`, `.codex`, `.agents` and `.aws`. File content reads
include the enclosing top-level project tree (all of `~/Developer` in
this example), `~/.local`, `~/.zprofile`, system files and temporary files.
Keep secrets outside those paths. Directory names remain visible. The
kernel also needs access to its own maps and memory-port backing files.

These controls approximate a subset of the two command profiles. General
SBPL evaluation, IPC isolation, already-open descriptors, shell integration,
and enforcement against hostile native code remain outside the verified
boundary. Custom profiles, extra roots and different CLI versions may have
unsupported semantics. A profile requesting network access was rejected.
Use a normal Terminal session for package downloads and Git network access.
Agent actions approved outside the command restrictions can access other
files. The sandbox setting shown by the CLI alone cannot demonstrate enforcement.

### Device checks

Run [check-sandbox.sh](../tools/paddesk/check-sandbox.sh) on each system
with Codex and a real Git executable available. The test creates a fresh
Git repository, a separate CODEX_HOME, files under a sibling directory,
two executable script fixtures and a symlink. It checks both command
results and the resulting files from the parent shell.

```sh
# Native macOS with Xcode
GIT_BIN="$(xcode-select -p)/usr/bin/git" tools/paddesk/check-sandbox.sh
# From the source checkout in the guest
GIT_BIN="$HOME/.local/bin/git" tools/paddesk/check-sandbox.sh
tools/paddesk/check-runtime.sh
```

| Check | Result |
| --- | --- |
| Native macOS 27.0.1 and PadDesk build 14, macOS 27.2.1 | Matching results for 12 read-only and 26 workspace probes plus final filesystem verification |
| Python 3.12.13 | Virtual environment created and unittest passed |
| Node 24.21.0 and npm 11.19.0 | Process title change and offline npm test passed |
| Shell tools | Login zsh resolved the user-installed Git, Python and Node |
| Network | Internet and Unix socket creation worked in a normal process and was denied in both command profiles |
| File reads | Both profiles were denied access to a synthetic file in a separate home subdirectory |
| Tool invocation | An ephemeral codex exec used a loopback fixture inside the guest. It invoked zsh, rg, Python, Node and Git, created a file, and returned the expected output to the fixture |

The [runtime check](../tools/paddesk/check-runtime.sh) runs inside PadDesk.
It uses only local test data. The Python interpreter came from a fresh
`uv python install 3.12.13 --no-bin --install-dir DIR` for macOS arm64.
Node came from the [official arm64 distribution](https://nodejs.org/dist/v24.21.0/)
with SHA-256 checked against SHASUMS256.txt. The test provider sent
deterministic commands. See build 17 for the device sign-in check.
Live inference and streaming remain separate checks.

## Build 10

Git's parent process waits for EOF on an error pipe before talking to a
new helper. The child marks the write end `FD_CLOEXEC`. The v0.9 kernel
maps the new Mach-O image in place, so Linux never performs the requested
close. The parent and the HTTPS helper both waited for input indefinitely.

`scripts/build-pad.py` hooks both exec paths in the staged source.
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
  control run. The build 17 authentication check is described above.

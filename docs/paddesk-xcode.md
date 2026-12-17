<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Building a local macOS app in PadDesk

Tested with PadDesk 23 on a Xiaomi Pad 9 Pro Max, macOS 27.2.1 and Xcode
27.0 (27A266a). The APK contains the compatibility changes. Xcode and its
components were installed separately for this test. The first-launch check
passed after offline installation of three component payloads and their
receipts. Package scripts and device development services remain unverified.

## Run a local app

Quit Xcode. In Terminal **inside PadDesk**, record the current setting,
then turn off Xcode's dyld launch metrics for the guest account:

```sh
defaults read com.apple.dt.Xcode IDEDyldMetricsEnabled
defaults write com.apple.dt.Xcode IDEDyldMetricsEnabled -bool NO
```

A missing key on the first command means Xcode was using its default.
To undo this change, quit Xcode and restore the previous value, or run
`defaults delete com.apple.dt.Xcode IDEDyldMetricsEnabled` for a missing key.
The metrics collector waited for the Instruments server. The guest's
`dtarbiter` service repeatedly failed to set up its role account (EPERM).
Other Instruments clients can still trigger retries.

1. Open a macOS app project and duplicate its usual scheme as **PadRun**.
2. In **Product → Scheme → Edit Scheme → Run → Info**, keep the app as
   **Executable** and clear **Debug executable**. Use a scheme with no
   launch script in **Build → Post-actions**.
3. Select **PadRun → My Mac**. Run, check output in the debug console,
   stop the app, edit the source and run again. If the app opens behind
   Xcode, select it in the Dock.

PadHello's **PadRun** scheme already has these settings. Its Swift AppKit
counter prints and flushes the value on each click. It also brings its
window forward once if the window is still covered shortly after launch.
The earlier **PadDesk** scheme opens a separate process with `open -n`
after a successful build. Use **PadRun** for Xcode's Stop button.

## What build 23 covers

* **Launch and output.** The launcher returned -10810 when xpcproxy
  could not open the console for append. On numeric PTY slaves the kernel
  now applies append with F_SETFL after opening. F_GETPATH and fstat
  agree with the slave path and stat. A hung-up PTY master reports EOF.
  `tests/guest/ptyappend.c` checks these operations. An explicit W_OK
  preflight can still fail on the virtual owner of a slave.
* **Stop and rerun.** A missing NOTE_EXITSTATUS flag caused an assertion
  in Xcode's launcher on exit. The kernel reports the requested exit
  bits and includes the wait status when requested. The five records in
  `tests/abi/procexit.c` match the native Mac for ordinary exit and SIGTERM.
  Reaping the child before the kernel samples its status can lose that
  status. Special exit reasons remain untested.
* **Debugger.** The usual debug scheme started the LLDB helpers but
  failed to attach by PID. The debugger could resolve a source breakpoint
  offline. Hitting a breakpoint, profiling, Simulator and iOS deployment
  remain outside this result.

## Xiaomi Pad 9 Pro Max graphics workaround

During repeated edits and runs, the Mali driver reported three
TRANSLATION_FAULT events at vkWaitSemaphores (ERROR_DEVICE_LOST).
PadHello still launched but the display stopped updating. One of these
failures occurred with the PadDesk refresh rate set to 60 Hz.

With Xcode closed, record the current value and disable its notification
bezel for the guest user:

```sh
defaults read com.apple.dt.Xcode IDEAlertDisableBezel
defaults write com.apple.dt.Xcode IDEAlertDisableBezel -bool YES
```

Restore the old value or use `defaults delete com.apple.dt.Xcode IDEAlertDisableBezel`
when the key was originally absent. With automatic refresh restored and
this preference set, 12 successive edits and runs produced the expected
window titles. Xcode Stop and closing the app both worked. Editing in
Xcode after those external writes raised a save conflict. After checking
the on-disk source and saving the editor change, Run displayed the edited
title. The GPU stayed online for this sequence. The trigger and root
cause of the driver fault are still open.

## Check the storage and loader

```sh
diskutil info /
/usr/sbin/installer -volinfo -pkg /Applications/Xcode.app/Contents/Resources/Packages/XcodeSystemResources.pkg
xcodebuild -checkFirstLaunchStatus
xcodebuild -version
```

The root is a directory under the Android app's private storage. The
compatibility layer reports a virtual APFS mount. Disk Arbitration should
return a description with a root URL and a nonzero size. The installer
should list `/`. Raw block access, APFS formatting and disk repair are
unsupported.

* The macOS registry provides a block storage parent, media properties
  and distinct device numbers. The kernel handles recursive parent
  iterators. Previously all 13 media registrations failed and Xcode
  crashed while collecting launch metrics.
* The v0.9 kernel overlay carries over the default address-range wrap
  from iDroid f3c5dd0. The LLDB framework's 0xb798000-byte allocation
  previously failed with KERN_NO_SPACE. Build 21 loaded it below the
  default allocation hint and opened the source editor.

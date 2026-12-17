<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Building a local macOS app in PadDesk

Tested with PadDesk 21 on a Xiaomi Pad 9 Pro Max, macOS 27.2.1 and Xcode
27.0 (27A266a). The APK contains the compatibility changes. Xcode and its
components were installed separately for this test. The first-launch check
passed after offline installation of three component payloads and their
receipts. Package scripts and device development services remain unverified.

## Run a local app

For a macOS app with a shared scheme, duplicate that scheme as **PadDesk**.
Keep the usual scheme for command-line builds and debugging on a Mac.

1. Select the app target for building and choose **My Mac**.
2. Under **Run → Info**, clear **Debug executable** and set **Executable**
   to **None**.
3. In **Build → Post-actions**, add a shell script, select the app target
   for build settings and keep running on build failure disabled.

   ```sh
   /usr/bin/open -n "$TARGET_BUILD_DIR/$FULL_PRODUCT_NAME"
   ```

4. Select **PadDesk** and use Run. Close the app window and run again.
   This scheme also opens an instance on a successful Build. The launched
   app runs independently of Xcode. Quit it from the app.

The standard launcher returned LaunchServices error -10810 with debugging
both enabled and disabled. Pointing the external executable at the open
command left Xcode waiting after the app exited. The build post-action
completed twice in succession with a Swift AppKit counter. Breakpoint
debugging, device deployment and Simulator are outside this result.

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

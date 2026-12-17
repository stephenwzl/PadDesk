# PadDesk on Xiaomi Pad 9 Pro Max

Tested with Android 17, XRing O3, Mali-G2-Ultra-NX MC16, system Vulkan driver
`0x0e000000`, and a macOS 27.2.1 installation prepared with iDroid v0.9.
The guest display was 2560 × 1706. The app and GPU sources start at
[tiann/iDroid f3c5dd0](https://github.com/tiann/iDroid/commit/f3c5dd0c3fb0eed37f34fb63c235c0f555302ab0).
On this installation the kernel at that revision stalled at a black screen
with a pointer. The build script compiles the v0.9 kernel from source in a
temporary directory. The app and display relay use the current protocol header.

## Reproduction

Open Finder and System Settings. Drag Finder down and back, alternate focus
between the two windows four times, then scroll the General pane in both
directions. Check Finder's sidebar and toolbar, the right end of the menu
bar and the strip of wallpaper directly beneath it.

The failing runtime logged `heapTextureSizeAndAlignWithDescriptor:` refusals
for a private 2560 × 1706 BGRA8Unorm render target (usage 0x5). A Vulkan
probe on this tablet returned `memoryTypeBits=0x4100` for buffers and
`0x1040` for that optimal image. The intersection is empty. The driver
reported 4096-byte alignment and no dedicated allocation requirement.
After fixing render targets alone we saw a second refusal for a
160 × 107 RGBA32Float shader-write image (usage 0x3).

The patch uses the existing separate image allocation path when the Vulkan
memory type selected for the buffer-backed heap cannot hold a writable private
2D image. It retains the logical range checks, heap lifetime and hazard ID.
The extra backing can consume more device memory. It cannot reproduce byte
aliasing between overlapping heap objects. Compatible images keep their normal
placement. The tests cover the two usages, compatible types, dedicated-only
requirements, range overflow and alignment.

## Build on macOS

Use a full Git clone with the v0.9 commit available. The tested environment
used Xcode, Android platform 37, build tools 37.0.0, NDK 28.2.13676358,
JDK 21, CMake, Ninja, Go, Python 3 and Rust nightly. See the [GPU build
instructions](../../gpu/README.md) for the SDK prerequisites. Set
`ANDROID_HOME`, `ANDROID_NDK`, and `JAVA_HOME` for the local installation.

```sh
git fetch https://github.com/tiann/iDroid.git tag v0.9
export RUSTUP_TOOLCHAIN=nightly-2026-11-03
rustup target add aarch64-linux-android --toolchain "$RUSTUP_TOOLCHAIN"
export RVG_COMMITTED_METALLIBS=1
scripts/gpu-sources.sh reims-vgpu metal2vulkan
scripts/build-audio.sh
scripts/build-dns.sh
scripts/build-gpu.sh bundle
scripts/build-gpu.sh lib host
scripts/build-pad.py
adb install --no-incremental -r build/apk/PadDesk.apk
```

This installs `dev.paddesk.app` using the system Vulkan driver. The local
debug key in `build/debug.keystore` signs subsequent updates. Keep the key
private and preserve it when cleaning the build directory. Use a matching
signing key and an equal or greater `VERSION_CODE` for an in-place update.
The official app uses a separate sandbox. The APK contains no Apple
firmware and installation alone does not copy another app's data.
Use the built-in setup for a new installation. This configuration targets
macOS graphics and omits the optional camera, iOS installer and location helpers.

## Checks

```sh
(cd work/src/metal2vulkan && cargo test -p metal2vulkan-runtime --lib -- private_target_tests tests::heap::)
adb shell run-as dev.paddesk.app grep -E 'HeapTexture|degradation counts' files/mac/gpu-host.log
```

Inspect the periodic counts for `command-buffers-failed-invalid-resource`
and `decode-refused`. The upstream source audit
`tests::one_path::the_product_sources_take_one_path_for_every_device`
has existing findings described in [gpu/README.md](../../gpu/README.md).

## Build 8 device results and remaining issue

This build also adapts [cao5555's Mali workarounds](https://github.com/tiann/iDroid/pull/2258)
to ARM proprietary driver `0x0e000000` only. The optional storage usage for
supported optimal color images is the same for both the heap requirements
query and image creation. The second change keeps cache maintenance for
declared Shared heaps allocated by the runtime. A driver ID and version
match can cover other devices with that driver. Only the Pad 9 Pro Max was
tested here. The original changes alone left the heap allocation failures
reproducible.

Record a 3:2 landscape clip at 1440 × 960 with the default wallpaper and
light appearance. Alternate Finder and System Settings four times, leaving
both windows stationary. Review the clip visually and run the helper with
Python, NumPy and FFmpeg installed.

```sh
python3 tools/paddesk/check-bars.py before-switch.mp4 after-switch.mp4
```

The helper scales to 720 × 480 grayscale. It counts frames with a horizontal
or vertical run of over 40 pixels below luma 9 in rows 18–419. A second
counter detects at least 13 dark pixels in one column in rows 18–34.
These are heuristics specific to the test scene. Window borders, shadows
and dark content can trigger them, especially while dragging a window.
Frame counts reflect the clips recorded by Android. They measure neither
frame rate nor the incidence of all possible flicker.

| Focus switch clip | Recorded frames | Long run | Below menu |
| --- | ---: | ---: | ---: |
| Original v0.9 | 38 | 38 | 38 |
| PadDesk build 8 | 137 | 0 | 0 |

Finder sidebar text, toolbar glyphs and menu extras were visible. The
periodic GPU log showed no invalid-resource command buffer failures or
decode refusals in the build 8 run. The runtime library tests had 321
passes, two ignored subprocess helpers and the existing source audit
failure. Its findings matched the unmodified patch series.

**Open issue.** Close System Settings, select Applications in Finder,
wait for icons, then switch to Desktop and back and scroll the icon
grid. Thin dark stripes can persist in the wallpaper beside or above
the window. One affected build 8 recording had a stripe below the menu
in all 156 frames. A separate trial disabling the render-area hint alone
on top of the heap fix produced larger stripes and was discarded.

## Safari page goes black in a large window

On build 14 the Safari toolbar, desktop and a few controls were still
visible while a solid black rectangle covered most of a sign-in page.
The window occupied the full width of a 2560 × 1706 desktop. Moving it
by the toolbar moved the rectangle too. Dragging the top left corner
inward until the window was about three quarters of the desktop width
restored the page. Moving it back to the centre preserved the result.
This keeps the tab and any in-progress sign-in open.

An area average at 140 × 94 gave 65% of the full screen below luma 9
before resizing and less than 0.1% afterwards. This measure is specific
to a light page. The GPU host reported cached surfaces with 64-byte
linear row alignment. The logs showed neither a WebKit GPU abort nor an
invalid-resource or decode rejection at the time.

This is a recovery procedure. A resize changes the backing size and
triggers a repaint. To separate the two, test the
[local repaint fixture](surface-cache-alignment.md) at full width, after
a small resize, after reducing width to 75%, and again at full width.
Use test content for recordings and keep sign-in pages out of traces.

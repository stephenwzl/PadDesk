# PadDesk on Xiaomi Pad 9 Pro Max

For the current kernel and macOS 27.3 see [PadDesk 38](../paddesk-27.3.md).
The original graphics tests used Android 17, XRing O3, Mali-G2-Ultra-NX MC16, system Vulkan driver
`0x0e000000`, and a macOS 27.2.1 installation prepared with iDroid v0.9.
The guest display was 2560 × 1706. The app and GPU sources start at
[tiann/iDroid f3c5dd0](https://github.com/tiann/iDroid/commit/f3c5dd0c3fb0eed37f34fb63c235c0f555302ab0).
On this installation the kernel at that revision stalled at a black screen
with a pointer. Those builds used a v0.9 kernel. Current builds stage the
kernel directly from the checkout alongside the app and display relay.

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

The tested environment
used Xcode, Android platform 37, build tools 37.0.0, NDK 28.2.13676358,
JDK 21, CMake, Ninja, Go, Python 3 and Rust nightly. See the [GPU build
instructions](../../gpu/README.md) for the SDK prerequisites. Set
`ANDROID_HOME`, `ANDROID_NDK`, and `JAVA_HOME` for the local installation.

```sh
export RUSTUP_TOOLCHAIN=nightly-2026-11-03
rustup target add aarch64-linux-android --toolchain "$RUSTUP_TOOLCHAIN"
export RVG_COMMITTED_METALLIBS=1
scripts/gpu-sources.sh reims-vgpu metal2vulkan
scripts/build-audio.sh
scripts/build-dns.sh
scripts/build-location.sh
scripts/build-installer.sh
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
macOS graphics and omits the optional camera and location helpers.
The installer build also produces the macOS input bridge.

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

## Full-width Safari repaints

On build 14 a large sign-in page went black except for a few controls.
Moving the window moved the black rectangle with it. Shrinking the
window repainted the page. The same fault reproduced with a local
[light page](../../gpu/tests/fixtures/pad-repaint.html) that alternates
colours, scroll position and composited layers.

### Why a full surface pool matters

The GPU host advertises cached surfaces with 64-byte linear row
alignment on this tablet. An IOSurface whose pages fit in the shared
memfd can use a cached surface block. Under pressure or fragmentation
v0.9 allocates individual backing files. The host declines the three-input
copy request, leaving WebKit and WindowServer with independent copies.
The [row alignment fix](surface-cache-alignment.md) handles the other
case where the pages fit but the stride requires cached sharing.

Build 16 on PadDesk macOS keeps the 1024 MiB memfd and registers a
second 4096 MiB sparse range on the same GPU memory map. The file is
unlinked before use. Its size is a limit on logical addresses, with
storage allocated on demand. An allocation stays entirely in one file.
Clients receive the same backing descriptors from the host and use
logical offsets for GPU commands. The same cache, CPU lock, queue ordering
and release protocol cover both ranges. The allocator waits for GPU
release and discards pages before reuse. Failed releases leave the range
reserved. If both ranges lack room, or a device lacks support for the
second range, individual backing files can still be used. The kernel
logs the first such miss per process when the shared spill is enabled.

### Screen saver on the test device

The original automatic Golden Gate Sunset screen saver retained batches
of 14 decoded 3840 × 2160 surfaces per loop, each 27,901,952 bytes.
One session reached 793 such files outside the initial memfd, with
mappings in both WallpaperAerialsExtension and VTDecoderXPCService.
Use **System Settings → Wallpaper → Screen Saver → Custom → Monterey**
to avoid that workload on this device. It preserves the desktop image
and existing timers. This is a per-user preference. The APK keeps
the original video and decoder available. Switching back to Automatic
can reproduce the decoder retention.

### Repaint regression

Run the allocator checks, serve the fixtures locally, and open
`http://127.0.0.1:43861/pad-repaint.html` in guest Safari. Use the
full desktop width with two tabs, toolbar, menu bar and Dock visible.
Keep only test data in clips.

```sh
c++ -std=c++17 -Wall -Wextra -Werror tools/paddesk/check-surface-store.cpp -o /tmp/check-surface-store
/tmp/check-surface-store
adb reverse --no-rebind tcp:43861 tcp:43861
python3 -m http.server 43861 --bind 127.0.0.1 --directory gpu/tests/fixtures
```

To force overflow without playing a video, temporarily set the two lines
`--surface-ram` and `128` in the debug app's `files/mac/gpu-host.args`.
Preserve any existing flags. Restart PadDesk. Confirm the first cached
spill import in `files/mac/gpu-host.log`. Check the card, page margins
and button for at least one 20.4 second cycle. Revisit the tab after an
app switch. Restore the original flags, restart and repeat. Stop the
server and remove the temporary reverse with
`adb reverse --remove tcp:43861`.

Use FFmpeg and NumPy on 1440 × 960 Android screen recordings.

```sh
python3 tools/paddesk/check-repaint.py before.mp4 after.mp4
```

The test counts frames in which more than 1% or 50% of the cropped
light page is near black. It also checks for blue controls and counts
large changes in the yellow area. Results depend on the fixture and
window geometry. Recorded frame counts vary with screen updates.

| Full-width Safari | Frames | >1% black | >50% black | Blue control missing | Colour changes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Build 14, 1024 MiB after Aerial playback | 336 | 289 | 99 | 135 | 15 |
| Build 14, 128 MiB | 867 | 312 | 229 | 593 | 14 |
| Build 15, 128 MiB after Aerial playback | 344 | 0 | 0 | 0 | 27 |
| Build 16, 128 MiB | 402 | 0 | 0 | 0 | 31 |
| Build 16, 1024 MiB after restart | 457 | 0 | 0 | 0 | 31 |

At 128 MiB on build 16, WebKit GPU, Safari and WindowServer all
mapped the shared spill file. One 17,498,112-byte surface remained
reserved after a GPU timeout. The full-width sign-in form rendered
again across tab switches and Android background/resume. These checks
cover display up to the form. Credentials were never submitted.
On one 1024 MiB cold start the guest stalled before the login window.
Restarting PadDesk with the same settings reached the desktop.
The cause of that startup stall is still open.

## Partial repaints on r56p0 (build 25)

In the light Finder Applications list, fast scrolling left black rectangles
under toolbar controls and along window edges. Two temporary readbacks in
the same GPU command buffer sampled a 240-pixel strip on row 892 before and
after the display copy. Of 429 paired samples, 329 had 240 dark pixels in
both images and 100 had none in either. The affected pixels were already
zero in the composited IOSurface. Both alternating surfaces were affected.

The symptoms fit lost attachment contents in partially repainted tiles.
A full render area, disabling image compression, and moving loads into a
separate subpass all reproduced the issue. A related
[upstream investigation](https://github.com/tiann/iDroid/pull/3204)
suggested trying dynamic rendering on another driver. Here the device
offers accelerated coherent colour reads through `VK_EXT_shader_tile_image`.
Build 25 uses those reads with dynamic rendering on ARM proprietary
`0x0e000000` even though the feedback loop is unavailable. Other texture
reads of a live attachment use the existing shadow copy. The runtime
keeps render pass objects on this driver if the extension, feature or
coherent acceleration is missing.

An intermediate build using ordinary command pool resets reached 35,459
mappings in the GPU process, including 14,936 Scudo secondary mappings,
after one short scroll recording. Longer tests of dynamic rendering
exhausted mappings. Build 25 requests `RELEASE_RESOURCES` when resetting
completed pools on this path. Command buffers and hazard tables remain
reusable. Sample `/proc/<gpu-pid>/maps` as the app user during a long
recording and check the GPU PID and device log as well as the pixels.

### Finder regression

Use the 3408 × 2272 landscape panel, the light appearance, the same
desktop background and Finder in list view with Applications selected.
The window should span approximately (470, 265) to (2915, 1425) in
Android pixels. Keep other windows behind Finder. Record only test data.
Run the following on the host with FFmpeg and NumPy installed.

```sh
adb shell screenrecord --size 1440x960 --bit-rate 12M --time-limit 82 /data/local/tmp/pad-finder.mp4 &
recorder=$!
sleep 1
adb shell 'for i in $(seq 1 38); do
    input swipe 1940 1190 1940 510 440
    sleep .4
    input swipe 1940 550 1940 1180 440
    sleep .4
done'
wait "$recorder"
adb pull /data/local/tmp/pad-finder.mp4 && adb shell rm /data/local/tmp/pad-finder.mp4
python3 tools/paddesk/check-finder.py pad-finder.mp4
```

The detector samples the four corners and centre of 5 × 5 squares near
the window and wallpaper above the Dock. A frame fails above 150 matches
with every sample below 9 on the 8-bit grey scale. It also requires a
light list in at least 95% of frames and 20 or more changes in the text
column. This threshold targets the observed bars in this layout. Short
or thin glitches, other window positions and dark content need separate
checks.

| Finder recording | Frames | Text changes | Frames with black regions |
| --- | ---: | ---: | ---: |
| Build 24, first clip | 415 | 343 | 207 |
| Build 24, second clip | 405 | 335 | 317 |
| Build 25, 38 scroll pairs | 3678 | 3178 | 0 |

On build 25 the GPU host kept its PID. During the Finder recording the
one-second samples showed 3,923–4,112 mappings and at most 260 Scudo
secondary mappings. A static 30-frame recording of a clean Finder frame
failed the motion check as expected. The frame counts describe these
clips on this tablet. They depend on encoder timing and screen updates.

The Safari repaint fixture above ran at full window width with two tabs.
On build 25 it had 393 frames in the automatic cycle and 407 and 503
frames in two tab switching clips. All three had zero frames over 1%
black. The first switch to each tab briefly showed a white content area
(3 and 2 recorded frames, about 65 and 34 ms). The next 20 switches
had zero such frames. The cause of the white transition remains open.
`check-repaint.py` reports it separately when over 99.5% of the cropped
page has every RGB channel above 240.

The focused runtime floor and driver suites passed 56 tests. The full
host runtime library suite passed 322 with two ignored. The source
policy check `the_product_sources_take_one_path_for_every_device`
failed on the same 11 existing driver and environment references as
build 24. The device test code also compiled with `--cfg m2v_gpu`.

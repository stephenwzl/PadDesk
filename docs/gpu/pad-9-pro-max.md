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

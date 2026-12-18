#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build PadDesk alongside the original app. Keep upstream sources intact."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = "dev.paddesk.app"
LABEL = "PadDesk"
# The macOS volume prepared by v0.9 reaches login with this kernel.
KERNEL = "aece28c4397b62867bc1e15aee2493803c16ffad"
REPO = "stephenwzl/PadDesk"


def replace(path, old, new):
    contents = path.read_text()
    if old not in contents:
        raise RuntimeError(f"Expected {old!r} in {path.name}")
    path.write_text(contents.replace(old, new))


def prepare(stage):
    app = stage / "app"
    shutil.copytree(ROOT / "app", app)
    # Build the pinned kernel and the APK in isolation. Reuse the locally
    # built GPU and guest payloads and keep the signing key across upgrades.
    host = ROOT / "build/gpu/host/bin/gpu-host"
    if host.is_file() and b"--surface-spill\0" not in host.read_bytes():
        raise RuntimeError("Rebuild the PadDesk GPU host with scripts/build-gpu.sh host")
    archive = subprocess.check_output(
        ["git", "archive", KERNEL, "CMakeLists.txt", "kernel", "scripts/build.sh"],
        cwd=ROOT,
    )
    subprocess.run(["tar", "-xf", "-", "-C", stage], input=archive, check=True)
    overlays = ROOT / "tools/paddesk"
    for patch in ("cli-kernel.patch", "surfaces.patch", "vm-reclaim.patch",
                  "null-path.patch", "volume-path.patch", "mmap-tail.patch",
                  "disk-media.patch", "vm-wrap.patch", "pty.patch", "exit-status.patch"):
        subprocess.run(["patch", "-p1", "--batch", "-i", overlays / patch],
                       cwd=stage, check=True)
    shutil.copy2(ROOT / "kernel/surface_store.h", stage / "kernel")
    for name in ("pty.h", "host_fd.h", "trace_fd.cpp"):
        shutil.copy2(ROOT / "kernel" / name, stage / "kernel")
    replace(stage / "CMakeLists.txt", "  kernel/main.cpp",
            "  kernel/main.cpp\n  kernel/trace_fd.cpp")
    replace(stage / "CMakeLists.txt", "target_link_options(ikernel PRIVATE -static)",
            "target_link_options(ikernel PRIVATE -static -Wl,--wrap=__open_2)")
    for name in ("pad_sandbox.h", "pad_sandbox.cpp", "pad_script.h"):
        shutil.copy2(overlays / name, stage / "kernel" / name)
    replace(stage / "CMakeLists.txt", "  kernel/proc.cpp",
            "  kernel/proc.cpp\n  kernel/pad_sandbox.cpp")
    # The v0.9 loader enters a new image in-process for execve and posix_spawn.
    proc = stage / "kernel/proc.cpp"
    shutil.copy2(ROOT / "tools/paddesk/exec_pipes.h", proc.parent)
    replace(proc, '#include "proc.h"', '#include "proc.h"\n#include "exec_pipes.h"')
    hook = "  trap::necp_reset(trap::NecpReset::Exec);"
    if proc.read_text().count(hook) != 2:
        raise RuntimeError("Expected both exec paths in the pinned kernel")
    replace(proc, hook, hook + "\n  close_exec_pipes();")
    for name in ("build-apk.sh", "build-fwprep.sh"):
        shutil.copy2(ROOT / "scripts" / name, stage / "scripts" / name)
    for name in ("LICENSE", "tools/fwprep"):
        (stage / name).parent.mkdir(exist_ok=True)
        (stage / name).symlink_to(ROOT / name)
    build = stage / "build"
    build.mkdir()
    for path in (ROOT / "build").iterdir():
        if path.name in ("gpu", "camera") or path.name.startswith("guest-"):
            (build / path.name).symlink_to(path)
    if (ROOT / "build/debug.keystore").is_file():
        shutil.copy2(ROOT / "build/debug.keystore", build / "debug.keystore")
    # The relay and the app JNI share the current display protocol. The
    # pinned kernel has no dependency on their header.
    for name in ("kernel/display_link.h", "tools/display-relay.c"):
        shutil.copy2(ROOT / name, stage / name)
    replace(stage / "kernel/display_link.h", '"idroid-display"', '"paddesk-display"')
    replace(app / "jni/display.c", "Java_dev_idroid_panel_", "Java_dev_paddesk_app_")
    for path in [*app.rglob("*.java"), *app.rglob("*.xml")]:
        text = path.read_text()
        text = text.replace("dev.idroid.panel", PACKAGE)
        if path.name in ("AndroidManifest.xml", "strings.xml"):
            text = "".join(
                line if 'name="about_trademark"' in line else line.replace("iDroid", LABEL)
                for line in text.splitlines(keepends=True)
            )
        path.write_text(text)
    src = app / "src/dev/idroid/panel"
    replace(src / "Gpu.java", "cmd.addAll(hostFlags(home));",
            'if (device == Device.MAC) Collections.addAll(cmd, "--surface-spill", "4096");\n'
            '                cmd.addAll(hostFlags(home));')
    replace(src / "UpdateSite.java", '"tiann/iDroid"', f'"{REPO}"')
    # Official updates cannot be installed over a differently signed build.
    for name in ("MainActivity.java", "SetupActivity.java"):
        replace(src / name, "UpdateCheck.onLaunch(this);", "")
    settings = src / "SettingsActivity.java"
    replace(settings, 'label(head, "iDroid",', 'label(head, "PadDesk",')
    text = settings.read_text()
    start = text.index("        LinearLayout g = group(null);\n        updateDetail = row(g,")
    end = text.index("        row(g, getString(R.string.about_source)", start)
    settings.write_text(text[:start] + "        LinearLayout g = group(null);\n" + text[end:])
    shutil.copy2(ROOT / "tools/paddesk/BootAnimation.java", src / "BootAnimation.java")
    for kind in ("foreground", "monochrome"):
        shutil.copy2(ROOT / "tools/paddesk/mark.xml", app / f"res/drawable/ic_launcher_{kind}.xml")


def main():
    (ROOT / "build").mkdir(exist_ok=True)
    (ROOT / "work").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "work") as tmp:
        stage = Path(tmp)
        prepare(stage)
        env = dict(os.environ)
        env.setdefault("VERSION_NAME", "PadDesk-" + subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, text=True).strip())
        env.setdefault("VERSION_CODE", "25")
        subprocess.run(["scripts/build.sh"], cwd=stage, env=env, check=True)
        subprocess.run(["scripts/build-apk.sh"], cwd=stage, env=env, check=True)
        key = ROOT / "build/debug.keystore"
        if not key.exists():
            (stage / "build/debug.keystore").rename(key)
            key.chmod(0o600)
        path = ROOT / "build/apk/PadDesk.apk"
        path.parent.mkdir(exist_ok=True)
        (stage / "build/apk/idroid.apk").replace(path)
    print(path)


if __name__ == "__main__":
    main()

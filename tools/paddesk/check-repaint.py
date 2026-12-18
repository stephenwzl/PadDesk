#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure PadDesk's full-width pad-repaint.html fixture in 1440x960 clips."""
import argparse
from subprocess import PIPE, Popen

import numpy as np


def check(path):
    # Clip away the menu, tabs, scrollbars and Dock. Keep the card, button and gutters.
    command = [
        "ffmpeg", "-loglevel", "error", "-i", path, "-map", "0:v:0",
        "-vf", "crop=1332:632:54:164,scale=333:158:flags=area,format=rgb24,setpts=N/(30*TB)",
        "-enc_time_base", "1:30", "-fps_mode", "passthrough", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ]
    last = None
    frames = dark_frames = mostly_dark = white_frames = missing_blue = changes = 0
    with Popen(command, stdout=PIPE) as video:
        while True:
            raw = video.stdout.read(333 * 158 * 3)
            if not raw:
                break
            rgb = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
            r, g, b = rgb.T
            dark = (rgb.max(axis=1) < 9).mean()
            dark_frames += int(dark > .01)
            mostly_dark += int(dark > .50)
            # A blank tab transition can have the same missing button as a black page.
            white_frames += int((rgb.min(axis=1) > 240).mean() > .995)
            missing_blue += int(((b > 170) & (r < 120) & (g < 160)).sum() < 4)
            yellow = ((r > 230) & (g > 205) & (b < 224)).mean()
            if last is not None:
                changes += int(abs(yellow - last) > .05)
            last = yellow
            frames += 1
    if video.returncode or not frames:
        raise SystemExit(f"Could not read {path}")
    print(f"{path}  frames={frames}  dark_1pct={dark_frames}  dark_50pct={mostly_dark}"
          f"  white={white_frames}  no_blue={missing_blue}  color_changes={changes}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("clips", nargs="+", help="local Android screen recordings")
    for clip in parser.parse_args().clips:
        check(clip)

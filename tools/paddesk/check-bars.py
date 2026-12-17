#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Screen for dark bars in the two 3:2 landscape PadDesk reproduction clips."""
import argparse
from subprocess import PIPE, Popen

import numpy as np


def longest(mask):
    columns = np.arange(mask.shape[1])
    clear = np.maximum.accumulate(np.where(mask, -1, columns), axis=1)
    return (columns - clear).max()


def check(path):
    command = [
        "ffmpeg", "-loglevel", "error", "-i", path, "-map", "0:v:0",
        "-vf", "scale=720:480,setpts=N/(30*TB)", "-fps_mode", "passthrough",
        "-pix_fmt", "gray", "-f", "rawvideo", "-",
    ]
    frames = long_bars = top_marks = 0
    with Popen(command, stdout=PIPE) as video:
        while True:
            raw = video.stdout.read(720 * 480)
            if not raw:
                break
            dark = np.frombuffer(raw, dtype=np.uint8).reshape(480, 720) < 9
            body = dark[18:420]
            long_bars += int(max(longest(body), longest(body.T)) > 40)
            top_marks += int((dark[18:35].sum(axis=0) > 12).any())
            frames += 1
    if video.returncode or not frames:
        raise SystemExit(f"Could not read {path}")
    print(f"{path}  frames={frames}  long_bars={long_bars}  below_menu={top_marks}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("clips", nargs="+", help="local Android screen recordings")
    for clip in parser.parse_args().clips:
        check(clip)

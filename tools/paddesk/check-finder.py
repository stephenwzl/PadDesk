#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Detect transient black tiles in the PadDesk Finder scrolling fixture."""
import argparse
from subprocess import PIPE, Popen

import numpy as np


def check(path):
    command = [
        "ffmpeg", "-loglevel", "error", "-i", path, "-map", "0:v:0",
        "-vf", "scale=1440:960,setpts=N/(30*TB)", "-enc_time_base", "1:30",
        "-fps_mode", "passthrough", "-pix_fmt", "gray", "-f", "rawvideo", "-",
    ]
    frames = bad = changes = light = 0
    worst = (0, 0)
    last = None
    with Popen(command, stdout=PIPE) as video:
        while True:
            raw = video.stdout.read(1440 * 960)
            if not raw:
                break
            if len(raw) != 1440 * 960:
                raise SystemExit(f"Incomplete frame in {path}")
            gray = np.frombuffer(raw, dtype=np.uint8).reshape(960, 1440)
            # Remove text and thin edges. The shortest observed bar is 6 px thick.
            dark = gray < 9
            tile = (dark[:-4, :-4] & dark[4:, :-4] & dark[:-4, 4:]
                    & dark[4:, 4:] & dark[2:-2, 2:-2])
            body = tile[34:588]
            count = int(body.sum())
            bad += count > 150
            if count > worst[0]:
                worst = count, frames
            # Require both the light list background and moving text.
            light += int((gray[206:580:8, 432:1190:8] > 220).mean() >= 0.75)
            ink = gray[206:580, 432:724] < 128
            if last is not None:
                changes += int(np.count_nonzero(last ^ ink) > 400)
            last = ink
            frames += 1
    if video.returncode or not frames:
        raise SystemExit(f"Could not read {path}")
    print(f"{path}  frames={frames}  changed={changes}  light={light}  affected={bad}"
          f"  max_pixels={worst[0]}  frame={worst[1]}")
    return changes >= 20 and light >= frames * .95 and not bad


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("clips", nargs="+", help="1440x960 Android screen recordings")
    results = [check(clip) for clip in parser.parse_args().clips]
    raise SystemExit(0 if all(results) else 1)

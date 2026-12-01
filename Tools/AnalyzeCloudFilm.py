"""Check an ascent film for flashes and pops: frame-to-frame change in a fixed-camera sequence.

    python Tools/AnalyzeCloudFilm.py Saved/CloudTraverse [--csv out.csv]

Reads flight_NNN.png written by StarProject.Atmosphere.BasinTraverse with -CloudFilm (one frame
every two simulation frames along the scripted ground-to-1100 km ascent; altitude per frame is
in timings.csv of the same run). For each consecutive pair it reports the change in mean
luminance and the mean absolute per-pixel change, both in 8-bit units. A flash or a hard
representation switch shows up as an isolated spike far above its neighbours; smooth motion
through the cloud layer shows up as a broad, low hump. Needs numpy and Pillow.
"""
import argparse
import csv
from pathlib import Path

import numpy as np
from PIL import Image


def luminance(path):
    a = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    return a[..., 0] * .2126 + a[..., 1] * .7152 + a[..., 2] * .0722


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder")
    ap.add_argument("--csv")
    args = ap.parse_args()
    frames = sorted(Path(args.folder).glob("flight_*.png"))
    if len(frames) < 3:
        raise SystemExit(f"need at least 3 frames in {args.folder}")
    rows, previous = [], None
    for f in frames:
        y = luminance(f)
        if previous is not None:
            rows.append((f.stem, float(y.mean() - previous.mean()), float(np.abs(y - previous).mean())))
        previous = y
    steps = np.array([r[2] for r in rows])
    median = float(np.median(steps))
    spikes = [r for r in rows if r[2] > max(6. * median, 4.)]
    print(f"{len(frames)} frames; per-pixel change median {median:.2f}, p95 {np.percentile(steps, 95):.2f}, "
          f"max {steps.max():.2f} at {rows[int(steps.argmax())][0]}")
    print(f"isolated spikes (> 6x median and > 4/255): {len(spikes)}")
    for name, dmean, dabs in spikes:
        print(f"  {name}: mean {dmean:+.2f}, per-pixel {dabs:.2f}")
    if args.csv:
        with open(args.csv, "w", newline="") as fh:
            w = csv.writer(fh)
            w.writerow(["frame", "delta_mean", "mean_abs_delta"])
            w.writerows(rows)


if __name__ == "__main__":
    main()

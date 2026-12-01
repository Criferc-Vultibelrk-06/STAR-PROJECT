"""Compare stock and enabled native terrain at visible points projected by FixedViews."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probes", type=Path, help="V1-NativeProbes.csv from the captured camera")
    parser.add_argument("--images", type=Path, help="Directory of matching 1280x720 V1 captures")
    args = parser.parse_args()
    directory = args.images or args.probes.parent
    rgb = [np.asarray(Image.open(directory / f"V1-{condition}-0.png").convert("RGB"), dtype=float)
           for condition in ("Base", "Group")]
    if rgb[0].shape != (720,1280,3) or rgb[1].shape != rgb[0].shape:
        raise ValueError("Use matched 1280x720 V1 captures")
    samples = {"Cell": [], "Surrounding": []}
    with args.probes.open(encoding="utf-8-sig") as stream:
        for row in csv.DictReader(stream):
            x, y = int(row["X"]), int(row["Y"])
            left, right = [im[y-2:y+3,x-2:x+3].mean(axis=(0,1)) for im in rgb]
            samples[row["Region"]].append(right - left)
    if any(len(values) < 20 for values in samples.values()):
        raise ValueError("Insufficient visible points")
    shift = np.median(samples["Surrounding"], axis=0)
    # Camera exposure can change slightly when a large object is added. Remove the
    # global shift observed on the surrounding ground and report both distributions.
    results = {"exposure_control_median_RGB_255": shift.tolist()}
    for region, values in samples.items():
        residual = np.max(np.abs(np.array(values) - shift),axis=1)
        results[region] = {"points": len(values), "median": float(np.median(residual)),
                           "p95": float(np.percentile(residual,95)), "max": float(np.max(residual))}
    results["pass"] = (results["Cell"]["median"] <= results["Surrounding"]["median"] + 3 and
                       results["Cell"]["p95"] <= results["Surrounding"]["p95"] + 6)
    (directory / "V1-NativeComparison.json").write_text(json.dumps(results,indent=2), encoding="utf-8")
    print(json.dumps(results,indent=2))
    return 0 if results["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())


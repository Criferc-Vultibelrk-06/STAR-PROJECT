"""Summarize a completed TerrainLab.Meridian.StreamingFlight evidence directory."""
import argparse
import csv
import json
import math
from collections import Counter
from pathlib import Path
from statistics import median


def distribution(values):
    samples = sorted(map(float, values))
    if not samples:
        return {}
    def percentile(fraction):
        return round(samples[math.ceil(fraction * len(samples)) - 1], 3)
    return {"median": round(median(samples), 3), "p95": percentile(.95),
            "p99": percentile(.99), "max": round(samples[-1], 3)}


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def summarize(directory):
    files = list(directory.rglob("frames.csv"))
    if len(files) != 1:
        raise ValueError(f"Expected exactly one frames.csv; found {len(files)}")
    frames = read_csv(files[0])
    events = read_csv(files[0].with_name("events.csv"))
    failures = []
    report = json.loads((directory / "Report" / "index.json").read_text(encoding="utf-8-sig"))
    completed = [r for r in report["tests"] if r["fullTestPath"] == "TerrainLab.Meridian.StreamingFlight"]
    if len(completed) != 1 or completed[0]["state"] != "Success" or completed[0]["errors"]:
        failures.append("Native automation did not pass the streaming flight")
    counts = [0, 1, 3, 3, 1, 0]
    if len(frames) != 6624:
        failures.append("Expected 6624 flight frame samples")
    for run, count in enumerate(counts):
        trip = [r for r in frames if int(r["Pass"]) == run]
        if [int(r["Frame"]) for r in trip] != list(range(1104)) or any(int(r["Limit"]) != count for r in trip):
            failures.append(f"Pass {run} has missing or out-of-order frames or an incorrect group limit")
        if trip and (int(trip[-1]["Resident"]) or int(trip[-1]["Pending"])):
            failures.append(f"Pass {run} did not release every region")
        for group in range(count):
            pipeline = Counter(r["Event"] for r in events if int(r["Pass"]) == run and int(r["Group"]) == group)
            for stage in ["request", "read_decode", "install", "request_to_ready", "detach", "unload"]:
                if pipeline[stage] != 2:
                    failures.append(f"Pass {run}, group {group} has {pipeline[stage]} {stage} events; expected two")
    result = {"data": str(files[0].parent.relative_to(directory)), "failures": failures, "cases": {}}
    for count in (0, 1, 3):
        rows = [r for r in frames if int(r["Limit"]) == count]
        if not rows:
            failures.append(f"Missing {count}-group flight")
            continue
        window = [r for r in rows if r["Common"] == "1"]
        if len(window) != 160:
            failures.append(f"{count}-group flight has {len(window)} common-view frames; expected 160")
        # Compare the same final 16 frames at rest across every configuration. The
        # entire 40-frame window stays in the report to expose installs that ran late.
        steady = [r for r in window if int(r["Frame"]) % 552 >= 320 and
                  int(r["Pending"]) == 0 and int(r["Resident"]) == count]
        if len(steady) != 64:
            failures.append(f"{count}-group flight has {len(steady)} matched fully resident frames; expected 64")
        warm_in_window = sum(int(r["Pending"]) != 0 or int(r["Resident"]) != count for r in window)
        actions = [r for r in events if int(r["Limit"]) == count]
        if count == 0 and actions:
            failures.append("Zero-region control performed streaming work")
        worst = max(rows, key=lambda r: float(r["Milliseconds"]))
        worst_events = [r for r in actions if r["Pass"] == worst["Pass"] and r["Frame"] == worst["Frame"]]
        install_frames = {(r["Pass"], r["Frame"]) for r in actions if r["Event"] == "install"}
        case = {
            "frames": len(rows), "flight_ms": distribution(r["Milliseconds"] for r in rows),
            "frames_over_ms": {limit: sum(float(r["Milliseconds"]) > limit for r in rows) for limit in [50, 100, 250]},
            "common_window_frames": len(window), "common_window_staging_frames": warm_in_window,
            "common_window_ms": distribution(r["Milliseconds"] for r in window),
            "common_window_draw_calls": distribution(r["DrawCalls"] for r in window),
            "common_frames": len(steady), "common_ms": distribution(r["Milliseconds"] for r in steady),
            "common_draw_calls": distribution(r["DrawCalls"] for r in steady),
            "peak_geometry_mib": round(max(int(r["GeometryBytes"]) for r in rows) / 1024**2, 2),
            "peak_submitted_triangles": max(int(r["Triangles"]) for r in rows),
            "peak_resident_rocks": max(int(r["Rocks"]) for r in rows),
            "peak_process_mib": round(max(int(r["ProcessResidentBytes"]) for r in rows) / 1024**2, 1),
            "event_counts": dict(Counter(r["Event"] for r in actions)),
            "event_ms": {event: distribution(r["Milliseconds"] for r in actions if r["Event"] == event)
                         for event in sorted({r["Event"] for r in actions} - {"request"})},
            "install_frame_ms": distribution(r["Milliseconds"] for r in rows if (r["Pass"], r["Frame"]) in install_frames),
            "worst_frame": {"pass": int(worst["Pass"]), "frame": int(worst["Frame"]), "resident": int(worst["Resident"]),
                            "pending": int(worst["Pending"]), "events": dict(Counter(r["Event"] for r in worst_events))}
        }
        result["cases"][str(count)] = case
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence_directory", type=Path)
    folder = parser.parse_args().evidence_directory.resolve()
    summary = summarize(folder)
    destination = folder / "streaming-summary.json"
    destination.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(destination)
    for message in summary["failures"]:
        print(message)
    raise SystemExit(bool(summary["failures"]))

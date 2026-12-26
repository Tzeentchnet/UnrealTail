"""Compare full and interleaved -CaptureTailfinColumns runs at 1920x1080."""
import argparse
import re
from pathlib import Path
from statistics import median

from verify_tailfin_frames import check


def read_run(path, interleave):
    lines = path.read_text(encoding="utf-8-sig", errors="replace").splitlines()
    check(not any("Error:" in line for line in lines), f"No engine errors in {path.name}")
    shots = {}
    views = []
    passes = []
    folder = None
    for line in lines:
        if "TailfinView " in line:
            views.append(dict(pair.split("=", 1) for pair in line.partition("TailfinView ")[2].split()))
        shot = re.search(r'Tracing Screenshot "column_(\d+)"', line)
        if shot and views:
            shots[int(shot[1])] = views[-1]
        gpu = re.search(r"([\d.]+) ms \| Tailfin\.(\w+)", line)
        if gpu:
            passes.append((gpu[2], float(gpu[1])))
        if "Tailfin column audit complete in " in line:
            folder = Path(line.partition("Tailfin column audit complete in ")[2].strip())

    check(folder and list(shots) == [*range(31, 52), 70, 95], "Complete column capture")
    check([int(v["frame"]) for v in views] == list(range(1, len(views) + 1)), "One draw per frame")
    check(all(v["raw"] == "1421x799" and v["resolve"] == "1920x1080" for v in shots.values()),
          "Odd raw grid and 1920x1080 resolve (use -ForceRes)")
    check([name for name, ms in passes] == ["CloudRaymarch", "CloudResolve", "CloudComposite"] * 3,
          "Three steady GPU reports")
    print("Median raymarch and total Tailfin GPU ms",
          round(median(ms for name, ms in passes[::3]), 3),
          round(median(sum(ms for name, ms in passes[i:i + 3]) for i in range(0, 9, 3)), 3))

    def full(v):
        return v["marchWidth"] == v["raw"].split("x")[0]

    check(all(full(v) for v in views if v["valid"] == "0" or v["cut"] == "1"
              or float(v["flash"]) > 0.001 or float(v["contact"]) > 0.05),
          "Full grid without history, at cuts, in lightning and in nearby fog")
    check(all(shots[n]["yaw"] != shots[n - 1]["yaw"] and full(shots[n]) for n in range(41, 47)),
          "Full grid throughout turn")
    check(shots[50]["cut"] == "1" and shots[50]["valid"] == "0", "FOV cut rejects history")
    check(float(shots[70]["flash"]) > 0.001 and float(shots[95]["contact"]) > 0.05,
          "Strike and local cloud contact exercised")
    if interleave:
        steady = [v for v in views if v["valid"] == "1" and int(v["frame"]) <= int(shots[40]["frame"])]
        check(len(steady) >= 30 and {v["marchWidth"] for v in steady} == {"710", "711"}
              and all(int(v["marchWidth"]) == 711 - int(v["sample"]) % 2
                      for v in steady + [shots[n] for n in (47, 48, 49, 51)]),
              "Matched column parity during profiling, straight flight and after turn and cut")
    else:
        check(all(full(v) for v in views), "Reference always uses full width")
    return folder, shots


def compare_pixels(reference, packed):
    import numpy as np
    from PIL import Image

    check(reference.resolve() != packed.resolve(), "Separate screenshot directories")
    for start, end in [(31, 40), (41, 46), (47, 49), (50, 51), (70, 70), (95, 95)]:
        histogram = np.zeros(256, dtype=np.int64)
        previous = None
        temporal = []
        for frame in range(start, end + 1):
            name = f"column_{frame:03d}.png"
            a, b = [np.asarray(Image.open(folder / name).convert("RGB"), dtype=np.int16)
                    for folder in (reference, packed)]
            if a.shape != b.shape or a.shape != (1080, 1920, 3):
                raise SystemExit(f"Unexpected image dimensions for {name}")
            difference = a - b
            histogram += np.bincount(np.abs(difference).ravel(), minlength=256)
            if previous is not None:
                temporal.append(np.abs(difference - previous).mean())
            previous = difference
        mean = histogram @ np.arange(256) / histogram.sum()
        p95 = np.searchsorted(histogram.cumsum(), histogram.sum() * 0.95)
        print(f"Frames {start}-{end} absolute RGB difference, mean {mean:.3f}, p95 {p95}")
        if temporal:
            print(f"Mean absolute difference in frame-to-frame RGB changes {np.mean(temporal):.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("interleaved", type=Path)
    parser.add_argument("--pixels", action="store_true", help="Compare the PNGs using Pillow and NumPy")
    args = parser.parse_args()
    reference, full = read_run(args.reference, False)
    packed, alternating = read_run(args.interleaved, True)
    check(all(full[n][field] == alternating[n][field] for n in full
              for field in ("sample", "alt", "yaw", "roll", "fov", "cut", "flash", "contact")),
          "Matched views, weather and jitter indices")
    if args.pixels:
        compare_pixels(reference, packed)

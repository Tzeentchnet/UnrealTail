"""Check a UE log from -CaptureTailfinFrames -TailfinTraceViews."""
import re
import sys
from collections import defaultdict
from itertools import groupby
from pathlib import Path


def check(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {message}")
    print(f"PASS {message}")


def verify(path):
    lines = Path(path).read_text(encoding="utf-8-sig", errors="replace").splitlines()

    def fields(line, tag):
        return dict(field.split("=", 1) for field in line.partition(tag)[2].split())

    check(not any("Error:" in line for line in lines), "No engine errors")
    frames = defaultdict(dict)
    shots = {}
    for line in lines:
        shot = re.search(r'Tracing Screenshot "frame_(\d+)"', line)
        if shot and frames:
            shots[int(shot.group(1))] = frames[next(reversed(frames))]
        if "TailfinView " not in line:
            continue
        view = fields(line, "TailfinView ")
        frame = frames[int(view["frame"])]
        if view["key"] in frame:
            raise SystemExit(f"Duplicate composite at frame {view['frame']} for key {view['key']}")
        frame[view["key"]] = view

    check(frames and any("Tailfin frame audit complete" in line for line in lines), "Complete frame capture")
    check(list(frames) == list(range(1, max(frames) + 1)), "No missing frame numbers")
    # Older audit logs predate the optional alternating-column renderer.
    if "marchWidth" in next(iter(frames[1].values())):
        check(all(v["marchWidth"] == v["raw"].split("x")[0] for f in frames.values() for v in f.values()),
              "Below-threshold views keep every column")
    check(list(shots) == [30, *range(118, 124), 142, 158, 183, 203, 223], "All twelve screenshot requests captured")
    counts = [len(f) for f in frames.values()]
    split_start = counts.index(2) if 2 in counts else len(counts)
    check(0 < split_start < len(counts) and all(n == 1 for n in counts[:split_start])
          and all(n == 2 for n in counts[split_start:]), "One view before split, two thereafter")
    single = [next(iter(f.values())) for f in frames.values() if len(f) == 1]

    def phases(views, expected):
        def mode(view):
            if view["dense"] == "1":
                return "dense"
            return "full" if view["clouds"] == "1" else "clear"

        groups = [(name, list(group)) for name, group in groupby(views, mode)]
        key = views[0]["key"]
        check([name for name, group in groups] == expected, f"View {key} follows {expected}")
        for i, (name, group) in enumerate(groups):
            if name != "dense":
                continue
            check(all(v["clouds"] == "1" and v["sample"] == v["subpixel"] == v["valid"] == v["retained"] == "0"
                      for v in group), f"View {key} bypasses jitter and history in dense IMC")
            after = groups[i + 1][1]
            check([(v["valid"], v["sample"]) for v in after[:2]] == [("0", "0"), ("1", "1")]
                  and all(int(v["retained"]) > 0 for v in after),
                  f"View {key} restarts accumulation on IMC exit")
        return [group for name, group in groups]

    initial, cockpit, cloud, clear_sky = phases(single, ["clear", "dense", "full", "clear"])
    check(next(iter(shots[30].values())) in cockpit, "Cockpit shot uses the near march")
    check(cloud and all(int(v["cascades"]) > 0 and int(v["retained"]) > 0 for v in cloud),
          "Clouds allocate cascades and history")
    check(all(v["cascades"] == v["retained"] == "0" for v in initial + cockpit),
          "No cascade or history targets on startup or in the IMC cockpit")
    check(all(v["retained"] == "0" and v["cascades"] == cloud[0]["cascades"]
              for v in clear_sky), "Clear releases history and retains cascades")
    print(f"Clouds used {cloud[0]['cascades']} cascade bytes and {cloud[0]['retained']} retained history bytes")

    def transition(label, views, predicate):
        changes = [(a, b, c) for a, b, c in zip(views, views[1:], views[2:]) if predicate(a, b)]
        check(len(changes) == 1, f"One {label} transition")
        a, b, c = changes[0]
        check(int(a["frame"]) + 1 == int(b["frame"]) == int(c["frame"]) - 1
              and [a["valid"], b["valid"], c["valid"]] == ["1", "0", "1"]
              and [b["sample"], c["sample"]] == ["0", "1"], f"{label} resets and recovers in one frame")
        return b

    transition("roll", cloud, lambda a, b: abs(float(a["roll"]) - float(b["roll"])) == 90 and b["cut"] == "0")
    transition("FOV cut", cloud, lambda a, b: a["fov"] != b["fov"] and b["cut"] == "1")
    transition("raw scale", cloud, lambda a, b: a["raw"] != b["raw"] and a["resolve"] == b["resolve"])

    split = [f for f in frames.values() if len(f) == 2]
    check("0" not in split[0] and all(f.keys() == split[0].keys() for f in split), "Two persistent split-screen keys")
    first, second = sorted(split[0], key=lambda key: -float(split[0][key]["alt"]))
    check(split[0][first]["resolve"] == split[0][second]["resolve"]
          and abs(float(split[0][first]["yaw"]) - float(split[0][second]["yaw"])) == 180,
          "Equal-size opposite views")
    resized = transition("secondary resize", [f[second] for f in split],
                         lambda a, b: a["resolve"] != b["resolve"] and b["alt"] == "1200")
    check(shots[120][second] == resized, "Screenshot 120 captures the resize")
    primary = [frames[int(resized["frame"]) + offset][first] for offset in (-1, 0, 1)]
    sample = int(primary[0]["sample"])
    check(all(v["valid"] == "1" for v in primary)
          and [int(v["sample"]) for v in primary] == [sample, sample + 1, sample + 2],
          "Unchanged primary keeps accumulating")

    lights = [fields(line, "TailfinLight ") for line in lines if "TailfinLight " in line]
    check(len(lights) == 3, "Three lighting samples")
    a, b, c = lights
    check(a["primary"] == b["primary"] != c["primary"] and a["secondary"] != b["secondary"] == c["secondary"],
          "Secondary and primary moved separately")
    for component in ("sun", "sky"):
        check(a[component] == b[component] != c[component], f"{component} responds only to the primary move")

    for key in (first, second):
        before, dense, reference, again, _ = phases([f[key] for f in split], ["full", "dense", "full", "dense", "full"])
        check(before[-1]["valid"] == "1" and all(v["cascades"] == before[-1]["cascades"] for v in dense + again),
              f"View {key} enters dense IMC with live history and keeps allocated cascades")
        off, on, full = [shots[n][key] for n in (183, 203, 223)]
        check(off in dense and on in dense and full in reference and full["sample"] == "19"
              and [float(v["strobe"]) for v in (off, on, full)] == [0, 1, 1]
              and all(on[field] == full[field] for field in ("alt", "yaw", "roll", "fov", "raw")),
              f"View {key} has matched strobe exposures")

    # Each composite ends one view. The last two reports contain two views each.
    samples, passes = [], {}
    for line in lines:
        match = re.search(r"([\d.]+) ms \| Tailfin\.(\w+)", line)
        if match:
            duration, name = match.groups()
            if name in passes:
                raise SystemExit(f"Duplicate GPU pass {name} in one view")
            passes[name] = float(duration)
            if name == "CloudComposite":
                samples.append(passes)
                passes = {}
    clear = {"CloudComposite"}
    near = clear | {"CloudRaymarch"}
    cloudy = near | {"CloudResolve"}
    first_use = cloudy | {"BakeNearField", "BakeNearLight", "BakeFarField", "BakeFarLight"}
    check(not passes and [set(s) for s in samples] == [clear, near, first_use, cloudy, clear, near, near, cloudy, cloudy],
          "Expected GPU passes in each phase")
    totals = [sum(s.values()) for s in samples]
    print("Tailfin GPU ms (clear, IMC cockpit, first full, steady, clear, split IMC near, split IMC full)",
          [round(t, 3) for t in totals[:5] + [sum(totals[5:7]), sum(totals[7:])]])


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python verify_tailfin_frames.py <log-file>")
    verify(sys.argv[1])

"""Pair two snap_defuse SDAX/SDMZ console streams and check each course's lasers.

Use device-local milliseconds for latency. A and E have independent clocks.
No device access. A test_maze binary built from the same sources is optional.
"""
import argparse
import json
import math
import statistics
import subprocess
from collections import Counter, defaultdict
from pathlib import Path

from report import FAULT, capture_start, read_log, wall, write_csv


def distribution(samples):
    if not samples:
        return {}
    ordered = sorted(samples)
    return dict(n=len(ordered), median=round(statistics.median(ordered), 2),
                p95=ordered[math.ceil(.95*len(ordered))-1], maximum=ordered[-1])


def presentation(frames):
    """Time distinct revisions on one LCD using only its local clock.
    Count consecutive moving frames separately so a still end screen
    cannot inflate the measured cadence of the moving lasers."""
    ordered = sorted(frames, key=lambda f:f["at"])
    def rate(pairs):
        intervals = [b["at"]-a["at"] for a,b in pairs]
        elapsed = sum(intervals)
        if elapsed <= 0:
            return {}
        return dict(span_ms=elapsed, fps=round(1000*len(intervals)/elapsed, 2),
                    interval_ms=distribution(intervals))

    result = rate(zip(ordered, ordered[1:]))
    if result:
        result["frames"] = len(ordered)
        result["moving"] = rate((a,b) for a,b in zip(ordered, ordered[1:])
                                if a["p"] == b["p"] == 1)
    return result


def segment_distance(x, y, u, v, w, z):
    dx, dy = w-u, z-v
    a = ((x-u)*dx+(y-v)*dy) / (dx*dx+dy*dy or 1)
    a = min(1, max(0, a))
    return math.hypot(x-u-a*dx, y-v-a*dy)


def contacts(exe, frames):
    coords = list(dict.fromkeys((f["x"], f["y"], f["c"], f["relay"], f["map"]) for f in frames))
    if not coords or not exe:
        return {}
    batch = "".join("%d %d %d %d %d\n" % point for point in coords)
    reply = subprocess.run([str(exe.resolve()), "--contacts"], input=batch, text=True,
                           capture_output=True, check=True, timeout=30)
    result = {}
    for point, line in zip(coords, reply.stdout.splitlines(), strict=True):
        code, unit, width, height, radius, thickness, *ends = map(int, line.split())
        x, y = point[:2]
        border = min(x, width*unit-x, y, height*unit-y)/unit-radius
        gaps = [min(segment_distance(x, y, *ends[i+j:i+j+4]) for j in (0, 4))
                / unit-radius-thickness for i in range(0, len(ends), 8)]
        nearest = min([border, *gaps])
        beam = next((i for i, gap in enumerate(gaps) if gap <= 1e-7), None)
        sweep = point[4] == 1 and beam == 4
        geometric = 1 if border <= 0 else 0 if beam is None else 3 if sweep else 2
        result[point] = (code, geometric, 0 if beam is None else beam+1, round(nearest, 3))
    return result


def read_pair(folder):
    events = []
    for stream in sorted(folder.glob("*-stream.jsonl")):
        prefix = stream.name.split("-")[0]
        # Prefer a post-boot snapshot over times measured on different PCs.
        post = folder / (prefix+"-post.jsonl")
        cutoff = capture_start(post) if post.exists() else capture_start(stream)
        events.extend(read_log(stream, cutoff))
    return sorted(events, key=lambda e: e[0])


def analyze(events, exe):
    frames, axes, rounds = {}, {}, defaultdict(list)
    alerts, transitions, truncated = [], [], 0
    for timestamp, dev, _, kind, msg, fields in events:
        if FAULT.search(msg):
            alerts.append([wall(timestamp), dev, msg])
        if kind == "SDCOURSE":
            transitions.append(dict(device=dev, host=wall(timestamp), **fields))
        if kind not in ("SDMZ", "SDAX"):
            continue
        required = ("rev epoch at stamp in fa ex c x y v h p relay hit drill first dt"
                    if kind=="SDMZ" else "epoch seq at sent roll pitch angle")
        try:
            f = {k: int(fields[k]) for k in required.split()}
            if kind == "SDMZ":
                f["map"] = int(fields.get("map", 1))
                if not 1 <= f["map"] <= 6:
                    raise ValueError("invalid course")
            n, role = int(fields["round"]), fields["role"]
        except (KeyError, ValueError):
            truncated += 1
            continue
        f.update(device=dev, role=role, round=n, host=wall(timestamp))
        if kind=="SDAX":
            axes[n,role,f["seq"]] = f
        elif (n,role,f["rev"]) not in frames:
            frames[n,role,f["rev"]] = f
            rounds[n].append(f)
    report = dict(rounds={}, transitions=transitions, faults=alerts[-8:], incomplete=truncated)
    model = contacts(exe, list(frames.values()))
    for n, items in rounds.items():
        field = sorted((f for f in items if f["role"]=="A"), key=lambda f:f["rev"])
        expert = {f["rev"]:f for f in items if f["role"]=="E"}
        bad, hits, pairs, rtt, lower, upper, tx, ax = [], [], [], [], [], [], [], {}
        last, steps, echo, stop = {}, [], set(), []
        for f in items:
            pos = f["x"], f["y"], f["c"], f["relay"], f["map"]
            if model:
                code, geom, beam, gap = model[pos]
                f.update(expected=code, beam=beam, clearance=gap)
                if code!=geom or code!=f["hit"]:
                    bad.append([f["role"], f["rev"], code, geom, f["hit"]])
            src = "fa" if f["role"]=="A" else "ex"
            sample = axes.get((n,f["role"],f[src]))
            if sample and f["role"]=="E" and f["ex"] not in echo:
                echo.add(f["ex"])
                rtt.append(f["stamp"]-sample["sent"])
        for a in field:
            if last:
                steps.append(a["at"]-last["at"])
                if last["p"]==1 and a["p"]==0:
                    stop.append(a["rev"])
            if a["hit"] and not last.get("hit"):
                hits.append({k:a.get(k) for k in ("rev","host","c","x","y","hit","relay","beam","clearance")})
            last = a
            # Convert expert ms to field ms with offset d.
            # A send <= E receive + d, E enqueue + d <= A receive.
            e = expert.get(a["rev"])
            if e:
                pairs.append((a,e))
                if any(a[k]!=e[k] for k in "map c x y h v p relay hit fa ex first dt epoch".split()):
                    tx.append(a["rev"])
                lower.append(a["stamp"]-e["stamp"])
            sample = axes.get((n,"E",a["ex"]))
            if sample and a["in"]:
                upper.append(a["in"]-sample["sent"])
        delta = {}
        if lower and upper:
            lo, hi = max(lower), min(upper)
            delta["offset_bounds_ms"] = [lo,hi]
            # Bound the temporal skew of matching LCD submissions only.
            if lo<=hi:
                delta["display_abs_upper_ms"] = distribution(
                    [max(abs(e["at"]-a["at"]+b) for b in (lo,hi)) for a,e in pairs])
                delta["state_receive_upper_ms"] = distribution(
                    [e["stamp"]+hi-a["stamp"] for a,e in pairs])
        for role, key in (("A","fa"), ("E","ex")):
            samples = [a for (rnd,r,_),a in axes.items() if rnd==n and r==role]
            if not samples:
                continue
            stamps = sorted(a["at"] for a in samples)
            delays, shown = [], set()
            for f in sorted(items, key=lambda f:f["rev"]):
                if f["role"]!=role or f[key] in shown:
                    continue
                shown.add(f[key])
                a = axes.get((n,role,f[key]))
                if a and a["angle"]==f["v" if role=="A" else "h"]:
                    delays.append(f["at"]-a["at"])
            ax[role] = dict(device=samples[0]["device"], samples=len(samples),
                            degrees=[min(a["angle"] for a in samples),max(a["angle"] for a in samples)],
                            interval_ms=distribution([b-a for a,b in zip(stamps,stamps[1:])]),
                            sample_to_local_display_ms=distribution(delays))
        report["rounds"][n] = dict(maps=sorted({f["map"] for f in items}),
            field=len(field), expert=len(expert), paired=len(pairs),
            differences=tx, geometry_frames=len(items) if model else 0, geometry_errors=bad,
            presentation={"A": presentation(field), "E": presentation(expert.values())},
            axes=ax, expert_echo_ms=distribution(rtt), field_present_ms=distribution(steps),
            recenter=stop, hits=hits, phase_counts=Counter(f["p"] for f in field),
            last={k:last.get(k) for k in "rev c x y h v relay hit p first dt".split()}, **delta)
    return report, list(frames.values()), list(axes.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--model", type=Path, help="test_maze built with this firmware's geometry")
    parser.add_argument("--tail", type=int, default=6)
    args = parser.parse_args()
    events = read_pair(args.directory)
    report, frames, axes = analyze(events, args.model)
    for label, data in (("views",frames), ("axes",axes)):
        if data:
            columns = list(data[0])
            write_csv(args.directory/("maze-"+label+".csv"), columns,
                      ([row[k] for k in columns] for row in data))
    (args.directory/"maze.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    if report["rounds"]:
        n = max(report["rounds"])
        last = report["rounds"][n].copy()
        last.update(hits=last["hits"][-3:], differences=last["differences"][:6],
                    geometry_errors=last["geometry_errors"][:6])
        print("Round", n, json.dumps(last))
    if report["faults"] or report["incomplete"]:
        print("Diagnostics", report["faults"], "incomplete", report["incomplete"])
    if args.tail>0:
        status = [e for e in events if e[3] in ("SDGAME","SDINPUT","SDMZ","SDCOURSE","FAULT")]
        for stamp, dev, _, _, msg, _ in status[-args.tail:]:
            print(wall(stamp)[11:23],dev,msg)


if __name__ == "__main__":
    main()

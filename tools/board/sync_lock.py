"""Join sync-lock input, authoritative state, remote ACK and LCD completion by watermarks."""
import argparse
import json
import math
import statistics
from collections import defaultdict
from pathlib import Path
from report import capture_start, read_log, wall, write_csv, FAULT

OUTCOME = {"4": "matched", "13": "collision", "14": "late", "15": "outside"}


def distribution(samples):
    if not samples:
        return {}
    values = sorted(samples)
    return {"n": len(values), "median": statistics.median(values),
            "p95": values[math.ceil(.95*len(values))-1], "max": values[-1]}


def analyze(events):
    # Commands can be superseded by the next absolute sample before transmission.
    # Never assign an ACK to an earlier, different sequence or to a different round.
    inputs, ack, view, outcomes = {}, {}, {}, {}
    last, faults, splits = {}, [], {}
    positions = defaultdict(list)
    current = {}
    for stamp, dev, tick, kind, msg, data in events:
        if FAULT.search(msg):
            faults.append([wall(stamp), dev, msg])
        if kind == "SDGAME":
            last[dev] = dict(data, host=wall(stamp))
            current[dev] = (data.get("round"), data.get("seed"), data.get("mission"))
        if dev not in current:
            continue
        rnd, seed, mission = current[dev]
        if mission not in ("5", "7", "8", "9") or data.get("round", rnd) != rnd:
            continue
        if kind == "SDSPLIT":
            splits[dev] = dict(data, round=rnd, seed=seed)
        role = data.get("role")
        if role not in ("A", "E"):
            continue
        if kind == "SDINPUT" and data["op"] in ("15", "16") and "at" in data:
            key = rnd, seed, role, data["seq"]
            # Rejected presses re-use the previous sequence and must not mask it.
            if data["accepted"] == "0":
                key = (*key[:3], "rejected-" + str(stamp))
            inputs[key] = dict(data, host=wall(stamp), device=dev)
        elif kind in ("SDACK", "SDVIEW"):
            dest = ack if kind == "SDACK" else view
            prev = positions[dev][-1] if positions[dev] else {}
            if (prev.get("round"), prev.get("seed"), prev.get("role")) != (rnd, seed, role):
                prev = {}
            for src, seq in (("A", data["fa"]), ("E", data["ex"])):
                key = rnd, seed, src, seq, role
                axis = "x" if src == "E" else "y"
                # A later redraw for the other axis can still carry an old
                # release watermark. It is not the first display of that value.
                dest.setdefault(key, dict(data, moved=data[axis] != prev.get(axis)))
            if kind == "SDVIEW":
                positions[dev].append(dict(data, host=wall(stamp), seed=seed))
        elif kind == "SDSYNC" and data.get("note") in OUTCOME:
            key = rnd, seed, data["epoch"], data["note"]
            item = outcomes.setdefault(key, dict(round=rnd, seed=seed, epoch=data["epoch"],
                                        outcome=OUTCOME[data["note"]], seen={}))
            item["seen"].setdefault(role, [dev, int(data["delta_ms"]), int(data["x"]), int(data["y"])])
    rows = []
    bounds = defaultdict(lambda: [[], []])
    for key, i in inputs.items():
        rnd, seed, role, seq = key
        origin = int(i["at"])
        axis = "x" if role == "E" else "y"
        other = "A" if role == "E" else "E"
        is_axis = i["op"] == "15"
        src = view.get((*key, role))
        dst = view.get((*key, other))
        field = ack.get((*key, "A"))
        expert = ack.get((*key, "E"))
        lo, hi = bounds[rnd, seed]
        # Offset d converts expert time to field time. Causality constrains it:
        # E touch + d <= A received <= E acknowledged + d. Y gives the reverse bound.
        if role == "E" and field:
            hi.append(int(field["at"])-origin)
            if expert:
                lo.append(int(field["at"])-int(expert["at"]))
        elif role == "A" and expert:
            lo.append(origin-int(expert["at"]))
        def visible(record):
            return record and (not is_axis or (record["moved"] and record[axis] == i["value"]))
        remote = field if role == "E" else expert
        rows.append(dict(round=rnd, seed=seed, device=i["device"], time=i["host"],
                         role=role, seq=seq, op=axis if is_axis else "trigger",
                         value=i["value"], down=i["down"], accepted=i["accepted"], queued=i["queued"],
                         at_ms=origin, handled_ms=int(i["handled"]),
                         remote_at_ms=int(remote["at"]) if remote else None,
                         remote_value=remote[axis] if remote and is_axis else None,
                         handle_ms=int(i["handled"])-origin,
                         ack_ms=int(expert["at"])-origin if expert and role=="E" else None,
                         local_lcd_ms=int(src["at"])-origin if visible(src) else None,
                         remote_ticks=int(dst["at"])-origin if visible(dst) else None))
    offsets = {}
    for k, (lo, hi) in bounds.items():
        if lo and hi and max(lo) <= min(hi):
            offsets[k] = (max(lo)-1, min(hi)+1)  # quantized integer millisecond clocks
    for r in rows:
        off = offsets.get((r["round"], r["seed"]))
        ticks = r.pop("remote_ticks")
        r["remote_lcd_est_ms"] = r["remote_lcd_range_ms"] = None
        if off and ticks is not None:
            a, b = off if r["role"]=="A" else (-off[1], -off[0])
            r["remote_lcd_est_ms"] = ticks+(a+b)/2
            r["remote_lcd_range_ms"] = [ticks+a, ticks+b]
    axes = {}
    for axis in ("x","y"):
        samples = [r for r in rows if r["op"] == axis and r["accepted"] == "1"]
        releases = [r for r in samples if r["down"] == "0"]
        axes[axis] = {"inputs": len(samples), "moves": sum(r["down"]=="1" for r in samples),
                      "releases": len(releases),
                      "remote_samples": sum(r["remote_value"] is not None for r in samples),
                      "matching_releases": sum(r["remote_value"] == r["value"] for r in releases),
                      "unobserved_releases": sum(r["remote_value"] is None for r in releases)}
        for metric in ("handle_ms","ack_ms","local_lcd_ms","remote_lcd_est_ms"):
            axes[axis][metric] = distribution([r[metric] for r in samples if r[metric] is not None])
    results = list(outcomes.values())
    for result in results:
        seen = result["seen"]
        result["agreement"] = seen["A"][1:] == seen["E"][1:] if len(seen)==2 else None
    return rows, positions, dict(states=last, splits=splits, axes=axes, hits=results,
        offset_bounds_ms={":".join(k): v for k,v in offsets.items()},
        trigger_count=sum(r["op"]=="trigger" for r in rows),
        rejected=sum(r["accepted"]=="0" for r in rows),
        faults=faults)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("--last", type=int, default=5)
    args = parser.parse_args()
    d = args.directory
    paths = sorted(d.glob("*-stream.jsonl"))
    if len(paths)!=2:
        raise SystemExit("Waiting for two recordings")
    starts = {p: capture_start(p.with_name(p.name.replace("-stream.", "-post."))) for p in paths}
    events = sorted((e for p in paths for e in read_log(p, starts[p])),key=lambda e:e[0])
    rows, positions, summary = analyze(events)
    if rows:
        write_csv(d/"sync-inputs.csv", list(rows[0]), (list(r.values()) for r in rows))
    columns = ("host","device","round","seed","role","at","fa","ex","x","y","epoch","first","delta_ms","note")
    write_csv(d/"sync-frames.csv", columns,
              ([r.get(k, dev) for k in columns] for dev, frames in positions.items() for r in frames))
    (d/"sync.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    for dev, s in summary["states"].items():
        print(dev, *(s.get(k,"-") for k in ("host","role","phase","round","seed","mission","focus","rune",
                                              "done","err","note","ms","vents","result","online","cal")))
    print("axes", summary["axes"], "triggers",summary["trigger_count"],"rejected",summary["rejected"],
          "faults",len(summary["faults"]))
    for hit in summary["hits"][-args.last:]:
        print(hit)
    if summary["splits"]:
        print(summary["splits"])


if __name__ == "__main__":
    main()

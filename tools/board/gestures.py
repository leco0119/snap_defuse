"""Extract field gestures, both sync controls and performance from report.py."""

import argparse
import csv
from collections import Counter
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", type=Path, help="Directory with timeline.csv produced by report.py")
base = parser.parse_args().directory
state, inputs, masks = {}, {}, {}
with (base / "timeline.csv").open(encoding="utf-8-sig") as src, (base / "gestures.csv").open(
    "w", encoding="utf-8-sig", newline=""
) as gestures, (base / "refresh.csv").open("w", encoding="utf-8-sig", newline="") as refresh:
    out, perf = csv.writer(gestures), csv.writer(refresh)
    out.writerow(["time", "device", "round", "panel", "x", "y", "end_x", "end_y", "dx", "dy", "row", "outcome"])
    perf.writerow(["time", "device", "role", "phase", "round", "submitted_fps", "timer", "skip", "draw_us", "lcd_us"])
    totals = Counter()
    lines = []
    for e in csv.DictReader(src):
        dev = e["device"]
        now = e["host_local"][11:23]
        data = dict(re.findall(r"(\w+)=([^\s]+)", e["message"]))
        k = e["kind"]
        if k == "SDGAME":
            state[dev] = data
            continue
        if k == "SDINPUT":
            inputs[dev] = data
            continue
        if dev not in state:
            continue
        s = state[dev]
        if k == "SDPERF":
            perf.writerow(
                [
                    now,
                    dev,
                    s["role"],
                    s["phase"],
                    s["round"],
                    int(data["fps_x10"]) / 10,
                    data.get("clock"),
                    data.get("skip"),
                    data.get("draw_us"),
                    data.get("lcd_us"),
                ]
            )
        if k != "SDTOUCH" or "from" not in data:
            continue
        op = inputs.pop(dev, {})
        (x, y), (u, v) = [map(int, data[key].split(",")) for key in ("from", "to")]
        tandem = s.get("mission") == "5"
        # A button fires on press. The epoch or even the phase may already
        # have changed when its release arrives with op=-1 and cancel=1.
        if tandem and (op.get("op") in ("15", "16") or
                       (s["phase"] == "play" and s["focus"] == "2")):
            if op.get("op") == "16":
                action = "trigger"
            elif op.get("op") == "15":
                action = "axis_y" if s["role"] == "A" else "axis_x"
            else:
                action = "sync"
            if action == "sync":
                outcome = "sync_cancelled" if data.get("cancel") == "1" else "sync_other"
            else:
                outcome = action + ("_submitted" if op.get("accepted") == "1" else "_rejected")
            if action.startswith("axis") and data.get("cancel") == "1":
                outcome = action + "_cancelled"
            totals[outcome] += 1
            line = [now, dev, s["round"], 2, x, y, u, v, u - x, v - y, op.get("value", ""), outcome]
            out.writerow(line)
            lines.append(line)
            continue
        if s["role"] != "A" or s["phase"] != "play" or s["focus"] == "0":
            continue
        move = data.get("op") == "8"
        rune = (s.get("mission") == "3" and s["focus"] == "2") or (tandem and s["focus"] == "1")
        tactile = s.get("mission") == "4"
        if tactile and y < 198:
            continue
        if rune and not (29 <= x < 451 and 199 <= y < 413):
            continue
        if not move and not rune and not tactile and (x < 80 or x >= 400 or y < 198 or y >= 413):
            continue
        key = (s["round"], s["focus"])
        used = masks.setdefault(key, set())
        bits = int(data.get("rows", "0"))
        row = bits.bit_length() if bits and not bits & (bits - 1) else 0
        if data.get("op") in ("5", "8", "10", "11", "12", "13", "14") and (op.get("op") != data["op"] or
                not {"accepted", "value"} <= op.keys()):
            outcome = "missing_input"
        elif tactile:
            action = {"11": "button", "12": "listen", "13": "band", "14": "lock"}.get(data.get("op"))
            if not action or data.get("cancel") == "1":
                outcome = "tactile_cancelled" if data.get("cancel") == "1" else "tactile_ignored"
            else:
                row = int(op["value"]) if action == "band" else 0
                outcome = action + ("_submitted" if op["accepted"] == "1" else "_rejected")
        elif rune:
            if data.get("op") == "10":
                row = int(op["value"]) + 1
                outcome = "rune_submitted" if op["accepted"] == "1" else "rune_rejected"
            else:
                outcome = "rune_cancelled" if data.get("cancel") == "1" else "rune_ignored"
        elif move:
            direction = ("up", "right", "down", "left")[int(op["value"])]
            outcome = "move_" + direction if op["accepted"] == "1" else "rejected"
        elif data.get("op") == "5":
            row = int(op["value"])
            outcome = "submitted" if op["accepted"] == "1" else "rejected"
            if outcome == "submitted":
                used.add(row)
        elif row in used:
            outcome = "already_cut"
        elif abs(x - u) < 36:
            outcome = "short_or_tap"
        elif data.get("cancel") == "1":
            outcome = "cancelled"
        else:
            outcome = "ignored"
        totals[outcome] += 1
        line = [now, dev, s["round"], s["focus"], x, y, u, v, u - x, v - y, row, outcome]
        out.writerow(line)
        lines.append(line)
    print(dict(totals))
    for line in lines[-7:]:
        print(*line)

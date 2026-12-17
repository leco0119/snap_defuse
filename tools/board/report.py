"""Summarize two mosaico.py iris logs --json streams without accessing USB."""
import argparse
import csv
import datetime as dt
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

PATTERN = re.compile(r"\b(SDGAME|SDFW|SDINPUT|SDMOTOR|SDAUDIO|SDPERF|SDTOUCH|SDSPLIT|SDM3|SDHW|SDTX|MAGLAB)\b.*")
FIELD = re.compile(r"(\w+)=([^\s]+)")
FAULT = re.compile(r"Guru Meditation|Stack overflow|assert failed|abort\(\)|rebooting|LCD stopped|SDTX |SDAUDIO .*err=|watchdog triggered", re.I)
PHASES = ("phase", "round", "seed", "ready", "done", "focus", "err", "note", "result", "dock", "can")
OPERATIONS = ("ready", "swap", "mission", "open", "back", "swipe", "retry", "home", "move", "gate")


def capture_start(path):
    # A fresh CLI stream begins with up to 3000 cached lines from older apps.
    # Keep the entire new capture (including speaker setup before SDHW), and
    # any later captures so a reconnect/reboot during play stays visible.
    first = {}
    start = None
    with path.open(encoding="utf-8-sig") as raw:
        for line in raw:
            item = json.loads(line)
            cid = item.get("capture_id")
            if cid and item.get("host_receive_wall_ns"):
                first.setdefault(cid, int(item["host_receive_wall_ns"]))
                if "SDM3 first frame" in item.get("text", ""):
                    start = first[cid]
    if start is None:
        raise ValueError("Missing first game frame in " + str(path))
    return start


def read_log(path, start=0):
    unit = path.name.split("-")[0]
    seen = set()
    with path.open(encoding="utf-8-sig", errors="replace") as raw:
        for line in raw:
            try:
                item = json.loads(line)
            except ValueError:
                continue  # A live stream can end on an incomplete line.
            if item.get("kind") != "log":
                continue
            stamp = int(item.get("host_receive_wall_ns") or 0)
            if stamp < start:
                continue
            if not str(item.get("device_id", "")).lower().endswith(unit.lower()):
                raise ValueError("identity mismatch in " + str(path))
            body = item.get("text", "").strip()
            match = PATTERN.search(body)
            if not match and not FAULT.search(body):
                continue
            message = match.group(0) if match else body
            kind = match.group(1) if match else "FAULT"
            tick = (item.get("parsed") or {}).get("stamp", "")
            key = (item.get("capture_id"), tick or stamp, message)
            if key in seen:
                continue
            seen.add(key)
            yield stamp, unit, tick, kind, message, dict(FIELD.findall(message))


def write_csv(path, columns, rows):
    with path.open("w", encoding="utf-8-sig", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(columns)
        writer.writerows(rows)


def wall(stamp):
    return dt.datetime.fromtimestamp(stamp / 1e9).astimezone().isoformat(timespec="milliseconds")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("--last", type=int, default=14)
    parser.add_argument("--after", type=int, default=0, help="Only print host events after this wall-clock ns")
    parser.add_argument("--from-post", action="store_true",
                        help="Exclude earlier firmware using each device's <suffix>-post.jsonl snapshot")
    args = parser.parse_args()
    paths = sorted(args.directory.glob("*-stream.jsonl"))
    if len(paths) != 2:
        raise SystemExit("Expected two <device suffix>-stream.jsonl recordings")
    starts = {p: capture_start(p.with_name(p.name.replace("-stream.", "-post.")))
              if args.from_post else 0 for p in paths}
    events = sorted((row for path in paths for row in read_log(path, starts[path])), key=lambda x: x[0])
    if not events:
        raise SystemExit("Waiting for first game logs")
    write_csv(args.directory / "timeline.csv", ("host_local", "host_ns", "device", "board_ms", "kind", "message"),
              ((wall(ts), ts, dev, tick, k, msg) for ts, dev, tick, k, msg, _ in events))
    last, latest, perf, splits = {}, {}, {}, {}
    counts = defaultdict(Counter)
    pending = defaultdict(list)
    matched, changes, faults = [], [], []
    for ts, dev, tick, k, msg, data in events:
        counts[dev][k] += 1
        if FAULT.search(msg):
            faults.append([wall(ts), dev, msg])
        if k == "SDSPLIT":
            splits[dev] = data
        if k == "SDPERF":
            perf[dev] = data
        if k == "SDGAME" and all(key in data for key in PHASES):
            latest[dev] = dict(data, host=wall(ts))
            signature = tuple(data[key] for key in PHASES)+(data.get("role"),data.get("online"),data.get("cal"))
            if last.get(dev) == signature:
                continue
            last[dev] = signature
            if data["phase"] != "pair" and data.get("online") == "1":
                key = tuple(data[x] for x in PHASES) + (data.get("session") if data["dock"] == "1" else "",)
                prior = next((p for p in reversed(pending[key]) if p[1]!=dev and ts-p[0]<4_000_000_000), None)
                if prior is not None:
                    pending[key].remove(prior)
                    t0, first, a = prior
                    matched.append([wall(t0),first,dev,round((ts-t0)/1e6,1),*key,
                                    a.get("role")!=data.get("role"),a.get("ms")==data.get("ms"),
                                    a.get("rev"),data.get("rev")])
                else:
                    pending[key].append((ts,dev,data))
            msg = " ".join(data.get(x,"?") for x in ("role","phase","round","seed")) + " " + " ".join(
                x+"="+data[x] for x in ("ready","focus","done","err","ms","result","online","cal") if x in data)
        elif k == "SDINPUT":
            op = int(data.get("op",-1))
            if 0 <= op < len(OPERATIONS):
                msg += " " + OPERATIONS[op]
        elif k not in ("SDTOUCH","SDFW","SDSPLIT","FAULT","SDTX","MAGLAB","SDM3","SDHW") and not FAULT.search(msg):
            continue
        if ts > args.after:
            changes.append((wall(ts)[11:23],dev,msg))
    write_csv(args.directory / "paired.csv",
              ("first_at","first","second","host_delta_ms",*PHASES,"session","complementary_roles",
               "equal_display_ms","first_rev","second_rev"), matched)
    summary = dict(last_host_ns=events[-1][0],start_ns={p.name: ts for p, ts in starts.items()},
                   states=latest,performance=perf,
                   last_splits=splits,counts=counts,paired_transitions=len(matched),
                   unmatched_transitions=sum(map(len,pending.values())),faults=faults)
    (args.directory / "summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    for unit, totals in counts.items():
        cur=latest.get(unit,{})
        print(unit, cur.get("host"), cur.get("role"), cur.get("phase"),
              "rx",cur.get("rx"), "tx",cur.get("tx"), "motor",totals["SDMOTOR"],"audio",totals["SDAUDIO"],
              "fps_x10",perf.get(unit,{}).get("fps_x10"))
    print("paired",len(matched),"unmatched",summary["unmatched_transitions"],"faults",len(faults),"last_ns",events[-1][0])
    for row in changes[-args.last:]:
        print(*row)


if __name__ == "__main__":
    main()

"""Summarize two mosaico.py iris logs --json streams without accessing USB."""
import argparse
import csv
import datetime as dt
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

PATTERN = re.compile(r"\b(SDGAME|SDFW|SDRUNE|SDIMU|SDTILT|SDBUTTON|SDPULSE|SDBAND|SDINPUT|SDMOTOR|SDAUDIO|SDPERF|SDTOUCH|SDSPLIT|SDM3|SDHW|SDTX|MAGLAB|SDSYNC|SDACK|SDVIEW|SDAX|SDMZ|SDCOURSE)\b.*")
FIELD = re.compile(r"(\w+)=([^\s]+)")
FAULT = re.compile(r"Guru Meditation|Stack overflow|assert failed|abort\(\)|rebooting|LCD stopped|SDTX |"
                   r"SDAUDIO .*err=|watchdog triggered|SDIMU (?:read=failed|start=(?!ESP_OK))|SDPULSE motor=", re.I)
PHASES = ("phase", "round", "seed", "ready", "done", "focus", "err", "note", "result", "dock", "can")
OPERATIONS = ("ready", "swap", "mission", "open", "back", "swipe", "retry", "home", "move", "gate", "rune",
              "button", "listen", "tune", "lock", "axis", "trigger", "next", "chart", "menu", "preference",
              "customize", "letter", "latch", "exit_drill", "drill_map")
OPTIONAL_PHASES = ("mission", "rune", "vents", "band", "cause")  # Empty on older captures.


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


def console_records(raw):
    """Rejoin a trailing cause field split by the console frame boundary."""
    partial = None
    for line in raw:
        try:
            item = json.loads(line)
        except ValueError:
            continue  # A live stream can end on an incomplete line.
        if item.get("kind") != "log":
            continue
        text = item.get("text", "").strip()
        if partial:
            delta = int(item.get("host_receive_wall_ns") or 0) - int(partial.get("host_receive_wall_ns") or 0)
            if (0 <= delta < 100_000_000 and re.fullmatch(r"=\d+", text)
                    and all(partial.get(k) == item.get(k) for k in ("device_id", "capture_id", "source"))):
                partial["text"] = partial["text"].rstrip() + text
                yield partial
                partial = None
                continue
            yield partial
            partial = None
        if "SDGAME " in text and text.endswith(" cause"):
            partial = item
        else:
            yield item
    if partial:
        yield partial


def read_log(path, start=0):
    unit = path.name.split("-")[0]
    seen = set()
    with path.open(encoding="utf-8-sig", errors="replace") as raw:
        for item in console_records(raw):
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


def tactile_rows(events):
    """Reconstruct command widths on the board clock, independent of USB arrival time."""
    state, active, previous = {}, {}, {}
    pulses, releases, bands = [], [], []
    attempts = Counter()
    for ts, dev, tick, kind, _, data in events:
        if kind == "SDGAME":
            state[dev] = data
            if data.get("phase") != "play" or data.get("focus") != "2":
                previous.pop(dev, None)
        s = state.get(dev, {})
        if kind == "SDBUTTON":
            releases.append([wall(ts), dev, s.get("round"), s.get("seed"), tick,
                             *(data.get(k) for k in ("event", "held", "roll", "pitch", "valid", "ms", "error",
                                                     "solved", "strip", "lock", "margin"))])
        if kind == "SDBAND":
            key = (dev, s.get("round"), s.get("seed"))
            attempts[key] += 1
            bands.append([wall(ts), *key, tick, attempts[key],
                          *(data.get(k) for k in ("play", "base", "frk", "vowel", "target", "band", "error", "solved"))])
        if kind != "SDPULSE" or not data.get("at", "").isdigit():
            continue
        at = int(data["at"])
        if "on" in data:
            key = (s.get("round"), s.get("seed"), data.get("play"))
            prev_key, prev_beat, prev_off = previous.get(dev, (None, None, None))
            gap = None
            if key == prev_key and (prev_beat, data["on"]) in (("1", "2"), ("2", "3")):
                gap = (at - prev_off) & 0xffffffff
            row = [wall(ts), dev, *key, data["on"], data.get("target"), at, None, None, gap, None]
            active[dev] = (key, data["on"], at, row)
            pulses.append(row)
        elif "off" in data and dev in active:
            key, beat, start, row = active.pop(dev)
            if data["off"] == beat:
                row[8:10] = [at, (at - start) & 0xffffffff]
                row[11] = data.get("interrupted")
                previous[dev] = key, beat, at
    return pulses, releases, bands


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("--last", type=int, default=14)
    parser.add_argument("--after", type=int, default=0, help="Only print host events after this wall-clock ns")
    parser.add_argument("--from-post", action="store_true",
                        help="Start at the boot identified by each device's <suffix>-post.jsonl snapshot")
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
    pulses, releases, bands = tactile_rows(events)
    write_csv(args.directory / "pulses.csv",
              ("time", "device", "round", "seed", "play", "beat", "target_ms", "on_ms", "off_ms",
               "width_ms", "gap_ms", "interrupted"), pulses)
    write_csv(args.directory / "buttons.csv",
              ("time", "device", "round", "seed", "board_ms", "event", "held_ms", "roll", "pitch",
               "valid", "remaining_ms", "error", "solved", "strip", "lock", "margin"), releases)
    write_csv(args.directory / "bands.csv",
              ("time", "device", "round", "seed", "board_ms", "attempt", "play", "base",
               "frk", "vowel", "target", "band", "error", "solved"), bands)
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
            phase_key = tuple(data.get(key, "") for key in PHASES + OPTIONAL_PHASES)
            signature = phase_key + (data.get("role"),data.get("online"),data.get("cal"))
            if last.get(dev) == signature:
                continue
            last[dev] = signature
            if data["phase"] != "pair" and data.get("online") == "1":
                key = phase_key + (data.get("session") if data["dock"] == "1" else "",)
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
                x+"="+data[x] for x in ("ready","focus","done","err","ms","result","online","cal",*OPTIONAL_PHASES) if x in data)
        elif k == "SDINPUT":
            op = int(data.get("op",-1))
            if 0 <= op < len(OPERATIONS):
                msg += " " + OPERATIONS[op]
        elif k not in ("SDTOUCH","SDFW","SDRUNE","SDSPLIT","SDSYNC","FAULT","SDTX","MAGLAB","SDM3","SDHW",
                       "SDIMU","SDTILT","SDBUTTON","SDPULSE","SDBAND") and not FAULT.search(msg):
            continue
        if ts > args.after:
            changes.append((wall(ts)[11:23],dev,msg))
    write_csv(args.directory / "paired.csv",
              ("first_at","first","second","host_delta_ms",*PHASES,*OPTIONAL_PHASES,"session","complementary_roles",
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

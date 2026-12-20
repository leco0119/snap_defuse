"""Replay L8/L9 on the native two-screen simulator. See docs/checkpoints.md."""

import argparse
import json
import os
import subprocess
import tempfile
from collections import Counter, defaultdict, deque
from pathlib import Path

from campaign import Campaign, host, project
from verify_balance import PROFILES, Deadline, button, frames, lock, pose, trigger, tune, variant, wait_until

# Milliseconds per complete module. The reference retains the L10 sample for
# comparison. Recent adds the completed modules from the 1.11.2 boards.
BASE = PROFILES["reference"]
RECENT = BASE._replace(wire=9415, hold=26097, pulse=14710, firewall=29568)
PACES = {
    "script": PROFILES["script"],
    "reference": BASE,
    "recent": RECENT,
    "practice": PROFILES["practice"],
}
LEVEL9_SECONDS = 165
DURATIONS = {8: 180000, 9: LEVEL9_SECONDS * 1000}
MODES = ("tap", "left", "right", "forward", "flat")
RETRIES = ("clean", "start", "relay")


def dump(path, data):
    path.write_text(json.dumps(data, indent=2), encoding="utf8")


def fixtures(sim, scratch, samples):
    """Take the first N occurrences of each distinct lineup, without looking at answers."""
    cases = []
    for level, expected in ((8, 15), (9, 21)):
        seen = defaultdict(list)
        sim.action(4)
        sim.action(55 if level == 8 else 57)
        for draw in range(256):
            start = sim.check(phase="play", level=level, solved=0, practice=0, agent=0)
            deck = tuple(start["cards"])
            if len(seen[deck]) < samples:
                seen[deck].append((draw, start["seed"]))
            if len(seen) == expected and min(map(len, seen.values())) >= samples:
                break
            sim.action(40)
        assert len(seen) == expected and all(len(v) == samples for v in seen.values())
        for index, (deck, seeds) in enumerate(sorted(seen.items()), 1):
            for sample, (draw, seed) in enumerate(seeds, 1):
                cases.append(dict(level=level, index=index, cards=list(deck), sample=sample, draw=draw, seed=seed))
    sources = json.loads((project / "game.sim.json").read_text())["sources"]
    tool = scratch / ("answers.exe" if os.name == "nt" else "answers")
    subprocess.run(
        [
            host._host_compiler(),
            "-std=c11",
            "-O2",
            "-Icomponents/app_game/include",
            "tools/simulator/checkpoint_inputs.c",
            *(s for s in sources if s.startswith("components/app_game/")),
            "-o",
            str(tool),
        ],
        cwd=project,
        check=True,
    )
    request = "".join(f"{c['level']} {c['seed']}\n" for c in cases)
    lines = subprocess.check_output([str(tool)], input=request, text=True).splitlines()
    assert len(lines) == len(cases)
    for case, line in zip(cases, lines):
        values = json.loads(line)
        assert (case["cards"], case["seed"]) == (values["cards"], values["seed"])
        case.update(values)
    return cases


def route(case, start, goal):
    graph = defaultdict(list)
    for a, b in case["edges"]:
        graph[a].append(b)
        graph[b].append(a)
    pending = deque([[start]])
    seen = {start}
    while pending:
        path = pending.popleft()
        if path[-1] == goal:
            assert set(case["gates"]) <= set(path)
            return path[1:]
        for cell in graph[path[-1]]:
            if cell not in seen:
                pending.append(path + [cell])
                seen.add(cell)
    raise AssertionError(case)


def firewall(sim, case, target):
    sim.match_map()
    s = sim.check(layout=case["layout"])
    path = route(case, s["pos"], s["goal"])
    patrol = case["patrol"]
    sweep = patrol + patrol[-2:0:-1]
    # One step per 300 ms, keeping a frame of clearance on each end.
    period = case["period"]

    def safe(t):
        for j, cell in enumerate(path):
            if cell in patrol and any(sweep[((t + 300 * j + dt) // period) % len(sweep)] == cell for dt in (-34, 399)):
                return False
        return True

    delay = next(i for i in range(frames(period * len(sweep))) if safe(s["elapsed"] + round(i * 1000 / 30)))
    sim.step(delay)
    held = 0
    for j, cell in enumerate(path):
        if j == len(path) - 1:
            assert not held and path[-2] not in patrol
            wait_until(sim, target - 34)
        frame = sim.game.frames
        if cell in case["gates"]:
            held = case["gates"].index(cell) + 1
            sim.pt(140 if held == 1 else 340, 438, True, True)
            sim.check(gate=held)
        sim.move(cell)
        if held and cell not in case["gates"]:
            sim.pt(140 if held == 1 else 340, 438, False, True)
            sim.check(gate=0)
            held = 0
        if j < len(path) - 1:
            sim.step(frame + 9 - sim.game.frames)


def solve(sim, kind, case, pace, start):
    normal = pace != PACES["script"]
    if kind <= 3:
        row = case["wires"][kind - 1] - 1
        assert 0 <= row < kind + 2
        y = (234, 226, 222)[kind - 1] + (64, 53, 42)[kind - 1] * row
        wait_until(sim, start + ((6475, 13050, pace.wire)[kind - 1] if normal else 0) - 67)
        sim.drag(130, y, 188, y)
    elif kind == 4:
        for j, key in enumerate(case["runes"], 1):
            wait_until(sim, start + (3060 * j if normal else 0) - 34)
            sim.tap(131 + 217 * (key % 2), 248 + 112 * (key // 2))
            sim.check(rune_step=j, errors=0)
    elif kind == 5:
        mode = MODES[case["button"]]
        button(sim, mode, start + (pace.tap if mode == "tap" else pace.hold))
    elif kind == 6:
        tune(sim, case["band"], start + pace.pulse)
    elif kind == 7:
        firewall(sim, case, start + pace.firewall)
    elif kind == 8:
        lock(sim, *case["lock"], start + pace.sync)
    else:
        raise AssertionError(kind)


def at_phase(sim, goal):
    delay = (goal - sim.game.metadata()["clock"]) % 8000
    pose(sim, 0, 0, 0 if delay > 7966 else frames(delay))


def checkpoint(sim, row, relay, timed):
    # Move into a live beam. Never inject a strike, edit a sensor snapshot,
    # or skip a tick. The closing direction is different on the two halves.
    if timed:
        sim.step(240 if relay else 330)
    pose(sim, 16 if relay else 20, 0, 1)
    for _ in range(60):
        if sim.game.metadata()["maze"] == 2:
            break
        sim.step()
    struck = sim.check(maze=2, errors=1, solved=7, relay=int(relay), phase="play")
    assert struck["hit"] in (2, 3)
    row["hit"] = struck["hit"]
    row["hit_at"] = struck["elapsed"]
    row["hit_xy"] = struck["ball"]
    if row["sample"] == 1 and row["profile"] == "reference":
        sim.save("collision")
    for _ in range(32):
        if sim.game.metadata()["maze"] == 0:
            break
        sim.step()
    location = [19000, 16400] if relay else [4400, 22200]
    reset = sim.check(maze=0, hit=0, ball=location, errors=1, relay=int(relay), solved=7)
    row["reset_at"] = reset["elapsed"]
    row["reset_xy"] = reset["ball"]
    assert 910 <= reset["elapsed"] - struck["elapsed"] <= 990
    if row["sample"] == 1 and row["profile"] == "reference":
        sim.save("reset")
    if timed:
        # Hit to movement, including both firmware recovery and levelling.
        wait_until(sim, struck["elapsed"] + (2210 if relay else 3057) - 350)
    pose(sim, 0, 0, 11)
    ready = sim.check(maze=1, hit=0, ball=location, errors=1, relay=int(relay), solved=7)
    row["moving_at"] = ready["elapsed"]


def maze(sim, row, start, budget):
    retry = row["retry"]
    timed = bool(budget)
    sim.step(12)
    s = sim.check(maze=1, hit=0, relay=0, errors=0)
    extra = 0
    if retry == "start":
        checkpoint(sim, row, False, timed)
        extra = row["moving_at"] - s["elapsed"]
    pose(sim, 0, 16, 26)
    sim.check(axes=[0, 16])
    at_phase(sim, 1150)
    pose(sim, 16, 0, 55)
    pose(sim, 0, 0, 14)
    ring = sim.check(maze=1, relay=1, hit=0, errors=int(retry == "start"))
    row["ring_at"] = ring["elapsed"]
    if retry == "relay":
        checkpoint(sim, row, True, timed)
        extra = row["moving_at"] - ring["elapsed"]
        at_phase(sim, 3450)
    pose(sim, 16, 16, 41)
    pose(sim, 16, 0, 28)
    pose(sim, 0, 0, 14)
    errors = int(retry != "clean")
    dock = sim.check(maze=3, hit=0, first=0, errors=errors)
    row["dock_at"] = dock["elapsed"]
    row["retry_ms"] = extra
    trigger(sim, True, start + budget + extra, errors)
    sim.check(maze=4, hit=0, relay=1, errors=errors)


def discharge(sim, row, case, budget):
    errors = int(row["retry"] != "clean")
    s = sim.check(phase="vent", can_snap=1, vents=0, solved=15, errors=errors)
    start = sum(s["split"])
    row.update(four=start, window=max(15000, row["limit"] - start), buffer_ms=max(0, start + 15000 - row["limit"]))
    assert s["ms"] + s["elapsed"] == row["limit"] + row["buffer_ms"]
    if row["sample"] == 1 and row["profile"] == "reference":
        sim.save("vent")
    codes = (28, 24, 29, 27) if case["reverse"] else (25, 20, 26, 21)
    row["edges"] = []
    row["confirm_ms"] = []
    for stage, base in enumerate(case["contact"]):
        # Select the opposite edge after a strike, on both discharges.
        edge = (base - 1 + 2 * errors) % 4
        row["edges"].append(edge + 1)
        # First snap 18.431 s, second 15.395 s later, including separation.
        wait_until(sim, start + (budget if stage else (18431 if budget else 0)))
        if sim.game.metadata()["result"] == 2:
            return
        sim.action(codes[edge])
        contact = sim.check(vents=stage + 1, errors=errors, rotation=180 * case["reverse"])
        row["confirm_ms"].append(contact["elapsed"] - start)
        if stage == 0:
            sim.check(phase="vent", can_snap=0)
            sim.step(25)
            sim.action(22)
            sim.step(20)
            if sim.game.metadata()["result"] == 2:
                return
            sim.check(can_snap=1, vents=1)
    sim.check(phase="result", result=1, vents=2, solved=15, errors=errors)


def attempt(sim, case, row):
    level = case["level"]
    pace = PACES[row["profile"]]
    sim.action(4)
    sim.action(55 if level == 8 else 57)
    for _ in range(case["draw"]):
        sim.action(40)
    s = sim.check(
        phase="play",
        level=level,
        seed=case["seed"],
        cards=case["cards"],
        solved=0,
        ready=3,
        practice=0,
        errors=0,
        online=1,
        manual=0,
        agent=0,
    )
    assert s["ms"] + s["elapsed"] == row["limit"]
    start = 0
    for slot, kind in enumerate(case["cards"], 1):
        if slot > 1:
            sim.step(30)
        if kind == 9 and pace.maze:
            # Includes the overview, entering the last card and levelling.
            wait_until(sim, start + 9302 - 400)
        sim.open_slot(slot)
        if kind == 9:
            sim.check(focus=4, maze=0, solved=7)
            maze(sim, row, start, pace.maze)
        else:
            sim.tab(slot)
            solve(sim, kind, case, pace, start)
        s = sim.check(solved=(1 << slot) - 1, errors=int(kind == 9 and row["retry"] != "clean"))
        start = sum(s["split"])
        assert min(s["split"][:slot]) > 0
    discharge(sim, row, case, pace.vent)


def run(sim, cases, output, profiles):
    rows = []
    for profile in profiles:
        counts = Counter()
        for c in cases:
            for retry in RETRIES if 9 in c["cards"] else RETRIES[:1]:
                row = {k: c[k] for k in ("level", "index", "seed", "sample", "draw", "cards", "reverse")}
                row.update(
                    retry=retry,
                    profile=profile,
                    limit=DURATIONS[c["level"]],
                    gravity=MODES[c["button"]] if 5 in c["cards"] else "",
                    layout=c["layout"] if 7 in c["cards"] else -1,
                )
                name = f"{profile}/{c['level']}-{c['index']:02}-{c['sample']}-{retry}"
                sim.out = output / name
                sim.out.mkdir(parents=True, exist_ok=True)
                sim.events.clear()
                sim.checks.clear()
                frame = sim.game.frames
                try:
                    attempt(sim, c, row)
                except Deadline:
                    assert sim.game.metadata()["result"] == 2
                except Exception:
                    print("Failed", name, c, row, flush=True)
                    sim.save("failure")
                    raise
                sim.step(36)
                s = sim.check(
                    phase="result",
                    level=c["level"],
                    cards=c["cards"],
                    seed=c["seed"],
                    errors=int(retry != "clean"),
                    online=1,
                )
                assert s["result"] in (1, 2)
                assert s["elapsed"] + s["ms"] == row["limit"] + row.get("buffer_ms", 0)
                if s["result"] == 1:
                    assert s["vents"] == 2 and s["solved"] == 15 and s["ms"] > 0
                else:
                    assert s["ms"] == 0 and profile != "script"
                row.update(
                    {
                        k: s[k]
                        for k in (
                            "split",
                            "ms",
                            "elapsed",
                            "errors",
                            "replica",
                            "solved",
                            "vents",
                            "result",
                            "stars",
                            "state_hash",
                        )
                    }
                )
                row.update(frames=sim.game.frames - frame, scenario=name, checks=len(sim.checks))
                sim.save("result")
                dump(sim.out / "walkthrough.json", [dict(e, frame=e["frame"] - frame) for e in sim.events])
                dump(sim.out / "end.json", row)
                rows.append(row)
                counts[c["level"], retry] += s["result"] == 1
        print(profile, counts, flush=True)
    dump(output / "summary.json", rows)
    print(len(rows), "runs", sum(r["checks"] for r in rows), "state checks", output, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--samples", type=int, choices=(1, 2, 3), default=3)
    parser.add_argument("--profiles", nargs="+", choices=PACES, default=list(PACES))
    parser.add_argument(
        "--level9",
        type=int,
        choices=(150, 155, 160, 165),
        default=LEVEL9_SECONDS,
        help="Compare L9 alone in a temporary build when different from the release",
    )
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if args.out is None:
        args.out = (
            project / "build-host" / ("checkpoints" if args.level9 == LEVEL9_SECONDS else f"checkpoints-{args.level9}")
        )
    os.environ.pop("SNAP_DEFUSE_SAVE", None)
    host.prepare_project_assets(project)
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="snap-checkpoints-") as folder:
        scratch = Path(folder)
        os.environ["SNAP_DEFUSE_DEMO"] = str(scratch / "profile")
        source = variant(scratch, args.level9, mission="SD_CRITICAL", baseline=LEVEL9_SECONDS)
        DURATIONS[9] = 1000 * args.level9
        game = host.GenericHostRuntime(source, scratch)
        try:
            sim = Campaign(game, args.out)
            cases = fixtures(sim, scratch, args.samples)
            if args.level9 != LEVEL9_SECONDS:
                cases = [case for case in cases if case["level"] == 9]
            dump(args.out / "fixtures.json", cases)
            run(sim, cases, args.out, args.profiles)
        finally:
            game.close()


if __name__ == "__main__":
    main()

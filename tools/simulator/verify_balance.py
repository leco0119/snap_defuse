"""Drive all nine L10 decks in the unmodified native pair simulator (30 Hz)."""

import argparse
import json
import math
import os
import shutil
import tempfile
from pathlib import Path
from typing import NamedTuple

from campaign import Campaign, host, project

BASE_SECONDS = 150


# Draw indices count "换题重开" from "本关示例", as in verify_campaign.py.
# Each row specifies player inputs, never assignments to the game state.
class Case(NamedTuple):
    draw: int
    seed: int
    cards: tuple
    wire: int
    gravity: str
    band: int
    lock: tuple  # First safe transverse lane, final transverse target
    vent: tuple  # Simulator action codes for the two edges


CASES = (
    Case(2, 1370261628, (3, 5, 7, 8), 1, "left", 0, (15, 83), (27, 29)),
    Case(9, 895603928, (3, 5, 7, 9), 1, "tap", 0, (), (25, 21)),
    Case(28, 3155742437, (3, 5, 8, 9), 1, "tap", 0, (85, 19), (25, 20)),
    Case(11, 2067818093, (3, 6, 7, 8), 2, "", 2, (85, 56), (26, 20)),
    Case(5, 1906367045, (3, 6, 7, 9), 1, "", 3, (), (21, 26)),
    Case(1, 3714981104, (3, 6, 8, 9), 2, "", 6, (15, 54), (24, 28)),
    Case(3, 3982360395, (5, 6, 7, 8), 0, "tap", 4, (15, 26), (24, 28)),
    Case(16, 1206338170, (5, 6, 7, 9), 0, "forward", 8, (), (26, 20)),
    Case(0, 40, (5, 6, 8, 9), 0, "forward", 6, (15, 15), (26, 21)),
)

# Cell indices below are for test inputs only. The two beacons remain unlabelled.
# Each route is (gate A, gate B), patrol path, safe route from start to goal.
MAPS = {
    0: ((6, 17), (10, 15, 20), (19, 18, 17, 16, 11, 10, 5, 6, 7, 2, 1, 0)),
    1: ((9, 12), (17, 18, 23, 24), (2, 3, 4, 9, 14, 19, 18, 13, 12, 11, 10)),
    3: ((3, 18), (8, 9, 14, 13), (7, 6, 1, 2, 3, 4, 9, 14, 19, 18, 17, 22, 23, 24)),
    5: ((5, 8), (7, 2, 1, 6, 11), (24, 23, 18, 13, 8, 3, 2, 1, 0, 5, 10, 15, 16)),
}


# Sensitivity runs use segment durations from earlier device sessions. See
# docs/balance.md for sample selection and the two different maze estimates.
# Milliseconds include entering the card. A pause consumes normal timer ticks.
class Pace(NamedTuple):
    wire: int
    tap: int
    hold: int
    pulse: int
    firewall: int
    sync: int
    maze: int
    vent: int


PROFILES = {
    "script": Pace(0, 0, 0, 0, 0, 0, 0, 0),
    "brisk": Pace(10300, 5240, 26097, 14710, 29727, 32133, 31247, 30630),
    "reference": Pace(11030, 7495, 28394, 18000, 37305, 33102, 31247, 33826),
    "practice": Pace(11030, 7495, 28394, 18000, 37305, 33102, 49222, 33826),
}


def frames(ms):
    return round(ms * 30 / 1000)


def wait_until(sim, target):
    """Spend real simulated time up to an absolute round time, never skip a tick."""
    t = sim.game.metadata()["elapsed"]
    sim.step(max(0, frames(target - t)))


def pose(sim, roll, pitch, length):
    a, b = math.radians(roll), math.radians(pitch)
    xyz = math.tan(a), math.tan(b) / math.cos(a), 1
    sim.events.append(dict(type="imu", x=xyz[0], y=xyz[1], z=xyz[2], frame=sim.game.frames))
    sim.game.imu(*xyz)
    sim.step(length)


def button(sim, mode, target):
    if mode == "tap":
        wait_until(sim, target - 34)
        sim.tap(134, 298)
        return
    roll, pitch, digit = {
        "left": (-34, 0, "4"),
        "right": (34, 0, "5"),
        "forward": (0, 44, "2"),
        "flat": (0, 0, "1"),
    }[mode]
    sim.pt(134, 298, True)
    pose(sim, roll, pitch, 16)
    s = sim.check(press=1, pose_locked=1)

    # Use the nearest valid release frame to the observed *whole* segment time,
    # which already includes waiting for a digit. Never add a second full wait.
    def visible(i):
        sec = (s["ms"] - round(i * 1000 / 30) + 99) // 1000
        return digit in f"{sec // 60:02}:{sec % 60:02}"

    goal = max(0, frames(target - s["elapsed"]))
    choices = (i for i in range(goal + 320) if visible(i) and visible(i + 1) and (not i or visible(i - 1)))
    sim.step(min(choices, key=lambda i: abs(i - goal)))
    sim.pt(134, 298, False)
    pose(sim, 0, 0, 1)
    sim.check(errors=0, press=0)


def tune(sim, band, target):
    sim.tap(233, 239)
    sim.check(playback=1)
    sim.step(56)
    wait_until(sim, target - 100)
    sim.tap(65 + 50 * (band - 1), 325)
    sim.check(band=band)
    sim.tap(305, 379)


class Deadline(Exception):
    """The native round ended before the scheduled action."""


def trigger(sim, maze, target, errors=0):
    field, expert = ((330, 419), (330, 419)) if maze else ((391, 355), (364, 355))
    wait_until(sim, target - 200)
    if sim.game.metadata()["result"] == 2:
        raise Deadline
    sim.pt(*field, True)
    sim.step(5)
    sim.pt(*expert, True, True)
    sim.pt(*field, False)
    sim.pt(*expert, False, True)
    sim.check(delta_ms=200, errors=errors, first=0)


def lock(sim, lane, goal, target):
    sx, sy = sim.game.metadata()["aim"]
    vertical = sx == 50
    start = sy if vertical else sx
    assert start in (8, 92)
    near = 37 if start == 8 else 63
    path = [
        (start, lane),
        (near, lane),
        (near, 100 - lane),
        (100 - near, 100 - lane),
        (100 - near, lane),
        (100 - start, lane),
        (100 - start, goal),
    ]
    for a, b in path:
        x, y = (b, a) if vertical else (a, b)
        old_x, old_y = sim.game.metadata()["aim"]
        if x != old_x:
            sim.drag(43 + 2 * old_x, 391, 43 + 2 * x, 391, True)
        elif y != old_y:
            sim.drag(57, 205 + 2 * old_y, 57, 205 + 2 * y)
        sim.check(aim=[x, y], errors=0)
    trigger(sim, False, target)


def firewall(sim, target):
    sim.match_map()
    s = sim.game.metadata()
    gates, patrol, route = MAPS[s["layout"]]
    if s["pos"] != route[0]:
        assert s["layout"] == 3
        route = (21, 16, 17, 18, 19, 14, 9, 4, 3, 2, 1, 0, 5)
    assert (s["pos"], s["goal"]) == (route[0], route[-1])
    sweep = patrol + patrol[-2:0:-1]
    held, used = 0, set()
    for i, cell in enumerate(route[1:], 1):
        if cell in gates:
            held = gates.index(cell) + 1
            sim.pt(140 if held == 1 else 340, 438, True, True)
            sim.check(gate=held)
            used.add(held)
        if cell in patrol and route[i - 1] not in patrol:
            # Wait off the patrol until the entire crossing is safe, moving
            # one tile per 15 frames. Include a frame of margin on both ends.
            now = sim.game.metadata()["elapsed"]

            def safe(t):
                for tile in route[i:]:
                    if tile not in patrol:
                        return True
                    if tile in (sweep[(t + dt) // 1500 % len(sweep)] for dt in (-40, 540)):
                        return False
                    t += 500
                return False

            wait = next(f for f in range(400) if safe(now + round((f + 1) * 1000 / 30)))
            sim.step(wait)
        if i == len(route) - 1:
            assert not held and route[i - 1] not in patrol
            wait_until(sim, target - 34)
        sim.move(cell)
        if held and cell not in gates:
            sim.pt(140 if held == 1 else 340, 438, False, True)
            sim.check(gate=0)
            held = 0
        if cell in patrol:
            sim.step(13)
    assert used == {1, 2}


def maze(sim, target):
    sim.step(12)
    sim.check(maze=1, hit=0, relay=0)
    pose(sim, 0, 16, 26)
    clock = sim.check(axes=[0, 16])["clock"]
    delay = (1150 - clock) % 8000
    if delay > 7966:
        delay = 0
    pose(sim, 0, 0, frames(delay))
    pose(sim, 16, 0, 55)
    pose(sim, 0, 0, 14)
    sim.check(maze=1, relay=1, errors=0)
    pose(sim, 16, 16, 41)
    pose(sim, 16, 0, 28)
    pose(sim, 0, 0, 14)
    sim.check(maze=3, hit=0, first=0)
    trigger(sim, True, target)
    sim.check(maze=4, hit=0, relay=1)


def attempt(sim, case, pace, limit):
    # Reset both in-memory score profiles so each saved scenario stands alone.
    sim.action(4)
    sim.action(59)
    for _ in range(case.draw):
        sim.action(40)
    start = sim.check(
        phase="play",
        mission=10,
        level=10,
        seed=case.seed,
        cards=list(case.cards),
        errors=0,
        solved=0,
        practice=0,
        manual=0,
        ready=3,
        online=1,
    )
    assert limit - 100 <= start["ms"] <= limit and start["ms"] + start["elapsed"] == limit
    if pace == PROFILES["script"]:
        sim.save("deck")
    end_modules = 0
    for index, kind in enumerate(case.cards, 1):
        if index > 1:
            sim.step(30)
        sim.open_slot(index)
        if kind != 9:
            sim.tab(index)
        else:
            sim.check(focus=4, solved=7, maze=0)
        if kind == 3:
            wait_until(sim, end_modules + pace.wire - 67)
            y = 222 + 42 * (case.wire - 1)
            sim.drag(130, y, 188, y)
        elif kind == 5:
            button(sim, case.gravity, end_modules + (pace.tap if case.gravity == "tap" else pace.hold))
        elif kind == 6:
            tune(sim, case.band, end_modules + pace.pulse)
        elif kind == 7:
            firewall(sim, end_modules + pace.firewall)
        elif kind == 8:
            lock(sim, *case.lock, end_modules + pace.sync)
        elif kind == 9:
            maze(sim, end_modules + pace.maze)
        s = sim.check(errors=0, solved=(1 << index) - 1, online=1)
        end_modules = sum(s["split"])
        assert min(s["split"][:index]) > 0
    sim.check(phase="vent", can_snap=1, vents=0, solved=15)
    if pace == PROFILES["script"]:
        sim.step(30)
        sim.save("vent1")
    wait_until(sim, end_modules + pace.vent // 2)
    if sim.game.metadata()["result"] == 2:
        return
    sim.action(case.vent[0])
    sim.check(phase="vent", vents=1, can_snap=0, errors=0)
    sim.step(25)
    sim.action(22)
    sim.step(20)
    if sim.game.metadata()["result"] == 2:
        return
    sim.check(phase="vent", vents=1, can_snap=1, errors=0)
    if pace == PROFILES["script"]:
        sim.save("vent2")
    wait_until(sim, end_modules + pace.vent)
    if sim.game.metadata()["result"] != 2:
        sim.action(case.vent[1])
        sim.check(phase="result", result=1, vents=2, errors=0, solved=15)


def run(sim, limit):
    out = sim.out
    summaries = []
    for name, pace in PROFILES.items():
        for i, case in enumerate(CASES, 1):
            sim.out = out / name / f"{i:02d}"
            sim.out.mkdir(exist_ok=True, parents=True)
            start = sim.game.frames
            sim.events.clear()
            try:
                attempt(sim, case, pace, limit)
            except Deadline:
                pass
            sim.step(36)
            s = sim.check(phase="result", level=10, errors=0, online=1)
            assert s["result"] in (1, 2) and s["seed"] == case.seed and s["cards"] == list(case.cards)
            if name == "script":
                assert s["result"] == 1
            if s["result"] == 1:
                assert s["solved"] == 15 and s["vents"] == 2 and s["ms"] > 0
            if s["result"] == 2:
                assert s["ms"] == 0
            if s["solved"] == 15:
                assert s["elapsed"] + s["ms"] == max(limit, sum(s["split"]) + 15000)
            sim.save("result")
            events = [dict(e, frame=e["frame"] - start) for e in sim.events]
            (sim.out / "walkthrough.json").write_text(json.dumps(events, indent=2))
            row = {
                k: s[k]
                for k in (
                    "seed",
                    "cards",
                    "split",
                    "elapsed",
                    "ms",
                    "solved",
                    "errors",
                    "result",
                    "vents",
                    "stars",
                    "replica",
                    "state_hash",
                )
            }
            row.update(
                case=i,
                profile=name,
                limit=limit,
                frames=sim.game.frames - start,
                buffer_ms=max(0, sum(s["split"]) + 15000 - limit) if s["solved"] == 15 else 0,
            )
            (sim.out / "end.json").write_text(json.dumps(row, indent=2))
            summaries.append(row)
        good = [r["case"] for r in summaries if r["profile"] == name and r["result"] == 1]
        print(limit // 1000, name, "cleared", len(good), "of 9", good, flush=True)
    sim.out = out
    (out / "summary.json").write_text(json.dumps(summaries, indent=2))


def variant(scratch, seconds, *, mission="SD_FINAL", baseline=BASE_SECONDS):
    """Only the alternate host builds change one constant, in temporary files."""
    if seconds == baseline:
        return project
    target = scratch / "trial"
    sources = json.loads((project / "game.sim.json").read_text(encoding="utf8"))["sources"]
    files = {Path(s) for s in [*sources, "game.sim.json", "build-host/type.inc"]}
    for part in (
        "components/snap_link",
        "components/app_game",
        "components/app_game_sync",
        "components/app_game_runtime",
        "tools/simulator",
    ):
        for header in (project / part).rglob("*.h"):
            files.add(header.relative_to(project))
    for path in files:
        (target / path).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(project / path, target / path)
    model = target / "components/app_game/app_game.c"
    prefix = f"[{mission}]".ljust(14)
    key = f"{prefix}= {{.seconds={baseline}}}".encode()
    data = model.read_bytes()
    assert data.count(key) == 1, "Update baseline and pacing data before using another version"
    model.write_bytes(data.replace(key, f"{prefix}= {{.seconds={seconds}}}".encode()))
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compare", action="store_true", help="Compare 125–165 s using isolated builds")
    args = parser.parse_args()
    os.environ.pop("SNAP_DEFUSE_SAVE", None)
    host.prepare_project_assets(project)
    limits = range(125, 166, 5) if args.compare else (BASE_SECONDS,)
    for seconds in limits:
        out = project / "build-host/balance" / str(seconds)
        with tempfile.TemporaryDirectory(prefix="snap-balance-") as root:
            scratch = Path(root)
            os.environ["SNAP_DEFUSE_DEMO"] = str(scratch / "empty-profile")
            source = variant(scratch, seconds)
            game = host.GenericHostRuntime(source, scratch)
            try:
                sim = Campaign(game, out)
                run(sim, seconds * 1000)
                print("State checks", len(sim.checks), out, flush=True)
            finally:
                game.close()


if __name__ == "__main__":
    main()

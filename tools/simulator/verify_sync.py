"""Real pointer tracks, split controls and lock timing in the native pair simulator."""
import json
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/sync"
out.mkdir(parents=True, exist_ok=True)
host.prepare_project_assets(project)


def run(game):
    checks, events = [], []

    def step(n=1):
        for _ in range(n):
            game.step(False, False, False)

    def check(**expected):
        state = game.metadata()
        for k, v in expected.items():
            assert state[k] == v, (k, v, state, game.frames)
        if state["online"]:
            assert state["replica"][0] == state["replica"][1], state
        checks.append(state)
        return state

    def save(name):
        (out / (name + ".png")).write_bytes(game.frame())

    def action(code):
        events.append(dict(type="action", code=code, frame=game.frames))
        game.action(code, True)
        step()

    def pt(x, y, down, expert=False):
        track = int(expert)
        x += 480 * (game.metadata()["agent"] ^ track)
        events.append(dict(type="pointer", track=track, x=x, y=y, pressed=down, frame=game.frames))
        game.pointer(track, x, y, down)
        step()

    def tap(x, y, expert=False):
        pt(x, y, True, expert)
        pt(x, y, False, expert)

    def start(swapped=False):
        action(43)
        for _ in range(4):
            tap(401, 166)
        check(phase="lobby", mission=5, seed=40)
        if swapped:
            tap(124, 410, True)
        else:
            save("00-lobby")
        tap(332, 410)
        tap(332, 410, True)
        check(phase="armed", ready=3, agent=int(swapped))
        action(22)
        step(19)
        state = check(phase="play", focus=0, solved=0, aim=[50, 92], tab=0, errors=0)
        assert 149800 <= state["ms"] <= 150000

    def runes():
        tap(131, 267)
        check(focus=1)
        tap(132, 80, True)
        for n, i in enumerate([3, 0, 1, 2]):
            tap(131+217*(i % 2), 248+112*(i//2))
            check(rune_step=n+1, errors=0)
        step(30)

    rail_x, rail_y = 57, 391
    field_key, expert_key = 391, 364

    def move(x, y):
        a, b = game.metadata()["aim"]
        assert a == x or b == y
        if a != x:
            pt(43+2*a, rail_y, True, True)
            pt(43+2*x, rail_y, True, True)
            pt(43+2*x, rail_y, False, True)
        else:
            pt(rail_x, 205+2*b, True)
            pt(rail_x, 205+2*y, True)
            pt(rail_x, 205+2*y, False)
        check(aim=[x, y], errors=0, first=0)

    def route():
        for x, y in [(15, 92), (15, 63), (85, 63), (85, 37), (15, 37), (15, 8)]:
            move(x, y)
            step(6)

    def lock_pair(gap, expert_first=False):
        before = game.metadata()["elapsed"]
        pt(expert_key if expert_first else field_key, 355, True, expert_first)
        check(first=2 if expert_first else 1)
        step(gap-1)
        delta = game.metadata()["elapsed"]-before
        pt(field_key if expert_first else expert_key, 355, True, not expert_first)
        check(first=0, delta_ms=delta)
        pt(expert_key if expert_first else field_key, 355, False, expert_first)
        pt(field_key if expert_first else expert_key, 355, False, not expert_first)
        return delta

    start()
    save("01-deck")
    tap(345, 280)
    check(focus=2, tab=0)
    save("02-invite")
    tap(342, 80, True)
    check(tab=1, aim=[50, 92])
    save("03-axes")
    route()
    save("04-aim")
    assert lock_pair(24, True) == 800
    check(solved=0, errors=0, note=14, delta_ms=800)
    save("05-late")
    step(16)
    assert lock_pair(6) == 200
    check(solved=2, errors=0, note=4)
    save("06-match")
    step(31)
    check(focus=0, solved=2)
    runes()
    check(phase="vent", solved=3, vents=0, cores=[0, 2], can_snap=1)
    save("08-vent")
    action(26)
    check(phase="vent", vents=1, can_snap=0)
    action(22)
    step(20)
    check(phase="vent", vents=1, cores=[1, 0], can_snap=1)
    action(21)
    step(40)
    end = check(phase="result", result=1, errors=0, solved=3, vents=2, rune_step=4)
    save("09-success")
    (out / "end.json").write_text(json.dumps(end, indent=2))
    (out / "walkthrough.json").write_text(json.dumps(events, indent=2))
    (out / "frames.txt").write_text(str(game.frames))
    print("sync walkthrough frames", game.frames, "hash", end["state_hash"])

    tap(345, 415, True)
    assert check(phase="armed", round=2, mission=5, first=0, delta_ms=0, rune_step=0)["seed"] != 40
    start(True)
    runes()
    check(focus=0, solved=1, rune_step=4, agent=1)
    tap(345, 280)
    tap(342, 80, True)
    check(focus=2, tab=1)
    lock_pair(3)
    check(note=15, solved=1, errors=0)
    route()
    save("07-swapped")
    lock_pair(12, True)
    check(phase="vent", solved=3, agent=1, errors=0)
    action(25)
    action(22)
    step(20)
    action(20)
    check(phase="result", result=1, vents=2, errors=0)

    # Both axes held concurrently. Ending a drag on another control never fires it.
    action(49)
    check(mission=5, seed=40, focus=2, tab=1, aim=[50, 92])
    # The grid and both gutters must not move the reticle or arm a key.
    tap(92, 249)
    tap(208, 355)
    tap(326, 355)
    tap(423, 249)
    tap(143, 152, True)
    tap(269, rail_y, True)
    check(aim=[50, 92], first=0, errors=0)
    # Press on the right, slide left over the rail. Only the key is active.
    pt(423, 355, True)
    pt(rail_x, 331, True)
    pt(rail_x, 331, False)
    check(aim=[50, 92], first=1, errors=0)
    action(49)
    pt(rail_x, 389, True)
    pt(143, rail_y, True, True)
    pt(73, rail_y, True, True)
    pt(rail_x, 331, True)
    check(aim=[15, 63], first=0, errors=0)
    pt(field_key, 331, True)
    pt(field_key, 331, False)
    pt(73, rail_y, False, True)
    check(aim=[15, 63], first=0, errors=0)
    tap(expert_key, 355, True)
    check(first=2)
    action(23)
    step(28)
    check(online=0, first=0, errors=0)
    action(23)
    check(online=1, first=0, aim=[15, 63])
    tap(field_key, 355)
    check(first=1)
    tap(78, 165)
    check(focus=0, first=0)
    tap(143, rail_y, True)
    check(aim=[15, 63])
    tap(345, 277)
    tap(field_key, 355)
    action(41)
    check(focus=2, first=0)
    tap(expert_key, 355, True)
    move(85, 63)

    # First hit recoils. Holding the same drag across the cooldown cannot strike twice.
    action(49)
    pt(rail_x, 389, True)
    pt(rail_x, 205, True)
    check(errors=1, note=13, aim=[50, 86])
    save("10-overload")
    step(38)
    pt(rail_x, 243, True)
    pt(rail_x, 243, False)
    check(errors=1, aim=[50, 86])
    tap(rail_x, 205)
    check(errors=2)
    step(36)
    tap(rail_x, 205)
    step(36)
    check(phase="result", errors=3, result=3)
    save("11-review")

    action(48)
    seed = check(phase="play", mission=5, tab=1, focus=2, first=0)["seed"]
    action(40)
    assert check(phase="play", mission=5, tab=1, focus=2, first=0)["seed"] != seed
    step(4501)
    check(phase="result", result=2)
    save("12-timeout")
    (out / "checks.json").write_text(json.dumps(checks, indent=2))
    print("sync simulation passed", len(checks), "checks", out)


with tempfile.TemporaryDirectory(prefix="snap-sync-") as tmp:
    game = host.GenericHostRuntime(project, Path(tmp))
    try:
        run(game)
    finally:
        game.close()

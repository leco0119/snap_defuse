"""Play Rune Whisper through the same pointer tracks and C module as the browser."""
import json
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/m5"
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

    def expert_image():
        data, w, h = game.snapshot_rgb565()
        assert (w, h) == (960, 480)
        side = 1 - game.metadata()["agent"]
        return b"".join(data[(y*2+side)*960:(y*2+side+1)*960] for y in range(h))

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

    def mark(col, row):
        tap(68+86*col, 168+45*row, True)

    def key(i):
        tap(131+217*(i % 2), 248+112*(i//2))

    def start(swapped=False):
        action(43)
        check(phase="lobby", seed=40, agent=0)
        tap(78, 166)
        tap(78, 166)
        tap(78, 166)
        check(mission=3)
        if swapped:
            tap(120, 410, True)
            check(agent=1, mission=3)
        else:
            save("00-lobby")
        tap(340, 409)
        tap(340, 409, True)
        check(phase="armed", ready=3)
        action(22)
        step(19)
        s = check(phase="play", focus=0, mission=3, errors=0, rune_marks=0, rune_step=0)
        assert 119800 <= s["ms"] <= 120000

    def wires():
        tap(130, 280)
        check(focus=1)
        pt(125, 226, True)
        pt(280, 226, True)
        pt(335, 226, False)
        check(cut=[1, 0], errors=0)
        step(30)

    # Independent reading for seed 40. No answer fields in simulator metadata.
    # Keypad: hourglass, anchor, pine, beacon. Last column rows 1, 2, 4, 5.
    start()
    save("01-overview")
    tap(150, 225, True)
    tap(350, 260)
    check(focus=2, tab=0, marks=[2, 0])
    save("02-invite")
    tap(345, 80, True)
    check(tab=1, rune_marks=0, rune_column=5)
    save("03-keypad")
    blank = expert_image()
    mark(0, 4)
    check(rune_marks=1 << 3, rune_column=5)
    mark(4, 1)  # Same shape in another column toggles it off.
    check(rune_marks=0)
    assert expert_image() == blank
    mark(0, 4)
    mark(1, 2)
    mark(3, 1)
    check(rune_marks=2184, rune_column=5)
    save("04-search")
    mark(0, 2)
    check(rune_marks=6280, rune_column=5)
    save("10-mismatch")
    mark(4, 0)
    check(rune_marks=6280, rune_column=5)
    mark(0, 2)
    mark(2, 2)
    check(rune_marks=3208, rune_column=4, rune_step=0)
    save("05-match")
    marked = expert_image()
    tap(130, 80, True)
    check(tab=0, marks=[2, 0], rune_marks=3208)
    tap(345, 80, True)
    assert expert_image() == marked
    key(3)
    check(rune_step=1, errors=0)
    key(3)
    check(rune_step=1, errors=0)
    key(0)
    check(rune_step=2, solved=0, errors=0)
    save("06-press")
    assert expert_image() == marked
    tap(70, 165)
    check(focus=0, rune_step=2, rune_marks=3208)
    tap(350, 260)
    key(1)
    check(focus=2, rune_step=3, errors=0)
    key(2)
    check(solved=2, rune_step=4, errors=0)
    save("07-solved")
    step(30)
    tap(350, 260)
    check(focus=0, solved=2)
    tap(130, 80, True)
    wires()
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
    print("rune walkthrough frames", game.frames, "hash", end["state_hash"])

    tap(345, 415, True)
    s = check(phase="armed", round=2, mission=3, rune_marks=0, rune_step=0, marks=[0, 0])
    assert s["seed"] != 40
    action(22)
    step(20)
    tap(350, 260)
    tap(345, 80, True)
    assert expert_image() == blank, "manual revealed the new keypad"
    mark(0, 0)
    action(40)
    assert check(focus=2, mission=3, tab=1, rune_marks=0)["seed"] != s["seed"]

    # Swap roles, wires first. Drag out and back, release during a disconnect,
    # and press a wrong key twice before the error indicator has expired.
    start(True)
    wires()
    check(solved=1, focus=0)
    tap(350, 260)
    tap(345, 80, True)
    check(focus=2, tab=1)
    pt(70, 168, True, True)
    pt(70, 213, True, True)
    pt(70, 168, False, True)
    check(rune_marks=0)
    pt(350, 360, True)
    pt(131, 360, True)
    pt(350, 360, False)
    check(rune_step=0, errors=0)
    mark(3, 1)
    pt(350, 360, True)
    action(23)
    step(26)
    pt(350, 360, False)
    mark(0, 0)
    check(online=0, rune_marks=2048, rune_step=0)
    action(23)
    check(online=1, rune_marks=2048, rune_step=0)
    key(3)
    key(2)
    check(rune_step=1, rune_wrong=3, errors=1)
    save("11-wrong")
    key(2)
    key(0)
    check(rune_step=1, errors=1)
    step(35)
    check(rune_step=1, rune_wrong=0, errors=1)
    for i, k in enumerate((0, 1, 2)):
        key(k)
        check(rune_step=i+2, errors=1)
    check(phase="vent", solved=3)
    save("12-last")
    step(30)
    # Swapped sides and odd strike count both invert the field edge.
    action(26)
    check(vents=1, errors=1)
    action(22)
    step(20)
    action(21)
    check(phase="result", result=1, vents=2, errors=1)

    start()
    tap(350, 260)
    key(3)
    for i in range(3):
        key(2)
        check(errors=i+1, rune_step=1)
        step(36)
    check(phase="result", result=3, rune_wrong=3)
    save("13-review")
    action(44)
    s = check(phase="play", focus=2, mission=3, tab=1, rune_step=0, errors=0)
    action(40)
    assert check(phase="play", focus=2, mission=3, tab=1)["seed"] != s["seed"]
    step(3601)
    check(phase="result", result=2, rune_wrong=0)
    save("14-timeout")
    (out / "checks.json").write_text(json.dumps(checks, indent=2))
    print("rune simulation passed", len(checks), "checks", out)


with tempfile.TemporaryDirectory(prefix="snap-m5-") as tmp:
    game = host.GenericHostRuntime(project, Path(tmp))
    try:
        run(game)
    finally:
        game.close()

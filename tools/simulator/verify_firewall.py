"""Exercise both real 480x480 C views and record a deterministic two-finger run."""
import json
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/m4"
out.mkdir(parents=True, exist_ok=True)
host.prepare_project_assets(project)


def run(game):
    checks, events = [], []

    def step(n=1):
        for _ in range(n):
            game.step(False, False, False)

    def check(**expected):
        s = game.metadata()
        for key, value in expected.items():
            assert s[key] == value, (key, value, s, game.frames)
        if s["online"]:
            assert s["replica"][0] == s["replica"][1], s
        checks.append(s)
        return s

    def save(name):
        (out / (name + ".png")).write_bytes(game.frame())

    def action(code):
        events.append(dict(type="action", code=code, frame=game.frames))
        game.action(code, True)
        step()

    def pt(x, y, down, expert=False):
        x += 480 * (game.metadata()["agent"] ^ int(expert))
        track = int(expert)
        events.append(dict(type="pointer", track=track, x=x, y=y, pressed=down, frame=game.frames))
        game.pointer(track, x, y, down)
        step()

    def tap(x, y, expert=False):
        pt(x, y, True, expert)
        pt(x, y, False, expert)

    def drag(x, y, u, v, expert=False):
        pt(x, y, True, expert)
        pt(u, v, True, expert)
        pt(u, v, False, expert)

    def cell_xy(cell):
        row, col = divmod(cell, 5)
        return 187 + 56*col, 173 + 56*row

    def move(direction, pos, **expected):
        source = game.metadata()["pos"]
        target = source + {"u": -5, "d": 5, "l": -1, "r": 1}[direction]
        tap(*cell_xy(target))
        check(pos=pos, **expected)

    def match():
        check(layout=4, beacons=[1, 22], matched=0, chart=0)
        tap(240, 357, True)  # Bottom middle has both matching shapes.
        check(matched=1, chart=5, gate=0)

    def hold(gate, down=True):
        pt(140 if gate == 1 else 340, 438, down, True)
        check(gate=gate if down else 0)

    def start():
        action(43)
        check(phase="lobby", seed=40, mission=0, agent=0)
        tap(402, 167)
        tap(402, 167)
        tap(402, 167)
        check(mission=2)
        save("00-lobby")
        ready()

    def ready():
        tap(330, 410)
        tap(330, 410, True)
        check(phase="armed", ready=3)
        action(22)
        step(18)
        s = check(phase="play", focus=0, mission=2, errors=0)
        assert 149900 <= s["ms"] <= 150000

    def wait_phase(at):
        # One patrol cycle has 180 host frames.
        for _ in range(181):
            if at <= game.metadata()["elapsed"] % 6000 < at+34:
                return
            step()
        raise AssertionError(game.metadata())

    def expert_pixels():
        data, w, h = game.snapshot_rgb565()
        assert (w, h) == (960, 480)
        return b"".join(data[y*1920+960:y*1920+1920] for y in range(h))

    def field_legend():
        data, w, _ = game.snapshot_rgb565()
        return b"".join(data[2*(y*w+29):2*(y*w+137)] for y in range(202, 285))

    def check_beacon_graphics(layout, beacons):
        # Each marker colour must stay inside its symbol, with no caption below.
        data, width, _ = game.snapshot_rgb565()
        pixels = memoryview(data).cast("H")
        cx, cy = 480 + 96 + 144*(layout % 3), 216 + 141*(layout // 3)
        for cell in beacons:
            x = cx + 22*(cell % 5 - 2)
            y = cy + 22*(cell // 5 - 2)
            fx, fy = cell_xy(cell)
            color = pixels[fy*width+fx]
            assert pixels[y*width+x] == color, (layout, cell)
            u = cx - 64
            for v in range(cy-62, cy+63):
                for i, value in enumerate(pixels[v*width+u:v*width+u+128], u):
                    if value == color:
                        assert abs(i-x) <= 9 and abs(v-y) <= 9, (layout, cell, i, v)

    start()
    check(pos=15, goal=5, tab=0)
    save("01-overview")
    tap(148, 226, True)
    tap(350, 290)
    check(focus=2, tab=0, marks=[2, 0])
    save("02-invite")
    tap(350, 80, True)
    check(tab=1, pin=0)
    save("19-atlas")
    match()
    save("03-position")
    drag(187, 315, 243, 315, True)
    check(pin=17)
    before = expert_pixels()
    pt(*cell_xy(16), True)
    check(pos=15, errors=0, pin=17)
    save("17-pressed")
    pt(*cell_xy(16), False)
    check(pos=16, errors=0, pin=17)
    assert expert_pixels() == before, "expert saw a hidden robot move"
    move("r", 16, note=8, errors=0)
    hold(1)
    step(14)
    move("r", 17, gate=1, pin=17)
    save("04-hold")
    move("r", 18)
    hold(1, False)
    check(pos=18, errors=0)
    save("18-through-a")
    wait_phase(3000)
    check(laser=14)
    move("u", 13)
    save("05-patrol")
    move("l", 12)
    move("l", 11)
    hold(2)
    move("u", 6)
    save("06-gate-b")
    move("u", 1)
    hold(2, False)
    move("l", 0)
    move("d", 5, solved=2, errors=0)
    step(30)
    check(focus=0, solved=2)
    tap(350, 290)
    check(focus=0)
    tap(130, 280)
    tap(130, 80, True)
    check(focus=1, tab=0, marks=[2, 0])
    save("07-four")
    drag(128, 226, 341, 226)
    check(phase="vent", cut=[1, 0], solved=3)
    step(32)
    save("08-vent")
    check(can_snap=1, vents=0, cores=[0, 2])
    action(26)  # Seed 40: field bottom, expert top.
    check(phase="vent", can_snap=0, vents=1, poses=[3, 1])
    step(28)
    action(22)
    step(20)
    check(phase="vent", can_snap=1, vents=1, cores=[1, 0])
    save("08-second")
    action(21)
    step(40)
    end = check(phase="result", result=1, errors=0, solved=3, vents=2)
    save("09-success")
    (out / "end.json").write_text(json.dumps(end, indent=2))
    (out / "walkthrough.json").write_text(json.dumps(events, indent=2))
    (out / "frames.txt").write_text(str(game.frames))
    print("firewall walkthrough frames", game.frames, "hash", end["state_hash"])

    # Retry with exchanged roles and the opposite route. Wires first this time.
    tap(338, 417)
    check(phase="armed", seed=1080485223, pin=0, marks=[0, 0])
    tap(240, 417)
    tap(125, 410)
    check(agent=1, ready=0)
    ready()
    check(pos=4, goal=15)
    tap(120, 282)
    drag(335, 226, 123, 226)
    step(30)
    check(solved=1, focus=0)
    tap(350, 280)
    tap(350, 80, True)
    match()
    save("10-reversed")
    for cell in (3, 2, 1):
        move("l", cell)
    move("d", 1, note=9, errors=0)
    hold(2)
    move("d", 6)
    move("d", 11)
    hold(2, False)
    wait_phase(3000)
    move("r", 12)
    move("r", 13)
    move("d", 18)
    hold(1)
    move("l", 17)
    move("l", 16)
    hold(1, False)
    move("l", 15, solved=3, errors=0, phase="vent")
    step(32)
    check(can_snap=1, vents=0)
    action(21)  # Device 0 is now the expert.
    check(phase="vent", vents=1, agent=1, poses=[4, 2])
    action(22)
    step(21)
    check(can_snap=1, vents=1)
    action(26)
    step(40)
    check(phase="result", result=1, errors=0, agent=1, vents=2)

    # Local marks, ignored inputs, gate timeout, cancellation and link loss.
    start()
    tap(350, 80, True)
    tap(140, 438, True)
    check(gate=0, focus=0)
    tap(339, 290)
    tap(*cell_xy(16))
    tap(140, 438, True)
    check(gate=0, pos=15, errors=0, chart=0)
    drag(96, 218, 240, 357, True)
    check(chart=0)
    tap(240, 218, True)  # Only the diamond is in the right place.
    check(chart=2, matched=0, errors=0, note=16)
    save("20-mismatch")
    tap(240, 357, True)
    check(matched=0, gate=0)
    step(46)
    tap(240, 357, True)
    check(chart=5, matched=1, errors=0)
    tap(243, 315, True)
    check(pin=17)
    tap(243, 315, True)
    check(pin=0)
    # Self, diagonal, distant, row wrap and outside the grid are all inert.
    for cell in (15, 11, 17, 14, 5):
        tap(*cell_xy(cell))
        check(pos=15, note=0, errors=0)
    tap(153, 341)
    drag(*cell_xy(15), *cell_xy(16))
    drag(*cell_xy(16), *cell_xy(17))
    drag(*cell_xy(16), 446, 341)
    check(pos=15, note=0, errors=0)
    pt(*cell_xy(16), True)
    pt(*cell_xy(17), True)
    pt(*cell_xy(16), False)
    check(pos=15, note=0, errors=0)
    pt(*cell_xy(16), True)
    action(41)
    pt(*cell_xy(16), False)
    check(pos=15, errors=0)
    move("u", 15, errors=1, note=6)
    save("11-wall")
    # Finger jitter inside the target is fine. A hold never auto-repeats.
    pt(*cell_xy(16), True)
    pt(248, 345, True)
    step(32)
    check(pos=15, errors=1)
    pt(248, 345, False)
    tap(*cell_xy(16))
    check(pos=16, errors=1)
    hold(1)
    move("r", 17)
    hold(1, False)
    check(pos=16, note=10, errors=1)
    save("12-return")
    tap(140, 438, True)
    check(gate=0)
    step(63)
    hold(1)
    pt(140, 380, True, True)
    pt(140, 438, True, True)
    check(gate=0)
    step(65)
    check(gate=0, held=0)
    pt(140, 438, False, True)
    hold(1)
    move("r", 17)
    step(91)
    check(pos=16, gate=0, held=0, errors=1)
    step(65)
    check(gate=0, cool=[0, 0])
    pt(140, 438, False, True)
    hold(1)
    action(41)
    check(gate=0, held=0)
    step(61)
    hold(1)
    move("r", 17)
    tap(80, 165)
    check(focus=0, pos=16, gate=0)
    tap(350, 290)
    step(66)
    check(held=0, pos=16, goal=5, gate=0)
    pt(140, 438, False, True)
    hold(1)
    move("r", 17)
    ms = check()["ms"]
    action(23)
    step(30)
    assert check(online=0, gate=0, pos=16)["ms"] < ms
    save("13-offline")
    move("r", 16, errors=1)
    action(23)
    step(63)
    check(online=1, gate=0, held=0, pos=16, goal=5)
    hold(1)
    move("r", 17)
    move("r", 18)
    hold(1, False)
    wait_phase(3000)
    move("u", 13)
    wait_phase(4433)
    # A stationary player is hit as the laser moves. Discard the pending tap.
    pt(*cell_xy(12), True)
    step(3)
    pt(*cell_xy(12), False)
    check(pos=18, errors=2, note=7)
    save("14-laser")
    step(16)
    check(errors=2)
    move("u", 18, errors=3, result=3, phase="result")
    save("15-failed")

    # In the live preview the first pointer belongs to the gate. Each arrow
    # sends a full pointer list (including the stationary expert finger).
    start()
    tap(350, 290)
    tap(350, 80, True)
    match()
    move("r", 16)
    def right_key():
        x, y = cell_xy(game.metadata()["pos"] + 1)
        game.pointer(0, 620, 438, True)
        game.pointer(1, x, y, True)
        game.pointer(1, x, y, False)
        game.pointer(0, 620, 438, True)
        step()

    game.pointer(0, 620, 438, True)
    step(9)
    right_key()
    check(gate=1, pos=17)
    game.pointer(0, 620, 438, False)
    step()
    check(gate=0, pos=16, note=10, errors=0)
    step(63)
    game.pointer(0, 620, 438, True)
    step(10)
    right_key()
    check(gate=1, pos=17)
    step(13)
    right_key()
    check(gate=1, pos=18)
    game.pointer(0, 620, 438, False)
    step()
    check(gate=0, pos=18, errors=0)
    save("16-crossed")
    action(42)
    s = check(phase="play", mission=2, tab=1, focus=2)
    action(40)
    assert check(focus=2, mission=2, tab=1)["seed"] != s["seed"]
    # Independent reference routes. Use only on-screen controls. Each entry
    # covers 500 ms. Repeated cells are a safe wait for the beam to pass.
    cases = [
        (0, 4, [1, 22], 15, 5, [17, 6],
         [16, 21, 16, 17, 18, 18, 13, 12, 11, 6, 1, 0, 5]),
        (1, 5, [9, 22], 15, 24, [5, 8],
         [10, 5, 0, 1, 6, 7, 2, 3, 8, 13, 18, 23, 24]),
        (2, 3, [10, 16], 22, 5, [3, 18],
         [17, 22, 17, 22, 17, 22, 17, 18, 19, 14, 9, 4, 3, 2, 1, 6, 5]),
        (3, 1, [1, 19], 10, 2, [9, 12],
         [15, 10, 11, 12, 13, 13, 18, 19, 14, 9, 4, 3, 2]),
        (6, 2, [10, 19], 1, 2, [12, 15],
         [6, 1, 6, 1, 6, 1, 6, 11, 10, 15, 20, 20, 21, 22, 17, 12, 7, 2]),
        (8, 0, [9, 16], 4, 23, [6, 17],
         [3, 2, 7, 6, 5, 10, 15, 16, 17, 18, 23]),
    ]
    for deals, layout, beacons, start_cell, goal, doors, route in cases:
        action(64)
        for _ in range(deals):
            old = game.metadata()
            action(40)
            assert game.metadata()["layout"] != old["layout"]
        check(mission=2, layout=layout, beacons=beacons, goal=goal, pos=start_cell,
              phase="play", focus=2, tab=1, chart=0, matched=0, errors=0)
        legend = field_legend()
        check_beacon_graphics(layout, beacons)
        save(f"atlas-{layout+1}-before")
        tap(96 + 144*(layout % 3), 216 + 141*(layout // 3), True)
        check(matched=1, chart=layout+1)
        assert field_legend() == legend, "field sidebar disclosed the beacon positions"
        save(f"atlas-{layout+1}-map")
        before = expert_pixels()
        step(46)
        assert expert_pixels() == before, "expert saw patrol movement"
        period = [6000, 9000, 6000, 9000, 6000, 12000][layout]
        for _ in range(period // 33 + 2):
            if game.metadata()["elapsed"] % period < 34:
                break
            step()
        assert game.metadata()["elapsed"] % period < 34
        gate, opened = 0, set()
        for i, cell in enumerate(route):
            frame = game.frames
            if cell in doors:
                gate = doors.index(cell) + 1
                hold(gate)
                opened.add(gate)
            if game.metadata()["pos"] != cell:
                tap(*cell_xy(cell))
            if gate and cell not in doors:
                hold(gate, False)
                gate = 0
            check(pos=cell, errors=0, matched=1)
            step(15 - (game.frames - frame))
            if i == 4:
                save(f"atlas-{layout+1}-run")
        assert opened == {1, 2}
        check(errors=0, solved=2, pos=goal, gate=0)
    print("six atlas maps cleared through native controls")
    (out / "checks.json").write_text(json.dumps(checks, indent=2))
    print("firewall simulation passed", len(checks), "checks", out)


with tempfile.TemporaryDirectory(prefix="snap-m4-") as tmp:
    game = host.GenericHostRuntime(project, Path(tmp))
    try:
        run(game)
    finally:
        game.close()

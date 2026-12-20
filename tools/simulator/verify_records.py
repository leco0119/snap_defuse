"""Verify two independent score books through real input and a fresh native instance."""
import json
import os
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/records"
out.mkdir(exist_ok=True, parents=True)
walk = json.loads(Path(__file__).with_name("walkthrough.json").read_text())
states = {}


def tick(count=1):
    for _ in range(count):
        game.step(False, False, False)


def action(code):
    game.action(code, True)
    tick()


def tap(x, y=416):
    for down in (True, False):
        game.pointer(int(x >= 480), x, y, down)
        tick()


def check(name, **fields):
    state = game.metadata()
    assert state["replica"][0] == state["replica"][1]
    for key, value in fields.items():
        assert state[key] == value, (name, key, state[key], value)
    states[name] = state
    (out / (name + ".png")).write_bytes(game.frame())


def clear(wait):
    start = game.frames
    for event in walk:
        if event["frame"] == 822:
            tick(wait)
        tick(event["frame"] - (game.frames - start) + (wait if event["frame"] >= 822 else 0))
        if event["type"] == "action":
            action(event["code"])
        else:
            game.pointer(event["track"], event["x"], event["y"], event["pressed"])
            tick()
    tick(54)


host.prepare_project_assets(project)
with tempfile.TemporaryDirectory(prefix="snap-records-") as tmp:
    folder = Path(tmp)
    path = folder / "test-scores.bin"
    os.environ.pop("SNAP_DEFUSE_DEMO", None)
    os.environ["SNAP_DEFUSE_SAVE"] = str(path)
    game = host.GenericHostRuntime(project, folder)
    try:
        action(34)
        tick(38)
        check("preview", phase="result", stars=3, best_cs=[0, 0])
        assert not path.exists()
        clear(1800)
        check("first", phase="result", stars=2, best_cs=[8850, 8850],
              best_stars=[2, 2], record=1, previous_cs=0)
        assert path.is_file(), "interactive host did not persist scores"
        tap(90)
        check("lobby", phase="lobby", best_cs=[8850, 8850])
        tap(124)
        check("swap", phase="lobby", agent=1, best_stars=[2, 2])
        clear(0)
        check("faster", phase="result", can_next=1, stars=3, record=1, previous_cs=8850,
              best_cs=[2850, 2850], best_stars=[3, 3])
        tap(480+235)
        check("next", phase="armed", mission=3, ready=3, best_cs=[0, 0])
        action(22)
        tick(19)
        check("runes", phase="play", mission=3, errors=0, solved=0)
    finally:
        game.close()
    game = host.GenericHostRuntime(project, folder, generation=1)
    try:
        tick(36)
        action(20)
        check("restored", phase="lobby", best_cs=[2850, 2850], best_stars=[3, 3])
        saved = path.read_bytes()
        clear(0)
        check("tie", phase="result", record=0, stars=3, previous_cs=2850)
        tap(375)
        check("retry", phase="armed", mission=0, ready=3, best_stars=[3, 3])
        action(35)
        tick(38)
        check("failure", phase="result", can_next=0, stars=0, record=0, best_cs=[2850, 2850])
        action(60)
        tick(40)
        check("practice", practice=1, stars=0, best_cs=[0, 0])
        assert path.read_bytes() == saved
    finally:
        game.close()
(out / "checks.json").write_text(json.dumps(states, indent=2), encoding="utf-8")
print("records verified", len(states), "native states with real taps, replay and restart")

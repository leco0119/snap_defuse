"""Exercise physical saves through the native two-screen simulator, including a spare unit."""
import binascii
import json
import os
import struct
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/progress"
out.mkdir(exist_ok=True, parents=True)
states = {}


def fixture(entries):
    """Construct a v1 test save. The C module owns all real reads, writes and merges."""
    body = b"SD\x01\x0b" + b"".join(struct.pack("<HB", *entries.get(i, (0, 0))) for i in range(11))
    return body + struct.pack("<H", binascii.crc_hqx(body, 0xffff))


a = fixture({0: (2850, 2), 1: (4525, 2)})
b = fixture({0: (3450, 3), 3: (5700, 3)})
c = fixture({0: (2525, 1), 2: (9000, 2)})
ab = fixture({0: (2850, 3), 1: (4525, 2), 3: (5700, 3)})
abc = fixture({0: (2525, 3), 1: (4525, 2), 2: (9000, 2), 3: (5700, 3)})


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
    m = game.metadata()
    assert m["replica"][0] == m["replica"][1], (name, m["replica"])
    for key, expected in fields.items():
        assert m[key] == expected, (name, key, m[key], expected)
    states[name] = m
    (out / (name + ".png")).write_bytes(game.frame())


def join(name, time_cs, stars, mask):
    action(20)
    tick(2)
    check(name, phase="lobby", merged=1, best_cs=[time_cs] * 2,
          best_stars=[stars] * 2, cleared=[mask] * 2)


def pull():
    action(22)
    tick(21)
    assert game.metadata()["phase"] == "pair"


def clear():
    start = game.frames
    lobby_tx = None
    for event in json.loads(Path(__file__).with_name("walkthrough.json").read_text()):
        tick(event["frame"] - (game.frames - start))
        if event["type"] == "action":
            action(event["code"])
        else:
            game.pointer(event["track"], event["x"], event["y"], event["pressed"])
            tick()
        m = game.metadata()
        if m["phase"] == "lobby" and m["merged"]:
            lobby_tx = m["profile_tx"]
        if m["phase"] in ("play", "vent"):
            assert m["profile_tx"] == lobby_tx and not m["merged"]
    tick(54)
    assert lobby_tx and all(n > old for n, old in zip(game.metadata()["profile_tx"], lobby_tx))


host.prepare_project_assets(project)
with tempfile.TemporaryDirectory(prefix="snap-progress-") as tmp:
    folder = Path(tmp)
    path = folder / "test.bin"
    os.environ.pop("SNAP_DEFUSE_DEMO", None)
    os.environ["SNAP_DEFUSE_SAVE"] = str(path)
    path.write_bytes(a + b + c)
    # Keep restart tests out of the live simulator's host_game_0, 1, 2...
    # namespace. Windows can keep a hot-reloaded DLL locked across builds.
    base = 100 + 4 * os.getpid() if os.name == "nt" else 0
    game = host.GenericHostRuntime(project, folder, generation=base)
    try:
        tick(36)
        check("before", phase="pair", units=[0, 1], best_cs=[2850, 3450],
              best_stars=[2, 3], cleared=[3, 9], profile_tx=[0, 0], merged=0)
        join("ab", 2850, 3, 11)
        assert path.read_bytes() == ab + ab + c
        action(63)  # Cannot switch units during a session.
        tap(120)
        check("swap", units=[0, 1], agent=1, merged=1, best_cs=[2850, 2850], best_stars=[3, 3])
        action(23)
        tick(50)
        check("offline", online=0, merged=0, best_cs=[2850, 2850], best_stars=[3, 3])
        action(23)
        tick(4)
        check("reconnect", online=1, merged=1, agent=1, cleared=[11, 11])
        assert game.metadata()["profile_tx"][0] > states["swap"]["profile_tx"][0]
        pull()
        action(63)
        check("ac_before", units=[0, 2], best_cs=[2850, 2525], best_stars=[3, 1],
              cleared=[11, 5], merged=0)
        join("ac", 2525, 3, 15)
        assert path.read_bytes() == abc + ab + abc
        tap(480 + 120)
        check("ac_swap", agent=1, merged=1, best_cs=[2525, 2525], best_stars=[3, 3])
        # Lobby positions now follow the campaign, while the save IDs stay stable.
        for i, steps, time_cs, stars in ((3, 1, 5700, 3), (2, 2, 9000, 2), (1, 7, 4525, 2)):
            for _ in range(steps):
                tap(480 + 400, 170)
            check("card_" + str(i + 1), mission=i, best_cs=[time_cs] * 2, best_stars=[stars] * 2)
        pull()
        action(62)
        check("bc_before", units=[1, 2], best_cs=[2850, 2525], cleared=[11, 15], merged=0)
        join("bc", 2525, 3, 15)
        assert path.read_bytes() == abc * 3
    finally:
        game.close()

    game = host.GenericHostRuntime(project, folder, generation=base + 1)
    try:
        tick(36)
        check("restored", phase="pair", units=[0, 1], best_cs=[2525, 2525],
              best_stars=[3, 3], cleared=[15, 15], profile_tx=[0, 0])
        clear()
        check("result", phase="result", merged=1, record=0, previous_cs=2525,
              best_cs=[2525, 2525], best_stars=[3, 3])
        assert path.read_bytes() == abc * 3
    finally:
        game.close()

    path.write_bytes(a + b)  # A legacy simulator file with no spare record.
    game = host.GenericHostRuntime(project, folder, generation=base + 2)
    try:
        tick(36)
        action(63)
        check("empty", units=[0, 2], cleared=[3, 0], best_cs=[2850, 0])
        join("inherit", 2850, 2, 3)
        assert path.read_bytes() == a + b + a
    finally:
        game.close()

    example = folder / "example.bin"
    example.write_bytes(a + b + c)
    os.environ["SNAP_DEFUSE_DEMO"] = str(example)
    game = host.GenericHostRuntime(project, folder, generation=base + 3)
    try:
        tick(36)
        join("demo", 2850, 3, 11)
        pull()
        action(63)
        join("demo_ac", 2525, 3, 15)
        action(4)
        tick(36)
        check("demo_reset", phase="pair", units=[0, 1], best_cs=[2850, 3450], best_stars=[2, 3])
        assert example.read_bytes() == a + b + c and path.read_bytes() == a + b + a
    finally:
        game.close()

(out / "checks.json").write_text(json.dumps(states, indent=2), encoding="utf-8")
(out / "demo.bin").write_bytes(a + b + c)
print("progress verified", len(states), "native states, A+B, swaps, reconnect, A+C, B+C, restart, result, v1")

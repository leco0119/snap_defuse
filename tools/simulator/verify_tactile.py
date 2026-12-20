"""Two pointer tracks, virtual gravity and native RGB565 frames for campaign L3."""
import json
import math
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host

out = project / "build-host/tactile"
out.mkdir(parents=True, exist_ok=True)
host.prepare_project_assets(project)


def run(game):
    checks, events = [], []

    def step(count=1):
        for _ in range(count):
            game.step(False, False, False)

    def check(**expected):
        s = game.metadata()
        for key, value in expected.items():
            assert s[key] == value, (key, value, s, game.frames)
        if s["online"]:
            assert s["replica"][0] == s["replica"][1]
        checks.append(s)
        return s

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

    def imu(roll=0, pitch=0, frames=12):
        a, b = math.radians(roll), math.radians(pitch)
        x, y, z = math.sin(a), math.sin(b), math.cos(a) * math.cos(b)
        events.append(dict(type="imu", x=x, y=y, z=z, frame=game.frames))
        game.imu(x, y, z)
        step(frames)
        check(tilt=[roll, pitch])

    def start(swapped=False, example=False):
        if example:
            action(38)
            step(36)
            action(20)
        else:
            action(43)
        check(phase="lobby", mission=0, seed=1499 if example else 40)
        for _ in range(2):
            tap(401, 168)
        check(mission=4)
        if swapped:
            tap(110, 414, True)
            check(agent=1)
        elif not example:
            save("00-lobby")
        tap(334, 410)
        tap(334, 410, True)
        check(phase="armed", ready=3)
        action(22)
        step(18)
        s = check(phase="play", focus=0, errors=0, solved=0, band=0)
        assert 134900 <= s["ms"] <= 135000

    def gravity():
        pt(134, 298, True)
        step(13)
        check(press=1, hold_ms=350)
        imu(pitch=48)
        pt(134, 298, False)
        check(press=0, errors=0)

    # Seed 40: yellow VENT, green strip, pitch >= 40, digit 2.
    start()
    save("01-deck")
    tap(128, 270)
    check(focus=1, tab=0)
    save("02-gravity")
    pt(135, 298, True)
    step(13)
    check(press=1, hold_ms=350)
    save("03-strip")
    tap(350, 355, True)
    check(marks=[3, 0], press=1)
    imu(pitch=48)
    check(tilt=[0, 48], pose_locked=1, press=1, solved=0)
    save("04-lock")
    pt(135, 298, False)
    check(solved=1, press=0, errors=0)
    step(30)
    tap(345, 268)
    tap(331, 81, True)
    check(focus=2, tab=1, marks=[3, 0])
    save("05-pulse")
    tap(315, 382)
    check(solved=1, band=0)
    # Short-long-long = 4, FRK +1, U +1.
    tap(233, 239)
    check(playback=1, beats=[140, 420, 420], gap=180)
    save("06-playing")
    tap(233, 239)
    tap(325, 294)
    tap(302, 375)
    check(playback=1, band=6, solved=1)
    step(56)
    check(play_ms=0, beats=[0, 0, 0])
    tap(233, 239)
    check(playback=2, beats=[140, 420, 420])
    step(56)
    tap(120, 295, True)
    tap(115, 80, True)
    check(tab=0, marks=[3, 4])
    tap(325, 81, True)
    pt(66, 328, True)
    pt(220, 325, True)
    pt(315, 325, False)
    check(tab=1, marks=[3, 4], band=6, solved=1)
    save("07-tune")
    tap(306, 377)
    check(phase="vent", solved=3, errors=0, can_snap=1)
    step(30)
    save("08-vent")
    action(26)
    check(phase="vent", vents=1)
    action(22)
    step(20)
    action(21)
    step(40)
    end = check(phase="result", vents=2, result=1, errors=0)
    save("09-success")
    (out / "end.json").write_text(json.dumps(end, indent=2))
    (out / "walkthrough.json").write_text(json.dumps(events, indent=2))
    (out / "frames.txt").write_text(str(game.frames))
    print("tactile walkthrough frames", game.frames, "hash", end["state_hash"])

    tap(325, 413, True)
    fresh = check(phase="armed", mission=4, round=2, band=0, playback=0, marks=[0, 0])
    assert fresh["seed"] != 40
    action(22)
    step(20)
    check(phase="play", solved=0)
    # Swap roles, solve pulses first. Cancel out-of-bounds drags, lose the
    # link during playback, then again while holding the physical button.
    start(True)
    tap(320, 250)
    tap(335, 80, True)
    tap(230, 235)
    action(23)
    step(28)
    check(online=0, play_ms=0)
    action(23)
    pt(126, 310, True)
    pt(316, 230, True)
    pt(396, 310, False)
    check(band=0)
    tap(316, 310)
    tap(67, 166)
    tap(322, 262)
    check(band=6)
    tap(316, 379)
    check(solved=2, errors=0)
    step(31)
    tap(133, 272)
    pt(134, 298, True)
    step(13)
    pt(329, 298, True)
    pt(134, 298, False)
    check(press=0, solved=2, errors=0)
    pt(134, 298, True)
    action(23)
    step(28)
    pt(134, 298, False)
    action(23)
    check(press=0, solved=2, errors=0)
    gravity()
    check(solved=3, phase="vent")
    action(25)
    action(22)
    step(19)
    action(20)
    check(phase="result", result=1, errors=0)

    # Seed 1499: blue DETONATE, 4 batteries -> tap. A pressed retry is ignored.
    start(example=True)
    tap(115, 250)
    pt(134, 298, True)
    step(13)
    pt(134, 298, False)
    check(tp_error=1, errors=1)
    tap(134, 298)
    check(errors=1, solved=0)
    step(35)
    tap(134, 298)
    check(solved=1)
    step(30)
    tap(330, 250)
    tap(315, 81, True)
    tap(65, 311)
    tap(356, 381)
    check(errors=2, tp_error=5)
    save("10-wrong")
    tap(356, 381)
    check(errors=2)
    step(35)
    tap(356, 381)
    step(31)
    check(phase="result", result=3, errors=3)
    save("11-review")

    start()
    tap(130, 250)
    tap(134, 298)
    check(errors=1, tp_error=2)
    step(35)
    pt(134, 298, True)
    step(13)
    pt(134, 298, False)
    check(errors=2, tp_error=3)
    step(754)
    pt(134, 298, True)
    imu(pitch=45)
    pt(134, 298, False)
    check(phase="result", errors=3, result=3, tp_error=4)
    step(31)
    save("12-timing")
    action(46)
    check(phase="play", mission=4, tab=0, focus=1, seed=40, marks=[0, 0])
    pt(135, 295, True)
    step(13)
    action(41)
    pt(135, 295, False)
    check(press=0, solved=0, errors=0)
    action(45)
    fresh = check(phase="play", mission=4, tab=0, focus=1, band=0, playback=0)
    action(40)
    assert check(focus=1, mission=4, tab=0)["seed"] != fresh["seed"]
    step(4051)
    check(phase="result", result=2)
    save("13-timeout")

    # Crossing 40 degrees once is required. The two 39-degree readings look
    # identical, but only the second hold has earned the release margin.
    action(46)
    pt(134, 298, True)
    imu(pitch=39)
    check(press=1, hold_ms=350, pose_locked=0)
    save("14-before-lock")
    pt(134, 298, False)
    check(errors=1, tp_error=3, pose_locked=0)
    step(35)
    pt(134, 298, True)
    step(13)
    check(pose_locked=0)
    imu(pitch=40)
    check(pose_locked=1)
    imu(pitch=39, frames=6)
    check(pose_locked=1)
    save("15-release-margin")
    pt(134, 298, False)
    check(errors=1, solved=1, pose_locked=0)
    save("16-release-ok")

    action(46)
    pt(134, 298, True)
    imu(pitch=40)
    imu(pitch=37)
    check(pose_locked=1)
    imu(pitch=36)
    check(pose_locked=0)
    imu(pitch=39)
    check(pose_locked=0)
    imu(pitch=40)
    check(pose_locked=1)
    action(41)
    pt(134, 298, False)
    imu(pitch=39)
    pt(134, 298, True)
    step(13)
    check(pose_locked=0, errors=0)
    imu(pitch=40)
    check(pose_locked=1)
    action(23)
    check(online=0, press=0, pose_locked=0)
    action(23)

    action(47)
    check(seed=40, focus=2, tab=1, marks=[0, 0], band=0, errors=0)
    save("17-manual")
    tap(120, 295, True)
    check(marks=[0, 4], band=0)
    tap(120, 295, True)
    check(marks=[0, 0], band=0)
    # No mark needed to apply both bonuses and solve the pulse first.
    tap(315, 312)
    tap(306, 377)
    check(solved=2, errors=0, band=6)
    (out / "checks.json").write_text(json.dumps(checks, indent=2))
    print("tactile simulation passed", len(checks), "checks", out)


with tempfile.TemporaryDirectory(prefix="snap-tactile-") as tmp:
    game = host.GenericHostRuntime(project, Path(tmp))
    try:
        run(game)
    finally:
        game.close()

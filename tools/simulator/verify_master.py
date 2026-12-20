"""Exercise both four-card missions, regular and rotated contacts and a failed retry."""
import math
from campaign import run_campaign


def run(sim):
    def grid():
        sim.action(55)
        s = sim.check(phase="play", slots=4, seed=1942, mission=8, solved=0, focus=0)
        assert 179900 <= s["ms"] <= 180000
        sim.save("01-grid")
        sim.open_slot(1)
        sim.tap(158, 316, True)
        sim.drag(136, 362, 181, 362)
        sim.step(30)
        sim.check(solved=1, errors=0, marks=[3, 0])
        sim.check(cards=[1, 5, 6, 8])
        sim.open_slot(2)
        sim.tab(2)
        sim.pt(134, 298, True)
        sim.step(13)
        x, z = math.sin(math.radians(35)), math.cos(math.radians(35))
        sim.events.append(dict(type="imu", x=x, y=0, z=z, frame=sim.game.frames))
        sim.game.imu(x, 0, z)
        sim.step(11)
        sim.check(pose_locked=1, tilt=[35, 0])
        for _ in range(310):
            seconds = (sim.game.metadata()["ms"]+99)//1000
            if "5" in f"{seconds//60}:{seconds%60:02}":
                break
            sim.step()
        sim.pt(134, 298, False)
        sim.step(30)
        sim.check(solved=3, errors=0)
        sim.open_slot(3)
        sim.tab(3)
        sim.tap(233, 239)
        sim.check(playback=1, beats=[140, 420, 140])
        sim.step(56)
        sim.tap(265, 325)
        sim.check(band=5)
        sim.save("02-pulse")
        sim.tap(305, 379)
        sim.step(30)
        sim.check(solved=7, errors=0, phase="play", can_snap=0)
        sim.save("03-three")
        sim.lock(4)
        sim.check(phase="vent", solved=15, vents=0, can_snap=1, errors=0)
        sim.save("04-rotated")
        sim.action(27)  # Both left, independent of the two devices' roles.
        sim.step(35)
        sim.check(phase="vent", vents=1, rotation=180, can_snap=0, errors=0)
        sim.action(22)
        sim.step(20)
        sim.check(vents=1, can_snap=1)

    # Use both inverted contacts. Keeping the first contact never advances twice.
    grid()
    sim.action(28)
    sim.step(40)
    sim.check(phase="result", vents=2, solved=15, rotation=180, result=1, errors=0)
    sim.save("grid-success")

    # Swap devices, then solve the other set in a different order.
    sim.action(43)
    for _ in range(8):
        sim.tap(401, 167)
    sim.check(phase="lobby", mission=9, slots=4, seed=0, cards=[0]*4)
    sim.save("lobby-critical")
    sim.tap(117, 414, True)
    sim.tap(315, 407)
    sim.tap(315, 407, True)
    sim.check(phase="armed", agent=1, ready=3)
    sim.action(22)
    sim.step(19)
    s = sim.check(phase="play", solved=0, focus=0, split=[0, 0, 0, 0])
    assert 164800 <= s["ms"] <= 165000
    sim.save("05-critical")
    sim.open_slot(2)
    sim.tab(2)
    sim.pt(134, 298, True)
    sim.step(13)
    sim.tap(350, 355, True)
    sim.tilt(43)
    sim.tilt(38)
    sim.check(marks=[0, 3])
    sim.save("06-gravity")
    sim.pt(134, 298, False)
    sim.step(30)
    sim.check(solved=2, errors=0)
    # The gate must close on disconnect without losing the chart, the pin
    # or the completed gravity card when we switch to the other console.
    sim.open_slot(3)
    sim.tab(3)
    sim.match_map()
    sim.tap(242, 315, True)
    sim.pt(140, 438, True, True)
    pos = sim.check(gate=1, pin=17)["pos"]
    sim.action(23)
    sim.step(28)
    sim.check(online=0, gate=0, solved=2)
    sim.pt(140, 438, False, True)
    sim.action(23)
    sim.step(10)
    sim.check(online=1, gate=0, pos=pos, matched=1, pin=17, solved=2)
    sim.back()
    sim.lock(4)
    sim.check(solved=10, delta_ms=200, phase="play")
    sim.open_slot(1)
    sim.tab(1)
    for n, i in enumerate([3, 0, 1, 2]):
        sim.tap(131+217*(i % 2), 248+112*(i//2))
        sim.check(rune_step=n+1, errors=0)
    sim.step(30)
    sim.check(solved=11, phase="play", errors=0)
    sim.open_slot(3)
    sim.tab(3)
    sim.check(matched=1)
    sim.tab(4)
    sim.tab(2)
    sim.tab(3)
    sim.check(marks=[0, 3], pin=17, rune_step=4, aim=[15, 8])
    sim.save("07-map")
    sim.firewall()
    s = sim.check(phase="vent", can_snap=1, solved=15, errors=0, vents=0)
    assert min(s["split"]) > 0 and sum(s["split"]) <= s["elapsed"]
    sim.save("08-upright")
    sim.action(25)
    sim.check(phase="vent", vents=1, rotation=0, can_snap=0)
    sim.action(22)
    sim.step(20)
    sim.check(phase="vent", vents=1, can_snap=1)
    sim.action(20)
    sim.step(40)
    end = sim.check(phase="result", vents=2, solved=15, result=1, errors=0, split=s["split"])
    sim.finish(end)

    sim.tap(330, 404, True)
    s = sim.check(phase="armed", round=2, mission=9, solved=0, marks=[0, 0], pin=0,
                  split=[0, 0, 0, 0], rune_step=0, delta_ms=0, first=0, errors=0)
    assert s["seed"] == 0 and s["cards"] == [0]*4
    sim.action(22)
    sim.step(19)
    replay = sim.check(phase="play", mission=9)
    assert replay["seed"] != 40 and replay["cards"] != end["cards"]
    grid()
    sim.action(25)  # Correct local edge, wrong rotation.
    sim.step(80)
    sim.check(phase="vent", errors=1, retry_dock=1, vents=1, can_snap=0)
    sim.action(22)
    sim.step(12)
    sim.check(can_snap=0)
    sim.step(8)
    sim.check(can_snap=1, errors=1, vents=1)
    sim.save("10-retry")
    sim.action(29)  # One strike flips both edges.
    sim.step(40)
    sim.check(phase="result", vents=2, solved=15, errors=1, result=1)

    sim.action(57)
    sim.open_slot(1)
    for i in range(2):
        sim.tap(131, 248)
        sim.check(errors=i+1, rune_wrong=1)
        sim.step(35)
    sim.check(phase="result", result=3, errors=2)
    sim.save("11-review")
    for code, mission in [(54, 8), (56, 9)]:
        sim.action(code)
        s = sim.check(mission=mission, slots=4, solved=0, focus=0)
        if not s["maze_slot"]:
            sim.open_slot(4)
        sim.tab(4)
        sim.action(40)
        after = sim.check(mission=mission, tab=3, errors=0)
        assert after["seed"] != s["seed"] and after["cards"] != s["cards"]
        if after["maze_slot"]:
            sim.tap(335, 365)
            sim.check(focus=0, maze_slot=4)
        else:
            if not after["focus"]:
                sim.open_slot(4)
            if after["sync_slot"] == 4:
                sim.tap(391, 355)
                sim.check(first=1)
            else:
                sim.match_map()
                sim.check(map_slot=4, matched=1)
        sim.action(23)
        sim.step(28)
        sim.check(online=0, first=0)
        sim.action(23)
        sim.step(10)
        sim.check(online=1, first=0)
        sim.step(5401)
        sim.check(phase="result", errors=0, result=2)
        sim.save(f"timeout-{mission}")


run_campaign("master", run)

"""Replay the independent maze drill and the entire no-fault mission."""
import math
from campaign import run_campaign


def run(sim):
    def lean(x, y, frames):
        roll, pitch = math.radians(x), math.radians(y)
        a, b = math.tan(roll), math.tan(pitch)/math.cos(roll)
        sim.events.append(dict(type="imu", x=a, y=b, z=1, frame=sim.game.frames))
        sim.game.imu(a, b, 1)
        sim.step(frames)

    def entry():
        sim.action(59)
        state = sim.check(slots=4, focus=0, solved=0, mission=10, seed=40, practice=0)
        assert 149900 <= state["ms"] <= 150000
        sim.tap(340, 360)
        sim.tab(4)
        sim.check(phase="play", solved=0, errors=0, focus=0)
        sim.save("01-locked")
        sim.check(cards=[5, 6, 8, 9])
        sim.gravity40(1)
        sim.check(solved=1)
        sim.pulse40(2)
        sim.check(solved=3)
        sim.lock(3)
        sim.check(solved=7, can_snap=0, phase="play", focus=0)
        sim.save("02-unlocked")
        sim.open_slot(4)
        sim.check(solved=7, maze=0, hit=0, ball=[4400, 22200])
        sim.step(12)
        sim.check(maze=1, axes=[0, 0])

    def path():
        # Hold the default 16 degrees. Meet the opposing slots, then fly
        # up-right through the staggered pair before the return sweep.
        lean(0, 16, 26)
        s = sim.check(maze=1, axes=[0, 16], relay=0)
        lean(0, 0, round((1150-s["clock"])*0.03))
        lean(16, 0, 25)
        sim.check(maze=1, axes=[16, 0], relay=0, hit=0)
        sim.save("03-crossing")
        lean(16, 0, 30)
        s = sim.check(maze=1, axes=[16, 0], relay=0)
        assert abs(s["ball"][0]-19000)<200 and abs(s["ball"][1]-15300)<200
        lean(0, 0, 14)
        sim.check(maze=1, relay=1)
        sim.save("04-relay")
        lean(16, 16, 26)
        sim.check(axes=[16, 16], maze=1, relay=1)
        sim.save("05-diagonal")
        lean(16, 16, 15)
        lean(16, 0, 28)
        lean(0, 0, 14)
        sim.check(phase="play", maze=3, hit=0, first=0)
        sim.save("06-docked")

    def finish():
        sim.pt(330, 419, True)
        sim.step(5)
        sim.pt(330, 419, True, True)
        sim.pt(330, 419, False)
        sim.pt(330, 419, False, True)
        sim.step(32)
        sim.check(maze=4, delta_ms=200, errors=0, first=0)

    # Standalone practice. Use both screen assignments, collide and recover.
    sim.action(61)
    sim.check(practice=1, agent=1, maze=0)
    lean(4, 0, 30)
    sim.check(maze=0, ball=[4400, 22200])
    lean(0, 0, 11)
    lean(-20, 0, 12)
    sim.check(maze=2, hit=1, errors=0)
    sim.save("practice-hit")
    lean(0, 0, 42)
    sim.check(maze=1, hit=0, ball=[4400, 22200])
    lean(14, 0, 8)
    before = sim.check(maze=1, axes=[14, 0])
    sim.action(23)
    sim.step(50)
    sim.check(online=0, maze=0, ball=before["ball"], clock=before["clock"])
    sim.action(23)
    sim.check(online=1, maze=0, ball=before["ball"], axes=[0, 0])
    sim.step(14)
    sim.check(maze=1, ball=before["ball"])
    sim.action(61)
    sim.step(12)
    sim.check(maze=1, agent=1)
    path()
    sim.tap(330, 419, True)
    sim.step(23)
    sim.tap(330, 419)
    s = sim.check(phase="play", first=0, maze=3, errors=0)
    assert s["delta_ms"] > 650
    finish()
    sim.check(practice=1, phase="play", solved=0, vents=0)

    # A full campaign run cannot award points for a training checkpoint.
    entry()
    sim.save("03-maze")
    path()
    finish()
    s = sim.check(phase="vent", vents=0, solved=15, errors=0, can_snap=1, practice=0)
    assert min(s["split"])>0 and sum(s["split"])<=s["elapsed"]
    sim.save("07-vent")
    sim.action(26)
    sim.check(vents=1, can_snap=0, errors=0)
    sim.action(22)
    sim.step(20)
    sim.check(vents=1, can_snap=1)
    sim.action(21)
    sim.step(40)
    end = sim.check(phase="result", result=1, vents=2, solved=15, errors=0)
    sim.finish(end)

    # On the same board, moving right before gaining height trips the
    # long returning laser. Only the practice checkpoint survives the hit.
    sim.action(60)
    sim.step(10)
    lean(0, 16, 26)
    lean(0, 0, 8)
    lean(16, 0, 55)
    lean(0, 0, 14)
    sim.check(maze=1, relay=1, practice=1)
    lean(16, 0, 28)
    sim.check(maze=2, relay=1, hit=3, errors=0)
    sim.save("sweep-hit")
    lean(0, 0, 45)
    sim.check(maze=1, relay=1, hit=0, ball=[19000, 16400])

    entry()
    lean(20, 0, 50)
    sim.check(phase="result", maze=2, result=3, hit=2, errors=1, solved=7)
    sim.save("10-crash")
    sim.step(36)
    sim.save("11-review")
    entry()
    s = sim.check(maze=1)
    sim.action(23)
    sim.step(35)
    t = sim.check(online=0, ball=s["ball"], clock=s["clock"])
    assert s["ms"]-t["ms"] >= 1100
    sim.action(23)
    sim.step(14)
    remaining = sim.check(online=1, maze=1)["ms"]
    # Check the last second before expiry as well as the timeout itself.
    sim.step((remaining - 1000) * 30 // 1000)
    assert 0 < sim.check(phase="play", errors=0)["ms"] <= 1034
    sim.step(32)
    sim.check(phase="result", result=2, errors=0, ms=0)
    sim.action(58)
    old = sim.check(phase="play", mission=10, solved=0, focus=0)
    sim.action(40)
    assert sim.check(mission=10, phase="play", focus=0)["seed"] != old["seed"]


run_campaign("maze", run)

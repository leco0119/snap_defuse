"""Select each course through the native lobby and replay both checkpoints."""

import json
from campaign import run_campaign
from maze_routes import leg, pad, pose, strike
from verify_balance import trigger


def run(sim):
    root = sim.out
    for course in range(1, 7):
        out = root / f"{course:02}"
        out.mkdir(exist_ok=True)
        sim.out = out
        frame = sim.game.frames
        sim.events.clear()
        sim.action(4)
        sim.action(43)
        sim.tap(80, 167)
        sim.check(phase="lobby", practice=1, maze_map=1)
        # Only the field player can change maps. Changing maps cancels ready.
        sim.tap(400, 280, True)
        sim.check(maze_map=1)
        sim.tap(315, 407, True)
        sim.check(ready=2)
        sim.tap(144 if course == 1 else 80 + (course - 1) * 64, 280)
        sim.check(ready=0)
        if course == 1:
            sim.tap(80, 280)
        sim.check(maze_map=course, ready=0)
        if course % 2 == 0:
            sim.tap(117, 414, True)
        agent = int(course % 2 == 0)
        sim.check(phase="lobby", agent=agent, maze_map=course)
        sim.save("lobby")
        sim.tap(315, 407)
        sim.tap(315, 407, True)
        sim.check(phase="armed", ready=3, maze_map=course)
        sim.action(22)
        sim.step(19)
        sim.check(phase="play", maze=0, practice=1, maze_map=course, ball=pad(course, 0))
        sim.step(12)
        sim.check(maze=1, errors=0)
        sim.save("entry")
        for side in range(2):
            strike(sim)
            sim.check(maze=2, relay=side, errors=0, maze_map=course)
            sim.save(f"hit-{side}")
            pose(sim, 0, 0, 30)
            sim.check(maze=0, relay=side, hit=0, ball=pad(course, side))
            sim.save(f"reset-{side}")
            sim.step(12)
            sim.check(maze=1, errors=0, ball=pad(course, side))
            leg(sim, bool(side), lambda: sim.save(f"leg-{side}"))
            sim.check(maze_map=course, relay=1, errors=0)
            sim.save("docked" if side else "relay")
        trigger(sim, True, 0)
        s = sim.check(maze=4, phase="play", practice=1, solved=0, errors=0, vents=0, ms=0)
        sim.save("clear")
        (out / "walkthrough.json").write_text(
            json.dumps([dict(e, frame=e["frame"] - frame) for e in sim.events], indent=2)
        )
        (out / "frames.txt").write_text(str(sim.game.frames - frame))
        (out / "end.json").write_text(json.dumps(s, indent=2))
        print("Practice", course, "agent", agent, "elapsed", s["elapsed"], "hash", s["state_hash"], flush=True)
        sim.action(20)
        sim.step(36)
        sim.check(phase="lobby", practice=1, maze_map=course, ready=0)
        # Quick practice uses the same native map selection action.
        sim.action(72 + course)
        sim.step(12)
        sim.check(phase="play", maze_map=course, practice=1, agent=agent)
        # Match the original 14-degree input and duration on both legs,
        # but give the moving square half a second's head start on 06.
        leg(sim, escort_delay=500)
        leg(sim, True, escort_delay=500)
        trigger(sim, True, 0)
        sim.check(maze=4, errors=0, solved=0, vents=0)
    sim.out = root


if __name__ == "__main__":
    run_campaign("courses", run)

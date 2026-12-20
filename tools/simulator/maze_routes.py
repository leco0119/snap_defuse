"""Tilt-only paths through the six original courses. Native simulator, 30 Hz."""

import math

# Pixel coordinates of the safe pads in display order, for independent assertions.
PADS = (
    ((44, 222), (190, 164), (374, 44)),
    ((38, 136), (210, 136), (382, 136)),
    ((42, 188), (210, 136), (378, 84)),
    ((44, 218), (210, 136), (376, 54)),
    ((40, 210), (210, 136), (380, 62)),
    ((52, 218), (210, 54), (368, 218)),
)


def frames(ms):
    return round(ms * 30 / 1000)


def pose(sim, roll, pitch, length):
    a, b = math.radians(roll), math.radians(pitch)
    xyz = math.tan(a), math.tan(b) / math.cos(a), 1
    sim.events.append(dict(type="imu", x=xyz[0], y=xyz[1], z=xyz[2], frame=sim.game.frames))
    sim.game.imu(*xyz)
    sim.step(length)


def at_phase(sim, goal, period=None):
    state = sim.game.metadata()
    if period is None:
        period = 9000 if state["maze_map"] == 6 else 8000
    delay = (goal - state["clock"]) % period
    pose(sim, 0, 0, 0 if delay > period - 34 else frames(delay))


def pad(course, side):
    return [v * 100 for v in PADS[course - 1][side]]


def strike(sim):
    """Drive into a real segment. Wait in the rotor's path if the blade has just passed."""
    s = sim.check(maze=1, hit=0)
    course = s["maze_map"]
    if course == 6:
        at_phase(sim, 0)
    pose(sim, 16 if s["relay"] and course == 1 else 20, 0, 1)
    for i in range(120):
        if sim.game.metadata()["maze"] == 2:
            break
        if course == 4 and i == (20 if s["relay"] else 32):
            pose(sim, 0, 0, 1)
        else:
            sim.step()
    assert sim.check(maze=2)["hit"] in (2, 3)


def leg(sim, second=False, capture=None, *, escort_delay=0):
    s = sim.check(maze=1, relay=int(second), hit=0)
    course = s["maze_map"]

    def drive(x, y, n):
        pose(sim, x, y, n)
        sim.check(maze=1, hit=0)

    def move(x=None, y=None):
        a, b = sim.game.metadata()["ball"]
        delta = x * 100 - a if x is not None else b - y * 100
        axis = 16 if delta > 0 else -16
        drive(axis if x is not None else 0, axis if x is None else 0, round(abs(delta) * 30 / 8000))

    def take():
        if capture:
            capture()

    if course == 1:
        if not second:
            drive(0, 16, 26)
            at_phase(sim, 1150)
            drive(16, 0, 25)
            take()
            drive(16, 0, 30)
        else:
            # The first crossing can end just above the center of the pad.
            # The top exit needs the same approach height after a pad reset.
            if s["ball"][1] > 16000:
                move(y=153)
            at_phase(sim, 3450)
            drive(16, 16, 41)
            take()
            drive(16, 0, 28)
    elif course == 2:
        mid = 295 if second else 126
        move(y=191)
        at_phase(sim, 400 if second else 2400, 4000)
        move(x=mid)
        move(y=136)
        take()
        move(y=81)
        move(x=382 if second else 210)
        move(y=136)
    elif course == 3:
        move(y=84)
        move(x=293 if second else 127)
        take()
        move(y=188)
        move(x=378 if second else 210)
        move(y=84 if second else 136)
    elif course == 4:
        at_phase(sim, 1470 if second else 1280, 2000)
        drive(16, 10, 31)
        take()
        drive(16, 10, 31)
    elif course == 5:
        move(y=172 if second else 100)
        at_phase(sim, 1900 if second else 0, 4000)
        move(x=299 if second else 121)
        take()
        move(x=380 if second else 210)
        move(y=62 if second else 136)
    elif course == 6:
        at_phase(sim, 750 + escort_delay)
        drive(14, -14 if second else 14, 40)
        take()
        drive(14, -14 if second else 14, 40)
    else:
        raise AssertionError(course)
    pose(sim, 0, 0, 14)
    return sim.check(maze=3 if second else 1, hit=0, relay=1)

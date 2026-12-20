"""Replay both three-card missions via native touch, pose and magnetic events."""
from campaign import run_campaign


def run(sim):
    def lobby(mission, swapped=False):
        sim.action(43)
        for _ in range(mission-1):
            sim.tap(401, 167)
        sim.check(phase="lobby", mission=mission, slots=3, seed=0, cards=[0]*4)
        sim.save(f"lobby-{mission}")
        if swapped:
            sim.tap(117, 414, True)
        sim.tap(315, 407)
        sim.tap(315, 407, True)
        sim.check(phase="armed", agent=int(swapped), ready=3)
        sim.action(22)
        sim.step(19)
        s = sim.check(phase="play", focus=0, solved=0, errors=0, split=[0, 0, 0],
                      cards=[2, 4, 5, 0] if mission == 6 else [4, 5, 6, 0])
        assert 164800 <= s["ms"] <= 165000

    def discharge(name):
        state = sim.check(phase="vent", can_snap=1, solved=7, errors=0, vents=0)
        assert min(state["split"]) > 0 and sum(state["split"]) <= state["elapsed"]
        sim.save(name+"-vent")
        swap = state["agent"]
        sim.action(25 if swap else 26)
        sim.check(phase="vent", vents=1, can_snap=0)
        sim.action(22)
        sim.step(20)
        sim.check(phase="vent", vents=1, can_snap=1)
        sim.action(20 if swap else 21)
        sim.step(40)
        return sim.check(phase="result", vents=2, solved=7, result=1, errors=0, split=state["split"])

    # L6 draws four wires, runes and gravity. Two solved cards do not unlock discharge.
    lobby(6)
    sim.save("01-hybrid")
    sim.tap(340, 363)
    sim.check(focus=0, solved=0, errors=0)
    sim.open_slot(1)
    sim.tap(158, 229, True)
    sim.drag(147, 226, 186, 226)
    sim.step(30)
    sim.check(solved=1, errors=0, cut=[1, 0])
    sim.runes40(2)
    s = sim.check(phase="play", solved=3, errors=0, focus=0, can_snap=0)
    assert min(s["split"][:2]) > 0 and s["split"][2] == 0
    sim.save("03-two-complete")
    sim.tap(120, 218)
    sim.check(focus=0)
    sim.gravity40(3)
    sim.check(rune_step=4, marks=[2, 0])
    discharge("hybrid")
    sim.save("hybrid-success")

    # L7 swaps roles and solves the two medium cards in reverse order.
    lobby(7, swapped=True)
    sim.save("04-relay")
    sim.pulse40(3)
    sim.check(solved=4, band=6)
    sim.gravity40(2)
    sim.check(solved=6, marks=[0, 3], band=6)
    sim.runes40(1)
    end = discharge("relay")
    sim.finish(end)
    sim.tap(330, 404, True)
    s = sim.check(phase="armed", round=2, mission=7, solved=0, marks=[0, 0], pin=0,
                  split=[0, 0, 0], cut=[0, 0], delta_ms=0, first=0, errors=0)
    assert s["seed"] == 0 and s["cards"] == [0]*4
    sim.action(22)
    sim.step(19)
    again = sim.check(phase="play", level=7)
    assert again["cards"] != end["cards"] and again["seed"] != end["seed"]

    # Five wires may follow the rune card, so test cuts and reconnect in slot two.
    sim.action(53)
    for _ in range(30):
        if sim.check()["cards"][1] == 3:
            break
        sim.action(40)
    sim.check(cards=[4, 3, 5, 0])
    sim.open_slot(2)
    sim.tab(2)
    sim.tap(158, 384, True)
    sim.save("06-wires")
    sim.drag(124, 306, 252, 348)
    sim.drag(124, 327, 252, 327)
    sim.drag(128, 390, 161, 390)
    sim.check(cut=[0, 0], errors=0)
    sim.drag(132, 390, 175, 390)
    sim.check(wire=5, cut=[0, 16], errors=1, solved=0)
    sim.step(35)
    sim.save("10-last-wire")
    sim.back()
    sim.open_slot(1)
    sim.tab(1)
    sim.action(23)
    sim.step(28)
    sim.check(online=0, cut=[0, 16])
    sim.action(23)
    sim.step(10)
    sim.check(online=1, cut=[0, 16])
    sim.back()
    sim.open_slot(2)
    sim.tab(2)
    sim.drag(130, 390, 179, 390)
    sim.check(errors=1, cut=[0, 16])
    sim.drag(130, 264, 179, 264)
    sim.check(errors=2, cut=[0, 18])
    sim.step(35)
    sim.drag(130, 306, 179, 306)
    sim.step(30)
    sim.check(phase="result", result=3, errors=3, solved=0, wire=3)
    sim.save("11-review")
    for code, mission in [(50, 6), (52, 7)]:
        sim.action(code)
        first = sim.check(mission=mission, focus=0, slots=3, solved=0, phase="play")
        sim.open_slot(3)
        sim.tab(3)
        sim.action(40)
        assert sim.check(mission=mission, focus=3, tab=2, errors=0)["seed"] != first["seed"]
        sim.step(4951)
        sim.check(phase="result", errors=0, result=2)
        sim.save(f"timeout-{mission}")


run_campaign("combo", run)

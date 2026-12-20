"""Drive the lobby and the separation gate, then check all 54 random lineups."""
from campaign import run_campaign


def run(sim):
    # Permanent IDs index old scores. Tiers 1, 2 and 3 mean easy, medium and hard.
    ids = (0, 3, 4, 2, 5, 6, 7, 8, 9, 10)
    tiers = (0, 1, 1, 2, 1, 2, 2, 3, 3, 3)
    maze_pools = {8: set(range(1, 4)), 9: set(range(1, 6)), 10: set(range(1, 7))}
    recipes = ((1, 1), (1, 1), (2, 2), (1, 3), (1, 3),
               (1, 1, 2), (1, 2, 2), (1, 2, 2, 3), (1, 2, 3, 3), (2, 2, 3, 3))

    def hidden(level, phase="lobby", **expected):
        recipe = recipes[level-1]
        s = sim.check(phase=phase, mission=ids[level-1], level=level, cards=[0]*4,
                      tiers=list(recipe)+[0]*(4-len(recipe)), slots=len(recipe),
                      map_slot=0, sync_slot=0, rune_slot=0, gravity_slot=0, pulse_slot=0,
                      maze_slot=0, maze_map=0, ms=0, **expected)
        if level >= 6:
            assert s["seed"] == 0

    def draw(level):
        req = recipes[level-1]
        s = sim.check(phase="play", level=level, slots=len(req), focus=0)
        cards = tuple(c for c in s["cards"] if c)
        assert tuple(tiers[c] for c in cards) == req, (level, cards)
        assert len(set(cards)) == len(cards) and sum(c<=3 for c in cards) <= 1
        if 9 in cards:
            assert level >= 8 and cards[-1] == 9 and s["maze_slot"] == 4
            assert s["maze_map"] in maze_pools[level]
        else:
            assert not s["maze_map"]
        return cards, s["seed"]

    sim.action(43)
    for level in range(1, 11):
        if level > 1:
            sim.tap(401, 167)
        hidden(level, agent=0)
        sim.save(f"{level:02}-lobby")
        sim.tap(117, 414, True)
        hidden(level, agent=1)
        sim.tap(117, 414)
        hidden(level, agent=0)
    for mission, level in [(1, 0), (10, 0), (0, 1)]:
        sim.tap(401, 167)
        sim.check(phase="lobby", mission=mission, level=level)

    for level, count in enumerate((4, 5, 15, 21, 9), 6):
        sim.action(68 + level - 6)  # Same shortcut as the web page, stops before ready.
        hidden(level)
        sim.tap(315, 407)
        hidden(level, ready=1)
        sim.tap(315, 407, True)
        hidden(level, "armed", ready=3)
        sim.tap(240, 407)
        hidden(level)
        sim.tap(315, 407)
        hidden(level, "armed")
        sim.action(22)
        sim.step(15)
        hidden(level, "armed", docked=0)
        if level == 8:
            sim.save("08-separating")
        sim.step(3)
        first, seed = draw(level)
        sim.save(f"{level:02}-deck")
        sim.action(23)
        sim.step(28)
        sim.check(online=0)
        sim.action(23)
        sim.step(10)
        assert draw(level) == (first, seed)

        # Repeat from a known replay seed so sampling coverage is reproducible.
        sim.action(51 + (level-6)*2)
        seen, previous, examples = set(), None, set()
        courses = set()
        for _ in range(256):
            cards, _ = draw(level)
            assert cards != previous, (level, cards)
            seen.add(cards)
            if 9 in cards:
                courses.add(sim.game.metadata()["maze_map"])
            previous = cards
            if level >= 8 and (9 in cards) not in examples:
                sim.save(f"{level:02}-" + ("maze" if 9 in cards else "standard"))
                examples.add(9 in cards)
                if 9 in cards:
                    sim.tap(335, 365)
                    sim.check(focus=0, errors=0)
            sim.action(40)
        assert len(seen) == count, (level, seen)
        if level >= 8:
            assert examples == {True, False}
            assert courses == maze_pools[level]
            print("Maze pool", level, sorted(courses))
        print(f"Level {level}: {len(seen)} lineups")


if __name__ == "__main__":
    run_campaign("campaign", run)

"""Native pair driver for the three- and four-card campaign walkthroughs."""
import json
import math
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project.parents[1] / "submodule/raylib-lite-engine/host"))
import run_game as host


class Campaign:
    def __init__(self, game, out):
        self.game, self.out = game, out
        self.checks, self.events = [], []

    def step(self, n=1):
        for _ in range(n):
            self.game.step(False, False, False)

    def check(self, **expected):
        s = self.game.metadata()
        for key, value in expected.items():
            assert s[key] == value, (key, value, s, self.game.frames)
        if s["online"]:
            assert s["replica"][0] == s["replica"][1], s
        self.checks.append(s)
        return s

    def save(self, name):
        (self.out / (name + ".png")).write_bytes(self.game.frame())

    def action(self, code):
        self.events.append(dict(type="action", code=code, frame=self.game.frames))
        self.game.action(code, True)
        self.step()

    def pt(self, x, y, down, expert=False):
        x += 480 * (self.game.metadata()["agent"] ^ int(expert))
        track = int(expert)
        self.events.append(dict(type="pointer", track=track, x=x, y=y, pressed=down, frame=self.game.frames))
        self.game.pointer(track, x, y, down)
        self.step()

    def tap(self, x, y, expert=False):
        self.pt(x, y, True, expert)
        self.pt(x, y, False, expert)

    def drag(self, x, y, u, v, expert=False):
        self.pt(x, y, True, expert)
        self.pt(u, v, True, expert)
        self.pt(u, v, False, expert)

    def cell_xy(self, cell):
        row, col = divmod(cell, 5)
        return 187 + 56*col, 173 + 56*row

    def open_slot(self, slot):
        self.tap(*[(128, 221), (335, 221), (125, 365), (335, 365)][slot-1])
        self.check(focus=slot)

    def tab(self, slot):
        w = 432 // self.game.metadata()["slots"]
        self.tap(24+w//2+w*(slot-1), 80, True)
        self.check(tab=slot-1)

    def back(self):
        self.tap(75, 168)
        self.check(focus=0, gate=0, first=0)

    def move(self, cell):
        self.tap(*self.cell_xy(cell))
        self.check(pos=cell, errors=0)

    def match_map(self):
        m = self.game.metadata()
        if not m["matched"]:
            card = m["layout"]
            self.tap(96+144*(card % 3), 216+141*(card // 3), True)
            self.check(matched=1, chart=card+1)

    def firewall(self):
        self.match_map()
        # Seeds 40 and 1942, starting in either 15 or 16. Wait for a clear corridor
        # using the same 6 s patrol cycle as a player watching the beam.
        if self.game.metadata()["pos"] == 15:
            self.move(16)
        self.pt(140, 438, True, True)
        self.check(gate=1)
        self.move(17)
        self.move(18)
        self.pt(140, 438, False, True)
        self.check(gate=0)
        for _ in range(181):
            if 3000 <= self.game.metadata()["elapsed"] % 6000 < 3034:
                break
            self.step()
        self.check(laser=14)
        for cell in [13, 12, 11]:
            self.move(cell)
        self.pt(340, 438, True, True)
        self.check(gate=2)
        self.move(6)
        self.move(1)
        self.pt(340, 438, False, True)
        self.move(0)
        self.move(5)
        self.check(gate=0)
        self.step(30)

    def tilt(self, deg):
        a = math.radians(deg)
        y, z = math.sin(a), math.cos(a)
        self.events.append(dict(type="imu", x=0, y=y, z=z, frame=self.game.frames))
        self.game.imu(0, y, z)
        self.step(11)
        self.check(tilt=[0, deg], press=1, pose_locked=1)

    def runes40(self, slot):
        self.open_slot(slot)
        self.tab(slot)
        for step, key in enumerate([3, 0, 1, 2]):
            self.tap(131+217*(key % 2), 248+112*(key//2))
            self.check(rune_step=step+1, errors=0)
        self.step(30)

    def gravity40(self, slot):
        self.open_slot(slot)
        self.tab(slot)
        self.pt(134, 298, True)
        self.step(13)
        self.tap(350, 355, True)
        self.tilt(43)
        self.tilt(38)
        self.pt(134, 298, False)
        self.check(errors=0, press=0)
        self.step(30)

    def pulse40(self, slot):
        self.open_slot(slot)
        self.tab(slot)
        self.tap(120, 295, True)
        self.tap(233, 239)
        self.check(playback=1, beats=[140, 420, 420], gap=180)
        self.step(56)
        self.tap(315, 325)
        self.check(band=6)
        self.tap(305, 379)
        self.step(30)
        self.check(errors=0, focus=0)

    def lock(self, slot):
        self.open_slot(slot)
        self.tab(slot)
        self.check(aim=[50, 92])
        for x, y in [(15, 92), (15, 63), (85, 63), (85, 37), (15, 37), (15, 8)]:
            old_x, old_y = self.game.metadata()["aim"]
            if x != old_x:
                self.drag(43+2*old_x, 391, 43+2*x, 391, True)
            else:
                self.drag(57, 205+2*old_y, 57, 205+2*y)
            self.check(aim=[x, y], errors=0)
        self.pt(391, 355, True)
        self.step(5)
        self.pt(364, 355, True, True)
        self.pt(391, 355, False)
        self.pt(364, 355, False, True)
        self.check(delta_ms=200, errors=0, first=0)
        self.step(30)

    def finish(self, end):
        self.save("09-success")
        (self.out / "end.json").write_text(json.dumps(end, indent=2))
        (self.out / "walkthrough.json").write_text(json.dumps(self.events, indent=2))
        (self.out / "frames.txt").write_text(str(self.game.frames))
        print(self.out.name, "walkthrough frames", self.game.frames, "hash", end["state_hash"])


def run_campaign(name, test):
    out = project / "build-host" / name
    out.mkdir(parents=True, exist_ok=True)
    host.prepare_project_assets(project)
    with tempfile.TemporaryDirectory(prefix=f"snap-{name}-") as tmp:
        game = host.GenericHostRuntime(project, Path(tmp))
        try:
            sim = Campaign(game, out)
            test(sim)
            (out / "checks.json").write_text(json.dumps(sim.checks, indent=2))
            print(name, "simulation passed", len(sim.checks), "checks", out)
        finally:
            game.close()

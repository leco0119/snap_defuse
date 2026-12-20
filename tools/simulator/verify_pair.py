"""Drive the actual Raylib Lite Host ABI, including physical test gestures."""
import json
import sys
import tempfile
from pathlib import Path

project = Path(__file__).resolve().parents[2]
engine = project.parents[1] / "submodule" / "raylib-lite-engine"
sys.path.insert(0, str(engine / "host"))
import run_game as host

output = project / "build-host" / "m3"
output.mkdir(parents=True, exist_ok=True)
host.prepare_project_assets(project)

def run(game):
    checks = []
    replay = []
    def step(n=1):
        for _ in range(n):
            game.step(False,False,False)
    def state(phase=None, **expected):
        snap = game.metadata()
        if phase: expected["phase"] = phase
        for key, value in expected.items():
            assert snap[key] == value, (key, snap[key],value, snap.get("phase"), game.frames)
        if snap["online"]:
            assert snap["replica"][0] == snap["replica"][1]
        checks.append({k:snap[k] for k in ("phase","tick","agent","round","ms","solved","errors","result",
                                            "seed","focus","tab","marks","note","vents","cores","state_hash")})
        return snap
    def save(name):
        (output/(name+".png")).write_bytes(game.frame())
    def pixels(side):
        frame, width, height = game.snapshot_rgb565()
        assert width == 960 and height == 480
        return b"".join(frame[(row*2+side)*960:(row*2+side+1)*960] for row in range(height))
    def action(n):
        replay.append(dict(type="action",code=n,frame=game.frames))
        game.action(n,True)
        step()
    def touch(x,y,x2=None):
        def pt(a, down):
            replay.append(dict(type="pointer",track=0,x=a,y=y,pressed=down,frame=game.frames))
            game.pointer(0,a,y,down)
            step()
        pt(x,True)
        if x2 is not None: pt(x2,True)
        pt(x2 or x,False)
    action(38)  # Fixed tutorial for this replay, including host restarts.
    state("pair",seed=1499)
    step(7)
    save("00-calibration")
    step(52)
    state("pair",calibrated=1)
    save("01-pair")
    action(20)
    state("lobby",docked=1)
    save("02-lobby")
    touch(350,409)
    state(ready=1)
    touch(800,409)
    state("armed",ready=3)
    save("02-armed")
    action(22)
    step(13)
    state("armed")
    step(6)
    state("play",focus=0)
    save("03-overview")
    touch(110,298,351)
    state(focus=0,solved=0,errors=0)
    touch(120,280)
    state("play",focus=1,seed=1499)
    touch(650,177)
    state(tab=0,marks=[1,0])
    save("03-wires")
    touch(110,298,141)
    touch(140,298)
    state(focus=1,solved=0,errors=0)
    touch(820,80)
    touch(620,389)
    state(tab=1,marks=[1,5])
    touch(620,389)
    touch(620,174)
    touch(600,80)
    state(tab=0,marks=[1,1])
    touch(78,167)
    state(focus=0,seed=1499)
    touch(120,280)
    step(215)
    touch(115,298,352)
    state(focus=1,solved=1,note=4)
    save("03-correct")
    step(12)
    state(focus=1,cut=[2,0])
    save("03-severed")
    step(16)
    state(focus=0,solved=1,note=0)
    touch(120,280)
    state(focus=0,solved=1)
    save("03-progress")
    step(22)
    touch(358,291)
    touch(820,80)
    state(focus=2,tab=1,marks=[1,1],seed=1499)
    save("03-four")
    step(307)
    touch(338,332,122)
    state("vent",note=4,solved=3)
    step(14)
    save("03-last-cut")
    step(15)
    state("vent",can_snap=1,focus=0,vents=0,cores=[2,1])
    save("04-vent")
    # Touch both the old marking area and the new grid on each device.
    def tables():
        return tuple(pixels(i)[256*960:403*960] for i in (0,1))
    before=tables()
    for x in (205, 780):
        touch(x,325)
        touch(x,377)
    assert tables()==before
    step(90)
    action(21)  # Tutorial: field left to expert right.
    state("vent",vents=1,docked=1,can_snap=0,errors=0,cores=[-1,-1],poses=[4,2])
    step(30)
    save("04-half")
    action(22)
    step(14)
    state("vent",vents=1,docked=0,can_snap=0)
    step(10)
    state("vent",vents=1,cores=[0,2],can_snap=1)
    save("04-second")
    step(60)
    action(25)  # Field top to expert bottom.
    state("result",result=1,errors=0,vents=2,poses=[1,3])
    step(18)
    save("05-transfer")
    step(36)
    save("05-success")
    (output/"end.json").write_text(json.dumps(game.metadata(),indent=2),encoding="utf-8")
    (output/"walkthrough.json").write_text(json.dumps(replay,indent=2)+"\n",encoding="utf-8")
    print("walkthrough frames",game.frames)
    touch(339,417)
    state("armed",round=2,solved=0,seed=3509027198,marks=[0,0],vents=0)
    touch(237,417)
    state("lobby",ready=2)
    touch(120,417)
    state(agent=1,ready=0)
    touch(560,168)
    touch(560,168)
    state(mission=1)
    save("02-swapped")
    touch(320,411)
    touch(810,411)
    action(22)
    step(6)
    action(20)
    state("armed")
    action(22)
    step(21)
    state("play",agent=1,seed=3509027198)
    action(20)
    state("play",note=1,errors=0)
    action(22)
    action(23)
    step(26)
    state(online=0)
    save("03-offline")
    action(23)
    state(online=1,agent=1,seed=3509027198)
    step(1810)
    state("result",result=2)
    action(20)
    touch(125,411)
    state("lobby",round=3)
    action(33)
    action(24)
    state("vent",errors=1,can_snap=0)
    save("04-wrong")
    step(60)
    state(errors=1)
    action(22)
    step(20)
    state(can_snap=1,retry_dock=1,seed=847113568,vents=0)
    save("04-recheck")
    action(20)
    state("vent",vents=1,retry_dock=0)
    action(22)
    step(20)
    # Retain the first strike in the second table. A second miss changes
    # only the count, never the rows, colors or earned half charge.
    second=state("vent",vents=1,can_snap=1,errors=1)
    before=tables()
    action(26)
    step(57)
    state("vent",vents=1,can_snap=0,errors=2,retry_dock=1)
    save("04-second-wrong")
    action(22)
    step(6)
    action(23)
    step(30)
    state("vent",online=0,vents=1,can_snap=0)
    action(23)
    step(12)
    state("vent",can_snap=0)
    step(10)
    state("vent",errors=2,vents=1,cores=second["cores"],can_snap=1)
    assert tables()==before
    save("04-second-recheck")
    action(26)
    state("result",result=1,errors=2,vents=2)
    action(39)
    state("play",seed=1499,tab=0,focus=1)
    # A diagonal gesture crossing another row and returning must not become a swipe.
    for x,y,down in [(110,298,True),(235,360,True),(350,298,True),(350,298,False)]:
        game.pointer(0,x,y,down)
    state(focus=1,solved=0,errors=0)
    game.pointer(0,110,298,True)
    game.pointer(0,350,298,True)
    action(41)
    game.pointer(0,350,298,False)
    state(focus=1,solved=0,errors=0)
    reference=pixels(1)
    tutorial=pixels(0)
    # No timer, colors, serial number or selection leaked to the expert.
    touch(71,160)
    touch(355,270)
    assert reference == pixels(1)
    touch(820,80)
    # The two lines of the serial rule are a single toggle. The manual
    # must look identical for both odd and even serial numbers.
    manual_four=pixels(1)
    assert manual_four != reference
    save("03-serial")
    touch(625,163)
    state(tab=1,marks=[0,1])
    touch(625,184)
    state(tab=1,marks=[0,0])
    assert pixels(1)==manual_four
    touch(625,184)
    state(tab=1,marks=[0,1])
    action(40)
    state("play",focus=2,tab=1,marks=[0,0],seed=3509027198,errors=0,ms=119967)
    assert pixels(1)==manual_four
    save("03-random-four")
    touch(620,77)
    assert pixels(1) == reference
    touch(80,163)
    touch(99,271)
    save("03-random-three")
    # Fresh round has different answers (3 and 4). The previous answer now fails.
    touch(120,298,360)
    state("play",focus=1,errors=1,wire=2,note=3)
    save("03-mistake")
    touch(120,298,360)
    state(errors=1)
    step(55)
    state(cut=[2,0],errors=1)
    save("03-wrong-cut")
    touch(71,160)
    touch(120,280)
    touch(120,298,360)
    state(cut=[2,0],errors=1,focus=1)
    touch(120,362,360)
    step(29)
    state(focus=0,solved=1,errors=1)
    touch(350,278)
    touch(810,80)
    touch(605,335)
    touch(115,385,358)
    state("vent",solved=3,errors=1,vents=0)
    action(20)
    state("vent",vents=1,errors=1)
    action(22)
    step(20)
    action(25)
    state("result",result=1,errors=1,vents=2)
    action(39)
    touch(73,169)
    touch(350,280)
    touch(810,80)
    for error,y in enumerate((226,279,385),1):
        touch(340,y,103)
        state(errors=error,focus=2)
        step(55)
    state("result",result=3,errors=3)
    save("05-review")
    # Exercise each distinct rule through the actual UI. A fresh host run gets a
    # different seed, so start this repeatable series from the tutorial.
    action(39)
    seen=set()
    # Fixed UI inputs: seed, two wire rows and two physical contacts.
    for i,(seed,a,b,first,second) in enumerate([
        (3509027198,3,4,21,26),(1045871301,2,1,26,21),(847113568,2,4,21,26),
        (667435327,3,1,25,21),(1790991762,2,4,21,26),(1891491785,2,4,25,21),
        (2011063956,3,4,21,25),(4094501091,3,1,20,25),(308220134,3,2,20,26)
    ]):
        action(32)
        state("play",seed=seed,focus=1,solved=0,errors=0,ms=119967)
        assert seed not in seen and pixels(1)==reference
        seen.add(seed)
        if i==4: save("03-last-blue")
        game.pointer(0,110,234+(a-1)*64,True)
        game.pointer(0,355,234+(a-1)*64,False)
        step(29)
        state("play",focus=0,solved=1,errors=0)
        touch(355,282)
        touch(820,83)
        assert pixels(1)==manual_four
        if i==8: save("03-even")
        touch(110,226+(b-1)*53,355)
        state("vent",solved=3,errors=0,vents=0)
        action(first)
        state("vent",vents=1,can_snap=0)
        action(22)
        step(20)
        action(second)
        state("result",result=1,errors=0,vents=2)
    # Verify the alternative role and short challenge also keep their settings on a redeal.
    action(31)
    touch(124,410)
    touch(560,174)
    touch(560,174)
    touch(325,412)
    touch(797,412)
    action(22)
    step(20)
    touch(832,287)
    touch(345,80)
    state("play",agent=1,mission=1,focus=2,tab=1)
    action(40)
    state("play",agent=1,mission=1,focus=2,tab=1,ms=59967,errors=0,marks=[0,0])
    assert pixels(0)==manual_four
    save("03-mirrored")
    # Re-enter from the same tutorial and verify the same frame, not just its seed.
    action(39)
    assert pixels(1)==reference
    assert pixels(0)==tutorial
    # 13 long drags recorded on the agent during the 2026-12-16 two-board run.
    # Test each separately so earlier successes cannot hide later attempts.
    strokes=[
        (1,147,308,400,289,2),(1,118,313,387,291,2),
        (2,109,233,423,202,1),(2,140,250,420,203,1),
        (2,131,253,410,205,1),(2,118,236,392,204,1),
        (2,116,244,392,217,1),(2,105,250,341,223,1),(2,152,218,376,207,1),
        (1,91,374,405,356,3),(1,114,360,377,337,3),
        (2,118,287,388,281,2),(2,93,408,387,384,4)
    ]
    for panel,x,y,u,v,row in strokes:
        action(39)
        if panel==2:
            touch(71,160)
            touch(355,270)
        game.pointer(0,x,y,True)
        game.pointer(0,u,v,False)
        step()
        bits=[0,0]
        bits[panel-1]=1<<(row-1)
        state(wire=row,cut=bits)
    print("recorded panel swipes matched",len(strokes))
    action(39)
    for x,y,u,v in [(130,298,165,298),(330,298,308,313),
                    (104,298,148,323),(176,298,261,353),(78,298,167,298)]:
        game.pointer(0,x,y,True)
        game.pointer(0,u,v,False)
        step()
        state(cut=[0,0],errors=0)
    # Crossing a neighbouring wire even after arming cancels the selection.
    for x,y,down in [(170,298,True),(222,299,True),(248,357,True),(262,298,False)]:
        game.pointer(0,x,y,down)
    state(cut=[0,0],errors=0)
    game.pointer(0,230,298,True)
    game.pointer(0,194,298,True)
    step()
    save("03-armed-cut")
    game.pointer(0,194,298,False)
    step()
    state(cut=[2,0],solved=1)
    action(35)
    state("result",result=3)
    save("05-failure")

    # Replay the tutorial with one wrong second contact, then repeat it on
    # Rush, where a second miss must end the round instead of adding a column.
    for rush in (False, True):
        action(38)
        step(36)
        action(20)
        if rush:
            touch(80,171)
            touch(80,171)
        touch(350,409)
        touch(800,409)
        action(22)
        step(20)
        state("play",mission=int(rush),seed=1499,vents=0)
        touch(125,280)
        touch(128,298,343)
        step(30)
        touch(355,280)
        touch(128,332,343)
        step(30)
        state("vent",cores=[2,1],errors=0,vents=0,can_snap=1)
        action(21)
        step(22)
        state("vent",vents=1,can_snap=0)
        action(22)
        step(23)
        state("vent",cores=[0,2],errors=0,vents=1,can_snap=1)
        before=tables()
        action(20)  # The previous axis cannot complete the next contact.
        step(60)
        state("vent",vents=1,errors=1,docked=1,can_snap=0)
        if not rush:
            save("04-tutorial-miss")
        action(22)
        step(22)
        state("vent",cores=[0,2],errors=1,vents=1,can_snap=1)
        assert tables()==before
        save("04-rush" if rush else "04-tutorial-recheck")
        action(25 if rush else 26)
        if rush:
            state("result",result=3,vents=1,errors=2)
            save("05-rush-review")
        else:
            state("result",result=1,vents=2,errors=1)
    action(30)
    state("pair")
    (output/"checks.json").write_text(json.dumps(checks,indent=2))
    print("pair simulation passed",len(checks),"checks", output)

with tempfile.TemporaryDirectory(prefix="snap-m3-") as tmp:
    game=host.GenericHostRuntime(project,Path(tmp))
    try: run(game)
    finally: game.close()

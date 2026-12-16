"""Replay the 2026-12-16 two-board run through the compiled Snap Lab code."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

EDGE = {'TOP': 1, 'RIGHT': 2, 'BOTTOM': 3, 'LEFT': 4}
# Zero-based attach index on board A, local edge, peer edge and rotation.
# Keep the recorded session IDs in the private capture, not in the fixture.
EXPECTED = [
    (0, 4, 2, 0), (1, 4, 2, 0), (2, 4, 2, 0),
    (3, 2, 4, 0), (4, 2, 4, 0), (5, 2, 4, 0),
    (6, 2, 2, 180), (8, 4, 4, 180), (9, 1, 1, 180),
    (12, 4, 4, 180), (13, 4, 4, 180),
]
RAW = re.compile(r'MAGRAW run mask=0x(\w+) att=0x(\w+) n=(\d+).* avg L\(-?\d+,(-?\d+),.* dRy=(-?\d+) bsp=')
SESSION = re.compile(r'MAGLAB (attached|detached) peer=(\w+) session=(\w+)')
PRESENCE = re.compile(r'MAGLAB (contact|release) edge=(\w+)')
POSE = re.compile(r'local=(\w+) peer=(\w+) rot=(\d+)')


def check(ok, details):
    if not ok:
        raise ValueError(details)


def events(path, tag):
    meta = json.loads((path / f'{tag}-firmware.json').read_text(encoding='utf-8-sig'))
    op = meta['operation']['operation']
    with (path / f'{tag}-stream.jsonl').open(encoding='utf-8-sig') as stream:
        for line in stream:
            event = json.loads(line)
            ns = event['host_receive_wall_ns']
            if ns >= op['started_ns'] and event.get('device_id') == op['device_id']:
                yield ns // 1_000_000, event.get('text', '').strip()


def collect(path, tags):
    windows, alternate, sessions = [], [], []
    contacts, raw_lines, previous = [[], []], [[], []], [[], []]
    for i, tag in enumerate(tags):
        last_mask, last_ly, last_ry, last_time = 0, 0, 0, None
        for ms, line in events(path, tag):
            match = RAW.search(line)
            if match:
                mask, attached, n, ly, ry = (int(v, base) for v, base in zip(match.groups(), (16, 16, 10, 10, 10)))
                raw_lines[i].append(line)
                # Original firmware logged every mask transition, plus n polls
                # since the preceding row. Fill the unlogged polls with the
                # previous mask and Y readings. att=16 means no saved att to check.
                if last_time is not None:
                    check(1 <= n <= 8 and ms > last_time, line)
                    for j in range(1, n):
                        at = last_time + (ms - last_time) * j // n
                        windows.append((at, i, f'M {last_mask:x} 16 {last_ly} {last_ry}'))
                        alternate.append((at, i, f'M {last_mask:x} 16 {ly} {ry}'))
                windows.append((ms, i, f'M {mask:x} {attached} {ly} {ry}'))
                alternate.append(windows[-1])
                last_time, last_mask, last_ly, last_ry = ms, mask, ly, ry
            match = PRESENCE.search(line)
            if match:
                contacts[i].append((int(match[1] == 'contact'), EDGE[match[2]]))
            match = SESSION.search(line)
            if match:
                check(match[2].lower().endswith(tags[1-i].lower()), line)
                sid = match[3]
                if match[1] == 'attached':
                    pose = POSE.search(line)
                    previous[i].append(sid)
                    sessions.append((ms, i, f'A {sid} {EDGE[pose[1]]} {EDGE[pose[2]]} {pose[3]}'))
                else:
                    sessions.append((ms, i, f'D {sid} 0 0 0'))
    check(list(map(len, raw_lines)) == [1966, 1893], 'Missing or unexpected capture windows')
    check(list(map(len, previous)) == [14, 13], previous)
    check(len(sessions) == 54 and list(map(len, contacts)) == [28, 30], 'Incomplete capture')
    return windows, alternate, sessions, contacts, raw_lines, previous


def run(bindir, name, lines):
    exe = bindir / (name + ('.exe' if sys.platform == 'win32' else ''))
    proc = subprocess.run([str(exe.resolve()), '--replay'], text=True, capture_output=True,
                          input='\n'.join(lines) + '\n', timeout=30)
    check(proc.returncode == 0, f'{exe} failed: {proc.stderr}\n{proc.stdout[-600:]}')
    return proc.stdout.strip()


def replay(bindir, rows, tags, expected, contacts=None):
    start = min(row[0] for row in rows)
    output = run(bindir, 'test_snap_dock', [f'{ms-start} {i} {data}' for ms, i, data in sorted(rows)])
    poses, original, guarded = [[], []], [[], []], [[], []]
    results = {}
    for line in output.splitlines():
        kind, num, *data = line.split()
        i = int(num)
        if kind == 'accepted':
            poses[i].append((data[0], *map(int, data[1:])))
        elif kind in ('guarded', 'original'):
            (guarded if kind == 'guarded' else original)[i].append(tuple(map(int, data[:2])))
        elif kind == 'result':
            results[i] = list(map(int, data))
        else:
            raise ValueError(line)
    check(results == {0: [11, 11, 11], 1: [11, 11, 11]}, (results, poses))
    check(poses[0] == [(sid, b, a, rot) for sid, a, b, rot in poses[1]], poses)
    if contacts is None:
        check(poses[0] == expected, poses)
    else:
        check(original == contacts, 'Reconstructed contact sequence differs from MAGLAB')
        check([p[1:] for p in poses[0]] == [p[1:] for p in expected], poses)
        for i in range(2):
            check(guarded[i] == [pair for pair in contacts[i] if pair[1] != 3], guarded)
    report = {
        'docks_attach_detach': {tags[i]: result for i, result in results.items()},
        'paired_sessions_A_B_rotation': poses[0],
    }
    if contacts is not None:
        report['bottom_contacts_before'] = [seq.count((1, 3)) for seq in original]
        report['bottom_contacts_after'] = [seq.count((1, 3)) for seq in guarded]
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--bin-dir', type=Path, default=Path('build-host/Release'))
    args = parser.parse_args()
    tags = sorted(p.name.removesuffix('-firmware.json') for p in args.capture.glob('*-firmware.json'))
    check(len(tags) == 2 and all(tags), 'Expected two <device suffix>-firmware.json files')
    frames, alternate, sessions, contacts, raw, previous = collect(args.capture, tags)
    expected = [(previous[0][i], a, b, rotation) for i, a, b, rotation in EXPECTED]
    measured = [run(args.bin_dir, 'test_snap_mag', lines) for lines in raw]
    sensors = replay(args.bin_dir, frames, tags, expected, contacts)
    # Sensitivity check only. The missing per-poll Y values cannot be recovered.
    check(replay(args.bin_dir, alternate, tags, expected, contacts) == sensors, 'Results depend on Y interpolation')
    recorded = replay(args.bin_dir, sessions, tags, expected)
    report = {
        'capture': args.capture.name,
        'edge_codes': EDGE,
        'before': dict(zip(tags, previous)),
        'magraw': measured,
        'reconstructed_polls': len(frames),
        'both_previous_and_next_y_match': True,
        'presence_and_session_replay': sensors,
        'recorded_session_replay': recorded,
        'excluded_sessions': sorted(set(previous[0] + previous[1]) - {row[0] for row in expected}),
    }
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()

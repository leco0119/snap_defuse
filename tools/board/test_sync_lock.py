"""Watermark and independent-clock regression for the live sync report."""
import json
import unittest
from report import FIELD, console_records
from sync_lock import analyze


class SyncTest(unittest.TestCase):
    def test_console_split(self):
        head = dict(kind="log", capture_id="first", device_id="a", text="SDGAME band=0 cause\r\n")
        tail = dict(head, text="=0\n")
        rows = list(console_records(map(json.dumps, (head, tail))))
        self.assertEqual([r["text"] for r in rows], ["SDGAME band=0 cause=0"])
        tail["capture_id"] = "second"
        self.assertEqual(len(list(console_records(map(json.dumps, (head, tail))))), 2)

    def test_two_clocks(self):
        # Computer delivery deliberately shuffles the two boards. Device E + 1000 = device A.
        events = []
        def log(side, text):
            kind = text.split()[0]
            events.append((10**18 + len(events), side, "", kind, text, dict(FIELD.findall(text))))
        for role in "AE":
            log(role, f"SDGAME role={role} round=1 mission=5 seed=40")
        log("A", "SDACK role=A at=1120 round=1 fa=7 ex=4 x=12 y=50")
        log("A", "SDVIEW role=A at=1140 round=1 fa=7 ex=4 x=12 y=50")
        log("E", "SDINPUT role=E at=90 handled=94 op=15 value=11 accepted=1 down=1 seq=3 queued=0")
        log("E", "SDINPUT role=E at=100 handled=104 op=15 value=12 accepted=1 down=1 seq=4 queued=0")
        log("E", "SDACK role=E at=140 round=1 fa=7 ex=4 x=12 y=50")
        log("E", "SDVIEW role=E at=167 round=1 fa=7 ex=4 x=12 y=50")
        for role in "AE":
            log(role, f"SDSYNC role={role} epoch=2 first=0 delta_ms=701 note=14 x=12 y=50")
        # A release that repeats the visible X should not be timed against
        # a much later redraw for a Y move or an unrelated status message.
        log("E", "SDINPUT role=E at=200 handled=206 op=15 value=12 accepted=1 down=0 seq=5 queued=0")
        log("A", "SDACK role=A at=1220 round=1 fa=7 ex=5 x=12 y=50")
        log("E", "SDACK role=E at=240 round=1 fa=7 ex=5 x=12 y=50")
        log("A", "SDVIEW role=A at=2200 round=1 fa=8 ex=5 x=12 y=51")
        log("E", "SDVIEW role=E at=1230 round=1 fa=8 ex=5 x=12 y=51")
        rows, _, summary = analyze(events)
        self.assertIsNone(rows[0]["ack_ms"])
        self.assertEqual(rows[1]["ack_ms"], 40)
        self.assertEqual(rows[1]["local_lcd_ms"], 67)
        self.assertEqual(rows[1]["remote_lcd_est_ms"], 40)
        self.assertEqual(rows[1]["remote_lcd_range_ms"], [19, 61])
        self.assertEqual(rows[2]["ack_ms"], 40)
        self.assertEqual(summary["axes"]["x"]["matching_releases"], 1)
        self.assertEqual(summary["axes"]["x"]["remote_samples"], 2)
        self.assertIsNone(rows[2]["local_lcd_ms"])
        self.assertIsNone(rows[2]["remote_lcd_est_ms"])
        self.assertTrue(summary["hits"][0]["agreement"])
        self.assertEqual(summary["hits"][0]["outcome"], "late")


if __name__ == "__main__":
    unittest.main()

import hashlib
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from entry_activity import verify_entry_activity


class EntryActivityTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        (self.root / "logs").mkdir()
        self.path = self.root / "logs/Playerbots.log"
        self.entry = dict(native_five_entry_activity_group="105", native_five_entry_activity_wait_ms="1800",
                          native_five_entry_difficulty="1", native_five_entry_map="574",
                          native_controller_rdf_original_instance="7", native_five_entry_activity_zone="206",
                          native_five_entry_activity_area="206")
        self.block = """Native RDF activity begin group=105
PvE activity: tracked=5 fresh=5 stale=0 unknown=0; world=0 dungeon=5 raid=0 other=0
PvE groups: dungeon=1 raid=0 botOnly=1 mixed=0 unknown=0 rosterUnknown=0; queued=0 recovery=0 combat=0 paused=0
PvE place: map=574 instance=7 difficulty=1 zone=206 area=206 kind=2 bots=5 mapName='Utgarde Keep' areaName='Utgarde Keep' mode=heroic maxPlayers=5 combat=0 recovery=0 inMixed=0 inBotOnly=5 unclassified=0 assignedTanks=1 assignedHealers=1 assignedDamage=3 assignedOther=0 assignmentUnknown=0
Native RDF activity end group=105
"""

    def test_only_the_bounded_report_is_evidence(self):
        self.path.write_text("PvE place: old session\n" + self.block)
        report = verify_entry_activity(self.root, self.entry)
        self.assertEqual((report["first_line"], report["last_line"]), (2, 6))
        self.assertEqual(report["sha256"], hashlib.sha256(self.path.read_bytes()).hexdigest())

    def test_normal_mode_matches_only_normal_report(self):
        self.entry["native_five_entry_difficulty"] = "0"
        self.path.write_text(self.block.replace("heroic", "normal").replace("difficulty=1", "difficulty=0"))
        self.assertIn("mode=normal", verify_entry_activity(self.root, self.entry)["place"])

    def test_reject_stale_wrong_instance_or_assignment(self):
        for old, new in (("fresh=5", "fresh=4"), ("instance=7", "instance=8"), ("botOnly=1", "botOnly=0"),
                         ("assignedDamage=3", "assignedDamage=2"), ("assignmentUnknown=0", "assignmentUnknown=1"),
                         ("mode=heroic", "mode=normal"), ("area=206", "area=99")):
            with self.subTest(field=old):
                self.path.write_text(self.block.replace(old, new))
                with self.assertRaises(AssertionError):
                    verify_entry_activity(self.root, self.entry)

    def test_reject_duplicate_and_unterminated_reports(self):
        for text in (self.block * 2, self.block.split("Native RDF activity end")[0]):
            self.path.write_text(text)
            with self.assertRaises(ValueError):
                verify_entry_activity(self.root, self.entry)

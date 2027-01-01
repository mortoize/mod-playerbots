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
Random Bots Stats: 5 online
PvE activity: tracked=5 fresh=5 stale=0 unknown=0; world=0 dungeon=5 raid=0 other=0
PvE groups: dungeon=1 raid=0 botOnly=1 mixed=0 unknown=0 rosterUnknown=0; queued=0 recovery=0 combat=0 paused=0
PvE place: map=574 instance=7 difficulty=1 zone=206 area=206 kind=2 bots=5 mapName='Utgarde Keep' areaName='Utgarde Keep' mode=heroic maxPlayers=5 combat=0 recovery=0 inMixed=0 inBotOnly=5 unclassified=0 assignedTanks=1 assignedHealers=1 assignedDamage=3 assignedOther=0 assignmentUnknown=0 lfgTanks=1 lfgHealers=1 lfgDamage=3
Native RDF activity end group=105
"""

    def test_only_the_bounded_report_is_evidence(self):
        self.path.write_text("PvE place: old session\n" + self.block)
        report = verify_entry_activity(self.root, self.entry)
        self.assertEqual((report["first_line"], report["last_line"]), (2, 7))
        self.assertEqual(report["sha256"], hashlib.sha256(self.path.read_bytes()).hexdigest())

    def test_six_real_applicants_require_exactly_one_unassigned_world_bot(self):
        idle = ("PvE place: map=0 instance=0 difficulty=0 zone=12 area=9 kind=1 bots=1 "
                "mapName='Eastern Kingdoms' areaName='Northshire' mode=n/a maxPlayers=0 combat=0 recovery=0 "
                "inMixed=0 inBotOnly=0 unclassified=1 assignedTanks=0 assignedHealers=0 assignedDamage=0 "
                "assignedOther=0 assignmentUnknown=0 lfgTanks=0 lfgHealers=0 lfgDamage=0")
        expanded = (self.block.replace("5 online", "6 online").replace("tracked=5 fresh=5", "tracked=6 fresh=6")
                    .replace("world=0", "world=1").replace("Native RDF activity end", idle + "\nNative RDF activity end"))
        self.entry["native_five_entry_reserve_map"] = "0"
        self.path.write_text(expanded)
        self.assertEqual(verify_entry_activity(self.root, self.entry)["reserve"], idle)
        for old, new in (("6 online", "5 online"), ("fresh=6", "fresh=5"), ("world=1", "world=0"),
                         ("unclassified=1", "unclassified=0"), ("lfgDamage=0", "lfgDamage=1"),
                         ("map=0", "map=1"), ("queued=0", "queued=1"), ("dungeon=5", "dungeon=6")):
            with self.subTest(field=old):
                self.path.write_text(expanded.replace(old, new))
                with self.assertRaises(AssertionError):
                    verify_entry_activity(self.root, self.entry)

    def test_normal_mode_matches_only_normal_report(self):
        self.entry["native_five_entry_difficulty"] = "0"
        self.path.write_text(self.block.replace("heroic", "normal").replace("difficulty=1", "difficulty=0"))
        self.assertIn("mode=normal", verify_entry_activity(self.root, self.entry)["place"])

    def test_reject_stale_wrong_instance_or_assignment(self):
        for old, new in (("5 online", "6 online"), ("fresh=5", "fresh=4"), ("instance=7", "instance=8"), ("botOnly=1", "botOnly=0"),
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

    def test_mixed_group_counts_only_four_bot_slots_and_no_owned_assignment(self):
        mixed = dict(native_mixed_party_group="105", native_mixed_party_map="574", native_mixed_party_instance="7",
                     native_mixed_party_zone="206", native_mixed_party_area="206")
        text = self.block.replace("Random Bots Stats: 5 online\n", "")
        for old, new in (("tracked=5 fresh=5", "tracked=4 fresh=4"), ("dungeon=5", "dungeon=4"),
                         ("botOnly=1 mixed=0", "botOnly=0 mixed=1"), ("bots=5", "bots=4"),
                         ("inMixed=0 inBotOnly=5", "inMixed=4 inBotOnly=0"), ("assignedTanks=1", "assignedTanks=0"),
                         ("assignedHealers=1", "assignedHealers=0"), ("assignedDamage=3", "assignedDamage=0"),
                         ("assignmentUnknown=0", "assignmentUnknown=4"), ("lfgHealers=1", "lfgHealers=0")):
            text = text.replace(old, new)
        self.path.write_text(text)
        self.assertIn("inMixed=4", verify_entry_activity(self.root, mixed)["place"])
        for old, new in (("lfgHealers=0", "lfgHealers=1"), ("assignedTanks=0", "assignedTanks=1"),
                         ("lfgDamage=3", "lfgDamage=2"), ("maxPlayers=5", "maxPlayers=0"),
                         ("combat=0 recovery", "combat=2 recovery")):
            with self.subTest(field=old):
                self.path.write_text(text.replace(old, new))
                with self.assertRaises(AssertionError):
                    verify_entry_activity(self.root, mixed)

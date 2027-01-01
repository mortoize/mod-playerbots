from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from route_progress import route_progress


class ProgressTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.run = Path(directory.name)

    def sample(self, stamp=0, prince=False, count=5):
        rows = []
        for i in range(count):
            if prince:
                fields = [stamp, "member", 1, 4, 126025, 23953, 200000, 0, i + 1, i, 2, 3,
                          "hp=" + str(i) + ",combat=1"]
            else:
                fields = [stamp, "player", i + 1, 0, 0, 0, 100, 10, 0, 0, i, 2, 3, 0, ""]
            rows.append(chr(9).join(map(str, fields)))
        fields[1] = "route"
        fields[-1] = "goal=1,stop=cohort,blocker=10"
        rows.append(chr(9).join(map(str, fields)))
        return chr(10).join(rows) + chr(10)

    def test_partial_tail_keeps_last_whole_tick(self):
        trace = self.run / "forge-combat.tsv"
        trace.write_text(self.sample(10) + self.sample(11, count=4) + self.sample(12)[:-1])
        result = route_progress(self.run)
        self.assertEqual((result["elapsed_ms"], result["living"], result["fighting"]), (10, 5, 0))
        self.assertEqual(result["route"]["stop"], "cohort")

    def test_prince_clock_restarts_and_member_hp_is_separate_from_boss_hp(self):
        (self.run / "forge-combat.tsv").write_text(self.sample(9999))
        (self.run / "owned-prince.tsv").write_text(self.sample(1, prince=True))
        result = route_progress(self.run)
        self.assertEqual((result["elapsed_ms"], result["living"], result["fighting"]), (1, 4, 5))
        self.assertEqual(result["positions"]["5"], (4, 2, 3))

    def test_invalid_or_missing_data_cannot_invent_a_party(self):
        self.assertIsNone(route_progress(self.run))
        trace = self.run / "owned-prince.tsv"
        trace.write_text(self.sample(prince=True).replace("hp=1", "hp=bad"))
        self.assertIsNone(route_progress(self.run))
        trace.write_text("x" * 140000 + chr(10) + self.sample(22, prince=True))
        self.assertEqual(route_progress(self.run)["elapsed_ms"], 22)

    def opening(self, stamp):
        return "".join(f"{stamp}\t{i}\t{i - 1}\t10\t{i % 2}\t{i}\t-2\t3\t1\t1\tcohort\t\tfacts\n"
                       for i in range(1, 6))

    def test_opening_requires_a_complete_tick_before_reporting_party_state(self):
        trace = self.run / "owned-opening.tsv"
        trace.write_text(self.opening(12) + self.opening(13)[:-1])
        result = route_progress(self.run)
        self.assertEqual((result["elapsed_ms"], result["living"], result["fighting"]), (12, 4, 3))
        self.assertEqual(result["positions"]["4"], (4, -2, 3))
        self.assertEqual(result["route"], {"step": "opening", "stop": "cohort"})
        (self.run / "forge-combat.tsv").write_text(self.sample(1))
        self.assertEqual(route_progress(self.run)["trace"], "forge-combat.tsv")

    def test_opening_rejects_mixed_duplicate_and_nonfinite_rows(self):
        trace = self.run / "owned-opening.tsv"
        for old, new in (("12\t3", "13\t3"), ("12\t3", "12\t2"), ("3\t-2", "nan\t-2")):
            trace.write_text(self.opening(12).replace(old, new))
            self.assertIsNone(route_progress(self.run))

    def cohort(self, first):
        (self.run / "native-capacity-inputs.tsv").write_text("".join(
            f"{i}\t1\t2\tconfigured_group\tactor\t0\tlevel\t80\n" for i in range(first, first + 5)))

    def test_reused_character_ids_at_opening(self):
        self.cohort(41)
        (self.run / "owned-opening.tsv").write_text(self.opening(12).replace("12\t", "12\t4"))
        self.assertEqual(set(route_progress(self.run)["positions"]), {"41", "42", "43", "44", "45"})

    def test_foreign_actor_cannot_complete_a_partial_fixed_cohort(self):
        self.cohort(1)
        for prince, name in ((True, "owned-prince.tsv"), (False, "forge-combat.tsv")):
            trace = self.run / name
            lines = self.sample(21, prince).splitlines()
            fields = lines[4].split("\t")
            fields[8 if prince else 2] = "6"
            lines[4] = "\t".join(fields)
            trace.write_text(self.sample(20, prince) + "\n".join(lines) + "\n")
            self.assertEqual(route_progress(self.run)["elapsed_ms"], 20)
            trace.unlink()

    def test_drake_projection_keeps_the_held_estimate_separate_from_admission(self):
        plan = ("drake=hall-contacts,spawn=125953,blockers=2,spread=1,throw=0,clear=1,pwsAssigned=0,"
                "admission=drake-tank-staging,knocks=3,ifHeldTotal=25249,focus=125953:15944/1971381:22416/")
        sample = self.sample(40, True).replace("goal=1,stop=cohort,blocker=10", plan)
        (self.run / "owned-prince.tsv").write_text(sample)
        route = route_progress(self.run)["route"]
        self.assertEqual(route, dict(field.split("=") for field in plan.split(",")))
        self.assertNotIn("totalDamage", route)

    def test_forge_reports_secondary_blocker_without_assuming_an_attack(self):
        plan = "goal=4,step=periodic-assistance,blocker=72,secondary=81,spawns=125907/,authorized=0,throwCd=0"
        sample = self.sample(40).replace("goal=1,stop=cohort,blocker=10", plan + ",other=value")
        (self.run / "forge-combat.tsv").write_text(sample)
        result = route_progress(self.run)
        self.assertEqual(result["route"], dict(field.split("=") for field in plan.split(",")))
        self.assertEqual(result["fighting"], 0)

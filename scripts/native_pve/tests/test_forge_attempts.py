"""Observer contract tests only; synthetic records are never gameplay evidence."""
from pathlib import Path
import hashlib
import tempfile
import sys
import unittest

sys.path.insert(0, str(Path(__file__).parents[1]))
from forge_attempts import checked_stream, match, snapshot


class SnapshotTest(unittest.TestCase):
    def test_hash_covers_only_the_sealed_lines(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'capture.tsv'
            record = b'first' + bytes([10])
            path.write_bytes(record + b'pending')
            hashes = {}
            with checked_stream(path, len(record), hashes) as reader:
                self.assertEqual(reader.read(), record.decode())
            self.assertEqual(hashes[path.name], hashlib.sha256(record).hexdigest())
            path.write_bytes(record + b'longer tail')
            self.assertEqual(snapshot(path, hashes, len(record)), record)
            self.assertEqual(hashes[path.name], hashlib.sha256(record).hexdigest())
            self.assertEqual(snapshot(path, hashes), path.read_bytes())
            self.assertEqual(hashes[path.name], hashlib.sha256(path.read_bytes()).hexdigest())

    def test_reject_incomplete_or_oversized_boundary(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'capture.tsv'
            path.write_bytes(b'pending')
            for size in (0, True, 7, 8):
                with self.assertRaises(ValueError):
                    checked_stream(path, size, {})


class ForgeAttemptTest(unittest.TestCase):
    def setUp(self):
        self.roles = {1: 1, 2: 2, 3: 3, 4: 3, 5: 3}
        self.rows = [dict(ms=100, event='route', guid=1,
                          info='frame=1,progress=1,authorized=1,task=12,step=heroic-throw,blocker=99,'
                               'spawns=125904/,horizon=8000,heals=2'),
                     dict(ms=1060, event='engaged', guid=99, spawn=125904, entry=24079)]
        self.rows += [dict(ms=1400, event='player', guid=a, health=8000, mana=4000) for a in self.roles]
        self.rows += [dict(ms=4000, event='death', guid=99, spawn=125904, health=0),
                      dict(ms=5000, event='pack-cleared', guid=1, info='1')]
        self.events = [dict(milliseconds=1050, recipient=1, source=1, target=99, spell=57755,
                            kind='spell_damage', amount=30)]

    def measure(self):
        return match(self.rows, self.events, self.roles, 1)['matched']

    def bolt(self, ms=1550, actor=3, target=99, overkill=100):
        self.events.append(dict(milliseconds=ms, recipient=1, source=actor, target=target,
                                spell=42842, kind='spell_damage', amount=800, overkill=overkill))

    def test_effective_frostbolt_window(self):
        self.rows[0]['info'] = self.rows[0]['info'].replace('8000', '1000')
        self.bolt(1049)
        self.bolt(1051, actor=1)
        self.bolt(1052, target=100)
        self.bolt()
        self.bolt(1800, actor=4)
        self.bolt(2050, actor=5)
        self.bolt(2051, actor=5)
        window = self.measure()[0]['frostbolt_window']
        self.assertIsNone(window['forecast'])
        self.assertEqual(window['logged_effective'], 2100)
        self.assertEqual(window['all_mages_first_hit_across_pack_ms'], 1000)
        self.assertEqual(window['targets']['99']['actors']['3'],
                         dict(hits=1, first_ms=500, last_ms=500, effective=700, overkill=100))

    def test_target_death_censors_late_logs(self):
        self.rows.insert(2, dict(ms=1060, event='engaged', guid=100, spawn=125905, entry=24079))
        self.rows.insert(-2, dict(ms=1500, event='death', guid=100, spawn=125905, health=0))
        self.rows[0]['info'] = self.rows[0]['info'].replace('125904/', '125904/125905/')
        self.bolt(1501, target=100)
        self.bolt(1500, target=100, actor=4)
        self.bolt(1800, actor=5, overkill=800)
        window = self.measure()[0]['frostbolt_window']
        self.assertEqual(window['logged_effective'], 700)
        self.assertIsNone(window['targets']['100']['actors']['3'])
        self.assertIsNone(window['all_mages_first_hit_across_pack_ms'])

    def test_invalid_frostbolt_overkill(self):
        self.bolt(overkill=801)
        with self.assertRaisesRegex(ValueError, 'overkill'):
            self.measure()

    def test_planned_inflight_is_not_a_landing(self):
        self.rows[0]['info'] += ',enemyHp=4000,magePlan=' + ''.join(
            f'{a}:42842:900:5600:2400:3:1500/' for a in (3, 4, 5))
        window = self.measure()[0]['frostbolt_window']
        self.assertEqual(window['forecast']['actors']['4']['forecast_landings'], 2)
        self.assertIsNone(window['logged_effective'])
        self.rows[0]['info'] = self.rows[0]['info'].replace('5:42842', '4:42842')
        with self.assertRaisesRegex(ValueError, 'different mage plan'):
            self.measure()

    def test_priest_view_counts_flash_once(self):
        self.rows[0]['info'] += ',healPlan=2:1:48071:1500:1500:2200:610'
        self.rows[2]['info'] = 'maxHp=10000,medium=65,almost=85,shield=1,renew=0'
        self.rows[3]['info'] = 'cast=48071,target=1'
        cast = dict(milliseconds=2550, recipient=2, source=2, target=1, kind='spell_heal',
                    spell=48071, effective=1700, overheal=500, absorbed=20)
        self.events.append(dict(cast, recipient=1))
        priest = [dict(self.events[0], recipient=2), cast, dict(cast, target=3),
                  dict(cast, kind='periodic_heal', spell=48068), dict(cast, milliseconds=4100)]
        result = match(self.rows, self.events, self.roles, 1, priest)['matched'][0]['healing']
        self.assertEqual(result['forecast']['mana'], 610)
        self.assertEqual(result['priest_view']['flash_effective'], 1700)
        self.assertEqual(len(result['priest_view']['tank_heals']), 2)
        self.assertEqual(result['tank_samples'], dict(count=1, minimum_percent=80, medium=0, almost=1,
                                                     shield=1, renew=0))
        self.assertEqual(result['sampled_casts'], [dict(ms=1400, spell=48071, target=1)])

    def test_no_priest_view_without_unique_shared_hit(self):
        self.assertIsNone(self.measure()[0]['healing']['priest_view'])
        hit = dict(self.events[0], recipient=2)
        for events in ([hit, hit], [dict(hit, target=22)], [dict(hit, milliseconds=1301)]):
            result = match(self.rows, self.events, self.roles, 1, events)['matched'][0]
            self.assertIsNone(result['healing']['priest_view'])

    def test_reject_foreign_recipient_and_swapped_patient(self):
        with self.assertRaisesRegex(ValueError, 'wrong priest recipient'):
            match(self.rows, self.events, self.roles, 1, self.events)
        self.rows[0]['info'] += ',healPlan=2:4:48071:1500:1500:2200:610'
        with self.assertRaisesRegex(ValueError, 'different direct heal plan'):
            self.measure()

    def test_no_direct_credit_for_renew_or_missing_packets(self):
        priest = [dict(self.events[0], recipient=2),
                  dict(milliseconds=2900, recipient=2, source=2, target=1, kind='periodic_heal',
                       spell=48068, effective=1200, overheal=0, absorbed=0)]
        result = match(self.rows, self.events, self.roles, 1, priest)['matched'][0]['healing']
        self.assertEqual(result['priest_view']['flash_hits'], 0)
        self.assertIsNone(result['priest_view']['flash_effective'])
        self.assertIsNone(result['tank_samples'])

    def test_exact_observed_effects_only(self):
        self.events += [dict(milliseconds=2000, recipient=1, source=3, target=99, spell=42842,
                             kind='spell_damage', amount=812, overkill=0),
                        dict(milliseconds=2010, recipient=1, source=2, target=1, spell=48071,
                             kind='spell_heal', amount=1800, effective=1140)]
        result, = self.measure()
        self.assertEqual(result['hit_to_last_death_ms'], 2950)
        self.assertEqual(result['actors']['3']['frostbolt_hits'], 1)
        self.assertEqual(result['actors']['4']['frostbolt_hits'], 0)
        self.assertEqual(result['actors']['2']['effective_healing_on_tank'], 1140)

    def test_reject_stale_or_replaced_task(self):
        self.rows[0]['ms'] = 1
        self.assertFalse(self.measure())
        self.rows[0]['ms'] = 100
        self.rows.insert(0, dict(self.rows[0], info=self.rows[0]['info'].replace('task=12', 'task=14')))
        self.assertFalse(self.measure())

    def test_reject_unmatched_helpers_and_later_hits(self):
        original = self.rows[0]['info']
        self.rows[0]['info'] = original.replace('125904/', '125904/125902/')
        self.assertFalse(self.measure())
        self.rows[0]['info'] = original
        self.events[0]['milliseconds'] = 1600
        self.assertFalse(self.measure())

    def test_foreign_party_and_incomplete_pull(self):
        self.events[0]['recipient'] = 3
        with self.assertRaises(ValueError):
            self.measure()
        self.events[0]['recipient'] = 1
        self.rows.pop()
        self.assertFalse(self.measure())
        self.assertTrue(match(self.rows, self.events, self.roles, 1)['unfinished_contacts'])


class PacketBoundaryTest(unittest.TestCase):
    def test_partial_tail_is_never_decoded(self):
        import tempfile
        from forge_attempts import checked_stream
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'capture'
            path.write_bytes(b'abc' + bytes([10]) + b'partial')
            with checked_stream(path, 4) as stream:
                self.assertEqual(stream.read(), 'abc' + chr(10))
            for length in (0, -1, True, 3, 5, 11, 12, 4.0):
                with self.assertRaises(ValueError):
                    checked_stream(path, length)

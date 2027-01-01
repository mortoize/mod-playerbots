"""Observer contract tests only; synthetic records are never gameplay evidence."""
from pathlib import Path
import hashlib
import tempfile
import sys
import unittest

sys.path.insert(0, str(Path(__file__).parents[1]))
from forge_attempts import checked_stream, hall_strikes, match, snapshot


class HallTest(unittest.TestCase):
    row = dict(event='drake-contact', info='source=45,spawn=125949,entry=24083', actor='7',
               instance='2', spawn='126025', entry='23953', ms='110')
    strike = dict(kind='spell_damage', recipient=7, source=8, target=45, milliseconds=160,
                  spell=42842, amount=300, overkill=20)

    def test_only_exact_party_hit_in_tank_view(self):
        unrelated = [dict(self.strike, **change) for change in
                     [dict(target=44), dict(recipient=8), dict(source=12), dict(milliseconds=109),
                      dict(overkill=0), dict(overkill=300), dict(kind='spell_heal')]]
        self.assertIsNone(hall_strikes([self.row], unrelated, {7, 8}, 7)[0]['lethal_hit'])
        hit = hall_strikes([self.row], unrelated + [self.strike], {7, 8}, 7)[0]['lethal_hit']
        self.assertEqual(hit, dict(actor=8, spell=42842, ms=160, elapsed_ms=50))

    def test_native_death_does_not_invent_a_lethal_packet(self):
        death = dict(self.row, event='drake-death', ms='165', info=self.row['info'] + ',hp=0')
        found, = hall_strikes([self.row, death], [], {7, 8}, 7)
        self.assertEqual(found['native_death_ms'], 165)
        self.assertIsNone(found['lethal_hit'])
        found, = hall_strikes([self.row, death], [self.strike], {7, 8}, 7)
        self.assertEqual(found['lethal_hit']['ms'], 160)
        for bad in (dict(death, ms='109'), dict(death, instance='3'), dict(death, actor='8'),
                    dict(death, info=death['info'].replace('125949', '125948')),
                    dict(death, info=death['info'].replace('hp=0', 'hp=1'))):
            with self.assertRaises(ValueError):
                hall_strikes([self.row, bad], [], {7, 8}, 7)
        for rows in ([death], [self.row, death, death]):
            with self.assertRaises(ValueError):
                hall_strikes(rows, [], {7, 8}, 7)

    def test_ambiguous_evidence_is_rejected(self):
        for rows, events in [([self.row] * 2, []), ([self.row], [self.strike] * 2),
                             ([dict(self.row, actor='8')], []), ([dict(self.row, instance='0')], [])]:
            with self.assertRaises(ValueError):
                hall_strikes(rows, events, {7, 8}, 7)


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

    def test_sampled_tank_loss_and_return_keep_pet_and_actual_taunt_separate(self):
        for i, victim in enumerate([1, 3, 3, 0, 1]):
            self.rows.insert(2 + i, dict(ms=1100 + i * 50, event='source', guid=99, spawn=125904, victim=victim,
                                         info=f'lastVictim=1,taunted={int(i == 4)},threat1=50,melee1=1,'
                                              'threat3=70.5,melee3=0,petThreat889=8'))
        sample = self.measure()[0]['victims']['99']
        self.assertEqual([x['victim'] for x in sample['changes']], [1, 3, 0, 1])
        self.assertEqual((sample['samples'], sample['off_tank'], sample['no_victim'], sample['taunt_samples']),
                         (5, 2, 1, 1))
        self.assertEqual(sample['changes'][1]['ledger']['threat']['889'], 8)
        self.assertFalse(sample['changes'][1]['ledger']['melee']['3'])
        self.assertTrue(sample['changes'][-1]['ledger']['taunted'])

    def test_missing_ledger_is_not_zero_and_invalid_threat_is_rejected(self):
        self.rows.insert(2, dict(ms=1100, event='source', guid=99, spawn=125904, victim=1, info=''))
        self.assertIsNone(self.measure()[0]['victims']['99']['taunt_samples'])
        for bad in ('threat1=nan', 'threat1=1,threat1=2', 'melee2=3', 'threat44=9', 'petThreat1=1'):
            self.rows[2]['info'] = 'lastVictim=1,taunted=0,' + bad
            with self.assertRaises(ValueError):
                self.measure()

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

    def test_delayed_mage_reserve_is_not_a_landing_or_a_third_damage_credit(self):
        self.rows[0]['info'] += ',enemyHp=35928,mageExtraMs=3000,mageCredit=weakest-two,magePlan=' + ''.join(
            f'{a}:42842:4235:7618:1618:9:3231/' for a in (3, 4, 5))
        plan = self.measure()[0]['frostbolt_window']['forecast']
        self.assertEqual(plan['damage_credit'], 'weakest-two')
        self.assertEqual(plan['actors']['3']['early_reserve'], 2)
        self.assertEqual(plan['actors']['3']['forecast_landings'], 6)
        self.rows[0]['info'] = self.rows[0]['info'].replace('1618:9', '1618:2')
        with self.assertRaisesRegex(ValueError, 'insufficient mage reserve'):
            self.measure()

    def test_priest_cast_stages_and_first_effective_tank_heal(self):
        import struct
        from combat_packets import decode_packet

        def packet(ms, op, payload):
            return dict(milliseconds=ms, recipient=2, **decode_packet(op, payload))

        def heal(ms, amount, excess, spell=48071):
            return packet(ms, 0x150, bytes.fromhex('01010102') +
                          struct.pack('<IIIIBB', spell, amount, excess, 80, 0, 0))

        prefix = bytes.fromhex('01020102') + struct.pack('<BII', 0, 48071, 0)
        start = packet(1130, 0x131, prefix + struct.pack('<iI', 1290, 2) + bytes.fromhex('0101'))
        go = packet(2420, 0x132, prefix + struct.pack('<IBQBI', 32, 1, 1, 0, 2) + bytes.fromhex('0101'))
        priest = [dict(self.events[0], recipient=2, milliseconds=1075),
                  dict(start, milliseconds=1074), dict(start, source=4), dict(start, target=3, milliseconds=1100),
                  start, heal(1180, 2400, 2400), dict(heal(1190, 1200, 0), target=3),
                  dict(heal(1200, 1200, 0), kind='periodic_heal', spell=48068), heal(1380, 500, 60, 48153),
                  go, heal(2421, 2400, 500), dict(go, milliseconds=4001)]
        view = match(self.rows, self.events, self.roles, 1, priest)['matched'][0]['healing']['priest_view']
        timing = view['timing']
        self.assertEqual(len(timing['cast_packets']), 3)
        self.assertEqual(timing['first_flash_start_ms'], 55)
        self.assertEqual(timing['first_flash_go_ms'], 1345)
        self.assertEqual(timing['first_effective_tank_heal_ms'], 125)
        self.assertEqual(timing['first_effective_direct_tank_heal_ms'], 305)
        self.assertEqual(timing['first_effective_flash_ms'], 1346)
        self.assertEqual(view['flash_effective'], 1900)
        self.assertEqual(len(view['tank_heals']), 4)

    def test_start_or_go_without_heal_is_never_delivery(self):
        for kind in ('spell_start', 'spell_go'):
            cast = dict(milliseconds=1200, recipient=2, source=2, target=1, kind=kind, spell=48071,
                        sequence=0, item_or_caster=2)
            priest = [dict(self.events[0], recipient=2), cast]
            view = match(self.rows, self.events, self.roles, 1, priest)['matched'][0]['healing']['priest_view']
            self.assertIsNone(view['timing']['first_effective_flash_ms'])
            self.assertIsNone(view['timing']['first_effective_tank_heal_ms'])
            self.assertIsNone(view['timing']['first_flash_go_ms' if kind == 'spell_start' else 'first_flash_start_ms'])
            self.assertIsNone(view['flash_effective'])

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

    def test_report_timing_without_extending_either_window(self):
        def rejected(events):
            report = match(self.rows, events, self.roles, 1)
            self.assertFalse(report['matched'])
            return report['unmatched'][0]

        self.rows[0]['ms'] = 49
        self.rows.insert(1, dict(self.rows[0], ms=1051))
        stale = rejected(self.events)
        self.assertEqual(stale['recent_tasks'], 0)
        self.assertEqual(stale['last_authorization_age_ms'], 1001)
        self.assertEqual(rejected([dict(self.events[0], milliseconds=1311)])['hit_minus_first_contact_ms'], 251)
        ambiguous = rejected(self.events * 2)
        self.assertEqual(ambiguous['opening_damage_events'], 2)
        self.assertNotIn('hit_minus_first_contact_ms', ambiguous)

    def off_tank_case(self):
        rows = [dict(ms=950, event='player', guid=a, combat=0, health=8000) for a in self.roles]
        rows += [dict(ms=950, event='route', guid=1, combat=0, info='frame=1,progress=1,task=0,authorized=0'),
                 dict(self.rows[1], combat=1, link=4, victim=4, health=9000, info='0'),
                 dict(ms=1060, event='recipient', guid=4, combat=1, link=99, health=8000),
                 dict(self.rows[1], event='source', victim=4, combat=1, health=9000,
                      info='lastVictim=4,taunted=0,threat1=0,threat2=0,threat3=0,threat4=0,threat5=0'),
                 dict(ms=1060, event='route', guid=1, combat=0, info='frame=0,progress=0')]
        rows += self.rows[-2:]
        tank = [dict(milliseconds=1700, recipient=1, source=99, target=4, spell=0, kind='melee_damage', amount=0),
                dict(milliseconds=2110, recipient=1, source=5, target=99, spell=0, kind='melee_damage', amount=164)]
        return rows, tank, [dict(e, recipient=2, milliseconds=e['milliseconds'] - 1) for e in tank]

    def test_off_tank_contact_is_a_separate_observation_without_a_throw_forecast(self):
        rows, tank, priest = self.off_tank_case()
        result = match(rows, tank, self.roles, 1, priest)
        self.assertFalse(result['matched'])
        self.assertEqual(len(result['unmatched']), 1)
        contact, = result['off_tank_without_observed_throw']['observations']
        self.assertEqual((contact['victim'], contact['role'], contact['first_contact_ms']), (4, 3, 1060))
        self.assertEqual(contact['npc_swing']['amount'], 0)
        self.assertEqual(contact['party_hit']['source'], 5)
        self.assertEqual(contact['party_hit']['priest_ms'], 2109)
        self.assertEqual(contact['contact_to_death_ms'], 2940)
        self.assertIsNone(contact['contact_to_tank_sample_ms'])
        rows.insert(-2, dict(rows[8], ms=2400, victim=1))
        contact, = match(rows, tank, self.roles, 1, priest)['off_tank_without_observed_throw']['observations']
        self.assertEqual(contact['contact_to_tank_sample_ms'], 1340)

    def test_incomplete_or_contradictory_evidence_does_not_infer_an_opener(self):
        rows, tank, priest = self.off_tank_case()
        def unknown(sample, view):
            self.assertFalse(match(sample, tank, self.roles, 1, view)['off_tank_without_observed_throw']['observations'])
        go = dict(milliseconds=900, recipient=2, source=1, target=99, spell=57755,
                  kind='spell_go', hit_guids=[], misses=[dict(target=99, reason=1)])
        for view in (None, priest[1:], priest[:1], [go] + priest, [dict(go, kind='spell_start')] + priest,
                     [dict(priest[0], target=5), priest[1]], [priest[0], dict(priest[1], milliseconds=2136)],
                     [priest[0], dict(priest[1], amount=165)], priest + priest,
                     [dict(priest[1], milliseconds=1090)] + priest):
            unknown(rows, view)
        for index, changes in ((0, dict(combat=1)), (5, dict(ms=300)), (6, dict(info='0.1')), (6, dict(info='')),
                               (7, dict(link=98)), (8, dict(victim=1)), (9, dict(combat=1)),
                               (8, dict(info=rows[8]['info'].replace('threat1=0', 'threat1=1'))),
                               (8, dict(info=rows[8]['info'].replace(',threat1=0', '')))):
            unknown(rows[:index] + [dict(rows[index], **changes)] + rows[index + 1:], priest)
        unknown([self.rows[0]] + rows, priest)
        unknown(rows[:7] + rows[8:], priest)
        unknown(rows[:6] + [rows[6]] + rows[6:], priest)

    def test_explicit_throw_miss_is_observed_but_never_a_damage_sample(self):
        go = dict(milliseconds=1050, recipient=2, source=1, target=99, spell=57755,
                  kind='spell_go', hit_guids=[], misses=[dict(target=99, reason=1)])
        result = match(self.rows, [], self.roles, 1, [go])
        self.assertEqual(result['matched'], [])
        self.assertEqual(result['unmatched'][0]['priest_observed_throw_miss'], dict(ms=1050, spawn=125904))
        for view in ([go, go], [dict(go, hit_guids=[99])], [dict(go, source=4)],
                     [dict(go, misses=[dict(target=99, reason=2)])], [dict(go, milliseconds=4100)],
                     [dict(go, misses=[dict(target=98, reason=1)])]):
            attempt = match(self.rows, [], self.roles, 1, view)
            self.assertNotIn('priest_observed_throw_miss', attempt['unmatched'][0])

    def test_extra_worker_first_damage_is_view_specific_and_never_qualifies_the_pack(self):
        self.rows.insert(2, dict(ms=2100, event='engaged', guid=100, spawn=125901, entry=24078))
        self.rows.insert(-1, dict(ms=3900, event='death', guid=100, spawn=125901, health=0))
        nova = dict(milliseconds=2095, recipient=2, source=3, target=100,
                    spell=42917, kind='spell_damage', amount=1096)
        priest = [dict(nova, milliseconds=2150), dict(nova, milliseconds=1900, amount=0),
                  dict(nova, milliseconds=1800, source=101), nova]
        observed = match(self.rows, self.events, self.roles, 1, priest)
        self.assertFalse(observed['matched'])
        extra, = observed['unmatched']
        self.assertEqual(extra['forecast_spawns'], [125904])
        self.assertEqual(extra['unplanned_contacts'], [
            dict(spawn=125901, first_contact_ms=2100, priest=[dict(ms=2095, actor=3, spell=42917, amount=1096)])])

    def test_wrong_throw_target_cannot_attribute_an_extra_contact(self):
        self.rows[0]['info'] = self.rows[0]['info'].replace('blocker=99', 'blocker=100')
        observed = match(self.rows, self.events, self.roles, 1)
        self.assertNotIn('unplanned_contacts', observed['unmatched'][0])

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

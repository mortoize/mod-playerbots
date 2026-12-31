"""Wire-contract checks against the paired core emitter layouts; not gameplay evidence."""
import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location('combat_packets', Path(__file__).parents[1] / 'combat_packets.py')
wire = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wire)


class CombatPacketWireTest(unittest.TestCase):
    def test_priest_start_item_caster_and_explicit_unit(self):
        payload = bytes.fromhex('8101ff0102') + struct.pack('<BIIiI', 0, 48071, 16, 1290, 2) + bytes.fromhex('0101')
        event = wire.decode_packet(0x131, payload)
        self.assertEqual((event['kind'], event['source'], event['target']), ('spell_start', 2, 1))
        self.assertEqual(event['item_or_caster'], 0xff00000000000001)
        self.assertEqual((event['spell'], event['timer_ms'], event['sequence']), (48071, 1290, 0))
        for size in range(len(payload)):
            with self.assertRaises(ValueError):
                wire.decode_packet(0x131, payload[:size])

    def test_priest_go_full_guids_reflect_and_no_assumed_target(self):
        prefix = bytes.fromhex('01020102') + struct.pack('<BIII', 1, 48071, 0, 0xffffffff)
        targets = struct.pack('<BQBQBBQB', 1, 0xff00000000000001, 2, 9, 11, 3, 10, 7)
        payload = prefix + targets + struct.pack('<I', 0)
        event = wire.decode_packet(0x132, payload)
        self.assertEqual((event['kind'], event['source'], event['target']), ('spell_go', 2, 0))
        self.assertEqual(event['hit_guids'], [0xff00000000000001])
        self.assertEqual(event['misses'], [dict(target=9, reason=11, reflected=3),
                                           dict(target=10, reason=7, reflected=None)])
        self.assertNotIn('effective', event)
        for size in range(len(payload)):
            with self.assertRaises(ValueError):
                wire.decode_packet(0x132, payload[:size])

    def test_native_spell_damage_keeps_high_guid_bytes_and_absorb_separate(self):
        # Packed GUID ff..01 (mask81) and player81 (mask01), then original native fields.
        payload = bytes.fromhex('8101ff0151') + struct.pack('<IIIBIIBBIIB', 59736, 2017, 0, 32, 99, 17, 0, 0, 0, 0, 0)
        event = wire.decode_packet(wire.SPELL_DAMAGE, payload)
        self.assertEqual(event['source'], 81)
        self.assertEqual(event['target'], 0xff00000000000001)
        self.assertEqual((event['spell'], event['amount'], event['absorbed'], event['resisted']), (59736, 2017, 99, 17))

    def test_native_heal_effective_amount_excludes_overheal_once(self):
        payload = bytes.fromhex('01510152') + struct.pack('<IIIIBB', 48071, 5000, 1200, 90, 1, 0)
        event = wire.decode_packet(wire.HEAL, payload)
        self.assertEqual((event['target'], event['source']), (81, 82))
        self.assertEqual((event['effective'], event['absorbed'], event['critical']), (3800, 90, True))

    def test_native_periodic_damage_and_heal_layouts_have_different_school_fields(self):
        header = bytes.fromhex('01510152') + struct.pack('<II', 42751, 1)
        damage = wire.decode_packet(wire.PERIODIC, header + struct.pack('<IIIIIIB', 3, 1900, 50, 32, 100, 25, 0))
        heal = wire.decode_packet(wire.PERIODIC, header + struct.pack('<IIIIB', 8, 900, 200, 30, 0))
        self.assertEqual((damage['amount'], damage['overkill'], damage['school']), (1900, 50, 32))
        self.assertEqual((heal['effective'], heal['absorbed']), (700, 30))

    def test_melee_prefix_keeps_zero_damage_and_overkill(self):
        payload = struct.pack('<I', 0x10) + bytes.fromhex('01510152') + struct.pack('<II', 0, 0)
        event = wire.decode_packet(wire.MELEE, payload)
        self.assertEqual((event['source'], event['target'], event['amount'], event['overkill']), (81, 82, 0, 0))

    def test_truncated_packets_and_inconsistent_overheal_are_rejected(self):
        for opcode in [wire.HEAL, wire.SPELL_DAMAGE, wire.PERIODIC, wire.MELEE]:
            with self.subTest(opcode=opcode), self.assertRaises(ValueError):
                wire.decode_packet(opcode, b'\xff')
        with self.assertRaises(ValueError):
            wire.decode_packet(wire.HEAL, b'\0\0' + struct.pack('<IIIIBB', 2061, 2, 3, 0, 0, 0))


if __name__ == '__main__':
    unittest.main()

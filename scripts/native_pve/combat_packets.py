"""Decode the paired WotLK core's native combat-log packets from a private fixture capture.

Wire layouts: Unit::SendSpellNonMeleeDamageLog, SendHealSpellLog,
SendPeriodicAuraLog and SendAttackStateUpdate in Entities/Unit/Unit.cpp.
Only packets actually captured by the native fixture establish combat observations.
"""
import argparse
import json
from pathlib import Path
import struct

SPELL_START, SPELL_GO = 0x131, 0x132  # Server/Protocol/Opcodes.h
MELEE, HEAL, PERIODIC, SPELL_DAMAGE = 0x14A, 0x150, 0x24E, 0x250


class Reader:
    def __init__(self, data):
        self.data = data
        self.offset = 0

    def read(self, fmt):
        size = struct.calcsize('<' + fmt)
        if self.offset + size > len(self.data):
            raise ValueError('Truncated native combat packet')
        value = struct.unpack_from('<' + fmt, self.data, self.offset)[0]
        self.offset += size
        return value

    def guid(self):
        mask = self.read('B')
        return sum(self.read('B') << (index * 8) for index in range(8) if mask & (1 << index))


def cast_prefix(reader, opcode):
    # Spell.cpp SendSpellStart/Go. Item casts have a different first packed GUID.
    # Spell::WriteSpellGoTargets writes uncompressed ObjectGuids (ObjectGuid.cpp).
    item_or_caster, source = reader.guid(), reader.guid()
    sequence, spell, flags = reader.read('B'), reader.read('I'), reader.read('I')
    event = dict(source=source, item_or_caster=item_or_caster, sequence=sequence, spell=spell, flags=flags)
    if opcode == SPELL_START:
        event.update(kind='spell_start', timer_ms=reader.read('i'))
    else:
        event.update(kind='spell_go', server_ms=reader.read('I'))
        event['hit_guids'] = [reader.read('Q') for _ in range(reader.read('B'))]
        misses = []
        for _ in range(reader.read('B')):
            target, reason = reader.read('Q'), reader.read('B')
            reflected = reader.read('B') if reason == 11 else None  # SPELL_MISS_REFLECT
            misses.append(dict(target=target, reason=reason, reflected=reflected))
        event['misses'] = misses
    # SpellCastTargets::Write, SpellInfo.h. Only decode through the explicit object.
    # Neither the selected target nor the GO hit list proves that a heal landed.
    mask = reader.read('I')
    event['target_mask'] = mask
    event['target'] = reader.guid() if mask & (0x02 | 0x200 | 0x800 | 0x8000 | 0x10000) else 0
    return event


def decode_packet(opcode, payload):
    reader = Reader(payload)
    if opcode in {SPELL_START, SPELL_GO}:
        return cast_prefix(reader, opcode)
    if opcode == MELEE:
        hit_info = reader.read('I')
        source, target = reader.guid(), reader.guid()
        amount, overkill = reader.read('I'), reader.read('I')
        # The remaining variable attack-table fields are deliberately not interpreted.
        return dict(kind='melee_damage', source=source, target=target, spell=0,
                    amount=amount, overkill=overkill, hit_info=hit_info)
    if opcode not in {HEAL, PERIODIC, SPELL_DAMAGE}:
        raise ValueError(f'Unsupported captured opcode {opcode:#x}')
    target, source = reader.guid(), reader.guid()
    event = dict(source=source, target=target, spell=reader.read('I'))
    if opcode == SPELL_DAMAGE:
        event.update(kind='spell_damage', amount=reader.read('I'), overkill=reader.read('I'),
                     school=reader.read('B'), absorbed=reader.read('I'), resisted=reader.read('I'))
        reader.read('B')  # Physical-log display flag, not the damage amount.
        reader.read('B')
        event.update(blocked=reader.read('I'), hit_info=reader.read('I'))
        reader.read('B')
    elif opcode == HEAL:
        event.update(kind='spell_heal', amount=reader.read('I'), overheal=reader.read('I'),
                     absorbed=reader.read('I'), critical=bool(reader.read('B')))
        reader.read('B')
        if event['overheal'] > event['amount']:
            raise ValueError('Native overheal exceeds the logged heal')
        event['effective'] = event['amount'] - event['overheal']
    else:
        if reader.read('I') != 1:
            raise ValueError('Expected the paired core single-aura periodic log')
        aura = reader.read('I')
        event['aura'] = aura
        if aura in {3, 89}:  # PERIODIC_DAMAGE / PERIODIC_DAMAGE_PERCENT
            event.update(kind='periodic_damage', amount=reader.read('I'), overkill=reader.read('I'),
                         school=reader.read('I'), absorbed=reader.read('I'), resisted=reader.read('I'),
                         critical=bool(reader.read('B')))
        elif aura in {8, 20}:  # PERIODIC_HEAL / OBS_MOD_HEALTH
            event.update(kind='periodic_heal', amount=reader.read('I'), overheal=reader.read('I'),
                         absorbed=reader.read('I'), critical=bool(reader.read('B')))
            if event['overheal'] > event['amount']:
                raise ValueError('Native periodic overheal exceeds the logged heal')
            event['effective'] = event['amount'] - event['overheal']
        elif aura in {21, 24, 64}:  # OBS_MOD_POWER / PERIODIC_ENERGIZE / PERIODIC_MANA_LEECH
            event.update(kind='periodic_power', power_type=reader.read('I'), amount=reader.read('I'))
            if aura == 64:
                event['multiplier'] = reader.read('f')
        else:
            raise ValueError(f'Unsupported native periodic aura {aura}')
    return event


def read_capture(path):
    with path.open() as stream:
        return read_packet_stream(stream)


def read_packet_stream(stream):
    events = []
    for line_number, line in enumerate(stream, 1):
        if not line.strip() or line.startswith('#'):
            continue
        try:
            milliseconds, recipient, opcode, payload = line.rstrip('\n').split('\t')
            event = decode_packet(int(opcode, 0), bytes.fromhex(payload))
            events.append(dict(milliseconds=int(milliseconds), recipient=int(recipient), **event))
        except (ValueError, struct.error) as error:
            raise ValueError(f'Capture line {line_number}: {error}') from error
    return events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, help='Native capture TSV: milliseconds, recipient GUID, opcode, hex payload')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    events = read_capture(args.capture)
    result = dict(kind='Decoded captured native combat logs, not autonomous clear/capacity acceptance',
                  capture=str(args.capture), events=events,
                  limits='Capture visibility/recipient and truncation must be checked in the native fixture receipt. '
                         'Melee auxiliary attack-table fields are not decoded. Cast attempts and missing packets '
                         'are not inferred as landed effects.')
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(dict(output=str(args.output), events=len(events))))


if __name__ == '__main__':
    main()

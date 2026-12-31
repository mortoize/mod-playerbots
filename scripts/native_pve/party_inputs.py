"""Pure original-source inputs for an owned full-native party. No SQL or character mutation."""
import hashlib
import csv
import io
import json
import re

def rows(text):
    for line in text.splitlines():
        if re.match(r'^\([0-9]+,', line):
            yield next(csv.reader(io.StringIO(line.rstrip(',;')[1:-1]), delimiter=',', quotechar="'",
                                  escapechar='\\', doublequote=True))


def prepare(core, run, module=None, *, raid_gear=False):
    module = module or core / 'modules/mod-playerbots'
    conf = module / 'conf/playerbots.conf.dist'
    config = conf.read_text()
    names = {(int(c), int(s)): name.strip() for c, s, name in re.findall(
        r'^Playerbots\.PremadeSpecName\.(\d+)\.(\d+)\s*=\s*([^\n]+)', config, re.M)}
    builds = [dict(Class=int(c), Spec=int(s), Name=names[(int(c), int(s))], Link=link)
              for c, s, link in re.findall(r'^Playerbots\.PremadeSpecLink\.(\d+)\.(\d+)\.80\s*=\s*([0-5-]+)', config, re.M)
              if 'pve' in names.get((int(c), int(s)), '').lower()]
    assert len(builds) == 33
    build_file = run / 'class-builds.tsv'
    build_file.write_text(''.join(f'{b["Class"]}\t{b["Spec"]}\t{b["Name"]}\t{b["Link"]}\n' for b in builds))
    item_path = core / 'data/sql/base/db_world/item_template.sql'
    bis_path = module / 'data/sql/playerbots/updates/2026_04_28_00_playerbots_bis_gear.sql'
    text = item_path.read_text()
    schema = re.search(r'CREATE TABLE `item_template` \((.*?)\) ENGINE=', text, re.S)[1]
    columns = re.findall(r'^\s*`([^`]+)`', schema, re.M)
    items = {int(values[0]): dict(zip(columns, values)) for values in rows(text)}
    catalog = list(rows(bis_path.read_text()))
    # These are the previously checked original-item fixture presets, not production loot/acquisition.
    replacements = {
        (1, 2): {7: 37618, 11: 37186, 13: 36993, 16: 42508},
        (5, 0): {4: 39515, 7: 37730, 11: 37192, 13: 37111, 16: 40699},
        (8, 0): {7: 37730, 11: 37192, 13: 40682},
        (8, 1): {0: 37294, 7: 37730, 11: 37192, 13: 40682, 16: 40698},
        (8, 2): {7: 37730, 11: 37192, 13: 40682, 16: 40698},
    }
    # Isolated comparison, same talents and roles. 290 is a preset key, not item level.
    # Replace the two Ashen Verdict rings that require unavailable reputation.
    if raid_gear:
        replacements = {(1, 2): {11: 50642}, (5, 0): {}, (8, 2): {11: 50664}}
    preset = 290 if raid_gear else 200
    sets = []
    for (cls, spec), changes in replacements.items():
        slots = {int(row[2]): int(row[5]) for row in catalog
                 if list(map(int, row[:2])) == [cls, spec] and int(row[4]) == preset and int(row[3]) in [0, 1]}
        omitted = {}
        if raid_gear and cls == 1:
            # The fixture warrior lacks gun proficiency. Match the baseline empty ranged slot.
            assert slots[17] == 51834
            omitted[17] = slots.pop(17)
        slots.update(changes)
        required = set(range(17)) - {3}
        if int(items[slots[15]]['InventoryType']) == 17:
            required.remove(16)
            assert 16 not in slots
        assert required <= slots.keys()
        for item_id in slots.values():
            item = items[item_id]
            assert int(item['RequiredReputationFaction']) == int(item['RequiredSkill']) == 0
            assert int(item['RequiredLevel']) <= 80
            assert int(item['AllowableClass']) == -1 or int(item['AllowableClass']) & (1 << (cls - 1))
        sets.append(dict(Class=cls, Spec=spec, Slots=slots, ExplicitFixtureChanges=changes, OmittedSlots=omitted))
    gear_file = run / 'class-gear.tsv'
    gear_file.write_text(''.join(f'{s["Class"]}\t{s["Spec"]}\t{slot}\t{item}\n'
                               for s in sets for slot, item in sorted(s['Slots'].items())))
    metadata = dict(gear_preset=preset, builds=builds, sets=sets,
        sources={prefix + ':' + str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
                 for prefix, root, path in [('module', module, conf), ('core', core, item_path),
                                            ('module', module, bis_path)]},
        inputs={p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in [build_file, gear_file]},
        limits='Explicit private-fixture level80 talent/training/equipment inputs only. No production '
               'gear/talent acquisition, calibrated role capacity, complete encounter or route claimed by inputs.')
    (run / 'party-inputs.json').write_text(json.dumps(metadata, indent=2) + '\n')
    return ['--mount', f'type=bind,src={build_file},dst=/pve-class-builds.tsv,readonly',
            '--mount', f'type=bind,src={gear_file},dst=/pve-class-gear.tsv,readonly']

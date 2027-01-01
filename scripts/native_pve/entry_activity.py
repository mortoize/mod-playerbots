"""Validate the real activity reporter during a controlled five-bot RDF admission."""
import hashlib
import re


def verify_entry_activity(run, entry):
    mixed = 'native_mixed_party_group' in entry
    if mixed:
        group = int(entry['native_mixed_party_group'])
        map_id = entry['native_mixed_party_map']
        instance = entry['native_mixed_party_instance']
        difficulty = 1
        zone, area = entry['native_mixed_party_zone'], entry['native_mixed_party_area']
        bots, assignments = 4, (0, 0, 0, 4)
    else:
        group = int(entry['native_five_entry_activity_group'])
        assert int(entry['native_five_entry_activity_wait_ms']) > 0
        map_id = entry['native_five_entry_map']
        instance = entry['native_controller_rdf_original_instance']
        difficulty = int(entry['native_five_entry_difficulty'])
        zone, area = entry['native_five_entry_activity_zone'], entry['native_five_entry_activity_area']
        bots, assignments = 5, (1, 1, 3, 0)
    assert group > 0 and int(instance) > 0 and difficulty in (0, 1)
    path = run / 'logs' / 'Playerbots.log'
    raw = path.read_bytes()
    lines = raw.decode(errors='replace').splitlines()
    start, = [i for i, line in enumerate(lines) if line == f'Native RDF activity begin group={group}']
    end, = [i for i, line in enumerate(lines) if line == f'Native RDF activity end group={group}']
    assert start < end
    block = lines[start + 1:end]
    manager = [line for line in block if line.startswith("Random Bots Stats:")]
    assert manager == ([] if mixed else ["Random Bots Stats: 5 online"]), manager
    totals, = [line for line in block if line.startswith('PvE activity: ')]
    groups, = [line for line in block if line.startswith('PvE groups: ')]
    place, = [line for line in block if line.startswith('PvE place: ')]
    assert totals == (f'PvE activity: tracked={bots} fresh={bots} stale=0 unknown=0; '
                      f'world=0 dungeon={bots} raid=0 other=0'), totals
    counts = re.fullmatch(rf'PvE groups: dungeon=1 raid=0 botOnly={int(not mixed)} mixed={int(mixed)} '
                          r'unknown=0 rosterUnknown=0; queued=0 recovery=(\d+) combat=(\d+) paused=(\d+)', groups)
    assert counts and all(int(n) <= bots for n in counts.groups()), groups
    recovery, combat, _ = counts.groups()
    mode = 'heroic' if difficulty else 'normal'
    prefix = (f'PvE place: map={map_id} instance={instance} difficulty={difficulty} zone={zone} '
              f'area={area} kind=2 bots={bots} ')
    tank, healer, damage, unknown = assignments
    assert re.fullmatch(re.escape(prefix) + rf"mapName='.*' areaName='.*' mode={mode} maxPlayers=5 "
                        rf'combat={combat} recovery={recovery} inMixed={4 if mixed else 0} '
                        rf'inBotOnly={0 if mixed else 5} unclassified=0 assignedTanks={tank} '
                        rf'assignedHealers={healer} assignedDamage={damage} assignedOther=0 '
                        rf'assignmentUnknown={unknown} lfgTanks=1 lfgHealers={int(not mixed)} lfgDamage=3', place), place
    return dict(path=str(path), sha256=hashlib.sha256(raw).hexdigest(), first_line=start + 1, last_line=end + 1,
                totals=totals, groups=groups, place=place, triggered_by_test=True, manager_stats=bool(manager))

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
    reserve = not mixed and 'native_five_entry_reserve_map' in entry
    online = bots + int(reserve)
    assert manager == ([] if mixed else [f"Random Bots Stats: {online} online"]), manager
    totals, = [line for line in block if line.startswith('PvE activity: ')]
    groups, = [line for line in block if line.startswith('PvE groups: ')]
    places = [line for line in block if line.startswith('PvE place: ')]
    idle = None
    if reserve:
        place, idle = places
        outside = int(entry['native_five_entry_reserve_map'])
        assert re.fullmatch(rf"PvE place: map={outside} instance=0 difficulty=\d+ zone=\d+ area=\d+ kind=1 bots=1 "
                            r"mapName='.*' areaName='.*' mode=n/a maxPlayers=0 combat=0 recovery=0 inMixed=0 "
                            r"inBotOnly=0 unclassified=1 assignedTanks=0 assignedHealers=0 assignedDamage=0 "
                            r"assignedOther=0 assignmentUnknown=0 lfgTanks=0 lfgHealers=0 lfgDamage=0", idle), idle
    else:
        place, = places
    assert totals == (f'PvE activity: tracked={online} fresh={online} stale=0 unknown=0; '
                      f'world={int(reserve)} dungeon={bots} raid=0 other=0'), totals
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
                totals=totals, groups=groups, place=place, reserve=idle, triggered_by_test=True, manager_stats=bool(manager))

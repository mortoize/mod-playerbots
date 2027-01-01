"""Validate the real activity reporter during a controlled five-bot RDF admission."""
import hashlib
import re


def verify_entry_activity(run, entry):
    path = run / 'logs' / 'Playerbots.log'
    raw = path.read_bytes()
    lines = raw.decode(errors='replace').splitlines()
    group = int(entry['native_five_entry_activity_group'])
    assert group > 0 and int(entry['native_five_entry_activity_wait_ms']) > 0
    start, = [i for i, line in enumerate(lines) if line == f'Native RDF activity begin group={group}']
    end, = [i for i, line in enumerate(lines) if line == f'Native RDF activity end group={group}']
    assert start < end
    block = lines[start + 1:end]
    totals, = [line for line in block if line.startswith('PvE activity: ')]
    groups, = [line for line in block if line.startswith('PvE groups: ')]
    place, = [line for line in block if line.startswith('PvE place: ')]
    assert totals == 'PvE activity: tracked=5 fresh=5 stale=0 unknown=0; world=0 dungeon=5 raid=0 other=0', totals
    assert re.fullmatch(r'PvE groups: dungeon=1 raid=0 botOnly=1 mixed=0 unknown=0 rosterUnknown=0; '
                        r'queued=0 recovery=\d+ combat=\d+ paused=\d+', groups), groups
    mode = 'heroic' if int(entry['native_five_entry_difficulty']) else 'normal'
    prefix = (f"PvE place: map={entry['native_five_entry_map']} instance={entry['native_controller_rdf_original_instance']} "
              f"difficulty={entry['native_five_entry_difficulty']} zone={entry['native_five_entry_activity_zone']} "
              f"area={entry['native_five_entry_activity_area']} kind=2 bots=5 ")
    assert re.fullmatch(re.escape(prefix) + rf"mapName='.*' areaName='.*' mode={mode} maxPlayers=\d+ "
                        r'combat=\d+ recovery=\d+ inMixed=0 inBotOnly=5 unclassified=0 '
                        r'assignedTanks=1 assignedHealers=1 assignedDamage=3 assignedOther=0 assignmentUnknown=0',
                        place), place
    return dict(path=str(path), sha256=hashlib.sha256(raw).hexdigest(), first_line=start + 1, last_line=end + 1,
                totals=totals, groups=groups, place=place, triggered_by_test=True)

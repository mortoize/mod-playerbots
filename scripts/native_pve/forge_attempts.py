"""Read-only UK forge measurements. Never feeds discovery or changes test status.

Sources: PveNativeWorldGameplayTest::CheckNativeOwnedForgeCombat, NativeCombatPacketCapture,
PveEntranceMuster::ObserveForgeContact and the paired combat_packets wire decoder.
An authorized planning sample near a real hit is a correlation, not an execution receipt.
"""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path

from combat_packets import read_packet_stream


DAMAGE = {'melee_damage', 'spell_damage', 'periodic_damage'}
LIMITS = ('Tank view and optional independent priest view, configured L80 team after L68 normal UK admission. '
          'Not live L80 eligibility, heroic evidence, a full-run result or an authority source. '
          'Hit-to-observed-death time excludes pre-hit travel. HP and mana minima are samples. '
          'Missing packets, failed pulls and unsampled actions are not zero capability.')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def cohort(inputs):
    roles, levels, classes, learned = {}, {}, {}, set()
    for row in inputs:
        if row['context'] != 'configured_group':
            continue
        actor = int(row['actor'])
        cls = int(row['class'])
        require(actor > 0 and classes.setdefault(actor, cls) == cls, 'changed class')
        if row['category'] == 'actor' and row['key'] in ('level', 'candidate_role'):
            values = levels if row['key'] == 'level' else roles
            require(actor not in values, 'ambiguous actor')
            values[actor] = int(row['value'])
        if row['category'] == 'known_spell' and row['key'] == 'known' and row['value'] == '1':
            learned.add((actor, int(row['index'])))
    require(roles.keys() == levels.keys() == classes.keys() and set(levels.values()) == {80},
            'incomplete L80 inputs')
    require(sorted((r, classes[a]) for a, r in roles.items()) ==
            [(1, 1), (2, 5), (3, 8), (3, 8), (3, 8)], 'different configured party')
    tank, = [a for a in roles if roles[a] == 1]
    require((tank, 57755) in learned and all((a, 42842) in learned for a in roles if roles[a] == 3),
            'unmatched spell inputs')
    return roles, tank


def properties(row):
    return dict(item.split('=', 1) for item in row['info'].split(',') if '=' in item)


def hall_strikes(rows, events, roles, tank):
    """Correlate positive overkill with an exact UK hall contact in the tank view."""
    contacts = {}
    instance = None
    identities = {}
    for row in rows:
        if row['event'] not in ('drake-contact', 'drake-death'):
            continue
        data = properties(row)
        guid, spawn, entry = (int(data[key]) for key in ('source', 'spawn', 'entry'))
        require((entry == 24082 and 1971381 <= spawn <= 1971385) or
                (entry == 24083 and spawn in {125948, 125949, 125950, 125951, 125953}),
                'unknown hall contact')
        require(guid > 0 and int(row['actor']) == tank and
                int(row['instance']) > 0 and instance in (None, row['instance']) and
                int(row['spawn']) == 126025 and int(row['entry']) == 23953 and int(row['ms']) >= 0,
                'ambiguous hall contact')
        instance = row['instance']
        if row['event'] == 'drake-death':
            contact = contacts.get(guid)
            require(contact is not None and identities[guid] == (spawn, entry) and
                    'native_death_ms' not in contact and int(row['ms']) >= contact['contact_ms'] and
                    data.get('hp') == '0', 'unmatched native death')
            contact['native_death_ms'] = int(row['ms'])
            continue
        require(guid not in contacts, 'duplicate hall contact')
        identities[guid] = (spawn, entry)
        contacts[guid] = dict(spawn=spawn, contact_ms=int(row['ms']), lethal_hit=None)
    for event in events:
        contact = contacts.get(event.get('target'))
        if (not contact or event['kind'] not in DAMAGE or event['recipient'] != tank or
                event['source'] not in roles or event['milliseconds'] < contact['contact_ms'] or
                not 0 < event.get('overkill', 0) < event['amount']):
            continue
        require(contact['lethal_hit'] is None, 'duplicate hall lethal hit')
        contact['lethal_hit'] = dict(actor=event['source'], spell=event.get('spell', 0),
                                     ms=event['milliseconds'], elapsed_ms=event['milliseconds'] - contact['contact_ms'])
    return list(contacts.values())


def observe_hall(run):
    hashes = {}

    def lines(name):
        data = (run / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        # A stopped test can leave an unterminated record. Never decode that tail.
        return io.StringIO(data[:data.rfind(b'\n') + 1].decode('utf-8'))

    roles, tank = cohort(csv.DictReader(lines('native-capacity-inputs.tsv'), delimiter='\t'))
    rows = csv.DictReader(lines('owned-prince.tsv'), delimiter='\t')
    events = read_packet_stream(lines('owned-prince-packets.tsv'))
    return dict(contacts=hall_strikes(rows, events, roles, tank), sha256=hashes,
                limits='Native zero-health death observations and tank-view positive overkill are independent. Missing observations are unknown. No run completion inference.')


def mage_forecast(plan, mages, targets):
    """PveUkForgeDamage.cpp reserves one extra in-flight cast per target."""
    if 'magePlan' not in plan and 'enemyHp' not in plan:
        return None
    require('magePlan' in plan and int(plan.get('enemyHp', 0)) > 0, 'partial mage plan')
    extra = int(plan.get('mageExtraMs', 0))
    mode = plan.get('mageCredit')
    require((mode is None and 'mageExtraMs' not in plan) or
            (mode == 'weakest-two' and 0 < extra <= 120000), 'invalid mage allowance')
    actors = {}
    for value in plan['magePlan'].rstrip('/').split('/'):
        actor, spell, minimum, first, interval, casts, mana = map(int, value.split(':'))
        require(actor in mages and str(actor) not in actors and spell == 42842 and
                min(minimum, first, interval, mana) > 0 and casts >= targets, 'different mage plan')
        early = (extra + interval - 1) // interval
        require(casts >= targets + early and first > extra, 'insufficient mage reserve')
        actors[str(actor)] = dict(minimum_across_pack=minimum, first_ms=first, interval_ms=interval,
                                  forecast_landings=casts - targets - early, reserved_casts=casts, planned_mana=mana)
        if mode:
            actors[str(actor)]['early_reserve'] = early
    require(len(actors) == len(mages), 'missing mage plan')
    result = dict(enemy_health=int(plan['enemyHp']), actors=actors)
    if mode:
        result.update(damage_credit=mode, extra_startup_ms=extra)
    return result


def frostbolt_window(plan, packets, roles, enemies, deaths, hit_ms):
    """Count landed logs, never inferred casts. Death may censor later planned landings.
    This window starts at the tank hit, not the earlier planning sample or dispatch.
    A pack minimum is not a per-target prediction. No inference from missing hits.
    """
    mages = sorted(a for a, role in roles.items() if role == 3)
    forecast = mage_forecast(plan, mages, len(enemies))
    deadline = hit_ms + int(plan['horizon'])
    end = {int(row['guid']): int(row['ms']) for row in deaths}
    totals, first, targets = [], {}, {}
    for guid, spawn in enemies.items():
        by_actor = {}
        for actor in mages:
            hits = [e for e in packets if e['source'] == actor and e['target'] == guid
                    and e['kind'] == 'spell_damage' and e['spell'] == 42842 and
                    hit_ms <= e['milliseconds'] <= min(deadline, end[guid]) and e['amount'] > 0]
            # Unit::SendSpellNonMeleeDamageLog emits damage and excess over current HP.
            # Absorbed, resisted and blocked damage must not be subtracted again.
            require(all(0 <= e.get('overkill', -1) <= e['amount'] for e in hits), 'invalid Frostbolt overkill')
            hits = [e for e in hits if e['amount'] > e['overkill']]
            by_actor[str(actor)] = None
            if not hits:
                continue
            times = [e['milliseconds'] - hit_ms for e in hits]
            effective = sum(e['amount'] - e['overkill'] for e in hits)
            totals.append(effective)
            first[actor] = min(first.get(actor, min(times)), min(times))
            by_actor[str(actor)] = dict(hits=len(times), first_ms=min(times), last_ms=max(times),
                                        effective=effective, overkill=sum(e['overkill'] for e in hits))
        targets[str(guid)] = dict(spawn=spawn, observed_death_ms_after_hit=end[guid] - hit_ms,
                                  actors=by_actor)
    return dict(forecast=forecast, targets=targets, observed_mages=len(first),
                all_mages_first_hit_across_pack_ms=max(first.values()) if len(first) == len(mages) else None,
                logged_effective=sum(totals) if totals else None)


def priest_tank_events(events, caster, tank):
    # Unit::SendHealSpellLog and SendPeriodicAuraLog transmit post-absorb amounts.
    # Do not add two views of the same heal or score Renew ticks as Flash Heal.
    return [dict(ms=e['milliseconds'], spell=e['spell'], kind=e['kind'], effective=e['effective'],
                 overheal=e['overheal'], absorbed=e['absorbed'])
            for e in events if e['source'] == caster and e['target'] == tank
            and e['kind'] in {'spell_heal', 'periodic_heal'}]


def priest_casts(events, caster):
    # Keep both stages. A server timestamp may wrap and the cast counter may repeat.
    # Neither is a reliable key for pairing START, GO and the separate heal log.
    return [dict(ms=e['milliseconds'], kind=e['kind'], spell=e['spell'], target=e['target'],
                 sequence=e['sequence'], item_or_caster=e['item_or_caster'],
                 timer_ms=e.get('timer_ms'), server_ms=e.get('server_ms'),
                 hit_guids=e.get('hit_guids'), misses=e.get('misses'))
            for e in events if e['source'] == caster and e['kind'] in {'spell_start', 'spell_go'}]


def priest_timing(events, caster, tank, origin, death):
    casts = [e for e in priest_casts(events, caster) if origin <= e['ms'] <= death]
    heals = [e for e in priest_tank_events(events, caster, tank)
             if origin <= e['ms'] <= death and e['effective'] > 0]
    flash = [e for e in casts if e['spell'] == 48071 and e['target'] == tank]

    def first(rows):
        return min((e['ms'] - origin for e in rows), default=None)

    return dict(cast_packets=casts, first_effective_tank_heal_ms=first(heals),
                first_effective_direct_tank_heal_ms=first(e for e in heals if e['kind'] == 'spell_heal'),
                first_effective_flash_ms=first(e for e in heals if e['kind'] == 'spell_heal' and e['spell'] == 48071),
                first_flash_start_ms=first(e for e in flash if e['kind'] == 'spell_start'),
                first_flash_go_ms=first(e for e in flash if e['kind'] == 'spell_go'),
                limits='Offsets from priest-view opening hit through observed death, including after horizon. '
                       'Missing stages are unknown. GO, periodic healing and overheal never prove a direct heal.')


def healing_window(rows, plan, priest_events, caster, tank, hit, death):
    start = hit['milliseconds']
    forecast = None
    if 'healPlan' in plan:
        actor, patient, spell, first, cadence, minimum, mana = map(int, plan['healPlan'].split(':'))
        require(actor == caster and patient == tank and spell == 48071 and min(first, cadence) > 0,
                'different direct heal plan')
        forecast = dict(spell=spell, first_ms=first, cadence_ms=cadence, minimum=minimum, mana=mana)
    samples, casts = [], []
    for row in rows:
        ms = int(row['ms'])
        if row['event'] != 'player' or not start <= ms <= death or not row.get('info'):
            continue
        data = properties(row)
        if int(row['guid']) == caster and int(data.get('cast', 0)):
            casts.append(dict(ms=ms, spell=int(data['cast']), target=int(data['target'])))
        if int(row['guid']) == tank and 'maxHp' in data:
            hp, maximum = int(row['health']), int(data['maxHp'])
            require(0 < hp <= maximum, 'invalid tank health sample')
            # HealthTriggers.h uses strict upper bounds. These are sample bands,
            # not evidence the AI selected the tank or evaluated a trigger.
            samples.append(dict(hp_percent=100 * hp / maximum,
                                medium=100 * hp < int(data['medium']) * maximum,
                                almost=100 * hp < int(data['almost']) * maximum,
                                shield=int(data['shield']), renew=int(data['renew'])))
    bands = None
    if samples:
        bands = dict(count=len(samples), minimum_percent=min(s['hp_percent'] for s in samples),
                     **{k: sum(s[k] for s in samples) for k in ('medium', 'almost', 'shield', 'renew')})
    view = None
    if priest_events is not None:
        anchors = [e for e in priest_events if e['kind'] == 'spell_damage' and e['source'] == tank and
                   e['target'] == hit['target'] and e['spell'] == 57755 and e['amount'] == hit['amount']
                   and abs(e['milliseconds'] - start) <= 250]
        if len(anchors) == 1 and anchors[0]['milliseconds'] <= death:
            origin = anchors[0]['milliseconds']
            heals = [e for e in priest_tank_events(priest_events, caster, tank) if origin <= e['ms'] <= death]
            direct = [e for e in heals if e['kind'] == 'spell_heal' and e['spell'] == 48071
                      and e['ms'] - origin <= int(plan['horizon'])]
            view = dict(origin_ms=origin, tank_heals=heals, flash_hits=len(direct),
                        timing=priest_timing(priest_events, caster, tank, origin, death),
                        flash_effective=sum(e['effective'] for e in direct) if direct else None)
    return dict(forecast=forecast, tank_samples=bands, sampled_casts=casts, priest_view=view)


def victim_samples(rows, enemies, roles, tank, begin, end):
    """Report observed changes only. A sampled return does not prove a successful taunt."""
    result = {}
    for row in rows:
        if row['event'] != 'source' or not begin <= int(row['ms']) <= end:
            continue
        enemy, spawn = int(row['guid']), int(row['spawn'])
        if enemy not in enemies:
            continue
        require(enemies[enemy] == spawn, 'changed threat source')
        victim = int(row['victim'])
        sample = result.setdefault(str(enemy), dict(spawn=spawn, samples=0, off_tank=0, no_victim=0,
                                                   taunt_samples=None, changes=[]))
        sample['samples'] += 1
        sample['off_tank'] += victim not in (0, tank)
        sample['no_victim'] += victim == 0
        info = properties(row)
        ledger = None
        if info:
            require(info.get('taunted') in ('0', '1') and 'lastVictim' in info and
                    len(info) == len(row['info'].split(',')), 'invalid threat trace')
            amounts = {}
            melee = {}
            for key, raw in info.items():
                if key in ('taunted', 'lastVictim'):
                    continue
                prefix = next((p for p in ('threat', 'petThreat', 'melee') if key.startswith(p)), None)
                require(prefix is not None, 'unknown threat field')
                actor = int(key[len(prefix):])
                require(actor > 0 and ((actor in roles) != (prefix == 'petThreat')), 'foreign threat actor')
                if prefix == 'melee':
                    require(raw in ('0', '1'), 'invalid melee flag')
                    melee[str(actor)] = bool(int(raw))
                else:
                    value = float(raw)
                    require(math.isfinite(value) and value >= 0, 'invalid threat')
                    amounts[str(actor)] = value
            taunted = bool(int(info['taunted']))
            sample['taunt_samples'] = (sample['taunt_samples'] or 0) + int(taunted)
            ledger = dict(last_victim=int(info['lastVictim']), taunted=taunted, threat=amounts, melee=melee)
        changes = sample['changes']
        if not changes or changes[-1]['victim'] != victim:
            changes.append(dict(ms=int(row['ms']), victim=victim, role=roles.get(victim), ledger=ledger))
    return result


def off_tank_contact(part, events, priest, roles, tank, enemies, start, first, death):
    """Single native link, zero observed threat and two agreeing packet views.
    Return no classification when any required observation is missing or ambiguous.
    """
    if not priest or len(enemies) != 1:
        return None
    enemy, = enemies
    at = [r for r in part if int(r['ms']) == first]
    links = [r for r in at if r['event'] == 'engaged']
    recipients = [r for r in at if r['event'] == 'recipient']
    sources = [r for r in at if r['event'] == 'source']
    if not len(links) == len(recipients) == len(sources) == 1:
        return None
    link, recipient, source = links[0], recipients[0], sources[0]
    victim = int(link.get('link', 0))
    if (victim not in roles or victim == tank or int(recipient['guid']) != victim or
            int(recipient.get('link', 0)) != enemy or int(source['guid']) != enemy or
            int(source['spawn']) != enemies[enemy] or int(source['entry']) != int(link['entry']) or
            any(int(r.get('combat', 0)) != 1 or int(r.get('health', 0)) <= 0 for r in (link, recipient, source)) or
            int(source['health']) != int(link['health']) or link.get('info') != '0' or
            any(int(r.get('victim', 0)) != victim for r in (link, source))):
        return None
    routes = [(int(r['ms']), r) for r in part if r['event'] == 'route' and int(r['guid']) == tank]
    prior = [ms for ms, _ in routes if start < ms < first]
    if not prior or first - max(prior) > 500:
        return None
    before = max(prior)
    for ms in (before, first):
        samples = [r for stamp, r in routes if stamp == ms]
        if len(samples) != 1 or int(samples[0].get('combat', -1)) != 0:
            return None
        plan = properties(samples[0])
        if (ms == before and not all(plan.get(k) == v for k, v in
                [('frame', '1'), ('progress', '1'), ('authorized', '0'), ('task', '0')])):
            return None
    if any((properties(r).get('step') == 'heroic-throw' or properties(r).get('authorized') == '1')
           for ms, r in routes if first - 1000 <= ms <= first):
        return None
    idle = [r for r in part if r['event'] == 'player' and int(r['ms']) == before]
    if (len(idle) != len(roles) or {int(r['guid']) for r in idle} != roles.keys() or
            any(int(r.get('health', 0)) <= 0 or int(r.get('combat', -1)) != 0 for r in idle)):
        return None
    if not source.get('info'):
        return None
    samples = victim_samples(part, enemies, roles, tank, first, death)[str(enemy)]
    ledger = samples['changes'][0]['ledger']
    if (not ledger or ledger['taunted'] or ledger['last_victim'] != victim or
            not all(str(a) in ledger['threat'] for a in roles) or any(ledger['threat'].values())):
        return None

    def sequence(stream):
        window = [e for e in stream if start < e['milliseconds'] <= death]
        if any(e.get('spell') == 57755 for e in window):
            return None
        combat = [e for e in window if e['kind'] in DAMAGE and enemy in (e['source'], e['target'])]
        if not combat:
            return None
        swing = min(combat, key=lambda e: e['milliseconds'])
        ms = swing['milliseconds']
        if (swing['kind'] != 'melee_damage' or swing['source'] != enemy or swing['target'] != victim or
                not first <= ms <= first + 2000 or sum(e['milliseconds'] == ms for e in combat) != 1 or
                any(e['milliseconds'] <= ms and (e.get('target') == enemy or enemy in e.get('hit_guids', []))
                    for e in window)):
            return None
        outgoing = [e for e in combat if e['target'] == enemy]
        if not outgoing:
            return None
        hit = min(outgoing, key=lambda e: e['milliseconds'])
        if (hit['source'] not in roles or hit['amount'] <= 0 or hit['milliseconds'] <= ms or
                sum(e['milliseconds'] == hit['milliseconds'] for e in outgoing) != 1):
            return None
        return swing, hit

    left, right = sequence(events), sequence(priest)
    if not left or not right:
        return None
    for a, b in zip(left, right):
        if (abs(a['milliseconds'] - b['milliseconds']) > 25 or
                any(a.get(k) != b.get(k) for k in ('kind', 'source', 'target', 'spell', 'amount'))):
            return None

    def paired(index):
        a, b = left[index], right[index]
        return dict(kind=a['kind'], source=a['source'], target=a['target'], amount=a['amount'],
                    spell=a.get('spell'), tank_ms=a['milliseconds'], priest_ms=b['milliseconds'])

    acquired = next((v['ms'] for v in samples['changes'] if v['victim'] == tank), None)
    return dict(guid=enemy, spawn=enemies[enemy], victim=victim, role=roles[victim], last_quiet_sample_ms=before,
                first_contact_ms=first, initial_threat=ledger['threat'], npc_swing=paired(0), party_hit=paired(1),
                first_tank_victim_sample_ms=acquired,
                contact_to_tank_sample_ms=acquired - first if acquired is not None else None,
                observed_death_ms=death, contact_to_death_ms=death - first)


def match(rows, events, roles, tank, priest_events=None):
    caster, = [a for a in roles if roles[a] == 2]
    if priest_events is not None:
        require(priest_events and all(e['recipient'] == caster for e in priest_events), 'wrong priest recipient')
    # Match only complete quiet-bounded packs to one observed stationary tank opening.
    require({int(row['guid']) for row in rows if row['event'] == 'player'} == roles.keys(), 'different roster')
    require(all(event['recipient'] == tank for event in events), 'different visibility recipient')
    result, omitted, off_tank = [], [], []
    offset, previous = 0, -1
    seen, spawns_seen = set(), set()
    for index, boundary in enumerate(rows):
        if boundary['event'] != 'pack-cleared':
            continue
        part = rows[offset:index]
        offset = index + 1
        quiet = int(boundary['ms'])
        require(quiet > previous and int(boundary['guid']) == tank, 'invalid quiet boundary')
        contacts = [r for r in part if r['event'] == 'engaged']
        enemies = {}
        for r in contacts:
            guid, spawn = int(r['guid']), int(r['spawn'])
            expected = 24078 if spawn <= 125902 else 24079 if spawn <= 125905 else 24080
            require(guid > 0 and guid not in roles and 125894 <= spawn <= 125910 and
                    int(r['entry']) == expected and enemies.setdefault(guid, spawn) == spawn, 'foreign source')
        deaths = [r for r in part if r['event'] == 'death']
        require(enemies and len(deaths) == len(enemies) == len(set(enemies.values())) and
                {int(r['guid']): int(r['spawn']) for r in deaths if int(r['health']) == 0} == enemies and
                seen.isdisjoint(enemies) and spawns_seen.isdisjoint(enemies.values()), 'ambiguous source lifecycle')
        seen.update(enemies)
        spawns_seen.update(enemies.values())
        first = min(int(r['ms']) for r in contacts)
        death = max(int(r['ms']) for r in deaths)
        require(previous < first <= death <= quiet - 1000, 'inconsistent encounter times')
        start, previous = previous, quiet
        summary = dict(pack=int(boundary['info']), spawns=sorted(enemies.values()))
        throws = [e for e in events if start < e['milliseconds'] <= death and e['source'] == tank
                  and e['target'] in enemies and e['kind'] == 'spell_damage' and e['spell'] == 57755 and e['amount'] > 0]
        if len(throws) != 1 or abs(throws[0]['milliseconds'] - first) > 250:
            summary['opening_damage_events'] = len(throws)
            if len(throws) == 1:
                summary['hit_minus_first_contact_ms'] = throws[0]['milliseconds'] - first
            # A priest can see the explicit SMSG_SPELL_GO miss even when the tank
            # has no damage event. Never use it to qualify a matched damage sample.
            attempts = [e for e in priest_events or () if start < e['milliseconds'] <= death and
                        e['source'] == tank and e['kind'] == 'spell_go' and e['spell'] == 57755 and
                        e['target'] in enemies]
            if not throws and len(attempts) == 1:
                attempt, = attempts
                misses = attempt.get('misses', [])
                if (attempt.get('hit_guids') == [] and len(misses) == 1 and
                        misses[0]['target'] == attempt['target'] and misses[0]['reason'] == 1):
                    summary['priest_observed_throw_miss'] = dict(ms=attempt['milliseconds'],
                                                                 spawn=enemies[attempt['target']])
            if not throws:
                observation = off_tank_contact(part, events, priest_events, roles, tank, enemies, start, first, death)
                if observation:
                    off_tank.append(dict(pack=summary['pack'], **observation))
            omitted.append(dict(**summary, reason='no unique opening hit near first contact'))
            continue
        hit = throws[0]
        plans = []
        last_authorized = None
        for r in part:
            ms = int(r['ms'])
            if r['event'] != 'route' or int(r['guid']) != tank or ms > hit['milliseconds']:
                continue
            plan = properties(r)
            if (plan.get('step') != 'heroic-throw' or plan.get('authorized') != '1' or
                    plan.get('frame') != '1' or plan.get('progress') != '1' or int(plan.get('task', 0)) <= 0):
                continue
            last_authorized = ms
            if hit['milliseconds'] - ms <= 1000:
                plans.append((ms, plan))
        if not plans or len({p['task'] for _, p in plans}) != 1:
            summary['recent_tasks'] = len({p['task'] for _, p in plans})
            if last_authorized is not None:
                summary['last_authorization_age_ms'] = hit['milliseconds'] - last_authorized
            omitted.append(dict(**summary, reason='no unambiguous recent authorized task'))
            continue
        sampled, plan = plans[-1]
        predicted = sorted(int(x) for x in plan['spawns'].split('/') if x)
        if (int(plan['blocker']) != hit['target'] or predicted != summary['spawns'] or
                not 0 < int(plan['horizon']) <= 120000):
            # Only explain a roster difference for a uniquely matched opener. Independent
            # views may miss packets. A first observed hit does not establish aggro causality.
            if (int(plan['blocker']) == hit['target'] and 0 < int(plan['horizon']) <= 120000 and
                    enemies[hit['target']] in predicted and len(set(predicted)) == len(predicted)):
                summary['forecast_spawns'] = predicted
                unexpected = []
                for guid, spawn in sorted(enemies.items(), key=lambda item: item[1]):
                    if spawn in predicted:
                        continue
                    contact = min(int(r['ms']) for r in contacts if int(r['guid']) == guid)
                    end = next(int(r['ms']) for r in deaths if int(r['guid']) == guid)
                    row = dict(spawn=spawn, first_contact_ms=contact)
                    for view, stream in [('tank', events), ('priest', priest_events or ())]:
                        candidates = [e for e in stream if start < e['milliseconds'] <= end and
                                      e['target'] == guid and e['source'] in roles and e['kind'] in DAMAGE and
                                      e['amount'] > 0]
                        if candidates:
                            first_seen = min(e['milliseconds'] for e in candidates)
                            row[view] = [dict(ms=first_seen, actor=e['source'], spell=e['spell'], amount=e['amount'])
                                         for e in candidates if e['milliseconds'] == first_seen]
                    unexpected.append(row)
                summary['unplanned_contacts'] = unexpected
            omitted.append(dict(**summary, reason='different forecast or assistance group'))
            continue
        begin = min(first, hit['milliseconds'])
        packets = [e for e in events if begin <= e['milliseconds'] <= death]
        players = {}
        for actor, role in sorted(roles.items()):
            samples = [r for r in part if r['event'] == 'player' and int(r['guid']) == actor and
                       begin <= int(r['ms']) <= death]
            if not samples or any(int(r['health']) <= 0 for r in samples):
                break
            bolts = [e for e in packets if role == 3 and e['kind'] == 'spell_damage' and e['source'] == actor
                     and e['target'] in enemies and e['spell'] == 42842 and e['amount'] > 0]
            heals = [e for e in packets if role == 2 and e['source'] == actor and e['target'] == tank and
                     e['kind'] in {'spell_heal', 'periodic_heal'}]
            incoming = [e for e in packets if e['target'] == actor and e['source'] in enemies and e['kind'] in DAMAGE]
            players[str(actor)] = dict(role=role, samples=len(samples),
                minimum_health=min(int(r['health']) for r in samples),
                minimum_mana=min(int(r['mana']) for r in samples) if role != 1 else None,
                incoming_logged=sum(e['amount'] for e in incoming),
                frostbolt_hits=len(bolts) if role == 3 else None,
                frostbolt_logged=sum(e['amount'] for e in bolts) if role == 3 else None,
                effective_healing_on_tank=sum(e['effective'] for e in heals) if heals else None,
                healing_events_on_tank=len(heals) if role == 2 else None)
        if len(players) != 5:
            omitted.append(dict(**summary, reason='incomplete living cohort samples'))
            continue
        result.append(dict(**summary, task=int(plan['task']), sample_ms=sampled, hit_ms=hit['milliseconds'],
                           target=hit['target'], target_spawn=enemies[hit['target']], observed_death_ms=death,
                           forecast_ms=int(plan['horizon']), hit_to_last_death_ms=death - hit['milliseconds'],
                           frostbolt_window=frostbolt_window(plan, packets, roles, enemies, deaths,
                                                             hit['milliseconds']),
                           healing=healing_window(part, plan, priest_events, caster, tank, hit, death),
                           victims=victim_samples(part, enemies, roles, tank, begin, death),
                           planned_heals=int(plan['heals']), actors=players))
    return dict(matched=result, unmatched=omitted,
                off_tank_without_observed_throw=dict(
                    observations=off_tank,
                    sources=['forge-combat.tsv: player, route, engaged, recipient, source, death, pack-cleared',
                             'forge-combat-packets.tsv', 'forge-priest-packets.tsv'],
                    limits='Subset of unmatched packs, never a forecast or additional kill. Single source, prior idle '
                           'sample within 500 ms, no observed tank authorization in the last second, zero initial '
                           'observed party threat, first logged damage event an NPC swing within 2 s (may do zero), '
                           'then positive party damage. Both views agree within 25 ms and neither records 57755 '
                           'between previous clear (or stream start) and death. Does not prove absence of a cast, '
                           'proximity aggro, who initiated combat or why the victim changed. Missing evidence is unknown.'),
                unfinished_contacts=any(row['event'] == 'engaged' for row in rows[offset:]), limits=LIMITS)


def snapshot(path, hashes, length=None):
    if length is None:
        length = path.stat().st_size
    require(type(length) is int and 0 < length <= min(path.stat().st_size, 64 * 1024 * 1024),
            'invalid capture boundary')
    with path.open('rb') as raw:
        data = raw.read(length)
    require(len(data) == length, 'partial snapshot')
    if hashes is not None:
        hashes[path.name] = hashlib.sha256(data).hexdigest()
    return data


def checked_stream(path, length, hashes=None):
    data = snapshot(path, hashes, length)
    require(data.endswith(bytes([10])), 'partial stream line')
    return io.StringIO(data.decode('utf-8'))


def observe(run, report):
    require(report.get('native_controller_rdf_owned_forge_combat_requested') is True and
            report.get('live_sql') is False and report.get('live_deployment') is False, 'not isolated forge fixture')
    capture = run / 'forge-combat-packets.tsv'
    meta = Path(str(capture) + '.json')
    actors = run / 'native-capacity-inputs.tsv'
    combat = run / 'forge-combat.tsv'
    prefix = not meta.exists()
    if prefix:
        meta = Path(str(capture) + '.prefix.json')
    # Writers may already be appending the next pack. Hash only the bytes
    # actually decoded, including the exact metadata selecting the prefix.
    hashes = {}
    metadata = json.loads(snapshot(meta, hashes))
    if prefix:
        require(metadata['format'] == 'pve-native-prefix-v1', 'invalid prefix format')
        packet_size, route_size = metadata['packet_bytes'], metadata['route_bytes']
    else:
        require(metadata['format'] == 'pve-native-packets-v1' and metadata['complete_write'] is True and
                metadata['truncated'] is False, 'incomplete native stream')
        packet_size, route_size = capture.stat().st_size, combat.stat().st_size
    with io.StringIO(snapshot(actors, hashes).decode('utf-8')) as stream:
        roles, tank = cohort(csv.DictReader(stream, delimiter='\t'))
    with checked_stream(capture, packet_size, hashes) as stream:
        events = read_packet_stream(stream)
        require(events and len(events) == metadata['packets'] and metadata['recipient_guid'] == tank,
                'incomplete or foreign packets')
        stream.seek(0)
        size = sum(len(bytes.fromhex(line.split('\t')[-1])) for line in stream if line.strip() and not line.startswith('#'))
    require(size == metadata['payload_bytes'], 'packet byte mismatch')
    with checked_stream(combat, route_size, hashes) as stream:
        rows = list(csv.DictReader(stream, delimiter=chr(9)))
        if prefix:
            require(rows and rows[-1]['event'] == 'pack-cleared', 'unsealed pack')
        priest_capture = run / 'forge-priest-packets.tsv'
        priest_events = None
        if priest_capture.exists():
            priest_meta = Path(str(priest_capture) + ('.prefix.json' if prefix else '.json'))
            require(0 < priest_meta.stat().st_size <= 65536, 'invalid priest metadata')
            meta_data = json.loads(snapshot(priest_meta, hashes))
            caster, = [a for a in roles if roles[a] == 2]
            require(meta_data['recipient_guid'] == caster, 'different priest')
            if prefix:
                require(meta_data['format'] == 'pve-native-prefix-v1' and meta_data['route_bytes'] == route_size,
                        'disjoint checkpoints')
                length = meta_data['packet_bytes']
            else:
                require(meta_data['format'] == 'pve-native-packets-v1' and meta_data['complete_write'] is True
                        and meta_data['truncated'] is False, 'incomplete priest stream')
                length = priest_capture.stat().st_size
            with checked_stream(priest_capture, length, hashes) as reader:
                priest_events = read_packet_stream(reader)
                reader.seek(0)
                count = sum(len(bytes.fromhex(line.split(chr(9))[-1])) for line in reader
                            if line.strip() and not line.startswith('#'))
            require(len(priest_events) == meta_data['packets'] and count == meta_data['payload_bytes'],
                    'priest packet count or byte mismatch')
        result = match(rows, events, roles, tank, priest_events)
        caster, = [a for a in roles if roles[a] == 2]
        result['whole_stream_priest_casts'] = (
            priest_casts(priest_events, caster) if priest_events is not None else None)
        result['whole_stream_tank_heals'] = dict(
            tank_view=priest_tank_events(events, caster, tank),
            priest_view=priest_tank_events(priest_events, caster, tank) if priest_events is not None else None,
            limits='Independent streams. Includes unmatched and out-of-combat events. Do not sum views.')
    return dict(**result, prefix_only=prefix, packet_bytes=packet_size, route_bytes=route_size,
                module=report['module_commit'], core=report['core'], binary=report['binary_sha256'],
                sha256=hashes, hash_scope='sealed prefix' if prefix else 'complete streams')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    folder = parser.parse_args().run
    print(json.dumps(observe(folder, json.loads((folder / 'receipt.json').read_text())), indent=2))

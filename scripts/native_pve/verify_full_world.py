"""In-process original full-world integration. No world/auth/client network listeners.

Reuses only the owned T-backed fixture data initialized by the original native updater.
Source/cache identities and original SQL are checked. No object-tree/data copies.
"""
import argparse
import csv
from world_binary import snapshot_binary
from entry_activity import verify_entry_activity
import datetime
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

from party_inputs import prepare
from actor_databases import prepare_actor_databases
from combat_packets import read_capture
from forge_attempts import observe_hall
from forge_attempts import observe as observe_forge_attempts
from route_progress import route_progress

LABEL = 'playerbots-cooperative-pve-full-native-integration'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--prepared-receipt', type=Path, required=True, help='Successful original updater/dry-run receipt')
parser.add_argument('--build-receipt', type=Path, required=True, help='Successful paired native unit build/test receipt')
parser.add_argument('--build', type=Path, required=True, help='Existing CMake build directory; no copy/rebuild')
parser.add_argument('--build-lock', type=Path, required=True, help='Same flock file used by the build writer')
parser.add_argument('--client-data', type=Path, required=True, help='Existing maps/vmaps/mmaps/dbc/Cameras directory')
parser.add_argument('--evidence', type=Path, required=True, help='Writable run artifact directory on the work disk')
parser.add_argument('--core', type=Path, required=True)
parser.add_argument('--module', type=Path, default=Path(__file__).resolve().parents[2])
parser.add_argument('--module-manifest', type=Path, help='Override relocated build receipt source_manifest path')
parser.add_argument('--prepared-manifest', type=Path, help='Override relocated prepared receipt source_manifest path')
parser.add_argument('--fixture-data', type=Path, help='Override relocated prepared receipt data_directory path')
parser.add_argument('--cold-item-cache', action='store_true', help='Owned fixture only: rebuild native derived random-item cache before testing admission')
parser.add_argument('--fresh-actor-databases', action='store_true', help='New complete native character/module schemas with original reference data and empty actor state; preserve original fixture histories')
parser.add_argument('--ai-debug-log', action='store_true', help='Include existing native per-action debug logs for bot-only groups; no AI behavior override')
parser.add_argument('--controller-group', action='store_true', help='Use the durable native controller for group formation with ordinary World/AI updates; no combat or production profile activation')
parser.add_argument('--controller-rdf-corpse-cycle', action='store_true', help='Actual level68 RDF/DB controller through native UK death, party wait, automatic release and corpse return; content/composition and other-party scheduling inputs supplied')
parser.add_argument('--controller-rdf-party-defense', action='store_true', help='Actual level68 controller-owned native party combat after quiet approach/provisioning; original nearby enemy engagement and one observer threat-loss input supplied, no observer attack/cast/damage or resource grant')
parser.add_argument('--controller-rdf-party-defense-episode', action='store_true', help='Complete the original nearby engagement after native level68 gear/buffs/provisioning and observe postcombat resources; independent of the artificial precombat damage/mana-drain probe')
parser.add_argument('--controller-rdf-party-defense-native-gear', action='store_true', help='Explicit comparison input: equip the five level68 actors using the original PlayerbotFactory before the owned defense scene; log native item identities, no in-combat grants')
parser.add_argument('--controller-rdf-route-approach', action='store_true', help='Actual current level68 RDF controller and ordinary AI must move all5 beyond the original UK entry on native safe noncombat steps; no supplied movement or post-arrival placement')
parser.add_argument('--controller-rdf-owned-opening', action='store_true', help='Actual level80 warrior/priest/three Frost mage controller cohort must own its native contact movement and defeat the exact original UK guard pair; no supplied engagement, damage/heal or in-combat resource changes')
parser.add_argument('--controller-rdf-owned-prince', action='store_true',
                    help='After all three owned forge proofs, observe normal UK through original Keleseth DONE')
parser.add_argument('--controller-rdf-all-forges', action='store_true',
                    help='Require all three original Forge Masters, ordered quiet intervals and active forge fires')
parser.add_argument('--controller-rdf-owned-forge-master', action='store_true',
                    help='Observe original UK first Forge Master death, active forge mask and party survival')
parser.add_argument('--controller-rdf-owned-forge-series', action='store_true',
                    help='Observe two successive autonomous fights separated by a quiet party and a new engagement')
parser.add_argument('--controller-rdf-owned-forge-combat', action='store_true',
                    help='Observe the first original forge fight after the two UK guards. Require native damage, all engaged deaths and five survivors.')
parser.add_argument('--controller-rdf-owned-forge-frontier', action='store_true', help='Read-only continuation after own original guards: observe the next held forge approach and current native assistance candidates; no supplied next pull')
parser.add_argument('--controller-rdf-homebind-return', action='store_true', help='Supply one absent saved entry point in the private fixture; require four original saved returns and one original native homebind return through actual cleanup')
parser.add_argument('--controller-rdf-database-faults', action='store_true', help='Supply a private native DB leader mismatch before cleanup and an orphan after original deletion; require held group/claims until each repair, then original release')
parser.add_argument('--controller-rdf-missing-reward', action='store_true', help='Supply original NO_PLAY_TIME for one actor at FinishDungeon, then require native completion/return/cleanup despite its genuinely missing notification; no reward replay')
parser.add_argument('--controller-rdf-complete-cleanup', action='store_true', help='After five actual returns, require product native group disband and durable/RAM claim release with preserved Clear outcome')
parser.add_argument('--controller-rdf-native-return', action='store_true', help='After supplied native completion, require five actual per-actor native returns and durable exit ACKs; cleanup/release remains separate')
parser.add_argument('--controller-rdf-completion-observation', action='store_true', help='Owned original RDF reward and independently supplied native UK boss states must drive actual durable Completed/Returning; no autonomous boss-clear or native exit claim')
parser.add_argument('--controller-rdf-party-wipe', action='store_true', help='Actual current RDF controller with five simultaneous native deaths, automatic release and ground return; no wipe-phase AI delays or support pauses')
parser.add_argument('--controller-rdf-corpse-transfer-stall', action='store_true', help='Actual current RDF corpse cycle or full-party wipe with a real11s stall on one original return-worldport packet; require fresh native continuation to original instance')
parser.add_argument('--nexus-corpse', choices=('normal', 'heroic'), help='Exercise automatic ghost return in The Nexus instead of Utgarde Keep')
parser.add_argument('--corpse-transfer-stall', action='store_true', help='One real11s scheduling stall on an automatic native corpse return-worldport; works with unclaimed or current-controller recovery')
parser.add_argument('--controller-lost-reservation-ack', action='store_true', help='Lose one successful private reservation COMMIT ACK, require cleanup while RAM admission revision remains zero')
parser.add_argument('--controller-cancel-before-create', action='store_true', help='Stop the actual controller at reservation ACK, require no native group and exact DB/RAM cleanup')
parser.add_argument('--controller-current-cleanup', action='store_true', help='Require actual current-controller DB/RAM cleanup after controlled native group disband')
parser.add_argument('--controller-preserve-initial-reservation', action='store_true', help='Fresh setup only: retain one actual unacknowledged initial reservation for the next process; no durable cleanup')
parser.add_argument('--controller-initial-recovery-receipt', type=Path, help='Reuse one successful preserved initial-only namespace; require natural expiry/journal cleanup with old actors offline')
parser.add_argument('--controller-recovery-receipt', type=Path, help='Reuse one successful fresh controller namespace from this prepared fixture; require old-boot cleanup and actual native group-GUID reuse')
combat = parser.add_mutually_exclusive_group()
combat.add_argument('--corpse-portal', action='store_true', help='Controlled native death/release/portal worldport with wrong-binding ACK rejection; portal placement supplied')
combat.add_argument('--corpse-route', action='store_true', help='Controlled native death/release and actual ground steps from the graveyard to the original portal; issuer/RAM hold supplied')
combat.add_argument('--corpse-auto-return', action='store_true', help='Normal dead AI must issue/execute actual graveyard ground return and native original-instance entry; death/release and other-party pause supplied')
combat.add_argument('--corpse-auto-cycle', action='store_true', help='After supplied native death, normal AI must wait for actual party resurrection opportunity, release, walk and return; four other party AIs paused')
parser.add_argument('--party-corpse-recovery', action='store_true', help='After native Keleseth aftermath, supply one death and require actual bot-party resurrection without ghost release')
combat.add_argument('--keleseth-normal', action='store_true', help='Controlled native equipped1/1/3 Keleseth normal combat; not autonomous travel/route acceptance')
combat.add_argument('--keleseth-heroic', action='store_true', help='Controlled native equipped1/1/3 Keleseth heroic combat; not autonomous travel/route acceptance')
combat.add_argument('--uk-bosses-normal', action='store_true', help='Same native party/instance through all original UK encounters with native resource recovery; placement/pulls supplied')
combat.add_argument('--uk-bosses-heroic', action='store_true', help='Same native party/instance through all original heroic UK encounters; not autonomous route acceptance')
parser.add_argument('--compare-raid-gear', action='store_true',
                    help='Compare the private owned-prince scenario with raid gear from the original catalogue.')
parser.add_argument('--controller-rdf-entry', choices=['normal', 'heroic'],
                    help='Level 80 bot-only protocol probe through native random selection and entry.')
parser.add_argument('--mixed-heroic-demand', action='store_true',
                    help='Level-80 native geared priest fixture request and solo bot queued for heroic RDF; no client or match')
parser.add_argument('--mixed-heroic-party', action='store_true',
                    help='Five solo heroic RDF joins, four bot answers, one priest fixture answer and native entry; no client')
args = parser.parse_args()
if args.compare_raid_gear and not args.controller_rdf_owned_prince:
    parser.error('--compare-raid-gear requires --controller-rdf-owned-prince')
if args.controller_rdf_homebind_return:
    args.controller_rdf_complete_cleanup = True
if args.controller_rdf_database_faults:
    args.controller_rdf_complete_cleanup = True
if args.controller_rdf_missing_reward:
    args.controller_rdf_complete_cleanup = True
if args.controller_rdf_complete_cleanup:
    args.controller_rdf_native_return = True
if args.controller_rdf_native_return:
    args.controller_rdf_completion_observation = True
if args.controller_rdf_completion_observation:
    args.controller_rdf_route_approach = True
if args.controller_rdf_party_defense_episode:
    args.controller_rdf_party_defense_native_gear = True
if args.controller_rdf_party_defense_native_gear:
    args.controller_rdf_party_defense = True
if args.controller_rdf_party_defense:
    args.controller_rdf_route_approach = True
if args.controller_rdf_owned_prince:
    args.controller_rdf_all_forges = True
if args.controller_rdf_all_forges:
    args.controller_rdf_owned_forge_master = True
if args.controller_rdf_owned_forge_master:
    args.controller_rdf_owned_forge_combat = True
    if args.controller_rdf_owned_forge_series:
        parser.error('Choose the two-fight or the first Forge Master objective')
if args.controller_rdf_owned_forge_series:
    args.controller_rdf_owned_forge_combat = True
if args.controller_rdf_owned_forge_combat:
    if args.controller_rdf_owned_forge_frontier:
        parser.error('Choose the quiet frontier or the actual forge combat observation')
    args.controller_rdf_owned_opening = True
if args.controller_rdf_owned_forge_frontier:
    args.controller_rdf_owned_opening = True
if args.controller_rdf_owned_opening:
    if any([args.controller_rdf_route_approach, args.controller_rdf_party_wipe, args.controller_rdf_party_defense,
            args.controller_rdf_completion_observation, args.controller_rdf_corpse_transfer_stall,
            args.corpse_transfer_stall]):
        parser.error('Owned opening uses a separate fresh combat episode, without supplied completion/engagement/recovery')
    args.controller_rdf_corpse_cycle = True
if args.nexus_corpse and not (args.corpse_auto_return or args.corpse_auto_cycle):
    parser.error('--nexus-corpse requires --corpse-auto-return or --corpse-auto-cycle')
if args.corpse_transfer_stall and not any([args.corpse_auto_return, args.corpse_auto_cycle, args.controller_rdf_corpse_cycle, args.controller_rdf_party_wipe, args.controller_rdf_corpse_transfer_stall]):
    parser.error('--corpse-transfer-stall requires an automatic corpse-return or current RDF recovery mode')
if args.fresh_actor_databases and any([args.controller_recovery_receipt, args.controller_initial_recovery_receipt, args.controller_preserve_initial_reservation]):
    parser.error('Fresh actor databases cannot reuse or preserve another process actor/ownership namespace')
if args.controller_rdf_route_approach and any([args.controller_rdf_party_wipe, args.controller_rdf_corpse_transfer_stall, args.corpse_transfer_stall]):
    parser.error('Route approach is separate from native corpse recovery injection')
if args.controller_rdf_party_wipe or args.controller_rdf_corpse_transfer_stall or args.controller_rdf_route_approach:
    args.controller_rdf_corpse_cycle = True
if args.controller_rdf_corpse_cycle:
    if any([args.controller_recovery_receipt, args.controller_initial_recovery_receipt,
            args.controller_current_cleanup, args.controller_cancel_before_create,
            args.controller_lost_reservation_ack, args.controller_preserve_initial_reservation]):
        parser.error('--controller-rdf-corpse-cycle uses a fresh current controller namespace')
    args.controller_group = True
if args.controller_rdf_entry:
    if not args.fresh_actor_databases or any([args.controller_rdf_corpse_cycle, args.controller_current_cleanup,
            args.controller_cancel_before_create, args.controller_lost_reservation_ack, args.compare_raid_gear]):
        parser.error('--controller-rdf-entry requires a standalone fresh level-80 controller scene')
    args.controller_group = True
if args.mixed_heroic_demand and args.mixed_heroic_party:
    parser.error('Choose one mixed heroic scene')
if (args.mixed_heroic_demand or args.mixed_heroic_party) and (not args.fresh_actor_databases or any([
        args.controller_group, args.corpse_portal, args.corpse_route, args.corpse_auto_return, args.corpse_auto_cycle,
        args.keleseth_normal, args.keleseth_heroic, args.uk_bosses_normal, args.uk_bosses_heroic])):
    parser.error('A mixed heroic probe needs --fresh-actor-databases and a standalone level-80 scene')
if args.party_corpse_recovery and not any([args.keleseth_normal, args.keleseth_heroic, args.uk_bosses_normal, args.uk_bosses_heroic]):
    parser.error('--party-corpse-recovery requires a UK combat option')
if args.controller_group and any([args.keleseth_normal, args.keleseth_heroic, args.uk_bosses_normal, args.uk_bosses_heroic, args.corpse_portal, args.corpse_route, args.corpse_auto_return, args.corpse_auto_cycle]):
    parser.error('--controller-group is a formation-only native integration case')
if args.controller_recovery_receipt and not args.controller_group:
    parser.error('--controller-recovery-receipt requires --controller-group')
if args.controller_current_cleanup and (not args.controller_group or args.controller_recovery_receipt):
    parser.error('--controller-current-cleanup requires --controller-group and a fresh namespace')
if args.controller_cancel_before_create and not (args.controller_current_cleanup or args.controller_preserve_initial_reservation):
    parser.error('--controller-cancel-before-create requires a current-cleanup or explicit preserved-initial setup')
if args.controller_lost_reservation_ack and not args.controller_cancel_before_create:
    parser.error('--controller-lost-reservation-ack requires --controller-cancel-before-create and its cleanup options')
if args.controller_preserve_initial_reservation and (not args.controller_group or not args.controller_lost_reservation_ack or args.controller_current_cleanup or args.controller_recovery_receipt or args.controller_initial_recovery_receipt):
    parser.error('--controller-preserve-initial-reservation requires a fresh group/lost-ACK/cancel setup without cleanup or recovery')
if args.controller_initial_recovery_receipt and (not args.controller_group or args.controller_recovery_receipt or args.controller_current_cleanup or args.controller_cancel_before_create):
    parser.error('--controller-initial-recovery-receipt requires --controller-group without other recovery/cancel/cleanup modes')
MODULE = args.module.resolve(strict=True)
CORE = args.core.resolve(strict=True)
BUILD = args.build.resolve(strict=True)
DATA = args.client_data.resolve(strict=True)
BOOTSTRAP = args.prepared_receipt.resolve(strict=True).parent
EVIDENCE = args.evidence.resolve()
EVIDENCE.mkdir(parents=True, exist_ok=True)


def override(source, values):
    for key, value in values.items():
        prefix = key + ' = '
        lines = source.splitlines()
        matches = [index for index, line in enumerate(lines) if line.split('=', 1)[0].strip() == key]
        assert len(matches) <= 1, key
        if matches:
            lines[matches[0]] = prefix + value
        else:
            lines.append(prefix + value)
        source = '\n'.join(lines) + '\n'
    return source


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def inspect(container, template):
    return subprocess.check_output(['docker', 'inspect', '--format', template, container], text=True).strip()


def stop_owned(container, log):
    assert inspect(container, '{{index .Config.Labels "codex.task"}}') == LABEL
    log.write_bytes(subprocess.check_output(['docker', 'logs', container], stderr=subprocess.STDOUT))
    subprocess.run(['docker', 'stop', '--time', '20', container], check=True, stdout=subprocess.DEVNULL)


seed = json.loads(args.build_receipt.read_text())
with snapshot_binary(BUILD, args.build_lock, EVIDENCE, seed['binary_sha256']) as isolated_build, (BOOTSTRAP / 'integration-fixture.lock').open('a') as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    prepared = json.loads(args.prepared_receipt.read_text())
    assert prepared['status'] == 'prepared' and prepared['owned_services_stopped']
    assert seed['exit_code'] == 0 and seed['tests']['tests'] >= 490
    assert seed['core'] == prepared['core']
    assert seed['image'] == prepared['image']
    assert prepared['names'] == {kind: 'playerbots_native_full_' + kind + '_test'
                                 for kind in ['auth', 'characters', 'world', 'playerbots']}
    assert prepared['template_sha256']['modules/mod-playerbots/conf/playerbots.conf.dist'] == sha(MODULE / 'conf/playerbots.conf.dist')
    assert subprocess.check_output(['git', '-C', str(CORE), 'rev-parse', 'HEAD'], text=True).strip() == seed['core']
    subprocess.run(['git', '-C', str(CORE), 'diff', '--quiet', 'HEAD', '--', 'src', 'data/sql', 'deps'], check=True)
    assert sha(isolated_build / 'src/test/unit_tests') == seed['binary_sha256']
    source = (args.module_manifest or Path(seed['source_manifest'])).resolve(strict=True).parent
    manifest = json.loads((source / 'source-manifest.json').read_text())
    prepared_manifest = (args.prepared_manifest or Path(prepared['source_manifest'])).resolve(strict=True)
    old_sql = {row['path']: row['sha256'] for row in json.loads(prepared_manifest.read_text())['files']
               if row['path'].endswith('.sql')}
    current_sql = {row['path']: row['sha256'] for row in manifest['files'] if row['path'].endswith('.sql')}
    assert old_sql == current_sql, 'Apply changed module SQL through the owned fixture updater first'
    for row in manifest['files']:
        assert not Path(row['path']).is_absolute() and '..' not in Path(row['path']).parts
        if Path(row['path']).suffix in ['.cpp', '.h', '.sql']:
            assert sha(MODULE / row['path']) == row['sha256'], row['path']
    core = CORE
    fixture_data = (args.fixture_data or Path(prepared['data_directory'])).resolve(strict=True)
    assert fixture_data.name == 'mysql-data', 'Use the owned prepared fixture data directory'
    assert (DATA / 'dbc/Spell.dbc').is_file()
    assert all((DATA / folder).is_dir() for folder in ['maps', 'vmaps', 'mmaps', 'Cameras'])
    run = EVIDENCE / ('native-full-world-integration-' + datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%f'))
    run.mkdir()
    for directory in ['socket', 'config/modules', 'logs', 'tmp']:
        (run / directory).mkdir(parents=True, exist_ok=True)
    (run / 'socket').chmod(0o777)
    world = override((BOOTSTRAP / 'config/worldserver.conf').read_text(), {
        'Updates.EnableDatabases': '0', 'Updates.AutoSetup': '0', 'Log.Async.Enable': '0',
        'LogsDir': '"/pve-runtime/logs"', 'TempDir': '"/pve-runtime/tmp"', 'MapUpdate.Threads': '1',
    })
    module = override((BOOTSTRAP / 'config/modules/playerbots.conf').read_text(), {
        'Playerbots.Enabled': '1', 'Playerbots.Updates.EnableDatabases': '0',
        'Playerbots.CommandServerPort': '0',
    })
    if args.ai_debug_log:
        module = override(module, {'Playerbots.LogInGroupOnly': '0'})
    if args.controller_rdf_route_approach or args.controller_rdf_owned_opening:
        module = override(module, {'Playerbots.AutonomousPve.Enabled': '1'})
    (run / 'config/worldserver.conf').write_text(world)
    (run / 'config/modules/playerbots.conf').write_text(module)
    party_mounts = prepare(core, run, MODULE, raid_gear=args.compare_raid_gear)
    report = dict(kind='Native in-process full-world integration; controlled encounter probes, not autonomous route/capacity acceptance',
        tooling_sha256={path.name: sha(path) for path in [Path(__file__), Path(__file__).with_name('party_inputs.py'),
                                                       Path(__file__).with_name('forge_attempts.py'),
                                                       Path(__file__).with_name('route_progress.py'),
                                                       Path(__file__).with_name('combat_packets.py'),
                                                       Path(__file__).with_name('entry_activity.py'),
                                                       Path(__file__).with_name('actor_databases.py')]},
        bootstrap_receipt=str(args.prepared_receipt), source_manifest=str(source / 'source-manifest.json'),
        native_seed_receipt=str(args.build_receipt), module_commit=subprocess.check_output(['git', '-C', str(MODULE), 'rev-parse', 'HEAD'], text=True).strip(),
        core=prepared['core'], image=seed['image'], mysql_image=prepared['mysql_image'], binary_sha256=seed['binary_sha256'],
        names=prepared['names'], config_sha256={p: sha(run / p) for p in ['config/worldserver.conf', 'config/modules/playerbots.conf']},
        network='none', socket_only=True, live_sql=False, live_deployment=False, client_connections=0,
        status='starting')

    def save():
        (run / 'receipt.json').write_text(json.dumps(report, indent=2) + '\n')

    database = app = None
    save()
    try:
        database = subprocess.check_output(['docker', 'run', '--rm', '--pull=never', '-d', '--network', 'none',
            '--cpus=4', '--memory=4g', '--label', 'codex.task=' + LABEL,
            '--mount', f'type=bind,src={fixture_data},dst=/var/lib/mysql',
            '--mount', f'type=bind,src={run}/socket,dst=/pve-db', prepared['mysql_image'],
            '--socket=/pve-db/mysql.sock', '--pid-file=/pve-db/mysql.pid', '--skip-networking'], text=True).strip()
        report['mysql_container'] = database
        save()
        client = ['docker', 'exec', database, 'mysql', '--socket=/pve-db/mysql.sock', '-uroot', '--batch', '--skip-column-names']
        # A cold prepared instance took 177 seconds on the work disk before
        # concurrent builds. Wait for readiness without changing server durability.
        db_start = time.monotonic()
        deadline = db_start + 600
        while time.monotonic() < deadline:
            check = subprocess.run(client + ['-e', 'SELECT 1'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if check.returncode == 0:
                break
            if inspect(database, '{{.State.Running}}') != 'true':
                raise RuntimeError('Owned fixture database exited during startup')
            time.sleep(2)
        else:
            raise RuntimeError('Owned complete fixture database did not start within 600 seconds')
        report['mysql_ready_ms'] = round((time.monotonic() - db_start) * 1000)
        save()
        durability = subprocess.check_output(client + ['-e', 'SELECT @@GLOBAL.innodb_flush_log_at_trx_commit'], text=True).strip()
        assert durability == '1', 'Integration uses official per-commit flush setting, not bootstrap import setting'
        report['innodb_flush_log_at_trx_commit'] = int(durability)
        names = dict(prepared['names'])
        if args.fresh_actor_databases:
            actor_fixture = prepare_actor_databases(client, names, run.name.rsplit('-', 1)[1].lower(), run)
            names = actor_fixture['names']
            report['fresh_actor_databases'] = actor_fixture
            world = override(world, {'CharacterDatabaseInfo': '".;/pve-db/mysql.sock;root;;' + names['characters'] + '"',
                                     'PlayerbotsDatabaseInfo': '".;/pve-db/mysql.sock;root;;' + names['playerbots'] + '"'})
            module = override(module, {'PlayerbotsDatabaseInfo': '".;/pve-db/mysql.sock;root;;' + names['playerbots'] + '"'})
            (run / 'config/worldserver.conf').write_text(world)
            (run / 'config/modules/playerbots.conf').write_text(module)
            report['names'] = names
            report['config_sha256'] = {p: sha(run / p) for p in ['config/worldserver.conf', 'config/modules/playerbots.conf']}

        # PVEN accounts are supplied by this fixture after startup. Retiring only their old
        # test classifications prevents them being counted as an existing random bootstrap pool.
        cleanup = ("DELETE t FROM " + names['playerbots'] + ".playerbots_account_type t "
                   "JOIN " + names['auth'] + ".account a ON a.id=t.account_id WHERE a.username LIKE 'PVEN%'")
        subprocess.run(client + ['--database=' + names['playerbots'], '-e', cleanup],
                       check=True, stdout=subprocess.DEVNULL)
        report['fixture_account_type_preparation'] = 'Retire only stale PVEN fixture classifications; retain characters, identities and histories'
        if args.cold_item_cache:
            subprocess.run(client + ['-e', 'TRUNCATE TABLE ' + names['playerbots'] + '.playerbots_rnditem_cache'],
                           check=True, stdout=subprocess.DEVNULL)
        report['native_cold_item_cache'] = args.cold_item_cache
        report['native_ai_debug_log'] = args.ai_debug_log
        report['native_controller_group_requested'] = args.controller_group
        report['native_controller_rdf_corpse_cycle_requested'] = args.controller_rdf_corpse_cycle
        report['native_controller_rdf_route_approach_requested'] = args.controller_rdf_route_approach
        report['compare_raid_gear'] = args.compare_raid_gear
        report['native_controller_rdf_owned_opening_requested'] = args.controller_rdf_owned_opening
        report['native_controller_rdf_owned_forge_frontier_requested'] = args.controller_rdf_owned_forge_frontier
        report['native_controller_rdf_owned_forge_combat_requested'] = args.controller_rdf_owned_forge_combat
        report['native_controller_rdf_owned_prince_requested'] = args.controller_rdf_owned_prince
        report['native_controller_rdf_completion_observation_requested'] = args.controller_rdf_completion_observation
        report['native_controller_rdf_native_return_requested'] = args.controller_rdf_native_return
        report['native_controller_rdf_complete_cleanup_requested'] = args.controller_rdf_complete_cleanup
        report['native_controller_rdf_homebind_return_requested'] = args.controller_rdf_homebind_return
        report['native_controller_rdf_database_faults_requested'] = args.controller_rdf_database_faults
        report['native_controller_rdf_missing_reward_requested'] = args.controller_rdf_missing_reward
        report['native_controller_rdf_party_defense_requested'] = args.controller_rdf_party_defense
        report['native_controller_rdf_party_defense_native_gear_requested'] = args.controller_rdf_party_defense_native_gear
        report['native_controller_rdf_party_defense_episode_requested'] = args.controller_rdf_party_defense_episode
        report['native_controller_rdf_party_wipe_requested'] = args.controller_rdf_party_wipe
        report['native_controller_rdf_corpse_transfer_stall_requested'] = args.controller_rdf_corpse_transfer_stall
        report['native_corpse_transfer_stall_requested'] = args.corpse_transfer_stall
        if args.controller_rdf_corpse_cycle:
            report['native_controller_rdf_actor_inputs'] = dict(
                level=68, native_talent_points=59, combat_level=(80 if args.controller_rdf_owned_opening else 68), combat_native_talent_points=(71 if args.controller_rdf_owned_opening else 59), equipment=('Native level68 RDF admission first; explicit pre-combat incremental level80/per-spec native item/talent fixture with three actual Frost mages'
                           if args.controller_rdf_owned_opening else 'Explicit pre-scene original PlayerbotFactory level68 gear input; actual items logged'
                           if args.controller_rdf_party_defense_native_gear else 'Native starter inventory; original basic warrior sword25/shield2362 supplied when needed, no capacity claim'),
                recovery_scheduling=('All five ordinary AIs active during the owned scenario; no supplied delays or support pauses'
                                     if args.controller_rdf_party_wipe or args.controller_rdf_route_approach or args.controller_rdf_owned_opening else 'Other four ordinary AIs explicitly delayed; support remains unpaused'),
                content_policy='Explicit ready composition/category coverage input; production profiles stay Declared/off',
                native_eligibility='Original full Wrath normal category/native level locks; no RNG or lock override',
                owned_authority='Actual module DB controller ACKs/renewal and production ownership publisher; no supplied recovery issuer')
        report['native_controller_recovery_requested'] = bool(args.controller_recovery_receipt)
        report['native_controller_current_cleanup_requested'] = args.controller_current_cleanup
        report['native_controller_cancel_before_create_requested'] = args.controller_cancel_before_create
        report['native_controller_lost_reservation_ack_requested'] = args.controller_lost_reservation_ack
        report['native_controller_preserve_initial_requested'] = args.controller_preserve_initial_reservation
        report['native_controller_initial_recovery_requested'] = bool(args.controller_initial_recovery_receipt)
        report['native_keleseth_normal_requested'] = args.keleseth_normal
        report['native_keleseth_heroic_requested'] = args.keleseth_heroic
        report['native_uk_bosses_normal_requested'] = args.uk_bosses_normal
        report['native_uk_bosses_heroic_requested'] = args.uk_bosses_heroic
        report['native_party_corpse_recovery_requested'] = args.party_corpse_recovery
        report['native_corpse_portal_requested'] = args.corpse_portal
        report['native_corpse_route_requested'] = args.corpse_route
        report['native_nexus_corpse_requested'] = args.nexus_corpse
        report['native_corpse_auto_return_requested'] = args.corpse_auto_return
        report['native_corpse_auto_cycle_requested'] = args.corpse_auto_cycle
        combat_environment = ['--env', 'PLAYERBOTS_NATIVE_KELESETH_NORMAL=1'] if args.keleseth_normal else []
        if args.keleseth_heroic:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_KELESETH_HEROIC=1']
        if args.uk_bosses_normal:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_UK_BOSSES_NORMAL=1']
        if args.uk_bosses_heroic:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_UK_BOSSES_HEROIC=1']
        if args.party_corpse_recovery:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_PARTY_CORPSE_RECOVERY=1']
        if args.corpse_portal:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_CORPSE_PORTAL=1']
        if args.corpse_route:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_CORPSE_PORTAL=1', '--env', 'PLAYERBOTS_NATIVE_CORPSE_ROUTE=1']
        if args.corpse_auto_return or args.corpse_auto_cycle:
            combat_environment = ['--env', 'PLAYERBOTS_NATIVE_CORPSE_PORTAL=1', '--env', 'PLAYERBOTS_NATIVE_CORPSE_AUTO_RETURN=1']
        if args.nexus_corpse:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_NEXUS_CORPSE=' + args.nexus_corpse]
        if args.corpse_auto_cycle:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CORPSE_AUTO_CYCLE=1']
        if args.controller_rdf_entry:
            report['five_entry_mode'] = args.controller_rdf_entry
            report['five_entry_inputs'] = ('Six equipped level 80 applicants for five slots and requested difficulty. Native selection with explicit content/capacity '
                                           'inputs for missing profiles or assessments. No destination override or production activation.')
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_ENTRY=' + args.controller_rdf_entry]
        report['native_mixed_heroic_requested'] = args.mixed_heroic_demand
        report['native_mixed_party_requested'] = args.mixed_heroic_party
        if args.mixed_heroic_party:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_MIXED_HEROIC_PARTY=1']
        if args.mixed_heroic_demand:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_MIXED_HEROIC=1']
        if args.corpse_transfer_stall:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CORPSE_TRANSFER_STALL=1']
        if args.fresh_actor_databases:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_ACTOR_FIXTURE_SUFFIX=' + report['fresh_actor_databases']['suffix']]
        if args.controller_preserve_initial_reservation:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_PRESERVE_INITIAL=1']
        if args.controller_lost_reservation_ack:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_LOST_RESERVATION_ACK=1']
        if args.controller_cancel_before_create:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_CANCEL_BEFORE_CREATE=1']
        if args.controller_current_cleanup:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_CURRENT_CLEANUP=1']
        if args.controller_rdf_corpse_cycle:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_CYCLE=1']
        if args.controller_rdf_route_approach:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_ROUTE_APPROACH=1']
        if args.controller_rdf_owned_opening:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_OPENING=1']
        if args.controller_rdf_owned_forge_frontier:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_FRONTIER=1']
        if args.controller_rdf_owned_forge_combat:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_COMBAT=1']
        if args.controller_rdf_all_forges:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_ALL_FORGES=1']
        if args.controller_rdf_owned_prince:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_PRINCE=1']
        if args.controller_rdf_owned_forge_master:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_MASTER=1']
        if args.controller_rdf_owned_forge_series:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_SERIES=1']
        if args.controller_rdf_homebind_return:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_HOMEBIND_RETURN=1']
        if args.controller_rdf_database_faults:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_DATABASE_FAULTS=1']
        if args.controller_rdf_missing_reward:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_MISSING_REWARD=1']
        if args.controller_rdf_complete_cleanup:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETE_CLEANUP=1']
        if args.controller_rdf_native_return:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_NATIVE_RETURN=1']
        if args.controller_rdf_completion_observation:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETION_OBSERVATION=1']
        if args.controller_rdf_party_defense:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE=1']
        if args.controller_rdf_party_defense_native_gear:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE_NATIVE_GEAR=1']
        if args.controller_rdf_party_defense_episode:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_DEFENSE_EPISODE=1']
        if args.controller_rdf_party_wipe:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_WIPE=1']
        if args.controller_rdf_corpse_transfer_stall:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_TRANSFER_STALL=1']
        if args.controller_group:
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_GROUP=1']
            controller_database = 'playerbots_native_controller_' + run.name.rsplit('-', 1)[1].lower()
            migration = source / 'data/sql/playerbots/updates/2026_12_22_01_cooperative_pve.sql'
            previous = None
            if args.controller_recovery_receipt or args.controller_initial_recovery_receipt:
                previous_path = (args.controller_recovery_receipt or args.controller_initial_recovery_receipt).resolve(strict=True)
                previous = json.loads(previous_path.read_text())
                assert previous['status'] == 'passed' and previous['owned_services_stopped']
                assert previous['native_controller_group_requested']
                assert previous['native_controller_database']['newly_created']
                assert Path(previous['bootstrap_receipt']).resolve(strict=True) == args.prepared_receipt.resolve(strict=True)
                assert previous['native_controller_database']['original_schema_sha256'] == sha(migration)
                assert previous['mysql_image'] == prepared['mysql_image'] and previous['core'] == seed['core']
                old_tests = json.loads((previous_path.parent / 'tests.json').read_text())
                assert old_tests['tests'] == 1 and not any(old_tests[k] for k in ['failures', 'errors', 'disabled'])
                old_case = old_tests['testsuites'][0]['testsuite'][0]
                groups = {int(value) for value in re.findall(r'group=(\d+)', old_case['native_controller_group_trace'])}
                if args.controller_initial_recovery_receipt:
                    assert previous['native_controller_preserve_initial_requested']
                    assert old_case['native_controller_preserved_initial_reservation'] == '1' and groups == {0}
                    old_actors = sorted(int(value) for value in re.findall(r'actor=(\d+),control=', old_case['native_controller_group_trace']))
                    assert len(old_actors) == len(set(old_actors)) == 5
                    assert all(0 < actor < 2**64 for actor in old_actors)
                    expected_group = 0
                else:
                    assert old_case['native_controller_group_assembled'] == '1'
                    assert len(groups) == 1 and 0 < next(iter(groups)) < 2**64
                    expected_group = next(iter(groups))
                controller_database = previous['native_controller_database']['schema']
                assert re.fullmatch(r'playerbots_native_controller_[a-z0-9_]+', controller_database)
                report['native_controller_recovery_source'] = dict(
                    receipt=str(previous_path), receipt_sha256=sha(previous_path),
                    tests_sha256=sha(previous_path.parent / 'tests.json'), expected_group_guid=expected_group)
                if args.controller_initial_recovery_receipt:
                    combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_INITIAL_RECOVERY=1', '--env',
                        'PLAYERBOTS_NATIVE_CONTROLLER_INITIAL_OLD_ACTORS=' + ','.join(map(str, old_actors))]
                else:
                    combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_RECOVERY=1', '--env',
                        'PLAYERBOTS_NATIVE_CONTROLLER_RECOVERY_GROUP_GUID=' + str(expected_group)]
            assert len(controller_database) <= 64 and re.fullmatch(r'[a-z0-9_]+', controller_database)
            if previous is None:
                sql = (f'CREATE DATABASE `{controller_database}`; USE `{controller_database}`;\n'.encode() +
                       migration.read_bytes())
                schema_client = ['docker', 'exec', '-i', database, *client[3:]]
                result = subprocess.run(schema_client, input=sql, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                (run / 'controller-schema.log').write_bytes(result.stdout)
                assert result.returncode == 0, 'Owned controller fixture schema creation failed'
            else:
                predicate = ('state=2 AND revision=1 AND event_seq=1 AND active_group_guid IS NULL '
                             'AND last_confirmed_step IS NULL') if args.controller_initial_recovery_receipt else \
                            f'state<>14 AND active_group_guid={expected_group}'
                counts = subprocess.check_output(client + ['-e',
                    f'SELECT COUNT(*),SUM({predicate}) FROM `{controller_database}`.playerbots_pve_runs'], text=True).strip()
                assert counts == '1\t1', 'Reuse only the original single active run, once; retain all histories'
                if args.controller_initial_recovery_receipt:
                    initial = subprocess.check_output(client + ['-e',
                        f'SELECT COUNT(*),SUM(seq=1 AND event_kind=1 AND run_revision=1 AND step_id=\'reserve\' '
                        f'AND actor_guid IS NULL AND native_ref IS NULL) FROM `{controller_database}`.playerbots_pve_events'], text=True).strip()
                    assert initial == '1\t1', 'Initial-only source must retain its exact original reservation intent'
                    lease_count = subprocess.check_output(client + ['-e',
                        f'SELECT COUNT(*),SUM(generation=1 AND run_id IS NOT NULL AND boot_epoch IS NOT NULL AND expires_at IS NOT NULL) '
                        f'FROM `{controller_database}`.playerbots_pve_leases'], text=True).strip()
                    assert lease_count == '5\t5', 'Preserve all original five owned generations and natural expiry'
                    actors = subprocess.check_output(client + ['-e',
                        f'SELECT GROUP_CONCAT(member_guid ORDER BY member_guid SEPARATOR \',\') '
                        f'FROM `{controller_database}`.playerbots_pve_members WHERE left_at IS NULL AND member_kind=1'], text=True).strip()
                    assert actors == ','.join(map(str, old_actors)), 'Receipt actors must match the complete original DB cohort'
                (run / 'controller-schema.log').write_text('Reusing the owned original four-table namespace; no schema or expiry writes.\n')
            tables = int(subprocess.check_output(client + ['-e',
                "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema='" + controller_database + "'"],
                text=True).strip())
            assert tables == 4, 'Owned controller fixture must contain its four actual native tables'
            report['native_controller_database'] = dict(
                schema=controller_database, original_schema_sha256=sha(migration), newly_created=previous is None, tables=tables,
                scope='Owned four-table namespace; preserve all histories. Known-group reuse requires native '
                      'cleanup/GUID-reuse properties; initial-only reuse requires journal cleanup with old actors offline. '
                      'No SQL expiry rewrite.')
            combat_environment += ['--env', 'PLAYERBOTS_NATIVE_CONTROLLER_DATABASE=.;/pve-db/mysql.sock;root;;' +
                                   controller_database]
        command = ['docker', 'run', '--pull=never', '-d', '--network', 'none', '--read-only', f'--user={os.getuid()}:{os.getgid()}',
            '--cpus=4', '--memory=20g', '--label', 'codex.task=' + LABEL,
            '--mount', f'type=bind,src={core},dst=/azerothcore,readonly',
            '--mount', f'type=bind,src={source},dst=/azerothcore/modules/mod-playerbots,readonly',
            '--mount', f'type=bind,src={isolated_build},dst=/feature-evidence/build,readonly',
            '--mount', f'type=bind,src={run}/socket,dst=/pve-db',
            '--mount', f'type=bind,src={run},dst=/pve-runtime',
            '--mount', f'type=bind,src={run}/config,dst=/usr/local/etc,readonly',
            '--mount', f'type=bind,src={DATA},dst=/pve-client-data,readonly',
            *party_mounts,
            '--tmpfs', '/tmp:rw,size=1g', '--env', 'HOME=/tmp', '--env', 'GCOV_PREFIX=/pve-runtime/coverage',
            '--env', 'PLAYERBOTS_NATIVE_FULL_WORLD_CONFIG=/usr/local/etc/worldserver.conf',
            *combat_environment,
            '--workdir', '/pve-runtime', '--entrypoint', '/feature-evidence/build/src/test/unit_tests', seed['image'],
            '--gtest_color=no', '--gtest_filter=PveNativeWorldGameplayTest.*', '--gtest_output=json:/pve-runtime/tests.json']
        app = subprocess.check_output(command, text=True).strip()
        report.update(test_container=app, test_command=command, status='running')
        save()
        print(json.dumps(dict(stage='native-full-world-integration', receipt=str(run / 'receipt.json'), container=app)), flush=True)
        start = time.monotonic()
        timeout = 3000 if args.controller_rdf_owned_prince else 1650 if args.controller_rdf_all_forges else 900
        while time.monotonic() - start < timeout:
            app_state = json.loads(inspect(app, '{{json .State}}'))
            if not app_state['Running']:
                break
            progress = dict(stage='native-full-world-progress', seconds=round(time.monotonic() - start))
            if args.controller_rdf_owned_forge_combat:
                progress['sample'] = route_progress(run)
            print(json.dumps(progress), flush=True)
            time.sleep(15)
        else:
            raise RuntimeError(f'Native full-world integration exceeded {timeout} seconds')
        output = subprocess.check_output(['docker', 'logs', app], stderr=subprocess.STDOUT, text=True)
        (run / 'console.log').write_text(output)
        report['exit_code'] = app_state['ExitCode']
        if args.controller_rdf_owned_prince:
            try:
                report['hall_observations'] = observe_hall(run)
            except (OSError, ValueError, KeyError, TypeError, IndexError, csv.Error) as error:
                report['hall_observations_unavailable'] = str(error)[:250]
            save()
        # Decode a closed forge capture even if a later boss fails or no
        # GoogleTest receipt was written. Preserve every original verdict.
        if args.controller_rdf_owned_forge_combat:
            try:
                report['forge_attempts'] = observe_forge_attempts(run, report)
            except (OSError, ValueError, KeyError, TypeError, IndexError, csv.Error) as error:
                report['forge_attempts_unavailable'] = str(error)[:250]
            save()
        result = None
        if (run / 'tests.json').exists():
            result = json.loads((run / 'tests.json').read_text())
            report['tests'] = {key: result[key] for key in ['tests', 'failures', 'disabled', 'errors', 'time']}
            report['skipped'] = sum(test.get('status') == 'NOTRUN' or test.get('result') == 'SKIPPED'
                                    for suite in result.get('testsuites', []) for test in suite.get('testsuite', []))
            report['failures'] = [dict(suite=suite['name'], test=test['name'], failures=test['failures'])
                                  for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])
                                  if test.get('failures')]
            if args.controller_rdf_owned_prince:
                report['native_owned_prince_observations'] = [
                    {k: v for k, v in test.items() if k.startswith('native_owned_prince_')}
                    for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])]
                report['native_owned_prince_artifacts'] = {
                    path.name: sha(path) for path in run.glob('owned-prince*.tsv*') if path.is_file()}
            if args.controller_rdf_owned_forge_combat:
                report['native_owned_forge_combat_observations'] = [
                    {k: v for k, v in test.items() if k.startswith('native_owned_forge_combat_')}
                    for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])]
                report['native_owned_forge_combat_artifacts'] = {
                    path.name: sha(path) for path in run.glob('forge-combat*.tsv*') if path.is_file()}
            save()
            assert result['tests'] > 0 and result['failures'] == 0 and result['errors'] == 0 and not report['skipped'], (
                'Native test failed before outcome assertions: ' + json.dumps(report['failures'])[:2400])
        if result is None:
            raise RuntimeError(f"Native test exited with code {app_state['ExitCode']} without tests.json, see console.log")
        report['combat_packet_captures'] = []
        for capture in sorted(run.glob('*-packets.tsv')):
            metadata_path = Path(str(capture) + '.json')
            metadata = json.loads(metadata_path.read_text())
            assert metadata['format'] == 'pve-native-packets-v1'
            assert metadata['complete_write'] and not metadata['truncated'], 'Incomplete native packet observation'
            events = read_capture(capture)
            assert events and len(events) == metadata['packets'], 'Missing native combat packet observations'
            assert all(event['recipient'] == metadata['recipient_guid'] for event in events)
            decoded = capture.with_suffix('.json')
            decoded.write_text(json.dumps(dict(metadata=metadata, events=events), indent=2) + '\n')
            report['combat_packet_captures'].append(dict(
                capture=capture.name, metadata=metadata, decoded=decoded.name,
                sha256={path.name: sha(path) for path in [capture, metadata_path, decoded]}))
        if result is not None:
            if args.controller_rdf_entry:
                entry, = [{k: v for k, v in test.items() if k.startswith('native_five_entry_') or
                           k == 'native_controller_rdf_original_instance'}
                          for suite in result['testsuites'] for test in suite['testsuite']
                          if 'native_five_entry_bots' in test]
                report['native_five_entry'] = entry
                heroic = args.controller_rdf_entry == 'heroic'
                assert entry['native_five_entry_bots'] == '5'
                assert entry['native_five_entry_discovered'] == '6'
                assert entry['native_five_entry_selected'] == '5'
                assert entry['native_five_entry_prefix_blocked'] == '1'
                assert entry['native_five_entry_reserve_eligible'] == entry['native_five_entry_reserve_free'] == '1'
                chosen = [int(guid) for guid in entry['native_five_entry_selected_guids'].split()]
                reserve = int(entry['native_five_entry_reserve'])
                assert len(chosen) == len(set(chosen)) == 5 and min(chosen) > 0
                assert reserve > 0 and reserve not in chosen
                assert int(entry['native_five_entry_reserve_map']) >= 0
                assert entry['native_five_entry_unassessed_blocked'] == '1'
                assert entry['native_five_entry_supplied_profile_capacity'] == '1'
                assert int(entry['native_five_entry_category']) == (262 if heroic else 261)
                assert int(entry['native_five_entry_difficulty']) == int(heroic)
                assert min(int(entry[key]) for key in ('native_five_entry_dungeon', 'native_five_entry_map',
                           'native_five_entry_candidates', 'native_controller_rdf_original_instance')) > 0
                report['native_five_entry_activity'] = verify_entry_activity(run, entry)
            if args.mixed_heroic_party:
                probe, = [{k: v for k, v in test.items() if k.startswith('native_mixed_party_') or k == 'client_connections'}
                          for suite in result['testsuites'] for test in suite['testsuite']
                          if 'native_mixed_party_proposal' in test]
                report['native_mixed_party'] = probe
                report['native_mixed_party_activity'] = verify_entry_activity(run, probe)
                assert probe['client_connections'] == '0' and probe['native_mixed_party_category'] == '262'
                assert probe['native_mixed_party_ai_free_healer'] == '1'
                assert probe['native_mixed_party_registered_demand'] == '262'
                assert probe['native_mixed_party_proposal_demand_cleared'] == '1'
                assert probe['native_mixed_party_registry_restored'] == '1'
                assert probe['native_mixed_party_bot_answers'] == '4' and probe['native_mixed_party_human_fixture_answers'] == '1'
                assert probe['native_mixed_party_entered'] == probe['native_mixed_party_returned'] == '5'
                assert min(int(probe['native_mixed_party_' + key])
                           for key in ('common', 'proposal', 'dungeon', 'map', 'instance')) > 0
            if args.mixed_heroic_demand:
                probe, = [{k: v for k, v in test.items() if k.startswith('native_mixed_heroic_')}
                          for suite in result['testsuites'] for test in suite['testsuite']
                          if 'native_mixed_heroic_queued' in test]
                report['native_mixed_heroic'] = probe
                minimum = int(probe['native_mixed_heroic_required_ilvl'])
                assert probe['native_mixed_heroic_queued'] == '262' and probe['native_mixed_heroic_common_map'] == '574'
                assert 0 < minimum <= min(int(probe['native_mixed_heroic_healer_ilvl']), int(probe['native_mixed_heroic_bot_ilvl']))
            if args.controller_rdf_completion_observation:
                assert any(test.get('native_rdf_completion_recorded_state') == '13' and
                           test.get('native_rdf_completion_recorded_revision') == '47' and
                           test.get('native_rdf_completion_pending_bosses_blocked') == '1' and
                           test.get('native_rdf_completion_supplied_boss_states') == '3' and
                           test.get('native_rdf_completion_independent_recovery_content') == '1' and
                           test.get('native_rdf_completion_original_notifications') == ('4' if args.controller_rdf_missing_reward else '5') and
                           test.get('native_rdf_completion_autonomous_clear') == '0' and
                           test.get('native_rdf_completion_native_exit_dispatched') == '0'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual typed Completed/Returning from current original terminal observations was not observed'
            if args.controller_rdf_native_return:
                assert any(test.get('native_rdf_return_actual_outside') == '5' and
                           test.get('native_rdf_return_durable_revision') == '57' and
                           int(test.get('native_rdf_return_saved_points', '0')) +
                           int(test.get('native_rdf_return_homebind_points', '0')) == 5 and
                           test.get('native_rdf_return_observer_teleports') == '0' and
                           test.get('native_rdf_return_cleanup_release') == '0'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual five native returns and committed per-actor exit acknowledgements were not observed'
            if args.controller_rdf_complete_cleanup:
                assert any(test.get('native_rdf_cleanup_original_group_absent') == '1' and
                           test.get('native_rdf_cleanup_normal_pending_observed') == '1' and
                           test.get('native_rdf_cleanup_actor_claims_released') == '5' and
                           test.get('native_rdf_cleanup_durable_state') == '14' and
                           test.get('native_rdf_cleanup_durable_revision') == '59' and
                           test.get('native_rdf_cleanup_preserved_clear') == '1' and
                           test.get('native_rdf_cleanup_native_database_before') == '1' and
                           test.get('native_rdf_cleanup_native_database_absent') == '1' and
                           test.get('native_rdf_cleanup_observer_disbands') == '0'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual product group disband and normal durable/RAM release were not observed'
            if args.controller_rdf_homebind_return:
                assert any(test.get('native_rdf_return_supplied_missing_entry_points') == '1' and
                           test.get('native_rdf_return_saved_points') == '4' and
                           test.get('native_rdf_return_homebind_points') == '1' and
                           test.get('native_rdf_return_actual_outside') == '5' and
                           test.get('native_rdf_return_observer_teleports') == '0' and
                           test.get('native_rdf_cleanup_durable_state') == '14'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Four original saved points plus one supplied-absent-point native homebind did not actually return/release'
            if args.controller_rdf_database_faults:
                assert any(test.get('native_rdf_cleanup_supplied_database_leader_mismatch') == '1' and
                           test.get('native_rdf_cleanup_foreign_database_preimage_blocked') == '1' and
                           test.get('native_rdf_cleanup_supplied_database_orphan') == '1' and
                           int(test.get('native_rdf_cleanup_database_orphan_blocked_probes', '0')) >= 2 and
                           test.get('native_rdf_cleanup_database_orphan_repaired') == '1' and
                           test.get('native_rdf_cleanup_database_fault_observer_disbands') == '0' and
                           test.get('native_rdf_cleanup_durable_state') == '14'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Original native DB mismatch/orphan did not hold group/claims before actual repaired release'
            if args.controller_rdf_missing_reward:
                assert any(test.get('native_rdf_completion_missing_notifications') == '1' and
                           test.get('native_lfg_reward_missing_notifications') == '1' and
                           test.get('native_lfg_reward_supplied_no_play_time_actors') == '1' and
                           test.get('native_lfg_finished_recovery_ownership_actors') == '5' and
                           test.get('native_rdf_cleanup_durable_state') == '14'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Original suppressed reward notification did not preserve all5 owners and complete actual return/release'
            report['native_recovery_known_group_absence'] = any(
                test.get('native_recovery_known_group_absence') == '1'
                for suite in result.get('testsuites', []) for test in suite.get('testsuite', []))
            if args.party_corpse_recovery:
                assert any(test.get('native_controlled_party_resurrection') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual native party resurrection was not observed'
            if args.corpse_portal:
                required = ['native_controlled_corpse_portal_worldport',
                            'native_corpse_portal_wrong_binding_ack_blocked',
                            'native_corpse_route_supplied_placement']
                assert any(all(test.get(key) == '1' for key in required) and
                           int(test.get('native_corpse_portal_original_instance', '0')) > 0
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual corpse worldport and wrong-binding ACK rejection were not observed'
            if args.corpse_route:
                assert any(test.get('native_corpse_route_walked') == '1' and
                           test.get('native_corpse_route_supplied_placement') == '0' and
                           int(test.get('native_corpse_route_steps', '0')) > 0 and
                           test.get('native_controlled_corpse_portal_worldport') == '1' and
                           test.get('native_corpse_portal_wrong_binding_ack_blocked') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual graveyard ground route/native corpse entry was not observed'
            if args.corpse_auto_return or args.corpse_auto_cycle or (args.controller_rdf_corpse_cycle and not args.controller_rdf_party_wipe and not args.controller_rdf_route_approach and not args.controller_rdf_owned_opening):
                assert any(test.get('native_corpse_return_automatic') == '1' and
                           test.get('native_corpse_return_heroic') == ('1' if args.nexus_corpse == 'heroic' else '0') and
                           test.get('native_corpse_return_map') == ('576' if args.nexus_corpse else '574') and
                           test.get('native_corpse_return_trigger') == ('4983' if args.nexus_corpse else '4745') and
                           test.get('native_corpse_return_ground_moved') == '1' and
                           test.get('native_corpse_return_supplied_portal_placement') == '0' and
                           test.get('native_corpse_return_supplied_issuer') == '0' and
                           test.get('native_corpse_return_controlled_ram_hold') == '0' and
                           int(test.get('native_corpse_return_original_instance', '0')) > 0
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested automatic native dead-AI corpse return was not observed'
            if args.corpse_auto_cycle or (args.controller_rdf_corpse_cycle and not args.controller_rdf_party_wipe and not args.controller_rdf_route_approach and not args.controller_rdf_owned_opening):
                assert any(test.get('native_corpse_return_automatic_release') == '1' and
                           test.get('native_corpse_return_supplied_release') == '0' and
                           test.get('native_corpse_return_other_party_action_delayed') == '1' and
                           test.get('native_corpse_return_random_activities_disabled') == '1' and
                           int(test.get('native_corpse_return_party_wait_ms', '0')) >= 120000
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual automatic native release after the party resurrection wait was not observed'
            if args.controller_rdf_corpse_cycle and not args.controller_rdf_party_wipe and not args.controller_rdf_route_approach and not args.controller_rdf_owned_opening:
                assert any(test.get('native_controller_rdf_corpse_cycle') == '1' and
                           test.get('native_corpse_return_owned_controller') == '1' and
                           test.get('native_corpse_return_other_party_support_paused') == '0' and
                           test.get('native_controller_rdf_actor_level') == '68' and
                           test.get('native_controller_rdf_actor_talent_points') == '59' and
                           test.get('native_trained_level68_bots') == '5'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual current RDF controller did not retain the owned native level68 corpse cycle'
            if args.controller_rdf_owned_opening:
                cases = [test for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])
                         if test.get('native_owned_opening_completed') == '1']
                assert len(cases) == 1, 'Missing completed actual controller-owned original opening'
                case = cases[0]
                required = {'native_controller_rdf_owned_opening': '1',
                            'native_owned_opening_precombat_quiet_observed': '5',
                            'native_owned_opening_precombat_control_preserved': '5',
                            'native_owned_opening_actor_level': '80',
                            'native_owned_opening_native_admission_level': '68',
                            'native_owned_opening_precombat_level68_to80_input': '5',
                            'native_owned_opening_actual_frost_mages': '3',
                            'native_owned_opening_current_ready_before_combat': '1',
                            'native_owned_opening_owned_tank_contact_spline': '1',
                            'native_owned_opening_native_combat': '1',
                            'native_owned_opening_original_native_deaths': '2',
                            'native_owned_opening_full_dungeon_clear': '0',
                            'native_trained_and_equipped_level80_bots': '5'}
                for key, value in required.items():
                    assert case.get(key) == value, (key, case.get(key))
                assert {int(case['native_owned_opening_guard_spawn_' + str(i)]) for i in range(2)} == {126047, 126048}
                assert 0 < int(case['native_owned_opening_predicted_window_ms']) <= 120000
                assert int(case['native_owned_opening_actual_combat_window_ms']) > 0
                for name in ['attacks', 'casts', 'damage', 'heals', 'movement', 'post_arrival_placement',
                             'in_combat_resource_changes', 'combat_or_threat_grants']:
                    assert case.get('native_owned_opening_supplied_' + name) == '0', name
                capture = run / 'owned-opening-packets.json'
                assert capture.is_file(), 'Missing original owned-opening native packets'
                events = json.loads(capture.read_text())['events']
                targets = {int(case['native_owned_opening_guard_guid_' + str(i)]) for i in range(2)}
                providers = {int(case['native_owned_opening_actor_guid_' + str(i)]) for i in range(2, 5)}
                damage = [event for event in events if event['target'] in targets and event['source'] in providers and
                          event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'} and event['amount'] > 0]
                assert {event['source'] for event in damage} == providers, 'Every actual Frost mage must deal native damage'
                report['native_owned_opening_damage_events'] = {
                    str(provider): sum(event['source'] == provider for event in damage) for provider in providers}
                report['native_owned_opening_limits'] = (
                    'Actual typed owned tank approach and ordinary native original guard fight from a supplied '
                    'level80/Frost talent/item/composition cohort explicitly prepared after actual level68 UK RDF admission. Not level80 RDF eligibility or production pregroup discovery/capacity, '
                    'full rotation/calibration, profile Ready, full dungeon or raid clear acceptance.')
                if args.controller_rdf_owned_forge_combat:
                    assert case.get('native_owned_forge_combat_status') == 'cleared'
                    assert case.get('native_owned_forge_combat_observer_commands') == '0'
                    assert case.get('native_owned_forge_combat_survivors') == '5'
                    with (run / 'forge-combat.tsv').open() as stream:
                        rows = list(csv.DictReader(stream, delimiter='\t'))
                    contacts = [row for row in rows if row['event'] == 'engaged']
                    assert contacts and len(contacts) == int(case['native_owned_forge_combat_links'])
                    first_ms = min(int(row['ms']) for row in contacts)
                    assert first_ms == int(case['native_owned_forge_combat_first_ms'])
                    smiths = {int(row['guid']) for row in contacts if int(row['ms']) == first_ms and
                              int(row['entry']) == 24080 and 125906 <= int(row['spawn']) <= 125909}
                    assert smiths, 'First native contact did not include an original Weaponsmith'
                    sources = {int(row['guid']): int(row['spawn']) for row in contacts}
                    deaths = {int(row['guid']): int(row['spawn']) for row in rows
                              if row['event'] == 'death' and int(row['health']) == 0}
                    assert sources == deaths and len(sources) == len(set(sources.values()))
                    assert len(sources) == int(case['native_owned_forge_combat_sources']) == int(
                        case['native_owned_forge_combat_deaths'])
                    actors = {int(case['native_owned_opening_actor_guid_' + str(i)]) for i in range(5)}
                    packets = json.loads((run / 'forge-combat-packets.json').read_text())['events']
                    hits = [event for event in packets if event['target'] in smiths and event['source'] in actors and
                            event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'} and event['amount'] > 0]
                    assert hits, 'No party damage observed on a first-contact original Weaponsmith'
                    if args.controller_rdf_owned_forge_master:
                        assert case.get('native_owned_forge_master_spawn') == '125904'
                        master, = (guid for guid, spawn in deaths.items() if spawn == 125904)
                        assert any(int(row['guid']) == master and int(row['entry']) == 24079 for row in contacts)
                        boundary = max(int(row['ms']) for row in rows if row['event'] == 'pack-cleared')
                        assert all(int(row['ms']) + 1000 <= boundary for row in rows if row['event'] == 'death')
                        damage = [event for event in packets if event['target'] == master and event['source'] in actors
                                  and event['amount'] > 0 and event['kind'] in
                                  {'melee_damage', 'spell_damage', 'periodic_damage'}]
                        assert damage
                        report['native_owned_forge_master'] = dict(spawn=125904, quiet_ms=boundary,
                                                                  damage_events=len(damage))
                    if args.controller_rdf_all_forges:
                        assert case.get('native_owned_forges_confirmed') == '3'
                        history = []
                        previous = 0
                        for spawn in (125904, 125905, 125903):
                            guid, = (key for key, value in deaths.items() if value == spawn)
                            first = min(int(row['ms']) for row in contacts if int(row['guid']) == guid)
                            death, = (int(row['ms']) for row in rows
                                      if row['event'] == 'death' and int(row['guid']) == guid)
                            quiet = min(int(row['ms']) for row in rows if row['event'] == 'pack-cleared'
                                        and int(row['ms']) >= death + 1000)
                            assert previous < first <= death < quiet
                            damage = sum(1 for event in packets if event['target'] == guid and
                                         event['source'] in actors and event['amount'] > 0 and
                                         event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'})
                            assert damage
                            history.append(dict(spawn=spawn, first_ms=first, death_ms=death, quiet_ms=quiet,
                                                damage_events=damage))
                            previous = quiet
                        report['native_owned_forges'] = history
                    if args.controller_rdf_owned_prince:
                        assert len(report['native_owned_forges']) == 3
                        assert case.get('native_owned_prince_status') == 'done'
                        assert case.get('native_owned_prince_observer_commands') == '0'
                        assert case.get('native_owned_prince_survivors') == '5'
                        instance = int(case['native_controller_rdf_original_instance'])
                        assert instance > 0 and int(case['native_owned_prince_instance']) == instance
                        boss = int(case['native_owned_prince_guid'])
                        assert boss and boss not in actors and boss not in sources
                        with (run / 'owned-prince.tsv').open() as stream:
                            prince = list(csv.DictReader(stream, delimiter='\t'))
                        assert all(int(row['instance']) == instance and int(row['actor']) in actors for row in prince)
                        assert {int(row['actor']) for row in prince if row['event'] == 'member'} == actors
                        lifecycle = [row for row in prince if row['event'] in {'original', 'contact', 'death'}]
                        assert [(row['event'], int(row['state'])) for row in lifecycle] == [
                            ('original', 0), ('contact', 1), ('death', 3)]
                        assert all(int(row['boss']) == boss and int(row['spawn']) == 126025 and
                                   int(row['entry']) == 23953 for row in lifecycle)
                        start, contact, end = [int(row['ms']) for row in lifecycle]
                        assert 0 <= start <= contact < end == int(case['native_owned_prince_elapsed_ms'])
                        assert all(int(row['health']) > 0 for row in lifecycle[:2])
                        assert int(lifecycle[-1]['health']) == 0
                        evidence = json.loads((run / 'owned-prince-packets.json').read_text())
                        assert evidence['metadata']['recipient_guid'] == int(case['native_owned_opening_actor_guid_0'])
                        attacks = [event for event in evidence['events'] if event['target'] == boss and
                                   event['source'] in actors and event['amount'] > 0 and
                                   event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'} and
                                   start <= event['milliseconds'] <= end]
                        assert attacks, 'No original party damage to this Prince GUID'
                        report['native_owned_prince'] = dict(
                            instance=instance, guid=boss, spawn=126025, entry=23953, first_contact_ms=contact,
                            death_ms=end, damage_events=len(attacks), dealers=sorted({e['source'] for e in attacks}),
                            scope='Normal UK, original boss death and native DONE after all three forge proofs. '
                                  'Supplied level80 combat cohort after level68 RDF admission. No full dungeon claim.')
                    if args.controller_rdf_owned_forge_series:
                        boundaries = [int(row['ms']) for row in rows if row['event'] == 'pack-cleared']
                        assert len(boundaries) == 2 and first_ms < boundaries[0] < boundaries[1]
                        starts = {guid: min(int(row['ms']) for row in contacts if int(row['guid']) == guid)
                                  for guid in sources}
                        endings = {int(row['guid']): int(row['ms']) for row in rows if row['event'] == 'death'}
                        second = {guid for guid, ms in starts.items() if ms > boundaries[0]}
                        assert second and len(second) < len(sources)
                        for guid, ms in starts.items():
                            end = boundaries[1] if guid in second else boundaries[0]
                            assert ms <= endings[guid] <= end - 1000
                        assert any(event['target'] in second and event['source'] in actors and event['amount'] > 0 and
                                   event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'} for event in packets)
                        report['native_owned_forge_series'] = dict(quiet_ms=boundaries,
                            next_spawns=sorted(sources[guid] for guid in second))
                    report['native_owned_forge_combat'] = dict(
                        engaged_spawns=sorted(sources.values()), first_ms=first_ms, direct_damage_events=len(hits),
                        first_links=[dict(spawn=int(row['spawn']), body=int(row['link'])) for row in contacts
                                     if int(row['ms']) == first_ms],
                        scope='First observed group and main guardian threat contacts. Timing does not establish '
                              'who initiated combat. Original participating NPC deaths only. No full forge clear.')
                if args.controller_rdf_owned_forge_frontier:
                    for key in ['observed', 'scan_complete', 'first_guard_clear_preserved']:
                        assert case.get('native_owned_forge_frontier_' + key) == '1', key
                    assert case.get('native_owned_forge_frontier_actual_new_pull') == '0'
                    assert int(case['native_owned_forge_frontier_first_blocker_entry']) in (24078, 24080)
                    files = ['forge-frontier-party.tsv', 'forge-frontier-npcs.tsv', 'forge-frontier-units.tsv']
                    for name in files:
                        assert (run / name).is_file() and (run / name).stat().st_size > 100
                    report['native_owned_forge_frontier'] = {
                        'blocker_spawn': int(case['native_owned_forge_frontier_first_blocker_spawn']),
                        'blocker_entry': int(case['native_owned_forge_frontier_first_blocker_entry']),
                        'trace_sha256': {name: sha(run / name) for name in files},
                        'scope': 'Read-only held next approach after own original normal guards; no next pull or full route/forge clear acceptance'}
            if args.controller_rdf_route_approach:
                def recovery_observed(test):
                    if args.controller_rdf_party_defense_episode:
                        return (test.get('native_owned_party_defense_independent_preparation') == '1' and
                                test.get('native_preparation_supplied_environment_damage') == '0' and
                                test.get('native_owned_party_defense_initial_resources_observed') == '1' and
                                test.get('native_owned_party_defense_initial_full_health_target') == '1' and
                                test.get('native_owned_party_defense_initial_supplied_heals') == '0' and
                                test.get('native_owned_party_defense_initial_supplied_resource_changes') == '0')
                    return (test.get('native_owned_rest_wake_observed') == '1' and
                            int(test.get('native_recovery_controlled_damage_episodes', '0')) > 0 and
                            test.get('native_recovery_controlled_damage_patients') == '4' and
                            int(test.get('native_recovery_minimum_observed_mana_percent', '100')) < 65 and
                            0 <= int(test.get('native_recovery_rest_milliseconds_after_deficit', '-1')) <= 30000 and
                            test.get('native_recovery_supplied_heals') == '0' and
                            test.get('native_recovery_supplied_mana_changes') == '0')
                assert any(test.get('native_controller_rdf_route_approach') == '1' and
                           test.get('native_route_approach_moved_actors') == '5' and
                           float(test.get('native_route_approach_max_advance_while_waiting', 'inf')) <= 13 and
                           test.get('native_route_approach_native_spline_actors') == '5' and
                           test.get('native_route_approach_supplied_movement') == '0' and
                           test.get('native_route_approach_supplied_post_arrival_placement') == '0' and
                           test.get('native_route_approach_supplied_support_pause') == '0' and
                           test.get('native_route_approach_supplied_ai_delay') == '0' and
                           test.get('native_route_approach_new_pulls') == '0' and
                           test.get('native_route_approach_pull_ready') == '0' and
                           test.get('native_automatic_water_created_mages') == '3' and
                           test.get('native_automatic_water_trade_receivers') == '1' and
                   test.get('native_automatic_food_created_mages') == '3' and
                   test.get('native_automatic_food_trade_receivers') == '2' and
                   test.get('native_food_preparation_supplied_items') == '0' and
                   test.get('native_food_preparation_supplied_casts') == '0' and
                   test.get('native_food_trade_supplied_handshake') == '0' and
                   test.get('native_food_trade_supplied_inventory_transfer') == '0' and
                           recovery_observed(test) and
                           test.get('native_water_trade_supplied_handshake') == '0' and
                           test.get('native_water_trade_supplied_inventory_transfer') == '0' and
                           test.get('native_water_preparation_supplied_items') == '0' and
                           test.get('native_water_preparation_supplied_mana') == '0' and
                           test.get('native_water_preparation_supplied_casts') == '0' and
                           int(test.get('native_route_approach_original_instance', '0')) > 0
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual current RDF cohort did not perform its own safe native ground approach'
            if args.controller_rdf_corpse_transfer_stall or args.corpse_transfer_stall:
                assert any(int(test.get('native_corpse_return_transfer_stall_ms', '0')) >= 11000
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested real native corpse return-worldport scheduling stall was not observed'
            if args.controller_rdf_party_defense:
                cases = [test for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])
                         if test.get('native_owned_party_defense_completed') == '1']
                assert len(cases) == 1, 'Actual owned native party combat did not complete'
                case = cases[0]
                assert case.get('native_owned_party_defense_observer_rejoined') == '1'
                assert case.get('native_owned_party_defense_target_native_death') == '1'
                assert case.get('native_owned_party_defense_supplied_initial_native_equipment') == '1'
                assert case.get('native_owned_party_defense_supplied_native_factory_equipment') == str(
                    int(args.controller_rdf_party_defense_native_gear))
                assert case.get('native_owned_party_defense_supplied_basic_shield') == str(
                    int(not args.controller_rdf_party_defense_native_gear))
                assert case.get('native_owned_party_defense_supplied_basic_mainhand') in {'0', '1'}
                if args.controller_rdf_party_defense_native_gear:
                    assert case.get('native_owned_party_defense_supplied_basic_mainhand') == '0'
                if args.controller_rdf_party_defense_native_gear:
                    assert case.get('native_preparation_original_fortitude_actors') == '5'
                    assert case.get('native_preparation_supplied_buff_casts') == '0'
                    assert int(case.get('native_owned_party_defense_original_sources', '0')) >= 2
                    assert case.get('native_owned_party_defense_original_sources') == case.get(
                        'native_owned_party_defense_original_native_deaths')
                    assert case.get('native_owned_party_defense_all_combat_ended') == '1'
                    assert case.get('native_owned_party_defense_postcombat_resources_observed') == '1'
                    assert case.get('native_owned_party_defense_postcombat_supplied_heals') == '0'
                    assert case.get('native_owned_party_defense_postcombat_supplied_resource_changes') == '0'
                    assert (run / 'owned-party-defense-sources.tsv').is_file()
                    assert (run / 'owned-party-defense-aftermath.tsv').is_file()
                    equipment = run / 'owned-party-defense-equipment.tsv'
                    assert equipment.is_file()
                    rows = [list(map(int, row.split('\t'))) for row in equipment.read_text().splitlines()]
                    assert {row[0] for row in rows} == {
                        int(case['native_owned_party_defense_actor_guid_' + str(index)]) for index in range(5)}
                    assert all(len(row) == 8 and row[6] <= 68 for row in rows)
                    report['native_owned_party_defense_equipment_sha256'] = sha(equipment)
                assert all(case.get('native_owned_party_defense_supplied_' + key) == '0'
                           for key in ['observer_attacks', 'casts', 'damage', 'heals', 'resource_changes'])
                target = int(case['native_owned_party_defense_target_guid'])
                providers = {int(case['native_owned_party_defense_dps_guid_' + str(index)]) for index in range(3)}
                capture = run / 'owned-party-defense-packets.json'
                assert capture.is_file(), 'Missing native combat packet capture'
                landed = [event for event in json.loads(capture.read_text())['events']
                          if event['target'] == target and event['source'] in providers and
                          event['kind'] in {'melee_damage', 'spell_damage', 'periodic_damage'} and event['amount'] > 0]
                assert {event['source'] for event in landed} == providers, 'All three actual mage AIs must deal native damage'
                report['native_owned_party_defense_damage_events'] = {
                    str(provider): sum(event['source'] == provider for event in landed) for provider in providers}
                report['native_owned_party_defense_limits'] = (
                    'Controlled nearby original NPC engagement and one actual observer CombatStop input. '
                    'No observer attack/cast/damage/heal/resource grant. Logged landed damage and actual NPC death '
                    'do not establish general class/profile capacity or autonomous initial pull/route completion.')
            if args.controller_rdf_party_wipe:
                assert any(test.get('native_controller_rdf_party_wipe') == '1' and
                           test.get('native_party_wipe_automatic') == '1' and
                           test.get('native_controller_rdf_actor_level') == '68' and
                           test.get('native_controller_rdf_actor_talent_points') == '59' and
                           test.get('native_party_wipe_returned') == '5' and
                           test.get('native_party_wipe_ground_moved') == '5' and
                           int(test.get('native_party_wipe_maximum_exterior_ghosts', '0')) >= 2 and
                           int(test.get('native_party_wipe_partial_health_arrivals', '0')) >= 1 and
                           test.get('native_party_wipe_action_delays_supplied') == '0' and
                           test.get('native_party_wipe_support_pauses_supplied') == '0' and
                           test.get('native_party_wipe_issuer_supplied') == '0' and
                           test.get('native_party_wipe_release_supplied') == '0' and
                           test.get('native_party_wipe_portal_placement_supplied') == '0' and
                           test.get('native_party_wipe_original_instance') == test.get('native_controller_rdf_original_instance') and
                           test.get('native_trained_level68_bots') == '5'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Actual current RDF controller did not return all five native ghosts without supplied recovery actions'
            if args.controller_group and not args.controller_cancel_before_create:
                assert any(test.get('native_controller_group_assembled') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual native controller group assembly was not observed'
            if args.controller_lost_reservation_ack and not args.controller_preserve_initial_reservation:
                assert any(test.get('native_controller_unknown_reservation_cleanup') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual unacknowledged reservation cleanup was not observed'
            if args.controller_preserve_initial_reservation:
                assert any(test.get('native_controller_preserved_initial_reservation') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested preserved initial reservation setup was not observed'
            if args.controller_initial_recovery_receipt:
                assert any(test.get('native_controller_initial_recovery') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual previous-boot initial reservation cleanup was not observed'
            if args.controller_cancel_before_create:
                assert any(test.get('native_controller_cancelled_before_create') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual pre-dispatch cancellation was not observed'
            if args.controller_current_cleanup:
                assert any(test.get('native_controller_current_cleanup') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested current-controller durable and RAM cleanup was not observed'
            if args.controller_recovery_receipt:
                assert any(test.get('native_controller_recovered_old_binding') == '1' and
                           test.get('native_controller_reused_group_guid') == '1'
                           for suite in result.get('testsuites', []) for test in suite.get('testsuite', [])), \
                    'Requested actual old-boot cleanup and native group-GUID reuse were not observed'
        report['status'] = 'passed' if report['exit_code'] == 0 and report.get('tests', {}).get('tests') == 1 and not any(report['tests'][key] for key in ['failures', 'disabled', 'errors']) and not report['skipped'] and report.get('native_recovery_known_group_absence', False) else 'failed'
        save()
        print(output[-4500:], flush=True)
        print(json.dumps(dict(receipt=str(run / 'receipt.json'), status=report['status'], tests=report.get('tests'))), flush=True)
    except BaseException as error:
        report.update(status='failed', error=repr(error))
        save()
        raise
    finally:
        if app:
            stop_owned(app, run / 'console.log')
            subprocess.run(['docker', 'rm', app], check=True, stdout=subprocess.DEVNULL)
        if database:
            stop_owned(database, run / 'mysql.log')
        report['owned_services_stopped'] = True
        if args.controller_rdf_owned_forge_combat:
            # A killed test may never flush tests.json. Keep its last observation
            # and checksums without manufacturing a Google Test result.
            report['last_party_sample'] = route_progress(run)
            report['route_artifacts'] = {path.name: sha(path)
                                         for prefix in ('owned-opening', 'forge-combat', 'owned-prince')
                                         for path in run.glob(prefix + '*.tsv*') if path.is_file()}
        save()
    raise SystemExit(0 if report['status'] == 'passed' else 1)

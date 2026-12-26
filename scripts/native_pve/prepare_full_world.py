"""Original updater/full-world initialization in an owned socket-only disposable service, with T-backed data.

This prepares integration fixtures. Native --dry-run exits before listeners and the world loop;
successful initialization is not a gameplay/boss-clear oracle.
"""
import argparse
from contextlib import contextmanager
import datetime
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

LABEL = 'playerbots-cooperative-pve-full-native-bootstrap'
NAMES = {kind: 'playerbots_native_full_' + kind + '_test' for kind in ['auth', 'characters', 'world', 'playerbots']}
assert all(re.fullmatch(r'playerbots_native_full_[a-z]+_test', name) for name in NAMES.values())
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--worldserver-receipt', type=Path, required=True, help='Successful paired native worldserver build receipt')
parser.add_argument('--build', type=Path, required=True)
parser.add_argument('--build-lock', type=Path, required=True, help='Same flock file as the native build writer')
parser.add_argument('--core', type=Path, required=True)
parser.add_argument('--module', type=Path, default=Path(__file__).resolve().parents[2])
parser.add_argument('--module-manifest', type=Path, help='Override relocated receipt source_manifest')
parser.add_argument('--client-data', type=Path, required=True)
parser.add_argument('--evidence', type=Path, required=True)
parser.add_argument('--mysql-image', required=True, help='Already installed mysql image tag or digest; never pulled')
args = parser.parse_args()
MODULE = args.module.resolve(strict=True)
CORE = args.core.resolve(strict=True)
BUILD = args.build.resolve(strict=True)
DATA = args.client_data.resolve(strict=True)
EVIDENCE = args.evidence.resolve()
EVIDENCE.mkdir(parents=True, exist_ok=True)


@contextmanager
def cache_lock():
    with args.build_lock.open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_SH)
        yield

def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()

def override(source, values):
    for key, value in values.items():
        pattern = r'(?m)^' + re.escape(key) + r'\s*=.*$'
        if re.search(pattern, source):
            source = re.sub(pattern, lambda _: key + ' = ' + value, source)
        else:
            source += '\n' + key + ' = ' + value + '\n'
    return source

def docker_state(container):
    value = subprocess.check_output(['docker', 'inspect', '--format', '{{json .State}}', container], text=True)
    return json.loads(value)

def stop_owned(container, log):
    actual = subprocess.check_output(['docker', 'inspect', '--format', '{{index .Config.Labels "codex.task"}}', container], text=True).strip()
    assert actual == LABEL
    output = subprocess.check_output(['docker', 'logs', container], stderr=subprocess.STDOUT)
    log.write_bytes(output)
    subprocess.run(['docker', 'stop', '--time', '20', container], check=True, stdout=subprocess.DEVNULL)

with cache_lock():
    seed = json.loads(args.worldserver_receipt.read_text())
    assert seed['exit_code'] == 0
    assert subprocess.check_output(['git', '-C', str(CORE), 'rev-parse', 'HEAD'], text=True).strip() == seed['core']
    subprocess.run(['git', '-C', str(CORE), 'diff', '--quiet', 'HEAD', '--', 'src', 'data/sql', 'deps'], check=True)
    binary = BUILD / 'src/server/apps/worldserver'
    assert sha(binary) == seed['binary_sha256']
    source = (args.module_manifest or Path(seed['source_manifest'])).resolve(strict=True).parent
    for item in json.loads((source / 'source-manifest.json').read_text())['files']:
        if Path(item['path']).suffix in ['.cpp', '.h', '.sql']:
            assert not Path(item['path']).is_absolute() and '..' not in Path(item['path']).parts
            assert sha(MODULE / item['path']) == item['sha256'], item['path']
    core = CORE
    assert binary.is_file()
    timestamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%f')
    run = EVIDENCE / ('native-full-world-fixture-' + timestamp)
    assert run.resolve().is_relative_to(EVIDENCE.resolve())
    run.mkdir()
    for folder in ['mysql-data', 'socket', 'config/modules', 'logs', 'tmp']:
        (run / folder).mkdir(parents=True, exist_ok=True)
    (run / 'socket').chmod(0o777)
    data = DATA
    assert (data / 'dbc/Spell.dbc').is_file()
    world_template = core / 'src/server/apps/worldserver/worldserver.conf.dist'
    module_template = source / 'conf/playerbots.conf.dist'
    world = override(world_template.read_text(), {
        'LoginDatabaseInfo': f'".;/pve-db/mysql.sock;root;;{NAMES["auth"]}"',
        'CharacterDatabaseInfo': f'".;/pve-db/mysql.sock;root;;{NAMES["characters"]}"',
        'WorldDatabaseInfo': f'".;/pve-db/mysql.sock;root;;{NAMES["world"]}"',
        'DataDir': '"/pve-client-data"', 'LogsDir': '"/pve-runtime/logs"', 'TempDir': '"/pve-runtime/tmp"',
        'PidFile': '"/pve-runtime/worldserver.pid"', 'SourceDirectory': '"/azerothcore"',
        'MySQLExecutable': '"/usr/bin/mysql"', 'RealmID': '1', 'BindIP': '"127.0.0.1"',
        'WorldServerPort': '0', 'Ra.Enable': '0', 'SOAP.Enabled': '0', 'Console.Enable': '0',
        'Updates.EnableDatabases': '7', 'Updates.AutoSetup': '1',
    })
    module = override(module_template.read_text(), {
        'PlayerbotsDatabaseInfo': f'".;/pve-db/mysql.sock;root;;{NAMES["playerbots"]}"',
        'Playerbots.Enabled': '0', 'Playerbots.RandomBotAutologin': '0',
        'Playerbots.MinRandomBots': '0', 'Playerbots.MaxRandomBots': '0',
        'Playerbots.AddClassAccountPoolSize': '0', 'Playerbots.RandomBotAccountCount': '0',
        'Playerbots.RandomBotGuildCount': '0', 'Playerbots.RandomBotArenaTeam2v2Count': '0',
        'Playerbots.RandomBotArenaTeam3v3Count': '0', 'Playerbots.RandomBotArenaTeam5v5Count': '0',
        'Playerbots.DeleteRandomBotAccounts': '0', 'Playerbots.BotCheats': '""',
        'Playerbots.AutonomousPve.Enabled': '0',
        'Playerbots.CommandServerPort': '0',
    })
    (run / 'config/worldserver.conf').write_text(world)
    (run / 'config/modules/playerbots.conf').write_text(module)
    mysql_image = subprocess.check_output(['docker', 'image', 'inspect', '--format', '{{.Id}}', args.mysql_image], text=True).strip()
    report = dict(kind='Owned full original native database/world initialization fixture; no gameplay oracle',
        tooling_sha256={Path(__file__).name: sha(Path(__file__))},
        source_manifest=str(source / 'source-manifest.json'), native_seed_receipt=str(args.worldserver_receipt),
        core=seed['core'], module_commit=seed['module_commit'],
        image=seed['image'], mysql_image=mysql_image, names=NAMES, data_directory=str(run / 'mysql-data'),
        binary_sha256=sha(binary), config_sha256={p: sha(run / p) for p in ['config/worldserver.conf', 'config/modules/playerbots.conf']},
        template_sha256={str(world_template.relative_to(core)): sha(world_template), 'modules/mod-playerbots/conf/playerbots.conf.dist': sha(module_template)},
        network='none', socket_only=True, dry_run=True, gameplay_tests=0, live_sql=False, live_deployment=False,
        persistent_fixture_data_on_work_disk=True, status='preparing')
    def save():
        (run / 'receipt.json').write_text(json.dumps(report, indent=2) + '\n')
    database = app = None
    try:
        database = subprocess.check_output(['docker', 'run', '--rm', '--pull=never', '-d', '--network', 'none',
            '--cpus=4', '--memory=4g', '--label', 'codex.task=' + LABEL,
            '--env', 'MYSQL_ALLOW_EMPTY_PASSWORD=yes', '--env', 'MYSQL_DATABASE=' + NAMES['auth'],
            '--mount', f'type=bind,src={run}/mysql-data,dst=/var/lib/mysql',
            '--mount', f'type=bind,src={run}/socket,dst=/pve-db', mysql_image,
            '--socket=/pve-db/mysql.sock', '--pid-file=/pve-db/mysql.pid', '--skip-networking'], text=True).strip()
        report['mysql_container'] = database
        save()
        print(json.dumps(dict(stage='full-native-private-database', directory=str(run), container=database)), flush=True)
        client = ['docker', 'exec', '-i', database, 'mysql', '--socket=/pve-db/mysql.sock', '-uroot', '--batch', '--skip-column-names']
        deadline = time.monotonic() + 180
        while time.monotonic() < deadline:
            output = subprocess.check_output(['docker', 'logs', database], stderr=subprocess.STDOUT, text=True)
            if 'MySQL init process done. Ready for start up.' in output:
                check = subprocess.run(client + ['-e', 'SELECT 1'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                if check.returncode == 0:
                    break
            time.sleep(1)
        else:
            raise RuntimeError('Owned private full database did not initialize')
        # This is an owned, newly created import fixture, not a crash-durability test. Avoid a
        # separate physical work-disk flush for every original updater statement during import.
        before = subprocess.check_output(client + ['-e', 'SELECT @@GLOBAL.innodb_flush_log_at_trx_commit'], text=True).strip()
        assert before == '1'
        subprocess.run(client + ['-e', 'SET GLOBAL innodb_flush_log_at_trx_commit=2'], check=True,
                       stdout=subprocess.DEVNULL)
        report['import_flush_policy'] = dict(before=1, during_import=2, persisted=False, restored_after_import=False)
        save()
        command = ['docker', 'run', '--pull=never', '-d', '--network', 'none', '--read-only', f'--user={os.getuid()}:{os.getgid()}',
            '--cpus=4', '--memory=12g', '--label', 'codex.task=' + LABEL,
            '--mount', f'type=bind,src={core},dst=/azerothcore,readonly',
            '--mount', f'type=bind,src={source},dst=/azerothcore/modules/mod-playerbots,readonly',
            '--mount', f'type=bind,src={BUILD},dst=/feature-evidence/build,readonly',
            '--mount', f'type=bind,src={run}/socket,dst=/pve-db',
            '--mount', f'type=bind,src={run},dst=/pve-runtime',
            '--mount', f'type=bind,src={run}/config,dst=/usr/local/etc,readonly',
            '--mount', f'type=bind,src={data},dst=/pve-client-data,readonly',
            '--tmpfs', '/tmp:rw,size=1g', '--env', 'HOME=/tmp', '--env', 'GCOV_PREFIX=/pve-runtime/coverage',
            '--workdir', '/pve-runtime', '--entrypoint', '/feature-evidence/build/src/server/apps/worldserver',
            seed['image'], '-c', '/usr/local/etc/worldserver.conf', '--dry-run']
        app = subprocess.check_output(command, text=True).strip()
        report.update(worldserver_container=app, worldserver_command=command, status='native-updater-and-world-initialization-running')
        save()
        print(json.dumps(dict(stage='original-native-updater-and-world-initialization', container=app, receipt=str(run / 'receipt.json'))), flush=True)
        started = time.monotonic()
        deadline = started + 1800
        while time.monotonic() < deadline:
            state_app = docker_state(app)
            if not state_app['Running']:
                break
            print(json.dumps(dict(stage='full-native-initialization-progress', elapsed_seconds=round(time.monotonic() - started))), flush=True)
            time.sleep(15)
        else:
            raise RuntimeError('Native full fixture initialization exceeded30 minutes')
        output = subprocess.check_output(['docker', 'logs', app], stderr=subprocess.STDOUT, text=True)
        subprocess.run(client + ['-e', 'SET GLOBAL innodb_flush_log_at_trx_commit=1'], check=True,
                       stdout=subprocess.DEVNULL)
        after = subprocess.check_output(client + ['-e', 'SELECT @@GLOBAL.innodb_flush_log_at_trx_commit'], text=True).strip()
        assert after == '1'
        report['import_flush_policy'].update(after=1, restored_after_import=True)
        report['missing_code_script_bindings'] = sorted(set(re.findall(
            r"Script named '[^']+' is assigned in the database, but has no code!", output)))
        (run / 'worldserver-console.log').write_text(output)
        report['exit_code'] = state_app['ExitCode']
        report['native_world_initialized'] = 'WORLD: World Initialized In ' in output
        report['native_dry_run_completed'] = 'AzerothCore Dry Run Completed, Terminating.' in output
        rows = subprocess.check_output(client + ['-e', "SELECT TABLE_SCHEMA,COUNT(*),COALESCE(SUM(DATA_LENGTH+INDEX_LENGTH),0) FROM information_schema.tables WHERE TABLE_SCHEMA LIKE 'playerbots_native_full_%_test' GROUP BY TABLE_SCHEMA ORDER BY TABLE_SCHEMA"], text=True).splitlines()
        report['schema_inventory'] = [dict(database=parts[0], tables=int(parts[1]), bytes=int(parts[2])) for line in rows if (parts := line.split('\t'))]
        report['status'] = 'prepared' if not report['exit_code'] and report['native_world_initialized'] and report['native_dry_run_completed'] else 'failed'
        save()
        if report['status'] != 'prepared':
            print(output[-14000:], flush=True)
        print(json.dumps(dict(receipt=str(run / 'receipt.json'), status=report['status'], exit_code=report['exit_code'],
            native_world_initialized=report['native_world_initialized'], schema_inventory=report['schema_inventory'])), flush=True)
    except BaseException as error:
        report.update(status='failed', error=repr(error))
        save()
        raise
    finally:
        if app:
            stop_owned(app, run / 'worldserver-console.log')
            subprocess.run(['docker', 'rm', app], check=True, stdout=subprocess.DEVNULL)
        if database:
            stop_owned(database, run / 'mysql.log')
        report['owned_services_stopped'] = True
        save()
    raise SystemExit(0 if report['status'] == 'prepared' else 1)

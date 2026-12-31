"""Build and test the paired native foundation in one locked, reusable object tree.

Linux/WSL only. Inputs, toolchain and dependency revisions are explicit; no download,
image pull, database connection, deployment or object-tree copy is performed.
"""
import argparse
from contextlib import contextmanager
import datetime
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess


LABEL = 'playerbots-cooperative-pve-native'
CONFIGURATION = [
    'cmake', '-S', '/azerothcore', '-B', '/feature-evidence/build', '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Debug', '-DCMAKE_C_COMPILER=clang', '-DCMAKE_CXX_COMPILER=clang++',
    '-DCMAKE_CXX_FLAGS_DEBUG=-O0 -g0', '-DCMAKE_C_FLAGS_DEBUG=-O0 -g0',
    '-DBoost_USE_STATIC_LIBS=ON', '-DSCRIPTS=static', '-DMODULES=static',
    '-DAPPS_BUILD=all', '-DTOOLS_BUILD=none', '-DBUILD_TESTING=ON', '-DPORTAL_TRADE_DB_TESTS=OFF',
]
SUITES = (
    'PlayerbotOwnedGuardianTest IccTankAndSporePolicyTest IccBpcPolicyTest TocrJaraxxusTest TocrAnubTest TocrChampionsTest TocrTwinsTest TocrWormsTest TocrBeastsTest HoRWavePolicyTest TocrSnoboldTest PveOnyxiaWarderThreatTest TideCoveragePolicyTest PveOnyxiaWarderDecisionTest PveOnyxiaWarderPlanTest GuardianCoveragePolicyTest PveOnyxiaWarderTest ThreatRedirectWitnessTest TankExternalEpisodeTest UldMimironPolicyTest RsNativePolicyTest UldYoggPolicyTest VoAPolicyTest UldVaporPolicyTest IccDeathwhisperPolicyTest IccRotfacePolicyTest IccPutricideNativePolicyTest IccLichKingNativePolicyTest IccLichKingPolicyTest IccSindragosaPolicyTest IccValithriaPolicyTest '
    'PveInterruptAssignmentsTest AutomaticThreatSupportTest AutomaticThreatSupportNativeTest AutomaticHealingChannelNativeTest AutomaticHopeNativeTest AutomaticRebirthNativeTest AutomaticTricksSupportNativeTest EncounterCastSignalsTest '
    'AutomaticDefensiveSupportTest AutomaticManaSupportTest AutomaticManaSupportNativeTest '
    'AutomaticInnervateSupportTest PlayerbotSupportEngineTest PlayerbotEmergencyCastTest PlayerbotEmergencyHealGuardTest '
    'PlayerbotCastPreviewTest PlayerbotSupportQueueTest PlayerbotSupportCapabilityTest '
    'BotActivityStatsTest GroupSupportReservationsTest GroupRosterStoreTest PveCommandTest '
    'SupportExecutionScopeTest PveActionDelayTest PveRosterCapacityTest RazuviousPolicyTest NaxxHorsemenPolicyTest PveFormationPlannerTest PveOrderedPackGoalsTest PveOpeningPackGoalsTest PveRunModelTest PveReadinessStoreTest PveGroundTaskWindowTest '
    'PveReadinessRuntimeTest PvePullReadinessTest PveDungeonGoalsTest PlayerbotSupportHealEffectTest PlayerbotGuardianCoverageTest '
    'PlayerbotSupportManaEffectTest PlayerbotControlledCastTest PlayerbotVehicleCostTest '
    'PlayerbotSupportChannelEffectTest PlayerbotSupportManaChannelTest PlayerbotSupportTidePulseTest '
    'PlayerbotEncounterTargetTest PlayerbotNativeCastGuardTest PlayerbotNativeSupportGuardTest '
    'PlayerbotNativeSupportAuraTest PlayerbotNativeChannelGuardTest PveTransactionAttemptTest '
    'PveWriteQueueTest PlayerbotFollowCommandTest PveRunControllerTest PveNativeRunBridgeTest PveLfgDemandTest PveLfgRewardTest'
).split()


def missing_suites(report):
    executed = {row['name'] for row in report.get('testsuites', []) if row.get('testsuite')}
    return sorted(set(SUITES) - executed)


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def output(command):
    return subprocess.check_output(command, text=True).strip()


def write_json(path, value):
    temporary = path.with_name(path.name + '.tmp')
    with temporary.open('w', encoding='utf-8', newline='\n') as stream:
        json.dump(value, stream, indent=2)
        stream.write('\n')
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temporary, path)


@contextmanager
def build_lock(cache):
    with (cache / '.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(lock, fcntl.LOCK_UN)


def freeze(module, evidence):
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%f')
    target = evidence / ('source-engine-foundation-' + stamp)
    target.mkdir()
    for name in ['src', 'tests', 'data', 'conf', 'scripts', 'docs']:
        shutil.copytree(module / name, target / name, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
    for path in module.iterdir():
        if path.is_file() and path.name != '.git':
            shutil.copy2(path, target / path.name)
    files = [dict(path=p.relative_to(target).as_posix(), sha256=sha(p))
             for p in sorted(target.rglob('*')) if p.is_file()]
    manifest = dict(at=stamp, files=files,
                    source_branch=output(['git', '-C', str(module), 'branch', '--show-current']),
                    baseline=output(['git', '-C', str(module), 'rev-parse', 'HEAD']))
    write_json(target / 'source-manifest.json', manifest)
    return target, manifest


def dirty_inputs(previous, current, retained):
    old = {row['path']: row['sha256'] for row in previous['files']}
    new = {row['path']: row['sha256'] for row in current['files']}
    return sorted(set(retained) | {path for path in old.keys() | new.keys() if old.get(path) != new.get(path)})


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--core', type=Path, required=True)
    parser.add_argument('--module', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--cache', type=Path, required=True, help='One object cache; readers use <cache>/.lock')
    parser.add_argument('--evidence', type=Path, required=True)
    parser.add_argument('--gtest', type=Path, required=True, help='Existing original Google Test checkout')
    parser.add_argument('--core-revision', required=True)
    parser.add_argument('--gtest-revision', required=True)
    parser.add_argument('--image', required=True, help='Existing local immutable sha256 image ID')
    parser.add_argument('--jobs', type=int, default=min(os.cpu_count() or 1, 8))
    parser.add_argument('--memory', default='48g')
    parser.add_argument('--minimum-tests', type=int, default=490)
    parser.add_argument('--plan', action='store_true', help='Verify read-only inputs and print identity; no build/cache mutation')
    args = parser.parse_args(argv)
    if args.jobs < 1 or args.minimum_tests < 1 or not args.image.startswith('sha256:'):
        parser.error('Require positive jobs/test count and an immutable sha256 image ID')
    core, module, gtest = (p.resolve(strict=True) for p in [args.core, args.module, args.gtest])
    cache, evidence = args.cache.resolve(), args.evidence.resolve()
    for writable in [cache, evidence]:
        assert not writable.is_relative_to(core) and not writable.is_relative_to(module)
    assert not cache.is_relative_to(evidence) and not evidence.is_relative_to(cache)
    assert (core / 'modules/mod-playerbots').resolve(strict=True) == module
    head = output(['git', '-C', str(core), 'rev-parse', 'HEAD'])
    assert head == args.core_revision, 'Unexpected paired core revision'
    subprocess.run(['git', '-C', str(core), 'diff', '--quiet', 'HEAD', '--', 'src', 'data/sql', 'deps'], check=True)
    assert output(['git', '-c', 'safe.directory=' + str(gtest), '-C', str(gtest), 'rev-parse', 'HEAD']) == args.gtest_revision
    assert output(['docker', 'image', 'inspect', '--format', '{{.Id}}', args.image]) == args.image
    identity = dict(core=head, image=args.image, gtest_revision=args.gtest_revision, configuration=CONFIGURATION,
                    container_build_path='/feature-evidence/build', container_user='1000:1000')
    if args.plan:
        print(json.dumps(dict(identity=identity, cache=str(cache), evidence=str(evidence),
                              build_lock=str(cache / '.lock'), suites=SUITES), indent=2))
        return 0
    cache.mkdir(parents=True, exist_ok=True)
    evidence.mkdir(parents=True, exist_ok=True)
    with build_lock(cache):
        state_path = cache / 'cache-state.json'
        if state_path.exists():
            state = json.loads(state_path.read_text(encoding='utf-8'))
            assert state['identity'] == identity, 'Incompatible cache toolchain, core or configuration'
        else:
            assert not any(p.name != '.lock' for p in cache.iterdir()), 'Refuse an unrecognized existing cache'
            state = dict(identity=identity, dirty_paths=[])
        frozen, manifest = freeze(module, evidence)
        run = frozen / 'validation'
        (run / 'build').mkdir(parents=True)
        previous = json.loads(Path(state['input_manifest']).read_text(encoding='utf-8')) if state.get('input_manifest') else dict(files=[])
        dirty = dirty_inputs(previous, manifest, state.get('dirty_paths', []))
        for relative in dirty:
            assert not Path(relative).is_absolute() and '..' not in Path(relative).parts
            path = frozen / relative
            if path.is_file():
                path.touch()
        state.update(input_manifest=str(frozen / 'source-manifest.json'), dirty_paths=dirty)
        write_json(state_path, state)
        build = cache / 'build'
        build.mkdir(exist_ok=True)
        removed = 0
        for counter in build.rglob('*.gcda'):
            assert counter.resolve().is_relative_to(build)
            counter.unlink()
            removed += 1
        common_git = output(['git', '-C', str(core), 'rev-parse', '--path-format=absolute', '--git-common-dir'])
        mounts = [
            'docker', 'run', '--rm', '--pull=never', '--network', 'none', '--read-only', '--user=1000:1000',
            f'--cpus={args.jobs}', f'--memory={args.memory}', '--label', 'codex.task=' + LABEL,
            '--mount', f'type=bind,src={core},dst=/azerothcore,readonly',
            '--mount', f'type=bind,src={common_git},dst={common_git},readonly',
            '--mount', f'type=bind,src={frozen},dst=/azerothcore/modules/mod-playerbots,readonly',
            '--mount', f'type=bind,src={run},dst=/feature-evidence',
            '--mount', f'type=bind,src={build},dst=/feature-evidence/build',
            '--mount', f'type=bind,src={gtest},dst=/test-deps,readonly',
            '--tmpfs', '/tmp:rw,size=2g', '--env', 'HOME=/tmp', '--env', 'GIT_OPTIONAL_LOCKS=0',
            '--env', 'GIT_CONFIG_COUNT=4', '--env', 'GIT_CONFIG_KEY_0=safe.directory',
            '--env', 'GIT_CONFIG_VALUE_0=/azerothcore', '--env', 'GIT_CONFIG_KEY_1=safe.directory',
            '--env', 'GIT_CONFIG_VALUE_1=/test-deps', '--env', 'GIT_CONFIG_KEY_2=url.file:///test-deps/.insteadOf',
            '--env', 'GIT_CONFIG_VALUE_2=https://github.com/google/googletest.git',
            '--env', 'GIT_CONFIG_KEY_3=protocol.file.allow', '--env', 'GIT_CONFIG_VALUE_3=always',
        ]
        steps = []

        def execute(stage, executable, arguments):
            name = 'pb-pve-native-' + frozen.name.rsplit('-', 1)[-1].lower() + '-' + stage
            command = mounts + ['--name', name, '--entrypoint', executable, args.image, *arguments]
            log = run / (stage + '.log')
            print(json.dumps(dict(stage=stage, log=str(log), cache=str(cache))), flush=True)
            try:
                with log.open('w', encoding='utf-8') as stream:
                    code = subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT).returncode
            except BaseException:
                owned = subprocess.run(['docker', 'inspect', '--format',
                                        '{{index .Config.Labels "codex.task"}}', name],
                                       capture_output=True, text=True)
                if owned.returncode == 0:
                    assert owned.stdout.strip() == LABEL
                    subprocess.run(['docker', 'stop', '--time', '5', name], check=True,
                                   stdout=subprocess.DEVNULL)
                raise
            steps.append(dict(name=stage, exit_code=code, log=str(log), command=command))
            if code:
                print(log.read_text(encoding='utf-8', errors='replace')[-8000:], flush=True)
            return code == 0

        ok = execute('configure', CONFIGURATION[0], CONFIGURATION[1:])
        if ok:
            ok = execute('build', 'cmake', ['--build', '/feature-evidence/build', '--target', 'unit_tests',
                                          '--parallel', str(args.jobs)])
            if ok:
                state.update(dirty_paths=[], last_built_manifest=str(frozen / 'source-manifest.json'))
                write_json(state_path, state)
        if ok:
            ok = execute('engine-tests', '/feature-evidence/build/src/test/unit_tests', [
                '--gtest_color=no', '--gtest_filter=' + ':'.join(name + '.*' for name in SUITES),
                '--gtest_output=json:/feature-evidence/engine-tests.json',
            ])
        binary = build / 'src/test/unit_tests'
        receipt = dict(at=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                       kind='Paired native Debug foundation; not full Release/gameplay acceptance',
                       core=head, image=args.image, gtest_revision=args.gtest_revision,
                       source_manifest=str(frozen / 'source-manifest.json'), shared_mutable_cache=str(cache),
                       steps=steps, exit_code=0 if ok else 1, modules=['mod-playerbots'],
                       full_ten_module_release_build=False, native_boss_gameplay_tests=0, live_mutations=0,
                       database_connections=0, stale_gcda_removed=removed,
                       changed_or_partial_inputs_forced_newer=dirty, binary_path=str(binary),
                       binary_sha256=sha(binary) if binary.exists() else None,
                       tooling_sha256={Path(__file__).name: sha(Path(__file__))})
        result = run / 'engine-tests.json'
        if result.exists():
            tests = json.loads(result.read_text(encoding='utf-8'))
            receipt['tests'] = {key: tests[key] for key in ['tests', 'failures', 'disabled', 'errors', 'time']}
            receipt['missing_suites'] = missing_suites(tests)
            receipt['skipped_cases'] = sum(case.get('result') == 'SKIPPED'
                                           for suite in tests.get('testsuites', [])
                                           for case in suite.get('testsuite', []))
        if ok:
            counts = receipt.get('tests', {})
            ok = not receipt.get('missing_suites', True) and counts.get('tests', 0) >= args.minimum_tests and not receipt.get('skipped_cases', 1) and not any(
                counts.get(key, 1) for key in ['failures', 'errors', 'disabled'])
            receipt['exit_code'] = 0 if ok else 1
        if ok:
            preserved = cache / 'last-pass/unit_tests'
            preserved.parent.mkdir(exist_ok=True)
            temporary = preserved.with_name('unit_tests.tmp')
            shutil.copy2(binary, temporary)
            assert sha(temporary) == receipt['binary_sha256']
            os.replace(temporary, preserved)
            receipt['latest_pass_binary'] = str(preserved)
            state['last_pass_receipt'] = str(run / 'receipt.json')
        write_json(run / 'receipt.json', receipt)
        state['last_attempt_receipt'] = str(run / 'receipt.json')
        write_json(state_path, state)
        print(json.dumps(dict(receipt=str(run / 'receipt.json'), exit_code=receipt['exit_code'],
                              tests=receipt.get('tests'), binary_sha256=receipt['binary_sha256'])), flush=True)
        return receipt['exit_code']


if __name__ == '__main__':
    raise SystemExit(main())

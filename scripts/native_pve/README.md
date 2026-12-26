# Native PvE world integration fixture

This is validation tooling for the existing Playerbots module. It adds no AzerothCore module or client addon.
It is an **in-process integration test**: the native `World`, database pools, scripts, maps, `Player` lifecycle
and headless bot login run in the native Google Test executable. No game client, auth/world listener or live
server installation is involved. The module command server is explicitly disabled and checked by the test.

The feature remains in development. A successful fixture initialization, login or role transition is not
an encounter clear, calibrated role capacity, complete dungeon/raid support or performance acceptance.

## Prerequisites

- Linux/WSL, Python 3.11 or newer and Docker.
- An existing paired native CMake build containing `src/test/unit_tests` and the module test sources.
- Its successful native build/test receipt and frozen module `source-manifest.json`.
- The complete original private auth/characters/world/playerbots databases, prepared by the native
  worldserver updater and `--dry-run`, with a successful preparation receipt. This driver **does not**
  import, replace or migrate an arbitrary database.
- Existing authorized local `maps`, `vmaps`, `mmaps`, `dbc` and `Cameras` assets.
- The exact local Docker image IDs recorded in the receipts. Images are never pulled automatically.

All writable fixture data and evidence should be on the selected work disk. The native object tree and
client assets are mounted read-only and are never copied. The MySQL data directory is reused under its
fixture lock. No host port is published; the private database has no network interface and uses a Unix socket.

## Running

Paths below are examples; supply the actual Linux paths from the paired build and preparation receipts.
Use the **same build lock** as the build writer. For the shared native foundation harness this is
`<native-cache>/.lock`.

For a **new** private fixture, first use the paired worldserver build receipt:

```sh
python3 scripts/native_pve/prepare_full_world.py \
  --worldserver-receipt /work/evidence/native-worldserver-build/receipt.json \
  --build /work/native-cache/build \
  --build-lock /work/native-cache/.lock \
  --core /work/core \
  --client-data /work/client-data \
  --mysql-image mysql:8.4 \
  --evidence /work/evidence
```

Preparation always creates a new timestamped fixture directory and runs the original updater and
worldserver `--dry-run`. During this initial import only, the owned MySQL container uses a nonpersistent
`innodb_flush_log_at_trx_commit=2` setting; the tool restores and verifies `1` before accepting the result.
This is import preparation, not a crash-durability proof. Both services are then stopped and the data kept.
Reuse the resulting receipt/data for verification; do not repeat the large import for each test run.

```sh
python3 scripts/native_pve/verify_full_world.py \
  --prepared-receipt /work/evidence/native-full-world-fixture/receipt.json \
  --build-receipt /work/evidence/source-engine-foundation/validation/receipt.json \
  --build /work/native-cache/build \
  --build-lock /work/native-cache/.lock \
  --core /work/core \
  --client-data /work/client-data \
  --evidence /work/evidence
```

The default module path is this checkout. `--module` supports a separate checkout. The optional
`--module-manifest`, `--prepared-manifest` and `--fixture-data` arguments relocate receipt-referenced files.
The actual source hashes, core commit, binary hash, configuration template and SQL identities must still
match. A mismatch fails before starting a service.

The preparation receipt contract contains `status=prepared`, `exit_code=0`, `owned_services_stopped=true`,
`core`, `mysql_image`, `source_manifest`, `data_directory`, `names`, and `template_sha256`. It describes the
four fixed private `playerbots_native_full_{auth,characters,world,playerbots}_test` schemas, a `mysql-data`
directory, and adjacent `config/worldserver.conf` and `config/modules/playerbots.conf` files. The paired
build receipt contains `exit_code`, `core`, `image`, `source_manifest`, `binary_sha256` and native `tests`.

`--cold-item-cache` clears only the owned fixture's derived random-item cache before the native startup.
The test records a real single-worker DB barrier acknowledgement before starting its unchanged character
admission/role-transition deadlines. This separates initial bulk cache writes from the class/group probe;
it is not a production cold-start admission/performance guarantee. The native startup queue latency is
recorded as `native_startup_module_db_barrier_milliseconds`.

`--keleseth-normal` or `--keleseth-heroic` additionally runs a controlled combat probe against the original
Keleseth spawn and boss script at the selected native difficulty. It places the equipped five-bot party in one native instance and supplies
one tank attack. Damage, healing, summons, costs, regeneration and class combat decisions then use normal
native World updates. The case requires native boss death plus instance `DONE`, and all five actors alive.
It then keeps the native party intact until every actor is alive in that instance, free of Frost Tomb and
out of native combat. The aftermath has a separate bounded deadline and recorded duration; no forced
combat clearing, healing, resurrection or aura removal is supplied.
It records one-second native observations, current spell IDs and the actual Frost Tomb aura in
`keleseth-combat.tsv`. Current spell IDs describe casting, not attributed effective damage/healing.
These options are implementation probes. Their availability does not establish a passed fight,
autonomous travel/organizing or full-route acceptance.

`--ai-debug-log` enables the module's existing per-action logging for bot-only groups by setting
`Playerbots.LogInGroupOnly=0` in the private configuration. It does not change action selection.

The verifier acquires a shared build lock and exclusive fixture lock, verifies the source/binary identity,
starts only its labelled socket-only MySQL container, and checks the official per-commit InnoDB flush setting
is `1`. It then runs only `PveNativeWorldGameplayTest.*` in a fresh process. The test uses production native
creation, identity admission, login, world updates, class/talent training, actual equipment and tracked logout.
It supplies explicit private character/gear inputs; those inputs do not implement production acquisition.

Each run saves configuration/input hashes, container commands, console and server logs, Google Test JSON
and a receipt. A skip, missing result, process failure or test failure fails validation. Cleanup checks exact
container IDs and ownership labels, stops only this run's services, and preserves the fixture data and logs.

## Sources and interpretation

`PveNativeWorldGameplayTest.cpp` follows the native startup order exposed by the paired core's
`src/server/apps/worldserver/Main.cpp` and `src/server/game/World/World.cpp`, and calls their public native
APIs. Character creation follows the module's existing `RandomPlayerbotFactory` transaction/recount path;
login and logout use `PlayerbotHolder` and `PlayerbotAdmin`. These are local source/API references, not an
extra runtime dependency. The core/module revisions are recorded in every receipt.

`party_inputs.py` reads the existing `conf/playerbots.conf.dist` talent templates, the module's original
`2026_04_28_00_playerbots_bis_gear.sql` catalog and the paired core's original `item_template.sql`. Explicit
fixture item substitutions are recorded with their source hashes. No spell, resource, role performance or
boss result is invented by the input generator.

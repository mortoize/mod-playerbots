# Native PvE world integration fixture

This is validation tooling for the existing Playerbots module. It adds no AzerothCore module or client addon.
It is an **in-process integration test**: the native `World`, database pools, scripts, maps, `Player` lifecycle
and headless bot login run in the native Google Test executable. No game client, auth/world listener or live
server installation is involved. The module command server is explicitly disabled and checked by the test.

The feature remains in development. A successful fixture initialization, login or role transition is not
an encounter clear, calibrated role capacity, complete dungeon/raid support or performance acceptance.

## Five level 80 actors

Use a fresh actor database for each run. These modes are mutually exclusive.

* `--fresh-actor-databases --controller-rdf-entry normal` or `heroic` exercises the owned
  five-bot controller. Six fresh level 80 actors (Protection warrior, priest and four Frost mages)
  enter the pool. The module checks native locks and selects a tank, healer and three damage
  dealers. The first five candidates without the tank cannot form. A second selection without
  one chosen mage confirms that the spare is eligible. The spare stays online in the world
  without an invite, group, queue or claim while the other five enter the dungeon.
  The manager log must show all six and separate their locations. A negative control
  omits capacity assessments.
  Only the declared profiles and unknown capacity or mechanics assessments receive test
  approval. Explicitly rejected assessments cannot be promoted.
  The native queue chooses a destination from category 261 or 262. The test checks the
  actual dungeon ID against all five lock lists, then checks group identity, map,
  nonzero instance, difficulty and each member's live state. Combat is outside this test.
* `--fresh-actor-databases --mixed-heroic-party` uses five independent heroic requests.
  During the synchronous handler sequence the priest has no AI and a simulated client
  session. The fixture temporarily removes its account from
  the pool list only during the simulated client login callback, then restores it before
  queueing. The manager must discover the healer via CheckLfgQueue and remove the demand
  at proposal time. The fixture answers the healer's actual outbound proposal. The four bots
  use their join and acceptance actions. The test checks the resulting group roles,
  common destination, five arrivals, five returns, AI restoration and logout.
  No external client connects. The two-actor demand test below only checks queue input.

## Activity after admission

The bot-only entry probe waits for fresh location and world samples after arrival.
It checks the statistics interval with a local clock and calls the manager's actual
`PrintStats` in the isolated process. Autologin stays disabled. The mixed probe
instead invokes `PrintActivityStats` while the temporary human priest has no AI.
It does not run an ordinary world tick during that interval.

The runner requires one bounded report in `logs/Playerbots.log` and records its
SHA-256 and line numbers. `lfgTanks`, `lfgHealers` and `lfgDamage` reflect final
headless LFG slots in that dungeon instance. The owner assignment fields require
an independent current run record. For a human healer and four bots the LFG values
are 1/0/3 and four owner assignments are unknown. Neither set grants control.
Raid locations have no LFG slot counts. These checks do not measure actual elapsed
time between successive production reports.

## Mixed heroic queue input

Use `--fresh-actor-databases --mixed-heroic-demand` with the standard prepared fixture and
build arguments. The runner equips the level 80 priest and mage from the original catalogue
and checks their native average item levels and heroic Utgarde Keep lock entries. It temporarily
marks the priest session as a human client and supplies a healer request through the native
handler. The test copies the resulting category into the demand cache. The mage must queue
as damage through the bot action and world thread. Both selections must retain category 262.
After both leave, the request must no longer attract another applicant. The runner records the
item levels, shared map and queue category under `native_mixed_heroic`. No client connects.
This measures queue submission only. It supplies neither a match nor an instance transfer.

## Reading an interrupted hall attempt

For `--controller-rdf-owned-prince`, `hall_observations` correlates each drake or handler
contact with a positive overkill packet from a party member in the tank view. It checks the
source GUID, recipient, time and instance identity. On loss of a combat reference,
the fixture flushes both packet streams and checks whether the original creature
is still present, dead and at zero health. A matching `native_death_ms` is the time
of observation, independent of any killing blow. A missing creature, evade or lost
contact alone cannot prove death. Missing lethal hits stay unknown. A truncated
final line is ignored. The SHA-256 values cover the entire input files. Contact-to-hit elapsed
time includes projectile travel. Even a complete set of observed kills leaves the native test
verdict and the original encounter objective unchanged.

The prepared database can take several minutes to initialize on a cold disk. The runner waits
up to 600 seconds for a successful socket query and records `mysql_ready_ms`. The gameplay
timer starts separately.

## Controller-owned opening probe

The --controller-rdf-owned-opening option is an opt-in UK normal opening probe.
Use a fresh actor namespace. It is separate from route-only, supplied engagement, corpse, wipe and
supplied completion modes; their injections are not combined with this probe.

The native controller admits the five level68 actors through the original UK-only normal RDF locks.
After arrival, explicit precombat fixture inputs prepare the same warrior/priest/three-Frost-mage
cohort at80, with original learned talents and item presets. The fixture waits for ordinary native casts
to finish before replacing equipment. Same-spec incremental preparation preserves active strategies
and asserts that the original control epochs and authority witnesses remain current. This is not
production leveling, item acquisition or level80 random-dungeon eligibility acceptance.

Ordinary World and AI updates must supply the owned tank contact spline and original guard fight.
The observer supplies no attack, cast, damage, healing, movement, post-arrival placement, combat/threat
grant or in-combat resource refill. Success requires current readiness, the owned native contact spline,
both original spawn deaths, all five actors alive in their claimed group and native positive damage
from every Frost mage. The first qualified native run passed on the recorded source checkpoint;
see native_owned_uk_original_opening_combat in docs/cooperative-pve-validation.json.

The bounded owned-opening.tsv trace records member readiness, geometry phase, copied forecast
availability, current Frostbolt stages/cast input and actor aura lifetimes. Native test failures are
recorded before nonempty packet validation, so an earlier preparation/ownership failure is reported
directly. A successful opening does not prove production candidate discovery/capacity,
full rotation calibration, profile Ready, a complete dungeon or a raid clear.

## Optional gear comparison on the route to Keleseth

Pass --compare-raid-gear with --controller-rdf-owned-prince and --fresh-actor-databases.
The original level 68 finder entry and post-entry level 80 talents remain the same.
The comparison uses preset key 290 from the module gear catalogue. Its items range from
level 264 to 284. The warrior wears Juggernaut Band (50642) and the Frost mages wear
Ring of Rapid Ascent (50664) instead of rings that require Ashen Verdict reputation.
The warrior leaves the ranged slot empty in both comparisons because the test character lacks gun proficiency.
The fixture still calls the server equipment and item usability checks for each slot.
Read party-inputs.json for the selected preset and the exact slot and input hashes.
Without the comparison flag, the fixture retains the original preset key 200.
Keep the results separate when comparing survival and progress. Neither preset establishes
a minimum gear requirement for real players or a readiness threshold for automatic matchmaking.

## Post-opening forge frontier probe

The optional --controller-rdf-owned-forge-frontier mode includes the same supplied precombat
cohort and owned original guard fight, then observes ordinary World/AI updates for up to90 seconds.
It adds no second engagement. Success requires five living, quiet, still-claimed members and a
five-second stable hold on current native aggro clearance from an original Metalworker or Weaponsmith
while the first forge objective remains pending. All five members must be within six yards of the tank,
with native LOS, alive, stopped and out of combat.

The bounded forge-frontier-party.tsv trace records member positions, nested ground-path failures and
copied owner-map route/task diagnostics, including actual reconstruction from a native cleared opening.
The forge-frontier-npcs.tsv trace records nearby original spawns, live patrol positions, auras and
assistance inputs. These assistance fields are observations, not qualified pull membership:
native assistance also requires centre-to-centre distance without combat reach and native LOS.
Reaching this frontier does not grant another pull, defeat forge trash or complete the route.

## Observing UK workshop combat

Choose one objective per fresh World. Each uses actual normal RDF admission at level 68,
then a prepared level 80 warrior, priest and three Frost mages. The observer starts its clock
after the original entrance guards. Keep the 80 cohort separate from production finder eligibility.

* `--controller-rdf-owned-forge-combat` requires a first-contact original Weaponsmith, actual
  party damage and the death of every engaged original workshop enemy.
* `--controller-rdf-owned-forge-series` requires a second, distinct fight after a second of quiet.
  Two simultaneous enemy deaths count as one fight.
* `--controller-rdf-owned-forge-master` allows 600 seconds for original spawn 125904.
  Both its death and the active DATA_FORGE_1 bit must be present. The bit alone can indicate engagement.

Review `forge-combat.tsv` and the packet evidence together. The route row identifies the current
blocker, any secondary conflict, direct contacts, assistants, patrol projection, support actor and
budget. Goal 8 only moves a trailing support character. It cannot grant an attack. Each combat mode
requires five survivors and zero observer commands. A timeout is a failed objective even when the
whole party is alive. These observations cover neither the other masters nor the full instance.

Guardian samples include reaction, explicit attack command, current spell and owner selection.
An initial threat link alone cannot distinguish proximity, a pet command or a native autocast.
A cleared fight count is diagnostic even if the required first enemy or final objective was missed.

## Selected encounter fixtures

The isolated UK fixture needs the original server spell difficulty row 43667 in addition to the client
DBC. Test both 43667 and 59389 in their actual instance modes. For the heroic Dalronn wave, include
creature 28878, its difficulty template 31183 and model data, then set PLAYERBOTS_NATIVE_UK_PAIR_ADDS_TEST=1.
The extended heroic test requires two native summons, rescue and a change of victim. Its deliberate
combat setup and first boss death do not represent autonomous progression.

Onyxia entry tests form 10 and 25 member raids with real group operations and check admission for every
member. The separate exterior route probe uses an unaffiliated actor and original exterior scene points.
A path result is evidence of geometry only. It cannot certify a portal crossing or an interior pull.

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

`build_foundation.py` produces the paired native build/test receipt without a machine-specific helper.
It requires the original core and Google Test checkouts and an existing local immutable toolchain image.
Supply their exact revisions/ID; the driver checks them before building. `--plan` performs those read-only
input checks and prints the configuration without creating a cache or starting a container.

```sh
python3 scripts/native_pve/build_foundation.py \
  --core /work/core --core-revision <full-core-commit> \
  --gtest /work/dependencies/googletest --gtest-revision <full-gtest-commit> \
  --image sha256:<local-toolchain-image-id> \
  --cache /work/native-cache --evidence /work/evidence
```

The cache is locked exclusively for configuration/build/tests. Its recorded core, dependency, compiler
image and CMake configuration must match on every reuse; an unrecognized existing object tree is refused.
Changed inputs stay dirty across failed builds, including later source reversions. Only module source is
frozen for each run; the single native object tree is reused. The receipt records the exact source manifest,
binary hash, commands and test counts. These foundation tests are not full-world or encounter acceptance.
An existing cache made by the earlier local foundation harness is compatible only when its identity matches.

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

`--uk-bosses-normal` and `--uk-bosses-heroic` extend the probe to Keleseth, the Skarvald/Dalronn pair and
Ingvar in order. The same party and actual instance must survive across encounters. Between fights, native
updates must restore HP to90% for tank/healer or80% for DPS and mana to70% for healer or40% for caster DPS.
No refill, supplied healing/drinking, boss kill or encounter-state write is performed. Each encounter still
uses controlled placement and one tank pull, so this is not autonomous travel/route or full-clear acceptance.
The pair requires both exact native spawns dead; pair/Ingvar completion comes from their original GetData
state, while Keleseth uses native BossAI state. Ingvar's first feign death cannot satisfy final native DONE.
These are implementation probes; consult the exact receipt before treating any case as passed.
Scene placement searches at most16 directions at18yards from the original spawn. All five points must
have native floor heights within4yards of that spawn and static native LOS. After native teleport completion,
every actor must actually be within24yards, within5yards vertically and in native LOS of the loaded boss.
The sampled TSV includes actual actor/boss XYZ, so a wrong level or incomplete arrival cannot masquerade
as a class-combat failure. This placement logic is private fixture setup, not production movement/travel.
TSV observations also include full selected GUID/entry, native boss engagement/victim, generic and
channeled spell targets, and the actual Tomb caster GUID/health for each imprisoned actor. A selection
counter alone cannot identify a creature; an observed cast does not establish landed damage or healing.

`--corpse-route` instead requires actual native ground movement from the real graveyard to the
original entry volume, followed by the same native portal/ACK checks. There is no supplied portal
placement. Explicit issuer grants, a temporary RAM claim hold and other-party AI pauses isolate
the executor. This mode does not implement the production dead-AI recovery issuer. Required route
observations and a positive actual step count are checked by the verifier.

`--corpse-portal` is a separate controlled native integration mode. It requires actual fall death,
release/graveyard worldport and original portal dispatch; changing the native leader binding after
dispatch must block the far ACK. Restoring the original binding permits native original-instance
entry, partial-health resurrection and body retirement. Portal placement, issuer permission and
temporary AI pauses are fixture inputs. This mode does not prove a walking route or autonomous
recovery issuer. The verifier requires the corresponding native observations in the test result.

`--party-corpse-recovery` requires a UK combat option. After Keleseth's actual fight and five-alive aftermath,
the private test supplies one self-inflicted lethal damage input and requires the ordinary World/AI path to
resurrect that bot within60seconds, retaining its party and instance without ghost release. It supplies no
resurrection cast, health/mana refill or acceptance packet. The requested case must emit the native success
property; a binary without this case fails the request. This is a controlled recovery probe, not production
death selection or a full wipe/corpse-run implementation. Inspect the receipt before treating it as passed.

The test-only combat observer records four original combat-log packet types through the core's public
`ServerScript::OnPacketSent` hook, before its socket check. Each `*-packets.tsv` has a completion/truncation
sidecar and one explicitly chosen recipient's visibility stream, capped at16MiB of native payload. This is
not an all-map capture. `combat_packets.py` decodes damage, healing, periodic effects and the melee prefix;
the verifier retains raw/decoded hashes and rejects incomplete captures. Five Python wire-contract checks
cover packed GUIDs, absorb/resist, overheal and malformed packets. Those checks alone establish no native
capture, landed effect or encounter result. Run them with:

```bash
python3 -B -m unittest discover -s scripts/native_pve/tests -p test_combat_packets.py
```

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

`verify_full_world.py --controller-group` isolates durable native group formation under ordinary
World/Player/AI updates. It supplies the composition decision, captures the five actual trained builds,
and uses the native group bridge and module database; no production profile is enabled. The controller
must remain valid through actual group-role convergence and a further readiness sample. It uses the
production shared actor claim scope so ordinary AI waiting guards participate. Fixture teardown removes
only this run's in-memory claims; no durable release ACK is invented, and uncertain durable rows/history
remain for reconciliation. Each run creates an owned four-table database namespace from the original
module SQL while the ordinary full module database handles startup and character identity. This isolates
repeated admission cases without deleting earlier uncertain ownership or weakening the active-group
uniqueness constraint; it does not prove restart reconciliation or native group-ID reuse handling.
This case is exclusive with combat flags
and does not establish automatic proposal collection, travel, routing or full run recovery.

Every current World case also checks the native cleanup observer against its actual group: an existing
group is present; after ordinary native disband its known GUID is absent; a revoked policy or unknown
group identifier cannot become cleanup permission. This observation alone is not DB/restart recovery.

`--controller-group --controller-recovery-receipt /work/evidence/previous-controller/receipt.json` requests
a separate old-boot/group-GUID reuse probe. The supplied receipt must be a successful, stopped, fresh
four-table controller namespace in the **same prepared private fixture**. The driver requires exactly
its one original active binding and preserves the schema and every history row. It does not rewrite lease
expiry. The new native process must emit explicit old-binding recovery and actual group-GUID reuse
properties; a binary without that requested case fails verification. This namespace reuse request is
single-use, since a further newly created run changes the preserved history. Availability of this option
does not establish that the probe has passed: inspect its native result and receipt.


`--controller-group --controller-current-cleanup` exercises the current controller's terminal cleanup
in a fresh private four-table namespace. The native controller first assembles the actual bot party.
The fixture then stops that controller and disbands the native group through the original core API.
`PveCurrentRunRecovery` must use its RAM cleanup context, actual native absence proof, asynchronous
repository release and complete advanced lease generations to retire the exact controller claims.
The test requires its own durable release ACK, zero retained controller runs and all five actors
available to ordinary AI again. It supplies neither a release ACK nor a direct RAM claim release.
A separate fixture party supports the subsequent existing role checks; that party is not another
autonomous proposal. This option is incompatible with old-boot namespace reuse and combat options.
It proves terminal resource cleanup, not autonomous travel, routes or dungeon/raid completion.


Add `--controller-cancel-before-create` to the current-cleanup command to stop the actual controller
at its reservation ACK before it can persist or dispatch the create operation. The fixture requires
revision1, zero confirmed group operations, no native group for any of the five actors and the exact
`NeverDispatched` RAM cleanup context. The ordinary native observer still returns Unknown for its zero
group GUID; the cleanup helper must not call that observer or fabricate an absence proof. It must use
the stopped controller's separate authority, matching DB roster and advanced lease generations to
release the run/claims. This is separate from known-group cleanup, which still requires actual native
Disband and one real native absence observation. Unknown native creation remains deferred. An
unacknowledged reservation has its separate operation-proof cleanup path described below. No client,
production proposal producer or profile activation is involved.


Add `--controller-lost-reservation-ack` to the cancel-before-create command to lose one actual successful
reservation COMMIT acknowledgement in the fixture's additional private four-table pool. Ordinary module
DB connections are unchanged. The native controller must quarantine at RAM revision0 with no confirmed
native operation or group. Its cleanup context copies the expected post-reservation generation from the
original RAM request; capturing it must not acknowledge admission or change the controller's revision.
The helper requires the original durable reservation operation, exact initial Reserved/revision1/event1
snapshot with no confirmed native step, and matching full ownership/generations. It then releases only
those DB/RAM resources. The fixture requires zero native absence probes and the additional
`native_controller_unknown_reservation_cleanup=1` property. It never submits a new proposal or reconstructs
AI authority from database members. Selected native SQL regressions also cover a missing original intent,
a different coherent generation, and an already released cohort with no replayed write.


For the separate-process initial-only case, run a fresh setup with `--controller-group
--controller-cancel-before-create --controller-lost-reservation-ack
--controller-preserve-initial-reservation`, without `--controller-current-cleanup`. It retains one
actual committed reservation at RAM revision0/group0. Only fixture RAM claims are released; no durable
cleanup ACK is supplied. The setup must pass and stop its owned services.

Then use `--controller-group --controller-initial-recovery-receipt /work/setup/receipt.json`. The driver
requires that exact successful fresh namespace in the same prepared private fixture: one initial
run/revision/event, the original canonical reservation event, all five owned generation1 leases and
the exact five receipt actors. It retains all rows and waits for natural90-second expiry. No expiry,
history or schema rewrite is permitted. The native reader must release the old run through journal
proof with zero native absence probes, while the five old actors remain offline; five different fresh
actors then assemble the actual native party. Their temporary fixture claim hold prevents ordinary
RandomBotMgr relocation while they are selected for the old-boot scan; it grants no DB ownership or
native acting permission. Every reused namespace is single-use: subsequent attempts encounter more
than the original initial row and are rejected. This is separate from known-group GUID-reuse recovery.

The group bridge distinguishes a definite pre-core rejection from an unknown native outcome. A
missing leader test exercises the actual native precheck; a selected repository case requires the
controller to release the corresponding intent without inventing a native ACK. The ordinary World
formation/current-cleanup case separately checks the successful Detailed Applied path. A legacy
provider returning no GUID, or an interruption after entering core mutation, remains Unknown.
`NativeNeverDispatched` describes core mutation, including a provider call rejected before that boundary.
These probes establish no automatic proposal collection, complete recovery or content readiness.

The normal/heroic native party corpse-retention cases additionally exercise original Fury of Frostmourne
release prevention, an original Reincarnation request and actual native release/ghost/PvEcorpse creation.
Original item6610 is equipped and damaged through native APIs; blocked/allowed release must preserve its
durability and money, and only allowed release increments the death counter. The fixture supplies enemy
creature lethal damage and cleans its own item/corpse through native APIs. This is a controlled death/release
regression, separate from the World `--party-corpse-recovery` option and from a complete ghost return route.

The normal/heroic native party cases also supply an exterior-map transition after actual native corpse
creation, leaving the original stored instance corpse intact. A current-map GetCorpse lookup is empty;
actual legacy Refresh/Revive must preserve ghost/group/map/resources/money/durability. The supplied
transition does not prove a native worldport, physical corpse route or full wipe recovery. The passive
participant predicate excludes null/ungrouped actors and grants no acting permission.

Two further native cases cast original Resurrection2006 from a human/headless current party member to a
claimed dead bot. The offer and caster mana consumption must be native. Packet-free automatic acceptance
uses the current party offer; native teleport ACK must yield actual partial-HPMP resurrection. Negative
phase/group/packet/Fury/reclaim-delay checks preserve the offer, including real native clock expiry. A
landed offer survives caster death; alive and next-death replay must fail. Original42672 stun lifetime is
updated natively before the supplied cast. This is controlled native recovery, not autonomous caster
selection, a complete fight/wipe route or durable run resume.

Two controlled spirit-healer cases create a real native ghost/corpse and place an original6491 NPC
nearby, using original template/model and sickness15007 data. Native interaction eligibility must hold;
SpiritHealerAction must use the native NPC handler and produce actual sickness/configured durability
loss without repair, money change or party loss. The original35/70 item becomes18/70 at a supplied
25percent native server rate. This verifies NPC interaction/cost, not a real graveyard spawn, external
ghost worldport, physical return route or complete wipe/run resume.

The exterior ghost ground case leaves an actual574 corpse and supplies a571 scene at original portal4745.
Its separately authorized CorpseReturn task must follow a complete native terrain/vmap/mmap path and
arrive through actual Unit spline/server-position updates. LivingRun remains separate. Current death,
group, stored corpse map/XYZ and native owner/issuer identity fence the task; bad/replayed/revoked tasks
fail. Placement/issuer are controlled inputs: this is a physical step, not native worldport/portal entry,
a complete corpse route, an automatic recovery directive or full wipe/run-resume acceptance.

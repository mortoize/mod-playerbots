# Cooperative Playerbots PvE

This feature is under development on `feature/playerbots-cooperative-pve` as one delivery.
The current source is not an autonomous-clear release. No external module or client addon is required.

## Direct player-owned guardian proximity input

The initial proximity observer accepts players and uncharmed direct player-owned creatures,
and copies the owner GUID and recipient kind without granting group/control authority.
Two original Water Elemental510/spell70907 native SummonProperties controls keep the level-80
human mage at native UK entrance metadata and supply a separate guardian position near125894.
The owner has no original-forge candidates; the guardian has 2 normal and 3 heroic native candidates.
The actual main guardian exists while GetPet is null. Player inputs retain zero owner and
player-kind. Unowned NPC recipients remain unsupported.

All 1,014 foundation, twelve native and twelve targeted native sanitizer cases match 1,892 sources.
These are explicit summon/placement controls without a bot cast, following arrival or complete
controlled-unit roster claim. The earlier unexpected World combat remains causally unresolved.
The observer is unconsumed by the run controller and grants no pull, capacity or World acceptance.
See native_uk_owned_guardian_proximity_input in validation JSON.

## Bounded live initial proximity input

ObservePveUkForgeInitialProximity copies all 16 original quiet, living forge sources from the
native map spawn store. Per-source identity rechecks are bounded to eight entries. Returned
values include current source/recipient identity, position, level, health, phase, map context,
native aggro rate/radius, combat distance, reaction and aggressive CanStartAttack candidate.
It is independent of family assistance settings and supports effective radii through 100m.
Missing, ambiguous, phased or active sources and invalid rates are Unknown. No pointer escapes,
synchronous query, forced object-grid load or attack dispatch is introduced.

All 1,014 foundation, ten native and ten targeted native sanitizer cases match 1,892 sources.
Four controls match the copied native initial candidate set; two partial-population controls
remain Unknown. The retained aborted fixture omitted the player's native display: the symbolized
stack enters collision height through native LOS. Only that fixture's geometry was corrected.
The observer requires all originals alive/quiet and does not establish foreign/future/complete-map
coverage, capacity or a pull. It remains unconsumed by the run controller; no new World claim.
See native_uk_bounded_live_initial_proximity_input in validation JSON.

## Native proximity joins remain possible with assistance disabled

Four additional normal/heroic controls deliver native visibility notifications to the original
16 forge NPCs for 60 seconds of simulated 25ms updates. They use an explicitly placed level-80
human warrior with ten-million health and 20,000 base armor; no initial AttackStart, spell or
movement command is supplied. Native CanStartAttack candidates match initial actual entries.
With assistance disabled, the functional run still engaged 3 NPCs in normal and 5 in heroic.
Native rolled levels, initial radii, aggro rate and actual entry times are recorded per case;
positive and disabled cases are not paired identical-level experiments. Existing source NPCs
keep their own AI, spells, paths and stats. The recipient level is explicitly numeric in reports.

All 1,014 foundation, ten native and ten targeted native sanitizer cases match 1,892 sources.
Production code is unchanged in this checkpoint. The six previous grid/assistance controls
remain covered. This is not full-map updating, real World visibility scheduling, a complete
future cohort, party capacity, pull permission or performance acceptance.
See native_uk_proximity_and_assistance_controls in validation JSON.

## Assistance observations require loaded object grids

The positive-radius forge assistance observer now checks native object-grid completeness
before scanning. At most four checks cover the existing <=100m search square. Native terrain
creation alone is insufficient; missing object data returns Unknown without forcing a load.
Configured radius zero remains a known empty result. Two original normal/heroic caller controls
reproduced the omission and now pass, together with the four existing assistance controls.
All 1,014 foundation, six native and six targeted native sanitizer cases match 1,892 sources.
The preceding World proof remains bound to its preceding manifest. This unconsumed observer
change does not grant a pull or establish a timed future cohort or complete map population.
See native_uk_forge_assistance_loaded_object_grid_guard in validation JSON.

## Coordinate casts use the owned-run waiting policy

AllowLocationSpell now consults AllowPveRunWaitingSpell before the reservation fast path.
Six native normal/heroic five/ten/twenty-five actor controls reproduced the old permission
bypass for original Blizzard, Rain of Fire and Hurricane metadata. They now reject those
permissions while retaining unclaimed and existing-combat controls. No cast was supplied
in those six checks. Shared-engine controls also preserve caster-only preparation and valid
manual authorization, and reject positive teleport through the raw location entry point.

All 1,014 foundation, 29 native, 29 targeted native sanitizer and 134 targeted runtime sanitizer
cases pass. The native set includes 23 existing area/channel regressions. A fresh World run
also passes the owned entrance fight and cohesive hold before the forge. All proofs match
1,892 sources. In-combat area footprints, chain spells, the next forge pull and the complete
feature remain open; the earlier unexpected combat has no established causal diagnosis.
See owned_waiting_location_spell_policy in validation JSON.

## Owned-instance direct NPC combat-start guard

The old combat early return admitted AttackAction and direct hostile spells against a quiet,
living NPC merely because the held actor was already in combat. Six native defense controls
cover five, ten and twenty-five actors in normal and heroic modes. They reproduced the bug
without attacking or casting on the probe. An earlier failed fixture wrongly assumed that a
melee command immediately enters combat; the actual bug receipt uses explicit native contact
with the already permitted enemy and remains separate from that fixture failure.

For held actors in an instance, AttackAction and negative explicit-unit spells with no area
effect or chaining now require actual native self-threat or current owned-party combat when
targeting a living, uncontrolled NPC. Self-defense covers control and arrival transitions.
Authorized manual and emergency commands, support, area and chain spells, players, pets,
corpses and outdoor policies retain their existing scope. Full offensive area footprints,
guardian commands, target selection and tactical movement remain open work.

All 1,014 foundation, 75 native, six targeted native sanitizer and 133 targeted runtime sanitizer
tests pass. A fresh World run also passes: the controller enters through RDF, the explicitly
prepared level-80 warrior, priest and three Frost mages defeat the original entrance guards,
and all five hold together before the forge. All proofs match 1,892 source files. The World
test still uses level-68 admission followed by explicit level-80 preparation and makes no
next-forge-pull, full-clear, general capacity, automatic-start, whole-core sanitizer or
performance claim. It does not establish the cause of the earlier unexpected combat.
See owned_instance_direct_npc_combat_target_guard in validation JSON.

## Bounded live initial-assistance input

ObservePveUkForgeInitialAssistance copies current native eligible helpers for quiet original
forge caller/recipient onmap574normal/heroic. The instanceowner-thread visitor bounds256objects/
16candidates, uses native phase/CanAssist/center-distance/LOS and copies source/target identities,
positions, phase, callerHP/level and actualradius/delay/period/extraFlags. No pointers escape.
OriginalDB/spawn/difficulty/AI/script/control/vehicle/health/position/unique-spawn checks reject
unsupported or ambiguous sources. Radius0is knownempty; invalid config or incomplete scan unknown.

All4native positive/disabled controls match the actual currentcandidate set. Invalidphase/radius/
delay/period reject andrestore. A real duplicate originalspawn rejects; after nativecleanup
observation worksagain. HP/mana/armor/all16attacktimers unchanged; active caller rejects.
1,014foundation/4native/4targeted nativeSAN pass on identical1,892sources. NewobserverCPP is
explicitly instrumented. Existing productCPP/header/SQL unchanged from7dc;2newfiles/native test only.

This observes current hypothetical call eligibility. Private alreadycalled/pendingevents,
timed patrol/chase/directaggro, future stability, capacity and exact encounter remain open.
The API is not wired into planner/pull authority. No new World/performance/wholecoreSAN claim.
See native_uk_bounded_live_initial_assistance_input in validation JSON.

## Original forge delayed/periodic assistance control

One original Metalworker125894 receives supplied initial aggro. Native eligibility/center
distance/LOS yields initial125908; actual native delayedGUIDcallback recruits it at2seconds.
Periodic search later recruits125906at11seconds. Both normal/heroic controls observe3engaged
sources. With only assistance radius changed10to0, both controls retain just the initialNPC,
zero candidates/recruits. No additional NPC attack/cast/motion/timer command is supplied.

The scene supplies a HumanWarriorlevelmin80/caster,10MHP/20karmor/position+1, native default
delay2000/period3000 and4original patrol paths.16forgeNPCs and Player advance60seconds of
simulated updates; this is not fullWorld/allmapNPCticks/directaggro/futurecohort/capacity.
All other registered sceneNPC states are checked for outsideforge engagement.

1,014foundation/4native/4targeted nativeSAN pass on identical1,890sources. Product unchanged
frombeab27f; only native test file changes. Bounded live input and timed movement/directaggro
coverage, capacity and own forgepull remain open. No new World/performance/oldcombat fix claim.
See native_original_forge_delayed_periodic_assistance_and_disabled_controls in validation JSON.

## Original four-Weaponsmith patrol control

All4original Weaponsmiths125906..909/24080 now perform complete native waypoint loops in
normal/heroic controls. The private fixture loads their original4addons/24nodes and verifies
no addon-spline/smooth/event/formation/templateaddon/event/pool relation for this subset.
All24native navmesh edges are NORMAL;100referencepoints bound observed actualpositions.
No NPC movement/relocation/aggro/cast/timer command is supplied.

The first3paths each have2original15second delays; native pauses measure14,975ms with25ms
updates. The fourth has no delay. Actual native homes change. Both modes complete all4loops
within56,350ms of simulated movement updates, with5,109linear samples. This is not walltime
or a complete World/AI tick or future-layout/motion guarantee.

The first failed control wrongly expected zero delays; the original6delayednodes and failed
receipt are preserved. Three-patrol1014/6native/6SAN controls, including following Sunder/Cleave
regressions, precede fourth-source extension. Current1,014foundation/2native/2nativeSAN pass on
identical1,890sources; only the native test file differs from8a8. Product code is unchanged.
Actual delayed/periodic assistance, exact encounter coverage, capacity and own forgepull remain
open. See native_original_four_weaponsmith_patrols_and_navmesh_edges in validation JSON.

## Shared-window all-source quiescent boundary

The shared Metalworker entry now requires every supplied source to have no pending native
spell in any of4slots. A25ms stagger of original second-NPC initial aggro exposed that the
previous API accepted the quiet NPC while its shared source was still completing Sunder.
Both native modes reproduce the missing gate; both pass after the bounded all-source check.
The control still reaches5stacks and recaptures multiple quiescent windows without NPC
cast/timer/stat changes. This is not a measured damage-underprediction or old World-combat fix.

1,014foundation,2affected native and2affected native sanitizer cases pass on identical1,890sources.
Compared with c22, source changes are exactly the shared-entry gate, its header comment and
shared-Sunder native helper. Removing those restores byte identity. Prior c22full63native/
133runtime proofs retain historical scope; no new whole-suite, World/performance or pull claim.
See native_uk_shared_window_all_source_pending_fence in validation JSON.

## Conditional joint forge windows

Weaponsmith window observes current original primary physical stages, Cleave AoE/chain and
zero-bonus Concussion. Cleave/Concussion consume a single white-swing slot rather than adding
three independent attacks. The bounded two-type allocation matches15,000 exhaustive references.
Reset-only weighted nominal work remains separate from the parry-floor upper envelope.

Original stun/disarm reduction observers bound native mechanic/dispel arithmetic before DR.
Supplied original reduction auras produce actual4second stun and2.5second disarm on native AI
casts. New scheduled-control budgets retain conservative original5second durations; this is
not complete existing-control, cast/rotation or party DPS/HPS capacity.

Metalworker cohort window sums shared source Sunder opportunities for one stack/armor envelope,
while retaining each NPC's own physical/fire work. Original single-source API remains strict.
Active native spell slots reject. Tests now assert that transition and recapture after native
cleanup, across multiple actual stack states through5, without mutating NPC casts or timers.
Initial rejected native/sanitizer runs and the measured15572/59608 diagnostic are preserved.

1,014foundation,63native,4targeted native sanitizer and133targeted runtime sanitizer cases pass
on identical1,890C++/header/SQLsources. This remains conditional fixed-modifier input: no complete
patrol/assistance cohort, secondary Cleave geometry, future modifier/active CC stability,
planner integration or own next forge pull. No new World/performance or full-core sanitizer claim.
See native_uk_conditional_joint_forge_windows_and_control_durations in validation JSON.

## Conditional shared-Sunder cohort potential

ObservePveUkSunderArmorCohortPotential accepts at most16unique original current source GUID/spawn/
per-stack inputs on the same map/phase/sharedspell. Without aura it selects the most negative
possible new-source coefficient. With aura it requires that original owner and remainingduration
covering the requested<=120second horizon; otherwise unknown. It reuses unchanged legacy armor
alternatives at fixed current other targetstats. No source pointers escape the map owner.

Original normal/heroic twoNPC controls verify initial strongestsource and currentowner alternatives
against actual native shared stack/armor changes. Empty/duplicate/oversized/phase0/foreignowner/
beyond-duration requests reject. Initial HP/mana/armor/bothNPCattacktimers remain unchanged.
The legacy single-caster CPP body and its strict foreign-source contract remain unchanged.

1,013foundation,61native and2targeted native sanitizer cases pass on identical1,888sources.
Othermodifier stability, complete moving assistance cohort, workload/CC capacity and planner/own
forge execution remain open. No new World/runtime/performance or pull authority.
See native_uk_shared_sunder_conditional_cohort_potential in cooperative-pve-validation.json.

## Original two-caster shared Sunder control

Two original24078 spawns125894/125895 execute their own normal/heroic SmartAI on one native warrior.
Original15572/59608 custom rows4194304=CU_SINGLE_AURA_STACK are now loaded in the owned private
fixture. The native refresh lookup ignores the new casterGUID and keeps the original aura identity.

Both35s controls observe one sameSpell aura, stack progression/max5, stable original aura caster,
that caster's native per-stack amount and actual target armor. Both original casters executeSunder
at least twice. Existing owner potential matches armor; foreign single-caster potential still rejects.
Initial targetposition/level/HP/armor and2aggros are explicit inputs; no NPCcast/stack/hit outcome.

A private SQL preparation column typo(entry vs original spell_id) failed before native execution;
the failure remains, then preparation was corrected. Product CPP/header/SQL remain unchanged.

1,013foundation,61native and2targeted native sanitizer cases pass on identical1,888sources.
Prior World/runtime/performance evidence keeps its historical scope with the one nonexecuted native
test file difference. Conditional cohort potential, full workload, future modifiers, exact moving
assistance cohort and owned forge fight remain open. No planner/pull authority.
See native_original_two_metalworkers_shared_sunder_aura in cooperative-pve-validation.json.

## Original Cleave chain and AoE launch stage

A distinct current physical chain stage preserves native all-AoE, NPC-only AoE and chain-factor1
float-to-int32 steps, after Done/Taken and before target armor/critical. The observer qualifies
original42724 Generic physicalMELEE chain2/damageMultiplier1/singleweaponPercent/noSHARE_DAMAGE,
recaptures current Taken and bounds both aura sets and every signed conversion.

588small/2^24-border reference calculations cover zero/reduction/unit/amplification and invalid
ranges/conversions. Two new35s originalAI controls add primary original31213/32233AoE auras plus
frontsecondary/rear/far native players. Actual secondary selections and damage, allowed targets
including misses, rear/far untouched state and current observer nonmutation all pass. No NPCcast,
hit/damage/selection result is supplied. RawINTMINAoE modifier rejects/restores before the fight.

The first BUS exposed uninitialized controlplayer class; native GetMissPercentageFromDefence
indexedUINTMAX. A second SEGV exposed missing4actor map cleanup registration. Both native and
targeted-ASan failures remain with symbolized stacks; fixture HumanWarrior initialization and
existing_supportPlayers registration fix them. Product AoE arithmetic was unchanged by these fixes.

1,013foundation,59native,2targeted native sanitizer and132targeted runtime sanitizer cases pass
on identical1,888sources. No new World/performance/planner/pull authority. CC capacity, future
modifiers, shared multi-caster Sunder and exact moving assistance cohort remain open.
See native_uk_weaponsmith_cleave_chain_aoe_stage_and_selection in cooperative-pve-validation.json.

## Original Concussion zero fixed-bonus weapon stage

The new separately qualified original22427 path follows native EffectWeaponDmg: physical mainhand
stored integer roll, nonphysical factor1, zero fixed/spell bonus and final100percent float/truncation.
It does not fabricate percent metadata. The generic range type is PveNpcWeaponStageRange; the
legacy name remains a source-compatible alias. Existing percent results remain unchanged.

Current source shape and raw range are recaptured before shared Done/Taken stages. New exhaustive
44roll small/float-boundary/negative/reversed/unsafe-conversion controls pass. Actual original35s
normal/heroic SmartAI fights now compare each successful Cleave/Concussion precritical amount and
isolatedHP with current Done/Taken/Armor/Critical stages, preserving HP/mana/attacktimer.

1,012foundation,57native,2targeted native sanitizer and131targeted runtime sanitizer cases pass
on identical1,888sources. Current tested targets have no extra AoE avoidance. Cleave chain/AoE
selection and reductions, CC capacity impact, future modifiers, exact moving assistance cohort
and owned forge execution remain open. No new World/performance/planner/pull authority.
See native_uk_weaponsmith_zero_bonus_weapon_damage_stages in cooperative-pve-validation.json.

## Original Weaponsmith AI and current event inputs

ObservePveUkWeaponsmithCombatEvents qualifies the current original unowned24080 map574 SmartAI:
exactly three repeating victim casts42724/22427/6713 and neutral50percent AGGRO talk group0.
Source identity, phase/difficulty, row shape and uniqueness remain bounded; unsupported shapes
return unknown. The existing general observer remains strict and shares only its private row parser.

Two35second original normal/heroic controls execute actual SmartAI casts, isolated Cleave/Concussion
HP loss, native5000ms stun/disarm, expiry and restored weapon use. The initial aggro and native
warrior target position/level/HP/proficiency/original sword25 are explicit inputs. NPC casts, hit,
damage and CC outcomes are not supplied. These are native NPC controls, not owned party combat.

1,011foundation,57native and2targeted native sanitizer cases pass on identical1,888sources.
No new World/runtime/performance run or planner use. Weapon-damage stages, CC capacity impact,
moving assistance cohort and the next owned forge fight remain open.
See native_uk_weaponsmith_original_smartai_events_stun_disarm in cooperative-pve-validation.json.

## Native Generic fire critical window

The conditional Metalworker window now includes bounded native fire Done/Taken critical chance,
current clamped chance, native critical per-proc bonus and critical-inclusive/reset-only weighted
stage windows. Unowned NPC Done returns-100 before player spellmods; target modifiers may still
raise Taken. Generic-family/no-caster-override/bonus gates, bounded crit aura budgets, nonnegative
finite resilience reduction and signed critical arithmetic preflight keep the native calls read-only.

Two new original NPC controls supply original22959target aura amount200. NativeDone-100/Taken100
produces actual critical300HP/proc, or118HP/proc with ShieldWall:79+integer(79/2). No NPC cast,
crit result or damage is supplied. RawINTMIN modifier rejects/restores before the fight; explicit
HP/mana/attacktimer checks qualify observation nonmutation.

The initial2case RED exposed an old fixture metric: native target.damage200/79 precedes critical,
while actual HP is300/118. Only the old equality failed; the new model/critical flag already agreed.
Field PreCriticalDamage now preserves rawTaken checks and actualHP/native-critical comparison.
The RED and diagnostics remain, rather than relabeling a failed receipt.

1,011foundation,55native and2targeted native sanitizer cases pass on identical1,888sources.
Prior World/runtime/performance evidence keeps historical scope. Future modifier lifetimes,
Weaponsmith, exact cohort, full workload/capacity and planner/pull integration remain open.
See native_uk_metalworker_fire_critical_window in cooperative-pve-validation.json.

## Conditional original Metalworker physical/fire window

The native own-Enrage, Sunder armor, repeated Sunder and one-effect Fiery source inputs now feed one
fixed-modifier continuous-engagement0..120s window. It reports white/Sunder/proc opportunities,
maximum stacks and conditional minimum armor. Native parry-floor upper counts remain separate from
reset-only cadence. Original melee-class Sunder also reaches the native non-damage HIT proc path;
the generic one-effect own-aura handler casts its configured fire spell once for that event.

Qualified weapon maximum/current Done/Taken factors, future conditional armor and existing checked
physical critical/crushing arithmetic form a conditional physical stage envelope. Reset-only
current-critical-upper weighting is separate and unavailable for unsupported crushing branches.
Fire uses current noncritical Done/Taken stages only. These are not probabilities, future aura
lifetime proofs, fire critical/resist/absorb/finalHP envelopes or complete encounter capacity.

Ten original normal/heroic base/Enrage/Sunder/scaledSunder/ShieldWall variants compare actual ownNPC
physical HP loss and isolated Fire HP against these conditional stage envelopes.0/60s and invalid
phase/horizon controls remain. No NPC cast is supplied. The initial60s example has9Sunder casts,
151parry-floor white/160proc upper opportunities versus40reset-only white/49proc alternatives.

1,011foundation,53native and4targeted native sanitizer cases pass on identical1,888sources.
Existing product sources are unchanged;2new internal files have no planner caller. Earlier World,
runtime/performance evidence retains historical scope. Fire critical/future modifier lifetimes,
Weaponsmith, exact cohort, full workload/capacity and owned next pull remain open.
See native_uk_metalworker_conditional_physical_fire_window in cooperative-pve-validation.json.

## Conditional original Sunder armor alternatives

A separate internal read-only component accepts current original normal/heroic Metalworker Sunder
and one same-map living player. Own aura/application/stack/amount and current armor are qualified.
It replaces only the own Sunder contribution at fixed other current stats for0..5stack alternatives.
Player.UpdateArmor float order, ordered bounded dynamic stat terms, old-effect removal/new-effect
addition, signed truncation and Object.SetStatInt32Value negative-to-zero clamp are preserved.

Four original SmartAI cases independently build actual0..5stacks. Existing plain20k cases remain;
two new cases supply AGI123,flat250.25,basePct1.13,totalPct1.17. Every initial alternative matches
each later actual armor, with24native mitigation references per case. Scaled cases additionally
verify actual native0armor from an explicitly supplied100base clamp fixture and restore it afterward.
The observer spends no player HP/mana/armor; phase0 rejects.

1,011foundation,53native and2targeted native sanitizer cases pass on identical1,886sources.
Existing product sources are unchanged;2new internal files have no planner caller. Earlier World,
runtime/performance/cache proofs retain historical scope. Other-stat lifetimes, future cast/stack
eligibility/opportunities, proc composition, complete mitigation/workload/capacity and pull remain open.
See native_uk_sunder_conditional_armor_by_stacks in cooperative-pve-validation.json.

## Native weapon cache, recalculation and Metalworker expiry support

Ordinary native non-normalized/addTotalPct white swings read stored MIN/MAXDAMAGE. Native positive
haste removal can leave field1999.9998779/base1999 while cached damage precedes that change. A separate
read-only observation now carries stored endpoints and recalculated current/pre-total-percent stages.
The old input remains strict. Its numeric/preflight/calculation prefix is byte-identical after extraction;
the wrapper still requires equality, with no change to previously accepted/rejected native inputs.

The qualified Metalworker component uses both stages and the actual reconstructed base, requiring
the simulated positive-haste base to match it. Stored and recalculated Enrage ranges remain distinct;
the maximum covers both. Original source/effect/aura/identity/phase gates remain. No NPC field, aura,
stat, attack timer or AI command is changed by either product observer.

All eight original forge variants compare actual post-haste states, unchanged HP/mana/attacktimer,
an explicit stored127.75/native white roll127 reference and a supplied postfight native own-aura
reference matching base1999/reset1537. A shortened1ms fixture aura expires through native Unit.Update25;
both observation and potential remain available after actual expiry. The test shortens duration;
it does not wait a full original aura lifetime. Old REDs and actual drift diagnostics remain preserved.

1,011foundation,51native and4targeted native sanitizer cases pass on identical1,884sources. Instrumented
units are NPC combat input, attack interval, Metalworker potential and the native test. The prior
post-haste limit is addressed only for this qualified current input/conditional alternative. Generic
future lifetimes, Sunder/proc/target-window composition, full NPC workload, cohort and pull remain open.
No new World/runtime/performance run or planner integration is claimed.
See native_cached_recomputed_mainhand_and_enrage_expiry in cooperative-pve-validation.json.

## Conditional original Metalworker own-Enrage alternative

A separate internal component accepts only the current original unowned SmartAI Metalworker,
its qualified own permanent43929->43928 source and optional own8599. Exact aura/application identity,
uniqueness, effect metadata, current native damage/cadence and unclamped nondisarmed mainhand inputs
qualify a fixed-snapshot full-time own-Enrage weapon/cadence alternative. Both original normal/heroic
SmartAI controls exactly match the earlier alternative after actual Enrage, without applying it twice.

Five source negatives cover absent/foreign/finite Fiery, unrelated own aura and foreign Enrage.
The additional restoration control exposed native positive-haste float apply/remove: field2000
becomes1999.9998779296875, GetAttackTime truncates1999 and cached damage still precedes that removal.
The four-case RED and one-case actual diagnostic remain recorded. Product rejection is retained.
Only the explicitly artificial post-fight fixture is restored with SetAttackTime/UpdateDamagePhysical.
Natural post-haste cached/reconstructed-base support remains OPEN before full production integration.

1,011foundation,51native and51native cases with focused instrumentation pass on identical1,884sources.
Instrumented units are the new component, current NPC combat input, attack interval and native test.
Existing product CPP/headers are unchanged;2new internal files have no planner caller. Earlier World,
runtime and performance evidence keeps historical scope. This is not a cast schedule, target/Sunder/
proc/parry/cohort/full workload/capacity or pull-permission proof.
See native_uk_metalworker_enrage_weapon_alternative in cooperative-pve-validation.json.

## Current native mainhand weapon input

A separate read-only input calls pinned Creature.CalculateMinMaxDamage for mainhand, non-normalized,
damageIndex0 with and without TOTAL_PCT. Both native calculations retain disarm/clamp/swap; the
omitted-percent result is not an invertible baseline or a future modifier/lifetime projection.
The current recalculation must match native MIN/MAXDAMAGE fields. Finite scalar inputs, signed AP
addition and native interval conversions are checked before entering native arithmetic.

Eight original normal/heroic Fiery/Sunder/Enrage/ShieldWall variants compare native outputs and
unchanged HP/mana/attack timer/damage fields. Actual SmartAI8599 verifies casterLevel+9physical
percent and30haste, reset2000->1538ms, with current fire200 unchanged. Invalid numeric and stale
field controls reject. The initial missing sixth Creature argument is retained as a compile RED;
explicit damageIndex0 corrects the native interface call.

1,011foundation,51native and51selected native sanitizer tests pass on identical current1,882sources.
Existing product CPP/header are byte-identical after stripping the additive API/include. It has no
production caller. Previous World/runtime/performance evidence retains historical source scope.
Future Enrage/Sunder/proc composition, Weaponsmith, exact cohort and next owned pull remain open.
See native_current_mainhand_weapon_input in cooperative-pve-validation.json.

## Current Metalworker base event metadata

A separate native UK Metalworker input covers exactly three current base SmartAI events: repeated
victim Sunder, one-shot health/self Enrage and its validated zero-parameter linked Talk row. The
existing general scheduled-cast observer remains strict. Its per-row validation/timing/input body
was moved to a shared helper; whitespace-normalized equality and parent duplicate rejection are
verified. Current 2s/7s Sunder metadata gives five opportunities as a fixed-snapshot 30s upper bound.
Real normal/heroic Enrage controls verify the native runOnce state after actual8599.

The heroic RED used the raw difficulty stat-template AIName; original31661 leaves it empty. Native
Creature.GetAIName and AI selection use base24078, so the observer now uses that native getter.
Both failed cases and the corrected four-case smoke remain recorded. Health thresholds use native
uint32(GetHealthPct()) and inclusive bounds. This is base event metadata, not complete NPC workload,
condition/phase execution, future Enrage damage/haste, encounter readiness or permission.

1,011foundation,51native,51selected native sanitizer and the fresh own-opening/frontier World case
pass on identical current1,882sources. The World case exercises old guard scheduling after helper
extraction; it does not pull the forge group. Earlier runtime/cleanup/corpse/performance proofs keep
their historical scope. Wholefeature and the earlier unexpected frontiercombat remain unresolved.
See native_current_uk_metalworker_base_events in cooperative-pve-validation.json.

## Current simple proc aura and merged native rule input

A separate read-only input copies a canonical unownedNPC's single-effect permanent,uncharged,
unstacked self-cast proc aura and actual mergedSpellProcEntry. It bounds appliedauras, checks current
owner/application/effectmask and rejects periodic/source/trigger-script bindings. Native flags,masks,
chance,PPM,configuredcooldown and the spell triggered-proc attribute are copied without entering RNG,
casts or state changes. This is configured source/rule data, not effective event eligibility, live
cooldown, futurecount,durable aura identity/fullcoverage or capacity/cast permission.

Eight original Fiery/Sunder/Enrage/ShieldWall variants compare every native rule field and unchanged
casterHP/mana/attacktimer/charges; zero/wrongID,absent,foreigncaster and finite-lifetime sources are
rejected. Postfight source changes are explicit negativefixture inputs. 1,011foundation,51native and
51selected native sanitizer cases pass on identical current1,882sources. Existing production header
and function bodies are byte-identical after removing the new additions; runplanner has no caller.
PriorWorld/runtime/performance proofs retain their historical source scope. Wholefeature, future
modifier expiry/proc composition and the earlier unexpected frontiercombat remain unresolved.
See native_current_simple_proc_aura_input in cooperative-pve-validation.json.

## Original SmartAI Sunder changes actual current player armor

Two original Metalworker125895 normal/heroic cases let native15572/59608casts produce every actual
0..5stack state. A supplied20knativebasearmor/AGI0/pct1player reaches15860normal70or12500heroicarmor.
At each state,four current damage amounts match Unit.CalcArmorReducedDamage:24references percase.
Existing Fire-stage actualHP and aura-removal negative controls remain active in the longer fight.
No NPCcast/timer/hit/stacks/damage is supplied. Targetstats/health/position/level and initialaggro are
explicit inputs; this is not futurearmor/throughput/capacity or autonomousforgepull acceptance.

1,011foundation,51native and51selected native sanitizer cases pass on current1,882sources. Production
code is unchanged. Prior5f67c5cWorld/runtime proofs differ only in their unexecuted NativeEncounter
testfile and are not relabeled new exact-all-source reruns. New51suites reexecute currentnativecases.
FutureSunder/Enrage/proc opportunity composition, Weaponsmith controls and exactassistance/patrol
membership remain open, as do earlier unexpected frontiercombat and fullfeature acceptance.
See native_original_sunder_current_player_armor_controls in cooperative-pve-validation.json.

## Main Guardian follow uses native control instead of returning early

Common PlayerbotAI.PetFollow now reads Unit.GetGuardianPet, covering the real main water elemental
which Player.GetPet does not return. Existing stop/MoveFollow/charm cleanup is retained, and actual
Pet queued-cast cleanup remains conditional on ToPet. An original70907->510control supplies queued
stay/attack/forced-spell inputs; allnine native command/FOLLOW-generator assertions fail before the
fix and pass after it. Defensive stance and exact authority/epoch remain. This is a main-guardian
command proof, not actual arrival, secondary summons or fullpetstats/capacity.

1,011foundation,49native,130selected model/AI sanitizer,49selected native sanitizer and the World
own-opening/frontier case pass on exactly the same1,882C++/header/SQLsources. Runtime sanitizer now
also instruments touched PlayerbotAI. The original safe-stance case remains through a shared setup
helper. Earlier unexpected frontier pet combat remains unresolved; no newforgepull/fullclear,
cleanup/corpse/performance or whole-feature acceptance is added.
See native_main_guardian_follow_command in cooperative-pve-validation.json.

## Existing safe pet stance remains executable during an owned wait

The owned alive/out-of-combat hold now admits the actual existing SetPetStanceAction only for
configured passive0/defensive1. Attack, aggressive2/invalid stance, same-name impostor and dead actor
remain held. A native original70907->510Guardian starts aggressive, is absent from Player.GetPet,
and actually changes native/charm reaction through the existing botcommand without losing ownership.
Its explicit isolated summon is not a botcast/cooldown/lifetime/fullpetstats/capacity proof.

1,011foundation,48native,130selected model/AI sanitizer,48selected native sanitizer and one213.423s
World repetition pass. Foundation/native/nativeSAN/World match current1,882sources. The130-case
proof differs only in the unexecuted native test fixture. CurrentWorld clears original2guards in15.810s
and reaches a cohesive quiet hold before originalWeaponsmith125907; no newforgepull or fullclear.
Earlier unexpected guardian combat remains unresolved, not relabeled fixed. Guardian follow,
fullpet control, cleanup/corpse/performance and whole-feature acceptance remain open.
See native_owned_waiting_safe_guardian_stance in cooperative-pve-validation.json.

## Current fire bonus stage and read-only frontier pet diagnostics

A separate FIRE bonus-stage type reuses the native Done/Taken observer without substituting physical
armor or critical stages. Original Metalworker Enrage preserves the current 200 fire bonus; supplied
original Shield Wall gives 79 per hit and 237 actual HP loss for three hits, including native floating
percent/truncation. This is not a proc-opportunity, hit/crit/resist/absorb, lifetime or capacity proof and
is not wired to the run planner.

1,010 foundation, 47 native, 129 selected sanitizer model/AI and 47 selected native sanitizer cases pass.
Two detailed World repetitions pass in 300.281s and 210.441s. Foundation/World match current 1,882 source
files; the three selected adapter suites differ only in their unexecuted World test diagnostic file.
A retained earlier World failure had guardian combat before actor5/Metalworker125894 combat. Both new
read-only owner/victim/react/target/threat traces are quiet; the earlier cause remains unresolved.
These passes do not constitute a pet behavior fix or stable next-pull acceptance. Native47 does not
mean full-core sanitizer coverage. Cleanup/corpse/performance proofs remain historical.
See native_current_fire_bonus_stage_and_frontier_unit_diagnostics in cooperative-pve-validation.json.

## Original Metalworker Fiery Weapon proc controls

Two new normal/heroic cases use original spawn 125895, its native SmartAI and original 43929 addon.
Native aura provenance, processed 43928 outcomes and per-cast before/after HP establish three noncritical
hits and 600 actual HP loss in each mode. Removing the aura stops proc generation while ordinary NPC
damage continues. The original Sunder cast is also observed. No NPC spell, attack timer, hit/crit result
or damage amount is supplied. Placement, initial aggro, target level/maximum health and the aura-removal
negative control are explicit fixture inputs; this is not an autonomous pull or capacity proof.

The isolated fixture now imports 12 original SmartAI rows, two original text rows and seven original
Metalworker addon rows. Native text/addon loaders preserve the original source dependencies rather
than dropping a Talk row or manually granting the proc aura. Both dependency RED receipts are retained.

1,010 foundation, 43 native and 43 selected native sanitizer cases pass on the same 1,882 C++/header/SQL files.
Only the native test file differs from 803f3ff; prior gameplay/model/component proofs retain that known
unexecuted-file difference and are not relabeled current reruns. Production C++/headers/SQL are unchanged.
Fire-stage/forecast integration, other modifiers, the remaining forge AI and new pull membership stay open.
See native_original_metalworker_fiery_weapon_controls in cooperative-pve-validation.json.

## Owned normal UK opening and cohesive forge-frontier continuation

The same prepared warrior/priest/three-Frost cohort now defeats the two original normal entry guards and
continues with ordinary World/AI updates to original Weaponsmith125906/24080 clearance. All five remain
alive, stopped, out of combat, within6yd of the tank and nativeLOS for five seconds; the final maximum
distance is0.997yd. The opening fight took13.934s against the initial38.020s estimate. No new forge pull
or full dungeon/heroic/raid clear is claimed. Native68admission and supplied precombat80build/item inputs
remain explicit fixture inputs.

Failed long native stair segments receive bounded <=1yd ground/climb checks while complete path,
height, LOS and length gates remain. Existing typed DropTarget cleanup can leave combat without releasing
the owned run. A fresh cleared-opening original first-floor forge objective can reconstruct RAM route
progress after old source invalidation; readiness/control fences and old-grant revocation remain.

Seven proofs bind the same1882C++/header/SQL files:1010foundation,129selected sanitizer cases,
41native and41selected native sanitizer cases, plus own opening/frontier206.694s,
native RDF cleanup137.670s and controlled corpse return210.170s. The cleanup scene supplies boss/Finish
state; corpse death is controlled. Private services are stopped. Whole-feature performance, production
candidate capacity/exact coverage, full routes/profiles and original forge NPC combat remain open.
See native_owned_uk_forge_frontier_continuation in cooperative-pve-validation.json.

## Native forge-trash spell and aura references

Two original-data cases extend the native regression to 38, also passing with selected sanitizers; the 1009 foundation cases pass on the same 1882 C++/header/SQL files. Controlled original guard actors are the caster/recipient fixture. They do not execute forge NPC SmartAI or measure weapon damage HP outcomes.

The native effect and aura references prove level-scaled Enrage (the recorded level 70/81 casters produce 79/90 damage percent), melee haste versus the actual attack reset timer, normal/heroic Sunder values with seven applications capped at five and actual armor restoration, weapon-percent Cleave and weapon-damage-plus-stun metadata, and actual five-second stun/disarm states. The initial heroic max 80 assumption and the smoke wrapper count mismatch remain recorded as failures. No actor level was forced to make the check pass.

Production code, SQL and configuration are unchanged from the owned-opening checkpoint. Prior gameplay, model and component measurements are retained with one known unexecuted native test-file difference; they are not relabeled as new exact-all-source runs. Forecast integration, assistance/patrol membership, actual forge NPC combat and the remaining route are still open.

## First native owned UK opening combat

A supplied warrior/priest/three-Frost cohort now performs its own bounded tank approach and ordinary native fight against the original normal UK entry pair. Native admission occurs at68, followed by an explicit precombat fixture build at80; this is not production leveling, level80 RDF eligibility or automatic pregroup admission. Both original guards die, all five actors survive, and all three mages have positive packet-observed damage. The observer supplies no movement, attack, cast, damage, heal, threat grant or in-combat resource refill.

The runtime retains current cohort/capacity/schedule/range/LOS and independent hazard gates. Only the exact intended guard pair is excluded from tank contact-path aggro clearance. Short steps match one-yard native arrival; a complete native corridor selects independently validated steps of at most six yards. The first native path waypoint is validated against the real spline source with tight projection bounds. Native 3D range and LOS replace a false five-yard vertical cohesion cutoff. Original Second Wind metadata and possible healing enter the bounded initial estimate.

Seven exact-current-source proofs cover 1009 foundation, 128 selected model sanitizer, 36 original-native, 36 native sanitizer and three World episodes: own opening, supplied-completion cleanup, and controlled-death native corpse return. Actual opening combat takes 16727ms against an initial 38020ms planning window. These are one encounter/cohort observations, not generic DPS/HPS calibration, autonomous heroic/full dungeon or raid acceptance. All 25 profiles remain Declared. Whole-core sanitizer coverage and full performance acceptance remain open. Historical failed diagnostics and the native reference sources are retained separately.

## Initial current UK party estimate

An explicit warrior tank, priest healer and three actual Frost mage cohort now has a connected initial entry-guard estimate from the same current owner-map observations. Original Frostbolt targets must satisfy observed level, current control, resistance and immunity constraints; missing unsupported inputs stay unknown. Copied ordinary direct spell timing is shared with healer work. The native duration field is not mistaken for proof of summoning.

The bounded kill window combines current minimum target damage with explicit planning margins (80% landing, 3s damage startup), a final/in-flight cast mana reservation and 20% mana floor. Current nominal incoming work is weighted by 1.25, potential healer work by 0.75, and a 20% tank health reserve is retained. The observed finite aura lifetime must cover the window, an additional 5s approach allowance and data age. These are initial planning coefficients requiring real-combat calibration, not exact hit probabilities, effective future HPS or guaranteed survival.

The result feeds initial performance/gear checks only. Independent encounter, safe muster and cooldown gates remain unknown or negative as observed. No full pull readiness, contact approach, automatic candidate start, profile Ready promotion or autonomous clear follows from this partial result.

998 foundation, 117 selected ASan/UBSan, 34 original-native, 34 native sanitizer and one fresh original RDF World case pass with all 1882 current C++/header/SQL sources exact. Six controller cases cover combination, unsupported cohorts, mana/kill bounds, aura expiry, mixed/stale sources, tampering and publication lifetime. Two original normal/heroic observations prove current source collection, not an actual opening fight. The ordinary aura timing regression covers Frostbolt-like and direct-plus-HoT shapes, missing/mismatched facts and actual summon shapes. Earlier compile and two native failures in each mode remain recorded; no assertions or sanitizer checks were disabled. The first World attempt failed before gameplay because its private MySQL startup exceeded180s; same-source sequential retry retains the unchanged deadline and the failed receipt. Original World Finish/boss states are supplied, not autonomous kills. The pinned-core raw SQL field alignment debt and full performance acceptance remain open.

## Current cast-start delay and already committed mana

The same fresh owner-map readiness/healer target observation now includes ordinary current generic/channel occupancy and the upcoming spell's native remaining GCD. Finished and delayed generic slots do not block like an active channel; unsupported while-casting exceptions and occupied zero/invalid timers remain unknown. First-heal/completion arithmetic includes the observed start delay. It never interrupts a cast or resets a GCD.

Prepared native mana which has not yet been paid is reserved before promising new casts, alongside the configured mana floor. Current channel upfront cost is already paid; an unsupported continuing mana drain stays unknown. Pending heal output is not credited. Both the delay and pending mana must be known, and derived source/freshness/publication validation remains mandatory.

991 foundation, 110 selected ASan/UBSan, 32 original-native, 32 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Seven new cases exercise native GCD/actual prepared timers/costs, unknown inputs, bounds, completion/mana edges and derived tampering. Eight original Greater Heal scenes plus an actual original Evocation channel each repeat read-only timer/pool checks 100 times. The initial 989-test/32-native/32-native-sanitizer results are retained. The preliminary 108-model case archive passed all assertions but failed LeakSanitizer for 30005 bytes in 28 allocations from the borrowing core EmergencyCast fixture; switching that test class to the existing owned module fixture fixes actor/session cleanup without disabling checks.

The first World attempt never started a gameplay test because its owned MySQL did not become ready within the unchanged 180s deadline. The failed receipt/log and verified service cleanup are retained; the sequential retry uses the same source, fixture and limits.

This completes current start-slot and unpaid-cost inputs for the existing partial support window. Future target/modifier/script changes, overheal, full HPS/DPS/rotation/calibration and capacity remain incomplete. The earlier pinned-core raw SQL alignment issue remains open; selected sanitizer coverage is not full-core sanitization. Added observer/forecast/publication performance remains pending. Original World Finish/boss states are supplied, not autonomous kills.

## Connected current healer and UK opening support window

Fresh assigned-healer input now accompanies the same owner-map target-heal observation: native learned-rank requirements/school lock, current mana, existing conservative mana-workload cost and ordinary cast/GCD timing. The opening forecast combines current absorb-adjusted noncritical heal potential, affordable timed casts with a 20 percent mana reserve, and the separate nominal incoming window. It records margins before the first heal and at window end; current full-health overheal does not erase potential healing. Victim-only Ringing Slap is not incorrectly applied to the separate healer.

984 foundation, 103 selected ASan/UBSan, 31 original-native, 31 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Eight original normal/heroic map scenes compare actual original Greater Heal 48063 cost/cast-time and combined estimates with supplied base mana 5000, SP1111 and existing tank armor/Shield Wall. Three runtime and five controller cases cover requirements, unsupported drains/timing, completion/mana edges, full-health/absorb, unknown data, tampering and source rebind/replay. The first 983-test archive with four failures is retained; fixture registration and source-origin binding were corrected without weakening checks.

A retained sanitizer failure exposed the pinned core Field::GetData raw SQL alignment through an interposed reference-taking optional constructor. Module timing copies now materialize values before optional assignment; no sanitizer checks were disabled. This does not fix the core raw-field alignment issue, which remains open, and these selected tests are not full-core sanitization. The preliminary World was cancelled and its owned services removed before changing source.

This estimate assumes a free initial casting slot; current actor cast/channel occupancy and remaining global cooldown still need their own start-delay observation before a capacity grant. This is conditional potential under current inputs. It does not model actual overheal/scripts, future modifiers/target changes, interrupts during play, rotation, full HPS/DPS/calibration, survival or party capacity. No Ready/pull or automatic start is granted. New publication still requires fresh facts; equivalent source publication preserves original timestamps and the 500ms limit. Added observer/forecast/publication performance remains pending. Original World completion/boss states are supplied, not autonomous kills.

## Current native critical chance and distinct nominal stage work

Read-only current chance observations now follow separate native white-swing and generic/ordinaryWarrior physical-MELEE spell paths. Checked rating ratios/bonus values, defense sums and bounded aura sums precede native getters. White posture/NO_CRIT/crushing state is explicit; physical spells retain the original unowned-NPC negative done chance and native taken/sitting/CANT_CRIT rules. This chance input is separate from the conditional critical damage multiplier. It does not roll outcomes, cast, deal damage or consume modifiers.

The same current map facts now feed an optional critical-weighted current-reset stage estimate, kept distinct from the existing parry-floor/all-hit critical envelope. Maximum per-hit stages assume every nominal attempt lands. Unknown chance, unsupported crushing or mixed recipient posture keeps this nominal value unavailable; derived values and existing source/identity/phase/freshness/publication checks remain mandatory.

976 foundation, 95 selected ASan/UBSan, 31 original-native, 31 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Five new runtime and three controller cases cover 20 native level/defense references, 100 read-only repetitions, posture/native spell distinctions, numeric/context controls, chance-weighted outcome enumeration and derived tampering. Original native runs check 48 mapped chance facts and 384 isolated standing/sitting spell chance references. First compile errors in typed school-mask and hidden Player/Unit overload calls were corrected; the failed archive ran no tests and is retained.

Full hit/outcome probability, future parry/extra rates, modifier changes, scripts/final HP, healing/mana/party capacity and positive opening remain incomplete. The earlier component pmon is historical; the added observers/forecast/publication need scoped/fullscale assessment. The fresh original World preserves five actual returns/nativeDisband/native DB before-after/Released59/Clear1 using supplied completion/boss states, not autonomous kills.

## Conditional current-stat UK opening damage window

The existing map report now carries a derived 0..120s current-stat stage-work forecast, default 5s, for the exact original UK entry guards and one assigned tank. Current native reset/base attack intervals and explicit parry-haste knowledge give mainhand opportunities; exact original normal/heroic schedules give next-swing replacements and separate Ringing Slap opportunities. Heroic Strike adds only its nonnegative marginal damage inside existing swing slots. Current white normal*2 also covers crushing without avoidance/block credit. The three target paths must agree on recipient/HP/armor; publication/read recompute the derived values and equivalent frame rebind preserves the original window origin and age.

968 foundation, 87 selected ASan/UBSan, 31 original-native, 31 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Six new controller cases cover replacement outcome enumeration, inclusive schedule edges, native parry floor/current faster reset, unsupported/mixed sources and derived tamper/rebind/age. Eight original normal/heroic mapped scenes verify 16 conditional NPC windows against current original parry timing and the existing observed stages. Original SQL castFlags1 was corrected in the eligibility and synthetic fixture before final/native proofs; the earlier 968 foundation archive remains explicitly preliminary.

This is conditional stage work with current modifiers held fixed, not a final HP-loss or expected-DPS guarantee. Extra attacks, future modifier changes, scripts, hit/crit probability, healing/mana/party capacity and positive opening remain incomplete. The previous component pmon applies to the earlier 10796cf observer; added forecast/publication cost and full-scale acceptance stay pending. The fresh World retains all five actual exits/native disband/native DB before-after/Released59/Clear1 using supplied boss states/FinishDungeon. Its fresh actor schemas load the SHA-qualified 12640-row original native reference cache; no actor/group/run state is reused.

## Same-cohort armor and conditional critical collector pmon

A separate immutable QA binary pairs the archived pre-armor collector observer and the verified current observer in the same original normal UK map. The 300000ms window contains 30000 alternating-order pairs. Full native player/NPC/item/spell/aura/control source signatures match exactly at both ends; native pmon counters and raw pair samples are retained. Before mean 678.258us/p95 979.585us; after mean 709.155us/p95 1037.052us; paired mean difference 30.898us.

One original normal UK static five-headless-actor/two-guard scene in one Debug process, with supplied armor20000/spell power1111/Shield Wall. Exact full native cohort remains unchanged; alternating observers and zero World/AI ticks. Current shared native producers, including the new raw ArmorApplies metadata, are common to both variants. Delta covers the three existing collectors with added armor/conditional-critical observation versus their prior implementation; publication validation, new common metadata-copy cost, complete map ticks/planner25p95/Release/FPS/throughput/full-scale acceptance are outside this measurement. Functional proofs remain 962/81/31/31/1 with all 1881 C++/header/SQL sources exact. The QA changes only the test fixture, keeps 1880 other current sources exact, compiles one archived source with three renamed public symbols and preserves original CMake object order. Its 962 foundation cases and one five-minute native case pass. The first copied benchmark's baseline-presence expectation was corrected without changing product code; the failed proof is retained. The next gameplay milestone remains source-bound time-window damage/healing/mana assessment and an actual owned UK opening, followed by complete dungeon/raid execution.

## Current NPC armor and conditional critical map target facts

The existing physical basic-swing, melee-spell and direct-school target collectors now carry copied current tank armor and optional armor/conditional-critical stages after their fresh Taken observations. Exact original physical-MELEE spell armor eligibility is copied independently; known bypass stays distinct from unsupported. Shared validation binds level, recipient armor, preceding interval, critical path and derived arithmetic to the existing current source/control/publication/actor/session/AI/role/phase/HP/500ms observation. Missing earlier stages cannot carry later stages; equivalent publication rebind never refreshes source age.

962 foundation, 81 selected ASan/UBSan,31 original-native, 31 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Four new controller cases cover broken chains, unknown stages, known bypass and publication/age/source revocation across all three paths. Eight mapped original normal/heroic scenes check 48 current target facts and 768 independent native armor references per native run, with explicit tank armor 20000/Shield Wall. Existing actual isolated critical HP-loss checks remain.

The fresh World regression retains five actual exits, original native group disband, native character-DB before/after qualification and Released14/revision59/Clear1. Supplied boss states/FinishDungeon are protocol preconditions, not autonomous kills. These map facts still do not supply a timed incoming workload, full healing/mana/party capacity or automatic start. Prior component pmon measurements are historical; renewed scoped collector measurement and full-scale performance acceptance remain pending.

## Current physical NPC armor stage

The existing simple NPC armor arithmetic is now shared with a checked read-only current-actor stage. It follows native float arithmetic, the 75% cap and per-hit ceil before conditional critical expansion. Native known spell bypass remains distinct from unsupported armor-ignore modifiers. Current unowned NPC/player/map/phase/life/original-spell checks precede observation; no gameplay state is changed.

958 foundation, 70 selected ASan/UBSan, 31 original-native debug, 31 native sanitizer and one fresh original RDF World case pass with all 1881 current C++/header/SQL sources exact. Five new runtime cases cover 4242 native integer references and 100 read-only repetitions. Six isolated original normal/heroic hit scenes provide 6144 armor references per native run; two explicitly supply armor20000 and compare actual critical HP loss to armor-then-critical bounds. Shield Wall, sitting, trigger flags and HP refresh are supplied controls. The ten existing explicit workload cases also run under the selected sanitizer.

The fresh World regression confirms five actual exits, original native group disband, native character-DB before/after qualification and Released14/revision59/Clear1. The first attempt timed out during private MySQL startup before World began; the unchanged driver/deadline passes on the sequential retry and the failed evidence is retained. Boss states/FinishDungeon remain supplied, so this is not an autonomous clear. Map target consumers, time-window damage/healing/mana capacity and automatic native start remain pending.

## Conditional physical NPC critical stages

A bounded read-only conditional stage now follows the distinct native white-swing and physical melee-spell critical arithmetic on explicit post-armor per-hit input. White school bonuses use a multiplier; spell school bonuses use summed amounts. CalculatePct is truncated separately before integer addition. Original Warrior-family Heroic Strike is supported; exact Hunter Explosive Trap flags, unsupported classes/schools, unsafe conversions and invalid sources stay unknown. Negative unsigned white conversion is unsupported. Negative signed intervals are checked completely up to 256 values because float cancellation is not generally monotone.

953 foundation, 54 selected ASan/UBSan, 29 original-native debug and 29 native sanitizer cases pass with all 1881 current C++/header/SQL sources exact. Five new runtime cases cover 1092 integer references, actual native calculation branches and 100 read-only repetitions. Four original normal/heroic isolated hit scenes compare conditional ranges to actual critical HP loss with explicit zero armor, Shield Wall, sitting/trigger controls; these are supplied scenarios, not normal-time autonomous casts. The exact power-aura fixture regression also passes 20 repetitions. Native recipient class/defense setup and old synthetic aura metadata were corrected without weakening assertions; all rejected runs are retained.

The API has no production map caller yet. Existing input code is byte-identical after removing only added API declarations/definitions; the previous original RDF World protocol regression is reused with four declared source differences (1877 files exact), not presented as a fresh exact-current World run. Full armor eligibility, attack scheduling, crit probability, healing/mana/party capacity and positive opening remain pending.

## Same-cohort native collector component pmon

A separate QA binary pairs the archived pre-collector observer and current observer in the same original normal UK map, against the same five headless actors and two original guards. The 300000ms window contains 30000 alternating-order pairs. Full native unit/item/spell/aura/control source signatures match exactly before/after. Both native pmon counters and raw steady-clock per-call samples are retained. The QA binary passes 948 foundation tests and the selected original native case. Before mean 621.209us/p95 918.600us; after mean 646.583us/p95 935.222us; paired mean difference 25.374us.

One original normal UK static five-headless-actor/two-guard scene in one Debug process. Same full native unit/item/spell/aura/control source state before/after; two observers alternate call order. Existing fixture supplies spell power and Shield Wall. Test-local frame timestamps/lease horizon are refreshed; no World/AI ticks, movement, attacks or effects run. Both variants use current core, ABI, native math and the common current opening-source producer including MinimumDamage capture. The measured delta isolates the two added target collectors together, not their individual shares or the extra shared raw minimum-copy cost. No live/full-scale, Release-build, CPU/FPS or map-tick/planner p95 acceptance. The functional producer checks remain 948/48/29/29/1 with all 1881 sources exact. This QA benchmark intentionally changes only the test fixture (1880 other C++/header/SQL sources match) and compiles one archived source with renamed public symbols. Shared archives are read-only; no object-tree copy, production instrumentation or live operation is involved. Full-scale performance and autonomous dungeon/raid acceptance stay open.

## Current NPC white-swing facts on owned maps

The physical mainhand observer now publishes bounded current original-NPC-to-assigned-tank facts alongside independent original minimum/maximum weapon sources. Exact control/publication, original active anchors, actor/session/AI, tank role, phase/health, native raw integer-roll input and consistent optional Done/Taken stages are checked on publication/read. Missing, duplicate, oversized, malformed or older-than-500ms data is rejected. Unsupported stages remain unknown. Equivalent immutable sources may rebind publication without refreshing the original sample time; changed sources revoke cached data. The pure clamp/swap/truncation helper is shared with the native observer, and the existing positional baseline fixture contract is preserved.

948 foundation/48 selected ASan/UBSan, 29 original-native debug/29 native sanitizer cases and one complete original RDF World case pass with all 1881 current C++/header/SQL sources exact. Six normal/heroic mapped scenes observe two NPC-to-tank facts each and 192 native white-swing references per native run. Original five returns, native Disband and before/after character-DB gate still reach Released14/revision59/Clear1. Boss states/FinishDungeon are supplied protocol inputs, not autonomous kills. The map producer is connected; complete time-window/party capacity and positive opening are still missing. Same-cohort collector profiling and full performance acceptance remain pending.

## Current physical NPC white-swing bonus stage

A checked read-only observer now follows the physical NPC mainhand path with a null spell: direct current weapon float clamp/swap and inclusive integer roll bounds, followed by the common Done/Taken arithmetic. It does not apply weapon-percent spell arithmetic or spell-only caster/mechanic/ignore attributes. Existing weapon-percent spell entry points still recapture the exact original spell and current weapon input; their common native aura traversal is performed once. Unsupported or unsafe native inputs remain unknown.

944 foundation and 44 selected ASan/UBSan cases pass, including five new runtime contracts, 80 native references and 100 read-only repetitions. Six original normal/heroic mapped scenes add 192 white-swing references per 29-case native debug/sanitized run. One complete original RDF cleanup regression still returns all five bots and reaches Released14/revision59/Clear1. All five proofs match all 1881 current C++/header/SQL sources. Boss states/FinishDungeon are supplied protocol inputs, not autonomous kills. The new API is not yet a production map fact or a time-window, final-damage, DPS/HPS, readiness or pull grant.

## Current direct NPC spell facts on owned maps

The direct-school observer is now part of current owned-map readiness observation. Each bounded fact binds its original NPC, spell/effect, assigned tank actor/session/AI, current phase/health and original sample time. Raw school input and optional materialized native endpoints stay independent. Publication/read validation rejects foreign, duplicate, missing, oversized, malformed or older than 500ms data. Equivalent immutable sources can retain facts across publication refresh without refreshing their age; changed sources remove the report. Shape/source validation does not turn native observations into a pure arithmetic certificate or cached effect authority; real actions still require fresh native recapture.

939 foundation/39 selected ASan/UBSan,29 original-native debug/29 native sanitizer cases and one original owned RDF World case pass with all 1881 C++/header/SQL sources exact. Six normal/heroic mapped scenes observe two NPC-to-tank facts each and 192 map references per native run. Original per-actor return, native group/character-DB cleanup and Released14/revision59/Clear1 remain intact. Boss completion/FinishDungeon are supplied protocol inputs, not autonomous kills. The map data producer is connected; complete time-window/party capacity and positive opening still are not. Scoped same-cohort collector profiling and full performance acceptance remain pending.

## Current direct NPC school-damage bonus stages

The new bounded observer separates direct SCHOOL_DAMAGE from weapon-percent melee damage. Original Ringing Slap uses SpellDamageBonusDone/Taken even though its DmgClass is melee. Native read-only bonus endpoints are entered only after current unowned caster/same-map living recipient, generic physical spell/effect/mechanic and bounded aura/numeric preflight. Rank and relevant native school/caster/mechanic percentages are retained. Unsupported flat done/versus/taken, positive AP coefficients and Cheat Death resilience remain unknown. No cast, charge/resource/HP mutation, final script/hit/crit/armor/absorb/health or sustained-DPS/HPS claim is made.

935 foundation/35 selected NPC ASan/UBSan cases pass with all 1881 current C++/header/SQL sources exact. Both 29-case original-data runs pass, in debug and selected sanitizer modes; each includes 64 references across normal and heroic. Their product and executed selected-test sources match; only an unexecuted Runtime-test movement-fixture initialization differs. Retained failures exposed a mocked rate precondition and an old SmartAI fixture's dependence on prior idle-factory registration; both were fixed without dropping cases/assertions. The new data API is not yet a production map/timed-workload consumer or capacity/Ready/pull grant. The next integration connects current source-bound outputs with NPC attack opportunities and exact party time/mana/heal budgets.

## Original native homebind return

A fresh original normal World case supplies one absent saved entry point on a mutable private-fixture Player before product planning. Only the original MAPID_INVALID sentinel is supplied through the const reference to that non-const player's entry-location object; the observer supplies no teleport, homebind modification, control change or return operation. The other four original points are retained. The product journals four SavedEntry operations and one NativeHomebind operation, invokes original LFG teleport-out/core fallback, verifies all five actual map 0 arrivals and durable exit acknowledgements, then performs original Disband, native character DB before/after qualification and Released14/revision59/Clear1 with all claims released. Independent read-only journal capture confirms four kind1 and one kind2 targets on map 0. This qualifies the fallback under explicit missing-entry input, not natural production entry-point loss.

930 foundation cases and one original World case pass with all 1881 current C++/header/SQL sources exact. Production code is unchanged; the prior 22 observer/123 controller/16 DB/16 DB-sanitizer results retain identical product and executed selected-test sources and differ only in unexecuted protected World fixture methods. Boss completion/FinishDungeon remain supplied. Full normal/heroic autonomous clears, restart/unknown/policy/failure matrices, subsequent native eligibility and production combat capacity remain pending.

## Original native cleanup database fault barriers

A fresh original normal World case supplies two private native character-DB faults alongside one original missing reward notification. A different committed leader is supplied before any return; after all five durable exits the original group stays present at revision57 for two real seconds. Restoring the original leader allows the product cleanup intent and original Disband. After original DB deletion and before the first recovery poll, the fixture adds one orphan member row. At least two actual memory-cleared/native-DB-unqualified recovery probes retain every actor claim. Repairing only that supplied orphan allows fresh absence qualification and Released14/revision59/Clear1. The observer never disbands or releases actors. An independent read-only journal capture proves all five saved points target map 0; the passing original World asserts each actual arrival map and distance. Actual saved-entry map 0 return is therefore qualified; the distinct native homebind branch remains pending.

930 foundation cases and the new native World case pass with all 1881 current C++/header/SQL sources exact. Production C++ is unchanged. The prior 22 observer/123 controller/16 DB/16 DB-sanitizer results retain identical product and executed selected-test sources; only their unexecuted protected World fixture methods differ. These are qualified prior results, not seven newly exact proofs. Only the new two-probe fault mode allows 25s for its intentional recovery cycles; the normal 15s test deadline is unchanged. Boss states/FinishDungeon and private DB faults are supplied, not autonomous kills or a complete fault/restart/heroic matrix.

## Completion with missing original reward notifications

Native completion now depends on independent fresh original-instance completion and five exact canonical FINISHED actors. Historical reward notifications are optional per actor; absent notices remain unknown and present notices retain every identity/provenance check. The completion journal records the actual notification count, each original receipt and each missing actor. Product code never replays FinishDungeon, packets or rewards.

930 foundation,22 observer ASan/UBSan,123 controller ASan/UBSan,16 private-MySQL and 16 MySQL ASan/UBSan cases pass. Both fresh original normal World cases pass with all 1881 C++/header/SQL sources exact. One uses the original NO_PLAY_TIME denial for one actor: four actual notices and one unknown reward survive all five actual exits, original Disband, native character-DB before/after qualification and Released14/revision59/Clear1. An independent read-only query confirms the committed completion journal. The control case retains all five notices. Boss completion/FinishDungeon are supplied protocol preconditions; neither test proves autonomous boss kills. Final currency/item settlement, other reward-denial reasons, heroic/full fault/restart/subsequent eligibility and full combat capacity remain pending.

## Native character database before/after gate for owned cleanup

Native cleanup now requires a fresh exact committed character-DB group/leader/five-member/finished-LFG preimage and independent current native owner/control proofs before its journaled intent and the one original Disband. A bounded coordinator correlates control/run/group/operation; current stopped RAM cleanup facts alone carry the operation and terminal authority into recovery, never a DB parser. Actual memory and successful post-effect native DB absence qualify a one-way fact before module DB/RAM claim release. Unknown/partial/stale/orphan/foreign data retain ownership; memory-only absence is insufficient. Callback processing qualifies fresh observations independently of the longer recovery poll; exact final retirement revokes correlation. No native pointers, new addon/module, core hook or direct native SQL mutation.

928 foundation,123 selected ASan/UBSan,16 private-MySQL cases in both modes and a fresh original normal RDF World pass with1881 exact C++/header/SQL sources. The original full character schema exposes the correct finished native group before Disband and complete native group/member/LFG absence after it; all5 actors reach module Released14/revision59 with Clear1 and DB/RAM claims released. The tests retain the negative memory-only absence scene. These are native committed-state observations and reconciliation, not a new core COMMIT hook. Completion/boss inputs remain supplied, so no autonomous clear is claimed. Remaining fault/restart/heroic and missing-reward matrices remain explicit.

## Bounded asynchronous native group-persistence reader

Module-owned bounded typed asynchronous SELECT of original character groups/group_member/lfg_data metadata. The pool uses one async reader plus its required idle sync connection; no sync query or native mutation exists. Every numeric output is explicitly unsigned64 to match raw Field getters. Full absence is distinct from partial/orphan data, null query result and oversized26-row data remain unknown. At most64 requests and25 members; request-time freshness cannot be extended by delayed completion. Stop inside a callback suppresses later work. This reader grants no native group/control/release authority and is not yet attached to the cleanup gate.

927 foundation,122 selected ASan/UBSan and15 private-MySQL cases in both modes pass with1879 exact C++/header/SQL sources. Four new real-MySQL scenes cover exact sorted native metadata, absent versus orphan data,25 versus26 members and64-request/stop-inside-callback behavior. The private fixture supplies only the original read columns, so it is not the full original character-schema World acceptance. Next: journal a fresh exact native committed preimage before Disband, then qualify actual post-effect native DB absence under the same terminal owner before module claim release.

## Native completed RDF group cleanup and module claim release

Five committed individual native exit ACKs permit a separate durable group-cleanup intent. Fresh exact headless finished group/control and outside observations precede original Disband. Group authority is then revoked and normal RdfCleanupPending stops all run dispatch. Existing current-boot recovery verifies actual group/player LFG absence plus the exact owned DB snapshot/member/lease state and unchanged Returning/Clear revision before recording rdf-return-released and retiring DB/RAM actor claims. Unknown reads or changed revision/outcome retain the claim. Native CharacterDatabase delete-write acknowledgement and full restart/unknown-outcome acceptance remain pending.

924 foundation cases,119 selected controller/recovery ASan/UBSan cases,11 private-MySQL cases in both modes and a fresh original normal RDF World case pass. Product code returns all5 actors, journals cleanup, disbands the original group and reaches Released14/revision59 with Clear1 and five DB/RAM claims released. Completion/boss inputs remain supplied, so this is not autonomous clear. A retained initial World failure was a later role-fixture expectation after successful cleanup; the existing separate-role-party branch now includes this mode. Foundation and final World match all1877 current sources; three other proofs match every executed/product source and differ only in that unexecuted World body. Native group-delete persistence ACK, missing/denied rewards, partial/unknown continuation and subsequent run eligibility remain open.

## Native RDF per-actor return with durable intent and ACK

After durable Returning, each exact owned actor gets a committed rdf-exit intent containing its native saved-entry/homebind source kind, map0-capable destination and lossless float bits. Fresh logical instance/control ownership and all unreturned living quiet actors are rechecked before original LFGMgr::TeleportPlayer(out=true), with DPS before tank before healer. A native call is never replayed; actual destination map/instance/position attachment precedes the corresponding rdf-exited DB ACK. Only committed actor exits extend returned recovery ownership, including valid world map0 and later native death; closing gameplay remains suppressed. Native group cleanup/release, unknown/partial result continuation and missing/denied reward settlement remain open.

923 foundation cases,118 selected controller/ownership ASan/UBSan cases,8 real-MySQL cases,8 selected MySQL ASan/UBSan cases and one original World case pass with1877 exact C++/header/SQL sources. The original World case supplies native completion preconditions, then the actual product returns all5 actors to their individual original points without observer teleports. Five committed intent/ACK pairs advance revision47 to57; native group and actor claims remain until separately implemented cleanup/release. Neither a full autonomous clear nor next-run/performance acceptance is claimed.

## Native terminal observation to durable Completed and Returning

Native terminal observation reuses current original-instance content in independent recovery snapshots after staged gameplay stops. It joins exact current owner/profile/instance/difficulty, canonical cleared finished group/player backend contracts, five original actor/control identities and five original reward notifications. Current native/content ages are checked without extending them through a later observation timestamp; historical reward times remain unchanged. Current source expiry waits for fresh facts while foreign owner identity quarantines. Exact journaled DB acknowledgements drive Staged -> Completed -> Returning, retaining logical recovery/claims and suppressing gameplay. No native per-actor exit, loot/final currency/item settlement, group cleanup or release is dispatched. Initial missing/denied reward branches and completion unknown-ACK resume remain open.

918 foundation cases,20 selected observer ASan/UBSan cases,8 real-MySQL cases,8 selected MySQL ASan/UBSan cases and one fresh original World case pass with1875 exact C++/header/SQL sources. The World case holds a two-second pending-boss negative window with five original notifications and no staged gameplay, then supplies original UK Keleseth BossState/paired-boss+Ingvar Data states. Ordinary observer/controller/async DB processing records Returning state13/revision47. These are supplied protocol preconditions, not original NPC kills, autonomous clear, actual native exit or production capacity/performance acceptance. The later fixture-controlled quarantine/disband cleanup is separate from product return.

## Finished RDF gameplay suppression and typed terminal persistence

Current native RDF group activity is observed on the world owner after exact instance ownership validation. Finished/unknown native activity removes staged route/pull/cast planning context while keeping logical owner/recovery data, claims and historical reward notifications. Added a typed observed-completion repository/write-queue request: exact owned resolved5-actor instance, active durable state, native-completion step/reference, participant generations and revision are fenced; Completed/Clear is a StateTransition and survives Returning/Released. Four new real-MySQL cases cover direct success, committed-but-unacknowledged result, typed async success and indeterminate async quarantine without retry; four existing arrival/outcome regressions also pass. Product terminal observation is not yet connected to the typed request, and no automatic exit/cleanup/release is dispatched.

912 foundation cases,8 real-MySQL cases,8 selected ASan/UBSan MySQL cases and a fresh RDF World case pass with1873 exact C++/header/SQL sources. The World case retains five owners/notifications and observes zero staged gameplay contexts after original supplied native FinishDungeon. No automatic Completed/Returning/exit/release, autonomous clear, capacity or performance acceptance is claimed. Next connect the typed record to independent current map-produced recovery content and all five canonical finished actors/notifications, then implement original saved-entry-point return and owned cleanup.

## Native RDF reward notifications and finished ownership

Original outgoing RDF reward notifications are decoded/copied through the existing bot packet hook and bound to current run/actor/session/AI/control/group/instance/difficulty and original DBC destination/category. Bounded320 historical facts retain first timestamps, reject changed duplicates and foreign sources, and revoke with source witnesses. Native FINISHED clears backend Roles/SelectedDungeons and backend IsLfgGroup, while the actual Group LFG flag and group-slot assignments survive; owned-instance validation now uses the unchanged actual group-slot role only for that exact cleared finished contract. Running ownership retains the existing strict backend role match. No native backend state is restored, rewards granted, boss completion fabricated, exit dispatched or new pull/queue authority granted.

912 foundation cases,14 selected ASan/UBSan cases and one original RDF World case pass with1873 exact C++/header/SQL sources. The World fixture explicitly supplies original FinishDungeon, observes five original notifications and five rejected foreign controls, and verifies unchanged ownership after native backend cleanup. Original UK boss state remains incomplete. This qualifies packet/lifecycle observation only, not autonomous clear, actual final currency/item delta, Completed/Returning/exit/release, production capacity or performance. The prior normal World regression is retained as historical; the first RDF failure exposed the backend-role cleanup defect and was not bypassed.

## Checked native readiness statistics

Existing readiness statistics now validate current untargeted AP, school damage/healing power and shield block before native signed sums/float-to-int conversions. A shared BASE/OFF/RANGED AP observer checks both signed prefixes before the original native getter and preserves negative-sum early0 before the unused multiplier. Canonical SpellInfo overloads delegate to checked school-mask observers; raw statistics use actual masks1..127 without a fake spell. Damage/healing school0 aura filtering and different stat fields remain native. Healing effects are structurally bounded and AP0%-conversion is checked before native AP. Shield block checks the original public base-mod/strength float expression before the uint getter; current native value is observed, not the client display. Required unknown input leaves complete Combat.Data Unknown; optional per-part weapon inputs retain their independent contract. Six new tests and3 existing statistics regressions cover12 native AP references,6 rejected signed prefixes,14 school references,2 healing AP-prefix rejections/one early0 reference,4 readiness AP rejections,4 unsafe shield conversions/2 native block references and2 malformed stat indices with recovery/removal/copied snapshots. Unsafe test shield inputs are created under public CanModifyStats=false so the native setter cannot cast them first; safe fields are restored before re-enabling updates. Product observation changes no stats, flags, timers, health, mana, items or authority. This is safe current data observation, not gear suitability, sustained DPS/HPS, capacity or automatic pull.

Verified: 898 foundation, 175 selected model ASan/UBSan, 29 original native / 29 selected native ASan/UBSan and two private World controls. All product and executed-test sources match; native/World snapshots differ only by two enum-index expressions in an unexecuted runtime test. Corrected foundation/model match all 1870 C++/header/SQL sources. Model 34/native 31 own TUs plus cleanup instrumented; core archives are not. All 25 profiles remain Declared; whole-feature/performance acceptance remains open.

## Current target-specific Mage Taken ranges

Current target-NPC Mage direct damage Taken is observed after an explicit Done range. The pinned core order is retained: school percentages with native same-effect grouping, Cheat Death dummy, caster GUID/affected-spell percentage, strongest positive then negative mechanic modifiers with attr6 and DK source rules, school flat bonus scaled with actual rank DB coefficient or caster default coefficient and recipient level penalty, custom no-positive cap before ignore-target-reduction bypass. Magic float-before-unsigned addition and no zero-input early return are preserved. Native private dummy behavior is mirrored only for unowned non-pet NPCs whose combat-rating reduction is0. Aura traversal/shift/static-target lookup/signed budgets and float casts are bounded before native access. Independent optional per-effect Taken values must match the corresponding Done input and their checked derived range; unsupported Taken leaves Done intact. Original Frostbolt metadata in the value test fixture is now slow aura/effect0, damage/effect1, aura/effect2. Eight new runtime and3 report cases include103 school/caster,62 mechanics/DK,130 default-coefficient,4 custom/dummy/bypass references,3-billion unsigned damage,256 applied-aura bound and100 charged/HP/mana-preserving reads. Empty native spell-class mask is explicitly tested as wildcard; a different nonzero mask is tested separately. Original normal/heroic UK controls add192 native Taken references per control after root116/learned42842 Done, with supplied current spell power1111. This is not hit/crit/resist/immunity/absorb/script/final HP loss, actual mage-cast acceptance, sustained throughput, capacity, future state or autonomous pull.

Verified: 892 foundation, 166 selected model ASan/UBSan, 29 original native / 29 selected native ASan/UBSan and two fresh private World controls. All 1868 C++/header/SQL sources match. Model 33 and native 30 own TUs plus cleanup instrumented; core archives are not. All 25 profiles remain Declared; whole-feature/performance acceptance remains open.

## Current target-specific Mage damage power and Done ranges

Checked readonly native damage power follows current school/item filters, damage-stat MiscValueB, signed AP prefix validation and bounded sum/conversion budgets. Mage direct-school-damage Done ranges retain current percent, original learned-rank coefficient/level penalty, affected advertised class scripts, native grouping-aware getters, coefficient-before-spellmod guard and float-before-unsigned addition. IGNORE_CASTER_MODIFIERS retains its early base return; positive direct AP coefficient paths remain unknown. Product observation uses no base roll, ApplySpellMod, cast, charge, health or mana mutation. Independent optional power/percent/per-effect Done facts retain bounded source/freshness/copy validation and do not grant Ready. Five power, six Done and three new report cases cover native references, overflow/nonfinite values, 3-billion unsigned damage, early guards and 100 charged-output unknown observations. Original normal/heroic UK controls use 3 supplied Mages, root116/learned42842, supplied current spell power1111 and 2 original guards, comparing192 native Done samples per control. This is not an actual mage cast, target Taken/hit/crit/resist/immunity/absorb/script/final health-loss model, rotation, future buffs, sustained DPS/HPS, capacity or autonomous pull.

Verified: 881 foundation, 155 selected model ASan/UBSan, 29 original native /29 selected native ASan/UBSan and two fresh private World controls. All product sources and executed test sources match. Earlier selected model and normal World snapshots differ only in the unexecuted native Frostbolt test effect correction; corrected native controls and foundation match all 1866 C++/header/SQL sources. Model 32 and native 29 own TUs plus cleanup instrumented; core archives are not. All 25 profiles remain Declared; whole-feature/performance acceptance remains open.

## Current target-specific Mage percent inputs

Current Mage direct-school-damage percent is observed against an explicit current NPC through the pinned native percent-only path, without base rolls, ApplySpellMod, damage hooks, casts or charge/resource use. Native Ice Lance frozen/glyph/level, Torment the Weak current slow mechanics and Molten Fury before the affected-spell check retain the original core order. Relevant aura/application traversal is bounded to 256; malformed aura-state/mechanic/amount and unsupported foreign Soul Siphon/Dirty Deeds paths remain unknown. Native learned-rank spell family and three effect types are copied independently from optional amount/output previews. Damage-role Mage-to-opening-NPC facts carry actual caster identity, requested/learned spell, phase/level/HP, recipient identity/phase/level/HP, finite signed optional percent and original sample time. At most 256 facts/500ms; aliases dedup by actual learned spell. Publication/read reject stale/future/foreign/duplicate/missing/malformed facts, preserve unknown percent and never rejuvenate samples through equivalent source refresh. Seven synthetic native-reference cases cover 5 frozen/glyph/level, 4 slow, 3 Molten Fury/attribute controls and 100 charge/HP/mana-preserving reads; 4 report contracts cover classification, source/currentness, aliases and publication. Original normal/heroic UK frames have 3 supplied Mages x2 original guards and actual learned Frostbolt 116, 6 current percent references per mode. These do not prove original Ice Lance/glyph/Torment/Molten talent casts, all ranks, target taken/final damage, rotation, future buffs, DPS/HPS, capacity or automatic pull.

Verified: 867 foundation, 141 selected model ASan/UBSan, 29 original native / 29 selected native ASan/UBSan and two fresh private World controls. All 1862 C++/header/SQL sources match. Model 30 and native 27 own TUs plus cleanup instrumented; core archives are not. All 25 profiles remain Declared; whole-feature and performance acceptance remain open.

## Native player weapon parts and instance relocation preservation

Current instance parties are now protected at all 5 random relocation entries, including direct level-up/public calls and final location mutation, by the existing IsPveInstancePartyParticipant predicate. Current dungeon/raid group and stored instance-corpse preservation are unchanged; outdoor relocation and native instance/corpse travel APIs are unchanged. The retained failed World shows the native tank randomly moved from UK to Dalaran before engaging Keleseth. New original 5-actor controls call 3 public entries for all 5 members before owned claims, retaining current map/group/position/health; the normal World also preserves equipment/power/homebind. No initiating attack, success assertion or deadline was weakened. Current player weapon inputs are captured per native damage part and school, using the original unnormalized CalculateMinMaxDamage path and the native inclusive integer-roll endpoints. Primary/AP damage and secondary weapon damage remain separate; physical TOTAL_PCT treatment follows each part's school. Native attack interval conversion and equipped template/school data are checked before native conversion/bit shift; unavailable per-part input does not erase otherwise finite raw statistics. Product capture uses no RNG and changes no timer, gear, spell, resource or authority. Three new cases compare 768 actual native rolls across 3 attack types, modifiers and disarms, retain supplied timers, and cover nonfinite/invalid input and copied snapshot behavior. Each private World mode additionally checks 96 actual rolls per equipped actor, 480 in total. These are current untargeted weapon inputs, not final damage, weapon usability/activation, ranged/wand rotation, future stability, DPS/HPS, capacity or automatic pull authority.

Verified: 856 foundation, 130 selected model ASan/UBSan, 29 original native / 29 selected native ASan/UBSan, and two fresh private World controls. All 1860 C++/header/SQL sources match. Model 28 and native 25 own TUs plus cleanup are instrumented; core archives are not. The separate master-sit fix has two measured Debug pmon observations with unequal initial cohorts; performance acceptance remains open. All 25 profiles remain Declared.

## Native combat posture and master sitting fix

Native combat posture no longer copies a seated master into a seated fighting bot. A private owner-thread helper stands only a living genuinely headless seated combat bot, before the existing action-delay gate and at direct DoNextAction entry; human-origin actors, lost-control, charmed, transported and vehicle contexts are excluded. It performs bounded current self-state checks and native SetStandState only; no cooldown/GCD/action-delay reset, master movement, external roster scan, SQL or run/pull authority is added. Existing peaceful pose mirroring remains. Baseline852 tests had exactly1 failing case with2 actual native pose assertions: standing bot seated after DoNextAction, and already-combat seated bot still seated under a supplied30000ms action delay. Fully initialized actors and peaceful control were checked. After the fix,853 foundation, 127 selectedmodel, 29 native/29 selectednative sanitizer and2 fresh World controls match current1860 C++/header/SQL sources. Four additional actual UpdateAI pose/delay contexts retain stunned, sleeping, HumanClient-origin and quiet-rest poses. The permitted master is headless; this is not connected-human authorization, full aura/vehicle gameplay or general mixed-party acceptance. Model28 and native23 own TUs pluscleanup instrumented; core archives uninstrumented. All25 profiles Declared; full capacity, auto start/clear and live pmon remain open.

Verified on current 1860 C++/header/SQL sources: 853 foundation, 127 selected model ASan/UBSan, 29 original native/29 selected native ASan/UBSan and two private World controls. The model instruments 28 own TUs and the native suite 23 plus fixture cleanup; core archives are uninstrumented. All 25 profiles remain Declared; full capacity and autonomous gameplay acceptance remain open.

## Original guard sitting-recipient critical controls

Two additional original normal/heroic UK controls supply a sitting tank and preserve unchanged native spell metadata. SpellDoneCritChance starts unowned NPC spells at-100, while native SpellTakenCritChance can return100 for a sitting/sleeping crit-capable melee-spell recipient; this differs from ordinary GetUnitCriticalChance basic melee. Actual original HeroicStrike requests still queue and dispatch through native CURRENT_MELEE_SPELL replacement. Current Done/Taken values are recaptured on the actual sitting tank with supplied100000maxHP to avoid overkill. Original IsCritCapable must be true; no ForcedCritResult, altered critical stat or metadata override is used. Each mode supplies32 next-swing Strike dispatches and32 triggered RingingSlap requests; no-miss outcomes must have native critical flags and actual positive HP loss, with critical Strike loss within2x current Taken bounds under these no-armor/block/extra-crit-modifier conditions. Existing standing controls are retained. Supplied original ShieldWall, target stance/maxHP and trigger-cost/cooldown exceptions are controlled inputs, not production AI standing response, legal cast timing/mana, sustained DPS or complete capacity. Test-only change:850foundation,29native/29selectedsanitizer; prior124model and2World checkpoints retain all product/SQL and executed sources, only unused NativeEncounterTest differs. Native23 ownTUs pluscleanup; core archives uninstrumented. All25profiles Declared; autonomous clear acceptance remains open.

## Original guard isolated actual damage outcomes

Two additional controlled original normal/heroic UK guard cases isolate actual Heroic Strike and Ringing Slap outcomes against the assigned tank. Original Heroic Strike ON_NEXT_SWING_NO_DAMAGE0x4 is preserved: provided cast requests queue CURRENT_MELEE_SPELL, no health changes before dispatch, and native Unit::AttackerStateUpdate executes the spell instead of basic melee. Trigger flags bypass cost/cooldown admission but exclude CAST_DIRECTLY for the next-swing path; Ringing Slap uses full trigger flags. No normal timing/mana, actual AI choices, sustained DPS or autonomous pull is inferred. Each mode supplies original Shield Wall871, zero armor/block and restores target health between samples. No rotation/heal/world tick runs between snapshots. Bounded values-only capture records processed/miss/crit; each no-miss hit must reduce actual HP, misses must not, and noncritical Heroic Strike health loss must fit the independently observed Taken range.32 next-swing dispatches plus32 Slap requests per mode. Actual critical counts are observed, never forced. The initial native run observed zero critical hits; no positive NPC critical-damage coverage is claimed. Existing repeated original SmartAI/interrupt/school-lock controls remain. The isolated HP attribution is qualified to these controlled conditions, not arbitrary future script/proc/buff environments. Test-only change:850 foundation and27 native/27 selected native sanitizer with23 own TUs plus cleanup. Prior124 model sanitizer and2 World own checkpoints retain all product/SQL and executed tests; only unused NativeEncounterTest differs. Core archives uninstrumented; full capacity/all25Declared/autonomous-clear acceptance remain open.

## Current recipient-specific NPC melee Taken stage

Current ordinary physical mainhand NPC melee Taken stage follows the exact current Done stage for the assigned living tank. Bounded native school/melee flat bonuses, school/caster/spell/mechanic percentages, Cheat Death dummy rating conversion, melee percentages, no-positive-taken custom flag and attacker ignore-reduction ordering preserve native grouping and float-before-addition/truncation. Required original rating rows are validated before access; missing/malformed data, unsafe shifts, signed budgets and conversions remain Unknown without erasing independently valid Done/raw inputs. Current target facts carry optional Taken values and validate exact Done dependency, ranges and original 500ms sample age across source-stable publication refresh. This is a conditional stage before hit/crit/armor/resist/absorb/final health, not full incoming workload, future stat guarantee, complete capacity or pull/start authority. Native normal/heroic tests use original UK guards and a supplied original Shield Wall871 aura on the assigned tank in a supplied five-player committed-boundary frame. The aura precondition is not a native botcast, shield eligibility or autonomous formation claim. No core/SQL/live deployment change.

Verified on current 1860 C++/header/SQL sources: 850 foundation, 124 selected model ASan/UBSan, 25 original native/25 selected native ASan/UBSan and two private World controls. The model instruments 28 own TUs and the native suite 23 plus fixture cleanup; core archives are uninstrumented. All 25 profiles remain Declared; full capacity and autonomous gameplay acceptance remain open.

## Current recipient-specific NPC melee done-damage stage

Current ordinary physical mainhand NPC melee done-damage stage is recipient-specific. The current raw weapon-percent range must match the validated native caster. Bounded creature-type flat and caster/recipient AP bonuses use the checked existing native base-attack interval before float-to-int conversion. Native versus/aurastate multipliers preserve same-effect stack/group behavior and attribute6 filtering; physical MOD_DAMAGE_PERCENT_DONE is not counted twice. Unknown override-class script contexts, malformed aura state/type, signed sums and unsafe numeric/time data remain unavailable. Pure range arithmetic preserves the native zero-damage early return and the first positive input for negative multipliers. The owner-map readiness collector copies bounded values-only facts for current ordinary weapon casts against every assigned tank from the actual opening source. Unknown Done remains separate from valid raw weapon facts. Publication/read validation checks living anchor/source coherence, exact actor/role/spell keys, domain,500ms age, derived range consistency and source-stable publication rebinding without refreshed sample times. These partial observations never grant incoming-workload coverage, hit/crit/armor/absorb/final damage, future stat stability, complete capacity or pull/start authority. Native tests use original normal/heroic UK guards with a supplied five-headless-actor committed frame boundary, not autonomous formation or a DB commitment claim. No core/SQL/live deployment change.

Verified on current 1860 C++/header/SQL sources: 837 foundation, 111 selected model ASan/UBSan, 25 original native/25 selected native ASan/UBSan and two private World controls. The model instruments 28 own TUs and the native suite 23 plus fixture cleanup; core archives are uninstrumented. All 25 profiles remain Declared; full capacity and autonomous gameplay acceptance remain open.

## Current NPC weapon-percent stage

Current generic or ordinary-warrior single-effect physical mainhand weapon-percent stage uses the validated unowned native creature and current stored min/max fields. The pure preview follows native nonnegative clamp/swap, inclusive uint32 weapon-roll endpoints, initial int/float/int step, percent modifier float construction, ordered int truncation and final100percent conversion. Nonfinite, signed-range and output overflows are Unknown before native-dangerous casts. Normalized/offhand/multi-effect/Devastate/other family-specific/target-disease paths are not qualified; the optional stage remains absent while raw spell inputs survive. The copied stage is before Done/Taken bonuses, hit/crit, armor/resistance/absorb, scripts/procs and final effective damage. It is not a workload, future stat guarantee, damage distribution, complete capacity or automatic-start authority. Original normal110percent and heroic175percent guard references compare native weapon rolls/current CalcValue and actual native ApplyPct operations. Current tests retain original SmartAI repeated casts, interrupted target heals/school lock, and support/healing controls. No RNG/cast/timer/HP mutation in the observer, no core/SQL/live deployment change.

Verified on current 1860 C++/header/SQL sources: 825 foundation, 99 selected model ASan/UBSan, 23 original native/23 selected native ASan/UBSan and two private World controls. The model instruments 27 own TUs and the native suite 22 plus fixture cleanup; core archives are uninstrumented. All 25 profiles remain Declared; full capacity and autonomous gameplay acceptance remain open.

## Current native school availability

Current native school availability is an independent optional observation. Canonical nonzero spell/school and known PreventionType are required. The native SpellHistory school lock only blocks SILENCE-prevented matching-school spells; NONE/PACIFY and unrelated schools remain independent. The helper is read only, does not scan cooldowns or cast, and exposes no invented expiry. Existing general AI CanCastSpell already reaches native Spell::CheckCast/SpellHistory::IsReady; this change repairs planning facts and current support budgets rather than claiming native casting previously bypassed its lock. ForecastAvailableSupportBudget now rejects blocked/unknown school state. Current PveSpellFact.SchoolAvailability is copied separately from Knowledge/CooldownRemaining and required immediate pull spells need a known Ready school. Known current locks do not block knowledge-only future requirements; unknown metadata remains Unknown. The baseline regression demonstrated a learned-after-lock spell with no per-spell cooldown: native IsReady false but old available support budget true. Original normal/heroic SmartAI RingingSlap controls now verify the adapter and available budget reject the actually interrupted Holy heal. This is not silence-aura/full cast admission, exact future lock duration, healing rotation recovery, effective HPS or complete capacity. No SQL, core or live deployment changes.

Verified on the current1860 C++/header/SQL sources:821 foundation,95 selected model ASan/UBSan,23 original native/23 selected native ASan/UBSan and two private World controls. The model instruments 27 own TUs and the native suite 22 plus fixture cleanup; core archives are uninstrumented. The initial817-case checkpoint retains the sole new regression failure. The first821 run retains three fixture-clock failures: default native GameTimeSystemPoint=min made epoch default/reset school timers appear locked. All four new runtime cases now call real UpdateGameTimers; current positive/negative controls assert native readiness before and after the explicit lock. The preliminary817 run alone is not a clean unlocked transition proof. Live pmon and full bot-only/mixed acceptance remain open.

## Bound automatic channel cancellation

Automatic channel cancellation is now registered separately for Blizzard, Rain of Fire, Volley, Hurricane and Mind Sear.
Each descriptor carries its expected native first-rank spell and its existing cancellation predicate.
Both usefulness and execution require the current channel family to match, then re-evaluate that predicate.
A stale supplied Blizzard cancellation cannot stop new native Evocation or a new occupied Blizzard area.
An insufficient Blizzard still stops; the explicit generic/manual cancel action keeps its prior behavior.
The five strategies use these descriptors; six trigger sites change because Druid has two.
This is native family plus current-predicate validation, not cast-incarnation tracking or a full Engine queue replay.
All five descriptors are checked against actual Evocation; native positive footprint cases cover Blizzard.
Other classes retain their existing footprint logic and require their own native regression coverage.
True product RED was exactly two failures out of eight, with six controls passing. It is retained.
Eight native original-DBC cases and three selected instrumented TUs plus cleanup pass without sanitizer suppression.
Core archives remain uninstrumented. The ordinary-AI controlled Keleseth normal regression clears and resolves aftermath.
Training, gear, positions and pull are supplied, not autonomous routing/queue acceptance.
No historical Evocation interruption cause is established by these tests.
All 25 profiles remain Declared; capacity/workload providers, complete routes/mechanics and automatic start remain unfinished.

## Native cached AoE target freshness

Cached AoE attackers are now counted only once per GUID after fresh local eligibility checks.
The native unit must still be in world, on the same map and phase, targetable for attack and nonfriendly.
The existing distance rule and strategy-provided AoE exclusions remain. Unique-set erasure cannot double-subtract duplicates.
Five native true-RED cases reproduced duplicate, other-phase, removed, now-friendly and now-unattackable counts.
Nine controls passed, including a valid current hostile and the eight existing bound-channel/Blizzard cases.
All14 pass after the change, including selected instrumentation of four relevant TUs and fixture cleanup.
Core archives remain uninstrumented. The ordinary-AI controlled Keleseth normal regression clears and resolves aftermath.
Training, gear, positions and pull remain supplied; this is not autonomous routing or queue acceptance.
The checks preserve nonfriendly neutral candidates and avoid replacing AoE visibility with ordinary single-target detection.
They are basic fresh eligibility, not full spell-specific visibility/immunity/PvP/geometry validation or a refreshed attacker discovery.
Other classes' ground footprints and Mind Sear target-centered geometry still require their own adapters and native cases.
All 25 profiles remain Declared; workload/capacity providers, complete routes/mechanics and automatic start remain unfinished.

## Native ground channel families

Blizzard, Rain of Fire, Volley and Hurricane now share one native ground-channel observation.
It identifies the current channel's original first-rank family and reads only that current spell's owned live DynamicObject.
Caster/map/phase identity, finite position and finite positive radius are required before the actual ground area is counted.
Missing or unrelated metadata never requests cancellation. Three manual class rank lists were removed.
This extends the earlier Blizzard footprint fix to Rain of Fire and Volley and strengthens Hurricane's current-area validation.
Nine additional original-DBC/native cases use the actual Warlock, Hunter and Druid class on the actor:
caster-side enemy outside the area, occupied highest native rank and an inconsistent area phase.
The original27 rank rows (Blizzard9/Rain7/Volley6/Hurricane5) and a bounded triggered-spell graph are private fixture inputs.
Typed class actions actually interrupt insufficient current areas and refuse phase-inconsistent areas.
Normal native casts create the actual owned areas; initial mana/health, positions, cache and area-phase change are supplied.
True product RED was five failures out of23; all18controls passed. All23 pass after the change.
Selected sanitizers instrument seven relevant TUs, the inline helper in its callers and fixture cleanup; core archives are not instrumented.
The ordinary-AI controlled Keleseth normal regression clears and resolves aftermath, with supplied training/gear/placement/pull.
This is not automatic rotation or full encounter proof for the other three classes, autonomous routing, or queue acceptance.
Mind Sear remains separate because its target-centered geometry and excluded primary differ from persistent ground channels.
Basic fresh cached-target eligibility remains distinct from full spell-specific visibility/immunity/PvP validation and target rediscovery.
All 25 profiles remain Declared; workload/capacity providers, complete routes/mechanics and automatic start remain unfinished.

## Native Mind Sear and read-only radius

Mind Sear now observes the actual current native channel target instead of the caster or AI current-target value.
The native channel-object GUID must agree with the channel Spell's explicit target; the primary must be alive, in world,
on the same map/phase, have finite position and carry this caster's actual current parent aura.
The original parent48045 chain resolves its matching child49821 damage rank and destination-area shape.
Secondary attackers are counted around that native primary using the child's observed radius, excluding the exact primary GUID.
The old common AoE function wraps an explicit-exclusion variant with an empty GUID, preserving previous callers.
Missing/inconsistent target, aura or spell shape remains noncancel/unknown. The two manual Priest rank IDs were removed.
Radius observation separately copies native level scaling/clamp and permanent modifiers without calling ApplySpellMod.
Native radius ordering is base*percent+flat. Traversal is bounded256, flat sums cannot wrap, invalid/nonfinite/nonpositive inputs
and charged-mod ownership stay unknown. Neither a current taking Spell nor aura charges/applied-mod sets are changed.
Four synthetic contracts check native scaling/clamp, real permanent modifier auras and native ordering, taking-Spell nonmutation,
charged-aura nonmutation and malformed/overflow/256-positive-versus257-refusal boundaries.
Six additional original-DBC/native cases prove primary exclusion, caster-side outside-area rejection, valid secondary retention,
native center despite an AI target change, inconsistent-phase refusal including the actual typed cancel action,
and the original priest pulse script selecting a secondary while excluding the primary.
The31 original rank rows and original(-49821,spell_pri_mind_sear) script binding are private fixture inputs.
Normal native parent casts, actual target auras and an explicit1000ms native Aura::UpdateOwner pulse are used.
Initial mana/health, geometry, positions, cache, target/phase changes, native empty grid and pulse update are supplied.
True clean product RED was exactly3of29 failures with26controls passing, including the original native script pulse.
Earlier periodic-fixture failures are retained: Update alone did not tick effects, a missing display aborted collision lookup,
then zero actor dimensions failed explicit preconditions. Native display/model, scale/bounds and owner update fixed the fixture.
No core patch, suppression, triggered-cast substitution or relaxed outcome/timeout was used.
Selected native sanitizers cover nine TUs; separate synthetic sanitizers cover two, plus fixture cleanup. Core is uninstrumented.
The ordinary-AI controlled Keleseth normal regression clears and resolves aftermath with supplied training/gear/placement/pull.
This is not full automatic Shadow rotation, autonomous routing, queue acceptance or complete spell-specific targeting.
The attacker discovery cache is still the bounded input; current eligibility and geometry do not prove complete refreshed discovery.
All 25 profiles remain Declared; workload/capacity providers, complete routes/mechanics and automatic start remain unfinished.
Two final proofs (foundation and radius sanitizer) match all1822current CPP/header/SQL sources.
Native29, nativeSAN29 and World use the preceding paired binary. All product/NativeEncounter files match current; only the unused synthetic radius test differs (1821of1822). They were not repeated solely for that hash.

## Native instance level requirements

Owned-map readiness no longer misuses the generic maximum-level policy default80 for every
normal dungeon. A read-only adapter copies current native access levelMin/levelMax and ignore-level/GM
behavior. The generic caller default stays80; the map owner explicitly delegates the level component
to native Admission. Absent row/zero bounds match native unrestricted levels; invalid uint8 values,
uninitialized actors or active contradictory ranges remain Unknown. Player::Satisfy is never called
on the map thread: its unrelated leader/progression/message behavior is not borrowed.
A true native13-case reproduction failed normal65,normal68 and ignore-level heroic79 before the fix;
heroic79 rejection,heroic80 and8prior controls passed. All13 now pass with original private core access
SQL and real LoadAccessRequirements, along with719foundation/10modelSAN/13nativeSAN and both World
regressions. A uint8 level property initially rendered as a character; only its test diagnostic now
casts to unsigned. Current foundation/native/nativeSAN match1836sources; prior modelSAN and Worlds
retain their own checkpoints, with1835current matches and only that nonexecuted native test body
differing. Every product and executed model/World-test source matches; no unrelated World rerun. Only the level component is proved: original map access min65 differs from client UK-LFG entry202 min68 and randomLK-normal
category261 min69; queue eligibility/progression/keys/itemlevel/lockout checks remain with native owners.
No config, GM flag, level, gear or spell is changed in production. No group leader is read or message
sent by this adapter. Full performance remains Unknown in the level probes; all25profiles stay Declared,
with no complete production capacity, automatic start or dungeon/raid clear claim.

## Native current-map entry guard base pressure

The owned UKv1 map-side tank policy now receives a first real content-derived base-pressure
component from the two original entry guards23961/spawns126047,126048. The existing native exact
spawn/home/map/phase/living observation copies level/health/maxhealth/school/main-offhand maximum
base damage and native offhand presence. GUID/sample-time binding,500ms age, bounded rows and finite
values prevent borrowing missing/old/corpse/foreign facts. Missing/unsupported input becomes an explicit
Unknown workload. One noncritical base swing per living guard/active weapon is counted; this excludes
target-dependent damage modifiers, crits, extra swings and abilities and is not full incoming pressure.
Physical armor baseline requires no current attacker target-resistance/ability-ignore aura; otherwise
no mitigation is credited. No native object pointer survives observation, RNG/attacks/resource use occur.
Eight new source-model contracts pass. Original normal/heroic native guards match copied native fields;
two map-policy probes supply neutral native login cast-speed1, lower tankHP to1 then restore it, and
observe DamageWorkload NotReady while independent full PerformanceBudget remains Unknown. Four native
forge controls remain. All709foundation/8modelSAN/8native/8nativeSAN and both World regressions pass.
The first native current-map base-pressure provider exists; complete encounter/rotation/damage/heal/
sustain capacity, pre-group formation providers, all content profiles and automatic start/clear remain
unfinished. All25profiles stay Declared. This component grants no full performance or pull readiness.

## Explicit current-stat incoming damage workload

Optional explicit incoming-damage workload now independently checks current health and reserve.
Caller-supplied hit damage/count and explicit ordinary NPC armor eligibility use the pinned native
float/75percent-cap/per-hit-ceil order. Unmitigated rows receive no armor/resist/absorb/immunity credit.
Unknown eligibility, missing/malformed armor statistics, invalid bounds or uint64 overflow stay Unknown.
Even zero requested reserve must leave the actor alive. Existing performance/cooldown/content and
native authority/freshness/admission gates remain mandatory; no production workload provider is added.
Ten numeric/readiness contracts and120 supplied armor/level/damage native-reference combinations pass,
along with all701foundation and11selectedSAN cases. Three TUs and fixture cleanup are instrumented;
the native core armor reference remains uninstrumented. No native attack, boss pressure model,
crit/swing prediction, healing/avoidance/cooldown credit, future stat/buff stability, complete tank or
DPS/HPS capacity, automatic start or clear is proved. Prior original-DBC/World regressions remain on
their own verified source/binary checkpoints; no unrelated World rerun solely for hashes.

## Original guard SmartAI combat execution controls

Two additional controlled native cases now execute the original UK normal/heroic guard SmartAI through full Creature.Update ticks with native spell/event processing. Only the target, original map/position and initial aggro are supplied; no manual NPC spell cast, synthetic spell, altered event timer, direct supplied damage or automatic pull authority. One original126047 guard per mode updates1000 times at25ms with a real25ms sleep; a native registered model49 same-level target has supplied1000000 maximum health. The native OnSpellCast hook copies only original guard caster GUID/spell ID. Both original Heroic Strike and Ringing Slap complete at least twice and the surviving target loses actual aggregate HP. This proves controlled original AI timed spell execution; aggregate HP includes native base attacks and abilities and is not isolated per-ability damage, chance/crit/interrupt-cost, gear/HPS calibration, complete capacity, autonomous opening or clear acceptance. Current selected sanitizer instruments22 own TUs plus cleanup; native core archives remain uninstrumented. Product source/SQL are unchanged in this test-only step. The initial new combat control aborted in MotionMaster::UpdateMotion because the supplied TestPlayer movement stack was uninitialized; native GetMotionMaster()->Initialize after real map/accessor registration fixes that fixture startup and retains all cast/health criteria. Final foundation/native/native-sanitizer are exact current1860-file source. Prior90-model sanitizer and two World own binaries retain all product/SQL and executed test sources; only their unexecuted NativeEncounterTest differs.

## Native guard interruption and school-lock controls

The controlled original UK normal/heroic SmartAI combat cases now supply normal-time/mana GreaterHeal2060 casts on the current victim before the native RingingSlap schedule is due. Original NPC AI still chooses/casts without manual NPC spell commands or forced damage/hit/interrupt. Native OnSpellCast captures per-target miss state by value. For each no-miss Ringing with active target2060 before the native creature tick, the observer verifies no active generic heal remains and native Holy school lock is present. Both modes require actual eligible interruption and corresponding school lock, not a vacuous effect-id assertion. Original spell metadata has5000ms duration, but this step observes successful interruption/current lock rather than certifying an exact expiry timeline or future downtime. Supplied target heal casts are explicit controlled conditions and counted separately from manual NPC casts0. Existing original repeated AI cast/aggregate HP controls remain; aggregate HP is not isolated ability damage, sustained throughput, bot healing-rotation response, complete capacity, autonomous opening or clear authority. Test-only change: current816 foundation and23 native/23 selected sanitizer,22 own native TUs plus cleanup; core archives uninstrumented. Prior90model and two World own verified checkpoints retain all product/SQL and executed test sources, with only unused NativeEncounterTest differences.\n
## Current native NPC SmartAI combat inputs

Current native opening-pack combat facts now include optional bounded SmartAI scheduled-cast inputs from the actual owner-map creature AI. The observer reads at most128 current difficulty-filtered native event rows, accepts only supported UPDATE_IC/victim/cast events without links or script phases, and copies original source identity, actual remaining delay, initial/repeat ranges, chance, cast flags, one-shot/processed state and canonical current spell/effect inputs. Unknown/unsupported rows remain unavailable, distinct from a real empty event set. Raw non-player effect ranges preserve native signed level/dice/float order without RNG, cast or player-modifier mutation. Native eligible effect/aura and triggered-scale exceptions distinguish weapon-percent values from creature base-stat scaling; required creature class/expansion ratios remain Unknown. A fixed-snapshot inclusive action-opportunity upper bound supports at most120s of continuous engagement and distinguishes processed repeating from processed one-shot events; it is not exact cast timing, success count or final damage. Eight new runtime contracts add192 native scalar references, copied non-damage/percent effects, identity/numeric/context rejection,100 unchanged timer observations, unsupported-source/row/phase/link/target guards,128/129/duplicate bounds and schedule/one-shot controls. Two original normal/heroic map574 controls load the4 original smart_scripts rows, real SmartAI class/factory and native difficulty filtering, observe2 actual guards with4 scheduled inputs per mode and64 native base references per mode. Heroic Strike values110/175 are weapon percentages, not flat damage; Ringing Slap raw950..1050/4750..5250 retains its separate interrupt effect. No ability cast or final damage/interrupt effect is claimed by these input controls. The baseline-damage consumer still uses its existing base swings only; no complete capacity, Ready, start, pull or autonomous clear grant. Initial synthetic failures came from an omitted current entry field in the TestCreature fixture, not weaker source checks. The corrected fixture supplies the native field and all raw DB-style parameters; zero-entry creatures remain rejected. Preserved compile-only failure used a nonexistent empty-effect enum in the new test, corrected to native0.

## Current explicit-input heal absorb and health stages

Current actual healer/recipient facts include optional explicit-input absorb/health arithmetic for the taken and conditional critical stages. The read-only observer bounds the actual recipient school-heal-absorb list at256, sums positive matching school amounts within int32, and never invokes the mutating CalcHealAbsorb/DealHeal/HealBySpell pipeline. Value-only facts retain input, matching absorb, recipient health/max, absorbed/remaining intervals and conditional unchanged-state health-gain/overheal intervals. Source HP and every derived interval are revalidated before publication; unavailable critical or absorb data does not erase independently known stages. Signed native intermediate checks cover both currentAmount+accumulatedAbsorb and remainingHeal+currentHealth before the max-health clamp. Eight new runtime contracts cover5020 interval samples,32 mutating native CalcHealAbsorb/DealHeal references with synthetic aura inputs, one safe native signed boundary,100 repeated read-only observations with taking/charged modifiers,256/257 aura bounds, overflow/context rejection, actual recipient snapshots and corruption guards. An additional64 actual original triggered critical healcasts across16 low/high ranks of8 roots match health-gain bounds at supplied missing health0/1/25/90000; prior64 noncritical and64 critical casts plus support/raid-map regressions pass. These are explicit-input current-state conditional arithmetic stages. Per-spell/global/unit scripts, aura-removal effects, AI callbacks, multi-effect/proc finalization, normal geometry/time/cost/rotation and future sustain remain unqualified; no full script-finalized effective heal, production capacity, Ready, automatic start or clear grant.

## Conditional current native critical-heal stage

Current direct-heal observations now include an optional conditional critical stage after the actual taken stage. The pinned native path halves with integer division, applies additive critical-bonus percentages plus flat value through native float/single truncation, adds only positive bonus, then applies the current critical-healing aura multiplier with checked native int/uint bounds. The observer never calls the mutating whole native critical/chance getter, RNG or reservation API. A separate bounded critical-bonus transform keeps charged/unsupported crit inputs unavailable without erasing independently known done/taken stages. Copied self and actual-recipient facts remain distinct, current and owner-bound; optional malformed intervals cannot publish. Negative modifier zero crossings use a conservative enclosing interval rather than endpoint-only optimism. Eight new native model contracts add16 scalar and301 nonmonotone scalar references, charged-taking purity,256/257 aura bounds, numeric/context rejection and self/target binding. Sixteen original low/high ranks across8 simple-heal roots execute64 controlled triggered casts with supplied100percent school crit fields, gains above the noncritical bound and within the conditional critical range; original64 noncritical casts and existing support/raid-map controls remain successful. This is conditional math/current input only, not crit probability or a script-finalized/absorb/effective/overheal/normal-time/mana/rotation/sustained HPS/capacity or autonomous-clear grant. All 25 profiles remain Declared.
Native fixture initially lacked the real startup precomputed crit cache and stopped at original Holy Light IsCritCapable before casting. It now calls original ObjectMgr::InitializeSpellInfoPrecomputedData after script validation; no forced flag/DBC edit. Final foundation/native/native-sanitizer are exact current source. Prior model-sanitizer and two World results retain their own binaries: all product/SQL and executed tests match; only this unexecuted NativeEncounterTest fixture body differs. Both failures are retained.

## Shared actual phase and read-only support coverage

Healing-target fact/report validation now requires one shared actual caster/recipient/allowed phase bit, including multibit masks. Divine Guardian and Mana Tide coverage planning use the existing bounded read-only native radius observer instead of CalcRadius/ApplySpellMod; charged/unsupported radius is unavailable and never reserves another cast's modifiers. Current Tide coverage distinguishes known absence, proven live coverage and unavailable/unresolved summon/radius. Unknown blocks automatic Tide/Innervate planning and the final assigned Tide demand gate; the compatibility bool reports proven coverage only. Two new native model regressions first failed while prior789 passed; after fixes and an additional absent/unknown contract,792 foundation/66 selected model sanitizer/17 native/17 selected native sanitizer/two controlled World checks pass. The original Tide summon test proves known coverage, temporary missing-radius Unknown and restored coverage without summon/aura mutation, then retains all four real native pulses. Existing Guardian/DSac controls,64 actual simple-heal casts and four10/25 map controls remain successful. This is coverage/observation correctness, not a complete capacity/rotation/automatic-start or clear grant; all25 profiles remain Declared.
The mixed/cross-map partial rosters still need dedicated native controls; the world roster alone does not provide a remote owner map witness. Current source integration is conservative and no complete mixed lifecycle is claimed.
Native world also reproduced stale grouped-healer strategy after disband while a drink/rest action was pending. An O1 group-GUID change check now reconciles changed membership after player/session/access validity checks but before reaction, action-delay and preparing-cast returns. Stable groups keep the existing normal-tick master/controller polling. A supplied30s pending action no longer defers the native15s solo-strategy requirement; the action delay remains active. Native spell/GCD/cooldown and resource handling are unchanged. The original failed world and deterministic before-fix reproduction are retained.
Synthetic module healing/radius scenes now initialize native spell-specific/aura-state caches like the real startup finalizer; the raw builder invokes only the constructor. The prior255/256 aura fixture failure is retained, original256/257 expectations are unchanged, and all8 healing-percent contracts are included in the final66 model sanitizer checks. No core builder or original DBC change.

## Current native healer-to-tank stage observations

Owned-map readiness now collects bounded current native done/taken stage facts for actual assigned healer-to-tank pairs, limited to the eight original simple direct-heal roots. Each value carries exact caster/recipient identity and session/AI epochs, requested/learned/root/effect binding, current shared group/map/instance/difficulty/phase, both current HP/max and capture time. Self healing is not reused for another recipient. Native observers reject unsupported, changed or charged inputs without casting or mutation; no native pointer survives capture. Up to256 canonical-root-deduplicated pair facts are optional; missing/unsupported/overflow stays unavailable rather than a partial performance grant. Publication validates current owner/publication/roles/domain,500ms age, capture after parent publication and before report sample, and duplicate roots/ranks. Six native synthetic and three source/report contracts pass; original10/25 normal/heroic map cohorts each capture4/8 real assigned pair facts with supplied priest training/SP1111 and tank HP8k/9k, while readiness remains not Ready. This is target-bound stage input only: no cast geometry, script/crit/absorb/effective healing, rotation, sustained HPS, complete capacity, autonomous start or clear is proved. All 25 profiles remain Declared.

## Controlled original simple-heal physical health references

The current done/taken simple-heal range is now compared with actual native HP gains: eight original simple heal roots at low/high learned ranks,16 cases with4 real triggered casts each,64 casts total. The controlled fixture supplies current SP1111, a large missing-health window, zero native player crit school fields, verified original display/model49 and no world tick between casts. TRIGGERED_FULL_MASK explicitly bypasses normal timing/power costs; this does not prove normal cast timing, mana sustain, AI spell selection, crit behavior, periodic HoT ticks, overheal, arbitrary production scripts or capacity. All2698 original base script bindings are checked against92 ranks of these eight roots, with no matches; updated/custom runtime script finalization remains outside this proof. No product code changes. Current foundation780 and native7/SAN7 match1852 source files; prior model46 and two World controls are retained with all product/SQL/executed tests matching, only the unexecuted NativeEncounterTest differs. Initial native/sanitized aborts from missing fixture native display initialization are preserved; symbolized stack identifies CreatureDisplayInfo AssertEntry via GetCollisionHeight/LOS/CheckCast. A subsequent no-HP-change failure identified missing actual actor GUID registration. Actor model and map/ObjectAccessor initialization follow existing fixture logic, with an explicit target-resolution precondition; original spells and assertions were not weakened. Full feature remains incomplete; all25 profiles Declared.

## Native spell-modifier preview purity and cooldown bounds

The six native support preview loops now share read-only optional spell-modifier eligibility instead of dispatching SpellInfo::IsAffectedBySpellMod global hooks. Native ignore-caster-modifier (except DURATION) and missing-source early false exits are preserved; an active hook on the remaining path yields Unknown without invocation, otherwise native family/mask matching is used. Unmodified observations remain available. The old cooldown forecast now bounds traversal/null/type/charges/flat and aura sums, guards unsigned recovery metadata, native float/int and the seconds multiplication before any cancellation, preserves native float percentage-plus-flat before one signed conversion and actual container zero-multiplier skips, and applies cooldown aura only to player known spells. Special zero-base ranged cooldown fallback stays Unknown; malformed duration abs inputs are rejected before native GetDuration. Ten new contracts include36 native eligibility references, six consumers, hook sentinels, native float-rounding/zero-skip controls and charged/overflow/domain cases. All46 capability contracts pass under selected sanitizer, with original learned-rank and controlled World regressions. No cast, cooldown-history, HP/mana/charge mutation, full script-finalized cooldown, rotation, production capacity, automatic start or clear is claimed. All 25 profiles remain Declared.

## Current native recipient healing-taken stage range

Current simple direct learned heals now have a separate read-only native recipient healing-taken stage applied to an explicitly supplied done-stage range, for current live friendly map/phase caster and recipient. It preserves native max-negative then max-positive healing pct, Tenacity, Nourish own-caster HoT, school-specific fixed bonus, actual learned-rank DB/default coefficient, recipient level penalty and recipient BONUS_MULTIPLIER, caster-filtered healing-received stacking and ignore-positive attributes. Fixed sums and native signed/float/uint conversions are checked; charged or unsafe inputs remain Unknown. Active negative-healing or spell-mod-eligibility global hooks are rejected without dispatch. Readiness copies a separate self-only range. Nine supplied native-reference contracts and16 unchanged original low/high learned ranks with16 native samples each pass; recipient need not know the caster spell. No actual healing, cast, HP/mana/charge mutation, crit, script-finalized/effective heal, rotation, sustained HPS/capacity or automatic clear is claimed. All 25 profiles remain Declared.

## Current native direct done-healing stage range

Current simple direct learned healing effects now have a read-only native done-healing-stage range for the four healer families (MAGIC, or classNONE with an explicit DB override). This composes native no-RNG base effect ranges, checked current school healing power, class override advertised benefit, actual learned-rank SP/AP coefficient, native level penalty, BONUS_MULTIPLIER times100 order, current recipient healing percent and final DAMAGE spell-mod transform in native float/int order. Advertised benefit is added before its single truncation; signed base+bonus and uint32 output conversions are guarded. A conservative absolute budget checks native base-healing-power fixed/stat/AP sums and conversions before calling its getter, rejecting overflow/cancellation/invalid stat data. Charged/unsupported/context-invalid inputs stay Unknown; no HP/power/charge/cast mutation is used. Readiness copies self-only stage ranges. Nine supplied native-reference contracts and16 original low/high learned-rank cases with16 native base samples each pass, using222 unchanged original rank rows for19 roots and original bonus SQL. The mutable full native SpellHealingBonusDone is used ONLY in uncharged controlled tests. This is before crit, healing-taken modifiers, script finalization, effective/overheal outcome, rotation and sustained HPS/capacity; no automatic start or clear is proved. All 25 profiles remain Declared.

## Current native recipient healing-percent observation

The native current recipient-dependent healing-percent stage is now observed read-only for actual active learned direct/periodic heal shapes in the four healer spell families. Canonical identity, live/current map and overlapping phase, alive/valid HP, friendliness, owner/charm/transport/vehicle absence and relevant aura lists<=256 are required. The pinned SpellPctHealingModsDone percent-only body reads current conditions; the mutating full SpellHealingBonusDone is not used as a preview. INT32_MIN aura amounts are rejected before the native same-effect absolute-value comparison. Finite signed percent values are preserved; no RNG, cast, HP/power/charge consumption or taking-Spell registration is performed. Readiness copies explicitly self-recipient direct/periodic optional facts; these cannot substitute for another recipient, a future state or final healing/HPS. Eight native fixture contracts include Test of Faith HP threshold, traversal/nonfinite bounds, charged-state purity and copied self facts; four original learned healer families also compare another current friendly recipient and reject a foreign phase. This is a percent-stage input, not final amount/crit/taken modifiers/script finalization/rotation/sustained capacity or automatic start/clear. All 25 profiles remain Declared.

## Native attack reset interval and explicit timed opening base workload

Current player and original guard facts now independently copy the native attack reset interval. The read-only helper validates finite field/speed and both native conversions: base uint32 truncation after field/speed, then signed int32 reset truncation after base*speed. It does not reset/advance an actual timer. Missing/zero/invalid reset data remains Unknown for projection without discarding independently valid raw statistics. An explicit inclusive0..120000ms opening base workload counts one immediate swing plus horizon/reset per living active weapon, retaining exact source/age/phase/health/armor checks. Existing production horizon remains0; the caller must establish the actual kill/time budget. Eight contracts include48 supplied native reset references; original normal/heroic guard tests compare actual resetAttackTimer only in tests and restore the old timer, then check a supplied5000ms baseline. No actual attack, special/crit/extra-attacks/parry-haste/future buff stability/heal/avoidance or complete tank/heal/DPS capacity, pre-group provider, automatic start or clear is proved. All 25 profiles remain Declared.

## Read-only native output spell modifiers

The learned-rank scaling fact now independently copies bounded read-only transforms for native BONUS_MULTIPLIER, DAMAGE and DOT spell modifiers. Bonus percentages add, direct/periodic percentages multiply, zero-multiplier skips and native unordered-container iteration order are preserved, with flat applied last. Invalid identity/op/type, more than256 entries, int32 flat overflow or nonfinite multiplier/preview stay Unknown. Matching charged modifiers stay Unknown without borrowing current taking-Spell reservations; raw rank metadata remains available independently. Ten native fixture contracts compare permanent modifiers to original ApplySpellMod only in tests, check coefficient-times100 native float order, zero crossing, negative unclamped intermediate results, original learned-rank binding and snapshot copying. No product ApplySpellMod/RNG/resource/cast mutation is used. This is only three native spell-mod operations, not complete caster/target/class-script output, crit/hit, rotation, sustained mana, tank/heal/DPS capacity or automatic start/clear. All 25 profiles remain Declared.

## Read-only native learned-rank scaling inputs

Learned-rank spell facts now copy canonical native school/damage class, three client effect bonus multipliers, current native level penalty and an optional four-field DB spell/AP override. GetSpellBonusData receives the actual learned rank, preserving exact-rank precedence and native first-rank fallback; absent data remains distinct from an explicit zero field. Invalid identity/school/class/level or nonfinite metadata stays Unknown. Signed finite raw coefficients are preserved for later semantic validation. No RNG, CalcValue, ApplySpellMod, cast or resource mutation is used. Seven synthetic cases include72 native level comparisons; four original-DBC cases include four differing original low/high rank pairs and an original Retribution Aura fallback plus absent shield/Evocation overrides. The private fixture loads the complete unchanged core spell_bonus_data.sql and166 original rank rows for14 roots. The model sanitizer and RDF World retain their own source/binary checkpoints; only a later unexecuted native-test learning-precondition correction differs, while all product and executed test sources match. This is metadata, not final damage/heal, class/target modifier handling, rotation, sustained performance, full production capacity or automatic start/clear. All 25 profiles remain Declared.

## Read-only native spell effect base ranges

Current learned spells now copy three optional native effect base ranges into readiness.
The read-only observer matches pinned CalcValue level/base/die/combo and sequential ALL_EFFECTS then
EFFECT1/2/3 modifier ordering, including signed truncation and reversed bounds. It does not roll RNG,
call CalcValue/ApplySpellMod, reserve proc charges, cast, spend power or grant readiness. Charged,
excessive or malformed contexts remain unknown. BasePeriod is metadata amplitude, not hasted aura timing.
Nine synthetic contracts and ten-class original-rank native comparisons pass, including native reference
samples. First failure was an unbound combo-target fixture; Clang then rejected an impossible uint8
level comparison, now a compile-time native type bound. Both diagnostics remain preserved.
This is base input before coefficients, scripts, target mitigation, crit/hit, effective healing or AI
rotation. Production gear/tank/heal/DPS/sustain capacity, workload/cohort coverage providers, complete
routes/raids/support and automatic native start/clear remain unfinished; all25profiles stay Declared.

## Native pending resurrection decline queue

Two native normal/heroic probes now run actual dead Engine::DoNextAction(nullptr) with the existing
pending-request trigger, actual saved stale offer/current source and real clock. They do not invoke
decline directly, insert queue entries/strategies, use testMode or reset action delays.
The first fixture failed because its uninitialized IterationsPerTick was0, while original dead
strategies, usefulness, shared policy and current owned control were all valid. The fixture now
supplies original production default10 from PlayerbotAIConfig.cpp/conf and restores the prior value.
No product code changed. Native queue processing executes typed decline and original status0 handling;
a genuinely new ordinary Priest2006offer can then be accepted through the existing direct native path.
This is pending-queue decline proof, not automatic queued acceptance of the later new offer, full
PlayerbotAI manager scheduling, network reconnect, fullWorld stale-session injection or full lifecycle.
All681foundation/14native/14selectedSAN cases pass; the12previous lifecycle/source controls remain.
Nine relevant TUs, including actual Engine.cpp, and cleanup are instrumented; core archives are not.
Three current exact1830CPP/header/SQLsource proofs match. The preceding two World regressions retain
their own paired binary/source checkpoint:1829files match current, and only the unused native encounter
test changed. Every product/SQL/executed World-test source matches; no unrelated World rerun just for hash.
Missing/historical/crossmap/restart, broader manual/mixed handling, capacity/full routes/raids/support
and production autonomous start/clear remain unfinished; all25profiles remain Declared.

## Native stale resurrection decline and genuine new offers

Owned automatic waiting bots now have a separate typed DeclineStaleResurrectAction.
The existing constant-time pending-request trigger offers decline before normal acceptance; no new
scanning trigger or native request setter/reset is added. A world/current-map/session/original-death
source must prove that the exact retained original caster session was replaced. Dirty/missing world
roster, foreign phase, missing native map-reference, wrong origin/control or unknown historical
provenance never authorize decline. Current run-wait/control and original map/mode checks remain.
Execute rechecks shared SupportExecutionPolicy and the exact stillpending source immediately before
native CMSG_RESURRECT_RESPONSE(status0); the pinned core clears any request without checking GUID.
The action only clears that proven stale offer through the original handler, retains original death
context, does not accept/resurrect/teleport/release and is idempotent. Exact offer receipt is retired.
Two original normal/heroic native lifecycle cases first stop at the missing typed action. After
implementation they reject dirty/foreign/unlinked sources, decline a genuine old-session request,
remain dead without teleport, then accept an ordinary genuinely new Priest2006offer from the actual
replacement WorldSession and complete native ACK/alive in the original group/instance.
All681foundation/12native/12selectedSAN cases pass;8old death/offer controls and2previous original-session
probes remain. Actual GCD expiry is waited without reset. Actors/positions/resources and original
controlled death/session replacement are supplied; full network reconnect is not proven.
Eight relevant TUs and fixture cleanup are instrumented; original core archives are not.
These are real native typed/direct/DoSpecificAction lifecycle proofs. Pending-trigger integration
is implemented; autonomous stale-offer queue scheduling has not been separately replayed or injected
into the full World test. Controlled normal Keleseth/actual party recovery and owned RDF approach
are regressions with supplied preparation/pull or formation policy, not autonomous start/clear.
SQL is unchanged; the existing fresh native updater fixture remains the verified SQL context,
and fullWorld SQL equality checks remain intact. Missing/historical/crossmap/restart, broader manual/
mixed resurrection lifecycle, production capacity, full routes/raids/support remain unfinished.
All25profiles remain Declared; no new module/addon/core patch/release/deployment.

## Native resurrection original caster-session sources

Native party resurrection offers now retain original value provenance from their actual spell hit.
An own SpellScript observes BeforeHit only when no request exists, then commits in AfterHit only
when the same original dead target/caster context has acquired the native saved request.
The record binds original target actor/session/AI/native death epoch/group/map/instance/phase/mode
and the actual caster session epoch; it stores no native object pointer. The bounded4096actor/AI
store is retired with the existing original death-context cleanup.
Owned unmastered automatic run holds require this source at final native party-offer validation.
Other human/master-directed acceptance keeps its existing policy; this is not universal manual-res
or every resurrection/realm/restart adapter. Missing provenance remains unknown, never reconstructed.
Five native original rank-root bindings are added for2006/2008/7328/20484/50769, preserving other scripts.
The private fixture loads35original native rank rows, applies the own SQL twice and verifies5bindings.
Actual casts in these cases use original Priest2006; this is not physical execution proof for all5families.
Two normal/heroic native probes demonstrate the old code accepted a real saved offer after its caster
received a new actual WorldSession with the same player GUID, including beginning native teleport.
After correction they reject that old source, and an ineffective ordinary recast onto the stillpending
offer cannot refresh it. The fixture waits for actual native GCD expiry without resetting it and republishes
current roster facts. It is actual native session replacement, not full network reconnect acceptance.
All681foundation/10native/10selectedSAN cases pass. The8old controls retain genuine human/headless offers,
caster death after landing, native delay expiry, phase/current identity and original-death/group rejection.
Six relevant TUs and cleanup are instrumented; original core archives are not.
A fresh owned full native updater/dry-run fixture applies the changed SQL through the original updater,
with no live SQL/listeners/deployment. The paired application builder checks the exact source/cache and
preserves the already verified unit-test binary. FullWorld SQL/source equality gates remain intact.
Controlled normal Keleseth/party recovery and owned RDF approach are regressions with supplied initial
preparation/pull or formation policy; no positive production discovery/start/full dungeon or raid acceptance.
Native stale-offer decline, missing/historical/crossmap/restart sources and full broader mixed/manual
resurrection lifecycle remain unfinished. All25profiles remain Declared; no new module/addon/core patch.

## Native tank role predicates and indices

PlayerbotAI's instance tank-role predicates, living tank count and assist indices now use the same
bounded current-map/phase/native-presence/session/world-roster source as the encounter tank getters.
The source join has moved into NativeMapParty; explicit nomination is distinct from unmarked fallback.
GetMainTankGuid requires the observing player, and all known callers supply it, including ICC/BWL/Kalecgos.
The role GUID preserves an explicit absent/dead nomination; resolving a living main tank remains separate.
Assistant flags retain priority, then GUID order. With a known main role, default off-tank indices include dead local tanks;
the explicit living-only variant excludes deaths and compresses the index. Foreign-phase/unlinked
actors and invalid/revoked/session-mismatched sources do not participate. Non-off-tanks receive index-1.
IsBotMainTank selects at most one living headless tank: the actual nominated/fallback main when eligible,
otherwise the first eligible bot off-tank in that order. Human tanks are never assigned bot identity.
Native solo/missing-group observations do not regain an implicit instance main-tank role.
Three mixed5/10/25native cases reproduce old incorrect indices, duplicate bot-main predicates,
phase/map-reference inclusion and ignored dirty/stale sources. Existing nomination, assistant priority,
stable-death and living-compression controls pass on the old implementation.
After correction681foundation and15native/15selected native sanitizer cases pass. The15include the
three new predicate cases, three encounter getters, three snared, three generic/resurrection source
and three healing/mana/protection controls. Initial positions/resources, world role publication and
corpse state are supplied test inputs, not actual death/cast/full encounter or role-swap acceptance.
Eight relevant TUs and fixture cleanup are instrumented; original core archives are not.
Controlled original normal Keleseth/aftermath and owned RDF quiet-route World regressions pass with
the same1827CPP/header/SQLsources and paired native binary. Initial placement/pull or formation policy
is supplied; actual mechanics/recovery counters are recorded. No automatic discovery/start/opening attack.
The existing250ms world role publication and1500ms age remain; no immediate role-flag callback exists.
Caller-specific legacy native group walks, other role/index categories, complete encounter assignments,
capacity, rotations and raid/dungeon lifecycle remain separate unfinished work. Unmarked fallback still requires a living local main candidate and can change when that fallback dies;
this does not create persistent tank assignments. Outdoor paths retain
their existing behavior. All25profiles remain Declared; no release/deployment/core patch/new module/addon.

## Native encounter tank getter sources

EncounterHelpers::GetGroupMainTank/GetGroupAssistTank now have a separate current-instance path.
It uses bounded native current-map/phase membership plus the existing world-published value roster,
checks its1500ms freshness/revocable authority and every local member's exact current session epoch,
and never traverses native world-owned group references/member slots on that instance path.
An explicit main-tank nomination is honored; an absent/dead/foreign-phase nominated tank is not silently replaced.
Without a nomination, the local living native tank fallback is stable in roster GUID order.
Living assist-tank selection excludes the known main GUID and keeps assistant-flag priority, then other tanks.
World role-roster observation now depends on Playerbots Enabled, independently of optional GroupSupportEnabled;
turning support casting off still leaves factual role data for ordinary AI, without enabling support tasks/casts.
Publication remains250ms and source age1500ms. This is bounded observation, not an immediate core role-flag hook;
core GroupScript does not expose a member-flag-change callback in this pinned revision.
Three new mixed5/10/25native cases reproduce old foreign-phase/map-reference-absent main/assist selection,
ignore dirty/session-mismatched sources, support-off publication absence and unstable insertion-order fallback.
Existing current nomination/assistant ordering controls pass. After correction all681foundation and12native/
12targeted native sanitizer cases pass. The12include3tank,3snared,3generic/res-source and3heal/mana/protection controls.
Initial actors/resources/positions and group role flags/world publication are explicit test inputs; this is
getter/source validation, not a proper full dungeon/raid formation, capacity, boss-role swap or raid gameplay proof.
Seven relevant TUs and cleanup are instrumented; original core archives are not.
Controlled original normal Keleseth/aftermath and owned RDF quiet-route World regressions also pass on the same
1827CPP/header/SQLsources and paired native binary. Their supplied preparation/placement/pull or formation policy
and limited encounter/negative-opening scopes remain; actual Frost Tomb/recovery counters are recorded as observed.
Other PlayerbotAI static main-/assist-tank/index helpers and caller-specific world group walks remain unchanged
and require separate audits. No claim all tank-role handling or assignment is complete.
All25profiles remain Declared; production capacity/workload, full routes/mechanics/lifecycle and positive
autonomous normal/heroic/raid/start acceptance remain unfinished.

## Native snared party value sources

PartyMemberSnaredTargetValue has its own selector, independently of generic PartyMemberValue.
Its instance path now observes bounded current native map/phase player membership and never falls back
to the world's group-reference list. Actual map identity/phase/in-world/removal/teleport checks precede
movement-impairment/stealth checks. The nearest eligible peer is retained; self, dead/unrooted/stealthed
exclusions and native LOS are preserved. The non-instance legacy group walk is bounded40.
Three new mixed5/10/25native cases reproduce the old wrong choice for a foreign-phase or map-reference-absent
nearest member, despite another eligible peer. Valid closest-peer and self-exclusion controls already pass.
The fixture supplies initial positions/resources and actual native root state through SetControlled;
it does not execute a root spell, Hand of Freedom, dispel cast or a full class rotation.
After correction all681foundation cases and9native/9targeted native sanitizer cases pass on the same1827sources.
The nine cases include3snared,3generic/resurrection-source and3existing healing/mana/protection controls.
Five relevant TUs and fixture cleanup are instrumented; original core archives are not.
No unrelated fullWorld is rerun solely to attach a new source hash to this isolated selector check;
previous controlled boss/RDF World proofs retain their own prior documented source checkpoint.
Independent main-/off-tank helpers and remaining outdoor/other group-reference paths still need their own
authority/map audits. Production capacity, coordinated utilities, full routes/mechanics/lifecycle and positive
autonomous dungeon/raid/start acceptance remain unfinished; all25profiles stay Declared.

## Native generic party value sources

Generic PartyMemberValue instance selection now uses bounded current-map/phase player membership,
never a fallback to world-owned group references. Local master/healer/tank/other priority is retained.
Current native map/phase/in-world/removal/teleport/GM eligibility precedes role/spell/aura predicates,
including the inherited resurrection/buff/dispel path and native pets. Range and native LOS remain required.
Missing/unknown instance membership does not invent a solo target. The legacy non-instance group walk is bounded40.
Three original native mixed5/10/25fixtures exposed the old bug: each selected a foreign-phase actor and a
player absent from map membership, invoked its predicate, and selected a foreign-phase corpse.
All three local/current controls passed before correction. After correction six native cases pass:
the three new generic/resurrection source tests plus three existing healing/mana/protection selection controls.
Initial actor resources/positions and corpse state are supplied fixture facts. This tests selection only,
not real death, a resurrection/Rebirth cast, offer/acceptance, combat-res coordination or complete spell behavior.
All681foundation cases,6native cases and6targeted native sanitizer cases pass. Four relevant TUs and cleanup
are instrumented; original core archives are not. Controlled original normal Keleseth/aftermath and owned RDF
quiet-route World regressions also pass. Foundation/native match all1827currentCPP/header/SQLsources and
share their current paired binary. The other three proofs match all1826other current sources, including all
product code and tested assertions. Their only later change is the test's member-count property output:
uint8was serialized as a character; current native6now confirms integer5/10/25output instead. Historical
byte values are decoded explicitly, not treated as missing outcomes. Those three proofs retain their own
prior paired binary/source checkpoint; no world rerun is claimed solely for the metric type fix.
The controlled boss scene supplies initial positions/pull and actor preparation. In this control run Frost Tomb
was not observed (reported0) and aftermath resolved without a required recovery delay; no new Frost Tomb or
positive resurrection/recovery gameplay acceptance is claimed from those counters. The RDF scene supplies
initial formation/content/capacity decisions; no post-arrival movement/placement/support pause/AI delay is supplied.
These are scoped encounter/selection regressions, not autonomous dungeon/raid or automatic discovery/start acceptance.
Independent legacy main-tank helper fallback, snared-target selection and remaining outdoor/other selectors still
need their own map/authority audits; this is not a claim that every target selector or group-reference access is fixed.
All25profiles remain Declared; production capacity/workload providers and full routes/mechanics/lifecycle are unfinished.

## Native opening publication and fresh execution boundary

A source-stable world publication now rebinds only the copied readiness receipt's publication number.
The store already retains reports only while every immutable actor/role/control/spatial/group/profile source
is unchanged; any change erases that report. Original report and individual native fact times are retained.
The opening candidate accepts this proven still-current source across different map/world update cadences;
its existing500ms receipt/fact limit and revocable witnesses remain. No timestamp or Ready state is refreshed.
The new supplied value-only regression first exposed the bug:681cases,1failure,680controls passed.
It now proves the current publication is usable while all old native times remain old, expiry still applies,
and changed spatial authority invalidates the report immediately. Native active trades also block opening dispatch.
Two original UK normal/heroic native cases use the actual163-source population/templates and headless actors.
Stationary melee placement, initial health/mana, group/owner boundary and a cached Ready assessment are explicit
fixture inputs. No actual readiness owner/provider is replaced or made Ready.
With that cached input, actual guard selection/usefulness/possibility are positive; immediately before dispatch,
the executor re-observes the real native cohort, remains not Ready and refuses the attack. No new victim,
combat or guard attack is observed. This isolates cached-Ready versus fresh-native-not-Ready execution semantics,
not real capacity adequacy or positive native opening melee/AI combat.
All681foundation cases,21model/report/candidate sanitizer cases,2original native cases,2native sanitizer cases
and the owned RDF quiet-route World pass on the same1827CPP/header/SQLsources. Foundation/native/World share
their paired binary. Six pure or eight native relevant TUs and fixture cleanup are instrumented; core archives are not.
The World again checks all five real AI action contexts reject the current unready/moving opening attempts,
while five native splines retain the original guard goal/same instance and no new pull. Its supplied initial
formation/content/capacity decisions/training/gear and negative execution limits remain documented.
The conditional native executor is implemented; positive actual opening execution/AI combat is still unverified.
Production capacity/workload providers, guarded contact approach, coordinated opening support, full routes,
mechanics, recovery/lifecycle and automatic discovery/start acceptance remain unfinished. All25profiles stay Declared.

## Conditional native UK tank opening executor

The module now registers a typed original-UK opening-pull action/trigger in the existing shared AI contexts.
The candidate selector requires the exact current five-member frame/control/publication, assigned tank identity,
complete honest member Ready reports, cohesion and the complete current opening-pack source.
Native engagement, progressed/unknown instance values, invalid/partial identities, stale facts, revoked source
witnesses, death/ghost/pause/combat and any missing/blocked capacity prevent selection.
Selection follows original spawn priority126047then126048, independent of vector order; a corpse can leave
the other current living guard pending, but an unattackable/cleared target never authorizes an attack.
Eight new pure contracts use explicitly supplied full Ready assessment for their positive value-only selection.
They do not measure real capacity or execute native damage/combat.
The typed executor re-observes the real full native map readiness immediately before dispatch.
It requires the actual quiet, stationary, standing party and current hostile, uncontrolled, unevading,
non-CC original guard in actual native melee range/LOS; the existing AttackAction retains its own policy checks.
Only normal native melee start is invoked and actual native victim selection is checked. No chase, path,
relocation, damage, threat, combat, gear, resource, aura, boss/forge DONE or clear state is supplied.
The waiting-run action restriction recognizes only this typed action and its current task predicates.
The common trigger stops at cached negative readiness; expensive full cohort recapture occurs only on dispatch.
All680foundation cases and20targeted candidate/report/goal ASan/UBSan/LSan cases pass on the same1827sources.
Six relevant TUs and cleanup are instrumented; original core archives are not.
The owned RDF quiet-route World verifies all five actual action contexts and rejected usefulness/possibility/
execution under current unready/movement conditions; five native splines still move to the two original guards,
in the same instance, without supplied post-arrival movement, placement, support pause or AI delay.
Its initial formation/content/capacity decisions, training and gear remain fixture inputs.
This World is negative opening-execution coverage, not a capacity-only negative or positive native melee proof.
No actual autonomous opening pull, opening fight/clear, automatic discovery/start or full route is accepted yet.
Production capacity providers remain absent and all25profiles remain Declared; existing readiness gates keep
the executor unavailable. Guarded pull approach into contact, coordinated opening support, positive native
execution/gameplay acceptance and complete dungeon/raid routes/mechanics remain unfinished.

## Native opening-pack report integrity

Opening-pack reports now retain their complete value-only native source: content/domain/mode/phase,
exact anchors, corpse/respawn observations, actual engaged identities and individual sample times.
Map-store publication validates that source against the exact current staged frame and recomputes the pack decision.
Unknown has no source, goal or engagement claim. Pending/satisfied/in-progress claims must match the complete source.
Foreign map/instance/mode/profile/phase, missing/duplicate/changed identities, malformed data, fake engagement,
future/stale observations, invalid respawn times and contradictory decisions are rejected.
Read receipts revalidate the earliest individual native fact against the existing500ms receipt lifetime;
a newer report cannot extend an older anchor or respawn observation. No source-only1500ms gate was widened.
Four new publication/read contracts expose the bug before validation:672cases ran,4failed,668controls passed.
After correction all672foundation cases,12targeted model/report sanitizer cases and the owned RDF quiet-route World pass.
The route still uses the original two guards; five actual AI actors move through native splines without supplied
post-arrival movement, placement, support pause or AI delay. Initial formation/content/capacity decisions,
training and gear remain fixture inputs. Pull readiness is not Ready and no new pull occurs.
All1825CPP/header/SQLsources match these three checkpoints; foundation/World share their paired binary.
Five relevant sanitizer TUs and fixture cleanup are instrumented; original core archives are not.
The first sanitizer wrapper used a suite-prefix field for a full test-name wildcard, so only8model cases were selected.
The expected12minimum correctly rejected it. The explicit test-filter override selects all4report plus8model cases;
relink reuses only its own unchanged instrumented objects, same source snapshot/seed/cleanup, and retains both receipts.
The prior normal/heroic native corpse/respawn cases retain their own prior source checkpoint.
This fixes observation integrity before future pull issuance. It adds no pull action, capacity provider,
production-enabled profile, automatic start, full route or clear authority. All25profiles remain Declared.

## Native UK opening pack and quiet route goal

The original two UK entrance guards (entry23961, spawns126047/126048) now have a separate current opening-pack goal7.
Their original homes and DB identity/map/mode/phase are checked; current native positions/life/targetability/engagement are copied.
Unique coverage, freshness, phase and finite data are required. A loaded invalid or ambiguous actor cannot hide behind respawn data.
Absence alone is unknown. A current corpse or explicit unexpired native map respawn record is required for a satisfied pack.
This is current pack state only, not boss/forge DONE, kill credit, encounter reward, safe pulling or complete route acceptance.
Eight pure contracts cover exact identities, partial corpses, missing/respawn, duplicates, combat, domain/mode/phase, time and malformed facts.
Original normal/heroic native cases use the actual163-source UK population, original templates and native instance.
Combat and lethal damage are explicit fixture inputs; actual native corpses/respawn records and unchanged first-boss goal are observed.
Four existing normal/heroic forge-order/evade cases remain successful. This is not AI opening-pull or guard combat acceptance.
Map readiness publishes the opening-pack facts separately from overall member readiness.
Quiet first-floor route selection approaches a current guard while this opening pack is pending; only after it is satisfied
does it select the existing forge goal. Unknown or engaged opening packs do not authorize a quiet route step.
Existing aggro/hazard/path/grid/health/cohesion/authority/step-expiry checks remain; no hostile clearance exception was added.
The ordinary-AI owned RDF route regression moves all five through native splines, observes goal7/two guards and the same native instance.
It supplies no post-arrival movement, placement, support pause or AI delay. Overall pull readiness remains unknown and no new pull occurs.
Initial formation/submission policy, training and gear are fixture inputs, not positive automatic discovery/queue acceptance.
New pure tests were initially omitted from explicit CMake and maintained suite registration:660passed but minimum668 rejected the run.
Both registrations were corrected and the failed receipt retained; the minimum and outcomes were not relaxed.
Five checks are successful: foundation/world share all1825currentCPP/header/SQLsources and their paired binary.
Native6/pure8/nativeSAN6 share all1824other current sources, including all product and actual tested case code.
Only the unused World fixture differs: its explicit formation source now carries the exact five cohort identities required
by existing planner validation. These three proofs retain their own prior paired binary/source checkpoint.
The prior World route attempt stopped before entry at the planner's correct rejection of that empty fixture cohort;
its failed receipt is retained. The fixture now supplies its original exact candidates, with age/reason diagnostics.
No capacity is measured/granted and no planner freshness/cohort requirement is weakened.
Four native or three pure relevant TUs and cleanup are instrumented; core is not.
All 25 profiles remain Declared. Executable tank opening-pull authorization/action, actual capacity/providers, full routes/mechanics
and complete autonomous normal/heroic/raid runs remain unfinished. No new module/addon, core patch or live SQL change is introduced.

## Native temporal and generic periodic power inputs

Readiness spell facts now also copy conservative native GCD, cast occupancy, channel/summon duration and generic aura power rate.
Current cast-time preview remains distinct from conservative next-task occupancy; charged reductions are not a future promise.
Timing modifiers and native haste products are bounded before signed conversion; unsigned GCD/ranged additions and flat sums
cannot wrap into short or zero timings. Mod traversal is bounded at256 and malformed data remains unknown.
The generic Aura::Update rate is native ManaPerSecond plus ManaPerSecondPerLevel times current caster level, checked for overflow.
Initial school/spell discounts do not alter this separate native formula. Nonzero NO_TARGET_PER_SECOND_COST is unknown:
original Health Funnel uses special target/effective-heal-dependent self-damage, not a free cast.
This is generic periodic metadata, not recipient count, exact pulse count, aura uptime, channel duration, regen or sustained capacity.
Four new readiness/rate cases and three timing boundary cases retain independent unknowns and nonmutation.
Seven original-DBC native cases cover ten classes/four periodic roots, supplied Power Infusion, explicit original Gargoyle aura
and1000ms native Aura::Update tick(600to570runic), plus actual DG, four-pulse Mana Tide, MD and Tricks regressions.
The original aura and starting pool/update tick are supplied fixture inputs; no AI Gargoyle summon or whole encounter is claimed.
Native Evocation retains its8000ms channel observation. Synthetic and original-DBC sanitizer processes are separate.
Five synthetic or four native relevant TUs plus fixture cleanup are instrumented; core archives remain uninstrumented.
All 25 profiles remain Declared. Sustained performance, actual cohort/content capacity and positive automatic start remain incomplete.

## Native Blizzard rank and ground footprint

Blizzard cancellation now identifies the original native first-rank10 chain, including highest42940.
The former manual list incorrectly included damage helper42938 and omitted channel rank42940.
It counts cached eligible attackers in the current own live native DynamicObject position/radius,
rather than the caster SightDistance circle. Map/caster/phase/finite-positive-radius checks guard the observation.
Missing or unrelated channel/area metadata does not request cancellation. Other class channel logic is unchanged.
Four original-DBC/native cases prove highest-rank insufficient area, caster-side outside-area rejection,
occupied area retention and Evocation-trigger separation. Actual casts/initial pools/positions/cached target are fixture inputs.
True product RED failed exactly2new cases with both controls passing. The initial sight fixture failure is retained.
Selected sanitizer covers two relevant TUs and fixture cleanup; core archives are uninstrumented.
A later test-only normal dynamic-object cleanup/sweep fixes4035bytes/21allocations; no native core patch/suppression.
The controlled ordinary-AI heroic UK World run completed all3original encounters and aftermath.
One frost mage died during Keleseth; all five naturally recovered before the next scene. It is not a death-free proof.
Training/gear/placement/pulls remain supplied, not autonomous routing/queue acceptance.
World product sources match current sources. Its earlier NativeEncounter unit-test cleanup file differs;
1820of1821current CPP/header/SQL match, so this is not a new-binary/full1821-current World claim.
Historical Evocation sample21.868s in World074259 belongs toFrostGUID4, notFire. Damage/movement correlate;
the old four-opcode damage/heal/periodic-power capture cannot establish interruption cause.
All25profiles remain Declared; workload providers/sustained capacity/automatic start/full feature acceptance remain unfinished.

## Explicit fixed-cost mana workload

An optional explicit mana-workload policy is now evaluated by member pull readiness.
It sums supplied cast counts at copied discount-free current costs, plus generic per-second aura costs.
Cost-bearing aura instance counts and per-instance uptime bounds must be explicit; seconds round up per instance.
The remaining-mana reserve rounds up. All sums/products use checked64-bit mana units, without regen credit.
Missing/special/all-mana/non-mana costs, ambiguous facts, inconsistent pools and duplicate learned-spell aliases stay unknown.
Numeric affordability cannot waive existing actor freshness/revocation, native admission, performance or cooldown-schedule checks.
This assumes fixed copied costs for an explicit workload. It does not derive a rotation, future cost growth, recipient count,
actual aura uptime, regen, throughput or sustained capacity. Profiles/providers must supply justified workload bounds.
Seven new contracts cover repeated healer casts, aura multiplicity, reserve and copied-pool integrity, unknown inputs,
overflow, authority/age fences and support-family alias handling. Old policies remain unchanged without this optional input.
Original-DBC native cases additionally check three supplied casts against native learned mana-rank costs for seven mana classes.
The workload is a fixture input, not an observed AI rotation. Existing original DG/four-pulse Tide/MD/Tricks regressions pass.
Synthetic and original-DBC sanitizer processes remain separate. One synthetic or four native relevant TUs and cleanup
are instrumented; core archives remain uninstrumented. The arithmetic header is compiled through its tested callers.
No production workload provider or profile was enabled. All 25 profiles remain Declared; CapacityUnknown, actual sustained
performance, exact-cohort content coverage and positive automatic start/full autonomous execution remain unfinished.

## Native per-cast power without discounts

Readiness spell facts now copy a second native per-cast power observation with current cost reductions ignored.
The original conservative next-cast observer retains its behavior. Both share bounded read-only native formulas.
Negative flat/percent spell-cost modifiers are skipped. School fields are aggregate sums: bounded aura traversal removes
each matching negative school-cost contribution before clamping a remaining negative remainder; positive surcharges remain.
Native pool, health strict affordability, all-mana consumption, rune checks, malformed/overflow unknowns and nonmutation remain.
This ignores current discounts including permanent ones; it does not forecast future cost increases, channel drain,
regeneration, uptime, spell rotation performance or sustained capacity. No readiness/formation permission is granted.
Five new synthetic contracts exercise negative/positive modifiers, copied distinct affordability, invalid metadata,
and simultaneous native aura surcharge/discount aggregation. Existing mixed, strict-health and all-mana cases were extended.
Two original-DBC native cases cover ten classes/four periodic roots. An explicit supplied original Power Infusion aura
checks that the current cost drops while the discount-free observation stays stable; it is not a priest cast or buff-planner test.
Training/base stats remain explicit fixture inputs. The observer changes no health/mana/cooldown or modifier tracking.
Synthetic and original-DBC sanitizer processes are separate; three relevant TUs and fixture cleanup are instrumented in each.
Core archives remain uninstrumented. All 25 profiles remain Declared; actual capacity/automatic start/full content execution are unfinished.

## Bounded native combat spell inputs

Readiness now observes a bounded subset of actual active nonpassive native damage/heal/weapon/resource spell roots,
including periodic damage/heal/leech/energize, absorb, native observed health/power auras. Original Evocation12051 uses aura21/20.
Explicit generic queries retain priority within64facts. A spellbook larger than4096 skips automatic supplementation.
Native first-rank roots are sorted/deduplicated and bounded; actual highest learned active rank, cast/cooldown/power/item/form facts reuse existing native observers.
The53 support-family observations and the117total spell-fact bound stay intact. This is not a complete repertoire or role performance model.
Six new synthetic contracts cover missing default observations, query priority/dedup, passive/inactive/utility filtering, oversized books and deterministic64-selection.
Two original-DBC/native cases cover ten class/race actors with actual highest ranks plus four periodic/absorb/mana roots.
Training/base stats are fixture inputs. Observation does not cast spells, spend health/mana or change cooldowns.
The fixture adds original159rank rows for13roots and corresponding original SpellInfo; its earlier preparation/crash/skip/assertion failures remain preserved.
Synthetic and original-DBC sanitizer processes remain separate. Only two relevant TUs and fixture cleanup per sanitizer are instrumented; core archives are not.
Actual sustained DPS/HPS, mana feasibility, exact-cohort content evaluation, positive native automatic start and full autonomous execution remain unfinished.
All 25 profiles remain Declared; no capacity or execution permission is inferred from learned spells or native stat observations.

## Exact pre-group random cohort source

A random map-coverage Ready result now needs the exact five assessed actor/session/AI identities, assigned roles,
control/spatial epochs, active specs, snapshot generation/sequence/time/query and the original live readiness/control witnesses.
The role planner checks its actually selected proposal actors and reservation participants against that source.
The public production proposal API checks the same initial source before initial reservation/organization.
Different/replaced actors, sessions, AI, controls, specs, samples, role assignments, subgroups or activity versions cannot borrow coverage.
Map-level flags alone remain Unknown. Four native-category map facts or supplied individual capacity cannot identify an assessed cohort.
This is PRE-GROUP source binding only. Group/strategy adoption can retire the original spatial witness.
Do not require that old pre-group witness for later native group operations. Continuous post-group capacity reassessment remains unfinished.
The one-test product RED accepted an unbound Ready map result; other623 tests passed. Seven additional source/replacement contracts are covered.
Ready capacity/cohort values and new reassessment in positive tests are supplied test inputs, not an actual production capacity model.
Current production candidate capacity and cohort coverage still stay Unknown; all25 profiles remain Declared.
Positive automatic native submission, full native/World acceptance, raid producer and whole autonomous execution are not claimed.

## Guarded random formation connection

A bounded request builder accepts only original Wrath normal/heroic random categories, preserves the complete native sorted slot superset,
and assigns the native1tank/1healer/3damage party template. Activity version1 is separate from destination profile versions.
Missing exact-cohort map coverage is explicitly Unknown; native content, individual capacity and actor freshness remain separate gates.
Malformed category/mode/map/version/coverage inputs are rejected without narrowing the category.
World discovery retains existing Ready-profile targets and adds both native random activities. It samples only content-covered categories,
recaptures the exact native category before planning, calls the existing role planner, and submits only an actual complete proposal
through ProposeAutonomousPveRun with its native/durable checks. Successful submission clears that discovery batch.
The current production discovery still supplies CapacityUnknown and no exact-cohort evaluator. All 25 profiles remain Declared.
Therefore this connection does not produce a real automatic run yet. Positive automatic native submission is not verified.
Six new value-contract tests cover both modes, missing/partial/wrong coverage, malformed native shapes, blocked content and stale/revoked actors.
Ready category/individual/cohort values in positive tests are explicitly supplied inputs, not production capacity or content evidence.
The selected sanitizer exercises planner/request/discovery contracts; compiling Runtime does not prove its positive native submission branch.
No new full-world, autonomous clear, gear/capacity model, complete raid producer or performance acceptance is claimed.

## Native raid defensive assistance

Owned-run defensive assistance now uses the current validated five/ten/twenty-five-member roster size instead of a fixed five-member bound.
Every local member must retain the immutable owner identity, subgroup, AI/control witness and actor claim.
The actual hostile threat source must already engage a current living own party member; the responder can still be out of combat.
Quiet targets and opening area spells remain denied; subgroup mismatch, missing map membership and revoked policy deny assistance.
Four new native raid cases exercise actual Player/AI/group references, native threat and Engine melee in original ICC map modes.
The threat-test Creature and ownership/frame boundaries are supplied; these are not original ICC encounter clears, admission or autonomous pulls.
The eighteen-case native/sanitizer set retains four raid observations, two original UK defensive cases and eight resurrection/wait cases.
The preceding full-world party-resurrection checkpoint remains historical; no new full-world or performance acceptance is claimed here.
All 25 profiles remain Declared; automatic production submission, real capacity and whole dungeon/raid execution remain unfinished.

## Original death context for native party resurrection

Automatic owned-run and self-corpse party resurrection now requires a current original native death observation,
the same original instance/map/difficulty, and the existing fresh current-party/session/phase checks.
A new party or missing original death context cannot authorize the old saved native request or start its teleport.
The direct action retains final SupportExecutionPolicy validation. Authorized manual/emergency/cleanup paths keep their existing policy.
Eight native cases preserve current human/headless offers and party waiting while blocking four stale-context replays.
Missing death record is an explicit observation-loss input, not a native AI-replacement/restart acceptance claim.
Full cast-time offer/caster-session provenance, stale-offer rejection/reconciliation, cross-map acceptance and restart recovery remain unfinished.
The native request remains pending on a denied accept; this change does not claim lifecycle completion.
A full-world original Keleseth normal scene followed by supplied postcombat death must independently prove ordinary AI party resurrection.
Gear/training/placement/pull/death are scene inputs; no resurrection cast, acceptance packet or resource grant is supplied.
All 25 profiles remain Declared; whole autonomous dungeon/raid development remains incomplete.

## Native raid roster frames

Owned, staged, recovery and readiness frames now accept native five-member dungeon and ten/twenty-five-member raid shapes,
using pinned profile version, native difficulty/mask, shared existing baseline roles and at most five actors per subgroup.
Subgroup is part of immutable owned/source identity and recovery. Source changes or revoked witnesses cannot preserve old readiness.
The map-owned observer scans at most128 native map actors, verifies every current local actor/subgroup and preserves unknown capacity.
It never traverses mutable world-owned Group member lists on a map thread.
Four native cases use original ICC map631, actual Player/AI/group references and supplied committed ownership:
10/25 normal and heroic. Missing actor, local subgroup change and wrong mode are rejected; readiness remains not Ready.
These are roster/observation checks, not native raid admission, DB commit, travel, tactical execution or autonomous clear.
RDF stays exactly five; UK-specific route/corpse/muster and current five-member provisioning are not promoted to raids.
All25 content profiles remain Declared; automatic production submission and profile-specific capacity are still missing.

## Native quiet instance health recovery

Quiet local uncontrolled headless instance teams can request ordinary native food below the existing preparation health floors:
90percent for current tanks/healers,80percent for others. These constants are shared unchanged with pull-readiness.
The current party/map/phase/lifecycle observation and no-master/pause/held-run/combat/movement/vehicle/transport/trade exclusions
are shared with the existing healer-water demand. Actual carried usable food is required; original eat checks/cost/aura remain native.
Stable strategy-owned food trigger priority4.4 does not override existing owned-run26.1/26.2 recovery or grant movement/pull/readiness.
Native17 cases include three automatic-food positives, seven health boundaries/scope negatives and the original seven healer-water regressions.
Preceding-product RED and native direct-item positive controls independently demonstrate the missing decision.
The original failed pre-Skarvald World and fixture/compiler failures remain preserved; no timeout, resource threshold or expected result was relaxed.
Current controlled heroic UK and owned RDF regressions are supplied-input scenes, not autonomous clears or full capacity acceptance.

## Native passive combat constraints

Combat passive-mode changes invalidate the old context/control authority and readiness request immediately,
even when native tank/healer/DPS flags are unchanged. Noncombat passive changes and auxiliary DPS preserve existing semantics.
A shared bounded sorted-name/data-quality constraint rejects known passive and empty engines, keeps absent/malformed data Unknown,
and is applied in formation, discovery and current map role-readiness. Native pre-group build classification remains independent.
Compatible strategy names do not establish profile capacity, human intent, readiness, native admission or pull permission.
Three preceding-product RED cases, all611 foundation cases and27 selected sanitizer cases verify the bounded change.
The current heroic World run failed at the original120second pre-Skarvald recovery gate after Keleseth passed.
Frost mage health remained below80% while healer mana recovered fully; no Skarvald/Dalronn or Ingvar fight occurred.
The failure is retained, no threshold relaxation or rerun is substituted for a fix. Quiet legacy health recovery is the next task.
The owned RDF approach/supply/rest World scene is a supplied-input positive regression, not an autonomous clear.
Current configured-solo sustain/attribute/strategy inputs are exported for calibration; no production capacity evaluator or submitter is added.

## Native capacity sustain and strategy observations

Native sustain and active combat-strategy observations are verified as data only.
Current primary attributes, both native mana/second fields, recent-mana-use state, prevention,
and the actual server multiplier (including low-level boost) are copied on the actor map.
Interrupted regeneration is the five-second recent-use rule, not a combat-state alias.
Zero server regeneration remains a valid observation; nonfinite data remains Unknown.
Bounded sorted combat-engine names expose passive behavior even while the healer role mask stays unchanged.
Human sessions have no promised automatic combat behavior. Empty observed engines remain distinguishable from unavailable data.
Original level80 class/race creation, supplied native spirit modifier/recalculation/removal, and native strategy mutation are tested.
The configured-solo World exporter now includes these fields, but has not been rerun for this observation-only change.
No CapacityReady, content-profile readiness, autonomous submission, movement or pull authority is granted.
The preceding controlled three-encounter heroic UK and owned-route proofs remain historical checkpoints;
no full World or complete dungeon/raid acceptance is claimed for the new source checkpoint.

## Native quiet unclaimed healer rest

Ordinary food strategy now has a narrow additional healer-water demand for a quiet local
unclaimed headless dungeon/raid team: actual healer MANA below existing70 floor, no personal master,
pause or automatic PvE hold; bounded current NativeMapParty(max40/scan128), at least2localmembers,
all local members headless with AI/no master/pause/hold, alive, not fighting/moving/flying/mounted,
in a vehicle/transport, charmed or trading. Actual usable carried water is required. Priority4.3
requests the unchanged native drink action/checks/cost/aura/duration. It grants no item/resource,
ready status, move/pull, group ownership or world-roster permission. Existing owned-run26.x rest
retains precedence and there is no fallback for missing owned readiness. Human local peers,
controllers, outdoors, DPS thresholds and absent supply/active combat keep their prior behavior.
PveResourceTargets shares existing70healer/40mana-DPS floors with PvePullReadiness; numbers unchanged.

Actual product RED073556883284:6native/.475s, exactly1failure; automatic rest absent while native
manual item-use positive control worked, five scope negatives passed. GREEN adds exact70boundary:
7native pass with automatic native5350 consumption and no manual positive-control fallback in
that successful case. Retained earlier073111 abort was fixture initialization/cleanup, not product
RED. Native Engine needs original10 iterations, supplied/restored. Core TestPlayer's lightweight
RemoveFromWorld skips Player inventory traversal; owned fixture now detaches all native items
(bags recurse) before actor deletion, without a core patch or gameplay outcome suppression.

Controlled heroic065805 failed before Ingvar at original120s between-encounter HP/mana readiness.
Diagnostic071213 passed450.396s without a product correction; that rerun alone did not resolve
an intermittent failure or establish its unique cause. The targeted automatic decision gap is
independently demonstrated and corrected. Current full heroic rechecks all3original encounters,
native aftermath and unchanged120s role resource requirements. Placement/pulls/training/gear
remain supplied. Current owned RDF route still moves5/no new pull/pullReadyfalse and native
artificial-damage/mana-rest behavior. Private services stop.

A read-only native configured-input TSV records actual untargeted statistics, weapon/school data,
19equipment facts/enchantments/random property/suffix, talents/glyphs/active known spells and
selected config/strategy names. It is explicitly configured_solo, before group behavior; not a
live group-combat policy, measured DPS/HPS, readiness or complete calibration model. Preparation
CSV records actual resources/supplies/AI role/state without granting effects; its OBS_MOD_POWER
flag is not every possible drinking aura. Existing outcome thresholds/deadlines are unchanged.

Current exact1818CPP/h/SQL match foundation606, native7, selected7units+cleanup ASan/UBSan/LSan7
(core archives uninstrumented), full original heroic3boss sequence and owned RDF route.
All25profiles remain Declared/autonomy off; production proposal/capacity/full routes/lifecycle/
raid ownership/full-content acceptance remain unfinished. No new module/addon/core patch/liveSQL,
PR/base merge/release/deployment.

## Native instance healing selection

Common healing/shield/mana-assistance/protection selection now observes the actual current
owner map for dungeon/raid groups, including human-controlled peers. It uses existing bounded
ObserveCurrentMapParty(max40, at most128 registered players), with no world GroupReference
fallback on Unknown/absent observer/overflow. Native pointers remain within this map-owned call.
Current map/phase/group/presence precedes health/mana/pet/role/attacker reads. Focus healing
resolves only the observed local roster, retains explicit focus semantics and rejects >40 names;
no eligible focus never falls back to another patient. Outdoor/BG group traversal remains bounded
at40 and applies current map/phase/presence filters before state. A missing group retains the
previous self-heal/empty-assistance behavior.

PartyMemberValue::IsTargetOfSpellCast also observes the current instance-map roster before
reading actual preparing/channel state, so absent/foreign-phase healers cannot hide a local
patient's need. It checks target map/phase before corpse lookup. This is native cast observation,
not an action/capacity grant or a complete rewrite of all legacy group selectors.

The retained actual product RED063207658505 failed all3 cases with valid local positive controls
passing. Earlier062910727230 aborted during new fixture initialization(display0/SpellDistance0),
not product RED; original display49/configured28.5 range were then supplied and restored.
The current native5/10/25 fixtures use actual normal5/raid10/raid25 map difficulty maxima,
registered native group/map/grid objects, actual human/headless identities and bot AIs. Supplied
patient resources/coordinates, phase/membership changes and attacker inputs test selection.
An original2061 native preparing Flash Heal is supplied only as cast-observation input; exclusion
of its caster after phase/membership change and absent observer is checked without fake spell state.
These are not actual automatic raid admission, raid healing throughput, boss/route or capacity proof.

Current exact1817CPP/h/SQL match foundation606, native3, selected4units+cleanup ASan/UBSan/LSan3
(core archives uninstrumented), and two full World regressions: controlled original two-enemy
RDF defense plus basic-gear quiet movement/provisioning/artificial damage/native mana-rest.
All five survive the controlled native fight; original two enemies die, combat ends and native
postcombat resources reach their role thresholds. Initial enemy engagement and factory gear are
supplied. No actor combat actions/heals/resource grants occur during the observed fight/aftermath.
Private services stop. This does not grant autonomous initial pull or full dungeon/raid clear.

All25profiles remain Declared/autonomy off; production proposal submission, calibrated capacity,
full routes/lifecycle/raid ownership/content acceptance remain unfinished. No new module/addon,
Core patch, productionSQL, PR/base merge/release/live deployment.

## Native structural role equipment constraints

Current native item facts now enforce structural role equipment constraints before formation
and during owned map readiness. The predicate uses original core class/slot/item enums and at most
19 equipped facts; it retains no native pointers. Known native use failures or broken equipment
deny. Partial/template/ownership/durability-integrity/class/role uncertainty stays Unknown.
Assigned warrior/paladin tanks require an actual armor/shield offhand; held-in-offhand books and
other subclasses do not qualify. Death knight/druid tanks and non-tank loadouts do not inherit
this shield requirement. Structural Ready is not complete loadout quality, DPS/HPS, capacity or
pull permission.

Formation evaluates these constraints only after existing identity/freshness/control checks;
a supplied Capacity=Ready cannot hide a known shield failure or unknown native observations.
Discovery excludes known NotReady equipment while all retained candidates still have
Capacity=Unknown. Map readiness adds required offhand16 for warrior/paladin tanks and publishes
negative/Unknown GearConfiguration only; compatible structural facts never make full gear Ready.

Retained053019255448 is the actual product RED: exactly the two new existing-API cases failed
out of602, while the previous600 passed. Pure fixtures now explicitly supply native class and
structural shield facts rather than relying on class0 defaults; negative inputs still explicitly
remove the shield. Four further cases cover wrong/broken/unusable items, Unknown metadata despite
high item level, non-shield roles and discovery retaining Unknown performance.
The physical native1203 shield case verifies actual proficiency, level, ownership and real
durability loss. The original core can accept a broken equipped shield for Shield Wall CheckItems;
that factual emergency/cast condition remains distinct from structural pull unsuitability.

Noncombat level68 controller fixtures previously claimed supplied capacity while retaining starter
gear without a shield. They explicitly equip original basic2362 if the warrior offhand is absent,
and original one-handed25 if the existing main hand is incompatible/unusable. Retained
World055614113839 failed during setup with native EQUIP_ERR_CANT_EQUIP_WITH_TWOHANDED=13; no game
predicate was bypassed. Native original-mainhand and supplied-mainhand/shield/factory metadata
records these inputs. Pinned item2362 is level1/armor5/durability20; item25 is the original required
level1 Worn Shortsword. Both have all stat values0. No stamina/mana or measured capacity is granted,
and no product test-only bypass exists.

Retained World054209396305 failed PREcombat at the combined60s original-buff/full-health check,
Fire4865/4896 HP, all5 alive/quiet. Independent combat now uses the existing60s buff observation
and existing90s initial resource window for FULL100% health and native70/40 mana. Overall60+90
and full initial health are retained. The separate artificial damage probe keeps its original
combined60s buff/full-health,45s damage recovery,min65% healer mana and30s native-rest assertions.
A per-actor buff TSV exposes actual original-aura/health state.
Retained World060603301636 completed full initial preparation but failed PREcombat because the
original guards were40.1627/40.5702m from the stationary native staging point, outside the40m
fixture input envelope. Independent controlled engagement now includes one6m native living-route
step(46m envelope), still requiring actual LOS, original identity and a complete native enemy
chase corridor<=60m. It records actual supplied engagement distance; no player movement/pull
permission or combat/death/survival/postcombat outcome was relaxed.

Current exact source matches foundation606, native physical1, selected6units plus cleanup
ASan/UBSan/LSan22 and two full World cases: native-factory controlled two-enemy episode plus
basic-shield RDF quiet approach/provisioning/original damage-rest probe. Services stop normally.
The whole feature remains incomplete: all25profiles Declared/autonomy off, no production proposal
submitter, calibrated tank/heal/DPS capacity, autonomous initial pull/full route/completion,
mixed/raid ownership or full-content acceptance. No PR/base merge/release/liveSQL/deployment.

## Native owned original engagement and aftermath

The current controlled owned normal-UK episode follows every actually engaged original native
creature, not just the initially selected target. Per-peer ThreatenedByMe observation is bounded32;
the episode retains at most16 GUID/spawn/entry records, no native pointers. Native canonical
CreatureData and actual IsEngagedBy are checked. Unseen disappearance, identity change or overflow
fails. A previously observed native corpse may despawn normally; an observed living return clears
its death witness. Under the unchanged90s combat deadline all observed sources must die and all
five living actors must leave combat with empty native threat references.

Current World051643127857 passed1/166.491s: original guards126047 and126048 both died, all5survived,
observer3 rejoined, all3mage AIs landed native damage (9/14/9 positive events to the initial target).
The party then reached the measured postcombat role-resource thresholds in6.031s:
tank/healer health90%, damage health80%, healer mana70%, caster damage mana40%.
Tank health rose13271->13687/15164; healer mana8682->9118/10071 through native play.
These are resource thresholds only, not full-health/full-mana or pull/capacity authorization.

The separate --controller-rdf-party-defense-episode mode retains actual native level68 factory
equipment, conjure/trade, original priest-ranked Fortitude on all5 and full health before combat.
It observes native initial resource thresholds and supplies no artificial precombat damage.
Original enemy AttackStart and one observer CombatStop remain explicit controlled combat inputs;
no actor attacks/casts/damage/heals/resource changes are supplied during the fight or aftermath.
The prior artificial70% damage/min65% healer-mana/rest30s probe is unchanged in its own mode.
Retained World050556875721 failed PREcombat because all8damage episodes recovered while healer
mana never fell below66%. It is a failed stress probe, not a product combat failure or a pack proof.
Earlier17d World045437986935 passed that separate recovery probe and one-source defense.

One1815CPP/header/SQL checkpoint matches foundation600, native regressions30 and World1.
This change extends the maintained native fixture/driver; product AI is unchanged from17d4142.
The earlier selected8-unit ASan/UBSan/LSan food-topup proof remains a prior-source checkpoint;
no full World or current whole-source sanitizer result is claimed here.
All private services stopped. This is controlled defense through a two-source engagement and
postcombat thresholds, not autonomous initial pulling, full route, generic capacity, human/mixed
or raid ownership, dungeon completion/reward/exit, or production automatic formation/queuing.
All25profiles remain Declared/autonomy off; whole feature incomplete, no production proposal
submitter/calibrated capacity assessor, no PR/base merge/release/liveSQL/deployment.

## Native owned post-buff food top-up

A completed meal does not permanently satisfy quiet owned preparation: an original stamina/health
buff can subsequently raise the native maximum health. The regular food trigger now recognizes
a current health deficit above the ordinary pull-health minimum when the exact fresh owned
five-member cohort is quiet and a genuinely usable carried native food item exists.
Current owner/control/session/spatial witnesses, coherent map-readiness, living headless members,
no active encounter/combat/master/pause and native item usability remain required.
This is recovery demand only; no pull, movement, readiness/capacity or spell permission is granted.

Retained World043750932716 measured the actual original Fortitude effect after completed meals:
three mages gained700 maximum HP and did not restart eating; final health4901/5326,4761/5386,
4191/4866. The supplied repeated70% environmental damage probe failed its existing45s deadline
before the defense fight. Its samples and failed outcome are retained, not relabeled a clear.

The focused native regression uses explicitly supplied max-health+700 to isolate the decision.
It does not claim a native aura/cast in that setup; the prior full World supplies that separate
original-aura evidence. Native044831908176 is the actual product RED at the exact demand assert.
The preceding044540001875 failure was an unrelated standalone-fixture item initialization issue;
the native food case now loads its original item templates without test-order dependence.
The corrected product passes the same assertion, full-health and autonomy-off top-up negatives,
and the existing actual food/refreshment/item-use/expiry checks.

The geared full-World comparison now observes original priest-ranked Fortitude on all five
actors and full native health before supplying its separate artificial damage episodes.
It supplies no buff casts, native heals, mana changes or observer combat actions.
The original damage/recovery deadlines and actual combat outcomes remain unchanged.
The level68 PlayerbotFactory equipment is an explicit pre-scene input with logged item identities.
The earlier starter-inventory defense run ended in native tank death and is retained.
Current World045437986935 passed1/250.736s on the same frozen source and native binary:
actual level68 controller-owned1/1/3 party, original Fortitude on all5, actual conjure/trade/
food/healing recovery, three explicit70% environment-damage episodes for4patients.
Healer mana began70%, reached60% through native play; native rest completed20.655s after
the observed deficit. The original source spawn126048 (35928HP) died after about33s;
all5actors remained alive, the threatened observer rejoined, and all3mage AIs landed native
damage (7/23/5 observed positive damage events to this source). Services stopped normally.

The original PlayerbotFactory's actual level68 gear is an explicit pre-scene input; original
nearby enemy AttackStart and one observer CombatStop are supplied controlled combat inputs.
No observer attacks/casts/damage/heals/resource changes are supplied during the fight.
This proves one current owned defensive fight and recovery scene, not autonomous initial
pulling, all linked enemies cleared, postcombat recovery, general capacity, a full dungeon,
mixed ownership, raid or production automatic formation/queue selection.

One1815CPP/header/SQL checkpoint matches foundation600, native1 and8selected units plus cleanup
ASan/UBSan/LSan1; original core archives are uninstrumented. The autonomous organizer still has
no production proposal submitter or calibrated capacity assessor; all25profiles remain Declared.
Whole feature incomplete; no PR/base merge/release/liveSQL/deployment.

## Native current-owned party defense

A held automatic bot that is not individually in native combat can now defend a currently
owned five-member party against its exact already-engaged native enemy. The waiting guard
admits only typed melee/DPS-assist/tank-assist actions and explicit single-target nonarea,
nonchain spells. Friendly preparation/manual/emergency scope validation remains unchanged.
This observation does not authorize an initial pull, arbitrary new enemy, area opening,
route movement, organizing, measured capacity or encounter completion.

The predicate reads a fresh current PveRunOwnershipStore owner for the exact observer identity,
group, profile/map, original instance and difficulty. It requires a complete current local
owner-map cohort, matches every session/AI/control witness and shared owner claim, and rejects
human-master/paused/replaced members. Native pointers remain local to the call. At least one
living member must be in actual native combat and have both IsEngagedBy and the exact native
ThreatenedByMe reference to that target. A selected target, encounter state, same-entry actor
or nearby hostile alone cannot grant permission. Phase/cohort loss or revoked owner policy
denies before actual action execution.

Retained native034134382835 is the real product RED: both original normal/heroic UK cases
passed native setup/owner publication/quiet-source denial/party-engagement assertions, but
AllowAction denied the engaged melee and Engine::ExecuteAction returned IMPOSSIBLE. The old
waiting guard required the observer itself already in combat before any attack action could
start. No product gate was relaxed for unengaged sources or uncertain ownership.

The private native scene uses original UK instance and Ingvar source, five light headless
players with explicitly supplied level80/100000HP/placement/role/owner inputs. Ingvar's native
EngageWithTarget(tank) is the supplied engagement; observer CombatStop supplies own threat loss.
This is not a five-class capacity or full combat/clear benchmark. The regular Engine executes
actual melee, sets the native victim and MELEE_ATTACKING state without a supplied observer
attack or damage. Quiet enemy, wrong-phase tank and irreversible policy revocation deny.
Native5143 single-target spell admission is permitted, native2812 area admission denied; no
actual spell cast or healing/damage effect is claimed for those permission assertions.

The existing native-combat waiting path is unchanged. This checkpoint does not prove complete
new-target/AoE arbitration after combat starts, autonomous pull planning, long-distance route
safety, all dungeon/raid mechanics, human/mixed ownership or10/25-member owner frames.
Foundation600, native2 and4selected units plus cleanup ASan/UBSan/LSan2 match one1815CPP/header/
SQL checkpoint. Original core archives are uninstrumented; private services stop normally.
All25profiles remain Declared/autonomy off; whole feature incomplete, no production proposal
submitter or calibrated capacity assessor. No PR/base merge/release/liveSQL/deployment.

## Bounded native candidate discovery

The world-owned autonomous runtime now contains bounded candidate discovery, conditional
on a genuinely Ready content profile and recovered active controller. It visits at most32
random bot map entries per1000ms without copying the entire player map, retaining an ordered
GUID cursor and at most128pointer-free actor identities for a10second profile observation
window. Existing world pool membership, formal headless session, group/invite, LFG state,
admin/save/hold and shared actor claims are checked again for every retained identity before
reading observations. Session/AI replacement cannot inherit an old pending candidate. No
Player, native Group or Map pointer is retained across ticks in discovery state.

Actual local activity is sampled by the existing owner-map readiness publication. The new
FormationAvailability field excludes missing/foreign/human AI, logout, death/ghost/combat,
taxi/transport/vehicle/charm, group/invite, trade, PvP queue, resurrect offer, master/pause/admin
control and dungeon/raid/battleground/arena contexts. Missing map metadata remains Unknown.
This observation is not complete auction/legacy-activity arbitration, gear suitability,
measured tank/heal/DPS capacity, actor reservation, pull authority or native admission.

RequestDiscovery atomically shares an identical current request but cannot replace or extend
a conflicting live profile/version/query or actor-incarnation request. Ordinary owner Request
retains priority and may replace discovery. Dirty/inflight generations retain the existing
publication checks. Candidate collection validates all identities and the128limit before any
request side effect, rejects busy/revoked observations, and leaves stale/missing observations
Pending. Every collected candidate keeps Capacity=Unknown until a real calibrated profile
assessment exists; idle state and known talents do not silently become combat readiness.

Nine new tests cover request ownership/conflicts/expiry/dirty generations, bounded batch
identity validation and native idle-state exclusions using original native Player/Map/session
APIs on the existing light core integration fixture. Native real group invites, PvP queue,
battleground instance attachment even while on a common map, and resurrection-offer state are
set/cleared through their original APIs. Formation remains Unknown
without measured capacity. Source syntax initially exposed a test mutation through a const
witness and private test-map access; the fixture now retains its own mutable revocation source
and obtains its actual TestMap through public player.FindMap. No product guard was weakened.

Foundation600 and7selected units plus cleanup ASan/UBSan/LSan85 pass against one1815CPP/header/
SQL checkpoint. Original core archives are uninstrumented. The world-tick discovery branch is
compiled; all25profiles still Declared, so real Ready-profile production discovery/selection is
not claimed as gameplay-verified. There is still no production automatic proposal submission
or capacity assessor. Random/raid scheduling, human fillers, full routes/mechanics, complete
support/utilities, recovery and whole-feature performance/gameplay acceptance remain unfinished.
Autonomy remains off; no PR/base merge/release/liveSQL/deployment.

## Native Tyrannus Brand automatic reaction

Automatic Tyrannus Overlord's Brand handling now observes the original current instance658
Tyrannus GUID15 and exact69172/69173 aura caster. The shared native identity resolver has a
separate source-only observation for landed effects; existing threat-target callers still
require their actual own threat reference. Losing the actor's threat does not erase the
landed native aura. Wrong phase denies source observation. No nearest-entry/name fallback,
new core/module dependency, aura removal, supplied damage/healing or cooldown reset is used.

The native effect classifier bounds traversal to8SpellInfos, checks actual direct/periodic
heal/damage/weapon/leech/power-burn effects and triggered children, and denies missing,
cyclic/repeated or overflowing graphs and uncertain dummy/script effects. A spell's raw DBC
identity alone is not granted permission. This does not claim exhaustive arbitrary glyph,
aura-proc, scripted or already-landed periodic interactions. Native Barkskin's original50411
trigger child is included in the private fixture and its mitigation remains admissible.

The normal react strategy has a typed source-bound stop reaction. It uses native AttackStop
and interrupts only risky generic/channel/autorepeat spells. Movement and safe casts remain
possible. Action and native spell admission reject new unsafe automatic/assigned/emergency
casts. A current authorized manual intent retains the existing validated exception; a forged
manual intent still denies. AttackAction rechecks the policy at actual attack dispatch.
Source pointers are owner-map local only. Existing native aura/proc children retain their
original semantics. General mid-cast final-admission reconciliation remains a separate gap;
this checkpoint proves reaction-based cancellation, not exhaustive final native cast races.

Original native generic spell scripts, spell_linked_spell69172->69173 and server-only
spell_dbc69173 are loaded from the pinned core into a private reference fixture. Human
control casters without AI cast original Smite585 and FlashHeal2061 against the actual boss
and his actual native tank victim: boss/tank damage and boss/tank healing both occur through
the original proc callbacks. No supplied proc, damage or heal callback is invoked. Linked
periodic aura presence is asserted; periodic damage/healing execution is not yet proved.

After native aura expiry, the same controlled caster receives headless AI. The actual react
engine stops an in-flight normal Smite and native autoattack after the original Brand lands.
New spell/location/melee admission denies without mana consumption, native Barkskin and the
Tyrannus movement action remain allowed, and original aura expiry restores normal admission.
An invalid manual scope cannot bypass safe or unsafe spell/action checks. This is a controlled
single-caster/tank native scene, not autonomous event start, full-party strategy or boss kill.

Retained native025500236996 failed because the fixture requested nonexistent strategy
'reaction' instead of registered 'react' and omitted original Barkskin child50411. Both
fixture inputs were corrected; product missing-data and source guards were preserved.
Earlier Brand control diagnostic failures remain in local evidence; native024109875616
first proved the real original direct damage/heal redirect before AI implementation.

Foundation591, native normal/heroic2 and8selected units plus cleanup ASan/UBSan/LSan2 pass
against one1814CPP/header/SQL checkpoint. Original core archives are uninstrumented. Private
services stop normally. All25profiles remain Declared/autonomy default off. Automatic proposal
production, calibrated capacity, all16dungeon/9raid full routes,63boss/events, complete53support/
13utility coverage, mixed/restart recovery and full gameplay/performance acceptance remain
unfinished. No PR/base merge/release/liveSQL/deployment.

## Original native PoS source observation

The PoS native source resolver now has separate normal/heroic tests on the original
instance_pit_of_saron, boss_ick and boss_tyrannus scripts. The private fixture extends the
original reference data with six PoS template families/difficulty variants, their original
model/equipment/spell rows, three explicit original static spawns and instance658. Vehicle.dbc
and its original seats create Ick's actual Vehicle522. These are isolated reference inputs,
not product SQL or deployment. The observer remains an explicitly supplied single level80
headless test player with100000health, placements and native threat; this is not party capacity.

The native instance and Ick202042spawn register through the original creation pipeline. No own
threat denies Ick, actual native threat permits it, renaming preserves recognition, and phase
or native ClearThreat denies it again. Tyrannus is created from its original template at the
original start-fight exit as an explicit controlled scene input; it is not proof of the real
Rimefang rider/summon/RP chain. Creature::AddToWorld invokes the original instance callback and
registers actual GUID15. Original boss AI Reset keeps him nonattackable and the trigger denies.
The supplied original ACTION_START_TYRANNUS_FIGHT=1 drives the original flag/PC-immunity change,
movement initialization and native43979full heal. No fixture flag removal or boss heal is
inserted. Native NPC immunity stays present. The same positive/name/phase/lost-threat cases
then pass for Tyrannus. No movement completion, autonomous event start, pull or boss kill is
claimed; no lethal damage is supplied.

Retained native020752798194 first exposed that the light ForceInitValues test player lacks the
UNIT_FLAG_PLAYER_CONTROLLED required by original Player::LoadFromDB. Native Unit attack checks
correctly treated it as an NPC against Tyrannus's NPC immunity. The scene now supplies that
original player-initialization flag, preserves/asserts the boss's NPC immunity, and asserts
native player attack validity. Product target/immunity guards remain unchanged.
Retained suite020456542261 stopped before either case because appended PoS script names were
not sorted. Names are now sorted before the first native template lookup or script-ID registry,
never after registration. Earlier private data-preparation runs020225006788/020320265366 also
remain as evidence of header parsing and an overly broad template-to-spawn selection. Model
queries omit column headers; spawn inputs explicitly name the original three intended IDs.
Rimefang's fourth static spawn202135 is not silently claimed as tested.

Foundation591, native PoS2 and5selected units plus cleanup ASan/UBSan/LSan2 pass against one
complete1814-file CPP/header/SQL checkpoint. Original core archives are uninstrumented; private
services stop normally. Source bindings are now verified on both actual PoS difficulty scripts,
with the supplied inputs above. Full vehicle/passenger/RP progression, boss/trash tactics,
autonomous proposals, class capacity/support/utilities,16dungeon/9raid complete routes/mechanics,
restart/mixed reconciliation, concurrency stress and performance remain unfinished.
All25profiles Declared, autonomy default off. No PR/base merge/release/liveSQL/deployment.

## Native source-bound PoS threat targets

PoS Ick/Tyrannus triggers, actions and Ick multiplier now resolve an actual native source
instead of comparing English creature names. Ick uses original map658/entry36476/spawn202042;
Tyrannus uses entry36658 and original instance_pit_of_saron GetGuidData selector15. The native
Tyrannus event is a separate36794spawn201851 and cannot substitute for the real summoned boss.
These facts come from the pinned core enum, instance source and original creature SQL; the
read-only reconnaissance is native-pos-source-recon-20261228T014222978381/receipt.json.

The shared resolver in ThreatHelpers accepts an explicit Spawn or InstanceGuid source. It
requires the pinned native content core/profile/script, current normal/heroic instance, living
registered grouped observer, actual alive/targetable/same-phase creature and that exact
creature's current native threat reference to this observer. Spawn resolution validates
original native CreatureData, difficulty/phase and pointer identity and scans at most8matching
loaded entries; ambiguous/missing/wrong-source observations deny. Instance-GUID resolution
rechecks the original script's current GUID after native threat validation. No nearest-entry,
English-name or event-NPC substitution is accepted. The old name helper remains for unchanged
callers. This is target observation, not action/pull/encounter-clear or raid capability authority.

The existing native normal/heroic UK cases exercise this shared resolver using exact static
Ingvar and actual InstanceScript-registered Dalronn GUID selector5. They reject wrong map,
script, entry, spawn, another boss's native GUID, foreign phase, missing/lost own threat and
invalid source-kind values. Renaming the actual creatures preserves valid resolution. Native
threat addition/removal, positions and spells are explicit controlled inputs, not an actual
PoS fight or demonstrated tank/DPS capacity. Existing native anchor/roar and human-prisoner
rescue cases still pass.

Foundation591, native4 and7selected units plus cleanup ASan/UBSan/LSan4 pass against one complete
1814-file CPP/header/SQL checkpoint. Original core archives are uninstrumented; private services
stop normally. The shared source semantics are verified on actual UK scripts. PoS callers and
pinned source bindings are compiled/instrumented and source-audited, but actual PoS event spawn,
full mechanics and full gameplay remain to be verified in their own native scene. Complete
routes, autonomous proposals, class capacity/support/utilities,16dungeon/9raid mechanics,
restart/mixed reconciliation, concurrency stress and performance remain unfinished.
All25profiles Declared, autonomy default off. No PR/base merge/release/liveSQL/deployment.

## Shared native local party observation for Wrath dungeon AI

The module now shares an owner-map local party observer in Util/NativeMapParty. It scans at
most128current map player references, bounds current local group membership to an explicit
1..40limit, requires the observing actor's actual map registration, and filters current phase,
in-world/removal/teleport state. Dead members remain available for caller-specific handling.
It returns unknown for invalid/oversized/incomplete observations. Native player pointers remain
local to the current map-owned call and cannot be retained across ticks; this is neither a
world roster, group ownership, action permission nor a10/25raid utility implementation.

UK frost-tomb targeting, Gundrak snake-wrap rescuer selection, PoS exploding-orb peer positions,
and Trial of the Champion mounted rider assignment now use the shared observer with limit5.
Their map-owned paths no longer traverse Group::GetFirstMember. The mounted action rejects an
unknown local party before its existing solo-rider fallbacks; PoS/Gundrak also deny unknown
selection. Human actors remain in the local party. Native action, spell, vehicle, item and
movement handlers stay unchanged. No new module or addon dependency is introduced.

The native normal/heroic human-prisoner rescue cases explicitly test actual local registration,
phase exclusion, invalid0/41member limits, an insufficient1member limit and null observer.
The controlled missing-registration input unlinks only the prisoner's native map reference
while retaining the world group reference; it is not a native teleport/cross-map trial. The
observer excludes that prisoner, then the original link is restored and rescue still proceeds.
Existing native tomb aura/summoner/phase/group/tank/healer/target-switch/death checks and two
native anchor/roar cases pass. Placements, learned spells, registration inputs and lethal
native damage remain explicit fixture inputs; no full dungeon combat/capacity is claimed.

Foundation591, native4 and7selected units plus cleanup ASan/UBSan/LSan4 pass against one complete
1814-file CPP/header/SQL checkpoint. Original core archives are uninstrumented; private services
stop normally. GD/PoS/TOC are compiled/instrumented and use the tested observer, but their full
mechanics and gameplay have not been verified by this UK fixture and remain acceptance work.
Complete routes, autonomous proposals, class capacity/support/utilities,16dungeon/9raid mechanics,
restart/mixed reconciliation, concurrency stress and performance remain unfinished.
All25profiles Declared, autonomy default off. No PR/base merge/release/liveSQL/deployment.

## Native UK local party targeting

Utgarde Keep frost-tomb observation no longer reads the world-owned Group member container
or its size from a map-owned AI tick. It scans at most128actors from the current native map,
collects at most5current local players with the same actual group, and requires the observing
bot itself in that local set before examining engagement or prisoner auras. Native pointers
remain local to that one call and are never retained across ticks. An oversized/unknown local
scan denies selection. This is local target observation, not a claim that the whole world-owned
group has at most5members or a new group/encounter/pull permission.

Both engaged-party fallback and prisoner selection use the same local set. Existing native
instance/spawn/threat, phase, actual player-owned summoned tomb/aura, role priority and current
target checks remain. No human confirmation, roster addon or support-toggle dependency is added.
The existing normal and heroic native cases still rescue the actual human prisoner through
registered AI, preserve the tank/healer role restrictions, reject foreign group/phase targets,
and release the original aura after actual tomb death. Two original native anchor/roar cases
also pass. These controlled scenes supply placement, learned spells and lethal damage for native
script transitions; they are not complete dungeon combat/capacity or concurrent stress trials.

Foundation591, native4 and3selected units plus cleanup ASan/UBSan/LSan4 pass against one complete
1812-file CPP/header/SQL checkpoint. Original core archives are uninstrumented; private services
stop normally. The ownership rule is also checked in source: UK no longer calls GetFirstMember
or GetMembersCount. Complete routes, autonomous proposals, class capacity/support/utilities,
16dungeon/9raid mechanics, restart/mixed reconciliation and performance remain unfinished.
All25profiles Declared, autonomy default off. No PR/base merge/release/liveSQL/deployment.

## Native resurrection response execution admission

Native AcceptResurrectAction now repeats the existing SupportExecutionPolicy::AllowAction
immediately before original CMSG_RESURRECT_RESPONSE dispatch, including execution-scope validation
and the current automatic run/corpse admission gate. A packet or cached caster GUID cannot bypass
the fresh immutable world roster/current sender phase checks. Denial retires only that action's
cached GUID; the original landed native offer remains untouched. Authorized manual/emergency/
cleanup scope semantics and ordinary nonowned behavior continue through the existing policy.

The original normal human-party and heroic headless-party native cases first reproduce the
cached-GUID bypass with a real landed2006offer and original corpse-reclaim wait. A dirty roster
incorrectly dispatches acceptance on the old direct action path; the native result can be a
pending teleport, so dispatch is not itself proof of observed resurrection. With the fix, direct cached and
packet retries deny dirty roster/wrong sender phase while retaining the request; fresh world
publication restores acceptance. The heroic case still accepts after the original sender dies.
No native request, timer, resurrection resources, spell cast or handler is replaced.

Foundation591, native22 and5selected units plus cleanup ASan/UBSan/LSan22 pass against one complete
1812-file CPP/header/SQL checkpoint. Original core archives are uninstrumented; private services
stop normally. The two-case RED is retained. The preceding food/refreshment full-world proofs
remain historical proofs for that checkpoint; no new full-world or historical-offer/cross-map/
restart provenance claim is made by this dispatch fix. Indefinite stale-offer reconciliation
remains unfinished, alongside production proposals, complete class capacity/support/utilities,
16dungeon/9raid mechanics/routes and performance. All25profiles Declared, autonomy default off.
One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Native food and combined refreshment recovery

Owned quiet native five-member runs now prepare and distribute actual conjured food as well
as water. The original587/5504 rank chains and42955 refreshment chain are scanned with16ranks
per root; actual current-spec native knowledge, item usability, required-level quality, spell
level and rank select the output. Numeric spell-ID ordering and localized names are not used.
Fresh source-checked owned health/mana recovery26.1/26.2 precedes provisioning and movement.
The original general nonowned recovery priorities stay unchanged.
An80mage can retain Strudel while preparing usable Glacier Water/Croissant for its68recipient.
The two-item own stock floor is separate from encounter capacity. Recipient-compatible stock
is counted using that recipient's native usability; trading disabled skips recipient preparation.

The positive caster-only sitting recovery graph follows at most8native spell nodes. Original
Mana Pie61828 and Strudel58648 trigger separate native health/mana auras; unknown, cyclic,
oversized, nonself, nonpositive or unsupported/charm/vehicle graphs do not qualify. This is native
spell/item observation, not an inserted aura or resource. Typed food preparation23.5 and
food delivery23 follow water25/24 and precede the verified quiet route22.

The existing world operation retains exact source, owner, lease, item GUID/count and supply-kind
witnesses, rechecks original native trade handlers/offer versions and uses original SplitItem.
A combined item requires another usable reserve for both pools; otherwise one real native
combined unit is retained. All current human/master/admin/trading/source/native inventory
guards remain. No direct inventory transfer/count reset, cast shortcut or pull grant is added.

Owned automatic quiet Eat/Drink select an actual carried usable matching recovery item by
native required-level quality and combined-effect mask, then use the original item pipeline.
The native Spell callbacks pass the actual cast item to SupportExecutionPolicy. Only the exact
currently owned carried on-use item/root can qualify for the narrow recovery gate; the existing
scope, reservation, resource and emergency checks still follow. A raw compound root without
that item, another owner, another target or another item spell remains denied.

The original80-only movement/aggro regression scene is preserved. An independent native owned
80/68utility scene uses explicit native knowledge/inventory and controlled70%HP/mana
inputs. It proves actual Strudel2->1 plus original45548/57073 auras through typed DrinkAction,
and native selection/negative permission/reserve cases. Those supplied items and resource
inputs are not evidence of autonomous creation or calibrated class capacity.
The retained utility run000200653629 preserved another expected native fence: learning new
spells revoked the earlier PveAuthority. The independent scene now explicitly proves old-source
denial and obtains a fresh native Request/Begin/Capture/Publish observation and frame before
continuing. The native item/root/source guard remains unchanged.
The retained utility run000844236410 passed actual compound-item consumption and both native
auras, but its sparse fixture's native bot trading flag was0, correctly denying recipient
preparation. The scene now explicitly proves flag0 denial and flag1 usable lower-rank demand,
while preserving the original flag value on cleanup.
The retained first native utility run235331504411 failed the original entry aggro assertion
after a68actor was introduced into its previously80-only scene; isolation preserves both checks.
The retained first food world235317897874 completed creation/delivery and all5movement, but the
post-damage priest's rest was starved by priority22movement/buff cycles at the old4.2rest priority.
The exact30-second assertion is retained; only the already source-checked owned recovery priority
changes to26.2.
The retained world000830237634 handled8single-tank controlled damage episodes while maintaining
the priest at4104/5031mana (81.6%): proactive recovery prevented the old below65%test prerequisite.
The stronger recovery scene now damages all4nonhealers nonlethally by70%native maximum health
per wave. It still requires all patients restored within45seconds, observed actual priest mana below65%,
and a new priest rest completion within30seconds of that first observed deficit. The8wave/60-second movement bounds and native
AI healing/item decisions are unchanged. No heal, mana change, spell or delay reset is supplied.
The separate full native68RDF world observes all3mage water and food creations, original created
GUID delivery through native completion to1water/2food recipients, all5movement within the
unchanged60seconds, and post-controlled-damage priest rest completion within30seconds.
No fixture food/water/preparation cast/handshake/transfer/heal/mana change is supplied there.
Composition/content decisions, level68/59talents/starter inventory and four-patient environmental damage
remain explicit controlled inputs. Pure food/water run automatically in that world; level80
combined refreshment selection/use is covered by the separate native controlled scene.

The retained world004945691158 healed all patients over8waves but tested mana only after each
wave's patients had finished: the priest had already recovered to4101/5031mana. The observer
now samples actual native mana throughout healing and bookmarks the first below65%deficit.
It accepts only a later native rest completion within30seconds of that observed deficit,
while retaining the45-second all-patient bound and8-wave input cap. No fixture mana, healing,
cast, wait or native timing is supplied. The receipt also records minimum observed mana and
elapsed deficit-to-rest time. This removes a late sampling race without lowering the threshold
or extending the recovery deadline.

The retained42-unit address-sanitized world002232150394 exposed an incomplete started rest:
two mages had no remaining native food aura and stopped eating above the general readiness
minimum, leaving a few hundred health missing. The read-only saved-state diagnosis is
native-food-recovery-endstate-diagnosis-20261228T003515106751/receipt.json. The45-second
all-patient assertion remains. A bounded value-only observation now records the actual native
food aura spell/item/apply-time and resource goals of an already started automatic owned rest.
Only original AURA_REMOVE_BY_EXPIRE for that exact observed aura and current source can request
another real item. The original45-second episode budget survives renewal; every attempt must
observe its own native effects. A replacement AI wait, stale frame/control/session, removed
rather than expired aura, or nonautomatic intent cannot inherit this renewal. No native aura
lifetime/resource or independent scheduling delay is changed in production.
The controlled compound-item scene shortens the two actual native aura lifetimes to1ms and
runs the original2ms aura update. It verifies both renewals, then replaces the AI wait and
proves the old rest cannot clear or inherit it. That explicit lifetime input is confined to
the test and is not evidence of full-world autonomous timing.

Foundation591, native30, selected18-unit ASan/UBSan40, full-world1 and selected42-unit world
ASan/LSan3 pass against one complete1812-file CPP/header/SQL checkpoint. Original core archives
are uninstrumented; private services are stopped. Native provisioning/consumption is proved;
complete routes, combat capacity, durable restart delivery, mixed groups,10/25utility frames,
vendor/reagent/repair acquisition and complete dungeon/raid mechanics remain unfinished.
All25 profiles Declared, default autonomy off. No new module/addon dependency, PR/base merge/
release/liveSQL/deployment.

## Native water stock and replenishment

The owned native mage water action now measures the actual usable carried stock and replenishes
below two items. Retaining the last own drink after native trade no longer disables preparation.
The two-item floor is a stocking policy, not encounter mana capacity. Rank selection, original
cast costs/time/inventory limits and exact current quiet five-member ownership remain unchanged.

Stock observations include only currently owned usable nontraded native mana drinks meeting the
required-level quality floor. Backpack and at most four native bags of36slots are scanned;
unknown oversized bags or a count overflow deny new preparation. No bank, fabricated count,
resource restoration, item creation or permission is introduced by this observer.

A verified quiet cohort step now has priority22: after water preparation25 and delivery24,
before optional party buff cycles. The native health, cohesion, hazard/aggro and no-pull guards
remain unchanged. Active owned native rest keeps its exact delay. The retained world232332725478
had3/5moving within the unchanged60seconds while the priest cycled through party buffs;
the tank stayed at5.980812units, so the existing cohort barrier correctly prevented a split.

The original native DrinkAction regression proves actual stock2->1->0 plus reserved-GUID and
quality exclusions. The native owned five-member scene proves demand0/1, no demand2 and default-off
denial using an explicitly learned original5504 and supplied native inventory. Those controlled
fixture items are inputs, not evidence of automatic creation. The separate unchanged full-world
probe still requires actual3mage creation, original two-sided native delivery, all5movement,
post-damage priest rest completion, original instance/group/claims and no new pull.

Foundation591, native29, full-world1 and selected10-unit ASan/UBSan39 pass against one complete1812-file
CPP/header/SQL checkpoint. Original core archives are uninstrumented; private services are stopped.
The initial sparse native29 and selected39 runs232345759938/232406659921 retained a RED at
the new5504 demand assertion: their limited fixture had neither that original SpellInfo nor
the original5350 created-item row. The fixture now loads those original DBC/SQL inputs;
the product action guard and stock assertion are unchanged.
Previous38-unit world sanitizer and five-member wipe/11s-stall evidence remains the preceding
verified checkpoint, not an exact-source proof for this later stock change.

Food/refreshment, vendor/reagent/repair policy, calibrated capacity, production proposal scheduling,
full16dungeon/9raid routes and mechanics, mixed groups and10/25native staging remain incomplete.
All25 profiles stay Declared and default autonomy off. No PR/base merge/release/liveSQL/deployment.

## Native world-thread water provisioning

An owned quiet native five-member cohort can now supply conjured water to its non-mage mana
users through the original native trade handlers. The map AI queues an immutable value request:
exact owner/lease/profile/instance/group/session/AI/control/spatial witnesses and the actual
conjured-water item GUID/entry/count/quality. The request expires within1000ms. Existing
EnableRandomBotTrading=0, human/master/admin control, other trades, combat, transport, changed
ownership, stale sources, unusable items and native inventory limits remain blockers.

The existing world-thread operation queue invokes original PROCESS_THREADUNSAFE initiate, begin,
set-item and two-sided accept handlers. Every stage rechecks the exact source and current native
pair/offer. Accepts echo the partner's actual current native offer version. Money, enchantments,
foreign offer slots and changed item/count deny execution. Only local native trade pointers exist
inside one synchronous world operation; no native pointer is stored across ticks. Cancellation
touches only that operation's still matching native pair.

The route now retains a value-only cohort destination and native goal independently from individual
movement-task deadlines. It may choose the next step only after every member physically reaches
the current step volume. A resting member's expired pending task is reissued toward that same
point; it does not let the tank advance the whole route. Existing native hazard/aggro clearance
remains unchanged. The actual probe also bounds leading advance while any member has not yet
moved4.5units to13units, preserving the original60-second/all5 requirements.

The earlier world225257124337 stopped4/5: the tank had advanced26.987units while the priest was
still at entry. The correct native clearance rejected the priest's longer catch-up path near
actual aggressive guardian23961/spawn126047 at211.413,-63.4692,24.7641. That RED is retained.
The fix retains the cohort step instead of weakening aggro distances or accepting a split party.

The supplier retains usable water. If no other suitable drink exists, the original typed native
SplitItem handler places one unit into a currently empty validated carried slot. Only the exact
observed remaining original stack is then offered. No inventory count, owner, position or resource
is written by this adapter. A failed trade does not undo a legitimate native split or reset state.
Mages prepare their own water and are excluded as automatic recipients, preventing the same stack
from circulating among the mage providers.

The full original native world test observes real DoCreateItem GUIDs and original trade-complete
packets on both headless sessions. The priest physically owns the mage's original created item GUID;
all three mages still retain usable water. The actual owned RDF party also moves via its native
noncombat approach, keeps its original instance/group/claims, stays out of combat and remains
unready for pulls. No fixture item, mana, cast, handshake or inventory transfer is supplied.
Level68/59talents/starter inventory and composition/content assessments remain explicit inputs.

The exact native Drink/Eat scheduling wait is now tracked separately from subsequent timers.
Every independent AI delay writer changes a revision; elapsed countdown preserves it. A later
replacement wait, including one with identical duration, cannot be cleared as the earlier rest.
Only an automatic owned quiet cohort with unchanged current sources can track/wake rest; explicit
nonautomatic execution scopes remain outside this path. Actual positive self food/drink auras
requiring sitting must have been observed. All associated physical health/mana pools must be full;
active native casts/channels, stale/revoked/changed sources or unknown aura scans remain blockers.
The native fixed rest estimate can also expire too early. If its exact delay revision still
matches and its actual native food/drink aura remains active with unmet physical goals, only that
same automatic rest continues with250ms checks. Its new wait revision is retained under the same
source; the45-second episode cap remains. Aura expiry, changed sources, explicit nonautomatic
scope, active casts/channels, a replacement delay or completed resources prevent continuation.
Only scheduling is changed: no cast, GCD, cooldown, aura or resource is changed.
A consumed authorized living ground task uses native SetStandState from SIT and rechecks its source
after that callback. Ghost movement is unchanged. The actual priest rest-completion log is required by the world probe, alongside the unchanged
60-second all-five movement deadline. A separate bounded controlled environmental-fall-damage
episode now creates real healing demand: the original AI must heal the tank, spend native mana,
then use its native water and complete its own rest. The required priest completion must occur
after a new log bookmark taken after healing and the measured new mana deficit below65%.
An earlier148.177-second world pass preceded that stricter bookmark and is retained only as a
limited preliminary proof, not as final controlled-recovery acceptance.
No healing spell or mana change is supplied.

An earlier stricter trace probe221922925826 moved all5, created water with all3mages and delivered
the actual original item via two-sided native completion, but lacked a priest-specific rest wake
receipt. Its RED is retained. The new controlled recovery episode preserves that exact priest
assertion and makes the required recovery demand explicit, rather than relying on random initial
buff/resource timing.

Targeted native diagnostic world223959546557 failed205.503s and preserved exact cause evidence:
the priest's native drink was tracked and its self aura observed, but the unchanged own delay
revision31 reached zero at18037ms before physical completion; the next revision43 did the same
at24389ms. This justified bounded continuation of that same observed rest, instead of dropping
the task when its generic estimate expired. Native assertions and the60/30-second requirements
remain intact.

The earlier native trade world214550565029 failed125.005s: original native transfer4->2 of30703x15
succeeded after native reserve1, but the full-mana priest still held its rest wait at entry and
only4/5 moved. RED evidence is retained; no deadline, membership, resource or native guard was lowered.

Foundation591 including two delay-source contracts, native29 ground/muster/corpse/forge regressions,
plain native-world1, selected38-unit ASan/LSan3 (world1+delay contracts2) and the original actual
five-member wipe/11-second native transfer-stall regression1 pass against one complete1812-file
CPP/header/SQL checkpoint.
The selected scope includes the actual world operation queue/access implementation. Core archives,
including original trade/split/spell handlers, remain uninstrumented. Native physical completion is
proved; a separate durable restart-delivery ACK or general trade acceptance matrix is not claimed.
The first selected sanitizer execution230411462770 stopped at the original RDF join guard,
before this water/rest episode, with its previously used character namespace containing10actors.
That RED and its native controller journal are retained. The independent revalidation preserves
that history and uses a new complete native character/module namespace seeded by the same
original schema/reference preparation. It relinks only the exact frozen38 successfully compiled
instrumented objects plus cleanup against the unchanged native seed; its receipt is separate.
This does not claim that existing actor/restart histories have been repaired.
Private services are stopped.

This is initial owned five-member water provisioning. Single-last-item replenishment, full food/
refreshment/vendor/reagent/repair policy, mixed human groups,10/25raid utility frames, remaining
support/recovery and calibrated capacity/performance remain unfinished. Production proposals and
complete dungeon/raid routes/mechanics remain unfinished; all25 profiles Declared, default autonomy
off. No new module or client addon dependency. No PR/base merge/release/liveSQL/deployment.

## Native automatic conjured-water preparation

Owned quiet native cohorts now expose a typed automatic Conjure Water preparation action.
A fresh exact run/instance/group/session/AI/control/spatial authority and all five living quiet
members are required. The actual caster must be a mage with a native active spell in the original
Conjure Water rank chain. Rank traversal is bounded16; every nonempty effect must be native
self-targeted CREATE_ITEM yielding a usable conjured mana drink. No localized names or numeric
spell-ID ordering choose a rank.

The highest usable known native rank determines the minimum native item required-level quality.
Existing equally advanced usable water prevents unnecessary conjuring. Actual backpack/bag items
are observed with fixed native slot bounds, usability, item count and trade-state checks. Native
required-level is a provisioning quality proxy, not a calibrated mana budget or combat capacity.

The existing normal CanCastSpell/CastSpell pipeline retains native costs, cast time, cooldowns,
item creation, inventory limits and failure handling. The owned-run spell gate admits only that
exact current self-targeted preparation. No arbitrary CREATE_ITEM, reagent/resource injection,
inventory write, native refresh or pull-readiness exception is introduced.

The full original native world probe observes actual Spell::DoCreateItem via its PlayerScript hook.
All three real mage AIs create and retain usable native water while the actual five-member
RDF/DB-controller party performs its verified noncombat approach. The fixture supplies no water,
mana or preparation cast. The original instance/group/claims and no-combat/pull-unknown conditions
remain required. Existing level68/59talents/starter inventory and composition/content inputs are
still explicit; this is not gear/capacity or autonomous dungeon-clear acceptance.

Foundation589, native29 ground/muster/corpse/forge regressions, plain native-world1 and selected
32-unit ASan/LSan native-world1 pass against one complete1807-file CPP/header/SQL checkpoint.
Original core archives remain uninstrumented. Private services are stopped.
The earlier water world attempt failed before owned RDF admission because account81 generated
Pvewarddd/Pvemenddd: native three-consecutive-letter validation set AT_LOGIN_RENAME. Its RED and
private read-only SQL/native-source diagnosis are retained. The fixture now uses a nonrepeating
base25 suffix and explicitly applies the original native create-name checks before saving. It also
asserts that the original invalid names remain rejected. No native guard or timeout was weakened.

This checkpoint prepares each mage's own water. Native world-thread trade to other members, food,
broader mixed-party utilities and complete provisioning remain unfinished. The existing direct
GiveItemAction inventory transfer is not reused or presented as a native trade. All25 profiles
remain Declared, default autonomy off. Production proposals, complete routes/mechanics/calibrated
readiness, remaining support/recovery and performance acceptance remain unfinished.
No PR, base merge, release, live SQL or deployment is claimed.

## Initial native noncombat UK approach

The owned native UK cohort can now start a typed noncombat first-floor forge approach.
A fresh exact original instance/owner/roster/control frame selects the next actual living ordered
forge anchor. The tank's complete native NORMAL corridor supplies a local step of at most6 units;
every participant gets a newly verified native ground path. All five must remain alive, quiet,
healthy and coherent. Current collision, grid availability, nearby actors, native aggro ranges,
scripted triggers and interactive hazards gate the entire cohort before issue and execution.

The exact original entry quest NPC is permitted only with unchanged native source/home/faction,
passive reaction, no script/control/cast/motion and no combat. This is not a general friendly or
passive NPC exemption. Entry position receipt is distinct from hazard clearance. Noncombat walking
does not require pull mana; the separate pull evaluator retains all original mana/capacity/gear
gates. The actual probe asserts pull readiness remains unavailable and nobody enters combat.

Steps reuse the original bounded map-owned movement authority, task serials, deadlines, native
splines and source witnesses. Current pending/moving tasks share one step destination; expired
tasks are freshly planned against the entire current cohort and bounded cohesion.
Blocked forward travel holds position, rather than reverting to entry. There is no attack grant,
teleport, supplied post-arrival movement, resource refill, support pause or approach-phase AI delay.

The full original in-process world fixture uses the real five-member RDF/DB controller ownership.
All five actually move more than4.5 units from native entry and expose active native splines within
the unchanged60-second deadline, retaining original map574/instance/group/claims. Actor level68,
59talents/starter inventory and composition/content assessments remain explicit fixture inputs.
This proves an initial safe approach, not the complete forge corridor, pull, boss clear or capacity.

Foundation589, native29, plain native-world approach1, selected31-unit ASan/LSan native-world1 and
the real five-member wipe/11-second native transfer-stall regression1 pass against one complete
1805-file CPP/header/SQL checkpoint. Original core archives are not sanitizer-instrumented.
Earlier failing approach evidence remains preserved. Private services are stopped.

All 25 profiles remain Declared; default autonomy remains off. Production proposal scheduling,
complete dungeon/raid routes and mechanics, calibrated capacity, legitimate consumable provisioning,
remaining support/utilities, mixed/restart recovery and performance acceptance remain unfinished.
No PR, base merge, release, live SQL or deployment is claimed.

## Ordered forge progress after native corpse removal

Ordered pack progression now distinguishes actual present actors from explicit native pending
respawn records. After a killed forge corpse leaves the world, the map's original respawn deadline
and forge mask can still prove that exact spawn dead. Mere absence cannot. No actor GUID, position,
native clock, respawn deadline or completion state is invented or written by this adapter.

The fallback requires no loaded object for that spawn in any phase, exact original source metadata/
home/difficulty/phase, a fresh observation and a safely future native deadline. Expired/imminent,
ambiguous, cross-phase or contradictory records remain Unknown. Changed original home metadata
also blocks the adapter, because native forge identity is derived from its home position.

The current run readiness store accepts a complete, bounded union of physical anchors and native
respawn records. It rejects duplicate or foreign sources, old/future records, living earlier packs
and pending targets without a real living actor. Optional pack completion still grants no boss/run
completion, movement or pull authority.

Foundation589, native26 and selected8-unit ASan/UBSan/LSan36 pass. Normal and heroic tests use actual
native engagement/damage/death, inspect the original map respawn record, remove only the fixture's
already dead native actor from the world, and verify continued completion without a fabricated body.
They also reject changed source-home metadata. Core archives remain uninstrumented; all three
complete1803-file CPP/header/SQL manifests match this checkpoint. Private services are removed.

This is ordered-route progress observation, not autonomous movement, a bot forge clear or restart
ownership adoption. Automatic production proposals, complete movement/pull routes, calibrated
readiness/capacity, remaining mechanics/support/utilities, mixed/restart recovery and performance
remain unfinished. All25 profiles Declared/autonomy off; no PR/base merge/release/liveSQL/deployment.

## Ordered native UK forge route goals

UK now has a separate bounded ordered-pack adapter for its three forge masters. It selects exact
original spawn identities125904/125905/125903, not the nearest shared entry24079. Native forge masks
1/2/4 mean engaged-or-dead; a pack completes only when its own currently observed native actor is
dead and the corresponding mask is set. Reset reopens that pack. Missing, ambiguous, stale,
cross-phase or inconsistent sources remain Unknown. These optional route packs never replace boss,
reward, outro or run-clear objectives.

Map-owned observation reuses the existing exact-spawn resolver, then publishes value-only ordered
pack decisions/anchors through the current run readiness frame. Store validation requires complete,
fresh, correctly ordered native identities, finite geometry and matching phase; no pointers cross ticks.
This changes observation/planning facts only and grants no movement, pull or combat-capacity authority.

Six new pure pack contracts and one store contract pass within foundation586. Native26 includes four
new normal/heroic cases: original native engagement/death progression and wrong-order/evade refusal.
The fixture supplies native actors and damage; the original forge-master AI and instance script change
all forge state. It is not a bot AI forge clear. Eight selected units plus cleanup pass33 ASan/UBSan/LSan
cases (26 native plus7 policy/store contracts), with original core archives uninstrumented. All three
complete1803-file CPP/header/SQL manifests match this checkpoint.

Dungeon Clear's ordered-forge lesson is credited as an idea reference only (jrad7/mod-dungeon-clear
dced92d7f7b4ddf3582d1d15f0024f0926a0bb57, UtgardeKeepEvents.cpp, AGPL3). No donor implementation,
event tables, module or dependency was imported. Product behavior is independently derived from the
pinned core forge-master AI, instance mask semantics and original creature.sql identities.

The initial native fixture run stopped at its sorted script-name construction assertion and skipped26
cases; the original evidence is retained. Script names were inserted in their correct registration order;
the assertion remains intact and the rerun executes all26 cases.

Automatic production proposals, complete movement/pull routes, calibrated readiness/capacity,
remaining mechanics/support/utilities, mixed/restart recovery and performance remain unfinished.
All25 profiles Declared/autonomy off; no PR/base merge/release/liveSQL/deployment.

## Native-build formation proposal selection

The bounded formation planner now creates an unowned proposal template from up to128 current
headless actor observations and profile-specific capacity assessments. It uses actual active native
build roles and learned spell/support capabilities, selects distinct actors for5/10/25 slots, assigns
fresh raid subgroups with at most5 members and respects explicit subgroup requirements. Existing
group solvers retain their original subgroup-preserving default. No offspec activation is inferred.

Missing capacity stays Unknown; current statistics/talents alone never establish combat suitability.
Stale/future/wrong-profile samples, revoked control/spatial witnesses, human/master/group/death/
combat/native-control states and duplicate GUID lifetimes cannot supply a Ready cohort. The complete
original random category and exact per-map cohort coverage are retained. The template owns no actor,
native group, binding, DB lease or operation ID; normal runtime admission still must validate/submit it.

Twelve new formation contracts plus the existing567 foundation tests pass. Four selected units plus
cleanup pass21 ASan/UBSan/LSan contracts; core archives are uninstrumented. The full original World
fixture now uses the real planner instead of handwritten role assignments and passes native RDF,
all-five death/ground/original-instance recovery and the real11s ACK stall. Content and combat capacity
are explicit fixture inputs; this adds actual composition integration, not a gear/readiness or clear proof.
All three full CPP/header/SQL manifests match this1800-file checkpoint.

The automatic production candidate/profile scheduler, calibrated capacity policies, full routes/
mechanics/support utilities, human/restart reconciliation and performance remain unfinished. All25
profiles remain Declared/autonomy off. No PR/base merge/release/liveSQL/deployment.

## Current native party resurrection roster admission

Native party resurrection permission now reads an immutable, fresh world-published group roster.
The target and the same-map native offer sender must match its current session epochs; dirty/stale
rosters deny permission until republished. The map-owned resolver no longer iterates the world-owned
native group member container. It rechecks roster revision/authority after resolving the native sender.

The existing normal human-party and heroic headless-party native spell fixtures first reproduced
three permission failures each (wrong target epoch, wrong sender epoch, dirty roster). All six now deny
without deleting the completed native offer, then permit again after actual world roster publication.
The heroic case still accepts a completed offer after the sender dies, as the original core permits.
This verifies current roster/session admission, not historical offer provenance or cross-map offers.

Foundation567 and native recovery22 pass. Five selected units plus cleanup pass ASan/UBSan/LSan22;
original core archives remain uninstrumented. All three complete CPP/header/SQL manifests match this
checkpoint. The original two-case RED is retained in native_party_resurrection_current_roster.

Production proposals, complete readiness/support/utilities,16 dungeon/9 raid mechanics/routes,
restart/human reconciliation and performance remain unfinished. All25 profiles Declared/autonomy off.
One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Shared AI continuation of an expired unclaimed corpse ACK

Shared AI now continues an expired unclaimed native corpse worldport under an exact automatic-use
reservation and fresh post-expiry unchanged world roster. Original revision/authority, bot GUID/session,
AI/control/death/group/phase/issuer/destination and native admission remain mandatory. Native hooks
are followed by complete lifecycle/context/destination rechecks. Owned sources keep exact DB fences
and current member-control witnesses. No stale source is adopted or old movement/portal replayed.

The original unclaimed real11s stall failed after actual ground movement with a ghost pending far ACK;
that RED is retained. The corrected unclaimed full World returns through the original portal/ACK to the
same instance. Initial native entry/release and level80 role gear are explicit fixture inputs; actual
route/corpse issuer/portal/ACK are product actions. Four other support coordinators are paused as a
preexisting fixture input, with no ordinary class-AI scheduling delay. This adds shared corpse-return
coverage, not a new automatic-release/wait or mixed-human/full-clear proof.

Foundation567, native22, selected7-unit ASan/UBSan/LSan22, unclaimed World1, owned real11s full-party
wipe World1 regression and selected13-unit unclaimed ASan/LSan World1 pass. Cleanup is instrumented;
original core archives are uninstrumented. Six full CPP/header/SQL manifests match this checkpoint;
mode-specific native audit lines and scope are `native_unclaimed_corpse_transfer_continuation`.
Fresh actor schemas preserve native FKs/reference data and all original fixture histories. The prior
original-core shutdown cache limitation remains documented, without fabricated unbinding or suppression.

Revoked/replaced/restarted/human reconciliation, production proposals, complete readiness/support/
utilities,16dungeon/9raid mechanics/routes and performance remain unfinished. All25 profiles Declared/off.
One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Fresh continuation of an expired owned corpse ACK

A real11s scheduling stall on one original return-worldport packet reproduced a stuck owned
full-party wipe: four bots returned, the target remained an exterior ghost pending far ACK. The
unchanged150s return assertion failed; that RED receipt is retained.

An expired owned transfer now needs a fresh post-expiry controller ownership publication, exact
original run/session/AI/control/context/death/instance and successful original native admission.
Native hooks are followed by actor/lifecycle and complete ACK/destination rechecks. A sealed ledger
flight guard prevents callback reentry, with failed attempts limited to once per1000ms. The original
movement deadline, consumed task ID and portal dispatch are never extended or replayed. A new
value-only ACK continuation records current owner/revision/times and emits a native debug audit line.
No changed/revoked/unknown source is adopted; no synchronous module SQL or schema change.

The identical real11s World stall now returns all5 to the original instance with ordinary wipe-phase
AIs and original final postconditions. Foundation567, native recovery22, selected7-unit
ASan/UBSan/LSan22, full World1 and selected25-unit ASan/LSan World1 pass. Cleanup is instrumented;
original core archives are uninstrumented. An earlier selected World run passed the gameplay test
but failed shutdown with551 bytes/6 allocations from the original core's startup-loaded old offline
actor323 bind. Symbols and failure are retained. The optional fresh actor fixture copies complete114
character/37 module schemas, FKs and native reference/cache data into new namespaces with empty actor
state, preserving all original schemas/bindings/histories. It checks the current cohort independently;
the original core destructor is unchanged, with no leak suppression, fabricated unbind or progress reset.
Five full CPP/header/SQL manifests match this checkpoint;
native audit logs and scope are `native_owned_corpse_transfer_continuation`.

This handles an expired still-owned pending ACK. Revoked/replaced/restarted/human and raw/unclaimed
expired transfers remain separate gaps, as do heroic/full route/clear/readiness/proposal and wider
accepted implementation tasks. Controlled damage/composition/content/starter inventory and the real
stall are explicit fixture inputs; no production performance claim. All25 profiles Declared/off.
One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Actual controller-owned full-party wipe

A separate complete native World case now verifies a full-party wipe under the actual RDF/DB
controller. All five level68/59-point actors die through native environmental damage, release through
their ordinary dead AIs, walk as ghosts and return through native portal/worldport ACKs to the same
original instance and group. Wipe-phase AIs have no supplied scheduling delay or support pause.
No supplied release, corpse issuer, portal placement, recovery ownership frame or health refill.

Every actor must be observed as an exterior ghost, moving more than10m and returning alive without
a corpse/pending managed worldport. Multiple ghosts overlap; native partial-health arrival is observed,
while subsequent ordinary party healing is allowed. Existing role/manual-stay and controlled native
group-disband/known-absence postconditions still run. Production code is unchanged from9df2309.

Foundation567, full World1 and selected25-unit ASan/LSan World1 pass. Cleanup is instrumented;
original core archives are uninstrumented. Three full CPP/header/SQL manifests match this checkpoint;
observations and exact scope are `native_owned_rdf_full_party_wipe`. Fixture times are no production
performance benchmark. Composition/content and native starter inventory remain explicit inputs.

This completes a controlled five-actor recovery proof, not an autonomous encounter/route/clear or
functional gear/capacity proof. Heroic/mixed/restart/transit cases and the wider accepted implementation
remain unfinished; all25 profiles Declared/off. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Actual controller-owned RDF corpse cycle

An actual level68 normal RDF cohort now passes native queue preflight without attempting portal
admission to destinations that native LFG excludes for its level. The complete original category,
content coverage and save/progress/ownership guards remain unchanged; native identities/levels are
rechecked before the original join handler. A new19th native RDF regression covers this path.

The full original World fixture now proves real native RDF arrival and actual asynchronous controller
DB ownership across one actor's native death, real120s party-resurrection opportunity wait, automatic
release, actual ground movement, original portal and far ACK back to the original instance. The five
actors use native level68/59-point training and starter inventory. Composition/content readiness is
explicit fixture input. Other four ordinary class AIs are delayed by fixture scheduling; support/control
stays unpaused. No supplied release, corpse issuer, portal placement or recovery ownership frame.
Original role/manual-stay/native group-absence postconditions remain checked after the cycle.

Foundation567, native RDF19, selected4-unit ASan/UBSan/LSan19, full World1 and selected25-unit
ASan/LSan World1 pass. Cleanup is instrumented; original core archives are uninstrumented. Five full
CPP/header/SQL manifests match this checkpoint. RED evidence and the corrected RDF-versus-portal
level diagnostic are retained in `native_owned_rdf_full_corpse_cycle`.

This is one controlled recovery cycle, not functional gear/readiness, autonomous proposing or a dungeon
clear. Full-party wipe/heroic/mixed/restart/transit cases and the wider accepted implementation remain
unfinished; all25 profiles Declared/off. World times include startup and the real wait, with no gameplay
performance claim. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Original level68 random-normal eligibility

A new native RDF fixture verifies original level68 Wrath normal eligibility: only Utgarde Keep574
is unlocked, while Nexus576 is blocked by its native minimum level. The complete original category
and native LFG lock calculation remain unchanged; no RNG, selection, admission or lock override.
The fixture learns one native role talent from the actual59-point level68 budget; this is protocol
input, not full role/gear capacity. Default level80 initialization and all existing17 RDF cases remain.

Foundation567 and native18 pass; selected2-unit ASan/UBSan/LSan18 pass, plus cleanup with original core
archives uninstrumented. Both native reports record68/574/no override. Three exact source manifests
match; scope/evidence is `native_level68_random_normal_uk_eligibility`. No production code change.

This prepares the full controller-to-UK recovery fixture, but does not yet prove native matching,
physical arrival or a full owned World corpse cycle. All broader implementation/acceptance gaps remain;
all25 profiles Declared/off. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Native owned-corpse release eligibility

Typed automatic release eligibility now requires the current owned UK normal/heroic corpse and
original instance, fresh run/lease/control and all five claims, current native five-actor recovery facts
without combat/block/phase/taxi/charm/vehicle conflicts, current access/admin state, no offer/prevent/
stay/guard and an idle actual native instance event. AutoReleaseSpiritAction rechecks this before its
unchanged native party-resurrection waiting and repop handler. Self-resurrection/spirit healer stay held.

Foundation567 and native22 pass, including normal/heroic five-headless-actor release eligibility under
a declared owner. The native readiness producer samples real actors; original NPC/boss AI engagement
uses a supplied opposing-faction input, and native evade/home movement returns the event to idle.
Actual member combat, original72351 and recovery removal revoke eligibility. Four fixture-precondition
failures are retained; guards/assertions/timers were not weakened. These cases prove policy eligibility,
not execution of release, native120s wait or worldport. Selected6-unit ASan/UBSan/LSan22 pass; no original
core archives. Three exact manifests match; exact scope is `native_owned_corpse_release_eligibility`.

Next is full owned native death/release/return under continuous controller ownership, then complete
wipe/rejoin, pending-transit/AI replacement/restart/mixed humans and resurrection-offer provenance.
Production proposals, full capacities/support/utilities/routes/mechanics and gameplay/performance remain
incomplete. All25 profiles Declared/off; one unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Native party recovery observations across maps

The controller now separately publishes all five current native recovery observations under the
exact owned run/instance/lease. Alive/ghost/combat facts retain session/AI/control/spatial/query/group
sources and1500ms freshness. The frame accepts original-instance actors or a supported UK exterior
ghost on571; missing/stale/foreign/paused/human-controlled/contradictory sources fail closed. Combat is
an observation, not permission. Spatial invalidation removes recovery facts without transferring the
logical owner. Owner removal/pruning retires recovery facts. No new native pointers cross maps.

Foundation567 and native RDF17 pass. Five pure regressions include mixed instance/exterior-ghost facts.
The real DB/native RDF controller case verifies five actual alive/non-combat inside-instance samples
and retirement after spatial invalidation; a full owned cross-map death/return cycle is not claimed.
Selected3-unit ASan/UBSan/LSan17 pass; core archives are not instrumented. Three exact source manifests
match; scope/evidence is `native_cross_map_party_recovery_facts` in the validation JSON.

Next is the owned release/wipe decision using these facts and current native event/actor prerequisites.
Full wipe/rejoin, pending-transit/AI replacement/restart/mixed humans, production proposals, complete
capacities/support/utilities/routes/mechanics and gameplay/performance remain incomplete. All25 profiles
Declared/off. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Owned native corpse-return issuer

The typed corpse-return issuer now accepts a supported UK exterior ghost only under its exact
fresh committed-run ownership, original native death/instance/difficulty/group, current session/AI/
control, all five cohort claims and original roster/run/policy/group witnesses. Movement callbacks
and detached corpse-worldport ACK recheck the owner and existing native source/destination guards.
Unclaimed self recovery remains separate. Only FindCorpse and limited recovery scheduling are enabled;
automatic release/self-resurrection/spirit healer remain held. No free resurrection or forced location.

Foundation562 and native20 pass. The new five-headless-actor native case supplies a declared owner frame,
rejects bare/stale/wrong ownership, then physically moves one normal ground step via the actual issuer
and denies further work after owner removal. The earlier RDF17 suite separately proves production
controller ownership publication. This is not a full continuously controlled World death/release/return
cycle. Selected7-unit ASan/UBSan/LSan20 pass; original core archives are not instrumented. Three exact
source manifests match; exact scope/evidence is `native_owned_exterior_corpse_return_issuer`.

Next: owned automatic release/wipe policy and full controller recovery, pending-transit/AI replacement,
restart, mixed-human recovery, production proposals, complete capacities/support/utilities/routes/
mechanics and gameplay/performance. All25 profiles Declared/off; the one feature is unfinished.
No PR/base merge/release/liveSQL/deployment.

## Native instance ownership during recovery

The controller now publishes a separate factual owned-instance frame before spatial readiness.
It retains the exact committed run, instance, five actor identities/control sources and1/1/3 roles
under the original native cohort/bindings, unexpired lease and run/policy/group witnesses. Death or
spatial invalidation cannot transfer ownership. It grants no action, movement, release or resurrection.
The64-frame store expires observations after1500ms and rejects retargeting or actor/group overlap.
Quarantine/drop/control revocation removes the current owner. Seven new regressions and the native
RDF17 commit-to-arrival suite pass, including spatial-loss retention and pause-loss quarantine.
Foundation562 and selected3-unit ASan/UBSan/LSan17 pass; core archives are not instrumented.
Three exact C++/header/SQL manifests match; exact evidence is in
`native_instance_ownership_independent_of_spatial_readiness` in the validation JSON.

Next is the organizer recovery directive/executor. Full wipe/rejoin, pending-transit/AI replacement,
restart, mixed-human recovery, production proposals, complete capacities/support/utilities/routes/
mechanics and gameplay/performance remain incomplete. All25 profiles stay Declared/off. One unfinished
feature; no PR/base merge/release/liveSQL/deployment.

## Automatic claim hold after control revocation

Automatic out-of-combat starts and configured food-cheat fallback now remain held while an unmastered
headless actor has an organizer RAM claim, including pause/control revocation. Exact current-control
waiting remains separate; a GUID hold grants no ownership/adoption, native movement or recovery permission.
Actual claim release restores ordinary starts. Existing validated manual, human-master, emergency/combat,
survival and preparation behavior keeps its priority.

Foundation555 and native19 cases pass. The new engine test first reproduced automatic probe admission
across pause/resume and then verifies denial until actual claim release. Missing real consumables remain
missing; the real native drink159/430 case consumes the item after control revocation without cheat25990
or invented resource gain. Existing human-controller noninheritance and current party resurrection remain
covered. Selected ASan/UBSan/LSan covers3 product/test units plus cleanup; no original core archives. Three
exact current C++/header/SQL manifests match. Exact evidence/RED/scope is under `native_automatic_claim_control_hold`.
This checkpoint has native19 coverage, not a new full-World cycle; earlier cycles retain their own source scopes.

Next: organizer-owned recovery directives, full wipe/rejoin, pending-transit/AI replacement/restart and mixed
humans, production proposals, complete capacities/support/utilities/routes/mechanics and gameplay/performance.
All25 profiles stay Declared/off. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Earlier deterministic party death decisions

A dedicated native instance-party corpse trigger now checks every1000ms independently of optional
random AI activities. It observes only a grouped headless current dead non-ghost; the existing auto-release
action still applies native party opportunity/offer/prevention/human policy and the original handler.
Self-resurrection retains higher priority. Existing outdoor/BG trigger behavior is unchanged.

Foundation554 and native18 pass. The actual registered normal/heroic trigger stays active with random
activities disabled and rejects living/exterior-ghost actors. The full native normal cycle disables only
optional random AI activities as an explicit fixture input, then requires actual automatic release after
the unchanged120second opportunity wait, ground return and original-instance partial resurrection/body
retirement, without supplied release/issuer/RAM hold/portal placement. Selected ASan/LSan covers13 module/test
units plus cleanup; no original core archives or UBSan. Three exact current C++/header/SQL manifests match.
Exact evidence and scope are under `native_deterministic_party_death_poll`.

Next: owned-run pause/control recovery guards, full wipe/rejoin, pending-transit and mixed-human recovery,
production proposals, complete capacity/support/routes/mechanics and gameplay/performance acceptance.
All25 profiles stay Declared/off. One unfinished feature; no PR/base merge/release/liveSQL/deployment.

## Earlier automatic death-recovery checkpoint

Ordinary native AI now has a full normal-UK death-to-return integration proof: it enters the dead
engine, preserves the real120second party resurrection opportunity, releases through the native handler,
receives the graveyard worldport, walks the checked ground route and returns to its original instance
with native partial resurrection and corpse retirement. No supplied release/issuer/RAM hold/portal placement
or forced victim-engine change. The fixture explicitly delays the other four actors normal actions;
this is distinct from support-coordinator pause, which leaves ordinary class AI active.

Physical death now wakes ordinary AI scheduling before an outstanding living action delay. The normal/heroic
regression proves a60000ms pending action cannot retain combat AI after actual death and a25ms update.
Native spell/GCD/cooldowns remain authoritative. The party wait binds the actual native DeathEpoch and
scans only owner-map actors (bounded128).
An engine state change cannot extend the current native death wait. Foundation554 and native18 cases
pass, including normal/heroic engine-change expiry. The full normal cycle and selected ASan/LSan across11
module/test units plus cleanup pass; core archives are uninstrumented, no UBSan. Current foundation, native18
and selected full-World sanitizer manifests match. The preceding plain full-World cycle is historical and
separately labeled. Exact observations and retained failed fixture assumptions are under
`native_automatic_death_cycle`.

Next: deterministic instance-party release polling, owned-run pause/control recovery guards, complete
wipe/rejoin and pending-transit reconciliation,
organizer-owned RecoveryDirectives, mixed humans and remaining content routes/mechanics/capacity/support.
All25 profiles stay Declared/off; the whole feature, production proposals and gameplay/performance acceptance
remain incomplete. One feature; no PR/base merge/release/liveSQL/deployment.

## Earlier self-return checkpoint

Ordinary FindCorpse AI now issues and executes supported native UK574 corpse return from exterior571.
It requires an exact current native death/original-instance destination, current actor/control/group and
fresh World-roster session witnesses, and refuses organizer claims, stay/guard, prevention and pending
resurrection offers. Geometry never issues permission. Actual complete native ground splines and the
original entry/worldport/resurrection handlers perform the effects. The far-ACK handoff retains only
the issuer's value lifetime; no native pointer or closure is retained. Supported self-return stays active
even with BotActiveAlone0, without granting grind/RPG/travel activity. Native tick checks avoid roster copies.

This checkpoint passes554 foundation and18 native recovery/admission cases. Full native World ordinary
AI returns the ghost by actual ground movement to its original instance, with partial native resurrection
and corpse retirement, without supplied issuer/RAM hold/portal placement. Actual release and four support-coordinator pauses remain controlled inputs; ordinary class AI remains active. The same case passes selected ASan/LSan across10 module/test units
plus cleanup, with core archives uninstrumented and no UBSan. Exact manifests, retained failed passive
scheduling proof and observation scopes are under `native_automatic_corpse_return` in the validation JSON.

Next: automatic release/native death-wait and full party recovery, organizer-owned directives, mixed
human-master behavior, pending-transit reconciliation and all-content corpse routes. Production proposals,
functional capacities, complete53-family/13-utility support and16-dungeon/9-raid gameplay/performance remain
unfinished. All25 profiles stay Declared/off. One feature; no PR/base merge/release/liveSQL/deployment.

## Activity and support execution

Map-owned activity samples use full bot/session/AI identities, sequence guards and freshness. The existing
periodic statistics report world/dungeon/raid activity, map, instance, difficulty, zone and area, plus separate
world-owned queue/group metadata. Bot-only, mixed, unknown, paused, alive/ghost and combat facts stay distinct.
Scoped-action and emergency queue rejection counters cover the server process lifetime.

Shared support tasks carry real spell resources, target bindings and effect evidence through normal, direct,
reaction, prerequisite and continuer paths. Separate native cast/channel, GCD, totem-slot and pet claims prevent
conflicting reservations. Native cooldown observations reconcile forecasts without changing real cooldowns.
An assigned task cannot authorize another family. Manual execution retains the captured native permission and
identity. Movement prerequisites retain their scope. Ordinary casts without a relevant reservation keep their
native admission path.

Eligible emergency heals/defenses require current identity and channel ownership. An admitted long heal can
finish its real cast bar after its short start authorization expires; a control, phase or target-session change
revokes it. Read-only cast previews can use a currently available instant-cast proc without consuming its charge
or registering modifiers on the real cast. Future reservations do not promise a transient charge.

`Playerbots.GroupSupport.Enabled` controls the coordinator and does not enable autonomous runs.
Bot commands are `pve status|explain|release|pause|resume` and
`pve assign <family> <self|player name> [delay seconds: 0-120]`. Nine-locale text SQL is included.
An accepted assignment reports a reservation. Native application/effect evidence is still required; unsupported
or unobserved effects remain pending, partial or unknown. Pause revokes queued work; resume grants no pull authority.
These commands have not passed full gameplay acceptance and are not deployed by this change.

The catalog contains 53 support/personal spell families, generated from `data/pve/abilities.json`.
Native learned ranks, `SpellInfo` and `SpellHistory` remain authoritative. Catalog presence does not implement
all families, utilities or encounters. Item resurrection/self-resurrection and several effect adapters remain open.

## Native observations and encounter corrections

The ordinary class healing engine no longer lets mana conservation veto an existing heal for a living
non-tank at or below configured CriticalHealth solely because the heal has low estimated mana efficiency.
Noncritical conservation stays unchanged; native power/cast admission still decides whether it can execute.
This changes no health, mana or cooldown. Native regression cases check both sides of the HP/mana boundaries.

The private complete-World integration fixture can run equipped1/1/3 Keleseth normal/heroic combat through
native class engines and the original boss/population/scripts. It supplies placement and one tank pull,
then requires actual boss death plus instance DONE, all five alive, and native aftermath resolution without
remaining Tombs or combat. Exact results, failed attempts and sanitizer scopes are recorded separately.
These are controlled cohort fights, with original trash still present; they do not enable autonomous runs,
prove acquisition/travel/routes, establish all class/raid capacities or complete the accepted feature.

Lay on Hands records positive effective healing through an additive module AfterHit binding. Receipts require
the exact native cast, current actor/target sessions, task generation and control/spatial authority. Zero healing
and revoked assignments do not produce success. Native mana costs and cooldowns remain in force.

Mana observations separate native application, eligible recipient coverage, measured resource change and
attributed gain. Flat and percentage energize retain their separate native eligibility checks. GUIDs are fenced
by the assignment's world-roster sessions. Samples retain their baseline, monotonic sequence and maximum power;
a net change or full mana bar does not invent an attributable amount or complete a task.

Divine Hymn and Tranquility children retain actual source-aura/tick identity. Completion requires the native
aura tick count, including an extra initial tick where present. Full overheal can finish a channel without
claiming effective healing. Hymn of Hope and nested Tide pulses use native preparation/execution identity;
Tide also requires the owned new water-slot summon and actual eligible recipients. Ambiguity stays rejected
until the next map update. Item/pet mana adapters remain in development.

Cast rejection runs through native CheckCast after event ownership and before power/cooldown execution.
Aura children do not spend a second assigned action; raw triggered roots retain admission checks.
Zero-time channels preserve their assignment until the deferred event and check authority before effects.
Revocation stops that event from healing or spending power.

Controlled NPC and vehicle casts check actual charm/seat, spell lists, map/phase, readiness/category cooldown
and GCD, and propagate prepare rejection. Razuvious, Putricide abomination and Malygos paths retain native costs
and cooldowns. Full encounter role assignment and vehicle strategies remain in development.

A shared HoR rule excludes chase NPC 36954 on map 668 from bot selectors, explicit casts and pet commands.
The exact native default PetAI also checks retaliation and automatic targets while retaining stance and current
bot ownership. Human casts without AI and custom pet AI keep their own paths. Full HoR waves/chase, AoE planning
and custom/possessed AI coverage remain open.

## Readiness and published authority

Native group membership and human-master selection are separate inputs to the class engine. An uncontrolled
random bot outside battlegrounds now refreshes its default strategies once when its native group GUID changes,
including a bot-only group with no eligible human master. This restores a solo healer's grouped healing strategy
without inventing a bot master. Stable groups retain current strategy choices; the existing human-master admission
and configuration overrides remain authoritative. Leaving the group restores the solo defaults.

A complete native-world integration fixture creates five real characters, waits for their actual async identity
admission, logs them into headless sessions, trains their original level80 talents/spells and equips native items.
It then forms a native group and verifies tank/heal/three-DPS convergence through normal Player.Update/AI calls,
without a supplied master or post-join strategy reset. Stable-group strategy retention, return to solo priest DPS
and acknowledged native tracked logout pass. This is native lifecycle/role-context evidence, not calibrated role
capacity, an enemy AI fight, a route or an autonomous-clear grant. The repeatable tooling is documented in
[the native fixture guide](../scripts/native_pve/README.md).

The full-world selected UBSan process currently stops in the paired core's original packed CreatureLocale/STL
layout before bot login. That failed result is retained; no alignment suppression or core edit is part of this
feature. Separate address-sanitized results have their own narrower scope and cannot claim a clean full-world
UBSan result. Current results and limits are recorded in `cooperative-pve-validation.json`.

Requested map-owned samples include native equipment/durability/enchantments, active talents/glyphs, AI role
flags, health/mana, learned support ranks, cooldowns and available reagents/items. Collection runs at most once
per second with a 1500 ms maximum age; requests expire after 30 seconds. Identity, profile and dirty events fence
old generations. Human samples do not imply a ready response or a promise to execute a spell. Passive talents
can be present without spellbook entries. Healthy values, AI role flags and item level alone cannot authorize a pull;
role, gear, performance, native admission and other hard checks still need their own proof.

Actor owners publish atomic authority witnesses with their sampled identities/epochs. Identity/controller/spatial
changes, pause/reset/destruction, native master changes and lifecycle/gear/spell/spec/map dirty hooks revoke old
values. A new witness never revives old references. Cached and copied readiness reject an explicitly revoked witness.
The group store publishes separate currency: dirty callbacks, changed roster/leader/session/permission facts and
removal revoke old values, while an unchanged refresh preserves them. Changes without a native callback still need
current-state validation by the production run controller.

An aggregate write permit can hold up to 64 immutable witnesses, enough for 25 actors plus group/run policy.
DB workers read only those atomic values before START, each statement and COMMIT. They retain no actor pointers.
The controller must still bind exact current actor/group/access/freshness/lease proofs. Currency is not a native
authority grant; compensation/cleanup writes need their own current run authority and observed native proof.

## Run persistence

The four-table migration and async prepared repository support reservation, renewal, intent, native ACK, release,
restart adoption, consistent snapshot reads and retention. Generation/revision guards reject a conflicting roster
atomically. Restart adoption requires expired ownership and native reconciliation; it preserves outcome, group
binding and human control history. Stored rows grant no current authority. Retention keeps lease generations.
Repository admission requires an async pool and prepared PvE statements. The migration is tested only on a fixture.

Tagged transactions use the existing module database connection. A definite deadlock returns original diagnostics
to the world callback instead of entering the core helper's internal replay loop. Ordinary transactions and native
connection reconnect handling retain their behavior. Consumed batches and untagged clones cannot be submitted.

The world-owned `PveWriteQueue` rebuilds immutable reserve/advance/renew/ACK/release/adopt requests with the same
run/opID. It schedules at most three retries at 100/300/900 ms plus up to 20% positive jitter without a blocking sleep.
One run occupies one of 64 slots. Native validators and atomic permits gate attempts and completions. Unknown commit
or committed stale authority revokes the permit and retains quarantine until explicit reconciliation. The queue
has no native invite, RDF, travel or encounter side effects; those controller paths remain in development.

The world-owned run controller now holds RAM claims before asynchronous lease reads and enforces shared
pool/run limits. It persists separate intents and native ACKs for group creation, raid conversion, each member join
and each member configuration. Native role bits, subgroup capacity and the primary tank flag are observed. Unknown
outcomes retain claims without replay; later assembly changes quarantine the run. Current actor/session/AI and
group facts bind atomic permits. Runtime/config/world hooks exist; no production scheduler calls proposals yet.
Autonomous PvE remains disabled by default. Full profile role/gear/performance/admission proof remains required.

Admission checks native difficulty codes against party/raid size and current leader/group preferences.
World roster currency includes both difficulty fields. These checks do not change preferences or reset instances;
native difficulty selection and complete bind/admission proof remain separate requirements.

Automatic LFG roles use the cached combat-engine flags. A tank or healer may also have auxiliary DPS flags;
conflicting tank/healer flags remain unassigned. Primary role changes immediately revoke old actor authority and
dirty readiness. Automatic actions refuse human-client sessions, and proposal/teleport request submission preserves
native stun/root. Role replies run through the existing bounded world queue with actor session/AI/source authority,
group GUID/roster revision, freshness and access checked at delivery. The native session handler owns role-check
existence and phase. Handler delivery and packet submission do not establish native RDF admission or a role ACK;
owned run/proposal/cohort fencing, phase observations and entry/reset handoffs remain required.

LFG join requests use those same actor/group fences and the typed native session handler. Current automatic-join
configuration, group leadership and native NONE state are checked at delivery. Dungeon demand is read on the world
thread, alongside its producer. One random category is submitted alone; concrete party and raid-browser slots stay
in separate batches. Native options/RBAC/cooldowns/admission remain authoritative. This legacy demand path still
needs queued human demand; it is not the autonomous premade scheduler or a complete profile coverage check.

A shared actor-claim registry excludes legacy automatic organizers before native groups exist. The controller
claims its complete cohort before asynchronous lease reads. Unknown durable/native work and Stop retain claims;
only exact run/boot/authority/revision release follows reconciliation. Short automatic-use scopes exclude admission
during legacy maintenance, support same-thread nesting and reject concurrent use on another thread. They retain no
native pointers and hold no registry mutex during native work. Random maintenance and automatic population/expiry/
no-human logout preserve run claims. Legacy leave and teleport use fenced world operations and native handlers.
Proposal replies also use fenced world delivery without early refresh/reset. Owned cohort ACK, phase/entry handoffs,
scheduler/profile/role/gear/performance proof and full recovery/content acceptance remain required.

The instance registry declares all16 Wrath dungeons and9 raids with174 typed native selectors. Paired native
source hashes are checked during CMake configuration (Python3.10+ is required). Runtime observations check core and
native script identity. Vault encounter states use public native save serialization; its GetData does not expose
them. BossState, Data and SaveState selectors retain distinct semantics. Every profile remains Declared until its
executable route, readiness, mechanics and completion adapters are implemented and verified.

General group support now produces automatic MD/Tricks opener assignments after local context binding.
It selects a current headless bot and the actual local enemy victim only when that player has an explicit tank
assignment. Native cooldown/cast checks, stable GUID choice and existing task precedence apply. One family/tank
assignment is retained for the pull, including uncertain effects across roster/control/plan changes. Formal native
SessionOrigin determines actor kind and caster eligibility. Assignment and final execution reject human-client
attachment before world-roster refresh. These assignments grant no pull, movement or human spell authority.
Automatic incoming-Infest DG and healer-demand Mana Tide planners are wired. Their current verification limits
are described below; complete encounter/family/utility schedules remain required.

Native group assembly is exercised against an isolated CharacterDatabase for5,10and25actors. The adapter avoids
calling the unique main-tank setter with apply=false on an unflagged peer, which would clear the actual primary.
Unexpected foreign designation is rejected before mutation. Native SetLfgRoles changes RAM only; the native leader
DB role0 and the module's durable planned role remain distinct. This fixture is not a full admission/lease cycle.

## Current verification and remaining work

Resumed at the maintainer's request on 2026-12-26. See [the continuation](cooperative-pve-continuation.md)
and [the exact validation summary](cooperative-pve-validation.json). This branch remains an unfinished feature.

The current targetless-healer AI checkpoint passes541 paired native cases,66 native support
cases,16 actual RDF cases and original equipped bot/human party healing variants covering all33 builds.
The human variant, three role/random regressions and four UK physical cases pass ASan/UBSan/LSan
in separate14/4/5 selected-unit processes plus cleanup. All eight full1684CPP/93SQL source manifests match.

A native combat healer with no offensive target previously hit invalid-target/drop-target at relevance99 and switched to non-combat before healing priorities. The native AI dispatcher now enters combat healing for an alive native-combat participant with a healing combat strategy and no conflicting tank role. The shared targetless-healing rule suppresses only the repeated null-enemy trigger; an actual invalid enemy is still cleared and attack is stopped, while combat healing continues. Native combat end restores the normal drop/non-combat path. Damage/tank/conflicting roles retain their old target behavior. This is general class AI engine behavior for bot-only and mixed groups, not a profile activation or role-capacity grant.

The original native class scene covers all33 actual configured talent/trainer/default-AI builds and five original equipped actors. An initial supplied injury is healed by the existing FlashHeal-on-party action through native spell casting, native coefficients/procs/scripts, actual health gain and mana expenditure. With a supplied native hostile combat reference, the actual AI dispatcher promotes the targetless healer and its unmodified default Engine chooses and applies a native caster-owned PowerWordShield. The human variant removes the tank AI entirely and uses a HumanClient session; no human input is automated. Separate runtime regressions exercise actual invalid target cleanup, continued healing, native combat end, DPS/tank/conflicting roles and random-trigger numeric boundaries. Native bot/human cases, human selected14unit ASan/UBSan/LSan, separate4unit role/random sanitizers,5unit physical UK sanitizers, base541, support66 and actual RDF16 all match current full CPP/SQL source. Full native DBC and sparse runtime suites run in separate processes, preserving their initialization contracts. The original unconfigured fixture exposed RandomTrigger infinity-to-int UB; production defaults are multiplier1 and RepeatDelay2000. Product scaling now rejects nonpositive/nonfinite multipliers or unrepresentable probability ranges and preserves representable truncation/minimum-one behavior. The gameplay fixture supplies those real defaults and preserves derived native haste. A prior unobserved one-cast UK control failed to lose health; its exact old miss result was not recorded. The fixture now records native TargetInfo miss conditions, keeps every geometry and landed-damage assertion and requires an actual landed frontal/area witness within64 unforced native casts, without health/cooldown/hit-result resets. No skips/suppressions/core patches.

Whole accepted feature remains unfinished, all25profilesDeclared/autonomyoff. This proves one existing FlashHeal action and one autonomous shield decision with controlled equipped actors, initial resources/injury/combat context and normal module defaults. It does not prove complete UpdateAI scheduling/headless activity cadence, an actual enemy AI fight, sustained healing, tank survival, damage rotations, full support53/utilities13, route/pull/boss clears, all16dungeon9raid gameplay or performance acceptance. Fourteen class, four runtime and five UK selected units plus cleanup are instrumented in separate variants; native core/DBC/priest spell scripts remain uninstrumented. The UK physical fixture still supplies artificial health for geometry comparison, not role-capacity proof. Counts and selected units overlap. Native private runners still need repository portability before final delivery. No PR/base merge/release/deployment/live SQL.

An additional unforced four-case physical sample observed one native normal-Smash control miss, preserved its unchanged health and then required an actual landed control through a subsequent native cast. All geometry and landed-damage checks passed. No random seed/hit override, health or cooldown reset; these are repeated physical cases, not additional unique coverage. The exact roll of the earlier failed heroic one-cast control remains unknown because it was not logged.

Earlier checkpoint descriptions below are retained as development history.

The module observes a full native ground path using actual read-only UK maps, vmaps and mmaps.
It rejects missing geometry, shortcuts/incomplete/short/far-from-poly paths, invalid floor/endpoints,
nonfinite coordinates and unsupported vehicle/transport/air/swim contexts. Work is bounded80m and
32points. Native normalized-segment climb and LOS checks retain collision/height constraints. The
first real short-flat-route case failed under the native smoother remaining-steer-leg slope check;
source review showed the mesh-height offset before that check. The module now checks actual path
segments with the native climb API. The positive case passes for human and headless filters, rejects
wrong floor/NaN/far/ignore-path/native-disable requests, and proves no motion was emitted.

The inverted Ingvar behind trigger is fixed for ordinary mixed/bot combat too. It resolves only the
original registered native threatened spawn in the current instance/phase, requires the current
melee target, evaluates live front/back geometry and excludes tanks. Native tests verify front/back,
changed boss name, unrelated target, role change, ranged distance, phase mismatch and duplicate spawn.
These are geometry and a specific existing AI fix, not a full UK route/tactics or boss-clear claim.
The existing UK strategy now registers a timed roar stop-cast action. It observes the exact native
threatened boss and current normal/heroic roar variants, with actual remaining cast timers. Only an
own generic/channel cast overlapping the visible roar within250ms is considered; native interruption
must actually clear the current cast before success is reported. Actual original Mage Pyroblast and
Ingvar normal roar casts verify the registered action through Engine. No-roar and phase mismatch do
not cancel; a supplied public native executing/reentrancy fence verifies native refusal is not ACKed.
The real short Frostbolt remains, and actual spell-action multipliers allow quick casts while blocking
slow ones. The actual native Ingvar script is now registered too; native spell/instance progression
is used, not a synthetic SpellInfo or a forced successful cancellation. The fixture now repeats normal/heroic on actual native difficulty maps. It verifies42708/59708
Staggering and42729/59734 Dreadful casts, and real5143 Arcane Missiles channel cancellation. Initial
heroic failures exposed missing original server spelldifficulty_dbc overlays in the isolated fixture;
original source rows are now loaded through the native DBC database loader, matching production.
The initial channel pointer was still PREPARING with zero duration. The actual native SpellEvent now
starts it; native CASTING and positive duration are required before cancellation. No forced timer or
spell-state mutation. Generic and channeled normal/heroic casts are proved; roar damage/school lockout,
full boss AI scheduling and a complete fight remain unproved.
The prior committed-stage readiness/consumable/control/RDF/support work remains documented below.

Whole feature incomplete; all25profiles Declared and autonomyoff. Ground path is only geometry, not a safe route volume/hazard/hostile/CC predicate, approach directive, movement/pull permission or boss clear. Specific Ingvar melee behind and timed generic/channel normal/heroic roar reactions are covered; remaining UK targeting, roar damage/school-lockout/full fight coverage, tomb/paired kill/smash/axe tactics and16dungeon/9raid complete execution remain unfinished. Gear/capacity, individual filler/scheduler/progress-aware reuse, utility, recovery and gameplay/performance acceptance remain unfinished. Core archives uninstrumented, no sanitizer suppressions.
No PR/base merge/release/deployment/live SQL.

Native role replies now require their own exact beginning nonce and own revision, actor/session/AI,
group roster/leader/cohort and scalar control/spatial epochs. Another check in the same group, an aborted
check or a duplicate answer cannot consume an old queued response. Other members' native choices
preserve the bot's pending response and original source age. A ready role already matching its AI is not
resent; an initially wrong native headless leader selection can be corrected. The native own ready/role
update acknowledges the answer. Queue acceptance remains a separate native state.

Five added role-source cases pass; four retained regressions failed before implementation. The isolated
role source fixture uses public native BeginRoleCheck with five actual fixture group slots, without
fabricated private LFG state. Actual loaded DBC/native data still verifies normal/heroic 1/1/3 queues only
after final role choice, no-healer rejection and separate bot/human native input. Complete character
admission, durable autonomous controller, matchmaking/handoff/arrival, boss and performance acceptance
remain unfinished.

Native LFG answers now require their exact outgoing server proposal source, including session/AI,
group roster, control and spatial epochs. A changed combat role, superseded proposal, repeated reply
or actor dying before dispatch cannot accept. Other participants' native answers retain the bot's
pending source; human sessions are never automated. A response succeeds only after the native server
acknowledges this actor's answer. No unit state is cleared.

Nine added native source/control cases pass; four retained regressions failed before the implementation.
The isolated native proposal fixture uses synthetic character/group/role inputs and has no loaded LFG
dungeon catalog (displayed entry 0). Its source/answer proof is separate from matchmaking, content or
destination admission, full-cohort group formation, teleport and completion. The displayed entry can be
a random category; it is never used as resolved destination authority.

Forty catalogued direct aura root IDs now require their exact native AfterHit/current aura/cast/session
witness. Generic application and Executed lookup cannot borrow an old aura. REAL_OR_REAPPLY ends old
coverage even when the Aura address is reused. Native scaled recipient ranks retain the same native
rank chain and canonical resource. Captured callbacks write only the current in-world map observer;
departed actors are retired by the previous map's own update.

New actual native cases verify Barkskin's -20 aura, cooldown and original glyph cleanup, exclusion of
old coverage after an unassigned refresh, scaled Hand of Protection to a human, and Commanding Shout
coverage for all five requested party members with native rage cost. Three synthetic SpellInfo source
boundaries remain separate from those actual DBC cases. Forty shared root bindings do not establish
execution proof for every class/family or full aura-child/item/pet/utility behavior.

Previous MD/Tricks exact proc/threat, assigned DG redirect cleanup, native Tide/Innervate, Last Stand,
HoR target, preparation-capacity and formal session-origin corrections remain covered. Threat proc
input is fixture DamageInfo; four source-lifecycle cases explicitly reset native held cooldown as fixture
input. There is no actual damage-spell combat, full travel, TSan, boss-clear or performance acceptance.

Continue the remaining abilities, readiness, autonomous organization/RDF, routes, recovery and native
acceptance. All 25 content profiles remain Declared; autonomous organization is disabled and the full
accepted feature remains unfinished.

Native human casts outside AI scope retain priority over old bot reservations. Captured AI assignments retain
their original authority after handoff/unbind. Final assigned admission requires the exact registered native source,
token, generation, preparation and current native policy; strict initial/preview is separate. Prepared metadata is
retained on bounded registration failure for exact cancellation. Four native/boundary cases verify human priority,
explicit assigned-human rejection, actual delayed-cast rejection after unbind and missing-source final rejection.

Independent pure source/ledger/mana 77-case and demand 28-case sanitizer checkpoints instrument pinned GTest source without
native cache reuse. Their relevant policies are unchanged by the latest native observer guard. Historical
repository 46-case and native group 3-case results remain formation/binding/preflight evidence, not execution of later changes.

Assignment authority is separate from exact native receipts. Context replacement revokes old actuation while
retaining prepared/spent capacity and negative unsent receipts. Exact-token observation cannot authorize a cast.
Actor/session/control/spatial and native spell/aura cookies protect source ownership and replacement callbacks.
Old cooldown/cancellation receipts cannot release a newer task. Missing actor identity cannot prove cancellation.

Native Tide lifetime uses the actual13000ms duration and four real pulses. A separate native UnSummon after one
pulse remains Partial. Both cases replace roster revision, retain exact source history and source-end receipts,
then actually cast a different shaman and spend its own native cooldown. No missing pulse is credited as success.
The earlier explicit spell-tick fixture remains distinct from full native Totem::Update lifetime. A separate human
healer and human shaman verify final range/phase/mana immunity, actual recovered mana and active human Tide checks:
the bot spends nothing while unnecessary/ineligible, then casts when eligibility returns. Native Infest/DG and
targeted human-healer Innervate amount/tick proofs remain included. Supplied actor/role/grid facts are still used.

Explicit single LFG roles or main-tank assignments differ from multi-role choices. Mana source end can re-arm
Tide or Innervate demand without inventing mana attribution. Unknown/partial results without a known end remain
distinct from definitely unstarted work. Further capacity/replacement cases, actor/session/AI
replacement, recreated-group spent claims and multiple live source generations still need implementation/review.

All 25 content profiles remain Declared and the autonomous organizer remains disabled. Complete53-family/13-utility
support, role/gear/performance readiness, owned RDF, admission/travel/entry/recovery/release, routes and mechanics,
and bot-only/mixed acceptance across16 dungeons and9 raids remain. The full accepted feature is incomplete. No core
edits, new module, required client addon, merge, Release, liveSQL or deployment are included in this checkpoint.

`PveRunRepositoryTest` requires the disposable `playerbots_pve_test` schema at `/pve-db/mysql.sock` and an explicit
`PLAYERBOTS_PVE_TEST_DB`. Run it only with its isolated dated migrations. Missing fixtures skip these cases;
a skipped test is not database acceptance. Schema and additive world bindings are tested for idempotence.
Run `python3 scripts/generate_pve_profiles.py --check` to check the support catalog.

Production run scheduling, complete native admission/bind authority, RDF/travel/recovery/release,
remaining family/item/pet/utility/human observations, full role/gear/performance proof and all 16 dungeon/9 raid
routes/mechanics remain in development. Full gameplay and performance acceptance remain separate gates.

Data origin and preserved licences are listed in [CREDITS](../CREDITS.md).

## Verified native group context and portable private fixture

The historical541-case native checkpoint passed; the cold-item-cache full native World case passes in189.903s with five actual headless logins, trained/equipped level80 actors, automatic1/1/3roles, stable-group manual strategy preservation, native disband and tracked logout. The startup single-worker DB ACK took2281ms. Exact receipts and source scopes are in the validation JSON. Portable preparation ran the original updater/dry-run and restored per-commit flush1; all owned services stopped. Earlier support66/RDF16/human-heal1/selected ASAN+LSAN results cover identical product code before the test-only barrier addition; their whole-source manifests are historical. Inherited full-world core packed-locale UBSan failure remains open and unsuppressed. This checkpoint adds no boss-clear/role-capacity/performance claim. Continue actual native Keleseth normal combat next; whole feature remains unfinished, all25profilesDeclared/autonomyoff.

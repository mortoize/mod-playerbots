# Cooperative PvE continuation

Resumed at the maintainer's request on 2026-12-26. This is unfinished work on
`feature/playerbots-cooperative-pve`, based on own module commit
`e15cb48943f8b9580a56e1c854b23d9832242c67` and paired own core
`0f6350f552cd8d99d011cc7df4dc2b5d05556c29`.

Keep this as one feature and one eventual acceptance/release unit. The branch
checkpoint does not authorize a PR, base-branch integration, release or deployment.
No additional module or required client addon is part of the design. RaidCooldowns
is a credited knowledge/data source, not a client dependency or plan-transfer API.

## Current continuation

The current native support-form checkpoint passes538 paired native cases,66 native
support/encounter cases and16 actual RDF cases. Twenty-five combined form/power/pull-policy cases pass
ASan/UBSan/LSan on nine selected units plus cleanup; two separate sparse form-metadata cases pass
on four selected units plus cleanup; three combat-stat cases pass on two selected units plus cleanup.
All six full1682CPP/93SQL source manifests match.

Owner-map form observations call the pinned native SpellInfo.CheckShapeshift using current native form and original form DBC, respecting affected ignore-shapeshift auras and native strict stealth requirements. Current spell pointer identity, bounded aura traversal and representable/known form metadata are required; missing DBC forms stay unknown rather than inheriting the native logging fallback success. No form/aura/resource changes. Available support scheduling requires observed current form eligibility in addition to items, power and timing. Pull facts copy Form readiness; immediate required spells need current eligibility, future requirements retain unknown metadata but do not assume the current form cannot change. Production UnitScript native form-change hook immediately invalidates the player readiness generation and bot PvE authority. Final native cast admission remains authoritative.

Two original DBC cases compare actual ShieldWall871 across none/battle/defensive/berserker stances and FrenziedRegeneration22842 across none/cat/bear/direbear/tree/moonkin. Forms are supplied through native SetShapeshiftForm, not claimed as real shapeshift casts. ShieldWall case exercises the production native form-change hook against an actual published human readiness request: every transition retires the old generation while old value copies remain immutable. Two supplied SpellInfo/runtime cases test required and forbidden forms, out-of-range form metadata, immutable captured spell facts, native affected ignore-form aura matching, strict stealth requirement and native bypass of both checks. A pure policy case separates unknown/current-ineligible/future-change/current-ready form facts. The combined sanitizer set also reruns all four read-only power boundaries and the three original Tide/BoneShield/CommandingShout resource probes. An additional separate sparse-metadata sanitizer process runs both runtime form cases with only a supplied bear row and proves the missing-cat-row boundary. The complete original DBC has all32 rows; none is deleted or replaced to fake absence.

Whole feature remains unfinished; all25profilesDeclared/autonomyoff. Form readiness is a current strict-native prerequisite, not complete caster aura/target/range/location/pet eligibility, a preparation action, full class rotation or role/performance proof. Actual shape spell/aura transitions, full built characters and all form-specific support gameplay remain unproved. Current resource forecasts retain their previous conservative/current-state limitations. Six fresh manifests match; counts overlap. CombinedFormPowerSAN25 instruments nine selected units plus cleanup; sparseFormSAN2 four plus cleanup; StatsSAN3 two plus cleanup. Core archives and other code remain uninstrumented; no skips/suppressions. Previous equipment/class/movement sanitizer runs are historical. Functional role/gear/capacity, hard encounter/performance/cooldown owners, SmartAI/patrol/GO/calendar, routes/pulls/boss clears, all16dungeon9raid/support/utility/recovery/gameplay/performance acceptance remain incomplete. No PR/base merge/release/deployment/live SQL.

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

## Implemented foundations

- Identity/freshness-aware activity reporting in the existing periodic bot log.
- Shared support tasks, scoped actions, native cast/effect receipts, resource
  reservations, manual/emergency paths and controlled-unit spell checks.
- World-owned roster/LFG operations and shared actor claims that exclude competing
  legacy organization, maintenance and logout operations.
- Role/capability/readiness models and source-locked instance/objective catalogs.
- Async durable run/lease operations, guarded native group assembly, immutable
  binding baselines and revocable all-member native admission preflight.
- Automatic tank-targeted MD/Tricks openers, native Infest-triggered DG, healer
  Mana Tide demand/rotation and targeted Innervate demand.
- Exact detached receipts retain spent/prepared capacity without restoring old
  assignment authority. Native source end differs from successful full coverage.
- Real native Tide lifetime, interrupted totem, roster refresh, second-shaman cast
  and human healer/shaman cases. Actual native root duration is 13000 ms; four
  pulses establish full coverage, while one pulse followed by native UnSummon
  remains Partial.
- Native human casts outside AI scope have priority over old bot reservations.
  Explicit/captured bot assignments retain identity/control checks, and final
  assigned admission requires its registered native source and preparation.

These are partial implementations with the verification scope below. All 25
content profiles remain `Declared`; the autonomous organizer is disabled and no
production scheduler submits complete autonomous dungeon/raid runs yet.

## Historical verification at pause

The paired native Debug foundation passes 451 cases. The native ICC/DBC functional
fixture passes 22 cases with actual Tide/Innervate/DG and mixed-group cast checks.
The selected 329-case ASan/UBSan/LeakSanitizer run also passes, with 47 module/test
units plus cleanup instrumented. Exact hashes and scope are recorded in
[the validation summary](cooperative-pve-validation.json).

Independent pure source/ledger/mana policies pass 77 cases and demand policies pass
28 cases with ASan/UBSan/LeakSanitizer and the pinned GTest source instrumented.
The earlier native 22-case sanitizer checkpoint passed before the latest human
control/final-admission change; it is historical, not a rerun of that change.
Selected native sanitizer runs instrument module/test units and cleanup; paired
core archives remain uninstrumented. No leak suppressions are used.

Earlier repository 46-case and native group 3-case results remain historical
formation/binding/preflight evidence. Native actor/role/grid fixtures and some
controller native-effect probes are supplied by tests. These results establish no
boss clear, full class AI, full-server sanitizer coverage or measured gameplay
performance. Failed test-first and earlier fixture runs are retained locally.

## Next implementation work

1. Finish native source/control accounting: remaining registry-capacity stress,
   actor/session/AI replacement, claims across recreated group contexts, multiple
   live native generations and parent-spell witnesses for delayed/reapplied auras.
2. Complete all 53 support families and 13 utility policies, including item/pet,
   resurrection, defensive/healing alternatives, burst and distributed jobs.
   Catalog entries alone do not implement these abilities.
3. Complete role/flex/loadout activation, native gear/reagent checks and measured
   tank/heal/DPS/cooldown readiness for every selected encounter and difficulty.
4. Implement autonomous premade selection and owned random normal/heroic RDF
   rolecheck/proposal/cohort observations, travel, actual entry and authority
   handoffs. Preserve native lockouts, admission rules and temporary progress.
5. Finish routes, encounter mechanics and legal action/target selection across all
   16 Wrath dungeons and 9 raids, including 10/25 compositions, human participation
   and the missing/new HoR, raid ToC and VoA behavior described in the accepted plan.
6. Finish wipe/death/ghost/rejoin/reset/recovery/release and durable restart
   reconciliation without replaying uncertain native or committed operations.
7. Run complete bot-only and mixed gameplay, failure-injection and `pmon`
   comparisons. Submit the whole completed candidate for acceptance only then.

## Resumption and local evidence

The module contains product sources, SQL updates, generated data, registered tests
and provenance. Local immutable source snapshots, private database fixtures, native
toolchain receipts and validation harnesses remain in the T-backed WSL workspace;
they are not build artifacts to commit to this repository. The detailed local
`WORKSTATE.md`, `NEXT_ENGINE_NOTES.md`, verification scopes and storage continuation
state retain the exact execution history. The accepted plan is also preserved in
the ignored `.agents/plans/playerbots-cooperative-pve` directory.

Use the existing feature worktree and single native build cache. Do not redo the
completed WSL/Docker recovery or 1 TiB T-backed disk migration. Revalidate exact
source/receipt matches when work resumes; do not relabel an older run as current.
Core source, live SQL and deployed servers were not changed by this feature work.

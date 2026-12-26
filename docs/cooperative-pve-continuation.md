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

The current source passes510 paired native cases,138 focused ASan/UBSan/LeakSanitizer cases
(thirteen module/test units plus cleanup),16 actual native RDF cases and their27-unit sanitizer run,
and59 repository cases (eight units), plus44 actual native support cases and their24-unit sanitizer
run. All seven full1665CPP manifests and93SQL hashes match.
Core archives remain uninstrumented; no selected skips or sanitizer suppressions are used.

The owning map now resolves only its five actual controlled actors and captures current native
health/mana/equipment/talents/combat roles. Exact actor/control/spatial witnesses and the current
run/group/lease are required; pointers remain local. Pairwise phase/distance/vertical/LOS cohesion
is distinct from a profile's safe muster. Unknown gate/gear/performance/schedule checks stay Unknown.
Reports live500ms, cannot write into a replacement publication, and survive a world refresh only
with identical original observation sources. Source changes, revocation and expiry invalidate them.

The existing food strategy has two owned stable triggers for actual staged resource deficits,
including the agreed90%tank/healer health and70%healer mana threshold. Current native resources
are checked again. Automatic owned runs use real inventory consumables through the ordinary native
item/cast pipeline; the configured food cheat is retained for genuine authorized manual input and
ordinary activity. Actual Engine tests reject missing items rather than inventing regen. The native
RDF case verifies health/mana demand and a source-stable world/map refresh after durable Staging.
The positive real native consumable case exposed a missing explicit-target rejection: native item
spells that target only the caster legitimately have no explicit unit target after normalization.
The waiting guard now resolves that exact native shape without inferring an ally/area/destination
target or permitting teleport/charm. The original item159/spell430 now applies its native drink aura
and consumes one of two actual items, despite configured food cheat, with no invented resource gain.
The initial failure and remaining-item fixture teardown were corrected without weakening assertions.
This does not prove a boss clear, complete pull readiness or every food/regen variant. Actual muster,
route/task execution and the remaining accepted scope continue next.

All25profiles remain Declared; autonomous organization is disabled. The entire single feature is incomplete. Five-player staged RDF facts are not raid10/25 execution. Full role-specific gear/talent checks, profile safe-muster/gate/performance/CD checks, route and action directives, candidate/scheduler/individual fill, eligibility-aware progress handling/completed-run reuse, complete utility/class handling,16dungeon routes,9raids/63boss-event tactics and gameplay/performance acceptance remain unfinished. Native spell430 application and item159 consumption are proved; this is not full food/mana-regeneration, boss-clear or utility acceptance. Core archives remain uninstrumented; no sanitizer suppressions.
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

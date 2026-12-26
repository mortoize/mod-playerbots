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

The current source passes 463 paired native cases and 341 selected ASan/UBSan/LeakSanitizer cases
with 48 module/test units plus cleanup instrumented. The actual DBC/core-script fixture passes 39 cases,
also rerun with 19 module/test units plus cleanup instrumented. The 46 repository/SQL cases pass against the
current SQL with all updates applied twice and core/third-party bindings preserved. Current CPP hashes
match all four executed snapshots. Paired core archives remain uninstrumented; no suppressions are used.

MD/Tricks receipts now follow the exact native root, target hit, source aura generation and child preparation.
Unrelated proc auras, same-object refreshes, missing Tricks recipient buff and phase-changed tanks cannot
acknowledge the assignment. Source lifecycle hooks also survive absent/recreated map observers; those four
native fixture cases explicitly reset the held cooldown to isolate source ownership. Native proc input is
fixture DamageInfo; native scripts and the actual threat manager own the observed proc/threat behavior.
This establishes no actual damage-spell combat or boss acceptance.

Assigned DG cancels only its own 64205 redirect from the exact native root hit and retains 70940, even when
generic aura registration is suppressed. Assigned and unassigned DSac retain their redirect. Missing
recipient observations still cannot establish full coverage. Previous preparation-capacity, Innervate,
Last Stand12976, HoR implicit target, effective defense and formal session-origin corrections remain covered.
All 53 catalog effect identities resolve through corrected native SpellInfo; identity is not behavior proof.

Continue the remaining abilities, source/control accounting, readiness, organizer, routes and native acceptance.
All 25 content profiles remain Declared; autonomous organization, boss clears and performance acceptance remain open.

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

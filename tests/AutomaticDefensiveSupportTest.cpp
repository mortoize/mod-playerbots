/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticDefensiveSupport.h"
#include "GuardianCoveragePolicy.h"
#include "SupportReservations.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey DefensiveContext() { return {1, 631, 7, 9, 1, 1, 1, 1, 1}; }

TaskToken DefensiveToken(GroupContextKey context = DefensiveContext(), std::uint64_t id = 1)
{
    return {context, {10, 1, 1}, id, 1, 1, 1};
}

EncounterCastSignal DefensiveSignal(PveAuthoritySource& authority, std::uint64_t occurrence = 1)
{
    EncounterCastSignal signal;
    signal.Context = {631, 7, 9};
    signal.SourceEntry = 36597;
    signal.CanonicalSpell = signal.NativeSpell = 70541;
    signal.PhaseMask = 1;
    signal.PreparedAt = 1000;
    signal.ImpactAt = 3000;
    signal.ExpiresAt = 13000;
    signal.Trigger = {900, occurrence, authority.Capture()};
    return signal;
}
}  // namespace

TEST(AutomaticDefensiveSupportTest, ARealOccurrenceGetsOnePrimaryEvenWhenAnotherBotBecomesAvailable)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    ASSERT_TRUE(assignments.MayAssign(signal));
    ASSERT_TRUE(assignments.Record(signal, DefensiveToken()));
    EXPECT_FALSE(assignments.MayAssign(signal));
    auto other = DefensiveToken(DefensiveContext(), 2);
    ++other.Actor.Guid;
    EXPECT_FALSE(assignments.Record(signal, other));
    auto next = DefensiveSignal(authority, 2);
    EXPECT_TRUE(assignments.MayAssign(next));
}

TEST(AutomaticDefensiveSupportTest, RosterControlPullAndPlanChangesDoNotRetryTheSameUncertainOccurrence)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    auto context = DefensiveContext();
    ASSERT_TRUE(assignments.Begin(context, 1000));
    ASSERT_TRUE(assignments.Record(signal, DefensiveToken()));
    ++context.RosterRevision;
    ++context.WorldRosterRevision;
    ++context.PullEpoch;
    ++context.ControlEpoch;
    ++context.PlanRevision;
    ASSERT_TRUE(assignments.Begin(context, 1100));
    EXPECT_FALSE(assignments.MayAssign(signal));
    auto next = DefensiveSignal(authority, 2);
    EXPECT_FALSE(assignments.Record(next, DefensiveToken()));
    EXPECT_TRUE(assignments.Record(next, DefensiveToken(context)));
}

TEST(AutomaticDefensiveSupportTest, NativeExecutionImpactExpiryAndRevocationCannotStartALateProtection)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    signal.Executed = true;
    EXPECT_FALSE(assignments.MayAssign(signal));
    signal.Executed = false;
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 3000));
    EXPECT_FALSE(assignments.MayAssign(signal));
    EXPECT_FALSE(assignments.Begin(DefensiveContext(), 2999));
    signal.ImpactAt = 5000;
    authority.Revoke();
    EXPECT_FALSE(assignments.MayAssign(signal));
}

TEST(AutomaticDefensiveSupportTest, ANewMapOwnerRejectsOldSignalsAndActorTokens)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    auto context = DefensiveContext();
    ASSERT_TRUE(assignments.Begin(context, 1000));
    ASSERT_TRUE(assignments.Record(signal, DefensiveToken()));
    ++context.MapIncarnation;
    ASSERT_TRUE(assignments.Begin(context, 1100));
    EXPECT_FALSE(assignments.MayAssign(signal));
    signal.Context.Incarnation = context.MapIncarnation;
    EXPECT_TRUE(assignments.MayAssign(signal));
    EXPECT_FALSE(assignments.Record(signal, DefensiveToken()));
    EXPECT_TRUE(assignments.Record(signal, DefensiveToken(context)));
}

TEST(AutomaticDefensiveSupportTest, InvalidHumanActorAndUnobservedSourceNeverConsumeAnAssignment)
{
    EncounterSupportAssignments assignments;
    EXPECT_FALSE(assignments.Begin({}, 1000));
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    auto human = DefensiveToken();
    human.Actor.AiEpoch = 0;
    EXPECT_FALSE(assignments.Record(signal, human));
    signal.Trigger = {};
    EXPECT_FALSE(assignments.MayAssign(signal));
    signal = DefensiveSignal(authority);
    signal.PreparedAt = 1001;
    EXPECT_FALSE(assignments.MayAssign(signal));
}

TEST(AutomaticDefensiveSupportTest, RevokedWitnessRetirementDoesNotResurrectAnOldSource)
{
    PveAuthoritySource first;
    PveAuthoritySource next;
    auto old = DefensiveSignal(first);
    EncounterSupportAssignments assignments;
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    ASSERT_TRUE(assignments.Record(old, DefensiveToken()));
    first.Revoke();
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1100));
    EXPECT_FALSE(assignments.MayAssign(old));
    auto replacement = DefensiveSignal(next, 2);
    EXPECT_TRUE(assignments.Record(replacement, DefensiveToken(DefensiveContext(), 2)));
}

TEST(AutomaticDefensiveSupportTest, BoundedMemoryDoesNotEvictAProtectionWhoseOutcomeIsStillUnknown)
{
    PveAuthoritySource authority;
    EncounterSupportAssignments assignments;
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    for (std::size_t index = 1; index <= EncounterCastSignals::MaximumSignals; ++index)
        ASSERT_TRUE(assignments.Record(DefensiveSignal(authority, index), DefensiveToken(DefensiveContext(), index)));
    EXPECT_FALSE(assignments.MayAssign(DefensiveSignal(authority, EncounterCastSignals::MaximumSignals + 1)));
    EXPECT_FALSE(assignments.MayAssign(DefensiveSignal(authority)));
}

TEST(AutomaticDefensiveSupportTest, NextInfestStartsAfterTheLastAssignmentEvenAfterItsReceiptExpires)
{
    PveAuthoritySource authority;
    EncounterSupportAssignments assignments;
    auto context = DefensiveContext();
    ASSERT_TRUE(assignments.Begin(context, 1000));
    ASSERT_TRUE(assignments.Record(DefensiveSignal(authority), DefensiveToken()));
    ++context.RosterRevision;
    ASSERT_TRUE(assignments.Begin(context, 14000));
    std::vector<std::uint64_t> actors{10, 4, 18, 12};
    auto sort = [&]
    {
        std::sort(actors.begin(), actors.end(),
                  [&](auto left, auto right) { return assignments.Rotation().Before(left, right); });
    };
    sort();
    EXPECT_EQ(actors, (std::vector<std::uint64_t>{12, 18, 4, 10}));
    ++context.PullEpoch;
    ASSERT_TRUE(assignments.Begin(context, 15000));
    sort();
    EXPECT_EQ(actors, (std::vector<std::uint64_t>{4, 10, 12, 18}));
}

TEST(AutomaticDefensiveSupportTest, OnlyAnExactUnstartedCancellationCanReleaseTheCurrentInfest)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    SupportReservations ledger;
    auto context = DefensiveContext();
    ledger.SetContext(context);
    ASSERT_TRUE(assignments.Begin(context, 1000));
    SupportTask task;
    task.Family = AbilityFamily::DivineGuardian;
    task.Token = DefensiveToken();
    task.Trigger = signal.Trigger;
    task.CastWindow = {1000, 2750};
    task.EffectWindow = {1000, 10000};
    task.Claims = {{{10, ResourceKind::SpellCooldown, 64205, 0}, {1000, 130000}}};
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    ASSERT_TRUE(assignments.Record(signal, task.Token));
    assignments.Reconcile(signal, ledger);
    EXPECT_FALSE(assignments.MayAssign(signal));
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 77, 1100));
    ASSERT_EQ(ledger.CancelActor(task.Token.Actor, SupportReason::StaleControl), 1u);
    assignments.Reconcile(signal, ledger);
    EXPECT_FALSE(assignments.MayAssign(signal));
    ASSERT_TRUE(ledger.CancelPreparation(task.Token, 77));
    PveAuthoritySource foreign;
    assignments.Reconcile(DefensiveSignal(foreign), ledger);
    EXPECT_FALSE(assignments.MayAssign(signal));
    assignments.Reconcile(signal, ledger);
    ASSERT_TRUE(assignments.MayAssign(signal));
    auto backup = DefensiveToken(context, 2);
    backup.Actor.Guid = 20;
    ASSERT_TRUE(assignments.Record(signal, backup));
    assignments.Reconcile(signal, ledger);
    EXPECT_FALSE(assignments.MayAssign(signal));
}

TEST(AutomaticDefensiveSupportTest, AnExecutedGuardianCannotBeReplacedAfterControlLoss)
{
    PveAuthoritySource authority;
    auto signal = DefensiveSignal(authority);
    EncounterSupportAssignments assignments;
    SupportReservations ledger;
    ledger.SetContext(DefensiveContext());
    ASSERT_TRUE(assignments.Begin(DefensiveContext(), 1000));
    SupportTask task;
    task.Family = AbilityFamily::DivineGuardian;
    task.Token = DefensiveToken();
    task.Trigger = signal.Trigger;
    task.CastWindow = {1000, 2750};
    task.EffectWindow = {1000, 10000};
    task.Claims = {{{10, ResourceKind::SpellCooldown, 64205, 0}, {1000, 130000}}};
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    ASSERT_TRUE(assignments.Record(signal, task.Token));
    ASSERT_TRUE(ledger.RecordCast(task.Token, 77, 1100));
    ASSERT_EQ(ledger.CancelActor(task.Token.Actor, SupportReason::StaleControl), 1u);
    assignments.Reconcile(signal, ledger);
    EXPECT_FALSE(assignments.MayAssign(signal));
}

TEST(AutomaticDefensiveSupportTest, ClassSacrificeWaitsForGuardianOrExplicitRedirectButNotForObservation)
{
    PveAuthoritySource authority;
    SupportTask task;
    task.Family = AbilityFamily::DivineGuardian;
    task.Trigger = DefensiveSignal(authority).Trigger;
    task.CastWindow = {1000, 2750};
    task.EffectWindow = {1000, 10000};
    task.State = TaskState::Reserved;
    EXPECT_FALSE(PendingGuardianOrder(task, 999));
    EXPECT_TRUE(PendingGuardianOrder(task, 1000));
    EXPECT_FALSE(PendingGuardianOrder(task, 2750));
    task.PreparedIncarnation = 17;
    EXPECT_TRUE(PendingGuardianOrder(task, 2800));
    task.CastIncarnation = 17;
    EXPECT_FALSE(PendingGuardianOrder(task, 2800));
    task.PreparedIncarnation = task.CastIncarnation = 0;
    task.Family = AbilityFamily::DivineSacrifice;
    task.Trigger = {};
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_TRUE(PendingGuardianOrder(task, 2000));
    task.State = TaskState::Cancelled;
    EXPECT_FALSE(PendingGuardianOrder(task, 2000));
}

TEST(AutomaticDefensiveSupportTest, ExpiredUnusedGuardianReleasesItsCooldownForTheNextImpactOnly)
{
    SupportReservations ledger;
    ledger.SetContext(DefensiveContext());
    PveAuthoritySource authority;
    SupportTask task;
    task.Token = DefensiveToken();
    task.Family = AbilityFamily::DivineGuardian;
    task.TargetGuid = task.Token.Actor.Guid;
    task.Trigger = DefensiveSignal(authority).Trigger;
    task.Trigger.SourceExecutedAt = std::make_shared<std::atomic<std::uint64_t>>(0);
    task.CastWindow = {1000, 2750};
    task.CoverageWindow = {3000, 3001};
    task.EffectWindow = {1000, 10000};
    ResourceKey const cooldown{10, ResourceKind::SpellCooldown, 64205, 0};
    task.Claims = {{cooldown, {1000, 122750}}};
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    ledger.Expire(2749);
    EXPECT_TRUE(ledger.HasResource(cooldown));
    ledger.Expire(2750);
    auto const* old = ledger.Find(task.Token);
    ASSERT_TRUE(old);
    EXPECT_EQ(old->State, TaskState::Expired);
    EXPECT_EQ(old->Outcome, TaskOutcome::Failed);
    EXPECT_FALSE(ledger.HasResource(cooldown));
    EXPECT_FALSE(ledger.RecordCast(task.Token, 1, 2750));

    PveAuthoritySource next;
    task.Token = DefensiveToken(DefensiveContext(), 2);
    task.Trigger = DefensiveSignal(next, 2).Trigger;
    task.Trigger.SourceExecutedAt = std::make_shared<std::atomic<std::uint64_t>>(0);
    task.CastWindow = {15000, 16750};
    task.CoverageWindow = {17000, 17001};
    task.EffectWindow = {15000, 24000};
    task.Claims = {{cooldown, {15000, 136750}}};
    ASSERT_TRUE(ledger.Reserve(task, 15000).Allowed);
    EXPECT_FALSE(ledger.RefreshGuardianRecipients(DefensiveToken(), {20}, 15000));
    EXPECT_FALSE(ledger.RefreshGuardianRecipients(task.Token, {}, 15000));
    EXPECT_FALSE(ledger.RefreshGuardianRecipients(task.Token, {20, 0}, 15000));
    EXPECT_FALSE(ledger.RefreshGuardianRecipients(task.Token, {20, 20}, 15000));
    ASSERT_TRUE(ledger.RefreshGuardianRecipients(task.Token, {20}, 15000));
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 2, 15001));
    EXPECT_FALSE(ledger.RefreshGuardianRecipients(task.Token, {21}, 15002));
    ASSERT_TRUE(ledger.Find(task.Token));
    EXPECT_EQ(ledger.Find(task.Token)->Recipients, std::vector<std::uint64_t>{20});
    ledger.Expire(16750);
    EXPECT_TRUE(ledger.HasResource(cooldown));
    ledger.Expire(24000);
    EXPECT_TRUE(ledger.HasResource(cooldown));
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_FALSE(UntouchedEncounterGuardian(task));
    task.AssignmentAuthority.reset();
    task.ObservedEvidence = EVIDENCE_AURA;
    EXPECT_FALSE(UntouchedEncounterGuardian(task));
}

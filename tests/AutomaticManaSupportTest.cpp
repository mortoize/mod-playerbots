/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "AutomaticManaSupport.h"
#include "SupportReservations.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey ManaContext() { return {1, 631, 7, 9, 1, 1, 1, 1, 1}; }
TaskToken ManaToken(GroupContextKey context = ManaContext()) { return {context, {10, 1, 1}, 1, 1, 1, 1}; }
}  // namespace

TEST(AutomaticManaSupportTest, AHealersObservedManaCreatesPressureAndActualRecoveryRearmsIt)
{
    std::array members{ManaDemandMember{1, 40, 100, true}, ManaDemandMember{2, 1, 100, false}};
    auto demand = EvaluateManaDemand(members, 40, 80);
    ASSERT_TRUE(demand.Known);
    EXPECT_TRUE(demand.Pressure);
    EXPECT_FALSE(demand.Recovered);
    members[0].Current = 70;
    demand = EvaluateManaDemand(members, 40, 80);
    EXPECT_FALSE(demand.Pressure);
    EXPECT_FALSE(demand.Recovered);
    members[0].Current = 80;
    demand = EvaluateManaDemand(members, 40, 80);
    EXPECT_FALSE(demand.Pressure);
    EXPECT_TRUE(demand.Recovered);
}

TEST(AutomaticManaSupportTest, MissingHealersAreNotEvidenceThatThePreviousPressureRecovered)
{
    EXPECT_FALSE(EvaluateManaDemand({}, 40, 80).Recovered);
    std::array members{ManaDemandMember{1, 1, 100, false}};
    auto demand = EvaluateManaDemand(members, 40, 80);
    EXPECT_TRUE(demand.Known);
    EXPECT_FALSE(demand.Pressure);
    EXPECT_FALSE(demand.Recovered);
}

TEST(AutomaticManaSupportTest, MalformedManaDuplicateActorsAndInvalidConfigurationStayUnknown)
{
    std::array members{ManaDemandMember{1, 40, 100, true}, ManaDemandMember{1, 40, 100, true}};
    EXPECT_FALSE(EvaluateManaDemand(members, 40, 80).Known);
    members[1].Guid = 2;
    members[1].Maximum = 0;
    EXPECT_FALSE(EvaluateManaDemand(members, 40, 80).Known);
    members[1].Maximum = 1;
    EXPECT_FALSE(EvaluateManaDemand(members, 40, 80).Known);
    EXPECT_FALSE(EvaluateManaDemand({}, 300, 400).Known);
    EXPECT_FALSE(EvaluateManaDemand({}, 40, 40).Known);
    EXPECT_FALSE(EvaluateManaDemand({}, 0, 80).Known);
    std::array<ManaDemandMember, 6> oversized{};
    EXPECT_FALSE(EvaluateManaDemand(oversized, 40, 80).Known);
}

TEST(AutomaticManaSupportTest, LargeNativeManaPoolsDoNotOverflowThePercentageCalculation)
{
    auto maximum = std::numeric_limits<std::uint32_t>::max();
    std::array members{ManaDemandMember{1, maximum / 4, maximum, true}};
    EXPECT_TRUE(EvaluateManaDemand(members, 40, 80).Pressure);
    members[0].Current = maximum;
    EXPECT_TRUE(EvaluateManaDemand(members, 40, 80).Recovered);
}

TEST(AutomaticManaSupportTest, UnknownAndPartialRecoveryCannotBlindlyAssignABackupShaman)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    EXPECT_FALSE(episodes.Observe(0, {}));
    EXPECT_FALSE(episodes.Observe(0, {true, false, false}));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
    EXPECT_FALSE(episodes.Record(0, ManaToken()));
    EXPECT_FALSE(episodes.Observe(0, {true, false, true}));
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_TRUE(episodes.Record(0, ManaToken()));
}

TEST(AutomaticManaSupportTest, RosterAndPlanRefreshKeepTheConsumedEpisodeWhileOtherSubgroupsRemainIndependent)
{
    ManaPressureEpisodes episodes;
    auto context = ManaContext();
    ASSERT_TRUE(episodes.Begin(context, true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    ++context.RosterRevision;
    ++context.WorldRosterRevision;
    ++context.PlanRevision;
    ++context.ControlEpoch;
    ASSERT_TRUE(episodes.Begin(context, true, 1100));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
    EXPECT_TRUE(episodes.Observe(1, {true, true, false}));
    EXPECT_FALSE(episodes.Record(1, ManaToken()));
    EXPECT_TRUE(episodes.Record(1, ManaToken(context)));
}

TEST(AutomaticManaSupportTest, ARealHumanTotemConsumesOnlyTheCoveredSubgroupsCurrentDemand)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    EXPECT_FALSE(episodes.RecordExistingTotem(0, 100));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_FALSE(episodes.RecordExistingTotem(0, 0));
    EXPECT_TRUE(episodes.RecordExistingTotem(0, 100));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
    EXPECT_TRUE(episodes.Observe(1, {true, true, false}));
    EXPECT_FALSE(episodes.Observe(8, {true, true, false}));
    EXPECT_FALSE(episodes.RecordExistingTotem(8, 100));
}

TEST(AutomaticManaSupportTest, ANewPullRetiresDemandButRejectsOldTokensAndNonBotCasters)
{
    ManaPressureEpisodes episodes;
    auto context = ManaContext();
    ASSERT_TRUE(episodes.Begin(context, true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    EXPECT_FALSE(episodes.Begin(context, false, 1100));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
    ++context.PullEpoch;
    ASSERT_TRUE(episodes.Begin(context, true, 1200));
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_FALSE(episodes.Record(0, ManaToken()));
    auto human = ManaToken(context);
    human.Actor.AiEpoch = 0;
    EXPECT_FALSE(episodes.Record(0, human));
    EXPECT_TRUE(episodes.Record(0, ManaToken(context)));
}

TEST(AutomaticManaSupportTest, SuccessfulCompletionCanRotateTideOnlyAfterItsObservationWindow)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    EXPECT_EQ(episodes.AssignedTask(0), ManaToken());
    EXPECT_FALSE(episodes.ReconcileAssignment(0, nullptr, 10000));
    SupportTask task;
    task.Token = ManaToken();
    task.CastIncarnation = 123;
    task.State = TaskState::Completed;
    task.Outcome = TaskOutcome::Partial;
    task.EffectWindow = {1000, 10000};
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 10000));
    task.Outcome = TaskOutcome::Success;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 9999));
    EXPECT_TRUE(episodes.ReconcileAssignment(0, &task, 10000));
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
    auto next = ManaToken();
    ++next.Id;
    EXPECT_TRUE(episodes.Record(0, next));
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 11000));
}

TEST(AutomaticManaSupportTest, OnlyDefinitelyUnstartedFailureCanReleaseItsOwnTideAssignment)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    SupportTask task;
    task.Token = ManaToken();
    task.State = TaskState::Cancelled;
    task.Outcome = TaskOutcome::Failed;
    task.PreparedIncarnation = 123;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 2000));
    task.PreparedIncarnation = 0;
    task.CastIncarnation = 123;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 2000));
    task.CastIncarnation = 0;
    EXPECT_FALSE(episodes.ReconcileAssignment(1, &task, 2000));
    EXPECT_TRUE(episodes.ReconcileAssignment(0, &task, 2000));
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
}

TEST(AutomaticManaSupportTest, OnlyObservedEndOfTheExactHumanTotemCanReleaseItsPressure)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.RecordExistingTotem(0, 99));
    EXPECT_EQ(episodes.ExistingTotemGuid(0), 99u);
    EXPECT_FALSE(episodes.ReconcileExistingTotem(0, 100, false));
    EXPECT_FALSE(episodes.ReconcileExistingTotem(0, 99, true));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
    EXPECT_TRUE(episodes.ReconcileExistingTotem(0, 99, false));
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_EQ(episodes.ExistingTotemGuid(0), 0u);
}

TEST(AutomaticManaSupportTest, KnownNativeSourceEndAllowsRotationWithoutInventingFullCoverage)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    SupportTask task;
    task.Token = ManaToken();
    task.State = TaskState::Completed;
    task.Outcome = TaskOutcome::Partial;
    task.CastIncarnation = 123;
    task.CastAt = 1000;
    task.EffectWindow = {1000, 10000};
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 11000));
    task.NativeSourceGuid = 99;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 11000));
    task.NativeSourceEndedAt = 7000;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 6999));
    ASSERT_TRUE(episodes.ReconcileAssignment(0, &task, 7000));
    EXPECT_EQ(task.Outcome, TaskOutcome::Partial);
    EXPECT_TRUE(episodes.Observe(0, {true, true, false}));
}

TEST(AutomaticManaSupportTest, ASourceEndReceiptCannotReleaseAnotherAssignmentOrAnInvalidTime)
{
    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, ManaToken()));
    SupportTask task;
    task.Token = ManaToken();
    task.CastIncarnation = 123;
    task.CastAt = 1000;
    task.NativeSourceGuid = 99;
    task.NativeSourceEndedAt = 999;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 7000));
    task.NativeSourceEndedAt = 6000;
    ++task.Token.Id;
    EXPECT_FALSE(episodes.ReconcileAssignment(0, &task, 7000));
    EXPECT_FALSE(episodes.Observe(0, {true, true, false}));
}

TEST(AutomaticManaSupportTest, TideRotationSurvivesRecoveryButDoesNotCrossSubgroupsOrPulls)
{
    ManaPressureEpisodes episodes;
    auto context = ManaContext();
    ASSERT_TRUE(episodes.Begin(context, true, 1000));
    ASSERT_TRUE(episodes.Observe(2, {true, true, false}));
    ASSERT_TRUE(episodes.Record(2, ManaToken()));
    ASSERT_FALSE(episodes.Observe(2, {true, false, true}));
    ASSERT_TRUE(episodes.Observe(2, {true, true, false}));
    EXPECT_TRUE(episodes.Rotation(2).Before(20, 10));
    EXPECT_FALSE(episodes.Rotation(1).Before(20, 10));
    auto backup = ManaToken();
    ++backup.Id;
    backup.Actor.Guid = 20;
    ASSERT_TRUE(episodes.Record(2, backup));
    EXPECT_TRUE(episodes.Rotation(2).Before(10, 20));
    ++context.PullEpoch;
    ASSERT_TRUE(episodes.Begin(context, true, 2000));
    EXPECT_TRUE(episodes.Rotation(2).Before(10, 30));
}

TEST(AutomaticManaSupportTest, RetainedTideReceiptsOnlyReleaseKnownUnspentOrEndedSourcesBeforeTheForecastEnds)
{
    SupportTask task;
    task.Family = AbilityFamily::ManaTide;
    task.State = TaskState::Cancelled;
    task.Outcome = TaskOutcome::Failed;
    task.EffectWindow = {1000, 16000};
    EXPECT_FALSE(BlocksManaTideReplacement(task, 2000));
    task.PreparedIncarnation = 123;
    EXPECT_TRUE(BlocksManaTideReplacement(task, 2000));
    task.PreparedIncarnation = 0;
    task.CastIncarnation = 123;
    task.CastAt = 1200;
    task.NativeSourceGuid = 99;
    EXPECT_TRUE(BlocksManaTideReplacement(task, 2000));
    task.NativeSourceEndedAt = 1100;
    EXPECT_TRUE(BlocksManaTideReplacement(task, 2000));
    task.NativeSourceEndedAt = 2500;
    EXPECT_TRUE(BlocksManaTideReplacement(task, 2499));
    EXPECT_FALSE(BlocksManaTideReplacement(task, 2500));
    EXPECT_FALSE(BlocksManaTideReplacement(task, 16000));
}

TEST(AutomaticManaSupportTest, ExpiredDemandReleasesBothTideAndWaterSlotOnlyWhenUnspent)
{
    SupportTask task;
    task.Family = AbilityFamily::ManaTide;
    task.Token = ManaToken();
    task.TargetGuid = task.Token.Actor.Guid;
    task.TargetSessionEpoch = task.Token.Actor.SessionEpoch;
    task.Recipients = {20};
    task.CastWindow = {1000, 2500};
    task.EffectWindow = {1000, 17500};
    ResourceKey const cooldown{10, ResourceKind::SpellCooldown, 16190, 0};
    ResourceKey const water{10, ResourceKind::TotemSlot, 3, 0};
    task.Claims = {{cooldown, {1000, 302500}}, {water, {1000, 14500}}};
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    ledger.Expire(2499);
    EXPECT_TRUE(ledger.HasResource(cooldown));
    EXPECT_TRUE(ledger.HasResource(water));
    ledger.Expire(2500);
    EXPECT_FALSE(ledger.HasResource(cooldown));
    EXPECT_FALSE(ledger.HasResource(water));
    ASSERT_TRUE(ledger.Find(task.Token));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Expired);
    EXPECT_FALSE(ledger.RecordCast(task.Token, 1, 2500));
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_FALSE(UnspentDemandTide(task));
    task.AssignmentAuthority.reset();
    task.PreparedIncarnation = 1;
    EXPECT_FALSE(UnspentDemandTide(task));
    task.PreparedIncarnation = 0;
    task.NativeSourceGuid = 99;
    EXPECT_FALSE(UnspentDemandTide(task));
    task.NativeSourceGuid = 0;
    task.ObservedEvidence = EVIDENCE_SUMMON;
    EXPECT_FALSE(UnspentDemandTide(task));
    task.ObservedEvidence = 0;
    task.Recipients.clear();
    EXPECT_FALSE(UnspentDemandTide(task));
}

TEST(AutomaticManaSupportTest, HumanTideEndAllowsOneDeferredRetryOnlyForEarlierUnspentDemand)
{
    SupportTask task;
    task.Family = AbilityFamily::ManaTide;
    task.State = TaskState::Expired;
    task.Outcome = TaskOutcome::Failed;
    task.Token = ManaToken();
    task.TargetGuid = task.Token.Actor.Guid;
    task.TargetSessionEpoch = task.Token.Actor.SessionEpoch;
    task.Recipients = {20};
    task.CastWindow = {1000, 2500};
    task.EffectWindow = {1000, 17500};

    ManaPressureEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 2500));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Record(0, task.Token));
    ASSERT_TRUE(episodes.ReconcileAssignment(0, &task, 2500));
    ASSERT_TRUE(episodes.RecordExistingTotem(0, 99));
    EXPECT_FALSE(episodes.CanRetryAfterTotem(0, task));
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 12000));
    ASSERT_TRUE(episodes.ReconcileExistingTotem(0, 99, false));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 13500));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_TRUE(episodes.CanRetryAfterTotem(0, task));
    ASSERT_TRUE(episodes.Observe(1, {true, true, false}));
    EXPECT_FALSE(episodes.CanRetryAfterTotem(1, task));
    task.PreparedIncarnation = 1;
    EXPECT_FALSE(episodes.CanRetryAfterTotem(0, task));
    task.PreparedIncarnation = 0;
    auto unrelated = task;
    ++unrelated.Token.Id;
    EXPECT_FALSE(episodes.CanRetryAfterTotem(0, unrelated));
    auto retry = task;
    ++retry.Token.Id;
    retry.CastWindow = {13500, 15000};
    ASSERT_TRUE(episodes.Record(0, retry.Token));
    ASSERT_TRUE(episodes.Begin(ManaContext(), true, 15000));
    ASSERT_TRUE(episodes.ReconcileAssignment(0, &retry, 15000));
    ASSERT_TRUE(episodes.Observe(0, {true, true, false}));
    EXPECT_FALSE(episodes.CanRetryAfterTotem(0, task));
}

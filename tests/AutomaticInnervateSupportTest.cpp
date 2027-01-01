/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "AutomaticInnervateSupport.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey InnervateContext() { return {1, 631, 7, 9, 1, 1, 1, 1, 1}; }
TaskToken InnervateToken(std::uint64_t id = 1) { return {InnervateContext(), {10, 1, 1}, id, 1, 1, 1}; }
}  // namespace

TEST(AutomaticInnervateSupportTest, OnlyAnUntouchedAutomaticHealerOrderReleasesItsCooldownOnExpiry)
{
    SupportTask task;
    task.Token = InnervateToken();
    task.Family = AbilityFamily::Innervate;
    task.TargetGuid = 20;
    task.TargetSessionEpoch = 5;
    task.Recipients = {20};
    ASSERT_TRUE(UnspentDemandInnervate(task));
    task.Recipients = {21};
    EXPECT_FALSE(UnspentDemandInnervate(task));
    task.Recipients = {20};
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_FALSE(UnspentDemandInnervate(task));
    task.AssignmentAuthority.reset();
    task.PreparedIncarnation = 1;
    EXPECT_FALSE(UnspentDemandInnervate(task));
    task.PreparedIncarnation = 0;
    task.CastIncarnation = 2;
    EXPECT_FALSE(UnspentDemandInnervate(task));
    task.CastIncarnation = 0;
    task.ObservedRecipients.push_back(20);
    EXPECT_FALSE(UnspentDemandInnervate(task));
}

TEST(AutomaticInnervateSupportTest, ActualRecoveryRearmsOnlyTheObservedRecipient)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    EXPECT_FALSE(episodes.Observe(20, 1, {}));
    EXPECT_FALSE(episodes.Observe(20, 1, {true, false, false}));
    EXPECT_FALSE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_TRUE(episodes.Observe(21, 1, {true, true, false}));
    EXPECT_FALSE(episodes.Observe(20, 1, {true, false, true}));
    EXPECT_TRUE(episodes.Observe(20, 1, {true, true, false}));
}

TEST(AutomaticInnervateSupportTest, OldTaskReceiptsCannotConsumeANewEpisodeAfterActualRecovery)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken(9)));
    episodes.Observe(20, 1, {true, false, true});
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_FALSE(episodes.RecordTask(20, 1, InnervateToken(9)));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
    EXPECT_TRUE(episodes.RecordTask(20, 1, InnervateToken(2)));
}

TEST(AutomaticInnervateSupportTest, RosterPlanAndControllerRefreshCannotRearmUncertainMana)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    auto changed = InnervateContext();
    ++changed.RosterRevision;
    ++changed.WorldRosterRevision;
    ++changed.PlanRevision;
    ++changed.ControlEpoch;
    ASSERT_TRUE(episodes.Begin(changed, true, 1100));
    EXPECT_FALSE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_TRUE(episodes.Observe(21, 1, {true, true, false}));
    EXPECT_TRUE(episodes.RecordTask(21, 1, InnervateToken()));
}

TEST(AutomaticInnervateSupportTest, AChangedRecipientSessionNeedsObservedRecovery)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_FALSE(episodes.Observe(20, 2, {true, true, false}));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
    episodes.Observe(20, 2, {true, false, true});
    EXPECT_TRUE(episodes.Observe(20, 2, {true, true, false}));
}

TEST(AutomaticInnervateSupportTest, HumanAurasConsumeDemandWithoutHumanActuation)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_FALSE(episodes.ObserveExistingSource(99, 1, 55));
    EXPECT_FALSE(episodes.ObserveExistingSource(20, 2, 55));
    EXPECT_TRUE(episodes.ObserveExistingSource(20, 1, 55));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, InvalidForeignAndOldPullSourcesCannotConsumeCurrentDemand)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    auto token = InnervateToken();
    token.Actor.AiEpoch = 0;
    EXPECT_FALSE(episodes.RecordTask(20, 1, token));
    token = InnervateToken();
    ++token.Context.PullEpoch;
    EXPECT_FALSE(episodes.RecordTask(20, 1, token));
    EXPECT_FALSE(episodes.RecordTask(20, 2, InnervateToken()));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
    EXPECT_FALSE(episodes.Begin({}, true, 1100));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, RecipientAndSourceCapacityNeverEvictUncertainWork)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    for (std::uint64_t guid = 1; guid <= ManaRecipientEpisodes::MaximumRecipients; ++guid)
        ASSERT_TRUE(episodes.Observe(guid, 1, {true, true, false}));
    EXPECT_FALSE(episodes.Observe(26, 1, {true, true, false}));
    for (std::uint64_t id = 1; id <= ManaRecipientEpisodes::MaximumSources; ++id)
    {
        episodes.Observe(1, 1, {true, false, true});
        ASSERT_TRUE(episodes.Observe(1, 1, {true, true, false}));
        ASSERT_TRUE(episodes.RecordTask(1, 1, InnervateToken(id)));
    }
    episodes.Observe(1, 1, {true, false, true});
    ASSERT_TRUE(episodes.Observe(1, 1, {true, true, false}));
    EXPECT_FALSE(episodes.RecordTask(1, 1, InnervateToken(257)));
    EXPECT_FALSE(episodes.MayAssign(1, 1));
    EXPECT_TRUE(episodes.MayAssign(2, 1));
}

TEST(AutomaticInnervateSupportTest, NewPullAndOutOfCombatRetireThePreviousDemand)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    EXPECT_FALSE(episodes.Begin(InnervateContext(), false, 1100));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
    auto next = InnervateContext();
    ++next.PullEpoch;
    ASSERT_TRUE(episodes.Begin(next, true, 1200));
    EXPECT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    EXPECT_FALSE(episodes.Begin(next, true, 1199));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, OnlyDefinitelyUnstartedWorkCanReleaseItsOwnManaDemand)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken(1)));
    EXPECT_FALSE(episodes.RecordTask(20, 1, InnervateToken(2)));
    SupportTask first;
    first.Token = InnervateToken(1);
    first.State = TaskState::Cancelled;
    first.PreparedIncarnation = 123;
    EXPECT_FALSE(episodes.RejectUnstarted(20, 1, first));
    first.PreparedIncarnation = 0;
    first.CastIncarnation = 123;
    EXPECT_FALSE(episodes.RejectUnstarted(20, 1, first));
    first.CastIncarnation = 0;
    EXPECT_TRUE(episodes.RejectUnstarted(20, 1, first));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
    first.Token = InnervateToken(2);
    EXPECT_TRUE(episodes.RejectUnstarted(20, 1, first));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, HealerPriorityUsesActualManaFractionsAndStableIdentityTies)
{
    auto maximum = std::numeric_limits<std::uint32_t>::max();
    std::array members{ManaDemandMember{1, 40, 100, true}, ManaDemandMember{2, 1, 100, true},
                       ManaDemandMember{3, 0, 100, false}, ManaDemandMember{4, 2, 200, true},
                       ManaDemandMember{5, maximum, maximum, true}};
    auto ordered = OrderManaRecipients(members);
    ASSERT_TRUE(ordered);
    EXPECT_EQ(*ordered, (std::vector<std::uint64_t>{2, 4, 1, 5}));
}

TEST(AutomaticInnervateSupportTest, FinishedSuccessfulSourcesReleaseDemandButPartialAndActiveSourcesDoNot)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    SupportTask task;
    task.Token = InnervateToken();
    task.CastIncarnation = 123;
    task.EffectWindow = {1000, 10000};
    task.State = TaskState::Completed;
    task.Outcome = TaskOutcome::Partial;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 10000));
    task.Outcome = TaskOutcome::Success;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 9999));
    EXPECT_TRUE(episodes.ReleaseFinished(20, 1, task, 10000));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
    EXPECT_FALSE(episodes.RecordTask(20, 1, task.Token));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, ObservedSourceAbsenceReleasesHumanManaButCannotInventSessionRecovery)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.ObserveExistingSource(20, 1, 55));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
    ASSERT_TRUE(episodes.ObserveExistingSource(20, 1, 0));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
    EXPECT_FALSE(episodes.Observe(20, 2, {true, true, false}));
    ASSERT_TRUE(episodes.ObserveExistingSource(20, 2, 0));
    EXPECT_FALSE(episodes.MayAssign(20, 2));
}

TEST(AutomaticInnervateSupportTest, MalformedManaCannotBecomeAPriorityList)
{
    std::array members{ManaDemandMember{1, 10, 100, true}, ManaDemandMember{1, 10, 100, true}};
    EXPECT_FALSE(OrderManaRecipients(members));
    members[1].Guid = 2;
    members[1].Maximum = 0;
    EXPECT_FALSE(OrderManaRecipients(members));
    members[1].Maximum = 1;
    EXPECT_FALSE(OrderManaRecipients(members));
    std::array<ManaDemandMember, 26> oversized{};
    EXPECT_FALSE(OrderManaRecipients(oversized));
    auto empty = OrderManaRecipients({});
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
}

TEST(AutomaticInnervateSupportTest, ActualEndedTideAllowsAnotherManaFamilyWithoutInventingItsMissingPulse)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    SupportTask task;
    task.Token = InnervateToken();
    task.Family = AbilityFamily::ManaTide;
    task.CastIncarnation = 123;
    task.CastAt = 1000;
    task.State = TaskState::Completed;
    task.Outcome = TaskOutcome::Partial;
    task.NativeSourceGuid = 99;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 14000));
    task.NativeSourceEndedAt = 13000;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 12999));
    EXPECT_TRUE(episodes.ReleaseFinished(20, 1, task, 13000));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
    EXPECT_EQ(task.Outcome, TaskOutcome::Partial);
    EXPECT_FALSE(episodes.RecordTask(20, 1, task.Token));
    EXPECT_TRUE(episodes.MayAssign(20, 1));
}

TEST(AutomaticInnervateSupportTest, AnotherSessionOrPullCannotReleaseManaWithAnOldSourceEnd)
{
    ManaRecipientEpisodes episodes;
    ASSERT_TRUE(episodes.Begin(InnervateContext(), true, 1000));
    ASSERT_TRUE(episodes.Observe(20, 1, {true, true, false}));
    ASSERT_TRUE(episodes.RecordTask(20, 1, InnervateToken()));
    SupportTask task;
    task.Token = InnervateToken();
    task.CastIncarnation = 123;
    task.CastAt = 1000;
    task.NativeSourceGuid = 99;
    task.NativeSourceEndedAt = 999;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 14000));
    task.NativeSourceEndedAt = 13000;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 2, task, 14000));
    ++task.Token.Context.PullEpoch;
    EXPECT_FALSE(episodes.ReleaseFinished(20, 1, task, 14000));
    EXPECT_FALSE(episodes.MayAssign(20, 1));
}

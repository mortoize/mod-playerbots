/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TankExternalEpisode.h"

namespace
{
using namespace PlayerbotPve;

SupportTask Unspent()
{
    SupportTask task;
    task.Token = {{1, 631, 7, 9, 1, 1, 1, 1, 1}, {10, 1, 1}, 1, 1, 1, 1};
    task.Family = AbilityFamily::GuardianSpirit;
    task.TargetGuid = 99;
    task.TargetSessionEpoch = 5;
    task.Recipients = {99};
    task.State = TaskState::Expired;
    task.Outcome = TaskOutcome::Failed;
    task.Reason = SupportReason::Expired;
    return task;
}

TEST(TankExternalEpisodeTest, OnlyExactUnspentReceiptOpensBackup)
{
    TankExternalEpisode episode;
    auto task = Unspent();
    episode.Record(task.Token, 99, 5, {});
    EXPECT_FALSE(episode.Available(20));
    EXPECT_FALSE(episode.Reconcile(nullptr));
    ++task.Token.Revision;
    EXPECT_FALSE(episode.Reconcile(&task));
    --task.Token.Revision;
    ++task.TargetSessionEpoch;
    EXPECT_FALSE(episode.Reconcile(&task));
    --task.TargetSessionEpoch;
    task.TargetGuid = 100;
    EXPECT_FALSE(episode.Reconcile(&task));
    task.TargetGuid = 99;
    EXPECT_TRUE(episode.Reconcile(&task));
    EXPECT_FALSE(episode.Available(10));
    EXPECT_TRUE(episode.Available(20));
}

TEST(TankExternalEpisodeTest, BackupFailureCannotLoopBackToPrimary)
{
    TankExternalEpisode episode;
    auto task = Unspent();
    for (unsigned actor = 10; actor < 35; ++actor)
    {
        task.Token.Actor.Guid = actor;
        ++task.Token.Id;
        ASSERT_TRUE(episode.Available(actor));
        episode.Record(task.Token, 99, 5, {});
        ASSERT_TRUE(episode.Reconcile(&task));
        EXPECT_FALSE(episode.Available(10));
        EXPECT_FALSE(episode.Available(actor));
    }
    EXPECT_FALSE(episode.Available(35));
}

TEST(TankExternalEpisodeTest, PreparedExecutedAndUnknownOrCancelledWorkRemainHeld)
{
    TankExternalEpisode episode;
    auto task = Unspent();
    episode.Record(task.Token, 99, 5, {});
    task.PreparedIncarnation = 1;
    EXPECT_FALSE(episode.Reconcile(&task));
    task = Unspent();
    task.CastIncarnation = 1;
    EXPECT_FALSE(episode.Reconcile(&task));
    task = Unspent();
    task.ObservedEvidence = EVIDENCE_AURA;
    EXPECT_FALSE(episode.Reconcile(&task));
    task = Unspent();
    task.Outcome = TaskOutcome::Unknown;
    EXPECT_FALSE(episode.Reconcile(&task));
    task = Unspent();
    task.State = TaskState::Cancelled;
    task.Reason = SupportReason::AuthorizedOverride;
    EXPECT_FALSE(episode.Reconcile(&task));
    task.Reason = SupportReason::Cancelled;
    EXPECT_FALSE(episode.Reconcile(&task));
    task.Reason = SupportReason::NativeUnavailable;
    EXPECT_TRUE(episode.Reconcile(&task));
}

TEST(TankExternalEpisodeTest, ReaperAuthorityIsOccurrenceSpecific)
{
    TankExternalEpisode episode;
    PveAuthoritySource oldSource;
    PveAuthoritySource nextSource;
    auto task = Unspent();
    task.Trigger = {900, 99, oldSource.Capture()};
    episode.Record(task.Token, 99, 5, task.Trigger);
    EXPECT_TRUE(episode.FromReaper(5));
    EXPECT_FALSE(episode.FromReaper(6));
    EXPECT_FALSE(episode.Matches(5, {}));
    EXPECT_FALSE(episode.Matches(6, task.Trigger));
    auto next = task;
    next.Trigger.Authority = nextSource.Capture();
    EXPECT_FALSE(episode.Reconcile(&next));
    oldSource.Revoke();
    EXPECT_FALSE(episode.Reconcile(&task));
    next.Token.Actor.Guid = 20;
    episode.Record(next.Token, 99, 5, next.Trigger);
    EXPECT_TRUE(episode.Reconcile(&next));
    EXPECT_TRUE(episode.Available(10));
    EXPECT_FALSE(episode.Available(20));
    episode.Record(task.Token, 99, 5, {});
    EXPECT_FALSE(episode.Available(10));
}
}  // namespace

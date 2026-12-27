/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveOrderedPackGoals.h"

using namespace PlayerbotPve;

namespace
{
PveOrderedPackSnapshot Snapshot()
{
    PveOrderedPackSnapshot snapshot;
    snapshot.Content.ProfileId = 574;
    snapshot.Content.ProfileVersion = 1;
    auto* profile = FindPveContentProfile(574);
    for (auto const& selector : profile->Selectors)
        snapshot.Content.Values.push_back(selector.Symbol.starts_with("DATA_FORGE_") ? std::optional(0u)
                                                                                     : std::nullopt);
    snapshot.Instance = 41;
    snapshot.Phase = 1;
    snapshot.SampledAt = 1000;
    for (auto const& goal : FindPveOrderedPackGoals(574, 1))
        snapshot.Anchors.push_back({goal.Anchor, goal.Anchor.Spawn, 1, {1, 2, 3}, 1000, true, true});
    return snapshot;
}
void SetMask(PveOrderedPackSnapshot& snapshot, std::size_t forge, std::uint32_t value)
{
    auto goals = FindPveOrderedPackGoals(574, 1);
    auto* profile = FindPveContentProfile(574);
    for (std::size_t index = 0; index < profile->Selectors.size(); ++index)
        if (profile->Selectors[index].Symbol == goals[forge].Selector)
            snapshot.Content.Values[index] = value;
}
}  // namespace

TEST(PveOrderedPackGoalsTest, SameEntryForgeMastersFollowTheirExactNativeSpawnOrder)
{
    auto snapshot = Snapshot();
    auto goals = FindPveOrderedPackGoals(574, 1);
    ASSERT_EQ(goals.size(), 3u);
    EXPECT_EQ(goals[0].Anchor.Spawn, 125904u);
    EXPECT_EQ(goals[1].Anchor.Spawn, 125905u);
    EXPECT_EQ(goals[2].Anchor.Spawn, 125903u);
    for (std::size_t index = 0; index < goals.size(); ++index)
    {
        auto decision = SelectPveOrderedPackGoal(snapshot, 1000);
        EXPECT_EQ(decision.State, PveObjectiveState::Pending);
        EXPECT_EQ(decision.Goal, goals[index].Id);
        EXPECT_FALSE(decision.InProgress);
        SetMask(snapshot, index, goals[index].ActiveMask);
        decision = SelectPveOrderedPackGoal(snapshot, 1000);
        EXPECT_EQ(decision.Goal, goals[index].Id);
        EXPECT_TRUE(decision.InProgress);  // Engagement mask is not kill completion.
        snapshot.Anchors[index].Alive = false;
    }
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Satisfied);
}

TEST(PveOrderedPackGoalsTest, NativeResetReopensTheSamePackWithoutAdvancingToTheNextMaster)
{
    auto snapshot = Snapshot();
    SetMask(snapshot, 0, 1);
    EXPECT_TRUE(SelectPveOrderedPackGoal(snapshot, 1000).InProgress);
    SetMask(snapshot, 0, 0);
    auto decision = SelectPveOrderedPackGoal(snapshot, 1000);
    EXPECT_EQ(decision.Goal, 4u);
    EXPECT_FALSE(decision.InProgress);
    snapshot.Anchors[0].Alive = false;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOrderedPackGoalsTest, MissingOrDuplicateSpawnsAndUnloadedDeathsNeverProveCompletion)
{
    auto snapshot = Snapshot();
    snapshot.Anchors.pop_back();
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot = Snapshot();
    snapshot.Anchors[2] = snapshot.Anchors[1];
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot = Snapshot();
    snapshot.Anchors[2].Guid = snapshot.Anchors[1].Guid;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOrderedPackGoalsTest, LaterUnknownNativeMasksPreventAnEarlierApparentlyValidDecision)
{
    auto snapshot = Snapshot();
    SetMask(snapshot, 2, 3);  // EncounterState DONE is not the native forge3 mask.
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    SetMask(snapshot, 2, 4);
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).Goal, 4u);
}

TEST(PveOrderedPackGoalsTest, StaleCrossPhaseAndWrongVersionObservationsCannotBeConsumed)
{
    auto snapshot = Snapshot();
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 999).State, PveObjectiveState::Unknown);
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 2501).State, PveObjectiveState::Unknown);
    snapshot.Anchors[1].Phase = 2;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot = Snapshot();
    snapshot.Content.ProfileVersion = 2;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOrderedPackGoalsTest, HeroicUsesTheNativeForgeMasksWithoutInventingBossOrRunCompletion)
{
    auto snapshot = Snapshot();
    snapshot.Difficulty = 1;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).Goal, 4u);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(snapshot.Content, 1).State, PveObjectiveState::Unknown);
    snapshot.Difficulty = 2;
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOrderedPackGoalsTest, AnAbsentSpawnNeedsItsExplicitNativePendingRespawnAndEngagedOrDeadMask)
{
    auto snapshot = Snapshot();
    auto source = snapshot.Anchors.front().Source;
    snapshot.Anchors.erase(snapshot.Anchors.begin());
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot.Respawns.push_back({source, 1, 1000, 100000, 100100});
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    SetMask(snapshot, 0, 1);
    auto decision = SelectPveOrderedPackGoal(snapshot, 1000);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    EXPECT_EQ(decision.Goal, 5u);
    EXPECT_FALSE(decision.InProgress);
}

TEST(PveOrderedPackGoalsTest, ExpiredImminentFutureAndCrossPhaseRespawnRecordsCannotReplaceADeath)
{
    auto snapshot = Snapshot();
    auto source = snapshot.Anchors.front().Source;
    snapshot.Anchors.erase(snapshot.Anchors.begin());
    SetMask(snapshot, 0, 1);
    for (auto deadline : {99999u, 100000u, 100002u})
    {
        snapshot.Respawns = {{source, 1, 1000, 100000, deadline}};
        EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    }
    snapshot.Respawns = {{source, 1, 1001, 100000, 100100}};
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot.Respawns = {{source, 2, 1000, 100000, 100100}};
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOrderedPackGoalsTest, ARespawnRecordCannotHideAnExistingActorOrInventANativeActorGuid)
{
    auto snapshot = Snapshot();
    auto source = snapshot.Anchors.front().Source;
    SetMask(snapshot, 0, 1);
    snapshot.Respawns = {{source, 1, 1000, 100000, 100100}};
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).State, PveObjectiveState::Unknown);
    snapshot.Anchors.erase(snapshot.Anchors.begin());
    EXPECT_EQ(SelectPveOrderedPackGoal(snapshot, 1000).Goal, 5u);
    EXPECT_EQ(snapshot.Anchors.size(), 2u);
    EXPECT_EQ(snapshot.Respawns.size(), 1u);
}

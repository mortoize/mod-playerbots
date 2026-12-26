/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "InstanceScript.h"
#include "PveDungeonGoals.h"

using namespace PlayerbotPve;

namespace
{
PveContentObservation Uk()
{
    auto* profile = FindPveContentProfile(574);
    return {574, 1, std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), NOT_STARTED)};
}
void Set(PveContentObservation& value, std::string_view symbol, std::optional<std::uint32_t> state)
{
    auto* profile = FindPveContentProfile(value.ProfileId);
    auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                 [&](auto const& entry) { return entry.Symbol == symbol; });
    ASSERT_NE(selector, profile->Selectors.end());
    value.Values[std::distance(profile->Selectors.begin(), selector)] = state;
}
}  // namespace

TEST(PveDungeonGoalsTest, UkUsesNativeEncounterOrderAndTwoDistinctPairedBossSpawns)
{
    auto goals = FindPveDungeonEncounterGoals(574, 1);
    ASSERT_EQ(goals.size(), 3u);
    EXPECT_EQ(goals[0].Selector, "DATA_KELESETH");
    EXPECT_EQ(goals[1].Selector, "DATA_DALRONN_AND_SKARVALD");
    ASSERT_EQ(goals[1].Anchors.size(), 2u);
    EXPECT_NE(goals[1].Anchors[0].Spawn, goals[1].Anchors[1].Spawn);
    auto observed = Uk();
    for (std::size_t index = 0; index < goals.size(); ++index)
    {
        auto decision = SelectPveDungeonEncounterGoal(observed, 0);
        EXPECT_EQ(decision.State, PveObjectiveState::Pending);
        EXPECT_EQ(decision.Goal, goals[index].Id);
        Set(observed, goals[index].Selector, DONE);
    }
    auto complete = SelectPveDungeonEncounterGoal(observed, 0);
    EXPECT_EQ(complete.State, PveObjectiveState::Satisfied);
    EXPECT_EQ(complete.Goal, 0u);  // Encounter facts, not an emitted run-clear permission.
}

TEST(PveDungeonGoalsTest, IngvarsInProgressResurrectionDoesNotCompleteItsEncounter)
{
    auto observed = Uk();
    Set(observed, "DATA_KELESETH", DONE);
    Set(observed, "DATA_DALRONN_AND_SKARVALD", DONE);
    Set(observed, "DATA_INGVAR", IN_PROGRESS);
    auto decision = SelectPveDungeonEncounterGoal(observed, 1);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    EXPECT_EQ(decision.Goal, 3u);
    EXPECT_TRUE(decision.InProgress);
    Set(observed, "DATA_INGVAR", FAIL);
    EXPECT_FALSE(SelectPveDungeonEncounterGoal(observed, 1).InProgress);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 1).State, PveObjectiveState::Pending);
}

TEST(PveDungeonGoalsTest, MissingLaterNativeStateCannotBeHiddenByAnEarlierPendingGoal)
{
    auto observed = Uk();
    Set(observed, "DATA_INGVAR", std::nullopt);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
    Set(observed, "DATA_INGVAR", SPECIAL + 1);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
    observed.Values.pop_back();
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
}

TEST(PveDungeonGoalsTest, SourceVersionUnsupportedMapsAndWrongDifficultiesCannotSelectGoals)
{
    auto observed = Uk();
    observed.ProfileVersion = 2;
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
    observed = Uk();
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 2).State, PveObjectiveState::Unknown);
    observed.ProfileId = 575;
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
    EXPECT_TRUE(FindPveDungeonEncounterGoals(575, 1).empty());
}

TEST(PveDungeonGoalsTest, ForgeBitFlagsAreNotInterpretedAsEncounterDoneOrMandatoryBossGates)
{
    auto observed = Uk();
    Set(observed, "DATA_FORGE_1", 1);
    Set(observed, "DATA_FORGE_2", 2);
    Set(observed, "DATA_FORGE_3", 4);
    auto decision = SelectPveDungeonEncounterGoal(observed, 0);
    EXPECT_EQ(decision.Goal, 1u);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    Set(observed, "DATA_KELESETH", DONE);
    Set(observed, "DATA_DALRONN_AND_SKARVALD", DONE);
    Set(observed, "DATA_INGVAR", DONE);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Satisfied);
    // Optional forge/trash/event/movement adapters are separate work; masks alone cannot prove kills.
}

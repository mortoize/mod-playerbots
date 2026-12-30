/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "InstanceScript.h"
#include "PveDungeonGoals.h"
#include "PveUkFirstFloor.h"
#include "PveUkHallProgress.h"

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

TEST(PveDungeonGoalsTest, DrakeContactsIgnoreIdleOptionalPacksAndExcludeUpperVehicleAndFutureSummons)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
    {
        EXPECT_NE(row.Source.Spawn, 1971380u);
        EXPECT_NE(row.Source.Entry, 23970u);
        EXPECT_NE(row.Source.Entry, 23965u);
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    }
    ASSERT_EQ(actors.size(), 17u);
    auto clear = SelectPveUkDrakeBlockers(actors, 1, 2000);
    ASSERT_TRUE(clear);
    EXPECT_TRUE(clear->empty());
    actors[3].Direct = true;
    actors[5].Helper = true;
    auto blocked = SelectPveUkDrakeBlockers(actors, 1, 2000);
    ASSERT_TRUE(blocked);
    EXPECT_EQ(*blocked, (std::vector<std::uint64_t>{125951, 1971381}));
    actors[3].Direct = false;
    actors[5].Helper = false;
    actors.back().Helper = true;
    auto linked = SelectPveUkDrakeBlockers(actors, 1, 2000);
    ASSERT_TRUE(linked);
    EXPECT_EQ(*linked, (std::vector<std::uint64_t>{126032, 126041, 126042, 126046}));
    actors.back().Direct = true;
    EXPECT_EQ(SelectPveUkDrakeBlockers(actors, 1, 2000), linked);
}

TEST(PveDungeonGoalsTest, DrakeContactsRejectMissingDuplicateOrResurrectingRoomGuards)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    actors[13].Direct = true;
    auto& last = actors.back();
    last.Guid = actors.front().Guid;
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 1, 2000));
    last.Guid = 0;
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 1, 2000));
    last.Respawn = PveNativeRespawnObservation{last.Source, 1, 2000, 100, 103};
    auto linked = SelectPveUkDrakeBlockers(actors, 1, 2000);
    ASSERT_TRUE(linked);
    EXPECT_EQ(*linked, (std::vector<std::uint64_t>{126032, 126041, 126042}));
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 2, 2000));
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 1, 3000));
    last.Respawn->Source.Entry = 24083;
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 1, 2000));
    actors.pop_back();
    EXPECT_FALSE(SelectPveUkDrakeBlockers(actors, 1, 2000));
}

TEST(PveDungeonGoalsTest, PrinceApproachRequiresCurrentPatrolAndCompletedForgeRoute)
{
    PveRunMapReadiness report;
    report.OpeningPack.State = report.OrderedPacks.State = PveObjectiveState::Satisfied;
    report.Encounter = {PveObjectiveState::Pending, 1, false};
    report.Anchors.push_back({{23953, 126025}, 123, 1, {193, 197, 41}, 1000, true, true});
    EXPECT_EQ(PveUkPrinceDestination(report, 1500), report.Anchors.front().Position);
    EXPECT_FALSE(PveUkPrinceDestination(report, 1501));
    EXPECT_FALSE(PveUkPrinceDestination(report, 999));
    report.OrderedPacks.State = PveObjectiveState::Pending;
    EXPECT_FALSE(PveUkPrinceDestination(report, 1000));
    report.OrderedPacks.State = PveObjectiveState::Satisfied;
    report.Encounter.InProgress = true;
    EXPECT_FALSE(PveUkPrinceDestination(report, 1000));
    report.Encounter.InProgress = false;
    report.Anchors.front().Source.Spawn = 126026;
    EXPECT_FALSE(PveUkPrinceDestination(report, 1000));
    report.Anchors.front().Source.Spawn = 126025;
    report.Anchors.front().Position[2] = 181;
    EXPECT_FALSE(PveUkPrinceDestination(report, 1000));
    report.Anchors.clear();
    EXPECT_FALSE(PveUkPrinceDestination(report, 1000));
}

namespace
{
struct HallSample
{
    PveContentObservation Content = Uk();
    PveGroundPathObservation Step;
    std::vector<PveUkHallActor> Actors;

    HallSample()
    {
        Set(Content, "DATA_KELESETH", DONE);
        Step = {1, 574, 22, 1, 1000, {193, 197, 41}, {199, 197, 41}, {{193, 197, 41}, {199, 197, 41}}, 6};
        for (auto const& row : PveUkHallSources())
        {
            PveUkHallActor actor;
            actor.Source = row.Source;
            actor.Guid = row.Source.Spawn;
            actor.Position = row.Home;
            actor.Margin = 1.0f;
            Actors.push_back(actor);
        }
    }

    PveUkHallActor& Actor(std::uint32_t spawn)
    {
        auto it =
            std::find_if(Actors.begin(), Actors.end(), [&](auto const& row) { return row.Source.Spawn == spawn; });
        return Actors.at(std::distance(Actors.begin(), it));
    }

    std::optional<PveUkHallProgress> Assess(std::uint8_t difficulty = 0, PlayerbotPve::Milliseconds now = 1000) const
    {
        return AssessPveUkHallProgress(Content, difficulty, Step, Actors, now);
    }
};
}  // namespace

TEST(PveDungeonGoalsTest, HallStagingRequiresClearCurrentTankStepInsideBothFloors)
{
    HallSample sample;
    auto hall = sample.Assess();
    ASSERT_TRUE(hall);
    EXPECT_TRUE(CanStagePveUkHall(*hall, 1, 22, 1250));
    EXPECT_FALSE(CanStagePveUkHall(*hall, 1, 22, 1251));
    EXPECT_FALSE(CanStagePveUkHall(*hall, 2, 22, 1000));
    EXPECT_FALSE(CanStagePveUkHall(*hall, 1, 21, 1000));
    for (auto const& row : PveUkHallSources())
        EXPECT_TRUE(WithinPveUkHall(row.Home)) << row.Source.Spawn;
    hall->Step.Points.insert(hall->Step.Points.begin() + 1, {196, 197, 24});
    EXPECT_FALSE(CanStagePveUkHall(*hall, 1, 22, 1000));
    sample.Actor(126032).Position = {196, 197, 41};
    hall = sample.Assess();
    ASSERT_TRUE(hall);
    ASSERT_FALSE(hall->Blockers.empty());
    EXPECT_FALSE(CanStagePveUkHall(*hall, 1, 22, 1000));
}

TEST(PveDungeonGoalsTest, HallRequiresKelesethDoneIdlePairAndNoLaterEncounter)
{
    HallSample sample;
    ASSERT_EQ(sample.Actors.size(), 55u);
    EXPECT_TRUE(sample.Assess());
    EXPECT_TRUE(sample.Assess(1));
    EXPECT_FALSE(sample.Assess(2));
    EXPECT_FALSE(sample.Assess(0, 999));
    EXPECT_FALSE(sample.Assess(0, 1251));
    for (auto state : {NOT_STARTED, IN_PROGRESS, FAIL, SPECIAL})
    {
        Set(sample.Content, "DATA_KELESETH", state);
        EXPECT_FALSE(sample.Assess());
    }
    Set(sample.Content, "DATA_KELESETH", DONE);
    for (auto symbol : {"DATA_DALRONN_AND_SKARVALD", "DATA_INGVAR"})
    {
        for (auto state : {IN_PROGRESS, FAIL, DONE, SPECIAL})
        {
            Set(sample.Content, symbol, state);
            EXPECT_FALSE(sample.Assess());
        }
        Set(sample.Content, symbol, NOT_STARTED);
    }
}

TEST(PveDungeonGoalsTest, HallUnloadedFarBossDoesNotBlockButMissingLocalActorNeedsPendingRespawn)
{
    HallSample sample;
    sample.Actor(126023).Guid = sample.Actor(126024).Guid = 0;
    auto observed = sample.Assess();
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->DistantUnloaded, 2u);
    auto& local = sample.Actor(126041);
    local.Guid = 0;
    EXPECT_FALSE(sample.Assess());
    local.Respawn = PveNativeRespawnObservation{local.Source, 1, 1000, 100000, 100100};
    EXPECT_TRUE(sample.Assess());
    local.Respawn->RespawnAtSeconds = 100002;
    EXPECT_FALSE(sample.Assess());
    local.Respawn->RespawnAtSeconds = 100100;
    sample.Step.Start = {100, -35, 119};
    sample.Step.Destination = {106, -35, 119};
    sample.Step.Points = {sample.Step.Start, sample.Step.Destination};
    EXPECT_FALSE(sample.Assess());
}

TEST(PveDungeonGoalsTest, HallTracksTheCrossFloorPatrolAtItsCurrentPositionAndOrdersInteriorContacts)
{
    HallSample sample;
    sample.Actor(125874).Position = {197, 197, 41};
    sample.Actor(125974).Position = {195, 197, 41};
    sample.Actor(125975).Position = {195, 197, 109};
    auto observed = sample.Assess();
    ASSERT_TRUE(observed);
    ASSERT_EQ(observed->Blockers.size(), 2u);
    EXPECT_EQ(observed->Blockers.front().Source.Spawn, 125974u);
    EXPECT_FLOAT_EQ(observed->Blockers.front().AlongStep, 1.0f);
    EXPECT_FLOAT_EQ(observed->Blockers.back().AlongStep, 3.0f);
    ASSERT_EQ(observed->Linked.size(), 2u);
    EXPECT_EQ(observed->Linked.front().Source.Spawn, 125875u);
    EXPECT_EQ(observed->Linked.back().Source.Spawn, 125876u);
    sample.Actor(125876).Guid = 0;
    EXPECT_FALSE(sample.Assess());
}

TEST(PveDungeonGoalsTest, HallPairsBothBossSourcesAndRejectsGhostDuplicateAndDistortedStep)
{
    HallSample sample;
    sample.Step.Start = {100, -35, 119};
    sample.Step.Destination = {106, -35, 119};
    sample.Step.Points = {sample.Step.Start, sample.Step.Destination};
    sample.Actor(126023).Margin = 6.0f;
    auto observed = sample.Assess();
    ASSERT_TRUE(observed);
    ASSERT_EQ(observed->Blockers.size(), 1u);
    EXPECT_EQ(observed->Blockers.front().Source.Spawn, 126023u);
    ASSERT_EQ(observed->Linked.size(), 1u);
    EXPECT_EQ(observed->Linked.front().Source.Spawn, 126024u);
    sample.Actor(126024).Source.Entry = 27390;
    EXPECT_FALSE(sample.Assess());
    sample.Actor(126024).Source.Entry = 24201;
    sample.Actor(126024).Guid = sample.Actor(126023).Guid;
    EXPECT_FALSE(sample.Assess());
    sample.Actor(126024).Guid = 126024;
    sample.Step.Points.insert(sample.Step.Points.begin() + 1, {100, -35, 65});
    EXPECT_FALSE(sample.Assess());
}

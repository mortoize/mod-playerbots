/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "InstanceScript.h"
#include "NexCommander.h"
#include "NexKeristrasza.h"
#include "NexRift.h"
#include "NexTelestra.h"
#include "PveDungeonGoals.h"
#include "PveNexusOpening.h"
#include "PveNexusSpheres.h"
#include "PveOnyxiaRoute.h"
#include "PveRouteApproach.h"
#include "PveUkDrakeDamage.h"
#include "PveUkDrakeRecovery.h"
#include "PveUkFirstFloor.h"
#include "PveUkForgeBudget.h"
#include "PveUkGallery.h"
#include "PveUkHallProgress.h"
#include "PveUkPrince.h"
#include "PveUkRoomGuard.h"
#include "PveUkShield.h"
#include "PveUkWhiteTail.h"
#include "UKDrakeHall.h"
#include "UKDuoMinions.h"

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

TEST(PveDungeonGoalsTest, UkShieldUsesOneConsumedPoolBeforeStrictExpiry)
{
    PveUkShield pool{1, 2, 48066, 950, 1290, 0};
    std::array<PveUkShieldHit, 4> hits{{{0, 300}, {1289, 400}, {1290, 900}, {1500, 500}}};
    EXPECT_EQ(PreviewPveUkShield(pool, hits), 700u);
    EXPECT_FALSE(pool.LastsThrough(1290));
    hits[2].OffsetMs = 1289;
    EXPECT_EQ(PreviewPveUkShield(pool, hits), 950u);
    EXPECT_EQ(pool.Remaining, 950u);
    hits[2].Amount = std::numeric_limits<std::uint32_t>::max();
    EXPECT_EQ(PreviewPveUkShield(pool, hits), 950u);
    hits[2].OffsetMs = 100;
    EXPECT_FALSE(PreviewPveUkShield(pool, hits));
}

TEST(PveDungeonGoalsTest, UkShieldCannotProjectMissingExpiredOrCompetingAbsorbs)
{
    std::array<PveUkShieldHit, 1> hits{{{0, 300}}};
    EXPECT_FALSE(PreviewPveUkShield({1}, hits));
    EXPECT_FALSE(PreviewPveUkShield({1, 2, 48066, 900, 0, 0}, hits));
    EXPECT_FALSE(PreviewPveUkShield({1, 2, 48066, 0, 1000, 0}, hits));
    EXPECT_FALSE(PreviewPveUkShield({1, 2, 48066, 900, 1000, 1}, hits));
    EXPECT_FALSE(PreviewPveUkShield({1, 0, 48066, 900, 1000, 0}, hits));
}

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
    observed.ProfileId = 99999;
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Unknown);
    EXPECT_TRUE(FindPveDungeonEncounterGoals(99999, 1).empty());
}

TEST(PveDungeonGoalsTest, AdditionalDungeonGoalsRequireEveryNativeGateInBothModes)
{
    struct Expected
    {
        std::uint32_t Map;
        std::vector<std::uint32_t> Spawns;
    };
    for (Expected const& row : std::array{
             Expected{575, {126115, 126102, 126103, 126255}}, Expected{576, {126480, 126599, 126663, 0, 0, 0, 126453}},
             Expected{599, {126790, 126789, 126801, 126792}}, Expected{602, {126981, 126982, 126873, 126985}},
             Expected{632, {201707, 201736}}, Expected{658, {201992, 202042, 0}},
             Expected{668, {1971983, 1971984, 1972025}}})
    {
        SCOPED_TRACE(row.Map);
        auto const* profile = FindPveContentProfile(row.Map);
        ASSERT_TRUE(profile);
        auto goals = FindPveDungeonEncounterGoals(row.Map, 1);
        ASSERT_EQ(goals.size(), row.Spawns.size());
        EXPECT_TRUE(FindPveDungeonEncounterGoals(row.Map, 2).empty());
        for (std::uint8_t mode : {0, 1})
        {
            PveContentObservation observed{
                row.Map, 1, std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), std::nullopt)};
            for (auto const& goal : goals)
                Set(observed, goal.Selector, NOT_STARTED);
            for (std::size_t i = 0; i < goals.size(); ++i)
            {
                auto const& goal = goals[i];
                ASSERT_EQ(goal.Id, i + 1);
                ASSERT_EQ(goal.Anchors.size(), row.Spawns[i] ? 1u : 0u);
                if (row.Spawns[i])
                    EXPECT_EQ(goal.Anchors.front().Spawn, row.Spawns[i]);
                for (auto state : {NOT_STARTED, IN_PROGRESS, FAIL, SPECIAL})
                {
                    Set(observed, goal.Selector, state);
                    auto decision = SelectPveDungeonEncounterGoal(observed, mode);
                    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
                    EXPECT_EQ(decision.Goal, goal.Id);
                    EXPECT_EQ(decision.InProgress, state == IN_PROGRESS);
                }
                Set(observed, goal.Selector, TO_BE_DECIDED);
                auto deferred = SelectPveDungeonEncounterGoal(observed, mode);
                EXPECT_EQ(deferred.State, goal.Source == PveDungeonGoalSource::Event ? PveObjectiveState::Pending
                                                                                     : PveObjectiveState::Unknown);
                Set(observed, goal.Selector, std::nullopt);
                EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, mode).State, PveObjectiveState::Unknown);
                Set(observed, goal.Selector, DONE);
            }
            EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, mode).State, PveObjectiveState::Satisfied);
            EXPECT_EQ(EvaluatePveObjectives(observed, mode, {}).State, PveObjectiveState::Satisfied);
            EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 2).State, PveObjectiveState::Unknown);
        }
    }
}

TEST(PveDungeonGoalsTest, PrisonSpheresTribunalAndEscapeAreEventStatesEvenWhenEveryBossIsDead)
{
    for (auto map : {576u, 599u, 668u})
    {
        auto const* profile = FindPveContentProfile(map);
        ASSERT_TRUE(profile);
        auto goals = FindPveDungeonEncounterGoals(map, 1);
        unsigned events = 0;
        for (auto const& goal : goals)
        {
            if (goal.Source != PveDungeonGoalSource::Event)
                continue;
            ++events;
            PveContentObservation observed{map, 1,
                                           std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), DONE)};
            Set(observed, goal.Selector, TO_BE_DECIDED);
            auto decision = SelectPveDungeonEncounterGoal(observed, 1);
            EXPECT_EQ(decision.State, PveObjectiveState::Pending);
            EXPECT_EQ(decision.Goal, goal.Id);
            EXPECT_FALSE(decision.InProgress);
            Set(observed, goal.Selector, IN_PROGRESS);
            EXPECT_TRUE(SelectPveDungeonEncounterGoal(observed, 1).InProgress);
            Set(observed, goal.Selector, TO_BE_DECIDED + 1);
            EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 1).State, PveObjectiveState::Unknown);
            Set(observed, goals.front().Selector, NOT_STARTED);
            Set(observed, goal.Selector, std::nullopt);
            EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 1).State, PveObjectiveState::Unknown);
        }
        EXPECT_EQ(events, map == 576 ? 3u : 1u);
    }
}

TEST(PveDungeonGoalsTest, PitIntroAndStoryActorDoNotSubstituteForTheNativeTyrannusEncounter)
{
    auto goals = FindPveDungeonEncounterGoals(658, 1);
    ASSERT_EQ(goals.size(), 3u);
    EXPECT_TRUE(goals.back().Anchors.empty());
    EXPECT_EQ(goals.back().Source, PveDungeonGoalSource::Tyrannus);
    PveContentObservation observed{658, 1, std::vector<std::optional<std::uint32_t>>(5, DONE)};
    Set(observed, "DATA_INSTANCE_PROGRESS", 6);  // INSTANCE_PROGRESS_TYRANNUS_INTRO
    Set(observed, "DATA_TYRANNUS", NOT_STARTED);
    auto decision = SelectPveDungeonEncounterGoal(observed, 0);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    EXPECT_EQ(decision.Goal, 3u);
    Set(observed, "DATA_TYRANNUS", DONE);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, 0).State, PveObjectiveState::Satisfied);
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

TEST(PveDungeonGoalsTest, ProjectedFrostboltUsesBothCombatReachesAndStrictStartRange)
{
    EXPECT_TRUE(PveUkBoltRange(38.49f, 36, 1.5f, 1.5f));
    EXPECT_FALSE(PveUkBoltRange(38.5f, 36, 1.5f, 1.5f));
    EXPECT_TRUE(PveUkBoltRange(40, 36, 1.5f, 3.75f));
    EXPECT_FALSE(PveUkBoltRange(40, 36, 1.5f, 1.5f));
    EXPECT_FALSE(PveUkBoltRange(1, 0, 1.5f, 1.5f));
    EXPECT_FALSE(PveUkBoltRange(-1, 36, 1.5f, 1.5f));
}

TEST(PveDungeonGoalsTest, DrakeRegroupContainsTheObservedRangedLineAndRejectsOtherFloors)
{
    EXPECT_TRUE(PveUkFirstDrakeRegroupPoint({344.294f, 156.553f, 30.77f}));
    EXPECT_TRUE(PveUkFirstDrakeRegroupPoint({379.634f, 138.691f, 30.771f}));
    EXPECT_FALSE(PveUkFirstDrakeRegroupPoint({379.634f, 138.691f, 24.678f}));
    EXPECT_FALSE(PveUkFirstDrakeRegroupPoint({393.243f, 149.484f, 30.8612f}));
    EXPECT_TRUE(PveUkFirstDrakeRegroupGap(39.6f, false));
    EXPECT_FALSE(PveUkFirstDrakeRegroupGap(42.01f, true));
    EXPECT_FALSE(PveUkFirstDrakeRegroupGap(6.0f, false));
    EXPECT_TRUE(PveUkFirstDrakeRegroupGap(6.0f, true));
    EXPECT_FALSE(PveUkFirstDrakeRegroupGap(1.0f, true));
}

TEST(PveDungeonGoalsTest, DrakeHealerCoversWarriorButDoesNotHaveToReachTheEnemy)
{
    using Point = std::array<float, 3>;
    Point tank{0, 0, 0}, rear{0, 16, 0}, source{0, -25, 0};
    std::array<Point, 1> space{Point{0, 8, 0}}, incoming{Point{0, -10, 0}};
    auto misses = [&](bool heal, Point blind)
    {
        return !PveUkDrakeCoversLane(heal, tank, rear, space, source, incoming,
                                     [&](Point const& p) { return p != blind; });
    };
    for (auto p : {tank, rear, space.front()})
    {
        EXPECT_TRUE(misses(true, p));
        EXPECT_TRUE(misses(false, p));
    }
    for (auto p : {source, incoming.front()})
    {
        EXPECT_FALSE(misses(true, p));
        EXPECT_TRUE(misses(false, p));
    }
}

TEST(PveDungeonGoalsTest, DrakeSpreadTwoLegsRespectTheFourSecondAndThirtyYardLimits)
{
    EXPECT_TRUE(PveUkSpreadLegFits(28, 7));
    EXPECT_FALSE(PveUkSpreadLegFits(28.1f, 7));
    EXPECT_TRUE(PveUkSpreadLegFits(30, 8));
    EXPECT_FALSE(PveUkSpreadLegFits(30.1f, 8));
    EXPECT_FALSE(PveUkSpreadLegFits(0, 7));
    EXPECT_FALSE(PveUkSpreadLegFits(15, 0));
}

TEST(PveDungeonGoalsTest, DrakeStagesLongLegsFirstAndTestsEverySecondLegAgainstTheNewPositions)
{
    std::array<PveUkSpreadLegs, 5> plans{};
    std::array<std::array<float, 3>, 5> positions{};
    positions[0] = {10, 0, 0};
    for (unsigned i = 1; i < 5; ++i)
    {
        plans[i].Prefix.emplace().Points = {{0, 0, 0}, {16, 0, 0}};
        plans[i].Complete.emplace().Points = {{0, 0, 0}, {16, 0, 0}, {32, 0, 0}};
        plans[i].Tail = 1;
    }
    auto clear = [](auto, auto const&, auto, auto const&) { return true; };
    EXPECT_EQ(PveUkSpreadNext(plans, positions, clear), 1u);
    positions[1] = {16, 0, 0};
    plans[1].Prefix.reset();
    plans[1].Complete->Points = {{16, 0, 0}, {32, 0, 0}};
    plans[1].Tail = 0;
    EXPECT_EQ(PveUkSpreadNext(plans, positions, clear), 2u);
    auto blocked = [](auto j, auto const& a, auto i, auto const& b)
    { return !(j == 1 && i == 4 && a[0] == 32 && b[0] == 32); };
    EXPECT_FALSE(PveUkSpreadNext(plans, positions, blocked));
    positions[0] = {1, 0, 0};
    EXPECT_FALSE(PveUkSpreadNext(plans, positions, clear));
    positions[0] = {10, 0, 0};
    plans[4].Tail = 99;
    EXPECT_FALSE(PveUkSpreadNext(plans, positions, clear));
}

TEST(PveDungeonGoalsTest, DrakeForwardRowsCoverTheRangedHelperWithoutEnteringTheSweptCorridor)
{
    std::array source{330.0f, 130.0f, 30.0f}, rear{294.0f, 130.0f, 30.0f};
    std::array handler{339.0f, 130.0f, 30.0f};
    auto covers = [&](auto const& point)
    {
        return std::hypot(point[0] - handler[0], point[1] - handler[1]) <= 35.5f &&
               std::hypot(point[0] - rear[0], point[1] - rear[1]) <= 35.5f;
    };
    auto center = PveUkDrakeSpreadSlot(source, rear, 7.25f, 1, 1, 1);
    ASSERT_TRUE(center);
    EXPECT_FALSE(covers(*center));
    for (unsigned i = 1; i < 4; ++i)
    {
        auto slot = PveUkDrakeSpreadSlot(source, rear, 7.25f, i, 1, 5);
        ASSERT_TRUE(slot);
        EXPECT_TRUE(covers(*slot));
        EXPECT_TRUE(PveUkDrakeSupportOutside(source, rear, *slot, 7.25f));
    }
}

TEST(PveDungeonGoalsTest, DrakeSingleRowRestoresEndpointRangeWithoutShrinkingTheSafetyMargin)
{
    std::array source{330.0f, 130.0f, 30.0f}, rear{290.0f, 130.0f, 30.0f};
    auto covers = [&](auto const& point)
    {
        return std::max(std::hypot(point[0] - source[0], point[1] - source[1]),
                        std::hypot(point[0] - rear[0], point[1] - rear[1])) <= 33.2f;
    };
    for (int side : {-1, 1})
    {
        auto outer = PveUkDrakeSpreadSlot(source, rear, 7.25f, 3, side);
        ASSERT_TRUE(outer);
        EXPECT_FALSE(covers(*outer));
        for (unsigned layout = 1; layout < PveUkDrakeLayouts; ++layout)
        {
            float previous = 0;
            for (unsigned slot = 0; slot < 4; ++slot)
            {
                auto p = PveUkDrakeSpreadSlot(source, rear, 7.25f, slot, side, layout);
                ASSERT_TRUE(p);
                EXPECT_TRUE(PveUkDrakeSupportOutside(source, rear, *p, 7.25f));
                EXPECT_FLOAT_EQ(((*p)[1] - source[1]) * side, 24.5f);
                if (slot)
                    EXPECT_FLOAT_EQ((*p)[0] - previous, 1.5f);
                if (layout == 1)
                    EXPECT_TRUE(covers(*p));
                previous = (*p)[0];
            }
        }
        EXPECT_FALSE(PveUkDrakeSpreadSlot(source, rear, 7.25f, 1, side, PveUkDrakeLayouts));
    }
}

TEST(PveDungeonGoalsTest, DrakeSpreadOffersFourSeparateSlotsOnEitherSideOfTheFullCorridor)
{
    std::array source{330.0f, 130.0f, 30.0f}, rear{290.0f, 130.0f, 30.0f};
    for (int side : {-1, 1})
    {
        std::array<std::array<float, 3>, 4> slots{};
        for (unsigned i = 0; i < slots.size(); ++i)
        {
            auto slot = PveUkDrakeSpreadSlot(source, rear, 4.0f, i, side);
            ASSERT_TRUE(slot);
            slots[i] = *slot;
            EXPECT_TRUE(side * ((*slot)[1] - source[1]) > 21.0f);
            EXPECT_TRUE(PveUkDrakeSupportOutside(source, rear, *slot, 4.0f));
            for (unsigned j = 0; j < i; ++j)
                EXPECT_TRUE(std::hypot(slots[j][0] - (*slot)[0], slots[j][1] - (*slot)[1]) >= 1.49f);
        }
    }
    EXPECT_FALSE(PveUkDrakeSpreadSlot(source, rear, 4.0f, 4, 1));
    EXPECT_FALSE(PveUkDrakeSpreadSlot(source, rear, 4.0f, 2, 0));
    EXPECT_FALSE(PveUkDrakeSpreadSlot(source, source, 4.0f, 2, 1));
    EXPECT_FALSE(PveUkDrakeSpreadSlot(source, {290, 130, 32}, 4.0f, 1, 1));
    EXPECT_FALSE(PveUkDrakeSpreadSlot(source, rear, 0.0f, 2, 1));
}

TEST(PveDungeonGoalsTest, DrakeReceivingSpaceIncludesChaseKnockbackAndFacingChanges)
{
    std::array tank{300.0f, 130.0f, 30.0f}, source{320.0f, 130.0f, 30.0f};
    auto rear = PveUkDrakeRearPoint(tank, source, 1);
    ASSERT_TRUE(rear);
    EXPECT_EQ((*rear)[0], 284.0f);
    EXPECT_EQ(PveUkDrakeRearPoint(tank, source, 0), std::optional{tank});
    EXPECT_FALSE(PveUkDrakeRearPoint(tank, source, 3));
    EXPECT_FALSE(PveUkDrakeRearPoint(tank, tank, 1));
    EXPECT_FALSE(PveUkDrakeRearPoint(tank, {320, 130, 32}, 1));
    EXPECT_FALSE(PveUkDrakeSupportOutside(source, *rear, {310, 149, 30}, 3));
    EXPECT_FALSE(PveUkDrakeSupportOutside(source, *rear, {280, 130, 30}, 3));
    EXPECT_FALSE(PveUkDrakeSupportOutside(source, *rear, {330, 130, 30}, 3));
    EXPECT_TRUE(PveUkDrakeSupportOutside(source, *rear, {302, 151, 30}, 3));
    EXPECT_FALSE(PveUkDrakeSupportOutside(source, *rear, {302, 151, 36}, 3));
}

TEST(PveDungeonGoalsTest, DrakeWallNeedsAllFiveBodyAndHeadRaysAndStableRepeat)
{
    std::array<PveUkDrakeWallLane, 5> lanes;
    lanes.fill({10.0f, 10.1f, 8.91f, 8.9991f});
    EXPECT_TRUE(PveUkDrakeWallAligned(lanes));
    EXPECT_FALSE(PveUkDrakeWallAligned(std::span{lanes}.first(4)));
    for (auto bad : {PveUkDrakeWallLane{}, PveUkDrakeWallLane{10.0f, 10.6f, 8.91f, 8.9991f},
                     PveUkDrakeWallLane{10.0f, 10.1f, 8.91f, 9.40f}, PveUkDrakeWallLane{10.0f, 10.1f, 9.95f, 10.0f},
                     PveUkDrakeWallLane{10.0f, 10.1f, 7.0f, 7.1f}, PveUkDrakeWallLane{10.8f, 10.8f, 8.91f, 8.99f},
                     PveUkDrakeWallLane{10.0f, 10.1f, 8.91f, std::numeric_limits<float>::quiet_NaN()}})
    {
        auto unsafe = lanes;
        unsafe.back() = bad;
        EXPECT_FALSE(PveUkDrakeWallAligned(unsafe));
    }
}

TEST(PveDungeonGoalsTest, DrakeWallDiagnosticPreservesFirstFailingLaneAndThreshold)
{
    std::array<PveUkDrakeWallWave, 6> waves{};
    for (auto& wave : waves)
        wave.fill({10.0f, 10.1f, 8.91f, 8.91f});
    ASSERT_TRUE(PveUkDrakeWallSeriesAligned(waves, 6));
    EXPECT_TRUE(ExplainUkWallEdge(waves, 6).Check.empty());
    EXPECT_EQ(ExplainUkWallEdge(waves, 5).Check, "wave-count");
    waves[3][4].Head = 10.5f;
    waves[4][1].First = 1.0f;
    ASSERT_FALSE(PveUkDrakeWallSeriesAligned(waves, 6));
    auto failure = ExplainUkWallEdge(waves, 6);
    EXPECT_EQ(failure.Check, "body-head");
    EXPECT_EQ(failure.Lane, 4u);
    EXPECT_EQ(failure.Wave, 3u);
    EXPECT_FLOAT_EQ(failure.Measured, 0.5f);
    EXPECT_FLOAT_EQ(failure.Limit, 0.35f);
    EXPECT_FLOAT_EQ(failure.Initial.Head, 10.1f);
}

TEST(PveDungeonGoalsTest, DrakeWallDiagnosticSeparatesCenterDriftFromWaveDrift)
{
    std::array<PveUkDrakeWallWave, 6> waves{};
    for (auto& wave : waves)
        wave.fill({10.0f, 10.1f, 8.91f, 8.91f});
    auto bad = waves;
    bad.front().front() = {10.6f, 10.6f, 8.91f, 8.91f};
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(bad, 6));
    EXPECT_EQ(ExplainUkWallEdge(bad, 6).Check, "body-center");
    bad = waves;
    bad.back().fill({10.5f, 10.5f, 8.91f, 8.91f});
    EXPECT_TRUE(PveUkDrakeWallAligned(bad.back()));
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(bad, 6));
    auto moved = ExplainUkWallEdge(bad, 6);
    EXPECT_EQ(moved.Check, "body-shift");
    EXPECT_EQ(moved.Wave, 5u);
    EXPECT_FLOAT_EQ(moved.Limit, 0.35f);
    bad = waves;
    bad[1][1].Repeat = 9.10f;
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(bad, 6));
    EXPECT_EQ(ExplainUkWallEdge(bad, 6).Check, "step-retreat");
    bad[1][1].Repeat = 9.12f;
    EXPECT_EQ(ExplainUkWallEdge(bad, 6).Check, "first-advance");
}

TEST(PveDungeonGoalsTest, DrakeWallDiagnosticIdentifiesInsufficientClearanceAndInvalidData)
{
    std::array<PveUkDrakeWallWave, 3> waves{};
    for (auto& wave : waves)
        wave.fill({10.0f, 10.1f, 9.94f, 9.94f});
    ASSERT_TRUE(PveUkDrakeWallSeriesAligned(waves, 3));
    waves[1][2].Repeat = 9.96f;
    auto failure = ExplainUkWallEdge(waves, 3);
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(waves, 3));
    EXPECT_EQ(failure.Check, "clearance");
    EXPECT_FLOAT_EQ(failure.Measured, 10.0f);
    EXPECT_FLOAT_EQ(failure.Limit, 9.96f + 0.05f);
    waves[1][2].Body = waves[1][2].Head = 10.2f;
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(waves, 3));
    EXPECT_EQ(ExplainUkWallEdge(waves, 3).Check, "initial-clearance");
    waves[0][3].Head = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(ExplainUkWallEdge(waves, 3).Check, "nonfinite");
}

TEST(PveDungeonGoalsTest, SixDrakeKnocksRequireEveryLaneThroughTheEntireHorizon)
{
    auto knocks = CountPveUkDrakeEvents(24083, 40080)->Knocks;
    ASSERT_EQ(knocks, 6u);
    std::array<PveUkDrakeWallWave, 6> waves{};
    for (unsigned n = 0; n < waves.size(); ++n)
        waves[n].fill({10.0f, 10.1f, 8.91f, n ? 9.0f : 8.91f});
    EXPECT_TRUE(PveUkDrakeWallSeriesAligned(waves, knocks));
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(std::span{waves}.first(2), knocks));
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(std::span{waves}.first(5), knocks));
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(waves, 5));
    for (unsigned n = 0; n < waves.size(); ++n)
        for (unsigned lane = 0; lane < waves.front().size(); ++lane)
        {
            auto missing = waves;
            missing[n][lane] = {};
            EXPECT_FALSE(PveUkDrakeWallSeriesAligned(missing, knocks));
        }
}

TEST(PveDungeonGoalsTest, RepeatedDrakeWallStopsCannotAccumulateToleranceOrSwapWalls)
{
    auto knocks = CountPveUkDrakeEvents(24083, 120000)->Knocks;
    ASSERT_EQ(knocks, 17u);
    std::array<PveUkDrakeWallWave, 17> waves{};
    for (auto& wave : waves)
        wave.fill({10.0f, 10.1f, 8.91f, 8.91f});
    EXPECT_TRUE(PveUkDrakeWallSeriesAligned(waves, knocks));
    auto shifted = waves;
    shifted.back().fill({10.5f, 10.5f, 8.91f, 8.91f});
    EXPECT_TRUE(PveUkDrakeWallAligned(shifted.back()));
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(shifted, knocks));
    shifted = waves;
    shifted[5][4].Repeat += 0.09f;
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(shifted, knocks));
    for (unsigned n = 1; n < waves.size(); ++n)
        waves[n][2].Repeat += 0.015f * n;
    EXPECT_FALSE(PveUkDrakeWallSeriesAligned(waves, knocks));
}

TEST(PveDungeonGoalsTest, DrakeReturnCycleChargesFlightReactionAndRealSpeed)
{
    EXPECT_EQ(UkReturnCycleMs(1.94, 14.54, 7), 5018u);
    EXPECT_EQ(UkReturnCycleMs(2, 16, 4), 7000u);  // tie cannot beat a new cast
    EXPECT_GT(*UkReturnCycleMs(1.94, 14.54, 3.5), 7000u);
    EXPECT_FALSE(UkReturnCycleMs(1.94, 14.54, 0));
    EXPECT_FALSE(UkReturnCycleMs(1.94, 16.1, 7));
    EXPECT_FALSE(UkReturnCycleMs(std::numeric_limits<double>::quiet_NaN(), 10, 7));
}

TEST(PveDungeonGoalsTest, DrakeHeldHandlerKeepsBothTransitionsAndRejectsAnEarlyBreak)
{
    auto held = UkHeldWindow(27720, 40080, 2000, 50000);
    ASSERT_TRUE(held);
    EXPECT_EQ(held->Before, 2000u);
    EXPECT_EQ(held->Held, 25720u);
    EXPECT_EQ(held->After, 14360u);
    EXPECT_TRUE(UkHeldWindow(27720, 40080, 2000, 25720));
    EXPECT_FALSE(UkHeldWindow(27720, 40080, 2000, 25719));
    EXPECT_FALSE(UkHeldWindow(27720, 40080, 1499, 50000));
    EXPECT_FALSE(UkHeldWindow(27720, 40080, 3001, 50000));
    EXPECT_FALSE(UkHeldWindow(52001, 80000, 2000, 50000));
    EXPECT_FALSE(UkHeldWindow(40080, 40080, 2000, 50000));
}

TEST(PveDungeonGoalsTest, DrakeRearForecastRestoresCritSlotsSuppressedByFrontalBlock)
{
    auto front = PreviewPveUkWhiteTable(5, 10, 15, 80, 5, 0, 0, 0, 1, true, 100, 100, 1);
    ASSERT_TRUE(front);
    ASSERT_EQ(front->Crit, 0u);
    auto rear = PreviewUkRearSeries(*front, 5, 1, 100);
    ASSERT_TRUE(rear);
    EXPECT_EQ(rear->Miss, 500u);
    EXPECT_EQ(rear->Crit, 500u);
    auto tail = PreviewUkRearTail(std::array{*rear});
    ASSERT_TRUE(tail);
    EXPECT_DOUBLE_EQ(tail->Mean, 100);
    EXPECT_EQ(tail->P95, 100u);
    EXPECT_EQ(tail->P99, 200u);
    auto facingAway = PreviewPveUkWhiteTable(5, 10, 15, 80, 5, 0, 0, 0, 1, false, 100, 100, 1);
    ASSERT_TRUE(facingAway);
    EXPECT_DOUBLE_EQ(tail->Mean, facingAway->WeightedWhite);
    EXPECT_GT(tail->Mean, front->WeightedWhite);
    EXPECT_FALSE(PreviewUkRearSeries(*front, 5, 2, 100));
    EXPECT_FALSE(PreviewUkRearSeries(*front, std::numeric_limits<float>::quiet_NaN(), 1, 100));
}

TEST(PveDungeonGoalsTest, DrakeRearForecastUsesJointInclusiveRollMassAndUnequalDamage)
{
    // Both crit: 1000^2 / 10001^2 is just below 1%. Adding one slot crosses the threshold.
    std::array pair{UkRearSeries{0, 1000, 1, 100}, UkRearSeries{0, 1000, 1, 70}};
    auto tail = PreviewUkRearTail(pair);
    ASSERT_TRUE(tail);
    EXPECT_EQ(tail->P95, 270u);
    EXPECT_EQ(tail->P99, 270u);
    ++pair[0].Crit;
    auto crossed = PreviewUkRearTail(pair);
    ASSERT_TRUE(crossed);
    EXPECT_EQ(crossed->P95, 270u);
    EXPECT_EQ(crossed->P99, 340u);
    std::swap(pair[0], pair[1]);
    auto reversed = PreviewUkRearTail(pair);
    ASSERT_TRUE(reversed);
    EXPECT_EQ(reversed->P99, crossed->P99);
    auto repeated = PreviewUkRearTail(std::array{UkRearSeries{0, 1000, 2, 100}});
    ASSERT_TRUE(repeated);
    EXPECT_EQ(repeated->P99, 300u);
}

TEST(PveDungeonGoalsTest, DrakeRearForecastBoundsWorkAndRejectsBrokenDistributions)
{
    UkRearSeries row{0, 0, 128, 1000000000};
    auto valid = PreviewUkRearTail(std::array{row});
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->P95, 128000000000ULL);
    EXPECT_EQ(valid->P99, valid->P95);
    EXPECT_FALSE(PreviewUkRearTail({}));
    EXPECT_FALSE(PreviewUkRearTail(std::array{row, row, row}));
    for (auto invalid : {UkRearSeries{5000, 5002, 1, 1}, UkRearSeries{10002, 0, 1, 1}, UkRearSeries{0, 0, 129, 1},
                         UkRearSeries{0, 0, 0, 1}, UkRearSeries{0, 0, 1, 0}})
        EXPECT_FALSE(PreviewUkRearTail(std::array{row, invalid}));
}

TEST(PveDungeonGoalsTest, DrakeWhiteTablePreservesInclusiveRollAndPartialBlock)
{
    auto table = PreviewPveUkWhiteTable(5, 10, 15, 20, 5, 0, 0, 0, 1, true, 30, 100, 4);
    ASSERT_TRUE(table);
    EXPECT_EQ(table->Normal, 4501u);
    EXPECT_DOUBLE_EQ(table->WeightedWhite, 4.0 * (5501 * 100 + 2000 * 70) / 10001);
    EXPECT_DOUBLE_EQ(table->AdjustedWhite, 800.0);
    auto full = PreviewPveUkWhiteTable(0, 0, 0, 100, 0, 0, 0, 0, 1, true, 200, 100, 1);
    ASSERT_TRUE(full);
    EXPECT_EQ(full->Block, 10000u);
    EXPECT_DOUBLE_EQ(full->WeightedWhite, 100.0 / 10001);
    EXPECT_DOUBLE_EQ(full->AdjustedWhite, 100.0);
}

TEST(PveDungeonGoalsTest, DrakeWhiteTableRespectsSkillsExpertiseAndFacing)
{
    auto front = PreviewPveUkWhiteTable(5, 10, 5, 0, 0, -50, 4, 1, 0.5f, true, 0, 100, 1);
    ASSERT_TRUE(front);
    EXPECT_EQ(front->Dodge, 700u);
    EXPECT_EQ(front->Parry, 600u);
    EXPECT_EQ(front->Block, 0u);
    auto rear = PreviewPveUkWhiteTable(5, 10, 5, 40, 0, -50, 4, 1, 0.5f, false, 50, 100, 1);
    ASSERT_TRUE(rear);
    EXPECT_EQ(rear->Dodge + rear->Parry + rear->Block, 0u);
    EXPECT_EQ(rear->Miss, 500u);
    EXPECT_EQ(rear->Normal, 9501u);
}

TEST(PveDungeonGoalsTest, DrakeWhiteTableClipsLaterSlotsAndRejectsBadInput)
{
    auto capped = PreviewPveUkWhiteTable(60, 30, 20, 30, 20, 0, 0, 0, 1, true, 50, 100, 1);
    ASSERT_TRUE(capped);
    EXPECT_EQ(capped->Parry, 1001u);
    EXPECT_EQ(capped->Crit + capped->Normal + capped->Block, 0u);
    EXPECT_FALSE(
        PreviewPveUkWhiteTable(0, 5, 0, 0, 0, 0, 0, 0, std::numeric_limits<float>::quiet_NaN(), true, 0, 100, 1));
    EXPECT_FALSE(PreviewPveUkWhiteTable(0, 5, 0, 0, 0, 0, 0, 0, 1, true, 0, 0, 1));
}

TEST(PveDungeonGoalsTest, DrakeThirdKnockNeedsWallAndWiderSupportClearance)
{
    EXPECT_EQ(CountPveUkDrakeEvents(24083, 17499)->Knocks, 2u);
    EXPECT_EQ(CountPveUkDrakeEvents(24083, 17500)->Knocks, 3u);
    std::array tank{320.0f, 150.0f, 30.0f}, source{340.0f, 150.0f, 30.0f};
    EXPECT_FALSE(PveUkDrakeRearPoint(tank, source, 3));
    std::array wall{311.0f, 150.0f, 30.0f}, ally{325.0f, 170.0f, 30.0f};
    EXPECT_TRUE(PveUkDrakeSupportOutside(source, wall, ally, 3.0f));
    EXPECT_FALSE(PveUkDrakeSupportOutside(source, wall, ally, 3.0f + PveUkDrakeWall::Lateral));
    auto slot = PveUkDrakeSpreadSlot(source, wall, 3.0f + PveUkDrakeWall::Lateral, 0, 1);
    ASSERT_TRUE(slot);
    EXPECT_TRUE(PveUkDrakeSupportOutside(source, wall, *slot, 3.0f + PveUkDrakeWall::Lateral));
}

TEST(PveDungeonGoalsTest, DrakeReceivingStressRejectsPartialStagesAndHandlerMix)
{
    PveUkDrakeStage stage;
    stage.Source = {24083, 125951};
    stage.Guid = 7;
    stage.HorizonMs = 5500;
    stage.Events = *CountPveUkDrakeEvents(24083, stage.HorizonMs);
    stage.ResetMs = 2000;
    stage.SwingOpportunities = stage.RageSwingOpportunities = 3;
    stage.ArmoredWhiteMaximum = 100;
    stage.WhiteStage = 300;
    stage.KnockWeaponBonus = 30;
    stage.RendBase = 20;
    EXPECT_FALSE(PveUkDrakeIncoming(stage));
    stage.FireStage = 50;
    EXPECT_EQ(PveUkDrakeIncoming(stage), std::optional{1000.0});
    stage.RageSwingOpportunities = 4;
    EXPECT_FALSE(PveUkDrakeIncoming(stage));
    stage.RageSwingOpportunities = 3;
    stage.Source.Entry = 24082;
    EXPECT_FALSE(PveUkDrakeIncoming(stage));
}

TEST(PveDungeonGoalsTest, DrakeWatchRequiresSixContinuousSecondsOnTheSameReadyTarget)
{
    PveUkDrakeWatch watch;
    for (unsigned now = 1000; now < 7000; now += 1000)
        EXPECT_FALSE(watch.Observe(7, now));
    EXPECT_TRUE(watch.Observe(7, 7000));
    EXPECT_FALSE(watch.Observe(8, 7100));
    EXPECT_FALSE(watch.Observe(8, 15000));
    EXPECT_FALSE(watch.Observe(8, 14000));
    EXPECT_FALSE(watch.Observe(0, 14100));
    EXPECT_FALSE(watch.Observe(8, 14200));
}

TEST(PveDungeonGoalsTest, DrakeEarliestCadenceUsesCompleteTicksAndSeparateHandlerRangeOpportunities)
{
    EXPECT_FALSE(CountPveUkDrakeEvents(23953, 15000));
    EXPECT_FALSE(CountPveUkDrakeEvents(24083, 0));
    EXPECT_FALSE(CountPveUkDrakeEvents(24082, 120001));
    for (auto [time, ticks] : {std::pair{4999u, 0u}, {5000u, 1u}, {16999u, 4u}, {17000u, 5u}, {35000u, 11u}})
    {
        auto drake = CountPveUkDrakeEvents(24083, time);
        ASSERT_TRUE(drake);
        EXPECT_EQ(drake->RendTicks, ticks);
        EXPECT_EQ(drake->Throws, 0u);
    }
    auto drake = CountPveUkDrakeEvents(24083, 35000);
    ASSERT_TRUE(drake);
    EXPECT_EQ(drake->Knocks, 5u);
    EXPECT_EQ(drake->Breaths, 3u);
    EXPECT_EQ(drake->Rends, 3u);
    auto handler = CountPveUkDrakeEvents(24082, 35000);
    ASSERT_TRUE(handler);
    EXPECT_EQ(handler->Throws, 17u);
    EXPECT_EQ(handler->Strikes, 5u);
    EXPECT_EQ(handler->PhysicalDebuffMs, 21000u);
    EXPECT_EQ(handler->Rends, 0u);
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

TEST(PveDungeonGoalsTest, DrakeTankPriorityProtectsHealerThenFrontalAndNeverSelectsUpperRider)
{
    using UkDrakeHall::Pickup;
    for (auto const& row : PveUkDrakeSources)
        EXPECT_EQ(UkDrakeHall::OriginalSource(row.Source.Entry, row.Source.Spawn),
                  row.Source.Entry == 24082 || row.Source.Entry == 24083);
    EXPECT_FALSE(UkDrakeHall::OriginalSource(24083, 1971380));
    EXPECT_FALSE(UkDrakeHall::OriginalSource(24849, 1971380));
    EXPECT_FALSE(UkDrakeHall::OriginalSource(24082, 125953));
    EXPECT_FALSE(UkDrakeHall::OriginalSource(24083, 1971381));
    Pickup handler{10, false, false}, frontal{20, false, true}, healer{30, true, false};
    EXPECT_TRUE(frontal.PreferTo(handler));
    EXPECT_TRUE(healer.PreferTo(frontal));
    EXPECT_FALSE(frontal.PreferTo(healer));
    EXPECT_FALSE(Pickup{}.PreferTo(handler));
    EXPECT_TRUE((Pickup{4, false, true}.PreferTo(frontal)));
    EXPECT_FALSE(frontal.PreferTo(frontal));
}

TEST(PveDungeonGoalsTest, StagedHandlerBlockerUsesTheSameReciprocalDrakePairOnly)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn + 70u, false, false, std::nullopt});
    auto& drake = actors[4];
    auto& handler = actors[5];
    handler.Direct = true;
    drake.Helper = true;
    auto prefer = [&](float distance, bool reciprocal)
    { return PveUkPreferStagedDrake(actors, handler.Guid, drake.Guid, 1, 2000, distance, reciprocal); };
    EXPECT_FALSE(prefer(1.26f, true));
    EXPECT_FALSE(prefer(0.26f, false));
    actors.front().Direct = true;
    EXPECT_FALSE(prefer(0.26f, true));
    actors.front().Direct = false;
    EXPECT_EQ(PveUkMixedHelper(actors, handler.Guid, 1, 2000), drake.Guid);
    ASSERT_TRUE(prefer(0.26f, true));
    EXPECT_TRUE(handler.Direct);
    EXPECT_EQ(PveUkMixedHelper(actors, drake.Guid, 1, 2000), handler.Guid);
    EXPECT_FALSE(prefer(0.26f, true));
}

TEST(PveDungeonGoalsTest, MixedDrakeRequiresExactlyTheCallerAndItsActualOppositeHelper)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    auto& drake = actors[4];
    auto& handler = actors[5];
    drake.Direct = handler.Direct = true;
    EXPECT_FALSE(PveUkMixedHelper(actors, drake.Guid, 1, 2000));
    handler.Helper = true;
    EXPECT_EQ(PveUkMixedHelper(actors, 125953, 1, 2000), std::optional<std::uint64_t>{1971381});
    handler.Helper = false;
    drake.Helper = true;
    EXPECT_EQ(PveUkMixedHelper(actors, 1971381, 1, 2000), std::optional<std::uint64_t>{125953});
    actors.front().Helper = true;
    EXPECT_FALSE(PveUkMixedHelper(actors, handler.Guid, 1, 2000));
    handler.Direct = false;
    actors.front().Direct = true;
    actors.front().Helper = false;
    EXPECT_FALSE(PveUkMixedHelper(actors, actors.front().Guid, 1, 2000));
    actors.front().Direct = false;
    handler.Direct = true;
    actors.back().Guid = 0;
    EXPECT_FALSE(PveUkMixedHelper(actors, handler.Guid, 1, 2000));
    actors.back().Respawn = PveNativeRespawnObservation{actors.back().Source, 1, 2000, 100, 103};
    EXPECT_FALSE(PveUkMixedHelper(actors, handler.Guid, 2, 2000));
    EXPECT_FALSE(PveUkMixedHelper(actors, handler.Guid, 1, 3000));
}

TEST(PveDungeonGoalsTest, DrakeOnlyRemovesDuplicateWhiteSwingsWhenTheNativeChanceIsZero)
{
    PveUkDrakeStage drake{
        {24083, 125953}, 8, 5500, *CountPveUkDrakeEvents(24083, 5500), 2000, 3, 5, 100, 300, 50, 20, 0, 30, 0};
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0, false, false, false), 300);
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0, false, false, true), 500);
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0.01f, false, false, true), 0);
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0, true, false, true), 0);
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0, false, true, true), 0);
    EXPECT_EQ(PveUkWhiteDuplicate(drake, std::numeric_limits<float>::quiet_NaN(), false, false, true), 0);
    drake.WhiteStage = 0;
    EXPECT_EQ(PveUkWhiteDuplicate(drake, 0, false, false, true), 0);
}

TEST(PveDungeonGoalsTest, MixedDrakeChargesHasteAndBothFullStagesIncludingEarlyPrefix)
{
    EXPECT_FALSE(PveUkRageReset(1));
    // Float reconstruction yields 1999.9998779 ms before the first truncation.
    EXPECT_EQ(PveUkRageReset(2000), std::optional{1175u});
    PveUkDrakeStage drake{
        {24083, 125953}, 8, 5500, *CountPveUkDrakeEvents(24083, 5500), 2000, 3, 5, 100, 300, 50, 20, 0, 30, 0};
    PveUkDrakeStage handler{
        {24082, 1971381}, 9, 5500, *CountPveUkDrakeEvents(24082, 5500), 2000, 3, 3, 100, 300, 0, 0, 200, 0, 100};
    EXPECT_EQ(PveUkRageIncoming(drake), std::optional{1400.0});
    EXPECT_EQ(PveUkMixedIncoming(drake, handler), std::optional{2600.0});
    EXPECT_EQ(PveUkMixedIncoming(handler, drake), std::optional{2600.0});
    handler.Guid = 8;
    EXPECT_FALSE(PveUkMixedIncoming(drake, handler));
    handler.Guid = 9;
    drake.RageSwingOpportunities = 3;
    EXPECT_FALSE(PveUkMixedIncoming(drake, handler));
    drake = {{24083, 125953}, 8, 1176, *CountPveUkDrakeEvents(24083, 1176), 2000, 1, 2, 100, 100, 0, 0, 0, 30, 0};
    EXPECT_FALSE(PveUkMixedIncoming(drake, handler));
    handler = {{24082, 1971381}, 9, 1176, *CountPveUkDrakeEvents(24082, 1176), 2000, 1, 1, 100, 100, 0, 0, 100, 0, 100};
    EXPECT_EQ(PveUkMixedIncoming(drake, handler), std::optional{800.0});
    drake.Source.Spawn = 1971380;
    EXPECT_FALSE(PveUkMixedIncoming(drake, handler));
}

TEST(PveDungeonGoalsTest, HandlerKeepsOpenerAndRequiresVerifiedCastTimeForRangeThrows)
{
    auto limit = [](unsigned ms)
    { return PveUkHandlerThrowLimit(ms, CountPveUkDrakeEvents(24082, ms)->Throws, 2000, true); };
    EXPECT_EQ(limit(1), 1u);
    EXPECT_EQ(limit(1999), 1u);
    EXPECT_EQ(limit(2000), 2u);
    EXPECT_EQ(limit(4299), 2u);
    EXPECT_EQ(limit(4300), 3u);
    EXPECT_EQ(limit(35000), 16u);
    EXPECT_EQ(limit(40080), 18u);
    EXPECT_EQ(CountPveUkDrakeEvents(24082, 40080)->Throws, 19u);
    EXPECT_EQ(PveUkHandlerThrowLimit(40080, 19, 2000, false), 19u);
    EXPECT_EQ(PveUkHandlerThrowLimit(40080, 19, 1999, true), 19u);
    EXPECT_EQ(PveUkHandlerThrowLimit(40080, 19, 0, true), 19u);
    EXPECT_EQ(PveUkHandlerThrowLimit(40080, 20, 2000, true), 20u);
    EXPECT_EQ(PveUkHandlerThrowLimit(0, 19, 2000, true), 19u);
}

TEST(PveDungeonGoalsTest, SharedDrakeFocusRequiresExactLivePullAndStableTankThreat)
{
    UkDrakeHall::FocusWindow first{101, 24083, 125953, 500, 40080};
    EXPECT_TRUE(first.Current(500, 101, 24083, 125953));
    EXPECT_TRUE(first.Current(40579, 101, 24083, 125953));
    EXPECT_FALSE(first.Current(40580, 101, 24083, 125953));
    EXPECT_FALSE(first.Current(499, 101, 24083, 125953));
    EXPECT_FALSE(first.Current(501, 102, 24083, 125953));
    EXPECT_FALSE(first.Current(501, 101, 24083, 125948));
    EXPECT_FALSE(first.Current(501, 101, 24082, 1971381));
    first = {102, 24082, 1971381, 500, 40080};
    EXPECT_TRUE(first.Current(501, 102, 24082, 1971381));
    first = {103, 24083, 1971380, 500, 40080};
    EXPECT_FALSE(first.Current(501, 103, 24083, 1971380));
    EXPECT_TRUE(UkDrakeHall::FocusThreat(true, true, 250, 0));
    EXPECT_FALSE(UkDrakeHall::FocusThreat(true, false, 250, 10));
    EXPECT_FALSE(UkDrakeHall::FocusThreat(false, true, 250, 10));
    EXPECT_FALSE(UkDrakeHall::FocusThreat(true, true, 250, 250));
    EXPECT_FALSE(UkDrakeHall::FocusThreat(true, true, 0, 0));
    EXPECT_FALSE(UkDrakeHall::FocusThreat(true, true, std::numeric_limits<float>::quiet_NaN(), 10));
}

TEST(PveDungeonGoalsTest, DrakeDeathDoesNotRemovePreviouslyAppliedRendFromTheFocusWindow)
{
    EXPECT_EQ(PveUkFocusRendTicks(1999, 40080), 0u);
    EXPECT_EQ(PveUkFocusRendTicks(2000, 40080), 5u);
    EXPECT_EQ(PveUkFocusRendTicks(2000, 4999), 0u);
    EXPECT_EQ(PveUkFocusRendTicks(2000, 5000), 1u);
    EXPECT_EQ(PveUkFocusRendTicks(16999, 40080), 5u);
    EXPECT_EQ(PveUkFocusRendTicks(17000, 40080), 10u);
    EXPECT_EQ(PveUkFocusRendTicks(27720, 40080), 10u);
    EXPECT_EQ(PveUkFocusRendTicks(40080, 40080), 12u);
    EXPECT_FALSE(PveUkFocusRendTicks(0, 40080));
    EXPECT_FALSE(PveUkFocusRendTicks(40081, 40080));
    EXPECT_FALSE(PveUkFocusRendTicks(1, 120001));
}

TEST(PveDungeonGoalsTest, PostForgeHandlerChargesThrowStrikeAndWhiteWithoutDrakeAbilityCredit)
{
    EXPECT_TRUE(IsPveUkHandler(24082, 1971385));
    EXPECT_FALSE(IsPveUkHandler(24083, 1971385));
    EXPECT_FALSE(IsPveUkHandler(24082, 1971380));
    PveUkDrakeStage stage{
        {24082, 1971381}, 42, 5500, *CountPveUkDrakeEvents(24082, 5500), 2000, 3, 3, 100, 300, 0, 0, 200, 0, 100};
    EXPECT_EQ(PveUkHandlerIncoming(stage), std::optional{1200.0});
    EXPECT_FALSE(PveUkDrakeIncoming(stage));
    stage.Events.PhysicalDebuffMs = 0;
    EXPECT_FALSE(PveUkHandlerIncoming(stage));
    stage.Events.PhysicalDebuffMs = 3500;
    stage.ThrowStage = 201;
    EXPECT_FALSE(PveUkHandlerIncoming(stage));
    stage.ThrowStage = 200;
    stage.Events.Breaths = 1;
    EXPECT_FALSE(PveUkHandlerIncoming(stage));
    stage.Events.Breaths = 0;
    stage.Source.Spawn = 125948;
    EXPECT_FALSE(PveUkHandlerIncoming(stage));
}

TEST(PveDungeonGoalsTest, StairCallerOnlyIncludesActualHelpersAndChargesTwoBlinds)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    EXPECT_FALSE(PveUkStairContacts(actors, 126030, 1, 2000));
    actors[10].Direct = actors[11].Direct = true;
    auto contacts = PveUkStairContacts(actors, 126030, 1, 2000);
    ASSERT_TRUE(contacts);
    EXPECT_EQ(*contacts, (std::vector<std::uint64_t>{126030}));
    actors[11].Helper = actors[12].Helper = true;
    contacts = PveUkStairContacts(actors, 126030, 1, 2000);
    ASSERT_TRUE(contacts);
    EXPECT_EQ(*contacts, (std::vector<std::uint64_t>{126030, 126031, 126040}));
    actors[13].Helper = true;
    EXPECT_FALSE(PveUkStairContacts(actors, 126030, 1, 2000));
    actors[13].Helper = false;
    actors.front().Guid = 0;
    EXPECT_FALSE(PveUkStairContacts(actors, 126030, 1, 2000));
    EXPECT_EQ(PveUkRoomHorizon(8000, 2000, 2, 0, 2), std::optional{18000u});
    EXPECT_FALSE(PveUkRoomHorizon(8000, 2000, 3, 1, 2));
    EXPECT_FALSE(PveUkRoomHorizon(8000, 2000, 3, 0, 3));
}

TEST(PveDungeonGoalsTest, RoomLeaderEngagesFourWhileMemberNeedsItsOwnAssistanceScan)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    auto group = PveUkRoomContacts(actors, 126032, 1, 2000);
    ASSERT_TRUE(group);
    EXPECT_EQ(*group, (std::vector<std::uint64_t>{126032, 126041, 126042, 126046}));
    auto member = PveUkRoomContacts(actors, 126041, 1, 2000);
    ASSERT_TRUE(member);
    EXPECT_EQ(*member, (std::vector<std::uint64_t>{126041}));
    actors[13].Helper = true;
    EXPECT_FALSE(PveUkRoomContacts(actors, 126041, 1, 2000));
    actors[13].Helper = false;
    actors.front().Helper = true;
    EXPECT_FALSE(PveUkRoomContacts(actors, 126032, 1, 2000));
    actors.front().Helper = false;
    actors.back().Guid = 0;
    EXPECT_FALSE(PveUkRoomContacts(actors, 126032, 1, 2000));
    actors.back().Respawn = PveNativeRespawnObservation{actors.back().Source, 1, 2000, 100, 500};
    group = PveUkRoomContacts(actors, 126032, 1, 2000);
    ASSERT_TRUE(group);
    EXPECT_EQ(group->size(), 3u);
    EXPECT_FALSE(PveUkRoomContacts(actors, 126040, 1, 2000));
}

TEST(PveDungeonGoalsTest, RoomRunesRequireCompleteTicksAndProtectionCannotTargetSelf)
{
    EXPECT_FALSE(PveUkRoomCadence(23953, 3000));
    EXPECT_FALSE(PveUkRoomCadence(23960, 120001));
    EXPECT_EQ(PveUkRoomCadence(23960, 2999)->Pulses, 0u);
    EXPECT_EQ(PveUkRoomCadence(23960, 3000)->Pulses, 1u);
    EXPECT_EQ(PveUkRoomCadence(23960, 9000)->Pulses, 4u);
    EXPECT_EQ(PveUkRoomCadence(23960, 17999)->Pulses, 4u);
    EXPECT_EQ(PveUkRoomCadence(23960, 18000)->Pulses, 5u);
    EXPECT_EQ(PveUkRoomCadence(23960, 19000)->Shields, 2u);
    EXPECT_EQ(PveUkRoomHorizon(11000, 2000, 1, 1, false), std::optional{11000u});
    EXPECT_EQ(PveUkRoomHorizon(6000, 2000, 2, 1, false), std::optional{16000u});
    EXPECT_FALSE(PveUkRoomHorizon(35000, 2000, 4, 2, true));
    EXPECT_FALSE(PveUkRoomHorizon(2000, 1000, 1, 2, false));
}

TEST(PveDungeonGoalsTest, RoomDaggerBombBlindAndIronhelmUseIndependentNormalTimers)
{
    auto strategist = PveUkRoomCadence(23956, 15500);
    ASSERT_TRUE(strategist);
    EXPECT_EQ(strategist->Daggers, 8u);
    EXPECT_EQ(strategist->Bombs, 2u);
    EXPECT_EQ(strategist->Blinds, 1u);
    auto iron = PveUkRoomCadence(23961, 13000);
    ASSERT_TRUE(iron);
    EXPECT_EQ(iron->Strikes, 2u);
    EXPECT_EQ(iron->Slaps, 2u);
    PveUkRoomPressure guard{{23956, 126032}, 2000, 100, 1000, 50};
    EXPECT_EQ(guard.Damage(4500), std::optional{3450.0});
    guard.Source.Spawn = 126030;
    EXPECT_EQ(guard.Damage(4500), std::optional{3450.0});
    guard.Source.Spawn = 126040;
    EXPECT_FALSE(guard.Damage(4500));
}

TEST(PveDungeonGoalsTest, DalronnMinionsRequireCorrectedWildSummonAndVerifiedSummoner)
{
    EXPECT_TRUE(UkDuo::IsDalronnWave(28878, 0, 7, 7, 0));
    EXPECT_TRUE(UkDuo::IsDalronnWave(28878, 0, 8, 7, 8));
    EXPECT_FALSE(UkDuo::IsDalronnWave(28878, 0, 9, 7, 8));
    EXPECT_FALSE(UkDuo::IsDalronnWave(28878, 0, 0, 7, 0));
    EXPECT_FALSE(UkDuo::IsDalronnWave(28878, 52611, 7, 7, 8));
    EXPECT_FALSE(UkDuo::IsDalronnWave(28878, 52612, 8, 7, 8));
    EXPECT_FALSE(UkDuo::IsDalronnWave(23970, 0, 7, 7, 8));
    EXPECT_FALSE(UkDuo::IsDalronnWave(27389, 0, 7, 7, 8));
}

TEST(PveDungeonGoalsTest, DalronnRescuePrioritizesHealerThenUncoveredThenStableGuid)
{
    UkDuo::MinionPriority damage{1, false, false}, healer{5, true, true}, free{10, true, false};
    EXPECT_TRUE(damage.PreferTo({}));
    EXPECT_TRUE(healer.PreferTo(damage));
    EXPECT_TRUE(free.PreferTo(healer));
    EXPECT_FALSE(free.PreferTo({8, true, false}));
    EXPECT_FALSE(damage.PreferTo(healer));
    EXPECT_FALSE(UkDuo::MinionPriority{}.PreferTo(damage));
}

TEST(PveDungeonGoalsTest, PrincePatrolIncludesSpawnMidLegAndLoopClosure)
{
    EXPECT_EQ(PveUkPrincePatrolDistance(PveUkPrinceSpawn), std::optional{0.0f});
    for (auto const& node : PveUkPrinceWalk)
        EXPECT_EQ(PveUkPrincePatrolDistance(node), std::optional{0.0f});
    for (auto start : {PveUkPrinceSpawn, PveUkPrinceWalk.back()})
    {
        for (unsigned i = 0; i < start.size(); ++i)
            start[i] = (start[i] + PveUkPrinceWalk.front()[i]) * 0.5f;
        auto gap = PveUkPrincePatrolDistance(start);
        ASSERT_TRUE(gap);
        EXPECT_TRUE(*gap < 0.001f);
    }
    auto gap = PveUkPrincePatrolDistance({221.203f, 200.627f, 40.9015f});
    ASSERT_TRUE(gap);
    EXPECT_TRUE(*gap > 24 && *gap < 25);
    EXPECT_FALSE(PveUkPrincePatrolDistance({193.0f, std::numeric_limits<float>::quiet_NaN(), 40.0f}));
}

TEST(PveDungeonGoalsTest, PrinceRescueBoltOnlyContinuesTheExactExistingSwitch)
{
    constexpr auto tomb = 0xF130000000000001ull;
    EXPECT_TRUE(PveUkTombBoltContinuation(tomb, tomb, tomb, tomb, false, false, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(0, 0, 0, 0, false, false, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(tomb, 1, tomb, tomb, false, false, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(tomb, tomb, 1, tomb, false, false, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(tomb, tomb, tomb, 1, false, false, 100, 65));
}

TEST(PveDungeonGoalsTest, PrinceRescueBoltYieldsToCastingSupportAndIceBarrier)
{
    EXPECT_TRUE(PveUkTombBoltContinuation(7, 7, 7, 7, false, false, 66, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(7, 7, 7, 7, true, false, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(7, 7, 7, 7, false, true, 100, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(7, 7, 7, 7, false, false, 65, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(7, 7, 7, 7, false, false, 25, 65));
    EXPECT_FALSE(PveUkTombBoltContinuation(7, 7, 7, 7, false, false, std::numeric_limits<float>::quiet_NaN(), 65));
}

TEST(PveDungeonGoalsTest, PrinceRescueForecastCountsAdditionalTombsDuringLostDamage)
{
    auto fast = PlanPveUkPrinceWindow(27999, 2000, 2000, 1800);
    ASSERT_TRUE(fast);
    EXPECT_EQ(fast->Tombs, 0u);
    auto first = PlanPveUkPrinceWindow(28000, 2000, 2000, 1800);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->Tombs, 1u);
    EXPECT_EQ(first->RescueCasts, 1u);
    EXPECT_EQ(first->RescueMs, 5500u);
    EXPECT_EQ(first->HorizonMs, 35500u);
    auto overlap = PlanPveUkPrinceWindow(36000, 2000, 2000, 1800);
    ASSERT_TRUE(overlap);
    EXPECT_EQ(overlap->Tombs, 2u);
    EXPECT_EQ(overlap->HorizonMs, 51000u);
    EXPECT_FALSE(PlanPveUkPrinceWindow(119000, 2000, 2000, 1800));
    EXPECT_FALSE(PlanPveUkPrinceWindow(36000, 2000, 100, 1800));
    EXPECT_FALSE(PlanPveUkPrinceWindow(36000, 2000, 2000, 0));
}

TEST(PveDungeonGoalsTest, PrinceNormalPrisonAllowsTheSameVictimAgainAfterRescue)
{
    auto window = PlanPveUkPrinceWindow(36000, 2000, 2000, 1800);
    ASSERT_TRUE(window);
    ASSERT_EQ(window->Tombs, 2u);
    EXPECT_EQ(window->NormalPrisonDamage(27999), 0u);
    EXPECT_EQ(window->NormalPrisonDamage(28000), 2400u);
    EXPECT_EQ(window->NormalPrisonDamage(42999), 2400u);
    EXPECT_EQ(window->NormalPrisonDamage(43000), 4800u);
    EXPECT_EQ(window->NormalPrisonDamage(120000), 4800u);
    EXPECT_FALSE(window->SurvivesNormalPrisons(6000));
    EXPECT_TRUE(window->SurvivesNormalPrisons(6001));
}

TEST(PveDungeonGoalsTest, PrinceNormalTankBudgetAccountsForPrisonsIndependentlyOfHealingInterruptions)
{
    auto window = PlanPveUkPrinceWindow(36000, 2000, 2000, 1800);
    ASSERT_TRUE(window);
    auto budget = [&](double extra, std::uint64_t healing)
    {
        return EvaluatePveForgeBudget(20000, 20000, 1000, 16000 + extra, healing, Readiness::Ready, window->HorizonMs,
                                      120000, 0);
    };
    // Lost casts alone fit. A repeat tank victim still exceeds the reserve,
    // even allowing all casts. Do not combine both losses in the same event.
    EXPECT_EQ(budget(0, 8000).State, Readiness::Ready);
    auto prison = window->NormalPrisonDamage(window->HorizonMs);
    EXPECT_EQ(budget(prison, 12000).State, Readiness::NotReady);
    EXPECT_EQ(budget(prison, 14000).State, Readiness::Ready);
}

TEST(PveDungeonGoalsTest, PrinceNormalShortFightNeverChargesAPostKillTomb)
{
    auto window = PlanPveUkPrinceWindow(27999, 2000, 2000, 1800);
    ASSERT_TRUE(window);
    EXPECT_EQ(window->NormalPrisonDamage(120000), 0u);
    EXPECT_TRUE(window->SurvivesNormalPrisons(1));
    EXPECT_FALSE(window->SurvivesNormalPrisons(0));
}

TEST(PveDungeonGoalsTest, PrincePressureChargesFiveSkeletonsAndNeverCreditsFakeDeath)
{
    PveUkPrincePressure pressure{2400, 100, 4000, 50};
    EXPECT_EQ(pressure.Damage(999), std::optional{100.0});
    EXPECT_EQ(pressure.Damage(1000), std::optional{4100.0});
    EXPECT_EQ(pressure.Damage(4000), std::optional{4450.0});
    EXPECT_EQ(pressure.Damage(1000, true), std::optional{4350.0});
    EXPECT_EQ(pressure.Damage(28000), std::optional{31950.0});
    pressure.SkeletonHit = 0;
    EXPECT_FALSE(pressure.Damage(4000));
}

TEST(PveDungeonGoalsTest, PrinceRoomNeedsAllFourFormationRespawnsBeyondTheFight)
{
    std::vector<PveUkDrakePresence> actors;
    for (auto const& row : PveUkDrakeSources)
        actors.push_back({row.Source, row.Source.Spawn, false, false, std::nullopt});
    EXPECT_FALSE(PveUkPrinceRoomClear(actors, 1, 2000, 60000));
    for (auto& actor : actors)
        if (actor.Source.Spawn == 126032 || actor.Source.Spawn == 126041 || actor.Source.Spawn == 126042 ||
            actor.Source.Spawn == 126046)
        {
            actor.Guid = 0;
            actor.Respawn = PveNativeRespawnObservation{actor.Source, 1, 2000, 100, 200};
        }
    EXPECT_TRUE(PveUkPrinceRoomClear(actors, 1, 2000, 60000));
    actors.back().Respawn->RespawnAtSeconds = 167;
    EXPECT_FALSE(PveUkPrinceRoomClear(actors, 1, 2000, 60000));
    actors.back().Respawn->RespawnAtSeconds = 200;
    actors.front().Helper = true;
    EXPECT_FALSE(PveUkPrinceRoomClear(actors, 1, 2000, 60000));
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

TEST(PveDungeonGoalsTest, HallFirstGalleryKeepsTheOriginalGhoulMarginOnAShorterStep)
{
    HallSample sample;
    auto& ghoul = sample.Actor(125959);
    ghoul.Margin = 23.0f;
    auto start = ghoul.Position;
    start[1] -= 28.0f;
    auto end = start;
    end[1] += 6.0f;
    sample.Step.Start = start;
    sample.Step.Destination = end;
    sample.Step.Points = {start, end};
    auto full = sample.Assess();
    ASSERT_TRUE(full);
    ASSERT_EQ(full->Blockers.size(), 1u);
    EXPECT_EQ(full->Blockers.front().Guid, ghoul.Guid);
    EXPECT_FALSE(CanStagePveUkHall(*full, 1, 22, 1000));
    auto hint = PveUkHallPrefix(*full);
    ASSERT_TRUE(hint);
    EXPECT_NEAR((*hint)[1], start[1] + 3.5f, 0.001f);
    sample.Step.Destination = *hint;
    sample.Step.Points = {start, *hint};
    sample.Step.Length = 3.5f;
    auto shortStep = sample.Assess();
    ASSERT_TRUE(shortStep);
    EXPECT_TRUE(CanStagePveUkHall(*shortStep, 1, 22, 1000));
    EXPECT_FALSE(CanStagePveUkHall(*shortStep, 1, 22, 1251));
    EXPECT_FALSE(PveUkHallPrefix(*shortStep));
    sample.Actor(125974).Position = *hint;
    auto changed = sample.Assess();
    ASSERT_TRUE(changed);
    EXPECT_FALSE(CanStagePveUkHall(*changed, 1, 22, 1000));
    EXPECT_FALSE(PveUkHallPrefix(*changed));
}

TEST(PveDungeonGoalsTest, HallPrefixUsesPolylineDistanceAndRejectsOtherPacksOrArrivalTolerance)
{
    HallSample sample;
    auto hall = sample.Assess();
    ASSERT_TRUE(hall);
    hall->Step.Points = {{193, 197, 41}, {193, 199, 41}, {197, 199, 41}};
    hall->Step.Destination = hall->Step.Points.back();
    hall->Blockers.push_back({{24084, 125960}, 456, 5.5f});
    auto hint = PveUkHallPrefix(*hall);
    ASSERT_TRUE(hint);
    EXPECT_FLOAT_EQ((*hint)[0], 195.0f);
    EXPECT_FLOAT_EQ((*hint)[1], 199.0f);
    hall->Linked.push_back(sample.Actor(125875));
    EXPECT_FALSE(PveUkHallPrefix(*hall));
    hall->Linked.clear();
    hall->Blockers.push_back({{24085, 125974}, 457, 6.0f});
    EXPECT_FALSE(PveUkHallPrefix(*hall));
    hall->Blockers.pop_back();
    auto& contact = hall->Blockers.front();
    contact.AlongStep = 2.5f;
    EXPECT_FALSE(PveUkHallPrefix(*hall));
    contact.AlongStep = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveUkHallPrefix(*hall));
    contact.AlongStep = 5.5f;
    contact.Source.Spawn = 125954;
    EXPECT_FALSE(PveUkHallPrefix(*hall));
}

TEST(PveDungeonGoalsTest, GalleryThrowRequiresOneFreshIsolatedOriginalGhoulAndNoShorterStep)
{
    HallSample sample;
    auto& ghoul = sample.Actor(125960);
    ghoul.Position = {196, 197, 41};
    auto hall = sample.Assess();
    ASSERT_TRUE(hall);
    ASSERT_EQ(hall->Blockers.size(), 1u);
    EXPECT_TRUE(PveUkGalleryContact(*hall, 1, 22, 1250));
    EXPECT_FALSE(PveUkGalleryContact(*hall, 1, 22, 1251));
    EXPECT_FALSE(PveUkGalleryContact(*hall, 2, 22, 1000));
    EXPECT_FALSE(PveUkGalleryContact(*hall, 1, 23, 1000));
    hall->Blockers.front().AlongStep = 5;
    EXPECT_FALSE(PveUkGalleryContact(*hall, 1, 22, 1000));
    hall->Blockers.front().AlongStep = 2;
    hall->Linked.push_back(sample.Actor(125974));
    EXPECT_FALSE(PveUkGalleryContact(*hall, 1, 22, 1000));
    hall->Linked.clear();
    hall->Blockers.push_back({{24084, 125959}, 777, 4});
    EXPECT_FALSE(PveUkGalleryContact(*hall, 1, 22, 1000));
}

TEST(PveDungeonGoalsTest, GalleryScopeExcludesOtherFloorsAndChangedOriginalEntries)
{
    for (auto spawn : {125959u, 125960u, 125963u, 125964u, 125965u, 125973u})
    {
        EXPECT_TRUE(IsPveUkGalleryGhoul(24084, spawn));
        EXPECT_FALSE(IsPveUkGalleryGhoul(24085, spawn));
    }
    EXPECT_FALSE(IsPveUkGalleryGhoul(24084, 125954));
    EXPECT_FALSE(IsPveUkGalleryGhoul(24084, 125974));
    EXPECT_FALSE(IsPveUkGalleryGhoul(24084, 0));
}

TEST(PveDungeonGoalsTest, GalleryOverseerChecksWholeWalkAndOriginalDepartureEvenWhenFarNow)
{
    for (auto const& point : PveUkOverseerRoute)
        EXPECT_FALSE(PveUkGalleryOutsidePatrol(point[0], point[1], 0.1f));
    EXPECT_FALSE(PveUkGalleryOutsidePatrol(152.663f, 278.339f, 10));
    EXPECT_TRUE(PveUkGalleryOutsidePatrol(124.150f, 247.508f, 20));
    EXPECT_FALSE(PveUkGalleryOutsidePatrol(124.150f, 247.508f, 26));
    EXPECT_FALSE(PveUkGalleryOutsidePatrol(140, 250, std::numeric_limits<float>::quiet_NaN()));
}

TEST(PveDungeonGoalsTest, GalleryTankPressureRetainsParryFloorEvenWithNoHealsCredited)
{
    EXPECT_EQ(PveUkGhoulPressure(399, 2000, 2000, 300), std::optional{300.0});
    EXPECT_EQ(PveUkGhoulPressure(400, 2000, 2000, 300), std::optional{600.0});
    EXPECT_EQ(PveUkGhoulPressure(400, 2000, 200, 300), std::optional{900.0});
    auto total = PveUkGhoulPressure(4000, 2000, 2000, 300);
    ASSERT_TRUE(total);
    EXPECT_EQ(*total, 3300.0);
    EXPECT_EQ(EvaluatePveForgeBudget(5000, 5000, 600, *total, 0, Readiness::Ready, 4000, 60000, 0).State,
              Readiness::NotReady);
    EXPECT_EQ(EvaluatePveForgeBudget(5000, 5000, 600, *total, 1000, Readiness::Unknown, 4000, 60000, 0).State,
              Readiness::Unknown);
    EXPECT_FALSE(PveUkGhoulPressure(120001, 2000, 2000, 300));
    EXPECT_FALSE(PveUkGhoulPressure(400, 0, 2000, 300));
    EXPECT_FALSE(PveUkGhoulPressure(400, 2000, 0, 300));
}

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

TEST(PveDungeonGoalsTest, UpperRouteNeedsBothEarlierKillsAndAnUnstartedLivingIngvarEncounter)
{
    auto content = Uk();
    Set(content, "DATA_DALRONN_AND_SKARVALD", DONE);
    EXPECT_FALSE(CanApproachPveUkIngvar(content, 0));
    Set(content, "DATA_KELESETH", DONE);
    EXPECT_TRUE(CanApproachPveUkIngvar(content, 0));
    EXPECT_FALSE(CanApproachPveUkIngvar(content, 1));
    for (auto state : {IN_PROGRESS, FAIL, DONE, SPECIAL})
    {
        Set(content, "DATA_INGVAR", state);
        EXPECT_FALSE(CanApproachPveUkIngvar(content, 0));
    }
    Set(content, "DATA_INGVAR", std::nullopt);
    EXPECT_FALSE(CanApproachPveUkIngvar(content, 0));
}

TEST(PveDungeonGoalsTest, UpperRouteRejectsLowerFloorAndAirborneActors)
{
    EXPECT_TRUE(WithinPveUkUpperRoute({109.516f, -33.658f, 118.861f}));
    EXPECT_TRUE(WithinPveUkUpperRoute({237.977f, 13.392f, 135.278f}));
    EXPECT_TRUE(WithinPveUkUpperRoute({137.394f, -24.014f, 156.771f}));
    EXPECT_TRUE(WithinPveUkUpperRoute({263.756f, -99.9674f, 190.468f}));
    EXPECT_TRUE(WithinPveUkUpperRoute({242.677f, -333.595f, 180.56f}));
    EXPECT_FALSE(WithinPveUkUpperRoute({242.677f, -333.595f, 118.861f}));
    EXPECT_FALSE(WithinPveUkUpperRoute({191.458f, -34.0243f, 291.769f}));
    EXPECT_FALSE(WithinPveUkUpperRoute({107.214f, 38.4694f, 65.7756f}));
}

TEST(PveDungeonGoalsTest, OnyxiaStepRequiresTwoWitnessesPerMemberAndThreeSharedGrants)
{
    EXPECT_TRUE(PveGroundWitnessCountAllowed(23, true, 249, 8, 10, 0));
    EXPECT_TRUE(PveGroundWitnessCountAllowed(53, true, 249, 8, 25, 1));
    EXPECT_FALSE(PveGroundWitnessCountAllowed(52, true, 249, 8, 25, 1));
    EXPECT_FALSE(PveGroundWitnessCountAllowed(23, true, 249, 8, 10, 1));
    EXPECT_FALSE(PveGroundWitnessCountAllowed(53, true, 249, 0, 25, 1));
    EXPECT_FALSE(PveGroundWitnessCountAllowed(53, false, 249, 8, 25, 1));
    EXPECT_FALSE(PveGroundWitnessCountAllowed(53, true, 574, 8, 25, 1));
    EXPECT_TRUE(PveGroundWitnessCountAllowed(13, false, 574, 8, 5, 0));
}

TEST(PveDungeonGoalsTest, OnyxiaInteriorIncludesOriginalWarderHomesButNotTheExteriorPortal)
{
    EXPECT_TRUE(WithinOnyxiaRoute({29.1607f, -71.3372f, -8.18032f}));
    for (auto const& row : OnyxiaRoute)
        EXPECT_TRUE(WithinOnyxiaRoute(row.Home));
    EXPECT_FALSE(WithinOnyxiaRoute({-4705, -3726, 55}));
    EXPECT_FALSE(WithinOnyxiaRoute({-200, -215, -180}));
    EXPECT_TRUE(IsOnyxiaRouteGoal(105));
    EXPECT_FALSE(IsOnyxiaRouteGoal(106));
    EXPECT_FALSE(IsOnyxiaRouteGoal(4));
}

TEST(PveDungeonGoalsTest, EightRemainingDungeonOrdersMatchNativeSlotsAndBothMandatoryObjectiveSets)
{
    struct Order
    {
        std::uint32_t Map;
        std::array<std::uint32_t, 4> Spawns;
        unsigned Count;
    };
    constexpr std::array<Order, 8> orders{{
        {578, {100172, 100235, 100220, 1971378}, 4},
        {595, {}, 4},
        {600, {127422, 127424, 127507, 200143}, 4},
        {601, {127214, 127401, 132273}, 3},
        {604, {127042, 127043, 127046, 127044}, 4},
        {608, {}, 4},
        {619, {131952, 131951, 131953, 132298}, 4},
        {650, {}, 3},
    }};
    for (auto const& row : orders)
    {
        SCOPED_TRACE(row.Map);
        auto const* profile = FindPveContentProfile(row.Map);
        ASSERT_TRUE(profile);
        EXPECT_EQ(profile->Status, PveContentStatus::Declared);
        auto goals = FindPveDungeonEncounterGoals(row.Map, 1);
        ASSERT_EQ(goals.size(), row.Count);
        EXPECT_TRUE(FindPveDungeonEncounterGoals(row.Map, 2).empty());
        for (std::uint8_t mode : {0, 1})
        {
            PveContentObservation observation{
                row.Map, 1, std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), std::nullopt)};
            for (auto const& goal : goals)
                Set(observation, goal.Selector, NOT_STARTED);

            for (std::size_t i = 0; i < goals.size(); ++i)
            {
                auto const& goal = goals[i];
                auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                             [&](auto const& entry) { return entry.Symbol == goal.Selector; });
                ASSERT_NE(selector, profile->Selectors.end());
                EXPECT_EQ(goal.Id, i + 1);
                bool const gate = row.Map == 608 && i == 3;
                bool const data = row.Map == 578 || gate;
                EXPECT_EQ(selector->Kind, data ? PveNativeSelectorKind::Data : PveNativeSelectorKind::BossState);
                EXPECT_EQ(selector->Value, gate ? 30u : i + (row.Map == 600 && i >= 2 ? 1u : 0u));
                if (auto spawn = row.Spawns[i])
                {
                    EXPECT_EQ(goal.Source, PveDungeonGoalSource::Spawn);
                    ASSERT_EQ(goal.Anchors.size(), 1u);
                    EXPECT_EQ(goal.Anchors.front().Spawn, spawn);
                }
                else
                {
                    EXPECT_EQ(goal.Source, PveDungeonGoalSource::Event);
                    EXPECT_TRUE(goal.Anchors.empty());
                }
                for (auto state : {NOT_STARTED, FAIL, IN_PROGRESS, SPECIAL})
                {
                    Set(observation, goal.Selector, state);
                    auto decision = SelectPveDungeonEncounterGoal(observation, mode);
                    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
                    EXPECT_EQ(decision.Goal, goal.Id);
                    EXPECT_EQ(decision.InProgress, state == IN_PROGRESS);
                }
                Set(observation, goal.Selector, std::nullopt);
                EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, mode).State, PveObjectiveState::Unknown);
                Set(observation, goal.Selector, DONE);
            }
            EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, mode).State, PveObjectiveState::Satisfied);
            EXPECT_EQ(EvaluatePveObjectives(observation, mode, {}).State, PveObjectiveState::Satisfied);
        }
    }
}

TEST(PveDungeonGoalsTest, NativeWaveCounterAndSelectedPrisonersCannotCompleteTheVioletHold)
{
    auto const* profile = FindPveContentProfile(608);
    ASSERT_TRUE(profile);
    PveContentObservation observation{608, 1,
                                      std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), DONE)};
    Set(observation, "DATA_WAVE_COUNT", 18);
    Set(observation, "DATA_1ST_BOSS", TO_BE_DECIDED);
    auto first = SelectPveDungeonEncounterGoal(observation, 1);
    EXPECT_EQ(first.State, PveObjectiveState::Pending);
    EXPECT_EQ(first.Goal, 1u);
    Set(observation, "DATA_1ST_BOSS", DONE);
    Set(observation, "DATA_2ND_BOSS", NOT_STARTED);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, 1).Goal, 2u);
    Set(observation, "DATA_2ND_BOSS", DONE);
    Set(observation, "DATA_ENCOUNTER_STATUS", IN_PROGRESS);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, 1).Goal, 4u);
    Set(observation, "DATA_ENCOUNTER_STATUS", TO_BE_DECIDED);
    EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, 1).State, PveObjectiveState::Unknown);
}

TEST(PveDungeonGoalsTest, DynamicProgressAndNativeCountersNeverReplaceTheFinalEncounter)
{
    for (auto map : {578u, 595u, 600u, 650u})
    {
        auto const* profile = FindPveContentProfile(map);
        ASSERT_TRUE(profile);
        PveContentObservation observation{map, 1,
                                          std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), DONE)};
        if (map == 578)
            Set(observation, "DATA_CC_COUNT", 10);

        auto goals = FindPveDungeonEncounterGoals(map, 1);
        ASSERT_FALSE(goals.empty());
        Set(observation, goals.back().Selector, IN_PROGRESS);
        auto last = SelectPveDungeonEncounterGoal(observation, 0);
        EXPECT_EQ(last.State, PveObjectiveState::Pending);
        EXPECT_EQ(last.Goal, goals.back().Id);
        Set(observation, goals.front().Selector, NOT_STARTED);
        Set(observation, goals.back().Selector, std::nullopt);
        EXPECT_EQ(SelectPveDungeonEncounterGoal(observation, 0).State, PveObjectiveState::Unknown);
    }
}

namespace
{
PveContentObservation NexusAtSpheres()
{
    PveContentObservation observed{
        576, 1, std::vector<std::optional<std::uint32_t>>(FindPveContentProfile(576)->Selectors.size(), NOT_STARTED)};
    Set(observed, "DATA_MAGUS_TELESTRA_EVENT", DONE);
    Set(observed, "DATA_ANOMALUS_EVENT", DONE);
    Set(observed, "DATA_ORMOROK_EVENT", DONE);
    Set(observed, "DATA_TELESTRA_ORB", TO_BE_DECIDED);
    Set(observed, "DATA_ANOMALUS_ORB", TO_BE_DECIDED);
    Set(observed, "DATA_ORMOROK_ORB", TO_BE_DECIDED);
    return observed;
}
}  // namespace

TEST(PveDungeonGoalsTest, NexusOpeningFollowsOriginalSphereEntriesSpawnsAndNativeAcknowledgements)
{
    for (std::uint8_t mode = 0; mode < 2; ++mode)
    {
        auto observed = NexusAtSpheres();
        auto goals = FindPveDungeonEncounterGoals(576, 1);
        ASSERT_EQ(goals.size(), 7u);
        for (std::uint16_t goal = 4; goal <= 6; ++goal)
        {
            auto source = SelectPveNexusSphere(observed, mode, goal);
            ASSERT_TRUE(source);
            EXPECT_EQ(source->Entry, 188526u + goal - 4u);
            EXPECT_EQ(source->Spawn, 65547u + goal - 4u);
            EXPECT_FALSE(SelectPveNexusSphere(observed, mode, goal + 1));
            Set(observed, goals[goal - 1].Selector, NOT_STARTED);
            EXPECT_TRUE(SelectPveNexusSphere(observed, mode, goal));
            Set(observed, goals[goal - 1].Selector, DONE);
            EXPECT_FALSE(SelectPveNexusSphere(observed, mode, goal));
        }
        EXPECT_EQ(SelectPveDungeonEncounterGoal(observed, mode).Goal, 7u);
    }
}

TEST(PveDungeonGoalsTest, NexusRespectsEarlyPlayerActivationAndRejectsMissingOrConflictingStates)
{
    auto observed = NexusAtSpheres();
    Set(observed, "DATA_ANOMALUS_ORB", DONE);
    EXPECT_TRUE(SelectPveNexusSphere(observed, 1, 4));
    Set(observed, "DATA_TELESTRA_ORB", DONE);
    EXPECT_FALSE(SelectPveNexusSphere(observed, 1, 5));
    EXPECT_TRUE(SelectPveNexusSphere(observed, 1, 6));
    EXPECT_FALSE(SelectPveNexusSphere(observed, 2, 6));
    for (auto symbol : {"DATA_MAGUS_TELESTRA_EVENT", "DATA_ANOMALUS_EVENT", "DATA_ORMOROK_EVENT",
                        "DATA_KERISTRASZA_EVENT", "DATA_ORMOROK_ORB"})
    {
        auto changed = observed;
        Set(changed, symbol, IN_PROGRESS);
        EXPECT_FALSE(SelectPveNexusSphere(changed, 1, 6));
        Set(changed, symbol, std::nullopt);
        EXPECT_FALSE(SelectPveNexusSphere(changed, 1, 6));
    }
}

TEST(PveDungeonGoalsTest, NexusRejectsHumanStayOrGuardAndIncompleteNativeOpeningEvidence)
{
    auto observed = NexusAtSpheres();
    PveNexusSphereObservation sphere{4, {188526, 65547}, 123, 456, 70, 100};
    PveNexusSphereFacts facts{true, false, true, true, true, true};
    ASSERT_TRUE(MatchesPveNexusSphere(observed, 0, sphere, facts));
    using Facts = PveNexusSphereFacts;
    for (auto field : {&Facts::AutonomousParty, &Facts::StayOrGuard, &Facts::OriginalSelectableGoober,
                       &Facts::FrozenKeristrasza, &Facts::DirectUseAvailable, &Facts::InReach})
    {
        auto denied = facts;
        denied.*field = !(denied.*field);
        EXPECT_FALSE(MatchesPveNexusSphere(observed, 0, sphere, denied));
    }
    sphere.Source.Spawn = 65548;
    EXPECT_FALSE(MatchesPveNexusSphere(observed, 0, sphere, facts));
    sphere.Source = {188527, 65547};
    EXPECT_FALSE(MatchesPveNexusSphere(observed, 0, sphere, facts));
    sphere.Source.Entry = 188526;
    sphere.SampledAt = 0;
    EXPECT_FALSE(MatchesPveNexusSphere(observed, 0, sphere, facts));
    sphere.SampledAt = 100;
    Set(observed, "DATA_TELESTRA_ORB", DONE);
    EXPECT_FALSE(MatchesPveNexusSphere(observed, 0, sphere, facts));
}

TEST(PveDungeonGoalsTest, NexusOpeningRetainsTheOriginalTankInstanceAndObjectUntilCompletion)
{
    PveAuthoritySource run, policy, group, spatial, controller;
    NexusOpening start{{4, {188526, 65547}, 123, 456, 70, 100},
                       {1, {{1}}, {{2}}, 3, 4},
                       {456, 9, 10, false},
                       run.Capture(),
                       policy.Capture(),
                       group.Capture(),
                       spatial.Capture(),
                       controller.Capture()};
    auto current = start;
    current.Sphere.SampledAt = 1100;
    ASSERT_TRUE(SameNexusOpening(start, current, 1100));
    for (unsigned change = 0; change < 11; ++change)
    {
        auto stale = current;
        switch (change)
        {
            case 0:
                ++stale.Sphere.Guid;
                break;
            case 1:
                ++stale.Sphere.Source.Spawn;
                break;
            case 2:
                ++stale.Sphere.Instance;
                break;
            case 3:
                ++stale.Sphere.Goal;
                break;
            case 4:
                ++stale.Actor.SessionEpoch;
                break;
            case 5:
                ++stale.Control.ParticipantRevision;
                break;
            case 6:
                stale.Spatial = run.Capture();
                break;
            case 7:
                stale.Group = nullptr;
                break;
            case 8:
                stale.Actor.Human = true;
                break;
            case 9:
                ++stale.Sphere.Actor;
                break;
            case 10:
                stale.Policy = nullptr;
                break;
        }
        EXPECT_FALSE(SameNexusOpening(start, stale, 1100));
    }
    EXPECT_FALSE(SameNexusOpening(start, current, 1099));
    EXPECT_FALSE(SameNexusOpening(start, current, 3101));
    controller.Revoke();
    EXPECT_FALSE(SameNexusOpening(start, current, 1100));
}

TEST(PveDungeonGoalsTest, NexusApproachContainsAllNativeSpheresButExcludesUpperFloorAndOtherGoals)
{
    using namespace PlayerbotPve;
    EXPECT_TRUE(InNexusChamber({281.923f, -25.4521f, -16.9398f}));
    EXPECT_TRUE(InNexusChamber({322.153f, 14.6832f, -16.8019f}));
    EXPECT_TRUE(InNexusChamber({281.783f, 15.2074f, -16.621f}));
    EXPECT_FALSE(InNexusChamber({281.783f, 15.2074f, 1.0f}));
    EXPECT_FALSE(InNexusChamber({281.783f, 36.0f, -16.621f}));
    EXPECT_FALSE(IsNexusSphereRoute(4));
    EXPECT_FALSE(IsNexusSphereRoute(203));
    EXPECT_TRUE(IsNexusSphereRoute(204));
    EXPECT_TRUE(IsNexusSphereRoute(206));
    EXPECT_FALSE(IsNexusSphereRoute(207));
}

TEST(PveDungeonGoalsTest, NexusCommanderUsesTheInstanceSwapAndOnlyOriginalModeSpecificSpawns)
{
    using NexCommander::Source;
    for (auto entry : {27949u, 27947u})
    {
        EXPECT_TRUE(Source(0, 247105, 27949, entry, true, false, false));
        EXPECT_FALSE(Source(0, 247105, 27949, entry, false, true, true));
        EXPECT_FALSE(Source(1, 247105, 27949, entry, true, true, true));
        EXPECT_FALSE(Source(0, 4764, 27949, entry, true, false, false));
    }
    for (auto entry : {26796u, 26798u})
    {
        EXPECT_TRUE(Source(1, 4764, 26796, entry, false, true, true));
        EXPECT_FALSE(Source(1, 4764, 26796, entry, false, true, false));
        EXPECT_FALSE(Source(1, 4764, 26796, entry, true, false, true));
        EXPECT_FALSE(Source(1, 4764, 26798, entry, false, true, true));
        EXPECT_FALSE(Source(2, 4764, 26796, entry, false, true, true));
    }
    EXPECT_FALSE(Source(1, 4764, 26796, 26731, false, true, true));
}

TEST(PveDungeonGoalsTest, NexusCommanderOnlyReactsToLiveWhirlwindInsideTheActualStrike)
{
    using namespace NexCommander;
    EXPECT_TRUE(Windup(38618, 38619, 8, true, 2000));
    EXPECT_FALSE(Windup(38618, 38619, 8, false, 2000));
    EXPECT_FALSE(Windup(38618, 38619, 8, true, 0));
    EXPECT_FALSE(Windup(19134, 29544, 8, true, 2000));
    EXPECT_FALSE(Windup(38618, 38621, 8, true, 2000));
    EXPECT_FALSE(Windup(38618, 38619, 12, true, 2000));
    EXPECT_TRUE(Retreat(8, false, false));
    EXPECT_FALSE(Retreat(8.01f, false, false));
    EXPECT_FALSE(Retreat(4, true, false));
    EXPECT_FALSE(Retreat(4, false, true));
}

TEST(PveDungeonGoalsTest, NexusCommanderRejectsLateDetoursAndSegmentsCrossingIdleAggro)
{
    using namespace NexCommander;
    EXPECT_TRUE(Timely(7, 7, 1100, 9.5f));
    EXPECT_FALSE(Timely(7, 7, 1099, 9.5f));
    EXPECT_FALSE(Timely(7, 7, 1500, 8));
    EXPECT_FALSE(Timely(7, 0, 1500, 9.5f));
    EXPECT_FALSE(Timely(13, 14, 1500, 9.5f));
    EXPECT_FALSE(Clears({0, 0, 1}, {10, 0, 1}, {5, 2, 1}, 2));
    EXPECT_TRUE(Clears({0, 0, 1}, {10, 0, 1}, {5, 3, 1}, 2));
    EXPECT_FALSE(Clears({0, 0, 1}, {10, 0, 1}, {11, 0, 1}, 2));
    EXPECT_FALSE(Clears({0, 0, 1}, {0, 0, 1}, {0, 0, 1}, 2));
}

TEST(PveDungeonGoalsTest, NexusTelestraSplitExcludesFirebombThroughBothHeroicCycles)
{
    for (unsigned cycle = 0; cycle != 2; ++cycle)
    {
        EXPECT_TRUE(NexTelestra::Phase(false, false, false));
        EXPECT_FALSE(NexTelestra::Phase(true, false, false));
        EXPECT_FALSE(NexTelestra::Phase(true, true, false));
        EXPECT_FALSE(NexTelestra::Phase(false, true, false));
        EXPECT_TRUE(NexTelestra::Phase(true, true, true));
        EXPECT_FALSE(NexTelestra::Phase(false, true, true));
        EXPECT_FALSE(NexTelestra::Phase(false, false, true));
        EXPECT_FALSE(NexTelestra::Phase(true, false, true));
    }
}

TEST(PveDungeonGoalsTest, NexusTelestraTargetsOwnWildSummonsAcrossDeathsRegardlessOfThreatOrder)
{
    using namespace NexTelestra;
    std::array clones{Clone{31, 77, 26928, 0, false}, Clone{32, 77, 26929, 0, false}, Clone{33, 77, 26930, 0, false}};
    EXPECT_EQ(Choose(clones, 77, 0, false), 32u);
    std::swap(clones[0], clones[1]);
    EXPECT_EQ(Choose(clones, 77, 0, false), 32u);
    EXPECT_EQ(Choose(std::span{clones}.subspan(1), 77, 0, false), 33u);
    EXPECT_EQ(Choose(std::span{clones}.subspan(1, 1), 77, 0, false), 31u);
    EXPECT_EQ(Choose({}, 77, 0, false), 0u);
    clones[0].Summoner = 88;
    EXPECT_EQ(Choose(clones, 77, 0, false), 33u);
    clones[2].Spell = 47709;
    EXPECT_EQ(Choose(clones, 77, 0, false), 31u);
    clones[1].Entry = 26731;
    EXPECT_EQ(Choose(clones, 77, 0, false), 0u);
}

TEST(PveDungeonGoalsTest, NexusTelestraHonorsHumanFocusCrowdControlAndManualCommand)
{
    using namespace NexTelestra;
    std::array clones{Clone{31, 77, 26928, 0, false}, Clone{32, 77, 26929, 0, false}, Clone{33, 77, 26930, 0, false}};
    EXPECT_EQ(Choose(clones, 77, 31, false), 31u);
    EXPECT_EQ(Choose(clones, 77, 31, true), 0u);
    EXPECT_EQ(Choose(clones, 77, 99, false), 0u);
    clones[1].Protected = true;
    EXPECT_EQ(Choose(clones, 77, 32, false), 0u);
    EXPECT_EQ(Choose(clones, 77, 0, false), 33u);
    clones[2].Entry = 26929;
    EXPECT_EQ(Choose(clones, 77, 0, false), 0u);
}

TEST(PveDungeonGoalsTest, NexusColdRequiresReleasedOriginalBossAndTwoMobileStacks)
{
    EXPECT_TRUE(NexCold::Active(26723, 126453, true, false, false));
    EXPECT_FALSE(NexCold::Active(26723, 126453, true, true, false));
    EXPECT_FALSE(NexCold::Active(26723, 126453, true, false, true));
    EXPECT_FALSE(NexCold::Active(26723, 126453, false, false, false));
    EXPECT_FALSE(NexCold::Active(26723, 0, true, false, false));
    EXPECT_FALSE(NexCold::Active(27048, 126453, true, false, false));
    EXPECT_FALSE(NexCold::Jump(1, true, false, false, false, false));
    EXPECT_TRUE(NexCold::Jump(2, true, false, false, false, false));
    EXPECT_TRUE(NexCold::Jump(5, true, false, false, false, false));
    EXPECT_FALSE(NexCold::Jump(2, false, false, false, false, false));
    EXPECT_FALSE(NexCold::Jump(2, true, true, false, false, false));
    EXPECT_FALSE(NexCold::Jump(2, true, false, true, false, false));
    EXPECT_FALSE(NexCold::Jump(2, true, false, false, true, false));
    EXPECT_FALSE(NexCold::Jump(2, true, false, false, false, true));
}

TEST(PveDungeonGoalsTest, NexusCleanseDistinguishesNormalChainsHeroicCrystallizeAndBossPrison)
{
    using NexCold::Priority;
    for (bool heroic : {false, true})
    {
        auto root = heroic ? 48179u : 50997u;
        auto other = heroic ? 50997u : 48179u;
        auto victim = Priority(heroic, root, 9000, true, false, false, true, false, 1);
        auto healer = Priority(heroic, root, 9000, true, false, false, false, true, 1);
        EXPECT_GT(victim, 0u);
        EXPECT_GT(healer, victim);
        EXPECT_GT(Priority(heroic, root, 9000, true, false, false, false, false, 2), healer);
        EXPECT_EQ(Priority(heroic, other, 9000, true, false, false, false, true, 2), 0u);
        EXPECT_EQ(Priority(heroic, 47854, 9000, true, false, false, false, true, 2), 0u);
        EXPECT_EQ(Priority(heroic, root, 500, true, false, false, false, true, 2), 0u);
        EXPECT_EQ(Priority(heroic, root, 9000, false, false, false, false, true, 2), 0u);
        EXPECT_EQ(Priority(heroic, root, 9000, true, true, false, false, true, 2), 0u);
        EXPECT_EQ(Priority(heroic, root, 9000, true, false, true, false, true, 2), 0u);
    }
}

TEST(PveDungeonGoalsTest, AnomalusShieldDoesNotAuthorizeUnrelatedRifts)
{
    EXPECT_TRUE(NexRift::Matches(26918, 123, 123, true));
    EXPECT_FALSE(NexRift::Matches(26918, 124, 123, true));
    EXPECT_FALSE(NexRift::Matches(26918, 0, 0, true));
    EXPECT_FALSE(NexRift::Matches(26918, 123, 123, false));
    EXPECT_FALSE(NexRift::Matches(26763, 123, 123, true));
}

TEST(PveDungeonGoalsTest, OnlyTheActiveDrakeReturnMayCrossItsOwnCombat)
{
    PveOwnedRunFrame owner;
    owner.ProfileId = 574;
    owner.Members.resize(5);
    for (unsigned i = 0; i < 5; ++i)
        owner.Members[i].Actor.Guid = i + 1;
    std::array<std::uint64_t, 2> pair{6, 7};
    EXPECT_FALSE(IsUkReturnCombatant(nullptr, pair, 1, true, false));
    EXPECT_TRUE(IsUkReturnCombatant(&owner, pair, 1, true, false));
    EXPECT_TRUE(IsUkReturnCombatant(&owner, pair, 6, false, true));
    EXPECT_TRUE(IsUkReturnCombatant(&owner, pair, 7, false, true));
    EXPECT_FALSE(IsUkReturnCombatant(&owner, pair, 8, false, true));
    EXPECT_FALSE(IsUkReturnCombatant(&owner, pair, 8, true, false));
    EXPECT_FALSE(IsUkReturnCombatant(&owner, pair, 1, false, true));
    EXPECT_FALSE(IsUkReturnCombatant(&owner, pair, 6, true, false));
    EXPECT_FALSE(IsUkReturnCombatant(&owner, {}, 1, true, false));
    owner.Difficulty = 1;
    EXPECT_FALSE(IsUkReturnCombatant(&owner, pair, 1, true, false));
}

TEST(PveDungeonGoalsTest, StagedSupportDoesNotAddIdleNeighboursOnTheirSpeedAllowanceAlone)
{
    EXPECT_TRUE(PveUkAdjacentStaging(125953, 125950, true, 0.5f));
    EXPECT_TRUE(PveUkAdjacentStaging(125953, 1971382, true, 1.25f));
    EXPECT_FALSE(PveUkAdjacentStaging(125953, 1971382, true, 1.26f));
    EXPECT_FALSE(PveUkAdjacentStaging(125953, 1971382, false, 0));
    EXPECT_FALSE(PveUkAdjacentStaging(125953, 1971381, true, 0));
    EXPECT_FALSE(PveUkAdjacentStaging(125950, 1971382, true, 0));
}

TEST(PveDungeonGoalsTest, StationaryHealerBesideIdleNeighbourNeedsConfirmedDrakeWhenHandlerAppearsFirst)
{
    PveUkStagingClearance clearance;
    EXPECT_FALSE(clearance.Allows(1971381, 1971382, true, 0.26f, [] { return false; }));
    EXPECT_FALSE(clearance.Allows(1971381, 1971382, false, 0.26f, [] { return true; }));
    EXPECT_FALSE(clearance.Allows(1971381, 1971382, true, 1.26f, [] { return true; }));
    EXPECT_FALSE(clearance.Allows(1971381, 1971383, true, 0.26f, [] { return true; }));
    EXPECT_FALSE(clearance.Allows(1971382, 125950, true, 0.26f, [] { return true; }));
    EXPECT_TRUE(clearance.Confirmed(1971381));
    ASSERT_TRUE(clearance.Allows(1971381, 1971382, true, 0.26f, [] { return true; }));
    EXPECT_FALSE(clearance.Confirmed(1971381));
    EXPECT_FALSE(clearance.Confirmed(125950));
    EXPECT_TRUE(clearance.Confirmed(125953));
}

TEST(PveDungeonGoalsTest, DrakeReturnCanFinishAfterFocusButCannotExtendAnAttack)
{
    UkDrakeHall::FocusWindow window{101, 24083, 125953, 1000, 22416, 102};
    UkDrakeHall::KnockReturn point{{361, 122, 30}, 0, -1, 18500};
    EXPECT_FALSE(window.Current(23416, 101, 24083, 125953));
    EXPECT_TRUE(window.Returning(23416, 101, 24083, 125953, point));
    EXPECT_TRUE(window.Returning(24499, 101, 24083, 125953, point));
    EXPECT_FALSE(window.Returning(24500, 101, 24083, 125953, point));
    EXPECT_FALSE(window.Returning(23416, 103, 24083, 125953, point));
    EXPECT_FALSE(window.Returning(23416, 101, 24083, 125950, point));
    EXPECT_FALSE(window.Returning(18499, 101, 24083, 125953, point));
    point.CastAt = 23416;
    EXPECT_FALSE(window.Returning(23417, 101, 24083, 125953, point));
    point.CastAt = 999;
    EXPECT_FALSE(window.Returning(1001, 101, 24083, 125953, point));
}

TEST(PveDungeonGoalsTest, DrakeTankStagingIsLocalAndNeverChainsThroughArrival)
{
    using Point = std::array<float, 3>;
    for (Point const origin : {Point{359.703f, 127.234f, 30.7468f}, Point{361.445f, 123.115f, 30.7467f},
                               Point{361.669f, 122.586f, 30.7467f}})
    {
        auto target = PveUkTankStageTarget(origin);
        ASSERT_TRUE(target);
        EXPECT_NEAR((*target)[0], 355.6f, 0.2f);
        EXPECT_NEAR((*target)[1], 133.0f, 0.5f);
        EXPECT_FALSE(PveUkTankStageTarget(*target));
        PveGroundPathObservation path;
        path.Start = origin;
        path.Destination = *target;
        path.Points = {origin, *target};
        path.Length = std::hypot(origin[0] - (*target)[0], origin[1] - (*target)[1]);
        path.Map = 574;
        path.Actor = path.Phase = path.Instance = 1;
        EXPECT_TRUE(PveUkTankStagePath(path, 7));
        EXPECT_FALSE(PveUkTankStagePath(path, 1));
        path.Points.back()[1] += 1.0f;
        EXPECT_FALSE(PveUkTankStagePath(path, 7));
        path.Destination = path.Points.back();
        EXPECT_FALSE(PveUkTankStagePath(path, 7));
    }
    EXPECT_FALSE(PveUkTankStageTarget({359, 127, 34}));
    std::array second{342.189f, 166.336f, 30.78f};
    auto next = PveUkTankStageTarget(second, 125949);
    ASSERT_TRUE(next);
    EXPECT_FALSE(PveUkTankStageTarget(*next, 125949));
    EXPECT_FALSE(PveUkTankStageTarget(second, 125950));
    EXPECT_FALSE(PveUkTankStageTarget(second));
    PveGroundPathObservation lane;
    lane.Start = second;
    lane.Destination = *next;
    lane.Points = {second, *next};
    lane.Length = std::hypot((*next)[0] - second[0], (*next)[1] - second[1]);
    lane.Map = 574;
    lane.Actor = lane.Phase = lane.Instance = 1;
    EXPECT_TRUE(PveUkTankStagePath(lane, 7, 125949));
    EXPECT_FALSE(PveUkTankStagePath(lane, 7, 125953));
    EXPECT_FALSE(PveUkTankStageTarget({339, 110, 30.74f}));
}

TEST(PveDungeonGoalsTest, DrakeReturnProbeUsesOneCompleteSetPerObservationAndNeverReusesDispatchEvidence)
{
    unsigned reads = 0, checks = 0;
    auto observe = [&]()
    {
        ++reads;
        return std::vector<PveGroundPathObservation>(30);
    };
    auto clear = [&](auto const&)
    {
        ++checks;
        return true;
    };
    PveUkReturnProbe skipped;
    EXPECT_TRUE(skipped.Check(observe, clear));
    EXPECT_EQ(reads, 0u);
    PveUkReturnProbe planned;
    planned.Required = true;
    for (unsigned layout = 0; layout < PveUkDrakeLayouts * 2; ++layout)
        EXPECT_TRUE(planned.Check(observe, clear));
    EXPECT_EQ(reads, 1u);
    EXPECT_EQ(checks, 30u);
    PveUkReturnProbe dispatch;
    dispatch.Required = true;
    EXPECT_FALSE(dispatch.Check(observe, [](auto const&) { return false; }));
    EXPECT_FALSE(dispatch.Check(observe, clear));
    EXPECT_EQ(reads, 2u);
    PveUkReturnProbe incomplete;
    incomplete.Required = true;
    EXPECT_FALSE(incomplete.Check([] { return std::vector<PveGroundPathObservation>(29); }, clear));
    EXPECT_EQ(checks, 30u);
}

TEST(PveDungeonGoalsTest, DrakeFailedIdleRetryDoesNotThrottleFreshSourcesOrActiveMovement)
{
    EXPECT_TRUE(PveUkRetryPending(1749, 1000, true, false));
    EXPECT_FALSE(PveUkRetryPending(1750, 1000, true, false));
    EXPECT_FALSE(PveUkRetryPending(999, 1000, true, false));
    EXPECT_FALSE(PveUkRetryPending(1250, 1000, false, false));
    EXPECT_FALSE(PveUkRetryPending(1250, 1000, true, true));
    EXPECT_FALSE(PveUkRetryPending(250, 0, true, false));
    unsigned attempts = 0;
    PlayerbotPve::Milliseconds last = 0;
    for (PlayerbotPve::Milliseconds now = 1000; now < 7000; now += 250)
        if (!PveUkRetryPending(now, last, true, false))
        {
            ++attempts;
            last = now;
        }
    EXPECT_EQ(attempts, 8u);
}

TEST(PveDungeonGoalsTest, DrakeFullThirdKnockRequiresTheReverseLaneAndCanOutliveFocus)
{
    auto full = CountPveUkDrakeEvents(24083, 22416);
    ASSERT_TRUE(full);
    EXPECT_EQ(full->Knocks, 3u);
    UkDrakeHall::KnockReturn outgoing{{360, 127, 30}, 0, -1, 17500};
    UkDrakeHall::KnockReturn reversed{{360, 127, 30}, 0, 1, 17500};
    EXPECT_TRUE(outgoing.InLane({360, 112.46f, 30}, 2));
    EXPECT_FALSE(outgoing.InLane({360, 141.54f, 30}, 2));
    EXPECT_TRUE(reversed.InLane({360, 141.54f, 30}, 2));
    EXPECT_TRUE(reversed.Timely(20440, 14.54f, 7));
    EXPECT_FALSE(reversed.Timely(21500, 14.54f, 7));
    EXPECT_GT(20440u + unsigned(std::ceil(14540.0 / 7)), 22416u);
}

TEST(PveDungeonGoalsTest, KnockReturnStaysOnTheObservedRearLane)
{
    UkDrakeHall::KnockReturn sample{{360, 127, 30}, 0, -1, 200};
    EXPECT_TRUE(sample.InLane({360, 113, 30.2f}, 2));
    EXPECT_FALSE(sample.InLane({360, 130, 30}, 2));
    EXPECT_FALSE(sample.InLane({361, 114, 30}, 2));
    EXPECT_FALSE(sample.InLane({360, 114, 31}, 2));
    EXPECT_FALSE(sample.InLane({360, 111, 30}, 2));
    EXPECT_FALSE(sample.InLane(sample.Launch, 2));
    EXPECT_TRUE(sample.InLane(sample.Launch, -0.5f));
}

TEST(PveDungeonGoalsTest, KnockReturnLeavesReactionTimeBeforeAnotherCast)
{
    UkDrakeHall::KnockReturn sample{{360, 127, 30}, 0, -1, 200};
    EXPECT_TRUE(sample.Timely(2200, 14.55f, 7));
    EXPECT_FALSE(sample.Timely(200, 14, 7));
    EXPECT_FALSE(sample.Timely(4200, 14, 7));
    EXPECT_FALSE(sample.Timely(2200, 14, 3));
    EXPECT_FALSE(sample.Timely(2200, 17, 7));
    sample = {};
    EXPECT_FALSE(sample.Timely(2200, 14, 7));
}

TEST(PveDungeonGoalsTest, HandlerRescueChoosesOneAvailableCasterAcrossRosterOrders)
{
    std::array<UkDrakeHall::RescueCaster, 3> mages{{{4, true}, {3, false}, {5, true}}};
    EXPECT_EQ(UkDrakeHall::ChooseRescueCaster(mages), 4u);
    std::reverse(mages.begin(), mages.end());
    EXPECT_EQ(UkDrakeHall::ChooseRescueCaster(mages), 4u);
    mages[2].Available = false;
    EXPECT_EQ(UkDrakeHall::ChooseRescueCaster(mages), 5u);
    mages[0].Available = false;
    EXPECT_EQ(UkDrakeHall::ChooseRescueCaster(mages), 0u);
    mages[0] = {3, true};
    EXPECT_EQ(UkDrakeHall::ChooseRescueCaster(mages), 0u);
}

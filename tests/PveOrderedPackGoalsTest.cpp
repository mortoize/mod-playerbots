/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "PveOrderedPackGoals.h"
#include "PveUkForgeAssistance.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgeChasePair.h"
#include "PveUkForgePatrol.h"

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

TEST(PveOrderedPackGoalsTest, WaitForFirstSmithBeforeAdvancingBeyondTheThrowWindow)
{
    using Point = std::array<float, 3>;
    Point const next{238.6f, -60, 24.6786f};
    Point const tank{232.823f, -61.1739f, 24.6786f};
    EXPECT_TRUE(PveFirstForgePatrolStage(4, tank, next));
    EXPECT_TRUE(PveFirstForgePatrolStage(4, {231.758f, -59.9488f, 24.6786f}, next));
    EXPECT_TRUE(PveFirstForgePatrolStage(4, {233.933f, -60.4669f, 24.6786f}, next));
    EXPECT_FALSE(PveFirstForgePatrolStage(5, tank, next));
    EXPECT_FALSE(PveFirstForgePatrolStage(4, tank, {234, -60, 24.6786f}));
    EXPECT_FALSE(PveFirstForgePatrolStage(4, tank, {244.489f, -58.3622f, 24.6786f}));
    EXPECT_FALSE(PveFirstForgePatrolStage(4, tank, {238, -60, std::numeric_limits<float>::quiet_NaN()}));
    EXPECT_FALSE(PveFirstForgePatrolStage(4, {244.489f, -58.3622f, 24.6786f}, next));
}

TEST(PveOrderedPackGoalsTest, ReturningSmithCanCallAWorkerBeforeReachingTheTank)
{
    using Point = std::array<float, 3>;
    // World56 at 142435, 145463 and 147553 ms. 125907 entered the ten-yard
    // assistance radius of 125900 during its chase; both endpoints were outside.
    Point const worker{264.441f, -59.6614f, 24.7641f};
    Point const start{278.229f, -50.5123f, 24.6786f};
    Point const call{258.526f, -55.7375f, 24.6786f};
    Point const tank{247.482f, -58.7037f, 24.6786f};
    EXPECT_TRUE(PveForgeChaseSeparated(std::array{start, start}, worker, 10));
    EXPECT_TRUE(PveForgeChaseSeparated(std::array{tank, tank}, worker, 10));
    EXPECT_FALSE(PveForgeChaseSeparated(std::array{start, call, tank}, worker, 10));
    EXPECT_FALSE(PveForgeChaseSeparated(std::array{start, tank}, worker, 10));
    EXPECT_TRUE(PveForgeChaseSeparated(std::array{start, tank}, worker, 4));
    EXPECT_FALSE(PveForgeChaseSeparated(std::array{start, tank}, worker, std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(PveForgeChaseSeparated({}, worker, 10));
    EXPECT_FALSE(PveForgeChaseSeparated(std::array{Point{0, 0, 0}, Point{2, 0, 0}}, {1, 10, 0}, 10));
}

TEST(PveOrderedPackGoalsTest, ReturningWeaponsmithCannotMeetHealerOnTheNextPartyStep)
{
    using Point = std::array<float, 3>;
    std::array<Point, 8> walk{{{344.52f, -55.2984f, 23.0049f},
                               {344.894f, -55.7041f, 23.0049f},
                               {320.806f, -36.863f, 23.0049f},
                               {302.747f, -35.8354f, 24.9667f},
                               {299.061f, -36.5383f, 24.9292f},
                               {301.068f, -37.2436f, 24.6786f},
                               {314.755f, -36.4743f, 23.2167f},
                               {337.056f, -52.2538f, 23.0065f}}};
    std::array step{Point{300.923f, -44.6778f, 24.6786f}, Point{305.888f, -44.0948f, 24.6786f}};
    EXPECT_FALSE(PveForgeWalkSeparated(walk, step, 12));
    step = {Point{270, -50, 24}, Point{275, -49, 24}};
    EXPECT_TRUE(PveForgeWalkSeparated(walk, step, 18));
    EXPECT_FALSE(PveForgeWalkSeparated(std::span{walk}.first(7), step, 18));
    walk[4][1] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveForgeWalkSeparated(walk, step, 18));
}

TEST(PveOrderedPackGoalsTest, LastForgeMotionEvidenceIsLimitedToFourOriginalExitWorkers)
{
    EXPECT_TRUE(PveForgeExitWorker(24078, 125896, {334.303f, 18.5946f, 22.8404f}));
    EXPECT_TRUE(PveForgeExitWorker(24078, 125897, {331.563f, 0.776747f, 22.8404f}));
    EXPECT_TRUE(PveForgeExitWorker(24078, 125901, {396.622f, -6.05642f, 22.8404f}));
    EXPECT_TRUE(PveForgeExitWorker(24078, 125902, {389.558f, 2.44944f, 22.8409f}));
    EXPECT_FALSE(IsPveForgePullTarget(1, 24078, 125896, false));
    EXPECT_FALSE(IsPveForgePullTarget(1, 24078, 125902, false));
}

TEST(PveOrderedPackGoalsTest, LastForgeMotionEvidenceRejectsMovedSwappedOrPatrollingSources)
{
    std::array<float, 3> home{334.303f, 18.5946f, 22.8404f};
    EXPECT_FALSE(PveForgeExitWorker(24080, 125896, home));
    EXPECT_FALSE(PveForgeExitWorker(24078, 125897, home));
    EXPECT_FALSE(PveForgeExitWorker(24078, 125898, {362.32f, -52.5641f, 22.8409f}));
    EXPECT_FALSE(PveForgeExitWorker(24080, 125909, {344.52f, -55.2984f, 23.0049f}));
    home[1] += 0.2f;
    EXPECT_FALSE(PveForgeExitWorker(24078, 125896, home));
    home[1] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveForgeExitWorker(24078, 125896, home));
}

TEST(PveOrderedPackGoalsTest, RegroupRequiresSameIdleObstructionAndBacksOffAfterEachProbe)
{
    PveForgeRegroupProbe probe;
    auto due = [&](Milliseconds now, std::uint64_t actor = 4, std::uint64_t blocker = 81, bool idle = true)
    { return probe.Due(now, 4, actor, blocker, "native-aggro-clearance", idle); };
    EXPECT_FALSE(due(10));
    EXPECT_FALSE(due(3009));
    EXPECT_TRUE(due(3010));
    EXPECT_FALSE(due(5009));
    EXPECT_TRUE(due(5010));
    EXPECT_FALSE(due(9000, 5));
    EXPECT_FALSE(due(12000, 5, 82));
    EXPECT_FALSE(due(15000, 5, 82, false));
    EXPECT_FALSE(due(16000, 5, 82));
    EXPECT_FALSE(due(500, 5, 82));
    EXPECT_FALSE(probe.Due(3500, 1, 5, 82, "native-aggro-clearance", true));
    EXPECT_FALSE(probe.Due(3600, 4, 5, 0, "ground-path", true));
    EXPECT_TRUE(probe.Due(6600, 4, 5, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(9600, 4, 5, 0, "member-state-or-health", true));
}

TEST(PveOrderedPackGoalsTest, HallRetriesOnlyTheSameIdleGroundFailureWithoutAnyEnemy)
{
    PveForgeRegroupProbe probe;
    EXPECT_FALSE(probe.Due(10, 4, 2, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(3010, 1, 2, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(6010, 1, 3, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(9010, 1, 3, 0, "ground-path", false));
    EXPECT_FALSE(probe.Due(10000, 1, 3, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(12999, 1, 3, 0, "ground-path", true));
    EXPECT_TRUE(probe.Due(13000, 1, 3, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(14999, 1, 3, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(15000, 1, 3, 81, "native-aggro-clearance", true));
    EXPECT_FALSE(probe.Due(18000, 1, 3, 81, "ground-path", true));
    EXPECT_FALSE(probe.Due(21000, 1, 3, 0, "ground-path", true));
    EXPECT_FALSE(probe.Due(24000, 2, 3, 0, "ground-path", true));
}

TEST(PveOrderedPackGoalsTest, SecondArchSightRepairRequiresClearedMasterAndTheSameLanding)
{
    std::array pos{370.951f, -48.4973f, 22.7549f};
    EXPECT_TRUE(PveSecondForgeArch(6, pos));
    EXPECT_FALSE(PveSecondForgeArch(5, pos));
    EXPECT_FALSE(PveSecondForgeArch(1, pos));
    EXPECT_FALSE(PveSecondForgeArch(6, {370, -54, 24}));
    EXPECT_FALSE(PveSecondForgeArch(6, {388, -30, 24}));
    EXPECT_FALSE(PveSecondForgeArch(6, {375, -30, 26.1f}));
    EXPECT_FALSE(PveSecondForgeArch(6, {375, -30, 22.49f}));
    EXPECT_FALSE(PveSecondForgeArch(6, {375, -30, std::numeric_limits<float>::quiet_NaN()}));
}

TEST(PveOrderedPackGoalsTest, SouthernForgeReturnsForwardSupportFromTheHiddenWorkersSide)
{
    std::array tank{260.504f, -54.182f, 24.6786f};
    std::array priest{264.882f, -61.5569f, 24.6786f};
    std::array mage{264.176f, -58.5149f, 24.6786f};
    EXPECT_FALSE(PveFirstForgeCorner(tank, 8.576f, 90.28f, 87.54f));
    EXPECT_TRUE(PveFirstForgeSouthReturn(tank, priest));
    EXPECT_TRUE(PveFirstForgeSouthReturn(tank, mage));
    EXPECT_TRUE(PveForgeSideStep(priest, tank, 0));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {263, -58, 24.68f}));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {268, -54, 24.68f}));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {264, -61, 26}));
    EXPECT_FALSE(PveFirstForgeSouthReturn({259, -54, 24}, priest));
    std::array north{263.484f, -49.748f, 24.6786f};
    std::array nearest{265.114f, -62.1349f, 24.6786f};
    EXPECT_TRUE(PveFirstForgeSouthReturn(north, nearest));
    std::array worker{268.927f, -73.4635f, 24.7641f};
    std::array away{265.114f, -58.1349f, 24.6786f};
    std::array escape{nearest, away};
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 10, nearest, escape));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 10, nearest, escape, 125900));
    EXPECT_TRUE(PveForgeOutwardRegroup(worker, 10, nearest, escape, 125899));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 10.5f, nearest, escape, 125899));
    auto shortStep = nearest;
    shortStep[1] += 1;
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 10, nearest, std::array{nearest, shortStep}, 125899));
    shortStep[1] -= 2;
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 10, nearest, std::array{nearest, shortStep, away}, 125899));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {269, -38, 24.68f}));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {269, -69, 24.68f}));
    EXPECT_FALSE(PveFirstForgeSouthReturn(priest, tank));
    EXPECT_FALSE(PveFirstForgeSouthReturn(tank, {264, -61, std::numeric_limits<float>::quiet_NaN()}));
}

TEST(PveOrderedPackGoalsTest, SouthernForgeRegroupsOnlyTheTrailingSideOfTheBlindCorner)
{
    std::array lead{266.019f, -55.958f, 24.6786f};
    EXPECT_TRUE(PveFirstForgeCorner(lead, 6.89f, 84, 91));
    EXPECT_FALSE(PveFirstForgeCorner(lead, 5, 84, 91));
    EXPECT_FALSE(PveFirstForgeCorner(lead, 6.89f, 91, 84));
    EXPECT_FALSE(PveFirstForgeCorner({266, -50, 24}, 6.89f, 84, 91));
    EXPECT_FALSE(PveFirstForgeCorner({259, -56, 24}, 6.89f, 84, 91));
    EXPECT_FALSE(PveFirstForgeCorner({266, -60, 24}, 6.89f, 84, 91));
}

TEST(PveOrderedPackGoalsTest, FirstForgeSidestepClosesOnTankWithoutCuttingTheCorner)
{
    std::array start{245.772f, -38.0487f, 24.6786f}, tank{259.631f, -50.8263f, 24.6786f};
    EXPECT_TRUE(PveFirstForgeCorner(tank, 8.52f, 90, 98));
    EXPECT_FALSE(PveFirstForgeCorner(tank, 7, 90, 98));
    EXPECT_FALSE(PveFirstForgeCorner(tank, 8.52f, 98, 90));
    EXPECT_FALSE(PveFirstForgeCorner({300, -50, 24}, 8.52f, 90, 98));
    auto exit = PveForgeSideStep(start, tank, 0);
    ASSERT_TRUE(exit);
    EXPECT_LT(std::hypot((*exit)[0] - tank[0], (*exit)[1] - tank[1]), 17.0f);
    EXPECT_TRUE(PveForgeOutwardRegroup({254.023f, -27.6519f, 24.7646f}, 10, start, std::array{start, *exit}));
    EXPECT_FALSE(PveForgeSideStep(start, tank, PveForgeOffsets.size()));
    EXPECT_FALSE(PveForgeSideStep(start, start, 0));
    tank[2] += 1;
    EXPECT_FALSE(PveForgeSideStep(start, tank, 0));
    tank[0] += 40;
    tank[2] = start[2];
    EXPECT_FALSE(PveForgeSideStep(start, tank, 0));
}

TEST(PveOrderedPackGoalsTest, TrailingMageMayLeaveTheStationaryWorkerMarginWithoutClosing)
{
    using Point = std::array<float, 3>;
    Point worker{268.927f, -73.4635f, 24.7641f}, mage{267.561f, -58.7446f, 24.6786f};
    std::array path{mage, Point{269.0f, -57.7f, 24.68f}, Point{271.4f, -56.0f, 24.68f}};
    EXPECT_TRUE(PveForgeOutwardRegroup(worker, 12, mage, path));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 13, mage, path));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 0, mage, path));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 12, path.back(), path));
    path[1] = {269, -59, 24.68f};
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 12, mage, path));
    path[1] = {271, -58.7446f, 24.68f};  // Farther endpoint, but the segment first passes closer.
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 12, mage, path));
    path[1][0] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 12, mage, path));
}

TEST(PveOrderedPackGoalsTest, FrostfireBurstWaitsForTankThreatAfterNovaAndBolt)
{
    // At 296074 ms the next Frostfire Bolt hit would overtake the warrior.
    EXPECT_FALSE(PveForgeBurstRoom(true, 8176.53f, 6396.08f));
    EXPECT_FALSE(PveForgeBurstRoom(true, 1000, 700));
    EXPECT_TRUE(PveForgeBurstRoom(true, 1000, 699));
    EXPECT_FALSE(PveForgeBurstRoom(false, 1000, 0));
    EXPECT_FALSE(PveForgeBurstRoom(true, 0, 0));
    EXPECT_FALSE(PveForgeBurstRoom(true, std::numeric_limits<float>::infinity(), 0));
    EXPECT_FALSE(PveForgeBurstRoom(true, 1000, -1));
}

TEST(PveOrderedPackGoalsTest, MovingThrowCanRecruitAWorkerBeforeTheChaseBegins)
{
    std::array<PveUkForgePatrolPoint, 3> leg{{{{11, 0, 0}, 0, 0}, {{10, 0, 0}, 600, 600}, {{12, 0, 0}, 1200, 1200}}};
    EXPECT_FALSE(PveForgeThrowMissesHelper(leg, {0, 0, 0}, 10, 25, 50));
    EXPECT_TRUE(PveForgeThrowMissesHelper(leg, {0, 0, 0}, 10, 10, 50));
    EXPECT_TRUE(PveForgeThrowMissesHelper(leg, {0, 0, 0}, 9, 25, 50));
    EXPECT_FALSE(PveForgeThrowMissesHelper(std::span{leg}.first(2), {0, 0, 0}, 9, 25, 50));
    EXPECT_FALSE(PveForgeThrowMissesHelper(leg, {0, 0, 0}, 9, 25, 0));
}

TEST(PveOrderedPackGoalsTest, RangedTankNeedsOneWholeSecondOfClearPatrolIncludingIntermediateTurns)
{
    std::array<PveUkForgePatrolPoint, 3> path{{{{18, 0, 0}, 0, 0}, {{16, 0, 0}, 500, 500}, {{18, 1, 0}, 1000, 1000}}};
    EXPECT_TRUE(PveForgePatrolMissesStationary(path, {0, 0, 0}, 15));
    path[1].Position[0] = 15;
    EXPECT_FALSE(PveForgePatrolMissesStationary(path, {0, 0, 0}, 15));
    path[1].Position[0] = 13;
    EXPECT_FALSE(PveForgePatrolMissesStationary(path, {0, 0, 0}, 15));
    path[1].Position[0] = 16;
    path[2].ArrivalMs = path[2].DepartureMs = 999;
    EXPECT_FALSE(PveForgePatrolMissesStationary(path, {0, 0, 0}, 15));
}

TEST(PveOrderedPackGoalsTest, FirstForgeSlopeRegroupRequiresDownhillGapAndForwardProgress)
{
    EXPECT_TRUE(PveForgeTrailingSupport(8.57f, 34.14f, 40.41f, 1.609f));
    EXPECT_TRUE(PveForgeTrailingSupport(8.96f, 34.14f, 40.75f, 1.6085f));
    EXPECT_FALSE(PveForgeTrailingSupport(8.96f, 34.14f, 40.75f, -1.6085f));
    EXPECT_FALSE(PveForgeTrailingSupport(8.96f, 34.14f, 40.75f, 3.5f));
    EXPECT_FALSE(PveForgeTrailingSupport(8.96f, 40.75f, 34.14f, 1.6085f));
    EXPECT_FALSE(PveForgeTrailingSupport(4.0f, 34.14f, 38.14f, 1.6085f));
    EXPECT_FALSE(PveForgeTrailingSupport(8.96f, 34.14f, 40.75f, std::numeric_limits<float>::quiet_NaN()));
}

TEST(PveOrderedPackGoalsTest, ForgeRegroupOnlyMovesLaggingMembersAndCannotAuthorizePulls)
{
    EXPECT_TRUE(PveForgeTrailingSupport(22.91f, 109, 132));
    EXPECT_FALSE(PveForgeTrailingSupport(8.58f, 109, 118));
    EXPECT_FALSE(PveForgeTrailingSupport(10, 109, 119));
    EXPECT_FALSE(PveForgeTrailingSupport(36, 109, 145));
    EXPECT_FALSE(PveForgeTrailingSupport(22, 109, 87));
    EXPECT_FALSE(PveForgeTrailingSupport(22, 109, 109));
    EXPECT_FALSE(IsPveForgeGoal(PveForgeRegroupGoal));
    EXPECT_FALSE(IsPveForgePullTarget(PveForgeRegroupGoal, 24078, 125900, false));
}

TEST(PveOrderedPackGoalsTest, LaterForgeAlternativeRequiresOrderedDeathsAndAnotherObstruction)
{
    PveRunMapReadiness report;
    report.SampledAt = 1000;
    report.Cohesion = report.OpeningActorControl = Readiness::Ready;
    report.Encounter = {PveObjectiveState::Pending, 1, false};
    report.OpeningPack.State = PveObjectiveState::Satisfied;
    report.OrderedPacks = {PveObjectiveState::Pending, 5, false};
    for (auto const& goal : FindPveOrderedPackGoals(574, 1))
        report.OrderedPackAnchors.push_back({goal.Anchor, goal.Anchor.Spawn, 1, {1, 2, 3}, 1000, true, true});
    auto choose = [&](std::uint64_t blocker = 125901)
    { return PveLaterForgeAlternative(report, report.OrderedPacks.Goal, "native-aggro-clearance", blocker, 1000); };
    EXPECT_EQ(choose(), 0u);
    report.OrderedPackAnchors[0].Alive = false;
    EXPECT_EQ(choose(), 125905u);
    EXPECT_EQ(choose(125905), 0u);
    EXPECT_EQ(PveLaterForgeAlternative(report, 5, "tank-los", 125901, 1000), 0u);
    EXPECT_EQ(PveLaterForgeAlternative(report, 5, "native-aggro-clearance", 125901, 2501), 0u);
    report.OrderedPacks.Goal = 4;
    EXPECT_EQ(choose(), 0u);
    report.OrderedPacks.Goal = 6;
    EXPECT_EQ(choose(), 0u);
    report.OrderedPackAnchors[1].Alive = false;
    EXPECT_EQ(choose(), 125903u);
    report.OrderedPacks.InProgress = true;
    EXPECT_EQ(choose(), 0u);
    report.OrderedPacks.InProgress = false;
    report.OrderedPackAnchors[2].Targetable = false;
    EXPECT_EQ(choose(), 0u);
    report.OrderedPackAnchors[2].Targetable = true;
    report.OrderedPackAnchors.erase(report.OrderedPackAnchors.begin());
    EXPECT_EQ(choose(), 0u);
    report.OrderedPackRespawns.push_back({{24079, 125904}, 1, 1000, 100, 160});
    EXPECT_EQ(choose(), 125903u);
    report.OrderedPackRespawns.front().RespawnAtSeconds = 101;
    EXPECT_EQ(choose(), 0u);
}

TEST(PveOrderedPackGoalsTest, LaterForgeThrowWaitCannotTransferBetweenActorsOrHelpers)
{
    PveAuthoritySource roster;
    auto authority = roster.Capture();
    PveLaterForgeWatch watch;
    for (Milliseconds now = 1000; now < 7000; now += 1000)
        EXPECT_FALSE(watch.Observe(11, 12, 0, authority, now));
    EXPECT_TRUE(watch.Observe(11, 12, 0, authority, 7000));
    EXPECT_FALSE(watch.Observe(11, 12, 13, authority, 7100));
    EXPECT_FALSE(watch.Observe(11, 14, 13, authority, 8100));
    EXPECT_EQ(watch.Since, 8100u);
    EXPECT_FALSE(watch.Observe(15, 14, 13, authority, 9100));
    EXPECT_EQ(watch.Since, 9100u);
    EXPECT_FALSE(watch.Observe(15, 14, 13, authority, 10601));
    EXPECT_EQ(watch.Since, 10601u);
    roster.Revoke();
    EXPECT_FALSE(watch.Observe(15, 14, 13, authority, 10700));
    EXPECT_EQ(watch.Target, 0u);
}

TEST(PveOrderedPackGoalsTest, World88ExitWorkerProjectionCountsTheChaseWithoutInventingInitialAggro)
{
    PveUkForgeAssistanceInput first;
    first.Map = 574;
    first.Instance = 77;
    first.Phase = 1;
    first.Radius = 10;
    first.PeriodMs = 1000;
    first.Recipient = 1;
    first.RecipientPosition = {381.833f, -14.2978f, 24.6786f};
    first.Caller = {2, 125902, 24078, 1, 70, 100, 100, {389.558f, 2.44944f, 22.8409f}};
    auto reverse = first;
    reverse.Caller = {3, 125901, 24078, 1, 70, 100, 100, {396.622f, -6.05642f, 22.8404f}};
    auto a = first.Caller.Position;
    auto b = reverse.Caller.Position;
    auto tank = first.RecipientPosition;
    auto chase = std::array{a, a, tank, tank};
    EXPECT_TRUE(PveForgeChaseSeparated(std::array{a, a}, b, 10));
    EXPECT_TRUE(PveForgeChaseSeparated(std::array{tank, tank}, b, 10));
    EXPECT_TRUE(PveForgeChasePair(first, reverse, chase));
    EXPECT_TRUE(first.CurrentEligible.empty());
    reverse.CurrentEligible.push_back(first.Caller);
    EXPECT_TRUE(PveForgeChasePair(first, reverse, chase));
    reverse.CurrentEligible.push_back(reverse.Caller);
    EXPECT_FALSE(PveForgeChasePair(first, reverse, chase));
    reverse.CurrentEligible.erase(reverse.CurrentEligible.begin());
    EXPECT_FALSE(PveForgeChasePair(first, reverse, chase));
    reverse.CurrentEligible.clear();
    chase[1][0] -= 8;
    EXPECT_FALSE(PveForgeChasePair(first, reverse, chase));
    chase[1][0] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveForgeChasePair(first, reverse, chase));
    EXPECT_FALSE(PveForgeChasePair(first, reverse, {}));
}

TEST(PveOrderedPackGoalsTest, ProjectedWorkerRequiresExactCurrentNormalPairAndPeriodicAssistance)
{
    PveUkForgeAssistanceInput first;
    first.Map = 574;
    first.Instance = 77;
    first.Phase = 1;
    first.Radius = 10;
    first.PeriodMs = 1000;
    first.Recipient = 1;
    first.RecipientPosition = {381.833f, -14.2978f, 24.6786f};
    first.Caller = {2, 125902, 24078, 1, 70, 100, 100, {389.558f, 2.44944f, 22.8409f}};
    auto reverse = first;
    reverse.Caller = {3, 125901, 24078, 1, 70, 100, 100, {396.622f, -6.05642f, 22.8404f}};
    auto chase =
        std::array{first.Caller.Position, first.Caller.Position, first.RecipientPosition, first.RecipientPosition};
    auto eligible = [&] { return PveForgeChasePair(first, reverse, chase); };
    ASSERT_TRUE(eligible());
    reverse.Caller.Position[0] += 0.5f;
    EXPECT_FALSE(eligible());
    reverse.Caller.Position[0] -= 0.5f;
    reverse.Caller.Spawn = 125897;
    EXPECT_FALSE(eligible());
    reverse.Caller.Spawn = 125901;
    reverse.Recipient = 4;
    EXPECT_FALSE(eligible());
    reverse.Recipient = first.Recipient;
    first.CurrentEligible.push_back(reverse.Caller);
    EXPECT_FALSE(eligible());
    first.CurrentEligible.clear();
    first.Difficulty = reverse.Difficulty = 1;
    EXPECT_FALSE(eligible());
    first.Difficulty = reverse.Difficulty = 0;
    ASSERT_TRUE(eligible());
    first.PeriodMs = reverse.PeriodMs = 0;
    EXPECT_FALSE(eligible());
}

TEST(PveOrderedPackGoalsTest, ForgeRejectsUnmeasuredAssistChainsAndWrongHelpers)
{
    std::array<std::uint32_t, 2> sources{125898, 125904};
    std::array<std::uint32_t, 1> reverse{125904};
    EXPECT_TRUE(IsPveForgeWorkerPair(125904, 125898, sources, reverse));
    EXPECT_TRUE(IsPveForgeWorkerPair(125904, 125898, sources, {}));
    reverse[0] = 125910;
    EXPECT_FALSE(IsPveForgeWorkerPair(125904, 125898, sources, reverse));
    EXPECT_FALSE(IsPveForgeWorkerPair(125904, 125898, sources, sources));
    EXPECT_FALSE(IsPveForgeWorkerPair(125898, 125904, sources, {}));
    EXPECT_FALSE(IsPveForgeWorkerPair(125904, 125899, sources, {}));
    EXPECT_FALSE(IsPveForgeWorkerPair(125898, 125898, sources, {}));
}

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

TEST(PveOrderedPackGoalsTest, QuietNormalRouteRequiresAnExactCompletedPrefixAndNoFutureEngagement)
{
    auto snapshot = Snapshot();
    auto goals = FindPveOrderedPackGoals(574, 1);
    ASSERT_EQ(goals.size(), 3u);
    for (std::size_t i = 0; i < goals.size(); ++i)
    {
        ASSERT_EQ(SelectPveUkQuietForgeGoal(snapshot, 1000), goals[i].Id);
        auto changed = snapshot;
        changed.Difficulty = 1;
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(changed, 1000));
        changed = snapshot;
        changed.Anchors[i].Targetable = false;
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(changed, 1000));
        changed = snapshot;
        SetMask(changed, 2, 4);
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(changed, 1000));
        changed.Anchors[2].Alive = false;
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(changed, 1000));
        SetMask(snapshot, i, goals[i].ActiveMask);
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(snapshot, 1000));
        snapshot.Anchors[i].Alive = false;
    }
    EXPECT_FALSE(SelectPveUkQuietForgeGoal(snapshot, 1000));
}

TEST(PveOrderedPackGoalsTest, ThirdMasterRequiresBothDistinctPriorRespawnsAndMasksWhenCorpsesAreGone)
{
    auto snapshot = Snapshot();
    for (unsigned i = 0; i < 2; ++i)
    {
        SetMask(snapshot, i, 1u << i);
        snapshot.Respawns.push_back({snapshot.Anchors.front().Source, 1, 1000, 100000, 100100});
        snapshot.Anchors.erase(snapshot.Anchors.begin());
    }
    EXPECT_EQ(SelectPveUkQuietForgeGoal(snapshot, 1000), 6u);
    for (unsigned i = 0; i < 2; ++i)
    {
        auto stale = snapshot;
        stale.Respawns[i].RespawnAtSeconds = 100002;
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(stale, 1000));
        auto reset = snapshot;
        SetMask(reset, i, 0);
        EXPECT_FALSE(SelectPveUkQuietForgeGoal(reset, 1000));
    }
    snapshot.Respawns.front() = snapshot.Respawns.back();
    EXPECT_FALSE(SelectPveUkQuietForgeGoal(snapshot, 1000));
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

TEST(PveOrderedPackGoalsTest, MissingWeaponsmithLegRequiresBothNativeStopAndCompletedSpline)
{
    for (auto spawn : {125906u, 125907u, 125908u, 125909u, 125910u})
    {
        EXPECT_TRUE(PveForgeWeaponsmithAtRest(spawn, true, true));
        EXPECT_FALSE(PveForgeWeaponsmithAtRest(spawn, true, false));
        EXPECT_FALSE(PveForgeWeaponsmithAtRest(spawn, false, true));
        EXPECT_FALSE(PveForgeWeaponsmithAtRest(spawn, false, false));
    }
    EXPECT_FALSE(PveForgeWeaponsmithAtRest(125905, true, true));
    EXPECT_FALSE(PveForgeWeaponsmithAtRest(125911, true, true));
}

TEST(PveOrderedPackGoalsTest, ForgePatrolCrossesBetweenUpdatesAndChecksTheFullHorizon)
{
    using Point = PveUkForgePatrolPoint;
    std::array patrol{Point{{-10, 0, 0}, 0, 0}, Point{{10, 0, 0}, 20, 20}};
    std::array player{Point{{0, 0, 0}, 0, 20}};
    auto shortWindow = ForecastPveUkForgePatrolContact(patrol, player, 7, 2.0f);
    ASSERT_TRUE(shortWindow);
    EXPECT_FALSE(shortWindow->FirstContactMs);
    EXPECT_DOUBLE_EQ(shortWindow->MinimumDistance, 3.0);
    auto boundary = ForecastPveUkForgePatrolContact(patrol, player, 8, 2.0f);
    ASSERT_TRUE(boundary && boundary->FirstContactMs);
    EXPECT_NEAR(*boundary->FirstContactMs, 8.0, 1.0e-6);
    auto full = ForecastPveUkForgePatrolContact(patrol, player, 20, 2.0f);
    ASSERT_TRUE(full && full->FirstContactMs);
    EXPECT_NEAR(*full->FirstContactMs, 8.0, 1.0e-6);
    EXPECT_DOUBLE_EQ(full->MinimumDistance, 0.0);
    EXPECT_DOUBLE_EQ(full->ClosestMs, 10.0);
}

TEST(PveOrderedPackGoalsTest, ForgePatrolNativePauseChangesContactWithAMovingRecipient)
{
    using Point = PveUkForgePatrolPoint;
    // Original path 1259060 node 6 has a 15 s delay. The approach and departure speeds are test inputs.
    std::array patrol{Point{{258.235f, -66.0759f, 24.9286f}, 0, 15000},
                      Point{{258.235f, -56.0759f, 24.9286f}, 17000, 17000}};
    std::array recipient{Point{{248.235f, -66.0759f, 24.9286f}, 0, 9000},
                         Point{{268.235f, -66.0759f, 24.9286f}, 11000, 17000}};
    auto paused = ForecastPveUkForgePatrolContact(patrol, recipient, 17000, 1.0f);
    ASSERT_TRUE(paused && paused->FirstContactMs);
    EXPECT_NEAR(*paused->FirstContactMs, 9900.0, 0.01);
    EXPECT_NEAR(paused->ClosestMs, 10000.0, 0.01);
    patrol.front().DepartureMs = 0;
    patrol.back().ArrivalMs = 2000;
    auto departed = ForecastPveUkForgePatrolContact(patrol, recipient, 17000, 1.0f);
    ASSERT_TRUE(departed);
    EXPECT_FALSE(departed->FirstContactMs);
    EXPECT_NEAR(departed->MinimumDistance, 10.0, 0.001);
}

TEST(PveOrderedPackGoalsTest, ForgePatrolContactUsesSimultaneousThreeDimensionalPositions)
{
    using Point = PveUkForgePatrolPoint;
    std::array patrol{Point{{-10, 0, 0}, 0, 0}, Point{{10, 0, 0}, 2000, 4000}};
    std::array guardian{Point{{0, -10, 3}, 0, 2000}, Point{{0, 10, 3}, 4000, 4000}};
    auto separated = ForecastPveUkForgePatrolContact(patrol, guardian, 4000, 3.0f);
    ASSERT_TRUE(separated);
    EXPECT_FALSE(separated->FirstContactMs);
    guardian.front().DepartureMs = 0;
    guardian.back().ArrivalMs = 2000;
    auto tangent = ForecastPveUkForgePatrolContact(patrol, guardian, 4000, 3.0f);
    ASSERT_TRUE(tangent && tangent->FirstContactMs);
    EXPECT_NEAR(*tangent->FirstContactMs, 1000.0, 0.001);
    EXPECT_DOUBLE_EQ(tangent->MinimumDistance, 3.0);
    EXPECT_DOUBLE_EQ(tangent->ClosestMs, 1000.0);
    auto below = ForecastPveUkForgePatrolContact(patrol, guardian, 4000, 2.99f);
    ASSERT_TRUE(below);
    EXPECT_FALSE(below->FirstContactMs);
}

TEST(PveOrderedPackGoalsTest, ForgePatrolKeepsFirstEntryWhenALaterPassIsCloser)
{
    using Point = PveUkForgePatrolPoint;
    std::array patrol{Point{{0, 0, 0}, 0, 0}, Point{{10, 0, 0}, 1000, 1500}, Point{{0, 0, 0}, 2500, 2500}};
    std::array player{Point{{0, 1, 0}, 0, 0}, Point{{10, 1, 0}, 1000, 1000}, Point{{10, 0, 0}, 1400, 2500}};
    auto result = ForecastPveUkForgePatrolContact(patrol, player, 2500, 1.0f);
    ASSERT_TRUE(result && result->FirstContactMs);
    EXPECT_DOUBLE_EQ(*result->FirstContactMs, 0.0);
    EXPECT_DOUBLE_EQ(result->ClosestMs, 1400.0);
    EXPECT_DOUBLE_EQ(result->MinimumDistance, 0.0);
}

TEST(PveOrderedPackGoalsTest, ForgePatrolRejectsMissingCoverageInvalidTimeAndUnboundedInputs)
{
    using Point = PveUkForgePatrolPoint;
    std::array player{Point{{0, 0, 0}, 0, 120000}};
    std::array patrol{Point{{0, 0, 0}, 0, 50}, Point{{2, 0, 0}, 100, 120000}};
    EXPECT_FALSE(ForecastPveUkForgePatrolContact({}, player, 10, 1.0f));
    EXPECT_FALSE(ForecastPveUkForgePatrolContact(patrol, player, 0, 1.0f));
    EXPECT_FALSE(ForecastPveUkForgePatrolContact(patrol, player, 120001, 1.0f));
    EXPECT_TRUE(ForecastPveUkForgePatrolContact(patrol, player, 120000, 100.0f));
    for (float radius : {-1.0f, 101.0f, std::numeric_limits<float>::quiet_NaN()})
        EXPECT_FALSE(ForecastPveUkForgePatrolContact(patrol, player, 10, radius));
    player.front().DepartureMs = 99;
    EXPECT_FALSE(ForecastPveUkForgePatrolContact(patrol, player, 100, 1.0f));
    player.front().DepartureMs = 100;
    for (auto invalid : {Point{{}, 50, 100}, Point{{}, 49, 100}, Point{{}, 101, 100},
                         Point{{0, std::numeric_limits<float>::infinity(), 0}, 100, 100}})
    {
        patrol.back() = invalid;
        EXPECT_FALSE(ForecastPveUkForgePatrolContact(patrol, player, 100, 1.0f));
    }
    std::vector<Point> longPath;
    for (std::uint32_t i = 0; i <= PveUkForgePatrolContact::MaximumPoints; ++i)
        longPath.push_back({{}, i, i});
    EXPECT_FALSE(ForecastPveUkForgePatrolContact(longPath, player, 100, 1.0f));
    longPath.pop_back();
    EXPECT_TRUE(ForecastPveUkForgePatrolContact(longPath, player, 100, 1.0f));
}

TEST(PveOrderedPackGoalsTest, ForgeHealingCannotCoverDeathBeforeFirstCastOrReplaceMissingDamage)
{
    using namespace PlayerbotPve;
    auto check = [](double prefix, double total, Readiness damage)
    { return EvaluatePveForgeBudget(1000, 1000, prefix, total, 1000, damage, 10000, 15500, 500); };
    EXPECT_EQ(check(800, 900, Readiness::Ready).State, Readiness::NotReady);
    EXPECT_EQ(check(799, 1240, Readiness::Ready).State, Readiness::Ready);
    EXPECT_EQ(check(799, 1241, Readiness::Ready).State, Readiness::NotReady);
    EXPECT_EQ(check(799, 1240, Readiness::Unknown).State, Readiness::Unknown);
    EXPECT_EQ(check(799, 1240, Readiness::NotReady).State, Readiness::NotReady);
}

TEST(PveOrderedPackGoalsTest, ForgeBudgetRejectsStaleOrInconsistentCurrentStages)
{
    using namespace PlayerbotPve;
    auto check = [](std::uint32_t aura, PlayerbotPve::Milliseconds age, double prefix)
    { return EvaluatePveForgeBudget(1000, 1000, prefix, 400, 0, Readiness::Ready, 10000, aura, age); };
    EXPECT_EQ(check(15500, 500, 300).State, Readiness::Ready);
    EXPECT_EQ(check(15499, 500, 300).State, Readiness::Unknown);
    EXPECT_EQ(check(15501, 501, 300).State, Readiness::Unknown);
    EXPECT_EQ(check(15500, 500, 401).State, Readiness::Unknown);
    EXPECT_EQ(check(15500, 500, std::numeric_limits<double>::quiet_NaN()).State, Readiness::Unknown);
}

TEST(PveOrderedPackGoalsTest, ForgeContactTracksNativeMasterOrderAndFrontPatrol)
{
    using namespace PlayerbotPve;
    for (auto const& goal : FindPveOrderedPackGoals(574, 1))
    {
        EXPECT_TRUE(IsPveForgePullTarget(goal.Id, 24080, 125906, true));
        EXPECT_FALSE(IsPveForgePullTarget(goal.Id, 24078, 125900, true));
        EXPECT_TRUE(IsPveForgePullTarget(goal.Id, 24078, 125900, false));
        EXPECT_FALSE(IsPveForgePullTarget(goal.Id, 24079, goal.Anchor.Spawn, true));
        for (auto const& other : FindPveOrderedPackGoals(574, 1))
            EXPECT_EQ(IsPveForgePullTarget(goal.Id, 24079, other.Anchor.Spawn, false), goal.Id == other.Id);
    }
    for (auto spawn : {125907u, 125908u, 125909u})
    {
        EXPECT_FALSE(IsPveForgePullTarget(4, 24080, spawn, true));
        EXPECT_TRUE(IsPveForgePullTarget(4, 24080, spawn, false));
    }
    EXPECT_FALSE(IsPveForgePullTarget(4, 24080, 125910, true));
    EXPECT_TRUE(IsPveForgePullTarget(4, 24080, 125910, false));
    EXPECT_FALSE(IsPveForgePullTarget(4, 24080, 125911, false));
    EXPECT_FALSE(IsPveForgePullTarget(7, 24080, 125906, false));
    EXPECT_FALSE(IsPveForgePullTarget(3, 24078, 125899, false));
    EXPECT_FALSE(IsPveForgePullTarget(4, 24078, 125906, false));
    EXPECT_FALSE(IsPveForgePullTarget(4, 24080, 125904, false));
}

TEST(PveOrderedPackGoalsTest, ReverseProbeIsBoundToTheDistantPauseAndTheObstructingWorker)
{
    std::array pause{281.25f, -50.5522f, 24.6786f};
    std::array worker{264.441f, -59.6614f, 24.7641f};
    EXPECT_TRUE(PveFirstForgeWorkerProbe(4, "periodic-assistance", 125907, 125900, true, pause, worker));
    EXPECT_FALSE(PveFirstForgeWorkerProbe(5, "periodic-assistance", 125907, 125900, true, pause, worker));
    EXPECT_FALSE(PveFirstForgeWorkerProbe(4, "stationary-tank", 125907, 125900, true, pause, worker));
    EXPECT_FALSE(PveFirstForgeWorkerProbe(4, "periodic-assistance", 125907, 125900, false, pause, worker));
    EXPECT_FALSE(PveFirstForgeWorkerProbe(4, "periodic-assistance", 125907, 125895, true, pause, worker));
    EXPECT_FALSE(PveFirstForgeWorkerProbe(4, "periodic-assistance", 125907, 125900, true, {267.265f, -61.16f, 24.6786f},
                                          worker));
    worker[0] += 1;
    EXPECT_FALSE(PveFirstForgeWorkerProbe(4, "periodic-assistance", 125907, 125900, true, pause, worker));
}

TEST(PveOrderedPackGoalsTest, ReverseWorkerThrowRejectsChangedPackAtDispatch)
{
    std::array worker{125900u};
    EXPECT_TRUE(PveFirstForgeWorkerIsolated(false, 0, 0, worker));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(true, 0, 0, worker));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(false, 1, 0, worker));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(false, 0, 73, worker));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(false, 0, 0, {}));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(false, 0, 0, std::array{125907u}));
    EXPECT_FALSE(PveFirstForgeWorkerIsolated(false, 0, 0, std::array{125900u, 125907u}));
}

TEST(PveOrderedPackGoalsTest, APartyAtTheNextBlockerMayRebuildObservationAfterCombat)
{
    PveRunMapReadiness report;
    report.Cohesion = Readiness::Ready;
    report.OpeningPack.State = PveObjectiveState::Satisfied;
    report.OrderedPacks = {PveObjectiveState::Pending, 4, false};
    report.Encounter = {PveObjectiveState::Pending, 1, false};
    auto reason = "native-aggro-clearance";
    EXPECT_TRUE(CanResumePveForgeWatch(report, 4, reason, 120));
    EXPECT_TRUE(CanResumePveForgeWatch(report, 4, "first-patrol-stage", 120));
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, "first-patrol-stage", 0));
    report.OrderedPacks.Goal = 5;
    EXPECT_FALSE(CanResumePveForgeWatch(report, 5, "first-patrol-stage", 120));
    report.OrderedPacks.Goal = 4;
    EXPECT_FALSE(CanResumePveForgeWatch(report, 5, reason, 120));
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, reason, 0));
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, "ground", 120));
    report.OrderedPacks.InProgress = true;
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, reason, 120));
    report.OrderedPacks.InProgress = false;
    report.OpeningPack.State = PveObjectiveState::Unknown;
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, reason, 120));
    report.OpeningPack.State = PveObjectiveState::Satisfied;
    report.Cohesion = Readiness::Unknown;
    EXPECT_FALSE(CanResumePveForgeWatch(report, 4, reason, 120));
}

TEST(PveOrderedPackGoalsTest, RangedTankOnlyWaitsForItsOwnApproachingEnemy)
{
    PveForgePullWindow pull{7, 42, 100};
    EXPECT_TRUE(pull.Waiting(1099, 7, 42, 0, false));
    EXPECT_FALSE(pull.Waiting(1100, 7, 42, 0, false));
    EXPECT_TRUE(pull.Waiting(5099, 7, 42, 7, false));
    EXPECT_FALSE(pull.Waiting(5100, 7, 42, 7, false));
    EXPECT_FALSE(pull.Waiting(99, 7, 42, 7, false));
    EXPECT_FALSE(pull.Waiting(101, 8, 42, 7, false));
    EXPECT_FALSE(pull.Waiting(101, 7, 43, 7, false));
    EXPECT_FALSE(pull.Waiting(101, 7, 42, 8, false));
    EXPECT_FALSE(pull.Waiting(101, 7, 42, 7, true));
    EXPECT_FALSE(PveForgePullWindow{}.Waiting(1, 0, 0, 0, false));
    pull.RangedKeeper = true;
    EXPECT_TRUE(pull.Waiting(16000, 7, 42, 7, false));
    EXPECT_FALSE(pull.Waiting(16000, 7, 42, 8, false));
    EXPECT_FALSE(pull.Waiting(16000, 7, 42, 7, true));
    EXPECT_FALSE(pull.Waiting(18100, 7, 42, 7, false));
}

TEST(PveOrderedPackGoalsTest, LaterMasterSightFanIsBoundedAndCoversBothFlanks)
{
    std::array origin{373.486f, -39.4913f, 24.6116f}, target{385.775f, -16.2345f, 24.7641f};
    for (unsigned i = 0; i < 14; ++i)
    {
        auto q = PveForgeSightPoint(origin, target, i);
        ASSERT_TRUE(q);
        EXPECT_NEAR(std::hypot((*q)[0] - origin[0], (*q)[1] - origin[1]), i < 7 ? 5.0f : 2.5f, 0.001f);
        EXPECT_EQ((*q)[2], origin[2]);
    }
    EXPECT_LT((*PveForgeSightPoint(origin, target, 0))[0], origin[0]);
    EXPECT_GT((*PveForgeSightPoint(origin, target, 1))[0], origin[0]);
    EXPECT_FALSE(PveForgeSightPoint(origin, target, 14));
    EXPECT_FALSE(PveForgeSightPoint(origin, origin, 0));
    target[2] += 4;
    EXPECT_FALSE(PveForgeSightPoint(origin, target, 0));
    target[2] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PveForgeSightPoint(origin, target, 0));
}

TEST(PveOrderedPackGoalsTest, OccludedWorkerExitIsOutwardAndAdvancesToForge)
{
    std::array tank{257.089f, -40.6014f, 24.6786f}, worker{254.023f, -27.6519f, 24.7646f};
    auto master = FindPveOrderedPackGoals(574, 1).front().Home;
    auto q = PveForgeWorkerExit(tank, worker, master, 0);
    ASSERT_TRUE(q);
    EXPECT_GT((*q)[0], tank[0]);
    EXPECT_LT((*q)[1], tank[1]);
    std::array path{tank, *q};
    EXPECT_TRUE(PveForgeOutwardRegroup(worker, 10, tank, path));
    EXPECT_FALSE(PveForgeOutwardRegroup(worker, 12, tank, path));
    EXPECT_FALSE(PveForgeWorkerExit(tank, worker, worker, 0));
    EXPECT_FALSE(PveForgeWorkerExit(tank, worker, master, 5));
}

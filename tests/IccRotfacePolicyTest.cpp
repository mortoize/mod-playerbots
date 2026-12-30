/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccRotfacePolicy.h"

namespace
{
using namespace IccRotfacePolicy;
constexpr Point Center{0, 0};

TEST(IccRotfacePolicyTest, OnlyRoutineDiseaseDispelsOnInfectedTargetsAreReserved)
{
    for (unsigned id : {526u, 528u, 552u, 1152u, 4987u, 51886u})
    {
        EXPECT_TRUE(ReserveInfection(id, true, false));
        EXPECT_FALSE(ReserveInfection(id, false, false));
        EXPECT_FALSE(ReserveInfection(id, true, true));
    }
    EXPECT_FALSE(ReserveInfection(527, true, false));
    EXPECT_FALSE(ReserveInfection(8946, true, false));
}

TEST(IccRotfacePolicyTest, FirstAddRequiresIsolatedStagingWithAnOffTank)
{
    MergeWindow w{10000, 14, 11, 2, false, true, false, false};
    EXPECT_TRUE(MayDispel(w));
    w.anchorDistance = 2.1f;
    EXPECT_FALSE(MayDispel(w));
    w.existingOoze = true;
    EXPECT_TRUE(MayDispel(w));
    w.anchorDistance = 6.1f;
    EXPECT_FALSE(MayDispel(w));
    w.anchorDistance = 6;
    w.verifiedAnchor = false;
    EXPECT_FALSE(MayDispel(w));
    w.verifiedAnchor = true;
    w.nearestBystander = 10;
    EXPECT_FALSE(MayDispel(w));
    w.nearestBystander = 11;
    w.bossDistance = 10;
    EXPECT_FALSE(MayDispel(w));
}

TEST(IccRotfacePolicyTest, NeverRaceObservedDispelOrForceUnsafeExpiration)
{
    MergeWindow w{12000, 27, 14, 4, true, true, false, false};
    EXPECT_FALSE(MayDispel(w));
    w.remainingMs = 11000;
    EXPECT_TRUE(MayDispel(w));
    w.pending = true;
    EXPECT_FALSE(MayDispel(w));
    w.pending = false;
    w.danger = true;
    w.remainingMs = 600;
    EXPECT_FALSE(MayDispel(w));
    w.danger = false;
    EXPECT_TRUE(MayDispel(w));
    w.remainingMs = 500;
    EXPECT_FALSE(MayDispel(w));
}

TEST(IccRotfacePolicyTest, OnlyOneReadySingleShotActorWinsIndependentOfOrder)
{
    std::vector<DispelCandidate> actors{{7, 528, true, 30}, {5, 4987, true, 30}, {8, 526, false, 8},
                                        {2, 552, true, 3},  {1, 0, true, 1},     {9, 527, true, 2}};
    for (int order = 0; order < 2; ++order)
    {
        DispelCandidate best{};
        for (auto const& c : actors)
            if (Prefer(c, best))
                best = c;
        EXPECT_TRUE(best.guid == 5 && best.spell == 4987);
        std::reverse(actors.begin(), actors.end());
    }
}

TEST(IccRotfacePolicyTest, PreserveBothTankAssignments)
{
    EXPECT_TRUE(CanCollect(false, false, false));
    EXPECT_FALSE(CanCollect(true, false, false));
    EXPECT_FALSE(CanCollect(false, true, false));
    EXPECT_FALSE(CanCollect(false, false, true));
}

TEST(IccRotfacePolicyTest, BoundMissileArrivalBySourceAndMarker)
{
    EXPECT_TRUE(Pending(60000, 0));
    EXPECT_TRUE(Pending(56000, 20));
    EXPECT_FALSE(Pending(55500, 20));
    EXPECT_TRUE(Pending(55500, 30));
    EXPECT_FALSE(Pending(0, 30));
    EXPECT_FALSE(Pending(60001, 30));
    EXPECT_FALSE(Pending(59000, -1));
}

TEST(IccRotfacePolicyTest, EscapeFloodWithoutCuttingAcrossAnother)
{
    EXPECT_TRUE(ClearStep({12, 0}, {18, 0}, Center, 26));
    EXPECT_FALSE(ClearStep({12, 0}, {-30, 0}, Center, 26));
    EXPECT_FALSE(ClearStep({30, 0}, {-30, 0}, Center, 26));
    EXPECT_FALSE(ClearStep({12, 0}, {12, 0}, Center, 26));
    EXPECT_TRUE(ClearStep({30, 0}, {30, 8}, Center, 26));
}

TEST(IccRotfacePolicyTest, KiteAwayFromCenterAndRejectBlockedRing)
{
    Point ooze{-2, 0};
    auto p = Kite(Center, Center, ooze, [](Point) { return true; });
    ASSERT_TRUE(p);
    EXPECT_TRUE(Distance(*p, ooze) > Distance(Center, ooze));
    EXPECT_TRUE(Distance(*p, Center) < 8);
    auto turn = Kite({29, 0}, Center, {29, 5}, [](Point) { return true; });
    ASSERT_TRUE(turn);
    EXPECT_TRUE(turn->y < 0);
    EXPECT_FALSE(Kite({29, 0}, Center, {29, 5}, [](Point) { return false; }));
}

TEST(IccRotfacePolicyTest, EscapeOnlyActiveOverlapsAndRespectOtherTargets)
{
    auto safe = [](Point) { return true; };
    std::vector<Point> hits{Center, {8, 0}};
    auto p = Escape(Center, Center, hits, 7, safe);
    ASSERT_TRUE(p);
    for (Point hit : hits)
        EXPECT_TRUE(Distance(*p, hit) >= 7);
    EXPECT_FALSE(Escape(*p, Center, hits, 7, safe));
    EXPECT_FALSE(Escape(Center, Center, hits, 7, [](Point) { return false; }));
    auto gas = Escape({37, 0}, Center, {{37, 0}}, 9, safe);
    ASSERT_TRUE(gas);
    EXPECT_TRUE(Distance(*gas, Center) <= 38);
    EXPECT_TRUE(Distance(*gas, {37, 0}) >= 9);
}
}  // namespace

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccSindragosaPolicy.h"

namespace
{
using namespace IccSindragosaPolicy;
constexpr std::array<Point, 3> anchors{{{4433.6484f, 2469.4133f}, {4434.143f, 2486.201f}, {4436.1147f, 2501.464f}}};

TEST(IccSindragosaPolicyTest, AirMarksStayOutsideTenYardTrapOnEveryDifficulty)
{
    for (unsigned count : {2u, 5u, 6u})
    {
        auto slots = BeaconSlots(anchors, count > 2, {});
        ASSERT_GE(slots.size(), count);
        std::vector<Point> occupied;
        for (unsigned i = 0; i < count; ++i)
        {
            EXPECT_TRUE(Clear(slots[i], occupied));
            occupied.push_back(slots[i]);
        }
    }
}

TEST(IccSindragosaPolicyTest, HumanLocationAndExistingTombReserveTheirActualSpace)
{
    std::vector<Point> occupied{anchors[0], anchors[1]};
    auto slots = BeaconSlots(anchors, true, occupied);
    ASSERT_GE(slots.size(), 4u);
    for (auto slot : slots)
        EXPECT_TRUE(Clear(slot, occupied));
}

TEST(IccSindragosaPolicyTest, ShelterFollowsActualBlockAndRejectsDegeneratePositions)
{
    auto spot = Shelter({2, 1}, {5, 5});
    ASSERT_TRUE(spot);
    EXPECT_FLOAT_EQ(spot->X, 8.9f);
    EXPECT_FLOAT_EQ(spot->Y, 10.2f);
    EXPECT_FALSE(Shelter({3, 5}, {3, 5}));
}

TEST(IccSindragosaPolicyTest, OnlyCleanAutonomousSecondTankCanTakeFourStacks)
{
    EXPECT_TRUE(Swap(4, 0, true, true));
    EXPECT_FALSE(Swap(3, 0, true, true));
    EXPECT_FALSE(Swap(5, 1, true, true));
    EXPECT_FALSE(Swap(5, 0, false, true));
    EXPECT_FALSE(Swap(5, 0, true, false));
}

TEST(IccSindragosaPolicyTest, SuffocationOverridesHoldingForRaidDebuffReset)
{
    EXPECT_FALSE(ReleaseTomb(10, 5, false));
    EXPECT_TRUE(ReleaseTomb(10, 6, false));
    EXPECT_TRUE(ReleaseTomb(10, 0, true));
    EXPECT_TRUE(ReleaseTomb(0, 0, false));
}
}  // namespace

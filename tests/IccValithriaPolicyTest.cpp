/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "IccValithriaPolicy.h"
#include <gtest/gtest.h>

using namespace IccValithriaPolicy;

TEST(IccValithriaPolicyTest, SoleHealerKeepsOutsideDutyAndCannotEnter)
{
    EXPECT_EQ(AssignOutside({{1, 0, true}}, false), (std::set<std::uint64_t>{1}));
    EXPECT_FALSE(MayEnterPortal(1, 1, true, false));
    EXPECT_FALSE(MayEnterPortal(0, 1, false, false));
}

TEST(IccValithriaPolicyTest, LastDruidDoesNotConsumeTwoOutsidePlaces)
{
    std::vector<Healer> healers{{1, 3, true}, {2, 2, true}, {3, 3, true}, {99, 0, true}};
    EXPECT_EQ(AssignOutside(healers, true), (std::set<std::uint64_t>{2, 99}));
    EXPECT_EQ(AssignOutside(healers, false), (std::set<std::uint64_t>{99}));
}

TEST(IccValithriaPolicyTest, SameClassRosterStillHasPortalAndOutsideHealers)
{
    for (unsigned preference = 0; preference < 4; ++preference)
    {
        std::vector<Healer> healers{{1, preference, true}, {2, preference, true}, {3, preference, true}};
        EXPECT_EQ(AssignOutside(healers, false).size(), 1u);
        EXPECT_EQ(AssignOutside(healers, true).size(), 2u);
    }
}

TEST(IccValithriaPolicyTest, StableOutsideDutySurvivesRosterOrderAndReplacesDreamHealer)
{
    EXPECT_EQ(AssignOutside({{1, 0, true}, {2, 3, true}}, false, {2}), (std::set<std::uint64_t>{2}));
    EXPECT_EQ(AssignOutside({{1, 0, true}, {2, 3, false}}, false, {2}), (std::set<std::uint64_t>{1}));
    EXPECT_FALSE(MayEnterPortal(1, 2, false, false));
    EXPECT_FALSE(MayEnterPortal(2, 2, false, true));
    EXPECT_FALSE(MayEnterPortal(2, 2, false, false));
    EXPECT_TRUE(MayEnterPortal(3, 2, false, false));
    EXPECT_FALSE(MayEnterPortal(1, 0, false, false));
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveOnyxiaWarderPlan.h"

namespace
{
using namespace PlayerbotPve::OnyxiaWarder;

TEST(PveOnyxiaWarderPlanTest, FlightAndGcdLimitLastImpact)
{
    auto cast = Project(1, 2, 116, 5000, 0, 100, 500, 1000, 2000, 500, 1000);
    EXPECT_TRUE(cast.Count == 6 && cast.FirstImpactMs == 2000 && cast.Potential == 6000);
    EXPECT_TRUE(Project(1, 2, 116, 5000, 0, 100, 500, 1000, 2000, 501, 1000).Count == 5);
    EXPECT_FALSE(Project(1, 2, 116, 5000, 0, 100, 0xffffffffu, 1000, 2000, 501, 1000).Actor);
}

TEST(PveOnyxiaWarderPlanTest, PendingManaReservedWithoutRegeneration)
{
    auto cast = Project(1, 2, 331, 499, 200, 100, 0, 2000, 1500, 0, 3000);
    EXPECT_TRUE(cast.Count == 2 && cast.Mana == 200 && cast.Potential == 6000);
    EXPECT_FALSE(Project(1, 2, 331, 499, 500, 100, 0, 2000, 1500, 0, 3000).Actor);
    EXPECT_FALSE(Project(1, 2, 331, 499, 0, 0, 0, 2000, 1500, 0, 3000).Actor);
}

TEST(PveOnyxiaWarderPlanTest, PressureCannotSubstituteMissingFireStage)
{
    Load load;
    load.SwingMs = 2000;
    load.Swing = 1001;
    load.Lash = 3000;
    EXPECT_FALSE(Pressure(load));
    load.Novas = 6000;
    EXPECT_TRUE(Pressure(load) == 17109);
    load.SwingMs = 0;
    EXPECT_FALSE(Pressure(load));
}

TEST(PveOnyxiaWarderPlanTest, ReserveOnlyFlexibleHealerForSecondTank)
{
    std::array<Load, 2> loads{};
    loads[0].Tank = 1;
    loads[1].Tank = 2;
    loads[0].Pressure = 11000;
    loads[1].Pressure = 6000;
    std::vector<std::array<Cast, 2>> choices(2);
    choices[0][0] = Project(3, 1, 331, 1000, 0, 100, 0, 2000, 1500, 0, 2000);
    choices[0][1] = Project(3, 2, 331, 1000, 0, 100, 0, 2000, 1500, 0, 1000);
    choices[1][0] = Project(4, 1, 331, 1000, 0, 100, 0, 2000, 1500, 0, 1500);
    auto result = Split(loads, choices);
    ASSERT_TRUE(result && result->Assignments.size() == 2);
    EXPECT_TRUE(result->Potential[0] == 9000 && result->Potential[1] == 6000);
    EXPECT_TRUE(result->Assignments[0].Actor == 3 && result->Assignments[0].Target == 2);
}

TEST(PveOnyxiaWarderPlanTest, RejectDuplicateCasterWrongRecipientAndExcessRoster)
{
    std::array<Load, 2> loads{};
    loads[0].Tank = 1;
    std::vector<std::array<Cast, 2>> choices(1);
    choices[0][0] = Project(3, 1, 331, 1000, 0, 100, 0, 2000, 1500, 0, 2000);
    auto result = Split(loads, choices);
    ASSERT_TRUE(result && result->Potential[0] == 12000 && !result->Potential[1]);
    choices.push_back(choices[0]);
    EXPECT_FALSE(Split(loads, choices));
    choices[1][0].Actor = 4;
    choices[1][0].Target = 5;
    EXPECT_FALSE(Split(loads, choices));
    choices[1][0].Target = 1;
    choices.resize(7);
    EXPECT_FALSE(Split(loads, choices));
}
}  // namespace

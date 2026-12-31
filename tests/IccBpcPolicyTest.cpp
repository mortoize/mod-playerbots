/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "ICCBpcPolicy.h"

using namespace IccBpcPolicy;

TEST(IccBpcPolicyTest, ThreeTanksHaveSeparateTargetsEvenWhenInvocationChanges)
{
    auto owners = AssignPrinces(9, {9, 2, 4}, 0, 0);
    EXPECT_EQ(owners, (PrinceTanks{9, 2, 4}));
    EXPECT_EQ(Duty(owners, 9), MeleeDuty::Valanar);
    EXPECT_EQ(Duty(owners, 4), MeleeDuty::Taldaram);
    EXPECT_EQ(Duty(owners, 2), MeleeDuty::None);
    EXPECT_EQ(Duty(owners, 7), MeleeDuty::None);
    EXPECT_EQ(AssignPrinces(9, {9, 4, 2}, 4, 2, owners), owners);
}

TEST(IccBpcPolicyTest, FirstObservationPreservesAnExistingTaldaramHolder)
{
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 0, 2), (PrinceTanks{9, 4, 2}));
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 4, 9), (PrinceTanks{9, 4, 2}));
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 2, 2), (PrinceTanks{9, 2, 4}));
}

TEST(IccBpcPolicyTest, HumanHoldersRemainOnTheirObservedPrinceWithoutAutomaticReassignment)
{
    PrinceTanks old{9, 2, 4};
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 5, 6, old), (PrinceTanks{9, 5, 6}));
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 5, 4, old), (PrinceTanks{9, 5, 4}));
    EXPECT_EQ(AssignPrinces(9, {9, 2, 4}, 2, 6, old), (PrinceTanks{9, 2, 6}));
}

TEST(IccBpcPolicyTest, LosingEitherAssistantKeepsKelesethCoveredAndRestoresTwoTankFallback)
{
    PrinceTanks old{9, 2, 4};
    for (auto survivor : {2u, 4u})
    {
        auto owners = AssignPrinces(9, {9, survivor}, 0, survivor, old);
        EXPECT_EQ(owners, (PrinceTanks{9, survivor, 0}));
        EXPECT_EQ(Duty(owners, 9), MeleeDuty::Both);
        EXPECT_EQ(Duty(owners, survivor), MeleeDuty::None);
        auto restored = AssignPrinces(9, {9, 2, 4}, survivor, 9, owners);
        EXPECT_EQ(restored.Keleseth, survivor);
        EXPECT_EQ(Duty(restored, 9), MeleeDuty::Valanar);
        EXPECT_EQ(Duty(restored, restored.Taldaram), MeleeDuty::Taldaram);
    }
}

TEST(IccBpcPolicyTest, UnknownMainDoesNotElectATankAndRenominationCannotDuplicateRoles)
{
    EXPECT_EQ(AssignPrinces(0, {2, 4, 9}, 2, 4), PrinceTanks{});
    EXPECT_EQ(Duty({}, 0), MeleeDuty::None);
    EXPECT_EQ(AssignPrinces(2, {0, 9, 2, 4}, 2, 4, {9, 2, 4}), (PrinceTanks{2, 9, 4}));
    EXPECT_EQ(AssignPrinces(4, {0, 9, 2, 4}, 2, 4, {9, 2, 4}), (PrinceTanks{4, 2, 9}));
}

TEST(IccBpcPolicyTest, BombDutyDoesNotBlockVortexEscapeOrTankControl)
{
    EXPECT_TRUE(Allows(ActionKind::Survival, false, true, true));
    EXPECT_TRUE(Allows(ActionKind::Mechanic, true, false, true));
    EXPECT_TRUE(Allows(ActionKind::Other, true, false, true));
    EXPECT_FALSE(Allows(ActionKind::TargetSwitch, false, true, true));
    EXPECT_FALSE(Allows(ActionKind::Formation, false, true, true));
}

TEST(IccBpcPolicyTest, SafePositionRestoresRotationWithoutLosingBombOwner)
{
    EXPECT_TRUE(Allows(ActionKind::Other, false, true, false));
    EXPECT_TRUE(Allows(ActionKind::Mechanic, false, true, false));
    EXPECT_FALSE(Allows(ActionKind::TargetSwitch, false, true, false));
    EXPECT_TRUE(Allows(ActionKind::TargetSwitch, false, false, false));
}

TEST(IccBpcPolicyTest, LowestBombGetsFirstAvailableHunter)
{
    auto assigned = AssignBombs({{11, 0.0f, 0.0f, 25.0f}, {12, 0.0f, 0.0f, 5.0f}},
                                {{2, 1.0f, 0.0f, 0.0f, 1}, {1, 30.0f, 0.0f, 0.0f, 0}});
    EXPECT_EQ(assigned.at(12), 1u);
    EXPECT_EQ(assigned.at(11), 2u);
}

TEST(IccBpcPolicyTest, EqualDistancesAndHeightsDoNotDependOnIterationOrder)
{
    std::vector<Bomb> bombs{{12, 0.0f, 0.0f, 20.0f}, {11, 0.0f, 0.0f, 20.0f}};
    std::vector<Ranged> ranged{{2, 10.0f, 0.0f, 0.0f, 0}, {1, -10.0f, 0.0f, 0.0f, 0}};
    auto assigned = AssignBombs(bombs, ranged);
    std::reverse(bombs.begin(), bombs.end());
    std::reverse(ranged.begin(), ranged.end());
    EXPECT_EQ(assigned, AssignBombs(bombs, ranged));
    EXPECT_EQ(assigned.at(11), 1u);
    EXPECT_EQ(assigned.at(12), 2u);
}

TEST(IccBpcPolicyTest, LivingOwnerKeepsBombWhenAnotherBotMovesCloser)
{
    auto assigned =
        AssignBombs({{11, 0.0f, 0.0f, 20.0f}}, {{2, 1.0f, 0.0f, 0.0f, 0}, {1, 25.0f, 0.0f, 0.0f, 0}}, {{11, 1}});
    EXPECT_EQ(assigned.at(11), 1u);
}

TEST(IccBpcPolicyTest, DeadOrUnreachableOwnerIsReplaced)
{
    auto assigned =
        AssignBombs({{11, 0.0f, 0.0f, 20.0f}}, {{2, 10.0f, 0.0f, 0.0f, 1}, {1, 100.0f, 0.0f, 0.0f, 0}}, {{11, 1}});
    EXPECT_EQ(assigned.at(11), 2u);
    EXPECT_TRUE(AssignBombs({{11, 0.0f, 0.0f, 20.0f}}, {}).empty());
}

TEST(IccBpcPolicyTest, OneBotDoesNotOwnTwoSimultaneousBombs)
{
    auto assigned = AssignBombs({{11, 0.0f, 0.0f, 20.0f}, {12, 0.0f, 0.0f, 5.0f}}, {{1, 0.0f, 0.0f, 0.0f, 0}});
    ASSERT_EQ(assigned.size(), 1u);
    EXPECT_EQ(assigned.at(12), 1u);
}

TEST(IccBpcPolicyTest, BlockedOwnerYieldsToAShooterWithClearLineOfSight)
{
    auto assigned = AssignBombs({{11, 0.0f, 0.0f, 20.0f}}, {{1, 10.0f, 0.0f, 0.0f, 0}, {2, 20.0f, 0.0f, 0.0f, 1}},
                                {{11, 1}}, {{11, 1}});
    EXPECT_EQ(assigned.at(11), 2u);
}

TEST(IccBpcPolicyTest, AllBlockedLinesKeepTheOwnerWhoCanMoveForAShot)
{
    auto assigned = AssignBombs({{11, 0.0f, 0.0f, 20.0f}}, {{1, 10.0f, 0.0f, 0.0f, 0}, {2, 20.0f, 0.0f, 0.0f, 1}},
                                {{11, 2}}, {{11, 1}, {11, 2}});
    EXPECT_EQ(assigned.at(11), 2u);
}

TEST(IccBpcPolicyTest, BombShotsRequireAnActualVerticalAndHorizontalFiringWindow)
{
    EXPECT_EQ(PlanShot(20, 15, 5, 35, true), Shot::Cast);
    EXPECT_EQ(PlanShot(20, 15, 5, 35, false), Shot::Reposition);
    EXPECT_EQ(PlanShot(36, 15, 5, 35, true), Shot::Reposition);
    EXPECT_EQ(PlanShot(4, 3, 5, 35, true), Shot::Retreat);
    EXPECT_EQ(PlanShot(36, 36, 5, 35, true), Shot::Invalid);
    EXPECT_EQ(PlanShot(20, 5, 0, 0, true), Shot::Invalid);
    EXPECT_EQ(PlanShot(20, std::numeric_limits<float>::quiet_NaN(), 0, 35, true), Shot::Invalid);
}

TEST(IccBpcPolicyTest, AReachableShotReplacesADeadZoneOrVerticallyBlockedOwner)
{
    auto owners = AssignBombs({{11, 0, 0, 4}}, {{1, 0, 0, 0, 0, 5, 35}, {2, 10, 0, 0, 1, 0, 30}}, {{11, 1}});
    ASSERT_EQ(owners.size(), 1u);
    EXPECT_EQ(owners.at(11), 2u);
    EXPECT_TRUE(AssignBombs({{11, 0, 0, 40}}, {{1, 0, 0, 0, 0, 5, 35}}).empty());
}

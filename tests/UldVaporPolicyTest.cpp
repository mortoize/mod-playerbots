/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UldTankPolicy.h"
#include "UldVaporPolicy.h"
#include "gtest/gtest.h"

using namespace UldVapor;

TEST(UldVaporPolicyTest, ManaDemandNeverTakesTheTankOrARecoveringCarrierBack)
{
    EXPECT_EQ(Decide(20000, 20000, 3499, 10000, 0, 18, false), Step::Approach);
    EXPECT_EQ(Decide(20000, 20000, 3500, 10000, 0, 18, false), Step::Wait);
    EXPECT_EQ(Decide(20000, 20000, 0, 10000, 0, 18, true), Step::Wait);
    EXPECT_EQ(Decide(20000, 20000, 0, 10000, 1, 18, false), Step::Wait);
    EXPECT_EQ(Decide(20000, 20000, 0, 10000, 0, 23, false), Step::Wait);
}

TEST(UldVaporPolicyTest, ExitsBeforeLosingHealthReserveOrReachingNextHighStack)
{
    EXPECT_EQ(Decide(16800, 20000, 2000, 10000, 3, 7, false), Step::Leave);
    EXPECT_EQ(Decide(16801, 20000, 2000, 10000, 3, 7, false), Step::Wait);
    EXPECT_EQ(Decide(20000, 20000, 2000, 10000, 4, 7, false), Step::Leave);
    EXPECT_EQ(Decide(20000, 20000, 2000, 10000, 255, 7, false), Step::Leave);
    EXPECT_EQ(Decide(20000, 20000, 6500, 10000, 1, 7, false), Step::Leave);
}

TEST(UldVaporPolicyTest, OnlyTheCleanPartnerSwapsOnTheCorrectDebuff)
{
    EXPECT_TRUE(UldTank::NeedSwap(32930, 2, 0, true, true));
    EXPECT_FALSE(UldTank::NeedSwap(32930, 1, 0, true, true));
    EXPECT_TRUE(UldTank::NeedSwap(32865, 1, 0, true, false));
    EXPECT_TRUE(UldTank::NeedSwap(32865, 1, 0, true, true));
    EXPECT_FALSE(UldTank::NeedSwap(32865, 1, 1, true, false));
    EXPECT_FALSE(UldTank::NeedSwap(32865, 1, 0, false, false));
    EXPECT_FALSE(UldTank::NeedSwap(32845, 2, 0, true, true));
}

TEST(UldVaporPolicyTest, KologarnUsesOnlyNativeStackingModeAndCleanRotation)
{
    EXPECT_FALSE(UldTank::NeedSwap(32930, 1, 0, true, false));
    EXPECT_FALSE(UldTank::NeedSwap(32930, 2, 0, true, false));
    EXPECT_FALSE(UldTank::NeedSwap(32930, 3, 1, true, true));
    EXPECT_TRUE(UldTank::NeedSwap(32930, 4, 0, true, true));
    EXPECT_FALSE(UldTank::NeedSwap(32930, 5, 0, true, true));
    EXPECT_TRUE(UldTank::RotationSlot(32930, true, 2));
    EXPECT_FALSE(UldTank::RotationSlot(32930, false, 2));
    EXPECT_FALSE(UldTank::RotationSlot(32865, true, 2));
    EXPECT_FALSE(UldTank::RotationSlot(32930, true, -1));
    EXPECT_FALSE(UldTank::RotationSlot(32930, true, 3));
}

TEST(UldVaporPolicyTest, ColdMovementSpansTwoNativePeriodicSamples)
{
    EXPECT_TRUE(UldTank::ColdDistance(7, 1000, 1000) > 14);
    EXPECT_TRUE(UldTank::ColdDistance(4.5f, 100, 1000) > 4.95f);
    EXPECT_TRUE(UldTank::ColdDistance(4.5f, 100, 1000) < 6);
    EXPECT_FALSE(UldTank::ColdDistance(7, 1001, 1000));
    EXPECT_FALSE(UldTank::ColdDistance(7, -1, 1000));
    EXPECT_FALSE(UldTank::ColdDistance(0, 100, 1000));
    EXPECT_FALSE(UldTank::ColdDistance(7, 0, 0));
}

TEST(UldVaporPolicyTest, FlashFreezeNeedsRealTravelAndOneProtectionPulse)
{
    EXPECT_TRUE(UldTank::ReachShelter(14, 7, 3000, 5000, false));
    EXPECT_FALSE(UldTank::ReachShelter(14, 7, 2999, 5000, false));
    EXPECT_FALSE(UldTank::ReachShelter(14, 7, 3000, 2500, false));
    EXPECT_TRUE(UldTank::ReachShelter(0, 7, 500, -1, true));
    EXPECT_FALSE(UldTank::ReachShelter(0, 7, 500, -1, false));
    EXPECT_FALSE(UldTank::ReachShelter(0, 0, 500, -1, true));
}

TEST(UldVaporPolicyTest, AvoidIncomingIciclesButAllowAnEscape)
{
    EXPECT_FALSE(UldTank::SafeFromIce(10, 0, -20, 0, 8));
    EXPECT_FALSE(UldTank::SafeFromIce(3, 0, -10, 0, 5));
    EXPECT_TRUE(UldTank::SafeFromIce(3, 0, 7, 0, 5));
    EXPECT_TRUE(UldTank::SafeFromIce(6, 0, 0, 14, 5));
}

TEST(UldVaporPolicyTest, MovementForColdMustYieldToShelter)
{
    EXPECT_TRUE(UldTank::MoveForCold(2, false, false, false));
    EXPECT_FALSE(UldTank::MoveForCold(1, false, false, false));
    EXPECT_FALSE(UldTank::MoveForCold(2, true, false, false));
    EXPECT_FALSE(UldTank::MoveForCold(2, false, true, false));
    EXPECT_FALSE(UldTank::MoveForCold(2, false, false, true));
}

TEST(UldVaporPolicyTest, EyebeamsUseTheChasedTargetBeforeNativeDamageStarts)
{
    EXPECT_TRUE(UldTank::BeamDanger(33632, true, 11));
    EXPECT_FALSE(UldTank::BeamDanger(33632, false, 11));
    EXPECT_TRUE(UldTank::BeamDanger(33802, false, 4));
    EXPECT_FALSE(UldTank::BeamDanger(32930, true, 1));
}

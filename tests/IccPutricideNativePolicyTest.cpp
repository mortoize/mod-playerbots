/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "IccPutricideNativePolicy.h"

namespace
{
using namespace IccPutricideNativePolicy;

TEST(IccPutricideNativePolicyTest, VariablesNeverSelectTheImmuneExperiment)
{
    EXPECT_TRUE(CanFocus(Ooze, true, false));
    EXPECT_FALSE(CanFocus(Gas, true, false));
    EXPECT_TRUE(CanFocus(Gas, false, true));
    EXPECT_FALSE(CanFocus(Ooze, false, true));
    EXPECT_FALSE(CanFocus(Ooze, true, true));
    EXPECT_FALSE(CanFocus(36678, false, false));
    EXPECT_TRUE(CanFocus(Gas, false, false));
    EXPECT_TRUE(CanFocus(Ooze, false, false));
}

TEST(IccPutricideNativePolicyTest, GasChaseOutranksOozeAndGasVariableKeepsAttacking)
{
    EXPECT_TRUE(PreferGas(false, true, true));
    EXPECT_TRUE(PreferGas(true, true, false));
    EXPECT_FALSE(PreferGas(false, true, false));
    EXPECT_TRUE(PreferGas(false, false, false));
}

TEST(IccPutricideNativePolicyTest, RelayRequiresNativeSearcherTicksAndEnoughTime)
{
    EXPECT_FALSE(NeedsRelay(1, 7, 30000, true));
    EXPECT_FALSE(NeedsRelay(7, 3, 30000, false));
    EXPECT_TRUE(NeedsRelay(7, 3, 30000, true));
    EXPECT_TRUE(NeedsRelay(12, 6, 30000, false));
    EXPECT_FALSE(NeedsRelay(12, 6, 1500, true));
}

TEST(IccPutricideNativePolicyTest, OnlyHealthyAvailableUnmarkedBotsCanVolunteer)
{
    EXPECT_TRUE(CanReceive(true, false, false, false, false, true));
    EXPECT_FALSE(CanReceive(false, false, false, false, false, true));
    EXPECT_FALSE(CanReceive(true, true, false, false, false, true));
    EXPECT_FALSE(CanReceive(true, false, true, false, false, true));
    EXPECT_FALSE(CanReceive(true, false, false, true, false, true));
    EXPECT_FALSE(CanReceive(true, false, false, false, true, true));
    EXPECT_FALSE(CanReceive(true, false, false, false, false, false));
}

TEST(IccPutricideNativePolicyTest, ReceiverContinuesThroughIsolationBufferUntilContact)
{
    EXPECT_TRUE(Collect(0, false));
    EXPECT_TRUE(Collect(1, true));
    EXPECT_FALSE(Collect(1, false));
    EXPECT_FALSE(Collect(2, true));
}

TEST(IccPutricideNativePolicyTest, AvoidsUnintendedTransferOnPathAndAtDestination)
{
    EXPECT_FALSE(SafeSegment({0, 0}, {20, 0}, {12, 2}, 5));
    EXPECT_FALSE(SafeSegment({0, 0}, {20, 0}, {21, 0}, 5));
    EXPECT_TRUE(SafeSegment({0, 0}, {20, 0}, {-1, 0}, 5));
    EXPECT_TRUE(SafeSegment({0, 0}, {20, 0}, {12, 6}, 5));
    EXPECT_TRUE(SafeSegment({0, 0}, {0, 0}, {0, 6}, 5));
}
}  // namespace

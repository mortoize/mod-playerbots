/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>

#include <gtest/gtest.h>

#include "IccPutricideNativePolicy.h"

namespace
{
using namespace IccPutricideNativePolicy;

TEST(IccPutricideNativePolicyTest, MutatedPlagueComparesOnlyAgainstTheLiveHolder)
{
    Tank const current{1, 1, true};
    EXPECT_FALSE(PreferSuccessor(current, {2, 1, true}, {}));
    EXPECT_FALSE(PreferSuccessor(current, {3, 4, true}, {}));
    EXPECT_FALSE(PreferSuccessor({1, 0, true}, {2, 0, true}, {}));
    EXPECT_FALSE(PreferSuccessor(current, {1, 0, true}, {}));
    EXPECT_TRUE(PreferSuccessor(current, {2, 0, true}, {}));
}

TEST(IccPutricideNativePolicyTest, MutatedPlagueElectsOneReadySuccessorRegardlessOfRaidOrder)
{
    Tank const holder{1, 3, true};
    Tank const low{4, 1, true};
    Tank const tied{5, 1, true};
    Tank const high{2, 2, true};
    Tank const unavailable{3, 0, false};
    for (auto order : {std::array{low, tied, high, unavailable}, std::array{unavailable, high, tied, low}})
    {
        Tank chosen;
        for (auto tank : order)
            if (PreferSuccessor(holder, tank, chosen))
                chosen = tank;
        EXPECT_EQ(chosen.Guid, low.Guid);
    }
}

TEST(IccPutricideNativePolicyTest, MutatedPlagueYieldsToHumanOrUnavailableTanks)
{
    EXPECT_FALSE(PreferSuccessor({1, 2, false}, {2, 0, true}, {}));
    EXPECT_FALSE(PreferSuccessor({1, 2, true}, {2, 0, false}, {}));
    EXPECT_FALSE(PreferSuccessor({}, {2, 0, true}, {}));
}

TEST(IccPutricideNativePolicyTest, MutatedPlagueAllowsLiveOwnedAndOrdinaryPairsButRejectsStaleClaims)
{
    EXPECT_TRUE(SameTankControl(false, false, false));
    EXPECT_TRUE(SameTankControl(true, true, true));
    EXPECT_FALSE(SameTankControl(true, true, false));
    EXPECT_FALSE(SameTankControl(true, false, false));
    EXPECT_FALSE(SameTankControl(false, true, true));
}

TEST(IccPutricideNativePolicyTest, PreservesDefensivesAndOnlyBlocksCompetingTaunts)
{
    EXPECT_TRUE(ConflictingTaunt(true, true, false, false));
    EXPECT_TRUE(ConflictingTaunt(false, false, true, true));
    EXPECT_FALSE(ConflictingTaunt(false, false, false, true));
    EXPECT_FALSE(ConflictingTaunt(false, true, false, false));
    EXPECT_FALSE(ConflictingTaunt(true, false, false, false));
    EXPECT_FALSE(ConflictingTaunt(false, false, true, false));
}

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

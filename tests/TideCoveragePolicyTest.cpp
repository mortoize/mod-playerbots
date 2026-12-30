/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TideCoveragePolicy.h"

namespace
{
using namespace PlayerbotPve;

TEST(TideCoveragePolicyTest, HumanSourceOnlyConsumesFullyCoveredDemand)
{
    TideCoveragePolicy policy;
    EXPECT_TRUE(policy.Add(true, 41));
    EXPECT_TRUE(policy.Add(true, 41));
    EXPECT_EQ(policy.CoveringSource(), 41u);
    EXPECT_FALSE(policy.NeedsComplement());
    EXPECT_FALSE(policy.CanServe(1, false));
}

TEST(TideCoveragePolicyTest, SplitSubgroupAllowsOnlyDisjointReachableComplement)
{
    TideCoveragePolicy policy;
    EXPECT_TRUE(policy.Add(true, 41));
    EXPECT_TRUE(policy.Add(false, 0));
    EXPECT_TRUE(policy.NeedsComplement());
    EXPECT_EQ(policy.CoveringSource(), 0u);
    EXPECT_TRUE(policy.CanServe(1, false));
    EXPECT_FALSE(policy.CanServe(0, false));
    EXPECT_FALSE(policy.CanServe(1, true));
    EXPECT_FALSE(policy.CanServe(2, false));
}

TEST(TideCoveragePolicyTest, UnknownSourceAndOversizedSubgroupCannotReleaseAnotherCaster)
{
    TideCoveragePolicy policy;
    EXPECT_TRUE(policy.Add(false, 0));
    EXPECT_FALSE(policy.Add(std::nullopt, 0));
    EXPECT_FALSE(policy.NeedsComplement());
    EXPECT_FALSE(policy.CanServe(1, false));
    TideCoveragePolicy missing;
    EXPECT_FALSE(missing.Add(true, 0));
    EXPECT_EQ(missing.CoveringSource(), 0u);
    TideCoveragePolicy oversized;
    for (int i = 0; i < 5; ++i)
        ASSERT_TRUE(oversized.Add(false, 0));

    EXPECT_FALSE(oversized.Add(false, 0));
    EXPECT_FALSE(oversized.CanServe(5, false));
}
}  // namespace

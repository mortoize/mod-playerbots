/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "GuardianCoveragePolicy.h"

namespace
{
using namespace PlayerbotPve;

TEST(GuardianCoveragePolicyTest, SeparateImpactUsesActualMitigationNotTheOldObservationWindow)
{
    PveAuthoritySource oldSource;
    PveAuthoritySource nextSource;
    SupportTask task;
    task.Family = AbilityFamily::DivineGuardian;
    task.EffectWindow = {1000, 10000};
    task.Trigger = {10, 1, oldSource.Capture(), std::make_shared<std::atomic<std::uint64_t>>(3000)};
    SupportTrigger next{10, 2, nextSource.Capture()};
    EXPECT_TRUE(GuardianOrderConflicts(task, next, 8500));
    task.CastIncarnation = 1;
    EXPECT_TRUE(GuardianOrderConflicts(task, task.Trigger, 3000));
    EXPECT_FALSE(GuardianOrderConflicts(task, next, 8500));
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_TRUE(GuardianOrderConflicts(task, next, 8500));
    task.AssignmentAuthority.reset();
    task.Family = AbilityFamily::DivineSacrifice;
    EXPECT_TRUE(GuardianOrderConflicts(task, next, 8500));
    EXPECT_FALSE(GuardianOrderConflicts(task, next, 10000));
}

TEST(GuardianCoveragePolicyTest, CancelledUnspentOrderReleasesButUncertainPreparationDoesNot)
{
    PveAuthoritySource authority;
    SupportTask task;
    task.Family = AbilityFamily::DivineGuardian;
    task.EffectWindow = {1000, 10000};
    task.Trigger = {10, 1, authority.Capture()};
    task.State = TaskState::Cancelled;
    task.Outcome = TaskOutcome::Failed;
    EXPECT_FALSE(GuardianOrderConflicts(task, task.Trigger, 3000));
    task.PreparedIncarnation = 1;
    EXPECT_TRUE(GuardianOrderConflicts(task, task.Trigger, 3000));
}

TEST(GuardianCoveragePolicyTest, ExactAmountAllSchoolsAndStrictDuration)
{
    EXPECT_TRUE(GuardianLastsThroughImpact(-20, 127, 1001, 1000));
    EXPECT_FALSE(GuardianLastsThroughImpact(-20, 127, 1000, 1000));
    EXPECT_FALSE(GuardianLastsThroughImpact(-10, 127, 2000, 1000));
    EXPECT_FALSE(GuardianLastsThroughImpact(-20, 32, 2000, 1000));
    EXPECT_FALSE(GuardianLastsThroughImpact(-20, 127, -1, 1000));
}
}  // namespace

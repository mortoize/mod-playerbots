/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "ThreatRedirectWitness.h"

namespace
{
using namespace PlayerbotPve;

TEST(ThreatRedirectWitnessTest, ExactGroupCasterRecipientSourceAndLifetimeAreRequired)
{
    ThreatRedirectWitness witness{1, 2, 3, 4, 34477, 5, 6000};
    EXPECT_TRUE(witness.Matches(1, 2, 3, 4, 5, 5999));
    EXPECT_FALSE(witness.Matches(9, 2, 3, 4, 5, 5999));
    EXPECT_FALSE(witness.Matches(1, 9, 3, 4, 5, 5999));
    EXPECT_FALSE(witness.Matches(1, 2, 9, 4, 5, 5999));
    EXPECT_FALSE(witness.Matches(1, 2, 3, 9, 5, 5999));
    EXPECT_FALSE(witness.Matches(1, 2, 3, 4, 9, 5999));
    EXPECT_FALSE(witness.Matches(1, 2, 3, 4, 5, 6000));
}

TEST(ThreatRedirectWitnessTest, OnlyLiveOverlappingSameFamilyAndRecipientBlocksClassUse)
{
    SupportTask task;
    task.Family = AbilityFamily::Misdirection;
    task.TargetGuid = 2;
    task.TargetSessionEpoch = 3;
    task.CastWindow = {1000, 2500};
    task.State = TaskState::Reserved;
    EXPECT_TRUE(CompetingThreatOpener(task, AbilityFamily::Misdirection, 2, 3, 1000));
    EXPECT_FALSE(CompetingThreatOpener(task, AbilityFamily::TricksOfTheTrade, 2, 3, 1000));
    EXPECT_FALSE(CompetingThreatOpener(task, AbilityFamily::Misdirection, 3, 3, 1000));
    EXPECT_FALSE(CompetingThreatOpener(task, AbilityFamily::Misdirection, 2, 4, 1000));
    EXPECT_FALSE(CompetingThreatOpener(task, AbilityFamily::Misdirection, 2, 3, 2500));
    task.State = TaskState::Cancelled;
    EXPECT_FALSE(CompetingThreatOpener(task, AbilityFamily::Misdirection, 2, 3, 1000));
}

TEST(ThreatRedirectWitnessTest, PreparedNativeOpenerProtectsTheTankUntilEffectExpiry)
{
    for (auto family : {AbilityFamily::Misdirection, AbilityFamily::TricksOfTheTrade})
    {
        SupportTask task;
        task.Family = family;
        task.TargetGuid = 2;
        task.TargetSessionEpoch = 3;
        task.CastWindow = {1000, 2500};
        task.EffectWindow = {1000, 21000};
        task.State = TaskState::Reserved;
        task.PreparedAt = 2499;
        task.PreparedIncarnation = 7;
        EXPECT_TRUE(CompetingThreatOpener(task, family, 2, 3, 2500));
        EXPECT_TRUE(CompetingThreatOpener(task, family, 2, 3, 20999));
        EXPECT_FALSE(CompetingThreatOpener(task, family, 2, 3, 21000));
        EXPECT_FALSE(CompetingThreatOpener(task, family, 2, 4, 2500));
        auto other = family == AbilityFamily::Misdirection ? AbilityFamily::TricksOfTheTrade
                                                            : AbilityFamily::Misdirection;
        EXPECT_FALSE(CompetingThreatOpener(task, other, 2, 3, 2500));
        task.CastIncarnation = 7;
        EXPECT_FALSE(CompetingThreatOpener(task, family, 2, 3, 2500));
        task.CastIncarnation = 0;
        task.PreparedIncarnation = 0;
        EXPECT_FALSE(CompetingThreatOpener(task, family, 2, 3, 2500));
        task.PreparedIncarnation = 7;
        task.State = TaskState::Cancelled;
        EXPECT_FALSE(CompetingThreatOpener(task, family, 2, 3, 2500));
    }
}
}  // namespace

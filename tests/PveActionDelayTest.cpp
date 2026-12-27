/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */
#include <gtest/gtest.h>

#include "PlayerbotAIBase.h"
namespace
{
class DelayAi final : public PlayerbotAIBase
{
public:
    DelayAi() : PlayerbotAIBase(true) {}
    void UpdateAIInternal(uint32, bool) override {}
};
}  // namespace
TEST(PveActionDelayTest, AReplacementWaitInvalidatesTheOriginalTokenEvenAtTheSameDuration)
{
    DelayAi ai;
    ai.SetActionDuration(500);
    auto original = ai.GetActionDelayRevision();
    ASSERT_NE(original, 0u);
    ai.SetNextCheckDelay(500);
    EXPECT_NE(ai.GetActionDelayRevision(), original);
    auto replacement = ai.GetActionDelayRevision();
    ai.IncreaseNextCheckDelay(0);
    EXPECT_NE(ai.GetActionDelayRevision(), replacement);
    replacement = ai.GetActionDelayRevision();
    ai.SetActionDuration(500);
    EXPECT_NE(ai.GetActionDelayRevision(), replacement);
    replacement = ai.GetActionDelayRevision();
    ai.ResetActionDuration();
    EXPECT_NE(ai.GetActionDelayRevision(), replacement);
    EXPECT_TRUE(ai.CanUpdateAI());
}
TEST(PveActionDelayTest, YieldKeepsAnExistingWaitTokenUntilItActuallyExtendsTheWait)
{
    DelayAi ai;
    ai.SetActionDuration(500);
    auto original = ai.GetActionDelayRevision();
    ai.YieldThread(nullptr, 100);
    EXPECT_EQ(ai.GetActionDelayRevision(), original);
    EXPECT_FALSE(ai.CanUpdateAI());
    ai.YieldThread(nullptr, 700);
    EXPECT_NE(ai.GetActionDelayRevision(), original);
    EXPECT_FALSE(ai.CanUpdateAI());
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Queue.h"
#include "ScopedQueueTelemetry.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
class PlayerbotSupportQueueTest : public ::testing::Test
{
protected:
    void TearDown() override
    {
        while (auto* action = Actions.Pop())
            delete action;
    }

    SharedExecutionIntent Intent(ExecutionOrigin origin, std::uint64_t id)
    {
        auto intent = std::make_shared<ExecutionIntent>();
        intent->Origin = origin;
        intent->Actor = {1, 2, 3};
        intent->ActorControlEpoch = 4;
        intent->Token.Id = id;
        return intent;
    }

    void Push(SharedExecutionIntent intent, float relevance = 30.0f)
    {
        Event event("probe");
        event.SetExecutionIntent(std::move(intent));
        Actions.Push(new ActionBasket(new ActionNode("same action"), relevance, false, event));
    }

    Queue Actions;
};
}  // namespace

TEST_F(PlayerbotSupportQueueTest, OrdinaryActionsKeepLegacyNameDeduplication)
{
    Push({});
    Push({}, 60.0f);
    EXPECT_EQ(Actions.Size(), 1u);
    EXPECT_EQ(Actions.Peek()->getRelevance(), 60.0f);
    EXPECT_FALSE(Actions.Peek()->GetExecutionIntent());
}

TEST_F(PlayerbotSupportQueueTest, TwoManualEventsKeepTheirOwnCapturedAuthority)
{
    auto first = Intent(ExecutionOrigin::AuthorizedManual, 1);
    auto second = Intent(ExecutionOrigin::AuthorizedManual, 2);
    Push(first);
    Push(second, 60.0f);
    ASSERT_EQ(Actions.Size(), 2u);
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), second);
    delete Actions.Pop();
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), first);
}

TEST_F(PlayerbotSupportQueueTest, AScopedActionDoesNotInheritAnOlderAutomaticEvent)
{
    Push({}, 90.0f);
    auto assigned = Intent(ExecutionOrigin::AssignedTask, 8);
    Push(assigned, 60.0f);
    ASSERT_EQ(Actions.Size(), 2u);
    EXPECT_FALSE(Actions.Peek()->GetExecutionIntent());
    delete Actions.Pop();
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), assigned);
}

TEST_F(PlayerbotSupportQueueTest, OnlyTheSameCompleteTaskTokenCanMerge)
{
    auto first = Intent(ExecutionOrigin::AssignedTask, 1);
    auto same = std::make_shared<ExecutionIntent>(*first);
    auto replacement = std::make_shared<ExecutionIntent>(*first);
    replacement->Token.Revision = 2;
    Push(first);
    Push(same, 35.0f);
    Push(replacement, 40.0f);
    ASSERT_EQ(Actions.Size(), 2u);
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), replacement);
    delete Actions.Pop();
    EXPECT_EQ(Actions.Peek()->getRelevance(), 35.0f);
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), first);
}

TEST_F(PlayerbotSupportQueueTest, ScopedAdmissionIsBoundedAndKeepsEmergencyCapacitySeparate)
{
    auto const before = PlayerbotPve::ReadScopedQueueDrops();
    for (std::uint64_t index = 0; index < Queue::MaximumScopedActions + 3; ++index)
        Push(Intent(ExecutionOrigin::AuthorizedManual, index + 1));
    EXPECT_EQ(Actions.Size(), Queue::MaximumScopedActions);
    EXPECT_EQ(Actions.ScopedDrops(), 3u);
    for (std::uint64_t index = 0; index < Queue::MaximumEmergencyActions + 2; ++index)
        Push(Intent(ExecutionOrigin::Emergency, index + 1), 90.0f);
    EXPECT_EQ(Actions.Size(), Queue::MaximumScopedActions + Queue::MaximumEmergencyActions);
    EXPECT_EQ(Actions.ScopedDrops(), 5u);
    auto const after = PlayerbotPve::ReadScopedQueueDrops();
    EXPECT_EQ(after.Scoped - before.Scoped, 3u);
    EXPECT_EQ(after.Emergency - before.Emergency, 2u);
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent()->Origin, ExecutionOrigin::Emergency);
}

TEST_F(PlayerbotSupportQueueTest, AnActorControlChangeDoesNotMergeIntoAnOlderEvent)
{
    auto first = Intent(ExecutionOrigin::AssignedTask, 1);
    auto next = std::make_shared<ExecutionIntent>(*first);
    ++next->ActorControlEpoch;
    Push(first);
    Push(next, 40.0f);
    ASSERT_EQ(Actions.Size(), 2u);
    EXPECT_EQ(Actions.Peek()->GetExecutionIntent(), next);
}

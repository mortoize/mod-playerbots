/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "PveGroundTaskWindow.h"

using namespace PlayerbotPve;

TEST(PveGroundTaskWindowTest, RepeatedCohortsDoNotExhaustAnActorLifetimeRegistry)
{
    PveGroundTaskWindow window;
    EXPECT_FALSE(window.Consume(0));
    for (std::uint64_t id = 1; id <= 40000; ++id)
    {
        ASSERT_TRUE(window.Consume(id)) << id;
        ASSERT_FALSE(window.Consume(id)) << id;
    }
    // Reusing an evicted slot must not make any old task valid, even with a refreshed deadline.
    EXPECT_FALSE(window.CanUse(1));
    EXPECT_FALSE(window.CanUse(39999));
}

TEST(PveGroundTaskWindowTest, IndependentlyScheduledActorsCanStartOutOfIssueOrder)
{
    PveGroundTaskWindow window;
    ASSERT_TRUE(window.Consume(10));
    EXPECT_TRUE(window.Consume(8));
    EXPECT_TRUE(window.Consume(9));
    EXPECT_FALSE(window.Consume(8));
    EXPECT_TRUE(window.Consume(11));
}

TEST(PveGroundTaskWindowTest, VeryLateUnusedTasksExpireWithoutReopeningOldSerials)
{
    PveGroundTaskWindow window;
    ASSERT_TRUE(window.Consume(1));
    ASSERT_TRUE(window.Consume(PveGroundTaskWindow::Capacity + 2));
    EXPECT_FALSE(window.Consume(1));
    EXPECT_FALSE(window.Consume(2));  // Never started, but now outside the bounded scheduling window.
    EXPECT_TRUE(window.Consume(3));
    EXPECT_FALSE(window.Consume(PveGroundTaskWindow::Capacity + 2));
}

TEST(PveGroundTaskWindowTest, TerminalSerialDoesNotWrapIntoAnOldPermission)
{
    PveGroundTaskWindow window;
    auto const last = std::numeric_limits<std::uint64_t>::max();
    ASSERT_TRUE(window.Consume(last));
    EXPECT_FALSE(window.Consume(last));
    EXPECT_FALSE(window.Consume(1));
    EXPECT_TRUE(window.Consume(last - 1));
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <map>
#include <vector>

#include "PlayerbotSaveQueue.h"

TEST(PlayerbotSaveQueueTest, SettingsResetAndTrackedLogoutCommitInCaptureOrder)
{
    PlayerbotSaveQueue<int> queue;
    std::vector<int> submitted;
    std::vector<bool> acknowledged;
    std::map<int, std::function<void(bool)>> completions;
    auto submit = [&](int snapshot, auto complete)
    {
        submitted.push_back(snapshot);
        completions[snapshot] = std::move(complete);
    };
    auto acknowledge = [&](bool ok) { acknowledged.push_back(ok); };
    queue.Push(1, 10, acknowledge);  // settings
    queue.Push(1, 20, acknowledge);  // reset preserving outfits
    queue.Push(1, 30, acknowledge);  // tracked logout with its receipt
    queue.Update(submit);
    queue.Update(submit);
    EXPECT_EQ(submitted, std::vector<int>({10}));
    EXPECT_TRUE(acknowledged.empty());
    EXPECT_TRUE(queue.Pending(1));

    completions.at(10)(true);
    queue.Update(submit);
    EXPECT_EQ(submitted, std::vector<int>({10, 20}));
    EXPECT_EQ(acknowledged, std::vector<bool>({true}));
    completions.at(20)(true);
    queue.Update(submit);
    EXPECT_EQ(submitted, std::vector<int>({10, 20, 30}));
    completions.at(30)(true);
    EXPECT_TRUE(queue.Empty());
    EXPECT_EQ(acknowledged, std::vector<bool>({true, true, true}));
}

TEST(PlayerbotSaveQueueTest, OtherCharactersProceedWhileOneSaveWaits)
{
    PlayerbotSaveQueue<int> queue;
    std::map<int, std::function<void(bool)>> completions;
    auto submit = [&](int snapshot, auto complete) { completions[snapshot] = std::move(complete); };
    queue.Push(1, 10, {});
    queue.Push(1, 11, {});
    queue.Push(2, 20, {});
    queue.Update(submit);
    EXPECT_EQ(completions.size(), 2u);
    EXPECT_EQ(completions.count(11), 0u);
    completions.at(20)(true);
    EXPECT_FALSE(queue.Pending(2));
    EXPECT_TRUE(queue.Pending(1));
    completions.at(10)(true);
    queue.Update(submit);
    ASSERT_EQ(completions.count(11), 1u);
    completions.at(11)(true);
    EXPECT_TRUE(queue.Empty());
}

TEST(PlayerbotSaveQueueTest, FailedCommitIsNotAcknowledgedAsSuccessAndRetryCanQueue)
{
    PlayerbotSaveQueue<int> queue;
    std::function<void(bool)> finish;
    std::vector<bool> results;
    queue.Push(1, 10,
               [&](bool ok)
               {
                   results.push_back(ok);
                   if (!ok)
                       queue.Push(1, 10, [&](bool retryOk) { results.push_back(retryOk); });
               });
    auto submit = [&](int, auto complete) { finish = std::move(complete); };
    queue.Update(submit);
    auto failed = std::move(finish);
    failed(false);
    EXPECT_EQ(results, std::vector<bool>({false}));
    EXPECT_TRUE(queue.Pending(1));
    queue.Update(submit);
    auto retried = std::move(finish);
    retried(true);
    EXPECT_EQ(results, std::vector<bool>({false, true}));
    EXPECT_TRUE(queue.Empty());
}

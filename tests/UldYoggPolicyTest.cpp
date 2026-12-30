/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "UldYoggPolicy.h"

namespace
{
using namespace UldYoggPolicy;

TEST(UldYoggPolicyTest, MeleeFirstAndHumanPortalRemainsFree)
{
    std::vector<Member> members{{1, false, {1, 2, 4, 3}}, {3, true, {1, 3, 5, 6}}, {2, true, {1, 4, 3, 5}}};
    std::vector<bool> taken{true, false, false, false};
    EXPECT_TRUE(Assign(2, false, members, taken) == 2);
    EXPECT_TRUE(Assign(3, false, members, taken) == 1);
    EXPECT_TRUE(Assign(1, false, members, taken) == 3);
    std::reverse(members.begin(), members.end());
    EXPECT_TRUE(Assign(2, false, members, taken) == 2);
    EXPECT_TRUE(Assign(5, false, members, taken) == -1);
}

TEST(UldYoggPolicyTest, RespectLivePortalCountAndRaidSize)
{
    std::vector<Member> members;
    std::vector<bool> taken(10);
    for (unsigned i = 1; i <= 11; ++i)
        members.push_back({i, true, std::vector<float>(10, 4)});
    EXPECT_TRUE(Assign(1, false, members, taken) == -1);
    EXPECT_TRUE(Assign(10, true, members, taken) == 9);
    EXPECT_TRUE(Assign(11, true, members, taken) == -1);
    taken[8] = true;
    EXPECT_TRUE(Assign(10, true, members, taken) == -1);
    EXPECT_TRUE(Assign(1, true, members, {}) == -1);
}

TEST(UldYoggPolicyTest, DoNotHitBrainBehindClosedOrWrongDoor)
{
    EXPECT_TRUE(EnterBrain(1, 194635, true, true, false));
    EXPECT_TRUE(EnterBrain(2, 194636, true, true, false));
    EXPECT_TRUE(EnterBrain(3, 194637, true, true, false));
    EXPECT_FALSE(EnterBrain(1, 194636, true, true, false));
    EXPECT_FALSE(EnterBrain(0, 0, true, true, false));
    EXPECT_FALSE(EnterBrain(1, 194635, false, true, false));
    EXPECT_FALSE(EnterBrain(1, 194635, true, false, false));
    EXPECT_FALSE(EnterBrain(1, 194635, true, true, true));
}

TEST(UldYoggPolicyTest, ExitBeforeMadnessBasedOnSpeedAndDistance)
{
    EXPECT_FALSE(Leave(15000, 50, 7, true, false));
    EXPECT_TRUE(Leave(15000, 50, 4, true, false));
    EXPECT_TRUE(Leave(8000, 10, 7, true, false));
    EXPECT_TRUE(Leave(60000, 10, 7, false, false));
    EXPECT_TRUE(Leave(60000, 10, 7, true, true));
    EXPECT_TRUE(Leave(60000, 10, 0, true, false));
}

TEST(UldYoggPolicyTest, AvoidCloudAndLeaveWeakenedGuardiansToThorim)
{
    EXPECT_TRUE(ClearsCloud(4, 0, 7, 0, 8));
    EXPECT_FALSE(ClearsCloud(9, 0, -18, 0, 8));
    EXPECT_TRUE(ClearsCloud(9, 0, 0, 6, 8));
    EXPECT_TRUE(Priority(33983, false, false) < Priority(33966, false, false));
    EXPECT_TRUE(Priority(33966, false, false) < Priority(33985, false, false));
    EXPECT_TRUE(Priority(33988, true, false) < Priority(33288, true, false));
    EXPECT_TRUE(Priority(36064, true, true) > Priority(33288, true, false));
}
}  // namespace

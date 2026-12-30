/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "TocrSnobold.h"

TEST(TocrSnoboldTest, OnlyAnotherPlayersAttachedAttackerQualifies)
{
    EXPECT_TRUE(Tocr::Mounted(497, 34800, 1, 2, 2, 2));
    EXPECT_FALSE(Tocr::Mounted(497, 34800, 2, 2, 2, 2));
    EXPECT_FALSE(Tocr::Mounted(497, 34800, 1, 2, 3, 2));
    EXPECT_FALSE(Tocr::Mounted(497, 34800, 1, 2, 2, 3));
    EXPECT_FALSE(Tocr::Mounted(0, 34800, 1, 2, 2, 2));
    EXPECT_FALSE(Tocr::Mounted(497, 34796, 1, 2, 2, 2));
}

TEST(TocrSnoboldTest, HealerThenCurrentTargetThenStableIdentity)
{
    Tocr::Rider normal{1, false, true}, healer{3, true, false}, active{5, true, true}, second{4, true, false};
    EXPECT_TRUE(healer.Before(normal));
    EXPECT_FALSE(normal.Before(healer));
    EXPECT_TRUE(active.Before(healer));
    EXPECT_TRUE(healer.Before(second));
    EXPECT_FALSE(healer.Before(healer));
    EXPECT_FALSE(Tocr::Rider{}.Before(normal));
}

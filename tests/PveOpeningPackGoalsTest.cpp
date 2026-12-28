/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "PveOpeningPackGoals.h"

using namespace PlayerbotPve;

namespace
{
PveOpeningPackSnapshot Opening()
{
    PveOpeningPackSnapshot result;
    result.Content.ProfileId = result.Map = 574;
    result.Content.ProfileVersion = 1;
    result.Content.Values.resize(FindPveContentProfile(574)->Selectors.size(), 0);
    result.Instance = 42;
    result.Phase = 1;
    result.SampledAt = 1000;
    auto members = FindPveOpeningPackMembers(574, 1);
    for (std::size_t i = 0; i < members.size(); ++i)
        result.Anchors.push_back({members[i].Source, 100 + i, 1, members[i].Home, 1000, true, true});
    return result;
}
}  // namespace

TEST(PveOpeningPackGoalsTest, ExactOriginalGuardsStayPendingRegardlessOfBossAndForgeState)
{
    auto members = FindPveOpeningPackMembers(574, 1);
    ASSERT_EQ(members.size(), 2u);
    EXPECT_EQ(members[0].Source.Entry, 23961u);
    EXPECT_EQ(members[0].Source.Spawn, 126047u);
    EXPECT_EQ(members[1].Source.Spawn, 126048u);
    auto source = Opening();
    std::fill(source.Content.Values.begin(), source.Content.Values.end(), 3);
    auto decision = SelectPveOpeningPackGoal(source, 1000);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    EXPECT_EQ(decision.Goal, PveUkEntryGuardGoal);
    EXPECT_FALSE(decision.InProgress);
}

TEST(PveOpeningPackGoalsTest, OneCorpseDoesNotClearThePairButTwoCurrentCorpsesSatisfyOnlyThisGoal)
{
    auto source = Opening();
    source.Anchors[0].Alive = source.Anchors[0].Targetable = false;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Pending);
    source.Anchors[1].Alive = source.Anchors[1].Targetable = false;
    auto decision = SelectPveOpeningPackGoal(source, 1000);
    EXPECT_EQ(decision.State, PveObjectiveState::Satisfied);
    EXPECT_EQ(decision.Goal, 0u);
}

TEST(PveOpeningPackGoalsTest, AbsenceNeedsAnUnexpiredOriginalNativeRespawnRecord)
{
    auto source = Opening();
    auto missing = source.Anchors.back();
    source.Anchors.pop_back();
    source.Anchors[0].Alive = source.Anchors[0].Targetable = false;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source.Respawns.push_back({missing.Source, 1, 1000, 100, 110});
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Satisfied);
    source.Respawns[0].RespawnAtSeconds = 102;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOpeningPackGoalsTest, DuplicatesAndWrongNativeIdentitiesCannotHideAMissingGuard)
{
    auto source = Opening();
    source.Anchors[1] = source.Anchors[0];
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Anchors[1].Guid = source.Anchors[0].Guid;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Anchors[0].Source.Entry = 24079;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOpeningPackGoalsTest, FreshNativeEngagementIsSeparateFromAQuietPendingPack)
{
    auto source = Opening();
    source.Engaged.push_back(source.Anchors[0].Guid);
    auto decision = SelectPveOpeningPackGoal(source, 1000);
    EXPECT_EQ(decision.State, PveObjectiveState::Pending);
    EXPECT_TRUE(decision.InProgress);
    source.Engaged.push_back(source.Engaged.front());
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source.Engaged = {999};
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source.Engaged = {source.Anchors[0].Guid};
    source.Anchors[0].Alive = source.Anchors[0].Targetable = false;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOpeningPackGoalsTest, WrongDomainVersionModeAndPhaseStayUnknown)
{
    auto source = Opening();
    source.Map = 631;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Content.ProfileVersion = 2;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Difficulty = 1;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Pending);
    source.Difficulty = 2;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Phase = 2;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOpeningPackGoalsTest, StaleBackwardAndFutureAnchorTimesDoNotEstablishProgress)
{
    auto source = Opening();
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 999).State, PveObjectiveState::Unknown);
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 2501).State, PveObjectiveState::Unknown);
    source.Anchors[0].SampledAt = 1001;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

TEST(PveOpeningPackGoalsTest, MalformedPositionsLifeFactsAndContentShapeStayUnknown)
{
    auto source = Opening();
    source.Anchors[0].Position[0] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Anchors[0].Alive = false;
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
    source = Opening();
    source.Content.Values.clear();
    EXPECT_EQ(SelectPveOpeningPackGoal(source, 1000).State, PveObjectiveState::Unknown);
}

namespace
{
PveOpeningPackSnapshot OpeningCombat()
{
    auto result = Opening();
    for (auto const& anchor : result.Anchors)
        result.Combat.push_back({anchor.Guid, anchor.SampledAt, 70, 4000, 5000, 1, {120.25f, 0.0f}, false, true});
    return result;
}
}  // namespace

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageUsesOnlyTheTwoCurrentOriginalLivingSources)
{
    auto source = OpeningCombat();
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000);
    ASSERT_TRUE(work);
    ASSERT_EQ(work->Hits.size(), 2u);
    for (auto const& hit : work->Hits)
    {
        EXPECT_EQ(hit.DamagePerHit, 121u);
        EXPECT_EQ(hit.Hits, 1u);
        EXPECT_EQ(hit.AttackerLevel, 70u);
        EXPECT_EQ(hit.Mitigation, PveDamageMitigation::Armor);
    }
    EXPECT_EQ(work->RemainingHealthPercent, 0u);
    EXPECT_EQ(source.Combat[0].Health, 4000u);
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageCountsActiveOffhandAndDoesNotCreditUnprovenArmor)
{
    auto source = OpeningCombat();
    source.Combat[0].Offhand = true;
    source.Combat[0].MaximumDamage[1] = 49.5f;
    source.Combat[0].SchoolMask = 4;
    source.Combat[1].ArmorBaseline = false;
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000);
    ASSERT_TRUE(work);
    ASSERT_EQ(work->Hits.size(), 3u);
    EXPECT_EQ(work->Hits[1].DamagePerHit, 50u);
    for (auto const& hit : work->Hits)
        EXPECT_EQ(hit.Mitigation, PveDamageMitigation::Unmitigated);
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageDoesNotReuseCorpseStatisticsOrInventMoreCombat)
{
    auto source = OpeningCombat();
    source.Anchors[0].Alive = source.Anchors[0].Targetable = false;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source.Combat.erase(source.Combat.begin());
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000);
    ASSERT_TRUE(work);
    EXPECT_EQ(work->Hits.size(), 1u);
    source.Anchors[1].Alive = source.Anchors[1].Targetable = false;
    source.Combat.clear();
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageRejectsDuplicateUnboundAndForeignNativeFacts)
{
    auto source = OpeningCombat();
    source.Combat[1] = source.Combat[0];
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    source.Combat[0].Guid += 1000;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    source.Anchors[0].Source.Spawn += 1;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    source.Content.ProfileVersion = 2;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageDoesNotRefreshOldFactsByRepublishingTheContainer)
{
    auto source = OpeningCombat();
    EXPECT_TRUE(BuildPveOpeningPackBaselineDamage(source, 1500));
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1501));
    source.SampledAt = 1400;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1501));
    source = OpeningCombat();
    source.Combat[0].SampledAt = 1001;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1001));
    source = OpeningCombat();
    source.Combat[0].SampledAt = source.Anchors[0].SampledAt = 400;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageLeavesMissingExcessiveOrMalformedStatsUnknown)
{
    auto source = OpeningCombat();
    source.Combat.clear();
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    source.Combat.push_back(source.Combat.front());
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    for (auto invalid :
         {0.0f, std::numeric_limits<float>::quiet_NaN(), static_cast<float>(std::numeric_limits<std::int32_t>::max())})
    {
        source.Combat[0].MaximumDamage[0] = invalid;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    }
    source = OpeningCombat();
    source.Combat[0].Offhand = true;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    source.Combat[0].MaximumDamage[1] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageValidatesHealthLevelAndSchoolWithoutClaimingFinalOutput)
{
    auto source = OpeningCombat();
    source.Combat[0].Health = 0;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source.Combat[0].Health = 5001;
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source = OpeningCombat();
    for (auto level : {0u, 256u})
    {
        source.Combat[0].Level = level;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    }
    source = OpeningCombat();
    for (auto school : {0u, 128u})
    {
        source.Combat[0].SchoolMask = school;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    }
}

TEST(PveOpeningPackGoalsTest, BaselineOpeningDamageAcceptsOnlyTheLivingGuardWhenTheOtherHasNativeRespawnProof)
{
    auto source = OpeningCombat();
    auto missing = source.Anchors.back();
    source.Anchors.pop_back();
    source.Combat.pop_back();
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000));
    source.Respawns.push_back({missing.Source, 1, 1000, 100, 110});
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000);
    ASSERT_TRUE(work);
    EXPECT_EQ(work->Hits.size(), 1u);
}

TEST(PveOpeningPackGoalsTest, TimedOpeningDamageUsesAnImmediateSwingAndTheExplicitInclusiveHorizon)
{
    auto source = OpeningCombat();
    source.Combat[0].NativeResetIntervalMs[0] = 2000;
    source.Combat[1].NativeResetIntervalMs[0] = 3000;
    for (auto horizon : {0u, 1u, 1999u, 2000u, 2001u, 5000u, 120000u})
    {
        auto work = BuildPveOpeningPackBaselineDamage(source, 1000, horizon);
        ASSERT_TRUE(work);
        ASSERT_EQ(work->Hits.size(), 2u);
        EXPECT_EQ(work->Hits[0].Hits, 1u + horizon / 2000u);
        EXPECT_EQ(work->Hits[1].Hits, 1u + horizon / 3000u);
        EXPECT_EQ(work->Hits[0].DamagePerHit, 121u);
        EXPECT_EQ(work->Hits[1].DamagePerHit, 121u);
    }
}

TEST(PveOpeningPackGoalsTest, TimedOpeningDamageSeparatesActiveOffhandCadenceAndDoesNotCreditInactiveWeapons)
{
    auto source = OpeningCombat();
    source.Combat[0].Offhand = true;
    source.Combat[0].MaximumDamage[1] = 49.5f;
    source.Combat[0].NativeResetIntervalMs = {2000, 1000};
    source.Combat[1].NativeResetIntervalMs[0] = 3000;
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000, 5000);
    ASSERT_TRUE(work);
    ASSERT_EQ(work->Hits.size(), 3u);
    EXPECT_EQ(work->Hits[0].Hits, 3u);
    EXPECT_EQ(work->Hits[1].Hits, 6u);
    EXPECT_EQ(work->Hits[2].Hits, 2u);
    EXPECT_EQ(work->Hits[1].DamagePerHit, 50u);
    EXPECT_FALSE(source.Combat[1].NativeResetIntervalMs[1]);
}

TEST(PveOpeningPackGoalsTest, TimedOpeningDamageRequiresKnownValidCadenceOnlyForPositiveHorizons)
{
    auto source = OpeningCombat();
    EXPECT_TRUE(BuildPveOpeningPackBaselineDamage(source, 1000));
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000, 1));
    for (auto& fact : source.Combat)
        fact.NativeResetIntervalMs[0] = 1;
    auto work = BuildPveOpeningPackBaselineDamage(source, 1000, 120000);
    ASSERT_TRUE(work);
    EXPECT_EQ(work->Hits[0].Hits, 120001u);
    EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000, 120001));
    for (auto reset : {0u, 2147483648u, std::numeric_limits<std::uint32_t>::max()})
    {
        source.Combat[0].NativeResetIntervalMs[0] = reset;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000, 5000));
        EXPECT_TRUE(BuildPveOpeningPackBaselineDamage(source, 1000, 0));
    }
}

TEST(PveOpeningPackGoalsTest, TimedOpeningDamageCannotReuseStaleUnboundOrCorpseCadence)
{
    for (auto horizon : {0u, 5000u})
    {
        auto source = OpeningCombat();
        for (auto& fact : source.Combat)
            fact.NativeResetIntervalMs[0] = 2000;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1501, horizon));
        source.Combat[0].Guid = 999999;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000, horizon));
        source = OpeningCombat();
        for (auto& fact : source.Combat)
            fact.NativeResetIntervalMs[0] = 2000;
        source.Anchors[0].Alive = source.Anchors[0].Targetable = false;
        EXPECT_FALSE(BuildPveOpeningPackBaselineDamage(source, 1000, horizon));
    }
}

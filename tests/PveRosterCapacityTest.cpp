/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveRaidAssignments.h"
#include "PveReadiness.h"

using namespace PlayerbotPve;

namespace
{
RosterCandidate Candidate(std::uint64_t guid, Role role)
{
    return {guid, false, false, 0, Readiness::Ready, {{0, role, {}, true, false, Readiness::Ready}}};
}
RoleRequirement Slot(std::uint16_t slot, Role role) { return {slot, role, {}, std::nullopt}; }
}  // namespace

TEST(PveRosterCapacityTest, ACompleteDungeonNeedsOneTankOneHealerAndThreeDifferentDamageActors)
{
    auto plan = PlanRoles({Candidate(1, Role::Tank), Candidate(2, Role::Healer), Candidate(3, Role::Damage),
                           Candidate(4, Role::Damage), Candidate(5, Role::Damage)},
                          {Slot(1, Role::Tank), Slot(2, Role::Healer), Slot(3, Role::Damage), Slot(4, Role::Damage),
                           Slot(5, Role::Damage)},
                          false, false);
    EXPECT_EQ(plan.State, Readiness::Ready);
    std::set<std::uint64_t> actors;
    for (auto const& assignment : plan.Assignments)
        actors.insert(assignment.Guid);
    EXPECT_EQ(actors.size(), 5u);
}

TEST(PveRosterCapacityTest, AHealerCannotAlsoFillThePriestControllerSlot)
{
    auto healer = Candidate(1, Role::Healer);
    healer.Loadouts.push_back(
        {1, Role::Controller, {{CapabilityKind::KnownSpell, 605}}, true, false, Readiness::Ready});
    auto controller = Slot(2, Role::Controller);
    controller.Required.insert({CapabilityKind::KnownSpell, 605});
    auto plan = PlanRoles({healer}, {Slot(1, Role::Healer), controller}, false, false);
    EXPECT_EQ(plan.State, Readiness::NotReady);
    EXPECT_EQ(plan.Reason, SupportReason::NoCapacity);
}

TEST(PveRosterCapacityTest, CapabilityMatchingKeepsTheOnlyControllerOutOfAnOrdinaryHealerSlot)
{
    auto controller = Candidate(1, Role::Healer);
    controller.Loadouts.push_back(
        {1, Role::Controller, {{CapabilityKind::KnownSpell, 605}}, true, false, Readiness::Ready});
    auto requirement = Slot(2, Role::Controller);
    requirement.Required.insert({CapabilityKind::KnownSpell, 605});
    auto plan = PlanRoles({controller, Candidate(2, Role::Healer)}, {Slot(1, Role::Healer), requirement}, false, false);
    ASSERT_EQ(plan.State, Readiness::Ready);
    EXPECT_EQ(plan.Assignments[0].Guid, 2u);
    EXPECT_EQ(plan.Assignments[1].Guid, 1u);
}

TEST(PveRosterCapacityTest, AnInactiveOffspecNeedsRealActivationBeforePullReadiness)
{
    auto actor = Candidate(1, Role::Damage);
    actor.Loadouts.push_back({1, Role::Healer, {}, false, true, Readiness::Ready});
    auto plan = PlanRoles({actor}, {Slot(1, Role::Healer)}, false, true);
    EXPECT_EQ(plan.State, Readiness::NotReady);
    ASSERT_EQ(plan.Assignments.size(), 1u);
    EXPECT_TRUE(plan.Assignments[0].NeedsActivation);
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Healer)}, false, false).State, Readiness::NotReady);
}

TEST(PveRosterCapacityTest, AHumanOffspecIsNotActivatedByTheRosterSolver)
{
    auto actor = Candidate(1, Role::Damage);
    actor.Human = true;
    actor.ReadyConfirmed = true;
    actor.Loadouts.push_back({1, Role::Healer, {}, false, true, Readiness::Ready});
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Healer)}, true, true).State, Readiness::NotReady);
}

TEST(PveRosterCapacityTest, UnknownGearAndUnansweredHumanReadyChecksNeverBecomeReady)
{
    auto actor = Candidate(1, Role::Tank);
    actor.Loadouts[0].Gear = Readiness::Unknown;
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Tank)}, false, false).State, Readiness::Unknown);
    actor.Loadouts[0].Gear = Readiness::Ready;
    actor.Human = true;
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Tank)}, true, false).State, Readiness::Unknown);
    actor.ReadyConfirmed = true;
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Tank)}, true, false).State, Readiness::Ready);
}

TEST(PveRosterCapacityTest, AProviderInTheWrongSubgroupDoesNotFillTheTideRequirement)
{
    auto actor = Candidate(1, Role::Healer);
    actor.Subgroup = 2;
    actor.Loadouts[0].Capabilities.insert(
        {CapabilityKind::SupportAbility, static_cast<std::uint32_t>(AbilityFamily::ManaTide)});
    auto requirement = Slot(1, Role::Healer);
    requirement.Subgroup = 1;
    requirement.Required = actor.Loadouts[0].Capabilities;
    EXPECT_EQ(PlanRoles({actor}, {requirement}, false, false).State, Readiness::NotReady);
}

TEST(PveRosterCapacityTest, DuplicateActorRowsCannotCreateExtraRaidMembers)
{
    auto actor = Candidate(1, Role::Healer);
    auto result = PlanRoles({actor, actor}, {Slot(1, Role::Healer), Slot(2, Role::Healer)}, false, false);
    EXPECT_EQ(result.Reason, SupportReason::InvalidIdentity);
}

TEST(PveRosterCapacityTest, AnInactiveLoadoutDoesNotHideMissingReagentsOrGear)
{
    auto actor = Candidate(1, Role::Healer);
    actor.Observation = Readiness::NotReady;
    EXPECT_EQ(PlanRoles({actor}, {Slot(1, Role::Healer)}, false, true).State, Readiness::NotReady);
}

namespace
{
std::vector<RosterCandidate> RaidMembers(unsigned size, unsigned tanks, unsigned healers)
{
    std::vector<RosterCandidate> roster;
    for (unsigned i = 0; i < size; ++i)
        roster.push_back(Candidate(i + 1, i < tanks ? Role::Tank : i < tanks + healers ? Role::Healer : Role::Damage));
    return roster;
}
}  // namespace

TEST(PveRosterCapacityTest, EveryRaidScheduleUsesUniqueNativeSelectorsAndDistinctActorsForBothSizes)
{
    std::set<std::pair<std::uint32_t, std::string_view>> keys;
    std::set<std::uint32_t> raids;
    for (auto const& row : RaidRoles)
    {
        ASSERT_TRUE(keys.emplace(row.Map, row.Selector).second);
        raids.insert(row.Map);
        for (auto difficulty : {0u, 1u, 2u, 3u})
        {
            bool large = difficulty % 2;
            auto size = large ? 25u : 10u;
            auto counts = large ? row.TwentyFive : row.Ten;
            auto roster = RaidMembers(size, counts.Tanks, counts.Healers);
            for (auto& actor : roster)
                actor.Loadouts.front().Capabilities.insert({CapabilityKind::KnownSpell, 605});
            auto plan = PlanRaidEncounterRoles(row.Map, 1, difficulty, row.Selector, roster);
            auto const* profile = FindPveContentProfile(row.Map);
            ASSERT_TRUE(profile);
            if (!(profile->DifficultyMask & (1u << difficulty)))
            {
                EXPECT_TRUE(plan.Composition.Assignments.empty());
                continue;
            }
            ASSERT_EQ(plan.Composition.State, Readiness::Ready) << row.Selector;
            std::set<std::uint64_t> actors;
            for (auto const& assignment : plan.Composition.Assignments)
                actors.insert(assignment.Guid);
            EXPECT_EQ(actors.size(), size);
        }
    }
    EXPECT_EQ(raids.size(), 9u);
    EXPECT_EQ(keys.size(), 63u);
}

TEST(PveRosterCapacityTest, RazuviousCannotSpendHealersTwiceOnMindControl)
{
    auto roster = RaidMembers(25, 2, 6);
    for (auto index : {2, 3, 8})
        roster[index].Loadouts.front().Capabilities.insert({CapabilityKind::KnownSpell, 605});
    auto plan = [&] { return PlanRaidEncounterRoles(533, 1, 1, "BOSS_RAZUVIOUS", roster); };
    EXPECT_EQ(plan().Composition.State, Readiness::NotReady);
    roster[9].Loadouts.front().Capabilities.insert({CapabilityKind::KnownSpell, 605});
    auto result = plan();
    ASSERT_EQ(result.Controllers.size(), 2u);
    for (auto guid : result.Controllers)
        EXPECT_TRUE(guid == 9 || guid == 10);
    roster[9].Human = true;
    EXPECT_EQ(plan().Composition.State, Readiness::Unknown);
}

TEST(PveRosterCapacityTest, CouncilAndDreamwalkerRequireDifferentActualLoadouts)
{
    auto roster = RaidMembers(10, 3, 3);
    auto plan = [&] { return PlanRaidEncounterRoles(631, 1, 2, "DATA_VALITHRIA_DREAMWALKER", roster); };
    EXPECT_EQ(PlanRaidEncounterRoles(631, 1, 2, "DATA_BLOOD_PRINCE_COUNCIL", roster).Composition.State,
              Readiness::Ready);
    EXPECT_EQ(plan().Composition.State, Readiness::NotReady);
    roster[2].Loadouts.push_back({1, Role::Healer, {}, false, true, Readiness::Ready});
    EXPECT_EQ(plan().Composition.Reason, SupportReason::NativeUnavailable);
    roster[2].Loadouts.front().Active = false;
    roster[2].Loadouts.back().Active = true;
    auto ready = plan();
    ASSERT_EQ(ready.PortalHealers.size(), 2u);
    ASSERT_EQ(ready.OutsideHealers.size(), 2u);
    std::set<std::uint64_t> healers(ready.PortalHealers.begin(), ready.PortalHealers.end());
    healers.insert(ready.OutsideHealers.begin(), ready.OutsideHealers.end());
    EXPECT_EQ(healers.size(), 4u);
}

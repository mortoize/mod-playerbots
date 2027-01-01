/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "ItemTemplate.h"
#include "LFG.h"
#include "Player.h"
#include "PveCandidateDiscovery.h"
#include "PveFormationPlanner.h"
#include "PveOnyxiaWorkload.h"
#include "PveRaidAssignments.h"
#include "SharedDefines.h"

using namespace PlayerbotPve;

namespace
{
void SupplyRandomCohortSource(PveFormationRequest& request, std::span<PveFormationCandidate const> candidates)
{
    ASSERT_TRUE(request.Random);
    request.Random->Cohort.clear();
    for (auto const& candidate : candidates)
    {
        auto const& actor = candidate.Actor;
        // Explicit test assessment source. This helper does not measure native capacity.
        request.Random->Cohort.push_back({actor.Ticket, actor.CandidateRole, actor.AiControlEpoch, actor.AiSpatialEpoch,
                                          actor.ActiveSpec, actor.Authority, actor.ControlAuthority});
    }
}

PveFormationRequest Request(std::size_t count = 5)
{
    PveFormationRequest request;
    request.ProfileId = request.Map = count == 5 ? 574 : 631;
    request.ProfileVersion = 1;
    request.Profile = count == 5 ? "utgarde-keep-normal" : "icc-normal";
    request.Content = Readiness::Ready;
    request.Raid = count != 5;
    request.Difficulty = count == 25 ? 1 : 0;
    for (std::size_t index = 0; index < count; ++index)
    {
        auto tanks = count == 5 ? 1u : 2u;
        auto healers = count == 5 ? 1u : count == 10 ? 3u : 6u;
        auto role = index < tanks ? Role::Tank : index < tanks + healers ? Role::Healer : Role::Damage;
        request.Roles.push_back({static_cast<std::uint16_t>(index + 1), role, {}, std::nullopt});
    }
    return request;
}

std::vector<PveFormationCandidate> Candidates(PveFormationRequest const& request)
{
    std::vector<PveFormationCandidate> result;
    for (auto const& role : request.Roles)
    {
        PveFormationCandidate candidate;
        auto& actor = candidate.Actor;
        actor.Ticket = {{role.Slot, 3, 5, false}, {request.ProfileId, 1, {}, {}}, 7, 9, 1000};
        actor.CandidateRole = role.AssignedRole;
        actor.Class = role.AssignedRole == Role::Tank     ? CLASS_WARRIOR
                      : role.AssignedRole == Role::Healer ? CLASS_PRIEST
                                                          : CLASS_MAGE;
        if (role.AssignedRole == Role::Tank)
        {
            // Supplied structural facts only; the native item fixture separately checks real equipment.
            auto& shield = actor.Equipment[EQUIPMENT_SLOT_OFFHAND];
            shield.Guid = 1000 + role.Slot;
            shield.Entry = 1203;
            shield.Class = ITEM_CLASS_ARMOR;
            shield.Subclass = ITEM_SUBCLASS_ARMOR_SHIELD;
            shield.InventoryType = INVTYPE_SHIELD;
            shield.Durability = shield.MaximumDurability = 50;
            shield.TemplateKnown = true;
            shield.NativeUseError = EQUIP_ERR_OK;
        }
        // Supplied current engine observations; role classification remains independent before grouping.
        actor.CombatStrategyData = Readiness::Ready;
        actor.CombatStrategies = {role.AssignedRole == Role::Tank     ? "tank assist"
                                  : role.AssignedRole == Role::Healer ? "disc"
                                                                      : "fire"};
        actor.ActiveSpec = role.Slot % 2;
        actor.AiControlEpoch = 11;
        actor.AiSpatialEpoch = 13;
        actor.Alive = true;
        actor.TalentData = Readiness::Ready;
        actor.ActiveTalentPoints = 71;
        actor.Authority = std::make_shared<std::atomic<bool>>(true);
        actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        candidate.Capacity = Readiness::Ready;  // Supplied profile assessment, not inferred from item level.
        result.push_back(std::move(candidate));
    }
    return result;
}
}  // namespace

TEST(PveFormationPlannerTest, DungeonSelectionCreatesAnUnownedOneOneThreeTemplateFromCurrentNativeBuilds)
{
    auto request = Request();
    auto candidates = Candidates(request);
    std::reverse(candidates.begin(), candidates.end());
    auto plan = PlanPveFormation(request, candidates, 1000);
    ASSERT_TRUE(plan.Proposal);
    auto const& proposal = *plan.Proposal;
    EXPECT_EQ(plan.Composition.State, Readiness::Ready);
    EXPECT_EQ(proposal.LeaderGuid, 1u);
    EXPECT_FALSE(proposal.Reservation.Run.Control.IsValid());
    EXPECT_FALSE(proposal.CreateOperation.IsValid());
    EXPECT_FALSE(proposal.Policy);
    EXPECT_TRUE(proposal.FormationBindings.empty());
    ASSERT_EQ(proposal.Reservation.Participants.size(), 5u);
    for (std::size_t index = 0; index < 5; ++index)
    {
        auto const& member = proposal.Reservation.Participants[index];
        EXPECT_GE(member.Guid, 1u);
        EXPECT_LE(member.Guid, 5u);
        EXPECT_EQ(member.SessionEpoch, 3u);
        EXPECT_EQ(member.AiEpoch, 5u);
        EXPECT_EQ(member.ControlEpoch, 11u);
        EXPECT_EQ(member.Generation, 0u);
        EXPECT_EQ(member.Subgroup, 0u);
        EXPECT_EQ(proposal.Composition.Assignments[index].Loadout, member.Guid % 2);
    }
}

TEST(PveFormationPlannerTest, TenAndTwentyFiveMemberRaidsUseDistinctActorsAndAtMostFivePerSubgroup)
{
    for (auto count : {10u, 25u})
    {
        auto request = Request(count);
        request.Roles[0].Subgroup = 1;
        request.Roles[2].Subgroup = 1;
        auto plan = PlanPveFormation(request, Candidates(request), 1000);
        ASSERT_TRUE(plan.Proposal);
        std::set<std::uint64_t> actors;
        std::array<unsigned, 5> groups{};
        for (auto const& member : plan.Proposal->Reservation.Participants)
        {
            EXPECT_TRUE(actors.insert(member.Guid).second);
            EXPECT_LE(++groups[member.Subgroup], 5u);
            auto assignment = std::find_if(plan.Composition.Assignments.begin(), plan.Composition.Assignments.end(),
                                           [&](auto const& value) { return value.Guid == member.Guid; });
            ASSERT_NE(assignment, plan.Composition.Assignments.end());
            if (assignment->Slot == 1 || assignment->Slot == 3)
                EXPECT_EQ(member.Subgroup, 1u);
        }
        EXPECT_EQ(actors.size(), count);
    }
}

TEST(PveFormationPlannerTest, ARequiredKnownSpellSelectsARealProviderWithoutDuplicatingActors)
{
    auto request = Request(25);
    request.Roles[2].Required.insert({CapabilityKind::KnownSpell, 605});
    auto candidates = Candidates(request);
    candidates[3].Actor.Spells.push_back({AbilityFamily::Unknown, 605, 605, Readiness::Ready});
    auto plan = PlanPveFormation(request, candidates, 1000);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_EQ(plan.Composition.Assignments[2].Guid, 4u);
    EXPECT_EQ(std::count_if(plan.Composition.Assignments.begin(), plan.Composition.Assignments.end(),
                            [](auto const& value) { return value.Guid == 4; }),
              1);
    candidates[3].Actor.Spells[0].Knowledge = Readiness::Unknown;
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, MissingMeasuredCapacityRemainsUnknownDespiteKnownTalentsAndStatistics)
{
    auto request = Request();
    auto candidates = Candidates(request);
    candidates[0].Capacity = Readiness::Unknown;
    auto plan = PlanPveFormation(request, candidates, 1000);
    EXPECT_FALSE(plan.Proposal);
    EXPECT_EQ(plan.Composition.State, Readiness::Unknown);
    candidates[0].Capacity = Readiness::NotReady;
    EXPECT_EQ(PlanPveFormation(request, candidates, 1000).Composition.State, Readiness::NotReady);
}

TEST(PveFormationPlannerTest, StaleAndFutureSamplesCannotSupplyARequiredRole)
{
    auto request = Request();
    auto candidates = Candidates(request);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 999).Proposal);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 2501).Proposal);
    candidates[0].Actor.Ticket.Sequence = 0;
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RevokedSpatialOrControlAuthorityCannotSupplyARequiredRole)
{
    for (bool control : {false, true})
    {
        auto request = Request();
        auto candidates = Candidates(request);
        auto& actor = candidates[0].Actor;
        auto source = std::make_shared<std::atomic<bool>>(true);
        (control ? actor.ControlAuthority : actor.Authority) = source;
        source->store(false);
        EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
    }
}

TEST(PveFormationPlannerTest, HumanControlledGroupedDeadAndNativeBlockedActorsAreExcluded)
{
    auto request = Request();
    for (int kind = 0; kind < 8; ++kind)
    {
        auto candidates = Candidates(request);
        auto& actor = candidates[0].Actor;
        switch (kind)
        {
            case 0:
                actor.Ticket.Actor.Human = true;
                actor.Ticket.Actor.AiEpoch = 0;
                break;
            case 1:
                actor.ControllerGuid = 99;
                break;
            case 2:
                actor.GroupGuid = 99;
                break;
            case 3:
                actor.Alive = false;
                break;
            case 4:
                actor.NativeBlocked = true;
                break;
            case 5:
                actor.VehicleGuid = 99;
                break;
            case 6:
                actor.InCombat = true;
                break;
            case 7:
                actor.Paused = true;
                break;
        }
        EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal) << kind;
    }
}

TEST(PveFormationPlannerTest, AValidReplacementCanFillAStaleTankButCannotDuplicateTheHealer)
{
    auto request = Request();
    auto candidates = Candidates(request);
    auto replacement = candidates[0];
    replacement.Actor.Ticket.Actor.Guid = 9;
    candidates[0].Actor.Ticket.SampledAt = 999;
    candidates.push_back(replacement);
    auto plan = PlanPveFormation(request, candidates, 2500);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_EQ(plan.Proposal->LeaderGuid, 9u);
    candidates.erase(candidates.begin() + 1);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 2500).Proposal);
}

TEST(PveFormationPlannerTest, DuplicateGuidWithDifferentLifetimesRejectsTheWholeObservationBatch)
{
    auto request = Request();
    auto candidates = Candidates(request);
    auto duplicate = candidates[0];
    ++duplicate.Actor.Ticket.Actor.SessionEpoch;
    candidates.push_back(duplicate);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, UnknownContentAndUnsupportedMechanicCapabilitiesNeverBecomeReady)
{
    auto request = Request();
    request.Content = Readiness::Unknown;
    EXPECT_FALSE(PlanPveFormation(request, Candidates(request), 1000).Proposal);
    request.Content = Readiness::Ready;
    request.Roles[0].Required.insert({CapabilityKind::Vehicle, 7});
    EXPECT_FALSE(PlanPveFormation(request, Candidates(request), 1000).Proposal);
}

TEST(PveFormationPlannerTest, IncompleteRandomCoverageCannotBeNarrowedIntoAnAcceptedProposal)
{
    auto request = Request();
    request.Map = 0;
    request.ProfileId = lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
    request.Random = PveRdfPlan{
        {lfg::RANDOM_DUNGEON_NORMAL_WOTLK, 0, {{136, 574, 1, 0, Readiness::Ready}, {137, 576, 1, 0, Readiness::Ready}}},
        {{574, 1, 0, Readiness::Ready}}};
    auto candidates = Candidates(request);
    SupplyRandomCohortSource(request, candidates);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
    request.Random->Coverage.push_back({576, 1, 0, Readiness::Ready});
    auto plan = PlanPveFormation(request, candidates, 1000);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_EQ(plan.Proposal->Random->Category, request.Random->Category);
    EXPECT_EQ(plan.Proposal->Reservation.Run.Map, 0u);
}

TEST(PveFormationPlannerTest, InvalidCountsSubgroupOverflowAndUnboundedCandidateInputsAreRejected)
{
    auto request = Request(25);
    auto candidates = Candidates(request);
    for (auto& role : request.Roles)
        role.Subgroup = 0;
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
    request = Request();
    candidates = Candidates(request);
    candidates.resize(129);
    EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal);
    request.Roles.pop_back();
    EXPECT_FALSE(PlanPveFormation(request, {}, 1000).Proposal);
}

TEST(PveFormationPlannerTest, DiscoveryWaitsForOwnerPublicationAndDoesNotInventCapacity)
{
    PveReadinessStore store;
    auto request = Request();
    auto supplied = Candidates(request);
    std::vector<PveActorIdentity> actors;
    for (auto const& candidate : supplied)
        actors.push_back(candidate.Actor.Ticket.Actor);
    PveReadinessQuery query{request.ProfileId, request.ProfileVersion, {}, {}};
    auto waiting = DiscoverPveFormationCandidates(store, query, actors, 1000);
    ASSERT_TRUE(waiting.Valid);
    EXPECT_EQ(waiting.Pending, 5u);
    EXPECT_TRUE(waiting.Candidates.empty());
    for (auto& candidate : supplied)
    {
        auto ticket = store.Begin(candidate.Actor.Ticket.Actor, 1000);
        ASSERT_TRUE(ticket);
        candidate.Actor.Ticket = *ticket;
        candidate.Actor.FormationAvailability = Readiness::Ready;
        ASSERT_TRUE(store.Publish(candidate.Actor, 1000));
    }
    auto observed = DiscoverPveFormationCandidates(store, query, actors, 1001);
    ASSERT_TRUE(observed.Valid);
    ASSERT_EQ(observed.Candidates.size(), 5u);
    EXPECT_EQ(observed.Pending, 0u);
    auto plan = PlanPveFormation(request, observed.Candidates, 1001);
    EXPECT_FALSE(plan.Proposal);
    EXPECT_EQ(plan.Composition.State, Readiness::Unknown);
}

TEST(PveFormationPlannerTest, DiscoveryValidatesAllIdentitiesBeforeIssuingAnyRequest)
{
    PveReadinessStore store;
    PveReadinessQuery query{574, 1, {}, {}};
    std::vector<PveActorIdentity> actors{{1, 2, 3, false}, {1, 2, 4, false}};
    EXPECT_FALSE(DiscoverPveFormationCandidates(store, query, actors, 1000).Valid);
    EXPECT_FALSE(store.HasRequests());
    actors[1] = {2, 3, 0, true};
    EXPECT_FALSE(DiscoverPveFormationCandidates(store, query, actors, 1000).Valid);
    EXPECT_FALSE(store.HasRequests());
    actors.clear();
    for (std::size_t index = 1; index <= 129; ++index)
        actors.push_back({index, 2, 3, false});
    EXPECT_FALSE(DiscoverPveFormationCandidates(store, query, actors, 1000).Valid);
    EXPECT_FALSE(store.HasRequests());
}

TEST(PveFormationPlannerTest, DiscoveryKeepsOwnerQueriesAndRejectsBusyStaleOrRevokedObservations)
{
    PveReadinessStore store;
    PveReadinessQuery query{574, 1, {}, {}};
    auto supplied = Candidates(Request());
    auto actor = supplied.front().Actor.Ticket.Actor;
    std::array actors{actor};
    auto ownerQuery = query;
    ownerQuery.Items = {17030};
    auto owner = store.Request(actor, ownerQuery, 1000);
    auto blocked = DiscoverPveFormationCandidates(store, query, actors, 1000);
    EXPECT_EQ(blocked.Unavailable, 1u);
    EXPECT_EQ(store.Request(actor, ownerQuery, 1000), owner);
    store.Clear();
    ASSERT_NE(store.RequestDiscovery(actor, query, 1000), 0u);
    auto ticket = store.Begin(actor, 1000);
    ASSERT_TRUE(ticket);
    auto sample = supplied.front().Actor;
    sample.Ticket = *ticket;
    sample.FormationAvailability = Readiness::NotReady;
    ASSERT_TRUE(store.Publish(sample, 1000));
    EXPECT_TRUE(DiscoverPveFormationCandidates(store, query, actors, 1001).Candidates.empty());
    EXPECT_EQ(DiscoverPveFormationCandidates(store, query, actors, 1001).Unavailable, 1u);
    EXPECT_EQ(DiscoverPveFormationCandidates(store, query, actors, 2501).Pending, 1u);
    auto next = store.Begin(actor, 2501);
    ASSERT_TRUE(next);
    sample.Ticket = *next;
    sample.FormationAvailability = Readiness::Ready;
    auto control = std::make_shared<std::atomic<bool>>(true);
    sample.ControlAuthority = control;
    ASSERT_TRUE(store.Publish(sample, 2501));
    control->store(false, std::memory_order_release);
    EXPECT_TRUE(DiscoverPveFormationCandidates(store, query, actors, 2502).Candidates.empty());
}

TEST(PveFormationPlannerTest, AClaimedCapacityCannotHideAMissingShieldForWarriorOrPaladinTanks)
{
    auto request = Request();
    for (auto playerClass : {CLASS_WARRIOR, CLASS_PALADIN})
    {
        auto candidates = Candidates(request);
        candidates.front().Actor.Class = playerClass;
        candidates.front().Actor.Equipment[EQUIPMENT_SLOT_OFFHAND] = {};
        EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal) << unsigned(playerClass);
    }
}

TEST(PveFormationPlannerTest, DiscoveryRejectsKnownShieldlessTankWithoutPromotingOtherCapacity)
{
    PveReadinessStore store;
    auto supplied = Candidates(Request()).front().Actor;
    supplied.Class = CLASS_WARRIOR;
    supplied.Equipment[EQUIPMENT_SLOT_OFFHAND] = {};
    supplied.FormationAvailability = Readiness::Ready;
    auto actor = supplied.Ticket.Actor;
    std::array actors{actor};
    PveReadinessQuery query{574, 1, {}, {}};
    ASSERT_NE(store.RequestDiscovery(actor, query, 1000), 0u);
    auto ticket = store.Begin(actor, 1000);
    ASSERT_TRUE(ticket);
    supplied.Ticket = *ticket;
    ASSERT_TRUE(store.Publish(supplied, 1000));
    auto batch = DiscoverPveFormationCandidates(store, query, actors, 1001);
    ASSERT_TRUE(batch.Valid);
    EXPECT_TRUE(batch.Candidates.empty());
    EXPECT_EQ(batch.Unavailable, 1u);
}

TEST(PveFormationPlannerTest, NativeEquipmentConstraintsRejectKnownBrokenUnusableAndWrongShieldKinds)
{
    auto base = Candidates(Request()).front().Actor;
    ASSERT_EQ(EvaluatePveRoleEquipmentConstraints(base, Role::Tank), Readiness::Ready);
    for (unsigned kind = 0; kind < 4; ++kind)
    {
        auto actor = base;
        auto& shield = actor.Equipment[EQUIPMENT_SLOT_OFFHAND];
        if (kind == 0)
            shield.Durability = 0;
        if (kind == 1)
            shield.NativeUseError = EQUIP_ERR_NO_REQUIRED_PROFICIENCY;
        if (kind == 2)
            shield.InventoryType = INVTYPE_HOLDABLE;
        if (kind == 3)
            shield.Subclass = ITEM_SUBCLASS_ARMOR_CLOTH;
        EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(actor, Role::Tank), Readiness::NotReady) << kind;
    }
}

TEST(PveFormationPlannerTest, UnknownEquipmentFactsCannotBecomeReadyFromAHighItemLevel)
{
    auto base = Candidates(Request()).front().Actor;
    for (unsigned kind = 0; kind < 5; ++kind)
    {
        auto actor = base;
        auto& shield = actor.Equipment[EQUIPMENT_SLOT_OFFHAND];
        shield.ItemLevel = 999;
        if (kind == 0)
            shield.TemplateKnown = false;
        if (kind == 1)
            shield.NativeUseError.reset();
        if (kind == 2)
            shield.Guid = 0;
        if (kind == 3)
            shield.Durability = shield.MaximumDurability + 1;
        if (kind == 4)
            actor.Class = 0;
        EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(actor, Role::Tank), Readiness::Unknown) << kind;
    }
}

TEST(PveFormationPlannerTest, ShieldRequirementDoesNotSpreadToOtherTankClassesOrNonTankLoadouts)
{
    for (auto playerClass : {CLASS_DEATH_KNIGHT, CLASS_DRUID, CLASS_PALADIN, CLASS_WARRIOR})
    {
        PveReadinessSnapshot actor;
        actor.Class = playerClass;
        auto role = playerClass == CLASS_DEATH_KNIGHT || playerClass == CLASS_DRUID ? Role::Tank : Role::Healer;
        EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(actor, role), Readiness::Ready);
    }
}

TEST(PveFormationPlannerTest, ValidStructuralShieldDiscoveryStillLeavesPerformanceCapacityUnknown)
{
    PveReadinessStore store;
    auto sample = Candidates(Request()).front().Actor;
    sample.FormationAvailability = Readiness::Ready;
    std::array actors{sample.Ticket.Actor};
    PveReadinessQuery query{574, 1, {}, {}};
    ASSERT_NE(store.RequestDiscovery(actors.front(), query, 1000), 0u);
    auto ticket = store.Begin(actors.front(), 1000);
    ASSERT_TRUE(ticket);
    sample.Ticket = *ticket;
    ASSERT_TRUE(store.Publish(sample, 1000));
    auto batch = DiscoverPveFormationCandidates(store, query, actors, 1001);
    ASSERT_EQ(batch.Candidates.size(), 1u);
    EXPECT_EQ(batch.Candidates.front().Capacity, Readiness::Unknown);
}

TEST(PveFormationPlannerTest, SuppliedCapacityCannotHidePassiveAbsentOrMalformedCombatBehavior)
{
    auto request = Request();
    ASSERT_TRUE(PlanPveFormation(request, Candidates(request), 1000).Proposal);
    for (unsigned kind = 0; kind < 8; ++kind)
    {
        auto candidates = Candidates(request);
        auto& actor = candidates[1].Actor;
        if (kind == 0)
            actor.CombatStrategies = {"disc", "passive"};
        if (kind == 1)
            actor.CombatStrategyData = Readiness::Unknown;
        if (kind == 2)
            actor.CombatStrategies.clear();
        if (kind == 3)
            for (unsigned index = 0; index < 65; ++index)
                actor.CombatStrategies.push_back("extra" + std::to_string(index));
        if (kind == 4)
            actor.CombatStrategies = {std::string(129, 'x')};
        if (kind == 5)
            actor.CombatStrategies = {"disc\npassive"};
        if (kind == 6)
            actor.CombatStrategies = {"disc", "disc"};
        if (kind == 7)
            actor.CombatStrategies = {"passive", "disc"};
        EXPECT_FALSE(PlanPveFormation(request, candidates, 1000).Proposal) << kind;
    }
}

TEST(PveFormationPlannerTest, DiscoveryDoesNotOfferPassiveEmptyOrUnobservedCombatEngines)
{
    for (unsigned kind = 0; kind < 3; ++kind)
    {
        PveReadinessStore store;
        auto sample = Candidates(Request()).front().Actor;
        sample.FormationAvailability = Readiness::Ready;
        if (kind == 0)
            sample.CombatStrategies = {"passive", "tank assist"};
        if (kind == 1)
            sample.CombatStrategies.clear();
        if (kind == 2)
            sample.CombatStrategyData = Readiness::Unknown;
        std::array actors{sample.Ticket.Actor};
        PveReadinessQuery query{574, 1, {}, {}};
        ASSERT_NE(store.RequestDiscovery(actors.front(), query, 1000), 0u);
        auto ticket = store.Begin(actors.front(), 1000);
        ASSERT_TRUE(ticket);
        sample.Ticket = *ticket;
        ASSERT_TRUE(store.Publish(sample, 1000));
        auto batch = DiscoverPveFormationCandidates(store, query, actors, 1001);
        ASSERT_TRUE(batch.Valid);
        EXPECT_TRUE(batch.Candidates.empty()) << kind;
        if (kind == 2)
            EXPECT_EQ(batch.Pending, 1u);
        else
            EXPECT_EQ(batch.Unavailable, 1u);
    }
}

namespace
{
PveRandomCategory RandomFormationCategory(bool heroic = false)
{
    auto difficulty = static_cast<std::uint8_t>(heroic ? 1 : 0);
    return {heroic ? lfg::RANDOM_DUNGEON_HEROIC_WOTLK : lfg::RANDOM_DUNGEON_NORMAL_WOTLK,
            difficulty,
            {{136, 574, 1, difficulty, Readiness::Ready}, {137, 576, 1, difficulty, Readiness::Ready}}};
}

std::vector<PveRandomMapReadiness> SuppliedRandomCohort(PveRandomCategory const& category)
{
    return {{574, 1, category.Difficulty, Readiness::Ready}, {576, 1, category.Difficulty, Readiness::Ready}};
}
}  // namespace

TEST(PveFormationPlannerTest, RandomTemplatesNeverInventExactCohortReadiness)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        EXPECT_EQ(request->Content, Readiness::Ready);
        EXPECT_EQ(request->Map, 0u);
        EXPECT_FALSE(request->Raid);
        ASSERT_TRUE(request->Random);
        ASSERT_EQ(request->Random->Coverage.size(), 2u);
        EXPECT_EQ(EvaluatePveRandomCoverage(request->Random->Category, request->Random->Coverage), Readiness::Unknown);
        // Even explicitly supplied individual capacity cannot replace the missing exact-cohort plans.
        auto plan = PlanPveFormation(*request, Candidates(*request), 1000);
        EXPECT_FALSE(plan.Proposal);
        EXPECT_EQ(plan.Composition.State, Readiness::Unknown);
    }
}

TEST(PveFormationPlannerTest, CompleteSuppliedRandomInputsBuildOnlyAnUnownedOneOneThreeProposal)
{
    for (bool heroic : {false, true})
    {
        auto category = RandomFormationCategory(heroic);
        auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
        ASSERT_TRUE(request);
        auto candidates = Candidates(*request);
        SupplyRandomCohortSource(*request, candidates);
        auto plan = PlanPveFormation(*request, candidates, 1000);
        ASSERT_TRUE(plan.Proposal);
        EXPECT_EQ(plan.Proposal->ProfileId, category.CategoryId);
        EXPECT_EQ(plan.Proposal->Reservation.Run.Difficulty, category.Difficulty);
        EXPECT_EQ(plan.Proposal->Reservation.Run.Map, 0u);
        EXPECT_FALSE(plan.Proposal->Reservation.Run.Control.IsValid());
        EXPECT_FALSE(plan.Proposal->Policy);
        EXPECT_EQ(std::count_if(request->Roles.begin(), request->Roles.end(),
                                [](auto const& role) { return role.AssignedRole == Role::Tank; }),
                  1);
        EXPECT_EQ(std::count_if(request->Roles.begin(), request->Roles.end(),
                                [](auto const& role) { return role.AssignedRole == Role::Healer; }),
                  1);
        EXPECT_EQ(std::count_if(request->Roles.begin(), request->Roles.end(),
                                [](auto const& role) { return role.AssignedRole == Role::Damage; }),
                  3);
    }
}

TEST(PveFormationPlannerTest, RandomTemplatesRejectUnrelatedOrMismatchedCoverageWithoutNarrowingTheCategory)
{
    auto category = RandomFormationCategory();
    auto partial = SuppliedRandomCohort(category);
    partial.pop_back();
    auto request = BuildPveRandomFormationRequest(category, partial);
    ASSERT_TRUE(request);
    ASSERT_EQ(request->Random->Category.Slots.size(), 2u);
    EXPECT_FALSE(PlanPveFormation(*request, Candidates(*request), 1000).Proposal);
    for (int kind = 0; kind < 4; ++kind)
    {
        auto coverage = SuppliedRandomCohort(category);
        if (kind == 0)
            coverage.front().MapId = 631;
        else if (kind == 1)
            ++coverage.front().ProfileVersion;
        else if (kind == 2)
            coverage.front().Difficulty = 1;
        else
            coverage.back() = coverage.front();
        EXPECT_FALSE(BuildPveRandomFormationRequest(category, coverage)) << kind;
    }
}

TEST(PveFormationPlannerTest, RandomTemplatesRejectMalformedOrNonWrathNativeCategoryShapes)
{
    for (int kind = 0; kind < 8; ++kind)
    {
        auto category = RandomFormationCategory();
        switch (kind)
        {
            case 0:
                category.CategoryId = 260;
                break;
            case 1:
                category.Difficulty = 1;
                break;
            case 2:
                category.Slots.clear();
                break;
            case 3:
                category.Slots.front().DungeonId = 0;
                break;
            case 4:
                category.Slots.back().DungeonId = category.Slots.front().DungeonId;
                break;
            case 5:
                category.Slots.front().MapId = 0;
                break;
            case 6:
                category.Slots.front().Difficulty = 1;
                break;
            case 7:
                category.Slots.back().MapId = category.Slots.front().MapId;
                ++category.Slots.back().ProfileVersion;
                break;
        }
        EXPECT_FALSE(BuildPveRandomFormationRequest(category)) << kind;
    }
    auto oversized = RandomFormationCategory();
    oversized.Slots.resize(65);
    EXPECT_FALSE(BuildPveRandomFormationRequest(oversized));
}

TEST(PveFormationPlannerTest, RandomTemplatesRetainBlockedOrUnknownContentDespiteSuppliedCapacityAndCoverage)
{
    for (auto state : {Readiness::Unknown, Readiness::NotReady})
    {
        auto category = RandomFormationCategory();
        category.Slots.front().Content = state;
        auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
        ASSERT_TRUE(request);
        EXPECT_EQ(request->Content, state);
        EXPECT_FALSE(PlanPveFormation(*request, Candidates(*request), 1000).Proposal);
    }
    auto unsupported = RandomFormationCategory();
    unsupported.Slots.front().ProfileVersion = 0;
    auto request = BuildPveRandomFormationRequest(unsupported);
    ASSERT_TRUE(request);
    EXPECT_EQ(request->Content, Readiness::NotReady);
    EXPECT_FALSE(PlanPveFormation(*request, Candidates(*request), 1000).Proposal);
}

TEST(PveFormationPlannerTest, RandomTemplatesRetainCapacityAndFreshnessGatesAfterCompleteSuppliedCoverage)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    SupplyRandomCohortSource(*request, candidates);
    candidates.front().Capacity = Readiness::Unknown;
    EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
    candidates.front().Capacity = Readiness::Ready;
    candidates.front().Actor.Ticket.SampledAt = 999;
    EXPECT_FALSE(PlanPveFormation(*request, candidates, 2500).Proposal);
    candidates.front().Actor.Ticket.SampledAt = 1000;
    auto authority = std::make_shared<std::atomic<bool>>(true);
    candidates.front().Actor.Authority = authority;
    authority->store(false);
    EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RandomMapReadyFlagsAloneCannotEstablishTheSelectedCohortSource)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    // Map-level flags do not identify the five actors or snapshots that the assessment used.
    auto plan = PlanPveFormation(*request, candidates, 1000);
    EXPECT_FALSE(plan.Proposal);
    EXPECT_NE(plan.Composition.State, Readiness::Ready);
}

TEST(PveFormationPlannerTest, RandomCohortSourcesMatchByActorRatherThanVectorOrder)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    SupplyRandomCohortSource(*request, candidates);
    std::reverse(request->Random->Cohort.begin(), request->Random->Cohort.end());
    std::reverse(candidates.begin(), candidates.end());
    auto plan = PlanPveFormation(*request, candidates, 1000);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_EQ(EvaluatePveRandomCohortSource(*plan.Proposal->Random, plan.Proposal->Actors,
                                            plan.Proposal->Reservation.Participants, 1, 1000),
              Readiness::Ready);
}

TEST(PveFormationPlannerTest, RandomCohortSourcesCannotBorrowNewLifetimesControlsBuildsOrSnapshots)
{
    for (int kind = 0; kind < 10; ++kind)
    {
        auto category = RandomFormationCategory();
        auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
        ASSERT_TRUE(request);
        auto candidates = Candidates(*request);
        SupplyRandomCohortSource(*request, candidates);
        auto& actor = candidates.front().Actor;
        switch (kind)
        {
            case 0:
                ++actor.Ticket.Actor.SessionEpoch;
                break;
            case 1:
                ++actor.Ticket.Actor.AiEpoch;
                break;
            case 2:
                ++actor.AiControlEpoch;
                break;
            case 3:
                ++actor.AiSpatialEpoch;
                break;
            case 4:
                actor.ActiveSpec = 1 - actor.ActiveSpec;
                break;
            case 5:
                ++actor.Ticket.Generation;
                break;
            case 6:
                ++actor.Ticket.Sequence;
                break;
            case 7:
                ++actor.Ticket.SampledAt;
                break;
            case 8:
                actor.Ticket.Query.Spells = {605};
                break;
            case 9:
                actor.Authority = std::make_shared<std::atomic<bool>>(true);
                break;
        }
        EXPECT_FALSE(PlanPveFormation(*request, candidates, 1001).Proposal) << kind;
    }
}

TEST(PveFormationPlannerTest, RandomCohortSourcesRejectMissingDuplicateOrUnboundedAssessedMembers)
{
    for (int kind = 0; kind < 3; ++kind)
    {
        auto category = RandomFormationCategory();
        auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
        ASSERT_TRUE(request);
        auto candidates = Candidates(*request);
        SupplyRandomCohortSource(*request, candidates);
        if (kind == 0)
            request->Random->Cohort.pop_back();
        else if (kind == 1)
            request->Random->Cohort.back() = request->Random->Cohort.front();
        else
            request->Random->Cohort.resize(6);
        EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal) << kind;
    }
}

TEST(PveFormationPlannerTest, RandomCohortSourcesCannotReassignAnAssessedRoleOrReserveAnotherSubgroup)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    SupplyRandomCohortSource(*request, candidates);
    auto baseline = PlanPveFormation(*request, candidates, 1000);
    ASSERT_TRUE(baseline.Proposal);
    auto proposal = *baseline.Proposal;
    proposal.Reservation.Participants.front().Role = PveMemberRole::Damage;
    EXPECT_EQ(
        EvaluatePveRandomCohortSource(*proposal.Random, proposal.Actors, proposal.Reservation.Participants, 1, 1000),
        Readiness::NotReady);
    proposal = *baseline.Proposal;
    proposal.Reservation.Participants.front().Subgroup = 1;
    EXPECT_EQ(
        EvaluatePveRandomCohortSource(*proposal.Random, proposal.Actors, proposal.Reservation.Participants, 1, 1000),
        Readiness::NotReady);
    request->Random->Cohort.front().AssignedRole = Role::Healer;
    EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RandomCohortSourcesRetainUnknownOrRevokedWitnessesAndTheirNativeMode)
{
    for (int kind = 0; kind < 5; ++kind)
    {
        auto category = RandomFormationCategory();
        auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
        ASSERT_TRUE(request);
        auto candidates = Candidates(*request);
        SupplyRandomCohortSource(*request, candidates);
        auto& source = request->Random->Cohort.front();
        if (kind == 0)
            source.Authority.reset();
        else if (kind == 1)
            source.ControlAuthority.reset();
        else if (kind == 2)
        {
            auto revoked = std::make_shared<std::atomic<bool>>(false);
            source.ControlAuthority = revoked;
        }
        else if (kind == 3)
            source.Ticket.Query.ProfileId = lfg::RANDOM_DUNGEON_HEROIC_WOTLK;
        else
            ++source.Ticket.Query.ProfileVersion;
        EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal) << kind;
    }
}

TEST(PveFormationPlannerTest, AReplacementTankNeedsANewExactRandomCohortAssessment)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    auto replacement = candidates.front();
    replacement.Actor.Ticket.Actor.Guid = 9;
    SupplyRandomCohortSource(*request, candidates);
    candidates.front().Actor.Authority = std::make_shared<std::atomic<bool>>(false);
    candidates.push_back(replacement);
    EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
    auto reassessed = candidates;
    reassessed.erase(reassessed.begin());
    SupplyRandomCohortSource(*request, reassessed);  // Explicit new test assessment for these five actors.
    auto plan = PlanPveFormation(*request, candidates, 1000);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_EQ(plan.Proposal->LeaderGuid, 9u);
}

TEST(PveFormationPlannerTest, RandomReservationSourcesRejectAChangedParticipantOrActivityVersion)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = Candidates(*request);
    SupplyRandomCohortSource(*request, candidates);
    auto baseline = PlanPveFormation(*request, candidates, 1000);
    ASSERT_TRUE(baseline.Proposal);
    for (int kind = 0; kind < 3; ++kind)
    {
        auto proposal = *baseline.Proposal;
        auto& member = proposal.Reservation.Participants.front();
        if (kind == 0)
            ++member.SessionEpoch;
        else if (kind == 1)
            ++member.AiEpoch;
        else
            ++member.ControlEpoch;
        EXPECT_EQ(EvaluatePveRandomCohortSource(*proposal.Random, proposal.Actors, proposal.Reservation.Participants, 1,
                                                1000),
                  Readiness::NotReady);
    }
    EXPECT_NE(EvaluatePveRandomCohortSource(*baseline.Proposal->Random, baseline.Proposal->Actors,
                                            baseline.Proposal->Reservation.Participants, 2, 1000),
              Readiness::Ready);
}

namespace
{
std::vector<PveFormationCandidate> LevelCandidates(PveFormationRequest const& request)
{
    auto candidates = Candidates(request);
    for (auto& candidate : candidates)
    {
        candidate.Actor.Level = 80;
        if (request.Raid)
        {
            candidate.Actor.MapId = 571;
            candidate.Actor.PhaseMask = 1;
        }
        candidate.Actor.FormationAvailability = Readiness::Ready;
        candidate.Applicant =
            PveRandomApplicant{candidate.Actor.Ticket.Actor, 200.0f, TEAM_ALLIANCE, request.Difficulty, 2};
    }
    return candidates;
}

constexpr std::array LevelWindows{PveRandomLevelWindow{136, 68, 72}, PveRandomLevelWindow{137, 78, 80}};
}  // namespace

namespace
{
std::vector<PveFormationCandidate> PreparedCandidates(PveFormationRequest const& request)
{
    auto candidates = LevelCandidates(request);
    for (auto& candidate : candidates)
    {
        auto& actor = candidate.Actor;
        actor.Health = actor.MaximumHealth = 100;
        actor.Mana = actor.MaximumMana = 100;
        actor.PendingCastMana = 0;
        for (auto index : {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15})
        {
            auto& item = actor.Equipment[index];
            item.Guid = actor.Ticket.Actor.Guid * 100 + index;
            item.Entry = 1;
            item.TemplateKnown = true;
            item.NativeUseError = EQUIP_ERR_OK;
        }
    }
    return candidates;
}

Readiness AccessAllowed(PveRandomDungeonSlot const&, PveFormationCandidate const&) { return Readiness::Ready; }

PveRandomSlotAssessment MeasuredParty(PveRandomDungeonSlot const&, std::span<PveFormationCandidate const>)
{
    PveRandomSlotAssessment result;
    result.Capacity.fill(Readiness::Ready);
    result.Mechanics = Readiness::Ready;
    return result;
}
}  // namespace

namespace
{
PveRandomUkWork RandomUkFixture(bool heroic)
{
    return heroic ? PveRandomUkWork{1, 30747, 63000, 65165, 59606, 5250}
                  : PveRandomUkWork{0, 23961, 35928, 35928, 42780, 1050};
}

std::vector<PveFormationCandidate> RandomPartyFixture(bool heroic)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
    auto party = PreparedCandidates(*request);
    for (auto& candidate : party)
    {
        auto& actor = candidate.Actor;
        actor.Health = actor.MaximumHealth = 20000;
        actor.Mana = actor.MaximumMana = 10000;
        actor.Ticket.Query.Spells.assign(PveRandomActionRoots.begin(), PveRandomActionRoots.end());
        actor.Spells.clear();
        auto& spell = actor.Spells.emplace_back();
        spell.Knowledge = Readiness::Ready;
        if (actor.CandidateRole == Role::Tank)
        {
            spell.RequestedSpell = spell.LearnedSpell = 355;
            spell.PowerWithoutDiscounts = SupportPowerBudget{1, 0, 0, 1000};
            continue;
        }
        bool heal = actor.CandidateRole == Role::Healer;
        if (!heal)
            actor.CombatStrategies = {"frost"};
        spell.RequestedSpell = heal ? 2061 : 116;
        spell.LearnedSpell = heal ? 48071 : 42842;
        spell.Form = spell.SchoolAvailability = spell.Tools = spell.Equipment = spell.Reagents = Readiness::Ready;
        spell.CooldownRemaining = spell.CastStartDelay = 0;
        spell.Timing.emplace();
        spell.Timing->CastOccupancy = 2000;
        spell.Timing->GlobalCooldown = 1500;
        spell.PowerWithoutDiscounts = SupportPowerBudget{0, 500, actor.Mana, actor.MaximumMana};
        spell.AuraPowerRate = SupportAuraPowerRate{0, 0};
        spell.Scaling.emplace();
        spell.Scaling->Spell = spell.LearnedSpell;
        auto& effect = spell.Effects[heal ? 0 : 1].emplace();
        effect.Effect = heal ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE;
        effect.Minimum = effect.Maximum = heal ? 2500 : 1000;
        spell.Scaling->EffectTypes[heal ? 0 : 1] = effect.Effect;
    }
    return party;
}
}  // namespace

TEST(PveFormationPlannerTest, NormalAndHeroicCanAlternateOnTheSameFiveWithoutOwnerOrCapacityLeakage)
{
    PveReadinessStore store;
    std::array<std::uint64_t, 5> last{};
    PlayerbotPve::Milliseconds now = 1000;
    for (bool heroic : {false, true, false, true})
    {
        auto party = RandomPartyFixture(heroic);
        auto const& query = party.front().Actor.Ticket.Query;
        std::vector<PveActorIdentity> actors;
        for (auto const& member : party)
            actors.push_back(member.Actor.Ticket.Actor);
        auto end = now + PveDiscoveryProfileWindow;
        ASSERT_FALSE(DiscoverPveFormationCandidates(store, query, actors, now, now).Valid);
        ASSERT_FALSE(DiscoverPveFormationCandidates(store, query, actors, now, end + 1).Valid);
        for (unsigned tick = 0; now < end; now += 1000, ++tick)
        {
            auto batch = DiscoverPveFormationCandidates(store, query, actors, now, end);
            ASSERT_TRUE(batch.Valid);
            EXPECT_EQ(batch.Unavailable, 0u);
            EXPECT_EQ(batch.Requested, actors.size());
            if (!tick)
                EXPECT_EQ(batch.Pending, actors.size());
            for (std::size_t i = 0; i < actors.size(); ++i)
            {
                auto ticket = store.Begin(actors[i], now);
                ASSERT_TRUE(ticket);
                EXPECT_EQ(ticket->Query, query);
                if (tick)
                    EXPECT_EQ(ticket->Generation, last[i]);
                else
                    EXPECT_NE(ticket->Generation, last[i]);
                last[i] = ticket->Generation;
                auto sample = party[i].Actor;
                sample.Ticket = *ticket;
                ASSERT_TRUE(store.Publish(std::move(sample), now));
            }
            auto observed = DiscoverPveFormationCandidates(store, query, actors, now + 1, end);
            ASSERT_EQ(observed.Candidates.size(), actors.size());
            for (auto const& member : observed.Candidates)
            {
                EXPECT_EQ(member.Actor.Ticket.Query, query);
                EXPECT_EQ(member.Capacity, Readiness::Unknown);
            }
        }
    }
}

TEST(PveFormationPlannerTest, RandomNormalUkTankRequiresBothActiveActionsAtEightyOnly)
{
    auto party = RandomPartyFixture(false);
    auto& tank = party.front().Actor;
    ASSERT_TRUE(tank.Ticket.Query.IsValid());
    ASSERT_TRUE(std::binary_search(tank.Ticket.Query.Spells.begin(), tank.Ticket.Query.Spells.end(), 57755u));
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Unknown);
    auto& opening = tank.Spells.emplace_back();
    opening.RequestedSpell = 57755;
    opening.Knowledge = Readiness::NotReady;
    auto const category = RandomFormationCategory();
    auto result = MeasurePveRandomParty(category.Slots.front(), party, 1000);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->Assessment.Capacity[0], Readiness::NotReady);
    result = MeasurePveRandomParty(category.Slots.back(), party, 1000);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->Assessment.Capacity[0], Readiness::Unknown);
    for (auto level : {68, 79})
    {
        tank.Level = level;
        EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Unknown);
        result = MeasurePveRandomParty(category.Slots.front(), party, 1000);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->Assessment.Capacity[0], Readiness::Unknown);
    }
    tank.Level = 80;
    opening.Knowledge = Readiness::Ready;
    opening.LearnedSpell = 57755;
    opening.CooldownRemaining = 45000;
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Ready);
    tank.Spells.front().Knowledge = Readiness::NotReady;
    tank.Spells.front().LearnedSpell = 0;
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::NotReady);
}

TEST(PveFormationPlannerTest, RandomUkTankEvidenceRejectsAmbiguousRanksAndUnrequestedActions)
{
    auto party = RandomPartyFixture(false);
    auto& tank = party.front().Actor;
    auto& opening = tank.Spells.emplace_back();
    opening.RequestedSpell = 57755;
    opening.Knowledge = Readiness::Ready;
    opening.LearnedSpell = 355;
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Unknown);
    opening.LearnedSpell = 57755;
    tank.Spells.push_back(opening);
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Unknown);
    tank.Spells.pop_back();
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Ready);
    std::erase(tank.Ticket.Query.Spells, 57755u);
    EXPECT_EQ(EvaluatePveRandomUkLoadout(tank), Readiness::Unknown);
}

TEST(PveFormationPlannerTest, RandomUkPrefersTrainedTankWithoutInventingCapacityOrBypassingLeaderLocks)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& candidate : party)
            candidate.Capacity = Readiness::Unknown;
        auto& opening = party.front().Actor.Spells.emplace_back();
        opening.RequestedSpell = 57755;
        opening.Knowledge = Readiness::NotReady;
        auto backup = party.front();
        backup.Actor.Ticket.Actor.Guid = 9;
        backup.Applicant->Actor = backup.Actor.Ticket.Actor;
        backup.Actor.Spells.back().Knowledge = Readiness::Ready;
        backup.Actor.Spells.back().LearnedSpell = 57755;
        party.push_back(backup);
        auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected.front().Actor.Ticket.Actor.Guid, 9u);
        EXPECT_EQ(selected.front().Capacity, Readiness::Unknown);
        auto result = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->Assessment.Capacity.front(), Readiness::Unknown);
        EXPECT_EQ(result->Assessment.Mechanics, Readiness::Unknown);
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);
        auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& candidate)
        { return candidate.Actor.Ticket.Actor.Guid == 9 ? Readiness::NotReady : Readiness::Ready; };
        selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        if (!heroic)
            EXPECT_TRUE(selected.empty());
        else
        {
            ASSERT_EQ(selected.size(), 5u);
            EXPECT_EQ(selected.front().Actor.Ticket.Actor.Guid, 1u);
            EXPECT_EQ(EvaluatePveRandomUkLoadout(selected.front().Actor), Readiness::Unknown);
            EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);
        }
    }
}

TEST(PveFormationPlannerTest, LaterDestinationCanSupplyMeasuredTankWithoutGrantingCoverage)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& candidate : party)
            candidate.Capacity = Readiness::Unknown;
        auto backup = party.front();
        backup.Actor.Ticket.Actor.Guid = 9;
        backup.Applicant->Actor = backup.Actor.Ticket.Actor;
        auto& opening = backup.Actor.Spells.emplace_back();
        opening.RequestedSpell = opening.LearnedSpell = 57755;
        opening.Knowledge = Readiness::Ready;
        party.push_back(backup);
        auto windows = LevelWindows;
        windows[0].Maximum = 80;
        auto access = [](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
        {
            return slot.DungeonId == 136 && candidate.Actor.Ticket.Actor.Guid == 9 ? Readiness::NotReady
                                                                                  : Readiness::Ready;
        };
        auto selected = SelectPveRandomLevelCohort(*request, party, windows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected.front().Actor.Ticket.Actor.Guid, 9u);
        EXPECT_EQ(selected.front().Capacity, Readiness::Unknown);
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);
        windows[1].Enabled = false;
        selected = SelectPveRandomLevelCohort(*request, party, windows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected.front().Actor.Ticket.Actor.Guid, 1u);
    }
}

TEST(PveFormationPlannerTest, UkCastFloorUsesCurrentCommitmentsAndRoundedReserveOnly)
{
    auto party = RandomPartyFixture(false);
    EXPECT_FALSE(MeasurePveUkCastFloor(party[0].Actor));
    auto& mage = party[2].Actor;
    auto& spell = mage.Spells.front();
    mage.MaximumMana = 10001;
    spell.PowerWithoutDiscounts->Maximum = mage.MaximumMana;
    mage.PendingCastMana = 6999;
    auto floor = MeasurePveUkCastFloor(mage);
    ASSERT_TRUE(floor);
    EXPECT_EQ(floor->FirstCompletionMs, 2000u);
    EXPECT_EQ(floor->Reserve, 2001u);
    EXPECT_TRUE(floor->Fits(2));
    mage.PendingCastMana = 7000;
    floor = MeasurePveUkCastFloor(mage);
    ASSERT_TRUE(floor);
    EXPECT_TRUE(floor->Fits(1));
    EXPECT_FALSE(floor->Fits(2));

    spell.Effects[1]->Effect = SPELL_EFFECT_HEAL;
    EXPECT_FALSE(MeasurePveUkCastFloor(mage));
    spell.Effects[1]->Effect = SPELL_EFFECT_SCHOOL_DAMAGE;
    spell.CastStartDelay.reset();
    EXPECT_FALSE(MeasurePveUkCastFloor(mage));
    spell.CastStartDelay = 0;
    mage.Spells.push_back(spell);
    EXPECT_FALSE(MeasurePveUkCastFloor(mage));
}

TEST(PveFormationPlannerTest, UkCastFloorVetoesEarliestTiesOnlyWithCompletePeerTiming)
{
    for (bool heroic : {false, true})
    {
        auto party = RandomPartyFixture(heroic);
        auto slot = RandomFormationCategory(heroic).Slots.front();
        for (auto index : {1, 2, 3, 4})
            party[index].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
        party[4].Actor.Spells.front().CastStartDelay = 1;
        auto work = MeasurePveRandomParty(slot, party, 1000);
        ASSERT_TRUE(work);
        EXPECT_EQ(work->Assessment.Capacity[1], Readiness::Unknown);
        EXPECT_EQ(work->Assessment.Capacity[2], Readiness::NotReady);
        EXPECT_EQ(work->Assessment.Capacity[3], Readiness::NotReady);
        EXPECT_EQ(work->Assessment.Capacity[4], Readiness::Unknown);
        EXPECT_EQ(work->Assessment.Mechanics, Readiness::Unknown);

        party[4].Actor.Spells.front().CastStartDelay.reset();
        party[3].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 8001;
        work = MeasurePveRandomParty(slot, party, 1000);
        ASSERT_TRUE(work);
        EXPECT_EQ(work->Assessment.Capacity[2], Readiness::Unknown);
        EXPECT_EQ(work->Assessment.Capacity[3], Readiness::NotReady);
        EXPECT_EQ(work->Assessment.Capacity[4], Readiness::Unknown);
        auto other = MeasurePveRandomParty(RandomFormationCategory(heroic).Slots.back(), party, 1000);
        ASSERT_TRUE(other);
        EXPECT_EQ(other->Assessment.Capacity[3], Readiness::Unknown);
    }
}

TEST(PveFormationPlannerTest, UkCastFloorPrefersMeasuredReplacementsWithoutAdmission)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto party = RandomPartyFixture(false);
    for (auto& candidate : party)
        candidate.Capacity = Readiness::Unknown;
    for (auto index : {1, 2})
    {
        auto replacement = party[index];
        replacement.Actor.Ticket.Actor.Guid += 20;
        replacement.Applicant->Actor = replacement.Actor.Ticket.Actor;
        party.push_back(replacement);
    }
    party[1].Actor.Spells.front().Timing.reset();
    party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
    auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000);
    ASSERT_EQ(selected.size(), 5u);
    EXPECT_EQ(selected[1].Actor.Ticket.Actor.Guid, 22u);
    EXPECT_EQ(selected[4].Actor.Ticket.Actor.Guid, 23u);
    for (auto const& member : selected)
        EXPECT_EQ(member.Capacity, Readiness::Unknown);
    EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);

    party.pop_back();
    party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 8001;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000).empty());
    party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 8000;
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000).size(), 5u);
}

TEST(PveFormationPlannerTest, UkCohortRepairsTiedUnfundedFirstBoltsWithLaterAccessiblePeers)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        for (auto i : {3, 4})
            party[i].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
        for (auto guid : {6u, 7u, 8u})
        {
            auto backup = party[4];
            backup.Actor.Ticket.Actor.Guid = guid;
            backup.Applicant->Actor = backup.Actor.Ticket.Actor;
            backup.Actor.Spells.front().CastStartDelay = 10;
            party.push_back(backup);
        }
        auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& c)
        { return c.Actor.Ticket.Actor.Guid == 6 ? Readiness::NotReady : Readiness::Ready; };
        auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[3].Actor.Ticket.Actor.Guid, 7u);
        EXPECT_EQ(selected[4].Actor.Ticket.Actor.Guid, 8u);
        auto measured = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(measured);
        for (auto status : measured->Assessment.Capacity)
            EXPECT_EQ(status, Readiness::Unknown);
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);
        party.back().Actor.Spells.front().CastStartDelay = 0;
        selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[3].Actor.Ticket.Actor.Guid, 4u);
        EXPECT_EQ(selected[4].Actor.Ticket.Actor.Guid, 5u);
    }
}

TEST(PveFormationPlannerTest, LateTankDoesNotHideAnEarlierSpareDamageDealer)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        party.front().Actor.Ticket.Actor.Guid = 9;
        party.front().Applicant->Actor = party.front().Actor.Ticket.Actor;
        party.back().Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
        auto backup = party.back();
        backup.Actor.Ticket.Actor.Guid = 6;
        backup.Applicant->Actor = backup.Actor.Ticket.Actor;
        backup.Actor.Spells.front().CastStartDelay = 10;
        party.push_back(backup);
        auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected.front().Actor.Ticket.Actor.Guid, 9u);
        EXPECT_EQ(selected.back().Actor.Ticket.Actor.Guid, 6u);
    }
}

TEST(PveFormationPlannerTest, RandomUkRetriesAnotherSharedDestinationAfterUnrepairableFirstBolts)
{
    for (bool heroic : {false, true})
        for (bool crossFaction : {false, true})
        {
            auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
            ASSERT_TRUE(request);
            auto party = RandomPartyFixture(heroic);
            for (auto& actor : party)
                actor.Capacity = Readiness::Unknown;
            auto backup = party.back();
            backup.Actor.Ticket.Actor.Guid = 6;
            backup.Applicant->Actor = backup.Actor.Ticket.Actor;
            party.back().Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
            party.push_back(backup);
            auto windows = LevelWindows;
            windows[0].Maximum = 80;
            std::array<std::array<unsigned, 7>, 2> probes{};
            auto access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
            {
                auto guid = candidate.Actor.Ticket.Actor.Guid;
                ++probes.at(slot.DungeonId - 136).at(guid);
                return slot.DungeonId == 136 && guid == 6 ? Readiness::NotReady : Readiness::Ready;
            };
            auto result = SelectPveRandomLevelCohort(*request, party, windows, 1000, crossFaction, access);
            ASSERT_EQ(result.size(), 5u);
            EXPECT_EQ(result.back().Actor.Ticket.Actor.Guid, 6u);
            EXPECT_EQ(probes[0][6], 1u);
            EXPECT_EQ(probes[1][6], 1u);
            for (auto const& window : probes)
                for (auto count : window)
                    EXPECT_LE(count, 1u);
            auto measured = MeasurePveRandomParty(request->Random->Category.Slots.front(), result, 1000);
            ASSERT_TRUE(measured);
            for (auto status : measured->Assessment.Capacity)
                EXPECT_EQ(status, Readiness::Unknown);
            EXPECT_EQ(request->Random->Coverage.size(), 2u);
            EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
        }
}

TEST(PveFormationPlannerTest, RandomUkTriesSecondFactionWhenNoFirstFactionCasterCanFundTwo)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        auto alternate = party;
        for (auto& actor : party)
        {
            actor.Capacity = Readiness::Unknown;
            if (actor.Actor.CandidateRole == Role::Damage)
                actor.Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
        }
        for (auto& actor : alternate)
        {
            actor.Capacity = Readiness::Unknown;
            actor.Actor.Ticket.Actor.Guid += 20;
            actor.Applicant->Actor = actor.Actor.Ticket.Actor;
            actor.Applicant->Team = TEAM_HORDE;
            party.push_back(actor);
        }
        auto result = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, AccessAllowed);
        ASSERT_EQ(result.size(), 5u);
        for (auto const& actor : result)
        {
            ASSERT_TRUE(actor.Applicant);
            EXPECT_EQ(actor.Applicant->Team, TEAM_HORDE);
            EXPECT_EQ(actor.Capacity, Readiness::Unknown);
        }
        EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
    }
}

TEST(PveFormationPlannerTest, RandomUkKeepsMeasuredDiagnosticIfOnlyAlternativeWindowIsDisabledOrLocked)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
        {
            actor.Capacity = Readiness::Unknown;
            if (actor.Actor.CandidateRole == Role::Damage)
                actor.Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 4001;
        }
        auto backup = RandomPartyFixture(heroic).back();
        backup.Capacity = Readiness::Unknown;
        backup.Actor.Ticket.Actor.Guid = 6;
        backup.Applicant->Actor = backup.Actor.Ticket.Actor;
        party.push_back(backup);
        auto windows = LevelWindows;
        windows[0].Maximum = 80;
        for (bool enabled : {false, true})
        {
            windows[1].Enabled = enabled;
            unsigned retries = 0;
            auto access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& actor)
            {
                if (slot.DungeonId == 136)
                    return actor.Actor.Ticket.Actor.Guid == 6 ? Readiness::NotReady : Readiness::Ready;
                ++retries;
                return Readiness::Unknown;
            };
            auto result = SelectPveRandomLevelCohort(*request, party, windows, 1000, false, access);
            ASSERT_EQ(result.size(), 5u);
            EXPECT_EQ(retries, enabled ? 6u : 0u);
            auto measured = MeasurePveRandomParty(request->Random->Category.Slots.front(), result, 1000);
            ASSERT_TRUE(measured);
            for (std::size_t i = 2; i < 5; ++i)
                EXPECT_EQ(measured->Assessment.Capacity[i], Readiness::NotReady);
            EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
        }
    }
}

TEST(PveFormationPlannerTest, UkOpeningFundsOnlyTheMeasuredNormalResourceSubset)
{
    for (bool heroic : {false, true})
    {
        auto party = RandomPartyFixture(heroic);
        auto& tank = party.front().Actor;
        auto& extra = tank.Spells.emplace_back();
        extra.RequestedSpell = extra.LearnedSpell = 57755;
        extra.Knowledge = Readiness::Ready;
        extra.CooldownRemaining = 45000;  // A cost check cannot grant execution.
        extra.PowerWithoutDiscounts = SupportPowerBudget{1, 0, 0, 1000};
        auto slot = RandomFormationCategory(heroic).Slots.front();
        auto result = MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(heroic));
        ASSERT_TRUE(result && result->UkOpening);
        auto const& opening = *result->UkOpening;
        EXPECT_EQ(opening.TankKnowledge, Readiness::Ready);
        EXPECT_EQ(opening.PairRage, Readiness::Ready);
        EXPECT_EQ(opening.FirstHealMs, 2000u);
        EXPECT_EQ(opening.HealCost, 500u);
        EXPECT_EQ(opening.CasterMana, Readiness::Ready);
        EXPECT_EQ(opening.NormalResources, heroic ? Readiness::Unknown : Readiness::Ready);
        EXPECT_EQ(result->Assessment.Mechanics, Readiness::Unknown);
        for (auto state : result->Assessment.Capacity)
            EXPECT_EQ(state, Readiness::Unknown);
        party.back().Actor.Level = 68;
        result = MeasurePveRandomParty(slot, party, 1000);
        ASSERT_TRUE(result && result->UkOpening);
        EXPECT_EQ(result->UkOpening->NormalResources, Readiness::Unknown);
    }
}

TEST(PveFormationPlannerTest, UkOpeningPairRageCannotUseTheSamePowerTwice)
{
    auto party = RandomPartyFixture(false);
    auto& tank = party.front().Actor;
    auto& extra = tank.Spells.emplace_back();
    extra.RequestedSpell = extra.LearnedSpell = 57755;
    extra.Knowledge = Readiness::Ready;
    for (auto& action : tank.Spells)
        action.PowerWithoutDiscounts = SupportPowerBudget{1, 60, 100, 1000};
    auto slot = RandomFormationCategory().Slots.front();
    auto result = MeasurePveRandomParty(slot, party, 1000);
    ASSERT_TRUE(result && result->UkOpening);
    EXPECT_EQ(result->Members.front().TauntAffordable, true);
    EXPECT_EQ(result->UkOpening->PairRage, Readiness::NotReady);
    EXPECT_EQ(result->UkOpening->NormalResources, Readiness::NotReady);
    EXPECT_EQ(result->Assessment.Capacity.front(), Readiness::Unknown);
    extra.PowerWithoutDiscounts->Current = 120;
    result = MeasurePveRandomParty(slot, party, 1000);
    ASSERT_TRUE(result && result->UkOpening);
    EXPECT_EQ(result->UkOpening->PairRage, Readiness::Unknown);
    EXPECT_EQ(result->UkOpening->NormalResources, Readiness::Unknown);
    extra.PowerWithoutDiscounts.reset();
    result = MeasurePveRandomParty(slot, party, 1000);
    ASSERT_TRUE(result && result->UkOpening);
    EXPECT_EQ(result->UkOpening->PairRage, Readiness::Unknown);
}

TEST(PveFormationPlannerTest, UkOpeningDistinguishesUnfundedHealFromMissingEvidence)
{
    auto party = RandomPartyFixture(false);
    auto category = RandomFormationCategory();
    auto& healer = party[1].Actor;
    healer.PendingCastMana = 7501;
    auto result = MeasurePveRandomParty(category.Slots.front(), party, 1000);
    ASSERT_TRUE(result && result->UkOpening);
    EXPECT_EQ(result->UkOpening->CasterMana, Readiness::NotReady);
    EXPECT_EQ(result->Assessment.Capacity[1], Readiness::Unknown);
    healer.PendingCastMana.reset();
    result = MeasurePveRandomParty(category.Slots.front(), party, 1000);
    ASSERT_TRUE(result && result->UkOpening);
    EXPECT_EQ(result->UkOpening->CasterMana, Readiness::Unknown);
    EXPECT_FALSE(result->UkOpening->HealCost);
    EXPECT_FALSE(result->UkOpening->FirstHealMs);
    result = MeasurePveRandomParty(category.Slots.back(), party, 1000);
    ASSERT_TRUE(result);
    EXPECT_FALSE(result->UkOpening);
    EXPECT_FALSE(MeasurePveRandomParty(category.Slots.front(), party, 2501));
    party[4].Actor.Ticket.Actor = party[2].Actor.Ticket.Actor;
    EXPECT_FALSE(MeasurePveRandomParty(category.Slots.front(), party, 1000));
}

TEST(PveFormationPlannerTest, RandomUkCommonManaWindowEndsBeforeTheFirstUnfundedCompletion)
{
    for (bool heroic : {false, true})
    {
        auto slot = RandomFormationCategory(heroic).Slots.front();
        auto party = RandomPartyFixture(heroic);
        party[3].Actor.Spells.front().Timing->GlobalCooldown = 2500;
        party[4].Actor.Spells.front().CastStartDelay = 500;
        auto work = MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(heroic));
        ASSERT_TRUE(work);
        ASSERT_TRUE(work->UkManaWindow);
        auto const& window = *work->UkManaWindow;
        // First at 5000ms. Sixteen costs fit including one final cast, so 35000ms is excluded.
        EXPECT_EQ(window.HorizonMs, 34999u);
        EXPECT_EQ(window.TimedBolts, (std::array<std::uint32_t, 3>{15, 12, 15}));
        EXPECT_EQ(window.CommittedMana, (std::array<std::uint64_t, 3>{8000, 6500, 8000}));
        EXPECT_EQ(window.DirectHeals, 16u);
        for (auto state : work->Assessment.Capacity)
            EXPECT_EQ(state, Readiness::Unknown);
        EXPECT_EQ(work->Assessment.Mechanics, Readiness::Unknown);

        auto& mage = party[2].Actor;
        mage.MaximumMana = 10001;
        mage.Spells.front().PowerWithoutDiscounts->Maximum = mage.MaximumMana;
        mage.PendingCastMana = 6999;
        party[1].Actor.PendingCastMana = 7501;
        work = MeasurePveRandomParty(slot, party, 1000);
        ASSERT_TRUE(work);
        ASSERT_TRUE(work->UkManaWindow);
        EXPECT_EQ(work->UkManaWindow->HorizonMs, 6999u);
        EXPECT_EQ(work->UkManaWindow->TimedBolts, (std::array<std::uint32_t, 3>{1, 1, 1}));
        EXPECT_EQ(work->UkManaWindow->DirectHeals, 0u);
        EXPECT_EQ(work->Assessment.Capacity[1], Readiness::Unknown);
        mage.PendingCastMana = 7000;
        work = MeasurePveRandomParty(slot, party, 1000);
        ASSERT_TRUE(work);
        ASSERT_TRUE(work->UkManaWindow);
        EXPECT_EQ(work->UkManaWindow->HorizonMs, 4999u);
        EXPECT_EQ(work->UkManaWindow->TimedBolts, (std::array<std::uint32_t, 3>{0, 0, 0}));
        EXPECT_EQ(work->Assessment.Capacity[2], Readiness::NotReady);
    }
}

TEST(PveFormationPlannerTest, RandomUkManaWindowSeparatesUnknownUnfundedAndFreeCasts)
{
    auto slots = RandomFormationCategory().Slots;
    auto party = RandomPartyFixture(false);
    for (auto index : {1, 2, 3, 4})
        party[index].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 0;
    auto work = MeasurePveRandomParty(slots.front(), party, 1000);
    ASSERT_TRUE(work);
    ASSERT_TRUE(work->UkManaWindow);
    EXPECT_EQ(work->UkManaWindow->HorizonMs, 120000u);
    EXPECT_EQ(work->UkManaWindow->TimedBolts[0], 58u);
    EXPECT_EQ(work->UkManaWindow->CommittedMana[0], 0u);
    EXPECT_EQ(work->UkManaWindow->DirectHeals, 60u);
    EXPECT_EQ(work->Assessment.Capacity[2], Readiness::Unknown);
    EXPECT_EQ(work->Assessment.Mechanics, Readiness::Unknown);
    party[1].Actor.Spells.front().CastStartDelay.reset();
    work = MeasurePveRandomParty(slots.front(), party, 1000);
    ASSERT_TRUE(work);
    ASSERT_TRUE(work->UkManaWindow);
    EXPECT_FALSE(work->UkManaWindow->DirectHeals);
    party[2].Actor.PendingCastMana = 8001;
    work = MeasurePveRandomParty(slots.front(), party, 1000);
    ASSERT_TRUE(work);
    ASSERT_TRUE(work->UkManaWindow);
    EXPECT_EQ(work->UkManaWindow->HorizonMs, 0u);
    party[3].Actor.Spells.front().Timing.reset();
    work = MeasurePveRandomParty(slots.front(), party, 1000);
    ASSERT_TRUE(work);
    EXPECT_FALSE(work->UkManaWindow);
    work = MeasurePveRandomParty(slots.back(), RandomPartyFixture(false), 1000);
    ASSERT_TRUE(work);
    EXPECT_FALSE(work->UkManaWindow);
}

TEST(PveFormationPlannerTest, FirstSharedUkCycleCountsEarlierBoltsAndOneExtraAtTheExactBoundary)
{
    for (bool heroic : {false, true})
    {
        auto party = RandomPartyFixture(heroic);
        auto slot = RandomFormationCategory(heroic).Slots.front();
        auto& first = party[2].Actor;
        first.Spells.front().PowerWithoutDiscounts->CostUpperBound = 2000;
        first.PendingCastMana = 2000;
        party.back().Actor.Spells.front().CastStartDelay = 2000;
        auto report = [&]() { return MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(heroic)); };
        auto work = report();
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        auto const cycle = *work->UkManaWindow->FirstCycle;
        EXPECT_EQ(cycle.CompletionMs, 7000u);
        EXPECT_EQ(cycle.Bolts, (std::array<std::uint32_t, 3>{2, 2, 1}));
        EXPECT_TRUE(cycle.Funded());
        EXPECT_EQ(work->UkManaWindow->PreSlapBoltBase, 0u);
        EXPECT_EQ(work->Assessment.Mechanics, Readiness::Unknown);
        for (auto state : work->Assessment.Capacity)
            EXPECT_EQ(state, Readiness::Unknown);

        first.PendingCastMana = 2001;
        work = report();
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_FALSE(work->UkManaWindow->FirstCycle->Funded());
        EXPECT_FALSE(work->UkManaWindow->FirstCycle->BoltManaFits[0]);
        EXPECT_EQ(work->Assessment.Capacity[2], Readiness::Unknown);
        party.back().Actor.Spells.front().CastStartDelay = 1999;
        work = report();
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_TRUE(work->UkManaWindow->FirstCycle->Funded());

        auto& heal = party[1].Actor;
        heal.PendingCastMana = 7501;
        work = report();
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_FALSE(work->UkManaWindow->FirstCycle->HealManaFits);
        heal.Spells.front().Scaling->Spell = 999;
        work = report();
        ASSERT_TRUE(work && work->UkManaWindow);
        EXPECT_FALSE(work->UkManaWindow->FirstCycle);
        first.Spells.front().Scaling->Spell = 999;
        work = report();
        ASSERT_TRUE(work);
        EXPECT_FALSE(work->UkManaWindow);
    }
}

TEST(PveFormationPlannerTest, BudgetedPreSlapWorkExcludesTheTriggerBoundaryAndUnfundedFinalCast)
{
    auto party = RandomPartyFixture(false);
    auto slot = RandomFormationCategory(false).Slots.front();
    auto& spell = party[2].Actor.Spells.front();
    spell.Timing->CastOccupancy = 1499;
    party[3].Actor.Spells.front().Timing->CastOccupancy = 1500;
    auto work = MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(false));
    ASSERT_TRUE(work && work->UkManaWindow);
    EXPECT_EQ(work->UkManaWindow->PreSlapBoltBase, 1000u);
    spell.PowerWithoutDiscounts->CostUpperBound = 4001;
    work = MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(false));
    ASSERT_TRUE(work && work->UkManaWindow);
    EXPECT_EQ(work->UkManaWindow->HorizonMs, 4498u);
    EXPECT_EQ(work->UkManaWindow->PreSlapBoltBase, 0u);
}

TEST(PveFormationPlannerTest, UkSlowFirstHealUsesAnAccessibleEquivalentPeerOnlyForACompleteCycle)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        auto backup = party[1];
        party[1].Actor.Spells.front().CastStartDelay = 5000;
        party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
        // Put both spare healers before the last mage in discovery priority.
        party.back().Actor.Ticket.Actor.Guid = 9;
        party.back().Applicant->Actor = party.back().Actor.Ticket.Actor;
        for (auto guid : {6u, 7u})
        {
            backup.Actor.Ticket.Actor.Guid = guid;
            backup.Applicant->Actor = backup.Actor.Ticket.Actor;
            party.push_back(backup);
        }
        auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& actor)
        { return actor.Actor.Ticket.Actor.Guid == 6 ? Readiness::NotReady : Readiness::Ready; };
        auto select = [&]() { return SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access); };
        auto selected = select();
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[1].Actor.Ticket.Actor.Guid, 7u);
        auto work = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_TRUE(work->UkManaWindow->FirstCycle->Funded());
        EXPECT_EQ(selected[1].Capacity, Readiness::Unknown);
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);

        party.back().Applicant->Team = TEAM_HORDE;
        EXPECT_EQ(select().at(1).Actor.Ticket.Actor.Guid, 2u);
        party.back().Applicant->Team = party[1].Applicant->Team;
        party.back().Actor.Spells.front().Effects[0]->Minimum--;
        EXPECT_EQ(select().at(1).Actor.Ticket.Actor.Guid, 2u);
        party.back().Actor.Spells.front().Effects[0]->Minimum++;
        party[4].Actor.Spells.front().CastStartDelay = 2000;
        EXPECT_EQ(select().at(1).Actor.Ticket.Actor.Guid, 2u);
        party[4].Actor.Spells.front().CastStartDelay = 0;
        party[1].Actor.Spells.front().CastStartDelay = 4999;
        EXPECT_EQ(select().at(1).Actor.Ticket.Actor.Guid, 2u);
    }
}

TEST(PveFormationPlannerTest, UkShorterHealAndMageReserveRepairTheSameCycleAtomically)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        auto priest = party[1];
        auto mage = party[2];
        party[1].Actor.Spells.front().CastStartDelay = 7000;
        party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
        party[3].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
        party[3].Actor.Spells.front().CastStartDelay = 2000;
        priest.Actor.Ticket.Actor.Guid = 6;
        priest.Applicant->Actor = priest.Actor.Ticket.Actor;
        mage.Actor.Ticket.Actor.Guid = 7;
        mage.Applicant->Actor = mage.Actor.Ticket.Actor;
        party.push_back(priest);
        party.push_back(mage);

        // At 9s both mages exceed their budgets. At 7s only the first does.
        for (auto locked : {6u, 7u, 0u})
        {
            auto access = [locked](PveRandomDungeonSlot const&, PveFormationCandidate const& actor)
            { return actor.Actor.Ticket.Actor.Guid == locked ? Readiness::NotReady : Readiness::Ready; };
            auto result = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
            ASSERT_EQ(result.size(), 5u);
            EXPECT_EQ(result[1].Actor.Ticket.Actor.Guid, locked ? 2u : 6u);
            EXPECT_EQ(result[2].Actor.Ticket.Actor.Guid, locked ? 3u : 7u);
            EXPECT_EQ(result[3].Actor.Ticket.Actor.Guid, 4u);
            auto work = MeasurePveRandomParty(request->Random->Category.Slots.front(), result, 1000);
            ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
            EXPECT_EQ(work->UkManaWindow->FirstCycle->CompletionMs, locked ? 9000u : 7000u);
            EXPECT_EQ(work->UkManaWindow->FirstCycle->Funded(), !locked);
            EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
        }
    }
}

TEST(PveFormationPlannerTest, UkCycleUpgradePreservesAccessRoleCadenceAndUnknownCapacity)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        party[4].Actor.Spells.front().CastStartDelay = 2000;
        auto replacement = party[2];
        party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
        for (auto guid : {6u, 7u, 8u})
        {
            replacement.Actor.Ticket.Actor.Guid = guid;
            replacement.Applicant->Actor = replacement.Actor.Ticket.Actor;
            party.push_back(replacement);
        }
        party[6].Actor.Spells.front().CastStartDelay = 1;
        auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& actor)
        { return actor.Actor.Ticket.Actor.Guid == 6 ? Readiness::NotReady : Readiness::Ready; };
        auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[2].Actor.Ticket.Actor.Guid, 8u);
        auto work = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_TRUE(work->UkManaWindow->FirstCycle->Funded());
        EXPECT_EQ(selected[2].Capacity, Readiness::Unknown);
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);

        party.back().Actor.ControlAuthority = std::make_shared<std::atomic<bool>>(false);
        selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[2].Actor.Ticket.Actor.Guid, 3u);
    }
}

TEST(PveFormationPlannerTest, UkSharedCycleRetriesAnEquivalentSpareOnTheNextAccessibleDestination)
{
    for (bool heroic : {false, true})
        for (bool crossFaction : {false, true})
        {
            auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
            ASSERT_TRUE(request);
            auto party = RandomPartyFixture(heroic);
            for (auto& actor : party)
                actor.Capacity = Readiness::Unknown;
            auto& action = party.front().Actor.Spells.emplace_back();
            action.RequestedSpell = action.LearnedSpell = 57755;
            action.Knowledge = Readiness::Ready;
            auto spare = party[2];
            spare.Actor.Ticket.Actor.Guid = 6;
            spare.Applicant->Actor = spare.Actor.Ticket.Actor;
            party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
            party[4].Actor.Spells.front().CastStartDelay = 2000;
            party.push_back(spare);
            auto windows = LevelWindows;
            windows[0].Maximum = 80;
            std::array<std::array<unsigned, 7>, 2> probes{};
            auto access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
            {
                auto guid = candidate.Actor.Ticket.Actor.Guid;
                ++probes.at(slot.DungeonId - 136).at(guid);
                return slot.DungeonId == 136 && guid == 6 ? Readiness::NotReady : Readiness::Ready;
            };
            auto result = SelectPveRandomLevelCohort(*request, party, windows, 1000, crossFaction, access);
            ASSERT_EQ(result.size(), 5u);
            EXPECT_EQ(result[2].Actor.Ticket.Actor.Guid, 6u);
            EXPECT_EQ(probes[0][6], 1u);
            EXPECT_EQ(probes[1][6], 1u);
            for (auto const& window : probes)
                for (auto count : window)
                    EXPECT_LE(count, 1u);
            auto const& slot = request->Random->Category.Slots.front();
            auto work = MeasurePveRandomParty(slot, result, 1000);
            ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
            EXPECT_TRUE(work->UkManaWindow->FirstCycle->Funded());
            EXPECT_EQ(work->UkManaWindow->FirstCycle->Bolts[0], 2u);
            EXPECT_EQ(work->Assessment.Mechanics, Readiness::Unknown);
            for (auto const& selected : result)
                EXPECT_EQ(selected.Capacity, Readiness::Unknown);
            EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);

            windows[1].Enabled = false;
            result = SelectPveRandomLevelCohort(*request, party, windows, 1000, crossFaction, access);
            ASSERT_EQ(result.size(), 5u);
            EXPECT_EQ(result[2].Actor.Ticket.Actor.Guid, 3u);
            work = MeasurePveRandomParty(slot, result, 1000);
            ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
            EXPECT_FALSE(work->UkManaWindow->FirstCycle->Funded());
            EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
        }
}

TEST(PveFormationPlannerTest, UkSharedCycleChoosesOnlyAProvenImprovementFromAnotherFaction)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto party = RandomPartyFixture(false);
    for (auto& actor : party)
        actor.Capacity = Readiness::Unknown;
    auto& action = party.front().Actor.Spells.emplace_back();
    action.RequestedSpell = action.LearnedSpell = 57755;
    action.Knowledge = Readiness::Ready;
    party[4].Actor.Spells.front().CastStartDelay = 2000;
    auto alternate = party;
    party[2].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
    for (auto& actor : alternate)
    {
        actor.Actor.Ticket.Actor.Guid += 20;
        actor.Applicant->Actor = actor.Actor.Ticket.Actor;
        actor.Applicant->Team = TEAM_HORDE;
        party.push_back(actor);
    }
    auto result = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, AccessAllowed);
    ASSERT_EQ(result.size(), 5u);
    for (auto const& member : result)
        EXPECT_EQ(member.Applicant->Team, TEAM_HORDE);
    EXPECT_FALSE(PlanPveFormation(*request, result, 1000).Proposal);
    party[7].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
    result = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, AccessAllowed);
    ASSERT_EQ(result.size(), 5u);
    for (auto const& member : result)
        EXPECT_EQ(member.Applicant->Team, TEAM_ALLIANCE);
}

TEST(PveFormationPlannerTest, UkCycleRepairsTwoMagesTogetherOnlyWithDistinctAccessibleReplacements)
{
    for (bool heroic : {false, true})
    {
        auto request = BuildPveRandomFormationRequest(RandomFormationCategory(heroic));
        ASSERT_TRUE(request);
        auto party = RandomPartyFixture(heroic);
        for (auto& actor : party)
            actor.Capacity = Readiness::Unknown;
        auto replacement = party[2];
        party[4].Actor.Spells.front().CastStartDelay = 2000;
        for (auto i : {2, 3})
            party[i].Actor.Spells.front().PowerWithoutDiscounts->CostUpperBound = 3000;
        for (auto guid : {6u, 7u, 8u})
        {
            replacement.Actor.Ticket.Actor.Guid = guid;
            replacement.Applicant->Actor = replacement.Actor.Ticket.Actor;
            party.push_back(replacement);
        }
        auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& actor)
        { return actor.Actor.Ticket.Actor.Guid == 7 ? Readiness::NotReady : Readiness::Ready; };
        auto selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[2].Actor.Ticket.Actor.Guid, 6u);
        EXPECT_EQ(selected[3].Actor.Ticket.Actor.Guid, 8u);
        EXPECT_EQ(selected[4].Actor.Ticket.Actor.Guid, 5u);
        auto work = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_TRUE(work->UkManaWindow->FirstCycle->Funded());
        EXPECT_FALSE(PlanPveFormation(*request, selected, 1000).Proposal);
        // One accessible replacement cannot be reused or committed alone.
        party.back().Actor.Spells.front().CastStartDelay = 1;
        selected = SelectPveRandomLevelCohort(*request, party, LevelWindows, 1000, false, access);
        ASSERT_EQ(selected.size(), 5u);
        EXPECT_EQ(selected[2].Actor.Ticket.Actor.Guid, 3u);
        EXPECT_EQ(selected[3].Actor.Ticket.Actor.Guid, 4u);
        work = MeasurePveRandomParty(request->Random->Category.Slots.front(), selected, 1000);
        ASSERT_TRUE(work && work->UkManaWindow && work->UkManaWindow->FirstCycle);
        EXPECT_FALSE(work->UkManaWindow->FirstCycle->Funded());
    }
}

TEST(PveFormationPlannerTest, RandomUkUsesBothHeroicLevelsAndOnlyCastsCompletedBeforeSlap)
{
    for (bool heroic : {false, true})
    {
        auto slot = RandomFormationCategory(heroic).Slots.front();
        auto party = RandomPartyFixture(heroic);
        auto work = RandomUkFixture(heroic);
        auto result = MeasurePveRandomParty(slot, party, 1000, work);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->PackMinimumHealth, heroic ? 126000u : 71856u);
        EXPECT_EQ(result->PackMaximumHealth, heroic ? 130330u : 71856u);
        EXPECT_EQ(result->RawSlapMargin, heroic ? 9500 : 17900);
        EXPECT_EQ(result->Members[0].Taunt, 355u);
        EXPECT_EQ(result->Members[0].TauntAffordable, true);
        EXPECT_EQ(result->Members[1].DirectBaseMinimum, 5000u);
        EXPECT_EQ(result->Members[1].ManaSpent, 1000u);
        EXPECT_EQ(result->CasterBaseMinimum, 6000u);
        EXPECT_EQ(result->Assessment.Mechanics, Readiness::Unknown);
        for (auto state : result->Assessment.Capacity)
            EXPECT_EQ(state, Readiness::Unknown);
        party[1].Actor.Spells.front().CastStartDelay = 500;
        party[2].Actor.PendingCastMana = 9500;
        party[3].Actor.Spells.front().Timing->GlobalCooldown = 2500;
        party[4].Actor.Spells.front().SchoolAvailability = Readiness::NotReady;
        result = MeasurePveRandomParty(slot, party, 1000, work);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->Members[1].Casts, 1u);
        EXPECT_EQ(result->Members[2].Casts, 1u);
        EXPECT_EQ(result->Members[3].Casts, 1u);
        EXPECT_EQ(result->Members[4].Casts, 0u);
        EXPECT_EQ(result->Assessment.Capacity[4], Readiness::NotReady);
    }
}

TEST(PveFormationPlannerTest, RandomUkRejectsStaleOrReplacedEvidenceAndDoesNotAuthorizeUnknownMechanics)
{
    auto party = RandomPartyFixture(false);
    auto category = RandomFormationCategory();
    auto slot = category.Slots.front();
    auto work = RandomUkFixture(false);
    EXPECT_FALSE(MeasurePveRandomParty(slot, party, 2501, work));
    EXPECT_FALSE(MeasurePveRandomParty(slot, party, 1000, RandomUkFixture(true)));
    EXPECT_FALSE(MeasurePveRandomParty(category.Slots.back(), party, 1000, work));
    party[4].Actor.Ticket.Actor = party[3].Actor.Ticket.Actor;
    EXPECT_FALSE(MeasurePveRandomParty(slot, party, 1000, work));
    party = RandomPartyFixture(false);
    auto& mage = party[2].Actor;
    mage.Spells.push_back(mage.Spells.front());
    EXPECT_FALSE(MeasurePveRandomParty(slot, party, 1000, work));
    mage.Spells.pop_back();
    mage.PendingCastMana.reset();
    EXPECT_EQ(EvaluatePveRandomUkLoadout(mage), Readiness::Unknown);
    mage.PendingCastMana = 9501;
    EXPECT_EQ(EvaluatePveRandomUkLoadout(mage), Readiness::NotReady);
    mage.PendingCastMana = 0;
    mage.CombatStrategies = {"fire"};
    auto evaluate = [](PveRandomDungeonSlot const& target, std::span<PveFormationCandidate const> selected)
    {
        auto report = MeasurePveRandomParty(target, selected, 1000);
        return report ? report->Assessment : PveRandomSlotAssessment{};
    };
    auto assessed = AssessPveRandomFormation(category, party, LevelWindows, AccessAllowed, 1000, evaluate);
    ASSERT_TRUE(assessed);
    EXPECT_EQ(assessed->Random->Coverage.front().Cohort, Readiness::NotReady);
    EXPECT_EQ(assessed->Random->Coverage.back().Cohort, Readiness::Unknown);
    EXPECT_FALSE(PlanPveFormation(*assessed, party, 1000).Proposal);
    mage.ControlAuthority = std::make_shared<std::atomic<bool>>(false);
    EXPECT_FALSE(MeasurePveRandomParty(slot, party, 1000, work));
}

TEST(PveFormationPlannerTest, RandomOtherClassesProvideIndependentWeaponTauntAndDirectSpellEvidence)
{
    auto party = RandomPartyFixture(true);
    auto category = RandomFormationCategory(true);
    auto& tank = party[0].Actor;
    tank.Class = CLASS_PALADIN;
    auto& taunt = tank.Spells.front();
    taunt.RequestedSpell = taunt.LearnedSpell = 62124;
    taunt.PowerWithoutDiscounts = SupportPowerBudget{0, 500, tank.Mana, tank.MaximumMana};
    tank.PendingCastMana = 9501;
    auto& healer = party[1].Actor;
    healer.Class = CLASS_SHAMAN;
    auto& heal = healer.Spells.front();
    heal.Scaling->Spell = heal.RequestedSpell = heal.LearnedSpell = 331;
    auto& hunter = party[2].Actor;
    hunter.Class = CLASS_HUNTER;
    hunter.Spells.clear();
    hunter.Equipment[17] = hunter.Equipment[15];
    hunter.Combat.Data = Readiness::Ready;
    hunter.Combat.CastTimeMultiplier = 1;
    auto& bow = hunter.Combat.Weapons[2];
    bow.NativeResetIntervalMs = 2200;
    bow.NativeDamageParts.emplace();
    bow.NativeDamageParts->front() = {1, 150, 200, 150, 200};
    bow.NativeDamageParts->back() = {4, 10, 20, 10, 20};
    auto& warlock = party[3].Actor;
    warlock.Class = CLASS_WARLOCK;
    auto& bolt = warlock.Spells.front();
    bolt.Scaling->Spell = bolt.RequestedSpell = bolt.LearnedSpell = 686;
    bolt.Effects[0] = bolt.Effects[1];
    bolt.Effects[1].reset();
    bolt.Scaling->EffectTypes = {SPELL_EFFECT_SCHOOL_DAMAGE, 0, 0};
    auto result = MeasurePveRandomParty(category.Slots.back(), party, 1000);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->Members[0].TauntAffordable, false);
    EXPECT_EQ(result->Members[1].DirectRoot, 331u);
    EXPECT_EQ(result->Members[1].Casts, 1u);
    EXPECT_EQ(result->Members[2].WeaponBaseMinimum, 160u);
    EXPECT_EQ(result->Members[2].WeaponResetMs, 2200u);
    EXPECT_EQ(result->Members[3].DirectRoot, 686u);
    EXPECT_EQ(result->Assessment.Capacity[3], Readiness::Unknown);
    result = MeasurePveRandomParty(category.Slots.front(), party, 1000, RandomUkFixture(true));
    ASSERT_TRUE(result);
    for (auto index : {0, 2, 3})
        EXPECT_EQ(result->Assessment.Capacity[index], Readiness::NotReady);
    // A Healing Wave fact does not prove availability of Lesser Healing Wave.
    EXPECT_EQ(result->Assessment.Capacity[1], Readiness::Unknown);
    heal = PveSpellFact{};
    heal.RequestedSpell = 8004;
    heal.Knowledge = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveRandomUkLoadout(healer), Readiness::NotReady);
}

TEST(PveFormationPlannerTest, RandomNativePreparationChecksRolesLoadoutAndCommittedMana)
{
    auto candidates = PreparedCandidates(Request());
    auto& tank = candidates[0].Actor;
    auto& healer = candidates[1].Actor;
    auto& damage = candidates[2].Actor;
    tank.Health = 90;
    tank.MaximumMana = tank.Mana = 0;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(tank), Readiness::Ready);
    tank.Class = CLASS_MAGE;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(tank), Readiness::NotReady);
    healer.PendingCastMana = 30;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(healer), Readiness::Ready);
    healer.PendingCastMana = 31;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(healer), Readiness::NotReady);
    healer.PendingCastMana.reset();
    EXPECT_EQ(EvaluatePveRandomPrerequisites(healer), Readiness::Unknown);
    damage.Health = 79;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(damage), Readiness::NotReady);
    damage.Health = 80;
    damage.Mana = 40;
    EXPECT_EQ(EvaluatePveRandomPrerequisites(damage), Readiness::Ready);
    damage.Equipment[EQUIPMENT_SLOT_MAINHAND] = {};
    EXPECT_EQ(EvaluatePveRandomPrerequisites(damage), Readiness::NotReady);
}

TEST(PveFormationPlannerTest, RandomNativeAccessMustIntersectOnOneLevelAndGearCompatibleDestination)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category);
    ASSERT_TRUE(request);
    auto party = PreparedCandidates(*request);
    auto split = [](auto const& slot, auto const& candidate)
    {
        return (slot.DungeonId == 136) == (candidate.Actor.CandidateRole == Role::Tank) ? Readiness::NotReady
                                                                                        : Readiness::Ready;
    };
    auto windows = LevelWindows;
    windows[0].Maximum = 80;
    EXPECT_FALSE(AssessPveRandomFormation(category, party, windows, split, 1000, MeasuredParty));
    auto first = [](auto const& slot, auto const&)
    { return slot.DungeonId == 136 ? Readiness::Ready : Readiness::Unknown; };
    EXPECT_FALSE(AssessPveRandomFormation(category, party, LevelWindows, first, 1000, MeasuredParty));
    windows[0].MinimumItemLevel = 201;
    EXPECT_FALSE(AssessPveRandomFormation(category, party, windows, first, 1000, MeasuredParty));
    windows[0].MinimumItemLevel = 200;
    auto assessed = AssessPveRandomFormation(category, party, windows, first, 1000, MeasuredParty);
    ASSERT_TRUE(assessed);
    EXPECT_EQ(assessed->Random->Coverage.size(), 2u);
}

TEST(PveFormationPlannerTest, RandomPreparationAndOldCapacityNeverReplaceMeasurementsOrMechanics)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category);
    ASSERT_TRUE(request);
    auto party = PreparedCandidates(*request);
    auto assessed = AssessPveRandomFormation(category, party, LevelWindows, AccessAllowed, 1000);
    ASSERT_TRUE(assessed);
    EXPECT_EQ(EvaluatePveRandomCoverage(category, assessed->Random->Coverage), Readiness::Unknown);
    EXPECT_EQ(party[1].Capacity, Readiness::Unknown);
    auto partial = [](PveRandomDungeonSlot const& slot, std::span<PveFormationCandidate const> actors)
    {
        auto result = MeasuredParty(slot, actors);
        if (slot.MapId == 574)
            result.Mechanics = Readiness::Unknown;
        else
            result.Capacity[2] = Readiness::NotReady;
        return result;
    };
    assessed = AssessPveRandomFormation(category, party, LevelWindows, AccessAllowed, 1000, partial);
    ASSERT_TRUE(assessed);
    EXPECT_EQ(assessed->Random->Coverage[0].Cohort, Readiness::Unknown);
    EXPECT_EQ(assessed->Random->Coverage[1].Cohort, Readiness::NotReady);
    EXPECT_EQ(party[2].Capacity, Readiness::NotReady);
    EXPECT_FALSE(PlanPveFormation(*assessed, party, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RandomPerSlotMeasurementsAreBoundToFreshExactPartyAndReadyContent)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category);
    ASSERT_TRUE(request);
    auto party = PreparedCandidates(*request);
    auto assess = [&]()
    { return AssessPveRandomFormation(category, party, LevelWindows, AccessAllowed, 1000, MeasuredParty); };
    auto assessed = assess();
    ASSERT_TRUE(assessed);
    ASSERT_TRUE(PlanPveFormation(*assessed, party, 1000).Proposal);
    ++party[3].Actor.Ticket.Sequence;
    EXPECT_FALSE(PlanPveFormation(*assessed, party, 1000).Proposal);
    category.Slots[0].Content = Readiness::NotReady;
    EXPECT_FALSE(assess());
    category.Slots[0].Content = Readiness::Ready;
    party[1].Actor.Ticket.SampledAt = 1001;
    EXPECT_FALSE(assess());
    party[1].Actor.Ticket.SampledAt = 1000;
    party[1].Actor.Authority.reset();
    EXPECT_FALSE(assess());
}

TEST(PveFormationPlannerTest, RandomAccessReplacesLockedTankAndUnknownHealerInOnePass)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category);
    ASSERT_TRUE(request);
    auto candidates = PreparedCandidates(*request);
    for (std::size_t i = 0; i < 2; ++i)
    {
        auto alternate = candidates[i];
        alternate.Actor.Ticket.Actor.Guid = 10 + i;
        alternate.Applicant->Actor = alternate.Actor.Ticket.Actor;
        candidates.push_back(alternate);
    }
    auto access = [](PveRandomDungeonSlot const&, PveFormationCandidate const& candidate)
    {
        auto guid = candidate.Actor.Ticket.Actor.Guid;
        return guid == 1 ? Readiness::NotReady : guid == 2 ? Readiness::Unknown : Readiness::Ready;
    };
    auto selected = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000, false, access);
    ASSERT_EQ(selected.size(), 5u);
    EXPECT_EQ(selected[0].Actor.Ticket.Actor.Guid, 10u);
    EXPECT_EQ(selected[1].Actor.Ticket.Actor.Guid, 11u);
    auto assessed = AssessPveRandomFormation(category, selected, LevelWindows, access, 1000, MeasuredParty);
    ASSERT_TRUE(assessed);
    EXPECT_EQ(assessed->Random->Coverage.size(), 2u);
    auto decision = PlanPveFormation(*assessed, selected, 1000);
    ASSERT_TRUE(decision.Proposal);
    EXPECT_EQ(decision.Proposal->LeaderGuid, 10u);
    // Exact prior evidence may not be transferred to replacement players.
    SupplyRandomCohortSource(*request, std::span(candidates).first(5));
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000, false, access).empty());
}

TEST(PveFormationPlannerTest, RandomAccessNeverCombinesRolesFromDifferentDestinationsOrFactions)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto windows = LevelWindows;
    windows[0].Maximum = 80;
    auto access = [](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
    {
        auto guid = candidate.Actor.Ticket.Actor.Guid;
        return (slot.DungeonId == 136 ? guid == 1 : guid == 3) ? Readiness::NotReady : Readiness::Ready;
    };
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000, false, access).empty());
    auto alternate = candidates[2];
    alternate.Actor.Ticket.Actor.Guid = 9;
    alternate.Applicant->Actor = alternate.Actor.Ticket.Actor;
    alternate.Applicant->Team = TEAM_HORDE;
    candidates.push_back(alternate);
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000, false, access).empty());
    auto selected = SelectPveRandomLevelCohort(*request, candidates, windows, 1000, true, access);
    ASSERT_EQ(selected.size(), 5u);
    EXPECT_EQ(selected[4].Actor.Ticket.Actor.Guid, 9u);
}

TEST(PveFormationPlannerTest, RandomAccessSkipsImpossibleWindowsFilledRolesAndEquivalentLaterDestinations)
{
    auto category = RandomFormationCategory();
    category.Slots.push_back({138, 578, 1, 0, Readiness::Ready});
    auto request = BuildPveRandomFormationRequest(category);
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto extra = candidates[0];
    candidates[1].Actor.Ticket.Actor.Guid = 6;
    candidates[1].Applicant->Actor = candidates[1].Actor.Ticket.Actor;
    extra.Actor.Ticket.Actor.Guid = 2;
    extra.Applicant->Actor = extra.Actor.Ticket.Actor;
    candidates.push_back(extra);
    for (auto& candidate : candidates)
        candidate.Capacity = Readiness::Unknown;
    std::array windows{LevelWindows[0], LevelWindows[1], PveRandomLevelWindow{138, 78, 80}};
    candidates[1].Actor.Level = 79;
    windows[0].Minimum = windows[0].Maximum = 80;
    std::size_t calls = 0;
    auto access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
    {
        ++calls;
        EXPECT_EQ(slot.DungeonId, 137u);
        EXPECT_NE(candidate.Actor.Ticket.Actor.Guid, 2u);
        return Readiness::Ready;
    };
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, candidates, windows, 1000, false, access).size(), 5u);
    EXPECT_EQ(calls, 5u);
    EXPECT_EQ(request->Random->Coverage.size(), 3u);
}

namespace
{
std::vector<PveRaidApplicant> RaidApplicants(std::span<PveFormationCandidate const> candidates, std::uint8_t difficulty)
{
    std::vector<PveRaidApplicant> result;
    for (auto const& candidate : candidates)
        result.push_back({candidate.Actor.Ticket.Actor, TEAM_ALLIANCE, 2, difficulty, 0, 200.0f, 56});
    return result;
}
}  // namespace

TEST(PveFormationPlannerTest, RaidEntryReplacesSplitPortalAndPhaseWithoutAssumingCapacity)
{
    auto request = Request(10);
    auto candidates = LevelCandidates(request);
    auto applicants = RaidApplicants(candidates, 0);
    PveRaidEntryWindow window{631, 0, 10, 2};
    auto plan = [&]() { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, false); };
    ASSERT_TRUE(plan().Proposal);
    applicants.back().EntranceTrigger = 0;
    EXPECT_FALSE(plan().Proposal);
    applicants.back().EntranceTrigger = 55;
    EXPECT_FALSE(plan().Proposal);
    auto replacement = candidates.back();
    replacement.Actor.Ticket.Actor.Guid = 101;
    replacement.Actor.PhaseMask = 2;
    candidates.push_back(replacement);
    applicants.push_back({replacement.Actor.Ticket.Actor, TEAM_ALLIANCE, 2, 0, 0, 200.0f, 56});
    EXPECT_FALSE(plan().Proposal);
    for (std::size_t i = 0; i < 9; ++i)
        candidates[i].Actor.PhaseMask = 3;
    auto matched = plan();
    ASSERT_TRUE(matched.Proposal);
    for (auto const& member : matched.Proposal->Reservation.Participants)
        EXPECT_NE(member.Guid, 10u);
    candidates.back().Actor.MapId = 0;
    EXPECT_FALSE(plan().Proposal);
    candidates.back().Actor.MapId = 571;
    candidates.back().Capacity = Readiness::Unknown;
    EXPECT_FALSE(plan().Proposal);
}

namespace
{
// Paired db_world creature_template, creature_classlevelstats at stock rates and native
// Spell/SpellDifficulty.dbc direct-effect base maxima. Loaded runtime values remain authoritative.
PveOnyxiaWorkload OnyxiaFixture(bool large)
{
    return large ? PveOnyxiaWorkload{1, 13945 * 1600, 12600 * 50, 12600 * 15, 31725, 31725, 7931, 1500}
                 : PveOnyxiaWorkload{0, 13945 * 350, 12600 * 15, 12600 * 5, 21150, 24322, 5287, 2000};
}

std::vector<PveReadinessSnapshot> OnyxiaRoster(bool large)
{
    auto request = Request(large ? 25 : 10);
    request.ProfileId = request.Map = 249;
    std::vector<PveReadinessSnapshot> roster;
    for (auto const& candidate : LevelCandidates(request))
    {
        auto actor = candidate.Actor;
        actor.Health = actor.MaximumHealth = 30000;
        actor.Mana = actor.MaximumMana = 10000;
        actor.PendingCastMana = 0;
        actor.Ticket.Query.Spells.assign(PveOnyxiaRoots.begin(), PveOnyxiaRoots.end());
        if (actor.CandidateRole != Role::Tank)
        {
            bool heal = actor.CandidateRole == Role::Healer;
            PveSpellFact spell;
            spell.RequestedSpell = heal ? 2061 : 116;
            spell.LearnedSpell = heal ? 48071 : 42842;
            spell.Knowledge = spell.Reagents = spell.Tools = spell.Equipment = Readiness::Ready;
            spell.SchoolAvailability = spell.Form = Readiness::Ready;
            spell.CastStartDelay = spell.CooldownRemaining = 0;
            spell.Timing.emplace();
            spell.Timing->CastOccupancy = 2000;
            spell.Timing->GlobalCooldown = 1500;
            spell.PowerWithoutDiscounts = SupportPowerBudget{0, 500, actor.Mana, actor.MaximumMana};
            spell.AuraPowerRate = SupportAuraPowerRate{0, 0};
            auto& effect = spell.Effects[heal ? 0 : 1].emplace();
            effect.Effect = heal ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE;
            effect.Minimum = effect.Maximum = heal ? 2500 : 1000;
            actor.Spells.push_back(spell);
        }
        roster.push_back(std::move(actor));
    }
    return roster;
}
}  // namespace

TEST(PveFormationPlannerTest, OnyxiaPairedHealthThresholdsAndFirstGuardAreNotAnEnrage)
{
    auto small = OnyxiaFixture(false);
    auto large = OnyxiaFixture(true);
    EXPECT_EQ(small.GroundDamage(), 1708264u);
    EXPECT_EQ(large.GroundDamage(), 7809202u);
    EXPECT_EQ(small.AirDamage(), 1220187u);
    EXPECT_EQ(large.AirDamage(), 5577999u);
    EXPECT_EQ(small.AirDamagePerSecondBeforeGuard(), 26526u);
    EXPECT_EQ(large.AirDamagePerSecondBeforeGuard(), 121261u);
    EXPECT_EQ(small.LiftoffWhelpHealth(), 693000u);
    EXPECT_EQ(large.LiftoffWhelpHealth(), 2079000u);
    auto roster = OnyxiaRoster(false);
    EXPECT_FALSE(MeasurePveOnyxiaRoster(large, roster, 1000));
    small.Mode = 2;
    EXPECT_FALSE(MeasurePveOnyxiaRoster(small, roster, 1000));
}

TEST(PveFormationPlannerTest, OnyxiaMeasuresEachActualCastWindowAndTankWithoutInventingTargetOutput)
{
    for (bool large : {false, true})
    {
        auto roster = OnyxiaRoster(large);
        auto work = OnyxiaFixture(large);
        auto report = MeasurePveOnyxiaRoster(work, roster, 1000);
        ASSERT_TRUE(report);
        ASSERT_EQ(report->TankBreathMargins.size(), 2u);
        EXPECT_EQ(report->TankBreathMargins.front().second, large ? -1725 : 8850);
        ASSERT_EQ(report->DirectHeals.size(), large ? 6u : 3u);
        EXPECT_EQ(report->DirectHeals.front().second.Casts, 5u);
        EXPECT_EQ(report->HealingBase, large ? 75000u : 37500u);
        ASSERT_EQ(report->AirCasts.size(), large ? 17u : 5u);
        EXPECT_EQ(report->AirCasts.front().second.Casts, 20u);
        EXPECT_EQ(report->AirCasts.front().second.ManaSpent, 10000u);
        EXPECT_EQ(report->AirBase, large ? 340000u : 100000u);
        auto& spell = roster[2].Spells.front();
        spell.CastStartDelay = 1000;
        spell.Timing->GlobalCooldown = 3000;
        auto delayed = MeasurePveOnyxiaCasts(roster[2]);
        ASSERT_TRUE(delayed);
        EXPECT_EQ(delayed->Casts, 3u);
        roster[2].PendingCastMana = 9500;
        auto lowMana = MeasurePveOnyxiaCasts(roster[2]);
        ASSERT_TRUE(lowMana);
        EXPECT_EQ(lowMana->Casts, 1u);
        roster[2].PendingCastMana.reset();
        EXPECT_FALSE(MeasurePveOnyxiaCasts(roster[2]));
        auto& effects = roster.back().Spells.front().Effects;
        effects[0] = effects[1];
        effects[1].reset();
        EXPECT_FALSE(MeasurePveOnyxiaCasts(roster.back()));
    }
}

TEST(PveFormationPlannerTest, OnyxiaRefusesWrongRoleDuplicateOrExpiredActorAndDoesNotCreditUnknownRotations)
{
    auto work = OnyxiaFixture(false);
    auto roster = OnyxiaRoster(false);
    for (auto& actor : roster)
        actor.Spells.clear();
    auto report = MeasurePveOnyxiaRoster(work, roster, 1000);
    ASSERT_TRUE(report);
    EXPECT_TRUE(report->DirectHeals.empty());
    EXPECT_TRUE(report->AirCasts.empty());
    EXPECT_FALSE(MeasurePveOnyxiaRoster(work, roster, 1001 + PveReadinessStore::MaximumAge));
    roster.front().CandidateRole = Role::Damage;
    EXPECT_FALSE(MeasurePveOnyxiaRoster(work, roster, 1000));
    roster.front().CandidateRole = Role::Tank;
    roster.back().Ticket.Actor = roster.front().Ticket.Actor;
    EXPECT_FALSE(MeasurePveOnyxiaRoster(work, roster, 1000));
}

namespace
{
std::vector<PveReadinessSnapshot> OnyxiaOpeningActors(bool large)
{
    auto roster = OnyxiaRoster(large);
    for (auto& actor : roster)
    {
        actor.Ticket.Query.Spells.push_back(PveOnyxiaThrowRoot);
        if (actor.CandidateRole == Role::Tank)
        {
            actor.CombatStrategies = {"prot"};
            auto& action = actor.Spells.emplace_back();
            action.RequestedSpell = action.LearnedSpell = PveOnyxiaThrowRoot;
            action.Knowledge = Readiness::Ready;
            action.CooldownRemaining = 45000;  // Entry knowledge, not a throw grant.
        }
        else if (actor.CandidateRole == Role::Damage)
            actor.CombatStrategies = {"frost"};
    }
    return roster;
}
}  // namespace

TEST(PveFormationPlannerTest, OnyxiaWarderMeasuresAllSlotsAndKeepsSoloHealsSeparate)
{
    for (bool large : {false, true})
    {
        auto roster = OnyxiaOpeningActors(large);
        auto work = OnyxiaFixture(large);
        auto inspect = [&]() { return MeasurePveOnyxiaRoster(work, roster, 1000); };
        auto report = inspect();
        ASSERT_TRUE(report);
        EXPECT_TRUE(report->Warder.HasOpeningInputs(work.Mode));
        EXPECT_EQ(report->Warder.ThrowUsers, 2u);
        EXPECT_EQ(report->Warder.ActiveHeals, large ? 6u : 3u);
        EXPECT_EQ(report->Warder.FrostCasters, large ? 17u : 5u);
        auto& priest = roster[2];
        priest.CombatStrategies = {"holy dps"};
        report = inspect();
        ASSERT_TRUE(report);
        EXPECT_EQ(report->Warder.ActiveHeals, large ? 5u : 2u);
        EXPECT_EQ(report->Warder.SoloHeals, 1u);
        priest.PendingCastMana = priest.Mana;
        report = inspect();
        ASSERT_TRUE(report);
        EXPECT_FALSE(report->Warder.HasOpeningInputs(work.Mode));
        priest.PendingCastMana = 0;
        auto& mage = roster.back();
        mage.CombatStrategies = {"fire"};
        report = inspect();
        ASSERT_TRUE(report);
        EXPECT_FALSE(report->Warder.HasOpeningInputs(work.Mode));
        EXPECT_EQ(report->AirCasts.size(), large ? 17u : 5u);
        mage.CombatStrategies = {"frost"};
        mage.Spells.front().CastStartDelay = 10001;
        EXPECT_TRUE(MeasurePveOnyxiaCasts(mage));
        EXPECT_EQ(ObservePveOnyxiaRoleInput(mage), PveOnyxiaRoleInput::Unknown);
        mage.Spells.front().CastStartDelay = 10000;
        EXPECT_EQ(ObservePveOnyxiaRoleInput(mage), PveOnyxiaRoleInput::Observed);
    }
}

TEST(PveFormationPlannerTest, OnyxiaSecondaryDoesNotSupplyMissingOrAmbiguousMainThrow)
{
    auto actors = OnyxiaOpeningActors(false);
    std::swap(actors[0], actors[1]);
    auto& main = actors[1];
    main.Ticket.Query.Spells.pop_back();
    auto report = MeasurePveOnyxiaRoster(OnyxiaFixture(false), actors, 1000);
    ASSERT_TRUE(report);
    EXPECT_EQ(report->Warder.Primary, main.Ticket.Actor.Guid);
    EXPECT_EQ(report->Warder.ThrowUsers, 1u);
    EXPECT_FALSE(report->Warder.HasOpeningInputs(0));
    main.Ticket.Query.Spells.push_back(PveOnyxiaThrowRoot);
    main.Spells.push_back(main.Spells.front());
    EXPECT_EQ(ObservePveOnyxiaRoleInput(main), PveOnyxiaRoleInput::Unknown);
    main.Spells.pop_back();
    main.Spells.front().Knowledge = Readiness::NotReady;
    main.Spells.front().LearnedSpell = 0;
    EXPECT_EQ(ObservePveOnyxiaRoleInput(main), PveOnyxiaRoleInput::Unknown);
}

TEST(PveFormationPlannerTest, OnyxiaSurveyPrefersWarderActionsWithoutGrantingUnknownCapacity)
{
    for (bool large : {false, true})
    {
        auto actors = OnyxiaOpeningActors(large);
        auto request = Request(actors.size());
        request.Map = request.ProfileId = 249;
        request.Profile = "ONY";
        auto candidates = LevelCandidates(request);
        for (std::size_t i = 0; i < actors.size(); ++i)
        {
            candidates[i].Actor = actors[i];
            candidates[i].Capacity = Readiness::Unknown;
        }
        for (auto i : {std::size_t{0}, std::size_t{2}, actors.size() - 1})
        {
            auto replacement = candidates[i];
            replacement.Actor.Ticket.Actor.Guid += 1000;
            candidates.push_back(replacement);
        }
        candidates[0].Actor.CombatStrategies = {"tank assist"};
        candidates[2].Actor.CombatStrategies = {"holy dps"};
        candidates[actors.size() - 1].Actor.CombatStrategies = {"fire"};
        auto applicants = RaidApplicants(candidates, request.Difficulty);
        PveRaidEntryWindow window{249, request.Difficulty, static_cast<std::uint32_t>(actors.size()), 2};
        unsigned probes = 0;
        auto inspect = [&](std::span<PveReadinessSnapshot const> selected)
        {
            ++probes;
            auto work = MeasurePveOnyxiaRoster(OnyxiaFixture(large), selected, 1000);
            EXPECT_TRUE(work && work->Warder.HasOpeningInputs(request.Difficulty));
            if (work)
            {
                EXPECT_EQ(work->Warder.ThrowUsers, 2u);
                EXPECT_EQ(work->Warder.SoloHeals, 0u);
            }
            return true;
        };
        auto decision = PlanPveRaidEntry(request, candidates, window, applicants, 1000, false, inspect);
        EXPECT_FALSE(decision.Proposal);
        EXPECT_EQ(probes, 1u);
        for (auto const& candidate : candidates)
            EXPECT_EQ(candidate.Capacity, Readiness::Unknown);
    }
}

TEST(PveFormationPlannerTest, OnyxiaSurveysUnknownCapacityOnlyWithinOneNativeDestination)
{
    for (bool large : {false, true})
    {
        auto roster = OnyxiaRoster(large);
        auto request = Request(roster.size());
        request.Map = request.ProfileId = 249;
        request.Profile = "ONY";
        auto candidates = LevelCandidates(request);
        for (std::size_t i = 0; i < roster.size(); ++i)
        {
            candidates[i].Actor = roster[i];
            candidates[i].Capacity = Readiness::Unknown;
        }
        auto applicants = RaidApplicants(candidates, request.Difficulty);
        PveRaidEntryWindow window{249, request.Difficulty, static_cast<std::uint32_t>(roster.size()), 2};
        unsigned calls = 0;
        auto inspect = [&](std::span<PveReadinessSnapshot const> actors)
        {
            ++calls;
            auto work = MeasurePveOnyxiaRoster(OnyxiaFixture(large), actors, 1000);
            EXPECT_TRUE(work);
            return work && !work->AirCasts.empty() && !work->DirectHeals.empty();
        };
        auto plan = [&]() { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, false, inspect); };
        applicants.back().EntranceTrigger = 42;
        EXPECT_FALSE(plan().Proposal);
        applicants.back().EntranceTrigger = 56;
        applicants.back().Instance = 101;
        EXPECT_FALSE(plan().Proposal);
        applicants.back().Instance = 0;
        request.Content = Readiness::NotReady;
        EXPECT_FALSE(plan().Proposal);
        request.Content = Readiness::Ready;
        candidates.back().Capacity = Readiness::NotReady;
        EXPECT_FALSE(plan().Proposal);
        EXPECT_EQ(calls, 0u);
        candidates.back().Capacity = Readiness::Unknown;
        EXPECT_FALSE(plan().Proposal);
        EXPECT_EQ(calls, 1u);
        for (auto const& candidate : candidates)
            EXPECT_EQ(candidate.Capacity, Readiness::Unknown);
    }
}

TEST(PveFormationPlannerTest, OnyxiaSelectsActualAirResponderAndBaselineCanOnlyVeto)
{
    auto request = Request(10);
    request.Map = request.ProfileId = 249;
    request.Profile = "ONY";
    auto candidates = LevelCandidates(request);
    auto roster = OnyxiaRoster(false);
    for (std::size_t i = 0; i < roster.size(); ++i)
    {
        candidates[i].Actor = roster[i];
        if (roster[i].CandidateRole == Role::Damage)
            candidates[i].Actor.PendingCastMana = roster[i].Mana;
    }
    auto replacement = candidates.back();
    replacement.Actor.Ticket.Actor.Guid = 101;
    replacement.Actor.PendingCastMana = 0;
    candidates.push_back(replacement);
    auto applicants = RaidApplicants(candidates, 0);
    PveRaidEntryWindow window{249, 0, 10, 2};
    bool allow = false;
    unsigned calls = 0;
    auto inspect = [&](std::span<PveReadinessSnapshot const> actors)
    {
        ++calls;
        auto work = MeasurePveOnyxiaRoster(OnyxiaFixture(false), actors, 1000);
        EXPECT_TRUE(work && work->AirCasts.size() == 1 && work->AirCasts.front().first.Guid == 101);
        return allow;
    };
    auto plan = [&]() { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, false, inspect); };
    EXPECT_FALSE(plan().Proposal);
    allow = true;
    candidates.back().Capacity = Readiness::Unknown;
    EXPECT_FALSE(plan().Proposal);
    candidates.back().Capacity = Readiness::Ready;
    auto decision = plan();
    ASSERT_TRUE(decision.Proposal);
    auto const& actors = decision.Proposal->Actors;
    EXPECT_TRUE(std::any_of(actors.begin(), actors.end(), [](auto const& a) { return a.Ticket.Actor.Guid == 101; }));
    candidates.back().Actor.PendingCastMana = candidates.back().Actor.Mana;
    EXPECT_FALSE(plan().Proposal);
    EXPECT_EQ(calls, 3u);
}

TEST(PveFormationPlannerTest, RaidEntryUsesExactNativeModeSizeExpansionAndPortalBounds)
{
    for (std::uint8_t difficulty = 0; difficulty < 4; ++difficulty)
    {
        auto count = difficulty % 2 ? 25u : 10u;
        auto request = Request(count);
        request.Difficulty = difficulty;
        auto candidates = LevelCandidates(request);
        auto applicants = RaidApplicants(candidates, difficulty);
        PveRaidEntryWindow window{631, difficulty, count, 2, 80, 80, 200};
        auto plan = [&]() { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, false); };
        ASSERT_TRUE(plan().Proposal);
        window.MaximumPlayers = count == 25 ? 10 : 25;
        EXPECT_FALSE(plan().Proposal);
        window.MaximumPlayers = count;
        applicants[0].Expansion = 1;
        EXPECT_FALSE(plan().Proposal);
        applicants[0].Expansion = 2;
        applicants[0].AverageItemLevel = 199.99f;
        EXPECT_FALSE(plan().Proposal);
        applicants[0].AverageItemLevel = 200.0f;
        candidates[1].Actor.Level = 79;
        EXPECT_FALSE(plan().Proposal);
        candidates[1].Actor.Level = 80;
        applicants[2].Difficulty ^= 2;
        EXPECT_FALSE(plan().Proposal);
    }
}

TEST(PveFormationPlannerTest, RaidEntryRequiresOneSaveAndItsOwnTankLeader)
{
    auto request = Request(10);
    auto candidates = LevelCandidates(request);
    auto applicants = RaidApplicants(candidates, 0);
    PveRaidEntryWindow window{631, 0, 10, 2};
    auto plan = [&]() { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, false); };
    applicants[9].Instance = 22;
    EXPECT_FALSE(plan().Proposal);
    applicants[1].Instance = 22;
    candidates[1].Actor.Ticket.Actor.Guid = 20;
    applicants[1].Actor = candidates[1].Actor.Ticket.Actor;
    auto extraTank = candidates[0];
    extraTank.Actor.Ticket.Actor.Guid = 11;
    candidates.push_back(extraTank);
    applicants.push_back({extraTank.Actor.Ticket.Actor, TEAM_ALLIANCE, 2, 0, 0, 200.0f, 56});
    auto saved = plan();
    ASSERT_TRUE(saved.Proposal);
    EXPECT_EQ(saved.Proposal->LeaderGuid, applicants[1].Actor.Guid);
    applicants[8].Instance = 21;
    EXPECT_FALSE(plan().Proposal);
    auto alternate = candidates[8];
    alternate.Actor.Ticket.Actor.Guid = 19;
    candidates.push_back(alternate);
    applicants.push_back({alternate.Actor.Ticket.Actor, TEAM_ALLIANCE, 2, 0, 22, 200.0f, 56});
    auto replaced = plan();
    ASSERT_TRUE(replaced.Proposal);
    for (auto const& member : replaced.Proposal->Reservation.Participants)
        EXPECT_NE(member.Guid, applicants[8].Actor.Guid);
}

TEST(PveFormationPlannerTest, RaidEntryKeepsFactionIdentityCapacityAndDeclaredContentGates)
{
    auto request = Request(25);
    auto candidates = LevelCandidates(request);
    auto applicants = RaidApplicants(candidates, 1);
    PveRaidEntryWindow window{631, 1, 25, 2};
    auto plan = [&](bool mixed) { return PlanPveRaidEntry(request, candidates, window, applicants, 1000, mixed); };
    applicants[3].Team = TEAM_HORDE;
    EXPECT_FALSE(plan(false).Proposal);
    EXPECT_TRUE(plan(true).Proposal);
    ++applicants[3].Actor.SessionEpoch;
    EXPECT_FALSE(plan(true).Proposal);
    --applicants[3].Actor.SessionEpoch;
    candidates[3].Capacity = Readiness::Unknown;
    EXPECT_FALSE(plan(true).Proposal);
    candidates[3].Capacity = Readiness::Ready;
    request.Content = Readiness::NotReady;
    EXPECT_FALSE(plan(true).Proposal);
}

TEST(PveFormationPlannerTest, LevelCohortNeedsOneSharedDestinationAndKeepsFullCoverage)
{
    auto category = RandomFormationCategory();
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    candidates.front().Actor.Level = 68;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    auto secondTank = candidates.front();
    secondTank.Actor.Ticket.Actor.Guid = 9;
    secondTank.Applicant->Actor = secondTank.Actor.Ticket.Actor;
    secondTank.Actor.Level = 78;
    candidates.push_back(secondTank);
    auto party = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(party.size(), 5u);
    EXPECT_EQ(party.front().Actor.Ticket.Actor.Guid, 9u);
    EXPECT_FALSE(PlanPveFormation(*request, party, 1000).Proposal);
    SupplyRandomCohortSource(*request, party);
    auto plan = PlanPveFormation(*request, party, 1000);
    ASSERT_TRUE(plan.Proposal);
    ASSERT_TRUE(plan.Proposal->Random);
    EXPECT_EQ(plan.Proposal->Random->Category, category);
    EXPECT_EQ(plan.Proposal->Random->Coverage.size(), 2u);
    request->Random->Coverage.front().Cohort = Readiness::NotReady;
    EXPECT_FALSE(PlanPveFormation(*request, party, 1000).Proposal);
}

TEST(PveFormationPlannerTest, LevelCohortKeepsUnknownCapacityAndPrefersReadyActorsWithoutBorrowedCoverage)
{
    auto category = RandomFormationCategory(true);
    auto request = BuildPveRandomFormationRequest(category, SuppliedRandomCohort(category));
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    candidates.front().Capacity = Readiness::Unknown;
    auto unresolved = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(unresolved.size(), 5u);
    EXPECT_EQ(unresolved.front().Capacity, Readiness::Unknown);
    SupplyRandomCohortSource(*request, unresolved);
    EXPECT_FALSE(PlanPveFormation(*request, unresolved, 1000).Proposal);
    auto replacement = candidates.front();
    replacement.Actor.Ticket.Actor.Guid = 17;
    replacement.Applicant->Actor = replacement.Actor.Ticket.Actor;
    replacement.Capacity = Readiness::Ready;
    candidates.push_back(replacement);
    auto assessed = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(assessed.size(), 5u);
    EXPECT_EQ(assessed.front().Actor.Ticket.Actor.Guid, 1u);
    request->Random->Cohort.clear();
    auto fresh = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(fresh.size(), 5u);
    EXPECT_EQ(fresh.front().Actor.Ticket.Actor.Guid, 17u);
}

TEST(PveFormationPlannerTest, LevelCohortRejectsPartialMismatchedAndInvalidLevelData)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto windows = LevelWindows;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, std::span(windows).first(1), 1000).empty());
    std::swap(windows[0], windows[1]);
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).empty());
    windows = LevelWindows;
    windows[0].Minimum = 73;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).empty());
    windows[0] = {136, 0, 255};
    candidates.front().Actor.Level = 1;
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).size(), 5u);
    for (auto invalid : {0u, 256u})
    {
        candidates.front().Actor.Level = invalid;
        EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).empty());
    }
}

TEST(PveFormationPlannerTest, LevelCohortExcludesStaleUnavailableAndDuplicateMembers)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    std::reverse(candidates.begin(), candidates.end());
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 2501).empty());
    candidates.front().Actor.FormationAvailability = Readiness::Unknown;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    candidates.front().Actor.FormationAvailability = Readiness::Ready;
    candidates.front().Capacity = Readiness::NotReady;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    candidates.front().Capacity = Readiness::Ready;
    auto party = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(party.size(), 5u);
    EXPECT_EQ(party[2].Actor.Ticket.Actor.Guid, 3u);
    candidates.push_back(party[2]);
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
}

TEST(PveFormationPlannerTest, RaidTemplatesRotateOnlySupportedModesAndDistributeEveryRole)
{
    for (auto map : {249u, 533u, 603u, 615u, 616u, 624u, 631u, 649u, 724u})
    {
        std::uint8_t cursor = 0;
        auto modes = map == 631 || map == 649 || map == 724 ? 4u : 2u;
        for (unsigned index = 0; index < modes * 2; ++index)
        {
            auto request = NextPveRaidFormationRequest(map, 1, cursor);
            ASSERT_TRUE(request) << map;
            EXPECT_TRUE(request->Raid);
            EXPECT_FALSE(request->Random);
            EXPECT_EQ(request->ProfileId, map);
            EXPECT_EQ(request->Map, map);
            EXPECT_EQ(request->Difficulty, index % modes);
            bool large = index % 2;
            auto groups = large ? 5u : 2u;
            ASSERT_EQ(request->Roles.size(), groups * 5);
            std::array<unsigned, 5> members{}, tanks{}, healers{};
            for (auto const& slot : request->Roles)
            {
                ASSERT_TRUE(slot.Subgroup);
                ASSERT_LT(*slot.Subgroup, groups);
                ++members[*slot.Subgroup];
                tanks[*slot.Subgroup] += slot.AssignedRole == Role::Tank;
                healers[*slot.Subgroup] += slot.AssignedRole == Role::Healer;
            }
            unsigned totalTanks = 0, totalHealers = 0;
            for (unsigned group = 0; group < groups; ++group)
            {
                EXPECT_EQ(members[group], 5u);
                EXPECT_LE(tanks[group], 1u);
                EXPECT_GE(healers[group], 1u);
                EXPECT_LE(healers[group], 2u);
                totalTanks += tanks[group];
                totalHealers += healers[group];
            }
            EXPECT_EQ(totalTanks, large && (map == 533 || map == 631 || map == 649) ? 3u : 2u);
            EXPECT_EQ(totalHealers, large ? 6u : 3u);
        }
    }
}

TEST(PveFormationPlannerTest, NaxxReservesTwoDistinctDamageControllersOnlyInTwentyFive)
{
    std::uint8_t cursor = 0;
    auto ten = NextPveRaidFormationRequest(533, 1, cursor);
    ASSERT_TRUE(ten);
    EXPECT_TRUE(RaidRequiredSpells(ten->Roles).empty());
    auto raid = NextPveRaidFormationRequest(533, 1, cursor);
    ASSERT_TRUE(raid);
    EXPECT_EQ(raid->Content, Readiness::NotReady);
    auto roots = RaidRequiredSpells(raid->Roles);
    EXPECT_EQ(roots, std::vector<std::uint32_t>{605});
    std::set<std::uint8_t> groups;
    for (auto const& slot : raid->Roles)
        if (slot.Required.contains(RaidMindControl))
        {
            EXPECT_EQ(slot.AssignedRole, Role::Damage);
            ASSERT_TRUE(slot.Subgroup);
            EXPECT_TRUE(groups.insert(*slot.Subgroup).second);
        }
    EXPECT_EQ(groups.size(), 2u);
    raid->Content = Readiness::Ready;
    auto candidates = Candidates(*raid);
    for (auto& member : candidates)
        member.Actor.Ticket.Query.Spells = roots;
    auto teach = [&](unsigned index)
    {
        auto& actor = candidates.at(index).Actor;
        actor.Class = CLASS_PRIEST;
        actor.Spells.push_back({AbilityFamily::Unknown, 605, 605, Readiness::Ready});
    };
    teach(3);  // A healer cannot fill a controller slot.
    teach(23);
    EXPECT_FALSE(PlanPveFormation(*raid, candidates, 1000).Proposal);
    teach(24);
    auto result = PlanPveFormation(*raid, candidates, 1000);
    ASSERT_TRUE(result.Proposal);
    for (auto const& assignment : result.Composition.Assignments)
        if (raid->Roles.at(assignment.Slot - 1).Required.contains(RaidMindControl))
            EXPECT_TRUE(assignment.Guid == 24 || assignment.Guid == 25);
    candidates.back().Actor.Spells.front().Knowledge = Readiness::Unknown;
    EXPECT_FALSE(PlanPveFormation(*raid, candidates, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RaidTidePlacementUsesReadyReservesAndCoversDistinctHealerGroups)
{
    std::uint8_t cursor = 0;
    for (unsigned mode = 0; mode < 4; ++mode)
    {
        auto request = NextPveRaidFormationRequest(631, 1, cursor);
        ASSERT_TRUE(request);
        request->Content = Readiness::Ready;
        auto candidates = Candidates(*request);
        auto first = std::find_if(candidates.begin(), candidates.end(),
                                  [](auto const& member) { return member.Actor.CandidateRole == Role::Healer; });
        ASSERT_NE(first, candidates.end());
        auto healer = *first;
        healer.Actor.Class = CLASS_SHAMAN;
        healer.Actor.CombatStrategies = {"resto"};
        healer.Actor.Spells.push_back({AbilityFamily::ManaTide, 16190, 16190, Readiness::Ready});
        for (auto guid : {101u, 102u})
        {
            healer.Actor.Ticket.Actor.Guid = guid;
            candidates.push_back(healer);
        }
        auto check = [&](unsigned expected)
        {
            auto result = PlanPveFormation(*request, candidates, 1000);
            ASSERT_TRUE(result.Proposal);
            std::set<std::uint8_t> covered;
            std::array<unsigned, 5> healers{};
            for (auto const& member : result.Proposal->Reservation.Participants)
                if (member.Role == PveMemberRole::Healer)
                {
                    ++healers.at(member.Subgroup);
                    if (member.Guid >= 101)
                        EXPECT_TRUE(covered.insert(member.Subgroup).second);
                }
            EXPECT_EQ(covered.size(), expected);
            if (expected)
                for (std::uint8_t group = 0; group < healers.size(); ++group)
                    if (healers[group] > 1)
                        EXPECT_TRUE(covered.contains(group));
            CapabilityKey tide{CapabilityKind::SupportAbility, static_cast<std::uint32_t>(AbilityFamily::ManaTide)};
            EXPECT_EQ(std::count_if(result.Proposal->Roles.begin(), result.Proposal->Roles.end(),
                                    [&](auto const& slot) { return slot.Required.contains(tide); }),
                      expected);
            EXPECT_TRUE(RaidRequiredSpells(result.Proposal->Roles).empty());
        };
        // A pulse, wrong query, duplicate row or a different class must not claim a healer subgroup.
        auto& reserve = candidates.back().Actor;
        reserve.Spells.back().LearnedSpell = 39610;
        check(1);
        reserve.Spells.back().LearnedSpell = 16190;
        reserve.Spells.back().RequestedSpell = 39610;
        check(1);
        reserve.Spells.back().RequestedSpell = 16190;
        reserve.Spells.push_back(reserve.Spells.back());
        check(1);
        reserve.Spells.pop_back();
        reserve.Class = CLASS_PRIEST;
        reserve.CombatStrategies = {"holy"};
        check(1);
        reserve.Class = CLASS_SHAMAN;
        reserve.CombatStrategies = {"resto"};
        check(2);
        candidates.back().Capacity = Readiness::Unknown;
        check(1);
        candidates[candidates.size() - 2].Actor.Ticket.Actor.Human = true;
        check(0);
    }
}

namespace
{
void AddRedirectReserve(std::vector<PveFormationCandidate>& pool, std::uint64_t guid, AbilityFamily family)
{
    auto spare = *std::find_if(pool.begin(), pool.end(),
                               [](auto const& member) { return member.Actor.CandidateRole == Role::Damage; });
    auto& actor = spare.Actor;
    actor.Ticket.Actor = {guid, guid + 1, guid + 2, false};
    actor.ActiveSpec = 1;
    actor.Class = family == AbilityFamily::Misdirection ? CLASS_HUNTER : CLASS_ROGUE;
    actor.CombatStrategies = {family == AbilityFamily::Misdirection ? "mm" : "combat"};
    auto id = FindSupportAbility(family)->CanonicalSpell;
    actor.Spells = {{family, id, id, Readiness::Ready}};
    spare.Applicant.reset();
    pool.push_back(std::move(spare));
}

bool HasRaidMember(PveFormationDecision const& plan, std::uint64_t guid)
{
    return std::any_of(plan.Composition.Assignments.begin(), plan.Composition.Assignments.end(),
                       [&](auto const& member) { return member.Guid == guid; });
}
}  // namespace

TEST(PveFormationPlannerTest, RaidGuardianPrefersActiveTalentAndPreservesTideAndRedirects)
{
    std::uint8_t cursor = 0;
    for (unsigned mode = 0; mode < 4; ++mode)
    {
        auto request = NextPveRaidFormationRequest(631, 1, cursor);
        ASSERT_TRUE(request);
        request->Content = Readiness::Ready;
        auto pool = LevelCandidates(*request);
        auto healer = std::find_if(pool.begin(), pool.end(),
                                   [](auto const& member) { return member.Actor.CandidateRole == Role::Healer; });
        ASSERT_NE(healer, pool.end());
        auto spare = *healer;
        spare.Applicant.reset();
        auto tide = healer->Actor.Ticket.Actor.Guid;
        healer->Actor.Class = CLASS_SHAMAN;
        healer->Actor.CombatStrategies = {"resto"};
        healer->Actor.Spells.push_back({AbilityFamily::ManaTide, 16190, 16190, Readiness::Ready});
        auto& actor = spare.Actor;
        actor.Class = CLASS_PALADIN;
        actor.CombatStrategies = {"holy"};
        actor.Spells = {{AbilityFamily::DivineSacrifice, 64205, 64205, Readiness::Ready}};
        actor.Ticket.Actor = {101, 102, 103, false};
        pool.push_back(spare);
        actor.Spells.push_back({AbilityFamily::DivineGuardian, 64205, 64205, Readiness::Ready});
        for (auto guid : {102u, 103u, 104u})
        {
            actor.Ticket.Actor = {guid, guid + 1, guid + 2, false};
            pool.push_back(spare);
        }
        pool[pool.size() - 3].Actor.Spells.push_back(actor.Spells.back());
        AddRedirectReserve(pool, 201, AbilityFamily::Misdirection);
        AddRedirectReserve(pool, 301, AbilityFamily::TricksOfTheTrade);
        auto plan = PlanPveFormation(*request, pool, 1000);
        ASSERT_TRUE(plan.Proposal);
        EXPECT_TRUE(HasRaidMember(plan, tide));
        EXPECT_TRUE(HasRaidMember(plan, 201));
        EXPECT_TRUE(HasRaidMember(plan, 301));
        EXPECT_FALSE(HasRaidMember(plan, 101));
        EXPECT_FALSE(HasRaidMember(plan, 102));
        EXPECT_TRUE(HasRaidMember(plan, 103));
        EXPECT_EQ(HasRaidMember(plan, 104), request->Roles.size() == 25);
        for (auto const& member : plan.Composition.Assignments)
            if (member.Guid == 103 || member.Guid == 104)
                EXPECT_EQ(member.AssignedRole, Role::Healer);
        auto applicants = RaidApplicants(pool, request->Difficulty);
        PveRaidEntryWindow window{631, request->Difficulty, static_cast<std::uint32_t>(request->Roles.size()), 2};
        auto entry = [&]() { return PlanPveRaidEntry(*request, pool, window, applicants, 1000, false); };
        auto admitted = entry();
        ASSERT_TRUE(admitted.Proposal);
        EXPECT_TRUE(HasRaidMember(admitted, 103));
        for (auto& applicant : applicants)
            if (applicant.Actor.Guid == 103 || applicant.Actor.Guid == 104)
                applicant.EntranceTrigger = 91;
        auto elsewhere = entry();
        ASSERT_TRUE(elsewhere.Proposal);
        EXPECT_FALSE(HasRaidMember(elsewhere, 103));
        EXPECT_FALSE(HasRaidMember(elsewhere, 104));
        for (auto& candidate : pool)
            if (candidate.Actor.Ticket.Actor.Guid == 103 || candidate.Actor.Ticket.Actor.Guid == 104)
                candidate.Capacity = Readiness::Unknown;
        auto blocked = PlanPveFormation(*request, pool, 1000);
        ASSERT_TRUE(blocked.Proposal);
        EXPECT_FALSE(HasRaidMember(blocked, 103));
        EXPECT_FALSE(HasRaidMember(blocked, 104));
    }
}

TEST(PveFormationPlannerTest, PrefersBothRaidRedirectsBeforeBackupsWithoutRebindingSpecialistSlots)
{
    std::uint8_t cursor = 0;
    for (unsigned mode = 0; mode < 4; ++mode)
    {
        auto request = NextPveRaidFormationRequest(631, 1, cursor);
        ASSERT_TRUE(request);
        request->Content = Readiness::Ready;
        auto pool = LevelCandidates(*request);
        auto count = pool.size();
        auto healer = std::find_if(pool.begin(), pool.end(),
                                   [](auto const& member) { return member.Actor.CandidateRole == Role::Healer; });
        ASSERT_NE(healer, pool.end());
        healer->Actor.Class = CLASS_SHAMAN;
        healer->Actor.CombatStrategies = {"resto"};
        healer->Actor.Spells.push_back({AbilityFamily::ManaTide, 16190, 16190, Readiness::Ready});
        auto original = PlanPveFormation(*request, pool, 1000);
        ASSERT_TRUE(original.Proposal);
        for (auto guid : {102u, 101u, 103u})
            AddRedirectReserve(pool, guid, AbilityFamily::Misdirection);
        for (auto guid : {202u, 201u, 203u})
            AddRedirectReserve(pool, guid, AbilityFamily::TricksOfTheTrade);
        std::reverse(pool.begin(), pool.end());
        auto plan = PlanPveFormation(*request, pool, 1000);
        ASSERT_TRUE(plan.Proposal);
        ASSERT_EQ(plan.Composition.Assignments.size(), count);
        ASSERT_EQ(plan.Proposal->Actors.size(), count);
        ASSERT_EQ(plan.Proposal->Reservation.Participants.size(), count);
        ASSERT_EQ(plan.Proposal->Composition.Assignments.size(), count);
        EXPECT_EQ(plan.Proposal->LeaderGuid, original.Proposal->LeaderGuid);
        EXPECT_TRUE(HasRaidMember(plan, 101));
        EXPECT_TRUE(HasRaidMember(plan, 201));
        EXPECT_EQ(HasRaidMember(plan, 102), count == 25);
        EXPECT_EQ(HasRaidMember(plan, 202), count == 25);
        EXPECT_FALSE(HasRaidMember(plan, 103));
        EXPECT_FALSE(HasRaidMember(plan, 203));
        std::set<std::uint64_t> seen;
        for (std::size_t i = 0; i < count; ++i)
        {
            auto const& assignment = plan.Composition.Assignments[i];
            auto const& actor = plan.Proposal->Actors[i];
            auto const& lease = plan.Proposal->Reservation.Participants[i];
            auto const& role = plan.Proposal->Roles.at(i);
            EXPECT_TRUE(seen.insert(assignment.Guid).second);
            EXPECT_EQ(assignment.Guid, plan.Proposal->Composition.Assignments[i].Guid);
            EXPECT_EQ(assignment.Guid, actor.Ticket.Actor.Guid);
            EXPECT_EQ(assignment.Guid, lease.Guid);
            EXPECT_EQ(actor.Ticket.Actor.SessionEpoch, lease.SessionEpoch);
            EXPECT_EQ(actor.Ticket.Actor.AiEpoch, lease.AiEpoch);
            EXPECT_EQ(actor.ActiveSpec, assignment.Loadout);
            EXPECT_FALSE(assignment.NeedsActivation);
            EXPECT_EQ(assignment.Slot, role.Slot);
            EXPECT_EQ(assignment.AssignedRole, role.AssignedRole);
            EXPECT_EQ(actor.CandidateRole, role.AssignedRole);
            EXPECT_EQ(lease.Subgroup, original.Proposal->Reservation.Participants[i].Subgroup);
            if (role.AssignedRole != Role::Damage)
                EXPECT_EQ(assignment.Guid, original.Composition.Assignments[i].Guid);
            else
                EXPECT_TRUE(role.Required.empty());
        }
    }
}

TEST(PveFormationPlannerTest, SurplusRaidRedirectsYieldToMissingFamilyButKeepUniqueSupport)
{
    for (auto count : {10u, 25u})
        for (auto family : {AbilityFamily::Misdirection, AbilityFamily::TricksOfTheTrade})
        {
            auto request = Request(count);
            auto pool = LevelCandidates(request);
            auto missing = family == AbilityFamily::Misdirection ? AbilityFamily::TricksOfTheTrade
                                                                  : AbilityFamily::Misdirection;
            for (unsigned i = 0; i < count; ++i)
                if (pool[i].Actor.CandidateRole == Role::Damage)
                {
                    AddRedirectReserve(pool, pool[i].Actor.Ticket.Actor.Guid, family);
                    pool[i] = pool.back();
                    pool.pop_back();
                }
            ASSERT_EQ(pool.back().Actor.CandidateRole, Role::Damage);
            auto interrupt = family == AbilityFamily::Misdirection ? 34490u : 1766u;
            pool.back().Actor.Spells.push_back({AbilityFamily::Unknown, interrupt, interrupt, Readiness::Ready});
            AddRedirectReserve(pool, 101, missing);
            AddRedirectReserve(pool, 102, missing);
            AddRedirectReserve(pool, 103, missing);
            std::reverse(pool.begin(), pool.end());
            auto plan = PlanPveFormation(request, pool, 1000);
            ASSERT_TRUE(plan.Proposal);
            EXPECT_TRUE(HasRaidMember(plan, count));
            EXPECT_TRUE(HasRaidMember(plan, 101));
            EXPECT_EQ(HasRaidMember(plan, 102), count == 25);
            EXPECT_FALSE(HasRaidMember(plan, 103));
        }
}

TEST(PveFormationPlannerTest, KeepsNaxxControllersAndRejectsAnUnformableHardAssignmentDespiteRedirectReserves)
{
    std::uint8_t cursor = 1;
    auto request = NextPveRaidFormationRequest(533, 1, cursor);
    ASSERT_TRUE(request);
    request->Content = Readiness::Ready;
    auto pool = LevelCandidates(*request);
    ASSERT_EQ(pool.size(), 25u);
    for (auto& member : pool)
        member.Actor.Ticket.Query.Spells = {605};
    for (auto i : {23u, 24u})
    {
        pool[i].Actor.Class = CLASS_PRIEST;
        pool[i].Actor.Spells.push_back({AbilityFamily::Unknown, 605, 605, Readiness::Ready});
    }
    AddRedirectReserve(pool, 101, AbilityFamily::Misdirection);
    AddRedirectReserve(pool, 201, AbilityFamily::TricksOfTheTrade);
    auto plan = PlanPveFormation(*request, pool, 1000);
    ASSERT_TRUE(plan.Proposal);
    EXPECT_TRUE(HasRaidMember(plan, 101));
    EXPECT_TRUE(HasRaidMember(plan, 201));
    for (auto const& assignment : plan.Composition.Assignments)
        if (request->Roles.at(assignment.Slot - 1).Required.contains(RaidMindControl))
            EXPECT_TRUE(assignment.Guid == 24 || assignment.Guid == 25);
    pool[24].Actor.Spells.front().Knowledge = Readiness::Unknown;
    EXPECT_FALSE(PlanPveFormation(*request, pool, 1000).Proposal);
}

TEST(PveFormationPlannerTest, RedirectsNeverCostTheLastKnownAbilityEvenAfterAnEarlierSwap)
{
    auto request = Request(10);
    auto pool = LevelCandidates(request);
    pool[5].Actor.Spells.push_back({AbilityFamily::Rebirth, 48477, 48477, Readiness::Ready});
    pool[6].Actor.Spells.push_back({AbilityFamily::DivineSacrifice, 64205, 64205, Readiness::Ready});
    pool[7].Actor.Spells.push_back({AbilityFamily::Unknown, 116, 42842, Readiness::Ready});
    for (auto i : {8u, 9u})
        pool[i].Actor.Spells.push_back({AbilityFamily::Heroism, 32182, 32182, Readiness::Ready});
    AddRedirectReserve(pool, 101, AbilityFamily::Misdirection);
    AddRedirectReserve(pool, 201, AbilityFamily::TricksOfTheTrade);
    auto plan = PlanPveFormation(request, pool, 1000);
    ASSERT_TRUE(plan.Proposal);
    for (auto guid : {6u, 7u, 8u, 9u, 101u})
        EXPECT_TRUE(HasRaidMember(plan, guid));
    EXPECT_FALSE(HasRaidMember(plan, 10));
    EXPECT_FALSE(HasRaidMember(plan, 201));
}

TEST(PveFormationPlannerTest, UnverifiedRedirectsAndUnrelatedDestinationsCannotDisplaceEligibleDamage)
{
    auto request = Request(10);
    auto pool = LevelCandidates(request);
    for (unsigned guid = 101; guid <= 108; ++guid)
        AddRedirectReserve(pool, guid, AbilityFamily::Misdirection);
    pool[10].Actor.Spells.front().Knowledge = Readiness::Unknown;
    pool[11].Actor.Spells.front().LearnedSpell = 57934;
    pool[12].Actor.Class = CLASS_MAGE;
    pool[13].Actor.Spells.push_back(pool[13].Actor.Spells.front());
    pool[14].Actor.ControllerGuid = 2;
    pool[15].Capacity = Readiness::Unknown;
    pool[16].Actor.Ticket.SampledAt = 1001;
    pool[17].Actor.FormationAvailability = Readiness::Unknown;
    auto plan = PlanPveFormation(request, pool, 1000);
    ASSERT_TRUE(plan.Proposal);
    for (auto const& member : plan.Composition.Assignments)
        EXPECT_LE(member.Guid, 10u);

    AddRedirectReserve(pool, 201, AbilityFamily::TricksOfTheTrade);
    auto applicants = RaidApplicants(pool, 0);
    PveRaidEntryWindow window{631, 0, 10, 2};
    applicants.back().EntranceTrigger = 55;
    auto entry = [&] { return PlanPveRaidEntry(request, pool, window, applicants, 1000, false); };
    auto separate = entry();
    ASSERT_TRUE(separate.Proposal);
    EXPECT_FALSE(HasRaidMember(separate, 201));
    applicants.back().EntranceTrigger = 56;
    EXPECT_TRUE(HasRaidMember(entry(), 201));
}

TEST(PveFormationPlannerTest, RaidDiscoveryCursorsStayIndependentAndRejectInvalidSources)
{
    std::uint8_t icc = 0, naxx = 0;
    ASSERT_TRUE(NextPveRaidFormationRequest(631, 1, icc));
    ASSERT_TRUE(NextPveRaidFormationRequest(631, 1, icc));
    ASSERT_TRUE(NextPveRaidFormationRequest(533, 1, naxx));
    EXPECT_EQ(icc, 2u);
    EXPECT_EQ(naxx, 1u);
    EXPECT_FALSE(NextPveRaidFormationRequest(574, 1, icc));
    EXPECT_FALSE(NextPveRaidFormationRequest(631, 2, icc));
    EXPECT_FALSE(NextPveRaidFormationRequest(0, 1, icc));
    EXPECT_EQ(icc, 2u);
    std::uint8_t invalid = 4;
    EXPECT_FALSE(NextPveRaidFormationRequest(631, 1, invalid));
    EXPECT_EQ(invalid, 4u);
}

TEST(PveFormationPlannerTest, RaidTemplatesRequireIndependentContentAndCapacityBeforeAProposal)
{
    std::uint8_t cursor = 0;
    for (unsigned mode = 0; mode < 4; ++mode)
    {
        auto request = NextPveRaidFormationRequest(631, 1, cursor);
        ASSERT_TRUE(request);
        auto candidates = Candidates(*request);
        EXPECT_EQ(request->Content, Readiness::NotReady);
        EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
        request->Content = Readiness::Ready;  // Supplied test content only.
        candidates.back().Capacity = Readiness::Unknown;
        EXPECT_FALSE(PlanPveFormation(*request, candidates, 1000).Proposal);
        candidates.back().Capacity = Readiness::Ready;
        auto plan = PlanPveFormation(*request, candidates, 1000);
        ASSERT_TRUE(plan.Proposal);
        EXPECT_TRUE(plan.Proposal->Raid);
        EXPECT_FALSE(plan.Proposal->Reservation.Run.Control.IsValid());
        EXPECT_EQ(plan.Proposal->Reservation.Run.Difficulty, mode);
        std::array<unsigned, 5> subgroups{};
        for (auto const& member : plan.Proposal->Reservation.Participants)
        {
            ASSERT_LT(member.Subgroup, subgroups.size());
            ++subgroups[member.Subgroup];
        }
        auto groups = mode % 2 ? 5u : 2u;
        EXPECT_EQ(std::count(subgroups.begin(), subgroups.end(), 5u), groups);
    }
}

TEST(PveFormationPlannerTest, FinderItemLevelAndLevelMustPassOnTheSameEnabledDestination)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory(true));
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto windows = LevelWindows;
    windows[1].MinimumItemLevel = 200;
    candidates.front().Applicant->AverageItemLevel = 199.99f;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).empty());
    candidates.front().Applicant->AverageItemLevel = 200.0f;
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).size(), 5u);
    windows[1].Enabled = false;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, windows, 1000).empty());
    EXPECT_EQ(request->Random->Category.Slots.size(), 2u);
    EXPECT_EQ(request->Random->Coverage.size(), 2u);
}

TEST(PveFormationPlannerTest, FinderSelectionUsesCurrentSessionAndRequiresTheLeaderDifficulty)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory(true));
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto& tank = candidates.front();
    tank.Applicant->DungeonDifficulty = 0;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    tank.Applicant->DungeonDifficulty = 1;
    candidates.back().Applicant->DungeonDifficulty = 0;
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).size(), 5u);
    ++tank.Applicant->Actor.SessionEpoch;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    tank.Applicant->Actor = tank.Actor.Ticket.Actor;
    tank.Applicant->Expansion = 1;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
}

TEST(PveFormationPlannerTest, FinderSelectionKeepsFactionPoolsSeparateUntilCrossFactionGroupsAreAllowed)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    candidates[1].Applicant->Team = TEAM_HORDE;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    EXPECT_EQ(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000, true).size(), 5u);
    auto healer = candidates[1];
    healer.Actor.Ticket.Actor.Guid = 22;
    healer.Applicant->Actor = healer.Actor.Ticket.Actor;
    healer.Applicant->Team = TEAM_ALLIANCE;
    candidates.push_back(healer);
    auto party = SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000);
    ASSERT_EQ(party.size(), 5u);
    EXPECT_EQ(party[1].Actor.Ticket.Actor.Guid, 22u);
    EXPECT_FALSE(PlanPveFormation(*request, party, 1000).Proposal);
}

TEST(PveFormationPlannerTest, FinderSelectionRejectsUnknownOrMalformedNativeFacts)
{
    auto request = BuildPveRandomFormationRequest(RandomFormationCategory());
    ASSERT_TRUE(request);
    auto candidates = LevelCandidates(*request);
    auto& source = candidates.back().Applicant;
    for (auto value : {-1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        source->AverageItemLevel = value;
        EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
    }
    source->AverageItemLevel = 200.0f;
    source->Team = TEAM_NEUTRAL;
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000, true).empty());
    source.reset();
    EXPECT_TRUE(SelectPveRandomLevelCohort(*request, candidates, LevelWindows, 1000).empty());
}

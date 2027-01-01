/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveNativeLevelRequirements.h"
#include "PvePullReadiness.h"
#include "PveUkForgeDamage.h"

using namespace PlayerbotPve;

namespace
{
PveMemberPullPolicy Policy(Role role = Role::Tank)
{
    PveMemberPullPolicy policy;
    policy.Actor = {1, 2, 3, false};
    policy.SnapshotGeneration = 4;
    policy.ProfileId = policy.MapId = 574;
    policy.ProfileVersion = 1;
    policy.GroupGuid = 5;
    policy.InstanceId = 6;
    policy.PhaseMask = 1;
    policy.AssignedRole = role;
    policy.RequiredEquipment = {0, 15};
    return policy;
}

PveReadinessSnapshot Snapshot(PveMemberPullPolicy const& policy)
{
    PveReadinessSnapshot snapshot;
    snapshot.Ticket = {
        policy.Actor, {policy.ProfileId, policy.ProfileVersion, {}, {}}, policy.SnapshotGeneration, 1, 100};
    snapshot.GroupGuid = policy.GroupGuid;
    snapshot.MapId = policy.MapId;
    snapshot.InstanceId = policy.InstanceId;
    snapshot.PhaseMask = policy.PhaseMask;
    snapshot.Level = 80;
    snapshot.Alive = true;
    snapshot.Health = snapshot.MaximumHealth = 100;
    snapshot.Mana = snapshot.MaximumMana = 100;
    snapshot.TalentData = Readiness::Ready;
    snapshot.ActiveTalentPoints = 71;
    for (auto slot : policy.RequiredEquipment)
    {
        auto& item = snapshot.Equipment[slot];
        item.Guid = item.Entry = slot + 1;
        item.TemplateKnown = true;
        item.NativeUseError = 0;
        item.Durability = item.MaximumDurability = 100;
    }
    return snapshot;
}

PveNativeReadinessChecks NativeReady()
{
    return {Readiness::Ready, Readiness::Ready, Readiness::Ready, Readiness::Ready,
            Readiness::Ready, Readiness::Ready, Readiness::Ready, Readiness::Ready};
}

bool Has(PveMemberReadinessReport const& report, PveReadinessReason reason)
{
    return std::any_of(report.Issues.begin(), report.Issues.end(),
                       [reason](auto const& issue) { return issue.Reason == reason; });
}
}  // namespace

TEST(PvePullReadinessTest, ARevokedNativeWitnessCannotPassEvenWithOtherwiseReadyFactsAndChecks)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    PveAuthoritySource source;
    snapshot.Authority = source.Capture();
    ASSERT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    source.Revoke();
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::StaleObservation));
}

TEST(PvePullReadinessTest, FreshHealthyGearedActorsStillNeedEverySeparateNativeHardCheck)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    auto report = EvaluatePveMember(snapshot, policy, {}, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_EQ(report.Issues.size(), 7u);
    EXPECT_TRUE(Has(report, PveReadinessReason::NativeAdmission));
    EXPECT_TRUE(Has(report, PveReadinessReason::PerformanceBudget));
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    auto native = NativeReady();
    native.SafeMuster = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, native, 100).State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, TankAndHealerHealthAndHealerManaRespectTheAgreedBoundaries)
{
    for (auto role : {Role::Tank, Role::Healer})
    {
        auto policy = Policy(role);
        auto snapshot = Snapshot(policy);
        snapshot.Health = 89;
        EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
        snapshot.Health = 90;
        snapshot.Mana = role == Role::Healer ? 70 : 0;
        EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
        if (role == Role::Healer)
        {
            snapshot.Mana = 69;
            EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
        }
    }
}

TEST(PvePullReadinessTest, DamageManaIsRequiredOnlyForManaRolesAndPoliciesCanOnlyTightenThresholds)
{
    auto policy = Policy(Role::Damage);
    auto snapshot = Snapshot(policy);
    snapshot.Health = 80;
    snapshot.Mana = snapshot.MaximumMana = 0;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    policy.ManaDamage = true;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    snapshot.MaximumMana = 100;
    snapshot.Mana = 39;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    snapshot.Mana = 40;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    policy.MinimumHealthPercent = policy.MinimumManaPercent = 1;
    snapshot.Health = 79;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    snapshot.Health = 80;
    policy.MinimumManaPercent = 60;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, EmptyTalentMissingGearAndBrokenOptionalEquipmentBlockAPull)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    snapshot.ActiveTalentPoints = 0;
    snapshot.Equipment[0] = {};
    snapshot.Equipment[16].Entry = 10;
    snapshot.Equipment[16].MaximumDurability = 100;
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::MissingTalents));
    EXPECT_TRUE(Has(report, PveReadinessReason::MissingEquipment));
    EXPECT_TRUE(Has(report, PveReadinessReason::BrokenEquipment));
    snapshot = Snapshot(policy);
    snapshot.Equipment[0].TemplateKnown = false;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
}

TEST(PvePullReadinessTest, SessionProfileGenerationAndLocationChangesDoNotReuseOldReadiness)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 1601).State, Readiness::Unknown);
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 99).State, Readiness::Unknown);
    EXPECT_EQ(EvaluatePveMember(std::nullopt, policy, NativeReady(), 100).State, Readiness::Unknown);
    ++policy.SnapshotGeneration;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    policy = Policy();
    ++snapshot.Ticket.Actor.SessionEpoch;
    EXPECT_TRUE(Has(EvaluatePveMember(snapshot, policy, NativeReady(), 100), PveReadinessReason::WrongIdentity));
    snapshot = Snapshot(policy);
    ++snapshot.Ticket.Query.ProfileVersion;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    snapshot = Snapshot(policy);
    ++snapshot.InstanceId;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, MissingUnknownHeldAndDelayedSpellsRemainDifferentCases)
{
    auto policy = Policy();
    policy.RequiredSpells = {{AbilityFamily::ManaTide, 0, true, true}};
    auto snapshot = Snapshot(policy);
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    PveSpellFact tide;
    tide.Family = AbilityFamily::ManaTide;
    tide.LearnedSpell = 16190;
    tide.Knowledge = Readiness::NotReady;
    snapshot.Spells.push_back(tide);
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    auto& spell = snapshot.Spells[0];
    spell.Knowledge = Readiness::Ready;
    spell.SchoolAvailability = Readiness::Ready;
    spell.Reagents = Readiness::Ready;
    spell.Power.emplace();
    spell.Power->Type = 0;
    spell.Equipment = spell.Tools = spell.Form = Readiness::Ready;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    spell.CooldownRemaining = 30000;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    policy.RequiredSpells[0].ReadyNow = false;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    spell.Reagents = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, HumanReadinessAndReagentCountsAreNeverInferredFromAliveStatus)
{
    auto policy = Policy();
    policy.Actor.Human = true;
    policy.Actor.AiEpoch = 0;
    policy.RequiredItems = {{17030, 2}};
    auto snapshot = Snapshot(policy);
    auto native = NativeReady();
    native.HumanReady = Readiness::Unknown;
    auto report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::HumanReady));
    EXPECT_TRUE(Has(report, PveReadinessReason::RequiredItem));
    snapshot.Items = {{17030, 1}};
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, native, 100).State, Readiness::NotReady);
    snapshot.Items[0].second = 2;
    native.HumanReady = Readiness::Ready;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, native, 100).State, Readiness::Ready);
}

TEST(PvePullReadinessTest, ADeadPausedOrCharmedActorCannotBeMadeReadyBySuccessfulExternalChecks)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    snapshot.Alive = false;
    snapshot.Paused = true;
    snapshot.CharmerGuid = 10;
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::Dead));
    EXPECT_TRUE(Has(report, PveReadinessReason::Paused));
    EXPECT_TRUE(Has(report, PveReadinessReason::NativeControl));
}

TEST(PvePullReadinessTest, NativeEquipmentUseFailureCannotBeHiddenByItemLevelOrOptionalSlot)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    auto& weapon = snapshot.Equipment[15];
    weapon.ItemLevel = 999;
    weapon.NativeUseError.reset();
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::EquipmentUse));
    weapon.NativeUseError = 1;
    report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    weapon.NativeUseError = 0;
    ASSERT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Equipment[12] = weapon;  // A non-required equipped trinket still contributes to the actual loadout.
    snapshot.Equipment[12].NativeUseError = 1;
    report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::EquipmentUse));
}

TEST(PvePullReadinessTest, ImpossibleEquipmentDurabilityIsUnknownAndNondurableItemsRemainValid)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    snapshot.Equipment[0].Durability = 101;
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::EquipmentIntegrity));
    snapshot.Equipment[0].Durability = snapshot.Equipment[0].MaximumDurability = 0;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
}

TEST(PvePullReadinessTest, SpellEquipmentAndToolsAreRequiredEvenWhenConsumableReagentsAreOptional)
{
    auto policy = Policy();
    policy.RequiredSpells = {{AbilityFamily::ManaTide, 0, true, false}};
    auto snapshot = Snapshot(policy);
    PveSpellFact spell;
    spell.Family = AbilityFamily::ManaTide;
    spell.LearnedSpell = 16190;
    spell.Knowledge = Readiness::Ready;
    spell.SchoolAvailability = Readiness::Ready;
    spell.CooldownRemaining = 0;
    spell.Reagents = Readiness::NotReady;
    spell.Power.emplace();
    spell.Power->Type = 0;
    spell.Tools = spell.Form = Readiness::Ready;
    spell.SchoolAvailability = Readiness::Ready;
    snapshot.Spells.push_back(spell);
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::SpellEquipment));
    auto& observed = snapshot.Spells.front();
    observed.Equipment = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    observed.Equipment = Readiness::Ready;
    ASSERT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    observed.Tools = Readiness::NotReady;
    report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::SpellTools));
    observed.Tools = Readiness::Unknown;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
}

TEST(PvePullReadinessTest, RequiredSpellPowerDistinguishesCurrentFundingFromUnknownAndFutureCosts)
{
    auto policy = Policy();
    policy.RequiredSpells = {{AbilityFamily::ManaTide, 0, true, true}};
    auto snapshot = Snapshot(policy);
    PveSpellFact spell;
    spell.Family = AbilityFamily::ManaTide;
    spell.LearnedSpell = 16190;
    spell.Knowledge = spell.Reagents = spell.Equipment = spell.Tools = spell.Form = Readiness::Ready;
    spell.CooldownRemaining = 0;
    spell.SchoolAvailability = Readiness::Ready;
    snapshot.Spells.push_back(spell);
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::SpellPower));
    auto& power = snapshot.Spells.front().Power.emplace();
    power.Type = 0;
    power.Maximum = power.CostUpperBound = 100;
    power.Current = 99;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    power.Current = 100;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    power.Current = 99;
    policy.RequiredSpells.front().ReadyNow = false;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    power.Type = -1;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
}

TEST(PvePullReadinessTest, RequiredSpellSchoolAvailabilityRemainsIndependentFromCooldownsAndFutureKnowledge)
{
    auto policy = Policy();
    policy.RequiredSpells = {{AbilityFamily::Unknown, 2060, true, true}};
    auto snapshot = Snapshot(policy);
    PveSpellFact spell;
    spell.RequestedSpell = spell.LearnedSpell = 2060;
    spell.Knowledge = spell.Reagents = spell.Equipment = spell.Tools = spell.Form = Readiness::Ready;
    spell.CooldownRemaining = 0;
    spell.Power.emplace();
    spell.Power->Type = 0;
    snapshot.Spells.push_back(spell);
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::SpellSchoolLock));
    snapshot.Spells[0].SchoolAvailability = Readiness::NotReady;
    report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::SpellSchoolLock));
    EXPECT_FALSE(Has(report, PveReadinessReason::SpellCooldown));
    policy.RequiredSpells[0].ReadyNow = false;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Spells[0].SchoolAvailability = Readiness::Unknown;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    policy.RequiredSpells[0].ReadyNow = true;
    snapshot.Spells[0].SchoolAvailability = Readiness::Ready;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Spells[0].CooldownRemaining = 5000;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    RecordProperty("native_school_pull_policy_current_and_future_controls", 6);
}

TEST(PvePullReadinessTest, RequiredSpellFormNeedsKnownMetadataAndCurrentEligibilityForImmediateUse)
{
    auto policy = Policy();
    policy.RequiredSpells = {{AbilityFamily::Unknown, 871, true, true}};
    auto snapshot = Snapshot(policy);
    PveSpellFact spell;
    spell.RequestedSpell = spell.LearnedSpell = 871;
    spell.Knowledge = spell.Reagents = spell.Equipment = spell.Tools = Readiness::Ready;
    spell.Power.emplace();
    spell.Power->Type = 0;
    spell.CooldownRemaining = 0;
    spell.SchoolAvailability = Readiness::Ready;
    snapshot.Spells.push_back(spell);
    EXPECT_TRUE(Has(EvaluatePveMember(snapshot, policy, NativeReady(), 100), PveReadinessReason::SpellForm));
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    snapshot.Spells[0].Form = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    policy.RequiredSpells[0].ReadyNow = false;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Spells[0].Form = Readiness::Unknown;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Unknown);
    policy.RequiredSpells[0].ReadyNow = true;
    snapshot.Spells[0].Form = Readiness::Ready;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
}

namespace
{
void SupplyManaWorkFact(PveReadinessSnapshot& snapshot, std::uint32_t spell, std::uint32_t cost, std::uint32_t rate = 0)
{
    PveSpellFact fact;
    fact.RequestedSpell = fact.LearnedSpell = spell;
    fact.Knowledge = Readiness::Ready;
    fact.PowerWithoutDiscounts = SupportPowerBudget{0, cost, snapshot.Mana, snapshot.MaximumMana};
    fact.Power = SupportPowerBudget{0, 1, snapshot.Mana, snapshot.MaximumMana};
    fact.AuraPowerRate = SupportAuraPowerRate{0, rate};
    snapshot.Spells.push_back(fact);
}
}  // namespace

TEST(PvePullReadinessTest, ExplicitWorkloadCanBlockAHealthyHealerWhoseNextSingleCastIsAffordable)
{
    auto policy = Policy(Role::Healer);
    auto snapshot = Snapshot(policy);
    SupplyManaWorkFact(snapshot, 900500, 30);
    policy.ManaWorkload = PveManaWorkloadPolicy{{{AbilityFamily::Unknown, 900500, 3, 0}}, 20};
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::ManaWorkload));
    EXPECT_TRUE(snapshot.Spells.front().Power->IsAffordable());
    policy.ManaWorkload->Spells.front().Casts = 2;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    auto native = NativeReady();
    native.PerformanceBudget = Readiness::Unknown;
    report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::PerformanceBudget));
}

TEST(PvePullReadinessTest, WorkloadCountsEachMaintainedAuraAndRoundsItsUptimeUpToWholeNativeSeconds)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    SupplyManaWorkFact(snapshot, 900500, 10, 7);
    std::array<PveManaSpellWork, 1> demands{{{AbilityFamily::Unknown, 900500, 2, 1500, 3}}};
    auto cost = EstimatePveManaWorkloadCost(snapshot, demands);
    ASSERT_TRUE(cost);
    EXPECT_EQ(cost->CastMana, 20u);
    EXPECT_EQ(cost->AuraMana, 84u);
    EXPECT_EQ(cost->TotalMana, 104u);
    demands.front().AuraInstancesPerCast = 0;
    EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
    demands.front().AuraInstancesPerCast = 3;
    demands.front().AuraUptimePerCastMs = 0;
    EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
    EXPECT_EQ(snapshot.Mana, 100u);
}

TEST(PvePullReadinessTest, WorkloadPreservesTheRequestedManaReserveAndRejectsAnInconsistentCopiedPool)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    SupplyManaWorkFact(snapshot, 900500, 30);
    policy.ManaWorkload = PveManaWorkloadPolicy{{{AbilityFamily::Unknown, 900500, 3, 0}}, 10};
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Mana = 99;
    auto staleCost = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(staleCost.State, Readiness::Unknown);
    EXPECT_TRUE(Has(staleCost, PveReadinessReason::ManaWorkload));
    snapshot.Spells.front().PowerWithoutDiscounts->Current = 99;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
    policy.ManaWorkload->RemainingManaPercent = 101;
    auto invalid = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(invalid.State, Readiness::Unknown);
    EXPECT_TRUE(Has(invalid, PveReadinessReason::InvalidPolicy));
}

TEST(PvePullReadinessTest, MissingSpecialAllManaNonManaAndAmbiguousWorkloadInputsRemainUnknown)
{
    auto policy = Policy();
    auto original = Snapshot(policy);
    SupplyManaWorkFact(original, 900500, 30);
    std::array<PveManaSpellWork, 1> demands{{{AbilityFamily::Unknown, 900500, 2, 0}}};
    for (unsigned mutation = 0; mutation < 6; ++mutation)
    {
        SCOPED_TRACE(mutation);
        auto snapshot = original;
        auto& fact = snapshot.Spells.front();
        switch (mutation)
        {
            case 0:
                fact.AuraPowerRate.reset();
                break;
            case 1:
                fact.PowerWithoutDiscounts->ConsumesAll = true;
                break;
            case 2:
                fact.PowerWithoutDiscounts->Type = -2;
                break;
            case 3:
                fact.LearnedSpell = 0;
                break;
            case 4:
                snapshot.Spells.push_back(fact);
                break;
            case 5:
                fact.PowerWithoutDiscounts.reset();
                break;
        }
        EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
    }
    std::array<PveManaSpellWork, 2> duplicate{demands.front(), demands.front()};
    EXPECT_FALSE(EstimatePveManaWorkloadCost(original, duplicate));
}

TEST(PvePullReadinessTest, VeryLargeExplicitWorkloadsCannotWrapTheirAggregateManaCost)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    snapshot.Mana = snapshot.MaximumMana = std::numeric_limits<std::int32_t>::max();
    std::vector<PveManaSpellWork> demands;
    for (std::uint32_t id = 900500; id < 900503; ++id)
    {
        SupplyManaWorkFact(snapshot, id, snapshot.Mana);
        demands.push_back({AbilityFamily::Unknown, id, std::numeric_limits<std::uint32_t>::max(), 0});
    }
    EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
    demands.resize(1);
    auto large = EstimatePveManaWorkloadCost(snapshot, demands);
    ASSERT_TRUE(large);
    EXPECT_GT(large->TotalMana, std::numeric_limits<std::uint32_t>::max());
    demands.front().AuraUptimePerCastMs = 3600001;
    EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
}

TEST(PvePullReadinessTest, AffordableWorkloadCannotOverrideActorRevocationOrObservationAge)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    SupplyManaWorkFact(snapshot, 900500, 10);
    policy.ManaWorkload = PveManaWorkloadPolicy{{{AbilityFamily::Unknown, 900500, 2, 0}}, 10};
    PveAuthoritySource source;
    snapshot.Authority = source.Capture();
    ASSERT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 1601).State, Readiness::Unknown);
    source.Revoke();
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, SupportFamilyWorkloadsResolveTheirActualRankAndDoNotCountAGenericAliasTwice)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    auto const& ability = SupportAbilityDefinitions.front();
    SupplyManaWorkFact(snapshot, ability.CanonicalSpell, 30);
    snapshot.Spells.front().Family = ability.Family;
    std::vector<PveManaSpellWork> demands{{ability.Family, 0, 2, 0}};
    auto cost = EstimatePveManaWorkloadCost(snapshot, demands);
    ASSERT_TRUE(cost);
    EXPECT_EQ(cost->TotalMana, 60u);
    auto alias = snapshot.Spells.front();
    alias.Family = AbilityFamily::Unknown;
    alias.RequestedSpell = 900501;
    snapshot.Spells.push_back(alias);
    demands.push_back({AbilityFamily::Unknown, 900501, 1, 0});
    EXPECT_FALSE(EstimatePveManaWorkloadCost(snapshot, demands));
}

namespace
{
PveReadinessSnapshot DamageSnapshot(PveMemberPullPolicy const& policy)
{
    auto snapshot = Snapshot(policy);
    snapshot.Combat.Data = Readiness::Ready;
    snapshot.Combat.CastTimeMultiplier = 1.0f;
    return snapshot;
}
}  // namespace

TEST(PvePullReadinessTest, ExplicitDamageWorkloadPreservesTheRequestedLivingReserve)
{
    auto policy = Policy();
    auto snapshot = DamageSnapshot(policy);
    policy.DamageWorkload = PveDamageWorkloadPolicy{{{45, 2, 83, PveDamageMitigation::Armor}}, 10};
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
    snapshot.Health = 99;
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::DamageWorkload));
    EXPECT_EQ(snapshot.Health, 99u);
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadNeverSubstitutesForIndependentCapacityOrSchedule)
{
    auto policy = Policy(Role::Healer);
    auto snapshot = DamageSnapshot(policy);
    policy.DamageWorkload = PveDamageWorkloadPolicy{{{10, 1, 0, PveDamageMitigation::Unmitigated}}, 10};
    auto native = NativeReady();
    native.PerformanceBudget = native.CooldownSchedule = Readiness::Unknown;
    auto report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::PerformanceBudget));
    EXPECT_TRUE(Has(report, PveReadinessReason::CooldownSchedule));
    EXPECT_FALSE(Has(report, PveReadinessReason::DamageWorkload));
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadRoundsEachArmoredHitBeforeCombiningTheBurst)
{
    auto snapshot = DamageSnapshot(Policy());
    snapshot.Armor = std::numeric_limits<std::int32_t>::max();
    std::array<PveIncomingHitWork, 1> hits{{{3, 4, 83, PveDamageMitigation::Armor}}};
    auto cost = EstimatePveDamageWorkloadCost(snapshot, hits);
    ASSERT_TRUE(cost);
    EXPECT_EQ(cost->RawDamage, 12u);
    EXPECT_EQ(cost->IncomingDamage, 4u);  // ceil(.75) four times, not ceil(3).
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadGivesNoArmorOrOtherMitigationCreditToBypassingAttacks)
{
    auto snapshot = DamageSnapshot(Policy());
    snapshot.Armor = std::numeric_limits<std::int32_t>::max();
    std::array<PveIncomingHitWork, 2> hits{
        {{100, 2, 83, PveDamageMitigation::Armor}, {100, 3, 0, PveDamageMitigation::Unmitigated}}};
    auto cost = EstimatePveDamageWorkloadCost(snapshot, hits);
    ASSERT_TRUE(cost);
    EXPECT_EQ(cost->RawDamage, 500u);
    EXPECT_EQ(cost->IncomingDamage, 350u);
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadDoesNotInventArmorEligibilityOrMissingNativeStatistics)
{
    auto snapshot = DamageSnapshot(Policy());
    std::array<PveIncomingHitWork, 1> hits{{{10, 1, 83, PveDamageMitigation::Unknown}}};
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].Mitigation = PveDamageMitigation::Armor;
    snapshot.Combat.Data = Readiness::Unknown;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].Mitigation = PveDamageMitigation::Unmitigated;
    auto cost = EstimatePveDamageWorkloadCost(snapshot, hits);
    ASSERT_TRUE(cost);
    EXPECT_EQ(cost->IncomingDamage, 10u);
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadRejectsMalformedBoundsInsteadOfGuessing)
{
    auto snapshot = DamageSnapshot(Policy());
    std::array<PveIncomingHitWork, 1> hits{{{10, 1, 0, PveDamageMitigation::Armor}}};
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].AttackerLevel = 256;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].AttackerLevel = 83;
    snapshot.Armor = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    snapshot.Armor = 0;
    hits[0].DamagePerHit = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].DamagePerHit = 10;
    hits[0].Hits = 0;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits[0].Hits = 1;
    hits[0].DamagePerHit = 0;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadBoundsRowsAndChecksTheFullSixtyFourBitSum)
{
    auto snapshot = DamageSnapshot(Policy());
    std::vector<PveIncomingHitWork> hits;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits.assign(64, {1, 1, 0, PveDamageMitigation::Unmitigated});
    ASSERT_TRUE(EstimatePveDamageWorkloadCost(snapshot, hits));
    EXPECT_EQ(EstimatePveDamageWorkloadCost(snapshot, hits)->IncomingDamage, 64u);
    hits.push_back(hits.front());
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
    hits.assign(1, {static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()),
                    std::numeric_limits<std::uint32_t>::max(), 0, PveDamageMitigation::Unmitigated});
    auto large = EstimatePveDamageWorkloadCost(snapshot, hits);
    ASSERT_TRUE(large);
    EXPECT_GT(large->IncomingDamage, std::numeric_limits<std::uint32_t>::max());
    auto repeated = hits.front();
    hits.assign(3, repeated);
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, hits));
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadZeroReserveStillRequiresSurvival)
{
    auto policy = Policy(Role::Damage);
    auto snapshot = DamageSnapshot(policy);
    policy.DamageWorkload = PveDamageWorkloadPolicy{{{100, 1, 0, PveDamageMitigation::Unmitigated}}, 0};
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::DamageWorkload));
    policy.DamageWorkload->Hits[0].DamagePerHit = 99;
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, NativeReady(), 100).State, Readiness::Ready);
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadRejectsInvalidReserveAndInconsistentHealthPools)
{
    auto policy = Policy();
    auto snapshot = DamageSnapshot(policy);
    policy.DamageWorkload = PveDamageWorkloadPolicy{{{1, 1, 0, PveDamageMitigation::Unmitigated}}, 101};
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::InvalidPolicy));
    snapshot.Health = snapshot.MaximumHealth + 1;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, policy.DamageWorkload->Hits));
    snapshot.Health = snapshot.MaximumHealth = 0;
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, policy.DamageWorkload->Hits));
}

TEST(PvePullReadinessTest, ExplicitDamageWorkloadMissingOrMalformedInputCannotPassFromOtherwiseReadyChecks)
{
    auto policy = Policy();
    auto snapshot = DamageSnapshot(policy);
    policy.DamageWorkload = PveDamageWorkloadPolicy{{{10, 1, 83, PveDamageMitigation::Unknown}}, 0};
    auto report = EvaluatePveMember(snapshot, policy, NativeReady(), 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::DamageWorkload));
    policy.DamageWorkload->Hits[0].Mitigation = PveDamageMitigation::Armor;
    snapshot.Combat.CastTimeMultiplier = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(EstimatePveDamageWorkloadCost(snapshot, policy.DamageWorkload->Hits));
}

TEST(PvePullReadinessTest, NativeLevelNormalMinimumIsInclusiveAndDoesNotImplyLevelEighty)
{
    PveLevelBounds bounds{65, 0};
    EXPECT_EQ(EvaluatePveLevelRequirements(64, bounds), Readiness::NotReady);
    EXPECT_EQ(EvaluatePveLevelRequirements(65, bounds), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(68, bounds), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(80, bounds), Readiness::Ready);
}

TEST(PvePullReadinessTest, NativeLevelHeroicMinimumStillRejectsAnUnderlevelActor)
{
    PveLevelBounds bounds{80, 0};
    EXPECT_EQ(EvaluatePveLevelRequirements(79, bounds), Readiness::NotReady);
    EXPECT_EQ(EvaluatePveLevelRequirements(80, bounds), Readiness::Ready);
}

TEST(PvePullReadinessTest, NativeLevelMaximumIsInclusiveAndNotDiscardedByAMinimumOnlyCheck)
{
    PveLevelBounds bounds{65, 70};
    EXPECT_EQ(EvaluatePveLevelRequirements(64, bounds), Readiness::NotReady);
    EXPECT_EQ(EvaluatePveLevelRequirements(65, bounds), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(70, bounds), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(71, bounds), Readiness::NotReady);
}

TEST(PvePullReadinessTest, NativeLevelAbsentRequirementAndZeroBoundsMatchNativeUnrestrictedAccess)
{
    for (auto level : {1u, 65u, 80u, 255u})
    {
        EXPECT_EQ(EvaluatePveLevelRequirements(level, std::nullopt), Readiness::Ready);
        EXPECT_EQ(EvaluatePveLevelRequirements(level, PveLevelBounds{0, 0}), Readiness::Ready);
    }
}

TEST(PvePullReadinessTest, NativeLevelIgnoreBehaviorBypassesBothRepresentableBounds)
{
    EXPECT_EQ(EvaluatePveLevelRequirements(79, PveLevelBounds{80, 0}, true), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(80, PveLevelBounds{65, 70}, true), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(1, PveLevelBounds{80, 80}, true), Readiness::Ready);
}

TEST(PvePullReadinessTest, NativeLevelUninitializedOrUnrepresentableActorsStayUnknownEvenWhenIgnored)
{
    for (auto level : {0u, 256u, std::numeric_limits<std::uint32_t>::max()})
    {
        EXPECT_EQ(EvaluatePveLevelRequirements(level, std::nullopt), Readiness::Unknown);
        EXPECT_EQ(EvaluatePveLevelRequirements(level, PveLevelBounds{0, 0}, true), Readiness::Unknown);
    }
}

TEST(PvePullReadinessTest, NativeLevelImpossibleMetadataIsNotSilentlyTruncated)
{
    EXPECT_EQ(EvaluatePveLevelRequirements(80, PveLevelBounds{256, 0}), Readiness::Unknown);
    EXPECT_EQ(EvaluatePveLevelRequirements(80, PveLevelBounds{0, 256}), Readiness::Unknown);
    EXPECT_EQ(EvaluatePveLevelRequirements(80, PveLevelBounds{256, 0}, true), Readiness::Unknown);
}

TEST(PvePullReadinessTest, NativeLevelContradictoryBoundsRemainUnknownUnlessTheNativeRuleIsBypassed)
{
    EXPECT_EQ(EvaluatePveLevelRequirements(75, PveLevelBounds{80, 65}), Readiness::Unknown);
    EXPECT_EQ(EvaluatePveLevelRequirements(75, PveLevelBounds{80, 65}, true), Readiness::Ready);
}

TEST(PvePullReadinessTest, NativeLevelZeroMinimumDoesNotRemoveAnExplicitMaximum)
{
    EXPECT_EQ(EvaluatePveLevelRequirements(1, PveLevelBounds{0, 70}), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(70, PveLevelBounds{0, 70}), Readiness::Ready);
    EXPECT_EQ(EvaluatePveLevelRequirements(71, PveLevelBounds{0, 70}), Readiness::NotReady);
}

TEST(PvePullReadinessTest, NativeLevelPolicyPreservesExplicitCallerMinimumAndIndependentHardChecks)
{
    auto policy = Policy();
    auto snapshot = Snapshot(policy);
    snapshot.Level = 65;
    auto native = NativeReady();
    native.Admission = EvaluatePveLevelRequirements(snapshot.Level, PveLevelBounds{65, 0});
    auto report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::NotReady);
    EXPECT_TRUE(Has(report, PveReadinessReason::NativeAdmission));
    policy.MinimumLevel = 1;  // A native map owner explicitly takes responsibility for the level rule.
    EXPECT_EQ(EvaluatePveMember(snapshot, policy, native, 100).State, Readiness::Ready);
    native.PerformanceBudget = Readiness::Unknown;
    report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::PerformanceBudget));
    native.Admission = Readiness::Unknown;
    report = EvaluatePveMember(snapshot, policy, native, 100);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(Has(report, PveReadinessReason::NativeAdmission));
}

namespace
{
std::array<PveUkOpeningDamageContribution, 3> ForgeCasters()
{
    std::array<PveUkOpeningDamageContribution, 3> casters{};
    std::uint64_t guid = 1;
    for (auto& row : casters)
    {
        row.Caster = {guid++, 3, 5, false};
        row.LearnedSpell = 42842;
        row.Input = {1, 1000, 1000, 1000, Readiness::Ready, 100, 2000, 1500, 0, 0};
    }
    return casters;
}
}  // namespace

TEST(PvePullReadinessTest, ForgeFrostboltsDiscardOverkillAndUseEachNativeTargetsOwnDamage)
{
    auto casters = ForgeCasters();
    std::array targets{PveUkForgeDamageTarget{101, 1, {100, 100, 100}},
                       PveUkForgeDamageTarget{102, 241, {100, 100, 100}}};
    auto result = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->State, Readiness::Ready);
    EXPECT_EQ(result->EnemyHealth, 242u);
    EXPECT_EQ(result->DefeatAtMs, (std::vector<std::uint32_t>{5000, 9000}));
    EXPECT_EQ(result->HorizonMs, 9000u);
    EXPECT_EQ(result->Damage.front().PlannedCasts, 5u);
    targets[1].MinimumDamage[1] = 102;
    result = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->HorizonMs, 7000u);
}

TEST(PvePullReadinessTest, ForgeAllowsLateEngagementAndLossOfTheStrongestMageOnEachTarget)
{
    auto casters = ForgeCasters();
    std::array targets{PveUkForgeDamageTarget{101, 240, {500, 100, 100}},
                       PveUkForgeDamageTarget{102, 240, {100, 100, 500}}};
    auto result = EstimatePveUkForgeDamage(casters, targets, PveUkBoltPolicy::Forge);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->State, Readiness::Ready);
    EXPECT_EQ(result->DefeatAtMs, (std::vector<std::uint32_t>{10000, 14000}));
    for (auto const& row : result->Damage)
    {
        EXPECT_EQ(row.FirstDamageAtMs, 8000u);
        EXPECT_EQ(row.PlannedCasts, 8u);  // Four scheduled, two early and two in flight.
        EXPECT_EQ(row.PlannedMana, 800u);
    }
    casters[0].Input.Mana = 999;
    result = EstimatePveUkForgeDamage(casters, targets, PveUkBoltPolicy::Forge);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->State, Readiness::NotReady);
    auto focus = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(focus);
    EXPECT_EQ(focus->HorizonMs, 7000u);
}

TEST(PvePullReadinessTest, ForgeWindowIncludesTheObservedDelayedMetalworkerFight)
{
    auto casters = ForgeCasters();
    for (auto& row : casters)
        row.Input = {1, 20000, 20000, 20000, Readiness::Ready, 359, 1618, 1500, 0, 0};
    std::array targets{PveUkForgeDamageTarget{125898, 35928, {4235, 4235, 4235}}};
    auto plan = EstimatePveUkForgeDamage(casters, targets, PveUkBoltPolicy::Forge);
    ASSERT_TRUE(plan);
    EXPECT_EQ(plan->State, Readiness::Ready);
    EXPECT_EQ(plan->Damage.front().FirstDamageAtMs, 7618u);
    EXPECT_EQ(plan->HorizonMs, 15708u);
    EXPECT_GT(plan->HorizonMs, 10102u);
}

TEST(PvePullReadinessTest, ForgeDamageAccountsForInitialWaitGlobalCooldownAndIndividualMana)
{
    auto casters = ForgeCasters();
    std::array targets{PveUkForgeDamageTarget{101, 240, {100, 100, 100}}};
    casters[2].Input.StartDelayMs = 4000;
    casters[0].Input.GlobalCooldownMs = 2500;
    casters[1].Input.GlobalCooldownMs = 3000;
    casters[0].Input.PendingMana = 100;
    casters[0].Input.Mana = 600;
    auto result = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->HorizonMs, 7500u);
    EXPECT_EQ(result->Damage[0].PlannedMana, 300u);
    EXPECT_TRUE(result->Damage[0].ManaFits);
    EXPECT_EQ(result->Damage[2].PlannedCasts, 1u);
    EXPECT_EQ(result->State, Readiness::Ready);
    casters[0].Input.Mana = 599;
    result = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(result);
    EXPECT_FALSE(result->Damage[0].ManaFits);
    EXPECT_EQ(result->State, Readiness::NotReady);
}

TEST(PvePullReadinessTest, ForgeDamageDoesNotExtrapolateBeyondTheTankWindow)
{
    auto casters = ForgeCasters();
    std::array targets{PveUkForgeDamageTarget{101, 1, {100, 100, 100}},
                       PveUkForgeDamageTarget{102, 1000000, {100, 100, 100}}};
    auto result = EstimatePveUkForgeDamage(casters, targets);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->State, Readiness::NotReady);
    EXPECT_EQ(result->HorizonMs, 120000u);
    EXPECT_EQ(result->DefeatAtMs, (std::vector<std::uint32_t>{5000}));
}

TEST(PvePullReadinessTest, ForgeDamageRejectsDuplicateSourcesAndUnknownCastInputs)
{
    auto casters = ForgeCasters();
    std::array targets{PveUkForgeDamageTarget{101, 1, {100, 100, 100}},
                       PveUkForgeDamageTarget{102, 1, {100, 100, 100}}};
    EXPECT_FALSE(EstimatePveUkForgeDamage(std::span(casters).first(2), targets));
    EXPECT_FALSE(EstimatePveUkForgeDamage(casters, {}));
    casters[2].Caster = casters[1].Caster;
    EXPECT_FALSE(EstimatePveUkForgeDamage(casters, targets));
    casters = ForgeCasters();
    casters[0].Input.PendingMana.reset();
    EXPECT_FALSE(EstimatePveUkForgeDamage(casters, targets));
    casters = ForgeCasters();
    targets[1].Guid = targets[0].Guid;
    EXPECT_FALSE(EstimatePveUkForgeDamage(casters, targets));
    targets[1].Guid = 102;
    targets[1].MinimumDamage[1] = 0;
    EXPECT_FALSE(EstimatePveUkForgeDamage(casters, targets));
}

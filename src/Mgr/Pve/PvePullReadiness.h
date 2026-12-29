/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_PULL_READINESS_H
#define PLAYERBOTS_PVE_PULL_READINESS_H

#include "PveDamageWorkload.h"
#include "PveManaWorkload.h"
#include "PveReadinessStore.h"
#include "PveResourceTargets.h"

namespace PlayerbotPve
{
enum class PveReadinessReason : std::uint8_t
{
    InvalidPolicy,
    StaleObservation,
    WrongIdentity,
    WrongProfile,
    WrongLocation,
    Dead,
    InCombat,
    OnTaxi,
    NativeControl,
    Paused,
    LowHealth,
    LowMana,
    TalentData,
    MissingTalents,
    MissingEquipment,
    BrokenEquipment,
    EquipmentUse,
    EquipmentIntegrity,
    SpellKnowledge,
    SpellCooldown,
    SpellReagents,
    SpellEquipment,
    SpellTools,
    SpellPower,
    SpellForm,
    RequiredItem,
    NativeAdmission,
    EncounterGate,
    SafeMuster,
    RoleConfiguration,
    GearConfiguration,
    PerformanceBudget,
    CooldownSchedule,
    HumanReady,
    ManaWorkload,
    DamageWorkload,
    SpellSchoolLock
};

struct PveReadinessIssue
{
    PveReadinessReason Reason;
    Readiness State;
    std::uint32_t Detail = 0;
};

struct PvePullSpellRequirement
{
    AbilityFamily Family = AbilityFamily::Unknown;
    std::uint32_t Spell = 0;
    bool ReadyNow = true;
    bool RequireReagents = true;
};

struct PveMemberPullPolicy
{
    PveActorIdentity Actor;
    std::uint64_t SnapshotGeneration = 0;
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint64_t GroupGuid = 0;
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t PhaseMask = 0;
    Role AssignedRole = Role::Unknown;
    std::uint32_t MinimumLevel = 80;
    std::uint32_t MinimumTalentPoints = 1;
    std::uint8_t MinimumHealthPercent = 0;
    std::uint8_t MinimumManaPercent = 0;
    bool ManaDamage = false;
    bool RequireHumanReady = true;
    std::vector<std::uint8_t> RequiredEquipment;
    std::vector<PvePullSpellRequirement> RequiredSpells;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> RequiredItems;
    // Optional explicit fixed-cost workload. Independent performance/schedule checks remain mandatory.
    std::optional<PveManaWorkloadPolicy> ManaWorkload;
    // Current-stat incoming damage only; independent performance/schedule checks remain mandatory.
    std::optional<PveDamageWorkloadPolicy> DamageWorkload;
};

// These checks have separate native owners. This report does not grant pull authority.
struct PveNativeReadinessChecks
{
    Readiness Admission = Readiness::Unknown;
    Readiness EncounterGate = Readiness::Unknown;
    Readiness SafeMuster = Readiness::Unknown;
    Readiness RoleConfiguration = Readiness::Unknown;
    Readiness GearConfiguration = Readiness::Unknown;
    Readiness PerformanceBudget = Readiness::Unknown;
    Readiness CooldownSchedule = Readiness::Unknown;
    Readiness HumanReady = Readiness::Unknown;
};

struct PveMemberReadinessReport
{
    Readiness State = Readiness::Unknown;
    std::vector<PveReadinessIssue> Issues;
};

inline PveMemberReadinessReport EvaluatePveMember(std::optional<PveReadinessSnapshot> const& observed,
                                                  PveMemberPullPolicy const& policy,
                                                  PveNativeReadinessChecks const& native, Milliseconds now)
{
    PveMemberReadinessReport report{Readiness::Ready, {}};
    auto add = [&](PveReadinessReason reason, Readiness state, std::uint32_t detail = 0)
    {
        if (state == Readiness::Ready)
            return;
        report.Issues.push_back({reason, state, detail});
        if (state == Readiness::NotReady || report.State == Readiness::Ready)
            report.State = state;
    };
    bool valid = policy.Actor.IsValid() && policy.SnapshotGeneration && policy.ProfileId && policy.ProfileVersion &&
                 policy.GroupGuid && policy.PhaseMask && policy.AssignedRole != Role::Unknown &&
                 policy.MinimumHealthPercent <= 100 && policy.MinimumManaPercent <= 100 &&
                 policy.RequiredEquipment.size() <= 19 && policy.RequiredSpells.size() <= 64 &&
                 policy.RequiredItems.size() <= 32 &&
                 (!policy.ManaWorkload || policy.ManaWorkload->RemainingManaPercent <= 100) &&
                 (!policy.DamageWorkload || policy.DamageWorkload->RemainingHealthPercent <= 100) &&
                 std::all_of(policy.RequiredEquipment.begin(), policy.RequiredEquipment.end(),
                             [](auto slot) { return slot < 19; });
    for (auto const& requirement : policy.RequiredSpells)
        valid = valid && ((requirement.Family == AbilityFamily::Unknown && requirement.Spell) ||
                          (FindSupportAbility(requirement.Family) && !requirement.Spell));
    for (auto const& [item, count] : policy.RequiredItems)
        valid = valid && item && count;
    if (!valid)
    {
        add(PveReadinessReason::InvalidPolicy, Readiness::Unknown);
        return report;
    }
    if (!observed || observed->Ticket.Generation != policy.SnapshotGeneration || !observed->Ticket.Sequence ||
        !observed->Ticket.SampledAt || now < observed->Ticket.SampledAt ||
        now - observed->Ticket.SampledAt > PveReadinessStore::MaximumAge)
    {
        add(PveReadinessReason::StaleObservation, Readiness::Unknown);
        return report;
    }
    auto const& snapshot = *observed;
    if (snapshot.Authority && !snapshot.Authority->load(std::memory_order_acquire))
    {
        add(PveReadinessReason::StaleObservation, Readiness::NotReady);
        return report;
    }
    if (snapshot.Ticket.Actor != policy.Actor)
        add(PveReadinessReason::WrongIdentity, Readiness::Unknown);
    if (snapshot.Ticket.Query.ProfileId != policy.ProfileId ||
        snapshot.Ticket.Query.ProfileVersion != policy.ProfileVersion)
        add(PveReadinessReason::WrongProfile, Readiness::Unknown);
    if (snapshot.MapId != policy.MapId || snapshot.InstanceId != policy.InstanceId ||
        snapshot.Difficulty != policy.Difficulty || snapshot.GroupGuid != policy.GroupGuid ||
        !(snapshot.PhaseMask & policy.PhaseMask))
        add(PveReadinessReason::WrongLocation, Readiness::NotReady);
    if (!snapshot.Alive || snapshot.Ghost)
        add(PveReadinessReason::Dead, Readiness::NotReady);
    if (snapshot.InCombat)
        add(PveReadinessReason::InCombat, Readiness::NotReady);
    if (snapshot.OnTaxi)
        add(PveReadinessReason::OnTaxi, Readiness::NotReady);
    if (snapshot.NativeBlocked || snapshot.CharmerGuid)
        add(PveReadinessReason::NativeControl, Readiness::NotReady);
    if (snapshot.Paused)
        add(PveReadinessReason::Paused, Readiness::NotReady);
    if (snapshot.Level < policy.MinimumLevel)
        add(PveReadinessReason::NativeAdmission, Readiness::NotReady, snapshot.Level);
    add(PveReadinessReason::TalentData, snapshot.TalentData);
    if (snapshot.ActiveTalentPoints < policy.MinimumTalentPoints)
        add(PveReadinessReason::MissingTalents, Readiness::NotReady);
    std::uint32_t healthMinimum = policy.AssignedRole == Role::Tank || policy.AssignedRole == Role::Healer
                                      ? DefaultTankHealerHealthPercent
                                      : DefaultDamageHealthPercent;
    healthMinimum = std::max(healthMinimum, static_cast<unsigned>(policy.MinimumHealthPercent));
    if (!snapshot.MaximumHealth)
        add(PveReadinessReason::LowHealth, Readiness::Unknown, healthMinimum);
    else if (snapshot.Health > snapshot.MaximumHealth ||
             static_cast<std::uint64_t>(snapshot.Health) * 100 <
                 static_cast<std::uint64_t>(snapshot.MaximumHealth) * healthMinimum)
        add(PveReadinessReason::LowHealth, Readiness::NotReady, healthMinimum);
    auto manaMinimum = policy.AssignedRole == Role::Healer ? unsigned(DefaultHealerManaPercent)
                       : policy.ManaDamage                 ? unsigned(DefaultManaDamagePercent)
                                                           : 0u;
    manaMinimum = std::max(manaMinimum, static_cast<unsigned>(policy.MinimumManaPercent));
    if (manaMinimum)
    {
        if (!snapshot.MaximumMana)
            add(PveReadinessReason::LowMana, Readiness::Unknown, manaMinimum);
        else if (snapshot.Mana > snapshot.MaximumMana ||
                 static_cast<std::uint64_t>(snapshot.Mana) * 100 <
                     static_cast<std::uint64_t>(snapshot.MaximumMana) * manaMinimum)
            add(PveReadinessReason::LowMana, Readiness::NotReady, manaMinimum);
    }
    for (auto slot : policy.RequiredEquipment)
    {
        auto const& item = snapshot.Equipment[slot];
        if (!item.Guid || !item.Entry)
            add(PveReadinessReason::MissingEquipment, Readiness::NotReady, slot);
        else if (!item.TemplateKnown)
            add(PveReadinessReason::MissingEquipment, Readiness::Unknown, slot);
    }
    for (std::size_t slot = 0; slot < snapshot.Equipment.size(); ++slot)
    {
        auto const& item = snapshot.Equipment[slot];
        auto detail = static_cast<std::uint32_t>(slot);
        if (item.Guid || item.Entry)
        {
            if (!item.Guid || !item.Entry || !item.TemplateKnown || !item.NativeUseError)
                add(PveReadinessReason::EquipmentUse, Readiness::Unknown, detail);
            else if (*item.NativeUseError != 0)  // Native EQUIP_ERR_OK, without importing core enums into the DTO.
                add(PveReadinessReason::EquipmentUse, Readiness::NotReady, detail);
            if (item.Durability > item.MaximumDurability)
                add(PveReadinessReason::EquipmentIntegrity, Readiness::Unknown, detail);
        }
        if (item.Entry && item.MaximumDurability && !item.Durability)
            add(PveReadinessReason::BrokenEquipment, Readiness::NotReady, detail);
    }
    for (auto const& requirement : policy.RequiredSpells)
    {
        auto found = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                                  [&](auto const& fact)
                                  {
                                      return requirement.Family == AbilityFamily::Unknown
                                                 ? fact.Family == AbilityFamily::Unknown &&
                                                       fact.RequestedSpell == requirement.Spell
                                                 : fact.Family == requirement.Family;
                                  });
        auto detail = requirement.Spell ? requirement.Spell : static_cast<std::uint32_t>(requirement.Family);
        if (found == snapshot.Spells.end())
        {
            add(PveReadinessReason::SpellKnowledge, Readiness::Unknown, detail);
            continue;
        }
        add(PveReadinessReason::SpellKnowledge, found->Knowledge, detail);
        if (found->Knowledge != Readiness::Ready)
            continue;
        if (!found->LearnedSpell)
            add(PveReadinessReason::SpellKnowledge, Readiness::Unknown, detail);
        add(PveReadinessReason::SpellEquipment, found->Equipment, detail);
        add(PveReadinessReason::SpellTools, found->Tools, detail);
        add(PveReadinessReason::SpellForm,
            found->Form == Readiness::Unknown || requirement.ReadyNow ? found->Form : Readiness::Ready, detail);
        add(PveReadinessReason::SpellPower,
            !found->Power || !found->Power->IsValid()               ? Readiness::Unknown
            : requirement.ReadyNow && !found->Power->IsAffordable() ? Readiness::NotReady
                                                                    : Readiness::Ready,
            detail);
        add(PveReadinessReason::SpellSchoolLock,
            found->SchoolAvailability == Readiness::Unknown || requirement.ReadyNow ? found->SchoolAvailability
                                                                                    : Readiness::Ready,
            detail);
        if (requirement.ReadyNow)
            add(PveReadinessReason::SpellCooldown,
                !found->CooldownRemaining   ? Readiness::Unknown
                : *found->CooldownRemaining ? Readiness::NotReady
                                            : Readiness::Ready,
                detail);
        if (requirement.RequireReagents)
            add(PveReadinessReason::SpellReagents, found->Reagents, detail);
    }
    for (auto const& [item, required] : policy.RequiredItems)
    {
        auto found = std::find_if(snapshot.Items.begin(), snapshot.Items.end(),
                                  [item](auto const& fact) { return fact.first == item; });
        add(PveReadinessReason::RequiredItem,
            found == snapshot.Items.end() ? Readiness::Unknown
            : found->second < required    ? Readiness::NotReady
                                          : Readiness::Ready,
            item);
    }
    if (policy.ManaWorkload)
    {
        auto cost = EstimatePveManaWorkloadCost(snapshot, policy.ManaWorkload->Spells);
        std::uint64_t reserve =
            (static_cast<std::uint64_t>(snapshot.MaximumMana) * policy.ManaWorkload->RemainingManaPercent + 99) / 100;
        add(PveReadinessReason::ManaWorkload,
            !cost                                                                          ? Readiness::Unknown
            : cost->TotalMana > snapshot.Mana || reserve > snapshot.Mana - cost->TotalMana ? Readiness::NotReady
                                                                                           : Readiness::Ready);
    }
    if (policy.DamageWorkload)
    {
        auto cost = EstimatePveDamageWorkloadCost(snapshot, policy.DamageWorkload->Hits);
        // Even an explicit zero-percent reserve must leave the actor alive.
        std::uint64_t reserve = std::max<std::uint64_t>(
            1,
            (static_cast<std::uint64_t>(snapshot.MaximumHealth) * policy.DamageWorkload->RemainingHealthPercent + 99) /
                100);
        add(PveReadinessReason::DamageWorkload,
            !cost ? Readiness::Unknown
            : cost->IncomingDamage > snapshot.Health || reserve > snapshot.Health - cost->IncomingDamage
                ? Readiness::NotReady
                : Readiness::Ready);
    }
    for (auto const& [reason, state] : {std::pair{PveReadinessReason::NativeAdmission, native.Admission},
                                        {PveReadinessReason::EncounterGate, native.EncounterGate},
                                        {PveReadinessReason::SafeMuster, native.SafeMuster},
                                        {PveReadinessReason::RoleConfiguration, native.RoleConfiguration},
                                        {PveReadinessReason::GearConfiguration, native.GearConfiguration},
                                        {PveReadinessReason::PerformanceBudget, native.PerformanceBudget},
                                        {PveReadinessReason::CooldownSchedule, native.CooldownSchedule}})
        add(reason, state);
    if (snapshot.Ticket.Actor.Human && policy.RequireHumanReady)
        add(PveReadinessReason::HumanReady, native.HumanReady);
    return report;
}
}  // namespace PlayerbotPve

#endif

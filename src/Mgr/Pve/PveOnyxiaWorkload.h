/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WORKLOAD_H
#define PLAYERBOTS_PVE_ONYXIA_WORKLOAD_H

#include <algorithm>
#include <array>
#include <set>
#include <span>

#include "PveCombatStrategyConstraints.h"
#include "PveManaWorkload.h"
#include "PveOnyxiaWarderDecision.h"
#include "PveRaidAssignments.h"
#include "SharedDefines.h"
#include "Util.h"

namespace PlayerbotPve
{
// Paired scripts/Kalimdor/OnyxiasLair/boss_onyxia.cpp: ScheduleHealthCheckEvent(65/40),
// ten WhelpSpawnPoints plus one liftoff-only summon, first air guard at +46s, breath repeat
// 10-20s. Neither the guard timer nor the five-minute achievement is an enrage.
struct PveOnyxiaWorkload
{
    static constexpr std::uint32_t FirstAirGuardMs = 46000;
    static constexpr std::uint32_t ShortBreathCycleMs = 10000;
    std::uint8_t Mode = 0;
    std::uint32_t BossHealth = 0;
    std::uint32_t GuardHealth = 0;
    std::uint32_t WhelpHealth = 0;
    std::uint32_t BreathBaseMaximum = 0;
    std::uint32_t WingBaseMaximum = 0;
    std::uint32_t FireballBaseMaximum = 0;
    std::uint32_t MainHandIntervalMs = 0;

    bool Valid() const
    {
        return Mode < 2 && BossHealth && GuardHealth && WhelpHealth && BreathBaseMaximum && WingBaseMaximum &&
               FireballBaseMaximum && MainHandIntervalMs && CalculatePct(BossHealth, 40) &&
               CalculatePct(BossHealth, 40) < CalculatePct(BossHealth, 65);
    }

    // Unit::HealthBelowPctDamaged is strictly below CountPctFromMaxHealth. Preserve the native
    // float rounding. Air damage is the nominal band, before threshold overshoot or waypoint delay.
    std::uint32_t GroundDamage() const { return BossHealth - CalculatePct(BossHealth, 65) + 1; }
    std::uint32_t AirDamage() const { return CalculatePct(BossHealth, 65) - CalculatePct(BossHealth, 40); }
    std::uint64_t LiftoffWhelpHealth() const { return 11ull * WhelpHealth; }
    std::uint64_t AirDamagePerSecondBeforeGuard() const
    {
        return (1000ull * AirDamage() + FirstAirGuardMs - 1) / FirstAirGuardMs;
    }
};

// Fixed-cost direct spells, rank resolved on each actor. Only the direct effect is counted.
// Do not extrapolate a self-heal stage onto a different target or use a ground melee weapon on a flying boss.
inline constexpr std::array<std::uint32_t, 12> PveOnyxiaRoots{116,  331,  403,  585,  635,  686,
                                                              2060, 2061, 5176, 5185, 8004, 19750};

// Separate from the no-recovery ranged and healing roots checked by ObserveOnyxiaBaseline.
inline constexpr std::uint32_t PveOnyxiaThrowRoot = 57755;

enum class PveOnyxiaWindow
{
    Boss,
    Warder,
    SoloHeal
};

struct PveOnyxiaCastWindow
{
    std::uint32_t Learned = 0;
    std::uint32_t Casts = 0;
    std::uint64_t BaseMinimum = 0;
    std::uint64_t ManaSpent = 0;
};

// Isolated repetition of one spell at the current cast/GCD/cost observations with no mana regen.
// No projectile travel, movement, procs, hit, mitigation or target bonus credit; not effective output.
inline std::optional<PveOnyxiaCastWindow> MeasurePveOnyxiaCasts(PveReadinessSnapshot const& actor,
                                                                PveOnyxiaWindow kind = PveOnyxiaWindow::Boss)
{
    bool heal = actor.CandidateRole == Role::Healer;
    if (!actor.Ticket.Query.IsValid() || (!heal && actor.CandidateRole != Role::Damage) || !actor.PendingCastMana ||
        *actor.PendingCastMana > actor.Mana || actor.Spells.size() > SupportAbilityDefinitions.size() + 64)
        return std::nullopt;
    auto window = heal ? PveOnyxiaWorkload::ShortBreathCycleMs : PveOnyxiaWorkload::FirstAirGuardMs;
    if (kind != PveOnyxiaWindow::Boss)
        window = OnyxiaWarder::WindowMs;
    std::optional<PveOnyxiaCastWindow> best;
    for (auto const& spell : actor.Spells)
    {
        auto root = spell.RequestedSpell;
        auto index = root == 116 ? 1u : 0u;
        bool offense = root == 116 || root == 403 || root == 585 || root == 686 || root == 5176;
        if (spell.Family != AbilityFamily::Unknown || spell.Knowledge != Readiness::Ready || !spell.LearnedSpell ||
            !std::binary_search(PveOnyxiaRoots.begin(), PveOnyxiaRoots.end(), root) ||
            !std::binary_search(actor.Ticket.Query.Spells.begin(), actor.Ticket.Query.Spells.end(), root) ||
            heal == offense || spell.Form != Readiness::Ready || spell.Tools != Readiness::Ready ||
            spell.Equipment != Readiness::Ready || spell.Reagents != Readiness::Ready ||
            spell.SchoolAvailability != Readiness::Ready || !spell.CastStartDelay || !spell.CooldownRemaining ||
            !spell.Timing || !spell.Timing->CastOccupancy || spell.Timing->ChannelDuration || !spell.Effects[index])
            continue;
        // PveRouteApproach::WarderBolt and PlanWarders require these actual
        // strategy actions. A class-appropriate spellbook alone is not a rotation.
        if (kind != PveOnyxiaWindow::Boss)
        {
            bool correct = heal ? ((actor.Class == CLASS_PRIEST && (root == 2060 || root == 2061)) ||
                                   (actor.Class == CLASS_PALADIN && (root == 635 || root == 19750)) ||
                                   (actor.Class == CLASS_SHAMAN && (root == 331 || root == 8004)) ||
                                   (actor.Class == CLASS_DRUID && root == 5185))
                                : actor.Class == CLASS_MAGE && root == 116;
            if (!correct ||
                (kind == PveOnyxiaWindow::SoloHeal ? !heal : !OnyxiaWarder::Uses(actor.CombatStrategies, root)))
                continue;
        }
        auto const& effect = *spell.Effects[index];
        if (effect.Effect != (heal ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE) || effect.Minimum <= 0 ||
            effect.Minimum > effect.Maximum || effect.TriggerSpell || effect.Aura || effect.ComboPoints)
            continue;
        auto delay = std::max(*spell.CastStartDelay, *spell.CooldownRemaining);
        auto cast = spell.Timing->CastOccupancy;
        if (delay >= window || cast > window - delay)
            continue;
        auto interval = std::max(cast, spell.Timing->GlobalCooldown);
        auto casts = 1u + (window - delay - cast) / interval;
        std::array demand{PveManaSpellWork{AbilityFamily::Unknown, root, 1}};
        auto cost = EstimatePveManaWorkloadCost(actor, demand);
        if (!cost || !cost->TotalMana)
            continue;
        auto affordable = (actor.Mana - *actor.PendingCastMana) / cost->TotalMana;
        casts = static_cast<std::uint32_t>(std::min<std::uint64_t>(casts, affordable));
        auto amount = static_cast<std::uint64_t>(effect.Minimum) * casts;
        if (casts && (!best || amount > best->BaseMinimum))
            best = PveOnyxiaCastWindow{spell.LearnedSpell, casts, amount, cost->TotalMana * casts};
    }
    return best;
}

// Ranked hints within equal capacity. No target, flight time, threat, assignment,
// healing recipient, hit or action authority exists before instance staging.
enum class PveOnyxiaRoleInput
{
    Unknown,
    SoloHeal,
    Observed
};

inline PveOnyxiaRoleInput ObservePveOnyxiaRoleInput(PveReadinessSnapshot const& actor)
{
    auto const& query = actor.Ticket.Query;
    if (!query.IsValid() || query.ProfileId != 249 || query.ProfileVersion != 1 || actor.GroupGuid ||
        actor.InstanceId || actor.Ticket.Actor.Human || actor.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
        EvaluatePveCombatStrategyConstraints(actor) != Readiness::Ready)
        return PveOnyxiaRoleInput::Unknown;
    if (actor.CandidateRole == Role::Tank)
    {
        if (actor.Class != CLASS_WARRIOR || !OnyxiaWarder::Uses(actor.CombatStrategies, PveOnyxiaThrowRoot) ||
            !std::binary_search(query.Spells.begin(), query.Spells.end(), PveOnyxiaThrowRoot))
            return PveOnyxiaRoleInput::Unknown;
        PveSpellFact const* throwFact = nullptr;
        for (auto const& spell : actor.Spells)
            if (spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == PveOnyxiaThrowRoot)
            {
                if (throwFact)
                    return PveOnyxiaRoleInput::Unknown;
                throwFact = &spell;
            }
        return throwFact && throwFact->Knowledge == Readiness::Ready && throwFact->LearnedSpell == PveOnyxiaThrowRoot
                   ? PveOnyxiaRoleInput::Observed
                   : PveOnyxiaRoleInput::Unknown;
    }
    if (MeasurePveOnyxiaCasts(actor, PveOnyxiaWindow::Warder))
        return PveOnyxiaRoleInput::Observed;
    // Solo healers may have a DPS strategy until group assembly. Keep a distinct
    // cost-only observation, never mark the future group strategy as active.
    if (actor.CandidateRole == Role::Healer && MeasurePveOnyxiaCasts(actor, PveOnyxiaWindow::SoloHeal))
        return PveOnyxiaRoleInput::SoloHeal;
    return PveOnyxiaRoleInput::Unknown;
}

struct PveOnyxiaWarderInputs
{
    std::uint64_t Primary = 0;
    bool PrimaryThrowKnown = false;
    unsigned ThrowUsers = 0;
    unsigned ActiveHeals = 0;
    unsigned SoloHeals = 0;
    unsigned FrostCasters = 0;

    // This is only the subset for the first warder. Conditional second tank,
    // target-specific stages and actual grouped strategies are checked on-map.
    bool HasOpeningInputs(unsigned mode) const
    {
        return mode < 2 && Primary && PrimaryThrowKnown && ActiveHeals + SoloHeals == (mode ? 6u : 3u) &&
               FrostCasters == (mode ? 17u : 5u);
    }
};

struct PveOnyxiaRosterWork
{
    std::vector<std::pair<PveActorIdentity, std::int64_t>> TankBreathMargins;
    std::vector<std::pair<PveActorIdentity, PveOnyxiaCastWindow>> DirectHeals;
    std::vector<std::pair<PveActorIdentity, PveOnyxiaCastWindow>> AirCasts;
    PveOnyxiaWarderInputs Warder;
    std::uint64_t HealingBase = 0;
    std::uint64_t AirBase = 0;
};

// A partial workload for this exact roster only. Wing, breath and fireball are independent native
// base rolls; no claim that they land together. Base totals are not tank survival or HPS/DPS proof.
inline std::optional<PveOnyxiaRosterWork> MeasurePveOnyxiaRoster(PveOnyxiaWorkload const& work,
                                                                 std::span<PveReadinessSnapshot const> actors,
                                                                 Milliseconds now)
{
    if (!work.Valid() || !now || actors.size() != (work.Mode ? 25u : 10u))
        return std::nullopt;
    auto table = std::find_if(RaidRoles.begin(), RaidRoles.end(), [](auto const& row) { return row.Map == 249; });
    if (table == RaidRoles.end())
        return std::nullopt;
    auto roles = work.Mode ? table->TwentyFive : table->Ten;
    std::set<std::uint64_t> seen;
    PveOnyxiaRosterWork result;
    std::size_t healers = 0;
    for (auto const& actor : actors)
    {
        auto const& ticket = actor.Ticket;
        if (!ticket.Actor.IsValid() || ticket.Actor.Human || !seen.insert(ticket.Actor.Guid).second ||
            !ticket.Query.IsValid() || ticket.Query.ProfileId != 249 || ticket.Query.ProfileVersion != 1 ||
            !ticket.Generation || !ticket.Sequence || !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveReadinessStore::MaximumAge || !actor.Authority || !actor.Authority->load() ||
            !actor.ControlAuthority || !actor.ControlAuthority->load() || !actor.AiControlEpoch ||
            !actor.AiSpatialEpoch || actor.ControllerGuid || actor.GroupGuid || actor.InstanceId || !actor.Alive ||
            actor.Ghost || actor.Paused || actor.NativeBlocked || actor.InCombat || !actor.Health ||
            actor.Health > actor.MaximumHealth || actor.FormationAvailability != Readiness::Ready)
            return std::nullopt;
        auto input = ObservePveOnyxiaRoleInput(actor);
        auto& warder = result.Warder;
        if (actor.CandidateRole == Role::Tank)
        {
            // PveNativeRunBridge::PrimaryTank and OnyxiaWarder::Tanks use the lowest tank GUID.
            if (!warder.Primary || ticket.Actor.Guid < warder.Primary)
            {
                warder.Primary = ticket.Actor.Guid;
                warder.PrimaryThrowKnown = input == PveOnyxiaRoleInput::Observed;
            }
            warder.ThrowUsers += input == PveOnyxiaRoleInput::Observed;
            result.TankBreathMargins.emplace_back(ticket.Actor, std::int64_t(actor.Health) - work.BreathBaseMaximum);
        }
        else if (actor.CandidateRole == Role::Healer)
        {
            warder.ActiveHeals += input == PveOnyxiaRoleInput::Observed;
            warder.SoloHeals += input == PveOnyxiaRoleInput::SoloHeal;
            ++healers;
            if (auto cast = MeasurePveOnyxiaCasts(actor))
            {
                result.DirectHeals.emplace_back(ticket.Actor, *cast);
                result.HealingBase += cast->BaseMinimum;
            }
        }
        else if (actor.CandidateRole == Role::Damage)
        {
            if (auto cast = MeasurePveOnyxiaCasts(actor))
            {
                warder.FrostCasters += input == PveOnyxiaRoleInput::Observed;
                result.AirCasts.emplace_back(ticket.Actor, *cast);
                result.AirBase += cast->BaseMinimum;
            }
        }
        else
            return std::nullopt;
    }
    if (result.TankBreathMargins.size() != roles.Tanks || healers != roles.Healers)
        return std::nullopt;
    return result;
}
}  // namespace PlayerbotPve
#endif

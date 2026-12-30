/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WARDER_THREAT_H
#define PLAYERBOTS_PVE_ONYXIA_WARDER_THREAT_H

#include <cmath>

#include "PveOnyxiaWarderPlan.h"

namespace PlayerbotPve::OnyxiaWarder
{
// A projection, not a hit or threat guarantee. Spell.cpp HandleThreatSpells
// adds hostile initial threat with ignoreModifiers. Positive initial threat
// instead follows ForwardThreatForAssistingMe. Budget each warder separately
// without crediting a future split, overheal, Misdirection or Tricks.
struct Coefficients
{
    float School = 1;
    float Spell = 1;
    float Modifier = 1;
    float Initial = 0;

    bool Valid() const
    {
        return std::isfinite(School) && std::isfinite(Spell) && std::isfinite(Modifier) && std::isfinite(Initial) &&
               School > 0 && Spell > 0 && Modifier > 0 && Initial >= 0;
    }
    float Modified(float base) const { return (base * Spell * Modifier) * School; }
};

struct Challenge
{
    std::uint64_t Actor = 0;
    unsigned Spell = 0;
    unsigned FirstImpactMs = 0;
    float Initial = 0;
    float First = 0;
    float Total = 0;
};

inline std::optional<Challenge> ProjectThreat(Cast const& row, Coefficients const& coeff, bool heal, bool paladin)
{
    if (!coeff.Valid() || !row.Actor || !row.Target || !row.Spell || !row.Count || row.Count > 49 ||
        !row.FirstImpactMs || row.FirstImpactMs > WindowMs || row.CadenceMs < 250 ||
        row.Count > 1 + (WindowMs - row.FirstImpactMs) / row.CadenceMs || !row.Potential || row.Potential % row.Count ||
        row.Potential / row.Count > 0xffffffffu || (!heal && paladin))
        return {};
    auto amount = static_cast<float>(row.Potential / row.Count);
    if (heal)
        amount *= paladin ? 0.25f : 0.5f;
    float initial = heal ? coeff.Modified(coeff.Initial) : coeff.Initial;
    float first = initial + coeff.Modified(amount);
    float total = 0;
    for (unsigned i = 0; i < row.Count; ++i)
        total += first;
    if (!std::isfinite(total) || total <= 0)
        return {};
    return Challenge{row.Actor, row.Spell, row.FirstImpactMs, initial, first, total};
}

struct Demand
{
    std::uint64_t Tank = 0;
    std::uint64_t Enemy = 0;
    float ThreatPerThrowDamage = 0;
    Challenge Earliest;
    Challenge Peak;

    void Include(Challenge const& value)
    {
        if (!Earliest.Actor || value.FirstImpactMs < Earliest.FirstImpactMs ||
            (value.FirstImpactMs == Earliest.FirstImpactMs && value.First > Earliest.First))
            Earliest = value;
        if (value.Total > Peak.Total)
            Peak = value;
    }

    // ThreatManager::ReselectVictim. The strict 110% crossing is the
    // conservative case if an actor closes to melee. The 130% threshold
    // cannot be assumed for this whole window. No throw damage is granted.
    std::optional<double> RequiredThrowDamage() const
    {
        if (!Tank || !Enemy || !Peak.Actor || !std::isfinite(ThreatPerThrowDamage) || ThreatPerThrowDamage <= 0 ||
            !std::isfinite(Peak.Total) || Peak.Total <= 0)
            return {};
        return std::ceil(static_cast<double>(Peak.Total) / 1.1f / ThreatPerThrowDamage);
    }
};

enum class Schedule
{
    Unknown,
    Busy,
    Idle
};

enum class Threat
{
    Unknown,
    Occupied,
    Redirect,
    Stance,
    MeasuredDemand
};

struct Review
{
    Schedule Cooldowns = Schedule::Unknown;
    Threat Situation = Threat::Unknown;
    std::uint64_t ReservedActor = 0;
    std::uint64_t ConflictActor = 0;
    unsigned ReservedFamily = 0;
    std::array<Demand, 2> Targets{};
};
}  // namespace PlayerbotPve::OnyxiaWarder

#endif

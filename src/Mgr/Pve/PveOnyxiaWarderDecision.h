/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WARDER_DECISION_H
#define PLAYERBOTS_PVE_ONYXIA_WARDER_DECISION_H

#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>

#include "PveOnyxiaWarderPlan.h"
#include "PveOnyxiaWarderThreat.h"

namespace PlayerbotPve::OnyxiaWarder
{
// Direct party actions in Ai/Class/{Priest,Paladin,Druid,Shaman}/Strategy and
// default FrostMageStrategy / TankWarriorStrategy. An action node fallback,
// off-spec spellbook entry or noncombat heal alone is insufficient.
inline bool Uses(std::span<std::string const> strategies, unsigned root)
{
    auto has = [&](std::string_view name)
    { return std::find(strategies.begin(), strategies.end(), name) != strategies.end(); };
    if (has("passive"))
        return false;
    switch (root)
    {
        case 116:
            return has("frost");
        case 57755:
            return has("prot");
        case 2061:
            return has("disc") || has("holy heal");
        case 2060:
            return has("holy heal");
        case 635:
        case 19750:
            return has("holy");
        case 331:
        case 8004:
        case 5185:
            return has("resto");
        default:
            return false;
    }
}

struct Survival
{
    unsigned MinimumHealth = 0;
    unsigned LethalAt = 0;
    std::uint64_t EffectiveHealing = 0;
};

inline bool Timed(Cast const& row)
{
    return row.Actor && row.Target && row.Spell && row.Count && row.Mana && row.Mana % row.Count == 0 &&
           row.Potential && row.Potential % row.Count == 0 && row.Potential / row.Count <= 0xffffffffu &&
           row.FirstImpactMs && row.FirstImpactMs <= WindowMs && row.CadenceMs >= 250 &&
           row.Count <= 1 + (WindowMs - row.FirstImpactMs) / row.CadenceMs;
}

// Paired smart_scripts 12129 and Spell.dbc. Stress one cycle with instant
// initial melee, every timer firing at the first opportunity and all selected
// Novas reaching each player. No armor or crit credit. Hits win ties with heals.
inline std::optional<Survival> Replay(Load const& load, std::span<Cast const> assignments)
{
    if (!load.Health || load.Health > load.MaximumHealth || load.SwingMs < 250 || !load.Pressure ||
        Pressure(load) != load.Pressure || assignments.size() > 6)
        return {};
    struct Tick
    {
        std::uint64_t Damage = 0;
        std::uint64_t Healing = 0;
    };
    std::map<unsigned, Tick> events;
    for (unsigned ms = 0; ms <= WindowMs; ms += load.SwingMs)
        events[ms].Damage += load.Swing;
    events[1000].Damage += load.Novas;
    events[5000].Damage += load.Lash;
    events[7000].Damage += (std::uint64_t{load.Swing} * 110 + 99) / 100;
    for (auto const& cast : assignments)
        if (cast.Target == load.Tank)
        {
            if (!Timed(cast))
                return {};
            for (unsigned i = 0; i < cast.Count; ++i)
                events[cast.FirstImpactMs + cast.CadenceMs * i].Healing += cast.Potential / cast.Count;
        }
    Survival result;
    result.MinimumHealth = load.Health;
    unsigned health = load.Health;
    for (auto const& [ms, event] : events)
    {
        if (event.Damage >= health)
        {
            result.MinimumHealth = 0;
            result.LethalAt = ms;
            break;
        }
        health -= static_cast<unsigned>(event.Damage);
        result.MinimumHealth = std::min(result.MinimumHealth, health);
        auto gain = std::min<std::uint64_t>(event.Healing, load.MaximumHealth - health);
        health += static_cast<unsigned>(gain);
        result.EffectiveHealing += gain;
    }
    return result;
}

// A forecast cannot authorize a pull. Even a surviving plan still needs a
// separate threat, dispatch, cooldown and revalidation decision.
enum class Hold
{
    MissingEvidence,
    Adds,
    Party,
    Control,
    Range,
    Facing,
    Cooldown,
    Nova,
    Unsupported,
    NoHealing,
    Lethal,
    DamageGap,
    ThreatReview,
    ScheduleUnknown,
    Reserved,
    ThreatUnknown,
    ThreatConflict,
    Redirect,
    Stance,
    AwaitTankThreat
};

inline std::string_view HoldName(Hold reason)
{
    constexpr std::array<std::string_view, 20> names{"missing-evidence",
                                                     "adds",
                                                     "party",
                                                     "control",
                                                     "range",
                                                     "facing",
                                                     "cooldown",
                                                     "nova",
                                                     "unsupported",
                                                     "no-healing",
                                                     "lethal",
                                                     "damage-gap",
                                                     "threat-review",
                                                     "schedule-unknown",
                                                     "reserved",
                                                     "threat-unknown",
                                                     "threat-conflict",
                                                     "redirect",
                                                     "stance",
                                                     "await-tank-threat"};
    static_assert(names.size() == static_cast<unsigned>(Hold::AwaitTankThreat) + 1);
    auto index = static_cast<unsigned>(reason);
    return index < names.size() ? names[index] : "unknown";
}

struct Decision
{
    Hold Reason = Hold::MissingEvidence;
    std::uint64_t Actor = 0;
    std::uint64_t Target = 0;
    unsigned AtMs = 0;
    std::array<Survival, 2> Tanks{};
    std::uint64_t PrimaryRemaining = 0;
    Review Safety;
};

inline Decision Decide(Plan const& plan, unsigned mode)
{
    Decision out;
    auto stop = [&](Hold reason, std::uint64_t actor = 0, std::uint64_t target = 0, unsigned at = 0)
    {
        out.Reason = reason;
        out.Actor = actor;
        out.Target = target;
        out.AtMs = at;
        return out;
    };
    if (plan.UnassignedRisk)
        return stop(Hold::Adds);
    if (!plan.Blocked.empty())
        return stop(Hold::Control, plan.Blocked.front());
    if (!plan.Cohesive || !plan.ReportVeto.empty())
        return stop(Hold::Party, plan.ReportVeto.empty() ? 0 : plan.ReportVeto.front());
    if (mode > 1 || plan.Party.size() != (mode ? 25u : 10u) || plan.PrimaryDamage.size() > (mode ? 17u : 5u) ||
        plan.Healing.Assignments.size() > (mode ? 6u : 3u))
        return {};
    std::set<std::uint64_t> members;
    for (auto const& actor : plan.Party)
    {
        if (!actor.Actor || !actor.Damage || !actor.Health || !members.insert(actor.Actor).second)
            return {};
        if (actor.Damage >= actor.Health)
            return stop(Hold::Nova, actor.Actor, 0, 1000);
    }
    if (!plan.NoStrategy.empty())
        return stop(Hold::Unsupported, plan.NoStrategy.front());
    auto const& primary = plan.Loads[0];
    unsigned count = plan.Loads[1].Tank ? 2 : 1;
    std::set<std::uint64_t> spent;
    for (unsigned i = 0; i < count; ++i)
    {
        auto const& load = plan.Loads[i];
        if (!members.contains(load.Tank) || !spent.insert(load.Tank).second || !load.TargetHealth || !load.Warder ||
            members.contains(load.Warder) || (i && load.Warder == primary.Warder))
            return {};
        auto actor =
            std::find_if(plan.Party.begin(), plan.Party.end(), [&](auto const& row) { return row.Actor == load.Tank; });
        if (actor == plan.Party.end() || load.Health != actor->Health || load.Novas != actor->Damage)
            return {};
        if (!load.InRange)
            return stop(Hold::Range, load.Tank, load.Warder);
        if (!load.Facing)
            return stop(Hold::Facing, load.Tank, load.Warder);
        if (!load.ThrowAvailable)
            return stop(Hold::Cooldown, load.Tank, load.Warder);
    }
    std::array<std::uint64_t, 2> healing{};
    for (auto const& cast : plan.Healing.Assignments)
    {
        unsigned i = cast.Target == primary.Tank ? 0 : 1;
        if (!Timed(cast) || !members.contains(cast.Actor) || !spent.insert(cast.Actor).second || i >= count ||
            cast.Target != plan.Loads[i].Tank)
            return {};
        healing[i] += cast.Potential;
    }
    if (healing != plan.Healing.Potential)
        return {};
    for (unsigned i = 0; i < count; ++i)
    {
        auto const& load = plan.Loads[i];
        if (!healing[i])
            return stop(Hold::NoHealing, load.Tank, load.Warder);
        auto survival = Replay(load, plan.Healing.Assignments);
        if (!survival)
            return {};
        out.Tanks[i] = *survival;
        if (!survival->MinimumHealth)
            return stop(Hold::Lethal, load.Tank, load.Warder, survival->LethalAt);
    }
    std::uint64_t damage = 0;
    for (auto const& cast : plan.PrimaryDamage)
    {
        if (!Timed(cast) || !members.contains(cast.Actor) || !spent.insert(cast.Actor).second ||
            cast.Target != primary.Warder)
            return {};
        damage += cast.Potential;
    }
    if (damage != plan.PrimaryPotential)
        return {};
    out.PrimaryRemaining = primary.TargetHealth - std::min<std::uint64_t>(damage, primary.TargetHealth);
    if (!plan.Unmeasured.empty())
        return stop(Hold::Unsupported, plan.Unmeasured.front());
    if (plan.Healing.Assignments.size() != (mode ? 6u : 3u) || plan.PrimaryDamage.size() != (mode ? 17u : 5u))
        return {};
    if (out.PrimaryRemaining)
        return stop(Hold::DamageGap, primary.Tank, primary.Warder, WindowMs);
    return stop(Hold::ThreatReview, primary.Tank, primary.Warder);
}
// Preserve earlier rejection reasons. Even complete demand evidence cannot
// replace a real tank hit, a current victim or a scoped dispatch grant.
inline void ApplyReview(Decision& out, Review const& review)
{
    out.Safety = review;
    if (out.Reason != Hold::ThreatReview)
        return;
    if (review.Cooldowns == Schedule::Busy)
    {
        out.Actor = review.ReservedActor;
        out.Reason = Hold::Reserved;
        return;
    }
    if (review.Cooldowns != Schedule::Idle)
    {
        out.Reason = Hold::ScheduleUnknown;
        return;
    }
    out.Reason = Hold::ThreatUnknown;
    switch (review.Situation)
    {
        case Threat::Redirect:
            out.Reason = Hold::Redirect;
            break;
        case Threat::Occupied:
            out.Reason = Hold::ThreatConflict;
            break;
        case Threat::Stance:
            out.Reason = Hold::Stance;
            break;
        case Threat::MeasuredDemand:
            if (review.Targets[0].Tank == out.Actor && review.Targets[0].Enemy == out.Target &&
                review.Targets[0].RequiredThrowDamage() &&
                (!review.Targets[1].Tank || review.Targets[1].RequiredThrowDamage()))
                out.Reason = Hold::AwaitTankThreat;
            return;
        default:
            return;
    }
    out.Actor = review.ConflictActor;
}

// This admits the tank's first cast only. It never gives a damage dealer
// credit for a projectile in flight or an unconfirmed threat transfer.
inline bool SingleOpening(Decision const& d, std::uint64_t tank, std::uint64_t warder, bool additionalRisk, bool ready)
{
    auto const& first = d.Safety.Targets[0];
    return ready && !additionalRisk && tank && warder && d.Reason == Hold::AwaitTankThreat && d.Actor == tank &&
           d.Target == warder && !d.PrimaryRemaining && d.Tanks[0].MinimumHealth &&
           d.Safety.Cooldowns == Schedule::Idle && d.Safety.Situation == Threat::MeasuredDemand && first.Tank == tank &&
           first.Enemy == warder && first.RequiredThrowDamage() && !d.Safety.Targets[1].Tank &&
           !d.Safety.Targets[1].Enemy;
}

inline bool TankEstablished(bool engaged, bool currentVictim, float tankThreat, float personalThreat)
{
    return engaged && currentVictim && std::isfinite(tankThreat) && tankThreat > 0 && std::isfinite(personalThreat) &&
           personalThreat >= 0 && personalThreat < tankThreat;
}

// Do not treat a small successful throw as room for a full Frostbolt.
// Hold two ordinary high-end rolls in reserve (a crit or another bolt
// already flying). This is an opening budget, not a bound on future procs.
inline bool BoltBudget(float tank, float mage, Coefficients const& coeff, unsigned upper)
{
    if (!TankEstablished(true, true, tank, mage) || !coeff.Valid() || !upper)
        return false;
    auto first = coeff.Initial + coeff.Modified(static_cast<float>(upper));
    return std::isfinite(first) && first > 0 && mage + 2.0f * first < tank;
}
}  // namespace PlayerbotPve::OnyxiaWarder

#endif

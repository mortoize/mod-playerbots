/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCBPCPOLICY_H
#define PLAYERBOTS_ICCBPCPOLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace IccBpcPolicy
{
// Paired IcecrownCitadel/boss_blood_prince_council.cpp: Keleseth uses Shadow Lance,
// Taldaram and Valanar each run UpdateVictim and DoMeleeAttackIfReady independently.
// Invocation changes the DPS target, not the two melee threat lists.
struct PrinceTanks
{
    std::uint64_t Main = 0;
    std::uint64_t Keleseth = 0;
    std::uint64_t Taldaram = 0;
    bool operator==(PrinceTanks const&) const = default;
};

inline PrinceTanks AssignPrinces(std::uint64_t main, std::set<std::uint64_t> available, std::uint64_t kelesethHolder,
                                 std::uint64_t taldaramHolder, PrinceTanks previous = {})
{
    if (!main)
        return {};
    available.erase(0);
    available.erase(main);
    PrinceTanks result{main, 0, 0};
    // Observed external holders can keep their own prince, never get assigned a different one.
    if (kelesethHolder && kelesethHolder != main && !available.contains(kelesethHolder))
        result.Keleseth = kelesethHolder;
    if (taldaramHolder && taldaramHolder != main && taldaramHolder != result.Keleseth &&
        !available.contains(taldaramHolder))
        result.Taldaram = taldaramHolder;
    auto take = [&](std::uint64_t& slot, std::uint64_t guid)
    {
        if (!slot && available.erase(guid))
            slot = guid;
    };
    // Incidental threat on another bot must not swap the nucleus collector on every sample.
    take(result.Keleseth, previous.Keleseth);
    take(result.Keleseth, kelesethHolder);
    if (!result.Keleseth && !available.empty())
    {
        auto preferred = std::find_if(available.begin(), available.end(),
                                      [&](auto guid) { return guid != taldaramHolder && guid != previous.Taldaram; });
        if (preferred == available.end() && available.size() > 1)
            preferred =
                std::find_if(available.begin(), available.end(), [&](auto guid) { return guid != taldaramHolder; });
        take(result.Keleseth, preferred == available.end() ? *available.begin() : *preferred);
    }
    take(result.Taldaram, previous.Taldaram);
    take(result.Taldaram, taldaramHolder);
    if (!available.empty())
        take(result.Taldaram, *available.begin());
    return result;
}

enum class MeleeDuty
{
    None,
    Valanar,
    Taldaram,
    Both
};

inline MeleeDuty Duty(PrinceTanks const& assignment, std::uint64_t actor)
{
    if (!actor || !assignment.Main || actor == assignment.Keleseth)
        return MeleeDuty::None;
    if (actor == assignment.Main)
        return assignment.Taldaram ? MeleeDuty::Valanar : MeleeDuty::Both;
    return actor == assignment.Taldaram ? MeleeDuty::Taldaram : MeleeDuty::None;
}

// Prefer a shooter who can act from their current position. Never chase a
// bomb that is higher than the entire spell range above the shooter.
enum class Shot
{
    Invalid,
    Reposition,
    Retreat,
    Cast
};
inline Shot PlanShot(float distance, float vertical, float minimum, float maximum, bool visible)
{
    if (!std::isfinite(distance) || !std::isfinite(vertical) || !std::isfinite(minimum) || !std::isfinite(maximum) ||
        distance < 0 || minimum < 0 || maximum <= minimum || std::abs(vertical) > maximum)
        return Shot::Invalid;
    if (distance < minimum)
        return Shot::Retreat;
    return visible && distance <= maximum ? Shot::Cast : Shot::Reposition;
}

struct Bomb
{
    std::uint64_t Guid;
    float X;
    float Y;
    float Z;
};

struct Ranged
{
    std::uint64_t Guid;
    float X;
    float Y;
    float Z;
    unsigned Priority;
    float MinimumRange = 0;
    float MaximumRange = 80;
};

using Assignments = std::map<std::uint64_t, std::uint64_t>;
using BlockedLines = std::set<std::pair<std::uint64_t, std::uint64_t>>;

inline Assignments AssignBombs(std::vector<Bomb> bombs, std::vector<Ranged> const& ranged,
                               Assignments const& previous = {}, BlockedLines const& blocked = {})
{
    constexpr float maxRange = 80.0f;
    std::sort(bombs.begin(), bombs.end(), [](Bomb const& left, Bomb const& right)
              { return left.Z != right.Z ? left.Z < right.Z : left.Guid < right.Guid; });

    Assignments result;
    std::set<std::uint64_t> used;
    for (Bomb const& bomb : bombs)
    {
        Ranged const* best = nullptr;
        auto bestScore = std::tuple{true,
                                    true,
                                    true,
                                    std::numeric_limits<unsigned>::max(),
                                    std::numeric_limits<float>::max(),
                                    std::numeric_limits<std::uint64_t>::max()};
        auto const old = previous.find(bomb.Guid);
        for (Ranged const& member : ranged)
        {
            if (used.contains(member.Guid))
                continue;

            float const dx = member.X - bomb.X;
            float const dy = member.Y - bomb.Y;
            float const dz = member.Z - bomb.Z;
            float const distance = dx * dx + dy * dy + dz * dz;
            auto const shot = PlanShot(std::sqrt(distance), dz, member.MinimumRange, member.MaximumRange, true);
            if (shot == Shot::Invalid || distance > maxRange * maxRange)
                continue;

            // Prefer a clear shot, then keep the living owner. If all lines are blocked,
            // retain an owner who can move rather than leaving the bomb unassigned.
            auto const score = std::tuple{blocked.contains({bomb.Guid, member.Guid}),
                                          shot != Shot::Cast,
                                          old == previous.end() || old->second != member.Guid,
                                          member.Priority,
                                          distance,
                                          member.Guid};
            if (!best || score < bestScore)
            {
                best = &member;
                bestScore = score;
            }
        }

        if (best)
        {
            result.emplace(bomb.Guid, best->Guid);
            used.insert(best->Guid);
        }
    }

    return result;
}

enum class ActionKind
{
    Other,
    Survival,
    Mechanic,
    TargetSwitch,
    Formation,
    Chase,
    OffensiveAoe
};

inline bool Allows(ActionKind action, bool tankDuty, bool bombDuty, bool avoidDanger)
{
    switch (action)
    {
        case ActionKind::OffensiveAoe:
            return false;
        case ActionKind::TargetSwitch:
            return !tankDuty && !bombDuty && !avoidDanger;
        case ActionKind::Formation:
            return !tankDuty && !bombDuty && !avoidDanger;
        case ActionKind::Chase:
            return !avoidDanger;
        default:
            return true;
    }
}
}  // namespace IccBpcPolicy

#endif

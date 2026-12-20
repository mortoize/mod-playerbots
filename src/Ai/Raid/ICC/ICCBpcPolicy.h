/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCBPCPOLICY_H
#define PLAYERBOTS_ICCBPCPOLICY_H

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <vector>

namespace IccBpcPolicy
{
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
};

using Assignments = std::map<std::uint64_t, std::uint64_t>;

inline Assignments AssignBombs(std::vector<Bomb> bombs, std::vector<Ranged> const& ranged,
                               Assignments const& previous = {})
{
    constexpr float maxRange = 80.0f;
    std::sort(bombs.begin(), bombs.end(), [](Bomb const& left, Bomb const& right)
              { return left.Z != right.Z ? left.Z < right.Z : left.Guid < right.Guid; });

    Assignments result;
    std::set<std::uint64_t> used;
    for (Bomb const& bomb : bombs)
    {
        Ranged const* best = nullptr;
        float bestDistance = std::numeric_limits<float>::max();
        auto const old = previous.find(bomb.Guid);
        for (Ranged const& member : ranged)
        {
            if (used.contains(member.Guid))
                continue;

            float const dx = member.X - bomb.X;
            float const dy = member.Y - bomb.Y;
            float const dz = member.Z - bomb.Z;
            float const distance = dx * dx + dy * dy + dz * dz;
            if (distance > maxRange * maxRange)
                continue;

            if (old != previous.end() && old->second == member.Guid)
            {
                best = &member;
                break;
            }

            if (!best || member.Priority < best->Priority ||
                (member.Priority == best->Priority &&
                 (distance < bestDistance || (distance == bestDistance && member.Guid < best->Guid))))
            {
                best = &member;
                bestDistance = distance;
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

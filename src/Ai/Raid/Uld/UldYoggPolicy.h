/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ULD_YOGG_POLICY_H
#define PLAYERBOTS_ULD_YOGG_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace UldYoggPolicy
{
// AzerothCore Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp: AddPortals
// summons 4/10 single-use NPCs for 25s. Prefer melee, leave tanks/healers
// upstairs, reserve a slot for each player already approaching a portal.
struct Member
{
    std::uint64_t guid;
    bool melee;
    std::vector<float> distances;
};

inline int Assign(std::uint64_t self, bool large, std::vector<Member> members, std::vector<bool> taken)
{
    if (!self || members.size() > 25 || taken.empty() || taken.size() > (large ? 10u : 4u))
        return -1;
    std::sort(members.begin(), members.end(),
              [](Member const& a, Member const& b) { return a.melee != b.melee ? a.melee : a.guid < b.guid; });
    for (auto const& member : members)
    {
        if (!member.guid || member.distances.size() != taken.size())
            return -1;
        int choice = -1;
        float best = 100;
        for (std::size_t i = 0; i < taken.size(); ++i)
            if (!taken[i] && member.distances[i] >= 0 && member.distances[i] < best)
            {
                choice = static_cast<int>(i);
                best = member.distances[i];
            }
        if (member.guid == self)
            return choice;
        if (choice >= 0)
            taken[choice] = true;
    }
    return -1;
}

// brain::DoAction opens only the current illusion's door when all its
// tentacles have died. DamageTaken kills early attackers.
inline unsigned Door(unsigned illusion) { return illusion >= 1 && illusion <= 3 ? 194634 + illusion : 0; }

inline bool EnterBrain(unsigned illusion, unsigned entry, bool open, bool inducing, bool reprisal)
{
    return Door(illusion) && Door(illusion) == entry && open && inducing && !reprisal;
}

inline bool Leave(unsigned remainingMs, float yards, float speed, bool inducing, bool phaseThree)
{
    return phaseThree || !inducing || !(speed > 0) || !std::isfinite(speed) || !(yards >= 0) || !std::isfinite(yards) ||
           remainingMs <= std::max(8000.0f, 4000 + 1000 * yards / speed);
}

// boss_yoggsaron_cloud checks a six-yard radius every 500 ms. Allow
// escapes from inside the margin, never cross another cloud to do so.
inline bool ClearsCloud(float x, float y, float dx, float dy, float radius)
{
    float length = dx * dx + dy * dy;
    if (!(length > 0) || !std::isfinite(length))
        return false;
    float t = std::clamp(-(x * dx + y * dy) / length, 0.0f, 1.0f);
    if (std::hypot(x, y) < radius)
        return t == 0 && std::hypot(x + dx, y + dy) > std::hypot(x, y);
    return std::hypot(x + t * dx, y + t * dy) >= radius;
}

inline int Priority(unsigned entry, bool phaseThree, bool weak)
{
    if (phaseThree)
    {
        if (entry == 33988 || entry == 36064)
            return weak ? 99 : 0;
        return entry == 33288 ? 1 : 99;
    }
    switch (entry)
    {
        case 33983:
            return 0;  // Free constricted players.
        case 33966:
            return 1;  // Crusher's raid-wide suppression.
        case 33985:
            return 2;
        default:
            return 99;
    }
}
}  // namespace UldYoggPolicy

#endif

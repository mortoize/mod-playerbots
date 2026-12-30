/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_VOA_POLICY_H
#define PLAYERBOTS_VOA_POLICY_H

#include <cmath>
#include <cstdint>
#include <span>

namespace VoAPolicy
{
// boss_emalon.cpp: four summons, respawn after four seconds next to Emalon.
// 64218 restores health before the first 64217 tick; at ten stacks 64219 kills the summon.
struct Minion
{
    std::uint64_t Guid = 0;
    bool Charging = false;
    unsigned Stacks = 0;
    bool Loose = false;
};

inline std::uint64_t Select(std::span<Minion const> minions, bool pickup)
{
    if (minions.size() > 4)
        return 0;
    Minion const* best = nullptr;
    for (auto const& minion : minions)
    {
        if (!minion.Guid || minion.Stacks >= 10 || (pickup ? !minion.Loose : !minion.Charging && !minion.Stacks))
            continue;
        if (!best || minion.Stacks > best->Stacks ||
            (minion.Stacks == best->Stacks && minion.Charging > best->Charging) ||
            (minion.Stacks == best->Stacks && minion.Charging == best->Charging && minion.Guid < best->Guid))
            best = &minion;
    }
    return best ? best->Guid : 0;
}

// 64216 has a 20-yard radius. 65279 reaches 100 yards; the paired
// spell_voa_lightning_nova scales damage by (70 - min(70, distance)) / 70.
// For the latter, aim for falloff while staying within healing range.
inline bool Retreat(std::uint32_t spell, float distance, bool tank)
{
    return !tank && std::isfinite(distance) && distance >= 0 &&
           ((spell == 64216 && distance < 23.0f) || (spell == 65279 && distance < 34.0f));
}

inline bool GroundRecovery(float z, float homeZ, bool falling)
{
    return !falling && std::isfinite(z) && std::isfinite(homeZ) && z < 80 && homeZ > z && homeZ - z <= 35;
}

// Toravon 71993 procs 72004 / 72098 (SpellDifficulty 2130). Three stacks is
// the handoff policy. Never ask a still-debuffed tank to take over.
constexpr bool Swap(unsigned victimStacks, unsigned candidateStacks, bool assignedPair, bool automatic)
{
    return assignedPair && automatic && victimStacks >= 3 && candidateStacks == 0;
}
}  // namespace VoAPolicy

#endif

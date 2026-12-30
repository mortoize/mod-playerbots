/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HOR_WAVE_POLICY_H
#define PLAYERBOTS_HOR_WAVE_POLICY_H

#include <cmath>
#include <cstdint>
#include <string_view>

namespace HoRWave
{
// halls_of_reflection.h, instance_halls_of_reflection.cpp::StartNextWave.
// Boss waves 5 and 10, reset, hallucination and the chase have separate mechanics.
inline constexpr std::uint32_t WaveNumber = 8;
inline bool Active(std::uint32_t wave) { return (wave >= 1 && wave <= 4) || (wave >= 6 && wave <= 9); }

// db_world creature.sql (map 668, mask 3) and creature_template.ScriptName.
// Spawn order is not wave order. The instance chooses live members itself.
inline std::string_view Script(std::uint32_t entry, std::uint32_t spawn)
{
    if (entry == 38177 && spawn >= 1971985 && spawn <= 1971990)
        return "npc_shadowy_mercenary";
    if (entry == 38173 && spawn >= 1971991 && spawn <= 1972000)
        return "npc_spectral_footman";
    if (entry == 38176 && spawn >= 1972001 && spawn <= 1972006)
        return "npc_tortured_rifleman";
    if (entry == 38175 && spawn >= 1972007 && spawn <= 1972012)
        return "npc_ghostly_priest";
    if (entry == 38172 && spawn >= 1972013 && spawn <= 1972018)
        return "npc_phantom_mage";
    return {};
}

// halls_of_reflection.cpp, SpellDifficulty.dbc 2159, 2141, 2140, 2139.
// The native priest retries Dark Mending after 3s when nobody qualifies.
// Observe the cast itself. Shoot 72208/72211 has prevention type 2.
inline unsigned InterruptRank(std::uint32_t entry, std::uint32_t spell, bool heroic)
{
    if (entry == 38175)
        return spell == (heroic ? 72324u : 72322u) ? 5 : spell == 72321 ? 4 : 0;
    if (entry != 38172)
        return 0;
    if (spell == (heroic ? 72170u : 72169u))
        return 3;
    if (spell == (heroic ? 72167u : 72166u))
        return 2;
    return spell == (heroic ? 72164u : 72163u) ? 1 : 0;
}

inline unsigned FocusRank(std::uint32_t entry, unsigned cast, bool attacksHealer)
{
    if (entry == 38175)
        return cast == 5 ? 7 : 6;
    if (entry != 38172 && entry != 38177 && entry != 38176 && entry != 38173)
        return 0;
    if (attacksHealer)
        return 5;
    return entry == 38172 ? 4 : entry == 38177 ? 3 : entry == 38176 ? 2 : 1;
}

// A configured or human order is a constraint, never permission to
// attack a dormant or crowd-controlled actor.
inline bool MayFocus(std::uint64_t guid, bool controlled, bool humanLed, std::uint64_t order)
{
    return guid && !controlled && (order ? guid == order : !humanLed);
}

// Emergency triage overrides routine pressure. Yield to another direct
// heal outside the critical range; the class healer retains normal care.
inline unsigned HealRank(float health, bool underAttack, bool periodic, bool incoming)
{
    if (!std::isfinite(health) || health <= 0 || health > 100 || (incoming && health > 25))
        return 0;
    if (health <= 30)
        return 3;
    if (health <= 50 && (underAttack || periodic))
        return 2;
    return health <= 65 && underAttack && periodic ? 1 : 0;
}

struct Priority
{
    std::uint64_t Guid = 0;
    unsigned Rank = 0;
    std::uint32_t Urgency = 0;  // Lower remaining cast time or health wins ties.

    bool Better(Priority const& other) const
    {
        if (!Guid || !Rank)
            return false;
        if (Rank != other.Rank)
            return Rank > other.Rank;
        if (Urgency != other.Urgency)
            return Urgency < other.Urgency;
        return Guid < other.Guid;
    }
};
}  // namespace HoRWave

#endif

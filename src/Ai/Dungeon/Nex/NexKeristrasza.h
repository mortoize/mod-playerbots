/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEXKERISTRASZA_H
#define PLAYERBOTS_NEXKERISTRASZA_H

#include <cstdint>

class PlayerbotAI;

namespace NexCold
{
// boss_keristrasza.cpp::JustEngagedWith, EVENT_ACHIEVEMENT_CHECK and EVENT_CRYSTAL_CHAINS.
// Spell.dbc: the 2s area periodic trigger applies 48095 (AURA_INTERRUPT_FLAG_MOVE).
// The prison belongs to the boss. Both player roots have DISPEL_MAGIC on effect 1.
constexpr std::uint32_t Prison = 47854, Pulse = 48094, Cold = 48095;
constexpr std::uint32_t Chains = 50997, Crystallize = 48179;

constexpr bool Active(std::uint32_t entry, std::uint32_t spawn, bool fighting, bool prison, bool disabled)
{
    return entry == 26723 && spawn == 126453 && fighting && !prison && !disabled;
}

constexpr bool Jump(unsigned stacks, bool pulse, bool rooted, bool moving, bool casting, bool hold)
{
    return stacks >= 2 && pulse && !rooted && !moving && !casting && !hold;
}

constexpr unsigned Priority(bool heroic, std::uint32_t aura, std::int32_t remaining, bool magic, bool pending,
                            bool urgentHeal, bool victim, bool healer, unsigned stacks)
{
    if (aura != (heroic ? Crystallize : Chains) || remaining <= 500 || !magic || pending || urgentHeal)
        return 0;
    // Save an at-risk achievement first. Then free the healer and the current victim.
    return 1u + (stacks >= 2 ? 4u : 0u) + (healer ? 2u : 0u) + (victim ? 1u : 0u);
}

bool NeedsJump(PlayerbotAI& ai);
bool CanFlank(PlayerbotAI& ai);
bool NeedsCleanse(PlayerbotAI& ai);
}  // namespace NexCold

#endif

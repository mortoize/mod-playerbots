/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEX_TELESTRA_H
#define PLAYERBOTS_NEX_TELESTRA_H

#include <cstdint>
#include <span>

class PlayerbotAI;
class Unit;

namespace NexTelestra
{
// boss_magus_telestra.cpp HandleApply/HandleRemove. Clones have the very same
// creature_template name as their summoner. Check both split signals even on heroic re-entry.
constexpr bool Phase(bool split, bool aura, bool notSelectable) { return split == aura && split == notSelectable; }

// Spell.dbc 47708/47709/47707. db_world.smart_scripts: Time Stop and Critter,
// then Blizzard, then Fire Blast. Keep the existing default order for unmarked clones.
constexpr unsigned Priority(std::uint32_t entry, std::uint32_t spell)
{
    // SummonProperties.dbc 64 uses SpellEffects.cpp summonWild. Object.cpp
    // WorldObject::SummonCreature passes spellId=0 to Map::SummonCreature.
    if (spell != 0)
        return 0;
    return entry == 26929 ? 1u : entry == 26930 ? 2u : entry == 26928 ? 3u : 0u;
}

struct Clone
{
    std::uint64_t Guid, Summoner;
    std::uint32_t Entry, Spell;
    bool Protected;
};

constexpr std::uint64_t Choose(std::span<Clone const> clones, std::uint64_t boss, std::uint64_t order, bool commanded)
{
    if (!boss || commanded || clones.size() > 3)
        return 0;
    unsigned seen = 0, best = 4;
    std::uint64_t selected = 0;
    for (auto const& clone : clones)
    {
        auto rank = Priority(clone.Entry, clone.Spell);
        if (!rank || !clone.Guid || clone.Summoner != boss)
            continue;
        if (seen & (1u << rank))
            return 0;
        seen |= 1u << rank;
        if (clone.Protected || (order && order != clone.Guid) || rank >= best)
            continue;
        selected = clone.Guid;
        best = rank;
    }
    return selected;
}

bool Firebomb(PlayerbotAI& ai);
Unit* Select(PlayerbotAI& ai);
}  // namespace NexTelestra

#endif

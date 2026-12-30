/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ENCOUNTER_CAST_OBSERVER_H
#define PLAYERBOTS_ENCOUNTER_CAST_OBSERVER_H

#include "EncounterCastSignals.h"

class Map;
class Spell;

namespace PlayerbotPve
{
// Exact ICC boss identities, instance selectors and cast roots from the paired
// icecrown_citadel.h, boss_the_lich_king.cpp and boss_festergut.cpp.
struct IccMitigationCast
{
    std::uint32_t Entry;
    std::uint32_t Selector;
    std::uint32_t Root;
};

inline constexpr IccMitigationCast IccMitigationCasts[] = {{36597, 12, 70541}, {36626, 4, 69195}};

inline constexpr IccMitigationCast const* FindIccMitigationCast(std::uint32_t entry)
{
    for (auto const& cast : IccMitigationCasts)
        if (cast.Entry == entry)
            return &cast;
    return nullptr;
}

enum class EnemyCastLifecycle : std::uint8_t
{
    Prepared,
    Executed,
    Cancelled
};

// Invoke on the native map owner. Public instance state must identify the actual encounter creature.
void ObserveEncounterCast(Map& map, EncounterCastSignals& signals, std::uint64_t incarnation, Spell& spell,
                          EnemyCastLifecycle lifecycle, Milliseconds now);
void RefreshEncounterCasts(Map& map, EncounterCastSignals& signals, Milliseconds now);
}  // namespace PlayerbotPve

#endif

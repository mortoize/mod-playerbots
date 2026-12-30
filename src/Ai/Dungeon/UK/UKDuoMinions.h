/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UK_DUO_MINIONS_H
#define PLAYERBOTS_UK_DUO_MINIONS_H

#include <cstdint>

namespace UkDuo
{
// boss_skarvald_dalronn.cpp uses the same heroic event on Dalronn and
// his ghost. Spell.dbc 52611 summons 28878 and triggers 52612 for the
// second summon. SpellInfoCorrections.cpp changes property 61 to 64:
// Spell::EffectSummonType uses summonWild. WorldObject::SummonCreature
// passes spellId zero, retaining the actual TempSummon summoner GUID.
inline bool IsDalronnWave(std::uint32_t entry, std::uint32_t createdBy, std::uint64_t summoner, std::uint64_t original,
                          std::uint64_t ghost)
{
    return entry == 28878 && createdBy == 0 && original && original != ghost &&
           (summoner == original || (ghost && summoner == ghost));
}

struct MinionPriority
{
    std::uint64_t Guid = 0;
    bool ThreatensHealer = false;
    bool AlreadyCovered = false;

    bool PreferTo(MinionPriority const& previous) const
    {
        if (!Guid)
            return false;
        if (!previous.Guid)
            return true;
        if (ThreatensHealer != previous.ThreatensHealer)
            return ThreatensHealer;
        if (AlreadyCovered != previous.AlreadyCovered)
            return !AlreadyCovered;
        return Guid < previous.Guid;
    }
};
}  // namespace UkDuo

#endif

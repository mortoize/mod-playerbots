/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEX_RIFT_H
#define PLAYERBOTS_NEX_RIFT_H
#include <cstdint>
class PlayerbotAI;
class Unit;

namespace NexRift
{
// boss_anomalus.cpp counts its summons. Only their deaths advance shield removal.
constexpr bool Matches(std::uint32_t entry, std::uint64_t summoner, std::uint64_t boss, bool shield)
{
    return shield && entry == 26918 && boss && summoner == boss;
}
Unit* Select(PlayerbotAI& ai);
}  // namespace NexRift
#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_DEMAND_H
#define PLAYERBOTS_PVE_LFG_DEMAND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <span>
#include <vector>

class Player;

namespace PlayerbotPve
{
// World-thread only. Store identity, never a Player pointer between updates.
void ClearPveRandomDemand();
void ObservePveRandomDemand(Player& member, std::uint32_t category);
bool CanFillPveRandomDemand(Player& bot, std::uint32_t category, std::uint8_t role);

// Native role bits from DungeonFinding/LFG.h. Test every legal interpretation
// of flexible roles without changing the selections made by real players.
inline bool PveLfgRoleFits(std::span<std::uint8_t const> existing, std::uint8_t candidate)
{
    constexpr std::uint8_t tank = 2, healer = 4, damage = 8;
    if (existing.empty() || existing.size() >= 5 || (candidate != tank && candidate != healer && candidate != damage))
        return false;
    auto fits = [&](auto&& self, std::size_t next, unsigned tanks, unsigned healers, unsigned dps) -> bool
    {
        if (tanks > 1 || healers > 1 || dps > 3)
            return false;
        if (next == existing.size())
            return true;
        auto role = existing[next];
        if (role > 15)
            return false;
        return ((role & tank) && self(self, next + 1, tanks + 1, healers, dps)) ||
               ((role & healer) && self(self, next + 1, tanks, healers + 1, dps)) ||
               ((role & damage) && self(self, next + 1, tanks, healers, dps + 1));
    };
    return fits(fits, 0, candidate == tank, candidate == healer, candidate == damage);
}

enum class PveLfgDemandKind : std::uint8_t
{
    Unknown,
    Party,
    Random,
    Raid
};

struct PveLfgDemand
{
    std::uint32_t Dungeon = 0;
    PveLfgDemandKind Kind = PveLfgDemandKind::Unknown;
};

// Select from unique dungeon IDs in ascending order. Native LFGJoin permits at most 50 slots.
inline std::vector<std::uint32_t> SelectPveLfgDemand(std::vector<PveLfgDemand> const& demand, std::size_t selection)
{
    std::map<std::uint32_t, PveLfgDemandKind> unique;
    for (auto const& entry : demand)
    {
        if (!entry.Dungeon || (entry.Kind != PveLfgDemandKind::Party && entry.Kind != PveLfgDemandKind::Random &&
                               entry.Kind != PveLfgDemandKind::Raid))
            return {};
        auto [found, inserted] = unique.emplace(entry.Dungeon, entry.Kind);
        if (!inserted && found->second != entry.Kind)
            return {};
    }
    if (selection >= unique.size())
        return {};
    auto chosen = std::next(unique.begin(), selection);
    if (chosen->second == PveLfgDemandKind::Random)
        return {chosen->first};
    std::vector<std::uint32_t> selected;
    for (auto const& [dungeon, kind] : unique)
        if (kind == chosen->second)
            selected.push_back(dungeon);
    constexpr std::size_t maximumSlots = 50;
    if (selected.size() > maximumSlots)
        return {};
    return selected;
}
}  // namespace PlayerbotPve

#endif

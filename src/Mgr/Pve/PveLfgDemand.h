/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_DEMAND_H
#define PLAYERBOTS_PVE_LFG_DEMAND_H

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <vector>

namespace PlayerbotPve
{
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

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_SHIELD_H
#define PLAYERBOTS_PVE_UK_SHIELD_H

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

class Player;

namespace PlayerbotPve
{
// One observed effect-0 pool. Spell zero means absent, nullopt means ambiguous or unsupported.
struct PveUkShield
{
    std::uint64_t Tank = 0;
    std::uint64_t Priest = 0;
    std::uint32_t Spell = 0;
    std::uint32_t Remaining = 0;
    std::uint32_t DurationMs = 0;
    std::uint32_t OtherAbsorbs = 0;
    bool LastsThrough(std::uint32_t offset) const { return Remaining && DurationMs > offset; }
};

std::optional<PveUkShield> ObservePveUkShield(Player& tank);

struct PveUkShieldHit
{
    std::uint32_t OffsetMs;
    std::uint32_t Amount;
};

// Upper bound for an ordered sequence of physical/fire hits relative to this observation.
// No reapplication, other pools, school bypass or future casting credit. Never an admission value.
inline std::optional<std::uint32_t> PreviewPveUkShield(PveUkShield const& pool, std::span<PveUkShieldHit const> hits)
{
    if (!pool.Tank || !pool.Priest || !pool.Spell || !pool.Remaining || !pool.DurationMs || pool.OtherAbsorbs ||
        hits.size() > 256)
        return std::nullopt;

    std::uint32_t absorbed = 0, previous = 0;
    for (auto const& hit : hits)
    {
        if (hit.OffsetMs < previous)
            return std::nullopt;
        previous = hit.OffsetMs;
        if (pool.LastsThrough(hit.OffsetMs))
            absorbed += std::min(hit.Amount, pool.Remaining - absorbed);
    }
    return absorbed;
}
}  // namespace PlayerbotPve

#endif

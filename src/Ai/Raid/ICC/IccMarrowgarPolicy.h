/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_MARROWGAR_POLICY_H
#define PLAYERBOTS_ICC_MARROWGAR_POLICY_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace IccMarrowgarPolicy
{
struct Rescuer
{
    std::uint64_t Guid;
    bool Headless;
    bool Available;
    bool Damage;
    bool Tank;
    bool Healer;
    bool Victim;
    bool Melee;
};

inline bool CanRescue(Rescuer const& actor)
{
    return actor.Guid && actor.Headless && actor.Available && actor.Damage && !actor.Tank && !actor.Healer &&
           !actor.Victim;
}

inline constexpr float MeleeRange = 20.0f;

inline bool PreferMelee(float distance, float nearest, bool tankSpike, bool inFront, bool coldflame)
{
    return distance >= 0.0f && distance < MeleeRange && distance < nearest && !tankSpike && !inFront &&
           !coldflame;
}

// boss_lord_marrowgar.cpp summons one spike in 10-player raids and up to three in 25-player raids.
// Use the actual survivors and preserve the original contiguous GUID groups.
inline std::optional<std::size_t> RangedSpike(std::vector<Rescuer> const& party, std::uint64_t self, std::size_t spikes)
{
    if (!spikes)
        return std::nullopt;

    std::size_t index = 0;
    std::size_t total = 0;
    bool found = false;
    for (auto const& actor : party)
    {
        if (!CanRescue(actor) || actor.Melee)
            continue;
        ++total;
        if (actor.Guid < self)
            ++index;
        if (actor.Guid == self)
            found = true;
    }
    if (!found)
        return std::nullopt;

    auto const base = total / spikes;
    auto const extra = total % spikes;
    for (std::size_t i = 0; i < spikes; ++i)
    {
        auto const count = base + (i < extra ? 1u : 0u);
        if (index < count)
            return i;
        index -= count;
    }
    return std::nullopt;
}
}  // namespace IccMarrowgarPolicy

#endif

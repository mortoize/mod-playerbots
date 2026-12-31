/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_GALLERY_H
#define PLAYERBOTS_PVE_UK_GALLERY_H

#include <algorithm>
#include <cmath>

#include "PveUkForgeDamage.h"
#include "PveUkHallProgress.h"

namespace PlayerbotPve
{
inline bool IsPveUkGalleryGhoul(std::uint32_t entry, std::uint32_t spawn)
{
    return entry == 24084 && (spawn == 125959 || spawn == 125960 || spawn == 125963 || spawn == 125964 ||
                              spawn == 125965 || spawn == 125973);
}

// A blocked, current tank step only. Linked actors, another simultaneous
// contact and a shorter viable step all take precedence over a ranged pull.
inline bool PveUkGalleryContact(PveUkHallProgress const& hall, std::uint64_t tank, std::uint32_t instance,
                                Milliseconds now)
{
    auto const& step = hall.Step;
    if (!tank || !instance || step.Actor != tank || step.Instance != instance || step.Map != 574 || !step.Phase ||
        !step.SampledAt || now < step.SampledAt || now - step.SampledAt > 250 || hall.Blockers.size() != 1 ||
        !hall.Linked.empty() || !std::isfinite(step.Length) || step.Length <= 1 || step.Length > 6 ||
        step.Points.size() < 2 || step.Points.size() > 32 || step.Points.front() != step.Start ||
        !WithinPveUkHall(step.Destination) || !std::all_of(step.Points.begin(), step.Points.end(), WithinPveUkHall))
        return false;
    auto const& contact = hall.Blockers.front();
    return contact.Guid && IsPveUkGalleryGhoul(contact.Source.Entry, contact.Source.Spawn) &&
           std::isfinite(contact.AlongStep) && contact.AlongStep >= 0 && contact.AlongStep <= step.Length &&
           !PveUkHallPrefix(hall);
}

// creature.sql 125974 and waypoint_data 1259740. Include the initial
// departure from home. Reject the entire bounding rectangle, even across LOS.
inline constexpr std::array<std::array<float, 3>, 5> PveUkOverseerRoute{{{126.307f, 273.061f, 42.871f},
                                                                         {139.312f, 280.748f, 42.8666f},
                                                                         {150.295f, 273.444f, 42.8666f},
                                                                         {138.731f, 281.758f, 42.8666f},
                                                                         {129.301f, 272.882f, 42.8666f}}};

inline bool PveUkGalleryOutsidePatrol(float x, float y, float margin)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(margin) || margin <= 0)
        return false;
    return std::hypot(x - std::clamp(x, 126.307f, 150.295f), y - std::clamp(y, 272.882f, 281.758f)) > margin;
}

// Charge the first swing immediately and reserve the native 20% parry-haste
// floor as in PveUkWeaponsmithWindow. No block, armor or tank damage credit.
// Decrepify (42702) reduces strength and speed, not Frostbolt output.
inline std::optional<double> PveUkGhoulPressure(std::uint32_t ms, std::uint32_t base, std::uint32_t reset,
                                                std::uint32_t maximum)
{
    auto interval = std::min(base / 5, reset);
    if (!ms || ms > 120000 || !interval || !maximum)
        return std::nullopt;
    return double(maximum) * (1 + ms / interval);
}

std::optional<PveUkForgeDamageEstimate> ObservePveUkGalleryDamage(Creature& ghoul, std::span<Player* const> party,
                                                                  std::span<PveReadinessSnapshot const> snapshots,
                                                                  std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

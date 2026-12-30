/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_CATEGORY_H
#define PLAYERBOTS_PVE_LFG_CATEGORY_H

#include <span>

#include "PveReadiness.h"

namespace PlayerbotPve
{
struct PveRandomDungeonSlot
{
    std::uint32_t DungeonId = 0;
    std::uint32_t MapId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint8_t Difficulty = 0;
    Readiness Content = Readiness::Unknown;
    bool operator==(PveRandomDungeonSlot const&) const = default;
};

struct PveRandomCategory
{
    std::uint32_t CategoryId = 0;
    std::uint8_t Difficulty = 0;
    std::vector<PveRandomDungeonSlot> Slots;
    bool operator==(PveRandomCategory const&) const = default;
};

struct PveRandomMapReadiness
{
    std::uint32_t MapId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint8_t Difficulty = 0;
    Readiness Cohort = Readiness::Unknown;
};

struct PveRandomLevelWindow
{
    std::uint32_t DungeonId = 0;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;
    std::uint16_t MinimumItemLevel = 0;
    bool Enabled = true;
};

// World thread only. The native LFG level override differs from direct map admission.
std::optional<std::vector<PveRandomLevelWindow>> CapturePveRandomLevelWindows(PveRandomCategory const& category);

// Invoke only on the world thread. This is a conservative category superset, not native eligibility or queue ACK.
std::optional<PveRandomCategory> CapturePveRandomCategory(std::uint32_t category);
// Every possible slot needs content coverage and a current role/gear/mechanics plan for this exact cohort.
Readiness EvaluatePveRandomCoverage(PveRandomCategory const& category, std::span<PveRandomMapReadiness const> cohort);
}  // namespace PlayerbotPve

#endif

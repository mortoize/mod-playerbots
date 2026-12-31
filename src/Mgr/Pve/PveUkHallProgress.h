/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_HALL_PROGRESS_H
#define PLAYERBOTS_PVE_UK_HALL_PROGRESS_H

#include "PveGroundPath.h"
#include "PveOrderedPackGoals.h"

namespace PlayerbotPve
{
struct PveUkHallSource
{
    PveNativeSpawnAnchor Source;
    std::array<float, 3> Home;
    std::uint32_t Link = 0;  // Original formation leader or the paired encounter's first spawn.
};

struct PveUkHallActor
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;  // Zero with no Respawn marks an unloaded distant source, never a kill.
    std::array<float, 3> Position{};
    float Margin = 0;
    std::optional<PveNativeRespawnObservation> Respawn;
};

struct PveUkHallContact
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    float AlongStep = 0;
};

struct PveUkHallProgress
{
    PveGroundPathObservation Step;
    std::vector<PveUkHallContact> Blockers;
    std::vector<PveUkHallActor> Linked;
    std::uint16_t DistantUnloaded = 0;
};

std::span<PveUkHallSource const> PveUkHallSources();
bool WithinPveUkUpperRoute(std::array<float, 3> const& point);
bool CanApproachPveUkIngvar(PveContentObservation const& content, std::uint8_t difficulty);
std::optional<std::array<float, 3>> ObservePveUkIngvarDestination(Map& map, std::uint32_t commonPhase);
bool WithinPveUkHall(std::array<float, 3> const& point);
bool CanStagePveUkHall(PveUkHallProgress const& progress, std::uint64_t tank, std::uint32_t instance, Milliseconds now);
std::optional<PveUkHallProgress> AssessPveUkHallProgress(PveContentObservation const& content, std::uint8_t difficulty,
                                                         PveGroundPathObservation const& step,
                                                         std::span<PveUkHallActor const> actors, Milliseconds now);

// A shorter destination on the same corridor before an original tunnel ghoul.
// The hint is never a path. Rebuild and assess it before ordinary party clearance.
std::optional<std::array<float, 3>> PveUkHallPrefix(PveUkHallProgress const& progress);

// Map-owner observation only. The six-yard step is a geometry hint for one actor.
// No claim of party clearance, patrol prediction, assist chain, movement or pull authority.
// Linked candidates are not guaranteed adds. Absence of contacts is not an all-clear.
std::optional<PveUkHallProgress> ObservePveUkHallProgress(Player& player, PveGroundPathDiagnostic* diagnostic = nullptr,
                                                          bool tryPrefix = false);
}  // namespace PlayerbotPve

#endif

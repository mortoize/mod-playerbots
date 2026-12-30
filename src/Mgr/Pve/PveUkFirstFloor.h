/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FIRST_FLOOR_H
#define PLAYERBOTS_PVE_UK_FIRST_FLOOR_H

#include <algorithm>
#include <cmath>

#include "PveRunMapStore.h"

namespace PlayerbotPve
{
// The first boss patrols. Select a current native anchor only after the ordered forge
// observer proved all three kills. This is a path destination, never permission to attack.
inline std::optional<std::array<float, 3>> PveUkPrinceDestination(PveRunMapReadiness const& report, Milliseconds now)
{
    if (report.OpeningPack.State != PveObjectiveState::Satisfied || report.OpeningPack.InProgress ||
        report.OrderedPacks.State != PveObjectiveState::Satisfied || report.OrderedPacks.InProgress ||
        report.Encounter.State != PveObjectiveState::Pending || report.Encounter.Goal != 1 ||
        report.Encounter.InProgress || report.Anchors.size() != 1)
        return std::nullopt;
    auto const& boss = report.Anchors.front();
    auto const& point = boss.Position;
    if (boss.Source.Spawn != 126025 || boss.Source.Entry != 23953 || !boss.Guid || !boss.Alive || !boss.Targetable ||
        !boss.Phase || !boss.SampledAt || now < boss.SampledAt || now - boss.SampledAt > 500 ||
        !std::all_of(point.begin(), point.end(), [](float coordinate) { return std::isfinite(coordinate); }) ||
        point[2] < 0 || point[2] > 45)
        return std::nullopt;
    return point;
}
}  // namespace PlayerbotPve

#endif

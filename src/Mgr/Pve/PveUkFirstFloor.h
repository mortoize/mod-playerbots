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

// Normal UK, first drake and handler. The ranged line can finish nearly forty yards
// from the tank. This volume permits only individual regroup steps after both kills.
inline bool PveUkFirstDrakeRegroupPoint(std::array<float, 3> const& p)
{
    return p[0] >= 340 && p[0] <= 381 && p[1] >= 125 && p[1] <= 160 && p[2] >= 30 && p[2] <= 32;
}

inline bool PveUkFirstDrakeRegroupGap(float gap, bool lostSight)
{
    return std::isfinite(gap) && gap > (lostSight ? 1.0f : 10.0f) && gap <= 42.0f;
}

// db_world creature.sql (574, spawnMask 3) and creature_formations.sql, groupAI 5.
// Only the four Prince-room guards share 126032. Upper drake 1971380 and the boss's
// combat-only skeletons/tombs are intentionally absent. This is not a mandatory kill list.
struct PveUkDrakeSource
{
    PveNativeSpawnAnchor Source;
    std::array<float, 3> Home;
    bool RoomFormation = false;
};

inline constexpr std::array<PveUkDrakeSource, 17> PveUkDrakeSources{{
    {{24083, 125948}, {337.243f, 211.333f, 30.8972f}},
    {{24083, 125949}, {316.362f, 170.318f, 30.8817f}},
    {{24083, 125950}, {397.982f, 157.672f, 30.8612f}},
    {{24083, 125951}, {336.800f, 100.422f, 30.8471f}},
    {{24083, 125953}, {352.618f, 151.977f, 30.8487f}},
    {{24082, 1971381}, {344.983f, 157.278f, 30.8423f}},
    {{24082, 1971382}, {393.243f, 149.484f, 30.8612f}},
    {{24082, 1971383}, {377.682f, 183.172f, 30.8612f}},
    {{24082, 1971384}, {342.115f, 202.497f, 30.8997f}},
    {{24082, 1971385}, {327.887f, 205.659f, 30.9036f}},
    {{23956, 126030}, {323.269f, 253.632f, 30.8312f}},
    {{23956, 126031}, {331.669f, 250.869f, 30.8304f}},
    {{23960, 126040}, {329.220f, 258.245f, 30.8287f}},
    {{23956, 126032}, {221.203f, 200.627f, 40.9015f}, true},
    {{23960, 126041}, {211.367f, 194.883f, 40.9015f}, true},
    {{23960, 126042}, {208.512f, 231.513f, 40.9014f}, true},
    {{23961, 126046}, {197.267f, 225.973f, 40.9016f}, true},
}};

struct PveUkDrakePresence
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    bool Direct = false;
    bool Helper = false;
    std::optional<PveNativeRespawnObservation> Respawn;
};

inline std::optional<std::vector<std::uint64_t>> SelectPveUkDrakeBlockers(std::span<PveUkDrakePresence const> scene,
                                                                          std::uint32_t phase, Milliseconds now)
{
    if (!phase || !now || scene.size() != PveUkDrakeSources.size())
        return std::nullopt;
    std::vector<std::uint64_t> living, blockers;
    bool linked = false;
    for (std::size_t i = 0; i < scene.size(); ++i)
    {
        auto const& row = PveUkDrakeSources[i];
        auto const& actor = scene[i];
        if (actor.Source.Spawn != row.Source.Spawn || actor.Source.Entry != row.Source.Entry)
            return std::nullopt;
        if (!actor.Guid)
        {
            if (actor.Direct || actor.Helper || !actor.Respawn || actor.Respawn->Source.Entry != row.Source.Entry ||
                actor.Respawn->Source.Spawn != row.Source.Spawn || !(actor.Respawn->Phase & phase) ||
                !IsPveNativeRespawnPending(*actor.Respawn, now))
                return std::nullopt;
            continue;
        }
        if (actor.Respawn || std::find(living.begin(), living.end(), actor.Guid) != living.end())
            return std::nullopt;
        living.push_back(actor.Guid);
        linked |= row.RoomFormation && (actor.Direct || actor.Helper);
    }
    for (std::size_t i = 0; i < scene.size(); ++i)
        if (scene[i].Guid && (scene[i].Direct || scene[i].Helper || (linked && PveUkDrakeSources[i].RoomFormation)))
            blockers.push_back(scene[i].Guid);
    return blockers;
}
}  // namespace PlayerbotPve

#endif

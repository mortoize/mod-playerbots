/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_OBJECTIVE_PROGRESS_H
#define PLAYERBOTS_PVE_OBJECTIVE_PROGRESS_H

#include "PveContent.h"
#include "PveObjectiveCatalog.h"

namespace PlayerbotPve
{
enum class PveObjectiveState : std::uint8_t
{
    Unknown,
    Pending,
    Satisfied
};

struct PveObjectiveProgress
{
    PveObjectiveState State = PveObjectiveState::Unknown;
    std::uint16_t Required = 0;
    std::uint16_t Satisfied = 0;
    std::uint16_t Unknown = 0;
    std::uint16_t Pending = 0;
};

// A caller must separately establish current map/instance authority, route and native exit/outro evidence.
// Optional objectives are explicit selector symbols; they never become mandatory merely by being declared.
PveObjectiveProgress EvaluatePveObjectives(PveContentObservation const& observed, std::uint8_t difficulty,
                                           std::span<std::string_view const> optional = {});
// Preferred order for the mandatory raid objectives. An active fight overrides wing preference.
// Neither a pending objective nor a completed list authorizes movement, combat or a clear.
struct PveRaidGoal
{
    PveObjectiveState State = PveObjectiveState::Unknown;
    std::string_view Symbol;
    PveObjectiveKind Kind = PveObjectiveKind::Encounter;
    bool InProgress = false;
};
PveRaidGoal SelectPveRaidGoal(PveContentObservation const& observed, std::uint8_t difficulty);
}  // namespace PlayerbotPve

#endif

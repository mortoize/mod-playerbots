/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_RUNTIME_H
#define PLAYERBOTS_PVE_RUN_RUNTIME_H

#include "PveRunController.h"

class Player;

namespace PlayerbotPve
{
// World owner only. Existing claims count separately while transferring maps.
bool IsPvePoolSessionAvailable(Player const* player);
PveId GeneratePveId();
std::optional<PveId> ProposeAutonomousPveRun(PveRunProposal proposal);
std::optional<PveAdmissionProgress> InspectAutonomousPveRun(PveId const& run);
void UpdateAutonomousPveRuns();
void StopAutonomousPveRuns();
}  // namespace PlayerbotPve

#endif

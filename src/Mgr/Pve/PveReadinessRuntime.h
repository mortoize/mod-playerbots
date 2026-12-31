/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_READINESS_RUNTIME_H
#define PLAYERBOTS_PVE_READINESS_RUNTIME_H

#include "PveReadinessStore.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
PveActorIdentity CapturePveActor(Player const* player, PlayerbotAI* ai);
// Owner-map-thread observation only; this nominal build role never grants combat readiness.
Role CapturePveCandidateRole(Player& player);
// Owner-map only. This excludes native activity; world-side pool/LFG/lease checks are independent.
bool HasPveWarriorTankSkill(Player& player);
Readiness CapturePveFormationAvailability(Player& player, PlayerbotAI* ai);
PveReadinessSnapshot CapturePveReadiness(Player& player, PlayerbotAI* ai, PveReadinessTicket ticket);
void PublishRequestedPveReadiness(Player* player);
}  // namespace PlayerbotPve

#endif

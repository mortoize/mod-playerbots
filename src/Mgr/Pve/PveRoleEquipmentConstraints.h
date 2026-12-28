/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */
#ifndef PLAYERBOTS_PVE_ROLE_EQUIPMENT_CONSTRAINTS_H
#define PLAYERBOTS_PVE_ROLE_EQUIPMENT_CONSTRAINTS_H

#include "PveReadiness.h"

namespace PlayerbotPve
{
struct PveReadinessSnapshot;

// Structural native item-use/durability constraints and the warrior/paladin tank shield.
// Ready here does not establish a complete loadout, gear quality, performance or pull authority.
Readiness EvaluatePveRoleEquipmentConstraints(PveReadinessSnapshot const& actor, Role assignedRole);
}  // namespace PlayerbotPve
#endif

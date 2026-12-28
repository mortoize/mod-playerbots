/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PoSTriggers.h"
#include "ThreatHelpers.h"

Unit* FindPitOfSaronThreatTarget(Player* bot, uint32 entry)
{
    // Original creature202042 and pit_of_saron.h DATA_TYRANNUS_GUID=15. Tyrannus is
    // summoned by the original event, so a nearest-entry/static-spawn substitute is invalid.
    if (entry == NPC_ICK)
        return FindNativeThreatTarget(bot,
                                      {658, NPC_ICK, "instance_pit_of_saron", NativeThreatSourceKind::Spawn, 202042});
    if (entry == NPC_TYRANNUS)
        return FindNativeThreatTarget(
            bot, {658, NPC_TYRANNUS, "instance_pit_of_saron", NativeThreatSourceKind::InstanceGuid, 15});
    return nullptr;
}

bool IckAndKrickTrigger::IsActive() { return FindPitOfSaronThreatTarget(bot, NPC_ICK); }

bool TyrannusTrigger::IsActive() { return FindPitOfSaronThreatTarget(bot, NPC_TYRANNUS); }

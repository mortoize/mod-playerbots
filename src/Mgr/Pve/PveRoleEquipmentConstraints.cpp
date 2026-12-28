/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */
#include "PveRoleEquipmentConstraints.h"

#include <algorithm>
#include <array>

#include "ItemTemplate.h"
#include "Player.h"
#include "PveReadinessStore.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
Readiness EvaluatePveRoleEquipmentConstraints(PveReadinessSnapshot const& actor, Role assignedRole)
{
    constexpr std::array classes{CLASS_WARRIOR,      CLASS_PALADIN, CLASS_HUNTER, CLASS_ROGUE,   CLASS_PRIEST,
                                 CLASS_DEATH_KNIGHT, CLASS_SHAMAN,  CLASS_MAGE,   CLASS_WARLOCK, CLASS_DRUID};
    if (std::find(classes.begin(), classes.end(), actor.Class) == classes.end() ||
        (assignedRole != Role::Tank && assignedRole != Role::Healer && assignedRole != Role::Damage))
        return Readiness::Unknown;
    bool unknown = false;
    for (auto const& item : actor.Equipment)
    {
        if (!item.Guid && !item.Entry)
            continue;
        if (!item.Guid || !item.Entry || !item.TemplateKnown || !item.NativeUseError)
        {
            unknown = true;
            continue;
        }
        if (*item.NativeUseError != EQUIP_ERR_OK || (item.MaximumDurability && !item.Durability))
            return Readiness::NotReady;
        unknown = unknown || item.Durability > item.MaximumDurability;
    }
    if (assignedRole == Role::Tank && (actor.Class == CLASS_WARRIOR || actor.Class == CLASS_PALADIN))
    {
        auto const& shield = actor.Equipment[EQUIPMENT_SLOT_OFFHAND];
        if (!shield.Guid && !shield.Entry)
            return Readiness::NotReady;
        if (shield.TemplateKnown &&
            (shield.Class != ITEM_CLASS_ARMOR || shield.Subclass != ITEM_SUBCLASS_ARMOR_SHIELD ||
             shield.InventoryType != INVTYPE_SHIELD))
            return Readiness::NotReady;
    }
    return unknown ? Readiness::Unknown : Readiness::Ready;
}
}  // namespace PlayerbotPve

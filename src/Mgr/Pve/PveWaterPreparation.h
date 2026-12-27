/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_WATER_PREPARATION_H
#define PLAYERBOTS_PVE_WATER_PREPARATION_H

#include <cstdint>

#include "Action.h"
#include "Trigger.h"

class Player;
class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
// Real inventory/native spell observations only; never grants an item or restores a resource.
bool HasPveUsableDrink(Player& player, std::uint32_t minimumRequiredLevel = 0);
std::uint32_t FindPveWaterPreparationSpell(PlayerbotAI& ai);
bool IsPveWaterPreparationSpellAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target);
bool ExecutePveWaterPreparation(PlayerbotAI& ai);

class PveWaterPreparationAction final : public Action
{
public:
    explicit PveWaterPreparationAction(PlayerbotAI* ai) : Action(ai, "pve prepare water") {}
    bool isUseful() override { return FindPveWaterPreparationSpell(*botAI) != 0; }
    bool isPossible() override;
    bool Execute(Event) override { return ExecutePveWaterPreparation(*botAI); }
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override { return FindPveWaterPreparationSpell(*botAI); }
};

class PveWaterPreparationTrigger final : public Trigger
{
public:
    explicit PveWaterPreparationTrigger(PlayerbotAI* ai) : Trigger(ai, "pve prepare water", 1) {}
    bool IsActive() override { return FindPveWaterPreparationSpell(*botAI) != 0; }
};
}  // namespace PlayerbotPve
#endif

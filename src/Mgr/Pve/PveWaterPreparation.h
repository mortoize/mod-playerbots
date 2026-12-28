/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_WATER_PREPARATION_H
#define PLAYERBOTS_PVE_WATER_PREPARATION_H

#include <cstdint>
#include <optional>

#include "Action.h"
#include "Trigger.h"

class Player;
class Item;
struct ItemTemplate;
class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
enum class PveRecoverySupplyKind : std::uint8_t
{
    Food = 1,
    Water = 2
};

struct PveRecoveryItemStack
{
    std::uint64_t Guid = 0;
    std::uint32_t Entry = 0;
    std::uint32_t Count = 0;
    std::uint32_t RequiredLevel = 0;
    std::uint8_t RecoveryMask = 0;
    bool operator==(PveRecoveryItemStack const&) const = default;
};

using PveConjuredWaterStack = PveRecoveryItemStack;
std::optional<PveRecoveryItemStack> ObservePveRecoveryItem(Player& owner, PveRecoverySupplyKind kind);

// Native recovery effect bits: Food1/Water2; zero means absent, unusable or unsupported.
std::uint8_t GetPveRecoveryItemMask(Player& consumer, ItemTemplate const* item);
bool IsPveRecoveryItemUseAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target, Item const* item);
std::optional<PveConjuredWaterStack> ObservePveConjuredSupplyStack(Player& mage, Player& receiver,
                                                                   PveRecoverySupplyKind kind);
bool HasPveUsableSupply(Player& owner, PveRecoverySupplyKind kind, std::uint32_t minimumRequiredLevel = 0,
                        std::uint64_t excludedGuid = 0);
bool HasPveRecoverySupplyReserve(Player& owner, PveConjuredWaterStack const& item);
std::optional<std::uint32_t> ObservePveUsableFoodCount(Player& player, std::uint32_t minimumRequiredLevel = 0,
                                                       std::uint64_t excludedGuid = 0);
std::uint32_t FindPveFoodPreparationSpell(PlayerbotAI& ai);
bool IsPveFoodPreparationSpellAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target);
bool ExecutePveFoodPreparation(PlayerbotAI& ai);

// Value observations only; no trade, inventory write or spell permission.
bool IsPveQuietProvisioningCohort(PlayerbotAI& ai);
std::optional<PveConjuredWaterStack> ObservePveConjuredWaterStack(Player& mage, Player& receiver);

// Real inventory/native spell observations only; never grants an item or restores a resource.
std::optional<std::uint32_t> ObservePveUsableDrinkCount(Player& player, std::uint32_t minimumRequiredLevel = 0,
                                                        std::uint64_t excludedGuid = 0);
bool HasPveUsableDrink(Player& player, std::uint32_t minimumRequiredLevel = 0, std::uint64_t excludedGuid = 0);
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
class PveFoodPreparationAction final : public Action
{
public:
    explicit PveFoodPreparationAction(PlayerbotAI* ai) : Action(ai, "pve prepare food") {}
    bool isUseful() override { return FindPveFoodPreparationSpell(*botAI) != 0; }
    bool isPossible() override;
    bool Execute(Event) override { return ExecutePveFoodPreparation(*botAI); }
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override { return FindPveFoodPreparationSpell(*botAI); }
};

class PveFoodPreparationTrigger final : public Trigger
{
public:
    explicit PveFoodPreparationTrigger(PlayerbotAI* ai) : Trigger(ai, "pve prepare food", 1) {}
    bool IsActive() override { return FindPveFoodPreparationSpell(*botAI) != 0; }
};
}  // namespace PlayerbotPve
#endif

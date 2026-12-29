/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_CAPABILITY_H
#define PLAYERBOTS_SUPPORT_CAPABILITY_H

#include <array>
#include <optional>

#include "SupportAbilityCatalog.h"
#include "SupportPowerBudget.h"

class Player;
class Spell;
class SpellInfo;
class Unit;

namespace PlayerbotPve
{
struct SupportSpellBudget
{
    std::uint32_t CastOccupancy = 0;
    std::uint32_t GlobalCooldown = 0;
    std::uint32_t ChannelDuration = 0;
    std::uint32_t SummonDuration = 0;
    std::array<std::uint32_t, 4> TotemSlots{};
    std::uint8_t TotemSlotCount = 0;
    bool ExclusivePet = false;
};

struct SupportItemRequirements
{
    std::optional<bool> Equipment;
    bool Reagents = false;
    bool Totems = false;
    bool TotemCategories = false;

    bool IsReady() const { return Equipment.value_or(false) && Reagents && Totems && TotemCategories; }
};

// Owner-map read only, matching native unit-target CheckItems requirements. An item/trade target
// needs its own context and leaves Equipment unknown. This is not complete cast admission.
SupportItemRequirements ObserveSupportItems(Player const& player, SpellInfo const& info);
// Fully initialized owner-map Player; does not apply/consume spell modifiers or native power/runes.
std::optional<SupportPowerBudget> ForecastSupportPower(Player const& player, SpellInfo const& info);
// Same current native pools and positive modifiers, with all cost reductions ignored.
// This is per-cast input, not future increases, channel drain or a sustained-capacity guarantee.
std::optional<SupportPowerBudget> ForecastSupportPowerWithoutDiscounts(Player const& player, SpellInfo const& info);
// Generic Aura::Update cost only; special target-dependent costs and malformed native sums stay unknown.
std::optional<SupportAuraPowerRate> ObserveSupportAuraPowerRate(Player const& player, SpellInfo const& info);
// Native level/radius and permanent flat/percent modifiers, without ApplySpellMod mutation.
// Charged or malformed modifier context stays unknown; no current cast or aura is changed.
std::optional<float> ObserveSupportSpellRadius(Player const& player, SpellInfo const& info, std::uint8_t effect);
// Strict ordinary unit-target maximum range, excluding combat reach/leeway and cast admission.
// Reads permanent RANGE modifiers without registering them on a native Spell or consuming charges.
std::optional<float> ObserveSupportSpellMaximumRange(Player const& player, Unit const& target, SpellInfo const& info);
// Current native strict form/stealth requirement, including affected ignore-form auras.
// Unknown native form/spell metadata stays unknown. No shapeshift or aura is changed.
std::optional<bool> ObserveSupportForm(Player const& player, SpellInfo const& info);
// Current native school lock only; no silence aura, full cast admission or future expiry guarantee.
std::optional<bool> ObserveSupportSchoolAvailability(Player const& player, SpellInfo const& info);
// Current ordinary cast-start delay from this spell's native remaining GCD and the owner's
// generic/channel slots. Does not cancel a cast, clear GCD, consume resources or grant admission.
// Unsupported while-casting exceptions and occupied slots without a positive timer remain unknown.
std::optional<std::uint32_t> ObserveSupportCastStartDelay(Player const& player, SpellInfo const& info);
// Current unpaid native preparing/next-swing mana cost; continuing/unknown mana drains remain unknown.
std::optional<std::uint32_t> ObserveSupportPendingCastMana(Player const& player);
// Current items, form, conservative power and timing; final native cast checks own execution.
std::optional<SupportSpellBudget> ForecastAvailableSupportBudget(Player const& player, std::uint32_t spellId);

struct SupportCastUsage
{
    std::uint32_t CastOccupancy = 0;
    std::uint32_t GlobalCooldown = 0;
};

// Resolves the active learned rank from native spell chains; no level/gear/spell creation.
std::uint32_t KnownSupportSpell(Player const& player, AbilityFamily family);
std::optional<std::uint32_t> ForecastSupportCooldown(Player const& player, std::uint32_t spellId);
// nullopt means a held/unknown native cooldown; zero is observed native readiness.
std::optional<std::uint32_t> ObserveSupportCooldown(Player const& player, SpellInfo const& info);
// Current native timing upper bounds. Charged reductions are not promised or consumed.
std::optional<SupportSpellBudget> ForecastSupportBudget(Player const& player, std::uint32_t spellId);
std::optional<SupportSpellBudget> ForecastSupportBudget(Player const& player, SpellInfo const& info);
std::optional<std::uint32_t> PreviewSupportCastTime(Player const& player, SpellInfo const& info);
// The native timer accessor is non-const. This function only reads the cast.
SupportCastUsage ObserveSupportUsage(Player const& player, Spell& spell);
// Mirrors native energize admission only; it cannot attribute an actual amount of mana gained.
// HasActivePowerType invokes the native non-const player script query.
bool IsManaRecipientEligible(Spell const& spell, Unit& recipient, std::uint32_t effectMask);
}  // namespace PlayerbotPve

#endif

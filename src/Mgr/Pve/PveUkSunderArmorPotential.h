/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_SUNDER_ARMOR_POTENTIAL_H
#define PLAYERBOTS_PVE_UK_SUNDER_ARMOR_POTENTIAL_H

#include <array>
#include <cstdint>
#include <optional>

class Creature;
class Player;

namespace PlayerbotPve
{
// Replace only this original NPC's Sunder contribution at fixed current other player stats.
// These conditional stack alternatives grant no future cast, lifetime, mitigation or pull authority.
struct PveUkSunderArmorPotential
{
    std::uint32_t Spell = 0;
    std::uint8_t CurrentStacks = 0;
    std::int32_t PerStack = 0;
    std::uint32_t CurrentArmor = 0;
    std::array<std::uint32_t, 6> ArmorByStacks{};
};

std::optional<PveUkSunderArmorPotential> ObservePveUkSunderArmorPotential(Creature& caster, Player const& target,
                                                                          std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_MAGE_DAMAGE_PERCENT_H
#define PLAYERBOTS_SUPPORT_MAGE_DAMAGE_PERCENT_H

#include <optional>

class Creature;
class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current Mage direct-damage percent stage for an explicit current NPC recipient.
// No base/scaling/output spell mods, target taken/mitigation, final hit, rotation or future DPS claim.
// Owner-map read only; validates bounded native aura/mechanic paths and consumes no charges.
std::optional<float> ObserveSupportMageDamagePercentDone(Player& caster, Creature& recipient, SpellInfo const& info);
}  // namespace PlayerbotPve

#endif

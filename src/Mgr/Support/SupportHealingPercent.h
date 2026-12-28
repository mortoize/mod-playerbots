/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_HEALING_PERCENT_H
#define PLAYERBOTS_SUPPORT_HEALING_PERCENT_H

#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current owner-map players and actual active learned heal only. Relevant aura lists are bounded.
// Reads the native current caster/recipient-dependent percent stage; no ApplySpellMod, cast,
// resource/charge consumption or final heal/HPS/future-buff/authority claim. The caller must bind
// a copied scalar to its actual recipient and current actor/frame witness.
std::optional<float> ObserveSupportHealingPercentDone(Player& caster, Player& recipient, SpellInfo const& info,
                                                      bool periodic = false);
}  // namespace PlayerbotPve

#endif

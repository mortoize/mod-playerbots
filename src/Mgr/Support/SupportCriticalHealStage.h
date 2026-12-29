/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_CRITICAL_HEAL_STAGE_H
#define PLAYERBOTS_SUPPORT_CRITICAL_HEAL_STAGE_H

#include <optional>

#include "SupportDirectHealStage.h"

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Conditional critical stage for an explicit current taken-stage input, matching the native
// SpellCriticalHealingBonus call with victim=nullptr. No crit-chance query, RNG, charge reservation,
// script-finalized/effective heal, absorb/overheal, future buff, rotation or capacity grant.
// The range encloses the input interval; negative bonus modifiers can make it deliberately loose.
std::optional<SupportDirectHealStageRange> ObserveSupportCriticalHealStage(Player& caster, SpellInfo const& info,
                                                                           SupportDirectHealStageRange const& taken);
}  // namespace PlayerbotPve

#endif

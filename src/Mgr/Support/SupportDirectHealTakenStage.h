/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_DIRECT_HEAL_TAKEN_STAGE_H
#define PLAYERBOTS_SUPPORT_DIRECT_HEAL_TAKEN_STAGE_H

#include "SupportDirectHealStage.h"

namespace PlayerbotPve
{
// Current HEAL/stack1 recipient stage of an explicitly supplied done-stage range. The caller must
// retain the same current caster/recipient witness. Before crit, scripts and effective/overheal outcome.
std::optional<SupportDirectHealStageRange> ObserveSupportDirectHealTakenStage(Player& caster, Player& recipient,
                                                                              SpellInfo const& info,
                                                                              SupportDirectHealStageRange done);
}  // namespace PlayerbotPve

#endif

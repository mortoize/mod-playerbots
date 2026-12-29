/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_DIRECT_HEAL_STAGE_H
#define PLAYERBOTS_SUPPORT_DIRECT_HEAL_STAGE_H

#include <cstdint>
#include <optional>

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current native done-healing stage only, before crit, healing-taken modifiers, script finalization
// and actual effective/overheal outcome. Caller must retain the actual caster/recipient witness.
struct SupportDirectHealStageRange
{
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;
    bool operator==(SupportDirectHealStageRange const&) const = default;
};

std::optional<SupportDirectHealStageRange> ObserveSupportDirectHealStage(Player& caster, Player& recipient,
                                                                         SpellInfo const& info, std::uint8_t effect);
}  // namespace PlayerbotPve

#endif

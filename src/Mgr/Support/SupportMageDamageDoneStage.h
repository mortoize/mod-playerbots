/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_MAGE_DAMAGE_DONE_STAGE_H
#define PLAYERBOTS_SUPPORT_MAGE_DAMAGE_DONE_STAGE_H

#include <cstdint>
#include <optional>

class Creature;
class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Current Mage caster Done stage only, before recipient Taken, hit/crit, mitigation,
// scripts/procs and health loss. No future rotation, DPS, capacity or action grant.
struct SupportMageDamageDoneStageRange
{
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;
    bool IsConsistent() const { return Minimum <= Maximum; }
    bool operator==(SupportMageDamageDoneStageRange const&) const = default;
};

std::optional<SupportMageDamageDoneStageRange> ObserveSupportMageDamageDoneStage(Player& caster, Creature& recipient,
                                                                                 SpellInfo const& info,
                                                                                 std::uint8_t effect);
}  // namespace PlayerbotPve

#endif

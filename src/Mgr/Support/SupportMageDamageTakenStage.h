/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_MAGE_DAMAGE_TAKEN_STAGE_H
#define PLAYERBOTS_SUPPORT_MAGE_DAMAGE_TAKEN_STAGE_H

#include "SupportMageDamageDoneStage.h"

namespace PlayerbotPve
{
// Current NPC Taken stage after the supplied caster Done range. No hit/crit/resist,
// immunity/absorb/script/final health-loss, future state, throughput or action grant.
struct SupportMageDamageTakenStage
{
    SupportMageDamageDoneStageRange Input;
    std::int32_t FlatBenefit = 0;
    float Multiplier = 1.0f;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;
    bool IsConsistent() const;
    bool operator==(SupportMageDamageTakenStage const&) const = default;
};

std::optional<SupportMageDamageTakenStage> PreviewSupportMageDamageTakenStage(SupportMageDamageDoneStageRange input,
                                                                              std::int32_t flatBenefit,
                                                                              float multiplier);
std::optional<SupportMageDamageTakenStage> ObserveSupportMageDamageTakenStage(Player& caster, Creature& recipient,
                                                                              SpellInfo const& info,
                                                                              SupportMageDamageDoneStageRange input);
}  // namespace PlayerbotPve

#endif

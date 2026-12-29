/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_HEAL_HEALTH_STAGE_H
#define PLAYERBOTS_SUPPORT_HEAL_HEALTH_STAGE_H

#include "SupportDirectHealStage.h"

class Player;
class SpellInfo;

namespace PlayerbotPve
{
// Arithmetic stages for an explicit input and current absorb/health snapshot.
// Script changes, aura-removal effects, AI callbacks, procs and future state remain outside this result.
struct SupportHealHealthStage
{
    SupportDirectHealStageRange Input;
    std::uint32_t MatchingAbsorb = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    SupportDirectHealStageRange Absorbed;
    SupportDirectHealStageRange AfterAbsorb;
    SupportDirectHealStageRange HealthGainIfUnchanged;
    SupportDirectHealStageRange OverhealIfUnchanged;
    bool operator==(SupportHealHealthStage const&) const = default;
    bool IsConsistent(SupportDirectHealStageRange const& input, std::uint32_t health,
                      std::uint32_t maximumHealth) const;
};

std::optional<SupportHealHealthStage> PreviewSupportHealHealthStage(SupportDirectHealStageRange const& input,
                                                                    std::uint32_t matchingAbsorb, std::uint32_t health,
                                                                    std::uint32_t maximumHealth);
// Owner-map players only. Does not consume an aura, change health or call the native mutating heal pipeline.
std::optional<SupportHealHealthStage> ObserveSupportHealHealthStage(Player& caster, Player& recipient,
                                                                    SpellInfo const& info,
                                                                    SupportDirectHealStageRange const& input);
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_HEALING_TARGET_H
#define PLAYERBOTS_PVE_HEALING_TARGET_H

#include <cstddef>

#include "PveReadinessStore.h"
#include "SupportHealHealthStage.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct PveHealingTargetRequest
{
    PveActorIdentity Caster;
    PveActorIdentity Recipient;
    std::uint32_t RequestedSpell = 0;
    std::uint32_t LearnedSpell = 0;
    std::uint8_t Effect = 0;
    bool IsValid() const;
    bool operator==(PveHealingTargetRequest const&) const = default;
};

// Values copied from the same owner-map readiness sample as the target heal observation.
// Availability covers current spell requirements; this is not native cast admission or future HPS.
struct PveHealingCastInput
{
    std::uint64_t Generation = 0;
    Milliseconds SampledAt = 0;
    std::uint32_t Mana = 0;
    std::uint32_t MaximumMana = 0;
    Readiness Availability = Readiness::Unknown;
    std::optional<std::uint64_t> SingleCastMana;
    std::optional<std::uint32_t> CastOccupancyMs;
    std::optional<std::uint32_t> GlobalCooldownMs;
    std::optional<std::uint32_t> StartDelayMs;
    std::optional<std::uint32_t> PendingMana;
    bool IsValid() const;
    bool operator==(PveHealingCastInput const&) const = default;
};

std::optional<PveHealingCastInput> BuildPveHealingCastInput(PveReadinessSnapshot const& snapshot,
                                                            PveSpellFact const& spell);

// Current native heal stages for this exact group/caster/recipient witness.
// No script-finalized outcome, cast geometry, future state, rotation, capacity or action grant.
struct PveHealingTargetFact
{
    static constexpr Milliseconds MaximumAge = 500;
    static constexpr std::size_t MaximumFacts = 256;
    PveHealingTargetRequest Source;
    std::uint32_t CanonicalRoot = 0;
    std::uint64_t Group = 0;
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t CasterPhaseMask = 0;
    std::uint32_t RecipientPhaseMask = 0;
    std::uint32_t CasterHealth = 0;
    std::uint32_t CasterMaximumHealth = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    Milliseconds SampledAt = 0;
    SupportDirectHealStageRange Done;
    SupportDirectHealStageRange Taken;
    // Conditional critical stage only; absence does not erase the independent done/taken facts.
    std::optional<SupportDirectHealStageRange> IfCritical;
    std::optional<SupportHealHealthStage> IfTakenUnchanged;
    std::optional<SupportHealHealthStage> IfCriticalUnchanged;
    std::optional<PveHealingCastInput> CastInput;
    bool IsCurrent(PveHealingTargetRequest const& expected, std::uint64_t group, std::uint32_t map,
                   std::uint32_t instance, std::uint8_t difficulty, std::uint32_t commonPhase, Milliseconds now) const;
};

bool IsPveSimpleDirectHealRoot(std::uint32_t root);
// Owner-map only. Native pointers are used during this call; returned data contains values only.
std::optional<PveHealingTargetFact> ObservePveHealingTarget(Player& caster, PlayerbotAI* casterAi, Player& recipient,
                                                            PlayerbotAI* recipientAi,
                                                            PveHealingTargetRequest const& request);

struct PveRunMapReadiness;
struct PveStagedRunFrame;
// Factual source/freshness validation; never a healing/pull or performance grant.
bool IsPveHealingTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                      Milliseconds now);
}  // namespace PlayerbotPve

#endif

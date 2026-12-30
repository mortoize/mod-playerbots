/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_ASSISTANCE_H
#define PLAYERBOTS_PVE_UK_FORGE_ASSISTANCE_H

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class Creature;
class Player;

namespace PlayerbotPve
{
struct PveUkForgeAssistanceMember
{
    std::uint64_t Guid = 0;
    std::uint32_t Spawn = 0;
    std::uint32_t Entry = 0;
    std::uint32_t Phase = 0;
    std::uint32_t Level = 0;
    std::uint32_t Health = 0;
    std::uint32_t MaximumHealth = 0;
    std::array<float, 3> Position{};
};

struct PveUkForgeAssistanceInput
{
    static constexpr std::uint16_t MaximumVisited = 256;
    static constexpr std::uint8_t MaximumCandidates = 16;
    static constexpr std::uint32_t MaximumAgeMs = 500;
    std::uint64_t SampledAt = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    PveUkForgeAssistanceMember Caller;
    std::uint64_t Recipient = 0;
    std::uint32_t RecipientLevel = 0;
    std::uint32_t RecipientPhase = 0;
    std::array<float, 3> RecipientPosition{};
    float Radius = 0.0f;
    std::uint32_t DelayMs = 0;
    std::uint32_t PeriodMs = 0;
    std::uint32_t CallerExtraFlags = 0;
    std::uint16_t Visited = 0;
    std::vector<PveUkForgeAssistanceMember> CurrentEligible;
};

// Instance-owner-thread observation before an initial pull, with quiet caller/recipient.
// Positive-radius searches require loaded native object grids; terrain alone is insufficient.
// Native current eligibility/center-distance/LOS only. Private already-called/pending-event state,
// future patrol/chase/direct aggro and complete encounter/capacity/pull permission are not inferred.
std::optional<PveUkForgeAssistanceInput> ObservePveUkForgeInitialAssistance(Creature& caller, Player& recipient,
                                                                            std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_DEATH_ORIGIN_H
#define PLAYERBOTS_PVE_DEATH_ORIGIN_H

#include "PveReadinessStore.h"

class PlayerbotAI;

namespace PlayerbotPve
{
struct PveDeathOrigin
{
    PveActorIdentity Actor;
    std::uint64_t NativeDeathEpoch = 0;
    std::uint64_t Group = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
    std::uint32_t Phase = 0;
    std::uint8_t Difficulty = 0;
    std::array<float, 3> Position{};
    bool operator==(PveDeathOrigin const&) const = default;
};

// Original UnitScript::OnUnitDeath only, while still attached to the original instance. A native
// fatal Spirit of Redemption event can precede physical death; no origin is usable while alive.
// Memory-only facts, not a recovery/movement/portal permission or restart reconstruction.
void ObservePveNativeDeath(PlayerbotAI& ai);
std::optional<PveDeathOrigin> ReadPveDeathOrigin(PlayerbotAI& ai);
bool IsPveDeathOriginCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin);
// Native owner-map admission pipeline only, using the same read-only destination lookup as
// MapMgr::PlayerCannotEnter. This proves the current preflight, not a later worldport ACK.
bool IsPveCorpseDestinationCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin);
// Detached native far-transit validation only; never use it to start movement or entry.
bool IsPveCorpseTransitDestinationCurrent(PlayerbotAI& ai, PveDeathOrigin const& origin);
// Exact AI lifetime cleanup; a reused player GUID must not retire a replacement AI's record.
void RemovePveDeathOrigin(std::uint64_t guid, std::uint64_t aiEpoch);
}  // namespace PlayerbotPve

#endif

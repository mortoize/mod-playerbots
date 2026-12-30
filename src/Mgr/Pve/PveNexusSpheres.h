/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NEXUS_SPHERES_H
#define PLAYERBOTS_PVE_NEXUS_SPHERES_H

#include "PveDungeonGoals.h"

class PlayerbotAI;

namespace PlayerbotPve
{
struct PveNexusSphereObservation
{
    std::uint16_t Goal = 0;
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    std::uint64_t Actor = 0;
    std::uint32_t Instance = 0;
    Milliseconds SampledAt = 0;
};

struct PveNexusSphereFacts
{
    bool AutonomousParty = false;
    bool StayOrGuard = false;
    bool OriginalSelectableGoober = false;
    bool FrozenKeristrasza = false;
    bool DirectUseAvailable = false;
    bool InReach = false;
};

std::optional<PveNativeSpawnAnchor> SelectPveNexusSphere(PveContentObservation const& content, std::uint8_t difficulty,
                                                         std::uint16_t goal);
bool MatchesPveNexusSphere(PveContentObservation const& content, std::uint8_t difficulty,
                           PveNexusSphereObservation const& sphere, PveNexusSphereFacts const& facts);
// Owner-map snapshot only. The caller must establish run ownership and recheck before native interaction.
std::optional<PveNexusSphereObservation> ObservePveNexusSphere(PlayerbotAI& ai);
}  // namespace PlayerbotPve

#endif

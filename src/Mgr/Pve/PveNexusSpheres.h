/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NEXUS_SPHERES_H
#define PLAYERBOTS_PVE_NEXUS_SPHERES_H

#include <array>

#include "PveDungeonGoals.h"

class PlayerbotAI;

namespace PlayerbotPve
{
// Final chamber only. The three original spheres are at z -16.9 .. -16.6.
// Route ids are deliberately distinct from the dungeon's boss selectors.
inline bool InNexusChamber(std::array<float, 3> const& p)
{
    return p[0] >= 265 && p[0] <= 340 && p[1] >= -45 && p[1] <= 35 && p[2] >= -22 && p[2] <= -10;
}

inline bool IsNexusSphereRoute(std::uint16_t goal) { return goal >= 204 && goal <= 206; }

struct PveNexusApproach
{
    std::uint16_t Route = 0;
    std::array<float, 3> Destination{};
    bool InReach = false;
    std::uint64_t FrozenBoss = 0;
};
std::optional<PveNexusApproach> ObserveNexusApproach(PlayerbotAI& ai);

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

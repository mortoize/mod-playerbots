/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RDF_RETURN_H
#define PLAYERBOTS_PVE_RDF_RETURN_H

#include <array>
#include <span>
#include <string>

#include "PveReadinessStore.h"
#include "PveRunModel.h"

namespace PlayerbotPve
{
enum class PveRdfReturnPointKind : std::uint8_t
{
    SavedEntry = 1,
    NativeHomebind
};

// Map zero is a valid world map. Invalid/unknown points use the native UINT32_MAX sentinel.
struct PveRdfReturnPoint
{
    PveRdfReturnPointKind Kind = PveRdfReturnPointKind::SavedEntry;
    std::uint32_t Map = std::numeric_limits<std::uint32_t>::max();
    std::array<float, 4> Position{};
    bool IsValid() const;
    bool operator==(PveRdfReturnPoint const&) const = default;
};

struct PveRdfReturnOperation
{
    PveId Id;
    PveControlFence Control;
    std::uint64_t DatabaseRevision = 0;
    PveActorIdentity Actor;
    std::uint64_t Group = 0;
    std::uint32_t SourceMap = 0;
    std::uint32_t SourceInstance = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    Milliseconds PlannedAt = 0;
    PveRdfReturnPoint Point;
    PveAuthorityWitness RunAuthority;
    PveAuthorityWitness Policy;
    PveAuthorityWitness GroupAuthority;
    PveAuthorityWitness ControlAuthority;
    bool IsValid() const;
    // Lossless float bits, actor incarnations and native source kind are durable before the effect.
    std::string Describe() const;
};

enum class PveRdfReturnDispatch : std::uint8_t
{
    Unknown,
    BlockedBeforeCall,
    NativeCallEntered
};

struct PveRunProposal;
struct PveRdfArrival;
struct PveRunRecord;
std::optional<PveRdfReturnOperation> PlanOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                                           PveRunRecord const& current, PveAuthorityWitness const& run,
                                                           std::span<PveActorIdentity const> returned);
PveRdfReturnDispatch DispatchOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                               PveRunRecord const& current, PveRdfReturnOperation const& operation);
bool CanCleanupOwnedPveRdfGroup(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                PveRunRecord const& current, PveAuthorityWitness const& run,
                                std::span<PveActorIdentity const> returned);
bool CleanupOwnedPveRdfGroup(PveRunProposal const& proposal, PveRdfArrival const& arrival, PveRunRecord const& current,
                             PveAuthorityWitness const& run, std::span<PveActorIdentity const> returned);
std::optional<bool> ObserveOwnedPveRdfReturn(PveRunProposal const& proposal, PveRdfArrival const& arrival,
                                             PveRunRecord const& current, PveRdfReturnOperation const& operation);
}  // namespace PlayerbotPve

#endif

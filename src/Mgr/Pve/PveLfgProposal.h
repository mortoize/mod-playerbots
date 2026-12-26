/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_LFG_PROPOSAL_H
#define PLAYERBOTS_PVE_LFG_PROPOSAL_H

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
// An outgoing native proposal source, not a queue, group-formation or arrival acknowledgement.
// The shown dungeon can be the random category; never use it as the resolved destination map.
struct PveLfgProposalReceipt
{
    PveActorIdentity Actor;
    std::uint64_t GroupGuid = 0;
    std::uint64_t RosterRevision = 0;
    std::uint64_t Generation = 0;
    std::uint64_t ControlEpoch = 0;
    std::uint64_t SpatialEpoch = 0;
    Milliseconds ReceivedAt = 0;
    std::uint32_t Id = 0;
    std::uint32_t DungeonEntry = 0;
    std::uint32_t Encounters = 0;
    std::uint32_t Role = 0;
    std::uint8_t State = 0;
    std::uint8_t SameGroupMembers = 0;
    bool Silent = false;
    bool Answered = false;
    bool Accepted = false;
    bool operator==(PveLfgProposalReceipt const&) const = default;
};

// Read-only, thread-safe ingress capture. A cached AI value or an incoming response is not a source.
std::optional<PveLfgProposalReceipt> ReadPveLfgProposal(PveActorIdentity const& actor, std::uint32_t id,
                                                        Milliseconds now);
// Fresh owner ingress may discover the current native ID; an older exact-ID request must never use this fallback.
std::optional<PveLfgProposalReceipt> ReadLatestPveLfgProposal(PveActorIdentity const& actor, Milliseconds now);
// Exact-ID status includes native answered/terminal state for cohort reconciliation, not permission to answer again.
std::optional<PveLfgProposalReceipt> ReadPveLfgProposalStatus(PveActorIdentity const& actor, std::uint32_t id,
                                                              Milliseconds now);
bool IsCurrentPveLfgProposal(PveLfgProposalReceipt const& source, Milliseconds now);
// Confirms the native server's response for this actor/source, not acceptance by every participant.
bool ObservePveLfgProposalAnswer(PveLfgProposalReceipt const& source, bool accepted, Milliseconds now);
}  // namespace PlayerbotPve

#endif

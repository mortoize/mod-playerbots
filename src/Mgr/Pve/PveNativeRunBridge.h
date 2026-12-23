/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_RUN_BRIDGE_H
#define PLAYERBOTS_PVE_NATIVE_RUN_BRIDGE_H

#include "PveRunController.h"

class Player;

namespace PlayerbotPve
{
class PveNativeRunBridge : public PveRunNativeApi
{
public:
    using Eligibility = std::function<bool(Player*)>;
    using FormationPolicy = std::function<bool(PveRunProposal const&)>;
    explicit PveNativeRunBridge(Eligibility eligibility = {}, FormationPolicy formation = {});
    std::optional<bool> CanTravel(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                  PveAuthorityWitness const& run, std::uint64_t now) override;
    std::shared_ptr<PveWritePermit> Validate(PveRunProposal const& proposal, std::uint64_t ownedGroup,
                                             PveAuthorityWitness const& run, std::uint64_t now) override;
    std::optional<std::uint64_t> CreateGroup(PveRunProposal const& proposal) override;
    bool ObserveGroup(PveRunProposal const& proposal, std::uint64_t group) override;
    std::optional<std::uint64_t> ApplyGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                                                     std::uint64_t group) override;
    bool ObserveGroupOperation(PveRunProposal const& proposal, PveGroupOperation const& operation,
                               std::uint64_t group) override;

private:
    Eligibility _eligible;
    FormationPolicy _formation;
};
}  // namespace PlayerbotPve

#endif

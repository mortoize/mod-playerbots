/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_CLEANUP_PERSISTENCE_H
#define PLAYERBOTS_PVE_NATIVE_CLEANUP_PERSISTENCE_H

#include "PveNativeGroupPersistence.h"
#include "PveRunModel.h"

namespace PlayerbotPve
{
struct PveOwnedRunFrame;
struct PveStoredRun;
struct PveRecoveryNativeProof;

// World-owned correlation of a committed native preimage and the same original cleanup effect.
// Observations never adopt a group or reconstruct actor control from database rows.
class PveNativeCleanupPersistence
{
public:
    explicit PveNativeCleanupPersistence(std::string connection);
    ~PveNativeCleanupPersistence();
    PveNativeCleanupPersistence(PveNativeCleanupPersistence const&) = delete;
    PveNativeCleanupPersistence& operator=(PveNativeCleanupPersistence const&) = delete;
    std::optional<PveNativeGroupPersistenceSnapshot> Before(PveOwnedRunFrame const& owner, std::uint64_t leader,
                                                            std::uint32_t dungeon);
    void Dispatched(PveControlFence const& control, std::uint64_t group, PveId const& operation);
    PveRecoveryNativeProof After(PveStoredRun const& stopped, PveAuthorityWitness const& policy);
    void Update(Milliseconds now);
    void Retire(PveControlFence const& control);
    void Stop();

private:
    struct State;
    std::shared_ptr<State> _state;
};
}  // namespace PlayerbotPve
#endif

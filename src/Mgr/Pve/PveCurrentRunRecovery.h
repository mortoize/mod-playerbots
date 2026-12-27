/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CURRENT_RUN_RECOVERY_H
#define PLAYERBOTS_PVE_CURRENT_RUN_RECOVERY_H

#include "PveRunCleanupContext.h"
#include "PveRunRecovery.h"

namespace PlayerbotPve
{
struct PveCurrentRecoveryHooks
{
    std::function<std::vector<PveId>()> List;
    std::function<std::shared_ptr<PveRunCleanupContext const>(PveId const&)> Capture;
    std::function<bool(PveControlFence const&)> Acknowledge;
};

struct PveCurrentRecoveryStatistics
{
    std::uint64_t Examined = 0;
    std::uint64_t Released = 0;
    std::uint64_t ObservedReleased = 0;
    std::uint64_t ClaimsReleased = 0;
    std::uint64_t Deferred = 0;
    std::uint64_t UnknownCommits = 0;
    bool Stopped = false;
};

// Current-boot terminal cleanup only: native dispatch was excluded by its exact stopped
// RAM owner, or a known native group is already gone. Unknown groupGUID0 is not proof.
// The controller's RAM ownership is required independently of every database read.
// No native object pointer or organizing permission is stored or reconstructed.
class PveCurrentRunRecovery
{
public:
    PveCurrentRunRecovery(PveRunRepository& repository, std::uint32_t realm, PveId boot,
                          PveRunRecovery::NativeProbe probe, PveRunRecovery::IdGenerator ids,
                          PveCurrentRecoveryHooks hooks);
    ~PveCurrentRunRecovery();
    PveCurrentRunRecovery(PveCurrentRunRecovery const&) = delete;
    PveCurrentRunRecovery& operator=(PveCurrentRunRecovery const&) = delete;
    void Update(std::uint64_t now);
    void Stop();
    PveCurrentRecoveryStatistics Statistics() const;

private:
    struct State;
    void Finish();
    void Retry();
    void Defer();
    bool RefreshOwner();
    bool NativeCleanupConfirmed();
    void ProcessRead();
    void ProcessCandidates();
    PveRunRepository& _repository;
    std::uint32_t _realm;
    PveId _boot;
    PveRunRecovery::NativeProbe _probe;
    PveRunRecovery::IdGenerator _ids;
    PveCurrentRecoveryHooks _hooks;
    PveAuthoritySource _authority;
    std::shared_ptr<State> _state;
    std::uint64_t _now = 0;
    std::uint64_t _retryAt = 0;
    std::uint64_t _nextScan = 0;
};
}  // namespace PlayerbotPve

#endif

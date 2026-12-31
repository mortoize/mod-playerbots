/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_RECOVERY_H
#define PLAYERBOTS_PVE_RUN_RECOVERY_H

#include "PveRunRepository.h"

namespace PlayerbotPve
{
enum class PveRecoveryNativeState : std::uint8_t
{
    Unknown,
    Present,
    Cleared
};

struct PveRecoveryNativeProof
{
    PveRecoveryNativeState State = PveRecoveryNativeState::Unknown;
    PveAuthorityWitness Authority;
    bool NativeDatabaseAbsent = false;
};

struct PveRecoveryStatistics
{
    std::uint64_t Examined = 0;
    std::uint64_t Released = 0;
    std::uint64_t ObservedReleased = 0;
    std::uint64_t Deferred = 0;
    std::uint64_t UnknownCommits = 0;
    std::uint64_t Unresolved = 0;
    // Subset of Unresolved in the last complete pass. Never cumulative across retries.
    std::uint64_t UnacknowledgedCreates = 0;
    bool StartupScanComplete = false;
    bool Stopped = false;
};

// World-thread DB cleanup only. A canonical initial reservation journal can exclude
// native dispatch; later states need a native probe confirming the old incarnation's
// cleanup. This reader never grants actor control, adopts a group or dispatches AI.
// Probe/ID callbacks must not retain native object pointers across calls/ticks.
class PveRunRecovery
{
public:
    using NativeProbe = std::function<PveRecoveryNativeProof(PveStoredRun const&)>;
    using IdGenerator = std::function<PveId()>;
    static constexpr std::uint64_t RetryInterval = 5000;

    PveRunRecovery(PveRunRepository& repository, std::uint32_t realm, PveId boot, NativeProbe probe, IdGenerator ids);
    ~PveRunRecovery();
    PveRunRecovery(PveRunRecovery const&) = delete;
    PveRunRecovery& operator=(PveRunRecovery const&) = delete;
    void Update(std::uint64_t now);
    void Stop();
    PveRecoveryStatistics Statistics() const;

private:
    struct State;
    void FinishCurrent();
    void DeferCurrent();
    void Retry();
    void ProcessSnapshot();
    PveRunRepository& _repository;
    std::uint32_t _realm;
    PveId _boot;
    NativeProbe _probe;
    IdGenerator _ids;
    PveAuthoritySource _authority;
    std::shared_ptr<State> _state;
    std::uint64_t _now = 0;
    std::uint64_t _retryAt = 0;
    std::uint64_t _serial = 0;
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NATIVE_GROUP_PERSISTENCE_H
#define PLAYERBOTS_PVE_NATIVE_GROUP_PERSISTENCE_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "PveReadinessStore.h"

namespace PlayerbotPve
{
// Original character-database observations only; never native group/control or release authority.
struct PveNativeGroupPersistenceSnapshot
{
    std::uint32_t Group = 0;
    bool GroupPresent = false;
    std::uint64_t Leader = 0;
    bool LfgPresent = false;
    std::uint32_t Dungeon = 0;
    std::uint8_t LfgState = 0;
    std::vector<std::uint64_t> Members;
    Milliseconds RequestedAt = 0;
    Milliseconds ReceivedAt = 0;
    bool IsConsistent() const;
    bool IsCurrent(Milliseconds now) const;
    bool IsAbsent() const;
    bool operator==(PveNativeGroupPersistenceSnapshot const&) const = default;
    std::string Describe() const;
};

// World-owner only: one async reader plus the pool-required idle sync connection; at most64 requests.
// The supplied original character DB connection setting must never enter a receipt/log.
class PveNativeGroupPersistence
{
public:
    using Completion = std::function<void(std::optional<PveNativeGroupPersistenceSnapshot>)>;
    static constexpr std::size_t MaximumPending = 64;
    static constexpr std::size_t MaximumMembers = 25;
    explicit PveNativeGroupPersistence(std::string connection);
    ~PveNativeGroupPersistence();
    PveNativeGroupPersistence(PveNativeGroupPersistence const&) = delete;
    PveNativeGroupPersistence& operator=(PveNativeGroupPersistence const&) = delete;
    bool Open();
    bool Read(std::uint32_t group, Completion completion);
    void Update();
    void Stop();
    std::size_t Pending() const;

private:
    struct State;
    std::shared_ptr<State> _state;
};
}  // namespace PlayerbotPve
#endif

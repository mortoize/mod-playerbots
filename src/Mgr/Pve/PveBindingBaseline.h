/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_BINDING_BASELINE_H
#define PLAYERBOTS_PVE_BINDING_BASELINE_H

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace PlayerbotPve
{
struct PveNativeMemberBinding
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint32_t Instance = 0;
    std::uint64_t ResetAt = 0;
    bool Permanent = false;
    bool Extended = false;

    bool operator==(PveNativeMemberBinding const&) const = default;
};

struct PveNativeBindingSnapshot
{
    std::uint32_t Map = 0;
    std::uint8_t RequestedDifficulty = 0;
    std::uint8_t BindDifficulty = 0;
    std::uint64_t Leader = 0;
    std::uint32_t DestinationInstance = 0;
    std::vector<PveNativeMemberBinding> Members;

    bool operator==(PveNativeBindingSnapshot const&) const = default;
};

// Store this versioned fingerprint with the reservation; it grants no restart or entry authority.
std::optional<std::string> PveNativeBindingFingerprint(std::span<PveNativeBindingSnapshot const> snapshots);
}  // namespace PlayerbotPve

#endif

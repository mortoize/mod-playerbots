/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CONTENT_H
#define PLAYERBOTS_PVE_CONTENT_H

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

class InstanceScript;

namespace PlayerbotPve
{
struct PveContentObservation
{
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::vector<std::optional<std::uint32_t>> Values;
};

bool IsPveContentCoreCurrent();
std::optional<std::array<std::uint32_t, 4>> ParsePveVaultSave(std::string_view saved);
// Invoke on the instance owner thread. The result observes state; it grants no organizing or pull authority.
std::optional<PveContentObservation> CapturePveContent(InstanceScript& instance);

bool IsPveProfileReady(std::uint32_t profileId, std::uint32_t version, bool raid, std::uint8_t difficulty);
}  // namespace PlayerbotPve

#endif

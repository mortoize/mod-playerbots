/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_DESTINATION_RESOLUTION_H
#define PLAYERBOTS_PVE_DESTINATION_RESOLUTION_H

#include <cstdint>
#include <string>

namespace PlayerbotPve
{
// Loaded native RDF destination plus its source-locked module profile. No entry/pull permission.
struct PveDestinationResolution
{
    std::uint32_t Dungeon = 0;
    std::uint16_t Map = 0;
    std::uint8_t Difficulty = 0;
    std::string Profile;
    std::uint32_t ProfileVersion = 0;
    bool operator==(PveDestinationResolution const&) const = default;
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SCOPED_QUEUE_TELEMETRY_H
#define PLAYERBOTS_SCOPED_QUEUE_TELEMETRY_H

#include <cstdint>

namespace PlayerbotPve
{
struct ScopedQueueDropCounts
{
    std::uint64_t Scoped = 0;
    std::uint64_t Emergency = 0;
};

ScopedQueueDropCounts ReadScopedQueueDrops();
}  // namespace PlayerbotPve

#endif

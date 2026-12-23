/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_TRIGGER_H
#define PLAYERBOTS_SUPPORT_TRIGGER_H

#include <cstdint>

#include "PveAuthority.h"

namespace PlayerbotPve
{
struct SupportTrigger
{
    std::uint64_t SourceGuid = 0;
    std::uint64_t Occurrence = 0;
    PveAuthorityWitness Authority;
    std::shared_ptr<std::atomic<std::uint64_t> const> SourceExecutedAt{};

    bool IsCurrent() const
    {
        if (!Authority)
            return !SourceGuid && !Occurrence && !SourceExecutedAt;
        return SourceGuid && Occurrence && Authority->load(std::memory_order_acquire);
    }

    bool CanStart() const
    {
        return IsCurrent() && (!SourceExecutedAt || !SourceExecutedAt->load(std::memory_order_acquire));
    }
};
}  // namespace PlayerbotPve

#endif

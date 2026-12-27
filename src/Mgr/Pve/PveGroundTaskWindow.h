/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_GROUND_TASK_WINDOW_H
#define PLAYERBOTS_PVE_GROUND_TASK_WINDOW_H

#include <array>
#include <cstdint>

namespace PlayerbotPve
{
// Owner-map serials, not an actor lifetime registry. Late tasks outside the fixed window are
// rejected even after their slot is reused; recent tasks may start out of issue order.
class PveGroundTaskWindow
{
public:
    static constexpr std::uint64_t Capacity = 4096;

    bool CanUse(std::uint64_t id) const
    {
        return id && (!_highest || id > _highest || _highest - id < Capacity) && _used[id % Capacity] != id;
    }

    bool Consume(std::uint64_t id)
    {
        if (!CanUse(id))
            return false;
        _used[id % Capacity] = id;
        if (id > _highest)
            _highest = id;
        return true;
    }

private:
    std::uint64_t _highest = 0;
    std::array<std::uint64_t, Capacity> _used{};
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TOCR_SNOBOLD_H
#define PLAYERBOTS_TOCR_SNOBOLD_H

#include <cstdint>

namespace Tocr
{
struct Rider
{
    std::uint64_t Guid = 0;
    bool Healer = false;
    bool Current = false;

    bool Before(Rider const& other) const
    {
        if (!Guid)
            return false;
        if (!other.Guid)
            return true;
        if (Healer != other.Healer)
            return Healer;
        if (Current != other.Current)
            return Current;
        return Guid < other.Guid;
    }
};

// instance_trial_of_the_crusader.cpp equips players with vehicle 497.
// boss_northrend_beasts.cpp attaches passenger 34800 in seat zero.
inline bool Mounted(unsigned vehicle, unsigned entry, std::uint64_t bot, std::uint64_t carrier, std::uint64_t base,
                    std::uint64_t victim)
{
    return vehicle == 497 && entry == 34800 && bot && carrier && bot != carrier && base == carrier && victim == carrier;
}
}  // namespace Tocr

#endif

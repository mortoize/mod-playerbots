/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */
#ifndef PLAYERBOTS_PVE_ROSTER_CONSTRAINTS_H
#define PLAYERBOTS_PVE_ROSTER_CONSTRAINTS_H

#include <cstddef>

namespace PlayerbotPve
{
// Shared structural minimums only. Encounter-specific assignments, performance and native
// admission remain separate; these counts do not make a content profile executable.
inline bool ValidPveBaseRoleCounts(bool raid, std::size_t members, std::size_t tanks, std::size_t healers)
{
    if (tanks > members || healers > members - tanks)
        return false;
    return raid ? (members == 10 || members == 25) && tanks >= 2 && healers >= (members == 10 ? 2u : 4u)
                : members == 5 && tanks == 1 && healers == 1;
}
}  // namespace PlayerbotPve
#endif

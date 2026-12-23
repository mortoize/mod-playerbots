/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_ROSTER_RUNTIME_H
#define PLAYERBOTS_GROUP_ROSTER_RUNTIME_H

#include <cstdint>

class Group;

namespace PlayerbotPve
{
void UpdateWorldGroupRosters();
bool PublishWorldGroupRoster(Group* group, std::uint64_t now);
}  // namespace PlayerbotPve

#endif

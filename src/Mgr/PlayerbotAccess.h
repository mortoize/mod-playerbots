/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACCESS_H
#define PLAYERBOTS_ACCESS_H

#include <string>

#include "Define.h"
#include "ObjectGuid.h"

class Player;
namespace PlayerbotAccess
{
constexpr uint32 Permission = 100002;
enum class State
{
    Loading,
    Allowed,
    Denied
};
struct Identity
{
    uint64 Generation = 0;
    uint64 SessionEpoch = 0;
    bool Internal = false;
};
inline bool IdentityMatches(Identity expected, Identity current)
{
    return expected.SessionEpoch && expected.SessionEpoch == current.SessionEpoch &&
           (expected.Internal ? current.Internal
                              : !current.Internal && expected.Generation && expected.Generation == current.Generation);
}

State GetState(Player* player);
bool CanUse(Player* player);
bool AllowCommand(Player* owner, Player* bot, std::string const& command);
bool IsCleanup(std::string const& command, Player* player = nullptr);
Identity Capture(ObjectGuid player);
bool IsCurrent(Player* player, Identity identity);
void Initialize();
void DeferAutologin(ObjectGuid player);
void Update();
}  // namespace PlayerbotAccess
#endif

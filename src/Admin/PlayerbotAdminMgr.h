/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ADMIN_MGR_H
#define PLAYERBOTS_ADMIN_MGR_H

#include "ObjectGuid.h"
#include <functional>
#include <string>

class ChatHandler;
class Player;
namespace PlayerbotAdmin
{
void Initialize();
void Update(uint32 diff);
void Shutdown();
bool Ready();
bool LoginAllowed(ObjectGuid guid);
// World-thread native bridge: only an accepted, currently applying GM login grants this admission.
bool HasLoginAdmission(ObjectGuid guid, uint32 masterAccount);
bool ValidateLoadedIdentity(Player* bot);
std::string GetCharacterIdentity(Player* player);
bool IsSaving(ObjectGuid guid);
bool IsBlocked(ObjectGuid guid);
bool IsHeld(ObjectGuid guid);
bool IsSystemAccount(uint32 account);
bool IsManagedCharacter(ObjectGuid guid);
bool HandleCommand(ChatHandler* handler, char const* args);
void RequestLogout(ObjectGuid guid, std::function<void(bool)> complete = {}, std::string operationId = {});
bool Transfer(Player* bot, Player* master, std::string& error);
void Observe(Player* bot);
}  // namespace PlayerbotAdmin
#endif

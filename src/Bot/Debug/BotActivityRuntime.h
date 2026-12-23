/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_ACTIVITY_RUNTIME_H
#define PLAYERBOTS_BOT_ACTIVITY_RUNTIME_H

#include "BotActivityStore.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
BotIdentity CaptureIdentity(Player* player, PlayerbotAI* ai);
void PublishActivity(Player* player, PlayerbotAI* ai, std::uint64_t sequence);
void UpdateWorldActivity();
void PrintActivityStats();
}  // namespace PlayerbotPve

#endif

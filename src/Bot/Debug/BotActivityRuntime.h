/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_ACTIVITY_RUNTIME_H
#define PLAYERBOTS_BOT_ACTIVITY_RUNTIME_H

#include <ctime>

#include "BotActivityStore.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
BotIdentity CaptureIdentity(Player* player, PlayerbotAI* ai);
void PublishActivity(Player* player, PlayerbotAI* ai, std::uint64_t sequence);
void UpdateWorldActivity();
void PrintActivityStats();

// Preserve the existing strict interval and first-tick initialization. Checking
// the elapsed seconds avoids overflow when the configured interval is large.
inline bool ShouldPrintBotStats(bool enabled, std::uint32_t interval, std::time_t now, std::time_t& last)
{
    if (!enabled || !interval || now <= 0)
        return false;
    if (!last)
    {
        if (static_cast<std::uint64_t>(now) > interval)
            last = now;
        return false;
    }
    return last > 0 && now > last && static_cast<std::uint64_t>(now - last) > interval;
}
}  // namespace PlayerbotPve

#endif

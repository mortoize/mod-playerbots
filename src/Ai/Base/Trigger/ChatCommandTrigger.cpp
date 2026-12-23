/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ChatCommandTrigger.h"

#include "PlayerbotTextMgr.h"
#include "Playerbots.h"

ChatCommandTrigger::ChatCommandTrigger(PlayerbotAI* botAI, std::string const command) : Trigger(botAI, command) {}

void ChatCommandTrigger::ExternalEvent(std::string const paramName, Player* eventPlayer)
{
    EnqueueExternalEvent(paramName, eventPlayer, {});
}

void ChatCommandTrigger::EnqueueExternalEvent(std::string const paramName, Player* eventPlayer,
                                              PlayerbotPve::SharedExecutionIntent intent)
{
    constexpr std::size_t maximumPending = 64;
    if (_pending.size() >= maximumPending)
    {
        LOG_WARN("playerbots", "Bot {} command trigger queue is full: {}", bot->GetGUID().ToString(), getName());
        if (eventPlayer)
            bot->Whisper(PlayerbotTextMgr::instance().GetBotTextOrDefault(
                             "bot_command_queue_full", "My command queue is full. Please try again shortly.", {}),
                         LANG_UNIVERSAL, eventPlayer);
        return;
    }
    Event event(getName(), paramName, eventPlayer);
    event.SetExecutionIntent(std::move(intent));
    _pending.push_back(std::move(event));
}

Event ChatCommandTrigger::Check()
{
    if (_pending.empty())
        return Event();

    _checked = true;
    return _pending.front();
}

void ChatCommandTrigger::Reset()
{
    if (_checked && !_pending.empty())
        _pending.pop_front();
    _checked = false;
}

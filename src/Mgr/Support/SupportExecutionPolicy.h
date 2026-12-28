/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_EXECUTION_POLICY_H
#define PLAYERBOTS_SUPPORT_EXECUTION_POLICY_H

#include <string>

#include "BotSupportState.h"
#include "PlayerbotAccess.h"

class Action;
class Event;
class Player;
class Item;
class PlayerbotAI;
class Unit;

namespace PlayerbotPve
{
class ManualAuthorization
{
    friend class SupportExecutionPolicy;
    ManualAuthorization() = default;
    ObjectGuid _issuer;
    std::uint64_t _sessionEpoch = 0;
    PlayerbotAccess::Identity _accessIdentity;
    std::uint8_t _securityLevel = 0;
    std::string _command;
};

class SupportExecutionPolicy
{
public:
    static void Refresh(PlayerbotAI& ai);
    static SharedExecutionIntent AuthorizeManual(PlayerbotAI& ai, Player* issuer, std::string const& command,
                                                 std::uint8_t securityLevel);
    static SupportDecision CheckScope(PlayerbotAI& ai);
    // Called inside an existing execution scope, before action preconditions.
    static void ConsiderEmergency(PlayerbotAI& ai, Action& action, Event& event);
    static SharedExecutionIntent QueuedEmergency(PlayerbotAI& ai, Action& action, SharedExecutionIntent const& source);
    static bool CanPreemptChannel(PlayerbotAI& ai, std::uint32_t spell, Unit* target);
    static bool AllowAction(PlayerbotAI& ai, Action& action);
    static bool AllowSpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target, Item const* castItem = nullptr);
    static bool AllowLocationSpell(PlayerbotAI& ai, std::uint32_t spell);

private:
    friend class SupportEffectObserver;
    static bool AllowPreparedSpell(PlayerbotAI& ai, TaskToken const& token, std::uint64_t incarnation,
                                   std::uint32_t spell, Unit* target);
    static bool AllowPreparedEmergency(PlayerbotAI& ai, SharedExecutionIntent const& intent, std::uint32_t spell,
                                       Unit* target);
    static SupportDecision CheckNativeContext(PlayerbotAI& ai, ExecutionIntent const& intent);
    static bool AllowResources(PlayerbotAI& ai, std::uint32_t spell, std::uint64_t target, bool hasTarget);
    static bool IsCurrentManual(PlayerbotAI& ai, ExecutionIntent const& intent);
    static SharedExecutionIntent AuthorizeEmergencySpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target);
    static bool IsCurrentEmergency(PlayerbotAI& ai, ExecutionIntent const& intent);
};

class EmergencyAuthorization
{
    friend class SupportExecutionPolicy;
    EmergencyAuthorization() = default;
    std::uint32_t _spell = 0;
    std::uint64_t _targetGuid = 0;
    std::uint64_t _targetSessionEpoch = 0;
    std::uint64_t _spatialEpoch = 0;
    Milliseconds _expires = 0;
};
}  // namespace PlayerbotPve

#endif

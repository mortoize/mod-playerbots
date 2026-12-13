/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotAccess.h"

#include <mutex>
#include <sstream>
#include <unordered_set>

#include "FeatureAccessMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "WorldSession.h"

namespace PlayerbotAccess
{
static std::mutex PendingMutex;
static std::unordered_set<ObjectGuid> PendingAutologin;

State GetState(Player* player)
{
    if (!player || !player->GetSession())
        return State::Denied;

    if (!sPlayerbotAIConfig.Enabled)
        return State::Denied;
    if (player->GetSession()->GetSessionOrigin() == SessionOrigin::Headless)
        return State::Allowed;

    if (player->GetSession()->GetSessionOrigin() != SessionOrigin::HumanClient ||
        !FeatureAccessMgr::Instance().IsReady(Permission))
        return State::Denied;

    if (player->GetSession()->IsSocketClosed() || player->GetSession()->IsLoggingOut())
        return State::Denied;
    auto snapshot = FeatureAccessMgr::Instance().Get(player->GetSession()->GetAccountId());
    if (!snapshot)
        return State::Loading;

    return snapshot->HasAccess(Permission) ? State::Allowed : State::Denied;
}

bool CanUse(Player* player) { return GetState(player) == State::Allowed; }

bool IsCleanup(std::string const& command, Player* player)
{
    std::istringstream input(command);
    std::string action;
    input >> action;
    if (action == "list" || action == "remove" || action == "logout" || action == "dismiss" || action == "leave" ||
        action == "unlink")
        return true;

    return action == "self" && player && PlayerbotsMgr::instance().GetLifecycleAI(player);
}

bool AllowCommand(Player* owner, Player* bot, std::string const& command)
{
    if (CanUse(owner) && (!bot || !PlayerbotAdmin::IsBlocked(bot->GetGUID())))
        return true;

    if (!owner || !bot || !IsCleanup(command, owner))
        return false;

    PlayerbotAI* ai = PlayerbotsMgr::instance().GetLifecycleAI(bot);
    return ai && (owner == bot || ai->GetMaster() == owner);
}

Identity Capture(ObjectGuid guid)
{
    Player* player = ObjectAccessor::FindConnectedPlayer(guid);
    if (!player || !player->GetSession())
        return {};

    if (player->GetSession()->GetSessionOrigin() == SessionOrigin::Headless)
        return {0, player->GetSession()->GetSessionEpoch(), true};

    auto snapshot = FeatureAccessMgr::Instance().Get(player->GetSession()->GetAccountId());
    return {snapshot ? snapshot->Generation : 0, player->GetSession()->GetSessionEpoch()};
}

bool IsCurrent(Player* player, Identity identity)
{
    return player && IdentityMatches(identity, Capture(player->GetGUID()));
}

void Initialize()
{
    FeatureAccessMgr::Instance().Register(Permission, "Playerbots.Use", sPlayerbotAIConfig.Enabled,
                                          [](CommandExecutionContext const&)
                                          {
                                              bool const ready = PlayerbotAdmin::Ready();
                                              return std::make_pair(
                                                  std::string("\"runtimeReady\":") + (ready ? "true" : "false"),
                                                  std::string("runtime: ") + (ready ? "ready" : "initializing"));
                                          });
}

void DeferAutologin(ObjectGuid player)
{
    std::lock_guard<std::mutex> lock(PendingMutex);
    PendingAutologin.insert(player);
}

void Update()
{
    static bool enabled = sPlayerbotAIConfig.Enabled;
    if (enabled != sPlayerbotAIConfig.Enabled)
    {
        enabled = sPlayerbotAIConfig.Enabled;
        FeatureAccessMgr::Instance().SetEnabled(Permission, enabled);
    }
    std::unordered_set<ObjectGuid> pending;
    {
        std::lock_guard<std::mutex> lock(PendingMutex);
        pending.swap(PendingAutologin);
    }
    for (auto const& guid : pending)
    {
        Player* player = ObjectAccessor::FindConnectedPlayer(guid);
        if (!player)
            continue;

        State access = GetState(player);
        if (access == State::Loading)
            DeferAutologin(guid);
        else if (access == State::Allowed)
            if (auto* manager = PlayerbotsMgr::instance().GetPlayerbotMgr(player))
                manager->OnPlayerLogin(player);
    }
}
}  // namespace PlayerbotAccess

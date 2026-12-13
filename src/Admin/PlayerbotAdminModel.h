/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ADMIN_MODEL_H
#define PLAYERBOTS_ADMIN_MODEL_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace PlayerbotAdmin
{
struct Bot
{
    uint32_t Guid = 0;
    uint32_t Account = 0;
    std::string Name;
    std::string AccountName;
    std::string Kind = "legacy";
    std::string State = "offline";
    std::string AiState;
    std::string Control = "autonomous";
    std::string Incarnation;
    uint64_t SessionEpoch = 0;
    uint64_t AiEpoch = 0;
    uint64_t Revision = 1;
    uint32_t Master = 0;
    uint32_t Map = 0;
    uint32_t Zone = 0;
    uint32_t Instance = 0;
    uint8_t Level = 0;
    uint8_t Class = 0;
    uint8_t Race = 0;
    uint8_t Faction = 0;
    float X = 0;
    float Y = 0;
    float Z = 0;
    float Orientation = 0;
    bool Held = false;
    bool HumanClient = false;
    bool HasAi = false;
    bool IdentityReady = false;
    bool Busy = false;
};

inline bool IdentityMatches(Bot const& expected, Bot const& current)
{
    bool const humanSelf = expected.HumanClient && expected.Kind == "self" && expected.HasAi && expected.SessionEpoch;
    return expected.Guid && expected.Guid == current.Guid && expected.Account && expected.Account == current.Account &&
           (humanSelf || !expected.Incarnation.empty()) && expected.Incarnation == current.Incarnation &&
           expected.Revision == current.Revision && (!expected.AiEpoch || expected.AiEpoch == current.AiEpoch) &&
           (!expected.SessionEpoch || expected.SessionEpoch == current.SessionEpoch);
}

struct Filter
{
    std::string Kind = "all";
    std::string State = "all";
    std::string Name;
    std::string Sort = "guid";
    std::optional<uint32_t> Account;
    std::optional<uint32_t> Master;
    std::optional<uint32_t> Map;
    std::optional<uint32_t> Zone;
    std::optional<uint8_t> Class;
    std::optional<uint8_t> Faction;
    std::optional<bool> Held;
    uint32_t MinimumLevel = 0;
    uint32_t MaximumLevel = 80;
    uint32_t PageSize = 20;
    bool IncludeCandidates = false;

    std::string Validate() const
    {
        std::vector<std::string> kinds{"all", "random", "addclass", "alt", "self", "legacy", "unassigned", "candidate"};
        std::vector<std::string> states{"all",         "offline",      "loading",        "online",
                                        "logging_out", "human_online", "unknown_session"};
        std::vector<std::string> sorts{"guid", "name", "type", "level", "state"};
        if (std::find(kinds.begin(), kinds.end(), Kind) == kinds.end() ||
            std::find(states.begin(), states.end(), State) == states.end() ||
            std::find(sorts.begin(), sorts.end(), Sort) == sorts.end())
            return "INVALID_FILTER";

        if ((Class && (*Class == 0 || *Class > 11 || *Class == 10)) || (Faction && *Faction > 1))
            return "INVALID_FILTER";
        if (!PageSize || PageSize > 100 || MinimumLevel > MaximumLevel || MaximumLevel > 80)
            return "INVALID_RANGE";

        return {};
    }

    bool Matches(Bot const& bot) const
    {
        return (IncludeCandidates || bot.Kind != "candidate") && (Kind == "all" || Kind == bot.Kind) &&
               (State == "all" || State == bot.State) && (Name.empty() || bot.Name.find(Name) != std::string::npos) &&
               (!Account || *Account == bot.Account) && (!Master || *Master == bot.Master) &&
               (!Map || *Map == bot.Map) && (!Zone || *Zone == bot.Zone) && (!Class || *Class == bot.Class) &&
               (!Faction || *Faction == bot.Faction) && (!Held || *Held == bot.Held) && bot.Level >= MinimumLevel &&
               bot.Level <= MaximumLevel;
    }
};

inline std::vector<Bot> Select(std::vector<Bot> const& catalog, Filter const& filter)
{
    std::vector<Bot> selected;
    for (auto const& bot : catalog)
        if (filter.Matches(bot))
            selected.push_back(bot);

    std::sort(selected.begin(), selected.end(),
              [&](Bot const& left, Bot const& right)
              {
                  if (filter.Sort == "name" && left.Name != right.Name)
                      return left.Name < right.Name;
                  if (filter.Sort == "type" && left.Kind != right.Kind)
                      return left.Kind < right.Kind;
                  if (filter.Sort == "level" && left.Level != right.Level)
                      return left.Level < right.Level;
                  if (filter.Sort == "state" && left.State != right.State)
                      return left.State < right.State;
                  return left.Guid < right.Guid;
              });
    return selected;
}

struct Snapshot
{
    std::string Id;
    std::string Actor;
    uint32_t Realm = 0;
    uint64_t Created = 0;
    std::vector<Bot> Bots;

    bool CanRead(std::string const& actor, uint32_t realm, uint64_t now) const
    {
        return Actor == actor && Realm == realm && now >= Created && now - Created < 60000;
    }
};

inline std::string MutationFailure(Bot const& bot, std::string const& action)
{
    if (bot.State == "unknown_session")
        return "UNKNOWN_SESSION";
    if (bot.HumanClient)
        return action == "selfoff" && bot.Kind == "self" && bot.HasAi ? "" : "REAL_PLAYER";

    if (!bot.IdentityReady)
        return "IDENTITY_NOT_READY";

    if (action == "hold" || action == "unhold")
        return {};

    if (bot.Held && action == "login")
        return "HELD";

    if (action == "login")
        return bot.State == "offline" ? "" : "ALREADY_ONLINE";

    if (bot.Busy || bot.State == "loading" || bot.State == "logging_out")
        return "BUSY";

    if (bot.State != "online" || !bot.HasAi)
        return "NOT_ONLINE_BOT";

    if (bot.Instance && action != "logout")
        return "IN_INSTANCE";

    return {};
}
}  // namespace PlayerbotAdmin
#endif

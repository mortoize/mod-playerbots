/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "BotActivityRuntime.h"

#include <algorithm>

#include "BotActivityLocation.h"
#include "DBCStores.h"
#include "Group.h"
#include "LFGMgr.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveContent.h"
#include "RandomPlayerbotMgr.h"
#include "ScopedQueueTelemetry.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
BotIdentity CaptureIdentity(Player* player, PlayerbotAI* ai)
{
    if (!player || !ai || !player->GetSession())
        return {};
    return {player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch(), ai->GetInstanceEpoch()};
}

void PublishActivity(Player* player, PlayerbotAI* ai, std::uint64_t sequence)
{
    if (!player || !ai || !player->GetSession() || !player->IsInWorld() || !player->GetMap() ||
        player->IsBeingTeleported() || player->IsDuringRemoveFromWorld() || player->GetSession()->IsLoggingOut())
        return;
    BotActivityRecord record;
    record.Identity = CaptureIdentity(player, ai);
    record.SampledAt = MonotonicNow();
    record.Sequence = sequence;
    Map* map = player->GetMap();
    record.Location.MapId = map->GetId();
    record.Location.InstanceId = map->GetInstanceId();
    record.Location.ZoneId = player->GetZoneId();
    record.Location.AreaId = player->GetAreaId();
    record.Location.Difficulty = map->GetDifficulty();
    record.Location.Kind = map->IsBattlegroundOrArena() ? Place::Other
                           : map->IsRaid()              ? Place::Raid
                           : map->IsDungeon()           ? Place::Dungeon
                                                        : Place::World;
    record.Alive = player->IsAlive();
    record.Ghost = player->HasPlayerFlag(PLAYER_FLAGS_GHOST);
    record.InCombat = player->IsInCombat();
    record.State = ai->GetSupportState().IsPaused() ? Activity::Paused
                   : !record.Alive || record.Ghost  ? Activity::Recovery
                   : record.InCombat                ? Activity::Combat
                   : player->isMoving()             ? Activity::Travel
                                                    : Activity::Idle;
    BotActivityStore::Instance().Publish(record);
}

void UpdateWorldActivity()
{
    static Milliseconds nextSample = 0;
    Milliseconds const now = MonotonicNow();
    if (now < nextSample)
        return;
    nextSample = now + ActivitySampleInterval;

    struct GroupCounts
    {
        std::uint32_t Bots = 0;
        std::uint32_t Humans = 0;
        std::uint32_t Unknown = 0;
    };
    std::unordered_map<std::uint64_t, GroupCounts> counts;
    for (ObjectGuid const& guid : sPlayerbotsMgr.GetLifecycleGuids())
    {
        Player* player = ObjectAccessor::FindConnectedPlayer(guid);
        PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        if (!player || !player->GetSession() || !ai)
            continue;
        BotWorldActivity record;
        record.Identity = CaptureIdentity(player, ai);
        record.SampledAt = now;
        auto origin = player->GetSession()->GetSessionOrigin();
        record.Kind = origin == SessionOrigin::HumanClient        ? BotKind::Self
                      : origin != SessionOrigin::Headless         ? BotKind::Unknown
                      : sRandomPlayerbotMgr.IsRandomBot(player)   ? BotKind::Random
                      : sRandomPlayerbotMgr.IsAddclassBot(player) ? BotKind::Addclass
                                                                  : BotKind::Controlled;
        auto const state = sLFGMgr->GetState(guid);
        record.Queued =
            state == lfg::LFG_STATE_QUEUED || state == lfg::LFG_STATE_ROLECHECK || state == lfg::LFG_STATE_PROPOSAL;
        if (Group* group = player->GetGroup())
        {
            record.GroupGuid = group->GetGUID().GetRawValue();
            record.RaidGroup = group->isRaidGroup();
            // The final LFG slot is descriptive only. Never infer control from role flags.
            if (origin == SessionOrigin::Headless && state == lfg::LFG_STATE_DUNGEON &&
                group->isLFGGroup() && !record.RaidGroup && player->IsInWorld() && !player->IsBeingTeleported())
            {
                record.LfgMap = player->GetMapId();
                record.LfgInstance = player->GetInstanceId();
                for (auto const& slot : group->GetMemberSlots())
                    if (slot.guid == guid)
                    {
                        switch (slot.roles & ~lfg::PLAYER_ROLE_LEADER)
                        {
                            case lfg::PLAYER_ROLE_TANK:
                                record.LfgRole = ActivityLfgRole::Tank;
                                break;
                            case lfg::PLAYER_ROLE_HEALER:
                                record.LfgRole = ActivityLfgRole::Healer;
                                break;
                            case lfg::PLAYER_ROLE_DAMAGE:
                                record.LfgRole = ActivityLfgRole::Damage;
                                break;
                        }
                        break;
                    }
            }
            auto [entry, inserted] = counts.try_emplace(record.GroupGuid);
            if (inserted)
            {
                for (auto const& member : group->GetMemberSlots())
                {
                    Player* current = ObjectAccessor::FindConnectedPlayer(member.guid);
                    if (!current || !current->GetSession())
                        ++entry->second.Unknown;
                    else if (current->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
                        ++entry->second.Humans;
                    else if (current->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
                             sPlayerbotsMgr.GetLifecycleAI(current))
                        ++entry->second.Bots;
                    else
                        ++entry->second.Unknown;
                }
            }
            record.GroupBots = entry->second.Bots;
            record.GroupHumans = entry->second.Humans;
            record.GroupUnknown = entry->second.Unknown;
        }
        BotActivityStore::Instance().PublishWorld(record);
    }
}

void PrintActivityStats()
{
    constexpr auto profiles = CountActivityProfiles(PveContentProfiles);
    LOG_INFO("playerbots",
             "PvE scheduling: configured={} groupSupport={} pairedCore={} poolPercent={} maxDungeons={} maxRaids={} "
             "dungeonProfiles={} readyNormal={} readyHeroic={} raidProfiles={} ready10={} ready25={} "
             "ready10H={} ready25H={}",
             sPlayerbotAIConfig.AutonomousPveEnabled, sPlayerbotAIConfig.GroupSupportEnabled, IsPveContentCoreCurrent(),
             sPlayerbotAIConfig.AutonomousPvePoolPercent, sPlayerbotAIConfig.AutonomousPveMaxDungeons,
             sPlayerbotAIConfig.AutonomousPveMaxRaids, profiles.Dungeons, profiles.Normal, profiles.Heroic, profiles.Raids,
             profiles.Ten, profiles.TwentyFive, profiles.TenHeroic, profiles.TwentyFiveHeroic);
    auto const dropped = ReadScopedQueueDrops();
    LOG_INFO("playerbots", "PvE queues: scopedDrops={} emergencyDrops={} scope=serverLifetime", dropped.Scoped,
             dropped.Emergency);
    auto const samples = BotActivityStore::Instance().Snapshot();
    auto const sampledAt = MonotonicNow();
    auto const summary = SummarizeActivity(samples, sampledAt);
    auto const details = DescribeBotLocations(samples, sampledAt);
    auto const assignments =
        DescribeActivityAssignments(samples, sampledAt, [](auto group, auto const& actor, auto now)
                                    { return PveRunOwnershipStore::Instance().Read(group, actor, now); });
    LOG_INFO("playerbots",
             "PvE activity: tracked={} fresh={} stale={} unknown={}; world={} dungeon={} raid={} other={}",
             summary.Tracked, summary.Fresh, summary.Stale, summary.Unknown, summary.World, summary.Dungeon,
             summary.Raid, summary.Other);
    LOG_INFO("playerbots",
             "PvE groups: dungeon={} raid={} botOnly={} mixed={} unknown={} rosterUnknown={}; queued={} recovery={} "
             "combat={} paused={}",
             summary.DungeonGroups, summary.RaidGroups, summary.BotOnlyGroups, summary.MixedGroups,
             summary.UnknownGroups, summary.RosterUnknown, summary.Queued, summary.Recovery, summary.Combat,
             summary.Paused);
    constexpr std::size_t maximumLocations = 20;
    std::size_t count = 0;
    std::size_t otherBots = 0;
    std::vector<std::pair<ActivityLocation, std::size_t>> locations(summary.Locations.begin(), summary.Locations.end());
    auto rank = [](Place place) { return place == Place::Raid ? 0 : place == Place::Dungeon ? 1 : 2; };
    std::sort(locations.begin(), locations.end(),
              [&](auto const& left, auto const& right)
              {
                  if (rank(left.first.Kind) != rank(right.first.Kind))
                      return rank(left.first.Kind) < rank(right.first.Kind);
                  if (left.second != right.second)
                      return left.second > right.second;
                  return left.first < right.first;
              });
    for (auto const& [location, bots] : locations)
    {
        if (count++ >= maximumLocations)
        {
            otherBots += bots;
            continue;
        }
        auto const* map = sMapStore.LookupEntry(location.MapId);
        auto const* area = sAreaTableStore.LookupEntry(location.AreaId);
        auto name = [](char const* text) { return text && *text ? text : "?"; };
        auto const* mode = location.Kind == Place::Raid || location.Kind == Place::Dungeon
                               ? GetMapDifficultyData(location.MapId, static_cast<Difficulty>(location.Difficulty))
                               : nullptr;
        auto const capacity = mode && mode->maxPlayers ? mode->maxPlayers : mode && map ? map->maxPlayers : 0;
        auto const& detail = details.at(location);
        auto assigned = assignments.find(location);
        ActivityAssignments const roles = assigned == assignments.end() ? ActivityAssignments{} : assigned->second;
        LOG_INFO("playerbots",
                 "PvE place: map={} instance={} difficulty={} zone={} area={} kind={} bots={} "
                 "mapName='{}' areaName='{}' mode={} maxPlayers={} combat={} recovery={} inMixed={} inBotOnly={} "
                 "unclassified={} assignedTanks={} assignedHealers={} assignedDamage={} assignedOther={} "
                 "assignmentUnknown={} lfgTanks={} lfgHealers={} lfgDamage={}",
                 location.MapId, location.InstanceId, location.Difficulty, location.ZoneId, location.AreaId,
                 static_cast<std::uint8_t>(location.Kind), bots, name(map ? map->name[0] : nullptr),
                 name(area ? area->area_name[0] : nullptr), ActivityMode(location.Kind, location.Difficulty), capacity,
                 detail.Combat, detail.Recovery, detail.Mixed, detail.BotOnly, detail.Unclassified, roles.Tanks,
                 roles.Healers, roles.Damage, roles.Other, roles.Unknown, detail.LfgTanks, detail.LfgHealers,
                 detail.LfgDamage);
    }
    if (otherBots)
        LOG_INFO("playerbots", "PvE place: otherBuckets={} bots={}", summary.Locations.size() - maximumLocations,
                 otherBots);
}
}  // namespace PlayerbotPve

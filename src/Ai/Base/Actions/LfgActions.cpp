/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "LfgActions.h"

#include <limits>
#include <mutex>

#include "GroupRosterStore.h"
#include "LFGMgr.h"
#include "LFGPackets.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "Playerbots.h"
#include "PveActorClaims.h"
#include "PveLfgDemand.h"
#include "PveLfgProposal.h"
#include "PveReadiness.h"
#include "PveReadinessRuntime.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "SupportExecutionPolicy.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

using namespace lfg;

namespace
{
    constexpr uint8 CLASSIC_MAX_LEVEL = 60;
    constexpr uint8 TBC_MAX_LEVEL = 70;

    bool IsAutomaticLfgActor(Player const* player)
    {
        return player && player->GetSession() && player->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
               !PlayerbotPve::IsPveActorClaimed(player->GetGUID().GetRawValue());
    }

    class LfgActorOperation : public PlayerbotOperation
    {
    public:
        explicit LfgActorOperation(PlayerbotAI& ai)
            : _actor(PlayerbotPve::CapturePveActor(ai.GetBot(), &ai)),
              _group(ai.GetBot()->GetGroup() ? ai.GetBot()->GetGroup()->GetGUID() : ObjectGuid::Empty),
              _groupRevision(_group ? PlayerbotPve::GroupRosterStore::Instance().Ensure(_group.GetRawValue()) : 0),
              _authority(ai.GetSupportState().CapturePveAuthority()),
              _createdAt(PlayerbotPve::MonotonicNow())
        {
        }

        ObjectGuid GetBotGuid() const override { return ObjectGuid(_actor.Guid); }
        bool IsValid() const override
        {
            auto now = PlayerbotPve::MonotonicNow();
            if (!_actor.IsValid() || _actor.Human || !_authority || !_authority->load() || now < _createdAt ||
                now - _createdAt > PlayerbotPve::PveReadinessStore::MaximumAge)
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            auto* ai = actor ? sPlayerbotsMgr.GetLifecycleAI(actor) : nullptr;
            return IsAutomaticLfgActor(actor) && !actor->GetSession()->IsLoggingOut() &&
                   actor->GetSession()->GetSessionEpoch() == _actor.SessionEpoch && ai &&
                   ai->GetInstanceEpoch() == _actor.AiEpoch &&
                   (actor->GetGroup() ? actor->GetGroup()->GetGUID() : ObjectGuid::Empty) == _group &&
                   !PlayerbotAdmin::IsBlocked(GetBotGuid()) && !PlayerbotAdmin::IsHeld(GetBotGuid()) &&
                   !PlayerbotAdmin::IsSaving(GetBotGuid()) &&
                   (!_group || _groupRevision && PlayerbotPve::GroupRosterStore::Instance().Ensure(
                                                     _group.GetRawValue()) == _groupRevision);
        }

    protected:
        bool HasGroup() const { return bool(_group); }
        bool HasAuthority() const { return _authority && _authority->load(); }

    private:
        PlayerbotPve::PveActorIdentity _actor;
        ObjectGuid _group;
        uint64 _groupRevision;
        PlayerbotPve::PveAuthorityWitness _authority;
        uint64 _createdAt;
    };

    class LfgRoleCheckOperation : public LfgActorOperation
    {
    public:
        LfgRoleCheckOperation(PlayerbotAI& ai, uint8 roles) : LfgActorOperation(ai), _roles(roles) {}
        std::string GetName() const override { return "LFG role response"; }
        bool IsValid() const override { return HasGroup() && LfgActorOperation::IsValid(); }

        bool Execute() override
        {
            auto use = PlayerbotPve::BeginPveAutomaticUse(GetBotGuid().GetRawValue());
            if (!use || !CheckAccess() || !IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            if (!actor || !actor->GetSession() || !HasAuthority())
                return false;
            WorldPacket packet(CMSG_LFG_SET_ROLES);
            packet << _roles;
            actor->GetSession()->HandleLfgSetRolesOpcode(packet);
            return true;
        }

    private:
        uint8 _roles;
    };

    bool IsExpansionOutleveled(LFGDungeonEntry const* dungeon, uint8 level)
    {
        // Seasonal bosses keep their original expansion but are level 78-82.
        if (dungeon->Flags & LFG_FLAG_SEASONAL)
            return false;

        switch (dungeon->ExpansionLevel)
        {
            case EXPANSION_CLASSIC:
                return level > CLASSIC_MAX_LEVEL;
            case EXPANSION_THE_BURNING_CRUSADE:
                return level > TBC_MAX_LEVEL;
            default:
                return false;
        }
    }

    class LfgJoinOperation : public LfgActorOperation
    {
    public:
        LfgJoinOperation(PlayerbotAI& ai, uint8 roles, std::string comment)
            : LfgActorOperation(ai), _roles(roles), _comment(std::move(comment))
        {
        }

        std::string GetName() const override { return "LFG join request"; }
        bool IsValid() const override
        {
            if (!sPlayerbotAIConfig.RandomBotJoinLfg || !LfgActorOperation::IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            Group* group = actor ? actor->GetGroup() : nullptr;
            return actor && (!group || group->GetLeaderGUID() == GetBotGuid()) &&
                   sLFGMgr->GetState(GetBotGuid()) == LFG_STATE_NONE &&
                   (!group || sLFGMgr->GetState(group->GetGUID()) == LFG_STATE_NONE) &&
                   !sRandomPlayerbotMgr.LfgDungeons[actor->GetTeamId()].empty();
        }

        bool Execute() override
        {
            auto use = PlayerbotPve::BeginPveAutomaticUse(GetBotGuid().GetRawValue());
            if (!use || !CheckAccess() || !IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            if (!actor || !actor->GetSession())
                return false;
            // The demand cache and native LFG state belong to the world thread.
            std::map<uint32, PlayerbotPve::PveLfgDemandKind> dungeons;
            auto level = actor->GetLevel();
            for (auto id : sRandomPlayerbotMgr.LfgDungeons[actor->GetTeamId()])
            {
                auto const* dungeon = sLFGDungeonStore.LookupEntry(id);
                if (!dungeon || (dungeon->TypeID != LFG_TYPE_RANDOM && dungeon->TypeID != LFG_TYPE_DUNGEON &&
                                 dungeon->TypeID != LFG_TYPE_HEROIC && dungeon->TypeID != LFG_TYPE_RAID))
                    continue;
                if ((dungeon->MinLevel && (level < dungeon->MinLevel || level > dungeon->MaxLevel)) ||
                    (level > dungeon->MinLevel + 10 && dungeon->TypeID == LFG_TYPE_DUNGEON) ||
                    (!sPlayerbotAIConfig.RandomBotJoinLfgOutleveledExpansion && IsExpansionOutleveled(dungeon, level)))
                    continue;
                auto kind = dungeon->TypeID == LFG_TYPE_RANDOM ? PlayerbotPve::PveLfgDemandKind::Random
                            : dungeon->TypeID == LFG_TYPE_RAID ? PlayerbotPve::PveLfgDemandKind::Raid
                                                               : PlayerbotPve::PveLfgDemandKind::Party;
                dungeons.emplace(id, kind);
            }
            if (dungeons.empty())
                return false;
            std::vector<PlayerbotPve::PveLfgDemand> demand;
            for (auto const& [id, kind] : dungeons)
                demand.push_back({id, kind});
            auto selected =
                PlayerbotPve::SelectPveLfgDemand(demand, urand(0, static_cast<uint32>(dungeons.size() - 1)));
            if (selected.empty())
                return false;
            WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
            packet.Roles = _roles;
            packet.Comment = _comment;
            for (auto id : selected)
                packet.Slots.push_back(id);
            if (packet.Slots.empty() || !HasAuthority())
                return false;
            actor->GetSession()->HandleLfgJoinOpcode(packet);
            return true;
        }

    private:
        uint8 _roles;
        std::string _comment;
    };

    class LfgLeaveOperation : public LfgActorOperation
    {
    public:
        using LfgActorOperation::LfgActorOperation;
        std::string GetName() const override { return "LFG leave request"; }
        bool IsValid() const override
        {
            if (!LfgActorOperation::IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            Group* group = actor ? actor->GetGroup() : nullptr;
            return actor && (!group || group->GetLeaderGUID() == GetBotGuid()) &&
                   sLFGMgr->GetState(GetBotGuid()) <= LFG_STATE_QUEUED &&
                   (!group || sLFGMgr->GetState(group->GetGUID()) <= LFG_STATE_QUEUED) &&
                   !(sPlayerbotAIConfig.RandomBotJoinLfg && sRandomPlayerbotMgr.IsRandomBot(actor));
        }
        bool Execute() override
        {
            auto use = PlayerbotPve::BeginPveAutomaticUse(GetBotGuid().GetRawValue());
            if (!use || !CheckAccess() || !IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            if (!actor || !actor->GetSession() || !HasAuthority())
                return false;
            WorldPackets::LFG::LFGLeave packet{WorldPacket(CMSG_LFG_LEAVE)};
            actor->GetSession()->HandleLfgLeaveOpcode(packet);
            return true;
        }
    };

    class LfgProposalOperation : public LfgActorOperation
    {
    public:
        LfgProposalOperation(PlayerbotAI& ai, PlayerbotPve::PveLfgProposalReceipt source, bool accept)
            : LfgActorOperation(ai), _source(std::move(source)), _accept(accept)
        {
        }
        std::string GetName() const override { return "LFG proposal response"; }
        bool IsValid() const override
        {
            if (!LfgActorOperation::IsValid() ||
                !PlayerbotPve::IsCurrentPveLfgProposal(_source, PlayerbotPve::MonotonicNow()) ||
                sLFGMgr->GetState(GetBotGuid()) != LFG_STATE_PROPOSAL)
                return false;
            auto* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            auto* ai = actor ? sPlayerbotsMgr.GetLifecycleAI(actor) : nullptr;
            auto* group = actor ? actor->GetGroup() : nullptr;
            if (!actor || !ai || ai->GetSupportState().ControlEpoch() != _source.ControlEpoch ||
                ai->GetSupportState().SpatialEpoch() != _source.SpatialEpoch)
                return false;
            auto role = PlayerbotPve::SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                                          ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                                          ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
            uint32 nativeRole = role == PlayerbotPve::Role::Tank     ? PLAYER_ROLE_TANK
                                : role == PlayerbotPve::Role::Healer ? PLAYER_ROLE_HEALER
                                : role == PlayerbotPve::Role::Damage ? PLAYER_ROLE_DAMAGE
                                                                     : PLAYER_ROLE_NONE;
            return PlayerbotPve::CapturePveActor(actor, ai) == _source.Actor &&
                   (group ? group->GetGUID().GetRawValue() : 0) == _source.GroupGuid &&
                   (!_source.GroupGuid ||
                    PlayerbotPve::GroupRosterStore::Instance().Ensure(_source.GroupGuid) == _source.RosterRevision) &&
                   (!_accept || (!actor->isDead() && !actor->IsInCombat() && nativeRole != PLAYER_ROLE_NONE &&
                                 nativeRole == (_source.Role & ~PLAYER_ROLE_LEADER)));
        }
        bool Execute() override
        {
            auto use = PlayerbotPve::BeginPveAutomaticUse(GetBotGuid().GetRawValue());
            if (!use || !CheckAccess() || !IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            if (!actor || !actor->GetSession() || !HasAuthority())
                return false;
            WorldPacket packet(CMSG_LFG_PROPOSAL_RESULT);
            packet << _source.Id << _accept;
            actor->GetSession()->HandleLfgProposalResultOpcode(packet);
            return PlayerbotPve::ObservePveLfgProposalAnswer(_source, _accept, PlayerbotPve::MonotonicNow());
        }

    private:
        PlayerbotPve::PveLfgProposalReceipt _source;
        bool _accept;
    };

    class LfgTeleportOperation : public LfgActorOperation
    {
    public:
        LfgTeleportOperation(PlayerbotAI& ai, bool out) : LfgActorOperation(ai), _out(out) {}
        std::string GetName() const override { return "LFG teleport request"; }
        bool Execute() override
        {
            auto use = PlayerbotPve::BeginPveAutomaticUse(GetBotGuid().GetRawValue());
            if (!use || !CheckAccess() || !IsValid())
                return false;
            Player* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            if (!actor || !actor->GetSession() || !HasAuthority())
                return false;
            WorldPacket packet(CMSG_LFG_TELEPORT);
            packet << _out;
            actor->GetSession()->HandleLfgTeleportOpcode(packet);
            return true;
        }

    private:
        bool _out;
    };
}

bool LfgJoinAction::Execute(Event /*event*/) { return JoinLFG(); }

uint32 LfgJoinAction::GetRoles()
{
    if (!botAI || !IsAutomaticLfgActor(bot))
        return PLAYER_ROLE_NONE;
    auto role = PlayerbotPve::SelectPveCombatRole(botAI->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                                  botAI->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                                  botAI->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    switch (role)
    {
        case PlayerbotPve::Role::Tank:
            return PLAYER_ROLE_TANK;
        case PlayerbotPve::Role::Healer:
            return PLAYER_ROLE_HEALER;
        case PlayerbotPve::Role::Damage:
            return PLAYER_ROLE_DAMAGE;
        default:
            return PLAYER_ROLE_NONE;
    }
}

bool LfgJoinAction::JoinLFG()
{
    uint32 roleMask = GetRoles();
    if (roleMask == PLAYER_ROLE_NONE)
        return false;
    PlayerbotPve::SupportExecutionPolicy::Refresh(*botAI);
    if (!PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<LfgJoinOperation>(
            *botAI, static_cast<uint8>(roleMask), std::to_string(botAI->GetEquipGearScore(bot)))))
        return false;
    LOG_DEBUG("playerbots", "Bot {}: LFG join request queued", bot->GetGUID().ToString());
    return true;
}

bool LfgRoleCheckAction::Execute(Event /*event*/)
{
    if (bot->GetGroup())
    {
        uint32 newRoles = GetRoles();
        if (newRoles == PLAYER_ROLE_NONE)
            return false;
        PlayerbotPve::SupportExecutionPolicy::Refresh(*botAI);
        if (!PlayerbotWorldThreadProcessor::instance().QueueOperation(
                std::make_unique<LfgRoleCheckOperation>(*botAI, static_cast<uint8>(newRoles))))
            return false;

        LOG_INFO("playerbots", "Bot {} {}:{} <{}>: LFG role response queued", bot->GetGUID().ToString().c_str(),
                 bot->GetTeamId() == TEAM_ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName().c_str());

        return true;
    }

    return false;
}

bool LfgAcceptAction::Execute(Event event)
{
    if (!IsAutomaticLfgActor(bot))
        return false;
    uint32 id = AI_VALUE(uint32, "lfg proposal");
    if (!id && event.getPacket().size() >= 9)
    {
        WorldPacket packet(event.getPacket());
        packet.rpos(0);
        uint32 dungeon;
        uint8 state;
        packet >> dungeon >> state >> id;
    }
    auto source =
        PlayerbotPve::ReadPveLfgProposal(PlayerbotPve::CapturePveActor(bot, botAI), id, PlayerbotPve::MonotonicNow());
    if (!source)
        return false;
    PlayerbotPve::SupportExecutionPolicy::Refresh(*botAI);
    bool accept = !bot->IsInCombat() && !bot->isDead();
    if (!PlayerbotWorldThreadProcessor::instance().QueueOperation(
            std::make_unique<LfgProposalOperation>(*botAI, *source, accept)))
        return false;
    botAI->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(0);
    return true;
}

bool LfgLeaveAction::Execute(Event /*event*/)
{
    if (!IsAutomaticLfgActor(bot))
        return false;
    PlayerbotPve::SupportExecutionPolicy::Refresh(*botAI);
    return PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<LfgLeaveOperation>(*botAI));
}

bool LfgLeaveAction::isUseful() { return true; }

bool LfgTeleportAction::Execute(Event event)
{
    if (!IsAutomaticLfgActor(bot))
        return false;
    bool out = false;

    WorldPacket p(event.getPacket());
    if (!p.empty())
    {
        p.rpos(0);
        p >> out;
    }

    PlayerbotPve::SupportExecutionPolicy::Refresh(*botAI);
    return PlayerbotWorldThreadProcessor::instance().QueueOperation(
        std::make_unique<LfgTeleportOperation>(*botAI, out));
}

bool LfgJoinAction::isUseful()
{
    if (!sPlayerbotAIConfig.RandomBotJoinLfg)
    {
        // botAI->ChangeStrategy("-lfg", BOT_STATE_NON_COMBAT);
        return false;
    }

    if (bot->GetLevel() < 15)
        return false;

    // Don't use for SelfBots (a real player is at the keyboard).
    if (IsSelfBot(bot))
        return false;

    if (bot->GetGroup() && bot->GetGroup()->GetLeaderGUID() != bot->GetGUID())
    {
        // botAI->ChangeStrategy("-lfg", BOT_STATE_NON_COMBAT);
        return false;
    }

    if (bot->IsBeingTeleported())
        return false;

    if (bot->InBattleground())
        return false;

    if (bot->InBattlegroundQueue())
        return false;

    if (bot->isDead())
        return false;

    if (!RandomPlayerbotMgr::instance().IsRandomBot(bot))
        return false;

    Map* map = bot->GetMap();
    if (map && map->Instanceable())
        return false;

    return true;
}

namespace
{
constexpr PlayerbotPve::Milliseconds ProposalMaximumAge = 45 * IN_MILLISECONDS;
constexpr std::size_t MaximumProposalSources = 4096;
std::mutex ProposalSourceMutex;
std::map<std::uint64_t, PlayerbotPve::PveLfgProposalReceipt> ProposalSources;
std::uint64_t ProposalGeneration = 0;
PlayerbotPve::Milliseconds NextProposalPrune = 0;

bool FreshProposal(PlayerbotPve::PveLfgProposalReceipt const& source, PlayerbotPve::Milliseconds now)
{
    return source.Generation && now >= source.ReceivedAt && now - source.ReceivedAt <= ProposalMaximumAge;
}

bool SameProposalBinding(PlayerbotPve::PveLfgProposalReceipt const& left,
                         PlayerbotPve::PveLfgProposalReceipt const& right)
{
    return left.Actor == right.Actor && left.Id == right.Id && left.GroupGuid == right.GroupGuid &&
           left.RosterRevision == right.RosterRevision && left.DungeonEntry == right.DungeonEntry &&
           left.Encounters == right.Encounters && left.Role == right.Role && left.Silent == right.Silent &&
           left.ControlEpoch == right.ControlEpoch && left.SpatialEpoch == right.SpatialEpoch;
}

class PlayerbotPveLfgObserver : public ServerScript
{
public:
    PlayerbotPveLfgObserver() : ServerScript("PlayerbotPveLfgObserver", {SERVERHOOK_ON_PACKET_SENT}) {}

    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        // LFGMgr emits this native message before socket delivery, also for headless sessions.
        if (packet.GetOpcode() != SMSG_LFG_PROPOSAL_UPDATE || packet.size() != 15 + MAXGROUPSIZE * 9 || !session ||
            session->GetSessionOrigin() != SessionOrigin::Headless || session->IsLoggingOut())
            return;
        auto* player = session->GetPlayer();
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        PlayerbotPve::PveLfgProposalReceipt source;
        source.Actor = PlayerbotPve::CapturePveActor(player, ai);
        if (!source.Actor.IsValid() || source.Actor.Human)
            return;
        // This native LFG send runs in its world phase after map updates. Observe scalar epochs;
        // do not refresh/revoke the map-owned AI's authority from the server hook.
        source.ControlEpoch = ai->GetSupportState().ControlEpoch();
        source.SpatialEpoch = ai->GetSupportState().SpatialEpoch();
        WorldPacket data(packet);
        data.rpos(0);
        uint8 silent, count;
        data >> source.DungeonEntry >> source.State >> source.Id >> source.Encounters >> silent >> count;
        if (!source.Id || source.State > LFG_PROPOSAL_SUCCESS || silent > 1 || count != MAXGROUPSIZE)
            return;
        // The displayed entry is descriptive, not a loaded destination or admission witness.
        // Destination/content validation belongs to the native run admission phase.
        source.Silent = silent;
        uint8 selves = 0, tanks = 0, healers = 0, damage = 0;
        for (uint8 index = 0; index < count; ++index)
        {
            uint32 role;
            uint8 self, inDungeon, sameGroup, answered, accepted;
            data >> role >> self >> inDungeon >> sameGroup >> answered >> accepted;
            if (self > 1 || inDungeon > 1 || sameGroup > 1 || answered > 1 || accepted > 1 || (accepted && !answered))
                return;
            switch (role & ~PLAYER_ROLE_LEADER)
            {
                case PLAYER_ROLE_TANK:
                    ++tanks;
                    break;
                case PLAYER_ROLE_HEALER:
                    ++healers;
                    break;
                case PLAYER_ROLE_DAMAGE:
                    ++damage;
                    break;
                default:
                    return;
            }
            if (self)
            {
                ++selves;
                source.Role = role;
                source.Answered = answered;
                source.Accepted = accepted;
            }
        }
        if (selves != 1 || tanks != 1 || healers != 1 || damage != 3)
            return;
        if (auto* group = player->GetGroup())
        {
            source.GroupGuid = group->GetGUID().GetRawValue();
            source.RosterRevision = PlayerbotPve::GroupRosterStore::Instance().Ensure(source.GroupGuid);
        }
        auto now = PlayerbotPve::MonotonicNow();
        source.ReceivedAt = now;
        std::lock_guard lock(ProposalSourceMutex);
        if (now >= NextProposalPrune)
        {
            std::erase_if(ProposalSources, [now](auto const& item) { return !FreshProposal(item.second, now); });
            NextProposalPrune = now + IN_MILLISECONDS;
        }
        auto previous = ProposalSources.find(source.Actor.Guid);
        if (previous != ProposalSources.end() && SameProposalBinding(previous->second, source) &&
            previous->second.State == source.State && previous->second.Answered == source.Answered &&
            previous->second.Accepted == source.Accepted)
            return;  // Other actors' answers neither refresh nor invalidate this pending source.
        if ((previous == ProposalSources.end() && ProposalSources.size() >= MaximumProposalSources) ||
            ProposalGeneration == std::numeric_limits<std::uint64_t>::max())
            return;
        source.Generation = ++ProposalGeneration;
        ProposalSources[source.Actor.Guid] = std::move(source);
    }
};
}  // namespace

namespace PlayerbotPve
{
std::optional<PveLfgProposalReceipt> ReadPveLfgProposal(PveActorIdentity const& actor, std::uint32_t id,
                                                        Milliseconds now)
{
    if (!actor.IsValid() || actor.Human || !id)
        return std::nullopt;
    std::lock_guard lock(ProposalSourceMutex);
    auto found = ProposalSources.find(actor.Guid);
    if (found == ProposalSources.end())
        return std::nullopt;
    auto const& source = found->second;
    if (source.Actor != actor || source.Id != id || source.State != LFG_PROPOSAL_INITIATING || source.Answered ||
        !FreshProposal(source, now))
        return std::nullopt;
    return source;
}

bool IsCurrentPveLfgProposal(PveLfgProposalReceipt const& source, Milliseconds now)
{
    auto current = ReadPveLfgProposal(source.Actor, source.Id, now);
    return current && current->Generation == source.Generation && SameProposalBinding(*current, source);
}

bool ObservePveLfgProposalAnswer(PveLfgProposalReceipt const& source, bool accepted, Milliseconds now)
{
    std::lock_guard lock(ProposalSourceMutex);
    auto found = ProposalSources.find(source.Actor.Guid);
    if (found == ProposalSources.end())
        return false;
    auto const& current = found->second;
    return FreshProposal(current, now) && current.Generation > source.Generation &&
           SameProposalBinding(current, source) && current.Answered && current.Accepted == accepted &&
           (accepted ? current.State != LFG_PROPOSAL_FAILED : current.State == LFG_PROPOSAL_FAILED);
}
}  // namespace PlayerbotPve

void AddPlayerbotsPveLfgObserverScript() { new PlayerbotPveLfgObserver(); }

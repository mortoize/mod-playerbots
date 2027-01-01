/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "LfgActions.h"

#include <algorithm>
#include <limits>
#include <mutex>
#include <set>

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
#include "PveLfgRoleCheck.h"
#include "PveReadiness.h"
#include "PveReadinessRuntime.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "SocialMgr.h"
#include "SupportExecutionPolicy.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

using namespace lfg;

namespace PlayerbotPve
{
namespace
{
struct HumanQueueSource
{
    ObjectGuid GroupGuid;
    std::uint64_t Session;
};
std::map<std::uint32_t, std::map<ObjectGuid, HumanQueueSource>> RandomQueueSources;
static_assert(PLAYER_ROLE_LEADER == 1 && PLAYER_ROLE_TANK == 2 && PLAYER_ROLE_HEALER == 4 && PLAYER_ROLE_DAMAGE == 8);

// LFGQueue::CheckCompatibility checks both ignore lists for every pair from different queue entries.
bool CanMatchQueueMember(Player& bot, Player& member)
{
    auto const* applicant = bot.GetSocial();
    auto const* participant = member.GetSocial();
    return applicant && participant && applicant->GetPlayerGUID() == bot.GetGUID() &&
           participant->GetPlayerGUID() == member.GetGUID() && !applicant->HasIgnore(member.GetGUID()) &&
           !participant->HasIgnore(bot.GetGUID());
}

bool IsWrathRandom(std::uint32_t category)
{
    return category == RANDOM_DUNGEON_NORMAL_WOTLK || category == RANDOM_DUNGEON_HEROIC_WOTLK;
}

struct MixedRandomSlot
{
    std::uint32_t Entry;
    bool AllowCompleted;

    bool Available(lfg::LfgLockMap const& locks) const
    {
        auto it = locks.find(Entry);
        return it == locks.end() || (AllowCompleted && it->second == LFG_LOCKSTATUS_RAID_LOCKED);
    }
};

// Read the same loaded dungeon group and lock keys as LFGMgr::LoadLFGDungeons and GetCompatibleDungeons.
// The actual queue's expanded list is private. Only the native matcher can confirm a match.
std::vector<MixedRandomSlot> AvailableWrathSlots(Player& bot, std::uint32_t category)
{
    std::vector<MixedRandomSlot> result;
    auto const* random = sLFGMgr->GetLFGDungeon(category);
    auto const mode = category == RANDOM_DUNGEON_NORMAL_WOTLK ? DUNGEON_DIFFICULTY_NORMAL : DUNGEON_DIFFICULTY_HEROIC;
    if (!random || random->type != LFG_TYPE_RANDOM || !random->group || random->difficulty != mode)
        return result;

    auto const& locks = sLFGMgr->GetLockedDungeons(bot.GetGUID());
    bool const allowCompleted = sWorld->getBoolConfig(CONFIG_LFG_ALLOW_COMPLETED);
    for (auto const* row : sLFGDungeonStore)
    {
        if (!row || row->GroupID != random->group || row->TypeID == LFG_TYPE_RANDOM)
            continue;
        auto const* dungeon = sLFGMgr->GetLFGDungeon(row->ID);
        if (!dungeon || dungeon->group != random->group || dungeon->difficulty != mode ||
            (dungeon->type != LFG_TYPE_DUNGEON && dungeon->type != LFG_TYPE_HEROIC) ||
            (dungeon->x == 0.0f && dungeon->y == 0.0f && dungeon->z == 0.0f) ||
            sLFGMgr->IsDungeonDisabled(dungeon->map, mode))
            continue;

        MixedRandomSlot slot{dungeon->Entry(), allowCompleted};
        if (slot.Available(locks))
            result.push_back(slot);
    }
    return result;
}

bool CurrentHumanRequest(Player& member, std::uint32_t category)
{
    auto* session = member.GetSession();
    auto* group = member.GetGroup();
    auto guid = member.GetGUID();
    return session && session->GetSessionOrigin() == SessionOrigin::HumanClient && !session->IsLoggingOut() &&
           member.IsInWorld() && !member.IsDuringRemoveFromWorld() && !member.IsBeingTeleported() &&
           sLFGMgr->GetState(guid) == LFG_STATE_QUEUED &&
           (!group || sLFGMgr->GetState(group->GetGUID()) == LFG_STATE_QUEUED) &&
           sLFGMgr->GetSelectedDungeons(guid).contains(category);
}
}  // namespace

void ClearPveRandomDemand() { RandomQueueSources.clear(); }

void ObservePveRandomDemand(Player& member, std::uint32_t category)
{
    if (!CurrentHumanRequest(member, category))
        return;
    auto* group = member.GetGroup();
    auto guid = member.GetGUID();
    RandomQueueSources[category][guid] = {group ? group->GetGUID() : ObjectGuid::Empty,
                                          member.GetSession()->GetSessionEpoch()};
}

bool CanFillPveRandomDemand(Player& bot, std::uint32_t category, std::uint8_t role)
{
    auto it = RandomQueueSources.find(category);
    if (it == RandomQueueSources.end() || bot.GetGroup() || !bot.GetSession() ||
        bot.GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
        return false;
    bool const wrath = IsWrathRandom(category);
    auto const slots = wrath ? AvailableWrathSlots(bot, category) : std::vector<MixedRandomSlot>{};
    if (wrath && slots.empty())
        return false;
    std::array<std::uint8_t, 4> roles{};
    std::array<ObjectGuid, 4> participants{};
    auto sharesDestination = [&](std::size_t count, Group* group)
    {
        if (!wrath)
            return true;
        // A refill has one assigned destination. JoinLfg skips new locks for the existing party only.
        if (group && group->isLFGGroup() && sLFGMgr->GetOldState(group->GetGUID()) == LFG_STATE_DUNGEON)
        {
            auto id = sLFGMgr->GetDungeon(group->GetGUID());
            return std::any_of(slots.begin(), slots.end(),
                               [id](auto const& slot) { return (slot.Entry & 0x00ffffff) == id; });
        }
        std::array<lfg::LfgLockMap const*, 4> locks{};
        for (std::size_t i = 0; i < count; ++i)
            locks[i] = &sLFGMgr->GetLockedDungeons(participants[i]);

        // Every member needs the same destination. Separate pairwise intersections are insufficient.
        return std::any_of(slots.begin(), slots.end(), [&](auto const& slot)
                           {
                               for (std::size_t i = 0; i < count; ++i)
                                   if (!slot.Available(*locks[i]))
                                       return false;
                               return true;
                           });
    };
    for (auto const& [guid, source] : it->second)
    {
        auto* member = ObjectAccessor::FindConnectedPlayer(guid);
        if (!member || member == &bot || !member->GetSession() ||
            member->GetSession()->GetSessionEpoch() != source.Session || member->GetTeamId() != bot.GetTeamId() ||
            !CurrentHumanRequest(*member, category))
            continue;
        auto* group = member->GetGroup();
        if ((group ? group->GetGUID() : ObjectGuid::Empty) != source.GroupGuid)
            continue;
        if (!group)
        {
            roles[0] = sLFGMgr->GetRoles(guid);
            participants[0] = guid;
            if (PveLfgRoleFits(std::span{roles}.first(1), role) && CanMatchQueueMember(bot, *member) &&
                sharesDestination(1, nullptr))
                return true;
            continue;
        }
        auto const& members = group->GetMemberSlots();
        if (members.empty() || members.size() > roles.size() || !group->IsMember(guid))
            continue;
        std::size_t n = 0;
        for (auto const& slot : members)
        {
            auto* participant = ObjectAccessor::FindConnectedPlayer(slot.guid);
            if (!participant || participant->GetGroup() != group || !participant->IsInWorld() ||
                !participant->GetSession() || participant->GetSession()->IsLoggingOut() ||
                participant->IsDuringRemoveFromWorld() || participant->IsBeingTeleported() ||
                sLFGMgr->GetState(slot.guid) != LFG_STATE_QUEUED ||
                !sLFGMgr->GetSelectedDungeons(slot.guid).contains(category) || !CanMatchQueueMember(bot, *participant))
                break;
            participants[n] = slot.guid;
            roles[n++] = sLFGMgr->GetRoles(slot.guid);
        }
        if (n == members.size() && PveLfgRoleFits(std::span{roles}.first(n), role) && sharesDestination(n, group))
            return true;
    }
    return false;
}
}  // namespace PlayerbotPve

namespace
{
    constexpr uint8 CLASSIC_MAX_LEVEL = 60;
    constexpr uint8 TBC_MAX_LEVEL = 70;

    bool IsAutomaticLfgActor(Player const* player)
    {
        return player && player->GetSession() && player->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
               !PlayerbotPve::IsPveActorClaimed(player->GetGUID().GetRawValue());
    }

    // Called on the actor's map thread before crossing the existing operation queue.
    uint8 CaptureLfgRole(PlayerbotAI* ai)
    {
        if (!ai)
            return PLAYER_ROLE_NONE;
        auto role = PlayerbotPve::SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                                      ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                                      ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
        auto* actor = ai->GetBot();
        if (actor && !actor->GetGroup() && !ai->GetMaster() && sRandomPlayerbotMgr.IsRandomBot(actor))
        {
            auto candidate = PlayerbotPve::CapturePveCandidateRole(*actor);
            if (candidate != PlayerbotPve::Role::Unknown)
                role = candidate;
        }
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

    template <class Receipt>
    bool MatchesLfgSourceActor(Player* actor, PlayerbotAI* ai, Receipt const& source)
    {
        auto* group = actor ? actor->GetGroup() : nullptr;
        return actor && ai && PlayerbotPve::CapturePveActor(actor, ai) == source.Actor &&
               ai->GetSupportState().ControlEpoch() == source.ControlEpoch &&
               ai->GetSupportState().SpatialEpoch() == source.SpatialEpoch &&
               (group ? group->GetGUID().GetRawValue() : 0) == source.GroupGuid &&
               (!source.GroupGuid ||
                PlayerbotPve::GroupRosterStore::Instance().Ensure(source.GroupGuid) == source.RosterRevision);
    }

    class LfgActorOperation : public PlayerbotOperation
    {
    public:
        explicit LfgActorOperation(PlayerbotAI& ai)
            : _actor(PlayerbotPve::CapturePveActor(ai.GetBot(), &ai)),
              _group(ai.GetBot()->GetGroup() ? ai.GetBot()->GetGroup()->GetGUID() : ObjectGuid::Empty),
              _groupRevision(_group ? PlayerbotPve::GroupRosterStore::Instance().Ensure(_group.GetRawValue()) : 0),
              _authority(ai.GetSupportState().CapturePveAuthority()),
              _role(CaptureLfgRole(&ai)),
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
        uint8 CapturedRole() const { return _role; }

    private:
        PlayerbotPve::PveActorIdentity _actor;
        ObjectGuid _group;
        uint64 _groupRevision;
        PlayerbotPve::PveAuthorityWitness _authority;
        uint8 _role;
        uint64 _createdAt;
    };

    class LfgRoleCheckOperation : public LfgActorOperation
    {
    public:
        LfgRoleCheckOperation(PlayerbotAI& ai, PlayerbotPve::PveLfgRoleReceipt source, uint8 roles)
            : LfgActorOperation(ai), _source(std::move(source)), _roles(roles)
        {
        }
        std::string GetName() const override { return "LFG role response"; }
        bool IsValid() const override
        {
            if (!HasGroup() || !LfgActorOperation::IsValid() ||
                !PlayerbotPve::IsCurrentPveLfgRoleCheck(_source, PlayerbotPve::MonotonicNow()))
                return false;
            auto* actor = ObjectAccessor::FindConnectedPlayer(GetBotGuid());
            auto* ai = actor ? sPlayerbotsMgr.GetLifecycleAI(actor) : nullptr;
            return MatchesLfgSourceActor(actor, ai, _source) && CapturedRole() == _roles;
        }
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
            return PlayerbotPve::ObservePveLfgRoleAnswer(_source, _roles, PlayerbotPve::MonotonicNow());
        }

    private:
        PlayerbotPve::PveLfgRoleReceipt _source;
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
            return actor && _roles != PLAYER_ROLE_NONE && CapturedRole() == _roles &&
                   (!group || group->GetLeaderGUID() == GetBotGuid()) &&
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
            auto const& demandIds = sRandomPlayerbotMgr.LfgDungeons[actor->GetTeamId()];
            bool refreshed = false;
            for (auto id : std::set<uint32>(demandIds.begin(), demandIds.end()))
            {
                auto const* dungeon = sLFGDungeonStore.LookupEntry(id);
                if (!dungeon || (dungeon->TypeID != LFG_TYPE_RANDOM && dungeon->TypeID != LFG_TYPE_DUNGEON &&
                                 dungeon->TypeID != LFG_TYPE_HEROIC && dungeon->TypeID != LFG_TYPE_RAID))
                    continue;
                if ((dungeon->MinLevel && (level < dungeon->MinLevel || level > dungeon->MaxLevel)) ||
                    (level > dungeon->MinLevel + 10 && dungeon->TypeID == LFG_TYPE_DUNGEON) ||
                    (!sPlayerbotAIConfig.RandomBotJoinLfgOutleveledExpansion && IsExpansionOutleveled(dungeon, level)))
                    continue;
                if (!actor->GetGroup() && PlayerbotPve::IsWrathRandom(id) && !refreshed)
                {
                    // Refresh only the applicant. The native lock hook must not invalidate our actor or authority.
                    if (!actor->GetSession()->GetRBACData() || !actor->IsInWorld() || actor->IsBeingTeleported() ||
                        actor->IsDuringRemoveFromWorld())
                        continue;
                    sLFGMgr->InitializeLockedDungeons(actor);
                    if (!IsValid() || ObjectAccessor::FindConnectedPlayer(GetBotGuid()) != actor ||
                        actor->GetLevel() != level)
                        return false;
                    refreshed = true;
                }
                if (!actor->GetGroup() && dungeon->TypeID == LFG_TYPE_RANDOM &&
                    !PlayerbotPve::CanFillPveRandomDemand(*actor, id, _roles))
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
            return MatchesLfgSourceActor(actor, ai, _source) &&
                   (!_accept || (!actor->isDead() && !actor->IsInCombat() &&
                                 CapturedRole() == (_source.Role & ~PLAYER_ROLE_LEADER)));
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
    return botAI && IsAutomaticLfgActor(bot) ? CaptureLfgRole(botAI) : PLAYER_ROLE_NONE;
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
        auto source =
            PlayerbotPve::ReadPveLfgRoleCheck(PlayerbotPve::CapturePveActor(bot, botAI), PlayerbotPve::MonotonicNow());
        if (!source || (source->Ready && (source->Role & ~PLAYER_ROLE_LEADER) == newRoles))
            return false;
        if (!PlayerbotWorldThreadProcessor::instance().QueueOperation(
                std::make_unique<LfgRoleCheckOperation>(*botAI, *source, static_cast<uint8>(newRoles))))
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
           left.SameGroupMembers == right.SameGroupMembers && left.ControlEpoch == right.ControlEpoch &&
           left.SpatialEpoch == right.SpatialEpoch;
}

constexpr PlayerbotPve::Milliseconds RoleMaximumAge = LFG_TIME_ROLECHECK * IN_MILLISECONDS;
std::mutex RoleSourceMutex;
std::map<std::uint64_t, PlayerbotPve::PveLfgRoleReceipt> RoleSources;
std::uint64_t RoleIdentity = 0;
PlayerbotPve::Milliseconds NextRolePrune = 0;

bool FreshRole(PlayerbotPve::PveLfgRoleReceipt const& source, PlayerbotPve::Milliseconds now)
{
    return source.Nonce && source.Revision && now >= source.BegunAt && now - source.BegunAt <= RoleMaximumAge;
}

bool SameRoleBinding(PlayerbotPve::PveLfgRoleReceipt const& left, PlayerbotPve::PveLfgRoleReceipt const& right)
{
    return left.Actor == right.Actor && left.GroupGuid == right.GroupGuid &&
           left.RosterRevision == right.RosterRevision && left.ControlEpoch == right.ControlEpoch &&
           left.SpatialEpoch == right.SpatialEpoch && left.LeaderGuid == right.LeaderGuid &&
           left.Dungeons == right.Dungeons && left.Members.size() == right.Members.size() &&
           std::equal(left.Members.begin(), left.Members.end(), right.Members.begin(),
                      [](auto const& a, auto const& b) { return a.Guid == b.Guid; });
}

void ObserveRoleCheckPacket(WorldSession* session, WorldPacket const& packet)
{
    if (packet.size() < 7)
        return;
    auto* player = session->GetPlayer();
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    auto* group = player ? player->GetGroup() : nullptr;
    PlayerbotPve::PveLfgRoleReceipt source;
    source.Actor = PlayerbotPve::CapturePveActor(player, ai);
    if (!source.Actor.IsValid() || source.Actor.Human || !group || group->isBGGroup() || group->isBFGroup())
        return;
    source.ControlEpoch = ai->GetSupportState().ControlEpoch();
    source.SpatialEpoch = ai->GetSupportState().SpatialEpoch();
    source.GroupGuid = group->GetGUID().GetRawValue();
    source.RosterRevision = PlayerbotPve::GroupRosterStore::Instance().Ensure(source.GroupGuid);
    if (!source.RosterRevision)
        return;
    WorldPacket data(packet);
    data.rpos(0);
    uint8 beginning, slots, count;
    data >> source.State >> beginning >> slots;
    if (source.State < LFG_ROLECHECK_FINISHED || source.State > LFG_ROLECHECK_NO_ROLE || beginning > 1 ||
        (beginning && source.State != LFG_ROLECHECK_INITIALITING) || slots > 50 || packet.size() < 7 + slots * 4)
        return;
    for (uint8 index = 0; index < slots; ++index)
        source.Dungeons.push_back(data.read<uint32>());
    data >> count;
    if (!count || count > MAXGROUPSIZE || packet.size() != 7 + slots * 4 + count * 14)
        return;
    uint8 selves = 0;
    for (uint8 index = 0; index < count; ++index)
    {
        ObjectGuid guid;
        uint8 ready;
        PlayerbotPve::PveLfgRoleMember member;
        data >> guid >> ready >> member.Role >> member.Level;
        if (!guid.IsPlayer() || !guid || ready > 1 || ready != (member.Role != 0) ||
            (member.Role & ~(PLAYER_ROLE_LEADER | PLAYER_ROLE_TANK | PLAYER_ROLE_HEALER | PLAYER_ROLE_DAMAGE)))
            return;
        member.Guid = guid.GetRawValue();
        member.Ready = ready;
        if (!index)
            source.LeaderGuid = member.Guid;
        if (guid == player->GetGUID())
        {
            ++selves;
            source.Role = member.Role;
            source.Ready = member.Ready;
        }
        source.Members.push_back(member);
    }
    std::sort(source.Members.begin(), source.Members.end(),
              [](auto const& a, auto const& b) { return a.Guid < b.Guid; });
    if (selves != 1 || source.LeaderGuid != group->GetLeaderGUID().GetRawValue() ||
        group->GetMemberSlots().size() != source.Members.size() ||
        std::adjacent_find(source.Members.begin(), source.Members.end(),
                           [](auto const& a, auto const& b) { return a.Guid == b.Guid; }) != source.Members.end() ||
        !std::all_of(source.Members.begin(), source.Members.end(),
                     [&](auto const& member) { return group->IsMember(ObjectGuid(member.Guid)); }))
        return;
    auto now = PlayerbotPve::MonotonicNow();
    std::lock_guard lock(RoleSourceMutex);
    if (now >= NextRolePrune)
    {
        std::erase_if(RoleSources, [now](auto const& item) { return !FreshRole(item.second, now); });
        NextRolePrune = now + IN_MILLISECONDS;
    }
    auto previous = RoleSources.find(source.Actor.Guid);
    if (RoleIdentity == std::numeric_limits<std::uint64_t>::max())
    {
        RoleSources.erase(source.Actor.Guid);
        return;
    }
    if (beginning)
    {
        if (previous == RoleSources.end() && RoleSources.size() >= MaximumProposalSources)
            return;
        source.Nonce = source.Revision = ++RoleIdentity;
        source.BegunAt = now;
    }
    else
    {
        if (previous == RoleSources.end() || !FreshRole(previous->second, now) ||
            !SameRoleBinding(previous->second, source))
            return;  // An update cannot invent or rebind a missing native beginning.
        source.Nonce = previous->second.Nonce;
        source.BegunAt = previous->second.BegunAt;
        source.Revision = previous->second.Revision;
        if (source.Role != previous->second.Role || source.Ready != previous->second.Ready ||
            source.State != previous->second.State)
            source.Revision = ++RoleIdentity;
    }
    RoleSources[source.Actor.Guid] = std::move(source);
}

class PlayerbotPveLfgObserver : public ServerScript
{
public:
    PlayerbotPveLfgObserver() : ServerScript("PlayerbotPveLfgObserver", {SERVERHOOK_ON_PACKET_SENT}) {}

    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        // LFGMgr emits this native message before socket delivery, also for headless sessions.
        if ((packet.GetOpcode() != SMSG_LFG_PROPOSAL_UPDATE && packet.GetOpcode() != SMSG_LFG_ROLE_CHECK_UPDATE) ||
            !session || session->GetSessionOrigin() != SessionOrigin::Headless || session->IsLoggingOut())
            return;
        if (packet.GetOpcode() == SMSG_LFG_ROLE_CHECK_UPDATE)
            return ObserveRoleCheckPacket(session, packet);
        if (packet.size() != 15 + MAXGROUPSIZE * 9)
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
            source.SameGroupMembers += sameGroup;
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
std::optional<PveLfgRoleReceipt> ReadPveLfgRoleCheck(PveActorIdentity const& actor, Milliseconds now)
{
    if (!actor.IsValid() || actor.Human)
        return std::nullopt;
    std::lock_guard lock(RoleSourceMutex);
    auto found = RoleSources.find(actor.Guid);
    if (found == RoleSources.end() || found->second.Actor != actor ||
        found->second.State != LFG_ROLECHECK_INITIALITING || !FreshRole(found->second, now))
        return std::nullopt;
    return found->second;
}

bool IsCurrentPveLfgRoleCheck(PveLfgRoleReceipt const& source, Milliseconds now)
{
    auto current = ReadPveLfgRoleCheck(source.Actor, now);
    return current && current->Nonce == source.Nonce && current->Revision == source.Revision &&
           SameRoleBinding(*current, source);
}

bool ObservePveLfgRoleAnswer(PveLfgRoleReceipt const& source, std::uint8_t role, Milliseconds now)
{
    std::lock_guard lock(RoleSourceMutex);
    auto found = RoleSources.find(source.Actor.Guid);
    if (found == RoleSources.end())
        return false;
    auto const& current = found->second;
    return FreshRole(current, now) && current.Nonce == source.Nonce && current.Revision > source.Revision &&
           SameRoleBinding(current, source) && current.Ready && (current.Role & ~PLAYER_ROLE_LEADER) == role &&
           (current.State == LFG_ROLECHECK_INITIALITING || current.State == LFG_ROLECHECK_FINISHED);
}

std::optional<PveLfgProposalReceipt> ReadPveLfgProposal(PveActorIdentity const& actor, std::uint32_t id,
                                                        Milliseconds now)
{
    if (!id)
        return std::nullopt;
    auto current = ReadLatestPveLfgProposal(actor, now);
    return current && current->Id == id ? current : std::nullopt;
}

std::optional<PveLfgProposalReceipt> ReadLatestPveLfgProposal(PveActorIdentity const& actor, Milliseconds now)
{
    if (!actor.IsValid() || actor.Human)
        return std::nullopt;
    std::lock_guard lock(ProposalSourceMutex);
    auto found = ProposalSources.find(actor.Guid);
    if (found == ProposalSources.end())
        return std::nullopt;
    auto const& source = found->second;
    if (source.Actor != actor || source.State != LFG_PROPOSAL_INITIATING || source.Answered ||
        !FreshProposal(source, now))
        return std::nullopt;
    return source;
}

std::optional<PveLfgProposalReceipt> ReadPveLfgProposalStatus(PveActorIdentity const& actor, std::uint32_t id,
                                                              Milliseconds now)
{
    if (!actor.IsValid() || actor.Human || !id)
        return std::nullopt;
    std::lock_guard lock(ProposalSourceMutex);
    auto found = ProposalSources.find(actor.Guid);
    if (found == ProposalSources.end() || found->second.Actor != actor || found->second.Id != id ||
        !FreshProposal(found->second, now))
        return std::nullopt;
    return found->second;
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

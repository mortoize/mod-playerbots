/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ReleaseSpiritAction.h"

#include "Corpse.h"
#include "Event.h"
#include "GameGraveyard.h"
#include "Group.h"
#include "Log.h"
#include "NearestNpcsValue.h"
#include "ObjectDefines.h"
#include "ObjectGuid.h"
#include "PlayerbotTextMgr.h"
#include "Playerbots.h"
#include "PveCorpseReturn.h"
#include "PveDeathOrigin.h"
#include "PveRunActionGuard.h"
#include "ServerFacade.h"

// ReleaseSpiritAction implementation
bool ReleaseSpiritAction::Execute(Event event)
{
    if (bot->IsAlive())
    {
        if (!bot->InBattleground())
        {
            botAI->TellMasterNoFacing(PlayerbotTextMgr::instance().GetBotTextOrDefault(
                "release_spirit_not_dead_wait", "I am not dead, will wait here", {}));
            // -follow in bg is overwriten each tick with +follow
            // +stay in bg causes stuttering effect as bot is cycled between +stay and +follow each tick
            botAI->ChangeStrategy("-follow,+stay", BOT_STATE_NON_COMBAT);
        }

        return false;
    }

    if (bot->HasPlayerFlag(PLAYER_FLAGS_GHOST))
    {
        botAI->TellMasterNoFacing(PlayerbotTextMgr::instance().GetBotTextOrDefault(
            "release_spirit_already_spirit", "I am already a spirit", {}));
        return false;
    }

    if (bot->HasPreventResurectionAura())
        return false;

    WorldPacket const& packet = event.getPacket();
    const std::string message = !packet.empty() && packet.GetOpcode() == CMSG_REPOP_REQUEST
        ? PlayerbotTextMgr::instance().GetBotTextOrDefault("release_spirit_releasing", "Releasing...", {})
        : PlayerbotTextMgr::instance().GetBotTextOrDefault("release_spirit_meet_graveyard", "Meet me at the graveyard", {});
    botAI->TellMasterNoFacing(message);

    IncrementDeathCount();
    LogRelease("released");

    WorldPacket releasePacket(CMSG_REPOP_REQUEST);
    releasePacket << uint8(0);
    bot->GetSession()->HandleRepopRequestOpcode(releasePacket);

    return true;
}

void ReleaseSpiritAction::IncrementDeathCount() const
{
    // BG deaths don't count, matching PlayerbotAI::DoNextAction.
    if (bot->InBattleground())
        return;

    // Death Count to prevent skeleton piles
    Player* master = botAI->GetMaster();
    if (!master || GET_PLAYERBOT_AI(master))
    {
        uint32 deathCount = AI_VALUE(uint32, "death count");
        context->GetValue<uint32>("death count")->Set(deathCount + 1);
    }
}

void ReleaseSpiritAction::LogRelease(std::string const& releaseMsg) const
{
    const std::string teamPrefix = bot->GetTeamId() == TEAM_ALLIANCE ? "A" : "H";

    LOG_DEBUG("playerbots", "Bot {} {}:{} <{}> {}",
        bot->GetGUID().ToString().c_str(),
        teamPrefix,
        bot->GetLevel(),
        bot->GetName().c_str(),
        releaseMsg.c_str());
}

// AutoReleaseSpiritAction implementation
bool AutoReleaseSpiritAction::Execute(Event /*event*/)
{
    if (!isUseful())
        return false;
    IncrementDeathCount();
    LogRelease("auto released");

    WorldPacket packet(CMSG_REPOP_REQUEST);
    packet << uint8(0);
    bot->GetSession()->HandleRepopRequestOpcode(packet);

    LogRelease("releases spirit");

    if (bot->InBattleground())
    {
        return HandleBattlegroundSpiritHealer();
    }

    botAI->SetNextCheckDelay(1000);
    return true;
}

bool AutoReleaseSpiritAction::isUseful()
{
    if (PlayerbotPve::HasPveAutomaticRunHold(*botAI) && !PlayerbotPve::CanPveOwnedCorpseRelease(*botAI))
        return false;
    if (!bot->isDead() || bot->InArena() || bot->HasPreventResurectionAura())
        return false;

    if (bot->InBattleground())
        return ShouldDelayBattlegroundRelease();

    if (bot->HasPlayerFlag(PLAYER_FLAGS_GHOST))
        return false;

    return ShouldAutoRelease();
}

bool AutoReleaseSpiritAction::HandleBattlegroundSpiritHealer()
{
    constexpr uint32_t RESURRECT_DELAY = 15;
    const time_t now = time(nullptr);

    if ((now - m_bgGossipTime < RESURRECT_DELAY) &&
        bot->HasAura(SPELL_WAITING_FOR_RESURRECT))
    {
        return false;
    }

    float bgRange = 2000.0f;
    GuidVector npcs = NearestNpcsValue(botAI, bgRange);
    Unit* spiritHealer = nullptr;

    for (auto const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsFriendlyTo(bot) && unit->IsSpiritService() &&
            (!spiritHealer || bot->GetDistance(unit) < bot->GetDistance(spiritHealer)))
            spiritHealer = unit;  // nearest: the list is not sorted
    }

    if (!spiritHealer)
        return false;

    if (bot->GetDistance(spiritHealer) >= INTERACTION_DISTANCE)
    {
        // Bot needs to actually click spirit-healer in BG to get res timer going
        // and in IOC it's not within clicking range when they res in own base

        // Teleport to nearest friendly Spirit Healer when not currently in range of one.
        bot->RemoveAurasWithInterruptFlags(AURA_INTERRUPT_FLAG_TELEPORTED | AURA_INTERRUPT_FLAG_CHANGE_MAP);
        bot->TeleportTo(bot->GetMapId(), spiritHealer->GetPositionX(), spiritHealer->GetPositionY(), spiritHealer->GetPositionZ(), 0.f);
        RESET_AI_VALUE(bool, "combat::self target");
        RESET_AI_VALUE(WorldPosition, "current position");
    }
    else if (!IsSelfBot(bot))
    {
        m_bgGossipTime = now;
        WorldPacket packet(CMSG_GOSSIP_HELLO);
        packet << spiritHealer->GetGUID();
        bot->GetSession()->HandleGossipHelloOpcode(packet);
    }

    return true;
}

bool AutoReleaseSpiritAction::ShouldWaitForInstanceParty(std::chrono::steady_clock::time_point now)
{
    auto* group = bot->GetGroup();
    auto* map = bot->FindMap();
    if (!group || !map || !bot->IsInWorld() || bot->IsBeingTeleported() || (!map->IsDungeon() && !map->IsRaid()))
    {
        _pveWaitStarted.reset();
        _pveWaitSource = {};
        return false;
    }
    auto origin = PlayerbotPve::ReadPveDeathOrigin(*botAI);
    // One physical death keeps its wait across ordinary engine changes. Unknown legacy deaths
    // retain their old engine-sequence fallback, in a separate field from native death epochs.
    auto source = std::make_tuple(origin ? origin->NativeDeathEpoch : 0, origin ? 0 : botAI->GetDeathSequence(),
                                  group->GetGUID(), map->GetId(), map->GetInstanceId(), bot->GetPhaseMask());
    if (_pveWaitSource != source)
    {
        LOG_DEBUG("playerbots", "{} PvE death wait source native={} engine={} time={}", bot->GetName(),
                  origin ? origin->NativeDeathEpoch : 0, botAI->GetDeathSequence(), PlayerbotPve::MonotonicNow());
        _pveWaitSource = source;
        _pveWaitStarted.reset();
    }
    if (bot->isResurrectRequested())
    {
        LOG_DEBUG("playerbots", "{} PvE death wait native offer time={}", bot->GetName(), PlayerbotPve::MonotonicNow());
        return true;
    }

    bool resurrectionAvailable = false;
    std::size_t visited = 0;
    // Current map actors only: never follow World-owned group references into another map.
    for (auto const& reference : map->GetPlayers())
    {
        if (++visited > 128)
        {
            resurrectionAvailable = true;  // Unknown remainder permits only the same bounded wait.
            break;
        }
        auto* member = reference.GetSource();
        if (!member || member == bot || member->GetGroup() != group || !member->IsInWorld() || !member->IsAlive() ||
            member->IsBeingTeleported() || member->FindMap() != map || !member->InSamePhase(bot) ||
            member->GetExactDist(bot) > 200.0f)
            continue;
        if (member->IsInCombat())
        {
            LOG_DEBUG("playerbots", "{} PvE death wait party combat member={} time={}", bot->GetName(),
                      member->GetName(), PlayerbotPve::MonotonicNow());
            _pveWaitStarted.reset();
            return true;
        }
        // Original out-of-combat resurrection families, including all native learned ranks.
        // A known spell is an opportunity to wait, not a promise of resources or human consent.
        for (auto root : {2006u, 7328u, 2008u, 50769u})
            for (uint32 spell = root, rank = 0; spell && rank < 16; ++rank)
            {
                resurrectionAvailable = resurrectionAvailable || member->HasActiveSpell(spell);
                auto next = sSpellMgr->GetNextSpellInChain(spell);
                if (next == spell)
                    break;
                spell = next;
            }
    }
    if (!resurrectionAvailable || bot->HasPreventResurectionAura())
    {
        _pveWaitStarted.reset();
        return false;
    }
    if (!_pveWaitStarted)
        _pveWaitStarted = now;
    auto const elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - *_pveWaitStarted).count();
    LOG_DEBUG("playerbots", "{} PvE death wait native={} elapsed={} limit=120000 time={}", bot->GetName(),
              origin ? origin->NativeDeathEpoch : 0, elapsed, PlayerbotPve::MonotonicNow());
    return now - *_pveWaitStarted < std::chrono::seconds(120);
}

bool AutoReleaseSpiritAction::ShouldAutoRelease(std::chrono::steady_clock::time_point now)
{
    if (ShouldWaitForInstanceParty(now))
        return false;
    if (!bot->GetGroup())
        return true;

    Player* groupLeader = botAI->GetGroupLeader();
    if (!groupLeader || (groupLeader == bot && !IsSelfBot(bot)))
        return true;

    if (!botAI->HasGameClientMaster())
        return true;

    if (groupLeader->GetMapId() == bot->GetMapId() && bot->GetMap() &&
        (bot->GetMap()->IsRaid() || bot->GetMap()->IsDungeon()))
    {
        return false;
    }

    return ServerFacade::instance().IsDistanceGreaterThan(
        AI_VALUE2(float, "distance", "group leader"), sPlayerbotAIConfig.SightDistance);
}

bool AutoReleaseSpiritAction::ShouldDelayBattlegroundRelease() const
{
    // The below delays release to spirit with 6 seconds.
    // This prevents currently casted (ranged) spells to be re-directed to the died bot's ghost.

    // If the bot already is a spirit, reset release time and return true
    if (bot->HasPlayerFlag(PLAYER_FLAGS_GHOST))
    {
        botAI->bgReleaseAttemptTime = 0;
        return true;
    }

    // Delay release to spirit.
    const time_t now = time(nullptr);
    constexpr time_t RELEASE_DELAY = 6;

    if (botAI->bgReleaseAttemptTime == 0)
        botAI->bgReleaseAttemptTime = now;

    if (now - botAI->bgReleaseAttemptTime < RELEASE_DELAY)
        return false;

    botAI->bgReleaseAttemptTime = 0;
    return true;
}

bool RepopAction::Execute(Event /*event*/)
{
    GraveyardStruct const* graveyard = GetGrave(
        AI_VALUE(uint32, "death count") > 10 ||
        CalculateDeadTime() > 30 * MINUTE
    );

    if (!graveyard)
        return false;

    PerformGraveyardTeleport(graveyard);
    return true;
}

bool RepopAction::isUseful()
{
    return !bot->InBattleground();
}

int64 RepopAction::CalculateDeadTime() const
{
    if (Corpse* corpse = bot->GetCorpse())
        return time(nullptr) - corpse->GetGhostTime();

    return bot->isDead() ? 0 : 60 * MINUTE;
}

void RepopAction::PerformGraveyardTeleport(GraveyardStruct const* graveyard) const
{
    bot->RemoveAurasWithInterruptFlags(AURA_INTERRUPT_FLAG_TELEPORTED | AURA_INTERRUPT_FLAG_CHANGE_MAP);
    bot->TeleportTo(graveyard->Map, graveyard->x, graveyard->y, graveyard->z, 0.f);
    RESET_AI_VALUE(bool, "combat::self target");
    RESET_AI_VALUE(WorldPosition, "current position");
}

// SelfResurrectAction implementation for Warlock's Soulstone Resurrection/Shaman's Reincarnation
bool SelfResurrectAction::Execute(Event /*event*/)
{
    if (!isUseful())
        return false;
    WorldPacket packet(CMSG_SELF_RES);
    bot->GetSession()->HandleSelfResOpcode(packet);
    return true;
}
bool SelfResurrectAction::isUseful()
{
    if (bot->IsAlive() || bot->HasPlayerFlag(PLAYER_FLAGS_GHOST))
        return false;
    auto const* spell = sSpellMgr->GetSpellInfo(bot->GetUInt32Value(PLAYER_SELF_RES_SPELL));
    return spell && (!bot->HasPreventResurectionAura() || spell->HasAttribute(SPELL_ATTR7_BYPASS_NO_RESURRECTION_AURA));
}

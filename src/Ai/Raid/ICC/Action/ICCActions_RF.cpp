/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <array>
#include <cmath>
#include <map>

#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCScripts.h"
#include "ICCTriggers.h"
#include "IccRotfacePolicy.h"
#include "InstanceScript.h"
#include "Multiplier.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "Timer.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace
{
namespace Rf = IccRotfacePolicy;
using Rf::Point;
Point XY(Position const& p) { return {p.GetPositionX(), p.GetPositionY()}; }

bool Present(Player& bot, Player* member)
{
    return member && member->IsAlive() && member->IsInWorld() && member->GetMap() == bot.GetMap() &&
           member->InSamePhase(&bot) && member->IsWithinDistInMap(&bot, 100.0f);
}

bool Eligible(Player& bot)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&bot);
    auto guid = bot.GetGUID();
    return bot.GetSession() && bot.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && ai &&
           !ai->GetSupportState().IsPaused() && !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() &&
           !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid) &&
           !bot.IsBeingTeleported() && !bot.IsDuringRemoveFromWorld() && !bot.GetVehicle() && !bot.GetCharmerGUID();
}

bool Active(Player& bot, Unit* boss)
{
    // icecrown_citadel.h: DATA_ROTFACE = 5, NPC_ROTFACE = 36627.
    auto* instance = bot.GetInstanceScript();
    return bot.GetMapId() == 631 && instance && instance->GetBossState(5) == IN_PROGRESS && bot.GetGroup() && boss &&
           boss->GetEntry() == 36627 && boss->GetGUID() == instance->GetGuidData(5) && boss->IsAlive() &&
           boss->IsInCombat() && boss->IsInWorld() && bot.IsAlive() && boss->GetMap() == bot.GetMap() &&
           bot.InSamePhase(boss) && Eligible(bot);
}

std::vector<Point> Floods(Player& bot)
{
    // boss_rotface.cpp: periodic flood is cast by the stalker, not a hostile target.
    std::vector<Point> out;
    for (auto* pool : IccGetCreaturesByEntries(&bot, {NPC_PUDDLE}, 100))
        if (pool->HasAura(69788) && pool->InSamePhase(&bot))
            out.push_back(XY(*pool));
    return out;
}

bool SafeStep(Player& bot, Point end, std::vector<Point> const& pools)
{
    for (Point pool : pools)
        if (!Rf::ClearStep(XY(bot), end, pool, 26))
            return false;
    return bot.IsWithinLOS(end.x, end.y, bot.GetPositionZ());
}

std::vector<Point> Impacts(Player& bot)
{
    std::vector<Point> out;
    for (Creature* marker : IccGetCreaturesByEntries(&bot, {38107}, 100))
    {
        auto* summon = marker->ToTempSummon();
        if (!summon || !marker->InSamePhase(&bot) || summon->GetSummonerGUID().GetEntry() != NPC_BIG_OOZE)
            continue;
        auto* source = summon->GetSummonerCreatureBase();
        if (source && Rf::Pending(summon->GetTimer(), source->GetExactDist(marker)))
            out.push_back(XY(*marker));
    }
    return out;
}

bool DiseaseCastInFlight(Player& member, Player& target)
{
    for (auto type : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
        if (auto* cast = member.GetCurrentSpell(type); cast &&
                                                       cast->m_targets.GetUnitTargetGUID() == target.GetGUID() &&
                                                       Rf::DiseaseCure(cast->GetSpellInfo()->Id))
            return true;
    return false;
}

uint32 ReadyCure(Player& member, Player& target)
{
    if (member.getClass() != CLASS_PALADIN && member.getClass() != CLASS_PRIEST && member.getClass() != CLASS_SHAMAN)
        return 0;
    if (!Eligible(member) || !member.IsInCombat() || PlayerbotAI::IsTank(&member) ||
        member.IsNonMeleeSpellCast(false) || member.HasUnitState(UNIT_STATE_LOST_CONTROL) ||
        member.HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SILENCED) || !member.IsStandState() ||
        !member.IsValidAssistTarget(&target) || !member.IsWithinLOSInMap(&target) ||
        IccRotfaceAvoidVileGasAction::Targeted(member))
        return 0;

    if (member.HasAura(sSpellMgr->GetSpellIdForDifficulty(69674, &member)) ||
        IccRotfaceMoveAwayFromExplosionAction::Threatened(member))
        return 0;
    for (auto* add : IccGetCreaturesByEntries(&member, {NPC_SMALL_OOZE, NPC_BIG_OOZE}, 100))
        if (add->IsVisible() && add->GetVictim() == &member)
            return 0;

    // PlayerbotAI::CanCastSpell intentionally accepts some range failures
    // and skips power costs. Check both before electing a single actor.
    for (uint32 id : {528u, 1152u, 4987u, 526u, 51886u})
    {
        if (!member.HasActiveSpell(id))
            continue;
        auto const* info = sSpellMgr->GetSpellInfo(id);
        if (!info || !info->HasEffect(SPELL_EFFECT_DISPEL) || member.GetSpellHistory()->HasCooldown(id) ||
            member.GetSpellHistory()->HasGlobalCooldown(info) || target.IsImmunedToSpell(info, &member) ||
            !member.IsWithinDistInMap(&target, info->GetMaxRange(true)) ||
            !PlayerbotPve::ForecastAvailableSupportBudget(member, id))
            continue;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(&member);
        if (ai && PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, id, &target))
            return id;
    }
    return 0;
}

bool SafeMerge(Player& target, Unit& boss, int remaining, std::vector<Player*> const& raid)
{
    // Match the native combine auras, not the kiter's or carrier's selected target.
    bool hasOoze = false;
    bool offTank = false;
    float anchor = target.GetExactDist(ICC_ROTFACE_BIG_OOZE_POSITION);
    Player* partner = nullptr;
    for (auto* add : IccGetCreaturesByEntries(&target, {NPC_SMALL_OOZE, NPC_BIG_OOZE, 37006}, 100))
    {
        if (!target.InSamePhase(add))
            continue;
        if (add->GetEntry() == 37006)  // Sticky Ooze 69775 -> 69776 -> 69778
        {
            if (add->HasAura(69776) && target.GetExactDist2d(add) < 7)
                return false;
            continue;
        }
        if (!add->IsVisible())
            continue;
        if (hasOoze || add->FindCurrentSpellBySpellId(SPELL_UNSTABLE_OOZE_EXPLOSION))
            return false;
        auto* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
        if (!Present(target, victim) || victim->GetGroup() != target.GetGroup() || victim == &target ||
            !target.IsWithinLOSInMap(add))
            return false;
        if (add->GetEntry() == NPC_SMALL_OOZE)
        {
            if (!add->HasAura(69537))
                return false;
            partner = victim;
        }
        else if (!add->HasAura(69611) || !PlayerbotAI::IsAssistTank(victim))
            return false;
        hasOoze = true;
        anchor = target.GetExactDist(add);
    }

    float nearest = 100;
    for (auto* player : raid)
    {
        if (player == &target)
            continue;
        offTank |= PlayerbotAI::IsAssistTank(player) && player != boss.GetVictim();
        if (player != partner)
            nearest = std::min(nearest, target.GetExactDist(player));
        if (DiseaseCastInFlight(*player, target))
            return false;
    }
    for (Point pool : Floods(target))
        if (Rf::Distance(XY(target), pool) < 26)
            return false;

    bool danger =
        IccRotfaceMoveAwayFromExplosionAction::Threatened(target) || IccRotfaceAvoidVileGasAction::Targeted(target) ||
        (boss.FindCurrentSpellBySpellId(SPELL_SLIME_SPRAY) && boss.HasInArc(static_cast<float>(M_PI), &target));
    bool pending = target.HasAura(552) || DiseaseCastInFlight(target, target);
    return Rf::MayDispel({remaining, target.GetExactDist(&boss), nearest, anchor, hasOoze, offTank, danger, pending});
}

bool TryInfectionDispel(PlayerbotAI& ai, Unit& boss)
{
    auto* bot = ai.GetBot();
    if (PlayerbotAI::IsTank(bot) ||
        (bot->getClass() != CLASS_PALADIN && bot->getClass() != CLASS_PRIEST && bot->getClass() != CLASS_SHAMAN))
        return false;
    auto spell = sSpellMgr->GetSpellIdForDifficulty(69674, &boss);
    std::vector<Player*> raid;
    Player* target = nullptr;
    int remaining = 0;
    for (auto const& slot : bot->GetGroup()->GetMemberSlots())
    {
        auto* player = ObjectAccessor::GetPlayer(*bot, slot.guid);
        if (!Present(*bot, player) || player->GetGroup() != bot->GetGroup())
            continue;
        raid.push_back(player);
        if (auto* aura = player->GetAura(spell, boss.GetGUID());
            aura && player != boss.GetVictim() && aura->GetDuration() > 500 &&
            (!target || std::tuple{aura->GetDuration(), slot.guid} < std::tuple{remaining, target->GetGUID()}))
        {
            target = player;
            remaining = aura->GetDuration();
        }
    }
    if (!target || raid.size() > 25)
        return false;

    auto& state = IcecrownHelpers::IccState(bot->GetInstanceId());
    auto now = getMSTime();
    if ((state.rotfaceDispelTarget == target->GetGUID() && getMSTimeDiff(state.rotfaceDispelTime, now) < 500) ||
        !SafeMerge(*target, boss, remaining, raid))
        return false;

    Rf::DispelCandidate best{};
    for (auto* member : raid)
    {
        if (member == target || member == boss.GetVictim())
            continue;
        if (auto id = ReadyCure(*member, *target))
        {
            Rf::DispelCandidate candidate{member->GetGUID().GetRawValue(), id, PlayerbotAI::IsHeal(member),
                                          member->GetExactDist(target)};
            if (Rf::Prefer(candidate, best))
                best = candidate;
        }
    }
    if (best.guid != bot->GetGUID().GetRawValue() || !target->HasAura(spell, boss.GetGUID()) ||
        !ai.CanCastSpell(best.spell, target) || !ai.CastSpell(best.spell, target))
        return false;

    // Bound duplicate attempts until the instant cast is applied or rejected.
    state.rotfaceDispelTarget = target->GetGUID();
    state.rotfaceDispelTime = now;
    return true;
}
}  // namespace

bool IccRotfaceTankPositionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "rotface");
    if (!Active(*bot, boss))
        return false;

    if (boss->GetVictim() == bot)
        return PositionMainTankAndMelee(boss);
    if (!PlayerbotAI::IsAssistTank(bot) || PlayerbotAI::IsMainTank(bot))
        return false;
    if (bot->GetVictim() == boss)
        bot->AttackStop();
    return HandleAssistTankPositioning(boss);
}

bool IccRotfaceTankPositionAction::PositionMainTankAndMelee(Unit* boss, Unit*)
{
    if (boss && boss->GetVictim() == bot)
    {
        bool const bossInPosition = boss->GetExactDist2d(ICC_ROTFACE_CENTER_POSITION_BOSS) <= 4.0f;

        if (!bossInPosition)
        {
            // Step 2y in the direction from boss toward center — tank leads, boss follows
            float dirX = ICC_ROTFACE_CENTER_POSITION_BOSS.GetPositionX() - boss->GetPositionX();
            float dirY = ICC_ROTFACE_CENTER_POSITION_BOSS.GetPositionY() - boss->GetPositionY();
            float const len = std::sqrt(dirX * dirX + dirY * dirY);
            if (len > 0.5f)
            {
                dirX /= len;
                dirY /= len;
            }
            float const destX = bot->GetPositionX() + dirX * 2.0f;
            float const destY = bot->GetPositionY() + dirY * 2.0f;
            return MoveTo(bot->GetMapId(), destX, destY, bot->GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
        }
        else if (bot->GetExactDist2d(ICC_ROTFACE_CENTER_POSITION) > 7.0f)
        {
            return MoveTo(bot->GetMapId(), ICC_ROTFACE_CENTER_POSITION.GetPositionX(),
                          ICC_ROTFACE_CENTER_POSITION.GetPositionY(), ICC_ROTFACE_CENTER_POSITION.GetPositionZ(), false,
                          false, false, true, MovementPriority::MOVEMENT_COMBAT);
        }
    }
    return false;
}

bool IccRotfaceTankPositionAction::HandleAssistTankPositioning(Unit* boss)
{
    std::vector<Unit*> oozes;
    for (Creature* add : IccGetCreaturesByEntries(bot, {NPC_BIG_OOZE}, 100))
        if (add->IsVisible() && add->IsInCombat() && bot->InSamePhase(add) &&
            !add->FindCurrentSpellBySpellId(SPELL_UNSTABLE_OOZE_EXPLOSION))
            oozes.push_back(add);

    Unit* target = FindAssignedBigOoze(boss, oozes);
    if (!target)
        return false;
    if (target->GetVictim() == bot)
        return HandleBigOozeKiting(target);
    if (IccCastClassTaunt(bot, botAI, target))
        return true;

    // Don't chase into melee while taunt is on cooldown.
    float distance = bot->GetExactDist2d(target);
    if (distance <= 28)
        return false;
    float angle = bot->GetAngle(target);
    float step = std::min(distance - 26, 7.0f);
    Point p{bot->GetPositionX() + step * std::cos(angle), bot->GetPositionY() + step * std::sin(angle)};
    return SafeStep(*bot, p, Floods(*bot)) && MoveTo(bot->GetMapId(), p.x, p.y, bot->GetPositionZ(), false, false,
                                                     false, true, MovementPriority::MOVEMENT_COMBAT);
}

Unit* IccRotfaceTankPositionAction::FindAssignedBigOoze(Unit* boss, std::vector<Unit*>& oozes)
{
    Unit* owned = nullptr;
    Unit* loose = nullptr;
    for (Unit* ooze : oozes)
    {
        auto* victim = ooze->GetVictim();
        if (victim == bot)
        {
            if (!owned || bot->GetExactDist2d(ooze) < bot->GetExactDist2d(owned))
                owned = ooze;
            continue;
        }
        auto* player = victim ? victim->ToPlayer() : nullptr;
        bool guarded = player && (player->GetGroup() != bot->GetGroup() || PlayerbotAI::IsTank(player));
        if (!loose && Rf::CanCollect(boss->GetVictim() == bot, owned != nullptr, guarded))
            loose = ooze;
    }
    if (owned || !loose)
        return owned;
    for (auto* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
    {
        auto* member = ref->GetSource();
        if (!Present(*bot, member) || !(member->GetGUID() < bot->GetGUID()) || !PlayerbotAI::IsAssistTank(member) ||
            PlayerbotAI::IsMainTank(member) || !Eligible(*member))
            continue;
        bool busy = std::any_of(oozes.begin(), oozes.end(), [&](Unit* o) { return o->GetVictim() == member; });
        if (!busy && boss->GetVictim() != member)
            return nullptr;
    }
    return loose;
}

bool IccRotfaceTankPositionAction::HandleBigOozeKiting(Unit* ooze)
{
    auto pools = Floods(*bot);
    auto dest = Rf::Kite(XY(*bot), XY(ICC_ROTFACE_CENTER_POSITION_BOSS), XY(*ooze),
                         [&](Point p) { return SafeStep(*bot, p, pools); });
    return dest && MoveTo(bot->GetMapId(), dest->x, dest->y, bot->GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_FORCED);
}

bool IccRotfaceGroupPositionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "rotface");
    if (!Active(*bot, boss) || boss->GetVictim() == bot)
        return false;

    bool carrier = bot->HasAura(sSpellMgr->GetSpellIdForDifficulty(69674, boss));
    Unit* big = nullptr;
    for (auto* add : IccGetCreaturesByEntries(bot, {NPC_SMALL_OOZE, NPC_BIG_OOZE}, 100))
    {
        if (!add->IsVisible() || !bot->InSamePhase(add))
            continue;
        if (add->GetEntry() == NPC_SMALL_OOZE)
        {
            carrier |= add->GetVictim() == bot;
            continue;
        }
        if (add->GetVictim() == bot)
            return false;  // Keep kiting, even if infected.
        if (add->FindCurrentSpellBySpellId(SPELL_UNSTABLE_OOZE_EXPLOSION))
            continue;
        auto* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
        if (Present(*bot, victim) && victim->GetGroup() == bot->GetGroup() && PlayerbotAI::IsAssistTank(victim) &&
            (!big || bot->GetExactDist2d(add) < bot->GetExactDist2d(big)))
            big = add;
    }

    auto pools = Floods(*bot);
    for (Point pool : pools)
    {
        if (Rf::Distance(XY(*bot), pool) >= 26)
            continue;
        auto p = Rf::Escape(XY(*bot), XY(ICC_ROTFACE_CENTER_POSITION_BOSS), pools, 26,
                            [&](Point point) { return SafeStep(*bot, point, pools); });
        return p && MoveTo(bot->GetMapId(), p->x, p->y, bot->GetPositionZ(), false, false, false, true,
                           MovementPriority::MOVEMENT_FORCED);
    }

    // boss_rotface.cpp: any real removal of Mutated Infection spawns the little ooze.
    // Stage from application. Deliver to the actual merging add, never chase the kiter.
    if (carrier)
    {
        Point dest = big ? XY(*big) : XY(ICC_ROTFACE_BIG_OOZE_POSITION);
        return Rf::Distance(XY(*bot), dest) > 2 && SafeStep(*bot, dest, pools) &&
               MoveTo(bot->GetMapId(), dest.x, dest.y, bot->GetPositionZ(), false, false, false, true,
                      MovementPriority::MOVEMENT_FORCED);
    }

    if (boss->FindCurrentSpellBySpellId(SPELL_SLIME_SPRAY))
    {
        if (!boss->HasInArc(static_cast<float>(M_PI), bot))
            return false;
        float angle = boss->GetOrientation();
        for (float sign : {1.0f, -1.0f})
        {
            float side = angle + sign * 1.8f;
            Point dest{boss->GetPositionX() + 6 * std::cos(side), boss->GetPositionY() + 6 * std::sin(side)};
            if (SafeStep(*bot, dest, pools))
                return MoveTo(bot->GetMapId(), dest.x, dest.y, bot->GetPositionZ(), false, false, false, true,
                              MovementPriority::MOVEMENT_FORCED);
        }
        return false;
    }
    if (TryInfectionDispel(*botAI, *boss))
        return true;
    return PositionRangedAndHealers(boss, nullptr);
}

bool IccRotfaceGroupPositionAction::PositionRangedAndHealers(Unit* boss, Unit*)
{
    if (!PlayerbotAI::IsRanged(bot) && !PlayerbotAI::IsHeal(bot))
        return false;

    bool const isHeroic = bot->GetMap()->IsHeroic();
    if (!isHeroic && bot->getClass() != CLASS_HUNTER &&
        (bot->GetExactDist2d(boss->GetPositionX(), boss->GetPositionY()) < 2.0f ||
         bot->GetExactDist2d(boss->GetPositionX(), boss->GetPositionY()) > 5.0f))
    {
        float const angle =
            std::atan2(bot->GetPositionY() - boss->GetPositionY(), bot->GetPositionX() - boss->GetPositionX());
        float const destX = boss->GetPositionX() + 3.5f * std::cos(angle);
        float const destY = boss->GetPositionY() + 3.5f * std::sin(angle);
        return MoveTo(bot->GetMapId(), destX, destY, bot->GetPositionZ(), false, false, false, true,
                      MovementPriority::MOVEMENT_COMBAT);
    }

    if (!isHeroic)
        return false;

    return PositionHeroicGrid(boss);
}

bool IccRotfaceGroupPositionAction::PositionHeroicGrid(Unit*)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    static Position const rangedSpots[] = {
        ICC_ROTFACE_RANGED_POSITION_HC_1,  ICC_ROTFACE_RANGED_POSITION_HC_2,  ICC_ROTFACE_RANGED_POSITION_HC_3,
        ICC_ROTFACE_RANGED_POSITION_HC_4,  ICC_ROTFACE_RANGED_POSITION_HC_5,  ICC_ROTFACE_RANGED_POSITION_HC_6,
        ICC_ROTFACE_RANGED_POSITION_HC_7,  ICC_ROTFACE_RANGED_POSITION_HC_8,  ICC_ROTFACE_RANGED_POSITION_HC_9,
        ICC_ROTFACE_RANGED_POSITION_HC_10, ICC_ROTFACE_RANGED_POSITION_HC_11, ICC_ROTFACE_RANGED_POSITION_HC_12,
        ICC_ROTFACE_RANGED_POSITION_HC_13, ICC_ROTFACE_RANGED_POSITION_HC_14, ICC_ROTFACE_RANGED_POSITION_HC_15,
        ICC_ROTFACE_RANGED_POSITION_HC_16, ICC_ROTFACE_RANGED_POSITION_HC_17, ICC_ROTFACE_RANGED_POSITION_HC_18,
        ICC_ROTFACE_RANGED_POSITION_HC_19, ICC_ROTFACE_RANGED_POSITION_HC_20, ICC_ROTFACE_RANGED_POSITION_HC_21,
        ICC_ROTFACE_RANGED_POSITION_HC_22,
    };
    constexpr int32 totalSpots = 22;

    auto pools = Floods(*bot);
    bool spotFlooded[totalSpots] = {};
    for (int32 i = 0; i < totalSpots; ++i)
        for (Point pool : pools)
            if (Rf::Distance(XY(rangedSpots[i]), pool) < 26)
                spotFlooded[i] = true;

    std::vector<ObjectGuid> hunterGuids;
    std::vector<ObjectGuid> rangedGuids;
    std::vector<ObjectGuid> healerGuids;
    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!Present(*bot, member))
            continue;
        if (!Eligible(*member))
        {
            for (int32 i = 0; i < totalSpots; ++i)
                if (member->GetExactDist2d(rangedSpots[i]) < 9)
                    spotFlooded[i] = true;
            continue;
        }
        if (PlayerbotAI::IsTank(member))
            continue;

        ObjectGuid const guid = member->GetGUID();
        if (PlayerbotAI::IsHeal(member))
            healerGuids.push_back(guid);
        else if (PlayerbotAI::IsRanged(member))
        {
            if (member->getClass() == CLASS_HUNTER)
                hunterGuids.push_back(guid);
            else
                rangedGuids.push_back(guid);
        }
    }
    std::sort(hunterGuids.begin(), hunterGuids.end());
    std::sort(rangedGuids.begin(), rangedGuids.end());
    std::sort(healerGuids.begin(), healerGuids.end());

    std::vector<ObjectGuid> ordered;
    for (auto const& g : hunterGuids)
        ordered.push_back(g);
    for (auto const& g : rangedGuids)
        ordered.push_back(g);
    for (auto const& g : healerGuids)
        ordered.push_back(g);

    auto it = std::find(ordered.begin(), ordered.end(), bot->GetGUID());
    if (it == ordered.end())
        return false;

    int32 const botRank = static_cast<int32>(std::distance(ordered.begin(), it));
    int32 const totalBots = static_cast<int32>(ordered.size());

    bool const hasHomeSpot = (botRank < totalSpots);
    bool const homeSpotSafe = hasHomeSpot && !spotFlooded[botRank];

    auto moveTowardSpot = [&](Position const& spot) -> bool
    {
        float const dx = spot.GetPositionX() - bot->GetPositionX();
        float const dy = spot.GetPositionY() - bot->GetPositionY();
        float const dist = std::sqrt(dx * dx + dy * dy);
        if (dist <= 1.0f)
            return false;
        constexpr float moveStep = 7.0f;
        float const step = std::min(moveStep, dist);
        float const targetX = bot->GetPositionX() + (dx / dist) * step;
        float const targetY = bot->GetPositionY() + (dy / dist) * step;

        if (!SafeStep(*bot, {targetX, targetY}, pools))
            return false;
        return MoveTo(bot->GetMapId(), targetX, targetY, spot.GetPositionZ(), false, false, false, true,
                      MovementPriority::MOVEMENT_COMBAT);
    };

    if (homeSpotSafe)
        return moveTowardSpot(rangedSpots[botRank]);

    std::vector<int32> tempSpots;
    for (int32 i = 0; i < totalSpots; ++i)
    {
        if (i >= totalBots && !spotFlooded[i])
            tempSpots.push_back(i);
    }

    if (hasHomeSpot)
    {
        int32 displacedRank = 0;
        for (int32 rank = 0; rank < totalSpots && rank < totalBots; ++rank)
        {
            if (rank == botRank)
                break;
            if (spotFlooded[rank])
                displacedRank++;
        }

        if (displacedRank < static_cast<int32>(tempSpots.size()))
            return moveTowardSpot(rangedSpots[tempSpots[displacedRank]]);
    }

    // No free grid cell. Never fall back to stacking on the tank.
    return false;
}

bool IccRotfaceMoveAwayFromExplosionAction::Threatened(Player& player)
{
    for (Point hit : Impacts(player))
        if (Rf::Distance(XY(player), hit) < 7)
            return true;
    return false;
}

bool IccRotfaceMoveAwayFromExplosionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "rotface");
    if (!Active(*bot, boss))
        return false;

    auto pools = Floods(*bot);
    auto impacts = Impacts(*bot);
    auto p = Rf::Escape(XY(*bot), XY(ICC_ROTFACE_CENTER_POSITION_BOSS), impacts, 7,
                        [&](Point dest) { return SafeStep(*bot, dest, pools); });
    return p && MoveTo(bot->GetMapId(), p->x, p->y, bot->GetPositionZ(), false, false, false, true,
                       MovementPriority::MOVEMENT_FORCED);
}

bool IccRotfaceAvoidVileGasAction::Targeted(Player& player)
{
    auto const& gas = IcecrownHelpers::IccState(player.GetInstanceId()).rotfaceVileGas;
    return (gas.victimGuid == player.GetGUID() && getMSTimeDiff(gas.castTime, getMSTime()) < 4000) ||
           player.HasAura(sSpellMgr->GetSpellIdForDifficulty(SPELL_VILE_GAS_H, &player));
}

bool IccRotfaceAvoidVileGasAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "rotface");
    if (!Active(*bot, boss) || !Targeted(*bot))
        return false;
    auto pools = Floods(*bot);
    auto impacts = Impacts(*bot);
    std::vector<Point> raid;
    for (auto* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
        if (auto* member = ref->GetSource(); member != bot && Present(*bot, member))
            raid.push_back(XY(*member));

    auto p = Rf::Escape(XY(*bot), XY(ICC_ROTFACE_CENTER_POSITION_BOSS), raid, 9,
                        [&](Point dest)
                        {
                            for (Point hit : impacts)
                                if (Rf::Distance(hit, dest) < 7)
                                    return false;
                            return SafeStep(*bot, dest, pools);
                        });
    return p && MoveTo(bot->GetMapId(), p->x, p->y, bot->GetPositionZ(), false, false, false, true,
                       MovementPriority::MOVEMENT_FORCED);
}

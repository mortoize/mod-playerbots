/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <list>
#include <tuple>

#include "EncounterMarkers.h"
#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccDeathwhisperPolicy.h"
#include "IccTankHandoff.h"
#include "InstanceScript.h"
#include "Multiplier.h"
#include "NativeMapParty.h"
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
#include "ThreatManager.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace
{
namespace Ldw = IccDeathwhisperPolicy;

bool LdwActor(Player& player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    auto guid = player.GetGUID();
    return player.IsInWorld() && player.IsAlive() && !player.IsDuringRemoveFromWorld() && !player.IsBeingTeleported() &&
           !player.GetCharmerGUID() && !player.GetVehicle() && ai && player.GetSession() &&
           player.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && !ai->GetSupportState().IsPaused() &&
           !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() && !PlayerbotAdmin::IsBlocked(guid) &&
           !PlayerbotAdmin::IsSaving(guid) && !PlayerbotAdmin::IsHeld(guid);
}

bool LdwRun(Player& bot, Unit* boss)
{
    auto* instance = bot.GetInstanceScript();
    return bot.GetMapId() == 631 && instance && instance->GetBossState(1) == IN_PROGRESS && boss &&
           boss->GetEntry() == Ldw::Boss && boss->GetGUID() == instance->GetGuidData(1) && boss->IsAlive() &&
           boss->IsInCombat() && boss->IsInWorld() && boss->GetMap() == bot.GetMap() && bot.InSamePhase(boss) &&
           bot.GetGroup();
}

bool AlreadyControlled(Player& player)
{
    return player.HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING) ||
           player.HasAuraType(SPELL_AURA_MOD_PACIFY_SILENCE) || player.HasAnyAuras(33786, 51514);
}

bool ControlInFlight(Spell* cast)
{
    auto const* info = cast ? cast->GetSpellInfo() : nullptr;
    return info && cast->getState() != SPELL_STATE_FINISHED &&
           (info->HasAura(SPELL_AURA_MOD_CONFUSE) || info->HasAura(SPELL_AURA_MOD_STUN) ||
            info->HasAura(SPELL_AURA_MOD_FEAR) || info->HasAura(SPELL_AURA_MOD_PACIFY_SILENCE) || info->Id == 51514);
}

// Only single-target, non-damaging control. No forced auras or triggered casts.
uint32 ControlSpell(Player& player)
{
    switch (player.getClass())
    {
        case CLASS_DRUID:
            return 33786;
        case CLASS_MAGE:
            for (uint32 id : {12826u, 12825u, 12824u, 118u})
                if (player.HasActiveSpell(id))
                    return id;
            break;
        case CLASS_SHAMAN:
            return 51514;
        case CLASS_ROGUE:
            return 2094;
        case CLASS_PALADIN:
            for (uint32 id : {10308u, 5589u, 5588u, 853u})
                if (player.HasActiveSpell(id))
                    return id;
            break;
    }
    return 0;
}

bool EscapesShade(Player& caster)
{
    std::list<Creature*> shades;
    auto* map = caster.GetMap();
    caster.GetCreatureListWithEntryInGrid(shades, NPC_SHADE, Ldw::ShadeRange(map->IsHeroic(), map->Is25ManRaid()));
    return std::any_of(shades.begin(), shades.end(), [&](Creature* shade) { return Ldw::ShadeThreat(caster, shade); });
}

uint32 CasterBit(Player& caster, Unit& boss, ObjectGuid main, SpellInfo const& info, std::size_t seat)
{
    bool const tankDuty = boss.GetVictim() == &caster || main == caster.GetGUID() || PlayerbotAI::IsTank(&caster);
    bool const prevented =
        (info.PreventionType == SPELL_PREVENTION_TYPE_SILENCE && caster.HasUnitFlag(UNIT_FLAG_SILENCED)) ||
        (info.PreventionType == SPELL_PREVENTION_TYPE_PACIFY && caster.HasUnitFlag(UNIT_FLAG_PACIFIED));
    return Ldw::ControlBit(seat, tankDuty, prevented, !boss.HasAura(Ldw::Barrier) && EscapesShade(caster));
}

bool TryDominateControl(PlayerbotAI& ai, Unit& boss)
{
    auto* bot = ai.GetBot();
    if (!ControlSpell(*bot) || PlayerbotAI::IsTank(bot) || !LdwActor(*bot) || !Ldw::AnyControlled(*bot, boss))
        return false;

    auto roster = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!roster || roster->Members.size() > 25)
        return false;

    std::vector<Player*> targets;
    std::vector<Player*> actors;
    std::set<ObjectGuid> reserved;
    for (auto const& row : roster->Members)
    {
        auto* member = row.Actor;
        if (!member || !member->IsAlive() || !member->GetSession() || member->GetSession()->IsLoggingOut())
            continue;

        if (Ldw::Controlled(member, boss))
        {
            if (!AlreadyControlled(*member))
                targets.push_back(member);
            continue;
        }

        for (auto type : {CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL})
            if (auto* cast = member->GetCurrentSpell(type); ControlInFlight(cast))
                reserved.insert(cast->m_targets.GetUnitTargetGUID());

        // Observe client casts above, but never assign a client a bot action.
        if (LdwActor(*member) && member->IsInCombatWith(&boss) && ControlSpell(*member))
            actors.push_back(member);
    }
    if (targets.empty() || targets.size() > 3 || actors.empty())
        return false;

    std::sort(targets.begin(), targets.end(), [](auto* a, auto* b) { return a->GetGUID() < b->GetGUID(); });
    auto order = [](Player* p)
    { return std::tuple{PlayerbotAI::IsHeal(p), p->getClass() != CLASS_DRUID, p->GetGUID()}; };
    std::sort(actors.begin(), actors.end(), [&](auto* a, auto* b) { return order(a) < order(b); });

    std::vector<uint32> choices(targets.size());
    for (std::size_t i = 0; i < actors.size(); ++i)
    {
        Player& caster = *actors[i];
        if (caster.IsNonMeleeSpellCast(false) || caster.HasUnitState(UNIT_STATE_LOST_CONTROL))
            continue;

        uint32 id = ControlSpell(caster);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (!info || !caster.HasActiveSpell(id) || caster.GetSpellHistory()->HasCooldown(id) ||
            caster.GetSpellHistory()->HasGlobalCooldown(info) ||
            !PlayerbotPve::ForecastAvailableSupportBudget(caster, id))
            continue;

        auto time = PlayerbotPve::PreviewSupportCastTime(caster, *info);
        if (!time || (*time && caster.isMoving()))
            continue;

        auto const bit = CasterBit(caster, boss, roster->Main, *info, i);
        if (!bit)
            continue;

        for (std::size_t j = 0; j < targets.size(); ++j)
        {
            Player* target = targets[j];
            auto* aura = target->GetAura(Ldw::Dominate, boss.GetGUID());
            if (aura && Ldw::WorthCasting(aura->GetDuration(), *time, reserved.contains(target->GetGUID())) &&
                caster.IsValidAttackTarget(target) && !target->IsImmunedToSpell(info) &&
                caster.IsWithinDistInMap(target, info->GetMaxRange(false)) && caster.IsWithinLOSInMap(target))
                choices[j] |= bit;
        }
    }

    auto assignment = Ldw::Match(choices);
    for (std::size_t j = 0; j < targets.size(); ++j)
    {
        auto* target = targets[j];
        if (assignment[j] < 0 || actors[assignment[j]] != bot || !Ldw::Controlled(target, boss) ||
            AlreadyControlled(*target))
            continue;

        auto id = ControlSpell(*bot);
        auto const* info = sSpellMgr->GetSpellInfo(id);
        return info && LdwActor(*bot) && CasterBit(*bot, boss, roster->Main, *info, assignment[j]) &&
               PlayerbotPve::SupportExecutionPolicy::AllowSpell(ai, id, target) && ai.CanCastSpell(id, target) &&
               ai.CastSpell(id, target);
    }
    return false;
}
}  // namespace

bool IccDeathwhisperPolicy::ShadeThreat(Player& player, Unit* shade)
{
    if (!shade || shade->GetEntry() != NPC_SHADE || !shade->IsAlive() || !shade->IsInWorld() ||
        shade->GetMap() != player.GetMap() || !shade->InSamePhase(&player))
        return false;

    auto* map = player.GetMap();
    return EvadeShade(shade->GetVictim() == &player, player.GetDistance2d(shade), map->IsHeroic(), map->Is25ManRaid());
}

bool IccDeathwhisperPolicy::Controlled(Unit* unit, Unit& boss)
{
    return unit && unit->IsPlayer() && unit->IsAlive() && boss.GetEntry() == Boss &&
           unit->GetCharmerGUID() == boss.GetGUID() && unit->HasAura(Dominate, boss.GetGUID());
}

bool IccDeathwhisperPolicy::AnyControlled(Player& bot, Unit& boss)
{
    if (bot.GetGroup())
        for (auto const& slot : bot.GetGroup()->GetMemberSlots())
            if (Controlled(ObjectAccessor::GetPlayer(bot, slot.guid), boss))
                return true;
    return false;
}

bool IccDeathwhisperPolicy::Throttle(Player& bot, Unit& boss)
{
    if (!LdwRun(bot, &boss) || PlayerbotAI::IsTank(&bot) || !LdwActor(bot) || boss.HasAura(Barrier))
        return false;

    float tankThreat = 0;
    bool found = false;
    auto& threat = boss.GetThreatMgr();
    for (auto const& slot : bot.GetGroup()->GetMemberSlots())
    {
        auto* tank = ObjectAccessor::GetPlayer(bot, slot.guid);
        if (tank && tank->IsAlive() && tank->InSamePhase(&bot) && !tank->GetCharmerGUID() &&
            PlayerbotAI::IsTank(tank) && tank->IsInCombatWith(&boss))
        {
            found = true;
            tankThreat = std::max(tankThreat, threat.GetThreat(tank));
        }
    }
    return found && PauseDamage(false, bot.GetThreatMgr().HasRedirects(), threat.GetThreat(&bot), tankThreat);
}

// Lady Deathwhisper
bool IccDarkReckoningAction::Execute(Event /*event*/)
{
    constexpr float SAFE_DISTANCE_THRESHOLD = 2.0f;

    if (bot->HasAura(SPELL_DARK_RECKONING) &&
        bot->GetExactDist2d(ICC_DARK_RECKONING_SAFE_POSITION) > SAFE_DISTANCE_THRESHOLD)
    {
        return MoveTo(bot->GetMapId(), ICC_DARK_RECKONING_SAFE_POSITION.GetPositionX(),
                      ICC_DARK_RECKONING_SAFE_POSITION.GetPositionY(), ICC_DARK_RECKONING_SAFE_POSITION.GetPositionZ(),
                      false, false, false, true, MovementPriority::MOVEMENT_NORMAL);
    }

    return false;
}

bool IccRangedPositionLadyDeathwhisperAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lady deathwhisper");
    if (!boss)
        return false;

    float const currentDistance = bot->GetDistance2d(boss);
    float const minDistance = 7.0f;
    float const maxDistance = 30.0f;

    if (currentDistance < minDistance || currentDistance > maxDistance)
        return false;

    if (!PlayerbotAI::IsRanged(bot) && !PlayerbotAI::IsHeal(bot))
        return false;

    return MaintainRangedSpacing();
}

bool IccRangedPositionLadyDeathwhisperAction::MaintainRangedSpacing()
{
    float const safeSpacingRadius = 3.0f;
    float const moveIncrement = 2.0f;
    float const maxMoveDistance = 5.0f;
    bool const isRanged = PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot);

    if (!isRanged)
        return false;

    GuidVector const members = AI_VALUE(GuidVector, "group members");

    float totalX = 0.0f;
    float totalY = 0.0f;
    int nearbyCount = 0;

    for (auto const& memberGuid : members)
    {
        Unit* member = botAI->GetUnit(memberGuid);
        if (!member || !member->IsAlive() || member == bot)
            continue;

        float const distance = bot->GetExactDist2d(member);
        if (distance < safeSpacingRadius)
        {
            float dx = bot->GetPositionX() - member->GetPositionX();
            float dy = bot->GetPositionY() - member->GetPositionY();

            float weight = (safeSpacingRadius - distance) / safeSpacingRadius;
            totalX += dx * weight;
            totalY += dy * weight;
            ++nearbyCount;
        }
    }

    if (nearbyCount > 0)
    {
        float magnitude = std::sqrt(totalX * totalX + totalY * totalY);
        if (magnitude > 0.001f)
        {
            totalX /= magnitude;
            totalY /= magnitude;

            float const moveDistance = std::min(moveIncrement, maxMoveDistance);

            float targetX = bot->GetPositionX() + totalX * moveDistance;
            float targetY = bot->GetPositionY() + totalY * moveDistance;
            float targetZ = bot->GetPositionZ();

            if (bot->IsWithinLOS(targetX, targetY, targetZ))
            {
                Position targetPos(targetX, targetY, targetZ);
                MoveTo(bot->GetMapId(), targetPos.GetPositionX(), targetPos.GetPositionY(), targetPos.GetPositionZ(),
                       false, false, false, true, MovementPriority::MOVEMENT_NORMAL);
            }
            else
            {
                targetX = bot->GetPositionX() + totalX * (moveDistance * 0.5f);
                targetY = bot->GetPositionY() + totalY * (moveDistance * 0.5f);
                Position targetPos(targetX, targetY, targetZ);
                MoveTo(bot->GetMapId(), targetPos.GetPositionX(), targetPos.GetPositionY(), targetPos.GetPositionZ(),
                       false, false, false, true, MovementPriority::MOVEMENT_NORMAL);
            }
        }
    }

    return false;
}

bool IccAddsLadyDeathwhisperAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lady deathwhisper");
    if (!boss)
        return false;

    if (!LdwRun(*bot, boss) || !LdwActor(*bot))
        return false;

    bool shielded = boss->HasAura(Ldw::Barrier);
    if (Ldw::Controlled(bot->GetVictim(), *boss))
        bot->AttackStop();

    if (auto* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
    {
        auto* target = ObjectAccessor::GetUnit(*bot, repeat->m_targets.GetUnitTargetGUID());
        if (Ldw::Controlled(target, *boss) || (target == boss && Ldw::Throttle(*bot, *boss)))
            bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
    }

    if (bot->GetVictim() == boss && Ldw::Throttle(*bot, *boss))
        bot->AttackStop();

    if (TryDominateControl(*botAI, *boss))
        return true;

    constexpr uint32 shadeEntryId = NPC_SHADE;

    if (PlayerbotAI::IsTank(bot))
    {
        if (IsTargetedByShade(shadeEntryId))
            return false;

        Unit* currentTarget = bot->GetVictim();
        if (!shielded)
        {
            if (IccTryTankHandoff(*botAI, *boss))
                return true;

            // Both tanks build native threat after the barrier reset. The current tank
            // stays on the boss while another tank can still collect the heroic wave.
            if (boss->GetVictim() == bot || (!IsAddsAlive() && !IsAdd(currentTarget)))
            {
                if (currentTarget != boss)
                    return Attack(boss);

                if (boss->GetVictim() == bot)
                {
                    auto const& pos = ICC_LDW_TANK_POSTION;
                    if (bot->GetExactDist2d(pos) > 5.0f && bot->IsWithinLOSInMap(boss))
                        return MoveTo(bot->GetMapId(), pos.GetPositionX(), pos.GetPositionY(), pos.GetPositionZ(),
                                      false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
                    return false;
                }
            }
        }

        bool const isAttackingAdd = currentTarget && IsAdd(currentTarget);
        if (isAttackingAdd && currentTarget->IsAlive())
        {
            if (PlayerbotAI::IsAssistTank(bot) || !IsAssistTankAlive())
            {
                constexpr float MARK_RANGE = 25.0f;
                Unit* nearAdd = FindAddNearBoss(boss, MARK_RANGE);
                UpdateRaidTargetIcon(nearAdd ? nearAdd : boss);
            }

            if (currentTarget->GetVictim() == bot)
            {
                constexpr float KITE_THRESHOLD = 25.0f;
                if (!boss->HasAura(Ldw::Barrier))
                {
                    Position const& tankPos = ICC_LDW_TANK_POSTION;
                    if (bot->GetExactDist2d(tankPos.GetPositionX(), tankPos.GetPositionY()) > KITE_THRESHOLD)
                        MoveTo(bot->GetMapId(), tankPos.GetPositionX(), tankPos.GetPositionY(), tankPos.GetPositionZ(),
                               false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
                }
                else
                {
                    constexpr float CONSOLIDATE_THRESHOLD = 5.0f;
                    if (currentTarget->GetExactDist2d(boss) > CONSOLIDATE_THRESHOLD)
                        MoveTo(bot->GetMapId(), boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ(), false,
                               false, false, true, MovementPriority::MOVEMENT_COMBAT);
                }
            }

            return false;
        }

        Unit* targetAdd = FindAndCollectAdd(boss);
        if (targetAdd)
        {
            if (PlayerbotAI::IsAssistTank(bot) || !IsAssistTankAlive())
            {
                constexpr float MARK_RANGE = 25.0f;
                Unit* nearAdd = FindAddNearBoss(boss, MARK_RANGE);
                UpdateRaidTargetIcon(nearAdd ? nearAdd : boss);
            }
        }

        if (boss->IsAlive())
        {
            {
                constexpr float MARK_RANGE = 25.0f;
                Unit* nearAdd = FindAddNearBoss(boss, MARK_RANGE);
                UpdateRaidTargetIcon(nearAdd ? nearAdd : boss);
            }

            if (!boss->HasAura(Ldw::Barrier))
            {
                bool anyTankHasAggro = false;
                if (Group* group = bot->GetGroup())
                {
                    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* member = ref->GetSource();
                        if (member && member->IsAlive() && PlayerbotAI::IsTank(member) && boss->GetVictim() == member)
                        {
                            anyTankHasAggro = true;
                            break;
                        }
                    }
                }

                if (anyTankHasAggro)
                {
                    Position const& tankPos = ICC_LDW_TANK_POSTION;
                    if (bot->GetExactDist2d(tankPos.GetPositionX(), tankPos.GetPositionY()) > 5.0f)
                        MoveTo(bot->GetMapId(), tankPos.GetPositionX(), tankPos.GetPositionY(), tankPos.GetPositionZ(),
                               false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
                }
            }
        }

        return false;
    }

    // Phase 1 mana drain: every hunter keeps its own Viper Sting up on boss.
    // Per-hunter aura tracking via caster-GUID so multiple hunters stack cleanly.
    if (bot->getClass() == CLASS_HUNTER && shielded && !boss->HasAura(SPELL_VIPER_STING, bot->GetGUID()) &&
        botAI->CanCastSpell(SPELL_VIPER_STING, boss) && botAI->CastSpell(SPELL_VIPER_STING, boss))
        return true;

    if (HandleNonTankAddEvasion())
        return false;

    if (!Ldw::AnyControlled(*bot, *boss) && ApplyNearbyAddCC())
        return true;

    if (!boss->HasAura(Ldw::Barrier) && (PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot)))
    {
        bool threatened = false;
        GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
        for (auto const& npcGuid : npcs)
        {
            Unit* unit = botAI->GetUnit(npcGuid);
            if (unit && unit->IsAlive() && unit->GetVictim() == bot && (IsAdd(unit) || unit->GetEntry() == NPC_SHADE))
            {
                threatened = true;
                break;
            }
        }

        if (!threatened)
        {
            constexpr float REGROUP_DISTANCE = 18.0f;
            Position const& tankPos = ICC_LDW_TANK_POSTION;
            if (bot->GetExactDist2d(tankPos.GetPositionX(), tankPos.GetPositionY()) > REGROUP_DISTANCE)
                MoveTo(bot->GetMapId(), tankPos.GetPositionX(), tankPos.GetPositionY(), tankPos.GetPositionZ(),
                       false, false, false, true, MovementPriority::MOVEMENT_NORMAL);
        }
    }

    if (IsAddsAlive())
        return false;

    if (boss->HasAura(Ldw::Barrier))
        return EngageBoss();

    return false;
}

Unit* IccAddsLadyDeathwhisperAction::FindAndCollectAdd(Unit* boss)
{
    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    Unit* bestAdd = nullptr;
    float bestScore = FLT_MAX;

    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (!unit || !unit->IsAlive())
            continue;

        if (!IsAdd(unit))
            continue;

        Unit* victim = unit->GetVictim();
        if (victim && victim->IsPlayer() && PlayerbotAI::IsTank(victim->ToPlayer()))
            continue;

        float distance = bot->GetExactDist(unit);
        float score = distance;
        if (victim && victim != bot)
            score += 5.0f;

        if (score < bestScore)
        {
            bestScore = score;
            bestAdd = unit;
        }
    }

    if (!bestAdd)
        return nullptr;

    float const tauntRange = 30.0f;
    float const currentDist = bot->GetExactDist(bestAdd);

    if (currentDist > tauntRange)
    {
        float moveX = bot->GetPositionX();
        float moveY = bot->GetPositionY();
        float moveZ = bot->GetPositionZ();
        float step = 5.0f;
        float dx = bestAdd->GetPositionX() - bot->GetPositionX();
        float dy = bestAdd->GetPositionY() - bot->GetPositionY();
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > 0.1f)
        {
            dx /= dist;
            dy /= dist;
            float moveDist = std::min(step, dist - (tauntRange - 5.0f));
            moveX = bot->GetPositionX() + dx * moveDist;
            moveY = bot->GetPositionY() + dy * moveDist;
        }
        MoveTo(bot->GetMapId(), moveX, moveY, moveZ, false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
        return nullptr;
    }

    bool taunted = IccCastClassTaunt(bot, botAI, bestAdd);
    if (!taunted)
    {
        if (currentDist > 5.0f)
        {
            float dx = bestAdd->GetPositionX() - bot->GetPositionX();
            float dy = bestAdd->GetPositionY() - bot->GetPositionY();
            float dist = std::sqrt(dx * dx + dy * dy);
            dx /= dist;
            dy /= dist;
            float step = std::max(0.5f, std::min(3.0f, dist - 3.0f));
            float moveX = bot->GetPositionX() + dx * step;
            float moveY = bot->GetPositionY() + dy * step;
            MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false, false, true,
                   MovementPriority::MOVEMENT_COMBAT);
            return nullptr;
        }
    }

    if (boss && boss->HasAura(Ldw::Barrier))
    {
        constexpr float CONSOLIDATE_THRESHOLD = 5.0f;
        if (bestAdd->GetExactDist2d(boss) > CONSOLIDATE_THRESHOLD)
            MoveTo(bot->GetMapId(), boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ(),
                   false, false, false, true, MovementPriority::MOVEMENT_COMBAT);
    }

    return bestAdd;
}

bool IccAddsLadyDeathwhisperAction::HandleNonTankAddEvasion()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lady deathwhisper");
    if (!boss)
        return false;

    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    bool targetedByAdd = false;
    bool allowControl = false;
    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (!unit || !unit->IsAlive() || unit->GetVictim() != bot || !IsAdd(unit))
            continue;

        // Reserve control for Dominate even when a cultist attacks the caster directly.
        if (!targetedByAdd)
            allowControl = !Ldw::AnyControlled(*bot, *boss);
        targetedByAdd = true;
        if (allowControl && ApplyCCToAdd(unit))
            allowControl = false;
    }

    if (!targetedByAdd)
        return false;

    if (boss->HasAura(Ldw::Barrier))
    {
        Unit* closestAdd = nullptr;
        float closestDist = FLT_MAX;
        GuidVector const npcs2 = AI_VALUE(GuidVector, "nearest hostile npcs");
        for (auto const& npcGuid : npcs2)
        {
            Unit* unit = botAI->GetUnit(npcGuid);
            if (!unit || !unit->IsAlive() || unit->GetVictim() != bot || !IsAdd(unit))
                continue;

            float d = bot->GetExactDist2d(unit);
            if (d < closestDist)
            {
                closestDist = d;
                closestAdd = unit;
            }
        }

        if (!closestAdd)
            return false;

        constexpr float KEEP_DISTANCE = 10.0f;
        if (closestDist >= KEEP_DISTANCE)
            return false;

        float dx = bot->GetPositionX() - closestAdd->GetPositionX();
        float dy = bot->GetPositionY() - closestAdd->GetPositionY();
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.001f)
            return false;

        dx /= len;
        dy /= len;
        float moveX = bot->GetPositionX() + dx * (KEEP_DISTANCE - closestDist + 2.0f);
        float moveY = bot->GetPositionY() + dy * (KEEP_DISTANCE - closestDist + 2.0f);
        return MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false, false, false,
                      MovementPriority::MOVEMENT_COMBAT);
    }
    else
    {
        constexpr float ARRIVAL_THRESHOLD = 5.0f;
        if (bot->GetExactDist2d(boss) <= ARRIVAL_THRESHOLD)
            return false;

        return MoveTo(bot->GetMapId(), boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ(), false, false,
                      false, false, MovementPriority::MOVEMENT_COMBAT);
    }
}

bool IccAddsLadyDeathwhisperAction::ApplyNearbyAddCC()
{
    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    constexpr float CC_RANGE = 10.0f;

    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (!unit || !unit->IsAlive())
            continue;

        if (!IsAdd(unit))
            continue;

        if (bot->GetDistance(unit) <= CC_RANGE && ApplyCCToAdd(unit))
            return true;
    }

    return false;
}

bool IccAddsLadyDeathwhisperAction::ApplyCCToAdd(Unit* add) { return IccTryClassCC(bot, botAI, add).value_or(false); }

bool IccAddsLadyDeathwhisperAction::IsAddsAlive()
{
    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (unit && unit->IsAlive() && IsAdd(unit))
            return true;
    }

    return false;
}

bool IccAddsLadyDeathwhisperAction::EngageBoss()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lady deathwhisper");
    if (!boss || !boss->IsAlive())
        return false;

    bool const isMelee = PlayerbotAI::IsMelee(bot);
    bool const isRanged = PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot);

    if (isMelee)
    {
        float dist = bot->GetDistance(boss);
        if (dist > 25.0f)
        {
            float dx = boss->GetPositionX() - bot->GetPositionX();
            float dy = boss->GetPositionY() - bot->GetPositionY();
            float len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.1f)
            {
                dx /= len;
                dy /= len;
                float step = std::min(3.0f, len);
                float moveX = bot->GetPositionX() + dx * step;
                float moveY = bot->GetPositionY() + dy * step;
                MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false, false, true,
                       MovementPriority::MOVEMENT_COMBAT);
                return false;
            }
        }
    }

    if (isRanged)
    {
        Position const rangedPos = ICC_LDW_RANGED_POSITION;
        float const distToPos = bot->GetDistance2d(rangedPos.GetPositionX(), rangedPos.GetPositionY());
        if (distToPos > 30.0f)
        {
            MoveTo(bot->GetMapId(), rangedPos.GetPositionX(), rangedPos.GetPositionY(), rangedPos.GetPositionZ(), false,
                   false, false, true, MovementPriority::MOVEMENT_COMBAT);
            return false;
        }
    }

    return false;
}

Unit* IccAddsLadyDeathwhisperAction::FindAddNearBoss(Unit* boss, float maxDist)
{
    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    Unit* best = nullptr;
    float bestDist = maxDist;

    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (!unit || !unit->IsAlive() || !IsAdd(unit))
            continue;

        float dist = unit->GetExactDist2d(boss);
        if (dist < bestDist)
        {
            bestDist = dist;
            best = unit;
        }
    }

    return best;
}

bool IccAddsLadyDeathwhisperAction::IsAdd(Unit* unit)
{
    if (!unit)
        return false;

    uint32 entry = unit->GetEntry();
    return std::find(addEntriesLady.begin(), addEntriesLady.end(), entry) != addEntriesLady.end();
}

bool IccAddsLadyDeathwhisperAction::IsAssistTankAlive()
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->IsAlive() || member == bot)
            continue;

        if (PlayerbotAI::IsTank(member) && !PlayerbotAI::IsMainTank(member))
            return true;
    }

    return false;
}

bool IccAddsLadyDeathwhisperAction::IsTargetedByShade(uint32 shadeEntry)
{
    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    for (auto const& npcGuid : npcs)
    {
        Unit* unit = botAI->GetUnit(npcGuid);
        if (unit && unit->GetEntry() == shadeEntry && unit->GetVictim() == bot)
            return true;
    }

    return false;
}

bool IccAddsLadyDeathwhisperAction::HandleAddTargeting(Unit* boss)
{
    GuidVector const targets = AI_VALUE(GuidVector, "possible targets no los");

    Unit* priorityTarget = nullptr;
    bool hasValidAdds = false;

    for (auto const& entry : addEntriesLady)
    {
        for (auto const& guid : targets)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (unit && unit->IsAlive() && unit->GetEntry() == entry)
            {
                priorityTarget = unit;
                hasValidAdds = true;
                break;
            }
        }

        if (priorityTarget)
            break;
    }

    if (!hasValidAdds && boss->IsAlive())
        priorityTarget = boss;

    if (priorityTarget)
        UpdateRaidTargetIcon(priorityTarget);

    return false;
}

bool IccAddsLadyDeathwhisperAction::UpdateRaidTargetIcon(Unit* target)
{
    static constexpr uint8 SKULL_ICON_INDEX = RtiTargetValue::skullIndex;

    if (!target || !target->IsAlive())
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (auto const& slot : group->GetMemberSlots())
    {
        auto* member = ObjectAccessor::GetPlayer(*bot, slot.guid);
        if (!member || !member->GetSession() || member->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            return false;
    }

    ObjectGuid currentSkull = group->GetTargetIcon(SKULL_ICON_INDEX);
    Unit* currentSkullUnit = botAI->GetUnit(currentSkull);

    bool const currentIsAdd = currentSkullUnit && currentSkullUnit->IsAlive() && IsAdd(currentSkullUnit);
    bool const targetIsAdd = IsAdd(target);

    bool const shouldUpdate = !currentSkullUnit || !currentSkullUnit->IsAlive() || (targetIsAdd && !currentIsAdd);

    if (shouldUpdate)
        EncounterHelpers::SetBotEncounterIcon(bot, group, SKULL_ICON_INDEX, target->GetGUID());

    return false;
}

bool IccShadeLadyDeathwhisperAction::Execute(Event /*event*/)
{
    float const SAFE_DISTANCE = Ldw::ShadeRange(bot->GetMap()->IsHeroic(), bot->GetMap()->Is25ManRaid());

    GuidVector const npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    float fleeX = 0.0f;
    float fleeY = 0.0f;
    float closestDist = SAFE_DISTANCE;
    int shadeCount = 0;

    for (auto const& npcGuid : npcs)
    {
        Unit* shade = botAI->GetUnit(npcGuid);

        if (!Ldw::ShadeThreat(*bot, shade))
            continue;

        float const currentDistance = bot->GetDistance2d(shade);
        float dx = bot->GetPositionX() - shade->GetPositionX();
        float dy = bot->GetPositionY() - shade->GetPositionY();
        float dist = std::sqrt(dx * dx + dy * dy);

        if (dist < 0.001f)
        {
            dx = std::cos(bot->GetOrientation());
            dy = std::sin(bot->GetOrientation());
            dist = 1.0f;
        }

        float weight = (SAFE_DISTANCE - currentDistance) / dist;
        fleeX += dx * weight;
        fleeY += dy * weight;

        if (currentDistance < closestDist)
            closestDist = currentDistance;

        shadeCount++;
    }

    if (shadeCount == 0)
        return false;

    float fleeDist = std::sqrt(fleeX * fleeX + fleeY * fleeY);
    if (fleeDist < 0.001f)
        return false;

    fleeX /= fleeDist;
    fleeY /= fleeDist;

    float moveDistance = SAFE_DISTANCE - closestDist + 2.0f;
    float targetX = bot->GetPositionX() + fleeX * moveDistance;
    float targetY = bot->GetPositionY() + fleeY * moveDistance;
    float targetZ = bot->GetPositionZ();

    if (!bot->IsWithinLOS(targetX, targetY, targetZ))
    {
        moveDistance *= 0.5f;
        targetX = bot->GetPositionX() + fleeX * moveDistance;
        targetY = bot->GetPositionY() + fleeY * moveDistance;
    }

    bot->UpdateAllowedPositionZ(targetX, targetY, targetZ);
    if (std::abs(targetZ - bot->GetPositionZ()) > 4.0f || !bot->IsWithinLOS(targetX, targetY, targetZ))
        return false;

    return MoveTo(bot->GetMapId(), targetX, targetY, targetZ, false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT);
}

// icecrown_citadel.cpp spell_frost_giant_death_plague. 72865 triggers 72864 at
// 15 seconds. Its eight yard search kills an isolated carrier and infects all
// susceptible neighbors. Never remove the plague or create immunity.
bool IccRottingFrostGiantTankPositionAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "rotting frost giant");
    if (!boss || (boss->GetEntry() != 38490 && boss->GetEntry() != 38494) || !boss->IsInCombat() || !bot->GetGroup() ||
        !LdwActor(*bot) || bot->IsRooted() || bot->IsFalling() || bot->GetMapId() != 631)
        return false;

    std::vector<Player*> members;
    std::vector<Player*> carriers;
    for (auto const& slot : bot->GetGroup()->GetMemberSlots())
    {
        auto* member = ObjectAccessor::GetPlayer(*bot, slot.guid);
        if (!member || !member->IsInWorld() || !member->IsAlive() || member->IsBeingTeleported() ||
            !member->InSamePhase(bot) || member->GetGroup() != bot->GetGroup() || member->GetVehicle() ||
            member->GetExactDist2d(boss) > 100.0f || std::abs(member->GetPositionZ() - boss->GetPositionZ()) > 6.0f)
            continue;

        members.push_back(member);
        if (member->HasAura(SPELL_DEATH_PLAGUE))
            carriers.push_back(member);
    }
    if (carriers.empty())
        return false;

    auto time = [](Player* p) { return p->GetAura(SPELL_DEATH_PLAGUE)->GetDuration(); };
    std::sort(carriers.begin(), carriers.end(), [&](Player* a, Player* b)
              { return std::tuple{time(a), a->GetGUID()} < std::tuple{time(b), b->GetGUID()}; });

    std::set<ObjectGuid> reserved;
    for (auto* carrier : carriers)
    {
        auto remaining = time(carrier);
        if (remaining <= 0)
            continue;

        auto protectedUntilTick = [&](Player* player)
        {
            auto* recent = player->GetAura(72884);
            return recent && recent->GetDuration() > remaining;
        };
        // Any actual neighbor counts. Do not recruit another player if a human
        // or a tank has already taken the spot and cannot be directed by this AI.
        if (std::any_of(members.begin(), members.end(),
                        [&](Player* player)
                        {
                            return player != carrier && !player->HasAura(SPELL_DEATH_PLAGUE) &&
                                   carrier->GetExactDist(player) <= 7.0f &&
                                   (!LdwActor(*player) || PlayerbotAI::IsTank(player) || protectedUntilTick(player));
                        }))
            continue;

        Player* chosen = nullptr;
        std::tuple<int, bool, float, ObjectGuid> best;
        for (auto* member : members)
        {
            float distance = carrier->GetExactDist(member);
            if (member == carrier || reserved.contains(member->GetGUID()) || distance > 36.0f ||
                PlayerbotAI::IsTank(member) || member == boss->GetVictim() || member->IsRooted() ||
                member->IsFalling() || member->HasUnitState(UNIT_STATE_LOST_CONTROL) ||
                !member->IsWithinLOSInMap(carrier))
                continue;

            int rank = Ldw::PlagueRank(member->HasAura(SPELL_DEATH_PLAGUE), protectedUntilTick(member),
                                       LdwActor(*member), member->GetHealth() > 12000 && !member->HealthBelowPct(65));
            auto score = std::tuple{rank, PlayerbotAI::IsHeal(member), distance, member->GetGUID()};
            if (rank < 2 && (!chosen || score < best))
            {
                best = score;
                chosen = member;
            }
        }

        if (!chosen)
            continue;

        reserved.insert(chosen->GetGUID());
        if (bot == chosen && bot->GetExactDist(carrier) > 5.0f)
            return MoveTo(bot->GetMapId(), carrier->GetPositionX(), carrier->GetPositionY(), carrier->GetPositionZ(),
                          false, false, false, false, MovementPriority::MOVEMENT_COMBAT);
    }

    // Only the assigned partner should be exposed. A healthy bot already in
    // contact stays until the replacement arrives, even if ranked lower.
    if (reserved.contains(bot->GetGUID()) || PlayerbotAI::IsTank(bot) || bot->HasAura(SPELL_DEATH_PLAGUE) ||
        boss->GetVictim() == bot)
        return false;

    for (auto* carrier : carriers)
    {
        if (bot->GetExactDist(carrier) >= 10.0f)
            continue;

        auto* recent = bot->GetAura(72884);
        if (recent && recent->GetDuration() > time(carrier))
            continue;

        bool covered = std::any_of(members.begin(), members.end(),
                                   [&](Player* member)
                                   {
                                       if (member == bot || member == carrier || member->HasAura(SPELL_DEATH_PLAGUE) ||
                                           carrier->GetExactDist(member) >= 7.0f)
                                           return false;
                                       auto* immune = member->GetAura(72884);
                                       return reserved.contains(member->GetGUID()) || !LdwActor(*member) ||
                                              PlayerbotAI::IsTank(member) ||
                                              (immune && immune->GetDuration() > time(carrier));
                                   });
        if (!covered)
            continue;

        float start = carrier->GetAngle(bot);
        for (int i = 0; i < 12; ++i)
        {
            float angle = start + float((i % 2 ? -1 : 1) * ((i + 1) / 2) * M_PI / 6.0);
            float x = carrier->GetPositionX() + 11.0f * std::cos(angle);
            float y = carrier->GetPositionY() + 11.0f * std::sin(angle);
            float z = bot->GetPositionZ();
            bot->UpdateAllowedPositionZ(x, y, z);
            if (std::abs(z - bot->GetPositionZ()) > 3.0f || !bot->IsWithinLOS(x, y, z) ||
                std::any_of(carriers.begin(), carriers.end(),
                            [&](Player* other) { return other->GetExactDist2d(x, y) < 10.0f; }))
                continue;

            return MoveTo(bot->GetMapId(), x, y, z, false, false, false, false, MovementPriority::MOVEMENT_COMBAT);
        }
    }
    return false;
}

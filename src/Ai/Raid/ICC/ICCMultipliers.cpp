/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ICCMultipliers.h"

#include <algorithm>
#include <iterator>

#include "AttackAction.h"
#include "ChooseTargetActions.h"
#include "DKActions.h"
#include "DruidActions.h"
#include "DruidBearActions.h"
#include "FollowActions.h"
#include "GenericSpellActions.h"
#include "HunterActions.h"
#include "ICCActions.h"
#include "ICCEncounterContext.h"
#include "ICCScripts.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccDeathwhisperPolicy.h"
#include "IccLichKingMechanics.h"
#include "IccLichKingNativePolicy.h"
#include "IccLichKingPolicy.h"
#include "IccPutricideNativePolicy.h"
#include "IccReaperWindow.h"
#include "IccRotfacePolicy.h"
#include "IccTankHandoff.h"
#include "MageActions.h"
#include "MovementActions.h"
#include "PaladinActions.h"
#include "PetsAction.h"
#include "PlayerbotAI.h"
#include "PriestActions.h"
#include "ReachTargetActions.h"
#include "RogueActions.h"
#include "ShamanActions.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Timer.h"
#include "UseMeetingStoneAction.h"
#include "WarriorActions.h"

// Lady Deathwhisper
float IccLadyDeathwhisperMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "lady deathwhisper");
    if (!boss)
        return 1.0f;

    namespace Ldw = IccDeathwhisperPolicy;
    if (Ldw::Controlled(bot, *boss))
        return 0.0f;

    if (dynamic_cast<AttackAction*>(action) && !dynamic_cast<IccAddsLadyDeathwhisperAction*>(action) &&
        action->GetTarget() == boss && Ldw::Throttle(*bot, *boss))
        return 0.0f;

    if (dynamic_cast<FleeAction*>(action) || dynamic_cast<CastBlinkBackAction*>(action) ||
        dynamic_cast<FollowAction*>(action) || dynamic_cast<CombatFormationMoveAction*>(action))
        return 0.0f;

    if ((dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)) &&
        action->GetTarget() == boss &&
        (IccProtectCurrentTank(*bot, *boss) || (!boss->HasAura(Ldw::Barrier) && boss->GetMap()->IsHeroic())))
        return 0.0f;

    if (auto* spell = dynamic_cast<CastSpellAction*>(action))
    {
        auto* target = spell->GetTarget();
        if (Ldw::Controlled(target, *boss))
            return 0.0f;

        if (target == boss && Ldw::Throttle(*bot, *boss))
        {
            auto* info = sSpellMgr->GetSpellInfo(AI_VALUE2(uint32, "spell id", spell->getSpell()));
            if (info && !info->IsPositive() && !info->HasEffect(SPELL_EFFECT_INTERRUPT_CAST))
                return 0.0f;
        }
    }

    if ((dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastHurricaneAction*>(action) ||
         dynamic_cast<CastVolleyAction*>(action) || dynamic_cast<CastBlizzardAction*>(action) ||
         dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<FanOfKnivesAction*>(action) ||
         dynamic_cast<CastWhirlwindAction*>(action) || dynamic_cast<CastMindSearAction*>(action) ||
         dynamic_cast<CastConsecrationAction*>(action) || dynamic_cast<CastMagmaTotemAction*>(action)) &&
        Ldw::AnyControlled(*bot, *boss))
        return 0.0f;

    static constexpr uint32 VENGEFUL_SHADE_ID = NPC_SHADE;

    // Get the nearest hostile NPCs
    const GuidVector npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    // Allow the IccShadeLadyDeathwhisperAction to run
    if (dynamic_cast<IccShadeLadyDeathwhisperAction*>(action))
        return 1.0f;

    for (auto const& npcGuid : npcs)
    {
        Unit* shade = botAI->GetUnit(npcGuid);

        if (!shade || shade->GetEntry() != VENGEFUL_SHADE_ID)
            continue;

        if (!shade->GetVictim() || shade->GetVictim()->GetGUID() != bot->GetGUID())
            continue;

        if (shade->IsAlive() && shade->InSamePhase(bot) &&
            bot->GetDistance2d(shade) < Ldw::ShadeRange(bot->GetMap()->IsHeroic(), bot->GetMap()->Is25ManRaid()))
            return 0.0f;
    }

    return 1.0f;
}

// dbs
float IccAddsDbsMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "deathbringer saurfang");
    if (!boss)
        return 1.0f;

    if (dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastHurricaneAction*>(action) ||
        dynamic_cast<CastVolleyAction*>(action) || dynamic_cast<CastBlizzardAction*>(action) ||
        dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<FanOfKnivesAction*>(action) ||
        dynamic_cast<CastWhirlwindAction*>(action) || dynamic_cast<CastMindSearAction*>(action) ||
        dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action) ||
        dynamic_cast<FleeAction*>(action) || dynamic_cast<CastArmyOfTheDeadAction*>(action))
        return 0.0f;

    if (PlayerbotAI::IsRanged(bot))
        if (dynamic_cast<ReachSpellAction*>(action))
            return 0.0f;

    // Keep defensive, positioning and threat actions available until the native victim changes.
    if (PlayerbotAI::IsTank(bot) && IccProtectCurrentTank(*bot, *boss) &&
        (dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)))
        return 0.0f;

    return 1.0f;
}

// Gunship
float IccGunshipMultiplier::GetValue(Action* action)
{
    IccGunshipState const state = AI_VALUE(IccGunshipState, "icc gunship state");
    if (dynamic_cast<IccGunshipRocketPackSetupAction*>(action))
        return state.Prepare ? 1.0f : 0.0f;

    if (!state.InProgress)
        return 1.0f;

    if (!state.Equipped)
        return dynamic_cast<IccGunshipRocketJumpAction*>(action) || dynamic_cast<IccGunshipEnterCannonAction*>(action)
                   ? 0.0f
                   : 1.0f;

    Unit* muradin = bot->FindNearestCreature(NPC_MURADIN_BRONZEBEARD, 200.0f);

    if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action))
        return 0.0f;

    // Main tank is locked to captain via IccGunshipRocketJumpAction — block RTI targeting
    if (PlayerbotAI::IsMainTank(bot) && dynamic_cast<AttackRtiTargetAction*>(action))
        return 0.0f;

    // Bot in transit between ships: lock to rocket-jump action only so combat/movement
    // actions don't interfere with jump packet timing.
    bool const isHordeSide = muradin && muradin->IsAlive() && muradin->IsHostileTo(bot);
    //@TODO use isAllySide or remove.
    //bool const isAllySide = saurfang && saurfang->IsAlive() && saurfang->IsHostileTo(bot);
    Position const friendlyPoint = isHordeSide ? ICC_GUNSHIP_ROCKET_JUMP_HORDE_FRIENDLY_POINT
                                               : ICC_GUNSHIP_ROCKET_JUMP_ALLY_FRIENDLY_POINT;
    Position const middlePoint = isHordeSide ? ICC_GUNSHIP_ROCKET_JUMP_HORDE_MIDDLE_POINT
                                             : ICC_GUNSHIP_ROCKET_JUMP_ALLY_MIDDLE_POINT;
    Position const attackPos = isHordeSide ? ICC_GUNSHIP_ROCKET_JUMP_HORDE
                                           : ICC_GUNSHIP_ROCKET_JUMP_ALLY;
    static constexpr float JUMP_GATE = 30.0f;
    bool const nearFriendly = bot->GetExactDist2d(friendlyPoint) <= JUMP_GATE;
    bool const nearMiddle = bot->GetExactDist2d(middlePoint) <= JUMP_GATE;
    bool const nearAttack = bot->GetExactDist2d(attackPos) <= JUMP_GATE;
    if (!nearFriendly && !nearMiddle && !nearAttack)
    {
        if (!dynamic_cast<IccGunshipRocketJumpAction*>(action))
            return 0.0f;
    }

    return 1.0f;
}

// Dogs
float IccDogsMultiplier::GetValue(Action* action)
{
    if (!AI_VALUE2(Unit*, "find target", "stinky") && !AI_VALUE2(Unit*, "find target", "precious"))
        return 1.0f;

    if (PlayerbotAI::IsTank(bot))
    {
        Aura* aura = botAI->GetAura("mortal wound", bot, false, true);
        if (aura && aura->GetStackAmount() >= 8)
        {
            if (dynamic_cast<MovementAction*>(action))
                return 1.0f;

            if (dynamic_cast<CastTauntAction*>(action) ||
                dynamic_cast<CastDarkCommandAction*>(action) ||
                dynamic_cast<CastHandOfReckoningAction*>(action) ||
                dynamic_cast<CastGrowlAction*>(action))
                return 0.0f;

            return 0.0f;
        }
    }

    if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action))
        return 0.0f;

    return 1.0f;
}

// Festergut
float IccFestergutMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "festergut");
    if (!boss)
        return 1.0f;

    if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action))
        return 0.0f;

    if (dynamic_cast<FleeAction*>(action))
        return 0.0f;

    if (dynamic_cast<CastDisengageAction*>(action) || dynamic_cast<CastBlinkBackAction*>(action))
        return 0.0f;

    // Keep defensive, positioning and threat actions available until the native victim changes.
    if (PlayerbotAI::IsTank(bot) && IccProtectCurrentTank(*bot, *boss) &&
        (dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)))
        return 0.0f;

    if (dynamic_cast<IccFestergutSporeAction*>(action))
        return 1.0f;

    if (bot->HasAura(SPELL_GAS_SPORE))
    {
        if (dynamic_cast<MovementAction*>(action) || dynamic_cast<FleeAction*>(action) ||
            dynamic_cast<ReachSpellAction*>(action))
            return 0.0f;
    }

    // Hold position during the 8s malleable goo wait window so the bot can
    // keep DPS/heal rotations running without drifting back into the impact.
    // Avoid action itself is whitelisted (may still need to dodge new goos).
    {
        auto const& waitMap = IcecrownHelpers::IccState(bot->GetMap()->GetInstanceId()).festergutGooWaitUntil;
        auto it = waitMap.find(bot->GetGUID());
        if (it != waitMap.end() && getMSTime() < it->second)
        {
            if (dynamic_cast<IccFestergutAvoidMalleableGooAction*>(action))
                return 1.0f;

            if (dynamic_cast<MovementAction*>(action))
                return 0.0f;
        }
    }

    return 1.0f;
}

// Rotface
float IccRotfaceMultiplier::GetValue(Action* action)
{
    Unit* boss1 = AI_VALUE2(Unit*, "find target", "rotface");
    if (!boss1 || !boss1->IsAlive() || !boss1->IsInCombat())
        return 1.0f;
    if (dynamic_cast<IccRotfaceMoveAwayFromExplosionAction*>(action) ||
        dynamic_cast<IccRotfaceAvoidVileGasAction*>(action))
        return 1.0f;
    if (IccRotfaceAvoidVileGasAction::Targeted(*bot) &&
        (dynamic_cast<MovementAction*>(action) || dynamic_cast<IccRotfaceGroupPositionAction*>(action)))
        return 0.0f;

    if (PlayerbotAI::IsTank(bot) && dynamic_cast<TankAssistAction*>(action))
        return 0.0f;

    if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<AvoidAoeAction*>(action))
        return 0.0f;

    if (dynamic_cast<FleeAction*>(action) && !(bot->getClass() == CLASS_HUNTER))
        return 0.0f;

    if (dynamic_cast<CastBlinkBackAction*>(action) || dynamic_cast<CastArmyOfTheDeadAction*>(action))
        return 0.0f;

    if (PlayerbotAI::IsAssistTank(bot) &&
        (dynamic_cast<AttackRtiTargetAction*>(action) || dynamic_cast<TankAssistAction*>(action) ||
         dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)))
        return 0.0f;

    // Do not start a new automated periodic cleanse that can hit a carrier.
    // Already deployed totems and human casts remain entirely native.
    if (dynamic_cast<CastCleansingTotemAction*>(action))
    {
        auto const& intent = botAI->GetSupportState().Intent();
        if (!intent || intent->Origin == PlayerbotPve::ExecutionOrigin::Automatic)
            if (auto* group = bot->GetGroup())
                for (auto* ref = group->GetFirstMember(); ref; ref = ref->next())
                    if (auto* member = ref->GetSource();
                        member && member->IsInWorld() && member->GetMap() == bot->GetMap() &&
                        member->InSamePhase(bot) && member->IsWithinDistInMap(bot, 30) &&
                        member->HasAura(sSpellMgr->GetSpellIdForDifficulty(69674, boss1), boss1->GetGUID()))
                        return 0.0f;
    }

    // Only reserve a routine disease cure on this boss's carrier. Explicit
    // orders and unrelated cures keep the normal action and spell authority.
    if (dynamic_cast<CurePartyMemberAction*>(action) || dynamic_cast<CastCureSpellAction*>(action))
    {
        auto const& intent = botAI->GetSupportState().Intent();
        bool manual = intent && intent->Origin != PlayerbotPve::ExecutionOrigin::Automatic;
        auto* target = action->GetTarget();
        bool infected = target && target->HasAura(sSpellMgr->GetSpellIdForDifficulty(69674, boss1), boss1->GetGUID());
        if (IccRotfacePolicy::ReserveInfection(action->GetSupportSpellId(), infected, manual))
            return 0.0f;
    }

    return 1.0f;
}

// pp
float IccAddsPutricideMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "professor putricide");
    if (!boss)
        return 1.0f;
    Unit* boss1 = AI_VALUE2(Unit*, "find target", "rotface");
    if (boss1)
        return 1.0f;
    Unit* boss2 = AI_VALUE2(Unit*, "find target", "festergut");
    if (boss2)
        return 1.0f;

    if (Unit* vehBase = bot->GetVehicleBase())
    {
        uint32 e = vehBase->GetEntry();
        if (e == NPC_MUTATED_ABOMINATION_10 || e == NPC_MUTATED_ABOMINATION_25)
        {
            if (dynamic_cast<IccPutricideAbominationAction*>(action))
                return 1.0f;
            return 0.0f;
        }
    }

    namespace Pp = IccPutricideNativePolicy;
    bool hasGaseousBloat = bot->HasAura(sSpellMgr->GetSpellIdForDifficulty(Pp::Bloat, boss));
    bool hasUnboundPlague = bot->HasAura(sSpellMgr->GetSpellIdForDifficulty(Pp::Plague, boss), boss->GetGUID());

    if (auto* current = bot->GetVictim();
        current && current->IsAlive() &&
        Pp::CanFocus(current->GetEntry(), bot->HasAura(Pp::OozeVariable), bot->HasAura(Pp::GasVariable)) &&
        (dynamic_cast<AttackRtiTargetAction*>(action) || dynamic_cast<DpsAssistAction*>(action) ||
         dynamic_cast<TankAssistAction*>(action)))
        return 0.0f;

    if (PlayerbotAI::IsTank(bot) &&
        bot->GetMotionMaster()->GetCurrentMovementGeneratorType() == FOLLOW_MOTION_TYPE)
    {
        if (dynamic_cast<FollowAction*>(action) ||
            dynamic_cast<IccPutricideAvoidMalleableGooAction*>(action))
            return 1.0f;
        return 0.0f;
    }

    if (!(bot->getClass() == CLASS_HUNTER) && dynamic_cast<FleeAction*>(action))
        return 0.0f;

    if (dynamic_cast<CombatFormationMoveAction*>(action))
        return 0.0f;

    if (dynamic_cast<CastDisengageAction*>(action))
        return 0.0f;

    if (dynamic_cast<CastBlinkBackAction*>(action))
        return 0.0f;

    if (PlayerbotAI::IsTank(bot))
    {
        auto GetPlagueStacks = [&](Unit* unit) -> uint32
        {
            if (!unit)
                return 0;
            Aura* a = botAI->GetAura("mutated plague", unit, false, true);
            return a ? a->GetStackAmount() : 0;
        };

        uint32 const myStacks = GetPlagueStacks(bot);

        // Another tank has fewer stacks — they should be tanking instead of us.
        // Block generic taunts (so we don't fight for aggro), keep movement, and
        // cancel the rest of the rotation (IccPutricideMutatedPlagueAction owns
        // the AttackStop/taunt handoff).
        bool anotherTankHasFewer = false;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
            {
                Player* member = itr->GetSource();
                if (!member || member == bot || !member->IsAlive() || !member->IsInWorld())
                    continue;
                if (!PlayerbotAI::IsTank(member))
                    continue;

                if (GetPlagueStacks(member) < myStacks)
                {
                    anotherTankHasFewer = true;
                    break;
                }
            }
        }

        if (anotherTankHasFewer)
        {
            if (dynamic_cast<CastTauntAction*>(action) ||
                dynamic_cast<CastDarkCommandAction*>(action) ||
                dynamic_cast<CastHandOfReckoningAction*>(action) ||
                dynamic_cast<CastGrowlAction*>(action))
                return 0.0f;

            if (dynamic_cast<MovementAction*>(action))
                return 1.0f;

            if (dynamic_cast<IccPutricideMutatedPlagueAction*>(action))
                return 1.0f;

            return 0.0f;
        }
    }

    if (hasGaseousBloat)
    {
        if (dynamic_cast<IccPutricideGasCloudAction*>(action))
            return 1.0f;

        if (dynamic_cast<IccPutricideGrowingOozePuddleAction*>(action))
            return 1.0f;

        if (PlayerbotAI::IsHeal(bot))
            return 1.0f;
        else
            return 0.0f; // Cancel all other actions when we need to handle Gaseous Bloat
    }

    if (hasUnboundPlague)
    {
        if (dynamic_cast<IccPutricideAvoidMalleableGooAction*>(action) ||
            dynamic_cast<IccPutricideGrowingOozePuddleAction*>(action))
            return 1.0f;

        if (dynamic_cast<MovementAction*>(action) || dynamic_cast<IccPutricideVolatileOozeAction*>(action) ||
            dynamic_cast<IccPutricideGasCloudAction*>(action))
            return 0.0f;
    }

    return 1.0f;
}

// bpc
float IccBpcAssistMultiplier::GetValue(Action* action)
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    if (!state.Group)
        return 1.0f;

    // The encounter actions issue their own targeted native taunts. Generic taunts,
    // including Righteous Defense, must not undo those independent assignments.
    if (state.TankDuty() && !botAI->GetMaster() &&
        (dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action) ||
         dynamic_cast<CastRighteousDefenseAction*>(action)))
        return 0.0f;

    // Keep the MT's native multi-target threat tools only when actually covering both princes.
    if (!state.MainTank || !state.Group->TaldaramTank.IsEmpty() || state.NucleusNearMainTank)
        if (auto* spell = dynamic_cast<CastSpellAction*>(action))
            if (SpellInfo const* info = sSpellMgr->GetSpellInfo(AI_VALUE2(uint32, "spell id", spell->getSpell()));
                info && !info->IsPositive())
                if (info->IsAffectingArea() ||
                    std::any_of(std::begin(info->Effects), std::end(info->Effects),
                                [](SpellEffectInfo const& effect) { return effect.ChainTarget > 1; }))
                    return 0.0f;

    using IccBpcPolicy::ActionKind;
    ActionKind kind = ActionKind::Other;
    if (dynamic_cast<AvoidAoeAction*>(action) || dynamic_cast<IccBpcEmpoweredVortexAction*>(action))
        kind = ActionKind::Survival;
    else if (dynamic_cast<IccBpcKelesethTankAction*>(action) || dynamic_cast<IccBpcMainTankAction*>(action) ||
             dynamic_cast<IccBpcKineticBombAction*>(action) || dynamic_cast<IccBpcBallOfFlameAction*>(action))
        kind = ActionKind::Mechanic;
    else if (dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastHurricaneAction*>(action) ||
             dynamic_cast<CastVolleyAction*>(action) || dynamic_cast<CastBlizzardAction*>(action) ||
             dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<FanOfKnivesAction*>(action) ||
             dynamic_cast<CastWhirlwindAction*>(action) || dynamic_cast<CastMindSearAction*>(action) ||
             dynamic_cast<CastMagmaTotemAction*>(action) || dynamic_cast<CastFlamestrikeAction*>(action) ||
             dynamic_cast<CastExplosiveTrapAction*>(action) || dynamic_cast<CastExplosiveShotBaseAction*>(action) ||
             dynamic_cast<CastArmyOfTheDeadAction*>(action) ||
             (state.KelesethTank &&
              (dynamic_cast<CastConsecrationAction*>(action) || dynamic_cast<CastHammerOfTheRighteousAction*>(action) ||
               dynamic_cast<CastSwipeBearAction*>(action) || dynamic_cast<CastHeartStrikeAction*>(action))))
        kind = ActionKind::OffensiveAoe;
    else if (dynamic_cast<DpsAssistAction*>(action) || dynamic_cast<TankAssistAction*>(action) ||
             dynamic_cast<AttackRtiTargetAction*>(action))
        kind = ActionKind::TargetSwitch;
    else if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action))
        kind = ActionKind::Formation;
    else if (dynamic_cast<ReachTargetAction*>(action))
        kind = ActionKind::Chase;

    Unit* victim = bot->GetVictim();
    bool const meleeTag =
        state.KelesethTank && victim && victim->GetEntry() == NPC_DARK_NUCLEUS && victim->GetVictim() != bot;
    Spell* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
    Unit* repeatTarget = repeat ? botAI->GetUnit(repeat->m_targets.GetUnitTargetGUID()) : nullptr;
    bool const rangedTag = state.KelesethTank && repeatTarget && repeatTarget->GetEntry() == NPC_DARK_NUCLEUS &&
                           repeatTarget->GetVictim() != bot;
    bool const pendingTag = meleeTag || rangedTag;
    // Mechanic actions supply direct hits. Keep normal offensive rotations from replacing the pending attack;
    // self/party heals, dispels and defensive spells retain their ordinary priorities.
    if (!state.Bomb.IsEmpty() || pendingTag)
        if (auto* spell = dynamic_cast<CastSpellAction*>(action))
            if (Unit* target = spell->GetTarget(); target && bot->IsHostileTo(target))
                return 0.0f;

    if (pendingTag && dynamic_cast<MeleeAction*>(action))
        return 0.0f;

    bool const avoidDanger = state.AvoidVortex || state.Spread || state.FlameTarget || pendingTag;
    Aura* prison = botAI->GetAura("Shadow Prison", bot, false, true);
    if (prison && prison->GetStackAmount() > (state.TankDuty() ? 18 : 12) && !avoidDanger &&
        dynamic_cast<MovementAction*>(action) && !dynamic_cast<AttackAction*>(action) &&
        !dynamic_cast<ReachTargetAction*>(action) && kind != ActionKind::Survival)
        return 0.0f;

    return IccBpcPolicy::Allows(kind, state.TankDuty(), !state.Bomb.IsEmpty(), avoidDanger) ? 1.0f : 0.0f;
}

//BQL
float IccBqlMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "blood-queen lana'thel");
    if (!boss)
        return 1.0f;

    Aura* aura2 = botAI->GetAura("Swarming Shadows", bot);
    Aura* aura = bot->GetAura(sSpellMgr->GetSpellIdForDifficulty(70877, bot));

    if (PlayerbotAI::IsRanged(bot))
        if (dynamic_cast<AvoidAoeAction*>(action) || dynamic_cast<FleeAction*>(action) ||
            dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<CastDisengageAction*>(action))
            return 0.0f;

    // If bot has Pact of Darkfallen aura, return 0 for all other actions
    if (bot->HasAura(SPELL_PACT_OF_THE_DARKFALLEN))
    {
        if (dynamic_cast<IccBqlPactOfDarkfallenAction*>(action))
            return 1.0f; // Allow Pact of Darkfallen action
        else
            return 0.0f; // Cancel all other actions when we need to handle Pact of Darkfallen
    }

    // Air phase: block movement/chase actions, allow combat rotation (attacks/heals)
    if (((boss->GetPositionZ() - ICC_BQL_CENTER_POSITION.GetPositionZ()) > 5.0f) && !aura)
    {
        if (dynamic_cast<AvoidAoeAction*>(action) || dynamic_cast<FleeAction*>(action) ||
            dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<CastDisengageAction*>(action) ||
            dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachTargetAction*>(action))
            return 0.0f;
    }

    // If bot has frenzied bloodthirst, allow highest priority for bite action
    if (aura && !aura2)
    {
        if (dynamic_cast<IccBqlVampiricBiteAction*>(action))
            return 1.0f;
        else
            return 0.0f;
    }

    if (aura2)
    {
        if (dynamic_cast<IccBqlGroupPositionAction*>(action))
            return 1.0f;
        else
            return 0.0f;  // Cancel all other actions when we need to handle Swarming Shadows
    }

    if ((boss->GetExactDist2d(ICC_BQL_TANK_POSITION.GetPositionX(), ICC_BQL_TANK_POSITION.GetPositionY()) > 10.0f) &&
        PlayerbotAI::IsRanged(bot) && !((boss->GetPositionZ() - bot->GetPositionZ()) > 5.0f))
    {
        if (dynamic_cast<FleeAction*>(action) || dynamic_cast<CombatFormationMoveAction*>(action))
            return 0.0f;
    }

    return 1.0f;
}

//VDW
float IccValithriaDreamCloudMultiplier::GetValue(Action* action)
{
    if (dynamic_cast<CastBeaconOfLightOnMainTankAction*>(action) &&
        AI_VALUE(IccValithriaBotState, "icc valithria state").Group)
        return 0.0f;

    Unit* boss = bot->FindNearestCreature(NPC_VALITHRIA_DREAMWALKER, 100.0f);

    Aura* twistedNightmares = botAI->GetAura("Twisted Nightmares", bot);
    Aura* emeraldVigor = botAI->GetAura("Emerald Vigor", bot);

    if (!boss && !bot->HasAura(SPELL_DREAM_STATE))
        return 1.0f;

    if (dynamic_cast<FollowAction*>(action) || dynamic_cast<CombatFormationMoveAction*>(action))
        return 0.0f;

    // Zombie victim: only the kite action runs. Blocks combat/movement so bot
    // doesn't try to attack/cast/move toward marks while being chased.
    if (boss && !PlayerbotAI::IsTank(bot))
    {
        Creature* attackingZombie = nullptr;
        std::list<Creature*> zombies;
        bot->GetCreatureListWithEntryInGrid(zombies, NPC_BLISTERING_ZOMBIE, 100.0f);
        for (Creature* z : zombies)
        {
            if (z && z->IsAlive() && z->GetVictim() == bot)
            {
                attackingZombie = z;
                break;
            }
        }
        if (attackingZombie)
        {
            if (dynamic_cast<IccValithriaZombieKiteAction*>(action))
                return 1.0f;
            if (auto* cast = dynamic_cast<CastSpellAction*>(action))
            {
                uint32 const spellId = AI_VALUE2(uint32, "spell id", cast->getSpell());
                SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
                if (info && info->CalcCastTime() == 0 && cast->GetTarget() == bot && info->IsPositive())
                    return 1.0f;
            }
            return 0.0f;
        }
    }

    if (PlayerbotAI::IsTank(bot))
    {
        if (dynamic_cast<AttackRtiTargetAction*>(action))
            return 0.0f;
    }
    else
    {
        // Non-tanks must strictly follow RTI marks. Block generic assist actions
        // so bots never attack unmarked adds; AttackRtiTargetAction drives them to
        // skull/cross targets set by HandleMarkingLogic.
        if (dynamic_cast<TankAssistAction*>(action))
            return 0.0f;

        // Melee bots must not engage Blistering Zombies (one-shot melee swing).
        // Only ranged DPS handle them. If RTI/current target is a zombie, block
        // attack actions so melee falls through to other priorities.
        if (!PlayerbotAI::IsRangedDps(bot) && !PlayerbotAI::IsHeal(bot))
        {
            Unit* victim = bot->GetVictim();
            bool victimIsZombie = victim && victim->GetEntry() == NPC_BLISTERING_ZOMBIE;

            bool rtiIsZombie = false;
            if (Group* group = bot->GetGroup())
            {
                ObjectGuid rtiGuid = group->GetTargetIcon(RtiTargetValue::skullIndex);
                if (!rtiGuid.IsEmpty())
                {
                    Unit* rtiUnit = ObjectAccessor::GetUnit(*bot, rtiGuid);
                    if (rtiUnit && rtiUnit->GetEntry() == NPC_BLISTERING_ZOMBIE)
                        rtiIsZombie = true;
                }
            }

            if (victimIsZombie || rtiIsZombie)
            {
                if (dynamic_cast<AttackRtiTargetAction*>(action) ||
                    dynamic_cast<DpsAssistAction*>(action))
                    return 0.0f;
            }
        }
    }

    if (PlayerbotAI::IsHeal(bot) && (twistedNightmares || emeraldVigor))
        if (dynamic_cast<DpsAssistAction*>(action) || dynamic_cast<AttackRtiTargetAction*>(action))
            return 0.0f;

    if (bot->HasAura(SPELL_DREAM_STATE) && !bot->HealthBelowPct(50))
    {
        if (dynamic_cast<IccValithriaDreamCloudAction*>(action))
            return 1.0f; // Allow Dream Cloud action
        else
            return 0.0f; // Cancel all other actions when we need to handle Dream Cloud
    }

    return 1.0f;
}

//SINDRAGOSA

float IccSindragosaMultiplier::GetValue(Action* action)
{
    Unit* boss = bot->FindNearestCreature(NPC_SINDRAGOSA, 200.0f);
    if (!boss)
        return 1.0f;

    // HoT support is an instant cast that never moves the bot. Always allow so
    // beaconed targets stay topped up across air phase, blistering cold cast,
    // phase 3 tank lockdown, and other "everything else 0.0f" branches below.
    if (dynamic_cast<IccSindragosaHotAction*>(action))
        return 1.0f;

    // Tanks never chase raid icons; they stay on the boss at the tank spot.
    if (PlayerbotAI::IsTank(bot) && dynamic_cast<AttackRtiTargetAction*>(action))
        return 0.0f;

    Aura* aura = botAI->GetAura("Unchained Magic", bot, false, true);

    Difficulty diff = bot->GetRaidDifficulty();

    if (boss->HealthBelowPct(95))
    {
        if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FleeAction*>(action) ||
            dynamic_cast<FollowAction*>(action) || dynamic_cast<CastStarfallAction*>(action))
            return 0.0f;
    }

    if (aura && (diff == RAID_DIFFICULTY_10MAN_HEROIC || diff == RAID_DIFFICULTY_25MAN_HEROIC) &&
        !dynamic_cast<IccSindragosaFrostBombAction*>(action))
    {
        if (dynamic_cast<MovementAction*>(action) || dynamic_cast<IccSindragosaUnchainedMagicAction*>(action))
            return 1.0f;
        else
            return 0.0f;
    }

    // Check if boss is casting blistering cold (using both normal and heroic spell IDs)
    if (boss->HasUnitState(UNIT_STATE_CASTING) && IccBossCastingBlisteringCold(boss))
    {
        // If this is the blistering cold action, give it highest priority
        if (dynamic_cast<IccSindragosaBlisteringColdAction*>(action) ||
            dynamic_cast<HealPartyMemberAction*>(action) ||
            dynamic_cast<ReachPartyMemberToHealAction*>(action))
            return 1.0f;

        // Ranged / healer already beyond the blast radius: keep DPSing or
        // healing, just block any movement so they don't wander back in.
        bool const safe = bot->GetExactDist2d(boss) >= 33.0f;
        if (safe && (PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsHeal(bot)))
        {
            if (dynamic_cast<MovementAction*>(action))
                return 0.0f;
            return 1.0f;
        }

        // Disable all other actions while blistering cold is casting
        return 0.0f;
    }

    // Highest priority if we have beacon
    if (bot->HasAura(SPELL_FROST_BEACON))
    {
        if (dynamic_cast<IccSindragosaFrostBeaconAction*>(action))
            return 1.0f;
        else
            return 0.0f;
    }

    bool anyoneHasFrostBeacon = IccAnyGroupMemberHasAura(bot, SPELL_FROST_BEACON);

    if (anyoneHasFrostBeacon && boss &&
        boss->GetExactDist2d(ICC_SINDRAGOSA_FLYING_POSITION.GetPositionX(),
                             ICC_SINDRAGOSA_FLYING_POSITION.GetPositionY()) < 30.0f &&
        !boss->HealthBelowPct(25) && !boss->HealthAbovePct(99))
    {
        if (dynamic_cast<IccSindragosaFrostBeaconAction*>(action))
            return 1.0f;
        else
            return 0.0f;
    }

    if (anyoneHasFrostBeacon && !PlayerbotAI::IsTank(bot))
    {
        if (dynamic_cast<IccSindragosaGroupPositionAction*>(action))
            return 0.0f;
    }

    // Stay behind actual cover until the debuff drops. Healing casts remain available.
    if (!anyoneHasFrostBeacon && boss->HealthBelowPct(35) && boss->GetVictim() != bot &&
        bot->HasAura(sSpellMgr->GetSpellIdForDifficulty(70127, boss), boss->GetGUID()) &&
        dynamic_cast<MovementAction*>(action) && !dynamic_cast<IccSindragosaMysticBuffetAction*>(action) &&
        !boss->IsWithinLOSInMap(bot, VMAP::ModelIgnoreFlags::Nothing, LINEOFSIGHT_CHECK_GOBJECT_M2, 0,
                                boss->GetCombatReach() * 0.7f))
        return 0.0f;

    // Last phase with a beacon out: only ranged DPS burn the tomb. Melee and
    // healers reposition (via FrostBeaconAction) instead of chasing the skull.
    if (anyoneHasFrostBeacon && boss->HealthBelowPct(35) && !PlayerbotAI::IsTank(bot) &&
        !(PlayerbotAI::IsRanged(bot) && !PlayerbotAI::IsHeal(bot)) && dynamic_cast<AttackAction*>(action))
        return 0.0f;

    if (!PlayerbotAI::IsTank(bot) && boss && boss->HealthBelowPct(35))
    {
        if (dynamic_cast<IccSindragosaGroupPositionAction*>(action))
            return 0.0f;
    }

    if (boss && PlayerbotAI::IsTank(bot))
    {
        if (boss->HealthBelowPct(35))
        {
            if (boss->GetVictim() && boss->GetVictim() != bot)
            {
                auto* player = boss->GetVictim()->ToPlayer();
                if (player && PlayerbotAI::IsTank(player) &&
                    (dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
                     dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)))
                    return 0.0f;

                if (dynamic_cast<IccSindragosaMysticBuffetAction*>(action))
                    return 1.0f;
            }
        }
    }

    if (boss && boss->GetExactDist2d(ICC_SINDRAGOSA_FLYING_POSITION.GetPositionX(), ICC_SINDRAGOSA_FLYING_POSITION.GetPositionY()) < 30.0f && !boss->HealthBelowPct(25) && !boss->HealthAbovePct(99))
    {
        if (dynamic_cast<IccSindragosaFrostBombAction*>(action))
            return 1.0f;

        if (dynamic_cast<FollowAction*>(action) || dynamic_cast<IccSindragosaBlisteringColdAction*>(action) ||
            dynamic_cast<IccSindragosaChilledToTheBoneAction*>(action) || dynamic_cast<IccSindragosaMysticBuffetAction*>(action) ||
            dynamic_cast<IccSindragosaFrostBeaconAction*>(action) || dynamic_cast<IccSindragosaUnchainedMagicAction*>(action) ||
            dynamic_cast<FleeAction*>(action) || dynamic_cast<CastDisengageAction*>(action) || dynamic_cast<PetAttackAction*>(action) ||
            dynamic_cast<IccSindragosaGroupPositionAction*>(action) || dynamic_cast<TankAssistAction*>(action) ||
            dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastHurricaneAction*>(action) ||
            dynamic_cast<CastVolleyAction*>(action) || dynamic_cast<CastBlizzardAction*>(action) ||
            dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<FanOfKnivesAction*>(action) ||
            dynamic_cast<CastWhirlwindAction*>(action) || dynamic_cast<CastMindSearAction*>(action) ||
            dynamic_cast<CastMagmaTotemAction*>(action) || dynamic_cast<CastConsecrationAction*>(action) ||
            dynamic_cast<CastFlamestrikeAction*>(action) || dynamic_cast<CastExplosiveTrapAction*>(action) ||
            dynamic_cast<CastExplosiveShotBaseAction*>(action) || dynamic_cast<CastBlinkBackAction*>(action))
            return 0.0f;
    }

    return 1.0f;
}

float IccLichKingAddsMultiplier::GetValue(Action* action)
{
    if (bot->FindNearestCreature(NPC_VALITHRIA_DREAMWALKER, 100.0f))
        return 1.0f;

    auto const encounter = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (encounter.Group && !encounter.Terenas.IsEmpty())
    {
        if (dynamic_cast<TankAssistAction*>(action) || dynamic_cast<DpsAssistAction*>(action) ||
            dynamic_cast<AttackRtiTargetAction*>(action) || dynamic_cast<FollowAction*>(action) ||
            dynamic_cast<CombatFormationMoveAction*>(action))
            return 0.0f;
        return 1.0f;
    }
    Unit* terenas = botAI->GetUnit(encounter.HeroicTerenas);
    if (terenas)
    {
        // Warlocks and melee stay functional (movement + adds action only)
        if (PlayerbotAI::IsMelee(bot) || bot->getClass() == CLASS_WARLOCK)
        {
            if (dynamic_cast<MovementAction*>(action) || dynamic_cast<IccLichKingAddsAction*>(action))
                return 1.0f;
            return 0.0f;
        }

        // Main tank near another tank: suppress movement jitter
        Unit* mainTank = AI_VALUE(Unit*, "main tank");
        if (!PlayerbotAI::IsMainTank(bot) && mainTank && bot->GetExactDist2d(mainTank) < 2.0f &&
            dynamic_cast<MovementAction*>(action))
            return 0.0f;

        // Suppress all these regardless of role
        if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action) ||
            dynamic_cast<FleeAction*>(action) || dynamic_cast<CastBlinkBackAction*>(action) ||
            dynamic_cast<CastDisengageAction*>(action) || dynamic_cast<CastChargeAction*>(action) ||
            dynamic_cast<CastFeralChargeBearAction*>(action) || dynamic_cast<CastIceBlockAction*>(action) ||
            dynamic_cast<CastRevivePetAction*>(action) || dynamic_cast<TankAssistAction*>(action) ||
            dynamic_cast<CastArmyOfTheDeadAction*>(action))
            return 0.0f;

        return 1.0f;
    }

    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    if (!boss)
        return 1.0f;

    if (bot->GetVehicle() || bot->IsFalling())
        return 0.0f;

    if ((dynamic_cast<TankAssistAction*>(action) || dynamic_cast<DpsAssistAction*>(action) ||
         dynamic_cast<AttackRtiTargetAction*>(action)) &&
        IccLichKingNativePolicy::LiveCarrier(*bot, bot->GetVictim()))
        return 0.0f;

    if (dynamic_cast<IccLichKingShadowTrapAction*>(action))
        return 1.0f;

    if ((dynamic_cast<IccLichKingAddsAction*>(action) || dynamic_cast<CombatFormationMoveAction*>(action) ||
         dynamic_cast<FollowAction*>(action)) &&
        !botAI->HasAura("Necrotic Plague", bot) && IccLichKingNativePolicy::TrapDanger(*bot, boss))
        return 0.0f;

    // Never automatically pull the boss back off a tank who just accepted the swap.
    if (encounter.Group && encounter.Group->Boss == boss->GetGUID() && bot->GetVictim() == boss && boss->GetVictim() &&
        boss->GetVictim() != bot && boss->GetVictim()->GetGUID() == encounter.Group->MainTank &&
        (dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action) ||
         dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastGrowlAction*>(action)) &&
        (PlayerbotPve::ObserveIccReaper(*bot) || boss->HasAura(69410)))
        return 0.0f;

    if (encounter.DefileDanger)
    {
        if ((IccBossHasRemorselessWinter(boss) && dynamic_cast<IccLichKingWinterAction*>(action)) ||
            (!IccBossHasRemorselessWinter(boss) && dynamic_cast<IccLichKingAddsAction*>(action)))
            return 1.0f;
        if (bot->isMoving())
            if (auto* cast = dynamic_cast<CastSpellAction*>(action))
            {
                uint32 const spellId = AI_VALUE2(uint32, "spell id", cast->getSpell());
                SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
                if (info && info->CalcCastTime(bot) == 0 && cast->GetTarget() == bot && info->IsPositive())
                    return 1.0f;
            }
        return 0.0f;
    }

    if (auto* cast = dynamic_cast<CastSpellAction*>(action))
    {
        std::string const spell = cast->getSpell();
        if (spell == "abolish disease" || spell == "cleansing totem")
            return 0.0f;

        Unit* target = cast->GetTarget();
        if (target && botAI->HasAura("Necrotic Plague", target))
        {
            uint32 const spellId = AI_VALUE2(uint32, "spell id", spell);
            SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
            bool const disease =
                info && std::any_of(std::begin(info->Effects), std::end(info->Effects),
                                    [](SpellEffectInfo const& effect)
                                    {
                                        return effect.Effect == SPELL_EFFECT_DISPEL &&
                                               (effect.MiscValue == DISPEL_DISEASE || effect.MiscValue == DISPEL_ALL);
                                    });
            if (disease)
            {
                auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
                if (!state.Group)
                    return 0.0f;

                auto const task = state.Group->Plagues.find(target->GetGUID());
                if (task == state.Group->Plagues.end() || !task->second.Ready ||
                    task->second.Dispeller != bot->GetGUID() ||
                    !IccLichKingMayDispelPlague(botAI, target, task->second.Add))
                    return 0.0f;
            }
        }
    }
    if (encounter.Group && (dynamic_cast<TankAssistAction*>(action) || dynamic_cast<DpsAssistAction*>(action) ||
                            dynamic_cast<AttackRtiTargetAction*>(action)))
        for (auto const& [sphere, owner] : encounter.Group->SphereOwners)
            if (owner == bot->GetGUID())
                return 0.0f;

    if (IccBossCastingRemorselessWinter(boss) && !PlayerbotAI::IsTank(bot))
    {
        auto const& stages = IcecrownHelpers::IccState(boss->GetInstanceId()).winterStage;
        auto const stage = stages.find(boss->GetGUID());
        bool const inbound =
            stage == stages.end() || !stage->second.pos ||
            bot->GetExactDist2d(stage->second.pos->GetPositionX(), stage->second.pos->GetPositionY()) > 3.0f;
        if (inbound)
        {
            if (auto* cast = dynamic_cast<CastSpellAction*>(action))
            {
                Unit* target = cast->GetTarget();
                SpellInfo const* info = sSpellMgr->GetSpellInfo(AI_VALUE2(uint32, "spell id", cast->getSpell()));
                bool const heal = info && std::any_of(std::begin(info->Effects), std::end(info->Effects),
                                                      [](SpellEffectInfo const& effect)
                                                      { return effect.Effect == SPELL_EFFECT_HEAL; });
                bool const critical = heal && target && target->HealthBelowPct(35);
                bool const plague = target && botAI->HasAura("Necrotic Plague", target) &&
                                    IccLichKingPlagueDeadline(botAI, target) <= 1500;
                if (!IccLichKingPolicy::StagingAllowsCast(bot->isMoving(), info && info->CalcCastTime(bot) == 0,
                                                          critical, plague))
                    return 0.0f;
            }
            else if (dynamic_cast<MovementAction*>(action) && !dynamic_cast<IccLichKingWinterAction*>(action) &&
                     !dynamic_cast<IccLichKingNecroticPlagueAction*>(action))
                return 0.0f;
        }
    }
    if (dynamic_cast<IccLichKingSpellAction*>(action) || dynamic_cast<IccLichKingFrostmourneAction*>(action) ||
        (dynamic_cast<IccLichKingInfestReachAction*>(action) && !IccBossCastingRemorselessWinter(boss)))
        return 1.0f;

    if (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action) ||
        dynamic_cast<CastBlinkBackAction*>(action) || dynamic_cast<CastDisengageAction*>(action))
        return 0.0f;

    // Hunters may flee (kite mechanics); everyone else stays put
    if (dynamic_cast<FleeAction*>(action) && bot->getClass() != CLASS_HUNTER)
        return 0.0f;

    if (AI_VALUE(IccLichKingBotState, "icc lich king state").Group &&
        AI_VALUE(IccLichKingBotState, "icc lich king state").Group->Phase == IccLichKingPolicy::One)
    {
        // Assist tank targeting is fully managed by HandleAssistTankAddManagement —
        // suppress generic target-switching actions so they don't override it.
        if (PlayerbotAI::IsAssistTank(bot) &&
            (dynamic_cast<TankAssistAction*>(action) || dynamic_cast<AttackRtiTargetAction*>(action) ||
             dynamic_cast<DpsAssistAction*>(action)))
            return 0.0f;

        if (!PlayerbotAI::IsTank(bot) && dynamic_cast<CastConsecrationAction*>(action))
            return 0.0f;

        if (dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastHurricaneAction*>(action) ||
            dynamic_cast<CastVolleyAction*>(action) || dynamic_cast<CastBlizzardAction*>(action) ||
            dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<FanOfKnivesAction*>(action) ||
            dynamic_cast<CastWhirlwindAction*>(action) || dynamic_cast<CastMindSearAction*>(action) ||
            dynamic_cast<CastMagmaTotemAction*>(action) || dynamic_cast<CastFlamestrikeAction*>(action) ||
            dynamic_cast<CastExplosiveTrapAction*>(action) || dynamic_cast<CastExplosiveShotBaseAction*>(action) ||
            dynamic_cast<CastArmyOfTheDeadAction*>(action))
            return 0.0f;
    }

    if (IccBossHasRemorselessWinter(boss))
    {
        // Winter action and facing take priority
        if (dynamic_cast<IccLichKingWinterAction*>(action) || dynamic_cast<SetFacingTargetAction*>(action))
            return 1.0f;

        // Staging window: while boss is casting Winter, non-tanks must commit
        // to the staging move. Only heals are allowed; everything else blocked.
        if (IccBossCastingRemorselessWinter(boss) && !PlayerbotAI::IsTank(bot))
        {
            if (dynamic_cast<CastHealingSpellAction*>(action) || dynamic_cast<CastCureSpellAction*>(action) ||
                dynamic_cast<ReachPartyMemberToHealAction*>(action))
                return 1.0f;
            return 0.0f;
        }

        // Sphere-targeted bot holds at the winter midpoint spot: block all other movement
        if (!PlayerbotAI::IsTank(bot) && dynamic_cast<MovementAction*>(action))
        {
            GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
            for (ObjectGuid const& guid : npcs)
            {
                uint32 const entry = guid.GetEntry();
                if (entry != NPC_ICE_SPHERE1 && entry != NPC_ICE_SPHERE2 &&
                    entry != NPC_ICE_SPHERE3 && entry != NPC_ICE_SPHERE4)
                    continue;

                Unit* sphere = botAI->GetUnit(guid);
                if (!sphere || !sphere->IsAlive())
                    continue;

                if (sphere->GetVictim() == bot)
                    return 0.0f;
            }
        }

        // Adds action is suppressed during winter
        if (dynamic_cast<IccLichKingAddsAction*>(action))
            return 0.0f;

        if (dynamic_cast<CastArmyOfTheDeadAction*>(action))
            return 0.0f;

        // Assist tank should not pick up adds independently during winter
        if (PlayerbotAI::IsAssistTank(bot) && dynamic_cast<TankAssistAction*>(action))
            return 0.0f;

        // MT movement is owned by the winter hold logic; reach actions chase
        // far taunt targets and tug him off the hold spot (adds come to him).
        if (PlayerbotAI::IsMainTank(bot) &&
            (dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action) ||
             dynamic_cast<ReachTargetAction*>(action)))
            return 0.0f;

        // Suppress movement/attack toward the boss if we are far away
        Unit* currentTarget = AI_VALUE(Unit*, "current target");
        if (currentTarget && currentTarget == boss && bot->GetDistance2d(boss) > 50.0f)
        {
            if (dynamic_cast<ReachSpellAction*>(action) ||
                dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachTargetAction*>(action) ||
                dynamic_cast<TankAssistAction*>(action) || dynamic_cast<DpsAssistAction*>(action))
                return 0.0f;
        }

        // Suppress movement toward boss/sphere — but allow target-switching actions
        // (DpsAssistAction, AttackRtiTargetAction) so bots can pick up skull-marked adds.
        if (currentTarget &&
            (currentTarget == boss || currentTarget->GetEntry() == NPC_ICE_SPHERE1 ||
             currentTarget->GetEntry() == NPC_ICE_SPHERE2 ||
             currentTarget->GetEntry() == NPC_ICE_SPHERE3 || currentTarget->GetEntry() == NPC_ICE_SPHERE4))
        {
            if (dynamic_cast<ReachMeleeAction*>(action) || dynamic_cast<ReachSpellAction*>(action) ||
                dynamic_cast<ReachTargetAction*>(action) || dynamic_cast<TankAssistAction*>(action))
                return 0.0f;
        }
    }

    if (PlayerbotAI::IsRanged(bot) && !botAI->GetAura("Harvest Soul", bot, false, false))
    {
        GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
        bool defilePresent = false;
        for (ObjectGuid const& guid : npcs)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (unit && unit->IsAlive() && unit->GetEntry() == DEFILE_NPC_ID)
            {
                defilePresent = true;
                break;
            }
        }

        if (defilePresent && (dynamic_cast<CombatFormationMoveAction*>(action) || dynamic_cast<FollowAction*>(action) ||
                              dynamic_cast<FleeAction*>(action) || dynamic_cast<MoveRandomAction*>(action) ||
                              dynamic_cast<MoveFromGroupAction*>(action)))
            return 0.0f;
    }

    if (encounter.Group && encounter.Group->AddTank == bot->GetGUID() &&
        encounter.Group->Phase == IccLichKingPolicy::One)
    {
        Unit* currentTarget = AI_VALUE(Unit*, "current target");
        if (currentTarget && currentTarget == boss && dynamic_cast<AttackRtiTargetAction*>(action))
            return 0.0f;
    }

    return 1.0f;
}

float IccLichKingSpiritBombMultiplier::GetValue(Action* action)
{
    if (!IccLichKingSpiritBombAction::IsBombThreatActive(botAI, bot))
        return 1.0f;

    // Allowlist: only the avoidance move and facing run during a bomb threat.
    // Everything else is suppressed so the avoidance move sticks.
    if (dynamic_cast<IccLichKingSpiritBombAction*>(action) ||
        dynamic_cast<SetFacingTargetAction*>(action))
        return 1.0f;

    return 0.0f;
}

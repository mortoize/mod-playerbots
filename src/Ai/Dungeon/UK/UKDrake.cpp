/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKDrake.h"

#include <array>
#include <cmath>

#include "Creature.h"
#include "Playerbots.h"
#include "PveRunActionGuard.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "ThreatHelpers.h"

namespace
{
// Paired db_world creature.sql. Deliberately exclude 1971380: the upper-level vehicle
// and rider 24849 use DATA_SPECIAL_DRAKE, takeoff/landing and a new home (utgarde_keep.cpp).
constexpr std::array<uint32, 5> HallDrakes{125948, 125949, 125950, 125951, 125953};
constexpr std::array<uint32, 5> HallHandlers{1971381, 1971382, 1971383, 1971384, 1971385};
constexpr uint32 TranqShot = 19801;

Creature* ThreateningDrake(Player* bot, uint32 spawn)
{
    auto* source =
        FindNativeThreatTarget(bot, {574, 24083, "instance_utgarde_keep", NativeThreatSourceKind::Spawn, spawn});
    auto* drake = source ? source->ToCreature() : nullptr;
    if (!drake || drake->GetScriptName() != "npc_enslaved_proto_drake" || !drake->IsAIEnabled || !drake->AI() ||
        drake->IsDuringRemoveFromWorld() || drake->IsInEvadeMode() || drake->GetCharmerOrOwnerGUID() ||
        drake->IsControlledByPlayer() || !drake->IsEngagedBy(bot) || !bot->IsInCombatWith(drake))
        return nullptr;
    return drake;
}

// db_world smart_scripts 24082 events 19/20, conditions source 13 group 3:
// Unholy Rage targets 24083. An arbitrary enrage or another caster is not this mechanic.
Unit* RageTarget(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || bot->getClass() != CLASS_HUNTER || !bot->HasActiveSpell(TranqShot) || !AllowUkDrakeResponse(ai) ||
        bot->GetSpellHistory()->HasCooldown(TranqShot) || bot->IsNonMeleeSpellCast(false))
        return nullptr;
    auto const* shot = sSpellMgr->GetSpellInfo(TranqShot);
    if (!shot || !shot->Effects[EFFECT_0].IsEffect(SPELL_EFFECT_DISPEL) ||
        shot->Effects[EFFECT_0].MiscValue != DISPEL_ENRAGE)
        return nullptr;
    auto rage = bot->GetMap()->GetDifficulty() == DUNGEON_DIFFICULTY_HEROIC ? 59694u : 43664u;
    for (auto spawn : HallDrakes)
    {
        auto* drake = ThreateningDrake(bot, spawn);
        auto* aura = drake ? drake->GetAura(rage) : nullptr;
        if (!aura || aura->GetSpellInfo()->Dispel != DISPEL_ENRAGE ||
            !bot->IsWithinDistInMap(drake, shot->GetMaxRange(false)) ||
            bot->GetDistance(drake) < shot->GetMinRange(false) || !bot->IsWithinLOSInMap(drake))
            continue;
        auto* caster = bot->GetMap()->GetCreature(aura->GetCasterGUID());
        if (!caster || caster->GetEntry() != 24082 || caster->GetAIName() != "SmartAI" ||
            caster->IsDuringRemoveFromWorld() || caster->GetCharmerOrOwnerGUID() ||
            std::find(HallHandlers.begin(), HallHandlers.end(), caster->GetSpawnId()) == HallHandlers.end())
            continue;
        if (FindNativeEncounterSource(bot, {574, 24082, "instance_utgarde_keep", NativeThreatSourceKind::Spawn,
                                            caster->GetSpawnId()}) == caster &&
            PlayerbotPve::AllowPveRunWaitingSpell(*ai, TranqShot, drake))
            return drake;
    }
    return nullptr;
}

bool NeedsFlank(PlayerbotAI* ai)
{
    auto* bot = ai ? ai->GetBot() : nullptr;
    if (!bot || !bot->IsInCombat() || bot->GetMapId() != 574 || PlayerbotAI::IsRanged(bot) || !AllowUkDrakeResponse(ai))
        return false;
    auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
    auto* drake = current ? current->ToCreature() : nullptr;
    if (!drake || std::find(HallDrakes.begin(), HallDrakes.end(), drake->GetSpawnId()) == HallDrakes.end() ||
        ThreateningDrake(bot, drake->GetSpawnId()) != drake || !drake->GetVictim() || drake->GetVictim() == bot ||
        drake->isMoving() || !bot->IsWithinMeleeRange(drake))
        return false;
    // npc_enslaved_proto_drake: Flame Breath 50653 is instant. Maintain a flank proactively.
    // Knock Away 49722 is radial; moving behind the drake cannot avoid it.
    return drake->HasInArc(static_cast<float>(M_PI), bot);
}
}  // namespace

bool UkDrakeRageTrigger::IsActive() { return RageTarget(botAI) != nullptr; }
Unit* UkDrakeTranqAction::GetTarget() { return RageTarget(botAI); }
bool UkDrakeTranqAction::isUseful() { return GetTarget() != nullptr; }
bool UkDrakeTranqAction::isPossible()
{
    auto* drake = GetTarget();
    return drake && botAI->CanCastSpell(TranqShot, drake);
}

bool UkDrakeTranqAction::Execute(Event /*event*/)
{
    auto* drake = GetTarget();
    if (!drake || !botAI->CanCastSpell(TranqShot, drake))
        return false;
    auto selected = bot->GetTarget();
    bool cast = botAI->CastSpell(TranqShot, drake);
    if (bot->GetTarget() == drake->GetGUID() && selected != bot->GetTarget())
        bot->SetSelection(selected);
    return cast;
}

bool UkDrakeFlankTrigger::IsActive() { return NeedsFlank(botAI); }
bool UkDrakeFlankAction::isUseful() { return NeedsFlank(botAI); }
bool UkDrakeFlankAction::Execute(Event event)
{
    if (!NeedsFlank(botAI) || !PlayerbotPve::AllowPveRunWaitingAction(*botAI, *this))
        return false;
    SetBehindTargetAction step(botAI);
    return step.Execute(event);
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunActionGuard.h"

#include <algorithm>
#include <iterator>

#include "AcceptResurrectAction.h"
#include "Action.h"
#include "FoodActions.h"
#include "MovementActions.h"
#include "NativeResurrectRequest.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PveActorClaims.h"
#include "PveCorpseReturn.h"
#include "PveEntranceMusterAction.h"
#include "PveWaterPreparation.h"
#include "PveWaterTrade.h"
#include "ReleaseSpiritAction.h"
#include "ReviveFromCorpseAction.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool HasDirectControl(PlayerbotAI& ai)
{
    auto const& intent = ai.GetSupportState().Intent();
    // SupportExecutionPolicy must validate these exact scopes before consulting this restriction.
    return intent && (intent->Origin == ExecutionOrigin::AuthorizedManual ||
                      intent->Origin == ExecutionOrigin::Emergency || intent->Origin == ExecutionOrigin::OwnedCleanup);
}

bool PreparationEffect(SpellEffectInfo const& effect, bool supportTotem)
{
    if (!effect.Effect)
        return true;
    switch (effect.Effect)
    {
        case SPELL_EFFECT_HEAL:
        case SPELL_EFFECT_HEAL_PCT:
        case SPELL_EFFECT_HEAL_MAX_HEALTH:
        case SPELL_EFFECT_HEAL_MECHANICAL:
        case SPELL_EFFECT_ENERGIZE:
        case SPELL_EFFECT_ENERGIZE_PCT:
        case SPELL_EFFECT_DISPEL:
        case SPELL_EFFECT_RESURRECT:
        case SPELL_EFFECT_RESURRECT_NEW:
            return true;
        case SPELL_EFFECT_SUMMON:
            return supportTotem;
        case SPELL_EFFECT_APPLY_AURA:
        case SPELL_EFFECT_APPLY_AREA_AURA_PARTY:
        case SPELL_EFFECT_APPLY_AREA_AURA_RAID:
        case SPELL_EFFECT_APPLY_AREA_AURA_FRIEND:
        case SPELL_EFFECT_APPLY_AREA_AURA_PET:
        case SPELL_EFFECT_APPLY_AREA_AURA_OWNER:
            // A positive spell alone is insufficient: transport/control and movement can also be positive.
            return effect.ApplyAuraName != SPELL_AURA_MOD_CHARM && effect.ApplyAuraName != SPELL_AURA_MOD_POSSESS &&
                   effect.ApplyAuraName != SPELL_AURA_MOD_POSSESS_PET &&
                   effect.ApplyAuraName != SPELL_AURA_CONTROL_VEHICLE;
        default:
            return false;
    }
}
}  // namespace

bool IsPveRunWaiting(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* session = player ? player->GetSession() : nullptr;
    if (!player || !session || session->GetSessionOrigin() != SessionOrigin::Headless || ai.GetMaster())
        return false;
    auto& state = ai.GetSupportState();
    return SharedPveActorClaims()->HoldsControl({player->GetGUID().GetRawValue(), session->GetSessionEpoch(),
                                                 ai.GetInstanceEpoch(), state.ControlEpoch(),
                                                 state.CaptureControlAuthority()});
}

bool HasPveAutomaticRunHold(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* session = player ? player->GetSession() : nullptr;
    return player && session && session->GetSessionOrigin() == SessionOrigin::Headless && !ai.GetMaster() &&
           IsPveActorClaimed(player->GetGUID().GetRawValue());
}

bool AllowPveRunWaitingSpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    if (!HasPveAutomaticRunHold(ai) || HasDirectControl(ai))
        return true;
    auto* player = ai.GetBot();
    if (player->IsAlive() && player->IsInCombat())
        return true;  // Existing combat/survival policy still applies; this restriction prevents new pulls.
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    // The native item handler can legitimately have no explicit unit target for a caster-only
    // spell. Resolve that exact native shape; never infer self for an ally/area/destination target.
    if (!target && info && !info->GetExplicitTargetMask() &&
        std::any_of(std::begin(info->Effects), std::end(info->Effects),
                    [](auto const& effect) { return effect.Effect; }) &&
        std::all_of(std::begin(info->Effects), std::end(info->Effects),
                    [](auto const& effect)
                    {
                        return !effect.Effect ||
                               (effect.TargetA.GetTarget() == TARGET_UNIT_CASTER &&
                                (!effect.TargetB.GetTarget() || effect.TargetB.GetTarget() == TARGET_UNIT_CASTER));
                    }))
        target = player;
    if (!player->IsAlive() || !info || !info->IsPositive() || !target || target->GetMap() != player->GetMap() ||
        !player->InSamePhase(target) || !player->IsFriendlyTo(target))
        return false;
    if (IsPveWaterPreparationSpellAllowed(ai, spell, target) || IsPveFoodPreparationSpellAllowed(ai, spell, target))
        return true;
    auto resource = SupportResourceForSpell(spell);
    bool supportTotem =
        resource &&
        std::any_of(SupportAbilityDefinitions.begin(), SupportAbilityDefinitions.end(), [&](auto const& definition)
                    { return definition.CanonicalSpell == resource && definition.Mode == AbilityMode::Totem; });
    return std::all_of(std::begin(info->Effects), std::end(info->Effects),
                       [&](auto const& effect) { return PreparationEffect(effect, supportTotem); });
}

bool AllowPveRunWaitingAction(PlayerbotAI& ai, Action& action)
{
    if (!HasDirectControl(ai) && IsPveSelfCorpseReturnCandidate(ai) &&
        !IsPveActorClaimed(ai.GetBot()->GetGUID().GetRawValue()))
        return dynamic_cast<FindCorpseAction*>(&action) ||
               (dynamic_cast<AcceptResurrectAction*>(&action) && FindNativePartyResurrectCaster(*ai.GetBot()));
    if (!HasPveAutomaticRunHold(ai) || HasDirectControl(ai))
        return true;
    auto* player = ai.GetBot();
    if (player->IsAlive() && player->IsInCombat())
        return true;
    if (!player->IsAlive())
    {
        if (dynamic_cast<AcceptResurrectAction*>(&action) && FindNativePartyResurrectCaster(*player))
            return true;
        if (dynamic_cast<AutoReleaseSpiritAction*>(&action))
            return CanPveOwnedCorpseRelease(ai);
        // Only typed original-instance recovery may act. Self-resurrection/spirit-healer and
        // unrelated movement remain held; native release retains its own wait/handler checks.
        return dynamic_cast<FindCorpseAction*>(&action) && IsPveOwnedCorpseReturnCandidate(ai);
    }
    if (dynamic_cast<PveEntranceMusterAction*>(&action))
        return HasPveEntranceMusterTask(ai);
    if (dynamic_cast<PveFoodTradeAction*>(&action))
        return HasPveFoodTradeDemand(ai);
    if (dynamic_cast<PveFoodPreparationAction*>(&action))
        return FindPveFoodPreparationSpell(ai) != 0;
    if (dynamic_cast<PveWaterTradeAction*>(&action))
        return HasPveWaterTradeDemand(ai);
    if (dynamic_cast<PveWaterPreparationAction*>(&action))
        return FindPveWaterPreparationSpell(ai) != 0;
    if (dynamic_cast<PveRouteApproachAction*>(&action))
        return HasPveRouteApproachTask(ai);
    if (dynamic_cast<AvoidAoeAction*>(&action) || dynamic_cast<FleeAction*>(&action) ||
        dynamic_cast<FleeWithPetAction*>(&action) || dynamic_cast<EatAction*>(&action) ||
        dynamic_cast<DrinkAction*>(&action))
        return true;
    auto spell = action.GetSupportSpellId();
    return spell && AllowPveRunWaitingSpell(ai, spell, action.GetTarget());
}
}  // namespace PlayerbotPve

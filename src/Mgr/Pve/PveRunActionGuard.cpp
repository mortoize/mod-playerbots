/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunActionGuard.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "AcceptResurrectAction.h"
#include "Action.h"
#include "CellImpl.h"
#include "ChooseTargetActions.h"
#include "Creature.h"
#include "DeclineStaleResurrectAction.h"
#include "FoodActions.h"
#include "GridNotifiers.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "LFG.h"
#include "Map.h"
#include "MovementActions.h"
#include "NativeMapParty.h"
#include "NativeResurrectRequest.h"
#include "NewRpgAction.h"
#include "NexRift.h"
#include "PetsAction.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveCorpseReturn.h"
#include "PveDeathOrigin.h"
#include "PveEntranceMuster.h"
#include "PveEntranceMusterAction.h"
#include "PveNexusOpening.h"
#include "PveOnyxiaWarderDecision.h"
#include "PveOpeningPull.h"
#include "PveReadinessRuntime.h"
#include "PveRouteApproach.h"
#include "PveRunMapStore.h"
#include "PveUkForgeBudget.h"
#include "PveWaterPreparation.h"
#include "PveWaterTrade.h"
#include "ReachTargetActions.h"
#include "ReleaseSpiritAction.h"
#include "ReviveFromCorpseAction.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "ThreatManager.h"
#include "UKActions.h"
#include "UKTriggers.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool PreservePvePolymorph(Player& observer, Unit const& target, std::uint32_t checkingSpell)
{
    // Keep the existing active-aura exclusion in every owned instance.
    if (target.IsPolymorphed() && target.HasBreakableByDamageCrowdControlAura())
        return true;
    // The UK handler is vulnerable while the mage prepares the spell. Check
    // the live native cast even for a spell started outside the bot planner.
    // No remembered target or duration survives interruption or a target swap.
    if (target.GetEntry() != 24082 || !target.IsCreature() || observer.GetMapId() != 574 ||
        observer.FindMap() != target.FindMap() || !observer.InSamePhase(&target))
        return false;
    auto party = EncounterHelpers::ObserveCurrentMapParty(&observer, 5);
    if (!party)
        return false;
    for (auto* member : *party)
    {
        if (!member->IsAlive() || member->getClass() != CLASS_MAGE)
            continue;
        auto* cast = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast || cast->getState() != SPELL_STATE_PREPARING || cast->IsTriggered() ||
            cast->m_targets.GetUnitTargetGUID() != target.GetGUID() || cast->m_targets.GetUnitTarget() != &target)
            continue;
        auto const* info = cast->GetSpellInfo();
        // SupportEffectObserver checks the original spell again at completion.
        // Its own live cast must not veto itself. A pet or other spell still yields.
        if (info && member == &observer && info->Id == checkingSpell)
            continue;
        if (info && info->GetFirstRankSpell() && info->GetFirstRankSpell()->Id == 118)
            return true;
    }
    return false;
}

namespace
{
bool HasDirectControl(PlayerbotAI& ai)
{
    auto const& intent = ai.GetSupportState().Intent();
    // SupportExecutionPolicy must validate these exact scopes before consulting this restriction.
    return intent && (intent->Origin == ExecutionOrigin::AuthorizedManual ||
                      intent->Origin == ExecutionOrigin::Emergency || intent->Origin == ExecutionOrigin::OwnedCleanup);
}

// The ordinary class action can run when the dedicated trigger declines. Only veto
// a measured shortfall for this mage and its assigned tank. Other threat references
// (including pets) and unsupported proc modifiers do not themselves block rotation.
bool HoldOrdinaryWarderBolt(PlayerbotAI& ai, uint32 spell, Unit* target)
{
    if (!target || target->GetEntry() != 12129 || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;
    auto* mage = ai.GetBot();
    if (!mage || mage->getClass() != CLASS_MAGE || !mage->IsInWorld() || mage->GetMapId() != 249 ||
        !mage->GetInstanceId() || !mage->GetGroup() || !mage->GetSession() || ai.GetMaster() ||
        mage->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || mage->GetCharmerGUID() ||
        mage->GetVehicle() || mage->GetCombatManager().HasPvPCombat() || mage->GetThreatMgr().HasRedirects() ||
        mage->HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT))
        return false;
    auto const& state = ai.GetSupportState();
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != 116 ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic) ||
        !ai.HasStrategy("frost", BOT_STATE_COMBAT) || !ai.HasStrategy("group support", BOT_STATE_COMBAT))
        return false;
    auto* warder = target->ToCreature();
    auto mode = mage->GetMap()->GetSpawnMode();
    if (!warder || mode > 1 || warder->FindMap() != mage->FindMap() || !warder->InSamePhase(mage) ||
        !warder->IsInWorld() || !warder->IsAlive() || warder->GetSpawnId() < 12550 || warder->GetSpawnId() > 12553 ||
        !warder->GetCreatureTemplate() || warder->GetCreatureTemplate()->Entry != (mode ? 36572u : 12129u) ||
        warder->GetCharmerOrOwnerGUID() || warder->IsEvadingAttacks() || warder->HasAuraType(SPELL_AURA_MOD_TAUNT) ||
        warder->GetThreatMgr().GetFixateTarget())
        return false;
    auto* victim = warder->GetVictim();
    auto* tank = victim ? victim->ToPlayer() : nullptr;
    if (!tank || tank == mage || !tank->IsAlive() || tank->GetGroup() != mage->GetGroup() ||
        !tank->GetSession() || tank->HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT))
        return false;

    auto& store = GroupRosterStore::Instance();
    auto roster = store.Snapshot(mage->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    if (!roster || !roster->Raid || roster->RaidDifficulty != mode || roster->Members.size() > (mode ? 25u : 10u))
        return false;
    constexpr auto mask = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE;
    bool main = false;
    bool assigned = false;
    for (auto const& member : roster->Members)
    {
        if (member.Flags & MEMBER_FLAG_MAINTANK)
        {
            if (main || member.Guid != tank->GetGUID().GetRawValue() || (member.Roles & mask) != lfg::PLAYER_ROLE_TANK ||
                member.SessionEpoch != tank->GetSession()->GetSessionEpoch())
                return false;
            main = true;
        }
        if (member.Guid == mage->GetGUID().GetRawValue())
            assigned = member.Kind == RosterMemberKind::Bot && (member.Roles & mask) == lfg::PLAYER_ROLE_DAMAGE &&
                       member.SessionEpoch == mage->GetSession()->GetSessionEpoch();
    }
    return main && assigned && ObserveWarderBoltBudget(*mage, *warder, spell) == false &&
           store.IsCurrent(roster->GroupGuid, roster->Revision, MonotonicNow(), roster->Authority);
}

bool HasOriginalInstancePartyResurrectOffer(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    auto origin = ReadPveDeathOrigin(ai);
    // A current party cannot restore a lost or different original death context.
    return origin && map && map->GetId() == origin->Map && map->GetInstanceId() == origin->Instance &&
           map->GetDifficulty() == origin->Difficulty && FindNativePartyResurrectCaster(*player);
}

bool IsUkTombCandidate(Unit const* target)
{
    return target && target->IsCreature() && target->IsInWorld() && target->GetMapId() == 574 &&
           target->GetEntry() == NPC_FROST_TOMB;
}

// Damage waits for the real victim and live threat, including after a
// missed missile or an aggro switch. The tanks keep their recovery actions.
bool WarderDamageReady(Player& actor, Unit const& target)
{
    auto const* enemy = target.ToCreature();
    if (actor.GetMapId() != 249 || !enemy || enemy->GetEntry() != 12129 || enemy->GetSpawnId() < 12550 ||
        enemy->GetSpawnId() > 12553 || actor.getClass() != CLASS_MAGE)
        return true;
    auto* group = actor.GetGroup();
    auto const& ledger = enemy->GetThreatMgr();
    auto* victim = ledger.GetLastVictim();
    auto* tank = victim ? victim->ToPlayer() : nullptr;
    if (!group || !tank || tank->GetGroup() != group || !tank->IsAlive() || !tank->IsInWorld() ||
        tank->FindMap() != actor.FindMap() || !actor.InSamePhase(tank) || !PlayerbotAI::IsTank(tank))
        return false;
    auto source = EncounterHelpers::CurrentNativeTankSource(&actor);
    return source && source->ExplicitMain && source->Main == tank->GetGUID() &&
           OnyxiaWarder::TankEstablished(enemy->IsInCombatWith(tank), enemy->GetVictim() == tank,
                                         ledger.GetThreat(tank), ledger.GetThreat(&actor));
}

// A live Polymorph is still an engaged enemy. Neither the party
// fallback nor the actor's own threat reference authorizes breaking it.
// Roots (including Frost Nova) do not imply this single-target hold.
bool IsOwnedPartyCombatTarget(PlayerbotAI& ai, Unit const* target, std::uint32_t checkingSpell = 0)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    bool const rescue = IsUkTombCandidate(target);
    bool const rift = target && map && map->GetId() == 576 && target->GetEntry() == 26918;
    if (!player || !target || !target->IsCreature() || (target->IsControlledByPlayer() && !rescue) || !map ||
        !map->GetInstanceId() || !player->GetGroup() || !player->IsAlive() || !IsPveRunWaiting(ai) ||
        !target->IsAlive() || !target->IsInWorld() || target->FindMap() != map || !target->InSamePhase(player) ||
        PreservePvePolymorph(*player, *target, checkingSpell) || !target->isTargetableForAttack() ||
        !player->IsValidAttackTarget(target))
        return false;
    auto now = MonotonicNow();
    auto owner = PveRunOwnershipStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(),
                                                       CapturePveActor(player, &ai), now);
    if (!owner || owner->ProfileId != map->GetId() || owner->Instance != map->GetInstanceId() ||
        owner->Difficulty != map->GetDifficulty())
        return false;
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, static_cast<std::uint8_t>(owner->Members.size()));
    if (!party || party->size() != owner->Members.size())
        return false;
    bool engaged = false;
    for (auto const& expected : owner->Members)
    {
        auto found = std::find_if(party->begin(), party->end(),
                                  [&](auto* member) { return member->GetGUID().GetRawValue() == expected.Actor.Guid; });
        auto* member = found != party->end() ? *found : nullptr;
        auto* memberAi = member ? sPlayerbotsMgr.GetLifecycleAI(member) : nullptr;
        if (!memberAi || memberAi->GetMaster() || CapturePveActor(member, memberAi) != expected.Actor ||
            member->GetSubGroup() != expected.Subgroup || memberAi->GetSupportState().IsPaused() ||
            memberAi->GetSupportState().ControlEpoch() != expected.ControlEpoch ||
            memberAi->GetSupportState().CaptureControlAuthority() != expected.ControlAuthority ||
            !SharedPveActorClaims()->Owns(owner->Control, expected.Actor.Guid))
            return false;
        if (rescue)
        {
            if (member == player && expected.AssignedRole != Role::Damage)
                return false;
            continue;
        }
        // Both actual combat and this exact native threat source are required. Merely sharing a
        // current target, nearby hostile, encounter state or same entry cannot authorize a pull.
        if (!member->IsAlive())
            continue;
        auto hasNativeSource = [&](Unit* body)
        {
            if (!body->IsInCombat() || !target->IsEngagedBy(body))
                return false;
            auto const& threatened = body->GetThreatMgr().GetThreatenedByMeList();
            auto source = threatened.find(target->GetGUID());
            return source != threatened.end() && source->second && source->second->GetOwner() == target;
        };
        if (hasNativeSource(member))
            engaged = true;
        auto* guardian = EncounterHelpers::FindNativeMainGuardian(*member);
        if (guardian && guardian->InSamePhase(player) && hasNativeSource(guardian))
            engaged = true;
    }
    // Paired boss_keleseth.cpp uses NullCreatureAI for 23965. Its hostility is proven by
    // the prisoner's actual 48400 caster, summon owner and native Keleseth encounter, not threat.
    if (rescue)
        return owner->Members.size() == 5 && SelectUtgardeKeepRescueTarget(&ai) == target;

    if (rift && owner->Members.size() == 5 && NexRift::Select(ai) == target)
        return true;
    return engaged && WarderDamageReady(*player, *target);
}

// Existing self-defense remains valid during arrival/control transitions. New hostile NPC
// targets need the current owned-party native combat source; combat alone is not a pull grant.
bool CanContinueInstanceNpcCombat(PlayerbotAI& ai, Unit const* target, std::uint32_t checkingSpell = 0)
{
    auto* player = ai.GetBot();
    if (!player || !target)
        return false;
    if (IsUkTombCandidate(target))
        return IsOwnedPartyCombatTarget(ai, target, checkingSpell);

    if (!target->IsCreature() || target->IsControlledByPlayer() || !target->IsAlive())
        return true;  // Preserve the existing player/pet/corpse policies.
    if (!target->IsInWorld() || target->FindMap() != player->FindMap() || !target->InSamePhase(player) ||
        PreservePvePolymorph(*player, *target, checkingSpell) || !target->isTargetableForAttack() ||
        !player->IsValidAttackTarget(target))
        return false;
    if (!WarderDamageReady(*player, *target))
        return false;
    if (player->IsAlive() && player->IsInCombat() && target->IsEngagedBy(player))
    {
        auto const& threatened = player->GetThreatMgr().GetThreatenedByMeList();
        auto source = threatened.find(target->GetGUID());
        if (source != threatened.end() && source->second && source->second->GetOwner() == target)
            return true;
    }
    return IsOwnedPartyCombatTarget(ai, target, checkingSpell);
}

bool IsDirectHostileNpcSpell(Player& player, SpellInfo const& info, Unit* target)
{
    return target && target->IsCreature() && (!target->IsControlledByPlayer() || IsUkTombCandidate(target)) &&
           target->IsAlive() && !info.IsPositive() && !info.IsTargetingArea() &&
           (info.GetExplicitTargetMask() & TARGET_FLAG_UNIT_MASK) && !player.IsFriendlyTo(target) &&
           std::all_of(std::begin(info.Effects), std::end(info.Effects),
                       [](auto const& effect) { return !effect.Effect || effect.ChainTarget <= 1; });
}

// Spell.cpp: SearchAreaTargets and WorldObjectSpellAreaTargetCheck include native
// combat reach for player -> creature source-area effects. Checking centres against
// the DBC radius alone misses large idle creatures. Inspect only current map cells.
struct UkAreaCheck
{
    PlayerbotAI& Ai;
    Acore::WorldObjectSpellAreaTargetCheck& InArea;
    std::size_t Visited = 0;
    bool Found = false;
    bool Unsafe = false;

    template <class Container>
    void Scan(Container& objects)
    {
        for (auto it = objects.begin(); it != objects.end() && !Unsafe; ++it)
        {
            auto* unit = it->GetSource();
            if (++Visited > 256 || !unit)
            {
                Unsafe = true;
                return;
            }
            if (!unit->IsInWorld() || !unit->IsAlive() || !unit->InSamePhase(Ai.GetBot()) || !InArea(unit))
                continue;
            if (unit->HasBreakableByDamageCrowdControlAura() || !IsOwnedPartyCombatTarget(Ai, unit))
            {
                Unsafe = true;
                return;
            }
            Found = true;
        }
    }

    void Visit(CreatureMapType& objects) { Scan(objects); }
    void Visit(PlayerMapType& objects) { Scan(objects); }
    template <class Ignored>
    void Visit(GridRefMgr<Ignored>&)
    {
    }
};

bool AllowUkArea(PlayerbotAI& ai, SpellInfo const& info)
{
    auto* player = ai.GetBot();
    auto root = sSpellMgr->GetFirstSpellInChain(info.Id);
    // spell_mage.cpp: Living Bomb looks single-target but explodes on removal.
    if (root == 44457 || info.Id == 55359 || info.Id == 55360)
        return false;
    bool chain = std::any_of(std::begin(info.Effects), std::end(info.Effects),
                             [](auto const& effect) { return effect.Effect && effect.ChainTarget > 1; });
    if (!chain && !info.IsAffectingArea())
        return true;
    if (info.IsPositive() && std::none_of(std::begin(info.Effects), std::end(info.Effects),
                                          [](auto const& effect)
                                          {
                                              return effect.Effect == SPELL_EFFECT_SCHOOL_DAMAGE ||
                                                     effect.Effect == SPELL_EFFECT_PERSISTENT_AREA_AURA ||
                                                     (effect.Effect && effect.TriggerSpell);
                                          }))
        return true;
    // Ground, delayed, chained and triggered effects cannot be proven from
    // this pre-cast point. Only checked instant caster-centred effects are admitted.
    if (chain || info.IsChanneled() || info.CalcCastTime() || info.Speed > 0 || !IsPveRunWaiting(ai))
        return false;
    float radius = 0;
    bool damagingOrHostile = false;
    bool const warrior = info.SpellFamilyName == SPELLFAMILY_WARRIOR;
    for (auto const& effect : info.Effects)
    {
        if (!effect.Effect)
            continue;
        bool const source =
            effect.TargetA.GetTarget() == TARGET_SRC_CASTER && effect.TargetB.GetTarget() == TARGET_UNIT_SRC_AREA_ENEMY;
        // For Shockwave check the entire enclosing circle even if the player turns before dispatch.
        bool const wave = warrior && info.Id == 46968 && effect.TargetA.GetTarget() == TARGET_UNIT_CONE_ENEMY_104 &&
                          !effect.TargetB.GetTarget();
        // SpellEffects::EffectSchoolDMG reads the untargeted third effect as the AP coefficient.
        if (warrior && info.Id == 46968 && &effect == &info.Effects[EFFECT_2] && effect.Effect == SPELL_EFFECT_DUMMY &&
            !effect.TargetA.GetTarget() && !effect.TargetB.GetTarget() && !effect.TriggerSpell)
            continue;
        if ((!source && !wave) || effect.TriggerSpell)
            return false;
        if (effect.Effect == SPELL_EFFECT_SCHOOL_DAMAGE)
            damagingOrHostile = true;
        else if (effect.Effect == SPELL_EFFECT_APPLY_AURA)
        {
            if (warrior &&
                (effect.ApplyAuraName == SPELL_AURA_MOD_MELEE_HASTE ||
                 effect.ApplyAuraName == SPELL_AURA_MOD_ATTACK_POWER || effect.ApplyAuraName == SPELL_AURA_MOD_TAUNT ||
                 effect.ApplyAuraName == SPELL_AURA_MOD_DECREASE_SPEED ||
                 (wave && effect.ApplyAuraName == SPELL_AURA_MOD_STUN)))
                damagingOrHostile = true;
            else if (effect.ApplyAuraName != SPELL_AURA_MOD_ROOT)
                return false;
        }
        else
            return false;
        auto native = effect.CalcRadius(player);
        if (!std::isfinite(native) || native <= 0 || native > 30)
            return false;
        // Spell.cpp SelectImplicitAreaTargets (TARGET_UNIT_SRC_AREA_ENEMY)
        // and SelectImplicitConeTargets add the live caster leeway after
        // CalcRadius has applied spell modifiers, including Arctic Reach.
        // Object.cpp GetLeewayBonusRadius also consults native movement
        // speed. Do not infer this bonus from the last position delta.
        float const leeway = player->GetLeewayBonusRadius();
        if (!std::isfinite(leeway) || leeway < 0 || !std::isfinite(native + leeway))
            return false;
        radius = std::max(radius, native + leeway);
    }
    if (!damagingOrHostile)
        return false;
    Acore::WorldObjectSpellAreaTargetCheck inArea(radius, player, player, player, &info, TARGET_CHECK_ENEMY, nullptr,
                                                  Acore::WorldObjectSpellAreaTargetSearchReason::Area,
                                                  TARGET_REFERENCE_TYPE_SRC);
    UkAreaCheck check{ai, inArea};
    Cell::VisitObjects(player->GetPositionX(), player->GetPositionY(), player->FindMap(), check,
                       radius + SPELL_SEARCHER_COMPENSATION);
    return check.Found && !check.Unsafe;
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

bool StopPvePolymorphAttack(Unit& actor)
{
    if (!actor.IsInWorld() || actor.IsDuringRemoveFromWorld() || actor.GetMapId() != 574 || !actor.GetInstanceId() ||
        !actor.IsAlive() || actor.GetCharmerGUID())
        return false;
    auto possible = [&](Unit const* target)
    {
        return target && target->IsCreature() && !target->IsControlledByPlayer() && target->IsInWorld() &&
               target->FindMap() == actor.FindMap() && (target->GetEntry() == 24082 || target->IsPolymorphed());
    };
    auto targetOf = [&](Spell* cast) -> Unit*
    {
        if (!cast || !cast->m_targets.GetUnitTargetGUID().IsCreature())
            return nullptr;
        auto* unit = actor.GetMap()->GetCreature(cast->m_targets.GetUnitTargetGUID());
        return possible(unit) && cast->m_targets.GetUnitTarget() == unit ? unit : nullptr;
    };
    auto* victim = actor.GetVictim();
    auto* repeat = actor.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
    auto* ranged = targetOf(repeat);
    auto* cast = actor.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    auto const* info = cast ? cast->GetSpellInfo() : nullptr;
    // Only interrupt an unlaunched Frostbolt or Waterbolt. Never cancel a
    // control spell, support channel, or a projectile that has already left.
    auto* bolt = info && !cast->IsTriggered() && cast->getState() == SPELL_STATE_PREPARING &&
                         (info->Id == 31707 || (info->GetFirstRankSpell() && info->GetFirstRankSpell()->Id == 116))
                     ? targetOf(cast)
                     : nullptr;
    if (!possible(victim) && !ranged && !bolt)
        return false;
    auto* owner = actor.GetCharmerOrOwnerPlayerOrPlayerItself();
    if (!owner || !owner->IsInWorld() || owner->FindMap() != actor.FindMap() || owner->IsBeingTeleported() ||
        owner->IsDuringRemoveFromWorld() || !owner->GetGroup() ||
        (&actor != owner && (owner->GetPetGUID() != actor.GetGUID() || actor.GetOwnerGUID() != owner->GetGUID())))
        return false;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(owner);
    if (!ai || ai->GetSupportState().IsPaused() || HasDirectControl(*ai) || !IsPveRunWaiting(*ai))
        return false;
    bool stopped = false;
    if (bolt && PreservePvePolymorph(*owner, *bolt))
    {
        actor.InterruptSpell(CURRENT_GENERIC_SPELL);
        stopped = actor.GetCurrentSpell(CURRENT_GENERIC_SPELL) != cast;
    }
    if (ranged && actor.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) == repeat && PreservePvePolymorph(*owner, *ranged))
    {
        actor.InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
        stopped |= actor.GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) != repeat;
    }
    // Unit::AttackStop also cancels the queued next melee swing.
    if (actor.GetVictim() == victim && possible(victim) && PreservePvePolymorph(*owner, *victim))
        stopped |= actor.AttackStop();
    return stopped;
}

bool IsOwnedOnyxiaGuardCombat(PlayerbotAI& ai, Unit const& target, std::uint64_t mainTank, std::uint64_t victim)
{
    auto* player = ai.GetBot();
    if (!player || !player->GetGroup() || !mainTank || !victim || player->GetMapId() != 249 ||
        player->GetMap()->GetDifficulty() > RAID_DIFFICULTY_25MAN_NORMAL || target.GetEntry() != 36561 ||
        !IsPveRunWaiting(ai) || !IsOwnedPartyCombatTarget(ai, &target))
        return false;
    auto owner = PveRunOwnershipStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(),
                                                       CapturePveActor(player, &ai), MonotonicNow());
    if (!owner || owner->ProfileId != 249 || owner->State != PveRunState::Running ||
        owner->Instance != player->GetInstanceId() || owner->Difficulty != player->GetMap()->GetDifficulty() ||
        owner->Members.size() != (owner->Difficulty ? 25u : 10u))
        return false;
    auto assigned = [&](std::uint64_t id)
    {
        for (auto const& member : owner->Members)
            if (member.Actor.Guid == id)
                return member.AssignedRole;
        return Role::Unknown;
    };
    return mainTank != player->GetGUID().GetRawValue() && assigned(mainTank) == Role::Tank &&
           assigned(player->GetGUID().GetRawValue()) == Role::Tank &&
           (assigned(victim) == Role::Damage || assigned(victim) == Role::Healer);
}

Creature* FindOwnedOnyxiaWarderAssist(PlayerbotAI& ai)
{
    auto* mage = ai.GetBot();
    if (!mage || !mage->IsInWorld() || mage->GetMapId() != 249 || mage->getClass() != CLASS_MAGE ||
        !mage->GetGroup() || !mage->GetInstanceId() || mage->GetVictim() ||
        mage->GetMap()->GetSpawnMode() > 1 || ai.GetSupportState().IsPaused() || !IsPveRunWaiting(ai))
        return nullptr;
    auto owner = PveRunOwnershipStore::Instance().Read(mage->GetGroup()->GetGUID().GetRawValue(),
                                                       CapturePveActor(mage, &ai), MonotonicNow());
    if (!owner || owner->State != PveRunState::Running || owner->ProfileId != 249 || owner->ProfileVersion != 1 ||
        owner->Instance != mage->GetInstanceId() || owner->Difficulty != mage->GetMap()->GetDifficulty() ||
        owner->Members.size() != (owner->Difficulty ? 25u : 10u))
        return nullptr;
    auto source = EncounterHelpers::CurrentNativeTankSource(mage);
    if (!source || !source->ExplicitMain || source->Main.IsEmpty() || source->Members.size() != owner->Members.size())
        return nullptr;
    auto assigned = [&](ObjectGuid guid, Role role)
    {
        return std::any_of(owner->Members.begin(), owner->Members.end(), [&](auto const& member)
                           { return member.Actor.Guid == guid.GetRawValue() && member.AssignedRole == role; });
    };
    if (!assigned(mage->GetGUID(), Role::Damage) || !assigned(source->Main, Role::Tank))
        return nullptr;
    for (auto const& member : source->Members)
    {
        auto* tank = member.Actor;
        if (tank->GetGUID() != source->Main)
            continue;
        // Match IsOwnedPartyCombatTarget and the paired core ThreatManager. Neither
        // a nearby patrol nor the tank's selected (but unengaged) NPC can start an attack.
        auto const& threats = tank->GetThreatMgr().GetThreatenedByMeList();
        if (threats.size() != 1 || !threats.begin()->second)
            return nullptr;
        auto* warder = threats.begin()->second->GetOwner();
        // PlayerbotAI::CastSpell leaves UNIT_FIELD_TARGET on the spell recipient when
        // there was no previous selection. Only the exact same engaged Warder may continue.
        if (!warder || (mage->GetTarget() && mage->GetTarget() != warder->GetGUID()) ||
            warder->GetEntry() != 12129 || warder->GetSpawnId() < 12550 ||
            warder->GetSpawnId() > 12553 || warder->GetVictim() != tank ||
            warder->GetThreatMgr().GetLastVictim() != tank || !IsOwnedPartyCombatTarget(ai, warder))
            return nullptr;
        return warder;
    }
    return nullptr;
}

bool AllowPveGuardianAttack(PlayerbotAI& ai, Unit const* target)
{
    if (!HasPveAutomaticRunHold(ai))
        return true;
    return target && CanContinueInstanceNpcCombat(ai, target);
}

bool AllowPveRunWaitingSpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    if (HasDirectControl(ai))
        return true;
    if (!HasPveAutomaticRunHold(ai))
        return !HoldOrdinaryWarderBolt(ai, spell, target);
    auto* player = ai.GetBot();
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (player->getClass() == CLASS_MAGE && player->GetMapId() == 249 && target && target->GetEntry() == 12129 &&
        info && info->GetFirstRankSpell() && info->GetFirstRankSpell()->Id == 116)
    {
        auto* warder = target->ToCreature();
        if (warder && warder->GetSpawnId() >= 12550 && warder->GetSpawnId() <= 12553 &&
            (warder->FindMap() != player->FindMap() || !WarderDamageReady(*player, *warder) ||
             !HasWarderBoltBudget(*player, *warder, spell)))
            return false;
    }
    // A party target can become available before the caster personally
    // enters combat. Apply the same hostile footprint veto on either side
    // of that transition. Passing the scan never grants a precombat cast.
    if (player->IsAlive() && (player->getClass() == CLASS_MAGE || player->getClass() == CLASS_WARRIOR) &&
        player->FindMap() && player->GetMapId() == 574 && player->GetInstanceId() &&
        (!info || ((info->SpellFamilyName == SPELLFAMILY_MAGE || info->SpellFamilyName == SPELLFAMILY_WARRIOR) &&
                   (player->IsInCombat() || !info->IsPositive()) && !AllowUkArea(ai, *info))))
        return false;
    if (player->IsAlive() && player->IsInCombat())
    {
        if (info && player->getClass() == CLASS_MAGE && player->FindMap() && player->GetMapId() == 574 &&
            player->GetInstanceId() && target && target->IsCreature() && target->FindMap() == player->FindMap() &&
            target->GetEntry() >= 24078 && target->GetEntry() <= 24080)
        {
            auto root = sSpellMgr->GetFirstSpellInChain(spell);
            if (root == 44614 || root == 133 || spell == 47610)
            {
                auto const& ledger = target->GetThreatMgr();
                auto* victim = ledger.GetLastVictim();
                auto* tank = victim ? victim->ToPlayer() : nullptr;
                if (!tank || !tank->IsInWorld() || !tank->IsAlive() || !player->GetGroup() ||
                    tank->GetGroup() != player->GetGroup() || tank->FindMap() != player->FindMap() ||
                    !tank->InSamePhase(player) || !PlayerbotAI::IsTank(tank) ||
                    !PveForgeBurstRoom(target->GetVictim() == tank && target->IsInCombatWith(tank),
                                       ledger.GetThreat(tank), ledger.GetThreat(player)))
                    return false;
            }
        }
        if (info && player->getClass() == CLASS_WARRIOR)
        {
            auto root = sSpellMgr->GetFirstSpellInChain(spell);
            if ((root == 100 || root == 20252) && HoldPveForgeChase(ai, target))
                return false;
        }
        if (player->FindMap() && player->GetInstanceId() && info && IsDirectHostileNpcSpell(*player, *info, target))
            return CanContinueInstanceNpcCombat(ai, target, spell);
        return true;  // Area/chain, self/support, player/pet/corpse and outdoor policies remain separate.
    }
    if (spell == PveHeroicThrow)
        return info && target && IsPveRunWaiting(ai) && IsPveForgeThrowDispatch(ai, *target);
    if (info && target && (info->GetExplicitTargetMask() & TARGET_FLAG_UNIT_MASK) && !info->IsTargetingArea() &&
        std::all_of(std::begin(info->Effects), std::end(info->Effects),
                    [](auto const& effect) { return !effect.Effect || effect.ChainTarget <= 1; }) &&
        IsOwnedPartyCombatTarget(ai, target, spell))
        return true;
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
               (dynamic_cast<AcceptResurrectAction*>(&action) && HasOriginalInstancePartyResurrectOffer(ai));
    if (HasDirectControl(ai))
        return true;
    if (!HasPveAutomaticRunHold(ai))
        return !ai.GetBot() || ai.GetBot()->GetMapId() != 249 || action.getName() != "frostbolt" ||
               !HoldOrdinaryWarderBolt(ai, action.GetSupportSpellId(), action.GetTarget());
    auto* player = ai.GetBot();
    if (player->IsAlive() && player->IsInCombat())
    {
        if (player->FindMap() && player->GetInstanceId())
        {
            // The noncombat engine can still be active on the tick a party member enters combat.
            // Keep outdoor status, destination selection and travel out of an owned instance.
            if (dynamic_cast<NewRpgBaseAction*>(&action) || dynamic_cast<StartRpgDoQuestAction*>(&action))
                return false;
            if (dynamic_cast<ReachMeleeAction*>(&action) && HoldPveForgeChase(ai, action.GetTarget()))
                return false;
            if (dynamic_cast<AttackAction*>(&action))
                return CanContinueInstanceNpcCombat(ai, action.GetTarget());
            auto spell = action.GetSupportSpellId();
            if (spell)
                return AllowPveRunWaitingSpell(ai, spell, action.GetTarget());
        }
        return true;
    }
    if (!player->IsAlive())
    {
        if (dynamic_cast<DeclineStaleResurrectAction*>(&action))
            return !FindStaleNativePartyResurrectCaster(ai).IsEmpty();
        if (dynamic_cast<AcceptResurrectAction*>(&action) && HasOriginalInstancePartyResurrectOffer(ai))
            return true;
        if (dynamic_cast<AutoReleaseSpiritAction*>(&action))
            return CanPveOwnedCorpseRelease(ai);
        // Only typed original-instance recovery may act. Self-resurrection/spirit-healer and
        // unrelated movement remain held; native release retains its own wait/handler checks.
        return dynamic_cast<FindCorpseAction*>(&action) && IsPveOwnedCorpseReturnCandidate(ai);
    }
    // Existing target cleanup must still leave the combat engine after native combat ends.
    // It stops attacks and clears selection; it cannot start a pull or grant movement.
    if (dynamic_cast<DropTargetAction*>(&action))
        return true;
    // A native guardian starts aggressive. Its existing new-pet setup must be able to
    // select passive/defensive while the owner waits; no autonomous aggressive stance.
    if (dynamic_cast<SetPetStanceAction*>(&action))
        return sPlayerbotAIConfig.DefaultPetStance == 0 || sPlayerbotAIConfig.DefaultPetStance == 1;
    if ((dynamic_cast<AttackFrostTombAction*>(&action) || dynamic_cast<AttackDalronnAction*>(&action) ||
         dynamic_cast<MeleeAction*>(&action) || dynamic_cast<DpsAssistAction*>(&action) ||
         dynamic_cast<TankAssistAction*>(&action)) &&
        IsOwnedPartyCombatTarget(ai, action.GetTarget()))
        return true;
    if (dynamic_cast<NexusOpeningAction*>(&action))
        return HasNexusOpening(ai);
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
    if (dynamic_cast<PveOpeningPullAction*>(&action))
        return HasPveOpeningPullTask(ai);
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

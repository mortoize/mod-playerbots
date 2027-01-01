/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GroupSupportAi.h"

#include "AiObjectContext.h"
#include "Creature.h"
#include "CurrentTargetValue.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "Item.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PlayerbotTextMgr.h"
#include "PveCommand.h"
#include "PveOnyxiaWarderContact.h"
#include "PveOnyxiaWarderPolicy.h"
#include "PveRouteApproach.h"
#include "PveRunActionGuard.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "SupportNames.h"
#include "ThreatManager.h"
#include "Util.h"
#include "WorldSession.h"

#include <cmath>

namespace PlayerbotPve
{
namespace
{
SupportTask const* CurrentTask(PlayerbotAI& ai)
{
    auto const& state = ai.GetSupportState();
    auto const& intent = state.Intent();
    return intent && intent->Origin == ExecutionOrigin::AssignedTask && state.Reservations()
               ? state.Reservations()->Find(intent->Token)
               : nullptr;
}

// GenericTriggers.h waits for 40 rage. Original Shield Slam rank 8 can be ready earlier.
// Only assist the assigned main tank against its single already-engaged Onyxian Warder.
constexpr uint32 WarderShieldSlam = 47488;

Creature* WarderSlamTarget(PlayerbotAI& ai)
{
    auto* tank = ai.GetBot();
    if (!tank || tank->getClass() != CLASS_WARRIOR || !tank->IsInWorld() || tank->GetMapId() != 249 ||
        !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !tank->GetInstanceId() ||
        !tank->IsAlive() || !tank->IsInCombat() || !tank->GetGroup() || !tank->GetSession() ||
        tank->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || tank->GetSession()->IsLoggingOut() ||
        tank->IsDuringRemoveFromWorld() || tank->IsBeingTeleported() || tank->GetCombatManager().HasPvPCombat() ||
        ai.GetMaster() || !ai.HasStrategy("prot", BOT_STATE_COMBAT) ||
        !ai.HasStrategy("group support", BOT_STATE_COMBAT) ||
        ai.HasStrategy("passive", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_COMBAT) ||
        ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) || tank->GetVehicle() || tank->GetCharmerGUID() ||
        tank->IsInFlight() || tank->isMoving() || !tank->IsStandState() || tank->IsNonMeleeSpellCast(false) ||
        tank->IsCrowdControlled() || tank->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PACIFIED | UNIT_FLAG_DISARMED) ||
        !tank->HasActiveSpell(WarderShieldSlam))
        return nullptr;
    auto* shield = tank->GetShield(true);
    if (!shield || shield->GetTemplate()->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
        return nullptr;
    auto guid = tank->GetGUID();
    auto& state = ai.GetSupportState();
    if (state.IsPaused() || state.DueIntent() || !state.Reservations() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic) ||
        PlayerbotAdmin::IsBlocked(guid) || PlayerbotAdmin::IsHeld(guid) || PlayerbotAdmin::IsSaving(guid))
        return nullptr;
    for (auto const& task : state.Reservations()->Snapshot(guid.GetRawValue()))
        if (!IsTerminal(task.State))
            return nullptr;

    auto const* info = sSpellMgr->GetSpellInfo(WarderShieldSlam);
    auto* history = tank->GetSpellHistory();
    if (!info || info->PowerType != POWER_RAGE || !history || !history->IsReady(info) ||
        history->HasGlobalCooldown(info))
        return nullptr;
    auto cost = ForecastSupportPower(*tank, *info);
    if (!cost || !cost->IsAffordable())
        return nullptr;
    auto const& threats = tank->GetThreatMgr().GetThreatenedByMeList();
    if (threats.size() != 1 || !threats.begin()->second)
        return nullptr;
    auto* warder = threats.begin()->second->GetOwner();
    auto mode = tank->GetMap()->GetSpawnMode();
    if (!warder || mode > 1 || warder->FindMap() != tank->FindMap() || !warder->InSamePhase(tank) ||
        !warder->IsInWorld() || warder->IsDuringRemoveFromWorld() || warder->GetEntry() != 12129 ||
        warder->GetSpawnId() < 12550 || warder->GetSpawnId() > 12553 || !warder->GetCreatureTemplate() ||
        warder->GetCreatureTemplate()->Entry != (mode ? 36572u : 12129u) || warder->GetCharmerOrOwnerGUID() ||
        !warder->IsAlive() || warder->IsEvadingAttacks() || !warder->IsInCombatWith(tank) ||
        warder->GetVictim() != tank || warder->GetThreatMgr().GetLastVictim() != tank ||
        !tank->IsValidAttackTarget(warder, info) || !tank->IsWithinMeleeRange(warder) ||
        !tank->HasInArc(float(M_PI), warder) || !tank->IsWithinLOSInMap(warder))
        return nullptr;
    auto* current = ai.GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
    if (current != warder || (tank->GetVictim() && tank->GetVictim() != warder))
        return nullptr;
    auto& store = GroupRosterStore::Instance();
    auto roster = store.Snapshot(tank->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    if (!roster || !roster->Raid || roster->RaidDifficulty != mode || roster->Members.size() > (mode ? 25u : 10u) ||
        state.Reservations()->Context().WorldRosterRevision != roster->Revision)
        return nullptr;
    constexpr auto mask = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE;
    bool main = false;
    for (auto const& member : roster->Members)
        if (member.Flags & MEMBER_FLAG_MAINTANK)
        {
            if (main || member.Guid != guid.GetRawValue() || member.Kind != RosterMemberKind::Bot ||
                member.SessionEpoch != tank->GetSession()->GetSessionEpoch() ||
                (member.Roles & mask) != lfg::PLAYER_ROLE_TANK)
                return nullptr;
            main = true;
        }
    return main && store.IsCurrent(roster->GroupGuid, roster->Revision, MonotonicNow(), roster->Authority)
               ? warder
               : nullptr;
}

class WarderSlamTrigger : public Trigger
{
public:
    explicit WarderSlamTrigger(PlayerbotAI* ai) : Trigger(ai, "warder shield slam", 0) {}
    bool IsActive() override { return WarderSlamTarget(*botAI) != nullptr; }
};

class WarderSlamAction : public Action
{
public:
    explicit WarderSlamAction(PlayerbotAI* ai) : Action(ai, "warder shield slam") {}
    uint32 GetSupportSpellId() override { return WarderShieldSlam; }
    Unit* GetTarget() override { return WarderSlamTarget(*botAI); }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override
    {
        auto* target = GetTarget();
        return target && SupportExecutionPolicy::AllowAction(*botAI, *this) &&
               SupportExecutionPolicy::AllowSpell(*botAI, WarderShieldSlam, target) &&
               botAI->CanCastSpell(WarderShieldSlam, target);
    }
    bool Execute(Event) override
    {
        if (!isPossible())
            return false;
        auto* target = GetTarget();
        return target && botAI->CastSpell(WarderShieldSlam, target);
    }
};

// Paired core ThreatManager.cpp tracks each victim separately. Check every participant
// against the live main tank, but charge the pending critical hit only to this mage.
constexpr uint32 WarderFrostbolt = 42842;

Creature* WarderBoltTarget(PlayerbotAI& ai)
{
    auto* mage = ai.GetBot();
    if (!mage || mage->getClass() != CLASS_MAGE || !mage->IsInWorld() || mage->GetMapId() != 249 ||
        !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !mage->GetInstanceId() ||
        !mage->IsAlive() || !mage->GetGroup() || !mage->GetSession() || mage->GetSession()->IsLoggingOut() ||
        mage->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || mage->IsDuringRemoveFromWorld() ||
        mage->IsBeingTeleported() || mage->GetCombatManager().HasPvPCombat() || ai.GetMaster() ||
        !ai.HasStrategy("frost", BOT_STATE_COMBAT) || !ai.HasStrategy("group support", BOT_STATE_COMBAT) ||
        ai.HasStrategy("passive", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_COMBAT) ||
        ai.HasStrategy("passive", BOT_STATE_NON_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        mage->GetVehicle() || mage->GetCharmerGUID() || mage->IsInFlight() || mage->isMoving() ||
        !mage->IsStandState() || mage->IsNonMeleeSpellCast(true, false, false, false, false) ||
        mage->IsCrowdControlled() || mage->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SILENCED) ||
        !mage->HasActiveSpell(WarderFrostbolt) || mage->GetThreatMgr().HasRedirects() ||
        mage->HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT))
        return nullptr;
    auto* value = ai.GetAiObjectContext()->GetValue<Unit*>("current target");
    auto* current = value ? value->Get() : nullptr;
    auto* warder = current ? current->ToCreature() : nullptr;
    if (!current)
    {
        // An unresolved prior selection still belongs to the caller. Never overwrite it.
        auto* selection = dynamic_cast<CurrentTargetValue*>(value);
        if (!selection || selection->HasSelection())
            return nullptr;
        warder = FindOwnedOnyxiaWarderAssist(ai);
    }
    auto mode = mage->GetMap()->GetSpawnMode();
    if (!warder || mode > 1 || warder->FindMap() != mage->FindMap() || !warder->InSamePhase(mage) ||
        !warder->IsInWorld() || warder->IsDuringRemoveFromWorld() || warder->GetEntry() != 12129 ||
        warder->GetSpawnId() < 12550 || warder->GetSpawnId() > 12553 || !warder->GetCreatureTemplate() ||
        warder->GetCreatureTemplate()->Entry != (mode ? 36572u : 12129u) || warder->GetCharmerOrOwnerGUID() ||
        !warder->IsAlive() || warder->IsEvadingAttacks() || warder->HasAuraType(SPELL_AURA_MOD_TAUNT) ||
        (mage->GetVictim() && mage->GetVictim() != warder))
        return nullptr;
    auto guid = mage->GetGUID();
    auto& state = ai.GetSupportState();
    if (state.IsPaused() || state.DueIntent() || !state.Reservations() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic) ||
        PlayerbotAdmin::IsBlocked(guid) || PlayerbotAdmin::IsHeld(guid) || PlayerbotAdmin::IsSaving(guid))
        return nullptr;
    for (auto const& task : state.Reservations()->Snapshot(guid.GetRawValue()))
        if (!IsTerminal(task.State))
            return nullptr;

    auto& ledger = warder->GetThreatMgr();
    auto* victim = ledger.GetLastVictim();
    auto* tank = victim ? victim->ToPlayer() : nullptr;
    if (!tank || tank == mage || warder->GetVictim() != tank || !warder->IsInCombatWith(tank) ||
        ledger.GetFixateTarget() || tank->HasAuraType(SPELL_AURA_MOD_TOTAL_THREAT))
        return nullptr;
    for (Player* actor : {mage, tank})
        for (auto const& entry : actor->GetThreatMgr().GetThreatenedByMeList())
            if (!entry.second || entry.second->GetOwner() != warder)
                return nullptr;

    auto& store = GroupRosterStore::Instance();
    auto roster = store.Snapshot(mage->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    if (!roster || !roster->Raid || roster->RaidDifficulty != mode || roster->Members.size() > (mode ? 25u : 10u) ||
        state.Reservations()->Context().WorldRosterRevision != roster->Revision ||
        ledger.GetThreatListSize() > roster->Members.size())
        return nullptr;
    auto const lead = ledger.GetThreat(tank);
    if (!std::isfinite(lead) || lead <= 0)
        return nullptr;
    constexpr auto mask = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE;
    bool main = false;
    bool assigned = false;
    for (auto const& member : roster->Members)
    {
        if (member.Flags & MEMBER_FLAG_MAINTANK)
        {
            if (main || member.Guid != tank->GetGUID().GetRawValue() || (member.Roles & mask) != lfg::PLAYER_ROLE_TANK)
                return nullptr;
            main = true;
        }
        if (member.Guid == guid.GetRawValue())
            assigned = member.Kind == RosterMemberKind::Bot && (member.Roles & mask) == lfg::PLAYER_ROLE_DAMAGE &&
                       member.SessionEpoch == mage->GetSession()->GetSessionEpoch();
    }
    if (!main || !assigned)
        return nullptr;
    for (auto const* ref : ledger.GetUnsortedThreatList())
    {
        auto* peer = ref && ref->GetVictim() ? ref->GetVictim()->ToPlayer() : nullptr;
        if (!peer || !ref->IsOnline() || !peer->IsInWorld() || !peer->IsAlive() || !peer->GetSession() ||
            peer->GetGroup() != mage->GetGroup() || peer->FindMap() != mage->FindMap() || !peer->InSamePhase(mage) ||
            peer->GetCharmerGUID() || peer->IsBeingTeleported() || peer->GetSession()->IsLoggingOut())
            return nullptr;
        bool known = false;
        for (auto const& member : roster->Members)
            if (member.Guid == peer->GetGUID().GetRawValue())
            {
                auto origin = peer->GetSession()->GetSessionOrigin();
                known = member.SessionEpoch == peer->GetSession()->GetSessionEpoch() &&
                        ((member.Kind == RosterMemberKind::Human && origin == SessionOrigin::HumanClient) ||
                         (member.Kind == RosterMemberKind::Bot && origin == SessionOrigin::Headless));
                break;
            }
        auto const threat = ledger.GetThreat(peer);
        if (!known || !std::isfinite(threat) || threat < 0 || (peer != tank && threat >= lead))
            return nullptr;
    }
    auto const* info = sSpellMgr->GetSpellInfo(WarderFrostbolt);
    auto* history = mage->GetSpellHistory();
    if (!info || info->PowerType != POWER_MANA || !history || !history->IsReady(info) ||
        history->HasGlobalCooldown(info) || !mage->IsValidAttackTarget(warder, info) ||
        !OnyxiaWarder::ObserveSpellReach(*mage, *warder, *info, false))
        return nullptr;
    auto cost = ForecastSupportPower(*mage, *info);
    return cost && cost->IsAffordable() && HasWarderBoltBudget(*mage, *warder, WarderFrostbolt) &&
                   store.IsCurrent(roster->GroupGuid, roster->Revision, MonotonicNow(), roster->Authority)
               ? warder
               : nullptr;
}

class WarderBoltTrigger : public Trigger
{
public:
    explicit WarderBoltTrigger(PlayerbotAI* ai) : Trigger(ai, "warder frostbolt", 0) {}
    bool IsActive() override { return WarderBoltTarget(*botAI) != nullptr; }
};

class WarderBoltAction : public Action
{
public:
    explicit WarderBoltAction(PlayerbotAI* ai) : Action(ai, "warder frostbolt") {}
    uint32 GetSupportSpellId() override { return WarderFrostbolt; }
    Unit* GetTarget() override { return WarderBoltTarget(*botAI); }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override
    {
        auto* target = GetTarget();
        return target && SupportExecutionPolicy::AllowAction(*botAI, *this) &&
               SupportExecutionPolicy::AllowSpell(*botAI, WarderFrostbolt, target) &&
               botAI->CanCastSpell(WarderFrostbolt, target);
    }
    bool Execute(Event) override
    {
        if (!isPossible())
            return false;
        auto* target = GetTarget();
        return target && botAI->CastSpell(WarderFrostbolt, target);
    }
};

constexpr uint32 WarderFlashHeal = 48071;

bool AvailableWarderHealer(PlayerbotAI& ai, Player& tank, Creature& warder)
{
    auto& priest = *ai.GetBot();
    auto& state = ai.GetSupportState();
    if (!priest.IsAlive() || priest.getClass() != CLASS_PRIEST || !priest.HasActiveSpell(WarderFlashHeal) ||
        priest.GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai.GetMaster() || state.IsPaused() ||
        ai.HasStrategy("stay", BOT_STATE_COMBAT) || ai.HasStrategy("stay", BOT_STATE_NON_COMBAT) ||
        !ai.ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT) || !state.Reservations() || state.DueIntent() ||
        !ai.HasStrategy("group support", priest.IsInCombat() ? BOT_STATE_COMBAT : BOT_STATE_NON_COMBAT) ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic) ||
        priest.GetCombatManager().HasPvPCombat() || priest.GetVehicle() || priest.GetCharmerGUID() ||
        priest.IsInFlight() || priest.isMoving() || !priest.IsStandState() || priest.IsNonMeleeSpellCast(false) ||
        priest.IsCrowdControlled() || PlayerbotAdmin::IsBlocked(priest.GetGUID()) ||
        PlayerbotAdmin::IsHeld(priest.GetGUID()) || PlayerbotAdmin::IsSaving(priest.GetGUID()))
        return false;
    for (auto const& task : state.Reservations()->Snapshot(priest.GetGUID().GetRawValue()))
        if (!IsTerminal(task.State))
            return false;
    // HasWarderHealBudget already requires native spell and global cooldown readiness.
    // Reject silenced casters and invalid assists before GUID order can suppress a backup.
    auto const* info = sSpellMgr->GetSpellInfo(WarderFlashHeal);
    if (!info ||
        (info->PreventionType == SPELL_PREVENTION_TYPE_SILENCE && priest.HasUnitFlag(UNIT_FLAG_SILENCED)) ||
        !priest.IsValidAssistTarget(&tank))
        return false;
    auto budget = ForecastSupportPower(priest, *info);
    return budget && budget->IsAffordable() && HasWarderHealBudget(priest, tank, warder);
}

Player* WarderHealTarget(PlayerbotAI& ai)
{
    auto* bot = ai.GetBot();
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !bot || !bot->IsInWorld() ||
        bot->GetMapId() != 249 || !bot->GetGroup() || bot->getClass() != CLASS_PRIEST ||
        !bot->HasActiveSpell(WarderFlashHeal))
        return nullptr;
    auto& store = GroupRosterStore::Instance();
    auto roster = store.Snapshot(bot->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
    auto mode = bot->GetMap()->GetSpawnMode();
    if (!roster || !roster->Raid || mode > 1 || roster->RaidDifficulty != mode ||
        roster->Members.size() > (mode ? 25u : 10u))
        return nullptr;

    constexpr auto mask = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE;
    auto resolve = [&](GroupRosterMember const& member) -> Player*
    {
        auto* p = ObjectAccessor::GetPlayer(*bot, ObjectGuid(member.Guid));
        if (!p || !p->IsInWorld() || p->IsDuringRemoveFromWorld() || p->IsBeingTeleported() || !p->GetSession() ||
            p->GetSession()->IsLoggingOut() || p->GetSession()->GetSessionEpoch() != member.SessionEpoch ||
            p->GetGroup() != bot->GetGroup() || p->GetSubGroup() != member.Subgroup || !p->InSamePhase(bot))
            return nullptr;
        return p;
    };
    Player* tank = nullptr;
    for (auto const& m : roster->Members)
        if (m.Flags & MEMBER_FLAG_MAINTANK)
        {
            if (tank || (m.Roles & mask) != lfg::PLAYER_ROLE_TANK || !(tank = resolve(m)))
                return nullptr;
        }
    if (!tank || !tank->IsAlive() || tank->GetHealth() >= tank->GetMaxHealth() ||
        tank->GetCombatManager().HasPvPCombat() || !bot->IsFriendlyTo(tank))
        return nullptr;
    auto const& threats = tank->GetThreatMgr().GetThreatenedByMeList();
    if (threats.size() != 1 || !threats.begin()->second)
        return nullptr;
    auto* enemy = threats.begin()->second->GetOwner();
    if (!enemy || enemy->GetEntry() != 12129)
        return nullptr;

    // Snapshot order is GUID order. A human or bot direct heal already in flight takes precedence.
    PlayerbotAI* selected = nullptr;
    for (auto const& m : roster->Members)
    {
        auto* p = resolve(m);
        if (!p)
            return nullptr;
        auto* cast = p->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (cast && cast->m_targets.GetUnitTargetGUID() == tank->GetGUID() &&
            cast->GetSpellInfo()->HasEffect(SPELL_EFFECT_HEAL))
            return nullptr;
        if (selected || m.Kind != RosterMemberKind::Bot || (m.Roles & mask) != lfg::PLAYER_ROLE_HEALER)
            continue;
        auto* candidate = sPlayerbotsMgr.GetLifecycleAI(p);
        if (candidate && ai.GetSupportState().Reservations() &&
            ai.GetSupportState().Reservations()->Context().WorldRosterRevision == roster->Revision &&
            candidate->GetSupportState().Reservations() == ai.GetSupportState().Reservations() &&
            AvailableWarderHealer(*candidate, *tank, *enemy))
            selected = candidate;
    }
    return selected == &ai && store.IsCurrent(roster->GroupGuid, roster->Revision, MonotonicNow(), roster->Authority)
               ? tank
               : nullptr;
}

class WarderHealTrigger : public Trigger
{
public:
    explicit WarderHealTrigger(PlayerbotAI* ai) : Trigger(ai, "warder tank heal", 0) {}
    bool IsActive() override { return WarderHealTarget(*botAI) != nullptr; }
};

class WarderHealAction : public Action
{
public:
    explicit WarderHealAction(PlayerbotAI* ai) : Action(ai, "warder tank heal") {}
    uint32 GetSupportSpellId() override { return WarderFlashHeal; }
    Unit* GetTarget() override { return WarderHealTarget(*botAI); }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override
    {
        auto* target = GetTarget();
        return target && SupportExecutionPolicy::AllowAction(*botAI, *this) &&
               SupportExecutionPolicy::AllowSpell(*botAI, WarderFlashHeal, target) &&
               botAI->CanCastSpell(WarderFlashHeal, target);
    }
    bool Execute(Event) override
    {
        if (!isPossible())
            return false;
        auto* target = GetTarget();
        return target && botAI->CastSpell(WarderFlashHeal, target);
    }
};
}  // namespace

bool HasTargetlessWarderAction(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !player->IsInWorld() || player->GetMapId() != 249 || !player->GetGroup() ||
        !ai.HasStrategy("group support", BOT_STATE_COMBAT))
        return false;
    if (player->getClass() == CLASS_PRIEST)
        return WarderHealTarget(ai) != nullptr;
    return player->getClass() == CLASS_MAGE && WarderBoltTarget(ai) != nullptr;
}

Action* GroupSupportActionContext::WarderSlam(PlayerbotAI* ai) { return new WarderSlamAction(ai); }
Action* GroupSupportActionContext::WarderBolt(PlayerbotAI* ai) { return new WarderBoltAction(ai); }
Trigger* GroupSupportTriggerContext::WarderSlam(PlayerbotAI* ai) { return new WarderSlamTrigger(ai); }
Trigger* GroupSupportTriggerContext::WarderBolt(PlayerbotAI* ai) { return new WarderBoltTrigger(ai); }
Action* GroupSupportActionContext::WarderHeal(PlayerbotAI* ai) { return new WarderHealAction(ai); }
Trigger* GroupSupportTriggerContext::WarderHeal(PlayerbotAI* ai) { return new WarderHealTrigger(ai); }

Event AssignedSupportDueTrigger::Check()
{
    auto const& intent = botAI->GetSupportState().DueIntent();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !intent)
        return Event();
    Event event(getName());
    event.SetExecutionIntent(intent);
    return event;
}

void GroupSupportStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("assigned support due", {NextAction("assigned support cast", ACTION_RAID)}));
    // Devastate starts at HIGH + 2. Its Sunder Armor and melee alternatives
    // gain 0.003 each. Keep the assigned tank's affordable slam above that
    // chain while leaving defensive stance, shouts and emergency tasks ahead.
    triggers.push_back(new TriggerNode("warder shield slam", {NextAction("warder shield slam", ACTION_HIGH + 3)}));
    // CombatStrategy also queues reach spell at HIGH. A ready, range-checked
    // bolt must win that tie without preempting emergency actions.
    triggers.push_back(new TriggerNode("warder frostbolt", {NextAction("warder frostbolt", ACTION_HIGH + 1)}));
    triggers.push_back(new TriggerNode("warder tank heal", {NextAction("warder tank heal", ACTION_RAID - 1.0f)}));
    triggers.push_back(new TriggerNode("pve entry muster", {NextAction("pve entry muster", 4.0f)}));
    // Verified quiet cohort steps follow provisioning and precede optional party buff cycles.
    // The route observer still stops every member for physical health deficits or native hazards.
    triggers.push_back(new TriggerNode("pve route approach", {NextAction("pve route approach", 22.0f)}));
    triggers.push_back(new TriggerNode("pve nexus opening", {NextAction("pve nexus opening", 23.0f)}));
    triggers.push_back(new TriggerNode("pve opening pull", {NextAction("pve opening pull", 21.5f)}));
    triggers.push_back(new TriggerNode("pve prepare water", {NextAction("pve prepare water", 25.0f)}));
    triggers.push_back(new TriggerNode("pve supply water", {NextAction("pve supply water", 24.0f)}));
    triggers.push_back(new TriggerNode("pve prepare food", {NextAction("pve prepare food", 23.5f)}));
    triggers.push_back(new TriggerNode("pve supply food", {NextAction("pve supply food", 23.0f)}));
}

bool AssignedSupportCastAction::isUseful()
{
    return sPlayerbotAIConfig.GroupSupportEnabled && CurrentTask(*botAI) &&
           SupportExecutionPolicy::CheckScope(*botAI).Allowed;
}

uint32 AssignedSupportCastAction::GetSupportSpellId()
{
    auto const* task = CurrentTask(*botAI);
    return task ? KnownSupportSpell(*bot, task->Family) : 0;
}

Unit* AssignedSupportCastAction::GetTarget()
{
    auto const* task = CurrentTask(*botAI);
    if (!task || !task->TargetGuid)
        return nullptr;
    Unit* target = ObjectAccessor::GetUnit(*bot, ObjectGuid(task->TargetGuid));
    if (task->TargetSessionEpoch && (!target || !target->IsPlayer() || !target->ToPlayer()->GetSession() ||
                                     target->ToPlayer()->GetSession()->GetSessionEpoch() != task->TargetSessionEpoch))
        return nullptr;
    return target && target->GetMap() == bot->GetMap() && bot->InSamePhase(target) ? target : nullptr;
}

bool AssignedSupportCastAction::isPossible()
{
    auto const* task = CurrentTask(*botAI);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    if (!definition || definition->Mode == AbilityMode::Item || definition->Mode == AbilityMode::SelfResurrection)
        return false;
    Unit* target = GetTarget();
    auto spell = GetSupportSpellId();
    if (definition->Mode == AbilityMode::Resurrection &&
        (!target || !target->IsPlayer() || target->IsAlive() || target->ToPlayer()->isResurrectRequested() ||
         target->ToPlayer()->HasPreventResurectionAura()))
        return false;
    return spell && target && SupportExecutionPolicy::AllowSpell(*botAI, spell, target) &&
           botAI->CanCastSpell(spell, target);
}

bool AssignedSupportCastAction::Execute(Event)
{
    if (!isUseful() || !isPossible())
        return false;
    auto spell = GetSupportSpellId();
    Unit* target = GetTarget();
    return spell && target && botAI->CastSpell(spell, target);
}

bool PveCommandAction::Execute(Event event)
{
    auto const authority = botAI->GetSupportState().Intent();
    if (!authority || authority->Origin != ExecutionOrigin::AuthorizedManual ||
        !SupportExecutionPolicy::CheckScope(*botAI).Allowed)
        return false;
    Player* issuer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(authority->IssuerGuid));
    if (!issuer)
        return false;
    auto localized = [](std::string key, std::string fallback, std::map<std::string, std::string> placeholders = {})
    {
        return PlayerbotTextMgr::instance().GetBotTextOrDefault(std::move(key), std::move(fallback),
                                                                std::move(placeholders));
    };
    auto reply = [&](std::string key, std::string fallback, std::map<std::string, std::string> placeholders = {})
    { bot->Whisper(localized(std::move(key), std::move(fallback), std::move(placeholders)), LANG_UNIVERSAL, issuer); };
    auto reasonText = [&](SupportReason reason) {
        return localized("pve_reason_" + std::to_string(static_cast<unsigned>(reason)),
                         std::string(SupportName(reason)));
    };
    auto command = ParsePveCommand(event.getParam());
    auto& support = botAI->GetSupportState();
    if (command.Kind == PveCommandKind::Invalid)
    {
        reply(
            "pve_usage",
            "PvE: status | explain | pause | resume | release | assign <family> <self|player> [delay seconds: 0-120]");
        return false;
    }
    if (command.Kind == PveCommandKind::Status || command.Kind == PveCommandKind::Explain)
    {
        auto ledger = GroupSupportMgr::Instance().Bind(*botAI);
        auto mode = support.IsPaused() ? localized("pve_paused", "paused") : localized("pve_active", "active");
        reply("pve_status", "PvE support: <mode>; map=<map>; instance=<instance>",
              {{"<mode>", mode},
               {"<map>", std::to_string(bot->GetMapId())},
               {"<instance>", std::to_string(bot->GetInstanceId())}});
        auto tasks = ledger ? ledger->Snapshot(support.Identity().Guid) : std::vector<SupportTask>{};
        if (tasks.empty())
            reply("pve_no_tasks", "No assigned support tasks.");
        std::size_t count = 0;
        for (auto const& task : tasks)
        {
            if (++count > 10)
                break;
            auto const* definition = FindSupportAbility(task.Family);
            auto state = localized("pve_state_" + std::to_string(static_cast<unsigned>(task.State)),
                                   std::string(SupportName(task.State)));
            auto outcome = localized("pve_outcome_" + std::to_string(static_cast<unsigned>(task.Outcome)),
                                     std::string(SupportName(task.Outcome)));
            reply("pve_task", "#<id> <ability>: <state>/<outcome>; <reason>; recipients=<count>; evidence=<evidence>",
                  {{"<id>", std::to_string(task.Token.Id)},
                   {"<ability>", definition ? std::string(definition->Code) : "?"},
                   {"<state>", state},
                   {"<outcome>", outcome},
                   {"<reason>", reasonText(task.Reason)},
                   {"<count>", std::to_string(task.ObservedRecipients.size())},
                   {"<evidence>", std::to_string(task.ObservedEvidence)}});
            if (command.Kind == PveCommandKind::Explain)
                reply("pve_explain",
                      "Target=<target>; expected recipients=<count>; minimum pulses=<pulses>; duration=<coverage>",
                      {{"<target>", std::to_string(task.TargetGuid)},
                       {"<count>", std::to_string(task.Recipients.size())},
                       {"<pulses>", std::to_string(task.MinimumPulses)},
                       {"<coverage>", task.CoverageWindow.IsValid()
                                          ? localized("pve_duration_required", "required")
                                          : localized("pve_application_only", "application only")}});
        }
        return true;
    }
    auto const issuerGuid = issuer->GetGUID();
    Group* group = bot->GetGroup();
    if ((!botAI->GetMaster() || botAI->GetMaster()->GetGUID() != issuerGuid) &&
        (!group || group->GetLeaderGUID() != issuerGuid))
    {
        reply("pve_requires_control", "PvE changes require the bot controller or an authorized group leader.");
        return false;
    }
    if (command.Kind == PveCommandKind::Pause || command.Kind == PveCommandKind::Resume)
    {
        bool const paused = command.Kind == PveCommandKind::Pause;
        if (!support.SetPaused(paused))
            return false;
        if (paused)
            reply("pve_pause_done", "PvE support tasks paused and released.");
        else
            reply("pve_resume_done", "PvE support tasks resumed.");
        return true;
    }
    if (command.Kind == PveCommandKind::Release)
    {
        auto ledger = GroupSupportMgr::Instance().Bind(*botAI);
        auto count = ledger ? ledger->CancelActor(support.Identity(), SupportReason::Cancelled) : 0;
        support.SetDueIntent({});
        reply("pve_release_done", "Released support tasks: <count>", {{"<count>", std::to_string(count)}});
        return true;
    }
    Unit* target = nullptr;
    if (command.Target == "self")
        target = bot;
    else if (normalizePlayerName(command.Target))
        for (auto const& reference : bot->GetMap()->GetPlayers())
            if (Player* player = reference.GetSource(); player && player->GetName() == command.Target)
            {
                target = player;
                break;
            }
    if (!target)
    {
        reply("pve_target_invalid", "PvE assignment target must be self or the name of a player on this map.");
        return false;
    }
    auto now = MonotonicNow();
    Milliseconds begin = now + static_cast<Milliseconds>(command.DelaySeconds) * 1000;
    SupportRequest request;
    request.Family = command.Family;
    request.TargetGuid = target->GetGUID().GetRawValue();
    request.CastWindow = {begin, begin + 3000};
    request.EffectWindow = {begin, begin + 20000};
    auto result = GroupSupportMgr::Instance().Schedule(*botAI, request, authority);
    if (!result.Decision.Allowed)
    {
        reply("pve_assignment_rejected", "PvE assignment rejected: <reason>",
              {{"<reason>", reasonText(result.Decision.Reason)}});
        return false;
    }
    reply("pve_assignment_reserved", "Reserved support task #<id>. Effect confirmation is pending.",
          {{"<id>", std::to_string(result.Token.Id)}});
    return true;
}
}  // namespace PlayerbotPve

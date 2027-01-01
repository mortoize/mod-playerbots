/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticTankExternal.h"
#include "EncounterCastObserver.h"
#include "EncounterTargetPolicy.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "NativeMapParty.h"
#include "NativeResurrectRequest.h"
#include "Pet.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveDeathOrigin.h"
#include "PveEntranceMuster.h"
#include "PveGroundMovement.h"
#include "PveReadinessRuntime.h"
#include "PveRestDelay.h"
#include "PveRunActionGuard.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellScript.h"
#include "SupportAbilityCatalog.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

using namespace PlayerbotPve;

namespace
{
constexpr std::uint32_t ManaTideOuterPulse = 39610;

bool ObservesCurrentMap(std::shared_ptr<SupportEffectObserver> const& observer, Unit const* owner)
{
    return observer && owner && owner->IsInWorld() &&
           observer == GroupSupportMgr::Instance().Observer(owner->FindMap());
}

void DirtyPveReadiness(Player* player)
{
    if (!player)
        return;
    if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
        ai->GetSupportState().RevokePveAuthority();
    PveReadinessStore::Instance().MarkDirty(player->GetGUID().GetRawValue());
}

class playerbots_party_resurrect_offer_observer : public SpellScript
{
    PrepareSpellScript(playerbots_party_resurrect_offer_observer);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->HasEffect(SPELL_EFFECT_RESURRECT) || info->HasEffect(SPELL_EFFECT_RESURRECT_NEW));
    }
    void BeforeOffer(SpellMissInfo missInfo)
    {
        _source.reset();
        if (missInfo != SPELL_MISS_NONE)
            return;
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        auto* target = GetHitPlayer();
        // These are the spell's native map-owned hit callbacks, not a later packet replay.
        if (caster && target && caster->FindMap() == target->FindMap())
            _source = BeginNativePartyResurrectOffer(*target, *caster, GetSpellInfo()->Id);
    }
    void AfterOffer()
    {
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        auto* target = GetHitPlayer();
        if (_source && caster && target && caster->FindMap() == target->FindMap())
            CommitNativePartyResurrectOffer(*target, *caster, *_source);
        _source.reset();
    }
    void Register() override
    {
        BeforeHit += BeforeSpellHitFn(playerbots_party_resurrect_offer_observer::BeforeOffer);
        AfterHit += SpellHitFn(playerbots_party_resurrect_offer_observer::AfterOffer);
    }
    std::optional<NativePartyResurrectOffer> _source;
};

class playerbots_support_heal_observer : public SpellScript
{
    PrepareSpellScript(playerbots_support_heal_observer);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->HasEffect(SPELL_EFFECT_HEAL) || info->HasEffect(SPELL_EFFECT_HEAL_PCT) ||
                        info->HasEffect(SPELL_EFFECT_HEAL_MAX_HEALTH));
    }

    bool Load() override
    {
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        return caster && sPlayerbotsMgr.GetLifecycleAI(caster);
    }

    void ObserveHeal()
    {
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        if (caster && GetHitHeal() > 0)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Healed(caster, GetSpell(), GetHitUnit(), GetHitHeal());
    }

    void Register() override { AfterHit += SpellHitFn(playerbots_support_heal_observer::ObserveHeal); }
};

class playerbots_support_aura_observer : public SpellScript
{
    PrepareSpellScript(playerbots_support_aura_observer);

    bool Validate(SpellInfo const* info) override { return info && IsDirectSupportAura(info->Id); }

    bool Load() override
    {
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        if (!caster || !sPlayerbotsMgr.GetLifecycleAI(caster))
            return false;
        _observer = GroupSupportMgr::Instance().Observer(caster->GetMap());
        return bool(_observer);
    }

    void ObserveAura()
    {
        auto* caster = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        if (ObservesCurrentMap(_observer, caster))
            _observer->AuraHit(caster, GetSpell(), GetHitUnit(), GetHitAura());
    }

    void Register() override { AfterHit += SpellHitFn(playerbots_support_aura_observer::ObserveAura); }

    // Keep the map incarnation that admitted this spell, including delayed hits.
    std::shared_ptr<SupportEffectObserver> _observer;
};

class playerbots_support_direct_aura_lifecycle : public AuraScript
{
    PrepareAuraScript(playerbots_support_direct_aura_lifecycle);

    bool Validate(SpellInfo const* info) override { return info && IsDirectSupportAura(info->Id); }

    bool Load() override
    {
        auto* owner = GetUnitOwner();
        if (!owner || !owner->IsPlayer())
            return false;
        _observer = owner->IsInWorld() ? GroupSupportMgr::Instance().Observer(owner->FindMap()) : nullptr;
        return true;
    }

public:
    // This state belongs to the exact UnitAura instance. A manual reapply can reuse the same
    // Aura pointer, so retire the automatic claim before any callback can inspect it.
    std::uintptr_t ShieldCookie = 0;

private:
    void Applied(AuraEffect const*, AuraEffectHandleModes mode)
    {
        if ((mode & AURA_EFFECT_HANDLE_REAPPLY) && GetTarget() == GetUnitOwner())
            ShieldCookie = 0;
        // A departed recipient is retired by the previous map's own update.
        // Never mutate that observer from this aura's new map or during login.
        auto current =
            GetTarget()->IsInWorld() ? GroupSupportMgr::Instance().Observer(GetTarget()->FindMap()) : nullptr;
        if (current)
            current->AuraApplied(GetTarget(), GetAura());
        _observer = std::move(current);
    }

    void Removed(AuraEffect const*, AuraEffectHandleModes)
    {
        if (ObservesCurrentMap(_observer, GetTarget()))
            _observer->AuraRemoved(GetTarget(), GetAura());
    }

    void Register() override
    {
        AfterEffectApply += AuraEffectApplyFn(playerbots_support_direct_aura_lifecycle::Applied, EFFECT_ALL,
                                              SPELL_AURA_ANY, AURA_EFFECT_HANDLE_REAL_OR_REAPPLY_MASK);
        AfterEffectRemove += AuraEffectRemoveFn(playerbots_support_direct_aura_lifecycle::Removed, EFFECT_ALL,
                                                SPELL_AURA_ANY, AURA_EFFECT_HANDLE_REAL);
    }

    std::shared_ptr<SupportEffectObserver> _observer;
};

class playerbots_support_threat_source : public SpellScript
{
    PrepareSpellScript(playerbots_support_threat_source);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->Id == 34477 || info->Id == 57934) &&
               info->Effects[EFFECT_0].Effect == SPELL_EFFECT_REDIRECT_THREAT &&
               info->Effects[EFFECT_1].ApplyAuraName == SPELL_AURA_DUMMY;
    }

    bool Load() override
    {
        if (GetCaster())
            _observer = GroupSupportMgr::Instance().Observer(GetCaster()->GetMap());
        return bool(_observer);
    }

    void ObserveSource()
    {
        if (!ObservesCurrentMap(_observer, GetCaster()))
            return;

        if (GetHitUnit() == GetCaster() && GetHitAura())
            _source = reinterpret_cast<std::uintptr_t>(GetHitAura());

        _observer->ThreatSourceHit(GetCaster()->ToPlayer(), GetSpell(), GetHitUnit(), GetHitAura());
    }

    void ObserveRedirect()
    {
        // Both instant hit callbacks have completed, regardless of explicit-target and caster hit order.
        if (_source && ObservesCurrentMap(_observer, GetCaster()))
            _observer->RedirectApplied(GetCaster()->ToPlayer(), GetSpell(), _source);
    }

    void Register() override
    {
        AfterHit += SpellHitFn(playerbots_support_threat_source::ObserveSource);
        AfterCast += SpellCastFn(playerbots_support_threat_source::ObserveRedirect);
    }

    std::uintptr_t _source = 0;

    std::shared_ptr<SupportEffectObserver> _observer;
};

class playerbots_support_threat_source_aura : public AuraScript
{
    PrepareAuraScript(playerbots_support_threat_source_aura);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->Id == 34477 || info->Id == 57934) &&
               info->Effects[EFFECT_0].Effect == SPELL_EFFECT_REDIRECT_THREAT &&
               info->Effects[EFFECT_1].ApplyAuraName == SPELL_AURA_DUMMY;
    }

    bool Load() override
    {
        // A source aura can predate support binding and survive map ownership changes.
        // Keep its lifecycle hook even when no observer exists at creation time.
        auto* owner = GetUnitOwner();
        if (!owner || !owner->IsPlayer() || GetCasterGUID() != owner->GetGUID())
            return false;
        _observer = owner->IsInWorld() ? GroupSupportMgr::Instance().Observer(owner->FindMap()) : nullptr;
        return true;
    }

    void Applied(AuraEffect const*, AuraEffectHandleModes)
    {
        auto current =
            GetTarget()->IsInWorld() ? GroupSupportMgr::Instance().Observer(GetTarget()->FindMap()) : nullptr;
        if (current)
            current->ThreatSourceChanged(GetTarget(), GetAura(), false);
        _observer = std::move(current);
    }

    void Removed(AuraEffect const*, AuraEffectHandleModes)
    {
        if (ObservesCurrentMap(_observer, GetTarget()))
            _observer->ThreatSourceChanged(GetTarget(), GetAura(), true,
                                           GetTargetApplication()->GetRemoveMode() == AURA_REMOVE_BY_DEFAULT);
    }

    void Register() override
    {
        AfterEffectApply += AuraEffectApplyFn(playerbots_support_threat_source_aura::Applied, EFFECT_1,
                                              SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL_OR_REAPPLY_MASK);
        AfterEffectRemove += AuraEffectRemoveFn(playerbots_support_threat_source_aura::Removed, EFFECT_1,
                                                SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
    }

    std::shared_ptr<SupportEffectObserver> _observer;
};

class playerbots_support_threat_proc : public SpellScript
{
    PrepareSpellScript(playerbots_support_threat_proc);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->Id == 35079 || info->Id == 57933 || info->Id == 59628);
    }

    bool Load() override
    {
        if (GetCaster())
            _observer = GroupSupportMgr::Instance().Observer(GetCaster()->GetMap());
        return bool(_observer);
    }

    void CaptureSource()
    {
        _ticket = ObservesCurrentMap(_observer, GetCaster()) ? _observer->TakeThreatProc(GetSpell()) : std::nullopt;
    }

    void ObserveProc()
    {
        if (_ticket && ObservesCurrentMap(_observer, GetCaster()))
            _observer->ThreatProcHit(*_ticket, GetSpell(), GetHitUnit(), GetHitAura());
    }

    void Register() override
    {
        BeforeCast += SpellCastFn(playerbots_support_threat_proc::CaptureSource);
        AfterHit += SpellHitFn(playerbots_support_threat_proc::ObserveProc);
    }

    std::shared_ptr<SupportEffectObserver> _observer;
    std::optional<ThreatProcTicket> _ticket;
};

class playerbots_support_heal_pulse_observer : public SpellScript
{
    PrepareSpellScript(playerbots_support_heal_pulse_observer);

    bool Validate(SpellInfo const* info) override
    {
        return info && (info->HasEffect(SPELL_EFFECT_HEAL) || info->HasEffect(SPELL_EFFECT_HEAL_PCT) ||
                        info->HasEffect(SPELL_EFFECT_HEAL_MAX_HEALTH));
    }

    void CapturePulse()
    {
        _ticket.reset();
        if (GetCaster())
            if (auto observer = GroupSupportMgr::Instance().Observer(GetCaster()->GetMap()))
                _ticket = observer->TakeHealPulse(GetSpell());
    }

    void ObserveHeal()
    {
        if (_ticket && GetCaster() && GetHitHeal() > 0)
            if (auto observer = GroupSupportMgr::Instance().Observer(GetCaster()->GetMap()))
                observer->HealedPulse(*_ticket, GetSpell(), GetHitUnit(), GetHitHeal());
    }

    void Register() override
    {
        BeforeCast += SpellCastFn(playerbots_support_heal_pulse_observer::CapturePulse);
        AfterHit += SpellHitFn(playerbots_support_heal_pulse_observer::ObserveHeal);
    }

    std::optional<HealPulseTicket> _ticket;
};

class PlayerbotPveSpellObserver : public AllSpellScript
{
public:
    PlayerbotPveSpellObserver()
        : AllSpellScript("PlayerbotPveSpellObserver",
                         {ALLSPELLHOOK_CAN_PREPARE, ALLSPELLHOOK_ON_SPELL_CHECK_CAST, ALLSPELLHOOK_ON_PREPARE,
                          ALLSPELLHOOK_ON_CAST, ALLSPELLHOOK_ON_CAST_CANCEL})
    {
    }

    bool CanPrepare(Spell* spell, SpellCastTargets const*, AuraEffect const* source) override
    {
        if (!spell || !spell->GetCaster())
            return true;
        Unit* caster = spell->GetCaster()->ToUnit();
        auto id = spell->GetSpellInfo()->Id;
        if (caster && (id == ManaTideOuterPulse || SupportResourceForPulse(id) ||
                       (source && SupportResourceForSpell(source->GetId()))))
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->PulsePreparing(caster, spell, source);
        // The native SpellEvent owns rejected casts only after this hook. Reject in CheckCast instead.
        return true;
    }

    void OnSpellCheckCast(Spell* spell, bool strict, SpellCastResult& result) override
    {
        if (!spell || !spell->GetCaster() || result != SPELL_CAST_OK || spell->GetTriggeredByAuraSpellInfo())
            return;
        auto const* info = spell->GetSpellInfo();
        // Aura children keep native semantics. Raw triggered roots still spend their reserved resources.
        if (spell->IsTriggered() && !SupportResourceForSpell(info->Id) && !info->HasEffect(SPELL_EFFECT_SUMMON) &&
            !info->HasEffect(SPELL_EFFECT_SUMMON_PET) && !info->HasEffect(SPELL_EFFECT_DESTROY_ALL_TOTEMS))
            return;
        Player* caster = spell->GetCaster()->ToPlayer();
        if (!caster)
            return;
        if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
        {
            if (!observer->CheckCast(caster, spell, strict))
                result = SPELL_FAILED_NOT_READY;
        }
        else if (strict)
        {
            if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(caster))
            {
                // A client may already control the character while the lifecycle AI still
                // exists. Mirror SupportEffectObserver::CheckCast for unscoped human casts.
                auto const& intent = ai->GetSupportState().Intent();
                if (caster->GetSession() && caster->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient &&
                    !intent)
                    return;
                if (!SupportExecutionPolicy::AllowSpell(*ai, info->Id, spell->m_targets.GetUnitTarget(),
                                                        spell->m_CastItem))
                    result = SPELL_FAILED_NOT_READY;
            }
        }
    }

    void OnSpellPrepare(Spell* spell, Unit* caster, SpellInfo const* info) override
    {
        if (caster && caster->IsCreature() && info)
            GroupSupportMgr::Instance().EnemyCast(spell, EnemyCastLifecycle::Prepared);
        if (caster && caster->IsPlayer() && info)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Prepared(caster->ToPlayer(), spell);
    }

    void OnSpellCast(Spell* spell, Unit* caster, SpellInfo const* info, bool) override
    {
        if (caster && caster->IsCreature() && info)
        {
            if (info->Id == 49722)
                ObserveUkDrakeKnock(*caster);
            GroupSupportMgr::Instance().EnemyCast(spell, EnemyCastLifecycle::Executed);
        }
        if (caster && info &&
            (info->Id == ManaTideOuterPulse || SupportResourceForSpell(info->Id) || SupportResourceForPulse(info->Id) ||
             info->HasEffect(SPELL_EFFECT_HEAL) || info->HasEffect(SPELL_EFFECT_HEAL_PCT) ||
             info->HasEffect(SPELL_EFFECT_HEAL_MAX_HEALTH) ||
             (spell->IsTriggered() &&
              (info->HasEffect(SPELL_EFFECT_HEAL) || info->HasEffect(SPELL_EFFECT_ENERGIZE) ||
               info->HasEffect(SPELL_EFFECT_ENERGIZE_PCT) || info->HasEffect(SPELL_EFFECT_APPLY_AURA))) ||
             info->HasEffect(SPELL_EFFECT_SUMMON) || info->HasEffect(SPELL_EFFECT_SUMMON_PET) ||
             info->HasEffect(SPELL_EFFECT_DESTROY_ALL_TOTEMS)))
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Executed(caster, spell);
    }

    void OnSpellCastCancel(Spell* spell, Unit* caster, SpellInfo const* info, bool) override
    {
        if (caster && caster->IsCreature() && info)
            GroupSupportMgr::Instance().EnemyCast(spell, EnemyCastLifecycle::Cancelled);
        if (caster && caster->IsPlayer() && info)
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
                observer->Cancelled(caster->ToPlayer(), spell);
    }
};

class PlayerbotPvePlayerObserver : public PlayerScript
{
public:
    PlayerbotPvePlayerObserver()
        : PlayerScript(
              "PlayerbotPvePlayerObserver",
              {PLAYERHOOK_ON_SPELL_CAST, PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_PLAYER_RESURRECT,
               PLAYERHOOK_ON_AFTER_UPDATE, PLAYERHOOK_ON_LEARN_SPELL, PLAYERHOOK_ON_FORGOT_SPELL,
               PLAYERHOOK_ON_TALENTS_RESET, PLAYERHOOK_ON_AFTER_SPEC_SLOT_CHANGED, PLAYERHOOK_ON_LEVEL_CHANGED,
               PLAYERHOOK_ON_PLAYER_LEARN_TALENTS, PLAYERHOOK_ON_AFTER_SET_VISIBLE_ITEM_SLOT, PLAYERHOOK_ON_MAP_CHANGED,
               PLAYERHOOK_ON_BEFORE_LOGOUT, PLAYERHOOK_ON_PLAYER_ENTER_COMBAT, PLAYERHOOK_ON_PLAYER_LEAVE_COMBAT,
               PLAYERHOOK_ON_BIND_TO_INSTANCE})
    {
    }

    void OnPlayerLogin(Player* player) override { DirtyGroup(player); }
    void OnPlayerBindToInstance(Player* player, Difficulty, uint32, bool) override { DirtyPveReadiness(player); }
    void OnPlayerBeforeLogout(Player* player) override
    {
        if (player)
            if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                ai->GetSupportState().Revoke(SupportReason::StaleControl);
        DirtyGroup(player);
    }
    void OnPlayerLogout(Player* player) override
    {
        if (player && player->GetSession())
            RemovePveCorpseWorldportSession(player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch());
        DirtyGroup(player);
    }
    void OnPlayerAfterUpdate(Player* player, uint32) override
    {
        PublishRequestedPveReadiness(player);
        if (HasEncounterTargetPolicy(player))
            EnsureEncounterPetPolicy(player->GetGuardianPet());
        else if (player->GetPetGUID() && player->GetInstanceId() && IsPveActorClaimed(player->GetGUID().GetRawValue()))
            EnsureEncounterPetPolicy(EncounterHelpers::FindNativeMainGuardian(*player));
    }
    void OnPlayerLearnSpell(Player* player, uint32) override { DirtyReadiness(player); }
    void OnPlayerLearnTalents(Player* player, uint32, uint32, uint32) override { DirtyReadiness(player); }
    void OnPlayerForgotSpell(Player* player, uint32) override { DirtyReadiness(player); }
    void OnPlayerTalentsReset(Player* player, bool) override { DirtyReadiness(player); }
    void OnPlayerAfterSpecSlotChanged(Player* player, uint8) override { DirtyReadiness(player); }
    void OnPlayerLevelChanged(Player* player, uint8) override { DirtyReadiness(player); }
    void OnPlayerAfterSetVisibleItemSlot(Player* player, uint8, Item*) override { DirtyReadiness(player); }
    void OnPlayerMapChanged(Player* player) override { DirtyReadiness(player); }
    void OnPlayerEnterCombat(Player* player, Unit*) override { DirtyReadiness(player); }
    void OnPlayerLeaveCombat(Player* player) override { DirtyReadiness(player); }
    void OnPlayerResurrect(Player* player, float restorePercent, bool& applySickness) override
    {
        DirtyReadiness(player);
        if (player)
            if (auto observer = GroupSupportMgr::Instance().Observer(player->GetMap()))
                observer->Resurrected(player, restorePercent, applySickness);
    }

    void OnPlayerSpellCast(Player* caster, Spell* spell, bool) override
    {
        if (caster && spell && !spell->GetTriggeredByAuraSpellInfo() &&
            SupportResourceForSpell(spell->GetSpellInfo()->Id))
            if (auto observer = GroupSupportMgr::Instance().Observer(caster->GetMap()))
            {
                observer->Beginning(caster, spell);
                // Zero-time channels start in a later event and skip the native final CheckCast.
                if (!observer->CheckCast(caster, spell, false))
                    spell->cancel();
            }
    }

private:
    static void DirtyReadiness(Player* player) { DirtyPveReadiness(player); }

    static void DirtyGroup(Player* player)
    {
        DirtyReadiness(player);
        if (player)
            if (Group* group = player->GetGroup())
                GroupRosterStore::Instance().MarkDirty(group->GetGUID().GetRawValue());
    }
};

class PlayerbotPveUnitObserver : public UnitScript
{
public:
    PlayerbotPveUnitObserver()
        : UnitScript("PlayerbotPveUnitObserver", true,
                     {UNITHOOK_ON_AURA_APPLY, UNITHOOK_ON_AURA_REMOVE, UNITHOOK_ON_UNIT_DEATH, UNITHOOK_ON_UNIT_UPDATE,
                      UNITHOOK_ON_UNIT_SET_SHAPESHIFT_FORM})
    {
    }

    void OnUnitUpdate(Unit* unit, std::uint32_t diff) override
    {
        if (auto* player = unit ? unit->ToPlayer() : nullptr)
            UpdatePveGroundMovement(*player, diff);
        if (unit && (unit->IsPlayer() || unit->GetOwnerGUID().IsPlayer()) && unit->IsInWorld() &&
            unit->GetMapId() == 574 &&
            (unit->GetVictim() || unit->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) ||
             unit->GetCurrentSpell(CURRENT_GENERIC_SPELL)))
            StopPvePolymorphAttack(*unit);
    }

    void OnUnitSetShapeshiftForm(Unit* unit, std::uint8_t) override
    {
        DirtyPveReadiness(unit ? unit->ToPlayer() : nullptr);
    }

    void OnUnitDeath(Unit* unit, Unit*) override
    {
        if (unit)
        {
            DirtyPveReadiness(unit->ToPlayer());
            if (auto* player = unit->ToPlayer())
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                    ObservePveNativeDeath(*ai);
            GroupSupportMgr::Instance().EnemySourceDied(unit);
        }
    }

    void OnAuraApply(Unit* recipient, Aura* aura) override
    {
        if (recipient && recipient->IsInWorld() && aura && SupportResourceForAura(aura->GetId()))
            if (auto observer = GroupSupportMgr::Instance().Observer(recipient->GetMap()))
                observer->AuraApplied(recipient, aura);
    }

    void OnAuraRemove(Unit* recipient, AuraApplication* application, AuraRemoveMode mode) override
    {
        if (mode == AURA_REMOVE_BY_EXPIRE)
            if (auto* player = recipient ? recipient->ToPlayer() : nullptr)
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                    if (auto const* aura = application ? application->GetBase() : nullptr)
                        ObservePveRestAuraExpiry(*ai, *aura);
        Aura* aura = application ? application->GetBase() : nullptr;
        // A map observer or the original task can be retired while the native party aura still lives.
        if (recipient && recipient->IsPlayer() && aura && aura->GetId() == 642 &&
            aura->GetCasterGUID() == recipient->GetGUID() && aura->GetOwner() == recipient)
            CheckPartySacrifice(*recipient->ToPlayer(), aura);
        if (recipient && recipient->IsInWorld() && aura &&
            (SupportResourceForAura(aura->GetId()) || aura->GetId() == 16191 || aura->GetId() == 642))
            if (auto observer = GroupSupportMgr::Instance().Observer(recipient->GetMap()))
                observer->AuraRemoved(recipient, aura);
    }
};

class PlayerbotPveGroupObserver : public GroupScript
{
public:
    PlayerbotPveGroupObserver()
        : GroupScript("PlayerbotPveGroupObserver", {GROUPHOOK_ON_ADD_MEMBER, GROUPHOOK_ON_REMOVE_MEMBER,
                                                    GROUPHOOK_ON_CHANGE_LEADER, GROUPHOOK_ON_DISBAND})
    {
    }

    void OnAddMember(Group* group, ObjectGuid) override { Dirty(group); }
    void OnRemoveMember(Group* group, ObjectGuid, RemoveMethod, ObjectGuid, char const*) override { Dirty(group); }
    void OnChangeLeader(Group* group, ObjectGuid, ObjectGuid) override { Dirty(group); }
    void OnDisband(Group* group) override { Dirty(group); }

private:
    static void Dirty(Group* group)
    {
        if (group)
            GroupRosterStore::Instance().MarkDirty(group->GetGUID().GetRawValue());
    }
};
}  // namespace

bool PlayerbotPve::ArmPartySacrifice(Aura& redirect, Aura& shield)
{
    auto* script = redirect.GetScript<playerbots_support_direct_aura_lifecycle>("playerbots_support_aura_observer");
    if (!script || redirect.GetId() != 64205 || shield.GetId() != 642 || redirect.GetOwner() != shield.GetOwner() ||
        redirect.GetCasterGUID() != shield.GetCasterGUID() || shield.IsRemoved())
        return false;
    script->ShieldCookie = reinterpret_cast<std::uintptr_t>(&shield);
    return true;
}

void PlayerbotPve::CheckPartySacrifice(Player& owner, Aura const* removedShield)
{
    auto* redirect = owner.GetAura(64205, owner.GetGUID());
    if (!redirect || redirect->GetOwner() != &owner || redirect->IsRemoved())
        return;
    auto* script = redirect->GetScript<playerbots_support_direct_aura_lifecycle>("playerbots_support_aura_observer");
    if (!script || !script->ShieldCookie)
        return;

    if (removedShield)
    {
        if (script->ShieldCookie != reinterpret_cast<std::uintptr_t>(removedShield))
            return;
    }
    else if (redirect->GetDuration() > 0 &&
             script->ShieldCookie == reinterpret_cast<std::uintptr_t>(owner.GetAura(642, owner.GetGUID())) &&
             CoveredSacrificeCaster(owner, static_cast<uint32>(redirect->GetDuration())))
        return;

    script->ShieldCookie = 0;
    redirect->Remove();
}

void AddPlayerbotsPveHealObserverScript()
{
    RegisterSpellScript(playerbots_support_heal_observer);
    RegisterSpellAndAuraScriptPair(playerbots_support_aura_observer, playerbots_support_direct_aura_lifecycle);
    RegisterSpellAndAuraScriptPair(playerbots_support_threat_source, playerbots_support_threat_source_aura);
    RegisterSpellScript(playerbots_support_threat_proc);
    RegisterSpellScript(playerbots_support_heal_pulse_observer);
}

void AddPlayerbotsPveResurrectObserverScript() { RegisterSpellScript(playerbots_party_resurrect_offer_observer); }

void AddPlayerbotsPveCastObserverScripts()
{
    new PlayerbotPveSpellObserver();
    new PlayerbotPvePlayerObserver();
}

void AddPlayerbotsPveUnitObserverScript() { new PlayerbotPveUnitObserver(); }
void AddPlayerbotsPveGroupObserverScript() { new PlayerbotPveGroupObserver(); }

void AddPlayerbotsPveLfgObserverScript();

void AddPlayerbotsPveObserverScripts()
{
    AddEncounterTargetPolicyScripts();
    AddPlayerbotsPveLfgObserverScript();
    AddPlayerbotsPveHealObserverScript();
    AddPlayerbotsPveResurrectObserverScript();
    AddPlayerbotsPveCastObserverScripts();
    AddPlayerbotsPveUnitObserverScript();
    AddPlayerbotsPveGroupObserverScript();
}

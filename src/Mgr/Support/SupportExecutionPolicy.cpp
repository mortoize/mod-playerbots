/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportExecutionPolicy.h"

#include "Action.h"
#include "AutomaticDefensiveSupport.h"
#include "AutomaticManaSupport.h"
#include "AutomaticRebirth.h"
#include "AutomaticTankExternal.h"
#include "AutomaticThreatSupport.h"
#include "BotActivityRuntime.h"
#include "Event.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "GuardianCoveragePolicy.h"
#include "HeroismCoveragePolicy.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotSecurity.h"
#include "PoSActions.h"
#include "PoSTriggers.h"
#include "PveReadinessStore.h"
#include "PveRunActionGuard.h"
#include "PveWaterPreparation.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "ThreatRedirectWitness.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool CanDeliverHeroism(Player& caster, std::uint32_t spell, GroupRosterSnapshot const& roster,
                       std::span<std::uint64_t const> recipients)
{
    if (!IsHeroismSpell(spell) || !caster.GetSession() ||
        caster.GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !caster.IsAlive() ||
        !caster.IsInWorld() || caster.IsDuringRemoveFromWorld() || caster.IsBeingTeleported() || !caster.GetGroup() ||
        caster.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || roster.Members.size() > 40 || recipients.size() > 25)
        return false;
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    auto const* exhaustion = sSpellMgr->GetSpellInfo(57723);
    auto const* sated = sSpellMgr->GetSpellInfo(57724);
    if (!info || !exhaustion || !sated || exhaustion->GetDuration() != 600000 || sated->GetDuration() != 600000 ||
        !caster.HasActiveSpell(spell))
        return false;

    // Spell.dbc 32182 / 2825 target the raid, including other subgroups.
    // SpellInfoCorrections.cpp sets IGNORE_LINE_OF_SIGHT on both spells.
    float radius = 0.0f;
    for (auto const& effect : info->GetEffects())
    {
        if (effect.Effect != SPELL_EFFECT_APPLY_AURA || effect.TargetA.GetTarget() != TARGET_UNIT_CASTER_AREA_RAID)
            return false;
        auto value = ObserveSupportSpellRadius(caster, *info, effect.EffectIndex);
        if (!value || *value <= 0.0f)
            return false;
        if (!radius || *value < radius)
            radius = *value;
    }
    HeroismCoverage coverage;
    for (auto const& member : roster.Members)
    {
        auto* player = ObjectAccessor::GetPlayer(caster, ObjectGuid(member.Guid));
        if (!player || !player->IsInWorld() || player->GetMap() != caster.GetMap() || !player->IsAlive() ||
            !caster.InSamePhase(player) || !caster.IsWithinDistInMap(player, radius) || !caster.IsFriendlyTo(player))
            continue;
        auto* session = player->GetSession();
        if (!session || session->IsLoggingOut() || !member.SessionEpoch ||
            session->GetSessionEpoch() != member.SessionEpoch || player->GetGroup() != caster.GetGroup() ||
            member.Subgroup != player->GetSubGroup() || player->IsDuringRemoveFromWorld() ||
            player->IsBeingTeleported() || member.Kind == RosterMemberKind::Unknown ||
            (member.Kind == RosterMemberKind::Human && session->GetSessionOrigin() != SessionOrigin::HumanClient) ||
            (member.Kind == RosterMemberKind::Bot && session->GetSessionOrigin() != SessionOrigin::Headless))
            return false;
        auto status = ObserveHeroismStatus(*player);
        if (status == HeroismStatus::Available &&
            (player->IsImmunedToSpell(info, &caster) || player->IsImmunedToSpellEffect(info, EFFECT_0, &caster) ||
             player->IsImmunedToSpellEffect(info, EFFECT_2, &caster)))
            continue;
        coverage.Observe(status, player == &caster,
                         std::find(recipients.begin(), recipients.end(), member.Guid) != recipients.end());
    }
    return coverage.Allows(recipients.size()) && roster.Authority->load(std::memory_order_acquire);
}

namespace
{
// A client can attach between roster publication and a queued class action.
// The assigned path has its own live checks. A stale automatic action must not run on the client session.
bool LostAutomaticCaster(PlayerbotAI& ai, std::uint32_t spell)
{
    if ((spell != 16190 && spell != 34477 && spell != 57934 && spell != 64205 && !IsHeroismSpell(spell)) ||
        !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;

    auto const& state = ai.GetSupportState();
    if (!state.Reservations() || (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return false;

    auto* bot = ai.GetBot();
    return !bot || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
           bot->GetSession()->GetSessionEpoch() != state.Identity().SessionEpoch;
}

bool ConflictingClassGuardian(PlayerbotAI& ai, std::uint32_t spell)
{
    if (spell != 64205 || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;

    auto const& state = ai.GetSupportState();
    auto const& ledger = state.Reservations();
    auto* bot = ai.GetBot();
    if (!ledger || !bot || !bot->GetGroup() || !bot->GetCombatManager().HasPvECombat() ||
        bot->GetCombatManager().HasPvPCombat() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return false;

    // This guard only runs inside the bot AI. Never issue an ordinary cast after client attachment.
    if (!bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        bot->GetGroup()->GetGUID().GetRawValue() != ledger->Context().GroupGuid)
        return true;

    auto const now = MonotonicNow();
    auto roster = GroupRosterStore::Instance().Snapshot(ledger->Context().GroupGuid, now);
    if (!roster || roster->Revision != ledger->Context().WorldRosterRevision || !roster->Authority ||
        !roster->Authority->load(std::memory_order_acquire))
        return true;

    if (ReceivesDivineGuardian(*bot, *roster))
        return true;

    for (auto const& task : ledger->Snapshot())
    {
        if (!PendingGuardianOrder(task, now))
            continue;

        if (task.Family == AbilityFamily::DivineGuardian)
            return true;

        // A redirect alone protects the party. A different subgroup may have its own DSac.
        auto* owner = ObjectAccessor::GetPlayer(*bot, ObjectGuid(task.Token.Actor.Guid));
        if (!owner || !owner->GetSession() || owner->GetSession()->GetSessionEpoch() != task.Token.Actor.SessionEpoch ||
            owner->GetGroup() != bot->GetGroup() || owner->GetSubGroup() == bot->GetSubGroup() ||
            KnownSupportSpell(*owner, AbilityFamily::DivineGuardian))
            return true;
    }
    return false;
}

bool ConflictingClassHeroism(PlayerbotAI& ai, std::uint32_t spell)
{
    if (!IsHeroismSpell(spell) || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;
    auto const& state = ai.GetSupportState();
    auto const& ledger = state.Reservations();
    auto* bot = ai.GetBot();
    if (!bot || !bot->GetGroup() || !bot->GetCombatManager().HasPvECombat() || bot->GetCombatManager().HasPvPCombat() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return false;
    // Do not race a future assignment or an already active human cast, including
    // when the bot personally missed the original radius. Never issue a human cast.
    if (!ledger || ledger->Context().GroupGuid != bot->GetGroup()->GetGUID().GetRawValue() ||
        ledger->Context().MapId != bot->GetMapId() || ledger->Context().InstanceId != bot->GetInstanceId())
        return true;
    auto now = MonotonicNow();
    auto const& context = ledger->Context();
    auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, now);
    return !roster || roster->Revision != context.WorldRosterRevision ||
           !ledger
                ->CheckResource(HeroismGroupKey(context.GroupGuid), ExecutionIntent{}, state.Identity(),
                                state.ControlEpoch(), now)
                .Allowed ||
           !CanDeliverHeroism(*bot, spell, *roster, {});
}

bool ConflictingClassTide(PlayerbotAI& ai, std::uint32_t spell)
{
    if (spell != 16190 || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;

    auto& state = ai.GetSupportState();
    auto const& ledger = state.Reservations();
    auto* bot = ai.GetBot();
    if (!ledger || !bot || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        !bot->GetGroup() || !bot->GetCombatManager().HasPvECombat() || bot->GetCombatManager().HasPvPCombat() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return false;

    auto now = MonotonicNow();
    auto roster = GroupRosterStore::Instance().Snapshot(ledger->Context().GroupGuid, now);
    return !roster || roster->Revision != ledger->Context().WorldRosterRevision ||
           HasConflictingTideOrder(*bot, *roster, ledger->Snapshot(), now) || OverlapsActiveTide(*bot, *roster);
}

bool AllowBrandedSpell(PlayerbotAI& ai, std::uint32_t spell)
{
    auto const& intent = ai.GetSupportState().Intent();
    return (intent && intent->Origin == ExecutionOrigin::AuthorizedManual) || !HasNativeTyrannusBrand(ai.GetBot()) ||
           !IsNativeTyrannusBrandRisk(spell);
}

SupportReason EmergencyReason(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    Player* bot = ai.GetBot();
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !target || !target->IsPlayer() ||
        !target->ToPlayer()->GetSession() || !target->IsAlive() || target->GetMap() != bot->GetMap() ||
        !bot->InSamePhase(target) || !bot->IsFriendlyTo(target) || (!bot->IsInCombat() && !target->IsInCombat()) ||
        !target->GetMaxHealth() || !sPlayerbotAIConfig.CriticalHealth ||
        target->GetHealthPct() > std::min<std::uint32_t>(30, sPlayerbotAIConfig.CriticalHealth) || !info ||
        !bot->HasActiveSpell(spell) || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
        PlayerbotAdmin::IsSaving(bot->GetGUID()))
        return SupportReason::None;
    bool const heal =
        !info->IsChanneled() && (info->HasEffect(SPELL_EFFECT_HEAL) || info->HasEffect(SPELL_EFFECT_HEAL_PCT) ||
                                 info->HasEffect(SPELL_EFFECT_HEAL_MAX_HEALTH));
    auto const resource = SupportResourceForSpell(spell);
    bool const personal =
        target == bot && resource &&
        std::any_of(SupportAbilityDefinitions.begin(), SupportAbilityDefinitions.end(), [&](auto const& definition)
                    { return definition.CanonicalSpell == resource && definition.Personal; });
    bool const dispersion = target == bot && resource == FindSupportAbility(AbilityFamily::Dispersion)->CanonicalSpell;
    bool const external = resource && (resource == FindSupportAbility(AbilityFamily::PainSuppression)->CanonicalSpell ||
                                       resource == FindSupportAbility(AbilityFamily::GuardianSpirit)->CanonicalSpell);
    if (!heal && !personal && !external && !dispersion)
        return SupportReason::None;
    return target == bot ? SupportReason::ImmediateSelfSurvival : SupportReason::ImmediateTargetSurvival;
}
}  // namespace

SharedExecutionIntent SupportExecutionPolicy::AuthorizeEmergencySpell(PlayerbotAI& ai, std::uint32_t spell,
                                                                      Unit* target)
{
    Refresh(ai);
    auto& state = ai.GetSupportState();
    auto reason = EmergencyReason(ai, spell, target);
    if (reason == SupportReason::None || !state.Identity().IsValid())
        return {};
    auto authorization = std::shared_ptr<EmergencyAuthorization>(new EmergencyAuthorization());
    authorization->_spell = spell;
    authorization->_targetGuid = target->GetGUID().GetRawValue();
    authorization->_targetSessionEpoch =
        target->ToPlayer()->GetSession() ? target->ToPlayer()->GetSession()->GetSessionEpoch() : 0;
    authorization->_spatialEpoch = state.SpatialEpoch();
    authorization->_expires = MonotonicNow() + 2000;
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::Emergency;
    intent->Actor = state.Identity();
    intent->ActorControlEpoch = state.ControlEpoch();
    intent->Reason = reason;
    intent->Emergency = std::move(authorization);
    return intent;
}

bool SupportExecutionPolicy::IsCurrentEmergency(PlayerbotAI& ai, ExecutionIntent const& intent)
{
    auto const& authorization = intent.Emergency;
    Player* bot = ai.GetBot();
    if (!authorization || !bot || authorization->_spatialEpoch != ai.GetSupportState().SpatialEpoch() ||
        MonotonicNow() >= authorization->_expires)
        return false;
    Unit* target = ObjectAccessor::GetUnit(*bot, ObjectGuid(authorization->_targetGuid));
    return target && target->IsPlayer() && target->ToPlayer()->GetSession() &&
           target->ToPlayer()->GetSession()->GetSessionEpoch() == authorization->_targetSessionEpoch &&
           EmergencyReason(ai, authorization->_spell, target) == intent.Reason;
}

SharedExecutionIntent SupportExecutionPolicy::QueuedEmergency(PlayerbotAI& ai, Action& action,
                                                              SharedExecutionIntent const& source)
{
    auto const& state = ai.GetSupportState();
    if (!state.HasReservations())
        return {};
    if (source && source->Origin == ExecutionOrigin::AssignedTask)
    {
        SupportExecutionScope scope(ai.GetSupportState(), source);
        if (!CheckScope(ai).Allowed)
            return {};
        auto const& reservations = ai.GetSupportState().Reservations();
        auto const* task = reservations ? reservations->Find(source->Token) : nullptr;
        auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
        auto spell = action.GetSupportSpellId();
        // An urgent assigned defense keeps its task identity and resource limits.
        return definition && (!HasNativeTyrannusBrand(ai.GetBot()) || !IsNativeTyrannusBrandRisk(spell)) &&
                       SupportResourceForSpell(spell) == definition->CanonicalSpell &&
                       EmergencyReason(ai, spell, action.GetTarget()) != SupportReason::None
                   ? source
                   : SharedExecutionIntent{};
    }
    if ((source && source->Origin != ExecutionOrigin::Automatic) ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return {};
    auto spell = action.GetSupportSpellId();
    return spell ? AuthorizeEmergencySpell(ai, spell, action.GetTarget()) : SharedExecutionIntent{};
}

void SupportExecutionPolicy::ConsiderEmergency(PlayerbotAI& ai, Action& action, Event& event)
{
    auto& state = ai.GetSupportState();
    if (!state.HasReservations() || (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic) ||
        (event.GetExecutionIntent() && event.GetExecutionIntent()->Origin != ExecutionOrigin::Automatic) ||
        AllowAction(ai, action))
        return;
    auto spell = action.GetSupportSpellId();
    if (!spell)
        return;
    auto intent = AuthorizeEmergencySpell(ai, spell, action.GetTarget());
    if (intent)
    {
        event.SetExecutionIntent(intent);
        state.SetIntent(std::move(intent));
    }
}

bool SupportExecutionPolicy::CanPreemptChannel(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    auto const& intent = ai.GetSupportState().Intent();
    if (!intent || intent->Origin != ExecutionOrigin::Emergency || !CheckScope(ai).Allowed || !intent->Emergency ||
        intent->Emergency->_spell != spell ||
        (target && intent->Emergency->_targetGuid != target->GetGUID().GetRawValue()))
        return false;
    Player* bot = ai.GetBot();
    auto observer = bot ? GroupSupportMgr::Instance().Observer(bot->GetMap()) : nullptr;
    return observer && observer->OwnsAssignedChannel(bot, bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

void SupportExecutionPolicy::Refresh(PlayerbotAI& ai)
{
    auto oldControl = ai.GetSupportState().ControlEpoch();
    auto oldSpatial = ai.GetSupportState().SpatialEpoch();
    Player* bot = ai.GetBot();
    Player* controller = ai.GetMaster();
    auto identity = CaptureIdentity(bot, &ai);
    auto access = controller ? PlayerbotAccess::Capture(controller->GetGUID()) : PlayerbotAccess::Identity{};
    ai.GetSupportState().RefreshIdentity(
        identity, controller ? controller->GetGUID().GetRawValue() : 0,
        controller && controller->GetSession() ? controller->GetSession()->GetSessionEpoch() : 0, access.Generation,
        access.Internal);
    if (bot)
    {
        std::uint32_t seatId = 0;
        if (Vehicle* vehicle = bot->GetVehicle())
            if (auto const* seat = vehicle->GetSeatForPassenger(bot))
                seatId = seat->m_ID;
        Unit* vehicleBase = bot->GetVehicleBase();
        ai.GetSupportState().RefreshSpatial({bot->GetMapId(), bot->GetInstanceId(), bot->GetPhaseMask(),
                                             vehicleBase ? vehicleBase->GetGUID().GetRawValue() : 0, seatId,
                                             bot->GetCharmerGUID().GetRawValue(), bot->GetCharmGUID().GetRawValue(),
                                             bot->GetActiveSpecMask()});
    }
    if (bot && (oldControl != ai.GetSupportState().ControlEpoch() || oldSpatial != ai.GetSupportState().SpatialEpoch()))
        PveReadinessStore::Instance().MarkDirty(bot->GetGUID().GetRawValue());
    auto const& reservations = ai.GetSupportState().Reservations();
    if (reservations)
    {
        auto const& context = reservations->Context();
        if (!bot || !bot->GetGroup() || bot->GetGroup()->GetGUID().GetRawValue() != context.GroupGuid ||
            !GroupRosterStore::Instance().IsCurrent(context.GroupGuid, context.WorldRosterRevision, MonotonicNow()))
            ai.GetSupportState().Unbind();
    }
}

SharedExecutionIntent SupportExecutionPolicy::AuthorizeManual(PlayerbotAI& ai, Player* issuer,
                                                              std::string const& command, std::uint8_t securityLevel)
{
    if (!issuer || !issuer->GetSession() || !PlayerbotAccess::AllowCommand(issuer, ai.GetBot(), command) ||
        !ai.GetSecurity()->CheckLevelFor(static_cast<PlayerbotSecurityLevel>(securityLevel), true, issuer))
        return {};
    Refresh(ai);
    auto& state = ai.GetSupportState();
    if (!state.Identity().IsValid())
        return {};
    auto authorization = std::shared_ptr<ManualAuthorization>(new ManualAuthorization());
    authorization->_issuer = issuer->GetGUID();
    authorization->_sessionEpoch = issuer->GetSession()->GetSessionEpoch();
    authorization->_accessIdentity = PlayerbotAccess::Capture(issuer->GetGUID());
    authorization->_securityLevel = securityLevel;
    authorization->_command = command;
    if (!PlayerbotAccess::IsCurrent(issuer, authorization->_accessIdentity))
        return {};
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::AuthorizedManual;
    intent->Actor = state.Identity();
    intent->ActorControlEpoch = state.ControlEpoch();
    intent->IssuerGuid = issuer->GetGUID().GetRawValue();
    intent->IssuerSessionEpoch = authorization->_sessionEpoch;
    intent->Authorization = std::move(authorization);
    intent->Reason = SupportReason::AuthorizedOverride;
    return intent;
}

bool SupportExecutionPolicy::IsCurrentManual(PlayerbotAI& ai, ExecutionIntent const& intent)
{
    auto const& authorization = intent.Authorization;
    if (!authorization || intent.IssuerGuid != authorization->_issuer.GetRawValue() ||
        intent.IssuerSessionEpoch != authorization->_sessionEpoch)
        return false;
    Player* issuer = ObjectAccessor::FindConnectedPlayer(authorization->_issuer);
    return issuer && issuer->GetSession() && issuer->GetSession()->GetSessionEpoch() == authorization->_sessionEpoch &&
           PlayerbotAccess::IsCurrent(issuer, authorization->_accessIdentity) &&
           PlayerbotAccess::AllowCommand(issuer, ai.GetBot(), authorization->_command) &&
           ai.GetSecurity()->CheckLevelFor(static_cast<PlayerbotSecurityLevel>(authorization->_securityLevel), true,
                                           issuer);
}

SupportDecision SupportExecutionPolicy::CheckScope(PlayerbotAI& ai)
{
    if (!ai.GetSupportState().Intent() && !ai.GetSupportState().HasReservations())
        return SupportDecision::Allow();
    Refresh(ai);
    auto& state = ai.GetSupportState();
    auto result = state.CheckScope(MonotonicNow());
    if (!result.Allowed)
        return result;
    auto const& intent = state.Intent();
    if (!intent)
        return result;
    if (intent->Origin == ExecutionOrigin::AuthorizedManual && !IsCurrentManual(ai, *intent))
        return SupportDecision::Reject(SupportReason::StaleControl);
    if (intent->Origin == ExecutionOrigin::Emergency && !IsCurrentEmergency(ai, *intent))
        return SupportDecision::Reject(SupportReason::UnsafeMechanic);
    return CheckNativeContext(ai, *intent);
}

SupportDecision SupportExecutionPolicy::CheckNativeContext(PlayerbotAI& ai, ExecutionIntent const& intent)
{
    if (intent.Origin == ExecutionOrigin::AssignedTask || intent.Origin == ExecutionOrigin::OwnedCleanup)
    {
        if (intent.Origin == ExecutionOrigin::AssignedTask && !sPlayerbotAIConfig.GroupSupportEnabled)
            return SupportDecision::Reject(SupportReason::Disabled);
        Player* bot = ai.GetBot();
        auto const& context = intent.Token.Context;
        if (!bot || !bot->GetSession() || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
            !bot->IsInWorld() || bot->GetMapId() != context.MapId || bot->GetInstanceId() != context.InstanceId ||
            !bot->GetGroup() || bot->GetGroup()->GetGUID().GetRawValue() != context.GroupGuid)
            return SupportDecision::Reject(SupportReason::StaleContext);
        if (intent.Origin == ExecutionOrigin::AssignedTask &&
            (ai.GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
             PlayerbotAdmin::IsSaving(bot->GetGUID()) || (ai.GetMaster() && !PlayerbotAccess::CanUse(ai.GetMaster()))))
            return SupportDecision::Reject(SupportReason::NativeUnavailable);
        auto const& reservations = ai.GetSupportState().Reservations();
        auto const* task = reservations ? reservations->Find(intent.Token) : nullptr;
        if (!task)
            return SupportDecision::Reject(SupportReason::UnknownTask);
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::DivineGuardian &&
            task->Trigger.Authority && !task->CastIncarnation)
        {
            auto const now = MonotonicNow();
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, now);
            if (!roster || roster->Revision != context.WorldRosterRevision || !task->CoverageWindow.IsValid() ||
                task->CoverageWindow.Begin <= now)
                return SupportDecision::Reject(SupportReason::StaleContext);

            if (!KnownSupportSpell(*bot, task->Family) ||
                !NeedsDivineGuardian(*bot, task->Recipients, *roster, task->CoverageWindow.Begin - now))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->OpenerEnemyGuid && !task->CastIncarnation)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || !IsCurrentThreatOpener(ai, *task, *roster))
                return SupportDecision::Reject(SupportReason::StaleContext);

            auto* tank = ObjectAccessor::GetPlayer(*bot, ObjectGuid(task->TargetGuid));
            if (!tank || !ThreatOpenerAvailable(*bot, *tank, task->Family))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && !task->CastIncarnation &&
            IsAutomaticTankExternal(*task) && !RecheckTankExternal(ai, *task, *reservations))
            return SupportDecision::Reject(SupportReason::NativeUnavailable);

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::Rebirth &&
            !task->CastIncarnation)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || roster->Revision != context.WorldRosterRevision || !IsCurrentRebirth(ai, *task, *roster))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::Heroism &&
            !task->CastIncarnation)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || roster->Revision != context.WorldRosterRevision ||
                bot->GetSession()->GetSessionEpoch() != intent.Token.Actor.SessionEpoch)
                return SupportDecision::Reject(SupportReason::StaleContext);
            if (!CanDeliverHeroism(*bot, KnownSupportSpell(*bot, task->Family), *roster, task->Recipients))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::ManaTide)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || roster->Revision != context.WorldRosterRevision)
                return SupportDecision::Reject(SupportReason::StaleContext);
            bool demand = task->AssignmentAuthority || task->Recipients.empty();
            bool const automaticTide = !demand;
            if (automaticTide && !task->CastIncarnation &&
                (FindAutomaticManaCaster(*bot, *roster, *reservations) != &ai || OverlapsActiveTide(*bot, *roster) ||
                 HasConflictingTideOrder(*bot, *roster, reservations->Snapshot(), MonotonicNow(), &task->Token)))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
            for (auto guid : task->Recipients)
            {
                auto* recipient = ObjectAccessor::GetUnit(*bot, ObjectGuid(guid));
                if (!recipient || !recipient->IsPlayer() || !CanReceiveManaTide(*bot, *recipient->ToPlayer(), *roster))
                    return SupportDecision::Reject(SupportReason::NativeUnavailable);
                if (IsAssignedManaHealer(*recipient->ToPlayer(), *roster) &&
                    static_cast<std::uint64_t>(recipient->GetPower(POWER_MANA)) * 100 <=
                        static_cast<std::uint64_t>(recipient->GetMaxPower(POWER_MANA)) * sPlayerbotAIConfig.MediumMana)
                {
                    auto member = std::find_if(roster->Members.begin(), roster->Members.end(),
                                               [&](auto const& value) { return value.Guid == guid; });
                    bool unknownCoverage = false;
                    bool covered =
                        member != roster->Members.end() &&
                        std::any_of(roster->Members.begin(), roster->Members.end(),
                                    [&](auto const& owner)
                                    {
                                        if (owner.Subgroup != member->Subgroup)
                                            return false;
                                        auto* unit = ObjectAccessor::GetUnit(*bot, ObjectGuid(owner.Guid));
                                        auto* player = unit ? unit->ToPlayer() : nullptr;
                                        if (!player || !player->GetSession() ||
                                            player->GetSession()->GetSessionEpoch() != owner.SessionEpoch ||
                                            player->GetGroup() != bot->GetGroup() ||
                                            player->GetSubGroup() != owner.Subgroup)
                                        {
                                            unknownCoverage = true;
                                            return false;
                                        }
                                        auto coverage =
                                            ObserveExistingManaTideCoverage(*player, *recipient->ToPlayer());
                                        unknownCoverage |= !coverage.has_value();
                                        return coverage.value_or(false);
                                    });
                    if (unknownCoverage)
                        return SupportDecision::Reject(SupportReason::UnknownState);
                    if (automaticTide && covered)
                        return SupportDecision::Reject(SupportReason::NativeUnavailable);

                    demand |= !covered;
                }
            }
            if (!demand)
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask &&
            !GroupSupportMgr::Instance().IsTriggerCurrent(bot->GetMap(), task->Trigger))
            return SupportDecision::Reject(SupportReason::StaleContext);
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->AssignmentAuthority &&
            !IsCurrentManual(ai, *task->AssignmentAuthority))
            return SupportDecision::Reject(SupportReason::StaleControl);
    }
    return SupportDecision::Allow();
}

bool SupportExecutionPolicy::AllowPreparedEmergency(PlayerbotAI& ai, SharedExecutionIntent const& intent,
                                                    std::uint32_t spell, Unit* target)
{
    Refresh(ai);
    auto& state = ai.GetSupportState();
    Player* bot = ai.GetBot();
    if (!intent || intent->Origin != ExecutionOrigin::Emergency || !intent->Emergency || !bot || !bot->IsInWorld() ||
        !bot->IsAlive() || !target || !target->IsPlayer() || !target->ToPlayer()->GetSession())
        return false;
    auto const& authorization = *intent->Emergency;
    SupportExecutionScope scope(state, intent);
    // The observer proved native admission. Revalidate identities, not the expired start window or cast budget.
    return state.CheckScope(MonotonicNow()).Allowed && AllowBrandedSpell(ai, spell) && authorization._spell == spell &&
           authorization._spatialEpoch == state.SpatialEpoch() &&
           authorization._targetGuid == target->GetGUID().GetRawValue() &&
           authorization._targetSessionEpoch == target->ToPlayer()->GetSession()->GetSessionEpoch() &&
           target->IsAlive() && target->GetMap() == bot->GetMap() && bot->InSamePhase(target) &&
           bot->IsFriendlyTo(target) && bot->HasActiveSpell(spell) && !PlayerbotAdmin::IsBlocked(bot->GetGUID()) &&
           !PlayerbotAdmin::IsSaving(bot->GetGUID());
}

bool SupportExecutionPolicy::AllowPreparedSpell(PlayerbotAI& ai, TaskToken const& token, std::uint64_t incarnation,
                                                std::uint32_t spell, Unit* target)
{
    Refresh(ai);
    auto& state = ai.GetSupportState();
    auto const& reservations = state.Reservations();
    if (!reservations || token.ActorSpatialEpoch != state.SpatialEpoch() ||
        !reservations->CheckPreparation(token, incarnation, state.Identity(), state.ControlEpoch(), MonotonicNow())
             .Allowed)
        return false;
    auto const* task = reservations->Find(token);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    // A second source can cover the recipient after preparation but before the native final check.
    if (definition && task->Family == AbilityFamily::Innervate && target && target->HasAura(definition->CanonicalSpell))
        return false;
    ExecutionIntent intent;
    intent.Origin = ExecutionOrigin::AssignedTask;
    intent.Token = token;
    return definition && SupportResourceForSpell(spell) == definition->CanonicalSpell &&
           (!task->TargetGuid || (target && target->GetGUID().GetRawValue() == task->TargetGuid)) &&
           CheckNativeContext(ai, intent).Allowed;
}

bool SupportExecutionPolicy::AllowAction(PlayerbotAI& ai, Action& action)
{
    if (!CheckScope(ai).Allowed || !AllowPveRunWaitingAction(ai, action))
        return false;
    auto& state = ai.GetSupportState();
    auto const& intent = state.Intent();
    if ((!intent || intent->Origin != ExecutionOrigin::AuthorizedManual) && HasNativeTyrannusBrand(ai.GetBot()))
    {
        // PoS movement actions inherit AttackAction but do not start an attack.
        if (dynamic_cast<AttackAction*>(&action) && !dynamic_cast<TyrannusAction*>(&action) &&
            !dynamic_cast<IckAndKrickAction*>(&action))
            return false;
        auto spell = action.GetSupportSpellId();
        if (spell && IsNativeTyrannusBrandRisk(spell))
            return false;
    }
    if (!state.HasReservations())
        return true;
    auto spell = action.GetSupportSpellId();
    return !spell || AllowResources(ai, spell, 0, false);
}

bool SupportExecutionPolicy::AllowResources(PlayerbotAI& ai, std::uint32_t spell, std::uint64_t target, bool hasTarget)
{
    auto& state = ai.GetSupportState();
    if (auto const& intent = state.Intent(); intent && intent->Origin == ExecutionOrigin::Emergency)
    {
        if (!intent->Emergency || intent->Emergency->_spell != spell ||
            (hasTarget && intent->Emergency->_targetGuid != target))
            return false;
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        if (ai.GetBot()->GetCurrentSpell(CURRENT_CHANNELED_SPELL) &&
            (!info || !info->HasAttribute(SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING)) &&
            !CanPreemptChannel(ai, spell, nullptr))
            return false;
    }
    auto const& reservations = state.Reservations();
    auto now = MonotonicNow();
    TimeWindow usage;
    auto resource = SupportResourceForSpell(spell);
    if (auto const& intent = state.Intent(); intent && intent->Origin == ExecutionOrigin::AssignedTask)
    {
        auto const* task = reservations ? reservations->Find(intent->Token) : nullptr;
        auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
        if (!definition || resource != definition->CanonicalSpell)
            return false;
    }
    if (reservations && resource &&
        reservations->HasResource({state.Identity().Guid, ResourceKind::SpellCooldown, resource, 0}))
        if (auto cooldown = ForecastSupportCooldown(*ai.GetBot(), spell))
            usage = {now, now + std::max<std::uint32_t>(1, *cooldown)};
    if (!state.CheckSpell(spell, target, hasTarget, now, usage).Allowed)
        return false;
    if (!reservations || !state.HasReservations())
        return true;
    auto budget = ForecastSupportBudget(*ai.GetBot(), spell);
    if (!budget)
        return false;
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    if (budget->CastOccupancy && reservations->HasResource({state.Identity().Guid, ResourceKind::Channel, 1, 0}))
    {
        auto currentCast = info ? PreviewSupportCastTime(*ai.GetBot(), *info) : std::nullopt;
        if (!currentCast)
            return false;
        budget->CastOccupancy = *currentCast + budget->ChannelDuration;
        if (!budget->CastOccupancy && !info->HasAttribute(SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING))
            budget->CastOccupancy = 1;
    }
    ExecutionIntent const automatic;
    auto const& intent = state.Intent() ? *state.Intent() : automatic;
    if (hasTarget && resource == FindSupportAbility(AbilityFamily::Innervate)->CanonicalSpell)
    {
        auto* recipient = ObjectAccessor::GetUnit(*ai.GetBot(), ObjectGuid(target));
        if (recipient && recipient->HasAura(resource) && intent.Origin != ExecutionOrigin::AuthorizedManual &&
            intent.Origin != ExecutionOrigin::Emergency)
            return false;

        auto duration = info ? info->GetMaxDuration() : 0;
        if (duration <= 0 || now > std::numeric_limits<Milliseconds>::max() - static_cast<Milliseconds>(duration) ||
            !reservations
                 ->CheckUsage({0, ResourceKind::TargetAura, resource, target},
                              {now, now + static_cast<Milliseconds>(duration)}, intent, state.Identity(),
                              state.ControlEpoch(), now)
                 .Allowed)
            return false;
    }
    auto check = [&](ResourceKind kind, std::uint32_t id, Milliseconds duration)
    {
        return reservations
            ->CheckUsage({state.Identity().Guid, kind, id, 0}, {now, now + duration}, intent, state.Identity(),
                         state.ControlEpoch(), now)
            .Allowed;
    };
    if (budget->CastOccupancy && !check(ResourceKind::Channel, 1, budget->CastOccupancy))
        return false;
    if (budget->GlobalCooldown && !check(ResourceKind::Channel, 2, budget->GlobalCooldown))
        return false;
    for (std::uint8_t index = 0; index < budget->TotemSlotCount; ++index)
        if (!check(ResourceKind::TotemSlot, budget->TotemSlots[index], 1))
            return false;
    return !budget->ExclusivePet || check(ResourceKind::Pet, 1, 1);
}

bool SupportExecutionPolicy::AllowSpell(PlayerbotAI& ai, std::uint32_t spell, Unit* target, Item const* castItem)
{
    if (!CheckScope(ai).Allowed || !AllowBrandedSpell(ai, spell) || LostAutomaticCaster(ai, spell) ||
        ConflictingClassHeroism(ai, spell) || ConflictingClassTide(ai, spell) || ConflictingClassGuardian(ai, spell))
        return false;
    if (SupportResourceForSpell(spell) == 48477 && UsesAutomaticRebirth(ai))
    {
        auto const& intent = ai.GetSupportState().Intent();
        // Keep class prerequisites, but only the assigned druid or an authorized command may spend the cooldown.
        if (!intent || intent->Origin == ExecutionOrigin::Automatic || !target || !target->IsPlayer() ||
            !IsRebirthCorpse(*target->ToPlayer()))
            return false;
    }
    // Ordinary Hunter/Rogue main-tank actions must yield to the scheduled actor and active human redirects.
    if ((spell == 34477 || spell == 57934) && target && target->IsPlayer() && sPlayerbotAIConfig.GroupSupportEnabled)
    {
        auto const& state = ai.GetSupportState();
        auto const& ledger = state.Reservations();
        auto* tank = target->ToPlayer();
        if (ledger && (!state.Intent() || state.Intent()->Origin == ExecutionOrigin::Automatic) &&
            ai.GetBot()->GetSession() && ai.GetBot()->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
            tank->GetSession() && tank->GetGroup() && tank->GetGroup() == ai.GetBot()->GetGroup())
        {
            auto family = spell == 34477 ? AbilityFamily::Misdirection : AbilityFamily::TricksOfTheTrade;
            if (!ThreatOpenerAvailable(*ai.GetBot(), *tank, family))
                return false;

            auto now = MonotonicNow();
            for (auto const& task : ledger->Snapshot())
                if (CompetingThreatOpener(task, family, tank->GetGUID().GetRawValue(),
                                          tank->GetSession()->GetSessionEpoch(), now))
                    return false;
        }
    }

    if (target && target->IsPlayer() && OverlapsTankExternal(ai, spell, *target->ToPlayer()))
        return false;

    if (!AllowPveRunWaitingSpell(ai, spell, target) && !IsPveRecoveryItemUseAllowed(ai, spell, target, castItem))
        return false;
    if (!ai.GetSupportState().Intent() && !ai.GetSupportState().HasReservations())
        return true;
    if (!CheckScope(ai).Allowed)
        return false;
    if (AllowResources(ai, spell, target ? target->GetGUID().GetRawValue() : 0, target != nullptr))
        return true;
    auto const& current = ai.GetSupportState().Intent();
    if (current && current->Origin != ExecutionOrigin::Automatic)
        return false;
    auto emergency = AuthorizeEmergencySpell(ai, spell, target);
    if (!emergency)
        return false;
    SupportExecutionScope scope(ai.GetSupportState(), std::move(emergency));
    return CheckScope(ai).Allowed &&
           AllowResources(ai, spell, target ? target->GetGUID().GetRawValue() : 0, target != nullptr);
}

bool SupportExecutionPolicy::AllowLocationSpell(PlayerbotAI& ai, std::uint32_t spell)
{
    if (!CheckScope(ai).Allowed || !AllowBrandedSpell(ai, spell) || LostAutomaticCaster(ai, spell) ||
        ConflictingClassHeroism(ai, spell) || ConflictingClassTide(ai, spell) || ConflictingClassGuardian(ai, spell) ||
        !AllowPveRunWaitingSpell(ai, spell, nullptr))
        return false;
    if (!ai.GetSupportState().Intent() && !ai.GetSupportState().HasReservations())
        return true;
    return CheckScope(ai).Allowed && AllowResources(ai, spell, 0, true);
}
}  // namespace PlayerbotPve

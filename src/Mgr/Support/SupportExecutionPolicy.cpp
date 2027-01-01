/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportExecutionPolicy.h"

#include "Action.h"
#include "AutomaticDefensiveSupport.h"
#include "AutomaticFrenzyHeroism.h"
#include "AutomaticHealingChannel.h"
#include "AutomaticManaSupport.h"
#include "AutomaticPowerInfusion.h"
#include "AutomaticRebirth.h"
#include "AutomaticTankExternal.h"
#include "AutomaticThreatSupport.h"
#include "AutomaticVigilance.h"
#include "BotActivityRuntime.h"
#include "ChannelCoveragePolicy.h"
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
#include "PlayerbotMgr.h"
#include "PlayerbotSecurity.h"
#include "PoSActions.h"
#include "PoSTriggers.h"
#include "PveReadinessStore.h"
#include "PveRunActionGuard.h"
#include "PveWaterPreparation.h"
#include "ShadowAuraMastery.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "ThreatRedirectWitness.h"
#include "Vehicle.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool CurrentChannelMember(Player& player, GroupRosterMember const& member, GroupRosterSnapshot const& roster)
{
    auto* session = player.GetSession();
    return session && !session->IsLoggingOut() && member.SessionEpoch &&
           session->GetSessionEpoch() == member.SessionEpoch && player.GetGUID().GetRawValue() == member.Guid &&
           player.GetGroup() && player.GetGroup()->GetGUID().GetRawValue() == roster.GroupGuid &&
           player.GetSubGroup() == member.Subgroup && member.Subgroup < 8 &&
           ((member.Kind == RosterMemberKind::Human && session->GetSessionOrigin() == SessionOrigin::HumanClient) ||
            (member.Kind == RosterMemberKind::Bot && session->GetSessionOrigin() == SessionOrigin::Headless)) &&
           player.IsAlive() && player.IsInWorld() && !player.IsDuringRemoveFromWorld() && !player.IsBeingTeleported();
}

// The native 64904 pulse checks the current power type. A shifted player can retain a mana pool.
// The actual three recipients are selected again on every pulse by spell_pri_hymn_of_hope.
bool EligibleHopeRecipient(Player const& caster, Player const& player)
{
    return player.getPowerType() == POWER_MANA && player.GetMaxPower(POWER_MANA) && player.IsInRaidWith(&caster);
}

// Observe the exact live native channel, never a pulse, leftover aura, queued action or predicted cooldown.
std::optional<ResourceClaim> LiveChannel(Player& player, Milliseconds now)
{
    auto* spell = player.GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    if (!spell || spell->getState() != SPELL_STATE_CASTING || spell->GetCaster() != &player || !spell->GetSpellInfo() ||
        !spell->GetSpellInfo()->IsChanneled() || !player.GetGroup() || spell->GetCastTimeRemaining() <= 0 ||
        now == std::numeric_limits<Milliseconds>::max())
        return {};
    return ChannelOrder(player.GetGroup()->GetGUID().GetRawValue(), SupportChannelFamily(spell->GetSpellInfo()->Id),
                        player.GetSubGroup(), {now, now + 1}, spell->GetCastTimeRemaining());
}
}  // namespace

bool CanScheduleChannel(Player& actor, GroupRosterSnapshot const& roster, ResourceClaim const& order,
                        std::span<std::uint64_t const> recipients, Milliseconds now)
{
    if (!IsChannelCoverageKey(order.Resource) || order.Resource.TargetGuid != roster.GroupGuid ||
        !order.Window.IsValid() || order.Window.End <= now || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || roster.Members.size() > 40 || recipients.size() > 25)
        return false;
    bool caster = false;
    std::size_t confirmed = 0;
    for (auto const& member : roster.Members)
    {
        auto* player = ObjectAccessor::GetPlayer(actor, ObjectGuid(member.Guid));
        if (!player || player->GetMap() != actor.GetMap() || !actor.InSamePhase(player) || !player->IsAlive())
            continue;
        if (!CurrentChannelMember(*player, member, roster))
            return false;
        if (player == &actor)
            caster = member.Kind == RosterMemberKind::Bot;
        if (std::find(recipients.begin(), recipients.end(), member.Guid) != recipients.end())
        {
            auto family = order.Resource.Value == 256   ? AbilityFamily::HymnOfHope
                          : order.Resource.Value == 255 ? AbilityFamily::DivineHymn
                                                        : AbilityFamily::Tranquility;
            if (order.Resource != ChannelCoverageKey(roster.GroupGuid, family, actor.GetSubGroup()) ||
                (family == AbilityFamily::HymnOfHope && !EligibleHopeRecipient(actor, *player)) ||
                !ChannelReach(family, actor.GetSubGroup(), member.Subgroup, actor.GetExactDist(player)) ||
                (player != &actor && (!actor.IsFriendlyTo(player) || !actor.IsWithinLOSInMap(player))))
                return false;
            ++confirmed;
        }
        auto active = LiveChannel(*player, now);
        if (active && SameChannelCoverage(order.Resource, active->Resource) && order.Window.Overlaps(active->Window))
            return false;
    }
    return caster && confirmed == recipients.size() && roster.Authority->load(std::memory_order_acquire);
}

void ReconcileLiveChannels(std::span<Player* const> members, GroupRosterSnapshot const& roster,
                           SupportReservations& ledger, Milliseconds now)
{
    if (!roster.Authority || !roster.Authority->load(std::memory_order_acquire) || members.size() > 40 ||
        roster.Members.size() > 40 || roster.GroupGuid != ledger.Context().GroupGuid ||
        roster.Revision != ledger.Context().WorldRosterRevision)
        return;
    for (auto* member : members)
    {
        auto active = member ? LiveChannel(*member, now) : std::nullopt;
        if (!active)
            continue;
        auto found = std::find_if(roster.Members.begin(), roster.Members.end(),
                                  [&](auto const& row) { return row.Guid == member->GetGUID().GetRawValue(); });
        if (found != roster.Members.end() && CurrentChannelMember(*member, *found, roster) &&
            member->GetMapId() == ledger.Context().MapId && member->GetInstanceId() == ledger.Context().InstanceId &&
            roster.Authority->load(std::memory_order_acquire))
        {
            std::array<BotIdentity, 40> affected{};
            std::size_t count = 0;
            for (auto* peer : members)
                if (peer && peer->GetGroup() == member->GetGroup() && peer->FindMap() == member->FindMap() &&
                    peer->InSamePhase(member))
                    if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(peer))
                        affected[count++] = ai->GetSupportState().Identity();
            ledger.YieldUnstartedChannels(*active, {affected.data(), count});
        }
    }
}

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
bool HasHeadlessSupportSession(Player const* actor)
{
    auto* session = actor ? actor->GetSession() : nullptr;
    return session && !session->IsLoggingOut() && session->GetSessionOrigin() == SessionOrigin::Headless;
}

// A client can attach between roster publication and a queued class action.
// The assigned path has its own live checks. A stale automatic action must not run on the client session.
bool LostAutomaticCaster(PlayerbotAI& ai, std::uint32_t spell)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled)
        return false;
    auto const resource = SupportResourceForSpell(spell);
    if (spell != 16190 && spell != 34477 && spell != 57934 && spell != 64205 && !IsHeroismSpell(spell) &&
        !IsSharedChannel(SupportChannelFamily(spell)) && resource != 33206 && resource != 47788 && resource != 6940 &&
        resource != 48788 && resource != 48477 && resource != 10060 && resource != 29166)
        return false;

    auto const& state = ai.GetSupportState();
    if (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic)
        return false;

    auto* bot = ai.GetBot();
    auto const& ledger = state.Reservations();
    // GroupSupportMgr unbinds a stale roster before its replacement is available.
    // In grouped PvE combat ordinary class actions cannot spend these cooldowns
    // without current coordination. An empty but bound ledger remains valid.
    if ((spell == 16190 || spell == 64205 || spell == 34477 || spell == 57934 || resource == 10060 ||
         resource == 29166) && bot && bot->GetGroup() && bot->GetCombatManager().HasPvECombat() &&
        !bot->GetCombatManager().HasPvPCombat())
    {
        if (!ledger || ledger->Context().GroupGuid != bot->GetGroup()->GetGUID().GetRawValue() ||
            ledger->Context().MapId != bot->GetMapId() || ledger->Context().InstanceId != bot->GetInstanceId())
            return true;
        if (resource == 10060 &&
            !GroupRosterStore::Instance().IsCurrent(ledger->Context().GroupGuid, ledger->Context().WorldRosterRevision,
                                                    MonotonicNow()))
            return true;
    }
    if (!ledger)
        return false;
    return !HasHeadlessSupportSession(bot) || bot->GetSession()->GetSessionEpoch() != state.Identity().SessionEpoch;
}

// A Tide can appear after AutomaticInnervateSupportPlanner sampled the healer.
// Observe the recipient's subgroup and the live totem radius, even if the owner moved.
bool InnervateUncovered(Player& caster, Player& target, GroupContextKey const& context, bool requireHealer)
{
    auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
    if (!roster || roster->Revision != context.WorldRosterRevision || !roster->Authority ||
        !roster->Authority->load(std::memory_order_acquire) || !caster.GetGroup() ||
        caster.GetGroup() != target.GetGroup() || caster.GetMap() != target.GetMap() ||
        !caster.InSamePhase(&target) || target.HasAura(29166))
        return false;
    auto member = std::find_if(roster->Members.begin(), roster->Members.end(),
                               [&](auto const& m) { return m.Guid == target.GetGUID().GetRawValue(); });
    if (member == roster->Members.end() || !CurrentChannelMember(target, *member, *roster))
        return false;
    if (requireHealer)
    {
        if (!IsAssignedManaHealer(target, *roster) || !target.HasActivePowerType(POWER_MANA) ||
            !target.GetMaxPower(POWER_MANA) || uint64(target.GetPower(POWER_MANA)) * 100 >
                                                  uint64(target.GetMaxPower(POWER_MANA)) * sPlayerbotAIConfig.MediumMana)
            return false;
    }
    for (auto const& owner : roster->Members)
    {
        if (owner.Subgroup != member->Subgroup)
            continue;
        auto* player = ObjectAccessor::GetPlayer(caster, ObjectGuid(owner.Guid));
        if (player && ObserveExistingManaTideCoverage(*player, target).value_or(true))
            return false;
    }
    return roster->Authority->load(std::memory_order_acquire);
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

    // UnitAura::FillTargetMap applies 64205 to nearby party members even without 53530/70940.
    // Yield only on this recipient. Another subgroup can still use its own redirect.
    if (bot->HasAura(64205) || ReceivesDivineGuardian(*bot, *roster))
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

// A raid-wide medium-heal trigger can originate entirely outside a druid's
// subgroup. Count only live, visible members inside this pulse's actual scope.
bool ClassChannelUseful(Player& caster, AbilityFamily family, GroupRosterSnapshot const& roster)
{
    bool needsMana = false;
    ChannelDemand need;
    for (auto const& member : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(member.Guid));
        if (!p || !CurrentChannelMember(*p, member, roster) || p->FindMap() != caster.FindMap() ||
            !caster.InSamePhase(p) || !caster.IsFriendlyTo(p) || !p->GetMaxHealth() ||
            !ChannelReach(family, caster.GetSubGroup(), member.Subgroup, caster.GetExactDist(p)) ||
            (p != &caster && !caster.IsWithinLOSInMap(p)))
            continue;
        auto atMost = [&](uint32 limit) { return uint64(p->GetHealth()) * 100 <= uint64(p->GetMaxHealth()) * limit; };
        if (family == AbilityFamily::HymnOfHope && EligibleHopeRecipient(caster, *p) &&
            p->GetPower(POWER_MANA) < p->GetMaxPower(POWER_MANA) &&
            uint64(p->GetPower(POWER_MANA)) * 100 <= uint64(p->GetMaxPower(POWER_MANA)) * sPlayerbotAIConfig.MediumMana)
            needsMana = true;
        need.Wounded += atMost(sPlayerbotAIConfig.MediumHealth) && p->GetHealth() < p->GetMaxHealth();
        need.Low += atMost(sPlayerbotAIConfig.LowHealth);
        need.Critical += atMost(sPlayerbotAIConfig.CriticalHealth);
    }
    // The low mana trigger may be stale by the time the action runs.
    if (family == AbilityFamily::HymnOfHope && !needsMana)
        return false;
    return need.Allows(family, IsAssignedManaHealer(caster, roster));
}

bool ConflictingClassChannel(PlayerbotAI& ai, std::uint32_t spell)
{
    auto family = SupportChannelFamily(spell);
    if (!IsSharedChannel(family) || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;
    auto const& state = ai.GetSupportState();
    auto const& ledger = state.Reservations();
    auto* bot = ai.GetBot();
    if (!bot || !bot->GetGroup() || !bot->GetCombatManager().HasPvECombat() || bot->GetCombatManager().HasPvPCombat() ||
        (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic))
        return false;
    if (!ledger || ledger->Context().GroupGuid != bot->GetGroup()->GetGUID().GetRawValue() ||
        ledger->Context().MapId != bot->GetMapId() || ledger->Context().InstanceId != bot->GetInstanceId())
        return true;
    auto now = MonotonicNow();
    auto roster = GroupRosterStore::Instance().Snapshot(ledger->Context().GroupGuid, now);
    auto budget = ForecastSupportBudget(*bot, spell);
    if (!roster || roster->Revision != ledger->Context().WorldRosterRevision || !budget || !budget->ChannelDuration ||
        now == std::numeric_limits<Milliseconds>::max())
        return true;
    auto usage = ChannelOrder(roster->GroupGuid, family, bot->GetSubGroup(), {now, now + 1}, budget->CastOccupancy);
    return !usage || ledger->ChannelClaimConflicts(*usage) || !CanScheduleChannel(*bot, *roster, *usage, {}, now) ||
           !ClassChannelUseful(*bot, family, *roster);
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
    // Hold the class boost trigger during this encounter. Manual and assigned casts have separate authority.
    if (ReserveHeroismForFrenzy(*bot))
        return true;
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
           !roster->Authority || !roster->Authority->load(std::memory_order_acquire) ||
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
    if (!HasHeadlessSupportSession(bot) || !bot->IsInWorld() || !bot->IsAlive() || !target || !target->IsPlayer() ||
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
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::AuraMastery &&
            task->Trigger.Authority && !task->CastIncarnation &&
            !ShadowMasteryStillNeeded(ai, *task, *reservations, MonotonicNow()))
            return SupportDecision::Reject(SupportReason::NativeUnavailable);

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::DivineSacrifice &&
            task->Trigger.Authority && !task->AssignmentAuthority && !task->CastIncarnation &&
            (!ai.GetBot() || !PartySacrificeStillNeeded(*ai.GetBot(), *task, *reservations, MonotonicNow())))
            return SupportDecision::Reject(SupportReason::NativeUnavailable);

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::DivineGuardian &&
            task->Trigger.Authority && !task->CastIncarnation)
        {
            auto const now = MonotonicNow();
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, now);
            if (!roster || roster->Revision != context.WorldRosterRevision || !task->CoverageWindow.IsValid() ||
                task->CoverageWindow.Begin <= now)
                return SupportDecision::Reject(SupportReason::StaleContext);

            if (!KnownSupportSpell(*bot, task->Family) ||
                !RefreshDivineGuardian(*bot, *task, *roster, *reservations, now))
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

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::Vigilance &&
            !task->CastIncarnation && !RecheckRaidVigilance(ai, *task, *reservations, MonotonicNow()))
            return SupportDecision::Reject(SupportReason::NativeUnavailable);

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::PowerInfusion &&
            !task->CastIncarnation)
        {
            ResourceKey group{0, ResourceKind::TargetAura, 10060, task->Token.Context.GroupGuid};
            if (std::any_of(task->Claims.begin(), task->Claims.end(),
                            [&](auto const& claim) { return claim.Resource == group; }) &&
                !AutomaticInfusionStillNeeded(ai, *task, *reservations, MonotonicNow()))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }

        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::Rebirth &&
            !task->CastIncarnation)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || roster->Revision != context.WorldRosterRevision || !IsCurrentRebirth(ai, *task, *roster))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && IsSharedChannel(task->Family) && !task->CastIncarnation)
        {
            // Recheck the live roster and any human takeover at dispatch and at the native final check.
            auto now = MonotonicNow();
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, now);
            auto spell = KnownSupportSpell(*bot, task->Family);
            auto budget = spell ? ForecastSupportBudget(*bot, spell) : std::nullopt;
            if (!roster || roster->Revision != context.WorldRosterRevision || !budget || !budget->ChannelDuration ||
                now == std::numeric_limits<Milliseconds>::max())
                return SupportDecision::Reject(SupportReason::StaleContext);
            auto usage = ChannelOrder(context.GroupGuid, task->Family, bot->GetSubGroup(), {now, now + 1},
                                      budget->CastOccupancy);
            if (task->MinimumRecipients == 2 && !task->AssignmentAuthority && !task->Trigger.Authority &&
                !HealingChannelStillNeeded(*bot, *roster, *task, *reservations, now))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
            if (!usage || !CanScheduleChannel(*bot, *roster, *usage, task->Recipients, now) ||
                std::none_of(task->Claims.begin(), task->Claims.end(),
                             [&](auto const& held) {
                                 return held.Resource == usage->Resource && held.Window.Contains(now) &&
                                        held.Window.End >= usage->Window.End;
                             }))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && task->Family == AbilityFamily::Heroism &&
            !task->CastIncarnation)
        {
            auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, MonotonicNow());
            if (!roster || roster->Revision != context.WorldRosterRevision ||
                bot->GetSession()->GetSessionEpoch() != intent.Token.Actor.SessionEpoch)
                return SupportDecision::Reject(SupportReason::StaleContext);
            if (!RecheckFrenzyHeroism(ai, *task, *roster, *reservations, MonotonicNow()) ||
                !CanDeliverHeroism(*bot, KnownSupportSpell(*bot, task->Family), *roster, task->Recipients))
                return SupportDecision::Reject(SupportReason::NativeUnavailable);
        }
        if (intent.Origin == ExecutionOrigin::AssignedTask && !task->CastIncarnation && IsDemandInnervate(*task))
        {
            auto* target = ObjectAccessor::GetPlayer(*bot, ObjectGuid(task->TargetGuid));
            if (!target || !target->GetSession() || target->GetSession()->GetSessionEpoch() != task->TargetSessionEpoch ||
                !InnervateUncovered(*bot, *target, context, true))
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
    if (!intent || intent->Origin != ExecutionOrigin::Emergency || !intent->Emergency ||
        !HasHeadlessSupportSession(bot) || !bot->IsInWorld() || !bot->IsAlive() || !target || !target->IsPlayer() ||
        !target->ToPlayer()->GetSession())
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
    if (ConflictingClassChannel(ai, spell))
        return false;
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
    if (hasTarget && (resource == 10060 || resource == FindSupportAbility(AbilityFamily::Innervate)->CanonicalSpell))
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
            ai.GetBot()->GetGroup())
        {
            auto family = spell == 34477 ? AbilityFamily::Misdirection : AbilityFamily::TricksOfTheTrade;
            auto now = MonotonicNow();
            if (!AllowsAutomaticThreatTarget(ai, *tank, ledger->Context(), now) ||
                !ThreatOpenerAvailable(*ai.GetBot(), *tank, family))
                return false;

            for (auto const& task : ledger->Snapshot())
                if (CompetingThreatOpener(task, family, tank->GetGUID().GetRawValue(),
                                          tank->GetSession()->GetSessionEpoch(), now))
                    return false;
        }
    }

    // The Druid class strategy can issue its own self/healer cast even when the
    // planner deferred to a human Tide and there are no outstanding reservations.
    if (spell == 29166 && sPlayerbotAIConfig.GroupSupportEnabled)
    {
        auto const& state = ai.GetSupportState();
        auto const& ledger = state.Reservations();
        auto* bot = ai.GetBot();
        if (ledger && (!state.Intent() || state.Intent()->Origin == ExecutionOrigin::Automatic) &&
            bot && bot->GetGroup() && bot->GetCombatManager().HasPvECombat() && !bot->GetCombatManager().HasPvPCombat() &&
            (!target || !target->IsPlayer() || !InnervateUncovered(*bot, *target->ToPlayer(), ledger->Context(), false)))
            return false;
    }

    if (spell == 10060 && sPlayerbotAIConfig.GroupSupportEnabled && ai.GetSupportState().Reservations())
    {
        auto const& intent = ai.GetSupportState().Intent();
        if (!intent || intent->Origin == ExecutionOrigin::Automatic)
        {
            if (!target || !target->IsPlayer() || PowerInfusionConflict(*target->ToPlayer()))
                return false;
            auto const& ledger = ai.GetSupportState().Reservations();
            auto now = MonotonicNow();
            if (!ledger
                     ->CheckResource({0, ResourceKind::TargetAura, 10060, ledger->Context().GroupGuid},
                                     ExecutionIntent{}, ai.GetSupportState().Identity(),
                                     ai.GetSupportState().ControlEpoch(), now)
                     .Allowed)
                return false;
        }
    }

    if (target && target->IsPlayer() && OverlapsTankExternal(ai, spell, *target->ToPlayer()))
        return false;

    if (!AllowPveRunWaitingSpell(ai, spell, target) && !IsPveRecoveryItemUseAllowed(ai, spell, target, castItem))
        return false;
    if (!ai.GetSupportState().Intent() && !ai.GetSupportState().HasReservations())
        return !ConflictingClassChannel(ai, spell);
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
        return !ConflictingClassChannel(ai, spell);
    return CheckScope(ai).Allowed && AllowResources(ai, spell, 0, true);
}
}  // namespace PlayerbotPve

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SupportEffectObserver.h"

#include <limits>
#include <map>

#include "AutomaticTankExternal.h"
#include "AutomaticThreatSupport.h"
#include "BotActivityRuntime.h"
#include "Creature.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GuardianCoveragePolicy.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveInterruptAssignments.h"
#include "ShadowAuraMastery.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "ThreatRedirectWitness.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
using CastKey = std::pair<std::uint64_t, std::uint32_t>;
using AuraKey = std::tuple<std::uint64_t, std::uint32_t, std::uint64_t>;
constexpr std::size_t MaximumObservations = 4096;
constexpr std::size_t MaximumPulseRecipients = 25;
constexpr Milliseconds ManaSampleInterval = 1000;

template <class T>
std::uintptr_t NativeCookie(T const* value)
{
    return reinterpret_cast<std::uintptr_t>(value);
}

std::map<std::uint64_t, Player*> LocalPlayers(Map* map)
{
    std::map<std::uint64_t, Player*> players;
    if (map)
        for (auto const& reference : map->GetPlayers())
            if (Player* player = reference.GetSource())
                players.emplace(player->GetGUID().GetRawValue(), player);
    return players;
}

Unit* ExplicitTarget(Spell& spell)
{
    if (Unit* target = spell.GetOriginalTarget())
        return target;
    return spell.m_targets.GetUnitTarget();
}

std::uint64_t TargetGuid(Spell& spell)
{
    Unit* target = ExplicitTarget(spell);
    return target ? target->GetGUID().GetRawValue() : 0;
}

bool Contains(std::span<std::uint32_t const> values, std::uint32_t value)
{
    return std::find(values.begin(), values.end(), value) != values.end();
}

bool IsHealingPulse(std::uint32_t spell)
{
    auto resource = SupportResourceForPulse(spell);
    return resource && (resource == FindSupportAbility(AbilityFamily::DivineHymn)->CanonicalSpell ||
                        resource == FindSupportAbility(AbilityFamily::Tranquility)->CanonicalSpell);
}

bool CurrentActor(Player* caster, BotIdentity const& identity)
{
    return caster && caster->GetSession() && caster->GetGUID().GetRawValue() == identity.Guid &&
           caster->GetSession()->GetSessionEpoch() == identity.SessionEpoch &&
           CaptureIdentity(caster, sPlayerbotsMgr.GetLifecycleAI(caster)) == identity;
}

SupportReason OverrideReason(SharedExecutionIntent const& intent)
{
    if (intent && intent->Origin == ExecutionOrigin::Emergency)
        return intent->Reason;
    return intent && intent->Origin == ExecutionOrigin::AuthorizedManual ? SupportReason::AuthorizedOverride
                                                                         : SupportReason::NativeUnavailable;
}

void ObserveCapacity(Player& player, Spell& spell, SupportReservations& reservations,
                     SharedExecutionIntent const& intent, Milliseconds now)
{
    auto usage = ObserveSupportUsage(player, spell);
    auto const actor = player.GetGUID().GetRawValue();
    auto const assigned = intent && intent->Origin == ExecutionOrigin::AssignedTask ? intent->Token.Id : 0;
    if (usage.CastOccupancy)
        reservations.InvalidateUsage({actor, ResourceKind::Channel, 1, 0}, {now, now + usage.CastOccupancy},
                                     OverrideReason(intent), assigned);
    if (usage.GlobalCooldown)
        reservations.InvalidateUsage({actor, ResourceKind::Channel, 2, 0}, {now, now + usage.GlobalCooldown},
                                     OverrideReason(intent), assigned);
}

struct PreparedCast
{
    BotIdentity Actor;
    std::uint32_t SpellId = 0;
    std::uint64_t Target = 0;
    Milliseconds Expires = 0;
    SharedExecutionIntent Intent;
    std::uint64_t Generation = 0;
    std::shared_ptr<SupportReservations> Reservations;
    CurrentSpellTypes Container = CURRENT_GENERIC_SPELL;
    std::uintptr_t SpellCookie = 0;
};

struct ObservedCast
{
    BotIdentity Actor;
    std::uint32_t SpellId = 0;
    std::uint64_t Target = 0;
    std::uint64_t Generation = 0;
    Milliseconds Began = 0;
    Milliseconds Expires = 0;
    SharedExecutionIntent Intent;
    std::shared_ptr<SupportReservations> Reservations;
    bool Committed = false;
    std::uint64_t SummonGuid = 0;
    CurrentSpellTypes Container = CURRENT_GENERIC_SPELL;
    std::uint64_t TargetSessionEpoch = 0;
    bool CanObserveRezOffer = false;
    bool RezOfferObserved = false;
    Milliseconds ChannelEnds = 0;
    std::uint32_t RequiredChannelPulses = 0;
    std::vector<std::uint32_t> ChannelPulses{};
    bool ChannelInterrupted = false;
    bool ChannelTicksConsistent = true;
    std::map<std::uint64_t, std::uint64_t> RecipientSessions;
    std::map<std::uint64_t, ManaSample> ManaBefore;
    std::uint64_t ManaSequence = 0;
    Milliseconds ManaSampledAt = 0;
    std::uint64_t PreviousWaterTotemGuid = 0;
    std::uintptr_t SpellCookie = 0;
    std::uintptr_t ThreatSourceCookie = 0;
    std::uint64_t ThreatSourceGeneration = 0;
    bool ThreatTargetHit = false;
    bool ThreatBuffHit = false;
    std::uint8_t TideSubgroup = 255;
};

bool CurrentRecipient(ObservedCast const& cast, Unit const* recipient)
{
    if (!recipient)
        return false;
    auto const* player = recipient->ToPlayer();
    if (!player)
        return false;
    auto expected = cast.RecipientSessions.find(player->GetGUID().GetRawValue());
    return player->GetSession() && expected != cast.RecipientSessions.end() &&
           expected->second == player->GetSession()->GetSessionEpoch();
}

struct ObservedAura
{
    CastKey Cast;
    std::uint64_t CastGeneration = 0;
    std::uint64_t Generation = 0;
    Milliseconds Applied = 0;
    Milliseconds Confirmed = 0;
    Milliseconds Expires = 0;
    std::uint64_t EffectRecipient = 0;
    bool CountsCoverage = false;
    std::uintptr_t AuraCookie = 0;
    std::uintptr_t ShadowArea = 0;
};

struct ObservedPulse
{
    CastKey Cast;
    PulseIdentity Identity;
    Milliseconds At = 0;
    std::uint32_t SourceSpell = 0;
    std::uint64_t OriginalCaster = 0;
    std::map<std::uint64_t, std::uint64_t> InnerRecipients;
};

struct PreparedManaPulse
{
    std::optional<ObservedPulse> Pulse;
    bool Ambiguous = false;
};

struct PreparedHealPulse
{
    std::optional<HealPulseTicket> Ticket;
    bool Ambiguous = false;
};
}  // namespace

bool IsDirectSupportAura(std::uint32_t spell)
{
    return std::any_of(SupportAbilityDefinitions.begin(), SupportAbilityDefinitions.end(),
                       [spell](auto const& definition)
                       {
                           bool const direct = definition.Mode == AbilityMode::SelfAura ||
                                               definition.Mode == AbilityMode::FriendlyAura ||
                                               definition.Mode == AbilityMode::Area;
                           return direct && Contains(definition.SpellIds, spell) && Contains(definition.AuraIds, spell);
                       });
}

struct SupportEffectObserver::Impl
{
    PveInterruptAssignments Interrupts;
    std::map<CastKey, PreparedCast> Prepared;
    std::map<CastKey, ObservedCast> Casts;
    std::map<CastKey, ThreatRedirectWitness> Redirects;
    std::map<AuraKey, ObservedAura> Auras;
    std::map<CastKey, PreparedManaPulse> ManaPreparations;
    std::map<CastKey, PreparedHealPulse> HealPreparations;
    std::map<std::uintptr_t, std::optional<ThreatProcTicket>> ThreatPreparations;
    std::uint64_t NextGeneration = 1;

    std::uint64_t Generation()
    {
        return NextGeneration == std::numeric_limits<std::uint64_t>::max() ? 0 : NextGeneration++;
    }

    SupportTask const* Task(ObservedCast const& cast) const
    {
        return cast.Intent && cast.Intent->Origin == ExecutionOrigin::AssignedTask && cast.Reservations &&
                       cast.Intent->Token.Actor == cast.Actor
                   ? cast.Reservations->FindObservation(cast.Intent->Token)
                   : nullptr;
    }

    SupportTask const* CurrentTask(ObservedCast const& cast) const
    {
        auto const* task = Task(cast);
        return task && cast.Reservations->Find(task->Token) && !task->AssignmentRevoked &&
                       GroupRosterStore::Instance().IsCurrent(task->Token.Context.GroupGuid,
                                                              task->Token.Context.WorldRosterRevision, MonotonicNow())
                   ? task
                   : nullptr;
    }

    void ExecutedManaPulse(Unit* caster, Spell* spell, Milliseconds now)
    {
        bool const innerTide = spell->GetSpellInfo()->Id == 39609;
        CastKey const key{caster->GetGUID().GetRawValue(), innerTide ? 39610 : spell->GetSpellInfo()->Id};
        auto prepared = ManaPreparations.find(key);
        if (prepared == ManaPreparations.end() || prepared->second.Ambiguous || !prepared->second.Pulse)
            return;
        auto& pending = *prepared->second.Pulse;
        auto found = Casts.find(pending.Cast);
        Unit* root = ObjectAccessor::GetUnit(*caster, ObjectGuid(pending.Cast.first));
        Player* owner = root ? root->ToPlayer() : nullptr;
        auto* ai = owner ? sPlayerbotsMgr.GetLifecycleAI(owner) : nullptr;
        if (found == Casts.end() || !ai || !CurrentActor(owner, found->second.Actor) ||
            owner->GetMap() != caster->GetMap())
            return;
        auto& cast = found->second;
        auto const* task = Task(cast);
        auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
        bool const tide = key.second == 39610;
        if (!task || !definition || !definition->Mana || !cast.Committed || cast.ChannelInterrupted ||
            cast.Generation != pending.Identity.Generation || pending.Identity.SourceGuid != key.first ||
            task->Token.ActorControlEpoch != ai->GetSupportState().ControlEpoch() ||
            task->Token.ActorSpatialEpoch != ai->GetSupportState().SpatialEpoch() || now < pending.At ||
            !spell->IsTriggered() || !spell->HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY) || spell->GetCastTime() ||
            spell->GetSpellInfo()->Speed || spell->GetSpellInfo()->IsChanneled() || !spell->GetOriginalCaster() ||
            spell->GetOriginalCaster()->GetGUID().GetRawValue() != pending.OriginalCaster)
            return;
        if (tide &&
            (!owner->GetGroup() || owner->GetGroup()->GetGUID().GetRawValue() != task->Token.Context.GroupGuid ||
             owner->GetSubGroup() != cast.TideSubgroup || cast.SummonGuid != key.first ||
             owner->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] != caster->GetGUID() ||
             caster->GetOwnerGUID() != owner->GetGUID() ||
             caster->GetUInt32Value(UNIT_CREATED_BY_SPELL) != cast.SpellId))
            return;
        if (!tide && caster != owner)
            return;
        if (innerTide)
        {
            // The core dummy handler casts 39609 synchronously without an aura argument.
            // Collect native inner recipients only while this outer prepare remains open.
            if (spell->GetTriggeredByAuraSpellInfo())
                return;
            for (auto const& target : *spell->GetUniqueTargetInfo())
                if (target.processed && !target.timeDelay && target.effectMask &&
                    target.missCondition == SPELL_MISS_NONE)
                {
                    Unit* recipient = ObjectAccessor::GetUnit(*owner, target.targetGUID);
                    if (CurrentRecipient(cast, recipient) &&
                        IsManaRecipientEligible(*spell, *recipient, target.effectMask) &&
                        (pending.InnerRecipients.size() < MaximumPulseRecipients ||
                         pending.InnerRecipients.count(target.targetGUID.GetRawValue())))
                        pending.InnerRecipients[target.targetGUID.GetRawValue()] =
                            recipient->ToPlayer()->GetSession()->GetSessionEpoch();
                }
            return;
        }
        auto pulse = std::move(pending);
        ManaPreparations.erase(prepared);
        auto const* source = spell->GetTriggeredByAuraSpellInfo();
        if (!source || source->Id != pulse.SourceSpell || spell->GetTriggeredByAuraTickNumber() != pulse.Identity.Tick)
            return;
        std::map<std::uint64_t, Player*> matched;
        // Finalize only the actual source-bearing outer cast. A cached same-ID child is not a receipt.
        for (auto const& target : *spell->GetUniqueTargetInfo())
            if (target.processed && !target.timeDelay && target.effectMask && target.missCondition == SPELL_MISS_NONE)
            {
                Unit* recipient = ObjectAccessor::GetUnit(*owner, target.targetGUID);
                if (!CurrentRecipient(cast, recipient) || recipient->GetMap() != owner->GetMap() ||
                    !owner->InSamePhase(recipient))
                    continue;
                if (tide)
                {
                    auto inner = pulse.InnerRecipients.find(target.targetGUID.GetRawValue());
                    if (inner == pulse.InnerRecipients.end() ||
                        recipient->ToPlayer()->GetGroup() != owner->GetGroup() ||
                        recipient->ToPlayer()->GetSubGroup() != cast.TideSubgroup ||
                        inner->second != recipient->ToPlayer()->GetSession()->GetSessionEpoch())
                        continue;
                }
                else if (!IsManaRecipientEligible(*spell, *recipient, target.effectMask))
                    continue;
                Observe(cast, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS, target.targetGUID.GetRawValue(), now);
                if (cast.Reservations->ObservePulse(task->Token, cast.Generation, target.targetGUID.GetRawValue(),
                                                    pulse.Identity, now) &&
                    tide)
                    matched.emplace(target.targetGUID.GetRawValue(), recipient->ToPlayer());
            }
        // Pin measured mana to proven 39610/39609 pairs, before Finish can close the fourth pulse.
        // This is a net observation. Unit::EnergizeBySpell has no gain-attribution hook.
        if (!matched.empty())
            SampleMana(cast, owner, matched, now, true, true);

        cast.Reservations->Finish(task->Token, now);
    }

    bool Commit(ObservedCast& cast, std::uint32_t resource, Milliseconds now)
    {
        if (cast.Committed)
            return true;
        if (!cast.Reservations)
            return false;
        if (Task(cast))
        {
            if (!cast.Reservations->RecordCast(cast.Intent->Token, cast.Generation, now))
                return false;
        }
        else
        {
            // A real manual/emergency/native spend invalidates its forecast; an attempted cast does not.
            auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(cast.Actor.Guid));
            auto const* info = sSpellMgr->GetSpellInfo(cast.SpellId);
            auto cooldown =
                CurrentActor(player, cast.Actor) && info ? ObserveSupportCooldown(*player, *info) : std::nullopt;
            auto const reason = OverrideReason(cast.Intent);
            if (cooldown)
                cast.Reservations->InvalidateUsage({cast.Actor.Guid, ResourceKind::SpellCooldown, resource, 0},
                                                   {now, now + std::max<std::uint32_t>(1, *cooldown)}, reason);
            else
                cast.Reservations->InvalidateResource({cast.Actor.Guid, ResourceKind::SpellCooldown, resource, 0},
                                                      reason);
            LOG_DEBUG("playerbots", "PvE support native cooldown spend actor={} spell={} origin={} reason={}",
                      cast.Actor.Guid, cast.SpellId, cast.Intent ? static_cast<unsigned>(cast.Intent->Origin) : 0,
                      static_cast<unsigned>(reason));
        }
        cast.Committed = true;
        return true;
    }

    void ReconcileCooldown(ObservedCast& cast, Player* actor, std::uint32_t resource, Milliseconds now)
    {
        auto const* task = Task(cast);
        auto const* info = sSpellMgr->GetSpellInfo(cast.SpellId);
        if (!cast.Committed || !task || !info || !CurrentActor(actor, cast.Actor))
            return;
        auto remaining = ObserveSupportCooldown(*actor, *info);
        if (!remaining)
        {
            // Misdirection and similar cooldowns can be held until their native
            // proc/removal event. Keep observing; a held CD is never zero.
            cast.Expires = std::max(cast.Expires, now + SupportReservations::PlanningHorizon);
            return;
        }
        cast.Expires = std::max(cast.Expires, now + *remaining + 1000);
        cast.Reservations->ReconcileCooldown(task->Token, cast.Generation,
                                             {cast.Actor.Guid, ResourceKind::SpellCooldown, resource, 0},
                                             now + *remaining, now);
    }

    void Observe(ObservedCast& cast, std::uint32_t evidence, std::uint64_t target, Milliseconds now)
    {
        if (Task(cast))
            cast.Reservations->Observe(cast.Intent->Token, cast.Generation, evidence, target, now);
    }

    void SampleMana(ObservedCast& cast, Player* actor, std::map<std::uint64_t, Player*> const& localPlayers,
                    Milliseconds now, bool force = false, bool tidePulse = false)
    {
        auto const* task = Task(cast);
        auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
        if (!definition || !definition->Mana || (task->Family == AbilityFamily::ManaTide && !tidePulse) ||
            !CurrentActor(actor, cast.Actor) || (IsTerminal(task->State) && task->Outcome != TaskOutcome::Success) ||
            now < task->CastWindow.Begin || now >= task->EffectWindow.End ||
            (!force && cast.ManaSampledAt && now - cast.ManaSampledAt < ManaSampleInterval) ||
            cast.ManaSequence == std::numeric_limits<std::uint64_t>::max())
            return;
        cast.ManaSampledAt = now;
        auto sequence = ++cast.ManaSequence;
        for (auto const& [guid, session] : cast.RecipientSessions)
        {
            auto local = localPlayers.find(guid);
            Player* recipient = local == localPlayers.end() ? nullptr : local->second;
            if (!CurrentRecipient(cast, recipient) || !recipient->IsAlive() || recipient->GetMap() != actor->GetMap() ||
                !actor->InSamePhase(recipient))
                continue;
            ManaSample sample{
                guid, session, sequence, now, recipient->GetPower(POWER_MANA), recipient->GetMaxPower(POWER_MANA)};
            if (!sample.IsValid())
                continue;
            auto before = cast.ManaBefore.find(guid);
            if (before == cast.ManaBefore.end())
                cast.ManaBefore.emplace(guid, sample);
            else if (cast.Committed)
                cast.Reservations->ObserveMana(task->Token, cast.Generation, before->second, sample);
        }
    }

    void Confirm(AuraKey const&, ObservedAura& aura, Milliseconds now)
    {
        auto found = Casts.find(aura.Cast);
        if (found == Casts.end() || found->second.Generation != aura.CastGeneration)
            return;
        auto& cast = found->second;
        auto const* task = Task(cast);
        if (!task || !cast.Committed || !aura.CountsCoverage)
            return;
        auto const begin = std::max(aura.Applied, task->EffectWindow.Begin);
        auto const end = std::min({now, aura.Expires, task->EffectWindow.End});
        if (end > begin)
            cast.Reservations->ObserveCoverage(task->Token, cast.Generation, aura.EffectRecipient, {begin, end}, now);
        aura.Confirmed = now;
    }

    void ApplyAura(ObservedCast& cast, Player* owner, Unit* recipient, Aura* aura, std::uint32_t resource,
                   Milliseconds now)
    {
        if (!CurrentRecipient(cast, recipient))
            return;
        if (now >= cast.Expires || !Commit(cast, resource, now))
            return;
        auto const* task = Task(cast);
        auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
        if (!definition)
            return;
        bool const isProc = Contains(definition->ProcAuraIds, aura->GetId());
        if (!Contains(definition->AuraIds, aura->GetId()) && !isProc &&
            !(task->Family == AbilityFamily::DivineGuardian && aura->GetId() == 64205))
            return;
        if (task->Family == AbilityFamily::DivineGuardian && aura->GetId() == 70940)
        {
            auto const* effect = aura->GetEffect(EFFECT_0);
            if (aura->GetOwner() != owner || aura->GetCasterGUID() != owner->GetGUID() || !aura->IsArea() || !effect ||
                effect->GetAuraType() != SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN ||
                !GuardianLastsThroughImpact(effect->GetAmount(), effect->GetMiscValue(), aura->GetDuration(), 0))
                return;
        }

        if (isProc && recipient == owner && owner->GetThreatMgr().HasRedirects() && cast.Target == task->TargetGuid)
            Observe(cast, EVIDENCE_THREAT_PROC, cast.Target, now);
        else if (Contains(definition->AuraIds, aura->GetId()))
            Observe(cast, EVIDENCE_AURA, recipient->GetGUID().GetRawValue(), now);
        AuraKey const key{recipient->GetGUID().GetRawValue(), aura->GetId(), aura->GetCasterGUID().GetRawValue()};
        auto old = Auras.find(key);
        if (old != Auras.end() && old->second.CastGeneration == cast.Generation)
            return;
        if (Auras.size() >= MaximumObservations)
            return;
        auto generation = Generation();
        if (!generation)
            return;
        auto duration = aura->GetDuration();
        auto area = task->Family == AbilityFamily::AuraMastery && task->Trigger.Authority
                        ? AmplifiedShadowArea(*owner, *task)
                        : std::uintptr_t{};
        Auras[key] = {{cast.Actor.Guid, resource},
                      cast.Generation,
                      generation,
                      now,
                      now,
                      duration < 0 ? cast.Expires : now + static_cast<Milliseconds>(duration),
                      isProc ? cast.Target : recipient->GetGUID().GetRawValue(),
                      isProc || Contains(definition->AuraIds, aura->GetId()),
                      NativeCookie(aura),
                      area};
    }

    void CheckAutomaticHand(Player& owner, bool shieldRemoved)
    {
        auto guid = owner.GetGUID().GetRawValue();
        auto found = Casts.find({guid, 6940});
        if (found == Casts.end() || !CurrentActor(&owner, found->second.Actor) ||
            owner.GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            return;

        auto const& cast = found->second;
        auto const* task = Task(cast);
        if (!task || !cast.Committed || task->CastIncarnation != cast.Generation || !IsAutomaticTankExternal(*task) ||
            task->Family != AbilityFamily::HandOfSacrifice || task->TargetGuid != cast.Target)
            return;

        auto tracked = Auras.find({cast.Target, 6940, guid});
        if (tracked == Auras.end() || tracked->second.CastGeneration != cast.Generation)
            return;

        auto* tank = ObjectAccessor::GetPlayer(owner, ObjectGuid(cast.Target));
        auto* hand = tank ? tank->GetAura(6940, owner.GetGUID()) : nullptr;
        if (!hand || !CurrentRecipient(cast, tank) || NativeCookie(hand) != tracked->second.AuraCookie)
            return;

        if (!shieldRemoved && CoveredSacrificeCaster(owner, 1000) && owner.GetGroup() &&
            owner.GetGroup() == tank->GetGroup() && owner.InSamePhase(tank) && tank->IsAlive() &&
            !task->AssignmentRevoked)
            return;

        // Removal can re-enter the observer. Keep the exact assignment and generation by value.
        auto token = task->Token;
        auto generation = cast.Generation;
        auto ledger = cast.Reservations;
        hand->Remove();
        ledger->Observe(token, generation, EVIDENCE_REDIRECT_CANCELLED, 0, MonotonicNow());
    }

    void Retire(CastKey const& key, Milliseconds now)
    {
        for (auto it = Auras.begin(); it != Auras.end();)
        {
            if (it->second.Cast != key)
            {
                ++it;
                continue;
            }
            Confirm(it->first, it->second, now);
            it = Auras.erase(it);
        }
    }
};

PveInterruptAssignments& SupportEffectObserver::Interrupts() { return _impl->Interrupts; }

SupportEffectObserver::SupportEffectObserver() : _impl(std::make_unique<Impl>()) {}
SupportEffectObserver::~SupportEffectObserver() = default;

void SupportEffectObserver::Prepared(Player* caster, Spell* spell)
{
    if (!caster || !spell)
        return;
    PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(caster);
    if (!ai)
        return;
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    auto intent = ai->GetSupportState().Intent();
    if (!resource && caster->GetCurrentSpell(spell->GetCurrentContainer()) == spell)
        _impl->Prepared.erase({caster->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id});
    if (!resource && !spell->IsTriggered() && (!intent || intent->Origin == ExecutionOrigin::Automatic) &&
        ai->GetSupportState().HasReservations())
        if (auto emergency =
                SupportExecutionPolicy::AuthorizeEmergencySpell(*ai, spell->GetSpellInfo()->Id, ExplicitTarget(*spell)))
            intent = std::move(emergency);
    if (auto const& reservations = ai->GetSupportState().Reservations())
        ObserveCapacity(*caster, *spell, *reservations, intent, MonotonicNow());
    if (spell->GetCastTime() <= 0 && !spell->GetSpellInfo()->IsChanneled())
        return;
    bool const emergencyHeal =
        !resource && !spell->IsTriggered() && intent && intent->Origin == ExecutionOrigin::Emergency;
    if ((!resource && !emergencyHeal) || (!intent && !ai->GetSupportState().HasReservations()))
        return;
    if (emergencyHeal)
    {
        SupportExecutionScope scope(ai->GetSupportState(), intent);
        if (!SupportExecutionPolicy::CheckScope(*ai).Allowed)
        {
            spell->cancel();
            return;
        }
    }
    if (_impl->Prepared.size() >= MaximumObservations)
    {
        if (emergencyHeal)
            spell->cancel();
        return;
    }
    auto now = MonotonicNow();
    auto generation = _impl->Generation();
    if (!generation)
    {
        if (emergencyHeal)
            spell->cancel();
        return;
    }
    if (caster->GetCurrentSpell(spell->GetCurrentContainer()) != spell)
        return;
    auto const& reservations = ai->GetSupportState().Reservations();
    if (intent && intent->Origin == ExecutionOrigin::AssignedTask &&
        (!reservations || !reservations->RecordPreparation(intent->Token, generation, now)))
        return;
    _impl->Prepared[{caster->GetGUID().GetRawValue(), resource ? resource : spell->GetSpellInfo()->Id}] = {
        CaptureIdentity(caster, ai),
        spell->GetSpellInfo()->Id,
        TargetGuid(*spell),
        now + static_cast<Milliseconds>(spell->GetCastTime()) + 5000,
        intent,
        generation,
        reservations,
        spell->GetCurrentContainer(),
        NativeCookie(spell)};
}

void SupportEffectObserver::Beginning(Player* caster, Spell* spell)
{
    if (!caster || !spell)
        return;
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(caster);
    if (!resource || !ai)
        return;
    CastKey const key{caster->GetGUID().GetRawValue(), resource};
    auto& support = ai->GetSupportState();
    if (!support.Intent() && !support.HasReservations() && !_impl->Casts.count(key) && !_impl->Prepared.count(key))
        return;
    auto now = MonotonicNow();
    auto identity = CaptureIdentity(caster, ai);
    auto intent = support.Intent();
    if ((!intent || intent->Origin == ExecutionOrigin::Automatic) && support.HasReservations() &&
        !SupportExecutionPolicy::AllowResources(*ai, spell->GetSpellInfo()->Id, TargetGuid(*spell),
                                                ExplicitTarget(*spell) != nullptr))
        if (auto emergency =
                SupportExecutionPolicy::AuthorizeEmergencySpell(*ai, spell->GetSpellInfo()->Id, ExplicitTarget(*spell)))
            intent = std::move(emergency);
    std::uint64_t generation = 0;
    auto reservations = support.Reservations();
    auto prepared = _impl->Prepared.find(key);
    if (prepared != _impl->Prepared.end() && prepared->second.Actor == identity &&
        prepared->second.SpellId == spell->GetSpellInfo()->Id && prepared->second.Target == TargetGuid(*spell) &&
        prepared->second.SpellCookie == NativeCookie(spell) && prepared->second.Expires >= now &&
        caster->GetCurrentSpell(spell->GetCurrentContainer()) == spell)
    {
        intent = prepared->second.Intent;
        generation = prepared->second.Generation;
        reservations = prepared->second.Reservations;
    }
    if (_impl->Casts.size() >= MaximumObservations && !_impl->Casts.count(key))
        return;
    bool const preparedSource = generation != 0;
    if (!generation)
        generation = _impl->Generation();
    if (!generation)
        return;
    // Instant casts also need a native admission receipt before their effects can re-enter group/control code.
    if (!preparedSource && caster->GetCurrentSpell(spell->GetCurrentContainer()) == spell && intent &&
        intent->Origin == ExecutionOrigin::AssignedTask &&
        (!reservations || !reservations->RecordPreparation(intent->Token, generation, now)))
        return;
    _impl->Prepared.erase(key);
    _impl->Retire(key, now);
    _impl->Casts[key] = {identity,
                         spell->GetSpellInfo()->Id,
                         TargetGuid(*spell),
                         generation,
                         now,
                         now + SupportReservations::PlanningHorizon,
                         intent,
                         std::move(reservations),
                         false,
                         0,
                         spell->GetCurrentContainer()};
    if (Unit* target = ExplicitTarget(*spell); target && target->IsPlayer())
    {
        auto* player = target->ToPlayer();
        auto& cast = _impl->Casts.at(key);
        cast.TargetSessionEpoch = player->GetSession() ? player->GetSession()->GetSessionEpoch() : 0;
        cast.CanObserveRezOffer = !player->IsAlive() && !player->isResurrectRequested();
    }
    auto& cast = _impl->Casts.at(key);
    cast.SpellCookie = NativeCookie(spell);
    cast.PreviousWaterTotemGuid = caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].GetRawValue();
    if (cast.SpellId == 16190 && caster->GetGroup())
        cast.TideSubgroup = caster->GetSubGroup();
    if (auto const* task = _impl->Task(cast))
        if (auto roster = GroupRosterStore::Instance().Snapshot(task->Token.Context.GroupGuid, now);
            roster && roster->Revision == task->Token.Context.WorldRosterRevision)
            for (auto const& member : roster->Members)
                if (member.SessionEpoch &&
                    (task->Family != AbilityFamily::ManaTide || member.Subgroup == cast.TideSubgroup))
                    cast.RecipientSessions.emplace(member.Guid, member.SessionEpoch);
    if (auto const* task = _impl->Task(cast))
        if (auto const* definition = FindSupportAbility(task->Family); definition && definition->Mana)
            _impl->SampleMana(cast, caster, LocalPlayers(caster->GetMap()), now, true);
}

bool SupportEffectObserver::CheckCast(Player* caster, Spell* spell, bool strict)
{
    if (!caster || !spell)
        return true;
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(caster);
    if (!ai)
        return true;
    CastKey const key{caster->GetGUID().GetRawValue(), resource ? resource : spell->GetSpellInfo()->Id};
    auto const& scopedIntent = ai->GetSupportState().Intent();
    SharedExecutionIntent captured;
    ObservedCast const* active = nullptr;
    if (!strict)
    {
        auto found = _impl->Casts.find(key);
        if (found != _impl->Casts.end() && found->second.SpellId == spell->GetSpellInfo()->Id &&
            found->second.SpellCookie == NativeCookie(spell) && found->second.Target == TargetGuid(*spell))
        {
            if (!CurrentActor(caster, found->second.Actor))
                return false;
            active = &found->second;
            captured = active->Intent;
        }
        else if (auto pending = _impl->Prepared.find(key);
                 pending != _impl->Prepared.end() && pending->second.SpellId == spell->GetSpellInfo()->Id &&
                 pending->second.SpellCookie == NativeCookie(spell) && pending->second.Target == TargetGuid(*spell))
        {
            if (!CurrentActor(caster, pending->second.Actor))
                return false;
            captured = pending->second.Intent;
        }
    }
    auto scoped = [](SharedExecutionIntent const& intent)
    { return intent && intent->Origin != ExecutionOrigin::Automatic; };
    // A native human cast is not an AI override command. Captured AI casts keep their original authority.
    if (caster->GetSession() && caster->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient &&
        !scoped(scopedIntent) && !scoped(captured))
        return true;
    if (!resource)
    {
        if (strict)
            return SupportExecutionPolicy::AllowSpell(*ai, spell->GetSpellInfo()->Id, ExplicitTarget(*spell),
                                                      spell->m_CastItem);
        auto found = _impl->Prepared.find({caster->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id});
        if (found == _impl->Prepared.end())
            return true;
        auto const& prepared = found->second;
        return prepared.Generation && prepared.SpellId == spell->GetSpellInfo()->Id &&
               prepared.SpellCookie == NativeCookie(spell) && prepared.Target == TargetGuid(*spell) &&
               prepared.Expires >= MonotonicNow() && caster->GetCurrentSpell(prepared.Container) == spell &&
               CurrentActor(caster, prepared.Actor) &&
               SupportExecutionPolicy::AllowPreparedEmergency(*ai, prepared.Intent, prepared.SpellId,
                                                              ExplicitTarget(*spell));
    }
    if (strict && scopedIntent && scopedIntent->Origin == ExecutionOrigin::AssignedTask)
    {
        // The native cast time is set after the first CheckCast call.
        auto castTime = PreviewSupportCastTime(*caster, *spell->GetSpellInfo());
        bool const needsPreparation =
            spell->GetSpellInfo()->IsChanneled() ||
            (!spell->HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY) && castTime && *castTime > 0);
        if (!castTime || (_impl->Casts.size() >= MaximumObservations && !_impl->Casts.count(key)) ||
            (needsPreparation && _impl->Prepared.size() >= MaximumObservations && !_impl->Prepared.count(key)))
            return false;
    }
    bool const assigned = (scopedIntent && scopedIntent->Origin == ExecutionOrigin::AssignedTask) ||
                          (captured && captured->Origin == ExecutionOrigin::AssignedTask);
    if (!strict && assigned)
    {
        if (!active || !captured || captured->Origin != ExecutionOrigin::AssignedTask || !active->Reservations ||
            (scopedIntent && scopedIntent->Origin == ExecutionOrigin::AssignedTask &&
             scopedIntent->Token != captured->Token))
            return false;
        auto const* task = active->Reservations->Find(captured->Token);
        return task && task->PreparedIncarnation == active->Generation &&
               SupportExecutionPolicy::AllowPreparedSpell(*ai, captured->Token, active->Generation,
                                                          spell->GetSpellInfo()->Id, ExplicitTarget(*spell));
    }
    SupportExecutionScope scope(ai->GetSupportState(), std::move(captured));
    return SupportExecutionPolicy::AllowSpell(*ai, spell->GetSpellInfo()->Id, ExplicitTarget(*spell),
                                              spell->m_CastItem);
}

void SupportEffectObserver::PulsePreparing(Unit* caster, Spell* spell, AuraEffect const* source)
{
    if (!caster || !spell)
        return;
    auto now = MonotonicNow();
    PreparedHealPulse* preparation = nullptr;
    PreparedManaPulse* manaPreparation = nullptr;
    bool const healing = IsHealingPulse(spell->GetSpellInfo()->Id);
    bool const mana =
        spell->GetSpellInfo()->Id == 39610 || SupportResourceForPulse(spell->GetSpellInfo()->Id) ==
                                                  FindSupportAbility(AbilityFamily::HymnOfHope)->CanonicalSpell;
    if (mana)
    {
        CastKey const key{caster->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id};
        if (_impl->ManaPreparations.size() >= MaximumObservations && !_impl->ManaPreparations.count(key))
            return;
        auto [entry, inserted] = _impl->ManaPreparations.try_emplace(key);
        manaPreparation = &entry->second;
        if (!inserted)
        {
            manaPreparation->Ambiguous = true;
            manaPreparation->Pulse.reset();
        }
    }
    if (healing)
    {
        CastKey const preparationKey{caster->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id};
        if (_impl->HealPreparations.size() >= MaximumObservations && !_impl->HealPreparations.count(preparationKey))
            return;
        auto [entry, inserted] = _impl->HealPreparations.try_emplace(preparationKey);
        preparation = &entry->second;
        if (!inserted)
        {
            // Native source spell/tick is not a unique child cast ID. Keep ambiguity latched until
            // the next map update, including across attempted consumption and further prepares.
            preparation->Ambiguous = true;
            preparation->Ticket.reset();
        }
    }
    if (source && (source->GetId() == 34477 || source->GetId() == 57934))
    {
        auto* owner = caster->ToPlayer();
        auto found = _impl->Casts.find({caster->GetGUID().GetRawValue(), source->GetId()});
        auto id = spell->GetSpellInfo()->Id;
        bool const child = source->GetId() == 34477 ? id == 35079 : id == 57933 || id == 59628;
        if (!owner || !child || found == _impl->Casts.end() || source->GetBase()->IsRemoved() ||
            source->GetCasterGUID() != caster->GetGUID() || !CurrentActor(owner, found->second.Actor))
            return;
        auto const& cast = found->second;
        auto const* task = _impl->CurrentTask(cast);
        if (!task || !cast.Committed || !cast.ThreatTargetHit || !cast.ThreatSourceGeneration ||
            cast.ThreatSourceCookie != NativeCookie(source->GetBase()) ||
            owner->GetAura(source->GetId(), owner->GetGUID()) != source->GetBase())
            return;
        auto cookie = NativeCookie(spell);
        if (_impl->ThreatPreparations.size() >= MaximumObservations && !_impl->ThreatPreparations.count(cookie))
            return;
        auto [entry, inserted] = _impl->ThreatPreparations.try_emplace(cookie);
        if (inserted)
            entry->second =
                ThreatProcTicket{task->Token, cast.Generation, cast.ThreatSourceGeneration, id, source->GetId(), now};
        else
            entry->second.reset();
        return;
    }
    if (!source || !source->GetTickNumber() || source->GetBase()->IsRemoved())
        return;
    Unit* sourceCaster = ObjectAccessor::GetUnit(*caster, source->GetCasterGUID());
    Player* owner = sourceCaster ? sourceCaster->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;
    if (!owner || owner->GetMap() != caster->GetMap())
        return;
    bool const tide = spell->GetSpellInfo()->Id == 39610 && source->GetId() == 16191;
    auto resource = tide ? 16190 : SupportResourceForSpell(source->GetId());
    if (!resource)
        return;
    CastKey const key{owner->GetGUID().GetRawValue(), resource};
    auto found = _impl->Casts.find(key);
    if (found == _impl->Casts.end() || !CurrentActor(owner, found->second.Actor))
        return;
    auto const* task = _impl->Task(found->second);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    auto& cast = found->second;
    if (!task || !definition || cast.ChannelInterrupted)
        return;
    if (tide)
    {
        if (found->second.SummonGuid != caster->GetGUID().GetRawValue() ||
            owner->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] != caster->GetGUID() ||
            caster->GetOwnerGUID() != owner->GetGUID() || source->GetCasterGUID() != caster->GetGUID() ||
            caster->GetUInt32Value(UNIT_CREATED_BY_SPELL) != cast.SpellId ||
            source->GetSpellInfo()->Effects[source->GetEffIndex()].TriggerSpell != spell->GetSpellInfo()->Id)
            return;
    }
    else if (definition->Mode != AbilityMode::Channel || source->GetId() != found->second.SpellId ||
             source->GetCasterGUID() != owner->GetGUID() ||
             source->GetSpellInfo()->Effects[source->GetEffIndex()].TriggerSpell != spell->GetSpellInfo()->Id)
        return;
    // The pinned core starts source-aura ticks after the real root cast callback.
    if (!cast.Committed)
        return;
    if (!tide)
    {
        auto total = source->GetTotalTicks();
        if (total <= 0 || total > 64 || source->GetTickNumber() > static_cast<std::uint32_t>(total) ||
            (cast.RequiredChannelPulses && cast.RequiredChannelPulses != static_cast<std::uint32_t>(total)))
            cast.ChannelTicksConsistent = false;
        else
            cast.RequiredChannelPulses = static_cast<std::uint32_t>(total);
        if (cast.ChannelPulses.size() < 64 && std::find(cast.ChannelPulses.begin(), cast.ChannelPulses.end(),
                                                        source->GetTickNumber()) == cast.ChannelPulses.end())
            cast.ChannelPulses.push_back(source->GetTickNumber());
    }
    if (healing && preparation && !preparation->Ambiguous && !definition->Mana && CurrentRecipient(cast, caster) &&
        spell->IsTriggered() &&
        (!spell->GetSpellInfo()->CastTimeEntry || !spell->GetSpellInfo()->CastTimeEntry->CastTime))
        preparation->Ticket =
            HealPulseTicket{task->Token,
                            {caster->GetGUID().GetRawValue(), cast.Generation, source->GetTickNumber()},
                            caster->GetGUID().GetRawValue(),
                            caster->ToPlayer()->GetSession()->GetSessionEpoch(),
                            spell->GetSpellInfo()->Id,
                            source->GetId(),
                            now};
    if (manaPreparation && !manaPreparation->Ambiguous && definition->Mana && (tide || caster == owner) &&
        spell->GetOriginalCaster() && spell->IsTriggered() && spell->HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY) &&
        !spell->GetSpellInfo()->IsChanneled() && !spell->GetSpellInfo()->Speed &&
        (!spell->GetSpellInfo()->CastTimeEntry || !spell->GetSpellInfo()->CastTimeEntry->CastTime))
    {
        // Capture the baseline after summoning costs, immediately before the first native outer pulse.
        if (tide && cast.ManaBefore.empty())
            _impl->SampleMana(cast, owner, LocalPlayers(owner->GetMap()), now, true, true);

        manaPreparation->Pulse =
            ObservedPulse{key,
                          {caster->GetGUID().GetRawValue(), cast.Generation, source->GetTickNumber()},
                          now,
                          source->GetId(),
                          spell->GetOriginalCaster()->GetGUID().GetRawValue(),
                          {}};
    }
}

std::optional<HealPulseTicket> SupportEffectObserver::TakeHealPulse(Spell* spell)
{
    if (!spell || !spell->GetCaster())
        return std::nullopt;
    CastKey const key{spell->GetCaster()->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id};
    auto found = _impl->HealPreparations.find(key);
    if (found == _impl->HealPreparations.end())
        return std::nullopt;
    if (found->second.Ambiguous)
        return std::nullopt;
    auto ticket = found->second.Ticket;
    _impl->HealPreparations.erase(found);
    auto const* source = spell->GetTriggeredByAuraSpellInfo();
    auto now = MonotonicNow();
    if (!ticket || !source || source->Id != ticket->SourceSpellId ||
        spell->GetTriggeredByAuraTickNumber() != ticket->Pulse.Tick || !spell->IsTriggered() || spell->GetCastTime() ||
        now < ticket->PreparedAt || now - ticket->PreparedAt >= 1000)
        return std::nullopt;
    return ticket;
}

void SupportEffectObserver::Executed(Unit* caster, Spell* spell)
{
    if (!caster || !spell)
        return;
    auto now = MonotonicNow();
    if (Player* player = caster->ToPlayer())
        if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
            if (auto const& reservations = ai->GetSupportState().Reservations())
            {
                auto intent = ai->GetSupportState().Intent();
                auto const resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
                auto previous = _impl->Casts.find({player->GetGUID().GetRawValue(), resource});
                if (previous != _impl->Casts.end() && previous->second.SpellId == spell->GetSpellInfo()->Id &&
                    CurrentActor(player, previous->second.Actor))
                    intent = previous->second.Intent;
                ObserveCapacity(*player, *spell, *reservations, intent, now);
                auto const assigned = intent && intent->Origin == ExecutionOrigin::AssignedTask ? intent->Token.Id : 0;
                if (auto budget = ForecastSupportBudget(*player, spell->GetSpellInfo()->Id))
                {
                    for (std::uint8_t index = 0; index < budget->TotemSlotCount; ++index)
                        reservations->InvalidateUsage(
                            {player->GetGUID().GetRawValue(), ResourceKind::TotemSlot, budget->TotemSlots[index], 0},
                            {now, now + 1}, OverrideReason(intent), assigned);
                    if (budget->ExclusivePet)
                        reservations->InvalidateUsage({player->GetGUID().GetRawValue(), ResourceKind::Pet, 1, 0},
                                                      {now, now + 1}, OverrideReason(intent), assigned);
                }
            }
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    if (!resource)
    {
        if (caster->IsPlayer() && !spell->IsTriggered())
        {
            auto prepared = _impl->Prepared.find({caster->GetGUID().GetRawValue(), spell->GetSpellInfo()->Id});
            if (prepared != _impl->Prepared.end() && CurrentActor(caster->ToPlayer(), prepared->second.Actor) &&
                caster->ToPlayer()->GetCurrentSpell(prepared->second.Container) == spell)
                _impl->Prepared.erase(prepared);
        }
        _impl->ExecutedManaPulse(caster, spell, now);
        return;
    }
    Player* player = caster->ToPlayer();
    if (!player)
        return;
    auto found = _impl->Casts.find({player->GetGUID().GetRawValue(), resource});
    if (found == _impl->Casts.end() || found->second.SpellId != spell->GetSpellInfo()->Id ||
        found->second.SpellCookie != NativeCookie(spell) || !CurrentActor(player, found->second.Actor))
        return;
    auto& cast = found->second;
    if (!_impl->Commit(cast, resource, now))
        return;
    _impl->ReconcileCooldown(cast, player, resource, now);
    _impl->Observe(cast, EVIDENCE_CAST_EXECUTED, 0, now);
    auto const* task = _impl->Task(cast);
    if (!task)
        return;
    auto const* definition = FindSupportAbility(task->Family);
    if (!definition)
        return;
    if (definition->Mana)
        _impl->SampleMana(cast, player, LocalPlayers(player->GetMap()), now, true);
    auto const taskToken = task->Token;
    auto const taskReservations = cast.Reservations;
    if (definition->Mode == AbilityMode::Resurrection && cast.CanObserveRezOffer)
        if (auto* unit = ObjectAccessor::GetUnit(*player, ObjectGuid(cast.Target)); unit && unit->IsPlayer())
        {
            auto* recipient = unit->ToPlayer();
            if (CurrentRecipient(cast, recipient) &&
                recipient->GetSession()->GetSessionEpoch() == cast.TargetSessionEpoch &&
                recipient->isResurrectRequestedBy(player->GetGUID()))
            {
                cast.RezOfferObserved = true;
                _impl->Observe(cast, EVIDENCE_REZ_OFFER, cast.Target, now);
            }
        }
    if (task->Family == AbilityFamily::ManaTide)
    {
        ObjectGuid summon = player->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
        Creature* totem = player->GetMap()->GetCreature(summon);
        if (totem && summon.GetRawValue() != cast.PreviousWaterTotemGuid &&
            totem->GetOwnerGUID() == player->GetGUID() && totem->GetUInt32Value(UNIT_CREATED_BY_SPELL) == cast.SpellId)
        {
            cast.SummonGuid = summon.GetRawValue();
            cast.Reservations->ObserveNativeSource(task->Token, cast.Generation, cast.SummonGuid);
            _impl->Observe(cast, EVIDENCE_SUMMON, 0, now);
        }
    }
    if (spell->GetSpellInfo()->IsChanneled() && player->GetUInt32Value(UNIT_CHANNEL_SPELL) == cast.SpellId &&
        spell->GetCastTimeRemaining() > 0)
    {
        cast.ChannelEnds = now + static_cast<Milliseconds>(spell->GetCastTimeRemaining());
        _impl->Observe(cast, EVIDENCE_CHANNEL, 0, now);
    }
    for (auto const& target : *spell->GetUniqueTargetInfo())
    {
        if (!target.processed || target.timeDelay || !target.effectMask || target.missCondition != SPELL_MISS_NONE)
            continue;
        Unit* unit = ObjectAccessor::GetUnit(*player, target.targetGUID);
        if (!CurrentRecipient(cast, unit) || unit->GetMap() != player->GetMap())
            continue;
        if (definition->Mana && IsManaRecipientEligible(*spell, *unit, target.effectMask))
            _impl->Observe(cast, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS, target.targetGUID.GetRawValue(),
                           now);
        if (!IsDirectSupportAura(cast.SpellId))
            for (auto auraId : definition->AuraIds)
                if (Aura* aura = unit->GetAura(auraId, player->GetGUID()))
                    AuraApplied(unit, aura);
    }
    taskReservations->Finish(taskToken, now);
}

void SupportEffectObserver::Healed(Player* caster, Spell* spell, Unit* recipient, std::int32_t effectiveHeal)
{
    if (!caster || !spell || !recipient || effectiveHeal <= 0 || !recipient->IsPlayer() ||
        spell->GetCaster() != caster || caster->GetMap() != recipient->GetMap() ||
        caster->GetCurrentSpell(spell->GetCurrentContainer()) != spell)
        return;
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    auto found = _impl->Casts.find({caster->GetGUID().GetRawValue(), resource});
    if (!resource || found == _impl->Casts.end())
        return;
    auto& cast = found->second;
    auto const* task = _impl->Task(cast);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(caster);
    auto* player = recipient->ToPlayer();
    if (!task || !definition || definition->Mode != AbilityMode::InstantHeal || !ai ||
        !CurrentRecipient(cast, recipient) || cast.SpellId != spell->GetSpellInfo()->Id ||
        cast.SpellCookie != NativeCookie(spell) || !CurrentActor(caster, cast.Actor) ||
        cast.Target != player->GetGUID().GetRawValue() || !player->GetSession() ||
        cast.TargetSessionEpoch != player->GetSession()->GetSessionEpoch() ||
        task->TargetSessionEpoch != cast.TargetSessionEpoch ||
        task->Token.ActorControlEpoch != ai->GetSupportState().ControlEpoch() ||
        task->Token.ActorSpatialEpoch != ai->GetSupportState().SpatialEpoch())
        return;
    auto now = MonotonicNow();
    if (!_impl->Commit(cast, resource, now))
        return;
    _impl->Observe(cast, EVIDENCE_CAST_EXECUTED | EVIDENCE_NATIVE_EFFECT | EVIDENCE_RECIPIENTS, cast.Target, now);
    _impl->ReconcileCooldown(cast, caster, resource, now);
    cast.Reservations->Finish(task->Token, now);
}

void SupportEffectObserver::HealedPulse(HealPulseTicket const& ticket, Spell* spell, Unit* recipient,
                                        std::int32_t effectiveHeal)
{
    if (!spell || !recipient || effectiveHeal <= 0 || !spell->GetCaster() || !spell->GetCaster()->IsPlayer() ||
        !spell->GetCaster()->ToPlayer()->GetSession() ||
        spell->GetCaster()->GetGUID().GetRawValue() != ticket.CasterGuid ||
        spell->GetCaster()->ToPlayer()->GetSession()->GetSessionEpoch() != ticket.CasterSessionEpoch ||
        spell->GetSpellInfo()->Id != ticket.SpellId || !spell->GetTriggeredByAuraSpellInfo() ||
        spell->GetTriggeredByAuraSpellInfo()->Id != ticket.SourceSpellId ||
        spell->GetTriggeredByAuraTickNumber() != ticket.Pulse.Tick || !spell->GetOriginalCaster() ||
        spell->GetOriginalCaster()->GetGUID().GetRawValue() != ticket.Token.Actor.Guid)
        return;
    auto resource = SupportResourceForSpell(ticket.SourceSpellId);
    auto found = _impl->Casts.find({ticket.Token.Actor.Guid, resource});
    Unit* root = ObjectAccessor::GetUnit(*recipient, ObjectGuid(ticket.Token.Actor.Guid));
    Player* owner = root ? root->ToPlayer() : nullptr;
    auto* ai = owner ? sPlayerbotsMgr.GetLifecycleAI(owner) : nullptr;
    if (!resource || found == _impl->Casts.end() || !ai)
        return;
    auto& cast = found->second;
    auto const* task = _impl->Task(cast);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    if (!task || !definition || definition->Mode != AbilityMode::Channel || definition->Mana ||
        task->Token != ticket.Token || cast.Generation != ticket.Pulse.Generation || !cast.Committed ||
        !CurrentActor(owner, cast.Actor) || !CurrentRecipient(cast, recipient) ||
        owner->GetMap() != recipient->GetMap() || !owner->InSamePhase(recipient) ||
        task->Token.ActorControlEpoch != ai->GetSupportState().ControlEpoch() ||
        task->Token.ActorSpatialEpoch != ai->GetSupportState().SpatialEpoch())
        return;
    auto now = MonotonicNow();
    _impl->Observe(cast, EVIDENCE_NATIVE_EFFECT | EVIDENCE_RECIPIENTS, recipient->GetGUID().GetRawValue(), now);
    cast.Reservations->ObservePulse(task->Token, cast.Generation, recipient->GetGUID().GetRawValue(), ticket.Pulse,
                                    now);
    cast.Reservations->Finish(task->Token, now);
}

void SupportEffectObserver::Cancelled(Player* caster, Spell* spell)
{
    if (!caster || !spell)
        return;
    auto resource = SupportResourceForSpell(spell->GetSpellInfo()->Id);
    CastKey const key{caster->GetGUID().GetRawValue(), resource ? resource : spell->GetSpellInfo()->Id};
    if (Spell* current = caster->GetCurrentSpell(spell->GetCurrentContainer()); current && current != spell)
        return;
    if (auto cast = _impl->Casts.find(key); cast != _impl->Casts.end() &&
                                            cast->second.SpellId == spell->GetSpellInfo()->Id &&
                                            cast->second.SpellCookie == NativeCookie(spell) &&
                                            CurrentActor(caster, cast->second.Actor) && cast->second.ChannelEnds)
        cast->second.ChannelInterrupted = true;
    auto prepared = _impl->Prepared.find(key);
    if (prepared != _impl->Prepared.end() && prepared->second.SpellId == spell->GetSpellInfo()->Id &&
        prepared->second.SpellCookie == NativeCookie(spell) && prepared->second.Target == TargetGuid(*spell) &&
        CurrentActor(caster, prepared->second.Actor))
    {
        if (prepared->second.Reservations && prepared->second.Intent &&
            prepared->second.Intent->Origin == ExecutionOrigin::AssignedTask)
            prepared->second.Reservations->CancelPreparation(prepared->second.Intent->Token,
                                                             prepared->second.Generation);
        _impl->Prepared.erase(prepared);
    }
}

void SupportEffectObserver::AuraHit(Player* caster, Spell* spell, Unit* recipient, Aura* aura)
{
    if (!caster || !spell || !recipient || !aura || spell->GetCaster() != caster || aura->IsRemoved() ||
        caster->GetMap() != recipient->GetMap() || !caster->InSamePhase(recipient) ||
        aura->GetCasterGUID() != caster->GetGUID() || recipient->GetAura(aura->GetId(), caster->GetGUID()) != aura)
        return;
    auto id = spell->GetSpellInfo()->Id;
    if (!IsDirectSupportAura(id))
        return;
    auto resource = SupportResourceForSpell(id);
    // The native hit can scale a positive aura to the recipient's level.
    // Keep that rank in its native chain and canonical resource, not just its ID.
    if (aura->GetId() != id &&
        (SupportResourceForAura(aura->GetId()) != resource || !spell->GetSpellInfo()->IsRankOf(aura->GetSpellInfo())))
        return;
    auto found = _impl->Casts.find({caster->GetGUID().GetRawValue(), resource});
    if (found == _impl->Casts.end())
        return;
    auto& cast = found->second;
    auto now = MonotonicNow();
    if (cast.SpellId != spell->GetSpellInfo()->Id || cast.SpellCookie != NativeCookie(spell) ||
        !CurrentActor(caster, cast.Actor) || now >= cast.Expires)
        return;
    auto const* task = _impl->Task(cast);
    if ((id == 32182 || id == 2825) && task && task->Family == AbilityFamily::Heroism)
    {
        auto* melee = aura->GetEffect(EFFECT_0);
        auto* casting = aura->GetEffect(EFFECT_2);
        if (!melee || !casting || melee->GetAuraType() != SPELL_AURA_MOD_MELEE_RANGED_HASTE ||
            casting->GetAuraType() != SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK || melee->GetAmount() <= 0 ||
            casting->GetAmount() <= 0 || aura->GetDuration() <= 0)
            return;
    }
    if (id == 50720 && task && task->Family == AbilityFamily::Vigilance &&
        (recipient->GetGUID().GetRawValue() != task->TargetGuid || !aura->GetScriptByName("spell_warr_vigilance") ||
         !recipient->GetThreatMgr().HasRedirects()))
        return;
    if (id == 6940 && task && IsAutomaticTankExternal(*task))
    {
        auto* split = aura->GetEffect(EFFECT_0);
        if (task->Family != AbilityFamily::HandOfSacrifice || recipient->GetGUID().GetRawValue() != task->TargetGuid ||
            !CurrentRecipient(cast, recipient) || !split || split->GetAmount() != 30 ||
            !aura->GetScriptByName("spell_pal_hand_of_sacrifice") ||
            !aura->GetScriptByName("playerbots_support_aura_observer") || !CoveredSacrificeCaster(*caster, 1000) ||
            _impl->Auras.size() >= MaximumObservations ||
            _impl->NextGeneration == std::numeric_limits<std::uint64_t>::max())
        {
            // This exact automatic hit cannot be monitored safely. No manual aura enters this branch.
            aura->Remove();
            return;
        }
    }
    if (id == 64205 && task && task->Family == AbilityFamily::DivineSacrifice && task->Trigger.SourceExecutedAt &&
        !task->AssignmentAuthority && recipient == caster && aura->GetOwner() == caster)
    {
        auto* shield = caster->GetAura(642, caster->GetGUID());
        auto* split = aura->GetEffect(EFFECT_0);
        if (!shield || !aura->IsArea() || !split || split->GetAuraType() != SPELL_AURA_SPLIT_DAMAGE_PCT ||
            split->GetAmount() != 30 || !aura->GetScriptByName("spell_pal_divine_sacrifice") ||
            aura->GetDuration() <= 0 || aura->GetDuration() > 10000 ||
            !CoveredSacrificeCaster(*caster, static_cast<uint32>(aura->GetDuration()) + 1000) ||
            !ArmPartySacrifice(*aura, *shield))
        {
            aura->Remove();
            return;
        }

        // UnitAura::FillTargetMap applies the same area object without a separate Spell::AfterHit
        // per party member. Only credit actual applications of this exact native cast.
        auto recipients = task->Recipients;
        _impl->ApplyAura(cast, caster, caster, aura, resource, now);
        for (auto guid : recipients)
            if (auto* p = ObjectAccessor::GetPlayer(*caster, ObjectGuid(guid)))
                if (p->GetGroup() == caster->GetGroup() && p->GetSubGroup() == caster->GetSubGroup() &&
                    p->GetAura(64205, caster->GetGUID()) == aura)
                    _impl->ApplyAura(cast, caster, p, aura, resource, now);
        return;
    }
    if (id == 64205 && task && task->Family == AbilityFamily::DivineGuardian)
    {
        if (recipient != caster || !_impl->Commit(cast, resource, now))
            return;
        auto const token = task->Token;
        auto const generation = cast.Generation;
        auto const reservations = cast.Reservations;
        // This exact root hit owns the redirect, even if the bounded generic aura
        // registry missed it. Preserve 70940 and every assigned/manual DSac redirect.
        aura->Remove();
        // Removal can re-enter native code and replace the current cast/assignment.
        reservations->Observe(token, generation, EVIDENCE_REDIRECT_CANCELLED, 0, now);
        return;
    }
    _impl->ApplyAura(cast, caster, recipient, aura, resource, now);
}

void SupportEffectObserver::ThreatSourceHit(Player* caster, Spell* spell, Unit* recipient, Aura* aura)
{
    if (!caster || !spell || !recipient || spell->GetCaster() != caster)
        return;
    auto id = spell->GetSpellInfo()->Id;
    if (id != 34477 && id != 57934)
        return;
    auto found = _impl->Casts.find({caster->GetGUID().GetRawValue(), id});
    if (found == _impl->Casts.end())
        return;
    auto& cast = found->second;
    if (cast.SpellId != id || cast.SpellCookie != NativeCookie(spell) || !CurrentActor(caster, cast.Actor) ||
        !_impl->CurrentTask(cast) || MonotonicNow() >= cast.Expires)
        return;
    // The pinned native effect 130 configures the redirect on the explicit target hit.
    // HasRedirects alone cannot identify its recipient and is never the source witness.
    if (recipient == ExplicitTarget(*spell) && recipient->GetGUID().GetRawValue() == cast.Target &&
        CurrentRecipient(cast, recipient) && caster->GetMap() == recipient->GetMap() && caster->InSamePhase(recipient))
        for (auto const& hit : *spell->GetUniqueTargetInfo())
            if (hit.targetGUID == recipient->GetGUID() && (hit.effectMask & (1u << EFFECT_0)) &&
                hit.missCondition == SPELL_MISS_NONE)
                cast.ThreatTargetHit = true;
    if (recipient == caster && aura && !aura->IsRemoved() && aura->GetId() == id &&
        aura->GetCasterGUID() == caster->GetGUID() && caster->GetAura(id, caster->GetGUID()) == aura)
    {
        cast.ThreatSourceCookie = NativeCookie(aura);
        cast.ThreatSourceGeneration = _impl->Generation();
    }
}

void SupportEffectObserver::RedirectApplied(Player* caster, Spell* spell, std::uintptr_t cookie)
{
    if (!caster || !caster->GetSession() || !caster->IsInWorld() || !caster->GetGroup() || !spell ||
        spell->GetCaster() != caster || !cookie || !caster->GetThreatMgr().HasRedirects())
        return;

    auto id = spell->GetSpellInfo()->Id;
    auto* unit = ExplicitTarget(*spell);
    auto* target = unit ? unit->ToPlayer() : nullptr;
    auto* aura = caster->GetAura(id, caster->GetGUID());
    if ((id != 34477 && id != 57934) || !target || target == caster || !target->GetSession() || !target->IsInWorld() ||
        !target->IsAlive() || target->GetGroup() != caster->GetGroup() || target->GetMap() != caster->GetMap() ||
        !target->InSamePhase(caster) || !aura || NativeCookie(aura) != cookie || aura->IsRemoved() ||
        aura->GetDuration() <= 0)
        return;

    // SpellEffects.cpp EffectRedirectThreat uses the explicit target. The registry alone has no recipient API.
    for (auto const& hit : *spell->GetUniqueTargetInfo())
    {
        if (hit.targetGUID != target->GetGUID() || !(hit.effectMask & (1u << EFFECT_0)) ||
            hit.missCondition != SPELL_MISS_NONE)
            continue;

        CastKey key{caster->GetGUID().GetRawValue(), id};
        if (_impl->Redirects.size() < MaximumObservations || _impl->Redirects.contains(key))
            _impl->Redirects[key] = {caster->GetGroup()->GetGUID().GetRawValue(),
                                     caster->GetSession()->GetSessionEpoch(),
                                     target->GetGUID().GetRawValue(),
                                     target->GetSession()->GetSessionEpoch(),
                                     id,
                                     cookie,
                                     MonotonicNow() + static_cast<Milliseconds>(aura->GetDuration())};
        return;
    }
}

bool SupportEffectObserver::ActiveRedirect(Player& tank, std::uint32_t root) const
{
    if (!tank.GetGroup() || !tank.IsAlive() || !tank.IsInWorld() || !tank.GetSession() ||
        (root != 34477 && root != 57934))
        return false;

    auto now = MonotonicNow();
    for (auto* ref = tank.GetGroup()->GetFirstMember(); ref; ref = ref->next())
    {
        auto* caster = ref->GetSource();
        if (!caster || caster == &tank || !caster->GetSession() || !caster->IsAlive() || !caster->IsInWorld() ||
            caster->GetMap() != tank.GetMap() || !tank.InSamePhase(caster) || caster->GetGroup() != tank.GetGroup() ||
            !caster->GetThreatMgr().HasRedirects())
            continue;

        auto found = _impl->Redirects.find({caster->GetGUID().GetRawValue(), root});
        if (found == _impl->Redirects.end())
            continue;

        auto const& witness = found->second;
        auto* aura = caster->GetAura(witness.Aura, caster->GetGUID());
        if (aura && !aura->IsRemoved() && aura->GetDuration() > 0 &&
            witness.Matches(tank.GetGroup()->GetGUID().GetRawValue(), caster->GetSession()->GetSessionEpoch(),
                            tank.GetGUID().GetRawValue(), tank.GetSession()->GetSessionEpoch(), NativeCookie(aura),
                            now))
            return true;
    }
    return false;
}

void SupportEffectObserver::ThreatSourceChanged(Unit* recipient, Aura* aura, bool removed, bool normalRemoval)
{
    if (!recipient || !aura || (aura->GetId() != 34477 && aura->GetId() != 57934) ||
        aura->GetCasterGUID() != recipient->GetGUID())
        return;
    auto redirect = _impl->Redirects.find({recipient->GetGUID().GetRawValue(), aura->GetId()});
    if (redirect != _impl->Redirects.end() && (!removed || redirect->second.Cookie == NativeCookie(aura)))
    {
        // spell_hunter.cpp and spell_rogue.cpp keep a redirect only for default removal with a live proc.
        auto proc = aura->GetId() == 34477 ? 35079u : 59628u;
        Aura* child = normalRemoval ? recipient->GetAura(proc, recipient->GetGUID()) : nullptr;
        if (removed && child && !child->IsRemoved() && child->GetDuration() > 0 &&
            recipient->GetThreatMgr().HasRedirects())
        {
            redirect->second.Aura = proc;
            redirect->second.Cookie = NativeCookie(child);
            redirect->second.Expires = MonotonicNow() + static_cast<Milliseconds>(child->GetDuration());
        }
        else
            _impl->Redirects.erase(redirect);
    }

    auto found = _impl->Casts.find({recipient->GetGUID().GetRawValue(), aura->GetId()});
    if (found == _impl->Casts.end() || (removed && found->second.ThreatSourceCookie != NativeCookie(aura)))
        return;
    // REAL_OR_REAPPLY also catches refreshes which retain the same Aura address.
    found->second.ThreatSourceCookie = 0;
    found->second.ThreatSourceGeneration = 0;
    found->second.ThreatBuffHit = false;
}

std::optional<ThreatProcTicket> SupportEffectObserver::TakeThreatProc(Spell* spell)
{
    if (!spell)
        return std::nullopt;
    auto found = _impl->ThreatPreparations.find(NativeCookie(spell));
    if (found == _impl->ThreatPreparations.end())
        return std::nullopt;
    auto ticket = found->second;
    _impl->ThreatPreparations.erase(found);
    auto const* source = spell->GetTriggeredByAuraSpellInfo();
    auto now = MonotonicNow();
    if (!ticket || !source || source->Id != ticket->SourceSpellId || spell->GetSpellInfo()->Id != ticket->SpellId ||
        !spell->IsTriggered() || !spell->HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY) || spell->GetCastTime() ||
        spell->GetSpellInfo()->Speed || spell->GetSpellInfo()->IsChanneled() || now < ticket->PreparedAt ||
        now - ticket->PreparedAt >= 1000)
        return std::nullopt;
    return ticket;
}

void SupportEffectObserver::ThreatProcHit(ThreatProcTicket const& ticket, Spell* spell, Unit* recipient, Aura* aura)
{
    auto* caster = spell && spell->GetCaster() ? spell->GetCaster()->ToPlayer() : nullptr;
    if (!caster || !recipient || !aura || aura->IsRemoved() || !CurrentActor(caster, ticket.Token.Actor) ||
        spell->GetSpellInfo()->Id != ticket.SpellId || aura->GetId() != ticket.SpellId ||
        !spell->GetTriggeredByAuraSpellInfo() || spell->GetTriggeredByAuraSpellInfo()->Id != ticket.SourceSpellId ||
        aura->GetCasterGUID() != caster->GetGUID() || recipient->GetAura(aura->GetId(), caster->GetGUID()) != aura)
        return;
    auto found = _impl->Casts.find({ticket.Token.Actor.Guid, ticket.SourceSpellId});
    if (found == _impl->Casts.end())
        return;
    auto& cast = found->second;
    auto const* task = _impl->CurrentTask(cast);
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(caster);
    Unit* target = ObjectAccessor::GetUnit(*caster, ObjectGuid(cast.Target));
    auto now = MonotonicNow();
    bool const targetBuff = ticket.SpellId == 57933;
    if (!task || task->Token != ticket.Token || cast.Generation != ticket.CastGeneration ||
        cast.ThreatSourceGeneration != ticket.SourceGeneration || !cast.ThreatTargetHit || !ai ||
        task->Token.ActorControlEpoch != ai->GetSupportState().ControlEpoch() ||
        task->Token.ActorSpatialEpoch != ai->GetSupportState().SpatialEpoch() || !target || !target->IsAlive() ||
        !CurrentRecipient(cast, target) || caster->GetMap() != target->GetMap() || !caster->InSamePhase(target) ||
        recipient != (targetBuff ? target : caster) || now >= cast.Expires)
        return;
    if (task->OpenerEnemyGuid)
    {
        auto roster = GroupRosterStore::Instance().Snapshot(task->Token.Context.GroupGuid, now);
        if (!roster || !IsCurrentThreatOpener(*ai, *task, *roster))
            return;
    }
    if (targetBuff)
        cast.ThreatBuffHit = true;
    else if (ticket.SourceSpellId == 57934 && !cast.ThreatBuffHit)
        return;
    _impl->ApplyAura(cast, caster, recipient, aura, ticket.SourceSpellId, now);
}

void SupportEffectObserver::AuraApplied(Unit* recipient, Aura* aura)
{
    if (!recipient || !aura || aura->IsRemoved() || recipient->GetAura(aura->GetId(), aura->GetCasterGUID()) != aura)
        return;
    auto resource = SupportResourceForAura(aura->GetId());
    if (!resource)
        return;
    if (resource == 34477 || resource == 57934)
        return;  // Only the exact native source/proc chain can acknowledge a threat-transfer task.
    if (IsDirectSupportAura(aura->GetId()))
    {
        // An apply/reapply callback has no parent cast. End the old witness;
        // only the native AfterHit callback may establish a new one.
        AuraKey const key{recipient->GetGUID().GetRawValue(), aura->GetId(), aura->GetCasterGUID().GetRawValue()};
        if (auto old = _impl->Auras.find(key); old != _impl->Auras.end())
        {
            _impl->Confirm(key, old->second, MonotonicNow());
            _impl->Auras.erase(old);
        }
        return;
    }
    Unit* caster = ObjectAccessor::GetUnit(*recipient, aura->GetCasterGUID());
    Player* owner = caster ? caster->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;
    if (!owner || owner->GetMap() != recipient->GetMap())
        return;
    auto found = _impl->Casts.find({owner->GetGUID().GetRawValue(), resource});
    if (found == _impl->Casts.end() || !CurrentActor(owner, found->second.Actor))
        return;
    auto now = MonotonicNow();
    auto& cast = found->second;
    _impl->ApplyAura(cast, owner, recipient, aura, resource, now);
}

void SupportEffectObserver::AuraRemoved(Unit* recipient, Aura* aura)
{
    if (!recipient || !aura)
        return;
    // A native remove callback may re-enter spell code and apply a replacement aura
    // before reaching this hook. The old callback must not retire that replacement.
    if (Aura* current = recipient->GetAura(aura->GetId(), aura->GetCasterGUID()); current && current != aura)
        return;
    if (aura->GetId() == 642 && recipient->IsPlayer() && aura->GetCasterGUID() == recipient->GetGUID())
    {
        _impl->CheckAutomaticHand(*recipient->ToPlayer(), true);
        return;
    }
    if (aura->GetId() == 16191 && recipient->IsTotem() && aura->GetCasterGUID() == recipient->GetGUID())
    {
        auto* owner = recipient->GetCharmerOrOwnerPlayerOrPlayerItself();
        auto cast = owner ? _impl->Casts.find({owner->GetGUID().GetRawValue(), 16190}) : _impl->Casts.end();
        if (cast != _impl->Casts.end() && CurrentActor(owner, cast->second.Actor) &&
            owner->GetMap() == recipient->GetMap() && cast->second.SummonGuid == recipient->GetGUID().GetRawValue() &&
            recipient->GetOwnerGUID() == owner->GetGUID() &&
            recipient->GetUInt32Value(UNIT_CREATED_BY_SPELL) == cast->second.SpellId)
            if (auto const* task = _impl->Task(cast->second))
                cast->second.Reservations->ObserveNativeSourceEnd(task->Token, cast->second.Generation,
                                                                  cast->second.SummonGuid, MonotonicNow());
    }
    if (!SupportResourceForAura(aura->GetId()))
        return;
    AuraKey const key{recipient->GetGUID().GetRawValue(), aura->GetId(), aura->GetCasterGUID().GetRawValue()};
    auto found = _impl->Auras.find(key);
    if (found == _impl->Auras.end() || found->second.AuraCookie != NativeCookie(aura))
        return;
    _impl->Confirm(found->first, found->second, MonotonicNow());
    _impl->Auras.erase(found);
}

void SupportEffectObserver::Update(Map* map)
{
    if (!map)
        return;
    _impl->Interrupts.Expire(MonotonicNow());
    // Native instant prepare -> cast callbacks are synchronous. Leftover value markers are abandoned prepares.
    _impl->HealPreparations.clear();
    _impl->ManaPreparations.clear();
    _impl->ThreatPreparations.clear();
    auto now = MonotonicNow();
    std::erase_if(_impl->Redirects, [now](auto const& entry) { return now >= entry.second.Expires; });
    auto localPlayers = !_impl->Auras.empty() || !_impl->Casts.empty() || !_impl->Prepared.empty()
                            ? LocalPlayers(map)
                            : std::map<std::uint64_t, Player*>{};
    // A native aura removal can mutate both registries. Iterate the independent map-player snapshot first.
    for (auto const& [guid, player] : localPlayers)
    {
        _impl->CheckAutomaticHand(*player, false);
        CheckPartySacrifice(*player);
    }

    for (auto it = _impl->Auras.begin(); it != _impl->Auras.end();)
    {
        auto const& [recipient, spellId, caster] = it->first;
        auto cast = _impl->Casts.find(it->second.Cast);
        auto local = localPlayers.find(it->second.Cast.first);
        Player* owner = local != localPlayers.end() ? local->second : nullptr;
        Unit* unit = owner ? ObjectAccessor::GetUnit(*owner, ObjectGuid(recipient)) : nullptr;
        if (cast == _impl->Casts.end() || !CurrentActor(owner, cast->second.Actor) ||
            !CurrentRecipient(cast->second, unit) ||
            NativeCookie(unit->GetAura(spellId, ObjectGuid(caster))) != it->second.AuraCookie)
        {
            it = _impl->Auras.erase(it);
            continue;
        }
        if (spellId == 31821 && it->second.ShadowArea)
        {
            auto& observed = cast->second;
            auto const* task = _impl->CurrentTask(observed);
            auto const& sample = it->second;
            if (!task || !observed.Committed || sample.CastGeneration != observed.Generation ||
                AmplifiedShadowArea(*owner, *task) != sample.ShadowArea ||
                !std::all_of(
                    task->Recipients.begin(), task->Recipients.end(), [&](auto guid)
                    { return CurrentRecipient(observed, ObjectAccessor::GetPlayer(*owner, ObjectGuid(guid))); }))
            {
                it = _impl->Auras.erase(it);
                continue;
            }

            // Only join consecutive observations of this exact mastery and resistance area.
            auto end = std::min({now, sample.Expires, task->EffectWindow.End});
            if (sample.Confirmed < end)
                for (auto guid : task->Recipients)
                    observed.Reservations->ObserveCoverage(task->Token, observed.Generation, guid,
                                                           {sample.Confirmed, end}, now);
        }
        if (spellId == 70940)
        {
            auto* area = unit->GetAura(spellId, ObjectGuid(caster));
            auto const* effect = area ? area->GetEffect(EFFECT_0) : nullptr;
            if (!effect || area->GetOwner() != owner || !area->IsArea() ||
                !GuardianLastsThroughImpact(effect->GetAmount(), effect->GetMiscValue(), area->GetDuration(), 0))
            {
                it = _impl->Auras.erase(it);
                continue;
            }
        }

        _impl->Confirm(it->first, it->second, now);
        ++it;
    }
    for (auto& [key, cast] : _impl->Casts)
        if (auto const* task = _impl->Task(cast))
        {
            auto local = localPlayers.find(cast.Actor.Guid);
            Player* actor = local != localPlayers.end() ? local->second : nullptr;
            _impl->SampleMana(cast, actor, localPlayers, now);
            _impl->ReconcileCooldown(cast, actor, key.second, now);
            if (CurrentActor(actor, cast.Actor) && cast.ChannelEnds && !cast.ChannelInterrupted)
            {
                Spell* channel = actor->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
                if (!channel || channel->GetSpellInfo()->Id != cast.SpellId ||
                    NativeCookie(channel) != cast.SpellCookie)
                {
                    if (now >= cast.ChannelEnds && cast.RequiredChannelPulses && cast.ChannelTicksConsistent &&
                        cast.ChannelPulses.size() >= cast.RequiredChannelPulses)
                        _impl->Observe(cast, EVIDENCE_CHANNEL_FINISHED, 0, now);
                    else
                        cast.ChannelInterrupted = true;
                }
            }
            if (!cast.Committed && task->PreparedIncarnation == cast.Generation && CurrentActor(actor, cast.Actor))
            {
                Spell* current = actor->GetCurrentSpell(cast.Container);
                if (!current || current->GetSpellInfo()->Id != cast.SpellId ||
                    NativeCookie(current) != cast.SpellCookie)
                    cast.Reservations->CancelPreparation(task->Token, cast.Generation);
            }
            cast.Reservations->Finish(task->Token, now);
        }
    std::erase_if(_impl->Prepared,
                  [&](auto const& entry)
                  {
                      if (entry.second.Expires >= now)
                          return false;
                      auto local = localPlayers.find(entry.second.Actor.Guid);
                      Player* actor = local != localPlayers.end() ? local->second : nullptr;
                      Spell* current = CurrentActor(actor, entry.second.Actor)
                                           ? actor->GetCurrentSpell(entry.second.Container)
                                           : nullptr;
                      // Keep an expired admission while its native cast remains. Its late finish must fail closed.
                      return !current || current->GetSpellInfo()->Id != entry.second.SpellId ||
                             TargetGuid(*current) != entry.second.Target;
                  });
    std::erase_if(_impl->Casts, [now](auto const& entry) { return entry.second.Expires < now; });
}

void SupportEffectObserver::Resurrected(Player* player, float restorePercent, bool applySickness)
{
    // The native request path resurrects with 0% and fills HP/power afterward.
    // A graveyard resurrection must not acknowledge a pending battle-res offer.
    if (!player || !player->IsAlive() || !player->GetSession() || restorePercent != 0.0f || applySickness)
        return;
    auto const now = MonotonicNow();
    for (auto& [key, cast] : _impl->Casts)
    {
        if (!cast.Committed || !cast.RezOfferObserved || !CurrentRecipient(cast, player) ||
            cast.Target != player->GetGUID().GetRawValue() ||
            cast.TargetSessionEpoch != player->GetSession()->GetSessionEpoch() ||
            !player->isResurrectRequestedBy(ObjectGuid(cast.Actor.Guid)))
            continue;
        auto const* task = _impl->Task(cast);
        auto* actor = ObjectAccessor::GetUnit(*player, ObjectGuid(cast.Actor.Guid));
        if (!task || !actor || actor->GetMap() != player->GetMap() || !CurrentActor(actor->ToPlayer(), cast.Actor))
            continue;
        // This records native offer + alive observations, never a forced human
        // accept or an invented amount of restored health/mana.
        _impl->Observe(cast, EVIDENCE_ALIVE, cast.Target, now);
        cast.Reservations->Finish(task->Token, now);
    }
}

bool SupportEffectObserver::OwnsAssignedChannel(Player* player, Spell* channel) const
{
    if (!player || !channel || player->GetCurrentSpell(CURRENT_CHANNELED_SPELL) != channel ||
        _impl->NextGeneration == std::numeric_limits<std::uint64_t>::max())
        return false;
    auto resource = SupportResourceForSpell(channel->GetSpellInfo()->Id);
    auto found = _impl->Casts.find({player->GetGUID().GetRawValue(), resource});
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    if (!ai || found == _impl->Casts.end())
        return false;
    auto const& cast = found->second;
    auto const* task = _impl->CurrentTask(cast);
    return task && !IsTerminal(task->State) && cast.Committed && cast.ChannelEnds && !cast.ChannelInterrupted &&
           cast.SpellId == channel->GetSpellInfo()->Id && cast.SpellCookie == NativeCookie(channel) &&
           CurrentActor(player, cast.Actor) && task->CastIncarnation == cast.Generation &&
           task->Token.ActorControlEpoch == ai->GetSupportState().ControlEpoch() &&
           task->Token.ActorSpatialEpoch == ai->GetSupportState().SpatialEpoch();
}

void SupportEffectObserver::Clear()
{
    _impl->Interrupts = {};
    _impl->Prepared.clear();
    _impl->Casts.clear();
    _impl->Redirects.clear();
    _impl->Auras.clear();
    _impl->ManaPreparations.clear();
    _impl->ThreatPreparations.clear();
    _impl->HealPreparations.clear();
}
}  // namespace PlayerbotPve

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticDefensiveSupport.h"

#include <set>

#include "Creature.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint32_t InfestSpell = 70541;
constexpr std::uint32_t LichKingEntry = 36597;
constexpr std::uint32_t DivineGuardianAura = 70940;
constexpr Milliseconds CastSafetyMargin = 250;
constexpr Milliseconds EffectAfterImpact = 7000;

GroupRosterMember const* CurrentMember(Player const& player, GroupRosterSnapshot const& roster)
{
    auto* session = player.GetSession();
    if (!session)
        return nullptr;
    auto member = std::find_if(roster.Members.begin(), roster.Members.end(),
                               [&](auto const& candidate) {
                                   return candidate.Guid == player.GetGUID().GetRawValue() &&
                                          candidate.SessionEpoch == session->GetSessionEpoch();
                               });
    return member == roster.Members.end() ? nullptr : &*member;
}

bool CoversRecipients(Player& caster, std::span<Player* const> recipients, Milliseconds remaining)
{
    auto const* aura = sSpellMgr->GetSpellInfo(DivineGuardianAura);
    if (!aura || aura->GetDuration() <= 0 || static_cast<Milliseconds>(aura->GetDuration()) <= remaining)
        return false;
    float radius = 0.0f;
    for (auto const& effect : aura->GetEffects())
        if (effect.Effect == SPELL_EFFECT_APPLY_AREA_AURA_RAID)
        {
            auto value = ObserveSupportSpellRadius(caster, *aura, effect.EffectIndex);
            if (!value)
                return false;
            if (!radius || *value < radius)
                radius = *value;
        }
    return radius > 0.0f && std::all_of(recipients.begin(), recipients.end(),
                                        [&](Player* recipient)
                                        {
                                            return caster.InSamePhase(recipient) && caster.IsFriendlyTo(recipient) &&
                                                   caster.IsWithinDistInMap(recipient, radius);
                                        });
}
}  // namespace

bool EncounterSupportAssignments::Begin(GroupContextKey const& context, Milliseconds now)
{
    if (!context.IsValid() || !now || now < _now)
        return false;
    bool const sameOwner = _context.GroupGuid == context.GroupGuid && _context.MapId == context.MapId &&
                           _context.InstanceId == context.InstanceId &&
                           _context.MapIncarnation == context.MapIncarnation;
    if (!sameOwner)
        _assignments.clear();
    if (!sameOwner || _context.PullEpoch != context.PullEpoch)
        _rotation = {};

    _context = context;
    _now = now;
    std::erase_if(_assignments,
                  [&](auto const& item) { return !item.second.Trigger.IsCurrent() || now >= item.second.ExpiresAt; });
    return true;
}

void EncounterSupportAssignments::Reconcile(EncounterCastSignal const& signal, SupportReservations const& reservations)
{
    auto found = _assignments.find(signal.Trigger.Occurrence);
    if (found == _assignments.end() || reservations.Context() != _context ||
        found->second.Token.Context.PullEpoch != _context.PullEpoch ||
        found->second.Trigger.Authority != signal.Trigger.Authority ||
        found->second.Trigger.SourceGuid != signal.Trigger.SourceGuid || !signal.Trigger.CanStart() ||
        signal.Executed || _now >= signal.ImpactAt)
        return;

    auto const* task = reservations.FindObservation(found->second.Token);
    if (task && task->Family == AbilityFamily::DivineGuardian && task->Trigger.Authority == signal.Trigger.Authority &&
        task->Trigger.Occurrence == signal.Trigger.Occurrence &&
        task->Trigger.SourceGuid == signal.Trigger.SourceGuid && FailedBeforeSupportCast(*task))
        _assignments.erase(found);
}

bool EncounterSupportAssignments::MayAssign(EncounterCastSignal const& signal) const
{
    return _context.IsValid() && signal.Context.MapId == _context.MapId &&
           signal.Context.InstanceId == _context.InstanceId && signal.Context.Incarnation == _context.MapIncarnation &&
           signal.Trigger.Authority && signal.Trigger.CanStart() && !signal.Executed && signal.PreparedAt <= _now &&
           _now < signal.ImpactAt && signal.ImpactAt < signal.ExpiresAt &&
           _assignments.size() < EncounterCastSignals::MaximumSignals &&
           !_assignments.contains(signal.Trigger.Occurrence);
}

bool EncounterSupportAssignments::Record(EncounterCastSignal const& signal, TaskToken const& token)
{
    if (!MayAssign(signal) || !token.IsValid() || token.Context != _context)
        return false;
    _assignments.emplace(signal.Trigger.Occurrence, Assignment{signal.Trigger, signal.ExpiresAt, token});
    _rotation.Record(token.Actor.Guid);
    return true;
}

void AutomaticDefensiveSupportPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                              SupportReservations& reservations,
                                              std::span<EncounterCastSignal const> signals, Milliseconds now)
{
    if (signals.empty() || !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        reservations.Context().WorldRosterRevision != roster.Revision || players.empty() || players.size() > 25 ||
        !_assignments.Begin(reservations.Context(), now) ||
        std::any_of(players.begin(), players.end(), [](auto* player) { return !player; }))
        return;
    std::vector<Player*> ordered(players.begin(), players.end());

    for (auto const& signal : signals)
    {
        _assignments.Reconcile(signal, reservations);
        if (!_assignments.MayAssign(signal) || signal.CanonicalSpell != InfestSpell ||
            signal.SourceEntry != LichKingEntry || signal.ImpactAt - now <= CastSafetyMargin)
            continue;
        auto* map = ordered.front()->GetMap();
        auto* source = map ? map->GetCreature(ObjectGuid(signal.Trigger.SourceGuid)) : nullptr;
        if (!source || !source->IsAlive() || !source->IsInCombat() || source->GetEntry() != signal.SourceEntry ||
            source->GetPhaseMask() != signal.PhaseMask)
            continue;
        std::vector<Player*> recipients;
        for (auto* player : ordered)
            if (player->GetMap() == map && player->IsAlive() && player->InSamePhase(source) &&
                player->IsInCombatWith(source) && source->IsValidAttackTarget(player))
            {
                auto const* member = CurrentMember(*player, roster);
                if (!member || member->Kind == RosterMemberKind::Unknown)
                {
                    recipients.clear();
                    break;
                }
                recipients.push_back(player);
            }
        if (recipients.empty())
            continue;
        std::set<std::uint64_t> failedActors;
        bool covered = false;
        for (auto const& task : reservations.Snapshot())
        {
            if (task.Family != AbilityFamily::DivineGuardian || !task.Trigger.IsCurrent())
                continue;

            bool sameSignal = task.Trigger.Authority == signal.Trigger.Authority;
            if (FailedBeforeSupportCast(task))
            {
                if (sameSignal)
                    failedActors.insert(task.Token.Actor.Guid);
                continue;
            }

            if (sameSignal || task.EffectWindow.Contains(signal.ImpactAt))
            {
                covered = true;
                break;
            }
        }
        if (covered)
            continue;

        auto const& rotation = _assignments.Rotation();
        std::sort(ordered.begin(), ordered.end(), [&](auto* left, auto* right)
                  { return rotation.Before(left->GetGUID().GetRawValue(), right->GetGUID().GetRawValue()); });
        for (auto* bot : ordered)
        {
            if (failedActors.contains(bot->GetGUID().GetRawValue()))
                continue;

            auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
            auto const* member = CurrentMember(*bot, roster);
            if (!ai || !member || member->Kind != RosterMemberKind::Bot ||
                bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
                ai->GetSupportState().Reservations().get() != &reservations || ai->GetSupportState().IsPaused() ||
                !bot->IsAlive() || !bot->IsInCombatWith(source) || bot->GetVehicle() || bot->GetCharmerGUID() ||
                bot->IsInFlight() || PlayerbotAdmin::IsBlocked(bot->GetGUID()) ||
                PlayerbotAdmin::IsHeld(bot->GetGUID()) || PlayerbotAdmin::IsSaving(bot->GetGUID()) ||
                !CoversRecipients(*bot, recipients, signal.ImpactAt - now))
                continue;
            auto spell = KnownSupportSpell(*bot, AbilityFamily::DivineGuardian);
            auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            auto cooldown = info ? ObserveSupportCooldown(*bot, *info) : std::nullopt;
            if (!cooldown || *cooldown)
                continue;
            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(spell, bot))
                continue;
            SupportRequest request;
            request.Family = AbilityFamily::DivineGuardian;
            request.TargetGuid = bot->GetGUID().GetRawValue();
            for (auto* player : recipients)
                request.Recipients.push_back(player->GetGUID().GetRawValue());
            request.CastWindow = {now, signal.ImpactAt - CastSafetyMargin};
            request.EffectWindow = {now, signal.ImpactAt + EffectAfterImpact};
            request.CoverageWindow = {signal.ImpactAt, signal.ImpactAt + 1};
            request.Trigger = signal.Trigger;
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
            {
                _assignments.Record(signal, result.Token);
                break;
            }
        }
    }
}
}  // namespace PlayerbotPve

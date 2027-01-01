/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticDefensiveSupport.h"

#include <set>

#include "AutomaticManaSupport.h"
#include "AutomaticTankExternal.h"
#include "Creature.h"
#include "EncounterCastObserver.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "GuardianCoveragePolicy.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "ShadowAuraMastery.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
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

bool ProtectedThroughImpact(Player& recipient, GroupRosterSnapshot const& roster, Milliseconds remaining)
{
    // UnitAura::FillTargetMap in SpellAuras.cpp uses the owner's raid and radius. Verify the actual
    // mitigation on this recipient. The party-only redirect 64205 is not raid damage reduction.
    for (auto const* effect : recipient.GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN))
    {
        if (effect->GetId() != DivineGuardianAura || effect->GetEffIndex() != EFFECT_0)
            continue;

        auto const* aura = effect->GetBase();
        if (!GuardianLastsThroughImpact(effect->GetAmount(), effect->GetMiscValue(), aura->GetDuration(), remaining) ||
            aura->IsRemoved() || recipient.GetAura(DivineGuardianAura, aura->GetCasterGUID()) != aura)
            continue;

        auto* unit = aura->GetCaster();
        auto* owner = unit ? unit->ToPlayer() : nullptr;
        auto const* member = owner ? CurrentMember(*owner, roster) : nullptr;
        if (!member || member->Kind == RosterMemberKind::Unknown || owner->GetGroup() != recipient.GetGroup() ||
            !owner->IsAlive() || !owner->IsInWorld() || owner->IsBeingTeleported() ||
            owner->IsDuringRemoveFromWorld() || owner->GetMap() != recipient.GetMap() ||
            !owner->InSamePhase(&recipient) || !owner->IsFriendlyTo(&recipient))
            continue;

        if (aura->IsArea())
        {
            auto radius = ObserveSupportSpellRadius(*owner, *aura->GetSpellInfo(), EFFECT_0);
            if (aura->GetOwner() != owner || !radius || !owner->IsWithinDistInMap(&recipient, *radius))
                continue;
        }
        return true;
    }
    return false;
}

std::vector<std::uint64_t> MissingGuardianRecipients(Player& caster, std::span<std::uint64_t const> recipients,
                                                     GroupRosterSnapshot const& roster, Milliseconds remaining)
{
    auto const* actor = CurrentMember(caster, roster);
    if (!actor || actor->Kind != RosterMemberKind::Bot || !caster.GetGroup() ||
        caster.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid || !caster.IsAlive() || !caster.IsInWorld() ||
        caster.IsDuringRemoveFromWorld() || caster.IsBeingTeleported() || recipients.empty() ||
        recipients.size() > 25 || !remaining || !roster.Authority || !roster.Authority->load(std::memory_order_acquire))
        return {};

    auto const* aura = sSpellMgr->GetSpellInfo(DivineGuardianAura);
    if (!aura || aura->GetDuration() <= 0 || static_cast<Milliseconds>(aura->GetDuration()) <= remaining)
        return {};
    float radius = 0.0f;
    for (auto const& effect : aura->GetEffects())
        if (effect.Effect == SPELL_EFFECT_APPLY_AREA_AURA_RAID)
        {
            auto value = ObserveSupportSpellRadius(caster, *aura, effect.EffectIndex);
            if (!value)
                return {};
            if (!radius || *value < radius)
                radius = *value;
        }
    if (radius <= 0.0f)
        return {};

    std::vector<std::uint64_t> missing;
    for (auto guid : recipients)
    {
        auto* unit = ObjectAccessor::GetUnit(caster, ObjectGuid(guid));
        auto* recipient = unit ? unit->ToPlayer() : nullptr;
        auto const* member = recipient ? CurrentMember(*recipient, roster) : nullptr;
        if (!member || member->Kind == RosterMemberKind::Unknown || recipient->GetGroup() != caster.GetGroup() ||
            recipient->GetSubGroup() != member->Subgroup || !recipient->IsAlive() || !recipient->IsInWorld() ||
            recipient->IsDuringRemoveFromWorld() || recipient->IsBeingTeleported() ||
            recipient->GetMap() != caster.GetMap() || !caster.InSamePhase(recipient) || !caster.IsFriendlyTo(recipient))
            return {};

        if (ProtectedThroughImpact(*recipient, roster, remaining))
            continue;

        // Aura::UpdateTargetMap filters both full-spell and effect-specific immunity.
        if (!caster.IsWithinDistInMap(recipient, radius) || recipient->IsImmunedToSpell(aura, &caster) ||
            recipient->IsImmunedToSpellEffect(aura, EFFECT_0, &caster))
            return {};

        missing.push_back(guid);
    }
    return missing;
}

constexpr uint32 PartySacrifice = 64205;
constexpr int32 SacrificeDuration = 10000;

bool HasSacrificeBinding(char const* name)
{
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(PartySacrifice);
    auto script = sObjectMgr->GetScriptId(name);
    return script && std::any_of(first, last, [script](auto const& row) { return row.second == script; });
}

// spell_pal_divine_sacrifice limits the sum only after a split. Unit::CalcAbsorbResist absorbs the
// victim's share before checking caster immunity. Never budget unshielded HP for a final large hit.
std::vector<std::uint64_t> PartyAtRisk(Player& bot, GroupRosterSnapshot const& roster, SupportReservations& ledger,
                                       SupportTrigger const& trigger, Milliseconds now, TaskToken const* own)
{
    auto const* actor = CurrentMember(bot, roster);
    auto const* info = sSpellMgr->GetSpellInfo(PartySacrifice);
    if (!trigger.SourceExecutedAt || !trigger.CanStart() || !actor || !bot.GetGroup() ||
        bot.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid || actor->Subgroup != bot.GetSubGroup() ||
        roster.Members.size() > 25 || !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        roster.Revision != ledger.Context().WorldRosterRevision || bot.getClass() != CLASS_PALADIN ||
        !FindAutomaticManaCaster(bot, roster, ledger) || (actor->Roles & lfg::PLAYER_ROLE_TANK) ||
        (actor->Flags & MEMBER_FLAG_MAINTANK) || PlayerbotAI::IsTank(&bot) || PlayerbotAI::IsTank(&bot, true) ||
        bot.IsCrowdControlled() || !info || info->GetMaxDuration() != SacrificeDuration ||
        KnownSupportSpell(bot, AbilityFamily::DivineSacrifice) != PartySacrifice ||
        !CoveredSacrificeCaster(bot, SacrificeDuration + 1000))
        return {};
    for (uint32 talent : {53527u, 53530u})
        if (bot.HasTalent(talent, bot.GetActiveSpec()) || bot.HasAura(talent) || bot.HasActiveSpell(talent))
            return {};

    auto* source = bot.GetMap()->GetCreature(ObjectGuid(trigger.SourceGuid));
    auto const* root = source ? FindIccMitigationCast(source->GetEntry()) : nullptr;
    auto* spell = source ? source->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    auto const* hit = spell ? spell->GetSpellInfo() : nullptr;
    if (!root || (root->Root != 70541 && root->Root != 69195) || !hit || !source->IsAlive() ||
        source->GetVictim() == &bot || !source->IsInCombatWith(&bot) || !source->InSamePhase(&bot) ||
        spell->getState() != SPELL_STATE_PREPARING || spell->GetCastTimeRemaining() <= int32(CastSafetyMargin) ||
        spell->GetCastTimeRemaining() >= SacrificeDuration ||
        hit->Id != sSpellMgr->GetSpellIdForDifficulty(root->Root, source) ||
        hit->GetSchoolMask() != SPELL_SCHOOL_MASK_SHADOW)
        return {};
    auto const damage = root->Root == 70541 ? EFFECT_1 : EFFECT_0;
    auto const& effect = info->Effects[EFFECT_0];
    auto radius = ObserveSupportSpellRadius(bot, *info, EFFECT_0);
    if (hit->Effects[damage].Effect != SPELL_EFFECT_SCHOOL_DAMAGE || !radius || *radius != 30.0f ||
        effect.Effect != SPELL_EFFECT_APPLY_AREA_AURA_PARTY || effect.ApplyAuraName != SPELL_AURA_SPLIT_DAMAGE_PCT ||
        effect.MiscValue != SPELL_SCHOOL_MASK_ALL || effect.BasePoints != 29 || effect.DieSides != 1 ||
        !HasSacrificeBinding("spell_pal_divine_sacrifice") || !HasSacrificeBinding("playerbots_support_aura_observer"))
        return {};

    for (auto const& task : ledger.Snapshot())
        if ((!own || task.Token != *own) && !FailedBeforeSupportCast(task) && now < task.EffectWindow.End &&
            task.CastWindow.Begin < now + SacrificeDuration &&
            (task.Family == AbilityFamily::DivineGuardian || task.Family == AbilityFamily::DivineSacrifice ||
             task.Family == AbilityFamily::AuraMastery || task.Family == AbilityFamily::HandOfSacrifice))
            return {};

    std::set<std::uint64_t> recipients;
    for (auto const& row : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(bot, ObjectGuid(row.Guid));
        if (p && p->HasAura(6940, bot.GetGUID()))
            return {};
        if (row.Subgroup != actor->Subgroup)
            continue;
        if (!p || CurrentMember(*p, roster) != &row || row.Kind == RosterMemberKind::Unknown ||
            p->GetGroup() != bot.GetGroup() || p->GetSubGroup() != actor->Subgroup || !p->IsInWorld() ||
            p->IsDuringRemoveFromWorld() || p->IsBeingTeleported() || p->GetSession()->IsLoggingOut() ||
            p->GetSession()->GetSessionOrigin() !=
                (row.Kind == RosterMemberKind::Bot ? SessionOrigin::Headless : SessionOrigin::HumanClient) ||
            p->HasAura(PartySacrifice) || p->HasAura(DivineGuardianAura) || p->HasAura(6940) ||
            p->HasAuraType(SPELL_AURA_SPLIT_DAMAGE_PCT) || p->HasAura(31821))
            return {};
        if (p == &bot || !p->IsAlive() || !bot.IsWithinDistInMap(p, *radius) || !bot.IsFriendlyTo(p) ||
            !source->InSamePhase(p) || !source->IsValidAttackTarget(p) || !p->IsInCombatWith(source) ||
            p->IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_SHADOW) || p->IsImmunedToSpell(hit, source) ||
            p->IsImmunedToSpellEffect(hit, damage, source) || p->IsImmunedToSpell(info, &bot) ||
            p->IsImmunedToSpellEffect(info, EFFECT_0, &bot))
            continue;
        recipients.insert(row.Guid);
    }
    if (recipients.size() < 2 || recipients.size() > 4)
        return {};
    return {recipients.begin(), recipients.end()};
}
}  // namespace

bool PartySacrificeStillNeeded(Player& caster, SupportTask const& task, SupportReservations& ledger, Milliseconds now)
{
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, now);
    return roster && task.CastWindow.Contains(now) && task.TargetGuid == caster.GetGUID().GetRawValue() &&
           task.Recipients.size() >= 2 &&
           PartyAtRisk(caster, *roster, ledger, task.Trigger, now, &task.Token) == task.Recipients;
}

bool ReceivesDivineGuardian(Player& player, GroupRosterSnapshot const& roster)
{
    return ProtectedThroughImpact(player, roster, 0);
}

bool NeedsDivineGuardian(Player& caster, std::span<std::uint64_t const> recipients, GroupRosterSnapshot const& roster,
                         Milliseconds remaining)
{
    return !caster.HasAura(64205) && !MissingGuardianRecipients(caster, recipients, roster, remaining).empty();
}

bool RefreshDivineGuardian(Player& caster, SupportTask const& task, GroupRosterSnapshot const& roster,
                           SupportReservations& ledger, Milliseconds now)
{
    if (!task.CoverageWindow.IsValid() || now >= task.CoverageWindow.Begin || caster.HasAura(64205))
        return false;

    auto const remaining = task.CoverageWindow.Begin - now;
    if (task.AssignmentAuthority || !task.Trigger.SourceExecutedAt)
        return NeedsDivineGuardian(caster, task.Recipients, roster, remaining);

    auto* source = caster.GetMap()->GetCreature(ObjectGuid(task.Trigger.SourceGuid));
    if (!source || !source->IsAlive() || !source->IsInCombatWith(&caster) || !source->InSamePhase(&caster) ||
        !task.Trigger.CanStart() || !GroupSupportMgr::Instance().IsTriggerCurrent(caster.GetMap(), task.Trigger) ||
        roster.Members.size() > 25 || roster.Revision != task.Token.Context.WorldRosterRevision ||
        caster.GetGUID().GetRawValue() != task.Token.Actor.Guid)
        return false;

    // A human Guardian area can move between the order and the cast. Recheck both wings of the raid.
    std::vector<std::uint64_t> threatened;
    for (auto const& member : roster.Members)
    {
        auto* player = ObjectAccessor::GetPlayer(caster, ObjectGuid(member.Guid));
        if (player && player->GetMap() == caster.GetMap() && player->IsAlive() && player->InSamePhase(source) &&
            player->IsInCombatWith(source) && source->IsValidAttackTarget(player))
            threatened.push_back(member.Guid);
    }
    auto missing = MissingGuardianRecipients(caster, threatened, roster, remaining);
    if (missing.empty() || !roster.Authority->load(std::memory_order_acquire))
        return false;

    if (task.PreparedIncarnation)
        return task.Recipients == missing;

    return ledger.RefreshGuardianRecipients(task.Token, std::move(missing), now);
}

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
    if (task &&
        (task->Family == AbilityFamily::DivineGuardian || task->Family == AbilityFamily::AuraMastery ||
         task->Family == AbilityFamily::DivineSacrifice) &&
        task->Trigger.Authority == signal.Trigger.Authority && task->Trigger.Occurrence == signal.Trigger.Occurrence &&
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
        auto const* cast = FindIccMitigationCast(signal.SourceEntry);
        if (!cast || !_assignments.MayAssign(signal) || signal.CanonicalSpell != cast->Root || signal.ImpactAt <= now ||
            signal.ImpactAt - now <= CastSafetyMargin)
            continue;
        auto* map = ordered.front()->GetMap();
        auto* source = map ? map->GetCreature(ObjectGuid(signal.Trigger.SourceGuid)) : nullptr;
        if (!source || !source->IsAlive() || !source->IsInCombat() || source->GetEntry() != signal.SourceEntry ||
            source->GetPhaseMask() != signal.PhaseMask)
            continue;
        std::vector<std::uint64_t> recipients;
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
                recipients.push_back(player->GetGUID().GetRawValue());
            }
        if (recipients.empty())
            continue;
        std::set<std::uint64_t> failedActors;
        bool covered = false;
        for (auto const& task : reservations.Snapshot())
        {
            if ((task.Family != AbilityFamily::DivineGuardian && task.Family != AbilityFamily::DivineSacrifice) ||
                !task.Trigger.IsCurrent())
                continue;

            bool sameSignal = task.Trigger.Authority == signal.Trigger.Authority;
            if (FailedBeforeSupportCast(task))
            {
                if (sameSignal)
                    failedActors.insert(task.Token.Actor.Guid);
                continue;
            }

            if (GuardianOrderConflicts(task, signal.Trigger, signal.ImpactAt))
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
            if (cast->MasteryOnly)
                break;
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
                bot->HasAura(64205))
                continue;
            auto spell = KnownSupportSpell(*bot, AbilityFamily::DivineGuardian);
            auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            auto cooldown = info ? ObserveSupportCooldown(*bot, *info) : std::nullopt;
            if (!cooldown || *cooldown)
                continue;
            auto missing = MissingGuardianRecipients(*bot, recipients, roster, signal.ImpactAt - now);
            if (missing.empty())
                continue;

            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(spell, bot))
                continue;
            SupportRequest request;
            request.Family = AbilityFamily::DivineGuardian;
            request.TargetGuid = bot->GetGUID().GetRawValue();
            // Other owners keep their own effects. Do not promise or claim their already protected recipients.
            request.Recipients = std::move(missing);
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
        // Keep the existing Divine Guardian order first. Both alternatives own the same encounter occurrence.
        if (_assignments.MayAssign(signal))
            if (auto token = ScheduleShadowMastery(ordered, roster, reservations, signal, recipients, now))
                _assignments.Record(signal, *token);

        if (!_assignments.MayAssign(signal) || cast->MasteryOnly)
            continue;
        for (auto* bot : ordered)
        {
            if (bot->getClass() != CLASS_PALADIN || failedActors.contains(bot->GetGUID().GetRawValue()) ||
                !bot->HasAura(642, bot->GetGUID()))
                continue;
            auto* ai = FindAutomaticManaCaster(*bot, roster, reservations);
            if (!ai || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
                bot->IsNonMeleeSpellCast(false))
                continue;
            auto party = PartyAtRisk(*bot, roster, reservations, signal.Trigger, now, nullptr);
            if (party.empty() || !ai->CanCastSpell(PartySacrifice, bot))
                continue;
            SupportRequest request;
            request.Family = AbilityFamily::DivineSacrifice;
            request.TargetGuid = bot->GetGUID().GetRawValue();
            request.Recipients = std::move(party);
            request.CastWindow = {now, signal.ImpactAt - CastSafetyMargin};
            request.EffectWindow = {now, signal.ImpactAt + SacrificeDuration};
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

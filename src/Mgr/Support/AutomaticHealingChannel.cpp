/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticHealingChannel.h"

#include <algorithm>
#include <limits>
#include <optional>

#include "AutomaticManaSupport.h"
#include "ChannelCoveragePolicy.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
struct Injury
{
    std::uint64_t Guid;
    std::uint32_t Health;
    std::uint32_t Maximum;
};

// Match the actual rank's periodic trigger, not a highest-rank estimate.
SpellInfo const* HealingPulse(SpellInfo const& root, AbilityFamily family)
{
    if (!root.IsChanneled() || SupportChannelFamily(root.Id) != family)
        return nullptr;
    for (auto const& effect : root.GetEffects())
        if (effect.Effect == SPELL_EFFECT_APPLY_AURA && effect.ApplyAuraName == SPELL_AURA_PERIODIC_TRIGGER_SPELL &&
            effect.Amplitude && effect.TriggerSpell &&
            SupportResourceForPulse(effect.TriggerSpell) == SupportResourceForSpell(root.Id))
            return sSpellMgr->GetSpellInfo(effect.TriggerSpell);
    return nullptr;
}

std::vector<std::uint64_t> ChannelTargets(Player& caster, GroupRosterSnapshot const& roster, AbilityFamily family)
{
    auto const critical = sPlayerbotAIConfig.CriticalHealth;
    auto const medium = sPlayerbotAIConfig.MediumHealth;
    if (!critical || critical >= medium || medium >= 100 || !caster.GetGroup() || caster.isMoving() ||
        !caster.GetCombatManager().HasPvECombat() || caster.GetCombatManager().HasPvPCombat() ||
        !IsAssignedManaHealer(caster, roster) || roster.Members.size() > 25)
        return {};

    auto const spell = KnownSupportSpell(caster, family);
    auto const* root = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
    auto const* pulse = root ? HealingPulse(*root, family) : nullptr;
    if (!pulse || pulse->Effects[0].Effect != SPELL_EFFECT_HEAL)
        return {};
    auto radius = ObserveSupportSpellRadius(caster, *pulse, EFFECT_0);
    if (!radius)
        return {};

    std::vector<Injury> injuries;
    for (auto const& member : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(member.Guid));
        if (!p || !p->IsAlive() || !p->IsInWorld() || !p->GetSession() || p->GetSession()->IsLoggingOut() ||
            p->GetSession()->GetSessionEpoch() != member.SessionEpoch || p->IsDuringRemoveFromWorld() ||
            p->IsBeingTeleported() || p->GetGroup() != caster.GetGroup() || p->GetSubGroup() != member.Subgroup ||
            p->FindMap() != caster.FindMap() || !caster.InSamePhase(p) || !caster.IsFriendlyTo(p) ||
            !p->GetMaxHealth() || !p->GetHealth() || p->GetHealth() > p->GetMaxHealth())
            continue;
        auto const distance = caster.GetExactDist(p);
        if (distance > *radius || (p != &caster && !caster.IsWithinLOSInMap(p)))
            continue;
        auto const health = std::uint64_t(p->GetHealth()) * 100;
        auto const maximum = std::uint64_t(p->GetMaxHealth());
        // Leave the healer free for direct rescue, including a critical player in another subgroup.
        if (health <= maximum * critical)
            return {};
        if (health > maximum * medium || !ChannelReach(family, caster.GetSubGroup(), member.Subgroup, distance) ||
            p->IsImmunedToSpell(pulse, &caster) || p->IsImmunedToSpellEffect(pulse, EFFECT_0, &caster))
            continue;
        injuries.push_back({member.Guid, p->GetHealth(), p->GetMaxHealth()});
    }
    if (injuries.size() < 2)
        return {};

    // Paired spell_priest.cpp selects up to three lowest health percentages per Divine Hymn pulse.
    // These names are obligations. Only effective native heals can satisfy them.
    std::sort(injuries.begin(), injuries.end(),
              [](auto const& a, auto const& b)
              {
                  auto left = std::uint64_t(a.Health) * b.Maximum;
                  auto right = std::uint64_t(b.Health) * a.Maximum;
                  return left == right ? a.Guid < b.Guid : left < right;
              });
    std::vector<std::uint64_t> targets;
    for (auto const& injury : injuries)
    {
        targets.push_back(injury.Guid);
        if (family == AbilityFamily::DivineHymn && targets.size() == 3)
            break;
    }
    std::sort(targets.begin(), targets.end());
    return targets;
}
}  // namespace

bool HealingChannelStillNeeded(Player& actor, GroupRosterSnapshot const& roster, SupportTask const& task)
{
    return task.Recipients.size() >= 2 && !task.AssignmentAuthority && !task.Trigger.Authority &&
           (task.Family == AbilityFamily::DivineHymn || task.Family == AbilityFamily::Tranquility) &&
           task.Recipients == ChannelTargets(actor, roster, task.Family);
}

void AutomaticHealingChannel::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                     SupportReservations& ledger, Milliseconds now, Submit const& submit)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled || players.size() < 2 || players.size() > 25 || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || ledger.Context().WorldRosterRevision != roster.Revision ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;

    struct Candidate
    {
        PlayerbotAI* Actor;
        SupportRequest Request;
    };
    std::vector<Candidate> options;
    std::optional<std::vector<SupportTask>> tasks;
    for (auto* player : players)
    {
        if (!player || !player->GetCombatManager().HasPvECombat())
            continue;
        auto* ai = FindAutomaticManaCaster(*player, roster, ledger);
        if (!ai || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
            player->IsNonMeleeSpellCast(false) || player->isMoving() || !IsAssignedManaHealer(*player, roster))
            continue;
        auto const actor = player->GetGUID().GetRawValue();
        if (!tasks)
            tasks = ledger.Snapshot();
        if (std::any_of(tasks->begin(), tasks->end(),
                        [&](auto const& task) { return task.Token.Actor.Guid == actor && !IsTerminal(task.State); }))
            continue;
        for (auto family : {AbilityFamily::Tranquility, AbilityFamily::DivineHymn})
        {
            auto spell = KnownSupportSpell(*player, family);
            auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            auto remaining = info ? ObserveSupportCooldown(*player, *info) : std::nullopt;
            if (!remaining || *remaining)
                continue;
            auto budget = ForecastAvailableSupportBudget(*player, spell);
            if (!budget || !budget->ChannelDuration ||
                budget->CastOccupancy > SupportReservations::PlanningHorizon - 4500)
                continue;
            SupportRequest request;
            request.TargetGuid = actor;
            request.Family = family;
            request.CastWindow = {now, now + 1500};
            request.EffectWindow = {now, request.CastWindow.End + budget->CastOccupancy + 3000};
            auto claim = ChannelOrder(roster.GroupGuid, family, player->GetSubGroup(), request.CastWindow,
                                      budget->CastOccupancy);
            if (!claim || ledger.ChannelClaimConflicts(*claim))
                continue;
            request.Recipients = ChannelTargets(*player, roster, family);
            if (request.Recipients.empty() || !CanScheduleChannel(*player, roster, *claim, request.Recipients, now) ||
                !ai->CanCastSpell(spell, player))
                continue;
            options.push_back({ai, std::move(request)});
        }
    }

    std::sort(options.begin(), options.end(),
              [&](auto const& a, auto const& b)
              {
                  auto const& left = a.Request;
                  auto const& right = b.Request;
                  if (left.Recipients.size() != right.Recipients.size())
                      return left.Recipients.size() > right.Recipients.size();
                  if (left.Family != right.Family)
                      return left.Family == AbilityFamily::Tranquility;
                  return _rotation.Before(left.TargetGuid, right.TargetGuid);
              });
    for (auto const& option : options)
        if (!option.Actor->GetSupportState().DueIntent() && submit(*option.Actor, option.Request))
            _rotation.Record(option.Request.TargetGuid);
}
}  // namespace PlayerbotPve

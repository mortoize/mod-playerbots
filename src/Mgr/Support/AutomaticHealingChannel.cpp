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
std::vector<std::uint64_t> HopeRecipients(std::vector<HopeCandidate> members, std::uint32_t threshold)
{
    if (!threshold || threshold >= 100 || members.size() < 2 || members.size() > 25)
        return {};
    for (auto const& member : members)
        if (!member.Guid || !member.Maximum || member.Mana > member.Maximum ||
            std::count_if(members.begin(), members.end(), [&](auto const& m) { return m.Guid == member.Guid; }) != 1)
            return {};

    // Use the same float ratios as Acore::PowerPctOrderPred. The core retains grid order on ties.
    auto ratio = [](HopeCandidate const& m) { return float(m.Mana) / float(m.Maximum); };
    std::sort(members.begin(), members.end(), [&](auto const& a, auto const& b) { return ratio(a) < ratio(b); });
    if (members.size() > 3 && ratio(members[2]) == ratio(members[3]))
        for (auto const& member : members)
            if (ratio(member) == ratio(members[2]) && member.Covered &&
                std::uint64_t(member.Mana) * 100 <= std::uint64_t(member.Maximum) * threshold)
                return {};

    std::vector<std::uint64_t> targets;
    bool healer = false;
    for (std::size_t i = 0; i < members.size() && i < 3; ++i)
    {
        auto const& m = members[i];
        if (std::uint64_t(m.Mana) * 100 > std::uint64_t(m.Maximum) * threshold)
            continue;
        // Never promote number four past an already covered recipient or invent a winner at the cutoff.
        if (m.Covered)
            return {};
        if (members.size() > 3 && ratio(m) == ratio(members[3]))
            continue;
        targets.push_back(m.Guid);
        healer |= m.Healer;
    }
    if (!healer || targets.size() < 2)
        return {};
    std::sort(targets.begin(), targets.end());
    return targets;
}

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

bool HasManaSupport(Player& target, std::span<Player* const> members, std::span<SupportTask const> tasks,
                    TimeWindow window, TaskToken const* own)
{
    if (target.HasAura(29166) || target.HasAura(64904))
        return true;
    for (auto* owner : members)
        if (ObserveExistingManaTideCoverage(*owner, target).value_or(true))
            return true;
    auto guid = target.GetGUID().GetRawValue();
    for (auto const& task : tasks)
    {
        if ((own && task.Token == *own) || FailedBeforeSupportCast(task) || !task.EffectWindow.Overlaps(window))
            continue;
        auto const* definition = FindSupportAbility(task.Family);
        if (!definition || !definition->Mana)
            continue;
        if (task.Family == AbilityFamily::HymnOfHope || task.TargetGuid == guid ||
            std::find(task.Recipients.begin(), task.Recipients.end(), guid) != task.Recipients.end())
            return true;
        if (task.Family == AbilityFamily::ManaTide)
            for (auto* member : members)
                if (member->GetGUID().GetRawValue() == task.Token.Actor.Guid &&
                    member->GetSubGroup() == target.GetSubGroup())
                    return true;
    }
    return false;
}

std::vector<std::uint64_t> HopeTargets(Player& caster, GroupRosterSnapshot const& roster, SupportReservations& ledger,
                                       TimeWindow window, TaskToken const* own)
{
    constexpr auto family = AbilityFamily::HymnOfHope;
    auto const critical = sPlayerbotAIConfig.CriticalHealth;
    auto const medium = sPlayerbotAIConfig.MediumHealth;
    auto const mana = sPlayerbotAIConfig.MediumMana;
    if (!critical || critical >= medium || medium >= 100 || !mana || mana >= 100 || !caster.GetGroup() ||
        caster.isMoving() || !FindAutomaticManaCaster(caster, roster, ledger) ||
        !IsAssignedManaHealer(caster, roster) || roster.Members.size() > 25 || !window.IsValid())
        return {};
    auto const* root = sSpellMgr->GetSpellInfo(KnownSupportSpell(caster, family));
    auto const* pulse = root ? HealingPulse(*root, family) : nullptr;
    if (!pulse || pulse->Id != 64904 || pulse->Effects[0].Effect != SPELL_EFFECT_ENERGIZE_PCT ||
        pulse->Effects[0].MiscValue != POWER_MANA || pulse->Effects[0].TargetA.GetTarget() != TARGET_SRC_CASTER ||
        pulse->Effects[0].TargetB.GetTarget() != TARGET_UNIT_SRC_AREA_ALLY)
        return {};
    auto radius = ObserveSupportSpellRadius(caster, *pulse, EFFECT_0);
    if (!radius || !(*radius > 0))
        return {};

    std::vector<Player*> members;
    std::vector<Player*> eligible;
    std::vector<Player*> otherHealers;
    unsigned wounded = 0;
    for (auto const& member : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(member.Guid));
        if (!p || !p->IsInWorld() || !p->GetSession() || p->GetSession()->IsLoggingOut() ||
            p->GetSession()->GetSessionEpoch() != member.SessionEpoch || p->IsDuringRemoveFromWorld() ||
            p->IsBeingTeleported() || p->GetGroup() != caster.GetGroup() || p->GetSubGroup() != member.Subgroup ||
            p->FindMap() != caster.FindMap() || !caster.InSamePhase(p))
            return {};
        // RaidCheck can also admit player-controlled units. Do not promise their slots to players.
        if (p->m_Controlled.size() > 16)
            return {};
        for (auto* unit : p->m_Controlled)
            if (!unit || (unit->IsAlive() && unit->getPowerType() == POWER_MANA && unit->IsInRaidWith(&caster) &&
                          unit->IsWithinDistInMap(&caster, *radius)))
                return {};
        members.push_back(p);
        if (!p->IsAlive())
            continue;
        if (!caster.IsFriendlyTo(p) || !p->GetMaxHealth() || !p->GetHealth() || p->GetHealth() > p->GetMaxHealth())
            return {};
        auto health = std::uint64_t(p->GetHealth()) * 100;
        auto maximum = std::uint64_t(p->GetMaxHealth());
        if (health <= maximum * critical || (health <= maximum * medium && ++wounded >= 2))
            return {};
        auto distance = caster.GetExactDist(p);
        if (distance > *radius || !ChannelReach(family, caster.GetSubGroup(), member.Subgroup, distance) ||
            p->getPowerType() != POWER_MANA || !p->IsInRaidWith(&caster))
            continue;
        if (!p->GetMaxPower(POWER_MANA) || (p != &caster && !caster.IsWithinLOSInMap(p)) ||
            p->HasUnitState(UNIT_STATE_ISOLATED) || p->IsImmunedToSpell(pulse, &caster) ||
            p->IsImmunedToSpellEffect(pulse, EFFECT_0, &caster))
            return {};

        eligible.push_back(p);
        if (p != &caster && IsAssignedManaHealer(*p, roster) && !p->IsCrowdControlled() &&
            !p->IsNonMeleeSpellCast(false) && !p->GetCharmerGUID() && !p->GetVehicle() &&
            !p->HasUnitFlag(UNIT_FLAG_SILENCED) &&
            std::uint64_t(p->GetPower(POWER_MANA)) * 100 > std::uint64_t(p->GetMaxPower(POWER_MANA)) * mana)
            otherHealers.push_back(p);
    }
    if (otherHealers.empty() || eligible.size() < 2)
        return {};

    auto tasks = ledger.Snapshot();
    auto available = [&](Player* healer)
    {
        if (healer->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
            !FindAutomaticManaCaster(*healer, roster, ledger))
            return false;
        return std::none_of(tasks.begin(), tasks.end(),
                            [&](auto const& task)
                            {
                                return task.Token.Actor.Guid == healer->GetGUID().GetRawValue() &&
                                       !IsTerminal(task.State) && task.CastWindow.Overlaps(window);
                            });
    };
    if (std::none_of(otherHealers.begin(), otherHealers.end(), available))
        return {};

    std::vector<HopeCandidate> ranked;
    for (auto* p : eligible)
        ranked.push_back({p->GetGUID().GetRawValue(), p->GetPower(POWER_MANA), p->GetMaxPower(POWER_MANA),
                          IsAssignedManaHealer(*p, roster), HasManaSupport(*p, members, tasks, window, own)});
    return HopeRecipients(std::move(ranked), mana);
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

bool HealingChannelStillNeeded(Player& actor, GroupRosterSnapshot const& roster, SupportTask const& task,
                               SupportReservations& ledger, Milliseconds now)
{
    if (task.Family == AbilityFamily::HymnOfHope)
        return task.Recipients.size() >= 2 && !task.AssignmentAuthority && !task.Trigger.Authority &&
               now < task.EffectWindow.End &&
               task.Recipients == HopeTargets(actor, roster, ledger, {now, task.EffectWindow.End}, &task.Token);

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
        for (auto family : {AbilityFamily::Tranquility, AbilityFamily::DivineHymn, AbilityFamily::HymnOfHope})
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
            request.Recipients = family == AbilityFamily::HymnOfHope
                                     ? HopeTargets(*player, roster, ledger, request.EffectWindow, nullptr)
                                     : ChannelTargets(*player, roster, family);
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
                  if ((left.Family == AbilityFamily::HymnOfHope) != (right.Family == AbilityFamily::HymnOfHope))
                      return right.Family == AbilityFamily::HymnOfHope;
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

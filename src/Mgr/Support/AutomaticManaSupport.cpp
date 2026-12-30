/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticManaSupport.h"

#include <limits>
#include <set>

#include "AiObjectContext.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveReadiness.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint32_t ManaTideRoot = 16190;
constexpr std::uint32_t ManaTidePeriodicAura = 16191;
constexpr std::uint32_t ManaTideOuterPulse = 39610;
constexpr std::uint32_t ManaTideInnerPulse = 39609;
constexpr Milliseconds ManaCastWindow = 1500;
constexpr Milliseconds PulseObservationGrace = 3000;

GroupRosterMember const* CurrentMember(Player const& player, GroupRosterSnapshot const& roster)
{
    if (!player.GetSession())
        return nullptr;
    auto member = std::find_if(roster.Members.begin(), roster.Members.end(),
                               [&](auto const& candidate)
                               {
                                   return candidate.Guid == player.GetGUID().GetRawValue() &&
                                          candidate.SessionEpoch == player.GetSession()->GetSessionEpoch();
                               });
    return member == roster.Members.end() ? nullptr : &*member;
}

bool AssignedHealer(Player& player, GroupRosterMember const& member)
{
    auto const assigned = member.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
    if (assigned == lfg::PLAYER_ROLE_HEALER)
        return true;
    if (assigned)
        return false;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    return ai && SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT)) == Role::Healer;
}

bool EligibleManaRecipient(Player& caster, Player& recipient, SpellInfo const& inner)
{
    if (!recipient.IsAlive() || !recipient.IsInWorld() || recipient.GetMap() != caster.GetMap() ||
        !recipient.HasActivePowerType(POWER_MANA) || !recipient.GetMaxPower(POWER_MANA) ||
        !caster.InSamePhase(&recipient) || !caster.IsFriendlyTo(&recipient) ||
        recipient.IsImmunedToSpell(&inner, &caster) || recipient.IsImmunedToAuraPeriodicTick(&caster, &inner))
        return false;
    return std::any_of(inner.GetEffects().begin(), inner.GetEffects().end(),
                       [&](auto const& effect)
                       {
                           return effect.Effect == SPELL_EFFECT_ENERGIZE && effect.MiscValue == POWER_MANA &&
                                  !recipient.IsImmunedToSpellEffect(&inner, effect.EffectIndex, &caster);
                       });
}

float TideRadius(Player& caster, SpellInfo const& outer)
{
    float radius = 0.0f;
    for (auto const& effect : outer.GetEffects())
        if (effect.Effect == SPELL_EFFECT_DUMMY)
        {
            auto value = ObserveSupportSpellRadius(caster, outer, effect.EffectIndex);
            if (!value)
                return 0.0f;
            if (!radius || *value < radius)
                radius = *value;
        }
    return radius;
}

std::optional<bool> ExistingTide(Player& owner, Player& recipient, SpellInfo const& outer)
{
    auto guid = owner.m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
    if (!guid)
        return false;
    if (!owner.GetMap() || !recipient.GetMap())
        return std::nullopt;
    if (owner.GetMap() != recipient.GetMap() || owner.GetGroup() != recipient.GetGroup() ||
        (owner.GetGroup() && owner.GetSubGroup() != recipient.GetSubGroup()))
        return false;
    auto* source = ObjectAccessor::GetUnit(owner, guid);
    if (!source)
        return std::nullopt;  // A nonempty summon slot with no current object does not prove absence.
    if (!source->IsAlive() || !source->HasAura(ManaTidePeriodicAura) || source->GetOwnerGUID() != owner.GetGUID() ||
        source->GetUInt32Value(UNIT_CREATED_BY_SPELL) != ManaTideRoot || !source->InSamePhase(&recipient))
        return false;
    float radius = TideRadius(owner, outer);
    if (radius <= 0.0f)
        return std::nullopt;
    return source->IsWithinDistInMap(&recipient, radius);
}
}  // namespace

bool IsAssignedManaHealer(Player& player, GroupRosterSnapshot const& roster)
{
    auto const* member = CurrentMember(player, roster);
    return member && AssignedHealer(player, *member);
}

std::optional<bool> ObserveExistingManaTideCoverage(Player& owner, Player& recipient)
{
    if (!owner.m_SummonSlot[SUMMON_SLOT_TOTEM_WATER])
        return false;
    auto const* outer = sSpellMgr->GetSpellInfo(ManaTideOuterPulse);
    return outer ? ExistingTide(owner, recipient, *outer) : std::nullopt;
}

bool HasExistingManaTide(Player& owner, Player& recipient)
{
    return ObserveExistingManaTideCoverage(owner, recipient).value_or(false);
}

bool HasConflictingTideOrder(Player& bot, GroupRosterSnapshot const& roster, std::span<SupportTask const> tasks,
                             Milliseconds now, TaskToken const* own)
{
    auto const* actor = CurrentMember(bot, roster);
    if (!actor || actor->Subgroup != bot.GetSubGroup())
        return true;

    for (auto const& task : tasks)
    {
        if ((own && task.Token == *own) || now >= task.EffectWindow.End || FailedBeforeSupportCast(task))
            continue;

        if (task.AssignmentAuthority && task.Token.Actor.Guid == actor->Guid && !IsTerminal(task.State))
            return true;

        if (!BlocksManaTideReplacement(task, now))
            continue;

        auto member = std::find_if(roster.Members.begin(), roster.Members.end(),
                                   [&](auto const& entry) { return entry.Guid == task.Token.Actor.Guid; });
        if (member != roster.Members.end() && member->Subgroup == actor->Subgroup)
            return true;
    }
    return false;
}

bool CanReceiveManaTide(Player& caster, Player& recipient, GroupRosterSnapshot const& roster)
{
    auto const* actor = CurrentMember(caster, roster);
    auto const* target = CurrentMember(recipient, roster);
    auto const* outer = sSpellMgr->GetSpellInfo(ManaTideOuterPulse);
    auto const* inner = sSpellMgr->GetSpellInfo(ManaTideInnerPulse);
    if (!actor || !target || actor->Kind == RosterMemberKind::Unknown || target->Kind == RosterMemberKind::Unknown ||
        actor->Subgroup != target->Subgroup || actor->Subgroup != caster.GetSubGroup() ||
        target->Subgroup != recipient.GetSubGroup() || !caster.GetGroup() ||
        caster.GetGroup() != recipient.GetGroup() || !caster.IsInWorld() || caster.IsDuringRemoveFromWorld() ||
        caster.IsBeingTeleported() || recipient.IsDuringRemoveFromWorld() || recipient.IsBeingTeleported() || !outer ||
        !inner || !EligibleManaRecipient(caster, recipient, *inner))
        return false;
    float radius = TideRadius(caster, *outer);
    return radius > 0.0f && caster.IsWithinDistInMap(&recipient, radius);
}

PlayerbotAI* FindAutomaticManaCaster(Player& bot, GroupRosterSnapshot const& roster, SupportReservations& reservations)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&bot);
    auto const* member = CurrentMember(bot, roster);
    if (!ai || !member || member->Kind != RosterMemberKind::Bot ||
        bot.GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai->GetSupportState().IsPaused() ||
        ai->GetSupportState().Reservations().get() != &reservations || !bot.IsAlive() ||
        !bot.GetCombatManager().HasPvECombat() || bot.GetCombatManager().HasPvPCombat() || bot.GetVehicle() ||
        bot.GetCharmerGUID() || bot.IsInFlight() || PlayerbotAdmin::IsBlocked(bot.GetGUID()) ||
        PlayerbotAdmin::IsHeld(bot.GetGUID()) || PlayerbotAdmin::IsSaving(bot.GetGUID()))
        return nullptr;

    return ai;
}

void AutomaticManaSupportPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                         SupportReservations& reservations, Milliseconds now)
{
    if (!roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        reservations.Context().WorldRosterRevision != roster.Revision || players.empty() || players.size() > 25 ||
        std::any_of(players.begin(), players.end(), [](auto* player) { return !player; }))
        return;
    bool inCombat = std::any_of(players.begin(), players.end(),
                                [](auto* player) { return player->GetCombatManager().HasPvECombat(); });
    if (!_episodes.Begin(reservations.Context(), inCombat, now))
        return;
    auto* map = players.front()->GetMap();
    auto const* outer = sSpellMgr->GetSpellInfo(ManaTideOuterPulse);
    auto const* inner = sSpellMgr->GetSpellInfo(ManaTideInnerPulse);
    if (!map || map->IsBattlegroundOrArena() || !outer || !inner ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;
    std::array<std::vector<Player*>, 8> subgroups;
    for (auto* player : players)
    {
        auto const* member = CurrentMember(*player, roster);
        if (!member || member->Kind == RosterMemberKind::Unknown || member->Subgroup >= subgroups.size() ||
            player->GetMap() != map || member->Subgroup != player->GetSubGroup())
            return;
        subgroups[member->Subgroup].push_back(player);
    }
    for (std::uint8_t subgroup = 0; subgroup < subgroups.size(); ++subgroup)
    {
        auto& members = subgroups[subgroup];
        if (members.empty() || members.size() > 5)
            continue;

        if (auto assignment = _episodes.AssignedTask(subgroup))
            _episodes.ReconcileAssignment(subgroup, reservations.FindObservation(*assignment), now);

        if (auto guid = _episodes.ExistingTotemGuid(subgroup))
        {
            auto* source = ObjectAccessor::GetUnit(*members.front(), ObjectGuid(guid));
            bool active = source && source->IsAlive() && source->HasAura(ManaTidePeriodicAura) &&
                          source->GetUInt32Value(UNIT_CREATED_BY_SPELL) == ManaTideRoot;
            _episodes.ReconcileExistingTotem(subgroup, guid, active);
        }
        std::vector<ManaDemandMember> demandMembers;
        for (auto* player : members)
            if (player->IsAlive() && player->HasActivePowerType(POWER_MANA) && player->GetMaxPower(POWER_MANA))
                demandMembers.push_back({player->GetGUID().GetRawValue(), player->GetPower(POWER_MANA),
                                         player->GetMaxPower(POWER_MANA),
                                         AssignedHealer(*player, *CurrentMember(*player, roster))});
        auto demand = EvaluateManaDemand(demandMembers, sPlayerbotAIConfig.MediumMana, sPlayerbotAIConfig.HighMana);
        if (!_episodes.Observe(subgroup, demand))
            continue;
        // A map's first low healer may be immune or on the other side of the room.
        // Count actual reachable pressured healers before using the per-subgroup rotation.
        std::vector<Player*> pressured;
        for (auto* player : members)
            if (IsAssignedManaHealer(*player, roster) && player->IsAlive() && player->HasActivePowerType(POWER_MANA) &&
                player->GetMaxPower(POWER_MANA) &&
                static_cast<std::uint64_t>(player->GetPower(POWER_MANA)) * 100 <=
                    static_cast<std::uint64_t>(player->GetMaxPower(POWER_MANA)) * sPlayerbotAIConfig.MediumMana &&
                std::any_of(members.begin(), members.end(),
                            [&](auto* caster) { return CanReceiveManaTide(*caster, *player, roster); }))
                pressured.push_back(player);

        if (pressured.empty())
            continue;

        bool blocked = false;
        for (auto* owner : members)
        {
            for (auto* healer : pressured)
            {
                auto coverage = ExistingTide(*owner, *healer, *outer);
                if (coverage && !*coverage)
                    continue;

                if (coverage)
                    _episodes.RecordExistingTotem(subgroup, owner->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].GetRawValue());
                blocked = true;
                break;
            }
            if (blocked)
                break;
        }
        if (blocked)
            continue;

        auto tasks = reservations.Snapshot();
        std::set<std::uint64_t> failedActors;
        for (auto const& task : tasks)
            if (task.Family == AbilityFamily::ManaTide && now < task.EffectWindow.End && FailedBeforeSupportCast(task))
                failedActors.insert(task.Token.Actor.Guid);

        struct Candidate
        {
            Player* Actor;
            std::size_t Coverage;
        };
        std::vector<Candidate> candidates;
        for (auto* bot : members)
        {
            if (failedActors.contains(bot->GetGUID().GetRawValue()) ||
                HasConflictingTideOrder(*bot, roster, tasks, now))
                continue;

            auto* ai = FindAutomaticManaCaster(*bot, roster, reservations);
            if (!ai || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
                KnownSupportSpell(*bot, AbilityFamily::ManaTide) != ManaTideRoot)
                continue;

            std::size_t coverage = 0;
            for (auto* healer : pressured)
                if (CanReceiveManaTide(*bot, *healer, roster))
                    ++coverage;

            if (coverage)
                candidates.push_back({bot, coverage});
        }
        auto rotation = _episodes.Rotation(subgroup);
        std::sort(candidates.begin(), candidates.end(),
                  [rotation](auto const& left, auto const& right)
                  {
                      if (left.Coverage != right.Coverage)
                          return left.Coverage > right.Coverage;

                      return rotation.Before(left.Actor->GetGUID().GetRawValue(), right.Actor->GetGUID().GetRawValue());
                  });
        for (auto const& candidate : candidates)
        {
            auto* bot = candidate.Actor;
            auto* ai = FindAutomaticManaCaster(*bot, roster, reservations);
            if (!ai)
                continue;

            auto spell = KnownSupportSpell(*bot, AbilityFamily::ManaTide);
            auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            auto cooldown = info ? ObserveSupportCooldown(*bot, *info) : std::nullopt;
            auto budget = info ? ForecastAvailableSupportBudget(*bot, spell) : std::nullopt;
            if (!cooldown || *cooldown || !budget || !budget->SummonDuration ||
                budget->SummonDuration >
                    SupportReservations::PlanningHorizon - ManaCastWindow - PulseObservationGrace ||
                std::find(budget->TotemSlots.begin(), budget->TotemSlots.begin() + budget->TotemSlotCount,
                          SUMMON_SLOT_TOTEM_WATER) == budget->TotemSlots.begin() + budget->TotemSlotCount)
                continue;
            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(spell, bot))
                continue;
            SupportRequest request;
            request.Family = AbilityFamily::ManaTide;
            request.TargetGuid = bot->GetGUID().GetRawValue();
            // Only pressured healers are mandatory. Native pulses still report other eligible members.
            for (auto* recipient : pressured)
                if (CanReceiveManaTide(*bot, *recipient, roster))
                    request.Recipients.push_back(recipient->GetGUID().GetRawValue());
            if (request.Recipients.empty())
                continue;

            request.CastWindow = {now, now + ManaCastWindow};
            request.EffectWindow = {now, request.CastWindow.End + budget->SummonDuration + PulseObservationGrace};
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
            {
                _episodes.Record(subgroup, result.Token);
                break;
            }
        }
    }
}
}  // namespace PlayerbotPve

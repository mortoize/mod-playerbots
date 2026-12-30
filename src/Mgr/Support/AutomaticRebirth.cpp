/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticRebirth.h"

#include <algorithm>
#include <limits>
#include <set>
#include <vector>

#include "AutomaticManaSupport.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Spell.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportCapability.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr Milliseconds CastWindow = 2000;
constexpr Milliseconds ResponseWindow = 8000;

GroupRosterMember const* Member(Player const& player, GroupRosterSnapshot const& roster)
{
    auto* session = player.GetSession();
    if (!session || session->IsLoggingOut() || !player.GetGroup() ||
        player.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid)
        return nullptr;

    for (auto const& member : roster.Members)
        if (member.Guid == player.GetGUID().GetRawValue() && member.SessionEpoch == session->GetSessionEpoch() &&
            member.Kind != RosterMemberKind::Unknown)
            return &member;

    return nullptr;
}

int Priority(GroupRosterMember const& member)
{
    auto role = member.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
    if ((member.Flags & MEMBER_FLAG_MAINTANK) || role == lfg::PLAYER_ROLE_TANK)
        return 0;

    return role == lfg::PLAYER_ROLE_HEALER ? 1 : 2;
}

bool PendingOffer(Player& bot, Player& target, GroupRosterSnapshot const& roster)
{
    for (auto const& member : roster.Members)
    {
        auto* actor = ObjectAccessor::GetPlayer(bot, ObjectGuid(member.Guid));
        if (!actor || actor == &bot || !Member(*actor, roster) || actor->GetGroup() != bot.GetGroup())
            continue;

        auto* spell = actor->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!spell || spell->getState() != SPELL_STATE_PREPARING || spell->m_targets.GetUnitTarget() != &target)
            continue;

        auto const* info = spell->GetSpellInfo();
        if (info && (info->HasEffect(SPELL_EFFECT_RESURRECT_NEW) || info->HasEffect(SPELL_EFFECT_RESURRECT)))
            return true;
    }
    return false;
}

bool RebirthRange(Player& caster, Player& target, SpellInfo const& info)
{
    auto range = ObserveSupportSpellMaximumRange(caster, target, info);
    return range && *range > 0 && caster.GetGroup() && caster.GetGroup() == target.GetGroup() &&
           caster.GetMap() == target.GetMap() && caster.InSamePhase(&target) && caster.IsFriendlyTo(&target) &&
           caster.IsWithinDistInMap(&target, *range) && caster.IsWithinLOSInMap(&target) &&
           !target.IsImmunedToSpell(&info, &caster);
}

bool AutomaticCaster(PlayerbotAI& ai, GroupRosterSnapshot const& roster, SupportReservations& reservations)
{
    auto& bot = *ai.GetBot();
    auto const* member = Member(bot, roster);
    return member && Priority(*member) != 0 && !ai.ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT) &&
           bot.IsInWorld() && !bot.IsDuringRemoveFromWorld() && !bot.IsBeingTeleported() &&
           FindAutomaticManaCaster(bot, roster, reservations) == &ai;
}
}  // namespace

// Player::KillPlayer leaves the unreleased character in Corpse. BuildPlayerRepop switches to a ghost.
// Spell::EffectResurrectNew silently ignores a second offer even after a successful cast.
bool IsRebirthCorpse(Player& target)
{
    return target.getDeathState() == DeathState::Corpse && !target.HasPlayerFlag(PLAYER_FLAGS_GHOST) &&
           target.IsInWorld() && !target.IsDuringRemoveFromWorld() && !target.IsBeingTeleported() &&
           !target.isResurrectRequested() && !target.HasPreventResurectionAura();
}

bool UsesAutomaticRebirth(PlayerbotAI& ai)
{
    auto* bot = ai.GetBot();
    auto const& ledger = ai.GetSupportState().Reservations();
    return sPlayerbotAIConfig.GroupSupportEnabled && bot && bot->GetGroup() && bot->GetMap() && bot->GetSession() &&
           bot->GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
           !bot->GetMap()->IsBattlegroundOrArena() && bot->GetCombatManager().HasPvECombat() &&
           !bot->GetCombatManager().HasPvPCombat() && ledger && ledger->Context().IsValid() &&
           ledger->Context().GroupGuid == bot->GetGroup()->GetGUID().GetRawValue();
}

bool IsCurrentRebirth(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster)
{
    auto* bot = ai.GetBot();
    auto* target = ObjectAccessor::GetPlayer(*bot, ObjectGuid(task.TargetGuid));
    auto const* member = target ? Member(*target, roster) : nullptr;
    auto spell = KnownSupportSpell(*bot, AbilityFamily::Rebirth);
    auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
    if (!member || member->SessionEpoch != task.TargetSessionEpoch || !info || !IsRebirthCorpse(*target) ||
        !RebirthRange(*bot, *target, *info) || PendingOffer(*bot, *target, roster))
        return false;

    if (!task.AssignmentAuthority &&
        (!UsesAutomaticRebirth(ai) || !AutomaticCaster(ai, roster, *ai.GetSupportState().Reservations())))
        return false;

    // Preparations already own their GCD. Native CheckCast still checks power and reagents at commit.
    if (task.PreparedIncarnation)
        return ObserveSupportItems(*bot, *info).IsReady();

    auto remaining = ObserveSupportCooldown(*bot, *info);
    return remaining && !*remaining && ForecastAvailableSupportBudget(*bot, spell).has_value();
}

void AutomaticRebirthPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                     SupportReservations& reservations, Milliseconds now)
{
    if (!roster.Authority || !roster.Authority->load(std::memory_order_acquire) || players.empty() ||
        players.size() > 25 || roster.Members.size() > 25 ||
        roster.Revision != reservations.Context().WorldRosterRevision ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;

    std::set<std::pair<std::uint64_t, std::uint64_t>> current;
    std::vector<std::pair<int, Player*>> dead;
    for (auto* player : players)
    {
        auto const* member = player ? Member(*player, roster) : nullptr;
        if (!member || player->IsAlive())
            continue;

        auto key = std::pair{member->Guid, member->SessionEpoch};
        current.insert(key);
        auto& corpse = _corpses[key];
        if (corpse.DeathStamp != player->GetLastDeathTime().count())
        {
            if (auto const* previous = reservations.FindObservation(corpse.Assigned);
                previous && !previous->CastIncarnation && !IsTerminal(previous->State))
                reservations.InvalidateUsage({0, ResourceKind::TargetAura, 48477, member->Guid}, previous->EffectWindow,
                                             SupportReason::WrongTarget);
            corpse = {};
            corpse.DeathStamp = player->GetLastDeathTime().count();
        }
        auto const* assigned = reservations.FindObservation(corpse.Assigned);
        if (player->isResurrectRequested() || (assigned && (assigned->ObservedEvidence & EVIDENCE_REZ_OFFER)))
            corpse.Offered = true;

        if (corpse.Offered || !IsRebirthCorpse(*player))
        {
            if (assigned && !assigned->CastIncarnation && !IsTerminal(assigned->State))
                reservations.InvalidateUsage({0, ResourceKind::TargetAura, 48477, member->Guid}, assigned->EffectWindow,
                                             SupportReason::WrongTarget);
            continue;
        }

        if (!reservations.HasResource({0, ResourceKind::TargetAura, 48477, member->Guid}))
            dead.emplace_back(Priority(*member), player);
    }
    std::erase_if(_corpses, [&](auto const& item) { return !current.contains(item.first); });
    if (dead.empty())
        return;

    auto order = [](auto const& left, auto const& right)
    {
        if (left.first != right.first)
            return left.first < right.first;

        return left.second->GetGUID().GetRawValue() < right.second->GetGUID().GetRawValue();
    };
    std::sort(dead.begin(), dead.end(), order);
    std::vector<std::pair<int, Player*>> casters;
    for (auto* player : players)
    {
        if (!player || !player->IsAlive() || !KnownSupportSpell(*player, AbilityFamily::Rebirth))
            continue;

        auto* ai = FindAutomaticManaCaster(*player, roster, reservations);
        if (!ai || !UsesAutomaticRebirth(*ai) || !AutomaticCaster(*ai, roster, reservations) ||
            ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() || player->isMoving())
            continue;

        // A ready damage dealer preserves the healer's cast opportunity.
        casters.emplace_back(IsAssignedManaHealer(*player, roster) ? 1 : 0, player);
    }
    std::sort(casters.begin(), casters.end(), order);
    for (auto const& recipient : dead)
    {
        auto& target = *recipient.second;
        for (auto const& candidate : casters)
        {
            auto& bot = *candidate.second;
            auto* ai = FindAutomaticManaCaster(bot, roster, reservations);
            if (!ai || ai->GetSupportState().DueIntent() || PendingOffer(bot, target, roster))
                continue;

            auto spell = KnownSupportSpell(bot, AbilityFamily::Rebirth);
            auto const* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            if (!info || (!info->HasEffect(SPELL_EFFECT_RESURRECT_NEW) && !info->HasEffect(SPELL_EFFECT_RESURRECT)) ||
                !RebirthRange(bot, target, *info))
                continue;

            auto remaining = ObserveSupportCooldown(bot, *info);
            auto budget = ForecastAvailableSupportBudget(bot, spell);
            auto delay = ObserveSupportCastStartDelay(bot, *info);
            if (!remaining || *remaining || !budget || !delay || *delay ||
                budget->CastOccupancy > SupportReservations::PlanningHorizon - CastWindow - ResponseWindow)
                continue;

            SupportRequest request;
            request.Family = AbilityFamily::Rebirth;
            request.TargetGuid = target.GetGUID().GetRawValue();
            request.CastWindow = {now, now + CastWindow};
            request.EffectWindow = {now, request.CastWindow.End + budget->CastOccupancy + ResponseWindow};
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
            {
                _corpses[{request.TargetGuid, target.GetSession()->GetSessionEpoch()}].Assigned = result.Token;
                break;
            }
        }
    }
}
}  // namespace PlayerbotPve

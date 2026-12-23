/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticThreatSupport.h"

#include <limits>

#include "AiObjectContext.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveReadiness.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportCapability.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
GroupRosterMember const* CurrentMember(Player const& player, GroupRosterSnapshot const& roster)
{
    auto* session = player.GetSession();
    if (!session)
        return nullptr;
    auto found = std::find_if(
        roster.Members.begin(), roster.Members.end(), [&](auto const& member)
        { return member.Guid == player.GetGUID().GetRawValue() && member.SessionEpoch == session->GetSessionEpoch(); });
    return found == roster.Members.end() ? nullptr : &*found;
}

bool AssignedTank(Player& player, GroupRosterMember const& member)
{
    if (member.Flags & MEMBER_FLAG_MAINTANK)
        return true;
    auto const assigned = member.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
    if (assigned == lfg::PLAYER_ROLE_TANK)
        return true;
    if (assigned)
        return false;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    return ai && SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT)) == Role::Tank;
}
}  // namespace

void AutomaticThreatSupportPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                           SupportReservations& reservations, Milliseconds now)
{
    if (!roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        reservations.Context().WorldRosterRevision != roster.Revision || players.empty() || players.size() > 25 ||
        now > std::numeric_limits<Milliseconds>::max() - 20000)
        return;
    bool inCombat =
        std::any_of(players.begin(), players.end(), [](auto* player) { return player && player->IsInCombat(); });
    if (!_assignments.Begin(reservations.Context(), inCombat, now))
        return;
    std::vector<Player*> ordered(players.begin(), players.end());
    if (std::any_of(ordered.begin(), ordered.end(), [](auto* player) { return player == nullptr; }))
        return;
    std::sort(ordered.begin(), ordered.end(),
              [](auto* left, auto* right) { return left->GetGUID() < right->GetGUID(); });
    auto tasks = reservations.Snapshot();
    for (auto* bot : ordered)
    {
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
        auto const* actor = CurrentMember(*bot, roster);
        if (!ai || !actor || actor->Kind != RosterMemberKind::Bot ||
            bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || ai->GetSupportState().IsPaused() ||
            ai->GetSupportState().Reservations().get() != &reservations || !bot->IsAlive() || !bot->IsInCombat() ||
            bot->GetVehicle() || bot->GetCharmerGUID() || bot->IsInFlight() ||
            PlayerbotAdmin::IsBlocked(bot->GetGUID()) || PlayerbotAdmin::IsHeld(bot->GetGUID()) ||
            PlayerbotAdmin::IsSaving(bot->GetGUID()))
            continue;
        Unit* enemy = bot->GetVictim();
        if (!enemy)
            enemy = ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get();
        if (!enemy || !enemy->IsCreature() || !enemy->IsAlive() || enemy->GetMap() != bot->GetMap() ||
            !bot->InSamePhase(enemy) || !bot->IsValidAttackTarget(enemy) || !bot->IsInCombatWith(enemy))
            continue;
        auto* tank = enemy->GetVictim() ? enemy->GetVictim()->ToPlayer() : nullptr;
        auto const* member = tank ? CurrentMember(*tank, roster) : nullptr;
        if (!tank || tank == bot || !member || !tank->IsAlive() || tank->GetMap() != bot->GetMap() ||
            !bot->InSamePhase(tank) || !AssignedTank(*tank, *member))
            continue;
        for (auto family : {AbilityFamily::Misdirection, AbilityFamily::TricksOfTheTrade})
        {
            auto target = tank->GetGUID().GetRawValue();
            if (!_assignments.MayAssign(family, target) ||
                std::any_of(
                    tasks.begin(), tasks.end(), [&](auto const& task)
                    { return task.Family == family && task.TargetGuid == target && now < task.EffectWindow.End; }))
                continue;
            auto spell = KnownSupportSpell(*bot, family);
            auto* info = spell ? sSpellMgr->GetSpellInfo(spell) : nullptr;
            auto remaining = info ? ObserveSupportCooldown(*bot, *info) : std::nullopt;
            if (!remaining || *remaining)
                continue;
            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(spell, tank))
                continue;
            SupportRequest request{family, target, {}, {now, now + 1500}, {now, now + 20000}, {}};
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
                _assignments.Record(family, target, result.Token);
        }
    }
}
}  // namespace PlayerbotPve

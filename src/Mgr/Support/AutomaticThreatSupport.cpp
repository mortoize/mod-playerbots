/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticThreatSupport.h"

#include <limits>

#include "AiObjectContext.h"
#include "EncounterHelpers.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "OnyHelpers.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveReadiness.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "ThreatManager.h"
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

// Match GroupRosterRuntime.cpp at use time. SetSessionOrigin can change without a new session epoch.
bool CurrentRecipient(Player& tank, GroupRosterMember const& member)
{
    auto* session = tank.GetSession();
    if (!session || session->IsLoggingOut() || !member.SessionEpoch ||
        member.SessionEpoch != session->GetSessionEpoch())
        return false;
    if (member.Kind == RosterMemberKind::Human)
        return session->GetSessionOrigin() == SessionOrigin::HumanClient;
    return member.Kind == RosterMemberKind::Bot && session->GetSessionOrigin() == SessionOrigin::Headless &&
           sPlayerbotsMgr.GetLifecycleAI(&tank);
}

bool AssignedTank(Player& player, GroupRosterMember const& member)
{
    if (member.Flags & MEMBER_FLAG_MAINTANK)
        return true;
    auto const assigned = member.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
    if (assigned == lfg::PLAYER_ROLE_TANK)
        return true;
    if (assigned || member.Kind != RosterMemberKind::Bot ||
        player.GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
        return false;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    return ai && SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                     ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT)) == Role::Tank;
}

Unit* CurrentEnemy(PlayerbotAI& ai)
{
    auto* bot = ai.GetBot();
    Unit* enemy = bot->GetVictim();
    if (!enemy)
        enemy = ai.GetAiObjectContext()->GetValue<Unit*>("current target")->Get();

    if (!enemy || !enemy->IsCreature() || !enemy->IsAlive() || !enemy->IsInWorld() ||
        enemy->GetMap() != bot->GetMap() || !bot->InSamePhase(enemy) || !bot->IsValidAttackTarget(enemy) ||
        !bot->IsInCombatWith(enemy))
        return nullptr;

    return enemy;
}

Player* CurrentTank(Player& bot, Unit& enemy, GroupRosterSnapshot const& roster)
{
    auto* tank = enemy.GetVictim() ? enemy.GetVictim()->ToPlayer() : nullptr;
    auto const* member = tank ? CurrentMember(*tank, roster) : nullptr;
    if (!member || !CurrentRecipient(*tank, *member) || tank == &bot || !tank->IsAlive() || !tank->IsInWorld() ||
        tank->IsDuringRemoveFromWorld() || tank->IsBeingTeleported() || !bot.GetGroup() ||
        tank->GetGroup() != bot.GetGroup() || tank->GetMap() != bot.GetMap() || !bot.InSamePhase(tank) ||
        !AssignedTank(*tank, *member))
        return nullptr;

    return tank;
}
}  // namespace

bool IsCurrentThreatOpener(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster)
{
    auto* bot = ai.GetBot();
    auto const* actor = bot ? CurrentMember(*bot, roster) : nullptr;
    if (!actor || actor->Kind != RosterMemberKind::Bot ||
        bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !bot->IsAlive() || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->IsDuringRemoveFromWorld() || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || roster.GroupGuid != task.Token.Context.GroupGuid ||
        roster.Revision != task.Token.Context.WorldRosterRevision ||
        bot->GetGUID().GetRawValue() != task.Token.Actor.Guid ||
        (task.Family != AbilityFamily::Misdirection && task.Family != AbilityFamily::TricksOfTheTrade))
        return false;

    auto* enemy = CurrentEnemy(ai);
    if (!enemy || enemy->GetGUID().GetRawValue() != task.OpenerEnemyGuid)
        return false;

    auto* tank = CurrentTank(*bot, *enemy, roster);
    return tank && tank->GetGUID().GetRawValue() == task.TargetGuid &&
           tank->GetSession()->GetSessionEpoch() == task.TargetSessionEpoch;
}

bool AllowsAutomaticThreatTarget(PlayerbotAI& ai, Player& target, GroupContextKey const& context, Milliseconds now)
{
    auto* actor = ai.GetBot();
    if (!actor || !actor->GetGroup() || actor->GetGroup() != target.GetGroup() ||
        actor->GetGroup()->GetGUID().GetRawValue() != context.GroupGuid || actor->GetMapId() != context.MapId ||
        actor->GetInstanceId() != context.InstanceId || actor->GetMap() != target.GetMap() ||
        !actor->InSamePhase(&target) || !target.IsAlive() || !target.IsInWorld() || target.IsBeingTeleported() ||
        target.IsDuringRemoveFromWorld())
        return false;

    auto roster = GroupRosterStore::Instance().Snapshot(context.GroupGuid, now);
    if (!roster || roster->Revision != context.WorldRosterRevision || !roster->Authority ||
        !roster->Authority->load(std::memory_order_acquire))
        return false;
    auto const* member = CurrentMember(target, *roster);
    if (!member || !CurrentRecipient(target, *member))
        return false;

    // LowTankThreatTrigger and BuffOnMainTankAction use the nominal main tank. After a swap
    // a second automatic redirect must respect the same enemy's actual assigned tank.
    // Keep recovery available when a healer or damage dealer has drawn aggro.
    auto* enemy = CurrentEnemy(ai);
    // When a damage dealer draws aggro CurrentTank is deliberately empty. The
    // automatic class action may redirect to a designated tank, never the victim
    // merely because no tank currently holds this enemy. Preserve pre-pull buffs.
    if (enemy && (&target == actor || !AssignedTank(target, *member)))
        return false;
    auto* tank = enemy ? CurrentTank(*actor, *enemy, *roster) : nullptr;
    // CurrentTank also returns null during a session handoff. Do not mistake a stale
    // swapped tank for a damage dealer and pull the enemy back to the former tank.
    if (enemy && !tank && enemy->GetVictim())
    {
        auto* victim = enemy->GetVictim()->ToPlayer();
        if (victim && victim->GetGroup() == actor->GetGroup())
        {
            auto const* row = CurrentMember(*victim, *roster);
            if (!row || !CurrentRecipient(*victim, *row) || AssignedTank(*victim, *row))
                return false;
        }
    }
    return (!tank || tank == &target) && roster->Authority->load(std::memory_order_acquire);
}

bool ThreatOpenerAvailable(Player& actor, Player& tank, AbilityFamily family)
{
    if (actor.GetThreatMgr().HasRedirects() ||
        (family != AbilityFamily::Misdirection && family != AbilityFamily::TricksOfTheTrade) ||
        (family == AbilityFamily::TricksOfTheTrade && tank.HasAura(57933)))
        return false;

    auto observer = GroupSupportMgr::Instance().Observer(actor.GetMap());
    return !observer || !observer->ActiveRedirect(tank, FindSupportAbility(family)->CanonicalSpell);
}

void AutomaticThreatSupportPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                           SupportReservations& reservations, Milliseconds now)
{
    if (!roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        reservations.Context().WorldRosterRevision != roster.Revision || players.empty() || players.size() > 25 ||
        now > std::numeric_limits<Milliseconds>::max() - 20000)
        return;
    bool inCombat =
        std::any_of(players.begin(), players.end(), [](auto* player) { return player && player->IsInCombat(); });
    OnyxiaHelpers::Observation onyxia;
    if (inCombat && reservations.Context().MapId == OnyxiaHelpers::ONYXIAS_LAIR_MAP_ID)
        for (auto* player : players)
            if (player && player->IsInCombat() && player->IsInWorld() && player->GetGroup() &&
                player->GetGroup()->GetGUID().GetRawValue() == roster.GroupGuid &&
                player->GetInstanceId() == reservations.Context().InstanceId)
            {
                onyxia = OnyxiaHelpers::ObserveBoss(player);
                if (onyxia.Boss)
                    break;
            }
    if (!_assignments.Begin(reservations.Context(), inCombat, now, onyxia))
        return;
    std::vector<Player*> ordered(players.begin(), players.end());
    if (std::any_of(ordered.begin(), ordered.end(), [](auto* player) { return player == nullptr; }))
        return;
    auto tasks = reservations.Snapshot();
    std::vector<std::uint64_t> humans;
    for (auto* player : ordered)
    {
        auto const* member = CurrentMember(*player, roster);
        if (member && member->Kind == RosterMemberKind::Human && player->IsInWorld() && !player->IsBeingTeleported() &&
            !player->IsDuringRemoveFromWorld() && player->GetGroup() &&
            player->GetGroup()->GetGUID().GetRawValue() == roster.GroupGuid &&
            player->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
            humans.push_back(member->Guid);
    }
    _assignments.Reconcile(tasks, humans);
    for (auto family : {AbilityFamily::Misdirection, AbilityFamily::TricksOfTheTrade})
    {
        auto const& rotation = _assignments.Rotation(family);
        std::sort(ordered.begin(), ordered.end(), [&](auto* left, auto* right)
                  { return rotation.Before(left->GetGUID().GetRawValue(), right->GetGUID().GetRawValue()); });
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
            auto spell = KnownSupportSpell(*bot, family);
            if (!spell)
                continue;

            auto* enemy = CurrentEnemy(*ai);
            auto* tank = enemy ? CurrentTank(*bot, *enemy, roster) : nullptr;
            if (!tank || !ThreatOpenerAvailable(*bot, *tank, family))
                continue;

            if (auto boss = _assignments.LandingBoss();
                boss && (enemy->GetGUID().GetRawValue() != boss || OnyxiaHelpers::FindOnyxia(bot) != enemy ||
                         tank != EncounterHelpers::GetGroupMainTank(bot)))
                continue;
            auto target = tank->GetGUID().GetRawValue();
            if (!_assignments.MayAssign(family, target) ||
                std::any_of(tasks.begin(), tasks.end(),
                            [&](auto const& task)
                            {
                                if (task.Family != family || task.TargetGuid != target || now >= task.EffectWindow.End)
                                    return false;

                                if (!ReleasableThreatOpener(task, reservations.Context(), humans) ||
                                    task.Token.Actor.Guid == actor->Guid)
                                    return true;

                                // A human takeover can release the same opener only for its original recipient.
                                return task.State == TaskState::Cancelled &&
                                       (task.TargetSessionEpoch != tank->GetSession()->GetSessionEpoch() ||
                                        task.OpenerEnemyGuid != enemy->GetGUID().GetRawValue());
                            }))
                continue;
            auto* info = sSpellMgr->GetSpellInfo(spell);
            auto remaining = info ? ObserveSupportCooldown(*bot, *info) : std::nullopt;
            if (!remaining || *remaining)
                continue;
            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(spell, tank))
                continue;
            SupportRequest request{family, target, {}, {now, now + 1500}, {now, now + 20000}, {}};
            request.OpenerEnemyGuid = enemy->GetGUID().GetRawValue();
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
                _assignments.Record(family, target, result.Token);
        }
    }
}
}  // namespace PlayerbotPve

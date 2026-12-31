/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticVigilance.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "AutomaticManaSupport.h"
#include "Creature.h"
#include "EncounterTargetPolicy.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportCasterRotation.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 Vigilance = 50720;
constexpr uint32 Redirect = 59665;

bool Bound(uint32 spell, char const* name)
{
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(spell);
    auto id = sObjectMgr->GetScriptId(name);
    return id && std::any_of(first, last, [id](auto const& binding) { return binding.second == id; });
}

// Paired spell_warr_vigilance applies 68066 and asks the recipient to redirect future threat to the warrior.
// The proc resets Taunt. It never authorizes an automatic taunt.
bool NativeVigilance()
{
    auto const* aura = sSpellMgr->GetSpellInfo(Vigilance);
    auto const* redirect = sSpellMgr->GetSpellInfo(Redirect);
    return aura && redirect && aura->IsSingleTarget() && aura->GetDuration() > 0 &&
           aura->Effects[0].ApplyAuraName == SPELL_AURA_PROC_TRIGGER_SPELL && aura->Effects[0].TriggerSpell == 50725 &&
           aura->Effects[0].TargetA.GetTarget() == TARGET_UNIT_TARGET_RAID &&
           redirect->Effects[0].Effect == SPELL_EFFECT_REDIRECT_THREAT && redirect->Effects[0].BasePoints == 9 &&
           redirect->Effects[0].DieSides == 1 && Bound(Vigilance, "spell_warr_vigilance") &&
           Bound(Vigilance, "playerbots_support_aura_observer") && Bound(50725, "spell_warr_vigilance_trigger") &&
           Bound(Redirect, "spell_warr_vigilance_redirect_threat");
}

bool IsRaidTank(GroupRosterMember const& row)
{
    auto role = row.Roles & (lfg::PLAYER_ROLE_DAMAGE | lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER);
    return role == lfg::PLAYER_ROLE_TANK || (!role && (row.Flags & MEMBER_FLAG_MAINTANK));
}

bool CurrentMember(Player& actor, Player& p, GroupRosterMember const& row)
{
    auto* session = p.GetSession();
    return session && !session->IsLoggingOut() && session->GetSessionEpoch() == row.SessionEpoch &&
           p.GetGroup() == actor.GetGroup() && p.GetSubGroup() == row.Subgroup && p.IsInWorld() &&
           !p.IsDuringRemoveFromWorld() && !p.IsBeingTeleported() && actor.FindMap() == p.FindMap() &&
           actor.InSamePhase(&p) && actor.IsFriendlyTo(&p) && !p.GetCombatManager().HasPvPCombat() &&
           ((row.Kind == RosterMemberKind::Human && session->GetSessionOrigin() == SessionOrigin::HumanClient) ||
            (row.Kind == RosterMemberKind::Bot && session->GetSessionOrigin() == SessionOrigin::Headless));
}

bool Raid(Player& actor)
{
    // Do not bypass encounter-specific class action multipliers in Black Temple and Serpentshrine.
    return actor.GetGroup() && actor.GetGroup()->isRaidGroup() && actor.FindMap() && actor.GetMap()->IsRaid() &&
           actor.GetInstanceId() && actor.GetMapId() != 548 && actor.GetMapId() != 564;
}

bool RedirectConflict(Player& p)
{
    // The pinned threat manager caps all simultaneous redirects together at 100%.
    // Keep hunters and rogues who know their threat opener available for their own orders.
    return p.GetThreatMgr().HasRedirects() || p.HasAura(Vigilance) || p.HasAura(34477) || p.HasAura(35079) ||
           p.HasAura(57934) || p.HasAura(59628) || p.HasAura(1038) || p.HasActiveSpell(34477) ||
           p.HasActiveSpell(57934);
}

Player* Select(Player& actor, Creature& enemy, GroupRosterSnapshot const& roster, SupportReservations& ledger,
               TimeWindow window, TaskToken const* own)
{
    if (!Raid(actor) || !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        roster.Revision != ledger.Context().WorldRosterRevision || roster.Members.size() > 25 ||
        actor.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid ||
        roster.GroupGuid != ledger.Context().GroupGuid || actor.getClass() != CLASS_WARRIOR ||
        !FindAutomaticManaCaster(actor, roster, ledger) || actor.IsCrowdControlled() || actor.GetHealthPct() <= 50.0f ||
        actor.GetVictim() != &enemy || KnownSupportSpell(actor, AbilityFamily::Vigilance) != Vigilance ||
        !NativeVigilance() || !enemy.IsAlive() || !enemy.IsInWorld() || enemy.GetVictim() != &actor ||
        enemy.IsControlledByPlayer() || enemy.GetCharmerOrOwnerGUID() || !actor.IsInCombatWith(&enemy) ||
        !actor.IsValidAttackTarget(&enemy) || enemy.IsEvadingAttacks() ||
        enemy.HasBreakableByDamageCrowdControlAura() || IsEncounterProtectedTarget(&actor, &enemy))
        return nullptr;

    // SPELL_ATTR5_LIMIT_N replaces the previous target even after it has left the local roster.
    for (auto* aura : actor.GetSingleCastAuras())
        if (!aura || aura->GetId() == Vigilance)
            return nullptr;

    auto lead = enemy.GetThreatMgr().GetThreat(&actor);
    if (!std::isfinite(lead) || lead <= 0)
        return nullptr;
    auto tasks = ledger.Snapshot();
    for (auto const& task : tasks)
        if ((!own || task.Token != *own) && !FailedBeforeSupportCast(task) &&
            ((task.Family == AbilityFamily::Vigilance && task.EffectWindow.Overlaps(window)) ||
             (!IsTerminal(task.State) && task.Token.Actor.Guid == actor.GetGUID().GetRawValue())))
            return nullptr;

    auto const* info = sSpellMgr->GetSpellInfo(Vigilance);
    Player* chosen = nullptr;
    float highest = 0;
    bool seenTank = false;
    for (auto const& row : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(actor, ObjectGuid(row.Guid));
        if (!p)
            continue;
        if (!CurrentMember(actor, *p, row) || p->HasAura(Vigilance, actor.GetGUID()))
            return nullptr;
        if (p == &actor)
        {
            seenTank = IsRaidTank(row);
            continue;
        }
        auto role = row.Roles & (lfg::PLAYER_ROLE_DAMAGE | lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER);
        if (role != lfg::PLAYER_ROLE_DAMAGE || (row.Flags & MEMBER_FLAG_MAINTANK) || !p->IsAlive() || p->GetVehicle() ||
            p->GetCharmerGUID() || !p->IsInCombatWith(&enemy) || RedirectConflict(*p) ||
            p->IsImmunedToSpell(info, &actor) || !actor.IsWithinLOSInMap(p))
            continue;
        auto range = ObserveSupportSpellMaximumRange(actor, *p, *info);
        if (!range || !actor.IsWithinDistInMap(p, *range))
            continue;
        auto threat = enemy.GetThreatMgr().GetThreat(p);
        if (!std::isfinite(threat) || threat <= 0 || threat < lead * 0.70f ||
            std::any_of(tasks.begin(), tasks.end(),
                        [&](auto const& order)
                        {
                            return order.Token.Actor.Guid == row.Guid && order.EffectWindow.Overlaps(window) &&
                                   !FailedBeforeSupportCast(order) &&
                                   (order.Family == AbilityFamily::Misdirection ||
                                    order.Family == AbilityFamily::TricksOfTheTrade);
                        }))
            continue;
        if (!chosen || threat > highest || (threat == highest && p->GetGUID() < chosen->GetGUID()))
        {
            highest = threat;
            chosen = p;
        }
    }
    return seenTank ? chosen : nullptr;
}
}  // namespace

bool UsesRaidVigilance(PlayerbotAI& ai)
{
    auto* actor = ai.GetBot();
    auto const& state = ai.GetSupportState();
    auto const& intent = state.Intent();
    if (!actor || !sPlayerbotAIConfig.GroupSupportEnabled || !state.Reservations() || !Raid(*actor) ||
        (intent && intent->Origin != ExecutionOrigin::Automatic) || !NativeVigilance())
        return false;
    auto roster = GroupRosterStore::Instance().Snapshot(state.Reservations()->Context().GroupGuid, MonotonicNow());
    return roster && std::any_of(roster->Members.begin(), roster->Members.end(), [&](auto const& row)
                                 { return row.Guid == actor->GetGUID().GetRawValue() && IsRaidTank(row); });
}

bool RecheckRaidVigilance(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger, Milliseconds now)
{
    auto const marker = std::find_if(task.Claims.begin(), task.Claims.end(),
                                     [&](auto const& claim)
                                     {
                                         return claim.Resource.ActorGuid == task.Token.Actor.Guid &&
                                                claim.Resource.Kind == ResourceKind::TargetAura &&
                                                claim.Resource.Value == Redirect;
                                     });
    if (marker == task.Claims.end())
        return true;
    auto* actor = ai.GetBot();
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, now);
    if (!actor || !roster || task.Trigger.Authority || task.AssignmentAuthority || task.Recipients.size() != 1 ||
        task.Recipients.front() != task.TargetGuid || !task.CastWindow.Contains(now) ||
        FindAutomaticManaCaster(*actor, *roster, ledger) != &ai)
        return false;
    auto* enemy = actor->GetVictim() ? actor->GetVictim()->ToCreature() : nullptr;
    if (!enemy || enemy->GetGUID().GetRawValue() != marker->Resource.TargetGuid)
        return false;
    auto* p = Select(*actor, *enemy, *roster, ledger, task.EffectWindow, &task.Token);
    return p && p->GetGUID().GetRawValue() == task.TargetGuid &&
           p->GetSession()->GetSessionEpoch() == task.TargetSessionEpoch;
}

void AssignRaidVigilance(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                         SupportReservations& ledger, Milliseconds now, SubmitVigilance const& submit)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled || players.size() < 2 || players.size() > 25 || !now ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;
    std::vector<Player*> tanks;
    for (auto* p : players)
        if (p && p->getClass() == CLASS_WARRIOR && p->HasActiveSpell(Vigilance) && Raid(*p) && p->GetVictim() &&
            !p->IsNonMeleeSpellCast(false))
            tanks.push_back(p);
    std::sort(tanks.begin(), tanks.end(), [](auto* a, auto* b) { return a->GetGUID() < b->GetGUID(); });
    for (auto* actor : tanks)
    {
        auto* ai = FindAutomaticManaCaster(*actor, roster, ledger);
        auto* enemy = actor->GetVictim() ? actor->GetVictim()->ToCreature() : nullptr;
        if (!ai || !enemy || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
            !ForecastAvailableSupportBudget(*actor, Vigilance))
            continue;
        SupportRequest request;
        request.Family = AbilityFamily::Vigilance;
        request.CastWindow = {now, now + 1000};
        request.EffectWindow = {now, now + 4000};
        auto* recipient = Select(*actor, *enemy, roster, ledger, request.EffectWindow, nullptr);
        if (!recipient || !ai->CanCastSpell(Vigilance, recipient))
            continue;
        request.TargetGuid = recipient->GetGUID().GetRawValue();
        request.Recipients = {request.TargetGuid};
        if (submit(*ai, request, enemy->GetGUID().GetRawValue()))
            return;
    }
}
}  // namespace PlayerbotPve

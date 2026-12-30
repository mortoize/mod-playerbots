/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticTankExternal.h"

#include <cmath>

#include "AutomaticManaSupport.h"
#include "Creature.h"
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
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 GuardianSpirit = 47788;
constexpr uint32 PainSuppression = 33206;
constexpr uint32 HandOfSacrifice = 6940;
constexpr Milliseconds CastWindow = 1000;

bool IsExternal(AbilityFamily family)
{
    return family == AbilityFamily::GuardianSpirit || family == AbilityFamily::PainSuppression ||
           family == AbilityFamily::HandOfSacrifice;
}

bool HasExternal(Player& target)
{
    return target.HasAura(GuardianSpirit) || target.HasAura(PainSuppression) || target.HasAura(HandOfSacrifice);
}

bool Critical(Player& target)
{
    auto limit = std::min<uint32>(30, sPlayerbotAIConfig.CriticalHealth);
    return limit && target.GetMaxHealth() && target.GetHealthPct() <= limit;
}

bool AssignedTank(Player& tank, GroupRosterSnapshot const& roster)
{
    auto* session = tank.GetSession();
    if (!session || !tank.IsAlive() || !tank.IsInWorld() || tank.IsDuringRemoveFromWorld() ||
        tank.IsBeingTeleported() || !tank.GetGroup() || tank.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid ||
        !tank.GetCombatManager().HasPvECombat() || tank.GetCombatManager().HasPvPCombat() ||
        tank.GetMap()->IsBattlegroundOrArena() || tank.GetCharmerGUID() || tank.GetVehicle())
        return false;

    for (auto const& member : roster.Members)
        if (member.Guid == tank.GetGUID().GetRawValue() && member.SessionEpoch == session->GetSessionEpoch() &&
            member.Kind != RosterMemberKind::Unknown)
        {
            auto roles = member.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
            return (member.Flags & MEMBER_FLAG_MAINTANK) || roles == lfg::PLAYER_ROLE_TANK;
        }
    return false;
}

bool CurrentPressure(Player& tank, bool requireThreatMargin)
{
    // The pinned world link 33206 -> 44416 describes a five percent threat reduction.
    // Require headroom without assuming that a linked aura actually executed that spell effect.
    if (requireThreatMargin)
    {
        auto const* info = sSpellMgr->GetSpellInfo(44416);
        if (!info || info->Effects[0].Effect != SPELL_EFFECT_MODIFY_THREAT_PERCENT ||
            info->Effects[0].BasePoints != -6 || info->Effects[0].DieSides != 1)
            return false;
    }

    auto const& sources = tank.GetThreatMgr().GetThreatenedByMeList();
    if (sources.empty() || sources.size() > 32)
        return false;

    bool attacked = false;
    for (auto const& [guid, source] : sources)
    {
        auto* enemy = source ? source->GetOwner() : nullptr;
        if (!enemy || enemy->GetGUID() != guid || !enemy->IsAlive() || !enemy->IsInWorld() ||
            enemy->GetMap() != tank.GetMap() || !enemy->InSamePhase(&tank) || enemy->IsControlledByPlayer() ||
            !enemy->IsInCombatWith(&tank) || !source->IsAvailable() || !enemy->IsValidAttackTarget(&tank))
            continue;

        if (enemy->GetVictim() != &tank)
            continue;

        attacked = true;
        if (!requireThreatMargin)
            return true;

        auto threat = source->GetThreat();
        if (!std::isfinite(threat) || threat <= 0.0f || enemy->GetThreatMgr().GetThreatListSize() > 64)
            return false;

        for (auto const* rival : enemy->GetThreatMgr().GetUnsortedThreatList())
            if (rival != source && rival->IsAvailable() &&
                (!std::isfinite(rival->GetThreat()) || rival->GetThreat() >= threat * 0.95f))
                return false;
    }
    return attacked;
}

bool Contested(std::span<SupportTask const> tasks, uint64 actor, uint64 target, Milliseconds now,
               TaskToken const* own = nullptr)
{
    for (auto const& task : tasks)
    {
        if ((own && task.Token == *own) || now >= task.EffectWindow.End || FailedBeforeSupportCast(task))
            continue;

        if (task.Token.Actor.Guid == actor && !IsTerminal(task.State) &&
            (task.AssignmentAuthority || task.CastWindow.Begin <= now + CastWindow))
            return true;
        if (IsExternal(task.Family) && task.TargetGuid == target)
            return true;
    }
    return false;
}

bool HasHandBindings()
{
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(HandOfSacrifice);
    auto has = [&](char const* name)
    {
        auto script = sObjectMgr->GetScriptId(name);
        return script && std::any_of(first, last, [script](auto const& entry) { return entry.second == script; });
    };
    return has("spell_pal_hand_of_sacrifice") && has("playerbots_support_aura_observer");
}

bool AvailableHand(Player& bot, Player& tank, SpellInfo const& info, SupportReservations& reservations)
{
    // spell_pal_hand_of_sacrifice_aura removes 6940 after the split crosses the caster's maximum HP.
    // The last hit is not capped. Do not rely on a health percentage as a substitute for immunity.
    auto const& effect = info.Effects[EFFECT_0];
    if (info.Id != HandOfSacrifice || info.GetSpellSpecific() != SPELL_SPECIFIC_HAND ||
        effect.Effect != SPELL_EFFECT_APPLY_AURA || effect.ApplyAuraName != SPELL_AURA_SPLIT_DAMAGE_PCT ||
        effect.MiscValue != SPELL_SCHOOL_MASK_ALL || effect.BasePoints != 29 || effect.DieSides != 1 ||
        info.GetMaxDuration() != 12000 || !HasHandBindings() || !CoveredSacrificeCaster(bot, 3000) ||
        bot.HasAura(64205) || tank.HasAura(64205) || tank.HasAura(70940) ||
        tank.HasAuraType(SPELL_AURA_SPLIT_DAMAGE_PCT))
        return false;

    for (auto const& [id, application] : tank.GetAppliedAuras())
        if (application && application->GetBase()->GetSpellInfo()->GetSpellSpecific() == SPELL_SPECIFIC_HAND)
            return false;

    auto now = MonotonicNow();
    for (auto const& task : reservations.Snapshot())
    {
        if (now >= task.EffectWindow.End || FailedBeforeSupportCast(task))
            continue;

        bool sameTank = task.TargetGuid == tank.GetGUID().GetRawValue();
        if (sameTank && (task.Family == AbilityFamily::HandOfProtection || task.Family == AbilityFamily::HandOfFreedom))
            return false;

        if ((task.Family == AbilityFamily::DivineGuardian || task.Family == AbilityFamily::DivineSacrifice) &&
            task.CastWindow.Begin <= now + static_cast<Milliseconds>(info.GetMaxDuration()))
            return false;
    }
    return true;
}

bool Eligible(Player& bot, Player& tank, AbilityFamily family, GroupRosterSnapshot const& roster,
              SupportReservations& reservations)
{
    if (&bot == &tank || !bot.IsInWorld() || bot.IsBeingTeleported() || bot.IsDuringRemoveFromWorld() ||
        bot.GetGroup() != tank.GetGroup() || bot.GetMap() != tank.GetMap() || !bot.InSamePhase(&tank) ||
        !bot.IsFriendlyTo(&tank) || !bot.IsWithinLOSInMap(&tank) || Critical(bot) ||
        !FindAutomaticManaCaster(bot, roster, reservations))
        return false;

    auto id = KnownSupportSpell(bot, family);
    auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
    if (!info || !IsDirectSupportAura(id) || info->GetMaxDuration() <= 0 ||
        static_cast<Milliseconds>(info->GetMaxDuration()) > SupportReservations::PlanningHorizon - CastWindow ||
        tank.IsImmunedToSpell(info, &bot) || tank.IsImmunedToSpellEffect(info, EFFECT_0, &bot))
        return false;

    auto range = ObserveSupportSpellMaximumRange(bot, tank, *info);
    if (!range || !bot.IsWithinDistInMap(&tank, *range))
        return false;

    if (family == AbilityFamily::HandOfSacrifice)
        return AvailableHand(bot, tank, *info, reservations);

    if (family == AbilityFamily::GuardianSpirit)
        return id == GuardianSpirit && info->Effects[1].ApplyAuraName == SPELL_AURA_SCHOOL_ABSORB &&
               !tank.IsImmunedToSpellEffect(info, EFFECT_1, &bot);

    return family == AbilityFamily::PainSuppression && id == PainSuppression &&
           info->Effects[0].ApplyAuraName == SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN;
}
}  // namespace

bool CoveredSacrificeCaster(Player& bot, std::uint32_t minimumRemaining)
{
    auto* shield = bot.GetAura(642, bot.GetGUID());
    return bot.IsAlive() && bot.IsInWorld() && !bot.IsBeingTeleported() && !bot.IsDuringRemoveFromWorld() &&
           !Critical(bot) && shield && !shield->IsRemoved() && shield->GetDuration() > 0 &&
           static_cast<std::uint32_t>(shield->GetDuration()) >= minimumRemaining &&
           bot.IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_ALL);
}

bool IsAutomaticTankExternal(SupportTask const& task)
{
    // Automatic requests demand explicit recipient evidence. A manual or direct target-only request
    // has its own policy and must not inherit the critical tank restriction.
    return !task.AssignmentAuthority && !task.Trigger.SourceExecutedAt && task.Recipients.size() == 1 &&
           task.Recipients.front() == task.TargetGuid && IsExternal(task.Family);
}

bool AutomaticTankExternalPlanner::MatchesReaper(Map& map, SupportTrigger const& trigger) const
{
    if (!_reaper || _witness.Authority != trigger.Authority || _witness.SourceGuid != trigger.SourceGuid ||
        _witness.Occurrence != trigger.Occurrence || trigger.SourceExecutedAt)
        return false;

    auto* target = ObjectAccessor::GetPlayer(&map, ObjectGuid(_reaper->Holder));
    auto current = target ? ObserveIccReaper(*target) : std::nullopt;
    return current && _reaper->Matches(*current);
}

static bool ReaperEligible(Player& bot, Player& tank, IccReaperWindow const& window, AbilityFamily family)
{
    if (window.Remaining <= 250 || ProtectedForReaper(tank, window.Remaining))
        return false;

    if (family == AbilityFamily::HandOfSacrifice)
        return CoveredSacrificeCaster(bot, window.Remaining + 1000);

    if (family == AbilityFamily::PainSuppression)
    {
        auto* boss = tank.GetMap()->GetCreature(ObjectGuid(window.Boss));
        return boss && boss->GetVictim() == &tank && CurrentPressure(tank, true);
    }
    return family == AbilityFamily::GuardianSpirit;
}

bool RecheckTankExternal(PlayerbotAI& ai, SupportTask const& task, SupportReservations& reservations)
{
    auto* bot = ai.GetBot();
    auto now = MonotonicNow();
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, now);
    auto* tank = ObjectAccessor::GetPlayer(*bot, ObjectGuid(task.TargetGuid));
    if (!tank)
        return false;

    if (task.Trigger.Authority)
    {
        auto reaper = ObserveIccReaper(*tank);
        if (!reaper || task.Trigger.SourceGuid != reaper->Boss || task.Trigger.Occurrence != reaper->Holder ||
            !GroupSupportMgr::Instance().IsTriggerCurrent(bot->GetMap(), task.Trigger) ||
            !ReaperEligible(*bot, *tank, *reaper, task.Family))
            return false;
    }
    else if (!Critical(*tank) || !CurrentPressure(*tank, task.Family == AbilityFamily::PainSuppression))
        return false;

    return roster && roster->Revision == task.Token.Context.WorldRosterRevision && AssignedTank(*tank, *roster) &&
           tank->GetSession()->GetSessionEpoch() == task.TargetSessionEpoch && !HasExternal(*tank) &&
           !Contested(reservations.Snapshot(), task.Token.Actor.Guid, task.TargetGuid, now, &task.Token) &&
           Eligible(*bot, *tank, task.Family, *roster, reservations);
}

bool OverlapsTankExternal(PlayerbotAI& ai, uint32 spell, Player& target)
{
    if (spell != PainSuppression && spell != GuardianSpirit && spell != HandOfSacrifice)
        return false;

    auto const& state = ai.GetSupportState();
    auto const& intent = state.Intent();
    if (intent &&
        (intent->Origin == ExecutionOrigin::AuthorizedManual || intent->Origin == ExecutionOrigin::AssignedTask))
        return false;

    auto const& ledger = state.Reservations();
    if (!ledger || !sPlayerbotAIConfig.GroupSupportEnabled)
        return false;

    if (HasExternal(target))
        return true;

    auto const now = MonotonicNow();
    for (auto const& task : ledger->Snapshot())
        if (IsExternal(task.Family) && task.TargetGuid == target.GetGUID().GetRawValue() &&
            task.CastWindow.Contains(now) && !IsTerminal(task.State))
            return true;

    return false;
}

void AutomaticTankExternalPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                          SupportReservations& reservations, Milliseconds now)
{
    auto const& context = reservations.Context();
    if (!context.IsValid() || !now ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon || players.empty() ||
        players.size() > 25 || !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        roster.Revision != context.WorldRosterRevision || roster.GroupGuid != context.GroupGuid ||
        std::any_of(players.begin(), players.end(), [](auto* player) { return !player; }))
        return;

    if (_context.GroupGuid != context.GroupGuid || _context.MapIncarnation != context.MapIncarnation ||
        _context.InstanceId != context.InstanceId || _context.MapId != context.MapId ||
        _context.PullEpoch != context.PullEpoch)
    {
        _episodes.clear();
        _reaper.reset();
        _witness = {};
        _rotation = {};
    }
    _context = context;

    std::vector<Player*> targets;
    for (auto* tank : players)
    {
        auto guid = tank->GetGUID().GetRawValue();
        auto reaper = ObserveIccReaper(*tank);
        if (!reaper && !Critical(*tank))
        {
            if (tank->IsAlive() && tank->GetHealthPct() > std::max<uint32>(30, sPlayerbotAIConfig.LowHealth))
                _episodes.erase(guid);
            continue;
        }

        if (!AssignedTank(*tank, roster) || HasExternal(*tank) || (!reaper && !CurrentPressure(*tank, false)))
            continue;
        auto found = _episodes.find(guid);
        if (found == _episodes.end() && _episodes.size() >= 25)
            continue;

        if (found != _episodes.end())
        {
            auto& episode = found->second;
            auto session = tank->GetSession()->GetSessionEpoch();
            if (reaper && (!_reaper || !_reaper->Matches(*reaper)))
            {
                targets.push_back(tank);
                continue;
            }

            // Do not turn the end of one Reaper occurrence into a second critical-health assignment.
            if (!reaper && episode.FromReaper(session))
                continue;

            if (episode.Matches(session, reaper ? _witness : SupportTrigger{}) &&
                !episode.Reconcile(reservations.FindObservation(episode.Pending())))
                continue;
        }

        targets.push_back(tank);
    }
    if (targets.empty())
        return;

    std::sort(targets.begin(), targets.end(),
              [](Player* left, Player* right)
              {
                  if (left->GetHealthPct() != right->GetHealthPct())
                      return left->GetHealthPct() < right->GetHealthPct();

                  return left->GetGUID() < right->GetGUID();
              });
    std::vector<Player*> casters(players.begin(), players.end());
    std::sort(casters.begin(), casters.end(), [&](Player* left, Player* right)
              { return _rotation.Before(left->GetGUID().GetRawValue(), right->GetGUID().GetRawValue()); });
    auto tasks = reservations.Snapshot();
    for (auto* tank : targets)
        for (auto family :
             {AbilityFamily::GuardianSpirit, AbilityFamily::PainSuppression, AbilityFamily::HandOfSacrifice})
        {
            if (family == AbilityFamily::PainSuppression && !CurrentPressure(*tank, true))
                continue;

            auto reaper = ObserveIccReaper(*tank);
            for (auto* bot : casters)
            {
                auto guid = tank->GetGUID().GetRawValue();
                auto existing = _episodes.find(guid);
                auto session = tank->GetSession()->GetSessionEpoch();
                if (existing != _episodes.end() && (!reaper || (_reaper && _reaper->Matches(*reaper))) &&
                    existing->second.Matches(session, reaper ? _witness : SupportTrigger{}) &&
                    !existing->second.Available(bot->GetGUID().GetRawValue()))
                    continue;

                if (reaper && !ReaperEligible(*bot, *tank, *reaper, family))
                    continue;

                if (Contested(tasks, bot->GetGUID().GetRawValue(), guid, now) || bot->IsNonMeleeSpellCast(false) ||
                    !Eligible(*bot, *tank, family, roster, reservations))
                    continue;

                auto* ai = FindAutomaticManaCaster(*bot, roster, reservations);
                auto id = KnownSupportSpell(*bot, family);
                auto const* info = sSpellMgr->GetSpellInfo(id);
                if (!ai || !info || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent())
                    continue;

                auto remaining = ObserveSupportCooldown(*bot, *info);
                if (!remaining || *remaining)
                    continue;

                SupportExecutionScope automatic(ai->GetSupportState(), {});
                if (!ai->CanCastSpell(id, tank))
                    continue;

                SupportRequest request;
                request.Family = family;
                request.TargetGuid = guid;
                request.Recipients = {guid};
                request.CastWindow = {now, now + CastWindow};
                request.EffectWindow = {now,
                                        request.CastWindow.End + static_cast<Milliseconds>(info->GetMaxDuration())};
                // Require observed protection through the first second following the latest cast start.
                if (family == AbilityFamily::HandOfSacrifice)
                    request.CoverageWindow = {request.CastWindow.End, request.CastWindow.End + 1000};

                if (reaper)
                {
                    if (!_reaper || !_reaper->Matches(*reaper))
                        _witness = {reaper->Boss, guid, std::make_shared<std::atomic<bool>>(true)};
                    _reaper = reaper;
                    request.Trigger = _witness;
                    request.CastWindow.End = now + std::min<Milliseconds>(CastWindow, reaper->Remaining - 250);
                    request.CoverageWindow = {now + reaper->Remaining, now + reaper->Remaining + 1};
                }

                auto assigned = GroupSupportMgr::Instance().Schedule(*ai, request);
                if (assigned.Decision.Allowed)
                {
                    _episodes[guid].Record(assigned.Token, guid, session, request.Trigger);
                    _rotation.Record(bot->GetGUID().GetRawValue());
                    return;
                }
            }
        }
}
}  // namespace PlayerbotPve

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticInnervateSupport.h"

#include <algorithm>
#include <limits>

#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint32_t InnervateRoot = 29166;
constexpr Milliseconds CastWindow = 1500;
constexpr Milliseconds EffectGrace = 3000;
}  // namespace

void AutomaticInnervateSupportPlanner::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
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
    auto const* info = sSpellMgr->GetSpellInfo(InnervateRoot);
    if (!map || map->IsBattlegroundOrArena() || !info || info->GetMaxDuration() <= 0 ||
        static_cast<Milliseconds>(info->GetMaxDuration()) >
            SupportReservations::PlanningHorizon - CastWindow - EffectGrace ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;

    std::vector<Player*> ordered(players.begin(), players.end());
    std::sort(ordered.begin(), ordered.end(),
              [](auto* left, auto* right) { return left->GetGUID() < right->GetGUID(); });
    auto tasks = reservations.Snapshot();
    std::vector<ManaDemandMember> healers;
    for (auto* target : ordered)
        if (target->GetSession() && target->GetMap() == map && target->IsAlive() && target->IsInWorld() &&
            target->HasActivePowerType(POWER_MANA) && target->GetMaxPower(POWER_MANA) &&
            IsAssignedManaHealer(*target, roster))
            healers.push_back(
                {target->GetGUID().GetRawValue(), target->GetPower(POWER_MANA), target->GetMaxPower(POWER_MANA), true});

    auto targets = OrderManaRecipients(healers);
    if (!targets)
        return;

    for (auto targetGuid : *targets)
    {
        auto found = std::find_if(ordered.begin(), ordered.end(),
                                  [&](auto* player) { return player->GetGUID().GetRawValue() == targetGuid; });
        if (found == ordered.end())
            return;

        auto* target = *found;
        auto* session = target->GetSession();
        if (!session || target->GetMap() != map || !target->IsAlive() || !target->IsInWorld() ||
            !target->HasActivePowerType(POWER_MANA) || !target->GetMaxPower(POWER_MANA) ||
            !IsAssignedManaHealer(*target, roster))
            continue;

        auto guid = target->GetGUID().GetRawValue();
        auto epoch = session->GetSessionEpoch();
        std::array demand{ManaDemandMember{guid, target->GetPower(POWER_MANA), target->GetMaxPower(POWER_MANA), true}};
        _episodes.Observe(guid, epoch,
                          EvaluateManaDemand(demand, sPlayerbotAIConfig.MediumMana, sPlayerbotAIConfig.HighMana));
        for (auto const& task : tasks)
        {
            auto const* definition = FindSupportAbility(task.Family);
            bool covers = task.TargetGuid == guid ||
                          std::find(task.Recipients.begin(), task.Recipients.end(), guid) != task.Recipients.end();
            if (definition && definition->Mana && covers)
            {
                _episodes.RejectUnstarted(guid, epoch, task);
                _episodes.ReleaseFinished(guid, epoch, task, now);
            }

            if (definition && definition->Mana && covers && task.CastWindow.Begin <= now + CastWindow &&
                now < task.EffectWindow.End &&
                (!IsTerminal(task.State) || task.CastIncarnation || task.PreparedIncarnation))
                _episodes.RecordTask(guid, epoch, task.Token);
        }
        std::uint64_t existingSource = 0;
        if (auto* aura = target->GetAura(InnervateRoot))
            existingSource = aura->GetCasterGUID().GetRawValue();

        bool unknownTideCoverage = false;
        auto tide = std::find_if(ordered.begin(), ordered.end(),
                                 [&](auto* owner)
                                 {
                                     if (owner->GetMap() != map)
                                         return false;
                                     auto coverage = ObserveExistingManaTideCoverage(*owner, *target);
                                     unknownTideCoverage |= !coverage.has_value();
                                     return coverage.value_or(false);
                                 });
        if (unknownTideCoverage)
            continue;
        if (tide != ordered.end())
            existingSource = (*tide)->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].GetRawValue();

        _episodes.ObserveExistingSource(guid, epoch, existingSource);
        if (!_episodes.MayAssign(guid, epoch))
            continue;
        for (auto* bot : ordered)
        {
            auto* ai = FindAutomaticManaCaster(*bot, roster, reservations);
            if (!ai || bot->GetMap() != map || !bot->InSamePhase(target) || !bot->IsFriendlyTo(target) ||
                target->IsImmunedToSpell(info, bot) || target->IsImmunedToAuraPeriodicTick(bot, info) ||
                KnownSupportSpell(*bot, AbilityFamily::Innervate) != InnervateRoot)
                continue;

            auto cooldown = ObserveSupportCooldown(*bot, *info);
            if (!cooldown || *cooldown)
                continue;

            SupportExecutionScope automatic(ai->GetSupportState(), {});
            if (!ai->CanCastSpell(InnervateRoot, target))
                continue;

            SupportRequest request;
            request.Family = AbilityFamily::Innervate;
            request.TargetGuid = guid;
            request.Recipients = {guid};
            request.CastWindow = {now, now + CastWindow};
            request.EffectWindow = {
                now, request.CastWindow.End + static_cast<Milliseconds>(info->GetMaxDuration()) + EffectGrace};
            auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
            if (result.Decision.Allowed)
            {
                _episodes.RecordTask(guid, epoch, result.Token);
                break;
            }
        }
    }
}
}  // namespace PlayerbotPve

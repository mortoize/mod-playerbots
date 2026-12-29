/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveOpeningPull.h"

#include <algorithm>
#include <set>

#include "Creature.h"
#include "Event.h"
#include "Group.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveEntranceMuster.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapRuntime.h"
#include "SupportExecutionPolicy.h"
#include "WaitForAttackStrategy.h"

namespace PlayerbotPve
{
std::optional<PveOpeningPullCandidate> SelectPveOpeningPullCandidate(PveStagedRunFrame const& frame,
                                                                     PveRunMapReadiness const& report,
                                                                     PveActorIdentity const& actor, Milliseconds now)
{
    if (!frame.IsCurrent(now) || frame.ProfileId != 574 || frame.ProfileVersion != 1 || frame.Members.size() != 5 ||
        !frame.Publication || report.Control != frame.Control || report.Publication != frame.Publication ||
        !report.SampledAt || now < report.SampledAt || now - report.SampledAt > 500 ||
        report.State != Readiness::Ready || report.Cohesion != Readiness::Ready ||
        report.Members.size() != frame.Members.size() || !IsPveOpeningPackReportCurrent(report, frame, now) ||
        report.OpeningPack.State != PveObjectiveState::Pending || report.OpeningPack.Goal != PveUkEntryGuardGoal ||
        report.OpeningPack.InProgress || !report.OpeningPackSource)
        return std::nullopt;
    auto tank = std::find_if(frame.Members.begin(), frame.Members.end(),
                             [&](auto const& member) { return member.Actor.Ticket.Actor == actor; });
    if (tank == frame.Members.end() || tank->Role != Role::Tank)
        return std::nullopt;
    std::set<std::uint64_t> seen;
    for (auto const& expected : frame.Members)
    {
        auto const& source = expected.Actor;
        auto member = std::find_if(report.Members.begin(), report.Members.end(),
                                   [&](auto const& value) { return value.Actor == source.Ticket.Actor; });
        if (!source.Alive || source.Ghost || source.InCombat || source.Paused ||
            !seen.insert(source.Ticket.Actor.Guid).second || member == report.Members.end() ||
            member->AssignedRole != expected.Role || member->Report.State != Readiness::Ready ||
            !member->Report.Issues.empty() ||
            std::count_if(report.Members.begin(), report.Members.end(),
                          [&](auto const& value) { return value.Actor == source.Ticket.Actor; }) != 1)
            return std::nullopt;
    }
    auto const& opening = *report.OpeningPackSource;
    // This first executor only covers the original, otherwise untouched UK entry. Later route
    // stages need their own gate/capacity/task policy; a respawn in a progressed run is not this task.
    if (!std::all_of(opening.Content.Values.begin(), opening.Content.Values.end(),
                     [](auto const& value) { return value && *value == 0; }))
        return std::nullopt;
    for (auto const& expected : FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion))
    {
        auto found = std::find_if(
            opening.Anchors.begin(), opening.Anchors.end(), [&](auto const& value)
            { return value.Source.Entry == expected.Source.Entry && value.Source.Spawn == expected.Source.Spawn; });
        if (found != opening.Anchors.end() && found->Alive)
            return found->Targetable
                       ? std::optional{PveOpeningPullCandidate{actor, found->Source, found->Guid, PveUkEntryGuardGoal}}
                       : std::nullopt;
    }
    return std::nullopt;
}

namespace
{
Creature* CurrentTarget(PlayerbotAI& ai, bool fresh)
{
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !player || !map || map->GetId() != 574 || !player->GetGroup() ||
        !player->IsInWorld() || player->IsDuringRemoveFromWorld() || player->IsBeingTeleported() ||
        !player->IsAlive() || player->IsInCombat() || player->GetVictim() || !player->IsStopped() ||
        !player->IsStandState() || player->IsInFlight() || player->IsFlying() || player->isSwimming() ||
        player->GetTransport() || player->GetVehicle() || player->GetCharmerGUID() || player->IsCrowdControlled() ||
        player->IsNonMeleeSpellCast(false) || player->GetTradeData() || ai.GetMaster())
        return nullptr;
    SupportExecutionPolicy::Refresh(ai);
    if (!IsPveRunWaiting(ai))
        return nullptr;
    auto now = MonotonicNow();
    auto actor = CapturePveActor(player, &ai);
    auto& store = PveRunMapStore::Instance();
    auto frame = store.Read(player->GetGroup()->GetGUID().GetRawValue(), map->GetId(), map->GetInstanceId(), now);
    if (!frame)
        return nullptr;
    auto tank = std::find_if(frame->Members.begin(), frame->Members.end(),
                             [&](auto const& member) { return member.Actor.Ticket.Actor == actor; });
    if (tank == frame->Members.end() || tank->Role != Role::Tank)
        return nullptr;
    auto report = store.ReadReadiness(frame->Control, now);
    // Common trigger path stops at the current cached negative decision. Full native recapture is
    // required immediately before a real dispatch; a stored Ready never bypasses its native owners.
    if (!report || report->State != Readiness::Ready)
        return nullptr;
    if (fresh)
        report = ObservePveRunMapReadiness(*map, *frame, now);
    now = MonotonicNow();
    auto candidate = report ? SelectPveOpeningPullCandidate(*frame, *report, actor, now) : std::nullopt;
    if (!candidate)
        return nullptr;
    auto party = EncounterHelpers::ObserveCurrentMapParty(player, 5);
    if (!party || party->size() != 5 ||
        std::any_of(party->begin(), party->end(),
                    [](auto* member)
                    {
                        return !member->IsAlive() || member->IsInCombat() || !member->IsStopped() ||
                               !member->IsStandState() || member->IsNonMeleeSpellCast(false) || member->GetTradeData();
                    }))
        return nullptr;
    auto* target = map->GetCreature(ObjectGuid(candidate->Target));
    if (!target || target->GetEntry() != candidate->Source.Entry || target->GetSpawnId() != candidate->Source.Spawn ||
        !target->IsInWorld() || target->FindMap() != map || !target->InSamePhase(player) || !target->IsAlive() ||
        target->IsInCombat() || target->IsControlledByPlayer() || target->GetOwnerGUID() || target->GetCharmerGUID() ||
        target->GetVehicle() || target->GetTransport() || target->IsEvadingAttacks() || target->IsCrowdControlled() ||
        target->HasBreakableByDamageCrowdControlAura() || !target->isTargetableForAttack(true, player) ||
        !player->IsValidAttackTarget(target) || !player->IsWithinMeleeRange(target) ||
        !player->IsWithinLOSInMap(target) || WaitForAttackStrategy::ShouldWait(&ai))
        return nullptr;
    return target;
}
}  // namespace

bool HasPveOpeningPullTask(PlayerbotAI& ai) { return HasPveOpeningContactTask(ai) || CurrentTarget(ai, false); }
Unit* PveOpeningPullAction::GetTarget() { return CurrentTarget(*botAI, false); }

bool PveOpeningPullAction::Execute(Event)
{
    if (HasPveOpeningContactTask(*botAI))
        return ExecutePveOpeningContact(*botAI);
    auto* target = CurrentTarget(*botAI, true);
    // Contact movement has its separate owned source above. This branch is only the ordinary
    // native melee start in current melee range. No chase/relocation, damage,
    // combat/threat grant, aura, equipment, resource or encounter-state assignment is supplied here.
    return target && Attack(target) && bot->GetVictim() == target;
}
}  // namespace PlayerbotPve

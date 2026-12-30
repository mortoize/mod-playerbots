/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_THREAT_SUPPORT_H
#define PLAYERBOTS_AUTOMATIC_THREAT_SUPPORT_H

#include <map>
#include <span>

#include "GroupSupportModel.h"
#include "OnyPhase.h"
#include "SupportCasterRotation.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

bool IsCurrentThreatOpener(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster);
bool ThreatOpenerAvailable(Player& actor, Player& tank, AbilityFamily family);

// Occurrence memory contains values only. A changed plan never turns an uncertain cast into a fresh opportunity.
class ThreatOpenerAssignments
{
public:
    static constexpr Milliseconds OpenerWindow = 5000;
    static constexpr std::size_t MaximumAssignments = 50;

    bool Begin(GroupContextKey const& context, bool inCombat, Milliseconds now, OnyxiaHelpers::Observation onyxia = {})
    {
        if (!context.IsValid() || !now || now < _lastUpdate)
            return false;
        _lastUpdate = now;
        bool const sameOwner = _context.GroupGuid == context.GroupGuid && _context.MapId == context.MapId &&
                               _context.InstanceId == context.InstanceId &&
                               _context.MapIncarnation == context.MapIncarnation;
        if (!sameOwner)
        {
            _misdirection = {};
            _tricks = {};
        }
        bool const samePull = sameOwner && _context.PullEpoch == context.PullEpoch;
        if (!inCombat || !samePull)
        {
            _assignments.clear();
            _landing = {};
            _startedAt = inCombat ? now : 0;
        }
        else if (!_startedAt)
            _startedAt = now;
        if (inCombat && context.MapId == 249 && context.InstanceId && _landing.Observe(onyxia))
        {
            // boss_onyxia.cpp resets threat twice. Reopen once at resumed ground aggression
            // only. Keep the rotation, reservation ledger, cooldown checks and real tank gate.
            _assignments.clear();
            _startedAt = now;
        }
        _context = context;
        return inCombat && now >= _startedAt && now - _startedAt < OpenerWindow;
    }

    std::uint64_t LandingBoss() const { return _landing.RecipientBoss(); }

    SupportCasterRotation const& Rotation(AbilityFamily family) const
    {
        return family == AbilityFamily::Misdirection ? _misdirection : _tricks;
    }

    void Reconcile(std::span<SupportTask const> tasks)
    {
        for (auto const& task : tasks)
        {
            if (!task.OpenerEnemyGuid || task.State != TaskState::Expired || !FailedBeforeSupportCast(task))
                continue;

            auto found = _assignments.find({task.Family, task.TargetGuid});
            if (found != _assignments.end() && found->second == task.Token)
                _assignments.erase(found);
        }
    }

    bool MayAssign(AbilityFamily family, std::uint64_t target) const
    {
        return _startedAt && _lastUpdate >= _startedAt && _lastUpdate - _startedAt < OpenerWindow && target &&
               IsThreatFamily(family) && _assignments.size() < MaximumAssignments &&
               !_assignments.contains({family, target});
    }

    bool Record(AbilityFamily family, std::uint64_t target, TaskToken const& token)
    {
        if (!MayAssign(family, target) || !token.IsValid() || token.Context != _context)
            return false;
        _assignments.emplace(std::pair{family, target}, token);
        auto& rotation = family == AbilityFamily::Misdirection ? _misdirection : _tricks;
        rotation.Record(token.Actor.Guid);
        return true;
    }

private:
    static bool IsThreatFamily(AbilityFamily family)
    {
        return family == AbilityFamily::Misdirection || family == AbilityFamily::TricksOfTheTrade;
    }
    OnyxiaHelpers::LandingWindow _landing;
    SupportCasterRotation _misdirection;
    SupportCasterRotation _tricks;
    GroupContextKey _context;
    Milliseconds _startedAt = 0;
    Milliseconds _lastUpdate = 0;
    std::map<std::pair<AbilityFamily, std::uint64_t>, TaskToken> _assignments;
};

class AutomaticThreatSupportPlanner
{
public:
    // Called after local bots bind the current map-owned group context. No human action is issued.
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                Milliseconds now);

private:
    ThreatOpenerAssignments _assignments;
};
}  // namespace PlayerbotPve

#endif

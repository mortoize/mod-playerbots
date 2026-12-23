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

class Player;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

// Occurrence memory contains values only. A changed plan never turns an uncertain cast into a fresh opportunity.
class ThreatOpenerAssignments
{
public:
    static constexpr Milliseconds OpenerWindow = 5000;
    static constexpr std::size_t MaximumAssignments = 50;

    bool Begin(GroupContextKey const& context, bool inCombat, Milliseconds now)
    {
        if (!context.IsValid() || !now || now < _lastUpdate)
            return false;
        _lastUpdate = now;
        bool samePull = _context.GroupGuid == context.GroupGuid && _context.MapId == context.MapId &&
                        _context.InstanceId == context.InstanceId &&
                        _context.MapIncarnation == context.MapIncarnation && _context.PullEpoch == context.PullEpoch;
        if (!inCombat || !samePull)
        {
            _assignments.clear();
            _startedAt = inCombat ? now : 0;
        }
        else if (!_startedAt)
            _startedAt = now;
        _context = context;
        return inCombat && now >= _startedAt && now - _startedAt < OpenerWindow;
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
        return _assignments.emplace(std::pair{family, target}, token).second;
    }

private:
    static bool IsThreatFamily(AbilityFamily family)
    {
        return family == AbilityFamily::Misdirection || family == AbilityFamily::TricksOfTheTrade;
    }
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

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_DEFENSIVE_SUPPORT_H
#define PLAYERBOTS_AUTOMATIC_DEFENSIVE_SUPPORT_H

#include <span>

#include "EncounterCastSignals.h"

class Player;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

class EncounterSupportAssignments
{
public:
    bool Begin(GroupContextKey const& context, Milliseconds now);
    bool MayAssign(EncounterCastSignal const& signal) const;
    bool Record(EncounterCastSignal const& signal, TaskToken const& token);

private:
    struct Assignment
    {
        SupportTrigger Trigger;
        Milliseconds ExpiresAt;
        TaskToken Token;
    };
    GroupContextKey _context;
    Milliseconds _now = 0;
    std::map<std::uint64_t, Assignment> _assignments;
};

class AutomaticDefensiveSupportPlanner
{
public:
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                std::span<EncounterCastSignal const> signals, Milliseconds now);

private:
    EncounterSupportAssignments _assignments;
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_DEFENSIVE_SUPPORT_H
#define PLAYERBOTS_AUTOMATIC_DEFENSIVE_SUPPORT_H

#include <span>

#include "EncounterCastSignals.h"
#include "SupportCasterRotation.h"

class Player;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

bool PartySacrificeStillNeeded(Player& caster, SupportTask const& task, SupportReservations& ledger, Milliseconds now);
bool ReceivesDivineGuardian(Player& player, GroupRosterSnapshot const& roster);
bool NeedsDivineGuardian(Player& caster, std::span<std::uint64_t const> recipients, GroupRosterSnapshot const& roster,
                         Milliseconds remaining);

bool RefreshDivineGuardian(Player& caster, SupportTask const& task, GroupRosterSnapshot const& roster,
                           SupportReservations& ledger, Milliseconds now);

class EncounterSupportAssignments
{
public:
    bool Begin(GroupContextKey const& context, Milliseconds now);
    void Reconcile(EncounterCastSignal const& signal, SupportReservations const& reservations);
    SupportCasterRotation const& Rotation() const { return _rotation; }
    bool MayAssign(EncounterCastSignal const& signal) const;
    bool Record(EncounterCastSignal const& signal, TaskToken const& token);

private:
    struct Assignment
    {
        SupportTrigger Trigger;
        Milliseconds ExpiresAt;
        TaskToken Token;
    };
    SupportCasterRotation _rotation;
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

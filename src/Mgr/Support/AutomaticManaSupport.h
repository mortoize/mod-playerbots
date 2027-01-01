/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_MANA_SUPPORT_H
#define PLAYERBOTS_AUTOMATIC_MANA_SUPPORT_H

#include <array>
#include <optional>
#include <span>

#include "GroupSupportModel.h"
#include "SupportCasterRotation.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

struct ManaDemandMember
{
    std::uint64_t Guid = 0;
    std::uint32_t Current = 0;
    std::uint32_t Maximum = 0;
    bool Healer = false;
};

struct ManaDemand
{
    bool Known = false;
    bool Pressure = false;
    bool Recovered = false;
};

ManaDemand EvaluateManaDemand(std::span<ManaDemandMember const> members, std::uint32_t threshold,
                              std::uint32_t recoveryThreshold);

inline bool SameManaPull(GroupContextKey const& left, GroupContextKey const& right)
{
    return left.GroupGuid == right.GroupGuid && left.MapId == right.MapId && left.InstanceId == right.InstanceId &&
           left.MapIncarnation == right.MapIncarnation && left.PullEpoch == right.PullEpoch;
}

bool IsAssignedManaHealer(Player& player, GroupRosterSnapshot const& roster);
// Unknown coverage must block overlapping automatic support; bool wrapper proves only positive coverage.
std::optional<bool> ObserveExistingManaTideCoverage(Player& owner, Player& recipient);
bool HasExistingManaTide(Player& owner, Player& recipient);
bool OverlapsActiveTide(Player& caster, GroupRosterSnapshot const& roster);
bool CanReceiveManaTide(Player& caster, Player& recipient, GroupRosterSnapshot const& roster);
PlayerbotAI* FindAutomaticManaCaster(Player& player, GroupRosterSnapshot const& roster,
                                     SupportReservations& reservations);

// Re-arm after recovery or a reconciled source. Unknown outcomes cannot start a second shaman.
class ManaPressureEpisodes
{
public:
    bool Begin(GroupContextKey const& context, bool inCombat, Milliseconds now);
    bool Observe(std::uint8_t subgroup, ManaDemand demand);
    bool Record(std::uint8_t subgroup, TaskToken const& token);
    bool RecordExistingTotem(std::uint8_t subgroup, std::uint64_t sourceGuid);
    std::optional<TaskToken> AssignedTask(std::uint8_t subgroup) const;
    std::uint64_t ExistingTotemGuid(std::uint8_t subgroup) const;
    SupportCasterRotation Rotation(std::uint8_t subgroup) const;
    bool ReconcileAssignment(std::uint8_t subgroup, SupportTask const* observed, Milliseconds now);
    bool ReconcileExistingTotem(std::uint8_t subgroup, std::uint64_t sourceGuid, bool active);
    bool CanRetryAfterTotem(std::uint8_t subgroup, SupportTask const& task) const;
    bool ReopenUncoveredPressure(std::uint8_t subgroup, std::uint64_t sourceGuid)
    {
        // Only a passive coverage marker may yield. Never release an assigned caster's pending pulse receipts.
        if (!sourceGuid || ExistingTotemGuid(subgroup) != sourceGuid || !_inCombat || _episodes[subgroup].Assignment ||
            !_episodes[subgroup].Pressure)
            return false;

        _episodes[subgroup].TotemGuid = 0;
        _episodes[subgroup].Consumed = false;
        return true;
    }

private:
    struct Episode
    {
        bool Pressure = false;
        bool Consumed = false;
        std::optional<TaskToken> Assignment;
        std::uint64_t TotemGuid = 0;
        std::optional<TaskToken> UnspentAssignment;
        bool PassiveTideEnded = false;
    };
    GroupContextKey _context;
    Milliseconds _now = 0;
    bool _inCombat = false;
    std::array<Episode, 8> _episodes{};
    std::array<SupportCasterRotation, 8> _rotations{};
    bool Consume(std::uint8_t subgroup);
};

// Only the healer-pressure planner supplies its one target as the sole recipient.
inline bool IsDemandInnervate(SupportTask const& task)
{
    return task.Family == AbilityFamily::Innervate && !task.AssignmentAuthority && !task.Trigger.Authority &&
           task.TargetGuid && task.TargetSessionEpoch && task.Recipients.size() == 1 &&
           task.Recipients.front() == task.TargetGuid;
}

inline bool UnspentDemandInnervate(SupportTask const& task)
{
    return IsDemandInnervate(task) && task.Trigger.IsCurrent() && !task.PreparedIncarnation && !task.PreparedAt &&
           !task.CastIncarnation && !task.CastAt && !task.NativeSourceGuid && !task.NativeSourceEndedAt &&
           !task.ObservedEvidence && task.Effects.empty() && task.ObservedRecipients.empty() &&
           task.ManaObservations.empty();
}

// Match the automatic demand order in SupportExecutionPolicy::CheckNativeContext.
// A real summon or even a pending native preparation still owns its water slot and cooldown.
inline bool UnspentDemandTide(SupportTask const& task)
{
    return task.Family == AbilityFamily::ManaTide && !task.AssignmentAuthority && !task.Recipients.empty() &&
           !task.Trigger.Authority && task.Trigger.IsCurrent() && task.TargetGuid == task.Token.Actor.Guid &&
           task.TargetSessionEpoch == task.Token.Actor.SessionEpoch && !task.PreparedIncarnation && !task.PreparedAt &&
           !task.CastIncarnation && !task.CastAt && !task.NativeSourceGuid && !task.NativeSourceEndedAt &&
           !task.ObservedEvidence && task.Effects.empty() && task.ObservedRecipients.empty() &&
           task.ManaObservations.empty();
}

bool BlocksManaTideReplacement(SupportTask const& task, Milliseconds now);
bool HasConflictingTideOrder(Player& bot, GroupRosterSnapshot const& roster, std::span<SupportTask const> tasks,
                             Milliseconds now, TaskToken const* own = nullptr);

class AutomaticManaSupportPlanner
{
public:
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& reservations,
                Milliseconds now);

private:
    ManaPressureEpisodes _episodes;
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <set>

#include "AutomaticManaSupport.h"

namespace PlayerbotPve
{
ManaDemand EvaluateManaDemand(std::span<ManaDemandMember const> members, std::uint32_t threshold,
                              std::uint32_t recoveryThreshold)
{
    if (members.size() > 5 || !threshold || threshold >= recoveryThreshold || recoveryThreshold > 100)
        return {};
    ManaDemand result{true, false, true};
    bool healerSeen = false;
    std::set<std::uint64_t> seen;
    for (auto const& member : members)
    {
        if (!member.Guid || !member.Maximum || member.Current > member.Maximum || !seen.insert(member.Guid).second)
            return {};
        auto current = static_cast<std::uint64_t>(member.Current) * 100;
        if (member.Healer)
        {
            healerSeen = true;
            result.Pressure |= current <= static_cast<std::uint64_t>(member.Maximum) * threshold;
            result.Recovered &= current >= static_cast<std::uint64_t>(member.Maximum) * recoveryThreshold;
        }
    }
    result.Recovered &= healerSeen;
    return result;
}

bool ManaPressureEpisodes::Begin(GroupContextKey const& context, bool inCombat, Milliseconds now)
{
    if (!context.IsValid() || !now || now < _now)
        return false;
    if (!SameManaPull(_context, context) || !inCombat)
    {
        _episodes = {};
        _rotations = {};
    }
    _context = context;
    _now = now;
    _inCombat = inCombat;
    return inCombat;
}

bool ManaPressureEpisodes::Observe(std::uint8_t subgroup, ManaDemand demand)
{
    if (!_inCombat || subgroup >= _episodes.size())
        return false;
    auto& episode = _episodes[subgroup];
    episode.Pressure = false;
    if (!demand.Known || (demand.Pressure && demand.Recovered))
        return false;
    if (demand.Recovered)
        episode = {};
    episode.Pressure = demand.Pressure;
    return episode.Pressure && !episode.Consumed;
}

bool ManaPressureEpisodes::Record(std::uint8_t subgroup, TaskToken const& token)
{
    if (!token.IsValid() || token.Context != _context || !Consume(subgroup))
        return false;

    _episodes[subgroup].Assignment = token;
    _rotations[subgroup].Record(token.Actor.Guid);
    return true;
}

bool ManaPressureEpisodes::RecordExistingTotem(std::uint8_t subgroup, std::uint64_t sourceGuid)
{
    if (!sourceGuid || !Consume(subgroup))
        return false;

    _episodes[subgroup].TotemGuid = sourceGuid;
    return true;
}

bool ManaPressureEpisodes::Consume(std::uint8_t subgroup)
{
    if (!_inCombat || subgroup >= _episodes.size() || !_episodes[subgroup].Pressure || _episodes[subgroup].Consumed)
        return false;

    _episodes[subgroup].Consumed = true;
    return true;
}

std::optional<TaskToken> ManaPressureEpisodes::AssignedTask(std::uint8_t subgroup) const
{
    return subgroup < _episodes.size() ? _episodes[subgroup].Assignment : std::nullopt;
}

std::uint64_t ManaPressureEpisodes::ExistingTotemGuid(std::uint8_t subgroup) const
{
    return subgroup < _episodes.size() ? _episodes[subgroup].TotemGuid : 0;
}

SupportCasterRotation ManaPressureEpisodes::Rotation(std::uint8_t subgroup) const
{
    return subgroup < _rotations.size() ? _rotations[subgroup] : SupportCasterRotation{};
}

namespace
{
bool TideSourceEnded(SupportTask const& task, Milliseconds now)
{
    return task.CastIncarnation && task.NativeSourceGuid && task.NativeSourceEndedAt &&
           task.NativeSourceEndedAt >= task.CastAt && task.NativeSourceEndedAt <= now;
}
}  // namespace

bool BlocksManaTideReplacement(SupportTask const& task, Milliseconds now)
{
    return task.Family == AbilityFamily::ManaTide && now < task.EffectWindow.End && !FailedBeforeSupportCast(task) &&
           !TideSourceEnded(task, now);
}

bool ManaPressureEpisodes::ReconcileAssignment(std::uint8_t subgroup, SupportTask const* observed, Milliseconds now)
{
    if (!_inCombat || subgroup >= _episodes.size() || !_episodes[subgroup].Assignment || !observed ||
        observed->Token != *_episodes[subgroup].Assignment || !SameManaPull(observed->Token.Context, _context))
        return false;

    bool finished = observed->State == TaskState::Completed && observed->Outcome == TaskOutcome::Success &&
                    observed->CastIncarnation && observed->EffectWindow.IsValid() && now >= observed->EffectWindow.End;
    if (!FailedBeforeSupportCast(*observed) && !finished && !TideSourceEnded(*observed, now))
        return false;

    auto& episode = _episodes[subgroup];
    episode.Consumed = false;
    episode.Assignment.reset();
    return true;
}

bool ManaPressureEpisodes::ReconcileExistingTotem(std::uint8_t subgroup, std::uint64_t sourceGuid, bool active)
{
    if (!_inCombat || subgroup >= _episodes.size() || !sourceGuid || _episodes[subgroup].TotemGuid != sourceGuid ||
        active)
        return false;

    _episodes[subgroup].TotemGuid = 0;
    _episodes[subgroup].Consumed = false;
    return true;
}

}  // namespace PlayerbotPve

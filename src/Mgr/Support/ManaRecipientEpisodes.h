/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_MANA_RECIPIENT_EPISODES_H
#define PLAYERBOTS_MANA_RECIPIENT_EPISODES_H

#include <map>
#include <optional>
#include <set>
#include <vector>

#include "AutomaticManaSupport.h"

namespace PlayerbotPve
{
std::optional<std::vector<std::uint64_t>> OrderManaRecipients(std::span<ManaDemandMember const> members);

class ManaRecipientEpisodes
{
public:
    static constexpr std::size_t MaximumRecipients = 25;
    static constexpr std::size_t MaximumSources = 256;

    bool Begin(GroupContextKey const& context, bool inCombat, Milliseconds now)
    {
        if (!context.IsValid() || !now || now < _now)
        {
            _inCombat = false;
            return false;
        }

        if (!SameManaPull(_context, context) || !inCombat)
            _recipients.clear();

        _context = context;
        _now = now;
        _inCombat = inCombat;
        return inCombat;
    }

    bool Observe(std::uint64_t guid, std::uint64_t session, ManaDemand demand)
    {
        if (!_inCombat || !guid || !session)
            return false;

        auto found = _recipients.find(guid);
        if (found == _recipients.end())
        {
            if (_recipients.size() >= MaximumRecipients)
                return false;

            found = _recipients.emplace(guid, Recipient{session, false, false, 0, {}, {}}).first;
        }
        auto& recipient = found->second;
        recipient.Pressure = false;
        if (recipient.Session != session)
        {
            recipient.Session = session;
            recipient.UnknownClaim = true;
            recipient.NativeSource = 0;
        }
        if (!demand.Known || (demand.Pressure && demand.Recovered))
            return false;

        if (demand.Recovered)
        {
            recipient.UnknownClaim = false;
            recipient.NativeSource = 0;
            recipient.ActiveSources.clear();
        }

        recipient.Pressure = demand.Pressure;
        return MayAssign(guid, session);
    }

    bool MayAssign(std::uint64_t guid, std::uint64_t session) const
    {
        auto found = _recipients.find(guid);
        return _inCombat && session && found != _recipients.end() && found->second.Session == session &&
               found->second.Pressure && !found->second.UnknownClaim && !found->second.NativeSource &&
               found->second.ActiveSources.empty();
    }

    bool ObserveExistingSource(std::uint64_t guid, std::uint64_t session, std::uint64_t source)
    {
        auto found = _recipients.find(guid);
        if (!_inCombat || !session || found == _recipients.end() || found->second.Session != session)
            return false;

        found->second.NativeSource = source;
        return true;
    }

    bool RecordTask(std::uint64_t guid, std::uint64_t session, TaskToken const& token)
    {
        auto found = _recipients.find(guid);
        if (!_inCombat || !token.IsValid() || !SameManaPull(token.Context, _context) || found == _recipients.end() ||
            !session || found->second.Session != session || found->second.Sources.contains(token.Id))
            return false;

        auto& recipient = found->second;
        if (recipient.Sources.size() >= MaximumSources)
        {
            recipient.UnknownClaim = true;
            return false;
        }
        recipient.Sources.insert(token.Id);
        bool available = MayAssign(guid, session);
        if (recipient.Pressure)
            recipient.ActiveSources.insert(token.Id);

        return available;
    }

    bool RejectUnstarted(std::uint64_t guid, std::uint64_t session, SupportTask const& task)
    {
        auto found = _recipients.find(guid);
        if (!_inCombat || !task.Token.IsValid() || !SameManaPull(task.Token.Context, _context) ||
            !IsTerminal(task.State) || task.CastIncarnation || task.PreparedIncarnation || found == _recipients.end() ||
            !session || found->second.Session != session)
            return false;

        return found->second.ActiveSources.erase(task.Token.Id) != 0;
    }

    bool ReleaseFinished(std::uint64_t guid, std::uint64_t session, SupportTask const& task, Milliseconds now)
    {
        auto found = _recipients.find(guid);
        if (!_inCombat || !task.Token.IsValid() || !SameManaPull(task.Token.Context, _context) ||
            !task.CastIncarnation || found == _recipients.end() || !session || found->second.Session != session)
            return false;

        bool finished = task.State == TaskState::Completed && task.Outcome == TaskOutcome::Success &&
                        task.EffectWindow.IsValid() && now >= task.EffectWindow.End;
        bool sourceEnded = task.NativeSourceGuid && task.NativeSourceEndedAt &&
                           task.NativeSourceEndedAt >= task.CastAt && task.NativeSourceEndedAt <= now;
        if (!finished && !sourceEnded)
            return false;

        return found->second.ActiveSources.erase(task.Token.Id) != 0;
    }

private:
    struct Recipient
    {
        std::uint64_t Session;
        bool Pressure;
        bool UnknownClaim;
        std::uint64_t NativeSource;
        std::set<std::uint64_t> Sources;
        std::set<std::uint64_t> ActiveSources;
    };
    GroupContextKey _context;
    Milliseconds _now = 0;
    bool _inCombat = false;
    std::map<std::uint64_t, Recipient> _recipients;
};
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ENCOUNTER_CAST_SIGNALS_H
#define PLAYERBOTS_ENCOUNTER_CAST_SIGNALS_H

#include <limits>
#include <map>

#include "GroupSupportModel.h"

namespace PlayerbotPve
{
struct EncounterSignalContext
{
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint64_t Incarnation = 0;
    bool operator==(EncounterSignalContext const&) const = default;
};

struct NativeEnemyCastKey
{
    std::uint64_t MapIncarnation = 0;
    std::uint64_t SourceGuid = 0;
    std::uint32_t Spell = 0;
    std::uint8_t Lane = 0;
    // Opaque identity of a currently live native cast; never dereferenced or published as gameplay data.
    std::uintptr_t Cookie = 0;
    bool operator==(NativeEnemyCastKey const&) const = default;
};

struct EncounterCastSignal
{
    EncounterSignalContext Context;
    std::uint32_t SourceEntry = 0;
    std::uint32_t CanonicalSpell = 0;
    std::uint32_t NativeSpell = 0;
    std::uint32_t PhaseMask = 0;
    Milliseconds PreparedAt = 0;
    Milliseconds ImpactAt = 0;
    Milliseconds ExpiresAt = 0;
    SupportTrigger Trigger;
    bool Executed = false;
};

// One map owner. Entries retain values and revocable witnesses, never live units or cast pointers.
class EncounterCastSignals
{
public:
    static constexpr std::size_t MaximumSignals = 128;
    static constexpr Milliseconds MaximumLifetime = 30000;

    ~EncounterCastSignals() { Clear(); }
    EncounterCastSignals() = default;
    EncounterCastSignals(EncounterCastSignals const&) = delete;
    EncounterCastSignals& operator=(EncounterCastSignals const&) = delete;

    void SetContext(EncounterSignalContext context)
    {
        if (_context == context)
            return;
        Clear();
        _context = context;
    }

    std::optional<EncounterCastSignal> Prepare(NativeEnemyCastKey const& key, EncounterCastSignal observed)
    {
        if (!_context.Incarnation || observed.Context != _context || key.MapIncarnation != _context.Incarnation ||
            !key.SourceGuid || !key.Spell || !key.Cookie || key.Lane > 3 || observed.NativeSpell != key.Spell ||
            !observed.SourceEntry || !observed.CanonicalSpell || !observed.PhaseMask || !observed.PreparedAt ||
            observed.ImpactAt <= observed.PreparedAt || observed.ExpiresAt <= observed.ImpactAt ||
            observed.ExpiresAt - observed.PreparedAt > MaximumLifetime ||
            _next == std::numeric_limits<std::uint64_t>::max())
            return std::nullopt;
        Expire(observed.PreparedAt);
        auto lane = std::pair{key.SourceGuid, key.Lane};
        auto pending = _preparing.find(lane);
        if (pending != _preparing.end())
        {
            auto prior = _signals.find(pending->second);
            if (prior != _signals.end() && prior->second->Key == key &&
                prior->second->Signal.SourceEntry == observed.SourceEntry &&
                prior->second->Signal.CanonicalSpell == observed.CanonicalSpell &&
                prior->second->Signal.PhaseMask == observed.PhaseMask &&
                observed.PreparedAt < prior->second->Signal.ImpactAt)
                return prior->second->Signal;
            if (prior != _signals.end())
                Erase(prior->first);
            else
                _preparing.erase(pending);
        }
        if (_signals.size() >= MaximumSignals)
            return std::nullopt;
        auto id = _next++;
        auto entry = std::make_unique<Entry>();
        entry->Key = key;
        observed.Trigger = {key.SourceGuid, id, entry->Authority.Capture(), entry->ExecutedAt};
        observed.Executed = false;
        entry->Signal = std::move(observed);
        auto result = entry->Signal;
        _signals.emplace(id, std::move(entry));
        try
        {
            _preparing.emplace(lane, id);
        }
        catch (...)
        {
            _signals.erase(id);
            throw;
        }
        return result;
    }

    bool Executed(NativeEnemyCastKey const& key, Milliseconds now)
    {
        Expire(now);
        auto* entry = Preparing(key);
        if (!entry || !now || now < entry->Signal.PreparedAt)
            return false;
        entry->ExecutedAt->store(now, std::memory_order_release);
        entry->Signal.Executed = true;
        _preparing.erase({key.SourceGuid, key.Lane});
        return true;
    }

    bool Cancelled(NativeEnemyCastKey const& key)
    {
        auto* entry = Preparing(key);
        if (!entry)
            return false;
        Erase(entry->Signal.Trigger.Occurrence);
        return true;
    }

    void RevokeSource(std::uint64_t source)
    {
        for (auto it = _signals.begin(); it != _signals.end();)
        {
            auto current = it++;
            if (current->second->Key.SourceGuid == source)
                Erase(current->first);
        }
    }

    void Expire(Milliseconds now)
    {
        for (auto it = _signals.begin(); it != _signals.end();)
        {
            auto current = it++;
            if (now >= current->second->Signal.ExpiresAt)
                Erase(current->first);
        }
    }

    std::vector<EncounterCastSignal> Snapshot(Milliseconds now) const
    {
        std::vector<EncounterCastSignal> result;
        for (auto const& [id, entry] : _signals)
            if (entry->Signal.PreparedAt <= now && now < entry->Signal.ExpiresAt && entry->Signal.Trigger.IsCurrent())
                result.push_back(entry->Signal);
        return result;
    }

    void Clear()
    {
        _signals.clear();
        _preparing.clear();
    }

private:
    struct Entry
    {
        NativeEnemyCastKey Key;
        EncounterCastSignal Signal;
        PveAuthoritySource Authority;
        std::shared_ptr<std::atomic<std::uint64_t>> ExecutedAt = std::make_shared<std::atomic<std::uint64_t>>(0);
    };

    Entry* Preparing(NativeEnemyCastKey const& key)
    {
        if (key.MapIncarnation != _context.Incarnation)
            return nullptr;
        auto lane = _preparing.find({key.SourceGuid, key.Lane});
        if (lane == _preparing.end())
            return nullptr;
        auto found = _signals.find(lane->second);
        return found != _signals.end() && found->second->Key == key ? found->second.get() : nullptr;
    }

    void Erase(std::uint64_t id)
    {
        auto found = _signals.find(id);
        if (found == _signals.end())
            return;
        auto lane = _preparing.find({found->second->Key.SourceGuid, found->second->Key.Lane});
        if (lane != _preparing.end() && lane->second == id)
            _preparing.erase(lane);
        _signals.erase(found);
    }

    EncounterSignalContext _context;
    std::uint64_t _next = 1;
    std::map<std::uint64_t, std::unique_ptr<Entry>> _signals;
    std::map<std::pair<std::uint64_t, std::uint8_t>, std::uint64_t> _preparing;
};
}  // namespace PlayerbotPve

#endif

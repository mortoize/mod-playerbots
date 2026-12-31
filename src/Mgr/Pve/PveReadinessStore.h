/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_READINESS_STORE_H
#define PLAYERBOTS_PVE_READINESS_STORE_H

#include <array>
#include <atomic>
#include <limits>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>

#include "PveAuthority.h"
#include "PveCombatStatistics.h"
#include "PveContent.h"
#include "PveReadiness.h"
#include "SupportCapability.h"
#include "SupportDirectHealStage.h"
#include "SupportEffectBaseRange.h"
#include "SupportSpellScalingInput.h"

namespace PlayerbotPve
{
struct PveActorIdentity
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t AiEpoch = 0;
    bool Human = false;

    bool IsValid() const { return Guid && SessionEpoch && (Human ? !AiEpoch : AiEpoch != 0); }
    bool operator==(PveActorIdentity const&) const = default;
};

struct PveReadinessQuery
{
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::vector<std::uint32_t> Spells;
    std::vector<std::uint32_t> Items;

    bool IsValid() const
    {
        auto valid = [](auto const& values)
        {
            return std::all_of(values.begin(), values.end(), [](auto value) { return value != 0; }) &&
                   std::is_sorted(values.begin(), values.end()) &&
                   std::adjacent_find(values.begin(), values.end()) == values.end();
        };
        return ProfileId && ProfileVersion && Spells.size() <= 64 && Items.size() <= 32 && valid(Spells) &&
               valid(Items);
    }
    bool operator==(PveReadinessQuery const&) const = default;
};

struct PveReadinessTicket
{
    PveActorIdentity Actor;
    PveReadinessQuery Query;
    std::uint64_t Generation = 0;
    std::uint64_t Sequence = 0;
    Milliseconds SampledAt = 0;
};

struct PveEquipmentFact
{
    std::uint64_t Guid = 0;
    std::uint32_t Entry = 0;
    std::uint32_t ItemLevel = 0;
    std::uint32_t InventoryType = 0;
    std::uint32_t Class = 0;
    std::uint32_t Subclass = 0;
    std::uint32_t Durability = 0;
    std::uint32_t MaximumDurability = 0;
    std::array<std::uint32_t, 12> Enchantments{};
    // Native InventoryResult value: absent means no trustworthy own equipped-item observation.
    std::optional<std::uint32_t> NativeUseError;
    bool TemplateKnown = false;
};

struct PveTalentFact
{
    std::uint32_t Talent = 0;
    std::uint32_t Spell = 0;
    std::uint32_t Tab = 0;
    std::uint8_t Points = 0;
};

struct PveSpellFact
{
    AbilityFamily Family = AbilityFamily::Unknown;
    std::uint32_t RequestedSpell = 0;
    std::uint32_t LearnedSpell = 0;
    Readiness Knowledge = Readiness::Unknown;
    std::optional<std::uint32_t> CooldownRemaining;
    std::optional<std::uint32_t> CastTime;
    Readiness Reagents = Readiness::Unknown;
    Readiness Equipment = Readiness::Unknown;
    Readiness Tools = Readiness::Unknown;
    std::optional<SupportPowerBudget> Power;
    Readiness Form = Readiness::Unknown;
    // Per-cast current cost with reductions ignored; no future stack/channel/regen guarantee.
    std::optional<SupportPowerBudget> PowerWithoutDiscounts;
    // Copied conservative occupancy/GCD/channel timing and generic native periodic drain.
    // These are independent inputs, not a sustained performance or complete channel budget.
    std::optional<SupportSpellBudget> Timing;
    std::optional<SupportAuraPowerRate> AuraPowerRate;
    // Current native base ranges only; not final output, rotation, capacity or pull authority.
    std::array<std::optional<SupportEffectBaseRange>, 3> Effects{};
    // Rank-correct raw coefficient metadata; no class/target modifier or final output claim.
    std::optional<SupportSpellScalingInput> Scaling;
    // Current self recipient only; cannot replace another target or future/final healing/HPS.
    std::optional<float> SelfDirectHealingPercentDone;
    std::optional<float> SelfPeriodicHealingPercentDone;
    // Current self done-heal stage, not final/effective healing or another recipient/HPS.
    std::array<std::optional<SupportDirectHealStageRange>, 3> SelfDirectHealStage{};
    std::array<std::optional<SupportDirectHealStageRange>, 3> SelfDirectHealTakenStage{};
    // Conditional on a crit; no probability, actual cast outcome or effective-HPS claim.
    std::array<std::optional<SupportDirectHealStageRange>, 3> SelfIfCriticalHealStage{};
    // Independent of cooldowns: native school locks also block newly learned silence-prevented spells.
    Readiness SchoolAvailability = Readiness::Unknown;
    // Ordinary current owner cast/channel occupancy and this spell's remaining native GCD.
    // Unknown never means a free initial casting slot.
    std::optional<std::uint32_t> CastStartDelay;
};

struct PveReadinessSnapshot
{
    PveReadinessTicket Ticket;
    std::uint64_t GroupGuid = 0;
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint8_t Difficulty = 0;
    std::uint32_t PhaseMask = 0;
    std::uint32_t Level = 0;
    std::uint8_t Class = 0;
    std::uint8_t Race = 0;
    std::uint8_t ActiveSpec = 0;
    std::uint8_t SpecCount = 0;
    std::uint8_t Form = 0;
    std::uint8_t Subgroup = 0;
    std::uint64_t PetGuid = 0;
    std::uint64_t CharmerGuid = 0;
    std::uint64_t VehicleGuid = 0;
    std::uint32_t Health = 0;
    std::uint32_t MaximumHealth = 0;
    std::uint32_t Mana = 0;
    std::uint32_t MaximumMana = 0;
    std::uint32_t Armor = 0;
    std::uint32_t DefenseSkill = 0;
    PveCombatStatistics Combat;
    std::uint32_t FreeTalentPoints = 0;
    std::uint32_t ActiveTalentPoints = 0;
    // Native build classification for formation only; active behavior requires separate observation.
    Role CandidateRole = Role::Unknown;
    std::uint32_t AiRoleMask = 0;
    // Current native combat engine names, copied on the actor map. Role flags alone do not
    // establish behavior; this observation does not grant capacity or organizing authority.
    std::vector<std::string> CombatStrategies;
    Readiness CombatStrategyData = Readiness::Unknown;
    std::uint64_t AiControlEpoch = 0;
    std::uint64_t AiSpatialEpoch = 0;
    std::uint64_t ControllerGuid = 0;
    std::uint64_t ControllerSessionEpoch = 0;
    std::array<std::uint32_t, 6> Glyphs{};
    std::array<PveEquipmentFact, 19> Equipment{};
    std::vector<PveTalentFact> Talents;
    std::vector<PveSpellFact> Spells;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> Items;
    Readiness TalentData = Readiness::Unknown;
    bool Alive = false;
    bool Ghost = false;
    bool InCombat = false;
    bool OnTaxi = false;
    // Current owner-map idle-state observation only. Random-pool membership and world LFG/claims
    // must be checked separately; Ready never establishes gear/capacity or organizing authority.
    Readiness FormationAvailability = Readiness::Unknown;
    bool NativeBlocked = false;
    bool Paused = false;
    PveAuthorityWitness Authority;
    // Logical actor-owner lifetime only; never substitute for Authority/current readiness before an effect.
    PveAuthorityWitness ControlAuthority;
    std::optional<PveContentObservation> Content;
    // Native unpaid mana already committed by the owner; absence is not zero.
    std::optional<std::uint32_t> PendingCastMana;
};

class PveReadinessStore
{
public:
    static constexpr Milliseconds SampleInterval = 1000;
    static constexpr Milliseconds MaximumAge = 1500;
    static constexpr Milliseconds RequestLifetime = 30000;
    static constexpr std::size_t MaximumActors = 4096;

    static PveReadinessStore& Instance()
    {
        static PveReadinessStore store;
        return store;
    }

    bool HasRequests() const { return _count.load(std::memory_order_relaxed) != 0; }

    bool MayObserve(std::uint64_t guid, Milliseconds now) const
    {
        std::shared_lock lock(_mutex);
        auto found = _entries.find(guid);
        return found != _entries.end() && found->second.Generation && now < found->second.ExpiresAt;
    }

    bool VitalStateChanged(PveActorIdentity const& actor, bool alive, bool ghost, bool inCombat) const
    {
        std::shared_lock lock(_mutex);
        auto found = _entries.find(actor.Guid);
        if (found == _entries.end() || found->second.Actor != actor || !found->second.Snapshot)
            return false;
        auto const& snapshot = *found->second.Snapshot;
        return snapshot.Alive != alive || snapshot.Ghost != ghost || snapshot.InCombat != inCombat;
    }

    bool MaySample(std::uint64_t guid, Milliseconds now) const
    {
        if (!HasRequests())
            return false;
        std::shared_lock lock(_mutex);
        auto found = _entries.find(guid);
        return found != _entries.end() && found->second.Generation && now < found->second.ExpiresAt &&
               now >= found->second.NextSample;
    }

    std::uint64_t Request(PveActorIdentity actor, PveReadinessQuery query, Milliseconds now)
    {
        return RequestInternal(actor, std::move(query), now, true);
    }

    // Background discovery may share an identical request, but cannot replace live owner work.
    // A rotating scheduler supplies its absolute deadline. Repeated polls must
    // neither extend the old profile into the next slice nor shorten an owner's
    // identical request. Unbounded callers keep the original request policy.
    std::uint64_t RequestDiscovery(PveActorIdentity actor, PveReadinessQuery query, Milliseconds now,
                                   std::optional<Milliseconds> profileEnd = std::nullopt)
    {
        return RequestInternal(actor, std::move(query), now, false, profileEnd);
    }

private:
    std::uint64_t RequestInternal(PveActorIdentity actor, PveReadinessQuery query, Milliseconds now, bool replace,
                                  std::optional<Milliseconds> profileEnd = std::nullopt)
    {
        if (!actor.IsValid() || !query.IsValid() || !now ||
            (profileEnd && (*profileEnd <= now || *profileEnd - now > RequestLifetime)) ||
            now > std::numeric_limits<Milliseconds>::max() - RequestLifetime)
            return 0;
        std::unique_lock lock(_mutex);
        auto found = _entries.find(actor.Guid);
        if (!replace && found != _entries.end() && now < found->second.ExpiresAt &&
            (found->second.Actor != actor || found->second.Query != query))
            return 0;
        if (found != _entries.end() && found->second.Actor == actor && found->second.Query == query &&
            now < found->second.ExpiresAt)
        {
            // NativeRunBridge::Validate takes ownership with Request before
            // submission. Keep its generation and restore the full owner TTL.
            if (!profileEnd)
                found->second.ExpiresAt = now + RequestLifetime;
            return found->second.Generation;
        }
        if (found == _entries.end() && _entries.size() >= MaximumActors)
        {
            PruneLocked(now);
            if (_entries.size() >= MaximumActors)
                return 0;
        }
        auto generation = NextGeneration();
        if (!generation)
            return 0;
        Entry entry;
        entry.Actor = actor;
        entry.Query = std::move(query);
        entry.Generation = generation;
        entry.ExpiresAt = profileEnd.value_or(now + RequestLifetime);
        _entries.insert_or_assign(actor.Guid, std::move(entry));
        _count.store(_entries.size(), std::memory_order_relaxed);
        return generation;
    }

public:
    std::optional<PveReadinessTicket> Begin(PveActorIdentity actor, Milliseconds now)
    {
        if (!HasRequests() || !actor.IsValid() || !now ||
            now > std::numeric_limits<Milliseconds>::max() - SampleInterval)
            return std::nullopt;
        std::unique_lock lock(_mutex);
        auto found = _entries.find(actor.Guid);
        if (found == _entries.end())
            return std::nullopt;
        auto& entry = found->second;
        if (entry.Actor != actor || !entry.Generation || now >= entry.ExpiresAt || now < entry.NextSample ||
            entry.Sequence == std::numeric_limits<std::uint64_t>::max())
            return std::nullopt;
        entry.NextSample = now + SampleInterval;
        entry.StartedAt = now;
        return PveReadinessTicket{actor, entry.Query, entry.Generation, ++entry.Sequence, now};
    }

    bool Publish(PveReadinessSnapshot snapshot, Milliseconds now)
    {
        std::unique_lock lock(_mutex);
        auto const& ticket = snapshot.Ticket;
        auto found = _entries.find(ticket.Actor.Guid);
        if (found == _entries.end())
            return false;
        auto& entry = found->second;
        if (!ticket.Actor.IsValid() || ticket.Actor != entry.Actor || ticket.Query != entry.Query ||
            !ticket.Generation || ticket.Generation != entry.Generation || !ticket.Sequence ||
            ticket.Sequence != entry.Sequence || ticket.SampledAt != entry.StartedAt || now < ticket.SampledAt ||
            now >= entry.ExpiresAt || now - ticket.SampledAt > MaximumAge ||
            (snapshot.Authority && !snapshot.Authority->load(std::memory_order_acquire)) ||
            (entry.Snapshot && ticket.Sequence <= entry.Snapshot->Ticket.Sequence))
            return false;
        entry.Snapshot = std::move(snapshot);
        return true;
    }

    std::optional<PveReadinessSnapshot> Read(PveActorIdentity actor, std::uint64_t generation, Milliseconds now) const
    {
        std::shared_lock lock(_mutex);
        auto found = _entries.find(actor.Guid);
        if (found == _entries.end())
            return std::nullopt;
        auto const& entry = found->second;
        if (!actor.IsValid() || actor != entry.Actor || !generation || generation != entry.Generation ||
            !entry.Snapshot || now >= entry.ExpiresAt || now < entry.Snapshot->Ticket.SampledAt ||
            now - entry.Snapshot->Ticket.SampledAt > MaximumAge ||
            (entry.Snapshot->Authority && !entry.Snapshot->Authority->load(std::memory_order_acquire)))
            return std::nullopt;
        return entry.Snapshot;
    }

    void MarkDirty(std::uint64_t guid)
    {
        if (!HasRequests())
            return;
        std::unique_lock lock(_mutex);
        if (auto found = _entries.find(guid); found != _entries.end())
        {
            found->second.Snapshot.reset();
            found->second.Generation = NextGeneration();
            found->second.NextSample = 0;
        }
    }

    void Remove(PveActorIdentity actor)
    {
        std::unique_lock lock(_mutex);
        if (auto found = _entries.find(actor.Guid); found != _entries.end() && found->second.Actor == actor)
            _entries.erase(found);
        _count.store(_entries.size(), std::memory_order_relaxed);
    }

    void Prune(Milliseconds now)
    {
        std::unique_lock lock(_mutex);
        PruneLocked(now);
    }

    void Clear()
    {
        std::unique_lock lock(_mutex);
        _entries.clear();
        _count.store(0, std::memory_order_relaxed);
    }

private:
    struct Entry
    {
        PveActorIdentity Actor;
        PveReadinessQuery Query;
        std::uint64_t Generation = 0;
        std::uint64_t Sequence = 0;
        Milliseconds StartedAt = 0;
        Milliseconds NextSample = 0;
        Milliseconds ExpiresAt = 0;
        std::optional<PveReadinessSnapshot> Snapshot;
    };

    std::uint64_t NextGeneration()
    {
        return _lastGeneration == std::numeric_limits<std::uint64_t>::max() ? 0 : ++_lastGeneration;
    }
    void PruneLocked(Milliseconds now)
    {
        std::erase_if(_entries, [now](auto const& entry) { return now >= entry.second.ExpiresAt; });
        _count.store(_entries.size(), std::memory_order_relaxed);
    }

    mutable std::shared_mutex _mutex;
    std::unordered_map<std::uint64_t, Entry> _entries;
    std::atomic<std::size_t> _count = 0;
    std::uint64_t _lastGeneration = 0;
};
}  // namespace PlayerbotPve

#endif

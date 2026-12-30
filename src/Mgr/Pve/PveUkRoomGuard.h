/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_ROOM_GUARD_H
#define PLAYERBOTS_PVE_UK_ROOM_GUARD_H

#include "PveUkFirstFloor.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgeDamage.h"

namespace PlayerbotPve
{
inline bool IsPveUkRoomGuard(std::uint32_t entry, std::uint32_t spawn)
{
    return std::any_of(PveUkDrakeSources.begin(), PveUkDrakeSources.end(), [&](auto const& row)
                       { return row.RoomFormation && row.Source.Entry == entry && row.Source.Spawn == spawn; });
}

// Original creature.sql rows by the stairs before Keleseth have no
// creature_formations rows. Do not silently link them to the four room guards.
inline bool IsPveUkStairGuard(std::uint32_t entry, std::uint32_t spawn)
{
    return (entry == 23956 && (spawn == 126030 || spawn == 126031)) || (entry == 23960 && spawn == 126040);
}

inline bool IsPveUkFirstFloorGuard(std::uint32_t entry, std::uint32_t spawn)
{
    return IsPveUkRoomGuard(entry, spawn) || IsPveUkStairGuard(entry, spawn);
}

// The caller's actual native assistance scan sets Helper. Direct denotes
// exposure on a rejected path, not permission to involve optional enemies.
// ObserveRoomThrow repeats the scan in every selected direction before dispatch.
inline std::optional<std::vector<std::uint64_t>> PveUkStairContacts(std::span<PveUkDrakePresence const> scene,
                                                                    std::uint64_t caller, std::uint32_t phase,
                                                                    Milliseconds now)
{
    if (!caller || !SelectPveUkDrakeBlockers(scene, phase, now))
        return std::nullopt;
    auto first = std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Guid == caller; });
    if (first == scene.end() || !IsPveUkStairGuard(first->Source.Entry, first->Source.Spawn) || !first->Direct)
        return std::nullopt;
    std::vector<std::uint64_t> result{caller};
    for (auto const& actor : scene)
    {
        if (!actor.Helper)
            continue;
        if (actor.Guid == caller || !IsPveUkStairGuard(actor.Source.Entry, actor.Source.Spawn))
            return std::nullopt;
        result.push_back(actor.Guid);
    }
    return result;
}

// db_world creature_formations.groupAI=5. CreatureGroup::MemberEngagingTarget:
// members assist the leader; a nonleader does not start formation assistance.
// Generic assistance and direct contacts must still be checked independently.
inline std::optional<std::vector<std::uint64_t>> PveUkRoomContacts(std::span<PveUkDrakePresence const> scene,
                                                                   std::uint64_t caller, std::uint32_t phase,
                                                                   Milliseconds now)
{
    if (!caller || !SelectPveUkDrakeBlockers(scene, phase, now))
        return std::nullopt;
    auto first = std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Guid == caller; });
    if (first == scene.end() || !IsPveUkRoomGuard(first->Source.Entry, first->Source.Spawn))
        return std::nullopt;
    std::vector<std::uint64_t> result{caller};
    for (auto const& actor : scene)
    {
        if (!actor.Guid || actor.Guid == caller)
            continue;
        if (first->Source.Spawn == 126032 && IsPveUkRoomGuard(actor.Source.Entry, actor.Source.Spawn))
            result.push_back(actor.Guid);
        else if (actor.Helper)
            return std::nullopt;
    }
    return result;
}

struct PveUkRoomEvents
{
    std::uint32_t Daggers = 0;
    std::uint32_t Bombs = 0;
    std::uint32_t Blinds = 0;
    std::uint32_t Shields = 0;
    std::uint32_t Pulses = 0;
    std::uint32_t Strikes = 0;
    std::uint32_t Slaps = 0;
};

// Earliest normal SmartAI opportunities. 54965 applies 54966 every two
// seconds for eight seconds. Count only complete pulses before the horizon.
inline std::optional<PveUkRoomEvents> PveUkRoomCadence(std::uint32_t entry, std::uint32_t horizon)
{
    if (!horizon || horizon > 120000)
        return std::nullopt;
    auto count = [horizon](unsigned start, unsigned interval)
    { return horizon < start ? 0u : 1 + (horizon - start) / interval; };
    PveUkRoomEvents result;
    if (entry == 23956)
    {
        result.Daggers = 1 + count(0, 2300);
        result.Bombs = count(4500, 11000);
        result.Blinds = count(7500, 13000);
    }
    else if (entry == 23960)
    {
        result.Shields = count(5000, 14000);
        for (auto i = 0u; i < count(1000, 15000); ++i)
            result.Pulses += std::min(4u, (horizon - 1000 - 15000 * i) / 2000);
    }
    else if (entry == 23961)
    {
        result.Strikes = count(2000, 7000);
        result.Slaps = count(4500, 8500);
    }
    else
        return std::nullopt;
    return result;
}

// Reserve full 8s shield and 3s blind periods plus a lost cast. Two
// overlapping protection cycles can leave no bounded kill time. Do not
// assume dispels, target switches or that the first guard dies early.
// SmartScript::DoFindClosestFriendlyInRange excludes the caster itself.
inline std::optional<std::uint32_t> PveUkRoomHorizon(std::uint32_t base, std::uint32_t interval, unsigned guards,
                                                     unsigned casters, unsigned strategists)
{
    if (!base || base > 120000 || !interval || interval > 10000 || !guards || guards > 4 || casters > 2 ||
        strategists > 2 || casters + strategists > guards)
        return std::nullopt;
    auto ms = base;
    for (unsigned i = 0; i < 32; ++i)
    {
        auto shields = guards > 1 ? casters * PveUkRoomCadence(23960, ms)->Shields : 0u;
        auto blind = strategists * PveUkRoomCadence(23956, ms)->Blinds;
        auto next = base + shields * (8000 + interval) + blind * (3000 + interval);
        if (next == ms)
            return ms;
        if (next > 120000)
            break;
        ms = next;
    }
    return std::nullopt;
}

struct PveUkRoomPressure
{
    PveNativeSpawnAnchor Source;
    std::uint32_t ResetMs = 0;
    std::uint32_t White = 0;
    std::uint32_t Direct = 0;
    std::uint32_t BombWhite = 0;

    std::optional<double> Damage(std::uint32_t ms) const
    {
        auto events = PveUkRoomCadence(Source.Entry, ms);
        if (!events || !IsPveUkFirstFloorGuard(Source.Entry, Source.Spawn) || !ResetMs || !White || !Direct ||
            (Source.Entry == 23956 && !BombWhite))
            return std::nullopt;
        // Independent maximum opportunities. Charge white even on replacements
        // and assume every flame pulse lands. Do not credit mitigating cooldowns.
        return double(White) * (1 + ms / ResetMs) + 1.10 * White * events->Strikes +
               double(Direct) * (events->Daggers + events->Pulses + events->Slaps) + 3.0 * BombWhite * events->Bombs;
    }
};

struct PveUkRoomForecast
{
    std::vector<std::uint64_t> Targets;
    std::vector<PveUkRoomPressure> Incoming;
    std::optional<PveUkForgeDamageEstimate> Outgoing;
    std::optional<std::uint32_t> HorizonMs;
    PveForgeBudget Budget;
};

bool IsPveUkRoomSource(Creature& source, std::uint32_t phase);
std::optional<PveUkForgeDamageEstimate> ObservePveUkRoomDamage(std::span<Creature* const> sources,
                                                               std::span<Player* const> players,
                                                               std::span<PveReadinessSnapshot const> snapshots,
                                                               std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

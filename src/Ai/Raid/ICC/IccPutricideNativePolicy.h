/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_PUTRICIDE_NATIVE_POLICY_H
#define PLAYERBOTS_ICC_PUTRICIDE_NATIVE_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace IccPutricideNativePolicy
{
constexpr std::uint32_t Ooze = 37697;
constexpr std::uint32_t Gas = 37562;
constexpr std::uint32_t OozeVariable = 74118;
constexpr std::uint32_t GasVariable = 74119;
constexpr std::uint32_t Adhesive = 70447;
constexpr std::uint32_t Bloat = 70672;
constexpr std::uint32_t Plague = 70911;
constexpr std::uint32_t Search = 70917;
constexpr std::uint32_t Sickness = 70953;
constexpr std::uint32_t Protection = 70955;

constexpr std::uint32_t MutatedPlague = 72451;

// boss_professor_putricide.cpp EVENT_MUTATED_PLAGUE strikes the current victim
// every 10 seconds. Only the current victim's stacks may justify a swap.
struct Tank
{
    std::uint64_t Guid = 0;
    unsigned Stacks = 0;
    bool Available = false;
};

constexpr bool PreferSuccessor(Tank holder, Tank candidate, Tank chosen)
{
    if (!holder.Guid || !holder.Available || !candidate.Guid || !candidate.Available ||
        candidate.Guid == holder.Guid || candidate.Stacks >= holder.Stacks)
        return false;
    return !chosen.Guid || candidate.Stacks < chosen.Stacks ||
           (candidate.Stacks == chosen.Stacks && candidate.Guid < chosen.Guid);
}

// A retained claim after control revocation must not authorize an owned swap.
constexpr bool SameTankControl(bool actorClaimed, bool memberClaimed, bool currentControl)
{
    return actorClaimed == memberClaimed && (!memberClaimed || currentControl);
}

// Righteous Defense targets the friendly tank, other taunts target Putricide.
constexpr bool ConflictingTaunt(bool direct, bool onBoss, bool defense, bool onHolder)
{
    return (direct && onBoss) || (defense && onHolder);
}

// boss_professor_putricide.cpp JustSummoned gives ooze state 19, gas state 22.
// Spell.dbc 74118 and 74119 reduce damage versus the opposite state by 100%.
inline bool CanFocus(std::uint32_t entry, bool oozeVariable, bool gasVariable)
{
    return (entry == Ooze && !gasVariable) || (entry == Gas && !oozeVariable);
}

inline bool PreferGas(bool gasVariable, bool hasOoze, bool chased) { return chased || gasVariable || !hasOoze; }

// The script chooses randomly among nearby units from search tick two onward.
// Spell.dbc 70917 ticks every 500ms, 70920 uses SpellRadius.dbc 15 (3 yards).
// Local strategy starts the approach after six damage ticks, sooner at low HP.
inline bool NeedsRelay(unsigned searchTick, unsigned damageTick, int remainingMs, bool lowHealth)
{
    return searchTick >= 2 && remainingMs > 1500 && (damageTick >= 6 || lowHealth);
}

inline bool CanReceive(bool autonomous, bool tank, bool controlled, bool sick, bool targeted, bool healthy)
{
    return autonomous && !tank && !controlled && !sick && !targeted && healthy;
}

// Keep the receiver approaching through the five yard isolation buffer.
inline bool Collect(unsigned nearby, bool receiverNear) { return !nearby || (nearby == 1 && receiverNear); }

struct Point
{
    float X;
    float Y;
};

inline float Distance(Point a, Point b) { return std::hypot(a.X - b.X, a.Y - b.Y); }

// Allow leaving a crowded start without cutting across another player.
inline bool SafeSegment(Point from, Point to, Point other, float clearance)
{
    float dx = to.X - from.X;
    float dy = to.Y - from.Y;
    float length = dx * dx + dy * dy;
    if (Distance(to, other) < clearance)
        return false;
    if (length < 0.01f)
        return true;

    float approach = (other.X - from.X) * dx + (other.Y - from.Y) * dy;
    if (approach <= 0.0f)
        return true;

    float t = std::min(1.0f, approach / length);
    return Distance({from.X + dx * t, from.Y + dy * t}, other) >= clearance;
}
}  // namespace IccPutricideNativePolicy

#endif

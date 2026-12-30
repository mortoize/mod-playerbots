/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_GUNSHIP_POLICY_H
#define PLAYERBOTS_ICC_GUNSHIP_POLICY_H

#include <cmath>
#include <cstdint>

namespace IccGunshipPolicy
{
// Paired boss_icecrown_gunship_battle.cpp, both captains' CanAIAttack.
// Deck identity comes from the live transport, not from distance to a waypoint.
inline bool OnEnemyDeck(bool horde, bool sameTransport, float y)
{
    return sameTransport && std::isfinite(y) && (horde ? y > 2445.0f : y < 2025.0f);
}

// SpellDifficulty.dbc row 2155 and Spell.dbc effect 0, percentage per stack.
// The permanent driver 69637 procs the actual 16-second damage modifier.
constexpr unsigned FuryPercent(std::uint32_t id, unsigned stacks)
{
    switch (id)
    {
        case 69638:
        case 72306:
            return 10 * stacks;
        case 72307:
        case 72308:
            return 12 * stacks;
        default:
            return 0;
    }
}

enum class Order
{
    Stay,
    Board,
    Engage,
    Return
};

// +60% is a bot withdrawal policy, not a server-enforced stack cap.
// The main tank covers evacuees and starts the next trip only after natural expiry.
constexpr Order Decide(bool mainTank, bool damage, bool aboard, bool frozen, bool tankHolding, bool othersAboard,
                       unsigned fury)
{
    if (mainTank)
    {
        if (aboard)
            return othersAboard || (frozen && fury < 60) ? Order::Engage : Order::Return;
        return frozen && !fury ? Order::Board : Order::Stay;
    }
    if (damage && frozen && tankHolding && fury < 60)
        return aboard ? Order::Engage : Order::Board;
    return aboard ? Order::Return : Order::Stay;
}

enum class Leg
{
    Wait,
    Finish,
    Middle,
    Stage
};

// Only jump to an authored deck position. Never interpolate a landing over the gap.
inline Leg NextLeg(float finish, float middle, float stage, float range)
{
    if (!std::isfinite(finish) || !std::isfinite(middle) || !std::isfinite(stage) || !std::isfinite(range) ||
        finish < 0 || middle < 0 || stage < 0 || range < 1 || range > 40 || finish < 1)
        return Leg::Wait;
    if (finish <= range)
        return Leg::Finish;
    if (middle > 1 && middle <= range)
        return Leg::Middle;
    return stage > 1 ? Leg::Stage : Leg::Wait;
}
}  // namespace IccGunshipPolicy

#endif

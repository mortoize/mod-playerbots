/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_DEATHWHISPER_POLICY_H
#define PLAYERBOTS_ICC_DEATHWHISPER_POLICY_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

class Player;
class Unit;

namespace IccDeathwhisperPolicy
{
constexpr std::uint32_t Boss = 36855;
constexpr std::uint32_t Dominate = 71289;
constexpr std::uint32_t Barrier = 70842;
constexpr std::uint32_t Touch = 71204;

// boss_lady_deathwhisper.cpp resets threat at Mana Barrier break. Heroic
// explicitly adds both taunt and attack-me immunity. Touch is -20% per stack.
inline bool Swap(bool heroic, bool shielded, unsigned current, unsigned replacement)
{
    return !heroic && !shielded && current >= 3 && !replacement;
}

inline bool PauseDamage(bool shielded, bool redirect, float own, float tank)
{
    return !shielded && !redirect && own > 0 && own >= tank * 0.9f;
}

// 72011 and 72012 use SpellRadius.dbc 18 and 9 respectively.
inline float ShadeRange(bool heroic, bool large) { return heroic ? (large ? 22.0f : 17.0f) : 12.0f; }

inline bool EvadeShade(bool pursued, float distance, bool heroic, bool large)
{
    return pursued && distance < ShadeRange(heroic, large);
}

// The encounter multiplier permits only escape when a shade closes on its victim.
inline std::uint32_t ControlBit(std::size_t seat, bool tankDuty, bool prevented, bool evading)
{
    return seat < 25 && !tankDuty && !prevented && !evading ? 1u << seat : 0u;
}

bool ShadeThreat(Player& player, Unit* shade);

inline bool WorthCasting(int remaining, std::uint32_t duration, bool covered)
{
    return !covered && remaining > 500 && duration < static_cast<std::uint32_t>(remaining - 500);
}

// icecrown_citadel.cpp CountTargets accepts a recently infected player as
// a surviving neighbor. HandleScript cannot infect them until 72884 expires.
inline int PlagueRank(bool infected, bool protectedThroughTick, bool freeBot, bool healthy)
{
    if (infected || !freeBot || !healthy)
        return 2;
    return protectedThroughTick ? 0 : 1;
}

// One bit per eligible raid member. At most three simultaneous charms on 25H.
// Allow an earlier assignment to move when only its caster can cover the next member.
inline std::array<int, 3> Match(std::span<std::uint32_t const> choices)
{
    std::array<int, 3> owners{-1, -1, -1};
    if (choices.size() > owners.size())
        return owners;

    auto assign = [&](auto&& self, int target, std::uint32_t& tried) -> bool
    {
        for (int caster = 0; caster < 25; ++caster)
        {
            auto bit = 1u << caster;
            if (!(choices[target] & bit) || (tried & bit))
                continue;

            tried |= bit;
            auto current = std::find(owners.begin(), owners.end(), caster);
            if (current == owners.end() || self(self, static_cast<int>(current - owners.begin()), tried))
            {
                owners[target] = caster;
                return true;
            }
        }
        return false;
    };
    for (unsigned i = 0; i < choices.size(); ++i)
    {
        std::uint32_t tried = 0;
        assign(assign, i, tried);
    }
    return owners;
}

bool Throttle(Player& bot, Unit& boss);
bool Controlled(Unit* unit, Unit& boss);
bool AnyControlled(Player& bot, Unit& boss);
}  // namespace IccDeathwhisperPolicy

#endif

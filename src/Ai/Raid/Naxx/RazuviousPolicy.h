/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAZUVIOUS_POLICY_H
#define PLAYERBOTS_RAZUVIOUS_POLICY_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>
#include <vector>

namespace Razuvious
{
using Guid = std::uint64_t;
constexpr unsigned CrystalSpawn(bool main, int assist) { return main ? 128352u : assist == 0 ? 128353u : 0u; }

struct Link
{
    Guid Actor = 0;
    Guid Pupil = 0;
    unsigned Distance = 0;
    bool InRange = false;
};

// Only free, unclaimed caster/target pairs. Minimize movement without
// sacrificing a second distinct controller. Bounded by 25 actors x 4 summons.
inline std::array<Link, 2> Assign(std::vector<Link> const& links, unsigned occupied)
{
    std::array<Link, 2> best{};
    if (occupied >= 2 || links.size() > 100)
        return best;
    auto score = [](Link a, Link b)
    {
        if (b.Actor && a.Actor > b.Actor)
            std::swap(a, b);
        return std::tuple{!a.Actor,
                          !b.Actor,
                          unsigned(!a.InRange) + unsigned(!b.InRange),
                          std::uint64_t(a.Distance) + b.Distance,
                          a.Actor,
                          a.Pupil,
                          b.Actor,
                          b.Pupil};
    };
    for (auto const& a : links)
    {
        if (!a.Actor || !a.Pupil)
            continue;
        if (score(a, {}) < score(best[0], best[1]))
            best = {a, Link{}};
        if (occupied)
            continue;
        for (auto const& b : links)
            if (b.Actor && b.Pupil && a.Actor < b.Actor && a.Pupil != b.Pupil && score(a, b) < score(best[0], best[1]))
                best = {a, b};
    }
    return best;
}

struct Guard
{
    Guid Pupil;
    int ControlMs;
    int BarrierMs;
    bool BarrierReady;
    bool TauntReady;
};

enum class Order
{
    Wait,
    Barrier,
    Taunt
};

// Both barriers last 20s, but each has a 30s cooldown. Do not spend both
// shields at pull. Wait for the first native aura before issuing a taunt.
inline Order GuardOrder(Guid actor, Guid victim, int protectedMs, std::vector<Guard> const& guards)
{
    if (!actor || protectedMs > 1000)
        return Order::Wait;
    Guard const* best = nullptr;
    auto rank = [&](Guard const& g)
    { return std::tuple{g.BarrierMs <= 1000, g.Pupil == victim, -g.ControlMs, g.Pupil}; };
    for (auto const& g : guards)
    {
        if (!g.Pupil || g.ControlMs <= 3000 || (g.BarrierMs <= 1000 && !g.BarrierReady) ||
            (g.Pupil != victim && !g.TauntReady))
            continue;
        if (!best || rank(g) < rank(*best))
            best = &g;
    }
    if (!best || best->Pupil != actor)
        return Order::Wait;
    if (best->BarrierMs <= 1000)
        return Order::Barrier;
    return actor == victim ? Order::Wait : Order::Taunt;
}
}  // namespace Razuvious
#endif

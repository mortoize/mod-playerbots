/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAZUVIOUS_POLICY_H
#define PLAYERBOTS_RAZUVIOUS_POLICY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

namespace Razuvious
{
using Guid = std::uint64_t;
constexpr unsigned CrystalSpawn(bool main, int assist) { return main ? 128352u : assist == 0 ? 128353u : 0u; }

// Paired Spell::UpdateChanneledTargetList (Spell.cpp). Mind Control is
// channeled, so an uncontrolled pupil in cast range is not sufficient if
// the chase will pull it out of the stationary priest's reach. Keep the
// native post-cast tolerance in reserve rather than using it to plan a cast.
inline bool CoversChase(float range, float pupil, float boss)
{
    return std::isfinite(range) && range > 0 && std::isfinite(pupil) && pupil >= 0 && pupil <= range &&
           std::isfinite(boss) && boss >= 0 && boss <= range;
}

inline bool CanStage(float range, float separation)
{
    return std::isfinite(range) && range > 0 && std::isfinite(separation) && separation >= 0 &&
           separation * 0.5f <= range;
}

using Point = std::array<float, 3>;
inline std::array<Point, 5> ChannelPositions(Point pupil, Point boss, float range)
{
    // Center of the two range spheres, plus offsets perpendicular to the
    // pull line. Prefer a lateral position over standing directly under a boss.
    Point center{(pupil[0] + boss[0]) * .5f, (pupil[1] + boss[1]) * .5f, (pupil[2] + boss[2]) * .5f};
    float dx = pupil[0] - boss[0], dy = pupil[1] - boss[1], dz = pupil[2] - boss[2];
    float horizontal = std::hypot(dx, dy);
    float slack = std::sqrt(std::max(0.0f, range * range - .25f * (dx * dx + dy * dy + dz * dz)));
    float lateral = std::min(range * .5f, slack * .8f);
    float x = horizontal > 0 ? -dy / horizontal : 1.0f;
    float y = horizontal > 0 ? dx / horizontal : 0.0f;
    auto offset = [&](float side) -> Point
    { return {center[0] + side * x * lateral, center[1] + side * y * lateral, center[2]}; };
    return {offset(1), offset(-1), offset(.5f), offset(-.5f), center};
}

inline int LiveControl(int auraMs, int channelMs, bool matches)
{
    return matches ? std::max(0, std::min(auraMs, channelMs)) : 0;
}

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

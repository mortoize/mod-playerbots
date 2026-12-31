/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_PATROL_H
#define PLAYERBOTS_PVE_UK_FORGE_PATROL_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <span>

namespace PlayerbotPve
{
// Unit::Attack arms the assistance timer. Creature::Update can call again while chasing,
// and AssistDelayEvent checks CanAssistTo, not distance, on arrival. A possible intersection
// anywhere on the chase is a veto, not proof of a call or permission to add a second target.
inline bool PveForgeChaseSeparated(std::span<std::array<float, 3> const> chase, std::array<float, 3> const& helper,
                                   float radius)
{
    if (chase.size() < 2 || chase.size() > 66 || !std::isfinite(radius) || radius <= 0 || radius > 100)
        return false;
    auto previous = chase.front();
    for (auto const& next : chase.subspan(1))
    {
        double dot = 0, norm = 0;
        for (unsigned i = 0; i < 3; ++i)
        {
            double delta = double(next[i]) - previous[i];
            dot += delta * (double(helper[i]) - previous[i]);
            norm += delta * delta;
        }
        if (!std::isfinite(dot) || !std::isfinite(norm))
            return false;
        double t = norm > 0 ? std::clamp(dot / norm, 0.0, 1.0) : 0.0;
        double squared = 0;
        for (unsigned i = 0; i < 3; ++i)
        {
            double offset = std::lerp(double(previous[i]), double(next[i]), t) - helper[i];
            squared += offset * offset;
        }
        if (!std::isfinite(squared) || squared <= double(radius) * radius)
            return false;
        previous = next;
    }
    return true;
}

// A short fan around the tank, biased toward the current master. Each point
// is only a proposal for a fresh five-member ground and hostile-clearance check.
inline std::optional<std::array<float, 3>> PveForgeSightPoint(std::array<float, 3> origin, std::array<float, 3> target,
                                                              unsigned index)
{
    constexpr std::array<float, 7> angles{0.8f, -0.8f, 1.3f, -1.3f, 0.0f, 1.65f, -1.65f};
    float dx = target[0] - origin[0], dy = target[1] - origin[1];
    float distance = std::hypot(dx, dy);
    if (index >= 14 || !std::isfinite(distance) || distance < 12 || distance > 35 ||
        !std::isfinite(target[2] - origin[2]) || std::abs(target[2] - origin[2]) > 2)
        return std::nullopt;
    float angle = std::atan2(dy, dx) + angles[index % angles.size()];
    float radius = index < angles.size() ? 5.0f : 2.5f;
    return std::array{origin[0] + radius * std::cos(angle), origin[1] + radius * std::sin(angle), origin[2]};
}

// A combat exit can leave the tank just outside a worker's native aggro
// radius but within the party planning margin. Search away from the worker
// and toward the next ordered forge, never by advancing on the hidden unit.
inline std::optional<std::array<float, 3>> PveForgeWorkerExit(std::array<float, 3> start, std::array<float, 3> enemy,
                                                              std::array<float, 3> goal, unsigned i)
{
    constexpr std::array<float, 5> weights{1.0f, 1.8f, 0.6f, 2.5f, 0.3f};
    auto dx = start[0] - enemy[0], dy = start[1] - enemy[1];
    float gap = std::hypot(dx, dy);
    float gx = goal[0] - start[0], gy = goal[1] - start[1];
    float ahead = std::hypot(gx, gy);
    if (i >= weights.size() || !std::isfinite(gap) || gap < 5 || gap > 30 || !std::isfinite(ahead) || ahead < 8 ||
        !std::isfinite(start[2]) || !std::isfinite(enemy[2]) || !std::isfinite(goal[2]))
        return {};
    float vx = dx / gap + weights[i] * gx / ahead, vy = dy / gap + weights[i] * gy / ahead;
    float length = std::hypot(vx, vy);
    if (length < 0.1f || vx * dx + vy * dy <= 0)
        return {};
    float x = 5.0f * vx / length, y = 5.0f * vy / length;
    if (std::hypot(gx - x, gy - y) + 0.5f >= ahead || std::hypot(dx + x, dy + y) < gap + 1.0f)
        return {};
    return std::array{start[0] + x, start[1] + y, start[2]};
}

// The fourth Weaponsmith can return while the front member waits for the tank.
// Compare every moving party leg with the whole eight-node walk (including the wrap).
// Native attack checks still apply separately. No assumption about waypoint timing.
inline bool PveForgeWalkSeparated(std::span<std::array<float, 3> const> walk,
                                  std::span<std::array<float, 3> const> step, float margin)
{
    if (walk.size() != 8 || step.size() < 2 || step.size() > 32 || !std::isfinite(margin) || margin <= 0)
        return false;
    auto previous = step.front();
    for (auto const& end : step.subspan(1))
    {
        auto length = std::hypot(end[0] - previous[0], end[1] - previous[1], end[2] - previous[2]);
        if (!std::isfinite(length) || length > 40)
            return false;
        // Every point of this segment is within half its length of the midpoint.
        auto from = walk.back();
        for (auto const& to : walk)
        {
            double dot = 0, norm = 0;
            for (unsigned i = 0; i < 3; ++i)
            {
                double d = double(to[i]) - from[i];
                norm += d * d;
                dot += (std::midpoint(previous[i], end[i]) - from[i]) * d;
            }
            if (!std::isfinite(norm) || !std::isfinite(dot))
                return false;
            double t = norm > 0 ? std::clamp(dot / norm, 0.0, 1.0) : 0.0;
            double squared = 0;
            for (unsigned i = 0; i < 3; ++i)
            {
                double offset = std::midpoint(previous[i], end[i]) - std::lerp(double(from[i]), double(to[i]), t);
                squared += offset * offset;
            }
            double bound = margin + 0.5 * length;
            if (!std::isfinite(squared) || squared <= bound * bound)
                return false;
            from = to;
        }
        previous = end;
    }
    return true;
}

// Use one time origin for both paths. A point holds its position from arrival through departure.
// Supply all native linear spline positions, including any turns between waypoint nodes.
struct PveUkForgePatrolPoint
{
    std::array<float, 3> Position{};
    std::uint32_t ArrivalMs = 0;
    std::uint32_t DepartureMs = 0;
};

struct PveUkForgePatrolContact
{
    static constexpr std::uint32_t MaximumHorizonMs = 120000;
    static constexpr std::size_t MaximumPoints = 256;
    static constexpr float MaximumCoordinate = 17066.0f;  // Within the native map bounds on all axes.
    static constexpr float MaximumRadius = 100.0f;

    std::optional<double> FirstContactMs;
    double MinimumDistance = std::numeric_limits<double>::infinity();
    double ClosestMs = 0.0;
};

namespace UkForgePatrolDetail
{
using Path = std::span<PveUkForgePatrolPoint const>;
using Position = std::array<double, 3>;

inline bool Covers(Path path, std::uint32_t horizonMs)
{
    if (path.empty() || path.size() > PveUkForgePatrolContact::MaximumPoints || path.front().ArrivalMs != 0 ||
        path.back().DepartureMs < horizonMs)
        return false;
    for (std::size_t i = 0; i < path.size(); ++i)
    {
        auto const& point = path[i];
        if (point.ArrivalMs > point.DepartureMs || (i && point.ArrivalMs <= path[i - 1].DepartureMs))
            return false;
        for (auto coordinate : point.Position)
            if (!std::isfinite(coordinate) || std::abs(coordinate) > PveUkForgePatrolContact::MaximumCoordinate)
                return false;
    }
    return true;
}

// The next change in velocity is either the end of a pause or the next arrival.
inline std::uint32_t NextBoundary(Path& path, std::uint32_t now)
{
    if (path.size() > 1 && path[1].ArrivalMs == now)
        path = path.subspan(1);
    return path.size() == 1 || now < path.front().DepartureMs ? path.front().DepartureMs : path[1].ArrivalMs;
}

inline Position At(Path path, std::uint32_t now)
{
    auto const& from = path.front();
    Position result{from.Position[0], from.Position[1], from.Position[2]};
    if (now > from.DepartureMs)
    {
        auto const& to = path[1];
        double fraction = static_cast<double>(now - from.DepartureMs) / (to.ArrivalMs - from.DepartureMs);
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = std::lerp(result[i], static_cast<double>(to.Position[i]), fraction);
    }
    return result;
}

inline Position Difference(Position a, Position const& b)
{
    for (std::size_t i = 0; i < a.size(); ++i)
        a[i] -= b[i];
    return a;
}

inline double Dot(Position const& a, Position const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

inline void EvaluateInterval(PveUkForgePatrolContact& result, Position const& start, Position const& end,
                             std::uint32_t beginMs, std::uint32_t endMs, double radius)
{
    auto delta = Difference(end, start);
    auto lengthSquared = Dot(delta, delta);
    double closest = lengthSquared > 0.0 ? std::clamp(-Dot(start, delta) / lengthSquared, 0.0, 1.0) : 0.0;
    auto distanceSquared = [&](double t)
    {
        Position p;
        for (std::size_t i = 0; i < p.size(); ++i)
            p[i] = std::lerp(start[i], end[i], t);
        return Dot(p, p);
    };
    auto timeAt = [&](double t) { return beginMs + (endMs - beginMs) * t; };
    double distance = std::sqrt(distanceSquared(closest));
    if (distance < result.MinimumDistance)
    {
        result.MinimumDistance = distance;
        result.ClosestMs = timeAt(closest);
    }
    // Count roundoff at tangency as possible contact. Resolve only the first entry on the monotone approach.
    constexpr double tolerance = 1.0e-9;
    if (result.FirstContactMs || distance > radius + tolerance)
        return;
    if (Dot(start, start) <= radius * radius)
    {
        result.FirstContactMs = beginMs;
        return;
    }
    double low = 0.0, high = closest;
    constexpr unsigned iterations = 40;
    for (unsigned i = 0; i < iterations; ++i)
    {
        double middle = (low + high) * 0.5;
        if (distanceSquared(middle) <= radius * radius)
            high = middle;
        else
            low = middle;
    }
    result.FirstContactMs = timeAt(high);
}
}  // namespace UkForgePatrolDetail

// Closed 3-D distance threshold for the supplied linear motion only. A single stationary point
// must cover the full horizon. No implicit repeats, LOS, threat, assistance or pull permission.
inline std::optional<PveUkForgePatrolContact> ForecastPveUkForgePatrolContact(
    std::span<PveUkForgePatrolPoint const> source, std::span<PveUkForgePatrolPoint const> recipient,
    std::uint32_t horizonMs, float radius)
{
    namespace motion = UkForgePatrolDetail;
    if (!horizonMs || horizonMs > PveUkForgePatrolContact::MaximumHorizonMs || !std::isfinite(radius) ||
        radius < 0.0f || radius > PveUkForgePatrolContact::MaximumRadius || !motion::Covers(source, horizonMs) ||
        !motion::Covers(recipient, horizonMs))
        return std::nullopt;

    PveUkForgePatrolContact result;
    auto relative = [&](std::uint32_t t)
    { return motion::Difference(motion::At(source, t), motion::At(recipient, t)); };
    auto start = relative(0);
    std::uint32_t now = 0;
    while (now < horizonMs)
    {
        auto next = std::min({horizonMs, motion::NextBoundary(source, now), motion::NextBoundary(recipient, now)});
        auto end = relative(next);
        motion::EvaluateInterval(result, start, end, now, next, radius);
        start = end;
        now = next;
    }
    return result;
}
// creature.sql / waypoint_data: 125906-09 walk and pause, 125910 is stationary.
// ObservePveUkForgePatrolLeg also returns no leg for a moving unsupported
// spline. Do not equate that with an observed stop or a completed walk.
inline bool PveForgeWeaponsmithAtRest(std::uint32_t spawn, bool stopped, bool finalized)
{
    return spawn >= 125906 && spawn <= 125910 && stopped && finalized;
}

// Heroic Throw (57755) is not instantaneous. Spell::AddUnitTarget uses
// at least five yards and speed 50. Add 250 ms for observation/dispatch,
// round up, and do not assume the patrol stops at an unknown next turn.
inline bool PveForgeThrowMissesHelper(std::span<PveUkForgePatrolPoint const> patrol, std::array<float, 3> const& worker,
                                      float radius, float distance, float speed)
{
    if (!std::isfinite(distance) || distance < 0 || distance > 40 || speed != 50 || radius <= 0)
        return false;
    auto horizon = 250u + static_cast<std::uint32_t>(std::ceil(std::max(distance, 5.0f) * 1000 / speed));
    PveUkForgePatrolPoint fixed{worker, 0, horizon};
    auto forecast = ForecastPveUkForgePatrolContact(patrol, std::span{&fixed, 1}, horizon, radius);
    return forecast && !forecast->FirstContactMs;
}

// Compare a stationary actor against the entire next second of a known
// linear patrol. A short leg, a turn into range, or no spline cannot grant clearance.
inline bool PveForgePatrolMissesStationary(std::span<PveUkForgePatrolPoint const> leg,
                                           std::array<float, 3> const& observer, float margin)
{
    constexpr std::uint32_t interval = 1000;
    PveUkForgePatrolPoint stationary{observer, 0, interval};
    auto forecast = ForecastPveUkForgePatrolContact(leg, std::span{&stationary, 1}, interval, margin);
    return forecast && !forecast->FirstContactMs && forecast->MinimumDistance > margin;
}

}  // namespace PlayerbotPve

#endif

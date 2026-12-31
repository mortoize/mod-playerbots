/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ULD_MIMIRON_POLICY_H
#define PLAYERBOTS_ULD_MIMIRON_POLICY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace UldMimiron
{
enum class CoreTask
{
    None,
    Collect,
    Deploy
};

// Aerial Command Unit only. Keep the summon close to the projection on
// the floor and leave an already active Magnetic Core undisturbed.
inline CoreTask DecideCore(bool aerialOnly, bool alreadyGrounded, bool existingCore, bool hasItem, bool canLoot,
                           float horizontal)
{
    if (!aerialOnly || alreadyGrounded || existingCore || !std::isfinite(horizontal) || horizontal < 0)
        return CoreTask::None;
    if (hasItem)
        return horizontal <= 6.0f ? CoreTask::Deploy : CoreTask::None;
    return canLoot ? CoreTask::Collect : CoreTask::None;
}

inline bool CoreRights(bool allowed, bool blocked, bool taken, bool assignedElsewhere, bool manualLoot)
{
    return allowed && !blocked && !taken && !assignedElsewhere && !manualLoot;
}

struct Point
{
    float X;
    float Y;
};

inline float Distance(Point a, Point b) { return std::hypot(a.X - b.X, a.Y - b.Y); }

// Close only part of the gap on each observation. The head can change targets.
inline Point CoreStep(Point from, Point head)
{
    float distance = Distance(from, head);
    if (!std::isfinite(distance) || distance <= 6 || distance > 35)
        return from;
    float t = std::min(5.0f, distance - 3.0f) / distance;
    return {std::lerp(from.X, head.X, t), std::lerp(from.Y, head.Y, t)};
}

struct Danger
{
    Point Center;
    float Radius;
};

// Closest point on the actual segment, not just its landing point. When already
// inside a disk the only permitted direction is out, never through its centre.
inline bool Clear(Point from, Point to, Danger danger)
{
    float x = to.X - from.X;
    float y = to.Y - from.Y;
    float square = x * x + y * y;
    float dot = (danger.Center.X - from.X) * x + (danger.Center.Y - from.Y) * y;
    if (!std::isfinite(square) || !std::isfinite(dot) || !std::isfinite(danger.Radius) || danger.Radius <= 0)
        return false;
    if (Distance(from, danger.Center) <= danger.Radius)
        return dot <= 0;
    float t = square > 0 ? std::clamp(dot / square, 0.0f, 1.0f) : 0;
    return Distance({from.X + t * x, from.Y + t * y}, danger.Center) > danger.Radius;
}

struct Barrage
{
    Point Source;
    Point Target;
    float WindupSeconds;
};

// data/sql/updates/db_world/2026_08_10_00.sql: 33576 circles clockwise, 34016 ms
// per lap. Project a short arc around the room, then take the bearing from VX-001
// (off-centre in phase four). This estimates the next step, not the full spline.
inline float Bearing(Barrage beam, float seconds)
{
    constexpr Point origin{2744.65f, 2569.46f};
    float x = beam.Target.X - origin.X;
    float y = beam.Target.Y - origin.Y;
    float angle = -2 * std::numbers::pi_v<float> * seconds / 34.016f;
    return std::atan2(origin.Y + x * std::sin(angle) + y * std::cos(angle) - beam.Source.Y,
                      origin.X + x * std::cos(angle) - y * std::sin(angle) - beam.Source.X);
}

// Stay ahead of the sweep or behind the live ray. The buffer is a movement policy.
inline float Margin(Barrage beam, Point point, float seconds)
{
    float x = point.X - beam.Source.X;
    float y = point.Y - beam.Source.Y;
    float angle = Bearing(beam, seconds);
    float along = x * std::cos(angle) + y * std::sin(angle);
    float across = std::abs(y * std::cos(angle) - x * std::sin(angle));
    return (along < 0 ? std::hypot(x, y) : across) - (4.0f + 0.09f * std::max(0.0f, along));
}

struct Part
{
    std::uint32_t Health = 0;
    std::uint32_t Maximum = 0;
    bool Repairing = false;
};

// boss_mimiron.cpp requires simultaneous 64383 on all three parts. Keep the
// chassis on the tank; balance available damage by percentage, never repair casts.
inline unsigned Focus(std::array<Part, 3> const& parts, bool tank, bool ranged)
{
    unsigned best = 3;
    for (unsigned i = 0; i < parts.size(); ++i)
    {
        auto const& part = parts[i];
        if (!part.Health || part.Health > part.Maximum || part.Repairing || (tank && i != 0) || (!ranged && i == 2))
            continue;
        if (best == 3 ||
            std::uint64_t{part.Health} * parts[best].Maximum > std::uint64_t{parts[best].Health} * part.Maximum)
            best = i;
    }
    return best;
}
}  // namespace UldMimiron
#endif

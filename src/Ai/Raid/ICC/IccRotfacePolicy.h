/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_ROTFACE_POLICY_H
#define PLAYERBOTS_ICC_ROTFACE_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

namespace IccRotfacePolicy
{
// Spell.dbc: WotLK single-target disease dispels. Abolish (552) also leaves
// a periodic effect, so observe it but prefer single-shot spells for automation.
inline bool DiseaseCure(unsigned spell)
{
    return spell == 526 || spell == 528 || spell == 552 || spell == 1152 || spell == 4987 || spell == 51886;
}

inline bool ReserveInfection(unsigned spell, bool infected, bool manual)
{
    return !manual && infected && DiseaseCure(spell);
}

struct MergeWindow
{
    int remainingMs;
    float bossDistance;
    float nearestBystander;
    float anchorDistance;
    bool existingOoze;
    bool verifiedAnchor;
    bool danger;
    bool pending;
};

// boss_rotface.cpp ExtraRemoveEffect summons immediately. SpellDifficulty 1991
// lasts 12s. Allow a reaction second, leave 500ms for the core, and never force
// an unsafe last-second removal. 69538 and 69610 merge at 8 yd, 69751 and
// 69761 radiate to 10 yd. Use the tighter staging tolerance for the first add.
inline bool MayDispel(MergeWindow const& w)
{
    return w.remainingMs > 500 && w.remainingMs <= 11000 && w.bossDistance > 10 && w.nearestBystander > 10 &&
           w.verifiedAnchor && !w.danger && !w.pending && w.anchorDistance >= 0 &&
           w.anchorDistance <= (w.existingOoze ? 6.0f : 2.0f);
}

struct DispelCandidate
{
    std::uint64_t guid;
    unsigned spell;
    bool healer;
    float distance;
};

inline bool Prefer(DispelCandidate const& candidate, DispelCandidate const& current)
{
    auto rank = [](DispelCandidate const& c) { return std::tuple{!c.healer, c.distance, c.guid}; };
    return candidate.guid && DiseaseCure(candidate.spell) && candidate.spell != 552 &&
           std::isfinite(candidate.distance) && candidate.distance >= 0 &&
           (!current.guid || rank(candidate) < rank(current));
}

struct Point
{
    float x;
    float y;
};

inline float Distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

// AzerothCore boss_rotface.cpp, spell_rotface_unstable_ooze_explosion_init:
// the 60s stalker is a snapshot, not a 60s hazard. Spell.dbc 69832 travels at
// 5 yd/s. Include a short update margin and the core's minimum travel distance.
inline bool Pending(unsigned remaining, float distance)
{
    return remaining && remaining <= 60000 && distance >= 0 && std::isfinite(distance) &&
           60000 - remaining < 200.0f * std::max(5.0f, distance) + 500;
}

inline bool CanCollect(bool bossVictim, bool ownOoze, bool protectedVictim)
{
    return !bossVictim && !ownOoze && !protectedVictim;
}

// Allow leaving a pool while still in it, but never cut through one from outside.
inline bool ClearStep(Point start, Point end, Point hazard, float radius)
{
    float dx = end.x - start.x, dy = end.y - start.y;
    float len2 = dx * dx + dy * dy;
    if (!(len2 > 0) || !std::isfinite(len2))
        return false;
    float t = std::clamp(((hazard.x - start.x) * dx + (hazard.y - start.y) * dy) / len2, 0.0f, 1.0f);
    if (Distance(start, hazard) < radius)
        return t == 0 && Distance(end, hazard) > Distance(start, hazard);
    return Distance({start.x + dx * t, start.y + dy * t}, hazard) >= radius;
}

template <class Safe>
std::optional<Point> Kite(Point start, Point center, Point ooze, Safe safe)
{
    float angle = std::atan2(start.y - center.y, start.x - center.x);
    float radius = Distance(start, center);
    if (radius < 1)
        angle = std::atan2(center.y - ooze.y, center.x - ooze.x);
    float next = std::clamp(29.0f, radius - 7, radius + 7);
    for (float turn : {0.33f, -0.33f, 0.55f, -0.55f, 0.0f})
    {
        Point dest{center.x + next * std::cos(angle + turn), center.y + next * std::sin(angle + turn)};
        if (Distance(dest, ooze) > Distance(start, ooze) && ClearStep(start, dest, ooze, 8) && safe(dest))
            return dest;
    }
    return {};
}

// Spell.dbc 69833/71209/73029/73030: 6 yd. Vile Gas: 8 yd. Use a yard of clearance.
template <class Safe>
std::optional<Point> Escape(Point from, Point center, std::vector<Point> const& hazards, float clearance, Safe safe)
{
    auto clear = [&](Point p)
    { return std::none_of(hazards.begin(), hazards.end(), [&](Point h) { return Distance(p, h) < clearance; }); };
    if (clear(from))
        return {};
    float angle = std::atan2(from.y - center.y, from.x - center.x);
    for (float step : {8.0f, 11.0f, 14.0f, 18.0f})
        for (int i = 0; i < 24; ++i)
        {
            float a = angle + (i % 2 ? -1 : 1) * ((i + 1) / 2) * 0.26179939f;
            Point p{from.x + step * std::cos(a), from.y + step * std::sin(a)};
            if (Distance(p, center) <= 38 && clear(p) && safe(p))
                return p;
        }
    return {};
}
}  // namespace IccRotfacePolicy

#endif

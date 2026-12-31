/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NAXX_HORSEMEN_POLICY_H
#define PLAYERBOTS_NAXX_HORSEMEN_POLICY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace NaxxHorsemen
{
using Id = std::uint64_t;
struct Mark
{
    unsigned Stacks = 0;
    int Left = 0;
};
struct Candidate
{
    Id Actor;
    bool Healer;
    bool Ranged;
    bool Available;
    Mark Sir{};
    Mark Lady{};
};
struct Assignment
{
    Id Actor = 0;
    bool Lady = false;
    bool Support = false;
};

constexpr bool ControllerAllows(bool controlled, bool localHuman, bool fighting, bool orders)
{
    return !orders && (!controlled || (localHuman && fighting));
}

// A mark lasts 25s. Rear marks refresh every 15s after the first at 24s.
// boss_four_horsemen.cpp spell_four_horsemen_mark_aura: stack 3 deals
// 1500, stack 4 deals 4000. Switch after 3. During overlap a new low
// stack on the other side agrees with the still-visible pre-switch mark.
inline std::array<Assignment, 4> Assign(std::vector<Candidate> const& team, bool large, bool sir, bool lady)
{
    std::array<Assignment, 4> result{};
    if (!sir && !lady)
        return result;
    std::vector<Candidate const*> heal, ranged;
    for (auto const& actor : team)
    {
        if (!actor.Actor || !actor.Available)
            continue;
        if (actor.Healer)
            heal.push_back(&actor);
        else if (actor.Ranged)
            ranged.push_back(&actor);
    }
    auto byId = [](auto a, auto b) { return a->Actor < b->Actor; };
    std::sort(heal.begin(), heal.end(), byId);
    std::sort(ranged.begin(), ranged.end(), byId);
    // Keep at least one available healer on the front (two on 25).
    auto reserve = large ? 2u : 1u;
    std::array<Candidate const*, 4> slots{};
    auto take = [](auto& bucket, unsigned keep)
    {
        Candidate const* actor = nullptr;
        if (bucket.size() > keep)
        {
            actor = bucket.front();
            bucket.erase(bucket.begin());
        }
        return actor;
    };
    slots[0] = take(heal, reserve);
    if (!slots[0])
        slots[0] = take(ranged, 0);
    if (!slots[0])
        return result;
    if (sir && lady)
    {
        slots[1] = take(ranged, 0);
        if (!slots[1])
            slots[1] = take(heal, reserve);
        if (!slots[1])
            return result;
        if (large && heal.size() >= reserve + 2)
        {
            slots[2] = take(heal, reserve);
            slots[3] = take(heal, reserve);
        }
    }

    // One decision for both corners and their supports. Never use per-bot
    // combat timers. Preserve the opposite placement once old auras expire.
    bool flip = !sir;
    int latest = 0;
    bool urgent = false;
    if (sir && lady)
        for (unsigned i = 0; i < slots.size(); ++i)
        {
            if (!slots[i])
                continue;
            for (bool fromLady : {false, true})
            {
                auto mark = fromLady ? slots[i]->Lady : slots[i]->Sir;
                bool rotate = mark.Stacks >= 3;
                if (!mark.Stacks || mark.Left <= 0 || (urgent && !rotate) || (urgent == rotate && mark.Left <= latest))
                    continue;
                urgent = rotate;
                latest = mark.Left;
                flip = (fromLady != rotate) != bool(i % 2);
            }
        }
    for (unsigned i = 0; i < slots.size(); ++i)
        if (slots[i])
            result[i] = {slots[i]->Actor, bool(i % 2) != flip, i >= 2};
    return result;
}

using Point = std::array<float, 3>;
// WaypointPositions[11] and [5]. Keep the holders within one 40 yard
// heal of one another and outside the opposite 45 yard mark radius.
inline Point Corner(bool lady, bool support, float shift = 0)
{
    // Keep Zeliek's secondary healer off the bolt/chain target even if
    // a void forces one of them to use a different lane.
    float offset = support ? (shift < 0 ? -17.5f : shift > 0 ? 23.2f : 17.5f) : shift;
    return {(lady ? 2481.8f : 2505.4f) + offset * 0.725f, (lady ? -2934.6f : -2909.6f) - offset * 0.688f, 241.28f};
}

inline bool Clear(Point const& point, std::vector<Point> const& hazards)
{
    // 28863 summons 16697. Paired smart_scripts casts Consumption (28865)
    // every 2500 ms, DBC radius 2. Add room for hitbox and movement.
    return std::none_of(hazards.begin(), hazards.end(), [&](Point const& hazard)
                        { return std::hypot(point[0] - hazard[0], point[1] - hazard[1]) < 5.0f; });
}

// Do not cross another zone during the swap. If already inside a zone
// allow an outward first segment instead of trapping its victim.
inline bool SafeStep(Point const& from, Point const& to, std::vector<Point> const& hazards)
{
    float dx = to[0] - from[0], dy = to[1] - from[1], length2 = dx * dx + dy * dy;
    for (auto const& h : hazards)
    {
        float x = from[0] - h[0], y = from[1] - h[1];
        float dot = x * dx + y * dy;
        if (x * x + y * y < 16.0f)
        {
            if (dot < 0)
                return false;
            continue;
        }
        float t = length2 > 0 ? std::clamp(-dot / length2, 0.0f, 1.0f) : 0;
        if (std::hypot(x + t * dx, y + t * dy) < 4.0f)
            return false;
    }
    return true;
}
// boss_four_horsemen.cpp: front casts every 12s. Only begin from
// fresh marks on both holders. Allow brief encounter-event skew.
constexpr bool FrontWindow(Mark own, Mark opposite)
{
    return own.Stacks >= 3 && own.Left >= 18500 && own.Left <= 25000 && (!opposite.Stacks || opposite.Left <= 0);
}

enum class Transfer
{
    None,
    Approach,
    TakeBaron,
    TakeThane
};
struct Exchange
{
    bool Pair = false;
    bool Threat = false;
    bool Fresh = false;
    bool Split = false;
    bool BaronTauntedByThaneTank = false;
    bool Blocked = false;
    bool ReadyBaron = false;
    bool ReadyThane = false;
    bool BothInRange = false;
};

constexpr Transfer NextExchange(Exchange x)
{
    if (!x.Pair || !x.Threat || !x.Fresh || x.Blocked || !x.ReadyThane)
        return Transfer::None;
    if (!x.Split)
        return x.BaronTauntedByThaneTank && x.BothInRange ? Transfer::TakeThane : Transfer::None;
    if (!x.ReadyBaron || x.BaronTauntedByThaneTank)
        return Transfer::None;
    return x.BothInRange ? Transfer::TakeBaron : Transfer::Approach;
}

// Same AI action, current encounter only. This is a witness of a
// native handoff, never a permission or a simulated spell outcome.
struct FrontIdentity
{
    Id Instance = 0;
    Id Group = 0;
    Id Main = 0;
    Id Thane = 0;
    Id Baron = 0;
    Id First = 0;
    Id FirstSession = 0;
    Id FirstAI = 0;
    Id Partner = 0;
    Id PartnerSession = 0;
    Id PartnerAI = 0;
    Id Difficulty = 0;
    bool Valid() const
    {
        return Instance && Group && (Main == First || Main == Partner) && Thane && Baron && Thane != Baron && First &&
               FirstSession && FirstAI && Partner && PartnerSession && PartnerAI && Partner != First && Difficulty <= 1;
    }
    bool Same(FrontIdentity const& x) const
    {
        return Instance == x.Instance && Group == x.Group && Main == x.Main && Thane == x.Thane && Baron == x.Baron &&
               First == x.First && FirstSession == x.FirstSession && FirstAI == x.FirstAI && Partner == x.Partner &&
               PartnerSession == x.PartnerSession && PartnerAI == x.PartnerAI && Difficulty == x.Difficulty;
    }
};

struct FrontExposure
{
    Mark Thane;
    Mark Baron;
    Mark IncomingThane;
    Mark IncomingBaron;
    bool Initial() const { return FrontWindow(Thane, IncomingBaron) && FrontWindow(Baron, IncomingThane); }
};

// The first taunt typically fades after 3s. A resisted second taunt can
// consume 8s. Permit at most one 12s mark refresh while watching, never
// a missing original aura or replacement exposure of equal severity.
struct FrontRecovery
{
    FrontIdentity Key{};
    FrontExposure Exposure{};
    FrontExposure Latest{};
    Id Began = 0;
    Id Seen = 0;
    Id Attempted = 0;
    unsigned Attempts = 0;

    static bool Continuous(Mark previous, Mark current, Mark incoming, Id elapsed)
    {
        if (current.Left <= 0 || current.Left > 25000 || current.Stacks < previous.Stacks ||
            current.Stacks > previous.Stacks + 1 || incoming.Stacks > 1 ||
            (incoming.Stacks && (incoming.Left <= 0 || incoming.Left > 25000)))
            return false;
        if (current.Stacks == previous.Stacks)
            return current.Left <= previous.Left && incoming.Stacks == 0;
        // First overlap is possible 12 seconds after the previous hit.
        // Tolerate one engine update's skew between actors and clocks.
        return elapsed + 1000 >= static_cast<Id>(previous.Left - 13000);
    }

    static bool Forward(Mark prior, Mark current)
    {
        return current.Stacks > prior.Stacks || (current.Stacks == prior.Stacks && current.Left <= prior.Left);
    }

    bool Observe(FrontIdentity const& key, FrontExposure marks, Id now, bool bothOnFirst, bool ownBaronTaunt,
                 bool foreignOrThaneTaunt)
    {
        if (!key.Valid() || !now || !bothOnFirst || foreignOrThaneTaunt)
            return Reset();
        if (!Began)
        {
            if (!ownBaronTaunt || !marks.Initial())
                return false;
            Key = key;
            Exposure = marks;
            Latest = marks;
            Began = now;
            Seen = now;
            return true;
        }
        if (!Key.Same(key) || now < Seen || now - Began > 14000 || !Forward(Latest.Thane, marks.Thane) ||
            !Forward(Latest.Baron, marks.Baron) || !Forward(Latest.IncomingThane, marks.IncomingThane) ||
            !Forward(Latest.IncomingBaron, marks.IncomingBaron) ||
            !Continuous(Exposure.Thane, marks.Thane, marks.IncomingThane, now - Began) ||
            !Continuous(Exposure.Baron, marks.Baron, marks.IncomingBaron, now - Began))
            return Reset();
        Latest = marks;
        Seen = now;
        return true;
    }

    bool CanAttempt(Id now) const
    {
        return Began && now >= Seen && now - Began <= 14000 && Attempts < 2 &&
               (!Attempts || (now >= Attempted && now - Attempted >= 1500));
    }
    bool Attempt(Id now)
    {
        if (!CanAttempt(now))
            return false;
        Attempted = now;
        ++Attempts;
        return true;
    }
    bool Reset()
    {
        *this = {};
        return false;
    }
};

// Native waypoints [2],[8] are ~60 yards apart. Close to within
// mutual taunt range and return to each tank's own lane after handoff.
inline Point FrontSeat(bool main, bool approach)
{
    if (approach)
        return main ? Point{2556.6f, -3000.5f, 241.35f} : Point{2570.2f, -2986.1f, 241.35f};
    return main ? Point{2542.9f, -3015.0f, 241.35f} : Point{2583.9f, -2971.6f, 241.35f};
}

// spelldifficulty_dbc + spell_custom_attr + SpellEffects.cpp (share
// damage counts actual effect hits). Never infer a successful soak.
constexpr bool SoakMeteor(bool large, unsigned id, bool shared, float radius, bool frontDps, bool tankThreat,
                          bool stationary, float distance)
{
    return id == (large ? 57467u : 28884u) && shared && radius == 8.0f && frontDps && tankThreat && stationary &&
           distance > 5.0f && distance <= 76.0f;
}

}  // namespace NaxxHorsemen

#endif

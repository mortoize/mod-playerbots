/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ONY_PHASE_H
#define PLAYERBOTS_ONY_PHASE_H

#include <cstdint>
#include <optional>

namespace OnyxiaHelpers
{
// Kalimdor/OnyxiasLair/boss_onyxia.cpp: at 40% she still finishes a Fireball waypoint.
// POINT_LAND restores gravity. EVENT_PHASE_3_ATTACK restores aggressive reaction 2s later.
enum class Stage : std::uint8_t
{
    Unknown,
    Opening,
    Flight,
    Landing,
    Resumed
};

struct Observation
{
    std::uint64_t Boss = 0;
    Stage Phase = Stage::Unknown;
};

inline Stage ClassifyStage(bool flying, bool passive, bool aggressive, float health)
{
    if (!(health > 0.0f && health <= 100.0f) || (passive && aggressive))
        return Stage::Unknown;
    if (flying)
        return passive ? Stage::Flight : Stage::Unknown;
    if (health <= 40.0f)
        return passive ? Stage::Landing : (aggressive ? Stage::Resumed : Stage::Unknown);
    return aggressive ? Stage::Opening : Stage::Unknown;
}

// Reset only with the containing pull. Missing observers cannot manufacture another transition.
class LandingWindow
{
public:
    bool Observe(Observation view)
    {
        if (!view.Boss || _consumed)
            return false;
        if (view.Phase == Stage::Flight)
            _airborne = view.Boss;
        if (_airborne && (_airborne != view.Boss || view.Phase == Stage::Opening))
            _airborne = 0;
        if (view.Phase != Stage::Resumed || _airborne != view.Boss)
            return false;
        _consumed = true;
        return true;
    }

    std::uint64_t RecipientBoss() const { return _consumed ? _airborne : 0; }

private:
    std::uint64_t _airborne = 0;
    bool _consumed = false;
};

enum class Assignment : std::uint8_t
{
    MainTank,
    OffTank,
    Melee,
    Ranged,
    Healer
};

enum class Objective : std::uint8_t
{
    None,
    Boss,
    Guard,
    Whelp
};

enum class AddState : std::uint8_t
{
    Absent,
    Tanked,
    Loose
};

// Policy for existing engaged targets only. Tanks split when both add types are present.
// The MT resumes boss duty as soon as she touches down, including the 2s passive interval.
inline Objective ChooseObjective(Stage stage, Assignment role, AddState guard, AddState whelp)
{
    if (stage == Stage::Unknown || stage == Stage::Opening || role == Assignment::Healer)
        return Objective::None;
    if (role == Assignment::MainTank)
    {
        if (stage != Stage::Flight)
            return Objective::Boss;
        if (whelp != AddState::Absent)
            return Objective::Whelp;
    }
    // During flight the other tank owns whelps. After touchdown the main
    // tank must pick up the boss and the off-tank also covers loose whelps.
    if (role == Assignment::OffTank && stage == Stage::Flight && guard != AddState::Absent)
        return Objective::Guard;
    if (guard == AddState::Loose)
        return Objective::Guard;
    if (whelp == AddState::Loose)
        return Objective::Whelp;
    if (role == Assignment::Ranged)
        return Objective::None;
    return guard != AddState::Absent ? Objective::Guard
                                     : (whelp != AddState::Absent ? Objective::Whelp : Objective::None);
}

// boss_onyxia.cpp JustSummoned: a new 36561 attacks the nearest unit.
// The first assistant may take an already engaged guard from a non-tank.
// The main tank remains on whelps in flight and on the boss after landing.
struct GuardPickup
{
    Stage Phase;
    unsigned Difficulty;
    unsigned Members;
    int Assistant;
    bool HasMain;
    bool MainIsOccupiedByActor;
    bool TankVictim;
    bool MatchedThreat;
    bool Reserved;
    bool Available;
};

constexpr bool GuardMayTaunt(GuardPickup const& x)
{
    return (x.Phase == Stage::Flight || x.Phase == Stage::Landing || x.Phase == Stage::Resumed) && x.Difficulty <= 1 &&
           x.Members >= 3 && x.Members <= (x.Difficulty ? 25u : 10u) && x.Assistant == 0 && x.HasMain &&
           !x.MainIsOccupiedByActor && !x.TankVictim && x.MatchedThreat && !x.Reserved && x.Available;
}

constexpr bool GuardClaimedByCast(bool pending, bool directTaunt, bool targetsGuard, bool righteousDefense,
                                  bool targetsVictim)
{
    // 31789 uses a friendly recipient, not the mob's GUID.
    return pending && ((directTaunt && targetsGuard) || (righteousDefense && targetsVictim));
}

struct BreathRefuge
{
    float X;
    float Y;
    float Z;

    constexpr float DistanceSquared(float x, float y) const { return (X - x) * (X - x) + (Y - y) * (Y - y); }
};

// Kalimdor/OnyxiasLair/boss_onyxia.cpp OnyxiaMoveData pairs opposite casts.
// Keep the original module's two refuges per axis. A queued movement action
// must recheck the current spell before it can interrupt an ongoing heal.
constexpr std::optional<BreathRefuge> BreathDestination(std::uint32_t spell, bool casting, float x, float y)
{
    if (!casting)
        return std::nullopt;

    auto nearest = [x, y](BreathRefuge a, BreathRefuge b) -> std::optional<BreathRefuge>
    {
        float const da = a.DistanceSquared(x, y);
        float const db = b.DistanceSquared(x, y);
        if (!(da > 25.0f && db > 25.0f))
            return std::nullopt;
        return da <= db ? a : b;
    };

    switch (spell)
    {
        case 17086:
        case 18351:
            return nearest({-10.0f, -180.0f, -87.0f}, {-20.0f, -250.0f, -88.0f});
        case 18576:
        case 18609:
            return nearest({20.0f, -210.0f, -85.5f}, {-75.0f, -210.0f, -83.4f});
        case 18584:
        case 18617:
            return nearest({-60.0f, -195.0f, -85.0f}, {10.0f, -240.0f, -85.9f});
        case 18596:
        case 18564:
            return nearest({7.0f, -185.0f, -86.2f}, {-60.0f, -240.0f, -85.2f});
        default:
            return std::nullopt;
    }
}

// Paired SpellDifficulty.dbc records 1242 and 1262.
inline bool Fireball(std::uint32_t spell, std::uint32_t difficulty)
{
    return (difficulty == 0 && spell == 18392) || (difficulty == 1 && spell == 68926);
}

inline bool IgniteWeapon(std::uint32_t spell, std::uint32_t difficulty)
{
    return (difficulty == 0 && spell == 68959) || (difficulty == 1 && spell == 68964);
}
}  // namespace OnyxiaHelpers

#endif

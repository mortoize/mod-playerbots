/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_DRAKE_DAMAGE_H
#define PLAYERBOTS_PVE_UK_DRAKE_DAMAGE_H

#include <algorithm>
#include <cmath>

#include "PveGroundPath.h"
#include "PveUkForgeDamage.h"
#include "PveUkForgeHealing.h"

namespace PlayerbotPve
{
// Paired utgarde_keep.cpp Reset / UpdateAI. Earliest event times, including the
// horizon endpoint. Spell blocking, movement and missed attacks can reduce counts.
struct PveUkDrakeEvents
{
    std::uint32_t Rends = 0;
    std::uint32_t RendTicks = 0;
    std::uint32_t Breaths = 0;
    std::uint32_t Knocks = 0;
    std::uint32_t Throws = 0;
    std::uint32_t Strikes = 0;
    std::uint32_t PhysicalDebuffMs = 0;
};

inline std::optional<PveUkDrakeEvents> CountPveUkDrakeEvents(std::uint32_t entry, std::uint32_t horizon)
{
    if (!horizon || horizon > 120000 || (entry != 24083 && entry != 24082))
        return std::nullopt;
    auto count = [horizon](unsigned first, unsigned interval)
    { return horizon < first ? 0u : 1u + (horizon - first) / interval; };
    PveUkDrakeEvents result;
    if (entry == 24083)
    {
        result.Breaths = count(5500, 11000);
        result.Knocks = count(3500, 7000);
        result.Rends = count(2000, 15000);
        for (unsigned i = 0; i < result.Rends; ++i)
            result.RendTicks += std::min(5u, (horizon - 2000 - i * 15000) / 3000);
    }
    else
    {
        // db_world smart_scripts 24082 events 2,4,17. Independent opportunity
        // envelopes: the opener plus 8-25y throws cannot all coincide with melee.
        result.Throws = 1 + count(0, 2300);
        result.Strikes = count(2000, 8000);
        for (unsigned i = 0; i < result.Strikes; ++i)
            result.PhysicalDebuffMs += std::min(5000u, horizon - 2000 - i * 8000);
    }
    return result;
}

struct PveUkDrakeStage
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    std::uint32_t HorizonMs = 0;
    PveUkDrakeEvents Events;
    std::uint32_t ResetMs = 0;
    std::uint32_t SwingOpportunities = 0;
    std::uint32_t RageSwingOpportunities = 0;
    std::uint32_t ArmoredWhiteMaximum = 0;
    std::uint64_t WhiteStage = 0;
    std::uint64_t FireStage = 0;
    std::uint64_t RendBase = 0;
    std::uint64_t ThrowStage = 0;
    std::uint32_t KnockWeaponBonus = 0;
    std::uint32_t StrikeWeaponPercent = 0;
};

// The normal 49722 knockback uses 7.5 horizontal and at most 18.7 vertical
// speed (Spell::EffectKnockBack). MotionMaster::MoveKnockbackFrom uses
// 2 * speedZ * speedXY / gravity = 14.54 yd on level ground. Reserve 16 yd
// per opportunity. Three or more displacements exceed the 40 yd clearance scan.
inline std::optional<std::array<float, 3>> PveUkDrakeRearPoint(std::array<float, 3> const& tank,
                                                               std::array<float, 3> const& source, std::uint32_t knocks)
{
    auto dx = tank[0] - source[0], dy = tank[1] - source[1];
    auto distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 1 || distance > 40 || !std::isfinite(tank[2] - source[2]) ||
        std::abs(tank[2] - source[2]) > 1 || knocks > 2)
        return std::nullopt;
    auto length = 16.0f * knocks;
    return std::array{tank[0] + length * dx / distance, tank[1] + length * dy / distance, tank[2]};
}

// A moving drake may turn in either direction. Keep allies outside even a
// full turn of its 15 yd breath (also covers the 10 yd radial knock) along
// the entire chase and displacement line, with one yard of tracking margin.
inline bool PveUkDrakeSupportOutside(std::array<float, 3> const& source, std::array<float, 3> const& rear,
                                     std::array<float, 3> const& ally, float combinedReach)
{
    auto dx = rear[0] - source[0], dy = rear[1] - source[1];
    auto square = dx * dx + dy * dy;
    if (!std::isfinite(square) || square < 1 || !std::isfinite(combinedReach) || combinedReach <= 0 ||
        !std::isfinite(ally[2] - source[2]) || std::abs(ally[2] - source[2]) > 2)
        return false;
    auto t = std::clamp(((ally[0] - source[0]) * dx + (ally[1] - source[1]) * dy) / square, 0.0f, 1.0f);
    auto distance = std::hypot(ally[0] - source[0] - t * dx, ally[1] - source[1] - t * dy);
    return std::isfinite(distance) && distance > 16.0f + combinedReach;
}

// Four adjacent, distinct support slots on one side of the swept line.
// The midpoint minimises the larger endpoint distance. Reserve a yard for
// native arrival tolerance beyond the all-facing exclusion radius.
inline std::optional<std::array<float, 3>> PveUkDrakeSpreadSlot(std::array<float, 3> const& source,
                                                                std::array<float, 3> const& rear, float combinedReach,
                                                                unsigned slot, int side)
{
    auto dx = source[0] - rear[0], dy = source[1] - rear[1];
    auto distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 1 || distance > 72 || slot >= 4 || (side != 1 && side != -1) ||
        !std::isfinite(combinedReach) || combinedReach <= 0 || combinedReach > 12 ||
        !std::isfinite(source[2] - rear[2]) || std::abs(source[2] - rear[2]) > 1)
        return std::nullopt;
    auto lateral = side * (17.25f + combinedReach + (slot / 2) * 1.5f);
    auto along = slot % 2 ? 0.75f : -0.75f;
    return std::array{(source[0] + rear[0]) * 0.5f + (along * dx - lateral * dy) / distance,
                      (source[1] + rear[1]) * 0.5f + (along * dy + lateral * dx) / distance, rear[2]};
}

// Conditional stress estimate using the native stage maxima. Include a second
// copy of physical and spell hits for crits. No dodge, block or dispel credit.
inline std::optional<double> PveUkDrakeIncoming(PveUkDrakeStage const& stage)
{
    auto events = CountPveUkDrakeEvents(stage.Source.Entry, stage.HorizonMs);
    if (!events || stage.Source.Entry != 24083 || !stage.Guid || !stage.ResetMs || !stage.ArmoredWhiteMaximum ||
        stage.KnockWeaponBonus != 30 || stage.SwingOpportunities != 1 + stage.HorizonMs / stage.ResetMs ||
        stage.RageSwingOpportunities != stage.SwingOpportunities ||
        stage.WhiteStage != std::uint64_t{stage.ArmoredWhiteMaximum} * stage.SwingOpportunities ||
        events->Knocks != stage.Events.Knocks || events->Breaths != stage.Events.Breaths ||
        events->RendTicks != stage.Events.RendTicks || bool(events->Breaths) != bool(stage.FireStage) ||
        bool(events->RendTicks) != bool(stage.RendBase))
        return std::nullopt;
    double knock = (double(stage.ArmoredWhiteMaximum) + stage.KnockWeaponBonus) * events->Knocks;
    return 2.0 * (stage.WhiteStage + knock + stage.FireStage + stage.RendBase);
}

struct PveUkDrakeWatch
{
    std::uint64_t Blocker = 0;
    Milliseconds Since = 0;
    Milliseconds Last = 0;

    bool Observe(std::uint64_t blocker, Milliseconds now)
    {
        if (!blocker || !now || Blocker != blocker || !Last || now < Last || now - Last > 1500)
            Since = now;
        Blocker = blocker;
        Last = now;
        return blocker && Since && now - Since >= 6000;
    }
};

struct PveUkDrakePull
{
    std::vector<std::uint32_t> Focus;
    std::optional<PveUkForgeDamageEstimate> Damage;
    std::optional<PveUkForgeHealing> Healing;
    std::vector<PveUkDrakeStage> Stages;
    std::vector<PveActorIdentity> RadialExposure;
    std::vector<PveActorIdentity> BreathReach;
    std::optional<PveGroundPathObservation> ContactPath;
    Readiness SupportGeometry = Readiness::Unknown;
    std::string_view Reason = "source";
};

// Exact empty native vehicle kit only. Never treats a passenger or the special upper drake as trash.
bool IsPveUnriddenUkDrake(Creature const& source);
bool IsPveUkDrakeDamageSource(Creature const& source, std::uint32_t phase);
std::optional<PveUkDrakeStage> ObservePveUkDrakeStage(Creature& source, Player& tank, std::uint32_t phase,
                                                      std::uint32_t horizon, bool handlerPresent);
std::optional<PveUkForgeDamageEstimate> ObservePveUkDrakeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

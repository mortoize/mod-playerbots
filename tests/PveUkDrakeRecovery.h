/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TESTS_PVE_UK_DRAKE_RECOVERY_H
#define PLAYERBOTS_TESTS_PVE_UK_DRAKE_RECOVERY_H

#include <cmath>
#include <optional>

#include "PveUkDrakeDamage.h"

namespace PlayerbotPve
{
// Timing study only. utgarde_keep.cpp EVENT_KNOCKAWAY schedules the next event
// at least 7s after dispatch. Include an explicit second for reaction and settling.
// No promise of command latency, preserved facing, threat or uninterrupted movement.
inline std::optional<unsigned> UkReturnCycleMs(double flightSeconds, double length, double runSpeed)
{
    if (!std::isfinite(flightSeconds) || flightSeconds <= 0 || flightSeconds > 2.0 || !std::isfinite(length) ||
        length <= 0 || length > 16 || !std::isfinite(runSpeed) || runSpeed < 1 || runSpeed > 30)
        return std::nullopt;
    return 1000u + static_cast<unsigned>(std::ceil(1000 * flightSeconds)) +
           static_cast<unsigned>(std::ceil(1000 * length / runSpeed));
}

struct UkHeldInterval
{
    unsigned Before, Held, After;
};

// Hypothesis only: a native 12826 lands by 2s and holds until the drake falls.
// Preserve both transitions and the original 3s damage startup; no healer,
// caster uptime or mana credit. Cover a ready strike or throw immediately on
// release by replaying the handler with 2s of extra opportunities (SmartAI 2/4/17).
inline std::optional<UkHeldInterval> UkHeldWindow(unsigned first, unsigned total, unsigned application,
                                                  unsigned heldFor)
{
    if (application < 1500 || application > PveUkOpeningPartyEstimate{}.DamageStartupMs || first <= application ||
        first >= total || total > 120000 || heldFor > 50000 || heldFor < first - application || total - first > 118000)
        return std::nullopt;
    return UkHeldInterval{application, first - application, total - first + 2000};
}

struct UkHeldComparison
{
    UkHeldInterval Interval;
    double Early, Drake, Released;
    double Total() const { return Early + Drake + Released; }
};

inline std::optional<UkHeldComparison> UkHeldPressure(Creature& drake, Creature& handler, Player& tank,
                                                      std::uint32_t phase, PveUkForgeDamageEstimate const& damage)
{
    auto exposure = ObservePveUkFocusExposure(drake, handler, tank, phase, damage);
    if (!exposure)
        return std::nullopt;
    auto window = UkHeldWindow(exposure->FirstMs, exposure->HorizonMs, 2000, 50000);
    if (!window)
        return std::nullopt;
    auto pressure = [&](unsigned ms) -> std::optional<double>
    {
        auto stage = ObservePveUkDrakeStage(handler, tank, phase, ms, true);
        auto raw = stage ? PveUkHandlerIncoming(*stage) : std::nullopt;
        if (!raw)
            return std::nullopt;
        return *raw - ObservePveUkPressureCorrection(handler, tank, *stage);
    };
    auto early = pressure(window->Before);
    auto after = pressure(window->After);
    if (!early || !after || !std::isfinite(*early) || !std::isfinite(*after) || *early <= 0 || *after <= 0)
        return std::nullopt;
    // Focus exposure includes full 43664 haste while the drake lives and post-death Rend ticks.
    return UkHeldComparison{*window, *early, exposure->First, *after};
}
}  // namespace PlayerbotPve
#endif

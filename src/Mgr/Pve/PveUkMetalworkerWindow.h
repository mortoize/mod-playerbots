/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_METALWORKER_WINDOW_H
#define PLAYERBOTS_PVE_UK_METALWORKER_WINDOW_H

#include <cstdint>
#include <optional>
#include <span>

#include "PveNpcCombatInput.h"

namespace PlayerbotPve
{
// Continuous-engagement opportunity envelope at fixed qualified current source/target modifiers.
// No hit guarantee, future modifier lifetime, complete physical/HP/capacity or pull authority.
struct PveUkMetalworkerWindow
{
    std::uint32_t HorizonMs = 0;
    std::uint32_t MinimumMainhandIntervalMs = 0;
    std::uint32_t MainhandOpportunities = 0;
    // Reset-only own-Enrage/current cadence; no parry-frequency or avoidance distribution.
    std::uint32_t NominalMainhandOpportunities = 0;
    std::uint32_t NominalFieryProcOpportunities = 0;
    std::uint32_t PhysicalStagePerSwingUpper = 0;
    std::uint64_t ConditionalPhysicalStageDamage = 0;
    std::optional<double> NominalPhysicalStageDamage;
    std::uint32_t SunderCastOpportunities = 0;
    std::uint32_t SharedSunderCastOpportunities = 0;
    std::uint8_t ArmorSourceCasters = 1;
    std::uint32_t SunderProcOpportunities = 0;
    std::uint32_t MaximumFieryProcOpportunities = 0;
    std::uint8_t MaximumSunderStacks = 0;
    std::uint32_t MinimumConditionalArmor = 0;
    PveNpcFireSpellDamageStage CurrentFireStage;
    // Current noncritical Done/Taken stage only; no crit/resist/absorb or final HP envelope.
    std::uint64_t ConditionalFireStageDamage = 0;
    std::uint64_t NominalFireStageDamage = 0;
    float NativeFireDoneCritPercent = 0.0f;
    float NativeFireTakenCritPercent = 0.0f;
    float FireCriticalChanceUpperPercent = 0.0f;
    std::uint32_t FireCriticalStagePerProc = 0;
    std::uint64_t ConditionalFireStageDamageWithCritical = 0;
    double NominalFireStageDamageWithCritical = 0.0;
};

std::optional<PveUkMetalworkerWindow> ObservePveUkMetalworkerWindow(Creature& caster, Player& target,
                                                                    std::uint32_t phase, std::uint32_t horizonMs);
// Supplied shared-Sunder source set is recaptured for this horizon; this is not exact encounter coverage.
// All supplied sources must have no pending native spell; no pending work is forecast here.
std::optional<PveUkMetalworkerWindow> ObservePveUkMetalworkerCohortWindow(Creature& caster, Player& target,
                                                                          std::span<Creature* const> armorSources,
                                                                          std::uint32_t phase, std::uint32_t horizonMs);

}  // namespace PlayerbotPve

#endif

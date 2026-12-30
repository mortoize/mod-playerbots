/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_METALWORKER_POTENTIAL_H
#define PLAYERBOTS_PVE_UK_METALWORKER_POTENTIAL_H

#include "PveNpcCombatInput.h"

namespace PlayerbotPve
{
// Source-qualified current stored weapon and a recalculated full-time own-Enrage alternative.
// This is a fixed-snapshot weapon/cadence alternative, not a cast schedule or full damage/capacity proof.
struct PveUkMetalworkerEnragePotential
{
    PveNpcMainhandWeaponInput CurrentWeapon;
    std::array<float, 2> EnragedWeapon{};
    std::array<float, 2> StoredWeapon{};
    float MaximumWeaponDamage = 0.0f;
    std::uint32_t EnragedResetIntervalMs = 0;
    bool EnrageActive = false;
};

// Only original SmartAI/source-qualified own FieryWeapon and optional own Enrage are accepted.
// No target mitigation, Sunder/proc opportunities, parry haste, other NPCs or pull permission.
std::optional<PveUkMetalworkerEnragePotential> ObservePveUkMetalworkerEnragePotential(Creature& caster,
                                                                                      std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

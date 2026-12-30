/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_WEAPONSMITH_WINDOW_H
#define PLAYERBOTS_PVE_UK_WEAPONSMITH_WINDOW_H

#include <array>
#include <cstdint>
#include <optional>

class Creature;
class Player;

namespace PlayerbotPve
{
struct PveNpcControlDurationInput
{
    std::uint32_t Spell = 0;
    std::uint32_t Mechanic = 0;
    std::uint32_t OriginalDurationMs = 0;
    // Before diminishing, at current qualified target modifiers; no future modifier stability claim.
    std::uint32_t CurrentPreDiminishingMaximumMs = 0;
};

std::optional<std::array<PveNpcControlDurationInput, 2>> ObservePveUkWeaponsmithControlDurations(Creature& caster,
                                                                                                 Player const& target,
                                                                                                 std::uint32_t phase);

// At most one replacement consumes each white-swing slot. Lower-value replacements may be omitted
// for an upper budget. No actual hit, queue scheduling or cast permission is implied.
std::uint64_t PreviewPveWeaponReplacementWork(std::uint32_t slots, std::uint32_t whitePerSlot,
                                              std::array<std::uint32_t, 2> opportunities,
                                              std::array<std::uint32_t, 2> replacementPerSlot);

struct PveUkWeaponsmithWindow
{
    std::uint32_t HorizonMs = 0;
    std::uint32_t MinimumConditionalArmor = 0;
    std::uint32_t MinimumMainhandIntervalMs = 0;
    std::uint32_t MainhandOpportunities = 0;
    std::uint32_t NominalMainhandOpportunities = 0;
    std::array<std::uint32_t, 3> CastOpportunities{};
    std::uint32_t PhysicalStagePerWhiteUpper = 0;
    std::array<std::uint32_t, 2> PhysicalStagePerReplacementUpper{};
    std::uint64_t ConditionalPhysicalStageDamage = 0;
    std::optional<double> NominalPhysicalStageDamage;
    std::uint32_t MaximumSecondaryCleaveOpportunities = 0;
    std::array<PveNpcControlDurationInput, 2> ControlDurations{};
    std::uint32_t MaximumActionLostMs = 0;
    std::uint32_t MaximumMainhandLostMs = 0;
};

// One supplied recipient and explicit hypothetical armor<=current armor, fixed current other modifiers.
// No complete encounter/target geometry, future modifier lifetime, workload/capacity or pull authority.
std::optional<PveUkWeaponsmithWindow> ObservePveUkWeaponsmithWindow(Creature& caster, Player& target,
                                                                    std::uint32_t phase, std::uint32_t horizonMs,
                                                                    std::uint32_t minimumConditionalArmor);
}  // namespace PlayerbotPve

#endif

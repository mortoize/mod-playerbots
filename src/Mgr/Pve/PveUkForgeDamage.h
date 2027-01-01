/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_FORGE_DAMAGE_H
#define PLAYERBOTS_PVE_UK_FORGE_DAMAGE_H

#include <array>
#include <span>

#include "PveRunMapStore.h"

class Creature;
class Player;
class SpellInfo;

namespace PlayerbotPve
{
Readiness ObservePveUkFrostboltTarget(Player const& caster, Creature& recipient, SpellInfo const& info,
                                      PveReadinessSnapshot const& snapshot);

struct PveUkForgeDamageTarget
{
    std::uint64_t Guid = 0;
    std::uint32_t Health = 0;
    std::array<std::uint32_t, 3> MinimumDamage{};
};

// Conditional Frostbolt budget only. Range, threat, future modifiers and party survival need separate checks.
struct PveUkForgeDamageEstimate
{
    std::uint32_t HorizonMs = 0;
    std::uint64_t EnemyHealth = 0;
    Readiness State = Readiness::Unknown;
    std::vector<PveUkOpeningDamageContribution> Damage;
    std::vector<std::uint32_t> DefeatAtMs;
};

enum class PveUkBoltPolicy
{
    Focus,
    Forge
};

std::optional<PveUkForgeDamageEstimate> EstimatePveUkForgeDamage(
    std::span<PveUkOpeningDamageContribution const> casters, std::span<PveUkForgeDamageTarget const> targets,
    PveUkBoltPolicy policy = PveUkBoltPolicy::Focus);

// Instance thread only. Supply validated forge damage sources in focus order and five fresh aligned snapshots.
std::optional<PveUkForgeDamageEstimate> ObservePveUkForgeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

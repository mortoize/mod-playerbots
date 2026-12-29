/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_DAMAGE_WORKLOAD_H
#define PLAYERBOTS_PVE_DAMAGE_WORKLOAD_H

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace PlayerbotPve
{
struct PveReadinessSnapshot;

enum class PveDamageMitigation : std::uint8_t
{
    Unknown,
    // Explicit ordinary NPC armor baseline: no armor penetration/ignore or additional damage modifiers.
    Armor,
    // Full caller-supplied damage; no armor, resistance, absorb or immunity credit.
    Unmitigated
};

struct PveIncomingHitWork
{
    std::uint32_t DamagePerHit = 0;
    std::uint32_t Hits = 0;
    std::uint32_t AttackerLevel = 0;
    PveDamageMitigation Mitigation = PveDamageMitigation::Unknown;
};

struct PveDamageWorkloadPolicy
{
    std::vector<PveIncomingHitWork> Hits;
    std::uint8_t RemainingHealthPercent = 0;
};

struct PveDamageWorkloadCost
{
    std::uint64_t RawDamage = 0;
    std::uint64_t IncomingDamage = 0;
};

// Checked simple NPC baseline, with the native per-hit float/clamp/ceil order.
// Caller establishes armor eligibility; no armor-ignore, future mitigation or capacity credit.
std::optional<std::uint32_t> PreviewPveArmorReducedDamage(std::uint32_t damage, std::uint32_t attackerLevel,
                                                          std::uint32_t armor);

// Explicit workload arithmetic at copied current armor. Per-hit damage/count and mitigation eligibility
// belong to the caller; no boss attack model, crit distribution, swing timing, healing, cooldown,
// avoidance, future armor/buff stability or complete performance capacity is inferred.
// Armor-ignoring or unsupported attacks must use Unmitigated or remain Unknown.
std::optional<PveDamageWorkloadCost> EstimatePveDamageWorkloadCost(PveReadinessSnapshot const& snapshot,
                                                                   std::span<PveIncomingHitWork const> demands);
}  // namespace PlayerbotPve

#endif

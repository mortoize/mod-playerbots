/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HEROISM_COVERAGE_POLICY_H
#define PLAYERBOTS_HEROISM_COVERAGE_POLICY_H

#include <span>

#include "GroupSupportModel.h"

class Player;
class Unit;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;

constexpr bool IsHeroismSpell(std::uint32_t spell) { return spell == 32182 || spell == 2825; }

// The native per-player 600s debuffs outlast the 120s planning horizon. Reserve
// the group from assignment to the cast deadline, even for different subgroups
// or staggered orders. After that, only real recipient auras demonstrate lockout.
inline ResourceKey HeroismGroupKey(std::uint64_t group)
{
    return {0, ResourceKind::TargetAura, SupportResourceForSpell(32182), group};
}

inline ResourceClaim HeroismOrder(std::uint64_t group, TimeWindow cast, Milliseconds now)
{
    return {HeroismGroupKey(group), {std::min(cast.Begin, now), cast.End}};
}

enum class HeroismStatus : std::uint8_t
{
    Available,
    Active,
    Locked
};

HeroismStatus ObserveHeroismStatus(Unit const& member);

// The AI must cover its caster and at least one other eligible player. For an
// untargeted group order, save the cooldown unless a majority of nearby players can benefit.
// An explicit list instead requires every named recipient, including human players.
struct HeroismCoverage
{
    unsigned Nearby = 0;
    unsigned Available = 0;
    unsigned RequiredAvailable = 0;
    bool HasCaster = false;
    bool Active = false;

    void Observe(HeroismStatus status, bool caster, bool required)
    {
        ++Nearby;
        Active |= status == HeroismStatus::Active;
        if (status != HeroismStatus::Available)
            return;
        ++Available;
        HasCaster |= caster;
        RequiredAvailable += required;
    }

    bool Allows(std::size_t required) const
    {
        return !Active && HasCaster && Available >= 2 && RequiredAvailable == required &&
               (required || Available * 2 > Nearby);
    }
};

bool CanDeliverHeroism(Player& caster, std::uint32_t spell, GroupRosterSnapshot const& roster,
                       std::span<std::uint64_t const> recipients);
}  // namespace PlayerbotPve

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_CHANNEL_COVERAGE_POLICY_H
#define PLAYERBOTS_CHANNEL_COVERAGE_POLICY_H

#include <span>

#include "GroupSupportModel.h"

class Player;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
class SupportReservations;

inline AbilityFamily SupportChannelFamily(std::uint32_t spell)
{
    switch (SupportResourceForSpell(spell))
    {
        case 64843:
            return AbilityFamily::DivineHymn;
        case 64901:
            return AbilityFamily::HymnOfHope;
        case 48447:
            return AbilityFamily::Tranquility;
        default:
            return AbilityFamily::Unknown;
    }
}

inline bool IsSharedChannel(AbilityFamily family)
{
    return family == AbilityFamily::Tranquility || family == AbilityFamily::DivineHymn ||
           family == AbilityFamily::HymnOfHope;
}

// Paired spell_priest.cpp selects up to three raid members on each 64844 / 64904 pulse.
// Spell.dbc Tranquility pulses use TARGET_UNIT_DEST_AREA_PARTY. Bits 0..7 represent healing
// coverage in each subgroup. Mana coverage is independent. Local cast/GCD keys have a nonzero actor.
inline ResourceKey ChannelCoverageKey(std::uint64_t group, AbilityFamily family, unsigned subgroup)
{
    if (!group || !IsSharedChannel(family) || subgroup >= 8)
        return {};
    unsigned mask = family == AbilityFamily::HymnOfHope   ? 256u
                    : family == AbilityFamily::DivineHymn ? 255u
                                                          : 1u << subgroup;
    return {0, ResourceKind::Channel, mask, group};
}

inline bool IsChannelCoverageKey(ResourceKey const& key)
{
    return key.Kind == ResourceKind::Channel && !key.ActorGuid && key.TargetGuid && key.Value &&
           (key.Value == 255 || (key.Value <= 256 && !(key.Value & (key.Value - 1))));
}

inline bool SameChannelCoverage(ResourceKey const& a, ResourceKey const& b)
{
    return IsChannelCoverageKey(a) && IsChannelCoverageKey(b) && a.TargetGuid == b.TargetGuid && (a.Value & b.Value);
}

// Latest possible start is End - 1. EffectWindow may include observer slack after the channel.
inline std::optional<ResourceClaim> ChannelOrder(std::uint64_t group, AbilityFamily family, unsigned subgroup,
                                                 TimeWindow starts, Milliseconds occupancy)
{
    auto key = ChannelCoverageKey(group, family, subgroup);
    if (!key.IsValid() || !starts.IsValid() || !occupancy || occupancy > 120000 ||
        starts.End - 1 > std::numeric_limits<Milliseconds>::max() - occupancy)
        return {};
    return ResourceClaim{key, {starts.Begin, starts.End - 1 + occupancy}};
}

// Paired Spell.dbc: the 44203..48445 party pulses have 30 yards,
// raid pulses 64844 and 64904 have 40. These are selection limits only.
inline bool ChannelReach(AbilityFamily family, unsigned subgroup, unsigned member, float distance)
{
    if (!IsSharedChannel(family) || subgroup >= 8 || member >= 8 || !(distance >= 0))
        return false;
    return family == AbilityFamily::Tranquility ? subgroup == member && distance <= 30 : distance <= 40;
}

// These thresholds apply to spontaneous class actions only. Explicit
// assignments use their named recipients and the native cast policy.
struct ChannelDemand
{
    unsigned Wounded = 0;
    unsigned Low = 0;
    unsigned Critical = 0;
    bool Allows(AbilityFamily family, bool healer) const
    {
        if (family == AbilityFamily::HymnOfHope)
            return !healer || (!Critical && Low < 2);
        return (family == AbilityFamily::DivineHymn || family == AbilityFamily::Tranquility) && Wounded >= 2;
    }
};

bool CanScheduleChannel(Player& actor, GroupRosterSnapshot const& roster, ResourceClaim const& order,
                        std::span<std::uint64_t const> recipients, Milliseconds now);
void ReconcileLiveChannels(std::span<Player* const> members, GroupRosterSnapshot const& roster,
                           SupportReservations& ledger, Milliseconds now);
}  // namespace PlayerbotPve

#endif

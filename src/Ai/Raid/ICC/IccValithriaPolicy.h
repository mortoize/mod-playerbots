/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCVALITHRIAPOLICY_H
#define PLAYERBOTS_ICCVALITHRIAPOLICY_H

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

namespace IccValithriaPolicy
{
struct Healer
{
    std::uint64_t Guid;
    unsigned Preference;
    bool Outside;
    std::uint32_t ReachableTanks = 0;
};

inline std::size_t OutsideQuota(bool raid25) { return raid25 ? 2 : 1; }

inline bool CanFundNextHeal(std::uint32_t mana, std::optional<std::uint32_t> pending, std::uint32_t cost)
{
    return pending && *pending <= mana && cost <= mana - *pending;
}

inline bool CanLeaveOutside(std::size_t assigned, bool raid25, std::uint32_t required, std::uint32_t covered)
{
    return required && assigned == OutsideQuota(raid25) && (covered & required) == required;
}

inline std::set<std::uint64_t> AssignOutside(std::vector<Healer> healers, bool raid25,
                                             std::set<std::uint64_t> const& previous = {},
                                             std::uint32_t requiredTanks = 0)
{
    std::size_t const total = healers.size();
    std::size_t const quota = std::min<std::size_t>(OutsideQuota(raid25), total);
    std::erase_if(healers, [](Healer const& healer) { return !healer.Outside; });
    std::sort(healers.begin(), healers.end(),
              [&](Healer const& left, Healer const& right)
              {
                  return std::tuple(!previous.count(left.Guid), left.Preference, left.Guid) <
                         std::tuple(!previous.count(right.Guid), right.Preference, right.Guid);
              });
    // Keep an old owner only if this complement can still reach every observed tank.
    // The 25-player room may require one healer per flank, not two on the same side.
    if (requiredTanks)
    {
        for (auto const& first : healers)
        {
            if (!first.Guid || !(first.ReachableTanks & requiredTanks))
                continue;
            if (!raid25 && CanLeaveOutside(1, false, requiredTanks, first.ReachableTanks))
                return {first.Guid};
            if (raid25)
                for (auto const& second : healers)
                    if (second.Guid && second.Guid != first.Guid && (second.ReachableTanks & requiredTanks) &&
                        CanLeaveOutside(2, true, requiredTanks, first.ReachableTanks | second.ReachableTanks))
                        return {first.Guid, second.Guid};
        }
        return {};
    }
    std::set<std::uint64_t> result;
    for (Healer const& healer : healers)
    {
        if (result.size() == quota)
            break;

        result.insert(healer.Guid);
    }
    return result;
}

struct RaidPressure
{
    bool Injured = false;
    bool CriticalTank = false;
    unsigned Critical = 0;

    void Observe(bool tank, float health)
    {
        Injured |= health < (tank ? 85.0f : 75.0f);
        if (health < 35.0f)
        {
            CriticalTank |= tank;
            ++Critical;
        }
    }

    bool NeedsAllHealers() const { return CriticalTank || Critical >= 2; }
};

inline bool HealDragon(RaidPressure const& pressure, bool outsideDuty, bool covered, bool movingToPortal)
{
    if (movingToPortal || pressure.NeedsAllHealers())
        return false;

    return !pressure.Injured || (!outsideDuty && covered);
}

inline bool HumanClaim(bool selected, bool healer, float distance) { return selected || (healer && distance <= 2.0f); }

inline bool PortalUsable(bool heroic, std::uint32_t entry, bool clickable, bool unused)
{
    // npc_valithria_portalAI returns 0 for MISSED_PORTALS once a click succeeds.
    return entry == (heroic ? 38430u : 37945u) && clickable && unused;
}

inline bool MayEnterPortal(std::size_t outsideAvailable, std::size_t required, bool assignedOutside, bool raidEmergency)
{
    // outsideAvailable includes this portal candidate; the required healers must remain after entry.
    return !assignedOutside && !raidEmergency && required > 0 && outsideAvailable > required;
}
}  // namespace IccValithriaPolicy

#endif

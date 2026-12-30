/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCVALITHRIAPOLICY_H
#define PLAYERBOTS_ICCVALITHRIAPOLICY_H

#include <algorithm>
#include <cstdint>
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
};

inline std::set<std::uint64_t> AssignOutside(std::vector<Healer> healers, bool raid25,
                                             std::set<std::uint64_t> const& previous = {})
{
    std::size_t const total = healers.size();
    std::size_t const quota = std::min<std::size_t>(raid25 ? 2 : 1, total);
    std::erase_if(healers, [](Healer const& healer) { return !healer.Outside; });
    std::sort(healers.begin(), healers.end(),
              [&](Healer const& left, Healer const& right)
              {
                  return std::tuple(!previous.count(left.Guid), left.Preference, left.Guid) <
                         std::tuple(!previous.count(right.Guid), right.Preference, right.Guid);
              });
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

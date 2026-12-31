/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ONYXIA_WARDER_POLICY_H
#define PLAYERBOTS_PVE_ONYXIA_WARDER_POLICY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

class Player;
class SpellInfo;
class Unit;

namespace PlayerbotPve::OnyxiaWarder
{
// The warder can enter Heroic Throw range while the rear is still two
// short legs behind. Keep the existing shared destination protocol and
// require every member to pass the normal ground and aggro checks below.
inline bool RallyAtTank(bool inThrowRange, float farthest)
{
    return inThrowRange && std::isfinite(farthest) && farthest > 6.0f && farthest <= 12.0f;
}

// A tank's combat reach cannot extend a spell's centre-to-centre gate. A range
// penalty narrows this check. A bonus never extends the existing planning cap.
inline bool SpellInReach(float distance, float minimum, float maximum, std::optional<float> modifiedMaximum,
                         bool inMapRange, bool visible, bool friendly, bool facing)
{
    return inMapRange && visible && (friendly || facing) && std::isfinite(distance) && std::isfinite(minimum) &&
           std::isfinite(maximum) && minimum >= 0 && distance >= minimum && maximum > 0 && distance <= maximum &&
           modifiedMaximum && std::isfinite(*modifiedMaximum) && *modifiedMaximum > 0 && distance <= *modifiedMaximum;
}

// Current map-owner geometry only. The caller still checks class, rank, hostility, control and cast eligibility.
bool ObserveSpellReach(Player& caster, Unit& target, SpellInfo const& spell, bool friendly);

// Paired db_world creature, creature_addon and waypoint_data. 12552
// also patrols. The fourth warder is idle. Creature::InitEntry retains
// entry 12129 while changing the effective template on 25-player maps.
inline constexpr std::array<unsigned, 4> Nodes{147, 83, 75, 0};

inline bool Layout(unsigned spawn, unsigned entry, unsigned mode, unsigned effective, unsigned path, unsigned nodes)
{
    if (spawn < 12550 || spawn > 12553 || entry != 12129 || mode > 1 || effective != (mode ? 36572u : 12129u))
        return false;
    return nodes == Nodes[spawn - 12550] && path == (nodes ? spawn * 10 : 0);
}

struct Slot
{
    std::uint64_t Guid;
    bool Tank;
    bool Healer;
    bool Main;
};

// Match PveNativeRunBridge::PrimaryTank and Onyxia's 2/3/5 and 2/6/17 roster.
inline std::optional<std::array<std::uint64_t, 2>> Tanks(unsigned mode, std::span<Slot const> members)
{
    if (mode > 1 || members.size() != (mode ? 25u : 10u))
        return {};
    std::array<std::uint64_t, 2> tanks{};
    unsigned count = 0, heals = 0;
    std::uint64_t main = 0;
    for (std::size_t i = 0; i < members.size(); ++i)
    {
        auto const& m = members[i];
        if (!m.Guid || (m.Tank && m.Healer) || (m.Main && (!m.Tank || main)))
            return {};
        for (auto const& prev : members.first(i))
            if (prev.Guid == m.Guid)
                return {};
        if (m.Main)
            main = m.Guid;
        if (m.Tank)
        {
            if (count == 2)
                return {};
            tanks[count++] = m.Guid;
        }
        heals += m.Healer;
    }
    std::sort(tanks.begin(), tanks.end());
    if (count != 2 || heals != (mode ? 6u : 3u) || main != tanks[0])
        return {};
    return tanks;
}

// A conservative patrol sweep, separate from actual native attack or
// assistance. Unknown movement never counts as clear.
inline std::optional<bool> Sweep(float gap, float reach, float speed, unsigned delay)
{
    if (!std::isfinite(gap) || !std::isfinite(reach) || !std::isfinite(speed) || gap < 0 || reach < 0 || speed < 0 ||
        speed > 30 || delay > 10000)
        return {};
    return gap <= reach + speed * (1.0f + delay / 1000.0f);
}

// Highest immediate risk gets the single reserve. Do not promise a third tank.
inline unsigned Risk(bool nativeAttack, bool nativeAssist, bool proximity, bool patrolAssist)
{
    if (nativeAttack)
        return 3;
    if (nativeAssist)
        return 2;
    return proximity || patrolAssist ? 1 : 0;
}

inline std::optional<unsigned> Reserve(std::span<unsigned const> risks)
{
    std::optional<unsigned> best;
    for (unsigned i = 1; i < risks.size(); ++i)
        if (risks[i] && (!best || risks[i] > risks[*best]))
            best = i;
    return best;
}
}  // namespace PlayerbotPve::OnyxiaWarder

#endif

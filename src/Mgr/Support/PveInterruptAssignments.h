/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_INTERRUPT_ASSIGNMENTS_H
#define PLAYERBOTS_PVE_INTERRUPT_ASSIGNMENTS_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>

class PlayerbotAI;
class SpellInfo;
class Unit;

namespace PlayerbotPve
{
struct InterruptSource
{
    std::uint64_t Guid = 0;
    std::uint32_t Spell = 0;
    std::uintptr_t Cookie = 0;
    std::uint8_t Slot = 0;

    bool operator==(InterruptSource const&) const = default;
};

struct InterruptVolunteer
{
    std::uint64_t Guid = 0;
    std::uint64_t Session = 0;
    std::uint64_t Control = 0;
    std::uint64_t Spatial = 0;
    std::uint32_t Spell = 0;

    bool operator==(InterruptVolunteer const&) const = default;
};

// Owner-map only. The first ready class trigger becomes primary, the next distinct bot is backup.
// An accepted cast request is not evidence that the enemy's spell stopped.
class PveInterruptAssignments
{
public:
    bool Offer(InterruptSource source, InterruptVolunteer bot, std::uint64_t group, std::uint64_t revision,
               std::uint64_t now, bool late, bool execute);
    void Failed(InterruptSource source, InterruptVolunteer bot);
    void Retire(std::uint64_t source, std::uint8_t slot);
    void Expire(std::uint64_t now);

private:
    struct Pair
    {
        InterruptSource Source;
        InterruptVolunteer Primary;
        InterruptVolunteer Backup;
        std::uint64_t Group = 0;
        std::uint64_t Revision = 0;
        std::uint64_t LastSeen = 0;
        bool PrimaryTried = false;
        bool PrimaryFailed = false;
        bool BackupTried = false;
    };
    std::map<std::pair<std::uint64_t, std::uint8_t>, Pair> _casts;
};

bool IsInterruptClassSpell(std::string const& spell);
bool InterruptibleCreatureSpell(SpellInfo const& info, bool channel);
// nullopt leaves human, scripted, ungrouped and non-PvE behavior with the original action.
std::optional<bool> CoordinatePveInterrupt(PlayerbotAI& ai, Unit* enemy, std::string const& spell, std::uint32_t id,
                                           bool execute, bool healerAction = false);
}  // namespace PlayerbotPve

#endif

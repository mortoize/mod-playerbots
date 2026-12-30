/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICC_REAPER_WINDOW_H
#define PLAYERBOTS_ICC_REAPER_WINDOW_H

#include <cstdint>
#include <optional>

class Player;
class Unit;

namespace PlayerbotPve
{
struct IccReaperWindow
{
    std::uint64_t Boss;
    std::uint64_t Holder;
    std::uintptr_t AuraCookie;
    std::int64_t Applied;
    std::uint32_t Spell;
    std::uint32_t Remaining;

    bool Matches(IccReaperWindow const& current) const;
};

std::optional<IccReaperWindow> ObserveIccReaper(Unit& target);
bool HasIccInfest(Unit& target);
bool AutonomousIccReaperPair(Player& next, Player& current);
bool ProtectedForReaper(Unit& target, std::uint32_t remaining);
}  // namespace PlayerbotPve

#endif

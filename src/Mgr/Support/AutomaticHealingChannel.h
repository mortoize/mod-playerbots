/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_HEALING_CHANNEL_H
#define PLAYERBOTS_AUTOMATIC_HEALING_CHANNEL_H

#include <functional>
#include <span>
#include <vector>

#include "SupportCasterRotation.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
struct GroupRosterSnapshot;
struct SupportRequest;
class SupportReservations;

class AutomaticHealingChannel
{
public:
    using Submit = std::function<bool(PlayerbotAI&, SupportRequest const&)>;
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& ledger,
                Milliseconds now, Submit const& submit);

private:
    SupportCasterRotation _rotation;
};

struct HopeCandidate
{
    std::uint64_t Guid;
    std::uint32_t Mana;
    std::uint32_t Maximum;
    bool Healer;
    bool Covered;
};

std::vector<std::uint64_t> HopeRecipients(std::vector<HopeCandidate> members, std::uint32_t threshold);
bool HealingChannelStillNeeded(Player& actor, GroupRosterSnapshot const& roster, SupportTask const& task,
                               SupportReservations& ledger, Milliseconds now);
}  // namespace PlayerbotPve

#endif

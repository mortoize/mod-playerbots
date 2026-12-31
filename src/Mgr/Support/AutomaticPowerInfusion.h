/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AUTOMATIC_POWER_INFUSION_H
#define PLAYERBOTS_AUTOMATIC_POWER_INFUSION_H

#include <functional>
#include <span>

#include "SupportCasterRotation.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
class SupportReservations;
struct GroupRosterSnapshot;
struct SupportRequest;

class AutomaticPowerInfusion
{
public:
    using Submit = std::function<bool(PlayerbotAI&, SupportRequest const&)>;
    void Update(std::span<Player* const> players, GroupRosterSnapshot const& roster, SupportReservations& ledger,
                Milliseconds now, Submit const& submit);

private:
    SupportCasterRotation _rotation;
};

bool PowerInfusionConflict(Player& target);
bool AutomaticInfusionStillNeeded(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger,
                                  Milliseconds now);
}  // namespace PlayerbotPve

#endif

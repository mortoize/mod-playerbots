/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_REST_DELAY_H
#define PLAYERBOTS_PVE_REST_DELAY_H
#include <cstdint>
class Aura;
class Action;
class PlayerbotAI;
namespace PlayerbotPve
{
void TrackPveRestDelay(PlayerbotAI& ai, Action const& action);
void WakeCompletedPveRest(PlayerbotAI& ai);
void ObservePveRestAuraExpiry(PlayerbotAI& ai, Aura const& aura);
bool NeedsPveOwnedRestRenewal(PlayerbotAI& ai, std::uint8_t resource);
}  // namespace PlayerbotPve
#endif

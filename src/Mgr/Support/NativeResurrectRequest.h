/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NATIVE_RESURRECT_REQUEST_H
#define PLAYERBOTS_NATIVE_RESURRECT_REQUEST_H

#include "ObjectGuid.h"
#include "PveDeathOrigin.h"

class Player;

namespace PlayerbotPve
{
// Consume fresh world-owned membership/session values; resolve only the caster on the target owner map.
// An existing native offer is observed without granting permission to cast or move.
struct NativePartyResurrectOffer
{
    PveDeathOrigin Origin;
    std::uint64_t CasterGuid = 0;
    std::uint64_t CasterSessionEpoch = 0;
    std::uint32_t Spell = 0;
    bool operator==(NativePartyResurrectOffer const&) const = default;
};
// Original same-map native resurrection BeforeHit/AfterHit only. A pending old request cannot
// acquire a new receipt from a later ineffective cast. These value facts grant no action authority.
std::optional<NativePartyResurrectOffer> BeginNativePartyResurrectOffer(Player& target, Player& caster,
                                                                        std::uint32_t spell);
bool CommitNativePartyResurrectOffer(Player& target, Player& caster, NativePartyResurrectOffer const& source);
void RemoveNativePartyResurrectOffer(std::uint64_t guid, std::uint64_t aiEpoch);
ObjectGuid FindNativePartyResurrectCaster(Player& target);
// A retained exact original offer plus current local/world facts must prove a replaced caster
// session. Missing, dirty, nonlocal or historical sources never authorize native decline.
ObjectGuid FindStaleNativePartyResurrectCaster(PlayerbotAI& ai);
}  // namespace PlayerbotPve

#endif

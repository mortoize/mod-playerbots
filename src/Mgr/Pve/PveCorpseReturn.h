/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CORPSE_RETURN_H
#define PLAYERBOTS_PVE_CORPSE_RETURN_H

#include <memory>

class PlayerbotAI;

namespace PlayerbotPve
{
struct PveCorpseReturnState;
struct PveGroundMovementSource;

// Native self-recovery only; this does not authorize an organizer-owned run or activate a route.
bool IsPveSelfCorpseReturnCandidate(PlayerbotAI& ai);
bool IsPveSelfCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source);
bool ExecutePveSelfCorpseReturn(PlayerbotAI& ai, std::shared_ptr<PveCorpseReturnState>& state);
}  // namespace PlayerbotPve

#endif

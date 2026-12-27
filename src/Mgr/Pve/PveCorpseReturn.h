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

// Supported native exterior geometry only; no ownership or permission is inferred from this predicate.
bool IsPveSelfCorpseReturnCandidate(PlayerbotAI& ai);
bool IsPveSelfCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source);
// Exact currently owned original-instance recovery, distinct from unclaimed self recovery.
// Original-instance auto-release eligibility only. The native action still owns party-resurrection
// waiting, prevent-resurrection, corpse state and the original repop handler.
bool CanPveOwnedCorpseRelease(PlayerbotAI& ai);
bool IsPveOwnedCorpseReturnCandidate(PlayerbotAI& ai);
bool IsPveOwnedCorpseReturnContextCurrent(PlayerbotAI& ai, PveGroundMovementSource const& source);
bool ExecutePveCorpseReturn(PlayerbotAI& ai, std::shared_ptr<PveCorpseReturnState>& state);
}  // namespace PlayerbotPve

#endif

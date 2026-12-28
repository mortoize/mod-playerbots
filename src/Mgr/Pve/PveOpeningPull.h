/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_OPENING_PULL_H
#define PLAYERBOTS_PVE_OPENING_PULL_H

#include "AttackAction.h"
#include "PveRunMapStore.h"
#include "Trigger.h"

namespace PlayerbotPve
{
// A current value-only tank/target selection. This is neither a retained native pointer nor an
// executable permission; the typed action must independently re-observe native readiness/geometry.
struct PveOpeningPullCandidate
{
    PveActorIdentity Tank;
    PveNativeSpawnAnchor Source;
    std::uint64_t Target = 0;
    std::uint16_t Goal = 0;
};

std::optional<PveOpeningPullCandidate> SelectPveOpeningPullCandidate(PveStagedRunFrame const& frame,
                                                                     PveRunMapReadiness const& report,
                                                                     PveActorIdentity const& actor, Milliseconds now);
bool HasPveOpeningPullTask(PlayerbotAI& ai);

class PveOpeningPullAction final : public AttackAction
{
public:
    explicit PveOpeningPullAction(PlayerbotAI* ai) : AttackAction(ai, "pve opening pull") {}
    bool isUseful() override { return HasPveOpeningPullTask(*botAI); }
    bool isPossible() override { return HasPveOpeningPullTask(*botAI); }
    Unit* GetTarget() override;
    bool Execute(Event event) override;
};

class PveOpeningPullTrigger final : public Trigger
{
public:
    explicit PveOpeningPullTrigger(PlayerbotAI* ai) : Trigger(ai, "pve opening pull", 0) {}
    bool IsActive() override { return HasPveOpeningPullTask(*botAI); }
};
}  // namespace PlayerbotPve

#endif

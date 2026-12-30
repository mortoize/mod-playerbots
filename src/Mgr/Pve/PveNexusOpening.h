/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NEXUS_OPENING_H
#define PLAYERBOTS_PVE_NEXUS_OPENING_H

#include "Action.h"
#include "PveNexusSpheres.h"
#include "PveRunMapStore.h"
#include "Trigger.h"

namespace PlayerbotPve
{
struct NexusOpening
{
    PveNexusSphereObservation Sphere;
    PveControlFence Control;
    PveActorIdentity Actor;
    PveAuthorityWitness Authority;
    PveAuthorityWitness Policy;
    PveAuthorityWitness Group;
    PveAuthorityWitness Spatial;
    PveAuthorityWitness Controller;
};
bool SameNexusOpening(NexusOpening const& original, NexusOpening const& current, Milliseconds now);
bool HasNexusOpening(PlayerbotAI& ai);

class NexusOpeningAction final : public Action
{
public:
    explicit NexusOpeningAction(PlayerbotAI* ai) : Action(ai, "pve nexus opening") {}
    bool isUseful() override { return HasNexusOpening(*botAI); }
    bool isPossible() override { return HasNexusOpening(*botAI); }
    bool Execute(Event) override;
};

class NexusOpeningTrigger final : public Trigger
{
public:
    explicit NexusOpeningTrigger(PlayerbotAI* ai) : Trigger(ai, "pve nexus opening", 1) {}
    bool IsActive() override { return HasNexusOpening(*botAI); }
};
}  // namespace PlayerbotPve

#endif

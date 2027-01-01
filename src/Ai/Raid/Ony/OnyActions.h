/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// RaidOnyxiaActions.h
#ifndef PLAYERBOTS_ONYACTIONS_H
#define PLAYERBOTS_ONYACTIONS_H

#include "Action.h"
#include "AttackAction.h"
#include "GenericSpellActions.h"
#include "MovementActions.h"

class PlayerbotAI;

class RaidOnyxiaMoveToSideAction : public MovementAction
{
public:
    RaidOnyxiaMoveToSideAction(PlayerbotAI* botAI, std::string const name = "ony move to side")
        : MovementAction(botAI, name)
    {
    }
    bool Execute(Event event) override;
};

class RaidOnyxiaSpreadOutAction : public MovementAction
{
public:
    RaidOnyxiaSpreadOutAction(PlayerbotAI* botAI, std::string const name = "ony spread out")
        : MovementAction(botAI, name)
    {
    }
    bool Execute(Event event) override;
};

class RaidOnyxiaMoveToSafeZoneAction : public MovementAction
{
public:
    RaidOnyxiaMoveToSafeZoneAction(PlayerbotAI* botAI, std::string const name = "ony move to safe zone")
        : MovementAction(botAI, name)
    {
    }
    bool Execute(Event event) override;
};

class RaidOnyxiaKillWhelpsAction : public AttackAction
{
public:
    RaidOnyxiaKillWhelpsAction(PlayerbotAI* botAI, std::string const name = "ony kill whelps")
        : AttackAction(botAI, name)
    {
    }

    Unit* GetTarget() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

class OnyxiaGuardPickupAction : public Action
{
public:
    explicit OnyxiaGuardPickupAction(PlayerbotAI* ai) : Action(ai, "ony guard pickup") {}
    uint32 GetSupportSpellId() override;
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    Unit* GetTarget() override;
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class OnyxiaGuardDisarmAction : public Action
{
public:
    OnyxiaGuardDisarmAction(PlayerbotAI* ai) : Action(ai, "ony guard disarm") {}
    uint32 GetSupportSpellId() override { return 676; }
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    Unit* GetTarget() override;
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class OnyxiaStopAttackAction : public Action
{
public:
    OnyxiaStopAttackAction(PlayerbotAI* botAI) : Action(botAI, "ony stop attack") {}
    bool Execute(Event event) override;
};

class OnyxiaResetEncounterStateAction : public Action
{
public:
    OnyxiaResetEncounterStateAction(PlayerbotAI* botAI) : Action(botAI, "ony reset encounter state") {}
    bool Execute(Event event) override;
};

class OnyxiaAvoidEggsAction : public MovementAction
{
public:
    OnyxiaAvoidEggsAction(PlayerbotAI* botAI) : MovementAction(botAI, "ony avoid eggs move") {}

    bool Execute(Event event) override;
};

#endif

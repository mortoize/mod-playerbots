/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UK_DRAKE_H
#define PLAYERBOTS_UK_DRAKE_H

#include "MovementActions.h"
#include "Trigger.h"

bool AllowUkDrakeResponse(PlayerbotAI* ai);

class UkDrakeReturnTrigger : public Trigger
{
public:
    UkDrakeReturnTrigger(PlayerbotAI* ai) : Trigger(ai, "uk drake return") {}
    bool IsActive() override;
};

class UkDrakeReturnAction : public MovementAction
{
public:
    UkDrakeReturnAction(PlayerbotAI* ai) : MovementAction(ai, "uk drake return") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

class UkHandlerRescueTrigger : public Trigger
{
public:
    UkHandlerRescueTrigger(PlayerbotAI* ai) : Trigger(ai, "uk handler rescue") {}
    bool IsActive() override;
};

class UkHandlerRescueAction : public Action
{
public:
    UkHandlerRescueAction(PlayerbotAI* ai) : Action(ai, "uk handler rescue") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override { return 12826; }
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class UkDrakeRageTrigger : public Trigger
{
public:
    UkDrakeRageTrigger(PlayerbotAI* ai) : Trigger(ai, "uk drake rage") {}
    bool IsActive() override;
};

class UkDrakeFlankTrigger : public Trigger
{
public:
    UkDrakeFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "uk drake frontal") {}
    bool IsActive() override;
};

class UkDrakeTranqAction : public Action
{
public:
    UkDrakeTranqAction(PlayerbotAI* ai) : Action(ai, "uk drake tranquilize") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override { return 19801; }
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class UkDrakeFlankAction : public MovementAction
{
public:
    UkDrakeFlankAction(PlayerbotAI* ai) : MovementAction(ai, "uk drake flank") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

#endif

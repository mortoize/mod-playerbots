/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UKACTIONS_H
#define PLAYERBOTS_UKACTIONS_H

#include "AttackAction.h"
#include "MovementActions.h"

// Share only the single-target cast path. The current victim and role
// are resolved anew for each action at execution time.
class UkTankPickupAction : public Action
{
protected:
    UkTankPickupAction(PlayerbotAI* ai, char const* name) : Action(ai, name) {}

public:
    Unit* GetTarget() override = 0;
    uint32 GetSupportSpellId() override;
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class UkSkeletonPickupAction : public UkTankPickupAction
{
public:
    UkSkeletonPickupAction(PlayerbotAI* ai) : UkTankPickupAction(ai, "uk skeleton pickup") {}
    Unit* GetTarget() override;
};

class UkDrakePickupAction : public UkTankPickupAction
{
public:
    UkDrakePickupAction(PlayerbotAI* ai) : UkTankPickupAction(ai, "uk drake pickup") {}
    Unit* GetTarget() override;
};

class AttackFrostTombAction : public AttackAction
{
public:
    AttackFrostTombAction(PlayerbotAI* botAI) : AttackAction(botAI, "attack frost tomb") {}
    Unit* GetTarget() override;
    bool Execute(Event event) override;
    bool isUseful() override;
};

class UkTombBoltAction : public Action
{
public:
    UkTombBoltAction(PlayerbotAI* ai) : Action(ai, "uk tomb frostbolt") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override { return 42842; }
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    bool isUseful() override { return GetTarget() != nullptr; }
    bool isPossible() override;
    bool Execute(Event event) override;
};

class AttackDalronnAction : public AttackAction
{
public:
    AttackDalronnAction(PlayerbotAI* botAI) : AttackAction(botAI, "attack dalronn") {}
    Unit* GetTarget() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

class IngvarEscapeAction : public MovementAction
{
public:
    IngvarEscapeAction(PlayerbotAI* botAI) : MovementAction(botAI, "ingvar escape") {}
    bool Execute(Event event) override;
    bool isUseful() override;
};

class IngvarStopCastingAction : public Action
{
public:
    IngvarStopCastingAction(PlayerbotAI* botAI) : Action(botAI, "ingvar stop casting") {}
    bool Execute(Event event) override;
    bool isUseful() override;
};

class IngvarDodgeSmashAction : public MovementAction
{
public:
    IngvarDodgeSmashAction(PlayerbotAI* botAI) : MovementAction(botAI, "ingvar dodge smash") {}
    bool Execute(Event event) override;
    bool isUseful() override;
};

class IngvarSmashReturnAction : public MovementAction
{
public:
    IngvarSmashReturnAction(PlayerbotAI* botAI) : MovementAction(botAI, "ingvar smash return") {}
    bool Execute(Event event) override;
    bool isUseful() override;
};

#endif

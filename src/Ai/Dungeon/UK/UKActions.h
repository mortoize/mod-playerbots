/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_UKACTIONS_H
#define PLAYERBOTS_UKACTIONS_H

#include "AttackAction.h"
#include "MovementActions.h"

class UkSkeletonPickupAction : public Action
{
public:
    UkSkeletonPickupAction(PlayerbotAI* ai) : Action(ai, "uk skeleton pickup") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    ActionThreatType getThreatType() override { return ActionThreatType::Single; }
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class AttackFrostTombAction : public AttackAction
{
public:
    AttackFrostTombAction(PlayerbotAI* botAI) : AttackAction(botAI, "attack frost tomb") {}
    Unit* GetTarget() override;
    bool Execute(Event event) override;
    bool isUseful() override;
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

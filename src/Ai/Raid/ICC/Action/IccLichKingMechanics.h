/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCLICHKINGMECHANICS_H
#define PLAYERBOTS_ICCLICHKINGMECHANICS_H

#include "AttackAction.h"
#include "GenericSpellActions.h"
#include "MovementActions.h"

enum class IccLichKingSpellKind
{
    Plague,
    Enrage,
    Infest,
    ReaperSelf,
    ReaperSupport,
    RoomHeal,
    RoomDispel,
    RoomInterrupt,
    ReplaceCleansing,
    HorrorControl
};

class IccLichKingSpellAction : public CastSpellAction
{
public:
    IccLichKingSpellAction(PlayerbotAI* botAI, std::string actionName, std::string const& spellName,
                           IccLichKingSpellKind kind)
        : CastSpellAction(botAI, spellName), _actionName(std::move(actionName)), _kind(kind)
    {
    }
    std::string const getName() override { return _actionName; }
    Unit* GetTarget() override;
    bool isUseful() override;

private:
    std::string _actionName;
    IccLichKingSpellKind _kind;
};

class IccLichKingFrostmourneAction : public AttackAction
{
public:
    explicit IccLichKingFrostmourneAction(PlayerbotAI* botAI) : AttackAction(botAI, "icc lich king frostmourne") {}
    bool Execute(Event event) override;
};

class IccLichKingInfestReachAction : public MovementAction
{
public:
    explicit IccLichKingInfestReachAction(PlayerbotAI* botAI) : MovementAction(botAI, "icc lich king infest reach") {}
    bool Execute(Event event) override;
};

#endif

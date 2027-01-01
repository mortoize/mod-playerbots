/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NEXMULTIPLIERS_H
#define PLAYERBOTS_NEXMULTIPLIERS_H

#include "Multiplier.h"

class SpellInfo;
class Unit;

class FactionCommanderMultiplier : public Multiplier
{
public:
    FactionCommanderMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "faction commander") {}
    float GetValue(Action* action) override;
};

class TelestraMultiplier : public Multiplier
{
public:
    TelestraMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "grand magus telestra") {}
    float GetValue(Action* action) override;
};

class AnomalusMultiplier : public Multiplier
{
public:
    AnomalusMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "anomalus") {}
    float GetValue(Action* action) override;
};

class OrmorokMultiplier : public Multiplier
{
public:
    OrmorokMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "ormorok the tree-shaper") {}
    float GetValue(Action* action) override;
    static bool Reflects(Unit const& boss, Unit const* target, SpellInfo const* info);

private:
    Unit* ReflectionSource() const;
};

#endif

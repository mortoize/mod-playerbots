/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "UKStrategy.h"
#include "UKMultipliers.h"

void WotlkDungeonUKStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uk loose drake hall", {NextAction("uk drake pickup", ACTION_RAID + 1)}));
    triggers.push_back(new TriggerNode("uk drake return", {NextAction("uk drake return", ACTION_MOVE + 2)}));
    triggers.push_back(new TriggerNode("uk handler rescue", {NextAction("uk handler rescue", ACTION_RAID)}));
    triggers.push_back(new TriggerNode("uk drake rage", {NextAction("uk drake tranquilize", ACTION_RAID + 1)}));
    triggers.push_back(new TriggerNode("uk drake frontal", {NextAction("uk drake flank", ACTION_MOVE + 1)}));

    // Prince Keleseth
    triggers.push_back(new TriggerNode("uk loose skeleton", {NextAction("uk skeleton pickup", ACTION_RAID)}));
    // FrostMageStrategy gives water elemental 30 and default Frostbolt 5.4.
    // Once switched, prefer the budgeted rescue over a new summon. Keep
    // interrupts, dispels, emergency actions and active support jobs first.
    triggers.push_back(new TriggerNode("keleseth frost tomb", {NextAction("attack frost tomb", ACTION_RAID + 1),
                                                              NextAction("uk tomb frostbolt", ACTION_MOVE + 1)}));

    // Skarvald the Constructor & Dalronn the Controller
    triggers.push_back(new TriggerNode("dalronn priority", {NextAction("attack dalronn", ACTION_MOVE - 1)}));

    // Ingvar the Plunderer
    triggers.push_back(new TriggerNode("ingvar escape", {NextAction("ingvar escape", ACTION_EMERGENCY + 2)}));
    triggers.push_back(
        new TriggerNode("ingvar dreadful roar", {NextAction("ingvar stop casting", ACTION_EMERGENCY + 1)}));
    triggers.push_back(new TriggerNode("ingvar smash tank",
            { NextAction("ingvar dodge smash", ACTION_MOVE + 5) }));
    triggers.push_back(new TriggerNode("ingvar smash tank return",
            { NextAction("ingvar smash return", ACTION_MOVE + 5) }));
    // The native source/current-melee-target trigger preserves ranged distance.
    triggers.push_back(new TriggerNode("not behind ingvar",
            { NextAction("set behind", ACTION_MOVE + 1) }));

}

void WotlkDungeonUKStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    multipliers.push_back(new PrinceKelesethMultiplier(botAI));
    multipliers.push_back(new SkarvaldAndDalronnMultiplier(botAI));
    multipliers.push_back(new IngvarThePlundererMultiplier(botAI));
}

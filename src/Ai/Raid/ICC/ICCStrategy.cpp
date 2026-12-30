/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ICCStrategy.h"

#include "ICCEncounterContext.h"
#include "ICCMultipliers.h"
#include "IccDeathwhisperPolicy.h"
#include "InstanceScript.h"
#include "ObjectAccessor.h"
#include "Playerbots.h"

void RaidIccStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    //Lord Marrogwar
    triggers.push_back(new TriggerNode("icc lm",
        { NextAction("icc lm tank position", ACTION_RAID + 5),
                             NextAction("icc spike", ACTION_RAID + 3) }));

    //Lady Deathwhisper
    triggers.push_back(new TriggerNode("icc dark reckoning",
        { NextAction("icc dark reckoning", ACTION_MOVE + 5) }));

    triggers.push_back(new TriggerNode("icc lady deathwhisper",
        { NextAction("icc ranged position lady deathwhisper", ACTION_MOVE + 2),
                             NextAction("icc adds lady deathwhisper", ACTION_RAID + 3),
                             NextAction("icc shade lady deathwhisper", ACTION_RAID + 4) }));

    //Gunship Battle
    triggers.push_back(new TriggerNode("icc rotting frost giant tank position",
        { NextAction("icc rotting frost giant tank position", ACTION_RAID + 5) }));

    triggers.push_back(new TriggerNode("icc gunship cannon near",
        { NextAction("icc gunship enter cannon", ACTION_RAID + 6) }));

    triggers.push_back( new TriggerNode("icc in cannon",
        { NextAction("icc cannon fire", ACTION_RAID+5) }));

    triggers.push_back(new TriggerNode("icc gunship rocket jump",
        { NextAction("icc gunship rocket jump", ACTION_RAID + 4)}));

    triggers.push_back(new TriggerNode("icc gunship rocket pack setup",
                                       {NextAction("icc gunship rocket pack setup", ACTION_RAID + 8)}));

    //DBS
    triggers.push_back(new TriggerNode("icc dbs",
        { NextAction("icc dbs tank position", ACTION_RAID + 3),
                             NextAction("icc adds dbs", ACTION_RAID + 5) }));

    // Boss taunt on Rune of Blood is handled inside icc dbs tank position action

    triggers.push_back(new TriggerNode("icc dogs",
        { NextAction("icc dogs tank position", ACTION_RAID + 3) }));

    //FESTERGUT
    triggers.push_back(new TriggerNode("icc festergut group position",
        { NextAction("icc festergut group position", ACTION_MOVE + 4) }));

    triggers.push_back(new TriggerNode("icc festergut spore",
        { NextAction("icc festergut spore", ACTION_MOVE + 5) }));

    triggers.push_back(new TriggerNode("icc festergut avoid malleable goo",
        { NextAction("icc festergut avoid malleable goo", ACTION_RAID + 7) }));

    //ROTFACE
    triggers.push_back(new TriggerNode("icc rotface tank position",
        { NextAction("icc rotface tank position", ACTION_RAID + 5) }));

    triggers.push_back(new TriggerNode("icc rotface group position",
        { NextAction("icc rotface group position", ACTION_RAID + 6) }));

    triggers.push_back(new TriggerNode("icc rotface move away from explosion",
        { NextAction("icc rotface move away from explosion", ACTION_RAID +7) }));

    triggers.push_back(new TriggerNode("icc rotface avoid vile gas",
        { NextAction("icc rotface avoid vile gas", ACTION_RAID + 8) }));

    //PP
    triggers.push_back(new TriggerNode("icc putricide volatile ooze",
        { NextAction("icc putricide volatile ooze", ACTION_RAID + 4) }));

    triggers.push_back(new TriggerNode("icc putricide gas cloud",
        { NextAction("icc putricide gas cloud", ACTION_RAID + 5) }));

    triggers.push_back(new TriggerNode("icc putricide growing ooze puddle",
        { NextAction("icc putricide growing ooze puddle", ACTION_RAID + 3) }));

    triggers.push_back(new TriggerNode("icc putricide mutated plague",
        { NextAction("icc putricide mutated plague", ACTION_RAID + 3) }));

    triggers.push_back(new TriggerNode("icc putricide malleable goo",
        { NextAction("icc putricide avoid malleable goo", ACTION_RAID + 6) }));

    triggers.push_back(new TriggerNode("icc putricide abomination",
        { NextAction("icc putricide abomination", ACTION_RAID + 7) }));

    //BPC
    triggers.push_back(new TriggerNode("icc bpc keleseth tank",
        { NextAction("icc bpc keleseth tank", ACTION_RAID + 1) }));

    triggers.push_back(new TriggerNode("icc bpc main tank",
        { NextAction("icc bpc main tank", ACTION_RAID + 3) }));

    triggers.push_back(
        new TriggerNode("icc bpc empowered vortex", {NextAction("icc bpc empowered vortex", ACTION_EMERGENCY + 2)}));

    triggers.push_back(new TriggerNode("icc bpc kinetic bomb",
        { NextAction("icc bpc kinetic bomb", ACTION_RAID + 6) }));

    triggers.push_back(
        new TriggerNode("icc bpc ball of flame", {NextAction("icc bpc ball of flame", ACTION_EMERGENCY + 1)}));

    // BQL
    triggers.push_back(new TriggerNode("icc bql group position", {NextAction("icc bql group position", ACTION_RAID)}));

    triggers.push_back(
        new TriggerNode("icc bql pact of darkfallen", {NextAction("icc bql pact of darkfallen", ACTION_RAID + 1)}));

    triggers.push_back(
        new TriggerNode("icc bql vampiric bite", {NextAction("icc bql vampiric bite", ACTION_EMERGENCY + 5)}));

    // Sister Svalna
    triggers.push_back(new TriggerNode("icc valkyre spear", {NextAction("icc valkyre spear", ACTION_EMERGENCY + 5)}));

    triggers.push_back(new TriggerNode("icc sister svalna", {NextAction("icc sister svalna", ACTION_RAID + 5)}));

    // VDW
    triggers.push_back(new TriggerNode("icc valithria group", {NextAction("icc valithria group", ACTION_RAID + 1)}));

    triggers.push_back(
        new TriggerNode("icc valithria zombie kite", {NextAction("icc valithria zombie kite", ACTION_EMERGENCY + 9)}));

    triggers.push_back(new TriggerNode("icc valithria portal", {NextAction("icc valithria portal", ACTION_RAID + 5)}));

    triggers.push_back(
        new TriggerNode("icc valithria heal", {NextAction("icc valithria reach", ACTION_MOVE + 5),
                                               NextAction("icc valithria rejuvenation", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria regrowth", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria lifebloom", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria wild growth", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria nourish", ACTION_MEDIUM_HEAL + 3),
                                               NextAction("icc valithria healing touch", ACTION_MEDIUM_HEAL + 2),
                                               NextAction("icc valithria riptide", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria healing wave", ACTION_MEDIUM_HEAL + 3),
                                               NextAction("icc valithria renew", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria greater heal", ACTION_MEDIUM_HEAL + 3),
                                               NextAction("icc valithria beacon of light", ACTION_MEDIUM_HEAL + 5),
                                               NextAction("icc valithria holy light", ACTION_MEDIUM_HEAL + 3)}));

    triggers.push_back(
        new TriggerNode("icc valithria dream cloud", {NextAction("icc valithria dream cloud", ACTION_RAID + 4)}));

    // SINDRAGOSA
    triggers.push_back(new TriggerNode("icc sindragosa group position",
                                       {NextAction("icc sindragosa group position", ACTION_RAID + 1)}));

    triggers.push_back(
        new TriggerNode("icc sindragosa frost beacon", {NextAction("icc sindragosa frost beacon", ACTION_RAID + 5)}));

    triggers.push_back(new TriggerNode("icc sindragosa hot", {NextAction("icc sindragosa hot", ACTION_RAID + 6)}));

    triggers.push_back(new TriggerNode("icc sindragosa blistering cold",
                                       {NextAction("icc sindragosa blistering cold", ACTION_EMERGENCY + 4)}));

    triggers.push_back(new TriggerNode("icc sindragosa unchained magic",
                                       {NextAction("icc sindragosa unchained magic", ACTION_RAID + 2)}));

    triggers.push_back(new TriggerNode("icc sindragosa chilled to the bone",
                                       {NextAction("icc sindragosa chilled to the bone", ACTION_RAID + 2)}));

    triggers.push_back(
        new TriggerNode("icc sindragosa mystic buffet", {NextAction("icc sindragosa mystic buffet", ACTION_RAID + 3)}));

    triggers.push_back(
        new TriggerNode("icc sindragosa frost bomb", {NextAction("icc sindragosa frost bomb", ACTION_RAID + 7)}));

    // LICH KING
    triggers.push_back(new TriggerNode("icc lich king mechanics",
                                       {NextAction("icc lich king frostmourne", ACTION_RAID + 3),
                                        NextAction("icc lich king plague cleanse", ACTION_RAID + 6),
                                        NextAction("icc lich king plague purify", ACTION_RAID + 6),
                                        NextAction("icc lich king plague toxins", ACTION_RAID + 6),
                                        NextAction("icc lich king plague spirit", ACTION_RAID + 6),
                                        NextAction("icc lich king plague cure", ACTION_RAID + 6),
                                        NextAction("icc lich king room kick", ACTION_RAID + 7),
                                        NextAction("icc lich king room pummel", ACTION_RAID + 7),
                                        NextAction("icc lich king room counterspell", ACTION_RAID + 7),
                                        NextAction("icc lich king room wind shear", ACTION_RAID + 7),
                                        NextAction("icc lich king room mind freeze", ACTION_RAID + 7),
                                        NextAction("icc lich king replace cleansing", ACTION_RAID + 7),
                                        NextAction("icc lich king horror paladin stun", ACTION_RAID + 7),
                                        NextAction("icc lich king horror warrior stun", ACTION_RAID + 7),
                                        NextAction("icc lich king horror druid stun", ACTION_RAID + 7),
                                        NextAction("icc lich king infest reach", ACTION_RAID + 3),
                                        NextAction("icc lich king enrage", ACTION_RAID + 6),
                                        NextAction("icc lich king infest paladin", ACTION_RAID + 4),
                                        NextAction("icc lich king infest druid", ACTION_RAID + 4),
                                        NextAction("icc lich king infest priest", ACTION_RAID + 4),
                                        NextAction("icc lich king infest shaman", ACTION_RAID + 4),
                                        NextAction("icc lich king reaper warrior", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper paladin", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper druid", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper death knight", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper pain suppression", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper guardian spirit", ACTION_RAID + 8),
                                        NextAction("icc lich king reaper sacrifice", ACTION_RAID + 8),
                                        NextAction("icc lich king room paladin", ACTION_RAID + 4),
                                        NextAction("icc lich king room druid", ACTION_RAID + 4),
                                        NextAction("icc lich king room priest", ACTION_RAID + 4),
                                        NextAction("icc lich king room shaman", ACTION_RAID + 4),
                                        NextAction("icc lich king room cleanse", ACTION_RAID + 6),
                                        NextAction("icc lich king room dispel", ACTION_RAID + 6)}));

    triggers.push_back(
        new TriggerNode("icc lich king shadow trap", {NextAction("icc lich king shadow trap", ACTION_RAID + 6)}));

    triggers.push_back(new TriggerNode("icc lich king necrotic plague",
                                       {NextAction("icc lich king necrotic plague", ACTION_RAID + 3)}));

    triggers.push_back(new TriggerNode("icc lich king winter", {NextAction("icc lich king winter", ACTION_RAID + 5)}));

    triggers.push_back(new TriggerNode("icc lich king adds", {NextAction("icc lich king adds", ACTION_RAID + 2)}));

    triggers.push_back(
        new TriggerNode("icc lich king spirit bomb", {NextAction("icc lich king spirit bomb", ACTION_RAID + 7)}));
}

void RaidIccStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    multipliers.push_back(new IccLadyDeathwhisperMultiplier(botAI));
    multipliers.push_back(new IccAddsDbsMultiplier(botAI));
    multipliers.push_back(new IccDogsMultiplier(botAI));
    multipliers.push_back(new IccFestergutMultiplier(botAI));
    multipliers.push_back(new IccRotfaceMultiplier(botAI));
    multipliers.push_back(new IccAddsPutricideMultiplier(botAI));
    multipliers.push_back(new IccBpcAssistMultiplier(botAI));
    multipliers.push_back(new IccBqlMultiplier(botAI));
    multipliers.push_back(new IccValithriaDreamCloudMultiplier(botAI));
    multipliers.push_back(new IccSindragosaMultiplier(botAI));
    multipliers.push_back(new IccLichKingAddsMultiplier(botAI));
    multipliers.push_back(new IccLichKingSpiritBombMultiplier(botAI));
    multipliers.push_back(new IccGunshipMultiplier(botAI));
}

void RaidIccStrategy::AppendTargetExclusions(GuidSet& exclusions, TargetValueExclusionType type)
{
    auto* player = botAI->GetBot();
    if (auto* instance = player->GetInstanceScript();
        player->GetMapId() == 631 && instance && player->GetGroup() && instance->GetBossState(1) == IN_PROGRESS)
        if (auto* boss = ObjectAccessor::GetCreature(*player, instance->GetGuidData(1)))
        {
            if (type == TargetValueExclusionType::DpsTarget && IccDeathwhisperPolicy::Throttle(*player, *boss))
                exclusions.insert(boss->GetGUID());
            for (auto const& slot : player->GetGroup()->GetMemberSlots())
                if (IccDeathwhisperPolicy::Controlled(ObjectAccessor::GetPlayer(*player, slot.guid), *boss))
                    exclusions.insert(slot.guid);
        }

    IccBpcBotState const state = botAI->GetAiObjectContext()->GetValue<IccBpcBotState>("icc bpc state")->Get();
    if (!state.Group)
        return;

    exclusions.insert(state.Group->Nuclei.begin(), state.Group->Nuclei.end());
    for (ObjectGuid const& bombGuid : state.Group->AllBombs)
        if (type != TargetValueExclusionType::DpsTarget || state.Bomb != bombGuid)
            exclusions.insert(bombGuid);
}

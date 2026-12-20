/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ICCVALUECONTEXT_H
#define PLAYERBOTS_ICCVALUECONTEXT_H

#include "ICCEncounterContext.h"
#include "NamedObjectContext.h"
#include "Value.h"

class IccBpcStateValue : public CalculatedValue<IccBpcBotState>
{
public:
    explicit IccBpcStateValue(PlayerbotAI* botAI) : CalculatedValue<IccBpcBotState>(botAI, "icc bpc state", 200) {}

protected:
    IccBpcBotState Calculate() override { return IccCalculateBpcState(botAI); }
};

class IccGunshipStateValue : public CalculatedValue<IccGunshipState>
{
public:
    explicit IccGunshipStateValue(PlayerbotAI* botAI)
        : CalculatedValue<IccGunshipState>(botAI, "icc gunship state", 200)
    {
    }

protected:
    IccGunshipState Calculate() override { return IccCalculateGunshipState(botAI); }
};

class RaidIccValueContext : public NamedObjectContext<UntypedValue>
{
public:
    RaidIccValueContext()
    {
        creators["icc bpc state"] = &RaidIccValueContext::BpcState;
        creators["icc gunship state"] = &RaidIccValueContext::GunshipState;
    }

private:
    static UntypedValue* BpcState(PlayerbotAI* botAI) { return new IccBpcStateValue(botAI); }
    static UntypedValue* GunshipState(PlayerbotAI* botAI) { return new IccGunshipStateValue(botAI); }
};

#endif

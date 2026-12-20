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

class IccValithriaStateValue : public CalculatedValue<IccValithriaBotState>
{
public:
    explicit IccValithriaStateValue(PlayerbotAI* botAI)
        : CalculatedValue<IccValithriaBotState>(botAI, "icc valithria state", 200)
    {
    }

protected:
    IccValithriaBotState Calculate() override { return IccCalculateValithriaState(botAI); }
};

class IccLichKingStateValue : public CalculatedValue<IccLichKingBotState>
{
public:
    explicit IccLichKingStateValue(PlayerbotAI* botAI)
        : CalculatedValue<IccLichKingBotState>(botAI, "icc lich king state", 200)
    {
    }

protected:
    IccLichKingBotState Calculate() override { return IccCalculateLichKingState(botAI); }
};

class RaidIccValueContext : public NamedObjectContext<UntypedValue>
{
public:
    RaidIccValueContext()
    {
        creators["icc lich king state"] = &RaidIccValueContext::LichKingState;
        creators["icc valithria state"] = &RaidIccValueContext::ValithriaState;
        creators["icc bpc state"] = &RaidIccValueContext::BpcState;
        creators["icc gunship state"] = &RaidIccValueContext::GunshipState;
    }

private:
    static UntypedValue* LichKingState(PlayerbotAI* botAI) { return new IccLichKingStateValue(botAI); }
    static UntypedValue* ValithriaState(PlayerbotAI* botAI) { return new IccValithriaStateValue(botAI); }
    static UntypedValue* BpcState(PlayerbotAI* botAI) { return new IccBpcStateValue(botAI); }
    static UntypedValue* GunshipState(PlayerbotAI* botAI) { return new IccGunshipStateValue(botAI); }
};

#endif

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "EncounterTargetPolicy.h"

#include <memory>
#include <typeinfo>

#include "Creature.h"
#include "Pet.h"
#include "PetAI.h"
#include "Player.h"
#include "PlayerbotMgr.h"
#include "ScriptMgr.h"
#include "Spell.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 HallsOfReflection = 668;
constexpr uint32 ChaseLichKing = 36954;

class EncounterPetAI : public PetAI
{
public:
    explicit EncounterPetAI(Creature* pet) : PetAI(pet) {}

    bool CanAIAttack(Unit const* target) const override
    {
        return !IsBotEncounterProtectedTarget(me, target) && PetAI::CanAIAttack(target);
    }

    void AttackStart(Unit* target) override
    {
        if (!IsBotEncounterProtectedTarget(me, target))
            PetAI::AttackStart(target);
    }
};

class EncounterTargetSpellObserver : public AllSpellScript
{
public:
    EncounterTargetSpellObserver()
        : AllSpellScript("PlayerbotEncounterTargetSpellObserver",
                         {ALLSPELLHOOK_ON_SPELL_CHECK_CAST, ALLSPELLHOOK_ON_SCALE_AURA_UNIT_ADD})
    {
    }

    void OnSpellCheckCast(Spell* spell, bool, SpellCastResult& result) override
    {
        if (result == SPELL_CAST_OK && Blocked(spell))
            result = SPELL_FAILED_BAD_TARGETS;
    }

    void OnScaleAuraUnitAdd(Spell* spell, Unit* target, uint32, bool, bool, uint8, TargetInfo& info) override
    {
        if (IsBotEncounterProtectedTarget(SourceActor(spell), target))
        {
            // The core invokes this hook for every added/merged unit target, including AoE and children.
            // Exclude application before native BeforeHit callbacks as well as native effects.
            info.effectMask = 0;
            info.processed = true;
        }
    }

private:
    static Unit const* SourceActor(Spell* spell)
    {
        if (!spell || !spell->GetCaster())
            return nullptr;
        if (auto* actor = spell->GetCaster()->ToUnit())
            return actor;
        return spell->GetOriginalCaster();
    }

    static bool Blocked(Spell* spell)
    {
        return spell && IsBotEncounterProtectedTarget(SourceActor(spell), spell->m_targets.GetUnitTarget());
    }
};

class EncounterPetObserver : public PetScript
{
public:
    EncounterPetObserver() : PetScript("PlayerbotEncounterPetObserver", {PETHOOK_ON_PET_ADD_TO_WORLD}) {}

    void OnPetAddToWorld(Pet* pet) override { EnsureEncounterPetPolicy(pet); }
};
}  // namespace

bool HasEncounterTargetPolicy(Unit const* actor)
{
    return actor && actor->IsInWorld() && actor->GetMapId() == HallsOfReflection;
}

bool IsEncounterProtectedTarget(Unit const* actor, Unit const* target)
{
    return HasEncounterTargetPolicy(actor) && target && target->IsInWorld() && actor->GetMap() == target->GetMap() &&
           target->IsCreature() && target->GetEntry() == ChaseLichKing;
}

bool IsBotEncounterProtectedTarget(Unit const* actor, Unit const* target)
{
    if (!IsEncounterProtectedTarget(actor, target))
        return false;
    auto* owner = actor->GetCharmerOrOwnerPlayerOrPlayerItself();
    return owner && owner->GetMap() == actor->GetMap() && sPlayerbotsMgr.GetLifecycleAI(owner);
}

bool EnsureEncounterPetPolicy(Creature* pet)
{
    if (!HasEncounterTargetPolicy(pet) || pet->IsCharmed() || !pet->GetCharmInfo() || !pet->IsAIEnabled || !pet->AI() ||
        (!pet->IsPet() && !pet->HasUnitTypeMask(UNIT_MASK_CONTROLLABLE_GUARDIAN)))
        return false;
    auto* owner = pet->GetCharmerOrOwnerPlayerOrPlayerItself();
    if (!owner || owner->GetMap() != pet->GetMap() || !sPlayerbotsMgr.GetLifecycleAI(owner))
        return false;
    auto* currentAI = pet->AI();
    if (dynamic_cast<EncounterPetAI*>(currentAI))
        return true;
    // Keep custom pet AI intact. The core selects its default PetAI before the module AI factory hook.
    if (typeid(*currentAI) != typeid(PetAI))
        return false;
    auto replacement = std::make_unique<EncounterPetAI>(pet);
    if (!pet->AIM_Initialize(replacement.get()))
        return false;
    replacement.release();
    return true;
}

void AddEncounterTargetPolicyScripts()
{
    new EncounterTargetSpellObserver();
    new EncounterPetObserver();
}
}  // namespace PlayerbotPve

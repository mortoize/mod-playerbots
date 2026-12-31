/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "EncounterTargetPolicy.h"

#include <memory>
#include <typeinfo>

#include "Creature.h"
#include "Map.h"
#include "Pet.h"
#include "PetAI.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveRunActionGuard.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 HallsOfReflection = 668;
constexpr uint32 ChaseLichKing = 36954;

// Native PetAI may acquire a nearby enemy before the owner's first combat action.
// Resolve ownership again for each decision, including casts by a custom guardian AI.
PlayerbotAI* RunGuardianOwner(Unit const* actor)
{
    if (!actor || !actor->IsCreature() || !actor->IsInWorld() || actor->GetCharmerGUID() ||
        !actor->GetOwnerGUID().IsPlayer() || !actor->FindMap() || !actor->GetMap()->IsDungeon() ||
        (!actor->IsPet() && !actor->HasUnitTypeMask(UNIT_MASK_CONTROLLABLE_GUARDIAN)))
        return nullptr;
    auto* player = actor->GetCharmerOrOwnerPlayerOrPlayerItself();
    if (!player || player->GetPetGUID() != actor->GetGUID() || player->FindMap() != actor->FindMap())
        return nullptr;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    return ai && HasPveAutomaticRunHold(*ai) ? ai : nullptr;
}

bool BlocksGuardianPull(Unit const* actor, Unit const* target)
{
    if (!target || !target->IsCreature() || !target->IsAlive() || target->IsControlledByPlayer())
        return false;
    auto* ai = RunGuardianOwner(actor);
    return ai && !actor->IsFriendlyTo(target) && !AllowPveGuardianAttack(*ai, target);
}

class EncounterPetAI : public PetAI
{
public:
    explicit EncounterPetAI(Creature* pet) : PetAI(pet) {}

    bool CanAIAttack(Unit const* target) const override
    {
        return !IsBotEncounterProtectedTarget(me, target) && !BlocksGuardianPull(me, target) &&
               PetAI::CanAIAttack(target);
    }

    void AttackStart(Unit* target) override
    {
        if (!IsBotEncounterProtectedTarget(me, target) && !BlocksGuardianPull(me, target))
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
        if (!spell)
            return false;
        auto* actor = SourceActor(spell);
        auto* target = spell->m_targets.GetUnitTarget();
        return IsBotEncounterProtectedTarget(actor, target) ||
               (spell->GetSpellInfo() && !spell->GetSpellInfo()->IsPositive() && BlocksGuardianPull(actor, target));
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
    // A client can take over before the lifecycle AI and its pet policy are unbound.
    auto* session = owner ? owner->GetSession() : nullptr;
    return session && session->GetSessionOrigin() == SessionOrigin::Headless && owner->GetMap() == actor->GetMap() &&
           sPlayerbotsMgr.GetLifecycleAI(owner);
}

bool EnsureEncounterPetPolicy(Creature* pet)
{
    if ((!HasEncounterTargetPolicy(pet) && !RunGuardianOwner(pet)) || pet->IsCharmed() || !pet->GetCharmInfo() ||
        !pet->IsAIEnabled || !pet->AI() || (!pet->IsPet() && !pet->HasUnitTypeMask(UNIT_MASK_CONTROLLABLE_GUARDIAN)))
        return false;
    auto* owner = pet->GetCharmerOrOwnerPlayerOrPlayerItself();
    if (!owner || !owner->GetSession() || owner->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
        owner->GetMap() != pet->GetMap() || !sPlayerbotsMgr.GetLifecycleAI(owner))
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

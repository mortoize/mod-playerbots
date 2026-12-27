/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveWaterPreparation.h"

#include <limits>
#include <map>

#include "Bag.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Item.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
bool DrinkTemplate(Player& player, ItemTemplate const* item)
{
    if (!item || item->Class != ITEM_CLASS_CONSUMABLE || item->SubClass != ITEM_SUBCLASS_FOOD ||
        player.CanUseItem(item) != EQUIP_ERR_OK)
        return false;
    for (auto const& effect : item->Spells)
        if (effect.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE && effect.SpellId > 0)
            if (auto const* spell = sSpellMgr->GetSpellInfo(effect.SpellId))
                for (auto const& aura : spell->Effects)
                    if (aura.Effect == SPELL_EFFECT_APPLY_AURA && aura.ApplyAuraName == SPELL_AURA_MOD_POWER_REGEN &&
                        aura.MiscValue == POWER_MANA)
                        return true;
    return false;
}

std::uint32_t WaterItem(Player& player, SpellInfo const& spell)
{
    std::uint32_t item = 0;
    for (auto const& effect : spell.Effects)
    {
        if (!effect.Effect)
            continue;
        if (effect.Effect != SPELL_EFFECT_CREATE_ITEM || item || effect.TargetA.GetTarget() != TARGET_UNIT_CASTER ||
            (effect.TargetB.GetTarget() && effect.TargetB.GetTarget() != TARGET_UNIT_CASTER))
            return 0;
        auto const* native = sObjectMgr->GetItemTemplate(effect.ItemType);
        if (!native || !native->IsConjuredConsumable() || !DrinkTemplate(player, native))
            return 0;
        item = native->ItemId;
    }
    return item;
}

bool QuietOwnedCohort(PlayerbotAI& ai)
{
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled ||
        !sPlayerbotAIConfig.AutonomousPveEnabled || !IsPveRunWaiting(ai))
        return false;
    auto* player = ai.GetBot();
    auto* map = player ? player->FindMap() : nullptr;
    auto* native = map ? map->ToInstanceMap() : nullptr;
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    if (!instance || instance->IsEncounterInProgress() || !player->GetGroup())
        return false;
    auto frame = PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), map->GetId(),
                                                 map->GetInstanceId(), MonotonicNow());
    if (!frame || frame->Members.size() != 5 || frame->Difficulty != map->GetDifficulty())
        return false;
    bool containsActor = false;
    for (auto const& member : frame->Members)
    {
        Player* actor = nullptr;
        for (auto const& reference : map->GetPlayers())
            if (auto* candidate = reference.GetSource();
                candidate && candidate->GetGUID().GetRawValue() == member.Actor.Ticket.Actor.Guid)
                actor = candidate;
        auto* session = actor ? actor->GetSession() : nullptr;
        auto* actorAi = actor ? sPlayerbotsMgr.GetLifecycleAI(actor) : nullptr;
        if (!actor || !session || !actorAi || !actor->IsInWorld() || actor->IsDuringRemoveFromWorld() ||
            actor->IsBeingTeleported() || session->IsLoggingOut() || !actor->IsAlive() || actor->IsInCombat() ||
            actor->IsInFlight() || actor->IsFlying() || actor->GetVehicle() || actor->GetTransport() ||
            actor->GetCharmerGUID() || !actor->InSamePhase(player) || actor->GetPhaseMask() != member.Actor.PhaseMask ||
            actorAi->GetMaster() || actorAi->GetSupportState().IsPaused() ||
            session->GetSessionOrigin() != SessionOrigin::Headless || !actor->GetGroup() ||
            actor->GetGroup()->GetGUID().GetRawValue() != frame->Group ||
            CapturePveActor(actor, actorAi) != member.Actor.Ticket.Actor ||
            actorAi->GetSupportState().ControlEpoch() != member.Actor.AiControlEpoch ||
            actorAi->GetSupportState().SpatialEpoch() != member.Actor.AiSpatialEpoch ||
            actorAi->GetSupportState().CaptureControlAuthority() != member.Actor.ControlAuthority ||
            actorAi->GetSupportState().CapturePveAuthority() != member.Actor.Authority ||
            !SharedPveActorClaims()->Owns(frame->Control, member.Actor.Ticket.Actor.Guid) ||
            !IsPveRunWaiting(*actorAi) || PlayerbotAdmin::IsBlocked(actor->GetGUID()) ||
            PlayerbotAdmin::IsHeld(actor->GetGUID()) || PlayerbotAdmin::IsSaving(actor->GetGUID()) ||
            !PlayerbotAccess::CanUse(actor))
            return false;
        containsActor |= actor == player;
    }
    return containsActor && frame->IsCurrent(MonotonicNow());
}
}  // namespace

bool IsPveQuietProvisioningCohort(PlayerbotAI& ai) { return QuietOwnedCohort(ai); }

std::optional<PveConjuredWaterStack> ObservePveConjuredWaterStack(Player& mage, Player& receiver)
{
    if (mage.getClass() != CLASS_MAGE || &mage == &receiver || !receiver.GetMaxPower(POWER_MANA) ||
        mage.FindMap() != receiver.FindMap() || !mage.InSamePhase(&receiver))
        return std::nullopt;
    std::map<std::uint32_t, std::uint32_t> known;
    auto const* first = sSpellMgr->GetSpellInfo(5504);
    std::size_t visited = 0;
    for (auto const* spell = first ? first->GetFirstRankSpell() : nullptr; spell; spell = spell->GetNextRankSpell())
    {
        if (++visited > 16)
            return std::nullopt;
        if (mage.HasActiveSpell(spell->Id))
            if (auto item = WaterItem(mage, *spell))
                known.emplace(item, spell->GetRank());
    }
    std::optional<PveConjuredWaterStack> selected;
    std::uint32_t selectedRank = 0;
    auto consider = [&](Item* item)
    {
        if (!item || !item->GetCount() || item->GetOwnerGUID() != mage.GetGUID() || item->IsInTrade() ||
            !item->CanBeTraded(false, true) || !known.contains(item->GetEntry()) ||
            (item->GetCount() <= 1 &&
             !HasPveUsableDrink(mage, item->GetTemplate()->RequiredLevel, item->GetGUID().GetRawValue())) ||
            !DrinkTemplate(receiver, item->GetTemplate()) ||
            HasPveUsableDrink(receiver, item->GetTemplate()->RequiredLevel))
            return;
        ItemPosCountVec destinations;
        if (receiver.CanStoreItem(NULL_BAG, NULL_SLOT, destinations, item, false) != EQUIP_ERR_OK)
            return;
        auto rank = known.at(item->GetEntry());
        if (!selected || rank > selectedRank)
        {
            selectedRank = rank;
            selected = PveConjuredWaterStack{item->GetGUID().GetRawValue(), item->GetEntry(), item->GetCount(),
                                             item->GetTemplate()->RequiredLevel};
        }
    };
    for (std::uint8_t slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        consider(mage.GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (std::uint8_t slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (auto* bag = mage.GetBagByPos(slot))
        {
            if (bag->GetBagSize() > 36)
                return std::nullopt;
            for (std::uint32_t index = 0; index < bag->GetBagSize(); ++index)
                consider(bag->GetItemByPos(static_cast<std::uint8_t>(index)));
        }
    return selected;
}

std::optional<std::uint32_t> ObservePveUsableDrinkCount(Player& player, std::uint32_t minimumRequiredLevel,
                                                        std::uint64_t excludedGuid)
{
    std::uint64_t count = 0;
    auto observe = [&](Item* item)
    {
        if (item && item->GetOwnerGUID() == player.GetGUID() && item->GetGUID().GetRawValue() != excludedGuid &&
            item->GetCount() && item->GetTemplate()->RequiredLevel >= minimumRequiredLevel && !item->IsInTrade() &&
            player.CanUseItem(item) == EQUIP_ERR_OK && DrinkTemplate(player, item->GetTemplate()))
            count += item->GetCount();
    };
    for (std::uint8_t slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        observe(player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (std::uint8_t slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (auto* bag = player.GetBagByPos(slot))
        {
            if (bag->GetBagSize() > 36)
                return std::nullopt;
            for (std::uint32_t index = 0; index < bag->GetBagSize(); ++index)
                observe(bag->GetItemByPos(static_cast<std::uint8_t>(index)));
        }
    if (count > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return static_cast<std::uint32_t>(count);
}

bool HasPveUsableDrink(Player& player, std::uint32_t minimumRequiredLevel, std::uint64_t excludedGuid)
{
    auto count = ObservePveUsableDrinkCount(player, minimumRequiredLevel, excludedGuid);
    return count && *count > 0;
}

std::uint32_t FindPveWaterPreparationSpell(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || player->getClass() != CLASS_MAGE || !QuietOwnedCohort(ai) || player->IsNonMeleeSpellCast(false))
        return 0;
    auto const* first = sSpellMgr->GetSpellInfo(5504);  // Original Conjure Water chain, not localized spell text.
    SpellInfo const* selected = nullptr;
    std::size_t visited = 0;
    for (auto const* spell = first ? first->GetFirstRankSpell() : nullptr; spell; spell = spell->GetNextRankSpell())
    {
        if (++visited > 16)
            return 0;
        if (player->HasActiveSpell(spell->Id) && WaterItem(*player, *spell) &&
            (!selected || spell->GetRank() > selected->GetRank()))
            selected = spell;
    }
    if (!selected)
        return 0;
    auto const* item = sObjectMgr->GetItemTemplate(WaterItem(*player, *selected));
    if (!item)
        return 0;
    auto count = ObservePveUsableDrinkCount(*player, item->RequiredLevel);
    // Keep at least two real usable drinks: the final own reserve must not stop replenishment.
    // This is a stocking floor, not a calibrated encounter mana-capacity assessment.
    return count && *count < 2 ? selected->Id : 0;
}

bool IsPveWaterPreparationSpellAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    return spell && target == ai.GetBot() && spell == FindPveWaterPreparationSpell(ai);
}

bool ExecutePveWaterPreparation(PlayerbotAI& ai)
{
    auto spell = FindPveWaterPreparationSpell(ai);
    return spell && ai.CanCastSpell(spell, ai.GetBot()) && ai.CastSpell(spell, ai.GetBot());
}
bool PveWaterPreparationAction::isPossible()
{
    auto spell = FindPveWaterPreparationSpell(*botAI);
    return spell && botAI->CanCastSpell(spell, bot);
}

Unit* PveWaterPreparationAction::GetTarget() { return bot; }

}  // namespace PlayerbotPve

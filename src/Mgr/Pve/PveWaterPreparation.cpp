/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveWaterPreparation.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <tuple>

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
#include "SpellDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
std::uint8_t KindMask(PveRecoverySupplyKind kind)
{
    return kind == PveRecoverySupplyKind::Food ? 1 : kind == PveRecoverySupplyKind::Water ? 2 : 0;
}

std::uint8_t RecoverySpellMask(std::uint32_t root)
{
    std::array<std::uint32_t, 8> pending{}, visited{};
    std::size_t count = 1, seen = 0;
    pending[0] = root;
    std::uint8_t mask = 0;
    while (count)
    {
        auto id = pending[--count];
        if (!id || seen == visited.size() ||
            std::find(visited.begin(), visited.begin() + seen, id) != visited.begin() + seen)
            return 0;
        visited[seen++] = id;
        auto const* spell = sSpellMgr->GetSpellInfo(id);
        if (!spell || !spell->IsPositive() || !(spell->AuraInterruptFlags & AURA_INTERRUPT_FLAG_NOT_SEATED))
            return 0;
        for (auto const& effect : spell->Effects)
        {
            if (!effect.Effect)
                continue;
            if (effect.TargetA.GetTarget() != TARGET_UNIT_CASTER ||
                (effect.TargetB.GetTarget() && effect.TargetB.GetTarget() != TARGET_UNIT_CASTER))
                return 0;
            if (effect.Effect == SPELL_EFFECT_TRIGGER_SPELL)
            {
                if (!effect.TriggerSpell || count == pending.size())
                    return 0;
                pending[count++] = effect.TriggerSpell;
                continue;
            }
            if (effect.Effect != SPELL_EFFECT_APPLY_AURA || effect.ApplyAuraName == SPELL_AURA_MOD_CHARM ||
                effect.ApplyAuraName == SPELL_AURA_MOD_POSSESS || effect.ApplyAuraName == SPELL_AURA_MOD_POSSESS_PET ||
                effect.ApplyAuraName == SPELL_AURA_CONTROL_VEHICLE)
                return 0;
            if (effect.ApplyAuraName == SPELL_AURA_MOD_REGEN)
                mask |= 1;
            if (effect.ApplyAuraName == SPELL_AURA_MOD_POWER_REGEN && effect.MiscValue == POWER_MANA)
                mask |= 2;
        }
    }
    return mask;
}

std::uint32_t CreatedItem(Player& mage, SpellInfo const& spell, PveRecoverySupplyKind kind)
{
    auto wanted = KindMask(kind);
    if (!wanted)
        return 0;
    std::uint32_t item = 0;
    for (auto const& effect : spell.Effects)
    {
        if (!effect.Effect)
            continue;
        if (effect.Effect != SPELL_EFFECT_CREATE_ITEM || item || effect.TargetA.GetTarget() != TARGET_UNIT_CASTER ||
            (effect.TargetB.GetTarget() && effect.TargetB.GetTarget() != TARGET_UNIT_CASTER))
            return 0;
        auto const* native = sObjectMgr->GetItemTemplate(effect.ItemType);
        if (!native || !native->IsConjuredConsumable() || !(GetPveRecoveryItemMask(mage, native) & wanted))
            return 0;
        item = native->ItemId;
    }
    return item;
}

struct RecoverySpell
{
    std::uint32_t Spell = 0, Entry = 0, RequiredLevel = 0, SpellLevel = 0, Rank = 0;
    std::uint8_t Mask = 0;
};
bool Prefer(RecoverySpell const& candidate, RecoverySpell const& previous)
{
    // HasSpell follows the native cast check and current spec, including a known lower rank
    // hidden in the spellbook after an upgrade. Quality/level/rank never use numeric ID order.
    return std::tie(candidate.RequiredLevel, candidate.SpellLevel, candidate.Rank, candidate.Mask) >
           std::tie(previous.RequiredLevel, previous.SpellLevel, previous.Rank, previous.Mask);
}
std::optional<std::map<std::uint32_t, RecoverySpell>> KnownSupplies(Player& mage, Player& consumer,
                                                                    PveRecoverySupplyKind kind)
{
    if (!KindMask(kind))
        return std::nullopt;
    std::map<std::uint32_t, RecoverySpell> result;
    for (auto root : {kind == PveRecoverySupplyKind::Food ? 587u : 5504u, 42955u})
    {
        auto const* first = sSpellMgr->GetSpellInfo(root);
        std::size_t visited = 0;
        for (auto const* spell = first ? first->GetFirstRankSpell() : nullptr; spell; spell = spell->GetNextRankSpell())
        {
            if (++visited > 16)
                return std::nullopt;
            if (!mage.HasSpell(spell->Id))
                continue;
            auto entry = CreatedItem(mage, *spell, kind);
            auto const* item = sObjectMgr->GetItemTemplate(entry);
            if (!item)
                continue;
            auto mask = GetPveRecoveryItemMask(consumer, item);
            if (!(mask & KindMask(kind)))
                continue;
            RecoverySpell candidate{spell->Id, entry, item->RequiredLevel, spell->SpellLevel, spell->GetRank(), mask};
            auto it = result.find(entry);
            if (it == result.end() || Prefer(candidate, it->second))
                result[entry] = candidate;
        }
    }
    return result;
}

template <typename Visitor>
bool VisitCarried(Player& owner, Visitor&& visitor)
{
    for (std::uint8_t slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        visitor(owner.GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (std::uint8_t slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (auto* bag = owner.GetBagByPos(slot))
        {
            if (bag->GetBagSize() > 36)
                return false;
            for (std::uint32_t index = 0; index < bag->GetBagSize(); ++index)
                visitor(bag->GetItemByPos(static_cast<std::uint8_t>(index)));
        }
    return true;
}

std::optional<std::uint32_t> CountSupply(Player& owner, Player& consumer, PveRecoverySupplyKind kind,
                                         std::uint32_t minimumRequiredLevel, std::uint64_t excludedGuid)
{
    if (!KindMask(kind))
        return std::nullopt;
    std::uint64_t count = 0;
    auto observe = [&](Item* item)
    {
        if (item && item->GetOwnerGUID() == owner.GetGUID() && item->GetGUID().GetRawValue() != excludedGuid &&
            item->GetCount() && item->GetTemplate()->RequiredLevel >= minimumRequiredLevel && !item->IsInTrade() &&
            owner.CanUseItem(item) == EQUIP_ERR_OK &&
            (GetPveRecoveryItemMask(consumer, item->GetTemplate()) & KindMask(kind)))
            count += item->GetCount();
    };
    if (!VisitCarried(owner, observe))
        return std::nullopt;
    if (count > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return static_cast<std::uint32_t>(count);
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

std::uint32_t FindPreparation(PlayerbotAI& ai, PveRecoverySupplyKind kind)
{
    auto* player = ai.GetBot();
    if (!player || player->getClass() != CLASS_MAGE || !QuietOwnedCohort(ai) || player->IsNonMeleeSpellCast(false))
        return 0;
    auto needed = [&](Player& consumer, bool self) -> std::optional<std::uint32_t>
    {
        auto known = KnownSupplies(*player, consumer, kind);
        if (!known)
            return std::nullopt;
        if (known->empty())
            return 0;
        std::optional<RecoverySpell> selected;
        for (auto const& [entry, candidate] : *known)
            if (!selected || Prefer(candidate, *selected))
                selected = candidate;
        if (!self)
        {
            auto count = CountSupply(consumer, consumer, kind, selected->RequiredLevel, 0);
            if (!count)
                return std::nullopt;
            if (*count)
                return 0;
        }
        // Count only stock the intended consumer can actually use. A high-level refreshment
        // cannot stand in for the lower-rank native water/food needed by a younger recipient.
        auto count = CountSupply(*player, consumer, kind, selected->RequiredLevel, 0);
        if (!count)
            return std::nullopt;
        return *count < 2 ? selected->Spell : 0;
    };
    auto own = needed(*player, true);
    if (!own)
        return 0;
    if (*own)
        return *own;
    if (!sPlayerbotAIConfig.EnableRandomBotTrading)
        return 0;
    auto frame = PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), player->GetMapId(),
                                                 player->GetInstanceId(), MonotonicNow());
    if (!frame)
        return 0;
    for (auto role : {Role::Healer, Role::Tank, Role::Damage})
        for (auto const& member : frame->Members)
        {
            if (member.Role != role)
                continue;
            Player* consumer = nullptr;
            for (auto const& reference : player->GetMap()->GetPlayers())
                if (auto* current = reference.GetSource();
                    current && current->GetGUID().GetRawValue() == member.Actor.Ticket.Actor.Guid)
                    consumer = current;
            if (!consumer || consumer->getClass() == CLASS_MAGE ||
                (kind == PveRecoverySupplyKind::Water && !consumer->GetMaxPower(POWER_MANA)))
                continue;
            auto supply = needed(*consumer, false);
            if (!supply)
                return 0;
            if (*supply)
                return *supply;
        }
    return 0;
}
}  // namespace

std::uint8_t GetPveRecoveryItemMask(Player& consumer, ItemTemplate const* item)
{
    if (!item || item->Class != ITEM_CLASS_CONSUMABLE || item->SubClass != ITEM_SUBCLASS_FOOD ||
        consumer.CanUseItem(item) != EQUIP_ERR_OK)
        return 0;
    std::uint8_t mask = 0;
    for (auto const& effect : item->Spells)
        if (effect.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE && effect.SpellId > 0)
        {
            auto observed = RecoverySpellMask(effect.SpellId);
            if (!observed)
                return 0;
            mask |= observed;
        }
    return mask;
}

bool IsPveRecoveryItemUseAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target, Item const* item)
{
    auto* player = ai.GetBot();
    auto* carried = player && item ? player->GetItemByGuid(item->GetGUID()) : nullptr;
    if (!player || !item || !carried || carried != item || (target && target != player) || !QuietOwnedCohort(ai) ||
        item->GetOwnerGUID() != player->GetGUID() || !item->GetCount() || item->IsInTrade() ||
        player->CanUseItem(carried) != EQUIP_ERR_OK || !GetPveRecoveryItemMask(*player, item->GetTemplate()) ||
        !RecoverySpellMask(spell))
        return false;
    return std::any_of(std::begin(item->GetTemplate()->Spells), std::end(item->GetTemplate()->Spells),
                       [&](auto const& effect)
                       {
                           return effect.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE && effect.SpellId > 0 &&
                                  static_cast<std::uint32_t>(effect.SpellId) == spell;
                       });
}

std::optional<PveRecoveryItemStack> ObservePveRecoveryItem(Player& owner, PveRecoverySupplyKind kind)
{
    if (!KindMask(kind))
        return std::nullopt;
    std::optional<PveRecoveryItemStack> selected;
    auto consider = [&](Item* item)
    {
        if (!item || !item->GetCount() || item->GetOwnerGUID() != owner.GetGUID() || item->IsInTrade() ||
            owner.CanUseItem(item) != EQUIP_ERR_OK)
            return;
        auto const* native = item->GetTemplate();
        auto mask = GetPveRecoveryItemMask(owner, native);
        if (!(mask & KindMask(kind)))
            return;
        if (!selected ||
            std::pair{native->RequiredLevel, mask} > std::pair{selected->RequiredLevel, selected->RecoveryMask})
            selected = PveRecoveryItemStack{item->GetGUID().GetRawValue(), item->GetEntry(), item->GetCount(),
                                            native->RequiredLevel, mask};
    };
    if (!VisitCarried(owner, consider))
        return std::nullopt;
    return selected;
}

bool IsPveQuietProvisioningCohort(PlayerbotAI& ai) { return QuietOwnedCohort(ai); }

bool HasPveUsableSupply(Player& owner, PveRecoverySupplyKind kind, std::uint32_t minimumRequiredLevel,
                        std::uint64_t excludedGuid)
{
    auto count = CountSupply(owner, owner, kind, minimumRequiredLevel, excludedGuid);
    return count && *count > 0;
}

bool HasPveRecoverySupplyReserve(Player& owner, PveConjuredWaterStack const& item)
{
    return item.RecoveryMask && !(item.RecoveryMask & ~3u) &&
           (!(item.RecoveryMask & 1) ||
            HasPveUsableSupply(owner, PveRecoverySupplyKind::Food, item.RequiredLevel, item.Guid)) &&
           (!(item.RecoveryMask & 2) ||
            HasPveUsableSupply(owner, PveRecoverySupplyKind::Water, item.RequiredLevel, item.Guid));
}

std::optional<PveConjuredWaterStack> ObservePveConjuredSupplyStack(Player& mage, Player& receiver,
                                                                   PveRecoverySupplyKind kind)
{
    if (mage.getClass() != CLASS_MAGE || &mage == &receiver || !KindMask(kind) ||
        (kind == PveRecoverySupplyKind::Water && !receiver.GetMaxPower(POWER_MANA)) ||
        mage.FindMap() != receiver.FindMap() || !mage.InSamePhase(&receiver))
        return std::nullopt;
    auto known = KnownSupplies(mage, receiver, kind);
    if (!known)
        return std::nullopt;
    std::optional<PveConjuredWaterStack> selected;
    std::optional<RecoverySpell> selection;
    auto consider = [&](Item* item)
    {
        if (!item || !item->GetCount() || item->GetOwnerGUID() != mage.GetGUID() || item->IsInTrade() ||
            !item->CanBeTraded(false, true) || !known->contains(item->GetEntry()))
            return;
        auto const& candidate = known->at(item->GetEntry());
        PveConjuredWaterStack stack{item->GetGUID().GetRawValue(), item->GetEntry(), item->GetCount(),
                                    candidate.RequiredLevel, candidate.Mask};
        if ((stack.Count <= 1 && !HasPveRecoverySupplyReserve(mage, stack)) ||
            HasPveUsableSupply(receiver, kind, stack.RequiredLevel))
            return;
        ItemPosCountVec destinations;
        if (receiver.CanStoreItem(NULL_BAG, NULL_SLOT, destinations, item, false) != EQUIP_ERR_OK)
            return;
        if (!selection || Prefer(candidate, *selection))
        {
            selection = candidate;
            selected = stack;
        }
    };
    if (!VisitCarried(mage, consider))
        return std::nullopt;
    return selected;
}

std::optional<PveConjuredWaterStack> ObservePveConjuredWaterStack(Player& mage, Player& receiver)
{
    return ObservePveConjuredSupplyStack(mage, receiver, PveRecoverySupplyKind::Water);
}
std::optional<std::uint32_t> ObservePveUsableDrinkCount(Player& player, std::uint32_t minimumRequiredLevel,
                                                        std::uint64_t excludedGuid)
{
    return CountSupply(player, player, PveRecoverySupplyKind::Water, minimumRequiredLevel, excludedGuid);
}
std::optional<std::uint32_t> ObservePveUsableFoodCount(Player& player, std::uint32_t minimumRequiredLevel,
                                                       std::uint64_t excludedGuid)
{
    return CountSupply(player, player, PveRecoverySupplyKind::Food, minimumRequiredLevel, excludedGuid);
}
bool HasPveUsableDrink(Player& player, std::uint32_t minimumRequiredLevel, std::uint64_t excludedGuid)
{
    return HasPveUsableSupply(player, PveRecoverySupplyKind::Water, minimumRequiredLevel, excludedGuid);
}
std::uint32_t FindPveWaterPreparationSpell(PlayerbotAI& ai)
{
    return FindPreparation(ai, PveRecoverySupplyKind::Water);
}
std::uint32_t FindPveFoodPreparationSpell(PlayerbotAI& ai) { return FindPreparation(ai, PveRecoverySupplyKind::Food); }
bool IsPveWaterPreparationSpellAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    return spell && target == ai.GetBot() && spell == FindPveWaterPreparationSpell(ai);
}
bool IsPveFoodPreparationSpellAllowed(PlayerbotAI& ai, std::uint32_t spell, Unit* target)
{
    return spell && target == ai.GetBot() && spell == FindPveFoodPreparationSpell(ai);
}
bool ExecutePveWaterPreparation(PlayerbotAI& ai)
{
    auto spell = FindPveWaterPreparationSpell(ai);
    return spell && ai.CanCastSpell(spell, ai.GetBot()) && ai.CastSpell(spell, ai.GetBot());
}
bool ExecutePveFoodPreparation(PlayerbotAI& ai)
{
    auto spell = FindPveFoodPreparationSpell(ai);
    return spell && ai.CanCastSpell(spell, ai.GetBot()) && ai.CastSpell(spell, ai.GetBot());
}
bool PveWaterPreparationAction::isPossible()
{
    auto spell = FindPveWaterPreparationSpell(*botAI);
    return spell && botAI->CanCastSpell(spell, bot);
}
bool PveFoodPreparationAction::isPossible()
{
    auto spell = FindPveFoodPreparationSpell(*botAI);
    return spell && botAI->CanCastSpell(spell, bot);
}
Unit* PveWaterPreparationAction::GetTarget() { return bot; }
Unit* PveFoodPreparationAction::GetTarget() { return bot; }
}  // namespace PlayerbotPve

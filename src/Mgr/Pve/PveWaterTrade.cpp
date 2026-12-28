/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveWaterTrade.h"

#include <algorithm>
#include <memory>
#include <optional>

#include "Bag.h"
#include "Group.h"
#include "Item.h"
#include "ItemPackets.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "PlayerbotOperation.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "PveRunMapStore.h"
#include "PveWaterPreparation.h"
#include "TradeData.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
std::optional<std::pair<std::uint8_t, std::uint8_t>> ReserveSlot(Player& player, Item* item)
{
    auto valid = [&](std::uint8_t bag, std::uint8_t slot)
    {
        if (player.GetItemByPos(bag, slot))
            return false;
        ItemPosCountVec destinations;
        return player.CanStoreItem(bag, slot, destinations, item, false) == EQUIP_ERR_OK;
    };
    for (std::uint8_t slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        if (valid(INVENTORY_SLOT_BAG_0, slot))
            return std::pair{std::uint8_t(INVENTORY_SLOT_BAG_0), slot};
    for (std::uint8_t bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
        if (auto* bag = player.GetBagByPos(bagSlot))
        {
            if (bag->GetBagSize() > 36)
                return std::nullopt;
            for (std::uint32_t slot = 0; slot < bag->GetBagSize(); ++slot)
                if (valid(bagSlot, static_cast<std::uint8_t>(slot)))
                    return std::pair{bagSlot, static_cast<std::uint8_t>(slot)};
        }
    return std::nullopt;
}

struct WaterRequest
{
    PveStagedRunFrame Source;
    PveActorIdentity Giver;
    PveActorIdentity Receiver;
    PveConjuredWaterStack Item;
    Milliseconds Deadline = 0;
    PveRecoverySupplyKind Kind = PveRecoverySupplyKind::Water;
};

Player* Resolve(PveActorIdentity const& identity)
{
    auto* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid(identity.Guid));
    auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
    auto* session = player ? player->GetSession() : nullptr;
    return player && ai && session && session->GetSessionOrigin() == SessionOrigin::Headless &&
                   session->GetSessionEpoch() == identity.SessionEpoch && ai->GetInstanceEpoch() == identity.AiEpoch
               ? player
               : nullptr;
}

bool SameOwner(WaterRequest const& request)
{
    auto now = MonotonicNow();
    if (!request.Deadline || request.Deadline <= now || !request.Source.IsCurrent(now) ||
        !sPlayerbotAIConfig.EnableRandomBotTrading)
        return false;
    auto current =
        PveRunMapStore::Instance().Read(request.Source.Group, request.Source.ProfileId, request.Source.Instance, now);
    auto* giver = Resolve(request.Giver);
    auto* receiver = Resolve(request.Receiver);
    auto* ai = giver ? sPlayerbotsMgr.GetLifecycleAI(giver) : nullptr;
    return current && HasSamePveStagedRunSource(request.Source, *current) && giver && receiver && ai &&
           giver->getClass() == CLASS_MAGE && receiver->getClass() != CLASS_MAGE &&
           (request.Kind == PveRecoverySupplyKind::Food ||
            (request.Kind == PveRecoverySupplyKind::Water && receiver->GetMaxPower(POWER_MANA))) &&
           giver->FindMap() == receiver->FindMap() && giver->InSamePhase(receiver) &&
           giver->IsWithinDistInMap(receiver, TRADE_DISTANCE, false) && IsPveQuietProvisioningCohort(*ai) &&
           request.Source.IsCurrent(MonotonicNow());
}

std::optional<WaterRequest> Demand(PlayerbotAI& ai, PveRecoverySupplyKind kind)
{
    auto* player = ai.GetBot();
    if ((kind != PveRecoverySupplyKind::Food && kind != PveRecoverySupplyKind::Water) || !player ||
        player->getClass() != CLASS_MAGE || !player->GetGroup() || !sPlayerbotAIConfig.EnableRandomBotTrading ||
        !IsPveQuietProvisioningCohort(ai) || player->GetTradeData())
        return std::nullopt;
    auto frame = PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), player->GetMapId(),
                                                 player->GetInstanceId(), MonotonicNow());
    if (!frame)
        return std::nullopt;
    auto giver = std::find_if(frame->Members.begin(), frame->Members.end(), [&](auto const& member)
                              { return member.Actor.Ticket.Actor.Guid == player->GetGUID().GetRawValue(); });
    if (giver == frame->Members.end())
        return std::nullopt;
    for (auto role : {Role::Healer, Role::Damage, Role::Tank})
        for (auto const& member : frame->Members)
        {
            if (member.Role != role || member.Actor.Ticket.Actor == giver->Actor.Ticket.Actor)
                continue;
            auto* receiver = ObjectAccessor::GetPlayer(*player, ObjectGuid(member.Actor.Ticket.Actor.Guid));
            if (!receiver || receiver->getClass() == CLASS_MAGE ||
                (kind == PveRecoverySupplyKind::Water && !receiver->GetMaxPower(POWER_MANA)) ||
                receiver->GetTradeData() || !player->IsWithinDistInMap(receiver, TRADE_DISTANCE, false))
                continue;
            auto item = ObservePveConjuredSupplyStack(*player, *receiver, kind);
            if (!item)
                continue;
            WaterRequest request{*frame,
                                 giver->Actor.Ticket.Actor,
                                 member.Actor.Ticket.Actor,
                                 *item,
                                 std::min(frame->LeaseDeadline, MonotonicNow() + 1000),
                                 kind};
            if (SameOwner(request))
                return request;
        }
    return std::nullopt;
}

// The original trade opcodes are PROCESS_THREADUNSAFE. Only this world queue consumer invokes them.
// The request stores identities, exact inventory values and sealed source witnesses, never native pointers.
class WaterTradeOperation final : public PlayerbotOperation
{
public:
    explicit WaterTradeOperation(WaterRequest request) : _request(std::move(request)) {}
    bool HandlesOwnAccess() const override { return true; }
    ObjectGuid GetBotGuid() const override { return ObjectGuid(_request.Giver.Guid); }
    std::string GetName() const override
    {
        return _request.Kind == PveRecoverySupplyKind::Food ? "Owned native food provision"
                                                            : "Owned native water provision";
    }
    bool IsValid() const override { return SameOwner(_request); }

    bool Execute() override
    {
        if (!SameOwner(_request))
            return false;
        auto* giver = Resolve(_request.Giver);
        auto* receiver = Resolve(_request.Receiver);
        if (!giver || !receiver || giver->GetTradeData() || receiver->GetTradeData())
            return false;
        auto observed = ObservePveConjuredSupplyStack(*giver, *receiver, _request.Kind);
        auto* item = giver->GetItemByGuid(ObjectGuid(_request.Item.Guid));
        if (!observed || *observed != _request.Item || !item || item->GetEntry() != _request.Item.Entry ||
            item->GetCount() != _request.Item.Count || item->GetOwnerGUID() != giver->GetGUID())
            return false;
        auto gift = _request.Item;
        if (!HasPveRecoverySupplyReserve(*giver, gift))
        {
            auto slot = ReserveSlot(*giver, item);
            if (gift.Count <= 1 || !slot || !SameOwner(_request))
                return false;
            WorldPackets::Item::SplitItem split{WorldPacket(CMSG_SPLIT_ITEM)};
            split.SourceBag = item->GetBagSlot();
            split.SourceSlot = item->GetSlot();
            split.DestinationBag = slot->first;
            split.DestinationSlot = slot->second;
            split.Count = 1;
            giver->GetSession()->HandleSplitItemOpcode(split);
            giver = Resolve(_request.Giver);
            receiver = Resolve(_request.Receiver);
            item = giver ? giver->GetItemByGuid(ObjectGuid(gift.Guid)) : nullptr;
            auto* reserve = giver ? giver->GetItemByPos(slot->first, slot->second) : nullptr;
            if (!SameOwner(_request) || !giver || !receiver || !item || !reserve ||
                reserve->GetGUID().GetRawValue() == gift.Guid || reserve->GetEntry() != gift.Entry ||
                reserve->GetCount() != 1 || reserve->GetOwnerGUID() != giver->GetGUID() ||
                item->GetEntry() != gift.Entry || item->GetCount() != gift.Count - 1 ||
                !HasPveRecoverySupplyReserve(*giver, gift))
                return false;
            --gift.Count;  // Observe the exact original native stack split; never write a count here.
        }
        auto before = receiver->GetItemCount(gift.Entry, false);
        WorldPacket initiate(CMSG_INITIATE_TRADE);
        initiate << receiver->GetGUID();
        giver->GetSession()->HandleInitiateTradeOpcode(initiate);
        auto* ownedGive = giver->GetTradeData();
        auto* ownedReceive = receiver->GetTradeData();
        if (!ownedGive || !ownedReceive || !ownedGive->IsInitiator() || ownedReceive->IsInitiator())
            return false;

        // Native pointers remain local to one synchronous world operation. Never retain across ticks.
        auto ownPair = [&]
        {
            auto* currentGiver = Resolve(_request.Giver);
            auto* currentReceiver = Resolve(_request.Receiver);
            return currentGiver && currentReceiver && currentGiver->GetTradeData() == ownedGive &&
                   currentReceiver->GetTradeData() == ownedReceive && currentGiver->GetTrader() == currentReceiver &&
                   currentReceiver->GetTrader() == currentGiver;
        };
        auto cancelOwned = [&]
        {
            if (ownPair())
            {
                WorldPacket cancel(CMSG_CANCEL_TRADE);
                Resolve(_request.Giver)->GetSession()->HandleCancelTradeOpcode(cancel);
            }
            return false;
        };
        auto cleanOffer = [&]
        {
            if (!ownPair() || ownedGive->GetMoney() || ownedReceive->GetMoney() || ownedGive->GetSpell() ||
                ownedReceive->GetSpell())
                return false;
            for (std::uint8_t slot = 0; slot < TRADE_SLOT_COUNT; ++slot)
            {
                if (ownedReceive->GetItem(static_cast<TradeSlots>(slot)))
                    return false;
                if (auto* offered = ownedGive->GetItem(static_cast<TradeSlots>(slot)))
                    if (slot != 0 || offered->GetGUID().GetRawValue() != gift.Guid ||
                        offered->GetEntry() != gift.Entry || offered->GetCount() != gift.Count)
                        return false;
            }
            return true;
        };
        if (!SameOwner(_request) || !cleanOffer())
            return cancelOwned();
        WorldPacket begin(CMSG_BEGIN_TRADE);
        receiver->GetSession()->HandleBeginTradeOpcode(begin);
        if (!SameOwner(_request) || !cleanOffer() || !ownedGive->IsWindowOpen() || !ownedReceive->IsWindowOpen())
            return cancelOwned();
        item = giver->GetItemByGuid(ObjectGuid(gift.Guid));
        if (!item || item->GetCount() != gift.Count || item->IsInTrade())
            return cancelOwned();
        WorldPacket offer(CMSG_SET_TRADE_ITEM);
        offer << std::uint8_t(0) << item->GetBagSlot() << item->GetSlot();
        giver->GetSession()->HandleSetTradeItemOpcode(offer);
        if (!SameOwner(_request) || !cleanOffer() || !ownedGive->GetItem(static_cast<TradeSlots>(0)) ||
            ownedGive->HasSentOfferChanged() || ownedReceive->HasSentOfferChanged())
            return cancelOwned();
        WorldPacket acceptGiver(CMSG_ACCEPT_TRADE);
        acceptGiver << ownedReceive->GetServerStateIndex();
        giver->GetSession()->HandleAcceptTradeOpcode(acceptGiver);
        if (!SameOwner(_request) || !cleanOffer() || !ownedGive->IsAccepted())
            return cancelOwned();
        WorldPacket acceptReceiver(CMSG_ACCEPT_TRADE);
        acceptReceiver << ownedGive->GetServerStateIndex();
        receiver->GetSession()->HandleAcceptTradeOpcode(acceptReceiver);
        giver = Resolve(_request.Giver);
        receiver = Resolve(_request.Receiver);
        if (!giver || !receiver || giver->GetTradeData() || receiver->GetTradeData() ||
            giver->GetItemByGuid(ObjectGuid(gift.Guid)) ||
            receiver->GetItemCount(gift.Entry, false) < before + gift.Count)
            return cancelOwned();
        LOG_DEBUG("playerbots", "PvE native recovery supply actor={} recipient={} entry={} count={} kind={}",
                  _request.Giver.Guid, _request.Receiver.Guid, gift.Entry, gift.Count, unsigned(_request.Kind));
        return true;
    }

private:
    WaterRequest const _request;
};
}  // namespace

bool HasPveWaterTradeDemand(PlayerbotAI& ai) { return Demand(ai, PveRecoverySupplyKind::Water).has_value(); }
bool HasPveFoodTradeDemand(PlayerbotAI& ai) { return Demand(ai, PveRecoverySupplyKind::Food).has_value(); }

bool QueuePveWaterTrade(PlayerbotAI& ai)
{
    auto request = Demand(ai, PveRecoverySupplyKind::Water);
    return request && PlayerbotWorldThreadProcessor::instance().QueueOperation(
                          std::make_unique<WaterTradeOperation>(std::move(*request)));
}
bool QueuePveFoodTrade(PlayerbotAI& ai)
{
    auto request = Demand(ai, PveRecoverySupplyKind::Food);
    return request && PlayerbotWorldThreadProcessor::instance().QueueOperation(
                          std::make_unique<WaterTradeOperation>(std::move(*request)));
}
}  // namespace PlayerbotPve

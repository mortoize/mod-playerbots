/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "NativeResurrectRequest.h"

#include <algorithm>
#include <map>
#include <mutex>

#include "Group.h"
#include "GroupRosterStore.h"
#include "NativeMapParty.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveRunActionGuard.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
struct Offers
{
    std::mutex Mutex;
    std::map<std::pair<std::uint64_t, std::uint64_t>, NativePartyResurrectOffer> Actors;
};
Offers& OfferStore()
{
    static Offers store;
    return store;
}

std::optional<NativePartyResurrectOffer> CaptureOfferContext(Player& target, Player& caster, std::uint32_t spell)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&target);
    auto* session = caster.GetSession();
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    auto root = sSpellMgr->GetFirstSpellInChain(spell);
    if (!ai || !session || session->IsLoggingOut() || !info ||
        (root != 2006 && root != 2008 && root != 7328 && root != 20484 && root != 50769) ||
        (!info->HasEffect(SPELL_EFFECT_RESURRECT) && !info->HasEffect(SPELL_EFFECT_RESURRECT_NEW)))
        return std::nullopt;
    auto origin = ReadPveDeathOrigin(*ai);
    auto party = EncounterHelpers::ObserveCurrentMapParty(&target, 40);
    if (!origin || !party || std::find(party->begin(), party->end(), &caster) == party->end())
        return std::nullopt;
    return NativePartyResurrectOffer{*origin, caster.GetGUID().GetRawValue(), session->GetSessionEpoch(), spell};
}

bool MatchesOriginalOffer(Player& target, Player const& caster)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&target);
    if (!ai || !HasPveAutomaticRunHold(*ai))
        return true;  // Ordinary human/master-directed acceptance keeps its existing policy.
    auto origin = ReadPveDeathOrigin(*ai);
    if (!origin)
        return false;
    auto& store = OfferStore();
    std::lock_guard lock(store.Mutex);
    auto found = store.Actors.find({origin->Actor.Guid, origin->Actor.AiEpoch});
    auto* session = caster.GetSession();
    return found != store.Actors.end() && found->second.Origin == *origin && session &&
           found->second.CasterGuid == caster.GetGUID().GetRawValue() &&
           found->second.CasterSessionEpoch == session->GetSessionEpoch();
}
}  // namespace

std::optional<NativePartyResurrectOffer> BeginNativePartyResurrectOffer(Player& target, Player& caster,
                                                                        std::uint32_t spell)
{
    if (target.isResurrectRequested())
        return std::nullopt;
    return CaptureOfferContext(target, caster, spell);
}

bool CommitNativePartyResurrectOffer(Player& target, Player& caster, NativePartyResurrectOffer const& source)
{
    auto current = CaptureOfferContext(target, caster, source.Spell);
    if (!current || *current != source || !target.isResurrectRequestedBy(caster.GetGUID()))
        return false;
    auto& store = OfferStore();
    std::lock_guard lock(store.Mutex);
    auto key = std::pair{source.Origin.Actor.Guid, source.Origin.Actor.AiEpoch};
    if (!store.Actors.contains(key) && store.Actors.size() >= 4096)
        return false;
    store.Actors.insert_or_assign(key, source);
    return true;
}

void RemoveNativePartyResurrectOffer(std::uint64_t guid, std::uint64_t aiEpoch)
{
    auto& store = OfferStore();
    std::lock_guard lock(store.Mutex);
    store.Actors.erase({guid, aiEpoch});
}

ObjectGuid FindNativePartyResurrectCaster(Player& target)
{
    auto const* group = target.GetGroup();
    auto const* targetSession = target.GetSession();
    if (target.IsAlive() || !target.IsInWorld() || target.IsBeingTeleported() || target.HasPreventResurectionAura() ||
        !target.isResurrectRequested() || !group || !target.FindMap() || !targetSession ||
        targetSession->IsLoggingOut() ||
        (target.HasResurrectRequestTimer() && !target.InArena() && target.HasCorpseReclaimDelay()))
        return {};
    auto const groupGuid = group->GetGUID().GetRawValue();
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(groupGuid, MonotonicNow());
    if (!roster || roster->Members.size() > 40 ||
        std::none_of(roster->Members.begin(), roster->Members.end(),
                     [&](auto const& member) {
                         return member.Guid == target.GetGUID().GetRawValue() &&
                                member.SessionEpoch == targetSession->GetSessionEpoch();
                     }))
        return {};
    // World owns membership/session enumeration. This owner-map action consumes only its fresh
    // immutable values, then resolves the one native caster on the target's current map.
    for (auto const& member : roster->Members)
    {
        ObjectGuid guid(member.Guid);
        if (guid == target.GetGUID() || !target.isResurrectRequestedBy(guid))
            continue;
        // The caster may have died after landing the offer. The native saved request remains valid.
        auto* caster = ObjectAccessor::GetPlayer(target, guid);
        auto const* session = caster ? caster->GetSession() : nullptr;
        if (caster && session && session->GetSessionEpoch() == member.SessionEpoch && !session->IsLoggingOut() &&
            !caster->IsBeingTeleported() && caster->GetGroup() == group && caster->InSamePhase(&target) &&
            MatchesOriginalOffer(target, *caster) &&
            rosters.IsCurrent(groupGuid, roster->Revision, MonotonicNow(), roster->Authority))
            return guid;
        return {};
    }
    return {};
}
}  // namespace PlayerbotPve

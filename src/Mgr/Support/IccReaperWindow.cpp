/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "IccReaperWindow.h"

#include "Creature.h"
#include "Group.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
// boss_the_lich_king.cpp targets the current victim only on application. Its periodic effect
// stays on that player even when another tank takes over. SpellDifficulty.dbc rows 2284 and 2278.
Aura* EncounterAura(Unit& target, uint32 root)
{
    if (!target.IsInWorld() || !target.IsAlive() || target.GetMapId() != 631 || !target.IsPlayer())
        return nullptr;

    auto* instance = target.GetInstanceScript();
    if (!instance || instance->GetBossState(12) != IN_PROGRESS)
        return nullptr;

    auto* boss = target.GetMap()->GetCreature(instance->GetGuidData(12));
    if (!boss || boss->GetEntry() != 36597 || !boss->IsAlive() || !boss->IsInWorld() || !boss->IsInCombat() ||
        !boss->InSamePhase(&target))
        return nullptr;

    auto native = sSpellMgr->GetSpellIdForDifficulty(root, boss);
    return native ? target.GetAura(native, boss->GetGUID()) : nullptr;
}
}  // namespace

bool IccReaperWindow::Matches(IccReaperWindow const& current) const
{
    return Boss == current.Boss && Holder == current.Holder && AuraCookie == current.AuraCookie &&
           Applied == current.Applied && Spell == current.Spell && current.Remaining <= Remaining;
}

std::optional<IccReaperWindow> ObserveIccReaper(Unit& target)
{
    auto* aura = EncounterAura(target, 69409);
    auto* tick = aura ? aura->GetEffect(EFFECT_1) : nullptr;
    if (!tick || tick->GetAuraType() != SPELL_AURA_PERIODIC_DAMAGE || tick->GetTickNumber() ||
        tick->GetPeriodicTimer() <= 0 || tick->GetPeriodicTimer() > 5000 ||
        aura->GetDuration() < tick->GetPeriodicTimer())
        return std::nullopt;

    return IccReaperWindow{aura->GetCasterGUID().GetRawValue(),
                           target.GetGUID().GetRawValue(),
                           reinterpret_cast<std::uintptr_t>(aura),
                           aura->GetApplyTime(),
                           aura->GetId(),
                           static_cast<uint32>(tick->GetPeriodicTimer())};
}

bool AutonomousIccReaperPair(Player& next, Player& current)
{
    auto* group = next.GetGroup();
    if (!group || !group->isRaidGroup() || group != current.GetGroup() || &next == &current ||
        group->GetMembersCount() > 25)
        return false;

    unsigned tanks = 0;
    for (auto const& slot : group->GetMemberSlots())
    {
        auto* player = ObjectAccessor::GetPlayer(next, slot.guid);
        if (!player || player->GetGroup() != group || !player->GetSession() ||
            player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            return false;

        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        if (!ai || ai->GetMaster())
            return false;

        auto role = slot.roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
        bool assigned = role == lfg::PLAYER_ROLE_TANK || (slot.flags & MEMBER_FLAG_MAINTANK);
        if (assigned != (player == &next || player == &current))
            return false;
        if (!assigned)
            continue;

        auto const& support = ai->GetSupportState();
        if (!player->IsAlive() || player->IsBeingTeleported() || player->GetVehicle() || player->GetCharmerGUID() ||
            player->GetCombatManager().HasPvPCombat() || support.IsPaused() || support.Intent() ||
            support.DueIntent() || PlayerbotAdmin::IsBlocked(slot.guid) || PlayerbotAdmin::IsHeld(slot.guid) ||
            PlayerbotAdmin::IsSaving(slot.guid))
            return false;

        ++tanks;
    }
    return tanks == 2;
}

bool HasIccInfest(Unit& target) { return EncounterAura(target, 70541) != nullptr; }

bool ProtectedForReaper(Unit& target, uint32 remaining)
{
    for (auto id : {871u, 498u, 22812u, 48792u, 47788u, 33206u, 6940u, 70940u})
        if (auto* aura = target.GetAura(id); aura && aura->GetDuration() > static_cast<int32>(remaining))
            return true;

    return false;
}
}  // namespace PlayerbotPve

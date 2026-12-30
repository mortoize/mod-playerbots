/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "VoATriggers.h"

#include <array>

#include "Creature.h"
#include "EncounterMarkers.h"
#include "EncounterTank.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SupportExecutionPolicy.h"
#include "TemporarySummon.h"
#include "VoAPolicy.h"
#include "WorldSession.h"

namespace
{
// vault_of_archavon.h and instance_vault_of_archavon.cpp expose the exact boss
// via GetGuidData. GetData only answers DATA_STONED; it cannot prove engagement.
constexpr uint32 Emalon = 1;
constexpr uint32 Toravon = 3;
constexpr uint32 ToravonEntry = 38433;
constexpr uint32 OverchargeSource = 64218;

Creature* EngagedBoss(PlayerbotAI* ai, uint32 event)
{
    auto* player = ai ? ai->GetBot() : nullptr;
    auto* map = player ? player->FindMap() : nullptr;
    if (!map || map->GetId() != 624 || !map->GetInstanceId() || !map->IsRaid() ||
        (map->GetDifficulty() != RAID_DIFFICULTY_10MAN_NORMAL &&
         map->GetDifficulty() != RAID_DIFFICULTY_25MAN_NORMAL) ||
        !player->GetGroup() || !player->GetGroup()->isRaidGroup() || !player->IsAlive() || !player->IsInWorld() ||
        player->IsBeingTeleported() || player->GetVehicle() || player->IsDuringRemoveFromWorld() ||
        !player->IsInCombat() || ai->GetSupportState().IsPaused() || player->GetCharmerGUID())
        return nullptr;
    auto* instance = player->GetInstanceScript();
    auto* boss = instance ? map->GetCreature(instance->GetGuidData(event)) : nullptr;
    if (!boss || boss->GetEntry() != (event == Emalon ? uint32(BOSS_EMALON) : ToravonEntry) || !boss->IsAlive() ||
        !boss->IsInWorld() || boss->IsEvadingAttacks() || !boss->InSamePhase(player) || !boss->IsInCombat() ||
        !boss->IsWithinDistInMap(player, 120.0f) || !player->IsValidAttackTarget(boss))
        return nullptr;
    auto* victim = boss->GetVictim() ? boss->GetVictim()->ToPlayer() : nullptr;
    return victim && victim->IsAlive() && victim->GetGroup() == player->GetGroup() && boss->IsInCombatWith(victim)
               ? boss
               : nullptr;
}

Creature* MinionTarget(Player& player, Creature& boss, bool pickup)
{
    std::array<VoAPolicy::Minion, 4> candidates{};
    std::size_t count = 0;
    std::list<Creature*> minions;
    boss.GetCreatureListWithEntryInGrid(minions, NPC_TEMPEST_MINION, 120.0f);
    if (minions.size() > 16)
        return nullptr;
    for (auto* creature : minions)
    {
        auto* summon = creature ? creature->ToTempSummon() : nullptr;
        if (!summon || summon->GetSummonerGUID() != boss.GetGUID() || !summon->IsAlive() || !summon->IsInWorld() ||
            !summon->InSamePhase(&player) || !summon->IsInCombat() || summon->IsEvadingAttacks() ||
            !player.IsValidAttackTarget(summon) || summon->HasBreakableByDamageCrowdControlAura())
            continue;
        if (count == candidates.size())
            return nullptr;
        auto* victim = summon->GetVictim() ? summon->GetVictim()->ToPlayer() : nullptr;
        bool loose = pickup && victim && victim != &player && victim->IsAlive() &&
                     victim->GetGroup() == player.GetGroup() && summon->IsInCombatWith(victim) &&
                     (!PlayerbotAI::IsTank(victim) ||
                      (victim == boss.GetVictim() && EncounterHelpers::IsFreeEncounterTank(victim))) &&
                     !summon->HasAuraType(SPELL_AURA_MOD_TAUNT) && player.IsWithinLOSInMap(summon);
        auto* aura = summon->GetAura(AURA_OVERCHARGE);
        candidates[count++] = {summon->GetGUID().GetRawValue(), summon->HasAura(OverchargeSource, boss.GetGUID()),
                               aura ? unsigned(aura->GetStackAmount()) : 0u, loose};
    }
    auto guid = VoAPolicy::Select(std::span{candidates}.first(count), pickup);
    return guid ? player.FindMap()->GetCreature(ObjectGuid(guid)) : nullptr;
}

unsigned Frostbite(Unit& tank)
{
    unsigned stacks = 0;
    for (auto id : {72004u, 72098u})
        if (auto* aura = tank.GetAura(id))
            stacks += aura->GetStackAmount();
    return stacks;
}
}  // namespace

Unit* VoAEmalonTarget(PlayerbotAI* ai, bool marker)
{
    auto* boss = EngagedBoss(ai, Emalon);
    if (!boss)
        return nullptr;
    auto* player = ai->GetBot();
    if (player->GetPositionZ() < 80 || player->IsFalling())
        return nullptr;
    if (marker)
    {
        if (!PlayerbotAI::IsMainTank(player) || !EncounterHelpers::MayMarkEncounter(*player))
            return nullptr;
        auto* charge = MinionTarget(*player, *boss, false);
        auto* focus = charge ? charge : boss;
        return player->GetGroup()->GetTargetIcon(7) != focus->GetGUID() ? focus : nullptr;
    }
    if (!ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets")->Get().empty())
        return nullptr;
    if (PlayerbotAI::IsMainTank(player))
        return boss;
    if (!PlayerbotAI::IsDps(player) || PlayerbotAI::IsTank(player) || PlayerbotAI::IsHeal(player))
        return nullptr;
    auto* charge = MinionTarget(*player, *boss, false);
    return charge ? charge : boss;
}

Unit* VoAEmalonNova(PlayerbotAI* ai)
{
    auto* boss = EngagedBoss(ai, Emalon);
    if (!boss)
        return nullptr;
    auto* player = ai->GetBot();
    auto spell = boss->FindCurrentSpellBySpellId(SPELL_LIGHTNING_NOVA_10_MAN)   ? SPELL_LIGHTNING_NOVA_10_MAN
                 : boss->FindCurrentSpellBySpellId(SPELL_LIGHTNING_NOVA_25_MAN) ? SPELL_LIGHTNING_NOVA_25_MAN
                                                                                : 0u;
    return player->GetPositionZ() >= 80 &&
                   VoAPolicy::Retreat(spell, player->GetDistance(boss), PlayerbotAI::IsTank(player))
               ? boss
               : nullptr;
}

Unit* VoAEmalonRecovery(PlayerbotAI* ai)
{
    auto* boss = EngagedBoss(ai, Emalon);
    if (!boss)
        return nullptr;
    auto* player = ai->GetBot();
    return VoAPolicy::GroundRecovery(player->GetPositionZ(), boss->GetHomePosition().GetPositionZ(),
                                     player->IsFalling())
               ? boss
               : nullptr;
}

uint32 VoATauntSpell(PlayerbotAI* ai) { return EncounterHelpers::EncounterTauntSpell(*ai->GetBot()); }

Unit* VoATauntTarget(PlayerbotAI* ai)
{
    auto* boss = EngagedBoss(ai, Emalon);
    auto* toravon = boss ? nullptr : EngagedBoss(ai, Toravon);
    if (!boss && !toravon)
        return nullptr;
    auto* player = ai->GetBot();
    auto spell = VoATauntSpell(ai);
    if (!spell || !EncounterHelpers::IsFreeEncounterTank(player) || !PlayerbotAI::IsTank(player) ||
        !player->HasActiveSpell(spell) || player->IsNonMeleeSpellCast(false) || player->IsCrowdControlled() ||
        player->GetSpellHistory()->HasCooldown(spell))
        return nullptr;
    auto tanks = EncounterHelpers::CurrentNativeTankSource(player);
    if (!tanks || tanks->Main.IsEmpty())
        return nullptr;
    if (boss)
        return tanks->AssistIndex(player, true) == 0 && player->GetPositionZ() >= 80
                   ? MinionTarget(*player, *boss, true)
                   : nullptr;
    auto* victim = toravon->GetVictim()->ToPlayer();
    if (victim == player || !PlayerbotAI::IsTank(victim) || !player->IsInCombatWith(toravon) ||
        toravon->HasAuraType(SPELL_AURA_MOD_TAUNT) || !player->IsWithinLOSInMap(toravon))
        return nullptr;
    bool pair = (tanks->Main == victim->GetGUID() && tanks->AssistIndex(player) == 0) ||
                (tanks->Main == player->GetGUID() && tanks->AssistIndex(victim) == 0);
    return VoAPolicy::Swap(Frostbite(*victim), Frostbite(*player), pair, EncounterHelpers::IsFreeEncounterTank(victim))
               ? toravon
               : nullptr;
}

bool EmalonMarkBossTrigger::IsActive() { return VoAEmalonTarget(botAI, true) != nullptr; }
bool EmalonLightingNovaTrigger::IsActive() { return VoAEmalonNova(botAI) != nullptr; }
bool EmalonOverchargeTrigger::IsActive()
{
    auto* target = VoAEmalonTarget(botAI, false);
    return target && AI_VALUE(Unit*, "current target") != target;
}
bool EmalonFallFromFloorTrigger::IsActive() { return VoAEmalonRecovery(botAI) != nullptr; }
bool VoATauntTrigger::IsActive() { return VoATauntTarget(botAI) != nullptr; }

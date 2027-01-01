/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ICCShared.h"

#include <algorithm>
#include <map>

#include "EncounterMarkers.h"
#include "ICCActions.h"
#include "ICCEncounterContext.h"
#include "ICCScripts.h"
#include "ICCTriggers.h"
#include "IccDeathwhisperPolicy.h"
#include "IccLichKingPolicy.h"
#include "IccTankAndSporePolicy.h"
#include "IccTankHandoff.h"
#include "InstanceScript.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveReadinessRuntime.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "Timer.h"
#include "WorldSession.h"

namespace
{
std::vector<Creature*> IccGetCreaturesByEntry(WorldObject* searcher, uint32 entry, float range)
{
    std::list<Creature*> raw;
    searcher->GetCreatureListWithEntryInGrid(raw, entry, range);

    std::vector<Creature*> out;
    out.reserve(raw.size());
    for (Creature* c : raw)
        if (c && c->IsAlive())
            out.push_back(c);

    return out;
}
}  // namespace

std::vector<Creature*> IccGetCreaturesByEntries(WorldObject* searcher, std::initializer_list<uint32> entries,
                                                float range)
{
    std::vector<Creature*> out;
    for (uint32 entry : entries)
    {
        auto part = IccGetCreaturesByEntry(searcher, entry, range);
        out.insert(out.end(), part.begin(), part.end());
    }
    std::sort(out.begin(), out.end(), [](Creature const* a, Creature const* b) { return a->GetGUID() < b->GetGUID(); });
    out.erase(std::unique(out.begin(), out.end()), out.end());

    return out;
}

namespace
{
bool HoldsTankRole(Player& player)
{
    if (PlayerbotAI::IsTank(&player))
        return true;

    if (auto* group = player.GetGroup())
        for (auto const& slot : group->GetMemberSlots())
            if (slot.guid == player.GetGUID())
                return (slot.roles & lfg::PLAYER_ROLE_TANK) || (slot.flags & MEMBER_FLAG_MAINTANK);

    return false;
}

bool FreeTank(Player& player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    auto guid = player.GetGUID();
    return ai && player.GetSession() && player.GetSession()->GetSessionOrigin() == SessionOrigin::Headless &&
           !player.IsBeingTeleported() && !player.IsDuringRemoveFromWorld() && !player.GetCharmerGUID() &&
           !player.GetVehicle() && !ai->GetSupportState().IsPaused() && !ai->GetSupportState().Intent() &&
           !ai->GetSupportState().DueIntent() && !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) &&
           !PlayerbotAdmin::IsSaving(guid);
}

bool AssignedTankPair(Player& next, Player& current)
{
    auto* group = next.GetGroup();
    if (!group || !group->isRaidGroup() || current.GetGroup() != group || &current == &next ||
        !PlayerbotAI::IsTank(&next) || !PlayerbotAI::IsTank(&current) || !FreeTank(next) || !FreeTank(current) ||
        sPlayerbotsMgr.GetLifecycleAI(&next)->GetMaster() || sPlayerbotsMgr.GetLifecycleAI(&current)->GetMaster())
        return false;

    unsigned tanks = 0;
    for (auto const& slot : group->GetMemberSlots())
    {
        auto roles = slot.roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
        bool assigned = roles == lfg::PLAYER_ROLE_TANK || (slot.flags & MEMBER_FLAG_MAINTANK);
        if (assigned != (slot.guid == next.GetGUID() || slot.guid == current.GetGUID()))
            return false;
        if (assigned)
            ++tanks;
    }
    return tanks == 2 && IccTankControlMatches(next, current);
}

unsigned HandoffStacks(Player& player, Unit& boss)
{
    uint32 id = boss.GetEntry() == 37813 ? 72410 : sSpellMgr->GetSpellIdForDifficulty(72219, &boss);
    if (boss.GetEntry() == IccDeathwhisperPolicy::Boss)
        id = IccDeathwhisperPolicy::Touch;
    auto* aura = player.GetAura(id, boss.GetGUID());
    return aura ? aura->GetStackAmount() : 0;
}
}  // namespace

bool IccMatchesTankAssignments(PlayerbotPve::PveOwnedRunFrame const& owner,
                               PlayerbotPve::PveOwnedRunMember const& candidate,
                               PlayerbotPve::PveOwnedRunMember const& holder, std::uint64_t group,
                               std::uint32_t instance, std::uint8_t difficulty, std::uint64_t now)
{
    using namespace PlayerbotPve;
    return owner.ProfileId == 631 && owner.Instance == instance && owner.Group == group &&
           owner.Difficulty == difficulty && owner.State == PveRunState::Running && owner.IsCurrent(now) &&
           candidate.Actor.Guid != holder.Actor.Guid && candidate.AssignedRole == Role::Tank &&
           holder.AssignedRole == Role::Tank &&
           std::find(owner.Members.begin(), owner.Members.end(), candidate) != owner.Members.end() &&
           std::find(owner.Members.begin(), owner.Members.end(), holder) != owner.Members.end();
}

bool IccTankControlMatches(Player& candidate, Player& holder)
{
    using namespace PlayerbotPve;
    auto* next = sPlayerbotsMgr.GetLifecycleAI(&candidate);
    auto* current = sPlayerbotsMgr.GetLifecycleAI(&holder);
    auto* group = candidate.GetGroup();
    if (!next || !current || !group || group != holder.GetGroup() || !candidate.FindMap() ||
        holder.FindMap() != candidate.FindMap() || candidate.GetMapId() != 631)
        return false;
    if (!HasPveAutomaticRunHold(*next) && !HasPveAutomaticRunHold(*current))
        return true;
    if (!IsPveRunWaiting(*next) || !IsPveRunWaiting(*current))
        return false;

    // A claim can survive a control change. Require the exact two assignments in one current run.
    auto tank = [](Player& player, PlayerbotAI& ai)
    {
        auto& state = ai.GetSupportState();
        return PveOwnedRunMember{CapturePveActor(&player, &ai), Role::Tank, state.ControlEpoch(),
                                 state.CaptureControlAuthority(), player.GetSubGroup()};
    };
    auto actor = tank(candidate, *next);
    auto id = group->GetGUID().GetRawValue();
    auto owner = PveRunOwnershipStore::Instance().Read(id, actor.Actor, MonotonicNow());
    return owner && IccMatchesTankAssignments(*owner, actor, tank(holder, *current), id, candidate.GetInstanceId(),
                                               candidate.GetMap()->GetDifficulty(), MonotonicNow());
}

bool IccProtectCurrentTank(Player& bot, Unit& boss)
{
    auto* current = boss.GetVictim() ? boss.GetVictim()->ToPlayer() : nullptr;
    return current && current != &bot && bot.GetGroup() && bot.GetGroup() == current->GetGroup() &&
           current->IsAlive() && HoldsTankRole(*current);
}

bool IccNeedsTankHandoff(Player& candidate, Unit& boss)
{
    auto* instance = candidate.GetInstanceScript();
    bool lady = boss.GetEntry() == IccDeathwhisperPolicy::Boss;
    auto selector = lady ? 1u : boss.GetEntry() == 37813 ? 3u : 4u;
    if (!instance || candidate.GetMapId() != 631 || (!lady && boss.GetEntry() != 37813 && boss.GetEntry() != 36626) ||
        instance->GetBossState(selector) != IN_PROGRESS || instance->GetGuidData(selector) != boss.GetGUID() ||
        !boss.IsAlive() || !boss.IsInWorld() || !boss.IsInCombatWith(&candidate) || !candidate.IsAlive() ||
        !IccProtectCurrentTank(candidate, boss))
        return false;

    Player& current = *boss.GetVictim()->ToPlayer();
    auto stacks = HandoffStacks(current, boss);
    auto next = HandoffStacks(candidate, boss);
    bool needed = lady ? IccDeathwhisperPolicy::Swap(boss.GetMap()->IsHeroic(),
                                                     boss.HasAura(IccDeathwhisperPolicy::Barrier), stacks, next)
                       : IccTankAndSporePolicy::NeedHandoff(boss.GetEntry(), stacks, next);
    return needed && !candidate.HealthBelowPct(70) && candidate.GetExactDist(&current) <= 6.0f &&
           candidate.IsWithinMeleeRange(&boss) && AssignedTankPair(candidate, current);
}

bool IccTryTankHandoff(PlayerbotAI& ai, Unit& boss)
{
    return IccNeedsTankHandoff(*ai.GetBot(), boss) && IccCastClassTaunt(ai.GetBot(), &ai, &boss);
}

bool IccCastClassTaunt(Player* bot, PlayerbotAI* botAI, Unit* target)
{
    if (!bot || !botAI || botAI->GetBot() != bot || !target || !target->IsCreature() || !target->IsAlive() ||
        !bot->IsAlive() || !bot->IsInWorld() || !target->IsInWorld() || bot->GetMapId() != 631 ||
        target->GetMap() != bot->GetMap() || !bot->InSamePhase(target) || !bot->IsValidAttackTarget(target) ||
        target->IsControlledByPlayer() || target->GetVictim() == bot || target->HasAuraType(SPELL_AURA_MOD_TAUNT) ||
        !target->IsInCombat() || bot->IsNonMeleeSpellCast(false) || !FreeTank(*bot))
        return false;

    auto* victim = target->GetVictim() ? target->GetVictim()->ToPlayer() : nullptr;
    if (victim && HoldsTankRole(*victim) &&
        (!victim->GetSession() || victim->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
         victim->GetGroup() != bot->GetGroup()))
        return false;
    if ((target->GetEntry() == 37813 || target->GetEntry() == 36626 ||
         target->GetEntry() == IccDeathwhisperPolicy::Boss) &&
        !IccNeedsTankHandoff(*bot, *target))
        return false;

    uint32 id = 0;
    switch (bot->getClass())
    {
        case CLASS_PALADIN:
            id = SPELL_TAUNT_PALADIN;
            break;
        case CLASS_DEATH_KNIGHT:
            id = SPELL_TAUNT_DK;
            break;
        case CLASS_DRUID:
            id = SPELL_TAUNT_DRUID;
            break;
        case CLASS_WARRIOR:
            id = SPELL_TAUNT_WARRIOR;
            break;
        default:
            return false;
    }

    auto now = getMSTime();
    auto& last = IcecrownHelpers::IccState(bot->GetInstanceId()).lastTauntMs[bot->GetGUID()];
    if ((last && getMSTimeDiff(last, now) < 500) || !bot->HasActiveSpell(id) ||
        bot->GetSpellHistory()->HasCooldown(id) ||
        !PlayerbotPve::SupportExecutionPolicy::AllowSpell(*botAI, id, target) || !botAI->CanCastSpell(id, target) ||
        !botAI->CastSpell(id, target))
        return false;

    last = now;
    return true;
}

std::optional<bool> IccTryClassCC(Player* bot, PlayerbotAI* botAI, Unit* target)
{
    if (!target || !target->IsAlive())
        return std::nullopt;

    char const* spell = nullptr;
    switch (bot->getClass())
    {
        case CLASS_MAGE:         spell = "Frost Nova"; break;
        case CLASS_DRUID:        spell = "Entangling Roots"; break;
        case CLASS_PALADIN:      spell = "Hammer of Justice"; break;
        case CLASS_WARRIOR:      spell = "Hamstring"; break;
        case CLASS_HUNTER:       spell = "Concussive Shot"; break;
        case CLASS_ROGUE:        spell = "Kidney Shot"; break;
        case CLASS_SHAMAN:       spell = "Frost Shock"; break;
        case CLASS_DEATH_KNIGHT: spell = "Chains of Ice"; break;
        case CLASS_PRIEST:       spell = "Psychic Scream"; break;
        case CLASS_WARLOCK:      spell = "Fear"; break;
        default:                 return std::nullopt;
    }

    if (botAI->HasAura(spell, target))
        return std::nullopt;

    uint32 const now = getMSTime();
    uint32& last = IcecrownHelpers::IccState(bot->GetInstanceId()).lastCcMs[bot->GetGUID()];
    if (last != 0 && getMSTimeDiff(last, now) < 500)
        return std::nullopt;
    last = now;

    return botAI->CastSpell(spell, target);
}

void IccEnsureIconOn(Player* bot, PlayerbotAI* botAI, int8 icon, Unit* target)
{
    if (!target)
        return;

    Group* group = bot->GetGroup();
    if (!group)
        return;

    Unit* current = botAI->GetUnit(group->GetTargetIcon(icon));
    if (!current || !current->IsAlive() || current != target)
        EncounterHelpers::SetBotEncounterIcon(bot, group, icon, target->GetGUID());
}

bool IccBossCastingBlisteringCold(Unit* boss)
{
    return boss && (boss->FindCurrentSpellBySpellId(SPELL_BLISTERING_COLD1) ||
                    boss->FindCurrentSpellBySpellId(SPELL_BLISTERING_COLD2) ||
                    boss->FindCurrentSpellBySpellId(SPELL_BLISTERING_COLD3) ||
                    boss->FindCurrentSpellBySpellId(SPELL_BLISTERING_COLD4));
}

bool IccBossCastingRemorselessWinter(Unit* boss)
{
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING))
        return false;

    return boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER1) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER2) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER3) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER4) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER5) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER6) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER7) ||
           boss->FindCurrentSpellBySpellId(SPELL_REMORSELESS_WINTER8);
}

bool IccBossHasRemorselessWinter(Unit* boss)
{
    if (!boss)
        return false;

    if (boss->HasAura(SPELL_REMORSELESS_WINTER1) || boss->HasAura(SPELL_REMORSELESS_WINTER2) ||
        boss->HasAura(SPELL_REMORSELESS_WINTER3) || boss->HasAura(SPELL_REMORSELESS_WINTER4) ||
        boss->HasAura(SPELL_REMORSELESS_WINTER5) || boss->HasAura(SPELL_REMORSELESS_WINTER6) ||
        boss->HasAura(SPELL_REMORSELESS_WINTER7) || boss->HasAura(SPELL_REMORSELESS_WINTER8))
        return true;

    return IccBossCastingRemorselessWinter(boss);
}

bool IccAnyGroupMemberHasAura(Player* bot, uint32 spellId)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (member && member->GetGroup() == group && member->IsInWorld() && member->IsAlive() &&
            !member->IsBeingTeleported() && member->GetMap() == bot->GetMap() && member->InSamePhase(bot) &&
            member->HasAura(spellId))
            return true;
    }

    return false;
}

bool IccAnyBloodPrincePresent(PlayerbotAI* botAI)
{
    return botAI->GetAiObjectContext()->GetValue<IccBpcBotState>("icc bpc state")->Get().Group != nullptr;
}

int32 IccLichKingPlagueDeadline(PlayerbotAI* botAI, Unit* carrier)
{
    Aura* plague = carrier ? botAI->GetAura("Necrotic Plague", carrier) : nullptr;
    if (!plague)
        return 30000;
    int32 deadline = plague->GetDuration();
    if (AuraEffect* periodic = plague->GetEffect(EFFECT_0); periodic && periodic->IsPeriodic())
        deadline = std::min(deadline, periodic->GetPeriodicTimer());
    // Existing automatic cures retain their native pulses; a cast multiplier cannot stop them.
    if (Aura* abolish = botAI->GetAura("Abolish Disease", carrier))
        for (uint8 index = 0; index < MAX_SPELL_EFFECTS; ++index)
            if (AuraEffect* effect = abolish->GetEffect(index); effect && effect->IsPeriodic())
                deadline = std::min(deadline, effect->GetPeriodicTimer());
    return deadline;
}

bool IccLichKingMayDispelPlague(PlayerbotAI* botAI, Unit* carrier, ObjectGuid addGuid)
{
    if (!carrier || !carrier->IsAlive() || !botAI->HasAura("Necrotic Plague", carrier))
        return false;
    Creature* add = carrier->GetMap()->GetCreature(addGuid);
    bool const hasAdd = add && add->IsAlive();
    float const addDistance = hasAdd ? carrier->GetExactDist(add) : 200.0f;
    float nearestPlayer = 200.0f;
    for (auto const& ref : carrier->GetMap()->GetPlayers())
    {
        Player* player = ref.GetSource();
        if (player && player != carrier && player->IsAlive() && !player->IsGameMaster() && player->InSamePhase(carrier))
            nearestPlayer = std::min(nearestPlayer, carrier->GetExactDist(player));
    }
    return IccLichKingPolicy::MayDispelPlague(addDistance, nearestPlayer, IccLichKingPlagueDeadline(botAI, carrier),
                                              hasAdd);
}

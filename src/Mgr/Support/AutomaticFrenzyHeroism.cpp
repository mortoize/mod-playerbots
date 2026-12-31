/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticFrenzyHeroism.h"

#include <algorithm>
#include <limits>
#include <vector>

#include "AutomaticManaSupport.h"
#include "Creature.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "HeroismCoveragePolicy.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportCasterRotation.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
// icecrown_citadel.h and instance_icecrown_citadel.cpp identify this exact boss and state slot.
constexpr uint32 Saurfang = 37813;
constexpr uint32 Selector = 3;
constexpr uint32 Frenzy = 72737;

Creature* Encounter(Player& actor)
{
    if (!actor.IsInWorld() || actor.GetMapId() != 631 || !actor.GetGroup() || !actor.GetGroup()->isRaidGroup() ||
        !actor.GetInstanceId() || !actor.FindMap())
        return nullptr;
    auto* map = actor.GetMap()->ToInstanceMap();
    auto* script = map ? map->GetInstanceScript() : nullptr;
    auto* boss = script && script->GetBossState(Selector) == IN_PROGRESS ? script->GetCreature(Selector) : nullptr;
    return boss && boss->GetEntry() == Saurfang && boss->GetMap() == map && boss->IsAlive() && boss->IsInWorld() &&
                   !boss->IsEvadingAttacks() && boss->IsInCombat() && !boss->IsControlledByPlayer() &&
                   !boss->GetCharmerOrOwnerGUID() && actor.InSamePhase(boss) && actor.IsInCombatWith(boss)
               ? boss
               : nullptr;
}

// SpellInfoCorrections.cpp and the two spell_sha_* scripts enforce both per-player lockouts.
bool Bound(uint32 spell, char const* name)
{
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(spell);
    auto id = sObjectMgr->GetScriptId(name);
    return id && std::any_of(first, last, [id](auto const& binding) { return binding.second == id; });
}

bool NativeHeroism(uint32 spell)
{
    auto const* info = sSpellMgr->GetSpellInfo(spell);
    return IsHeroismSpell(spell) && info && info->GetDuration() == 40000 &&
           info->ExcludeTargetAuraSpell == (spell == 32182 ? 57723u : 57724u) &&
           info->Effects[0].ApplyAuraName == SPELL_AURA_MOD_MELEE_RANGED_HASTE &&
           info->Effects[2].ApplyAuraName == SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK &&
           Bound(spell, spell == 32182 ? "spell_sha_heroism" : "spell_sha_bloodlust") &&
           Bound(spell, "playerbots_support_aura_observer");
}

std::vector<std::uint64_t> Recipients(Player& actor, Creature& boss, GroupRosterSnapshot const& roster,
                                      SupportReservations& ledger, Milliseconds now, TaskToken const* own)
{
    // boss_deathbringer_saurfang.cpp::DamageTaken casts Frenzy once below 31%. Never infer it from HP alone.
    auto* frenzy = boss.GetAuraEffect(Frenzy, EFFECT_0, boss.GetGUID());
    auto* victim = boss.GetVictim() ? boss.GetVictim()->ToPlayer() : nullptr;
    auto spell = KnownSupportSpell(actor, AbilityFamily::Heroism);
    if (!frenzy || frenzy->GetAuraType() != SPELL_AURA_MOD_MELEE_HASTE || frenzy->GetAmount() <= 0 ||
        !boss.GetMaxHealth() || !boss.HealthBelowPct(31) || !victim || !victim->IsAlive() ||
        victim->GetGroup() != actor.GetGroup() || !victim->IsInCombatWith(&boss) || !actor.IsValidAttackTarget(&boss) ||
        !roster.Raid || roster.Members.size() > 25 || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || roster.Revision != ledger.Context().WorldRosterRevision ||
        roster.GroupGuid != ledger.Context().GroupGuid || actor.getClass() != CLASS_SHAMAN ||
        !FindAutomaticManaCaster(actor, roster, ledger) || actor.IsCrowdControlled() || !NativeHeroism(spell))
        return {};
    for (auto const& task : ledger.Snapshot())
    {
        if ((own && *own == task.Token) || FailedBeforeSupportCast(task))
            continue;
        if ((task.Family == AbilityFamily::Heroism && task.EffectWindow.End > now) ||
            (!IsTerminal(task.State) && task.Token.Actor.Guid == actor.GetGUID().GetRawValue()) ||
            (task.Family == AbilityFamily::PowerInfusion && task.CastWindow.Begin < now + 40000 &&
             task.EffectWindow.End > now))
            return {};
    }

    std::vector<std::uint64_t> required;
    bool seenVictim = false;
    bool seenCaster = false;
    for (auto const& row : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(actor, ObjectGuid(row.Guid));
        if (!p || !p->IsAlive())
            continue;
        auto* cast = p->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        auto status = ObserveHeroismStatus(*p);
        if (status == HeroismStatus::Active || p->HasAura(10060) ||
            (cast && cast->GetSpellInfo() && IsHeroismSpell(cast->GetSpellInfo()->Id) &&
             cast->getState() == SPELL_STATE_PREPARING && cast->GetCastTimeRemaining() > 0))
            return {};
        seenVictim |= p == victim;
        if (status != HeroismStatus::Available || !p->IsInCombatWith(&boss))
            continue;
        seenCaster |= p == &actor;
        required.push_back(row.Guid);
    }
    // A named subset must not evade the untargeted majority rule. Require a majority of the entire roster.
    if (!seenCaster || !seenVictim || required.size() * 2 <= roster.Members.size() ||
        !CanDeliverHeroism(actor, spell, roster, required))
        return {};
    std::sort(required.begin(), required.end());
    return required;
}
}  // namespace

bool ReserveHeroismForFrenzy(Player& shaman)
{
    return Encounter(shaman) && NativeHeroism(KnownSupportSpell(shaman, AbilityFamily::Heroism));
}

bool RecheckFrenzyHeroism(PlayerbotAI& ai, SupportTask const& task, GroupRosterSnapshot const& roster,
                          SupportReservations& ledger, Milliseconds now)
{
    auto marker = std::find_if(task.Claims.begin(), task.Claims.end(),
                               [&](auto const& claim)
                               {
                                   return claim.Resource.ActorGuid == task.Token.Actor.Guid &&
                                          claim.Resource.Kind == ResourceKind::TargetAura &&
                                          claim.Resource.Value == Frenzy;
                               });
    if (marker == task.Claims.end())
        return true;
    auto* actor = ai.GetBot();
    auto* boss = actor ? Encounter(*actor) : nullptr;
    return boss && boss->GetGUID().GetRawValue() == marker->Resource.TargetGuid && !task.AssignmentAuthority &&
           !task.Trigger.Authority && task.CastWindow.Contains(now) && !task.Recipients.empty() &&
           task.TargetGuid == actor->GetGUID().GetRawValue() &&
           FindAutomaticManaCaster(*actor, roster, ledger) == &ai &&
           Recipients(*actor, *boss, roster, ledger, now, &task.Token) == task.Recipients;
}

void AssignFrenzyHeroism(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                         SupportReservations& ledger, Milliseconds now, SubmitFrenzyHeroism const& submit)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !roster.Raid || players.size() < 2 || players.size() > 25 ||
        ledger.Context().MapId != 631 || !now || now > std::numeric_limits<Milliseconds>::max() - 41000)
        return;
    std::vector<Player*> shamans;
    for (auto* p : players)
        if (p && p->getClass() == CLASS_SHAMAN && (p->HasActiveSpell(32182) || p->HasActiveSpell(2825)) &&
            !p->IsNonMeleeSpellCast(false))
            shamans.push_back(p);
    if (shamans.empty())
        return;
    auto prior = ledger.Snapshot();
    auto failed = [&](Player* p)
    {
        return std::any_of(prior.begin(), prior.end(),
                           [&](auto const& task)
                           {
                               return task.Family == AbilityFamily::Heroism && FailedBeforeSupportCast(task) &&
                                      task.Token.Actor.Guid == p->GetGUID().GetRawValue();
                           });
    };
    std::sort(shamans.begin(), shamans.end(),
              [&](Player* a, Player* b) { return failed(a) != failed(b) ? !failed(a) : a->GetGUID() < b->GetGUID(); });
    for (auto* actor : shamans)
    {
        auto* ai = FindAutomaticManaCaster(*actor, roster, ledger);
        auto* boss = Encounter(*actor);
        if (!ai || !boss || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent())
            continue;
        auto spell = KnownSupportSpell(*actor, AbilityFamily::Heroism);
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        if (!info || !ForecastAvailableSupportBudget(*actor, spell))
            continue;
        auto cooldown = ObserveSupportCooldown(*actor, *info);
        if (!cooldown || *cooldown)
            continue;
        SupportRequest request;
        request.Family = AbilityFamily::Heroism;
        request.TargetGuid = actor->GetGUID().GetRawValue();
        request.Recipients = Recipients(*actor, *boss, roster, ledger, now, nullptr);
        // CanCastSpell invokes PlayerbotPveSpellObserver::OnSpellCheckCast. Before assignment it is
        // correctly rejected as the class boost. Check native readiness now and castability under the due token.
        auto delay = ObserveSupportCastStartDelay(*actor, *info);
        if (request.Recipients.empty() || !delay || *delay || actor->HasUnitState(UNIT_STATE_LOST_CONTROL))
            continue;
        request.CastWindow = {now, now + 1000};
        request.EffectWindow = {now, now + 41000};
        if (submit(*ai, request, boss->GetGUID().GetRawValue()))
            return;
    }
}
}  // namespace PlayerbotPve

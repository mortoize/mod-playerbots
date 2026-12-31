/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutomaticPowerInfusion.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "AutomaticManaSupport.h"
#include "Creature.h"
#include "EncounterTargetPolicy.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveRunActionGuard.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "ThreatManager.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 Infusion = 10060;
constexpr Milliseconds StartWindow = 1000;

bool LiveMember(Player& actor, Player& member, GroupRosterMember const& row)
{
    auto* session = member.GetSession();
    return session && !session->IsLoggingOut() && session->GetSessionEpoch() == row.SessionEpoch && member.IsAlive() &&
           member.IsInWorld() && !member.IsDuringRemoveFromWorld() && !member.IsBeingTeleported() &&
           member.GetGroup() == actor.GetGroup() && member.GetSubGroup() == row.Subgroup &&
           member.FindMap() == actor.FindMap() && actor.InSamePhase(&member) && actor.IsFriendlyTo(&member) &&
           !member.GetCharmerGUID() && !member.GetVehicle() && !member.GetCombatManager().HasPvPCombat() &&
           ((row.Kind == RosterMemberKind::Human && session->GetSessionOrigin() == SessionOrigin::HumanClient) ||
            (row.Kind == RosterMemberKind::Bot && session->GetSessionOrigin() == SessionOrigin::Headless));
}

bool NativeInfusion(SpellInfo const& info)
{
    auto const& haste = info.Effects[EFFECT_0];
    auto const& cost = info.Effects[EFFECT_1];
    return info.Id == Infusion && info.GetMaxDuration() == 15000 && !info.IsChanneled() &&
           haste.Effect == SPELL_EFFECT_APPLY_AURA && haste.ApplyAuraName == SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK &&
           cost.Effect == SPELL_EFFECT_APPLY_AURA && cost.ApplyAuraName == SPELL_AURA_MOD_POWER_COST_SCHOOL_PCT &&
           haste.TargetA.GetTarget() == TARGET_UNIT_TARGET_ALLY && haste.DieSides == 1 &&
           cost.TargetA.GetTarget() == TARGET_UNIT_TARGET_ALLY && cost.DieSides == 1 &&
           haste.MiscValue == SPELL_SCHOOL_MASK_MAGIC && cost.MiscValue == SPELL_SCHOOL_MASK_MAGIC &&
           haste.BasePoints == 19 && cost.BasePoints == -21;
}

// This cast is evidence of current work. Infusion cannot shorten an already prepared cast.
bool HealingNow(Player& healer, std::span<Player* const> injured)
{
    auto* spell = healer.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!spell || spell->GetCaster() != &healer || spell->IsTriggered() || spell->getState() != SPELL_STATE_PREPARING ||
        spell->GetCastTimeRemaining() <= 0 || !spell->GetSpellInfo() || spell->GetSpellInfo()->IsChanneled() ||
        spell->GetSpellInfo()->PowerType != POWER_MANA || !spell->GetSpellInfo()->HasEffect(SPELL_EFFECT_HEAL))
        return false;
    auto* target = spell->m_targets.GetUnitTarget();
    return std::find(injured.begin(), injured.end(), target) != injured.end();
}

// Personal spell-power windows in paired Spell.dbc. Only an applied self-owned effect counts.
// 53909 Wild Magic, 64713 Flame of the Heavens, 67669 Elusive Power, 71605/71636 Siphoned Power,
// 72416 Frostforged Sage and 72418 Chilling Knowledge. No item or proc is initiated by this planner.
bool ActiveBurst(Player& caster, SpellInfo const& info, uint32 through)
{
    for (auto id : {53909u, 64713u, 67669u, 71605u, 71636u, 72416u, 72418u})
    {
        auto* effect = caster.GetAuraEffect(id, EFFECT_0, caster.GetGUID());
        if (effect && effect->GetAuraType() == SPELL_AURA_MOD_DAMAGE_DONE && effect->GetAmount() > 0 &&
            (effect->GetMiscValue() & info.GetSchoolMask()) && effect->GetBase()->GetDuration() > 0 &&
            static_cast<uint32>(effect->GetBase()->GetDuration()) > through)
            return true;
    }
    return false;
}

bool TankHasLead(Player& caster, Unit& enemy, GroupRosterSnapshot const& roster)
{
    auto* victim = enemy.GetVictim();
    auto* tank = victim ? victim->ToPlayer() : nullptr;
    if (!tank || tank == &caster || !tank->IsInCombatWith(&enemy))
        return false;
    auto row = std::find_if(roster.Members.begin(), roster.Members.end(),
                            [&](auto const& m) { return m.Guid == tank->GetGUID().GetRawValue(); });
    if (row == roster.Members.end() || !LiveMember(caster, *tank, *row))
        return false;
    auto role = row->Roles & (lfg::PLAYER_ROLE_DAMAGE | lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER);
    if (role != lfg::PLAYER_ROLE_TANK && !(row->Flags & MEMBER_FLAG_MAINTANK))
        return false;

    // This is a conservative current margin, not a prediction of the next critical hit.
    auto lead = enemy.GetThreatMgr().GetThreat(tank);
    auto threat = enemy.GetThreatMgr().GetThreat(&caster);
    return std::isfinite(lead) && lead > 0 && std::isfinite(threat) && threat > 0 && threat < lead * 0.70f;
}

bool CastingBurst(Player& caster, GroupRosterSnapshot const& roster, SupportReservations& ledger)
{
    auto* cast = caster.GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!cast || cast->GetCaster() != &caster || cast->getState() != SPELL_STATE_PREPARING || cast->IsTriggered() ||
        cast->GetCastTimeRemaining() <= 0 || caster.isMoving())
        return false;

    auto const* info = cast->GetSpellInfo();
    auto* target = cast->m_targets.GetUnitTarget();
    if (!info || info->PowerType != POWER_MANA || !(info->GetSchoolMask() & SPELL_SCHOOL_MASK_MAGIC) ||
        !caster.HasActiveSpell(info->Id) || info->IsChanneled() || info->IsTargetingArea() || !target ||
        !target->IsCreature() || !target->IsAlive() || !target->IsInWorld() || target->FindMap() != caster.FindMap() ||
        !caster.InSamePhase(target) || !caster.IsInCombatWith(target) || !caster.IsValidAttackTarget(target) ||
        target->IsControlledByPlayer() || target->GetCharmerOrOwnerGUID() ||
        target->HasBreakableByDamageCrowdControlAura() || target->IsCrowdControlled() ||
        target->ToCreature()->IsEvadingAttacks() || IsEncounterProtectedTarget(&caster, target) ||
        !caster.IsWithinLOSInMap(target) || !caster.isInFront(target) || target->IsImmunedToSpell(info, &caster))
        return false;

    bool direct = false;
    for (auto const& effect : info->GetEffects())
    {
        if (effect.ChainTarget > 1)
            return false;
        if (effect.Effect == SPELL_EFFECT_SCHOOL_DAMAGE && effect.TargetA.GetTarget() == TARGET_UNIT_TARGET_ENEMY &&
            !target->IsImmunedToSpellEffect(info, effect.EffectIndex, &caster))
            direct = true;
    }
    if (!direct || !TankHasLead(caster, *target, roster))
        return false;

    if (caster.GetSession()->GetSessionOrigin() == SessionOrigin::Headless)
    {
        auto* ai = FindAutomaticManaCaster(caster, roster, ledger);
        if (!ai || !AllowPveRunWaitingSpell(*ai, info->Id, target))
            return false;
    }

    auto range = ObserveSupportSpellMaximumRange(caster, *target, *info);
    auto next = PreviewSupportCastTime(caster, *info);
    auto power = ForecastSupportPowerWithoutDiscounts(caster, *info);
    if (!range || !caster.IsWithinDistInMap(target, *range) || !next || !*next || *next > 15000 ||
        cast->GetCastTimeRemaining() > 15000 || !power || !power->IsAffordable() || !power->CostUpperBound ||
        power->CostUpperBound > power->Current / 2)
        return false;

    // Only a subsequent spell can gain cast speed. Require room for a second ordinary cast without PI.
    auto through = static_cast<uint32>(cast->GetCastTimeRemaining()) + *next;
    return through < 15000 && ActiveBurst(caster, *info, through);
}

Player* SelectRecipient(Player& actor, GroupRosterSnapshot const& roster, SupportReservations& ledger,
                        TimeWindow window, TaskToken const* own)
{
    auto critical = sPlayerbotAIConfig.CriticalHealth;
    auto medium = sPlayerbotAIConfig.MediumHealth;
    if (!critical || critical >= medium || medium >= 100 || !roster.Authority ||
        !roster.Authority->load(std::memory_order_acquire) || roster.Revision != ledger.Context().WorldRosterRevision ||
        !actor.GetGroup() || actor.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid ||
        roster.GroupGuid != ledger.Context().GroupGuid || roster.Members.size() > 25 ||
        !FindAutomaticManaCaster(actor, roster, ledger) || actor.getClass() != CLASS_PRIEST ||
        KnownSupportSpell(actor, AbilityFamily::PowerInfusion) != Infusion || actor.IsCrowdControlled())
        return nullptr;
    auto const* info = sSpellMgr->GetSpellInfo(Infusion);
    if (!info || !NativeInfusion(*info))
        return nullptr;

    for (auto const& task : ledger.Snapshot())
    {
        if ((own && *own == task.Token) || FailedBeforeSupportCast(task))
            continue;
        if ((task.Family == AbilityFamily::Heroism || task.Family == AbilityFamily::PowerInfusion) &&
            task.EffectWindow.Overlaps(window))
            return nullptr;
        if (task.Token.Actor.Guid == actor.GetGUID().GetRawValue() && !IsTerminal(task.State))
            return nullptr;
    }

    std::vector<Player*> injured;
    std::vector<Player*> healers;
    std::vector<Player*> attackers;
    unsigned wounded = 0;
    bool seenActor = false;
    for (auto const& row : roster.Members)
    {
        auto* p = ObjectAccessor::GetPlayer(actor, ObjectGuid(row.Guid));
        if (!p || !p->IsAlive())
            continue;
        if (!LiveMember(actor, *p, row) || !p->GetMaxHealth() || !p->GetHealth())
            return nullptr;
        seenActor |= p == &actor;
        auto hp = std::uint64_t(p->GetHealth()) * 100;
        auto maximum = std::uint64_t(p->GetMaxHealth());
        if (hp <= maximum * critical || p->HasAura(Infusion))
            return nullptr;
        if (hp <= maximum * medium)
            ++wounded;
        if (p != &actor && !actor.IsWithinLOSInMap(p))
            continue;
        auto range = ObserveSupportSpellMaximumRange(actor, *p, *info);
        if (!range || !actor.IsWithinDistInMap(p, *range))
            continue;
        if (hp <= maximum * medium)
            injured.push_back(p);
        if (p != &actor && !PowerInfusionConflict(*p) && p->getPowerType() == POWER_MANA && p->GetPower(POWER_MANA) &&
            p->GetMaxPower(POWER_MANA) && p->GetCombatManager().HasPvECombat() && !p->IsCrowdControlled() &&
            !p->HasUnitFlag(UNIT_FLAG_SILENCED) && !p->IsImmunedToSpell(info, &actor) &&
            !p->IsImmunedToSpellEffect(info, EFFECT_0, &actor) && !p->IsImmunedToSpellEffect(info, EFFECT_1, &actor))
        {
            auto role = row.Roles & (lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE);
            if (IsAssignedManaHealer(*p, roster))
                healers.push_back(p);
            else if (role == lfg::PLAYER_ROLE_DAMAGE && !(row.Flags & MEMBER_FLAG_MAINTANK))
                attackers.push_back(p);
        }
    }
    if (!seenActor)
        return nullptr;
    Player* chosen = nullptr;
    // Keep the entire healing window free, even if a different priest sees the wounded members first.
    if (wounded < 2)
    {
        for (auto* attacker : attackers)
            if (CastingBurst(*attacker, roster, ledger) && (!chosen || attacker->GetGUID() < chosen->GetGUID()))
                chosen = attacker;
        return chosen;
    }
    if (injured.size() < 2)
        return nullptr;
    for (auto* healer : healers)
        if (HealingNow(*healer, injured) && (!chosen || healer->GetGUID() < chosen->GetGUID()))
            chosen = healer;
    return chosen;
}
}  // namespace

bool PowerInfusionConflict(Player& target)
{
    // Paired db_world spell_group 1122 (same effect) and 1123 (highest).
    return target.HasAura(Infusion) || target.HasAura(2825) || target.HasAura(32182) || target.HasAura(12042);
}

bool AutomaticInfusionStillNeeded(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger,
                                  Milliseconds now)
{
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, now);
    auto* actor = ai.GetBot();
    if (!roster || !actor || task.AssignmentAuthority || task.Trigger.Authority || task.Recipients.size() != 1 ||
        task.Recipients.front() != task.TargetGuid || !task.CastWindow.Contains(now) ||
        FindAutomaticManaCaster(*actor, *roster, ledger) != &ai)
        return false;
    auto* target = SelectRecipient(*actor, *roster, ledger, task.EffectWindow, &task.Token);
    return target && target->GetGUID().GetRawValue() == task.TargetGuid &&
           target->GetSession()->GetSessionEpoch() == task.TargetSessionEpoch;
}

void AutomaticPowerInfusion::Update(std::span<Player* const> players, GroupRosterSnapshot const& roster,
                                    SupportReservations& ledger, Milliseconds now, Submit const& submit)
{
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !now || players.size() < 2 || players.size() > 25 ||
        now > std::numeric_limits<Milliseconds>::max() - SupportReservations::PlanningHorizon)
        return;
    std::vector<Player*> candidates;
    for (auto* player : players)
        if (player && player->getClass() == CLASS_PRIEST && player->HasActiveSpell(Infusion) &&
            !player->IsNonMeleeSpellCast(false))
            candidates.push_back(player);
    if (candidates.empty())
        return;

    auto const* info = sSpellMgr->GetSpellInfo(Infusion);
    if (!info || !NativeInfusion(*info))
        return;
    std::sort(candidates.begin(), candidates.end(), [&](auto* a, auto* b)
              { return _rotation.Before(a->GetGUID().GetRawValue(), b->GetGUID().GetRawValue()); });
    for (auto* player : candidates)
    {
        auto* ai = FindAutomaticManaCaster(*player, roster, ledger);
        if (!ai || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent())
            continue;
        auto remaining = ObserveSupportCooldown(*player, *info);
        if (!remaining || *remaining || !ForecastAvailableSupportBudget(*player, Infusion))
            continue;
        SupportRequest request;
        request.Family = AbilityFamily::PowerInfusion;
        request.CastWindow = {now, now + StartWindow};
        request.EffectWindow = {now, request.CastWindow.End + static_cast<Milliseconds>(info->GetMaxDuration())};
        auto* recipient = SelectRecipient(*player, roster, ledger, request.EffectWindow, nullptr);
        if (!recipient || !ai->CanCastSpell(Infusion, recipient))
            continue;
        request.TargetGuid = recipient->GetGUID().GetRawValue();
        request.Recipients = {request.TargetGuid};
        if (submit(*ai, request))
        {
            _rotation.Record(player->GetGUID().GetRawValue());
            return;
        }
    }
}
}  // namespace PlayerbotPve

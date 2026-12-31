/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ShadowAuraMastery.h"

#include <algorithm>
#include <vector>

#include "AutomaticDefensiveSupport.h"
#include "AutomaticManaSupport.h"
#include "Creature.h"
#include "EncounterCastObserver.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "GroupSupportMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr uint32 Mastery = 31821;
constexpr uint32 Shadow = 48943;
constexpr Milliseconds Margin = 250;

// spell_pal_aura_mastery casts 64364. Its area filter must only admit the owner's Concentration Aura.
bool Binding(uint32 id, char const* name)
{
    auto [first, last] = sObjectMgr->GetSpellScriptsBounds(id);
    auto script = sObjectMgr->GetScriptId(name);
    return script && std::any_of(first, last, [script](auto const& row) { return row.second == script; });
}

// Paired AuraEffect::ApplySpellMod recalculates the owner's permanent area aura.
// HandleAuraModResistanceExclusive applies only the excess over competing effects.
bool Receives(Player& caster, Player& member, int32 amount)
{
    auto* effect = member.GetAuraEffect(Shadow, EFFECT_0, caster.GetGUID());
    if (!effect || effect->GetAuraType() != SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE ||
        effect->GetMiscValue() != SPELL_SCHOOL_MASK_SHADOW || effect->GetAmount() != amount ||
        effect->GetBase()->IsRemoved() || !effect->GetBase()->IsPermanent() || !effect->GetBase()->IsArea() ||
        effect->GetBase()->GetOwner() != &caster || effect->GetBase() != caster.GetAura(Shadow, caster.GetGUID()) ||
        !member.IsInWorld() || !member.IsAlive() || member.GetGroup() != caster.GetGroup() ||
        member.FindMap() != caster.FindMap() || !caster.InSamePhase(&member) || !caster.IsFriendlyTo(&member) ||
        member.IsDuringRemoveFromWorld() || member.IsBeingTeleported() || !member.GetSession())
        return false;
    auto radius = ObserveSupportSpellRadius(caster, *effect->GetSpellInfo(), EFFECT_0);
    return radius && caster.IsWithinDistInMap(&member, *radius) &&
           member.GetMaxPositiveAuraModifierByMiscMask(SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE, SPELL_SCHOOL_MASK_SHADOW,
                                                       effect) <= 130;
}

bool Ready(Player& caster, GroupRosterSnapshot const& roster, SupportReservations& ledger,
           SupportTrigger const& trigger, std::span<std::uint64_t const> recipients, Milliseconds now,
           TaskToken const* own)
{
    if (!trigger.SourceExecutedAt || !trigger.CanStart() || !caster.GetGroup() ||
        caster.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid || roster.Members.size() > 25 ||
        !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        roster.Revision != ledger.Context().WorldRosterRevision || recipients.size() < 2 || recipients.size() > 25 ||
        caster.getClass() != CLASS_PALADIN || !FindAutomaticManaCaster(caster, roster, ledger) ||
        caster.IsCrowdControlled() || KnownSupportSpell(caster, AbilityFamily::AuraMastery) != Mastery ||
        !caster.HasActiveSpell(Shadow) || !Receives(caster, caster, 130))
        return false;

    auto* source = caster.GetMap()->GetCreature(ObjectGuid(trigger.SourceGuid));
    auto const* root = source ? FindIccMitigationCast(source->GetEntry()) : nullptr;
    auto* spell = source ? source->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    auto const* hit = spell ? spell->GetSpellInfo() : nullptr;
    auto const* info = sSpellMgr->GetSpellInfo(Mastery);
    if (!root || !hit || !info || spell->getState() != SPELL_STATE_PREPARING || !source->IsInCombatWith(&caster) ||
        hit->Id != sSpellMgr->GetSpellIdForDifficulty(root->Root, source) ||
        hit->GetSchoolMask() != SPELL_SCHOOL_MASK_SHADOW || !hit->HasEffect(SPELL_EFFECT_SCHOOL_DAMAGE) ||
        hit->HasAttribute(SPELL_ATTR0_CU_BINARY_SPELL) || hit->HasAttribute(SPELL_ATTR4_NO_CAST_LOG) ||
        spell->GetCastTimeRemaining() <= static_cast<int32>(Margin) ||
        spell->GetCastTimeRemaining() >= info->GetMaxDuration() || !Binding(Mastery, "spell_pal_aura_mastery") ||
        !Binding(64364, "spell_pal_aura_mastery_immune") || !Binding(Mastery, "playerbots_support_aura_observer"))
        return false;

    for (auto const& task : ledger.Snapshot())
        if ((!own || task.Token != *own) && !FailedBeforeSupportCast(task) && now < task.EffectWindow.End &&
            ((task.Family == AbilityFamily::AuraMastery || task.Family == AbilityFamily::DivineGuardian ||
              task.Family == AbilityFamily::DivineSacrifice) &&
             task.CastWindow.Begin <= now + static_cast<Milliseconds>(spell->GetCastTimeRemaining())))
            return false;

    for (auto guid : recipients)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(guid));
        if (!p || !Receives(caster, *p, 130) || !p->IsInCombatWith(source) || !source->IsValidAttackTarget(p) ||
            !source->InSamePhase(p) || p->IsImmunedToSpell(hit, source) || ReceivesDivineGuardian(*p, roster))
            return false;
        if (p->HasAura(Mastery, p->GetGUID()) && p->HasAura(Shadow, p->GetGUID()))
            return false;
        auto member = std::find_if(roster.Members.begin(), roster.Members.end(),
                                   [guid](auto const& row) { return row.Guid == guid; });
        auto* session = p->GetSession();
        if (member == roster.Members.end() || member->SessionEpoch != session->GetSessionEpoch() ||
            session->IsLoggingOut() || member->Subgroup != p->GetSubGroup() ||
            member->Kind == RosterMemberKind::Unknown ||
            (member->Kind == RosterMemberKind::Bot && session->GetSessionOrigin() != SessionOrigin::Headless) ||
            (member->Kind == RosterMemberKind::Human && session->GetSessionOrigin() != SessionOrigin::HumanClient))
            return false;
    }
    return true;
}
}  // namespace

std::optional<TaskToken> ScheduleShadowMastery(std::span<Player* const> ordered, GroupRosterSnapshot const& roster,
                                               SupportReservations& ledger, EncounterCastSignal const& signal,
                                               std::span<std::uint64_t const> recipients, Milliseconds now)
{
    if (signal.ImpactAt <= now + Margin)
        return {};
    for (auto* p : ordered)
    {
        if (!p || p->getClass() != CLASS_PALADIN || !p->HasActiveSpell(Mastery))
            continue;
        auto prior = ledger.Snapshot(p->GetGUID().GetRawValue());
        if (std::any_of(prior.begin(), prior.end(),
                        [&](auto const& task)
                        {
                            return task.Family == AbilityFamily::AuraMastery &&
                                   task.Trigger.Authority == signal.Trigger.Authority && FailedBeforeSupportCast(task);
                        }))
            continue;
        auto* ai = FindAutomaticManaCaster(*p, roster, ledger);
        if (!ai || ai->GetSupportState().Intent() || ai->GetSupportState().DueIntent() ||
            p->IsNonMeleeSpellCast(false) || !Ready(*p, roster, ledger, signal.Trigger, recipients, now, nullptr) ||
            !ai->CanCastSpell(Mastery, p))
            continue;

        SupportRequest request;
        request.Family = AbilityFamily::AuraMastery;
        request.TargetGuid = p->GetGUID().GetRawValue();
        request.Recipients.assign(recipients.begin(), recipients.end());
        request.CastWindow = {now, signal.ImpactAt - Margin};
        request.EffectWindow = {now, signal.ImpactAt + 7000};
        request.CoverageWindow = {signal.ImpactAt, signal.ImpactAt + 1};
        request.Trigger = signal.Trigger;
        auto result = GroupSupportMgr::Instance().Schedule(*ai, request);
        if (result.Decision.Allowed)
            return result.Token;
    }
    return {};
}

bool ShadowMasteryStillNeeded(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger, Milliseconds now)
{
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, now);
    return roster && ai.GetBot() && task.CastWindow.Contains(now) &&
           Ready(*ai.GetBot(), *roster, ledger, task.Trigger, task.Recipients, now, &task.Token);
}

std::uintptr_t AmplifiedShadowArea(Player& caster, SupportTask const& task)
{
    auto* mastery = caster.GetAura(Mastery, caster.GetGUID());
    if (!mastery || mastery->GetDuration() <= 0 || !mastery->GetScriptByName("spell_pal_aura_mastery") ||
        !Receives(caster, caster, 260) || task.Recipients.size() < 2 || task.Recipients.size() > 25)
        return 0;
    for (auto guid : task.Recipients)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(guid));
        if (!p || !Receives(caster, *p, 260))
            return 0;
    }
    return reinterpret_cast<std::uintptr_t>(caster.GetAura(Shadow, caster.GetGUID()));
}
}  // namespace PlayerbotPve

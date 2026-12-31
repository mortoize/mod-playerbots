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
struct Resistance
{
    uint32 Aura;
    SpellSchoolMask Mask;
};

Resistance ResistanceFor(IccMitigationCast const& cast)
{
    if (cast.Root == BlisteringCold)
        return {48945, SPELL_SCHOOL_MASK_FROST};
    if (cast.Root == SkeletonFireball)
        return {48947, SPELL_SCHOOL_MASK_FIRE};
    return {48943, SPELL_SCHOOL_MASK_SHADOW};
}

// boss_sindragosa.cpp casts Blistering Cold on self. Do not protect players already outside its area.
// boss_valithria_dreamwalker.cpp targets a ranged victim. Reserve the cooldown for a wounded player.
bool Exposed(uint32 root, Creature& source, Spell& spell, Player& member)
{
    auto const* info = spell.GetSpellInfo();
    if (!info)
        return false;
    if (root == BlisteringCold)
    {
        auto radius = info->Effects[EFFECT_0].CalcRadius(&source, &spell);
        return radius > 0 && source.GetExactDist(&member) <= radius;
    }
    if (root == SkeletonFireball)
        return spell.m_targets.GetUnitTargetGUID() == member.GetGUID() && member.GetMaxHealth() &&
               member.GetHealthPct() <= 40.0f && info->Speed == 24.0f && source.GetExactDist(&member) <= 40.0f &&
               !source.IsWithinMeleeRange(&member);
    return true;
}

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
bool Receives(Player& caster, Player& member, int32 amount, Resistance school)
{
    auto* effect = member.GetAuraEffect(school.Aura, EFFECT_0, caster.GetGUID());
    if (!effect || effect->GetAuraType() != SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE ||
        effect->GetMiscValue() != school.Mask || effect->GetAmount() != amount || effect->GetBase()->IsRemoved() ||
        !effect->GetBase()->IsPermanent() || !effect->GetBase()->IsArea() || effect->GetBase()->GetOwner() != &caster ||
        effect->GetBase() != caster.GetAura(school.Aura, caster.GetGUID()) || !member.IsInWorld() ||
        !member.IsAlive() || member.GetGroup() != caster.GetGroup() || member.FindMap() != caster.FindMap() ||
        !caster.InSamePhase(&member) || !caster.IsFriendlyTo(&member) || member.IsDuringRemoveFromWorld() ||
        member.IsBeingTeleported() || !member.GetSession())
        return false;
    auto radius = ObserveSupportSpellRadius(caster, *effect->GetSpellInfo(), EFFECT_0);
    return radius && caster.IsWithinDistInMap(&member, *radius) &&
           member.GetMaxPositiveAuraModifierByMiscMask(SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE, school.Mask, effect) <= 130;
}

bool Ready(Player& caster, GroupRosterSnapshot const& roster, SupportReservations& ledger,
           SupportTrigger const& trigger, std::span<std::uint64_t const> recipients, Milliseconds now,
           TaskToken const* own)
{
    if (!trigger.SourceExecutedAt || !trigger.CanStart() || !caster.GetGroup() ||
        caster.GetGroup()->GetGUID().GetRawValue() != roster.GroupGuid || roster.Members.size() > 25 ||
        !roster.Authority || !roster.Authority->load(std::memory_order_acquire) ||
        roster.Revision != ledger.Context().WorldRosterRevision || recipients.empty() || recipients.size() > 25 ||
        caster.getClass() != CLASS_PALADIN || !FindAutomaticManaCaster(caster, roster, ledger) ||
        caster.IsCrowdControlled() || KnownSupportSpell(caster, AbilityFamily::AuraMastery) != Mastery)
        return false;

    auto* source = caster.GetMap()->GetCreature(ObjectGuid(trigger.SourceGuid));
    auto const* root = source ? FindIccMitigationCast(source->GetEntry()) : nullptr;
    if (!root || (root->Root == SkeletonFireball ? recipients.size() != 1 : recipients.size() < 2))
        return false;
    auto school = ResistanceFor(*root);
    if (!caster.HasActiveSpell(school.Aura) || !Receives(caster, caster, 130, school))
        return false;

    auto* spell = source ? source->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
    auto const* hit = spell ? spell->GetSpellInfo() : nullptr;
    auto flight = root->Root == SkeletonFireball ? static_cast<int32>(FireballFlightLimit) : 0;
    auto const* info = sSpellMgr->GetSpellInfo(Mastery);
    if (!hit || !info || spell->getState() != SPELL_STATE_PREPARING || !source->IsInCombatWith(&caster) ||
        hit->Id != sSpellMgr->GetSpellIdForDifficulty(root->Root, source) || hit->GetSchoolMask() != school.Mask ||
        !hit->HasEffect(SPELL_EFFECT_SCHOOL_DAMAGE) || hit->HasAttribute(SPELL_ATTR0_CU_BINARY_SPELL) ||
        hit->HasAttribute(SPELL_ATTR4_NO_CAST_LOG) || spell->GetCastTimeRemaining() <= static_cast<int32>(Margin) ||
        spell->GetCastTimeRemaining() + flight >= info->GetMaxDuration() ||
        !Binding(Mastery, "spell_pal_aura_mastery") || !Binding(64364, "spell_pal_aura_mastery_immune") ||
        !Binding(Mastery, "playerbots_support_aura_observer"))
        return false;

    for (auto const& task : ledger.Snapshot())
        if ((!own || task.Token != *own) && !FailedBeforeSupportCast(task) && now < task.EffectWindow.End &&
            ((task.Family == AbilityFamily::AuraMastery || task.Family == AbilityFamily::DivineGuardian ||
              task.Family == AbilityFamily::DivineSacrifice) &&
             task.CastWindow.Begin <= now + static_cast<Milliseconds>(spell->GetCastTimeRemaining() + flight)))
            return false;

    for (auto guid : recipients)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(guid));
        if (!p || !Exposed(root->Root, *source, *spell, *p) || !Receives(caster, *p, 130, school) ||
            !p->IsInCombatWith(source) || !source->IsValidAttackTarget(p) || !source->InSamePhase(p) ||
            p->IsImmunedToSpell(hit, source) || ReceivesDivineGuardian(*p, roster))
            return false;
        if (p->HasAura(Mastery, p->GetGUID()) && p->HasAura(school.Aura, p->GetGUID()))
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
    std::vector<std::uint64_t> exposed;
    if (signal.CanonicalSpell == BlisteringCold || signal.CanonicalSpell == SkeletonFireball)
    {
        if (ordered.empty() || !ordered.front())
            return {};
        auto* map = ordered.front()->GetMap();
        auto* source = map ? map->GetCreature(ObjectGuid(signal.Trigger.SourceGuid)) : nullptr;
        auto* spell = source ? source->GetCurrentSpell(CURRENT_GENERIC_SPELL) : nullptr;
        if (!spell)
            return {};
        for (auto guid : recipients)
            if (auto* member = ObjectAccessor::GetPlayer(*source, ObjectGuid(guid)))
                if (Exposed(signal.CanonicalSpell, *source, *spell, *member))
                    exposed.push_back(guid);
        recipients = exposed;
        if (recipients.empty())
            return {};
    }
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
        // SourceExecutedAt records launch. Require continuous coverage through the full bounded flight.
        auto flight = signal.CanonicalSpell == SkeletonFireball ? FireballFlightLimit : 0;
        request.CoverageWindow = {signal.ImpactAt, signal.ImpactAt + flight + 1};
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
    auto* source = caster.GetMap()->GetCreature(ObjectGuid(task.Trigger.SourceGuid));
    auto const* root = source ? FindIccMitigationCast(source->GetEntry()) : nullptr;
    if (!root || (root->Root == SkeletonFireball ? task.Recipients.size() != 1 : task.Recipients.size() < 2))
        return 0;
    auto school = ResistanceFor(*root);
    auto* mastery = caster.GetAura(Mastery, caster.GetGUID());
    if (!mastery || mastery->GetDuration() <= 0 || !mastery->GetScriptByName("spell_pal_aura_mastery") ||
        !Receives(caster, caster, 260, school) || task.Recipients.size() > 25)
        return 0;
    for (auto guid : task.Recipients)
    {
        auto* p = ObjectAccessor::GetPlayer(caster, ObjectGuid(guid));
        if (!p || !Receives(caster, *p, 260, school))
            return 0;
    }
    return reinterpret_cast<std::uintptr_t>(caster.GetAura(school.Aura, caster.GetGUID()));
}
}  // namespace PlayerbotPve

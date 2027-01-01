/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunMapStore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <tuple>

#include "PveContentCatalog.h"
#include "PveOnyxiaWorkload.h"
#include "PveOrderedPackGoals.h"
#include "PveRosterConstraints.h"
#include "PveRunController.h"
#include "PveUkForgeHealing.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
namespace
{
bool ValidNpcPhysicalTargetStages(PveNpcPhysicalTargetStages const& fact, PveOpeningNpcCombatFact const& npc,
                                  std::optional<PveNpcWeaponPercentStage> taken, std::optional<bool> armorApplies,
                                  PveNpcPhysicalCriticalPath path)
{
    if (fact.CriticalChance && (fact.CriticalChance->Path != path || !fact.CriticalChance->IsConsistent()))
        return false;
    if (!fact.Armor)
        return !fact.Critical;
    auto const& armor = *fact.Armor;
    if (!taken || !armorApplies || armor.Input != *taken || armor.AttackerLevel != npc.Level ||
        armor.Armor != fact.RecipientArmor || armor.ArmorApplied != *armorApplies ||
        (armor.ArmorApplied && !npc.ArmorBaseline) || !armor.IsConsistent())
        return false;
    return !fact.Critical || (fact.Critical->Path == path &&
                              fact.Critical->Input == PveNpcWeaponPercentStage{armor.Minimum, armor.Maximum} &&
                              fact.Critical->IsConsistent());
}

bool Alive(PveAuthorityWitness const& witness) { return witness && witness->load(std::memory_order_acquire); }

PveContentProfile const* RosterProfile(std::uint32_t id, std::uint32_t version, std::size_t members,
                                       std::uint8_t difficulty)
{
    auto const* profile = FindPveContentProfile(id);
    return profile && profile->Version == version && difficulty < 8 &&
                   ValidPveRunDifficulty(profile->Raid, members, difficulty) &&
                   (profile->DifficultyMask & (1u << difficulty))
               ? profile
               : nullptr;
}

bool ValidOpeningPackReport(PveRunMapReadiness const& report, PveStagedRunFrame const& frame, Milliseconds now)
{
    auto const& decision = report.OpeningPack;
    if (!report.OpeningPackSource)
        return decision.State == PveObjectiveState::Unknown && !decision.Goal && !decision.InProgress;
    auto const& source = *report.OpeningPackSource;
    std::uint32_t commonPhase = std::numeric_limits<std::uint32_t>::max();
    for (auto const& member : frame.Members)
        commonPhase &= member.Actor.PhaseMask;
    if (!commonPhase || source.Content.ProfileId != frame.ProfileId ||
        source.Content.ProfileVersion != frame.ProfileVersion || source.Map != frame.ProfileId ||
        source.Instance != frame.Instance || source.Difficulty != frame.Difficulty || source.Phase != commonPhase ||
        source.SampledAt > report.SampledAt || now < source.SampledAt || now - source.SampledAt > 500)
        return false;
    auto expected = SelectPveOpeningPackGoal(source, now);
    if (expected.State == PveObjectiveState::Unknown || expected.State != decision.State ||
        expected.Goal != decision.Goal || expected.InProgress != decision.InProgress)
        return false;
    // The map receipt has a shorter lifetime than the source-only pack model. Reading a newer
    // report must never extend an earlier native anchor or pending-respawn fact past500ms.
    auto current = [&](auto const& value) { return now >= value.SampledAt && now - value.SampledAt <= 500; };
    return std::all_of(source.Anchors.begin(), source.Anchors.end(), current) &&
           std::all_of(source.Respawns.begin(), source.Respawns.end(), current);
}

bool SameOwnedSource(PveOwnedRunFrame const& first, PveOwnedRunFrame const& second)
{
    return first.Control == second.Control && first.Group == second.Group && first.ProfileId == second.ProfileId &&
           first.ProfileVersion == second.ProfileVersion && first.Instance == second.Instance &&
           first.Difficulty == second.Difficulty && first.RunAuthority == second.RunAuthority &&
           first.Policy == second.Policy && first.GroupAuthority == second.GroupAuthority &&
           first.Members.size() == second.Members.size() &&
           RosterProfile(first.ProfileId, first.ProfileVersion, first.Members.size(), first.Difficulty) &&
           std::is_permutation(first.Members.begin(), first.Members.end(), second.Members.begin());
}
}  // namespace

bool IsPveOpeningPackReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame, Milliseconds now)
{
    return ValidOpeningPackReport(report, frame, now);
}

Readiness EvaluatePveUkOpeningEncounterGate(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                            Milliseconds now)
{
    if (frame.ProfileId != 574 || frame.ProfileVersion != 1 || frame.Difficulty > 1 || frame.Members.size() != 5 ||
        !frame.Publication || !frame.IsCurrent(now) || report.Control != frame.Control ||
        report.Publication != frame.Publication || !report.SampledAt || now < report.SampledAt ||
        now - report.SampledAt > 500 || !report.OpeningPackSource || !IsPveOpeningPackReportCurrent(report, frame, now))
        return Readiness::Unknown;
    auto const& source = *report.OpeningPackSource;
    auto encounter = SelectPveDungeonEncounterGoal(source.Content, frame.Difficulty);
    if (encounter.State == PveObjectiveState::Unknown || report.Encounter.State != encounter.State ||
        report.Encounter.Goal != encounter.Goal || report.Encounter.InProgress != encounter.InProgress)
        return Readiness::Unknown;
    if (encounter.State != PveObjectiveState::Pending || encounter.Goal != 1 || encounter.InProgress ||
        report.OpeningPack.State != PveObjectiveState::Pending || report.OpeningPack.Goal != PveUkEntryGuardGoal ||
        report.OpeningPack.InProgress ||
        std::any_of(source.Content.Values.begin(), source.Content.Values.end(),
                    [](auto const& value) { return !value || *value != 0; }))
        return Readiness::NotReady;
    auto expected = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (expected.size() != 2 || source.Anchors.size() != expected.size() || !source.Respawns.empty() ||
        !source.Engaged.empty())
        return Readiness::NotReady;
    for (auto const& member : expected)
    {
        auto count = std::count_if(source.Anchors.begin(), source.Anchors.end(),
                                   [&](auto const& anchor)
                                   {
                                       return anchor.Source.Entry == member.Source.Entry &&
                                              anchor.Source.Spawn == member.Source.Spawn && anchor.Alive &&
                                              anchor.Targetable;
                                   });
        if (count != 1)
            return Readiness::NotReady;
    }
    return Readiness::Ready;
}

bool IsPveNpcMeleeDoneTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                           Milliseconds now)
{
    if (!report.NpcMeleeDoneTargets || report.NpcMeleeDoneTargets->empty() ||
        report.NpcMeleeDoneTargets->size() > PveNpcMeleeDoneTargetFact::MaximumFacts ||
        report.Control != frame.Control || report.Publication != frame.Publication || !frame.IsCurrent(now) ||
        !report.SampledAt || report.SampledAt > now || now - report.SampledAt > PveNpcMeleeDoneTargetFact::MaximumAge ||
        !report.OpeningPackSource || !ValidOpeningPackReport(report, frame, now))
        return false;
    auto const& opening = *report.OpeningPackSource;
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (opening.Combat.empty() || opening.Combat.size() > sources.size())
        return false;
    using Key = std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>;
    std::set<Key> expected;
    std::set<std::uint64_t> sourceGuids;
    for (auto const& npc : opening.Combat)
    {
        auto anchor = std::find_if(opening.Anchors.begin(), opening.Anchors.end(),
                                   [&](auto const& observed) { return observed.Guid == npc.Guid; });
        if (anchor == opening.Anchors.end() || !anchor->Alive || npc.SampledAt != anchor->SampledAt ||
            !sourceGuids.insert(npc.Guid).second || !npc.Level || npc.Level > 255)
            return false;
        if (!npc.Guid || !npc.Health || !npc.MaximumHealth || npc.Health > npc.MaximumHealth || !npc.SampledAt ||
            npc.SampledAt > report.SampledAt || now < npc.SampledAt ||
            now - npc.SampledAt > PveNpcMeleeDoneTargetFact::MaximumAge || !npc.ScheduledCasts ||
            npc.ScheduledCasts->size() > 128)
            return false;
        for (auto const& cast : *npc.ScheduledCasts)
            if (cast.Input.WeaponPercentStage)
            {
                auto const& weapon = *cast.Input.WeaponPercentStage;
                if (!cast.Input.Spell || weapon.Maximum < weapon.Minimum ||
                    weapon.Maximum > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
                    return false;
                for (auto const& member : frame.Members)
                    if (member.Role == Role::Tank)
                        if (expected.size() >= PveNpcMeleeDoneTargetFact::MaximumFacts ||
                            !expected.emplace(npc.Guid, member.Actor.Ticket.Actor.Guid, cast.Input.Spell).second)
                            return false;
            }
    }
    for (auto const& anchor : opening.Anchors)
        if (anchor.Alive && !sourceGuids.contains(anchor.Guid))
            return false;
    if (expected.empty() || expected.size() != report.NpcMeleeDoneTargets->size())
        return false;
    std::set<Key> seen;
    for (auto const& fact : *report.NpcMeleeDoneTargets)
    {
        Key key{fact.CasterGuid, fact.Recipient.Guid, fact.Spell};
        auto recipient = std::find_if(frame.Members.begin(), frame.Members.end(),
                                      [&](auto const& member) { return member.Actor.Ticket.Actor == fact.Recipient; });
        auto npc = std::find_if(opening.Combat.begin(), opening.Combat.end(),
                                [&](auto const& source) { return source.Guid == fact.CasterGuid; });
        if (!expected.contains(key) || !seen.insert(key).second || recipient == frame.Members.end() ||
            recipient->Role != Role::Tank || npc == opening.Combat.end() ||
            !(fact.RecipientPhaseMask & recipient->Actor.PhaseMask & opening.Phase) || !fact.RecipientHealth ||
            !fact.RecipientMaximumHealth || fact.RecipientHealth > fact.RecipientMaximumHealth || !fact.SampledAt ||
            fact.SampledAt < npc->SampledAt || fact.SampledAt > report.SampledAt || now < fact.SampledAt ||
            now - fact.SampledAt > PveNpcMeleeDoneTargetFact::MaximumAge)
            return false;
        auto cast = std::find_if(npc->ScheduledCasts->begin(), npc->ScheduledCasts->end(),
                                 [&](auto const& source) { return source.Input.Spell == fact.Spell; });
        if (cast == npc->ScheduledCasts->end() || !cast->Input.WeaponPercentStage ||
            *cast->Input.WeaponPercentStage != fact.Weapon ||
            (fact.Done && (fact.Done->Input != fact.Weapon || !fact.Done->IsConsistent())) ||
            (fact.Taken && (!fact.Done || fact.Taken->Input != *fact.Done || !fact.Taken->IsConsistent())))
            return false;
        auto taken = fact.Taken ? std::optional{PveNpcWeaponPercentStage{fact.Taken->Minimum, fact.Taken->Maximum}}
                                : std::nullopt;
        auto applies =
            cast->Input.SchoolMask == SPELL_SCHOOL_MASK_NORMAL && cast->Input.DamageClass == SPELL_DAMAGE_CLASS_MELEE
                ? cast->Input.ArmorApplies
                : std::nullopt;
        if (!ValidNpcPhysicalTargetStages(fact.Physical, *npc, taken, applies, PveNpcPhysicalCriticalPath::MeleeSpell))
            return false;
    }
    return true;
}

bool IsPveNpcDirectSpellTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                             Milliseconds now)
{
    if (!report.NpcDirectSpellTargets || report.NpcDirectSpellTargets->empty() ||
        report.NpcDirectSpellTargets->size() > PveNpcDirectSpellTargetFact::MaximumFacts ||
        report.Control != frame.Control || report.Publication != frame.Publication || !frame.IsCurrent(now) ||
        !report.SampledAt || report.SampledAt > now ||
        now - report.SampledAt > PveNpcDirectSpellTargetFact::MaximumAge || !report.OpeningPackSource ||
        !ValidOpeningPackReport(report, frame, now))
        return false;
    auto const& opening = *report.OpeningPackSource;
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (opening.Combat.empty() || opening.Combat.size() > sources.size())
        return false;
    using Key = std::tuple<std::uint64_t, std::uint64_t, std::uint32_t, std::uint8_t>;
    std::set<Key> expected;
    std::set<std::uint64_t> sourceGuids;
    for (auto const& npc : opening.Combat)
    {
        auto anchor = std::find_if(opening.Anchors.begin(), opening.Anchors.end(),
                                   [&](auto const& observed) { return observed.Guid == npc.Guid; });
        if (anchor == opening.Anchors.end() || !anchor->Alive || npc.SampledAt != anchor->SampledAt ||
            !sourceGuids.insert(npc.Guid).second || !npc.Level || npc.Level > 255 || !npc.Guid || !npc.Health ||
            !npc.MaximumHealth || npc.Health > npc.MaximumHealth || !npc.SampledAt ||
            npc.SampledAt > report.SampledAt || now < npc.SampledAt ||
            now - npc.SampledAt > PveNpcDirectSpellTargetFact::MaximumAge || !npc.ScheduledCasts ||
            npc.ScheduledCasts->size() > 128)
            return false;
        for (auto const& cast : *npc.ScheduledCasts)
            for (std::uint8_t effect = 0; effect < cast.Input.Effects.size(); ++effect)
                if (auto const& base = cast.Input.Effects[effect]; base && base->Effect == SPELL_EFFECT_SCHOOL_DAMAGE)
                {
                    if (!cast.Input.Spell || base->Maximum < base->Minimum)
                        return false;
                    for (auto const& member : frame.Members)
                        if (member.Role == Role::Tank)
                            if (expected.size() >= PveNpcDirectSpellTargetFact::MaximumFacts ||
                                !expected.emplace(npc.Guid, member.Actor.Ticket.Actor.Guid, cast.Input.Spell, effect)
                                     .second)
                                return false;
                }
    }
    for (auto const& anchor : opening.Anchors)
        if (anchor.Alive && !sourceGuids.contains(anchor.Guid))
            return false;
    if (expected.empty() || expected.size() != report.NpcDirectSpellTargets->size())
        return false;
    std::set<Key> seen;
    for (auto const& fact : *report.NpcDirectSpellTargets)
    {
        Key key{fact.CasterGuid, fact.Recipient.Guid, fact.Spell, fact.Effect};
        auto recipient = std::find_if(frame.Members.begin(), frame.Members.end(),
                                      [&](auto const& member) { return member.Actor.Ticket.Actor == fact.Recipient; });
        auto npc = std::find_if(opening.Combat.begin(), opening.Combat.end(),
                                [&](auto const& source) { return source.Guid == fact.CasterGuid; });
        if (!expected.contains(key) || !seen.insert(key).second || recipient == frame.Members.end() ||
            recipient->Role != Role::Tank || npc == opening.Combat.end() ||
            !(fact.RecipientPhaseMask & recipient->Actor.PhaseMask & opening.Phase) || !fact.RecipientHealth ||
            !fact.RecipientMaximumHealth || fact.RecipientHealth > fact.RecipientMaximumHealth || !fact.SampledAt ||
            fact.SampledAt < npc->SampledAt || fact.SampledAt > report.SampledAt || now < fact.SampledAt ||
            now - fact.SampledAt > PveNpcDirectSpellTargetFact::MaximumAge)
            return false;
        auto cast = std::find_if(npc->ScheduledCasts->begin(), npc->ScheduledCasts->end(),
                                 [&](auto const& source) { return source.Input.Spell == fact.Spell; });
        if (cast == npc->ScheduledCasts->end() || fact.Effect >= cast->Input.Effects.size() ||
            !cast->Input.Effects[fact.Effect] || *cast->Input.Effects[fact.Effect] != fact.Base)
            return false;
        if (fact.Stage)
        {
            auto const& stage = *fact.Stage;
            auto bounded = [](auto const& values) {
                return values[0] <= values[1] &&
                       values[1] <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
            };
            // Materialized native endpoints have source/shape checks here; they are not a cached
            // performance grant. Any later effect must still use fresh native observation.
            if (cast->Input.SchoolMask != SPELL_SCHOOL_MASK_NORMAL ||
                cast->Input.DamageClass > SPELL_DAMAGE_CLASS_RANGED || stage.Spell != fact.Spell ||
                stage.Effect != fact.Effect || stage.Base != fact.Base || stage.Base.Minimum < 0 ||
                !bounded(stage.Done) || !bounded(stage.Taken) || (!stage.Base.Minimum && stage.Done[0]) ||
                (!stage.Base.Maximum && stage.Done[1]) || (!stage.Done[0] && stage.Taken[0]) ||
                (!stage.Done[1] && stage.Taken[1]))
                return false;
        }
        auto taken = fact.Stage ? std::optional{PveNpcWeaponPercentStage{fact.Stage->Taken[0], fact.Stage->Taken[1]}}
                                : std::nullopt;
        auto applies =
            cast->Input.SchoolMask == SPELL_SCHOOL_MASK_NORMAL && cast->Input.DamageClass == SPELL_DAMAGE_CLASS_MELEE
                ? cast->Input.ArmorApplies
                : std::nullopt;
        if (!ValidNpcPhysicalTargetStages(fact.Physical, *npc, taken, applies, PveNpcPhysicalCriticalPath::MeleeSpell))
            return false;
    }
    return true;
}

bool IsPveNpcBasicMeleeTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                            Milliseconds now)
{
    if (!report.NpcBasicMeleeTargets || report.NpcBasicMeleeTargets->empty() ||
        report.NpcBasicMeleeTargets->size() > PveNpcBasicMeleeTargetFact::MaximumFacts ||
        report.Control != frame.Control || report.Publication != frame.Publication || !frame.IsCurrent(now) ||
        !report.SampledAt || report.SampledAt > now ||
        now - report.SampledAt > PveNpcBasicMeleeTargetFact::MaximumAge || !report.OpeningPackSource ||
        !ValidOpeningPackReport(report, frame, now))
        return false;
    auto const& opening = *report.OpeningPackSource;
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (opening.Combat.empty() || opening.Combat.size() > sources.size())
        return false;
    using Key = std::pair<std::uint64_t, std::uint64_t>;
    std::set<Key> expected;
    std::set<std::uint64_t> sourceGuids;
    for (auto const& npc : opening.Combat)
    {
        auto anchor = std::find_if(opening.Anchors.begin(), opening.Anchors.end(),
                                   [&](auto const& observed) { return observed.Guid == npc.Guid; });
        if (anchor == opening.Anchors.end() || !anchor->Alive || npc.SampledAt != anchor->SampledAt ||
            !sourceGuids.insert(npc.Guid).second || !npc.Level || npc.Level > 255 || !npc.Guid || !npc.Health ||
            !npc.MaximumHealth || npc.Health > npc.MaximumHealth || !npc.SampledAt ||
            npc.SampledAt > report.SampledAt || now < npc.SampledAt ||
            now - npc.SampledAt > PveNpcBasicMeleeTargetFact::MaximumAge || !std::isfinite(npc.MinimumDamage[0]) ||
            !std::isfinite(npc.MaximumDamage[0]))
            return false;
        for (auto const& member : frame.Members)
            if (member.Role == Role::Tank)
                if (expected.size() >= PveNpcBasicMeleeTargetFact::MaximumFacts ||
                    !expected.emplace(npc.Guid, member.Actor.Ticket.Actor.Guid).second)
                    return false;
    }
    for (auto const& anchor : opening.Anchors)
        if (anchor.Alive && !sourceGuids.contains(anchor.Guid))
            return false;
    if (expected.empty() || expected.size() != report.NpcBasicMeleeTargets->size())
        return false;
    std::set<Key> seen;
    for (auto const& fact : *report.NpcBasicMeleeTargets)
    {
        Key key{fact.CasterGuid, fact.Recipient.Guid};
        auto recipient = std::find_if(frame.Members.begin(), frame.Members.end(),
                                      [&](auto const& member) { return member.Actor.Ticket.Actor == fact.Recipient; });
        auto npc = std::find_if(opening.Combat.begin(), opening.Combat.end(),
                                [&](auto const& source) { return source.Guid == fact.CasterGuid; });
        if (!expected.contains(key) || !seen.insert(key).second || recipient == frame.Members.end() ||
            recipient->Role != Role::Tank || npc == opening.Combat.end() ||
            !(fact.RecipientPhaseMask & recipient->Actor.PhaseMask & opening.Phase) || !fact.RecipientHealth ||
            !fact.RecipientMaximumHealth || fact.RecipientHealth > fact.RecipientMaximumHealth || !fact.SampledAt ||
            fact.SampledAt < npc->SampledAt || fact.SampledAt > report.SampledAt || now < fact.SampledAt ||
            now - fact.SampledAt > PveNpcBasicMeleeTargetFact::MaximumAge)
            return false;
        if (fact.Stage)
        {
            auto raw = PreviewPveNpcBasicMeleeWeaponRange(npc->MinimumDamage[0], npc->MaximumDamage[0]);
            if (npc->SchoolMask != SPELL_SCHOOL_MASK_NORMAL || !raw || fact.Stage->Input.Input != *raw ||
                !fact.Stage->IsConsistent())
                return false;
        }
        auto taken = fact.Stage ? std::optional{PveNpcWeaponPercentStage{fact.Stage->Minimum, fact.Stage->Maximum}}
                                : std::nullopt;
        if (!ValidNpcPhysicalTargetStages(fact.Physical, *npc, taken, true, PveNpcPhysicalCriticalPath::BasicMelee))
            return false;
    }
    return true;
}

std::optional<PveUkOpeningDamageForecast> ForecastPveUkOpeningDamage(PveRunMapReadiness const& report,
                                                                     PveStagedRunFrame const& frame, Milliseconds now,
                                                                     std::uint32_t horizonMs)
{
    if (horizonMs > 120000 || frame.ProfileId != 574 || frame.ProfileVersion != 1 || frame.Difficulty > 1 ||
        frame.Members.size() != 5 || !IsPveNpcMeleeDoneTargetsReportCurrent(report, frame, now) ||
        !IsPveNpcBasicMeleeTargetsReportCurrent(report, frame, now) ||
        !IsPveNpcDirectSpellTargetsReportCurrent(report, frame, now) || !report.OpeningPackSource->Engaged.empty())
        return std::nullopt;
    auto const& opening = *report.OpeningPackSource;
    if (opening.Combat.empty() || opening.Combat.size() > 2 ||
        report.NpcMeleeDoneTargets->size() != opening.Combat.size() ||
        report.NpcBasicMeleeTargets->size() != opening.Combat.size() ||
        report.NpcDirectSpellTargets->size() != opening.Combat.size() ||
        std::count_if(frame.Members.begin(), frame.Members.end(),
                      [](auto const& member) { return member.Role == Role::Tank; }) != 1)
        return std::nullopt;
    auto tank = std::find_if(frame.Members.begin(), frame.Members.end(),
                             [](auto const& member) { return member.Role == Role::Tank; });
    PveUkOpeningDamageForecast result;
    result.HorizonMs = horizonMs;
    result.SampledAt = report.SampledAt;
    result.Recipient = tank->Actor.Ticket.Actor;
    result.NominalCriticalWeightedStageWork = 0.0;
    auto strikeSpell = frame.Difficulty ? 59607u : 57846u;
    auto directSpell = frame.Difficulty ? 59606u : 42780u;
    constexpr std::uint32_t originalCastFlags = 1;  // Native SMARTCAST_INTERRUPT_PREVIOUS.
    auto amount = [](PveNpcPhysicalTargetStages const& physical, bool white) -> std::optional<std::uint32_t>
    {
        if (!physical.Armor || !physical.Critical)
            return std::nullopt;
        std::uint64_t value = std::max(physical.Armor->Maximum, physical.Critical->Maximum);
        // Two normal hits also cover the native white crushing branch, without avoidance/block credit.
        if (white)
            value = std::max(value, std::uint64_t{2} * physical.Armor->Maximum);
        if (value > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return static_cast<std::uint32_t>(value);
    };
    auto weighted = [](PveNpcPhysicalTargetStages const& physical) -> std::optional<double>
    {
        if (!physical.Armor || !physical.Critical || !physical.CriticalChance ||
            (physical.CriticalChance->CrushingPossible && !physical.CriticalChance->RecipientSittingOrSleeping))
            return std::nullopt;
        double normal = physical.Armor->Maximum;
        double critical = std::max(physical.Armor->Maximum, physical.Critical->Maximum);
        return normal + (critical - normal) * physical.CriticalChance->UpperPercent / 100.0;
    };
    for (auto const& npc : opening.Combat)
    {
        if (npc.Offhand || npc.SchoolMask != SPELL_SCHOOL_MASK_NORMAL || !npc.ParryHasteEnabled ||
            !npc.NativeResetIntervalMs[0] || !*npc.NativeResetIntervalMs[0] ||
            *npc.NativeResetIntervalMs[0] > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
            !npc.ScheduledCasts || npc.ScheduledCasts->size() != 2)
            return std::nullopt;
        auto interval = *npc.NativeResetIntervalMs[0];
        if (*npc.ParryHasteEnabled)
        {
            if (!npc.NativeBaseIntervalMs[0])
                return std::nullopt;
            float floor = static_cast<float>(*npc.NativeBaseIntervalMs[0]) * 0.20f;
            if (!std::isfinite(floor) || floor < 1 ||
                static_cast<double>(floor) > std::numeric_limits<std::int32_t>::max())
                return std::nullopt;
            interval = std::min(interval, static_cast<std::uint32_t>(floor));
        }
        auto strike = std::find_if(npc.ScheduledCasts->begin(), npc.ScheduledCasts->end(),
                                   [&](auto const& cast) { return cast.Input.Spell == strikeSpell; });
        auto direct = std::find_if(npc.ScheduledCasts->begin(), npc.ScheduledCasts->end(),
                                   [&](auto const& cast) { return cast.Input.Spell == directSpell; });
        if (strike == npc.ScheduledCasts->end() || direct == npc.ScheduledCasts->end() ||
            strike->ChancePercent != 100 || direct->ChancePercent != 100 || strike->OneShot || direct->OneShot ||
            strike->CastFlags != originalCastFlags || direct->CastFlags != originalCastFlags ||
            strike->InitialMinimumMs != 2000 || strike->InitialMaximumMs != 2000 || strike->RepeatMinimumMs != 7000 ||
            strike->RepeatMaximumMs != 7000 || direct->InitialMinimumMs != 4500 || direct->InitialMaximumMs != 5000 ||
            direct->RepeatMinimumMs != 8500 || direct->RepeatMaximumMs != 10000)
            return std::nullopt;

        auto target = [&](auto const& fact)
        { return fact.CasterGuid == npc.Guid && fact.Recipient == result.Recipient; };
        auto basicFact = std::find_if(report.NpcBasicMeleeTargets->begin(), report.NpcBasicMeleeTargets->end(), target);
        auto strikeFact = std::find_if(report.NpcMeleeDoneTargets->begin(), report.NpcMeleeDoneTargets->end(),
                                       [&](auto const& fact) { return target(fact) && fact.Spell == strikeSpell; });
        auto directFact = std::find_if(report.NpcDirectSpellTargets->begin(), report.NpcDirectSpellTargets->end(),
                                       [&](auto const& fact) { return target(fact) && fact.Spell == directSpell; });
        if (basicFact == report.NpcBasicMeleeTargets->end() || strikeFact == report.NpcMeleeDoneTargets->end() ||
            directFact == report.NpcDirectSpellTargets->end())
            return std::nullopt;
        auto sameTarget = [&](auto const& fact)
        {
            return fact.RecipientHealth == basicFact->RecipientHealth &&
                   fact.RecipientMaximumHealth == basicFact->RecipientMaximumHealth &&
                   fact.RecipientPhaseMask == basicFact->RecipientPhaseMask &&
                   fact.Physical.RecipientArmor == basicFact->Physical.RecipientArmor;
        };
        if (!sameTarget(*strikeFact) || !sameTarget(*directFact))
            return std::nullopt;
        if (result.Sources.empty())
        {
            result.RecipientHealth = basicFact->RecipientHealth;
            result.RecipientMaximumHealth = basicFact->RecipientMaximumHealth;
            result.RecipientArmor = basicFact->Physical.RecipientArmor;
        }
        else if (result.RecipientHealth != basicFact->RecipientHealth ||
                 result.RecipientMaximumHealth != basicFact->RecipientMaximumHealth ||
                 result.RecipientArmor != basicFact->Physical.RecipientArmor)
            return std::nullopt;
        auto whiteAmount = amount(basicFact->Physical, true);
        auto strikeAmount = amount(strikeFact->Physical, false);
        auto directAmount = amount(directFact->Physical, false);
        auto strikes = CountPveNpcScheduledCastOpportunities(*strike, horizonMs);
        auto directs = CountPveNpcScheduledCastOpportunities(*direct, horizonMs);
        if (!whiteAmount || !strikeAmount || !directAmount || !strikes || !directs)
            return std::nullopt;
        PveUkOpeningNpcDamageWindow row;
        row.CasterGuid = npc.Guid;
        row.MinimumMainhandIntervalMs = interval;
        row.MainhandSlots = 1u + horizonMs / interval;
        row.ReplacementSlots = std::min(row.MainhandSlots, *strikes);
        row.DirectOpportunities = *directs;
        row.MainhandStageAmount = *whiteAmount;
        row.ReplacementStageAmount = *strikeAmount;
        row.DirectStageAmount = *directAmount;
        // A failed/lower-damage replacement cannot increase the per-slot maximum.
        // Count only its nonnegative marginal amount, never full white + full Strike damage.
        // At most120001 opportunities, three uint32 amounts and two NPCs fit safely in uint64.
        row.ConditionalStageDamage =
            static_cast<std::uint64_t>(row.MainhandSlots) * row.MainhandStageAmount +
            static_cast<std::uint64_t>(row.ReplacementSlots) *
                (std::max(row.MainhandStageAmount, row.ReplacementStageAmount) - row.MainhandStageAmount) +
            static_cast<std::uint64_t>(row.DirectOpportunities) * row.DirectStageAmount;
        // Nominal current reset is distinct from the parry-floor opportunity envelope.
        // Assume every attempt lands; native current crit upper inputs weight maximum per-hit stages.
        // No avoidance, future parry/extra rate, scripts, HP-loss or overall capacity is inferred.
        row.NominalMainhandSlots = 1u + horizonMs / *npc.NativeResetIntervalMs[0];
        auto normalWeighted = weighted(basicFact->Physical);
        auto strikeWeighted = weighted(strikeFact->Physical);
        auto directWeighted = weighted(directFact->Physical);
        if (normalWeighted && strikeWeighted && directWeighted &&
            basicFact->Physical.CriticalChance->RecipientSittingOrSleeping ==
                strikeFact->Physical.CriticalChance->RecipientSittingOrSleeping &&
            basicFact->Physical.CriticalChance->RecipientSittingOrSleeping ==
                directFact->Physical.CriticalChance->RecipientSittingOrSleeping)
        {
            auto replacements = std::min(row.NominalMainhandSlots, *strikes);
            row.NominalCriticalWeightedStageWork =
                row.NominalMainhandSlots * *normalWeighted +
                replacements * (std::max(*normalWeighted, *strikeWeighted) - *normalWeighted) +
                row.DirectOpportunities * *directWeighted;
        }
        if (row.NominalCriticalWeightedStageWork && result.NominalCriticalWeightedStageWork)
            *result.NominalCriticalWeightedStageWork += *row.NominalCriticalWeightedStageWork;
        else
            result.NominalCriticalWeightedStageWork.reset();
        result.ConditionalStageDamage += row.ConditionalStageDamage;
        result.Sources.push_back(row);
    }
    std::sort(result.Sources.begin(), result.Sources.end(),
              [](auto const& left, auto const& right) { return left.CasterGuid < right.CasterGuid; });
    return result;
}

bool IsPveUkOpeningDamageForecastCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                         Milliseconds now)
{
    if (!report.OpeningDamageForecast)
        return false;
    auto expected = ForecastPveUkOpeningDamage(report, frame, now, report.OpeningDamageForecast->HorizonMs);
    return expected && *expected == *report.OpeningDamageForecast;
}

bool IsPveMageDirectSpellFact(PveSpellFact const& spell)
{
    if (spell.Knowledge != Readiness::Ready || !spell.RequestedSpell || !spell.LearnedSpell || !spell.Scaling)
        return false;
    auto const& scaling = *spell.Scaling;
    return scaling.Spell == spell.LearnedSpell && scaling.SpellFamily == SPELLFAMILY_MAGE &&
           scaling.DamageClass == SPELL_DAMAGE_CLASS_MAGIC && scaling.SchoolMask && !(scaling.SchoolMask & ~127u) &&
           std::find(scaling.EffectTypes.begin(), scaling.EffectTypes.end(), SPELL_EFFECT_SCHOOL_DAMAGE) !=
               scaling.EffectTypes.end();
}

std::optional<PveUkOpeningSupportForecast> ForecastPveUkOpeningSupport(PveRunMapReadiness const& report,
                                                                       PveStagedRunFrame const& frame, Milliseconds now,
                                                                       std::uint8_t remainingManaPercent)
{
    if (remainingManaPercent > 100 || !report.OpeningDamageForecast ||
        !IsPveUkOpeningDamageForecastCurrent(report, frame, now) ||
        !IsPveHealingTargetsReportCurrent(report, frame, now) ||
        std::count_if(frame.Members.begin(), frame.Members.end(),
                      [](auto const& member) { return member.Role == Role::Healer; }) != 1)
        return std::nullopt;
    auto const& damage = *report.OpeningDamageForecast;
    PveUkOpeningSupportForecast result;
    result.HorizonMs = damage.HorizonMs;
    result.SampledAt = report.SampledAt;
    result.Recipient = damage.Recipient;
    result.RemainingManaPercent = remainingManaPercent;
    for (auto const& fact : *report.HealingTargets)
    {
        if (fact.Source.Recipient != result.Recipient || !fact.CastInput ||
            fact.CastInput->Availability != Readiness::Ready || !fact.CastInput->SingleCastMana ||
            !fact.CastInput->CastOccupancyMs || !*fact.CastInput->CastOccupancyMs ||
            !fact.CastInput->GlobalCooldownMs || !fact.CastInput->StartDelayMs || !fact.CastInput->PendingMana ||
            !fact.IfTakenUnchanged || fact.RecipientHealth != damage.RecipientHealth ||
            fact.RecipientMaximumHealth != damage.RecipientMaximumHealth)
            continue;
        auto const& input = *fact.CastInput;
        PveUkOpeningHealingWindow row;
        row.Caster = fact.Source.Caster;
        row.RequestedSpell = fact.Source.RequestedSpell;
        row.LearnedSpell = fact.Source.LearnedSpell;
        row.Effect = fact.Source.Effect;
        row.StartDelayMs = *input.StartDelayMs;
        row.FirstHealAtMs = row.StartDelayMs + *input.CastOccupancyMs;
        row.IntervalMs = std::max(*input.CastOccupancyMs, *input.GlobalCooldownMs);
        auto lastCompletion = result.HorizonMs;
        if (row.FirstHealAtMs <= lastCompletion)
            row.TimedCasts = 1 + (lastCompletion - row.FirstHealAtMs) / row.IntervalMs;
        row.ManaPerCast = *input.SingleCastMana;
        row.ReservedMana = (std::uint64_t{input.MaximumMana} * remainingManaPercent + 99) / 100;
        row.PendingMana = *input.PendingMana;
        auto committed = row.ReservedMana + row.PendingMana;
        auto spendable = input.Mana >= committed ? input.Mana - committed : 0;
        row.AffordableCasts =
            input.Mana < committed
                ? 0
                : static_cast<std::uint32_t>(row.ManaPerCast
                                                 ? std::min<std::uint64_t>(row.TimedCasts, spendable / row.ManaPerCast)
                                                 : row.TimedCasts);
        row.ManaSpent = std::uint64_t{row.AffordableCasts} * row.ManaPerCast;
        row.PotentialHealingMinimum = std::uint64_t{row.AffordableCasts} * fact.IfTakenUnchanged->AfterAbsorb.Minimum;
        row.PotentialHealingMaximum = std::uint64_t{row.AffordableCasts} * fact.IfTakenUnchanged->AfterAbsorb.Maximum;
        if (damage.NominalCriticalWeightedStageWork)
            row.NominalHealthMarginAtEnd = damage.RecipientHealth + static_cast<double>(row.PotentialHealingMinimum) -
                                           *damage.NominalCriticalWeightedStageWork;
        if (row.AffordableCasts)
            if (auto before = ForecastPveUkOpeningDamage(report, frame, now, row.FirstHealAtMs - 1);
                before && before->NominalCriticalWeightedStageWork)
                row.NominalHealthMarginBeforeFirstHeal =
                    damage.RecipientHealth - *before->NominalCriticalWeightedStageWork;
        result.Alternatives.push_back(std::move(row));
    }
    if (result.Alternatives.empty())
        return std::nullopt;
    std::sort(result.Alternatives.begin(), result.Alternatives.end(),
              [](auto const& left, auto const& right)
              {
                  return std::tie(left.Caster.Guid, left.LearnedSpell, left.Effect) <
                         std::tie(right.Caster.Guid, right.LearnedSpell, right.Effect);
              });
    for (std::size_t index = 1; index < result.Alternatives.size(); ++index)
    {
        auto const& current = result.Alternatives[index];
        auto const& selected = result.Alternatives[result.Selected];
        if (current.PotentialHealingMinimum > selected.PotentialHealingMinimum ||
            (current.PotentialHealingMinimum == selected.PotentialHealingMinimum &&
             current.ManaSpent < selected.ManaSpent))
            result.Selected = index;
    }
    return result;
}

bool IsPveUkOpeningSupportForecastCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                          Milliseconds now)
{
    if (!report.OpeningSupportForecast)
        return false;
    auto expected =
        ForecastPveUkOpeningSupport(report, frame, now, report.OpeningSupportForecast->RemainingManaPercent);
    return expected && *expected == *report.OpeningSupportForecast;
}

std::optional<PveUkOpeningPartyEstimate> EstimatePveUkOpeningParty(PveRunMapReadiness const& report,
                                                                   PveStagedRunFrame const& frame, Milliseconds now)
{
    if (frame.ProfileId != 574 || frame.ProfileVersion != 1 || frame.Difficulty > 1 || frame.Members.size() != 5 ||
        !report.PartyAuraLifetimeMs || !report.OpeningDamageForecast ||
        report.OpeningActorControl != Readiness::Ready || !IsPveUkOpeningDamageForecastCurrent(report, frame, now) ||
        !IsPveMageDamagePercentTargetsReportCurrent(report, frame, now) ||
        !IsPveHealingTargetsReportCurrent(report, frame, now))
        return std::nullopt;
    auto tank =
        std::find_if(frame.Members.begin(), frame.Members.end(), [](auto const& m) { return m.Role == Role::Tank; });
    auto healer =
        std::find_if(frame.Members.begin(), frame.Members.end(), [](auto const& m) { return m.Role == Role::Healer; });
    if (tank == frame.Members.end() || healer == frame.Members.end() || tank->Actor.Class != CLASS_WARRIOR ||
        !PveUkDirectHealRoot(healer->Actor.Class) ||
        std::any_of(report.HealingTargets->begin(), report.HealingTargets->end(),
                    [&](auto const& fact)
                    {
                        auto root = fact.CanonicalRoot;
                        switch (healer->Actor.Class)
                        {
                            case CLASS_PRIEST:
                                return root != 2060 && root != 2061;
                            case CLASS_SHAMAN:
                                return root != 331 && root != 8004;
                            case CLASS_PALADIN:
                                return root != 635 && root != 19750;
                            case CLASS_DRUID:
                                return root != 5185 && root != 8936;
                            default:
                                return true;
                        }
                    }) ||
        std::count_if(frame.Members.begin(), frame.Members.end(),
                      [](auto const& m) { return m.Role == Role::Damage; }) != 3)
        return std::nullopt;
    PveUkOpeningPartyEstimate result;
    result.SampledAt = report.SampledAt;
    for (auto const& npc : report.OpeningPackSource->Combat)
    {
        if (!npc.SecondWind || !npc.SecondWind->IsConsistent(npc.MaximumHealth))
            return std::nullopt;
        result.EnemyHealth += npc.Health;
    }
    for (auto const& member : frame.Members)
    {
        if (member.Role != Role::Damage)
            continue;
        if (member.Actor.Class != CLASS_MAGE ||
            std::find(member.Actor.CombatStrategies.begin(), member.Actor.CombatStrategies.end(), "frost") ==
                member.Actor.CombatStrategies.end())
            return std::nullopt;
        PveUkOpeningDamageContribution row;
        row.Caster = member.Actor.Ticket.Actor;
        row.MinimumDamage = std::numeric_limits<std::uint32_t>::max();
        bool first = true;
        for (auto const& npc : report.OpeningPackSource->Combat)
        {
            auto fact = std::find_if(
                report.MageDamagePercentTargets->begin(), report.MageDamagePercentTargets->end(), [&](auto const& f)
                { return f.Caster == row.Caster && f.RecipientGuid == npc.Guid && f.RequestedSpell == 116; });
            if (fact == report.MageDamagePercentTargets->end() || fact->InitialFrostboltTarget != Readiness::Ready ||
                !fact->CastInput || fact->CastInput->Availability != Readiness::Ready ||
                !fact->CastInput->SingleCastMana || !fact->CastInput->PendingMana || !fact->CastInput->StartDelayMs ||
                !fact->CastInput->CastOccupancyMs || !*fact->CastInput->CastOccupancyMs ||
                !fact->CastInput->GlobalCooldownMs || !fact->Taken[1] || !fact->Taken[1]->Minimum)
                return std::nullopt;
            if (first)
            {
                row.Input = *fact->CastInput;
                row.LearnedSpell = fact->LearnedSpell;
                first = false;
            }
            else if (row.Input != *fact->CastInput || row.LearnedSpell != fact->LearnedSpell)
                return std::nullopt;
            row.MinimumDamage = std::min(row.MinimumDamage, fact->Taken[1]->Minimum);
        }
        if (first)
            return std::nullopt;
        row.IntervalMs = std::max(*row.Input.CastOccupancyMs, *row.Input.GlobalCooldownMs);
        row.FirstDamageAtMs = *row.Input.StartDelayMs + *row.Input.CastOccupancyMs + result.DamageStartupMs;
        result.Damage.push_back(std::move(row));
    }
    if (result.Damage.size() != 3 || !result.EnemyHealth)
        return std::nullopt;
    auto completed = [](PveUkOpeningDamageContribution const& row, std::uint32_t horizon)
    { return horizon < row.FirstDamageAtMs ? 0u : 1u + (horizon - row.FirstDamageAtMs) / row.IntervalMs; };
    auto projected = [&](std::uint32_t horizon)
    {
        double damage = 0;
        for (auto const& row : result.Damage)
            damage += completed(row, horizon) * static_cast<double>(row.MinimumDamage) * result.DamageLandingFraction;
        return damage;
    };
    auto healingBudget = [&](std::uint32_t horizon)
    {
        std::uint64_t healing = 0;
        for (auto const& npc : report.OpeningPackSource->Combat)
            if (npc.SecondWind->Present)
                // Include one possible boundary tick and continuous refresh for both living guards.
                healing += std::uint64_t{npc.SecondWind->MaximumHealPerTick} *
                           (1u + horizon / npc.SecondWind->MinimumPeriodMs);
        return healing;
    };
    bool stable = false;
    std::uint32_t horizon = 0;
    for (unsigned iteration = 0; iteration < 64; ++iteration)
    {
        result.PotentialEnemyHealing = healingBudget(horizon);
        result.RequiredDamage = result.EnemyHealth + result.PotentialEnemyHealing;
        if (projected(120000) < result.RequiredDamage)
        {
            result.HorizonMs = 120000;
            result.PotentialEnemyHealing = healingBudget(result.HorizonMs);
            result.RequiredDamage = result.EnemyHealth + result.PotentialEnemyHealing;
            result.State = Readiness::NotReady;
            return result;
        }
        std::uint32_t lower = 1, upper = 120000;
        while (lower < upper)
        {
            auto middle = lower + (upper - lower) / 2;
            if (projected(middle) >= result.RequiredDamage)
                upper = middle;
            else
                lower = middle + 1;
        }
        if (lower == horizon)
        {
            stable = true;
            break;
        }
        if (lower < horizon)
            return std::nullopt;
        horizon = lower;
    }
    if (!stable)
        return std::nullopt;  // A bounded unresolved healing/damage feedback is not readiness.
    result.HorizonMs = horizon;
    for (auto& row : result.Damage)
    {
        row.PlannedCasts = completed(row, result.HorizonMs) + 1;  // Reserve one final/in-flight cast as well.
        row.PlannedMana = std::uint64_t{row.PlannedCasts} * *row.Input.SingleCastMana;
        auto reserve = (std::uint64_t{row.Input.MaximumMana} * 20 + 99) / 100;
        row.ManaFits = row.PlannedMana + reserve + *row.Input.PendingMana <= row.Input.Mana;
    }
    auto damage = ForecastPveUkOpeningDamage(report, frame, now, result.HorizonMs);
    if (!damage || !damage->NominalCriticalWeightedStageWork)
        return std::nullopt;
    auto window = report;
    window.OpeningDamageForecast = damage;
    auto healing = ForecastPveUkOpeningSupport(window, frame, now);
    if (!healing)
        return std::nullopt;
    result.TankHealthReserve = (std::uint64_t{damage->RecipientMaximumHealth} * 20 + 99) / 100;
    bool selected = false, selectedSurvivesFirst = false;
    for (std::size_t index = 0; index < healing->Alternatives.size(); ++index)
    {
        auto const& alternative = healing->Alternatives[index];
        double before = damage->RecipientHealth - *damage->NominalCriticalWeightedStageWork * result.IncomingFactor;
        if (alternative.AffordableCasts)
        {
            auto prefix = ForecastPveUkOpeningDamage(report, frame, now, alternative.FirstHealAtMs - 1);
            if (!prefix || !prefix->NominalCriticalWeightedStageWork)
                return std::nullopt;
            before = damage->RecipientHealth - *prefix->NominalCriticalWeightedStageWork * result.IncomingFactor;
        }
        double ending = damage->RecipientHealth + alternative.PotentialHealingMinimum * result.HealerUseFraction -
                        *damage->NominalCriticalWeightedStageWork * result.IncomingFactor -
                        static_cast<double>(result.TankHealthReserve);
        bool survivesFirst = before > 0;
        if (!selected || (survivesFirst && !selectedSurvivesFirst) ||
            (survivesFirst == selectedSurvivesFirst && ending > result.HealthMarginAtEnd))
        {
            selected = true;
            selectedSurvivesFirst = survivesFirst;
            result.HealingAlternative = index;
            result.HealingCaster = alternative.Caster;
            result.HealingSpell = alternative.LearnedSpell;
            result.HealthMarginBeforeFirstHeal = before;
            result.HealthMarginAtEnd = ending;
        }
    }
    auto age = now - report.SampledAt;
    result.AuraWindowStable =
        *report.PartyAuraLifetimeMs >= std::uint64_t{result.HorizonMs} + result.ApproachAllowanceMs + age;
    if (!result.AuraWindowStable)
        result.State = Readiness::Unknown;
    else
        result.State = selected && selectedSurvivesFirst && result.HealthMarginAtEnd >= 0 &&
                               std::all_of(result.Damage.begin(), result.Damage.end(),
                                           [](auto const& row) { return row.ManaFits; })
                           ? Readiness::Ready
                           : Readiness::NotReady;
    return result;
}

bool IsPveUkOpeningPartyEstimateCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                        Milliseconds now)
{
    if (!report.OpeningPartyEstimate)
        return false;
    auto expected = EstimatePveUkOpeningParty(report, frame, now);
    return expected && *expected == *report.OpeningPartyEstimate;
}

bool IsPveMageDamagePercentTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                                Milliseconds now)
{
    if (!report.MageDamagePercentTargets || report.MageDamagePercentTargets->empty() ||
        report.MageDamagePercentTargets->size() > PveMageDamagePercentTargetFact::MaximumFacts ||
        report.Control != frame.Control || report.Publication != frame.Publication || !frame.IsCurrent(now) ||
        !report.SampledAt || report.SampledAt > now ||
        now - report.SampledAt > PveMageDamagePercentTargetFact::MaximumAge || !report.OpeningPackSource ||
        !ValidOpeningPackReport(report, frame, now))
        return false;
    auto const& opening = *report.OpeningPackSource;
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (opening.Combat.empty() || opening.Combat.size() > sources.size())
        return false;
    using Key = std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>;
    std::set<Key> expected;
    std::set<std::uint64_t> npcGuids;
    for (auto const& npc : opening.Combat)
    {
        auto anchor = std::find_if(opening.Anchors.begin(), opening.Anchors.end(),
                                   [&](auto const& value) { return value.Guid == npc.Guid; });
        if (!npc.Guid || !npcGuids.insert(npc.Guid).second || anchor == opening.Anchors.end() || !anchor->Alive ||
            !npc.Level || npc.Level > 255 || !npc.Health || !npc.MaximumHealth || npc.Health > npc.MaximumHealth ||
            !npc.SampledAt || npc.SampledAt != anchor->SampledAt || npc.SampledAt > report.SampledAt ||
            now < npc.SampledAt || now - npc.SampledAt > PveMageDamagePercentTargetFact::MaximumAge)
            return false;
        for (auto const& member : frame.Members)
        {
            if (member.Role != Role::Damage || member.Actor.Class != CLASS_MAGE)
                continue;
            for (auto const& spell : member.Actor.Spells)
            {
                if (!IsPveMageDirectSpellFact(spell))
                    continue;
                expected.emplace(member.Actor.Ticket.Actor.Guid, npc.Guid, spell.LearnedSpell);
                if (expected.size() > PveMageDamagePercentTargetFact::MaximumFacts)
                    return false;
            }
        }
    }
    if (expected.empty() || expected.size() != report.MageDamagePercentTargets->size())
        return false;
    std::set<Key> seen;
    for (auto const& fact : *report.MageDamagePercentTargets)
    {
        Key key{fact.Caster.Guid, fact.RecipientGuid, fact.LearnedSpell};
        auto caster = std::find_if(frame.Members.begin(), frame.Members.end(),
                                   [&](auto const& value) { return value.Actor.Ticket.Actor == fact.Caster; });
        auto npc = std::find_if(opening.Combat.begin(), opening.Combat.end(),
                                [&](auto const& value) { return value.Guid == fact.RecipientGuid; });
        if (!expected.contains(key) || !seen.insert(key).second || caster == frame.Members.end() ||
            caster->Role != Role::Damage || caster->Actor.Class != CLASS_MAGE || npc == opening.Combat.end() ||
            !fact.CasterLevel || fact.CasterLevel != caster->Actor.Level ||
            !(fact.CasterPhaseMask & caster->Actor.PhaseMask & fact.RecipientPhaseMask & opening.Phase) ||
            !fact.CasterHealth || !fact.CasterMaximumHealth || fact.CasterHealth > fact.CasterMaximumHealth ||
            fact.RecipientLevel != npc->Level || fact.RecipientHealth != npc->Health ||
            fact.RecipientMaximumHealth != npc->MaximumHealth || !fact.SampledAt || fact.SampledAt < npc->SampledAt ||
            fact.SampledAt > report.SampledAt || now < fact.SampledAt ||
            now - fact.SampledAt > PveMageDamagePercentTargetFact::MaximumAge ||
            (fact.Percent && !std::isfinite(*fact.Percent)) ||
            (fact.InitialFrostboltTarget != Readiness::Ready && fact.InitialFrostboltTarget != Readiness::NotReady &&
             fact.InitialFrostboltTarget != Readiness::Unknown) ||
            (fact.CastInput &&
             (!fact.CastInput->IsValid() ||
              fact.CastInput->SampledAt < (frame.SourcePublishedAt ? frame.SourcePublishedAt : frame.PublishedAt) ||
              fact.CastInput->Generation != caster->Actor.Ticket.Generation ||
              fact.CastInput->SampledAt > fact.SampledAt || now < fact.CastInput->SampledAt ||
              now - fact.CastInput->SampledAt > PveMageDamagePercentTargetFact::MaximumAge)))
            return false;
        auto spell = std::find_if(caster->Actor.Spells.begin(), caster->Actor.Spells.end(),
                                  [&](auto const& value)
                                  {
                                      return value.RequestedSpell == fact.RequestedSpell &&
                                             value.LearnedSpell == fact.LearnedSpell && IsPveMageDirectSpellFact(value);
                                  });
        if (spell == caster->Actor.Spells.end() ||
            (fact.InitialFrostboltTarget != Readiness::Unknown &&
             (spell->Scaling->SchoolMask != SPELL_SCHOOL_MASK_FROST ||
              std::find(caster->Actor.CombatStrategies.begin(), caster->Actor.CombatStrategies.end(), "frost") ==
                  caster->Actor.CombatStrategies.end())))
            return false;
        for (std::size_t effect = 0; effect < fact.Done.size(); ++effect)
        {
            if (fact.Done[effect] &&
                (!fact.Percent || spell->Scaling->EffectTypes[effect] != SPELL_EFFECT_SCHOOL_DAMAGE ||
                 !fact.Done[effect]->IsConsistent()))
                return false;
            if (fact.Taken[effect] && (!fact.Done[effect] || fact.Taken[effect]->Input != *fact.Done[effect] ||
                                       !fact.Taken[effect]->IsConsistent()))
                return false;
        }
    }
    return true;
}

bool PveOwnedRunFrame::IsCurrent(Milliseconds now) const
{
    auto const* profile = RosterProfile(ProfileId, ProfileVersion, Members.size(), Difficulty);
    if (!profile || !Control.IsValid() || !DatabaseRevision || !Group || !ProfileId || !ProfileVersion || !Instance ||
        !PublishedAt || now < PublishedAt || now - PublishedAt > PveRunOwnershipStore::MaximumAge ||
        LeaseDeadline <= now || !Alive(RunAuthority) || !Alive(Policy) || !Alive(GroupAuthority))
        return false;
    std::set<std::uint64_t> actors;
    std::size_t tanks = 0, healers = 0;
    std::array<std::size_t, 5> subgroups{};
    for (auto const& member : Members)
    {
        if (!member.Actor.IsValid() || member.Actor.Human || !actors.insert(member.Actor.Guid).second ||
            !member.ControlEpoch || !Alive(member.ControlAuthority) || member.Subgroup >= (profile->Raid ? 5 : 1) ||
            ++subgroups[member.Subgroup] > 5 ||
            (member.AssignedRole != Role::Tank && member.AssignedRole != Role::Healer &&
             member.AssignedRole != Role::Damage))
            return false;
        tanks += member.AssignedRole == Role::Tank;
        healers += member.AssignedRole == Role::Healer;
    }
    bool active = State == PveRunState::Staging || State == PveRunState::Running || State == PveRunState::Recovering;
    if ((!active && State != PveRunState::Completed && State != PveRunState::Returning) ||
        (State != PveRunState::Returning && !ReturnedActors.empty()) || ReturnedActors.size() > Members.size())
        return false;
    std::vector<PveActorIdentity> returned;
    for (auto const& actor : ReturnedActors)
    {
        if (std::find(returned.begin(), returned.end(), actor) != returned.end() ||
            std::none_of(Members.begin(), Members.end(), [&](auto const& member) { return member.Actor == actor; }))
            return false;
        returned.push_back(actor);
    }
    return ValidPveBaseRoleCounts(profile->Raid, Members.size(), tanks, healers);
}

bool PveRunRecoveryFrame::IsCurrent(Milliseconds now) const
{
    if (!Owner.IsCurrent(now) || Members.size() != Owner.Members.size())
        return false;
    std::set<std::uint64_t> actors;
    for (auto const& snapshot : Members)
    {
        auto const& ticket = snapshot.Ticket;
        auto member = std::find_if(Owner.Members.begin(), Owner.Members.end(),
                                   [&](auto const& expected) { return expected.Actor == ticket.Actor; });
        if (member == Owner.Members.end() || !actors.insert(ticket.Actor.Guid).second || !ticket.Query.IsValid() ||
            !ticket.Generation || !ticket.Sequence || !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveReadinessStore::MaximumAge || ticket.Query.ProfileId != Owner.ProfileId ||
            ticket.Query.ProfileVersion != Owner.ProfileVersion ||
            snapshot.Spells.size() > SupportAbilityDefinitions.size() + 64 || snapshot.Items.size() > 32 ||
            snapshot.Talents.size() > 256 || snapshot.GroupGuid != Owner.Group || snapshot.ControllerGuid ||
            snapshot.Subgroup != member->Subgroup || snapshot.Paused || (snapshot.Alive && snapshot.Ghost) ||
            !snapshot.PhaseMask || snapshot.MapId == std::numeric_limits<std::uint32_t>::max() ||
            snapshot.AiControlEpoch != member->ControlEpoch || snapshot.ControlAuthority != member->ControlAuthority ||
            !snapshot.AiSpatialEpoch || !Alive(snapshot.Authority) || !Alive(snapshot.ControlAuthority))
            return false;
        bool const inside = snapshot.MapId == Owner.ProfileId && snapshot.InstanceId == Owner.Instance &&
                            snapshot.Difficulty == Owner.Difficulty;
        bool const exterior = (Owner.ProfileId == 574 || Owner.ProfileId == 576) && snapshot.MapId == 571 &&
                              !snapshot.InstanceId && !snapshot.Alive && snapshot.Ghost;
        bool const returned = Owner.State == PveRunState::Returning && !inside && !snapshot.InstanceId &&
                              std::find(Owner.ReturnedActors.begin(), Owner.ReturnedActors.end(), ticket.Actor) !=
                                  Owner.ReturnedActors.end();
        if (!inside && !exterior && !returned)
            return false;
    }
    return true;
}

PveRunOwnershipStore& PveRunOwnershipStore::Instance() { return *SharedPveRunOwnershipStore(); }

std::shared_ptr<PveRunOwnershipStore> const& SharedPveRunOwnershipStore()
{
    static auto store = std::make_shared<PveRunOwnershipStore>();
    return store;
}

bool PveRunOwnershipStore::Publish(PveOwnedRunFrame frame, Milliseconds now)
{
    if (frame.PublishedAt != now || !frame.IsCurrent(now))
        return false;
    std::unique_lock lock(_mutex);
    auto old = _frames.find(frame.Control.Run);
    if (old == _frames.end() && _frames.size() >= MaximumFrames)
        return false;
    if (old != _frames.end())
    {
        auto const& previous = old->second;
        if (previous.Control != frame.Control || previous.DatabaseRevision > frame.DatabaseRevision ||
            previous.PublishedAt > now || previous.Group != frame.Group || previous.ProfileId != frame.ProfileId ||
            previous.ProfileVersion != frame.ProfileVersion || previous.Instance != frame.Instance ||
            previous.Difficulty != frame.Difficulty || previous.RunAuthority != frame.RunAuthority ||
            previous.Policy != frame.Policy || previous.GroupAuthority != frame.GroupAuthority ||
            previous.Members.size() != frame.Members.size())
            return false;
        if ((previous.State == PveRunState::Returning && frame.State != PveRunState::Returning) ||
            (previous.State == PveRunState::Completed && frame.State != PveRunState::Completed &&
             frame.State != PveRunState::Returning) ||
            ((previous.State != frame.State || previous.ReturnedActors != frame.ReturnedActors) &&
             previous.DatabaseRevision == frame.DatabaseRevision))
            return false;
        for (auto const& actor : previous.ReturnedActors)
            if (std::find(frame.ReturnedActors.begin(), frame.ReturnedActors.end(), actor) ==
                frame.ReturnedActors.end())
                return false;
        for (auto const& member : previous.Members)
            if (std::find(frame.Members.begin(), frame.Members.end(), member) == frame.Members.end())
                return false;
    }
    for (auto const& [run, existing] : _frames)
        if (run != frame.Control.Run &&
            (existing.Group == frame.Group ||
             std::any_of(existing.Members.begin(), existing.Members.end(),
                         [&](auto const& member)
                         {
                             return std::any_of(frame.Members.begin(), frame.Members.end(),
                                                [&](auto const& next) { return next.Actor.Guid == member.Actor.Guid; });
                         })))
            return false;
    auto run = frame.Control.Run;
    _frames.insert_or_assign(run, std::move(frame));
    return true;
}

bool PveRunOwnershipStore::PublishRecovery(PveRunRecoveryFrame frame, Milliseconds now)
{
    if (!frame.IsCurrent(now))
        return false;
    std::unique_lock lock(_mutex);
    auto found = _frames.find(frame.Owner.Control.Run);
    if (found == _frames.end() || !found->second.IsCurrent(now) ||
        found->second.DatabaseRevision < frame.Owner.DatabaseRevision || !SameOwnedSource(found->second, frame.Owner) ||
        !std::all_of(frame.Owner.ReturnedActors.begin(), frame.Owner.ReturnedActors.end(),
                     [&](auto const& actor)
                     {
                         return std::find(found->second.ReturnedActors.begin(), found->second.ReturnedActors.end(),
                                          actor) != found->second.ReturnedActors.end();
                     }))
        return false;
    auto previous = _recovery.find(frame.Owner.Control.Run);
    if (previous != _recovery.end())
        for (auto const& member : frame.Members)
        {
            auto old = std::find_if(previous->second.Members.begin(), previous->second.Members.end(),
                                    [&](auto const& value) { return value.Ticket.Actor == member.Ticket.Actor; });
            if (old == previous->second.Members.end() || old->Ticket.SampledAt > member.Ticket.SampledAt)
                return false;
        }
    auto run = frame.Owner.Control.Run;
    _recovery.insert_or_assign(run, std::move(frame));
    return true;
}

std::optional<PveRunRecoveryFrame> PveRunOwnershipStore::ReadRecovery(std::uint64_t group,
                                                                      PveActorIdentity const& actor,
                                                                      Milliseconds now) const
{
    if (!group || !actor.IsValid() || actor.Human)
        return std::nullopt;
    std::shared_lock lock(_mutex);
    for (auto const& [run, frame] : _recovery)
    {
        auto owner = _frames.find(run);
        if (owner != _frames.end() && owner->second.IsCurrent(now) && frame.Owner.Group == group &&
            owner->second.DatabaseRevision >= frame.Owner.DatabaseRevision && frame.IsCurrent(now) &&
            SameOwnedSource(owner->second, frame.Owner) &&
            std::any_of(frame.Owner.Members.begin(), frame.Owner.Members.end(),
                        [&](auto const& member) { return member.Actor == actor; }))
            return frame;
    }
    return std::nullopt;
}

bool PveRunOwnershipStore::RemoveRecovery(PveControlFence const& owner)
{
    std::unique_lock lock(_mutex);
    auto found = _recovery.find(owner.Run);
    if (!owner.IsValid() || found == _recovery.end() || found->second.Owner.Control != owner)
        return false;
    _recovery.erase(found);
    return true;
}

std::optional<PveOwnedRunFrame> PveRunOwnershipStore::Read(std::uint64_t group, PveActorIdentity const& actor,
                                                           Milliseconds now) const
{
    if (!group || !actor.IsValid() || actor.Human)
        return std::nullopt;
    std::shared_lock lock(_mutex);
    for (auto const& [run, frame] : _frames)
        if (frame.Group == group && frame.IsCurrent(now) &&
            std::any_of(frame.Members.begin(), frame.Members.end(),
                        [&](auto const& member) { return member.Actor == actor; }))
            return frame;
    return std::nullopt;
}

bool PveRunOwnershipStore::Remove(PveControlFence const& owner)
{
    std::unique_lock lock(_mutex);
    auto found = _frames.find(owner.Run);
    if (!owner.IsValid() || found == _frames.end() || found->second.Control != owner)
        return false;
    _recovery.erase(owner.Run);
    _frames.erase(found);
    return true;
}

void PveRunOwnershipStore::Prune(Milliseconds now)
{
    std::unique_lock lock(_mutex);
    std::erase_if(_frames, [&](auto const& value) { return !value.second.IsCurrent(now); });
    std::erase_if(_recovery,
                  [&](auto const& value) { return !_frames.contains(value.first) || !value.second.IsCurrent(now); });
}

std::size_t PveRunOwnershipStore::Size() const
{
    std::shared_lock lock(_mutex);
    return _frames.size();
}

bool PveStagedRunFrame::IsCurrent(Milliseconds now) const
{
    auto const* profile = RosterProfile(ProfileId, ProfileVersion, Members.size(), Difficulty);
    if (!profile || !Control.IsValid() || !DatabaseRevision || !Group || !ProfileId || !ProfileVersion || !Instance ||
        !PublishedAt || now < PublishedAt || now - PublishedAt > PveRunMapStore::MaximumAge ||
        (Entrance && !Entrance->IsValidFor(ProfileId, Difficulty)) || LeaseDeadline <= now || !Alive(RunAuthority) ||
        !Alive(Policy) || !Alive(GroupAuthority))
        return false;
    std::set<std::uint64_t> actors;
    std::size_t tanks = 0, healers = 0;
    std::array<std::size_t, 5> subgroups{};
    for (auto const& member : Members)
    {
        auto const& actor = member.Actor;
        auto const& ticket = actor.Ticket;
        if (!ticket.Actor.IsValid() || ticket.Actor.Human || !actors.insert(ticket.Actor.Guid).second ||
            actor.Subgroup >= (profile->Raid ? 5 : 1) || ++subgroups[actor.Subgroup] > 5 || !ticket.Query.IsValid() ||
            actor.Spells.size() > SupportAbilityDefinitions.size() + 64 || actor.Items.size() > 32 ||
            actor.Talents.size() > 256 || !ticket.Generation || !ticket.Sequence || !ticket.SampledAt ||
            now < ticket.SampledAt || now - ticket.SampledAt > PveReadinessStore::MaximumAge ||
            ticket.Query.ProfileId != ProfileId || ticket.Query.ProfileVersion != ProfileVersion ||
            actor.ControllerGuid || actor.GroupGuid != Group || actor.MapId != ProfileId ||
            actor.InstanceId != Instance || actor.Difficulty != Difficulty || !actor.AiControlEpoch ||
            !actor.AiSpatialEpoch || !actor.PhaseMask || !Alive(actor.Authority) || !Alive(actor.ControlAuthority) ||
            (member.Role != Role::Tank && member.Role != Role::Healer && member.Role != Role::Damage))
            return false;
        tanks += member.Role == Role::Tank;
        healers += member.Role == Role::Healer;
    }
    return ValidPveBaseRoleCounts(profile->Raid, Members.size(), tanks, healers);
}

bool MatchesPveRaidMapOwner(PveOwnedRunFrame const& owner, PveStagedRunFrame const& frame, Milliseconds now)
{
    if (!ValidPveRunDifficulty(true, frame.Members.size(), frame.Difficulty) || !owner.IsCurrent(now) ||
        !frame.IsCurrent(now) || owner.Control != frame.Control || owner.DatabaseRevision != frame.DatabaseRevision ||
        owner.Group != frame.Group || owner.ProfileId != frame.ProfileId ||
        owner.ProfileVersion != frame.ProfileVersion || owner.Instance != frame.Instance ||
        owner.Difficulty != frame.Difficulty || owner.LeaseDeadline != frame.LeaseDeadline ||
        owner.RunAuthority != frame.RunAuthority || owner.Policy != frame.Policy ||
        owner.GroupAuthority != frame.GroupAuthority || owner.Members.size() != frame.Members.size() ||
        frame.Entrance || (owner.State != PveRunState::Staging && owner.State != PveRunState::Running))
        return false;
    std::uint32_t commonPhase = ~0u;
    for (auto const& member : frame.Members)
    {
        auto const& actor = member.Actor;
        auto found = std::find_if(owner.Members.begin(), owner.Members.end(),
                                  [&](auto const& source) { return source.Actor == actor.Ticket.Actor; });
        if (found == owner.Members.end() || found->AssignedRole != member.Role ||
            found->ControlEpoch != actor.AiControlEpoch || found->ControlAuthority != actor.ControlAuthority ||
            found->Subgroup != actor.Subgroup || actor.CandidateRole != member.Role || actor.Paused ||
            actor.NativeBlocked || !actor.Alive || actor.Ghost)
            return false;
        commonPhase &= actor.PhaseMask;
    }
    return commonPhase != 0;
}

bool HasSamePveStagedRunSource(PveStagedRunFrame const& original, PveStagedRunFrame const& current)
{
    if (original.Control != current.Control || original.Group != current.Group ||
        original.ProfileId != current.ProfileId || original.ProfileVersion != current.ProfileVersion ||
        original.Instance != current.Instance || original.Difficulty != current.Difficulty ||
        original.Entrance != current.Entrance || original.RunAuthority != current.RunAuthority ||
        original.Policy != current.Policy || original.GroupAuthority != current.GroupAuthority ||
        original.Members.size() != current.Members.size() ||
        !RosterProfile(original.ProfileId, original.ProfileVersion, original.Members.size(), original.Difficulty))
        return false;
    for (auto const& expected : original.Members)
    {
        auto found = std::find_if(current.Members.begin(), current.Members.end(), [&](auto const& member)
                                  { return member.Actor.Ticket.Actor == expected.Actor.Ticket.Actor; });
        if (found == current.Members.end() || expected.Role != found->Role ||
            expected.Actor.Ticket.Generation != found->Actor.Ticket.Generation ||
            expected.Actor.Ticket.Query != found->Actor.Ticket.Query ||
            expected.Actor.AiControlEpoch != found->Actor.AiControlEpoch ||
            expected.Actor.AiSpatialEpoch != found->Actor.AiSpatialEpoch ||
            expected.Actor.Subgroup != found->Actor.Subgroup || expected.Actor.PhaseMask != found->Actor.PhaseMask ||
            expected.Actor.Authority != found->Actor.Authority ||
            expected.Actor.ControlAuthority != found->Actor.ControlAuthority)
            return false;
    }
    return true;
}

PveRunMapStore& PveRunMapStore::Instance() { return *SharedPveRunMapStore(); }

std::shared_ptr<PveRunMapStore> const& SharedPveRunMapStore()
{
    static auto store = std::make_shared<PveRunMapStore>();
    return store;
}

bool PveRunMapStore::Publish(PveStagedRunFrame frame, Milliseconds now)
{
    if (frame.Publication || frame.PublishedAt != now || !frame.IsCurrent(now))
        return false;
    std::unique_lock lock(_mutex);
    if (_publication == std::numeric_limits<std::uint64_t>::max())
        return false;
    auto old = _frames.find(frame.Control.Run);
    if (old == _frames.end() && _frames.size() >= MaximumFrames)
        return false;
    if (old != _frames.end() &&
        (old->second.Control != frame.Control || old->second.DatabaseRevision > frame.DatabaseRevision ||
         old->second.PublishedAt > now || old->second.Group != frame.Group ||
         old->second.ProfileId != frame.ProfileId || old->second.ProfileVersion != frame.ProfileVersion ||
         old->second.Instance != frame.Instance || old->second.Difficulty != frame.Difficulty ||
         old->second.RunAuthority != frame.RunAuthority || old->second.Policy != frame.Policy ||
         old->second.GroupAuthority != frame.GroupAuthority))
        return false;
    if (old != _frames.end())
        for (auto const& member : frame.Members)
        {
            auto original = std::find_if(old->second.Members.begin(), old->second.Members.end(), [&](auto const& value)
                                         { return value.Actor.Ticket.Actor == member.Actor.Ticket.Actor; });
            if (original == old->second.Members.end() ||
                original->Actor.AiControlEpoch != member.Actor.AiControlEpoch ||
                original->Actor.ControlAuthority != member.Actor.ControlAuthority || original->Role != member.Role)
                return false;
        }
    if (std::any_of(_frames.begin(), _frames.end(), [&](auto const& value)
                    { return value.first != frame.Control.Run && value.second.Group == frame.Group; }))
        return false;
    bool sameSources = old != _frames.end() && HasSamePveStagedRunSource(old->second, frame);
    frame.SourcePublishedAt = sameSources ? old->second.SourcePublishedAt : frame.PublishedAt;
    frame.Publication = ++_publication;
    auto run = frame.Control.Run;
    _frames.insert_or_assign(run, std::move(frame));
    // A world refresh normally follows this map's update. Retain its short-lived report only
    // while all original native observation sources remain identical; otherwise AI would never
    // see a report between the map callback and the next world publication.
    if (!sameSources)
        _readiness.erase(run);
    return true;
}

std::optional<PveStagedRunFrame> PveRunMapStore::Read(std::uint64_t group, std::uint32_t map, std::uint32_t instance,
                                                      Milliseconds now) const
{
    if (!group || !map || !instance)
        return std::nullopt;
    std::shared_lock lock(_mutex);
    for (auto const& [run, frame] : _frames)
        if (frame.Group == group && frame.ProfileId == map && frame.Instance == instance && frame.IsCurrent(now))
            return frame;
    return std::nullopt;
}

std::vector<PveStagedRunFrame> PveRunMapStore::ReadMap(std::uint32_t map, std::uint32_t instance,
                                                       Milliseconds now) const
{
    std::vector<PveStagedRunFrame> result;
    if (!map || !instance)
        return result;
    std::shared_lock lock(_mutex);
    for (auto const& [run, frame] : _frames)
        if (frame.ProfileId == map && frame.Instance == instance && frame.IsCurrent(now))
            result.push_back(frame);
    return result;
}

std::optional<PveOnyxiaTargetMetrics> MeasurePveOnyxiaTargets(PveRunMapReadiness const& report,
                                                              PveStagedRunFrame const& frame, Milliseconds now)
{
    if (!report.OnyxiaTargets || !report.Publication || report.Publication != frame.Publication ||
        report.Control != frame.Control || frame.ProfileId != 249 || frame.ProfileVersion != 1 ||
        frame.Difficulty > 1 || !MatchesPveRaidMapOwner(report.OnyxiaTargets->Owner, frame, now) || !report.SampledAt ||
        now < report.SampledAt || now - report.SampledAt > 500)
        return std::nullopt;
    auto const& sample = *report.OnyxiaTargets;
    auto origin = frame.SourcePublishedAt ? frame.SourcePublishedAt : frame.PublishedAt;
    std::uint32_t phase = sample.Phase;
    for (auto const& member : frame.Members)
        phase &= member.Actor.PhaseMask;
    if (!phase || !sample.Boss || sample.Spawn != 47572 || sample.Template != (frame.Difficulty ? 36538u : 10184u) ||
        !sample.Health || sample.Health > sample.MaximumHealth || sample.Bolts.size() > frame.Members.size() ||
        !origin || origin > frame.PublishedAt || sample.SampledAt < origin || sample.SampledAt > report.SampledAt ||
        now - sample.SampledAt > 500 ||
        (report.HealingTargets && !IsPveHealingTargetsReportCurrent(report, frame, now)))
        return std::nullopt;
    auto find = [&](PveActorIdentity const& actor)
    {
        return std::find_if(frame.Members.begin(), frame.Members.end(),
                            [&](auto const& member) { return actor == member.Actor.Ticket.Actor; });
    };
    auto window = [](PveCastWorkInput const& input, std::uint32_t period,
                     std::uint32_t minimum) -> std::optional<PveOnyxiaTargetWindow>
    {
        if (!input.IsValid() || input.Availability != Readiness::Ready || !input.SingleCastMana ||
            !*input.SingleCastMana || !input.PendingMana || *input.PendingMana > input.Mana || !input.CastOccupancyMs ||
            !*input.CastOccupancyMs || !input.GlobalCooldownMs || !input.StartDelayMs ||
            *input.StartDelayMs >= period || *input.CastOccupancyMs > period - *input.StartDelayMs)
            return std::nullopt;
        PveOnyxiaTargetWindow row;
        row.FirstCompletionMs = *input.StartDelayMs + *input.CastOccupancyMs;
        auto interval = std::max(*input.GlobalCooldownMs, *input.CastOccupancyMs);
        auto timed = 1u + (period - row.FirstCompletionMs) / interval;
        auto affordable = (input.Mana - *input.PendingMana) / *input.SingleCastMana;
        row.Casts = static_cast<std::uint32_t>(std::min<std::uint64_t>(timed, affordable));
        if (!row.Casts)
            return std::nullopt;
        row.ManaSpent = row.Casts * *input.SingleCastMana;
        row.PotentialMinimum = std::uint64_t{row.Casts} * minimum;
        return row;
    };
    PveOnyxiaTargetMetrics result;
    result.Boss = sample.Boss;
    result.BossHealth = sample.Health;
    std::set<std::uint64_t> seen;
    for (auto const& bolt : sample.Bolts)
    {
        auto caster = find(bolt.Caster);
        if (caster == frame.Members.end() || caster->Role != Role::Damage || caster->Actor.Class != CLASS_MAGE ||
            !seen.insert(bolt.Caster.Guid).second || !bolt.Learned || bolt.Target != sample.Boss ||
            !bolt.Taken.IsConsistent() || !bolt.Input.IsValid() || bolt.SampledAt < origin ||
            bolt.SampledAt > sample.SampledAt || bolt.Input.SampledAt > bolt.SampledAt ||
            bolt.Input.SampledAt < origin || now - bolt.Input.SampledAt > 500 ||
            bolt.Input.Generation != caster->Actor.Ticket.Generation ||
            std::none_of(caster->Actor.Spells.begin(), caster->Actor.Spells.end(),
                         [&](auto const& spell) {
                             return spell.RequestedSpell == 116 && spell.LearnedSpell == bolt.Learned &&
                                    spell.Knowledge == Readiness::Ready;
                         }))
            return std::nullopt;
        auto row = window(bolt.Input, PveOnyxiaWorkload::FirstAirGuardMs, bolt.Taken.Minimum);
        if (!row)
            continue;
        row->Caster = bolt.Caster;
        row->Recipient = bolt.Target;
        row->Learned = bolt.Learned;
        result.ConditionalFrostboltMinimum += row->PotentialMinimum;
        result.Frostbolts.push_back(*row);
    }
    if (report.HealingTargets)
        for (auto const& heal : *report.HealingTargets)
        {
            auto caster = find(heal.Source.Caster);
            auto tank = find(heal.Source.Recipient);
            if (caster == frame.Members.end() || tank == frame.Members.end() ||
                caster->Actor.PhaseMask != heal.CasterPhaseMask || tank->Actor.PhaseMask != heal.RecipientPhaseMask ||
                heal.SampledAt > sample.SampledAt || heal.SampledAt < origin ||
                heal.Source.RequestedSpell != heal.CanonicalRoot || heal.Source.Effect != 0 ||
                std::none_of(caster->Actor.Spells.begin(), caster->Actor.Spells.end(),
                             [&](auto const& spell)
                             {
                                 return spell.RequestedSpell == heal.CanonicalRoot &&
                                        spell.LearnedSpell == heal.Source.LearnedSpell &&
                                        spell.Knowledge == Readiness::Ready;
                             }))
                return std::nullopt;
            if (!heal.CastInput || !heal.IfTakenUnchanged)
                continue;
            auto row = window(*heal.CastInput, PveOnyxiaWorkload::ShortBreathCycleMs,
                              heal.IfTakenUnchanged->AfterAbsorb.Minimum);
            if (!row)
                continue;
            row->Caster = heal.Source.Caster;
            row->Recipient = heal.Source.Recipient.Guid;
            row->Learned = heal.Source.LearnedSpell;
            row->FirstHealthGainIfUnchanged = heal.IfTakenUnchanged->HealthGainIfUnchanged.Minimum;
            auto selected =
                std::find_if(result.Healing.begin(), result.Healing.end(), [&](auto const& previous)
                             { return previous.Caster == row->Caster && previous.Recipient == row->Recipient; });
            if (selected == result.Healing.end())
                result.Healing.push_back(*row);
            else if (row->PotentialMinimum > selected->PotentialMinimum)
                *selected = *row;
        }
    return result;
}

bool PveRunMapStore::PublishReadiness(PveRunMapReadiness report, Milliseconds now)
{
    if (!report.Control.IsValid() || !report.Publication || !report.SampledAt || report.SampledAt > now ||
        now - report.SampledAt > 500 || report.Members.empty() || report.Members.size() > 25)
        return false;
    std::unique_lock lock(_mutex);
    auto found = _frames.find(report.Control.Run);
    if (found == _frames.end() || found->second.Control != report.Control ||
        found->second.Publication != report.Publication || !found->second.IsCurrent(now) ||
        found->second.Members.size() != report.Members.size() || report.SampledAt < found->second.PublishedAt)
        return false;
    auto const& frame = found->second;
    if (!ValidOpeningPackReport(report, frame, now))
        return false;
    if (report.OnyxiaTargets.has_value() != report.OnyxiaMetrics.has_value() ||
        (report.OnyxiaTargets && (report.OnyxiaTargets->SampledAt < frame.PublishedAt ||
                                  report.OnyxiaMetrics != MeasurePveOnyxiaTargets(report, frame, now))))
        return false;
    if (report.HealingTargets && (!IsPveHealingTargetsReportCurrent(report, frame, now) ||
                                  std::any_of(report.HealingTargets->begin(), report.HealingTargets->end(),
                                              [&](auto const& fact) {
                                                  return fact.SampledAt < frame.PublishedAt ||
                                                         (fact.CastInput &&
                                                          fact.CastInput->SampledAt < frame.PublishedAt);
                                              })))
        return false;
    if (report.NpcMeleeDoneTargets &&
        (!IsPveNpcMeleeDoneTargetsReportCurrent(report, frame, now) ||
         std::any_of(report.NpcMeleeDoneTargets->begin(), report.NpcMeleeDoneTargets->end(),
                     [&](auto const& fact) { return fact.SampledAt < frame.PublishedAt; })))
        return false;
    if (report.NpcDirectSpellTargets &&
        (!IsPveNpcDirectSpellTargetsReportCurrent(report, frame, now) ||
         std::any_of(report.NpcDirectSpellTargets->begin(), report.NpcDirectSpellTargets->end(),
                     [&](auto const& fact) { return fact.SampledAt < frame.PublishedAt; })))
        return false;
    if (report.NpcBasicMeleeTargets &&
        (!IsPveNpcBasicMeleeTargetsReportCurrent(report, frame, now) ||
         std::any_of(report.NpcBasicMeleeTargets->begin(), report.NpcBasicMeleeTargets->end(),
                     [&](auto const& fact) { return fact.SampledAt < frame.PublishedAt; })))
        return false;
    if (report.MageDamagePercentTargets &&
        (!IsPveMageDamagePercentTargetsReportCurrent(report, frame, now) ||
         std::any_of(report.MageDamagePercentTargets->begin(), report.MageDamagePercentTargets->end(),
                     [&](auto const& fact) {
                         return fact.SampledAt < frame.PublishedAt ||
                                (fact.CastInput && fact.CastInput->SampledAt < frame.PublishedAt);
                     })))
        return false;
    if (report.OpeningDamageForecast && !IsPveUkOpeningDamageForecastCurrent(report, frame, now))
        return false;
    if (report.OpeningSupportForecast && !IsPveUkOpeningSupportForecastCurrent(report, frame, now))
        return false;
    if (report.OpeningPartyEstimate && !IsPveUkOpeningPartyEstimateCurrent(report, frame, now))
        return false;
    if (report.OpeningActorControl != Readiness::Ready && report.OpeningActorControl != Readiness::NotReady &&
        report.OpeningActorControl != Readiness::Unknown)
        return false;
    auto goals = FindPveDungeonEncounterGoals(frame.ProfileId, frame.ProfileVersion);
    auto goal =
        std::find_if(goals.begin(), goals.end(), [&](auto const& value) { return value.Id == report.Encounter.Goal; });
    if (report.Anchors.size() > 2 ||
        (report.Encounter.State == PveObjectiveState::Pending
             ? goal == goals.end()
             : (report.Encounter.State != PveObjectiveState::Unknown &&
                report.Encounter.State != PveObjectiveState::Satisfied) ||
                   report.Encounter.Goal || report.Encounter.InProgress || !report.Anchors.empty() ||
                   (report.Encounter.State == PveObjectiveState::Satisfied && goals.empty())))
        return false;
    if (!report.Anchors.empty())
    {
        if (goal == goals.end() || report.Anchors.size() != goal->Anchors.size())
            return false;
        std::uint32_t commonPhase = std::numeric_limits<std::uint32_t>::max();
        for (auto const& member : frame.Members)
            commonPhase &= member.Actor.PhaseMask;
        std::set<std::uint64_t> guids;
        for (std::size_t index = 0; index < report.Anchors.size(); ++index)
        {
            auto const& anchor = report.Anchors[index];
            auto const& expected = goal->Anchors[index];
            if (anchor.Source.Spawn != expected.Spawn || anchor.Source.Entry != expected.Entry || !anchor.Guid ||
                !guids.insert(anchor.Guid).second || !(anchor.Phase & commonPhase) || !anchor.SampledAt ||
                anchor.SampledAt > report.SampledAt || now < anchor.SampledAt || now - anchor.SampledAt > 500 ||
                !std::all_of(anchor.Position.begin(), anchor.Position.end(),
                             [](auto value) { return std::isfinite(value); }))
                return false;
        }
    }
    auto packs = FindPveOrderedPackGoals(frame.ProfileId, frame.ProfileVersion);
    auto pack = std::find_if(packs.begin(), packs.end(),
                             [&](auto const& value) { return value.Id == report.OrderedPacks.Goal; });
    auto sourceCount = report.OrderedPackAnchors.size() + report.OrderedPackRespawns.size();
    if (sourceCount > 8 || (report.OrderedPacks.State == PveObjectiveState::Pending
                                ? pack == packs.end() || sourceCount != packs.size()
                                : report.OrderedPacks.Goal || report.OrderedPacks.InProgress ||
                                      (report.OrderedPacks.State == PveObjectiveState::Unknown
                                           ? sourceCount != 0
                                           : report.OrderedPacks.State != PveObjectiveState::Satisfied ||
                                                 packs.empty() || sourceCount != packs.size())))
        return false;
    std::uint32_t commonPackPhase = std::numeric_limits<std::uint32_t>::max();
    for (auto const& member : frame.Members)
        commonPackPhase &= member.Actor.PhaseMask;
    std::set<std::uint64_t> packGuids;
    std::set<std::uint32_t> packSources;
    bool selectedAlive = false;
    std::uint16_t previousAnchorGoal = 0;
    for (auto const& anchor : report.OrderedPackAnchors)
    {
        auto expected = std::find_if(
            packs.begin(), packs.end(), [&](auto const& value)
            { return value.Anchor.Spawn == anchor.Source.Spawn && value.Anchor.Entry == anchor.Source.Entry; });
        if (expected == packs.end() || expected->Id <= previousAnchorGoal ||
            !packSources.insert(anchor.Source.Spawn).second || !anchor.Guid || !packGuids.insert(anchor.Guid).second ||
            !(anchor.Phase & commonPackPhase) || !anchor.SampledAt || anchor.SampledAt > report.SampledAt ||
            now < anchor.SampledAt || now - anchor.SampledAt > 500 ||
            !std::all_of(anchor.Position.begin(), anchor.Position.end(),
                         [](auto value) { return std::isfinite(value); }) ||
            (report.OrderedPacks.State == PveObjectiveState::Satisfied && anchor.Alive) ||
            (report.OrderedPacks.State == PveObjectiveState::Pending && expected < pack && anchor.Alive))
            return false;
        previousAnchorGoal = expected->Id;
        if (expected == pack)
            selectedAlive = anchor.Alive;
    }
    for (auto const& respawn : report.OrderedPackRespawns)
    {
        auto expected = std::find_if(
            packs.begin(), packs.end(), [&](auto const& value)
            { return value.Anchor.Spawn == respawn.Source.Spawn && value.Anchor.Entry == respawn.Source.Entry; });
        if (expected == packs.end() || !packSources.insert(respawn.Source.Spawn).second ||
            !(respawn.Phase & commonPackPhase) || respawn.SampledAt > report.SampledAt || now < respawn.SampledAt ||
            now - respawn.SampledAt > 500 || !IsPveNativeRespawnPending(respawn, now))
            return false;
    }
    if (report.OrderedPacks.State == PveObjectiveState::Pending && !selectedAlive)
        return false;
    std::set<std::uint64_t> actors;
    Readiness combined = Readiness::Ready;
    for (auto const& member : report.Members)
    {
        auto expected = std::find_if(found->second.Members.begin(), found->second.Members.end(),
                                     [&](auto const& value) { return value.Actor.Ticket.Actor == member.Actor; });
        if (expected == found->second.Members.end() || expected->Role != member.AssignedRole ||
            !actors.insert(member.Actor.Guid).second || member.Report.Issues.size() > 256)
            return false;
        if (member.Report.State == Readiness::NotReady ||
            (combined == Readiness::Ready && member.Report.State != Readiness::Ready))
            combined = member.Report.State;
    }
    if (combined != report.State)
        return false;
    auto previous = _readiness.find(report.Control.Run);
    if (previous != _readiness.end() && previous->second.SampledAt > report.SampledAt)
        return false;
    auto run = report.Control.Run;
    _readiness.insert_or_assign(run, std::move(report));
    return true;
}

std::optional<PveRunMapReadiness> PveRunMapStore::ReadReadiness(PveControlFence const& owner, Milliseconds now) const
{
    std::shared_lock lock(_mutex);
    auto frame = _frames.find(owner.Run);
    auto report = _readiness.find(owner.Run);
    if (!owner.IsValid() || frame == _frames.end() || frame->second.Control != owner || !frame->second.IsCurrent(now) ||
        report == _readiness.end() || now < report->second.SampledAt || now - report->second.SampledAt > 500 ||
        !ValidOpeningPackReport(report->second, frame->second, now))
        return std::nullopt;
    // Publish retains this report only for exactly unchanged immutable observation sources.
    // Bind the copied receipt to that current publication, retaining every original sample time.
    // The old publisher still cannot write to this new frame, and source changes erase the report.
    auto result = report->second;
    result.Publication = frame->second.Publication;
    if (result.OnyxiaTargets && result.OnyxiaMetrics != MeasurePveOnyxiaTargets(result, frame->second, now))
        return std::nullopt;
    if (result.NpcMeleeDoneTargets && !IsPveNpcMeleeDoneTargetsReportCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.NpcDirectSpellTargets && !IsPveNpcDirectSpellTargetsReportCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.NpcBasicMeleeTargets && !IsPveNpcBasicMeleeTargetsReportCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.MageDamagePercentTargets && !IsPveMageDamagePercentTargetsReportCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.OpeningDamageForecast && !IsPveUkOpeningDamageForecastCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.OpeningSupportForecast && !IsPveUkOpeningSupportForecastCurrent(result, frame->second, now))
        return std::nullopt;
    if (result.OpeningPartyEstimate && !IsPveUkOpeningPartyEstimateCurrent(result, frame->second, now))
        return std::nullopt;
    return result;
}

bool PveRunMapStore::Remove(PveControlFence const& owner)
{
    std::unique_lock lock(_mutex);
    auto found = _frames.find(owner.Run);
    if (!owner.IsValid() || found == _frames.end() || found->second.Control != owner)
        return false;
    _readiness.erase(owner.Run);
    _frames.erase(found);
    return true;
}

void PveRunMapStore::Prune(Milliseconds now)
{
    std::unique_lock lock(_mutex);
    std::erase_if(_frames, [&](auto const& value) { return !value.second.IsCurrent(now); });
    std::erase_if(_readiness, [&](auto const& value) { return !_frames.contains(value.first); });
}

std::size_t PveRunMapStore::Size() const
{
    std::shared_lock lock(_mutex);
    return _frames.size();
}
}  // namespace PlayerbotPve

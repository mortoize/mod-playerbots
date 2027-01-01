/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunMapRuntime.h"

#include <cmath>
#include <limits>
#include <set>
#include <span>
#include <tuple>
#include <vector>

#include "Creature.h"
#include "Group.h"
#include "GroupRosterStore.h"
#include "InstanceScript.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveActorClaims.h"
#include "PveCombatStrategyConstraints.h"
#include "PveContentCatalog.h"
#include "PveHealingTarget.h"
#include "PveNativeLevelRequirements.h"
#include "PveOnyxiaWarderPolicy.h"
#include "PveOpeningPackGoals.h"
#include "PveOrderedPackGoals.h"
#include "PveReadinessRuntime.h"
#include "PveRestDelay.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRouteApproach.h"
#include "PveUkForgeDamage.h"
#include "PveWaterPreparation.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "SupportMageDamagePercent.h"
#include "SupportNativeDamagePower.h"
#include "SupportReservations.h"
#include "SupportSpellModifierEligibility.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
// Paired Spell.dbc ranks of Shadow Protection and Prayer of Shadow Protection.
// This only selects candidates. Check the actual aura effects before ignoring a deadline.
constexpr bool IsUkShadowProtection(std::uint32_t spell)
{
    return spell == 976 || spell == 10957 || spell == 10958 || spell == 25433 || spell == 48169 ||
           spell == 27683 || spell == 39374 || spell == 48170;
}
}  // namespace

PveUkAuraWindow ObservePveUkAuraWindow(std::span<Player* const> players, PveUkAuraScope scope)
{
    if (players.size() != 5)
        return {};
    std::uint32_t lifetime = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t id = 0;
    std::uint64_t actor = 0;
    for (auto const* player : players)
    {
        if (!player || player->GetAppliedAuras().size() > 256)
            return {};
        for (auto const& [spell, application] : player->GetAppliedAuras())
        {
            auto const* aura = application ? application->GetBase() : nullptr;
            if (!aura)
                return {};
            auto remaining = aura->GetDuration();
            if (remaining == -1)
                continue;
            if (remaining <= 0)
                return {};
            // Normal forge and first-pair forecasts use warrior health and priest
            // healing. They never credit a mage self-absorb or pushback protection.
            // Keep any proc (including spell power) as an independent deadline.
            if (scope != PveUkAuraScope::Party && spell == 43039 && player->getClass() == CLASS_MAGE &&
                aura->GetCasterGUID() == player->GetGUID())
            {
                auto const* info = aura->GetSpellInfo();
                if (info && info->Id == spell && info->Effects[0].IsEffect(SPELL_EFFECT_APPLY_AURA) &&
                    info->Effects[0].ApplyAuraName == SPELL_AURA_SCHOOL_ABSORB &&
                    info->Effects[0].MiscValue == SPELL_SCHOOL_MASK_ALL && !info->Effects[1].Effect &&
                    !info->Effects[2].Effect)
                    continue;
            }
            // Fear Ward contributes neither stats nor a damage modifier to
            // the normal forge enemies or the drake and handler.
            if (scope != PveUkAuraScope::Party && spell == 6346)
            {
                auto const* info = aura->GetSpellInfo();
                if (info && info->Id == spell && info->Effects[0].IsEffect(SPELL_EFFECT_APPLY_AURA) &&
                    info->Effects[0].ApplyAuraName == SPELL_AURA_MECHANIC_IMMUNITY &&
                    info->Effects[0].MiscValue == MECHANIC_FEAR && !info->Effects[1].Effect && !info->Effects[2].Effect)
                    continue;
            }
            // The handler applies 43664 to the drake. Its shadow ticks never
            // contribute to the party damage budget. Player-directed damage
            // is physical (43931/49722/38621/54983) or fire (50653).
            // ObservePveUkForgeTankWindow likewise budgets only physical and fire
            // for normal metalworkers, weaponsmiths and Forge Masters.
            if (scope == PveUkAuraScope::NormalForgeOrFirstDrakePair && IsUkShadowProtection(spell))
            {
                auto const* info = aura->GetSpellInfo();
                if (info && info->Id == spell && info->Effects[0].IsEffect(SPELL_EFFECT_APPLY_AURA) &&
                    info->Effects[0].ApplyAuraName == SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE &&
                    info->Effects[0].MiscValue == SPELL_SCHOOL_MASK_SHADOW && !info->Effects[1].Effect &&
                    !info->Effects[2].Effect)
                    continue;
            }
            if (static_cast<std::uint32_t>(remaining) < lifetime)
            {
                lifetime = static_cast<std::uint32_t>(remaining);
                id = spell;
                actor = player->GetGUID().GetRawValue();
            }
        }
    }
    return {id, actor, lifetime};
}

Readiness ObservePveUkFrostboltTarget(Player const& caster, Creature& recipient, SpellInfo const& info,
                                      PveReadinessSnapshot const& snapshot)
{
    if (snapshot.Class != CLASS_MAGE || snapshot.CombatStrategyData != Readiness::Ready ||
        std::find(snapshot.CombatStrategies.begin(), snapshot.CombatStrategies.end(), "frost") ==
            snapshot.CombatStrategies.end() ||
        snapshot.Combat.Data != Readiness::Ready || !snapshot.Combat.IsFinite() || snapshot.Combat.SpellHitChance < 0 ||
        snapshot.Combat.SpellHitChance > 1000 || !info.GetFirstRankSpell() || info.GetFirstRankSpell()->Id != 116 ||
        info.DmgClass != SPELL_DAMAGE_CLASS_MAGIC || info.GetSchoolMask() != SPELL_SCHOOL_MASK_FROST ||
        snapshot.Level != 80 ||
        static_cast<std::uint32_t>(recipient.getLevelForTarget(&caster)) >
            static_cast<std::uint32_t>(caster.getLevelForTarget(&recipient)) + 2 ||
        recipient.GetResistance(SPELL_SCHOOL_FROST) != 0 || caster.GetSpellPenetrationItemMod() < 0)
        return Readiness::Unknown;
    auto rejects = [](Unit const& unit, AuraType type, bool negative)
    {
        auto const& effects = unit.GetAuraEffectsByType(type);
        if (effects.size() > 256)
            return true;
        std::int64_t budget = 0;
        for (auto const* aura : effects)
        {
            if (!aura || (negative ? aura->GetAmount() < 0 : aura->GetAmount() > 0))
                return true;
            budget += std::abs(static_cast<std::int64_t>(aura->GetAmount()));
            if (budget > 1000)
                return true;
        }
        return false;
    };
    if (rejects(caster, SPELL_AURA_MOD_INCREASES_SPELL_PCT_TO_HIT, true) ||
        rejects(caster, SPELL_AURA_MOD_TARGET_RESISTANCE, false) ||
        rejects(recipient, SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE, true) ||
        rejects(recipient, SPELL_AURA_MOD_MECHANIC_RESISTANCE, false) ||
        rejects(recipient, SPELL_AURA_DEFLECT_SPELLS, false) || rejects(recipient, SPELL_AURA_REFLECT_SPELLS, false) ||
        rejects(recipient, SPELL_AURA_REFLECT_SPELLS_SCHOOL, false))
        return Readiness::Unknown;
    auto const& modifiers = caster.GetSpellModList(SPELLMOD_RESIST_MISS_CHANCE);
    if (modifiers.size() > 256)
        return Readiness::Unknown;
    double multiplierBound = 1.0;
    std::int64_t flatBound = 0;
    for (auto const* mod : modifiers)
    {
        if (!mod || mod->op != SPELLMOD_RESIST_MISS_CHANCE)
            return Readiness::Unknown;
        auto affected = ObserveSupportSpellModifierEligibility(info, *mod);
        if (!affected || (*affected && (mod->value < 0 || mod->value > 1000 ||
                                        (mod->type != SPELLMOD_FLAT && mod->type != SPELLMOD_PCT))))
            return Readiness::Unknown;
        if (*affected)
        {
            if (mod->type == SPELLMOD_FLAT)
                flatBound += mod->value;
            else
                multiplierBound *= (100.0 + mod->value) / 100.0;
            if (flatBound > 10000 || !std::isfinite(multiplierBound) || multiplierBound > 1000.0)
                return Readiness::Unknown;
        }
    }
    if (static_cast<Unit&>(recipient).IsImmunedToSpell(&info, &caster) || recipient.IsImmunedToDamage(&caster, &info))
        return Readiness::NotReady;
    for (std::uint8_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
        if (info.Effects[effect].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE))
            return recipient.IsImmunedToSpellEffect(&info, effect, &caster) ? Readiness::NotReady : Readiness::Ready;
    return Readiness::Unknown;
}

Readiness ObserveOpeningCooldownSchedule(PveStagedRunFrame const& frame, std::span<Player* const> players,
                                         Milliseconds now)
{
    // This first entry-stage rule credits no future assigned cooldown. A known current empty
    // schedule is required; any live assignment belongs to its existing support executor first.
    if (!frame.IsCurrent(now) || frame.ProfileId != 574 || frame.ProfileVersion != 1 || players.size() != 5 ||
        frame.Members.size() != players.size())
        return Readiness::Unknown;
    auto& rosters = GroupRosterStore::Instance();
    auto roster = rosters.Snapshot(frame.Group, now);
    if (!roster || !rosters.IsCurrent(frame.Group, roster->Revision, now, roster->Authority))
        return Readiness::Unknown;
    if (roster->Raid || roster->Members.size() != players.size() || roster->DungeonDifficulty != frame.Difficulty)
        return Readiness::NotReady;
    std::shared_ptr<SupportReservations> ledger;
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        auto const& expected = frame.Members[index];
        auto member = std::find_if(roster->Members.begin(), roster->Members.end(),
                                   [&](auto const& value) { return value.Guid == expected.Actor.Ticket.Actor.Guid; });
        if (!ai || CapturePveActor(player, ai) != expected.Actor.Ticket.Actor || member == roster->Members.end() ||
            member->Kind != RosterMemberKind::Bot || member->SessionEpoch != expected.Actor.Ticket.Actor.SessionEpoch ||
            member->Subgroup != expected.Actor.Subgroup)
            return Readiness::Unknown;
        auto const& state = ai->GetSupportState();
        auto const& current = state.Reservations();
        if (!current || (ledger && current != ledger) || state.ControlEpoch() != expected.Actor.AiControlEpoch ||
            state.SpatialEpoch() != expected.Actor.AiSpatialEpoch)
            return Readiness::Unknown;
        if (state.Intent() && state.Intent()->Origin != ExecutionOrigin::Automatic)
            return Readiness::NotReady;
        ledger = current;
    }
    auto const& context = ledger->Context();
    if (!context.IsValid() || context.GroupGuid != frame.Group || context.MapId != frame.ProfileId ||
        context.InstanceId != frame.Instance || context.WorldRosterRevision != roster->Revision ||
        ledger->Size() > SupportReservations::MaximumTasks)
        return Readiness::Unknown;
    for (auto const& task : ledger->Snapshot())
        switch (task.State)
        {
            case TaskState::Completed:
            case TaskState::Cancelled:
            case TaskState::Expired:
                break;
            case TaskState::Proposed:
            case TaskState::Reserved:
            case TaskState::Armed:
            case TaskState::Due:
            case TaskState::Executing:
            case TaskState::Observed:
            case TaskState::Blocked:
                return Readiness::NotReady;
            default:
                return Readiness::Unknown;
        }
    return frame.IsCurrent(now) && rosters.IsCurrent(frame.Group, roster->Revision, now, roster->Authority)
               ? Readiness::Ready
               : Readiness::Unknown;
}

bool OnyxiaWarder::ObserveSpellReach(Player& caster, Unit& target, SpellInfo const& spell, bool friendly)
{
    auto* map = caster.FindMap();
    if (!map || map->GetId() != 249 || !map->GetInstanceId() || map->GetSpawnMode() > 1 || target.FindMap() != map ||
        !caster.IsInWorld() || !target.IsInWorld() || !caster.IsAlive() || !target.IsAlive() ||
        caster.IsDuringRemoveFromWorld() || target.IsDuringRemoveFromWorld() || caster.IsBeingTeleported() ||
        !caster.InSamePhase(&target))
        return false;

    // Unit::GetSpellMaxRangeForTarget chooses the friendly/hostile DBC range. The support
    // observer also checks SPELLMOD_RANGE and rejects ambiguous or charge-consuming modifiers.
    auto adjusted = ObserveSupportSpellMaximumRange(caster, target, spell);
    if (!adjusted || !caster.IsWithinDistInMap(&target, *adjusted))
        return false;
    return SpellInReach(caster.GetExactDist(&target), caster.GetSpellMinRangeForTarget(&target, &spell),
                        caster.GetSpellMaxRangeForTarget(&target, &spell), adjusted, true,
                        caster.IsWithinLOSInMap(&target), friendly, !friendly && caster.HasInArc(float(M_PI), &target));
}

namespace
{
bool OnyxiaSpellGeometry(Player& caster, Unit& target, SpellInfo const& spell, bool friendly)
{
    if (!OnyxiaWarder::ObserveSpellReach(caster, target, spell, friendly) || caster.IsCrowdControlled() ||
        caster.HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SILENCED) || !caster.IsStopped() || spell.GetRecoveryTime())
        return false;
    return friendly ? caster.IsValidAssistTarget(&target) : caster.IsValidAttackTarget(&target, &spell);
}

std::optional<PveOnyxiaTargetSample> ObserveOnyxiaTargets(Map& map, PveStagedRunFrame const& frame,
                                                          std::span<Player* const> players,
                                                          std::span<PveReadinessSnapshot const> snapshots,
                                                          std::uint32_t commonPhase)
{
    if (frame.ProfileId != 249 || frame.ProfileVersion != 1 || frame.Difficulty > 1 || !commonPhase ||
        players.empty() || players.size() != frame.Members.size() || snapshots.size() != players.size())
        return std::nullopt;
    auto now = MonotonicNow();
    auto owner = PveRunOwnershipStore::Instance().Read(frame.Group, snapshots.front().Ticket.Actor, now);
    if (!owner || !MatchesPveRaidMapOwner(*owner, frame, now))
        return std::nullopt;
    auto* instance = map.ToInstanceMap();
    auto* script = instance ? instance->GetInstanceScript() : nullptr;
    // Paired instance_onyxias_lair.cpp maps DATA_ONYXIA (0) to 10184. db_world.creature spawn
    // 47572 uses that entry in both modes. The effective template differs in 25-player normal.
    auto* boss = script ? script->GetCreature(0) : nullptr;
    if (!boss || boss->GetEntry() != 10184 || boss->GetSpawnId() != 47572 || !boss->GetCreatureTemplate() ||
        boss->GetCreatureTemplate()->Entry != (frame.Difficulty ? 36538u : 10184u) || boss->FindMap() != &map ||
        !boss->IsInWorld() || !boss->IsAlive() || !(commonPhase & boss->GetPhaseMask()) ||
        (script->GetBossState(0) != NOT_STARTED && script->GetBossState(0) != IN_PROGRESS))
        return std::nullopt;
    PveOnyxiaTargetSample sample;
    sample.Owner = *owner;
    sample.Boss = boss->GetGUID().GetRawValue();
    sample.Spawn = boss->GetSpawnId();
    sample.Template = boss->GetCreatureTemplate()->Entry;
    sample.Health = boss->GetHealth();
    sample.MaximumHealth = boss->GetMaxHealth();
    sample.Phase = boss->GetPhaseMask();
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        auto const& actor = snapshots[i];
        auto const& expected = frame.Members[i].Actor;
        if (actor.Ticket.Actor != expected.Ticket.Actor || actor.Authority != expected.Authority ||
            actor.ControlAuthority != expected.ControlAuthority || actor.AiControlEpoch != expected.AiControlEpoch ||
            actor.AiSpatialEpoch != expected.AiSpatialEpoch || actor.CandidateRole != frame.Members[i].Role ||
            actor.PhaseMask != expected.PhaseMask || actor.GroupGuid != frame.Group ||
            actor.InstanceId != frame.Instance || actor.MapId != frame.ProfileId ||
            actor.Difficulty != frame.Difficulty || !actor.Alive || actor.Ghost || actor.Paused || actor.NativeBlocked)
            return std::nullopt;
        if (frame.Members[i].Role != Role::Damage || actor.Class != CLASS_MAGE)
            continue;
        auto& caster = *players[i];
        for (auto const& spell : actor.Spells)
        {
            if (spell.RequestedSpell != 116 || !IsPveMageDirectSpellFact(spell))
                continue;
            auto const* info = sSpellMgr->GetSpellInfo(spell.LearnedSpell);
            if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != 116 ||
                !info->Effects[1].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE) ||
                info->GetSchoolMask() != SPELL_SCHOOL_MASK_FROST || !OnyxiaSpellGeometry(caster, *boss, *info, false) ||
                static_cast<Unit&>(*boss).IsImmunedToSpell(info, &caster) || boss->IsImmunedToDamage(&caster, info) ||
                boss->IsImmunedToSpellEffect(info, 1, &caster))
                continue;
            auto input = BuildPveCastWorkInput(actor, spell);
            auto done = ObserveSupportMageDamageDoneStage(caster, *boss, *info, 1);
            if (!input || !done)
                continue;
            auto taken = ObserveSupportMageDamageTakenStage(caster, *boss, *info, *done);
            if (taken)
                sample.Bolts.push_back(
                    {actor.Ticket.Actor, spell.LearnedSpell, sample.Boss, *input, *taken, MonotonicNow()});
            break;
        }
    }
    sample.SampledAt = MonotonicNow();
    if (script->GetCreature(0) != boss || !boss->IsAlive() || boss->GetHealth() != sample.Health ||
        boss->GetMaxHealth() != sample.MaximumHealth || boss->GetPhaseMask() != sample.Phase ||
        !MatchesPveRaidMapOwner(*owner, frame, sample.SampledAt))
        return std::nullopt;
    return sample;
}

std::optional<std::vector<PveHealingTargetFact>> ObserveHealingTargets(PveStagedRunFrame const& frame,
                                                                       std::span<Player* const> players,
                                                                       std::span<PveReadinessSnapshot const> snapshots)
{
    std::vector<PveHealingTargetFact> result;
    std::set<std::tuple<std::size_t, std::size_t, std::uint32_t, std::uint8_t>> seen;
    for (std::size_t healer = 0; healer < players.size(); ++healer)
    {
        if (frame.Members[healer].Role != Role::Healer)
            continue;
        for (std::size_t tank = 0; tank < players.size(); ++tank)
        {
            if (frame.Members[tank].Role != Role::Tank)
                continue;
            for (auto const& spell : snapshots[healer].Spells)
            {
                if (spell.Knowledge != Readiness::Ready || !spell.LearnedSpell)
                    continue;
                auto const* info = sSpellMgr->GetSpellInfo(spell.LearnedSpell);
                if (!info)
                    return std::nullopt;
                if (!IsPveSimpleDirectHealRoot(info->GetFirstRankSpell()->Id))
                    continue;
                if (frame.ProfileId == 249 &&
                    (spell.RequestedSpell != info->GetFirstRankSpell()->Id || spell.RequestedSpell == 8936 ||
                     !OnyxiaSpellGeometry(*players[healer], *players[tank], *info, true)))
                    continue;
                for (std::uint8_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
                {
                    if (!info->Effects[effect].IsEffect(SPELL_EFFECT_HEAL) ||
                        !seen.emplace(healer, tank, info->GetFirstRankSpell()->Id, effect).second)
                        continue;
                    if (result.size() >= PveHealingTargetFact::MaximumFacts)
                        return std::nullopt;
                    PveHealingTargetRequest request{snapshots[healer].Ticket.Actor, snapshots[tank].Ticket.Actor,
                                                    spell.RequestedSpell, spell.LearnedSpell, effect};
                    auto fact =
                        ObservePveHealingTarget(*players[healer], sPlayerbotsMgr.GetLifecycleAI(players[healer]),
                                                *players[tank], sPlayerbotsMgr.GetLifecycleAI(players[tank]), request);
                    if (!fact && frame.ProfileId == 249)
                        continue;  // A missing healer/recipient alternative cannot erase unrelated observations.
                    if (!fact)
                        return std::nullopt;
                    fact->CastInput = BuildPveCastWorkInput(snapshots[healer], spell);
                    result.push_back(std::move(*fact));
                }
            }
        }
    }
    return result.empty() ? std::nullopt : std::optional<std::vector<PveHealingTargetFact>>(std::move(result));
}
PveNpcPhysicalTargetStages ObserveNpcPhysicalTargetStages(Creature const& caster, Player const& recipient,
                                                          PveNpcWeaponPercentStage taken,
                                                          SpellInfo const* info = nullptr)
{
    PveNpcPhysicalTargetStages result;
    result.RecipientArmor = recipient.GetArmor();
    result.CriticalChance = ObservePveNpcPhysicalCriticalChance(caster, recipient, info);
    result.Armor = ObservePveNpcArmorDamageStage(caster, recipient, taken, info);
    if (result.Armor)
        result.Critical =
            ObservePveNpcPhysicalCriticalStage(caster, recipient, {result.Armor->Minimum, result.Armor->Maximum}, info);
    return result;
}

std::optional<std::vector<PveNpcMeleeDoneTargetFact>> ObserveNpcMeleeDoneTargets(
    Map& map, PveStagedRunFrame const& frame, std::span<Player* const> players,
    std::span<PveReadinessSnapshot const> snapshots, std::optional<PveOpeningPackSnapshot> const& opening)
{
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (!opening || opening->Combat.empty() || opening->Combat.size() > sources.size())
        return std::nullopt;
    std::vector<PveNpcMeleeDoneTargetFact> result;
    std::set<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>> seen;
    for (auto const& source : opening->Combat)
    {
        auto* caster = map.GetCreature(ObjectGuid(source.Guid));
        if (!caster || !source.ScheduledCasts || source.ScheduledCasts->size() > 128)
            return std::nullopt;
        for (auto const& cast : *source.ScheduledCasts)
        {
            if (!cast.Input.WeaponPercentStage)
                continue;
            auto const* info = sSpellMgr->GetSpellInfo(cast.Input.Spell);
            if (!info)
                return std::nullopt;
            for (std::size_t tank = 0; tank < players.size(); ++tank)
            {
                if (frame.Members[tank].Role != Role::Tank)
                    continue;
                if (!players[tank]->IsAlive() || !players[tank]->GetHealth() || !players[tank]->GetMaxHealth() ||
                    players[tank]->GetHealth() > players[tank]->GetMaxHealth())
                    return std::nullopt;
                if (result.size() >= PveNpcMeleeDoneTargetFact::MaximumFacts ||
                    !seen.emplace(source.Guid, snapshots[tank].Ticket.Actor.Guid, info->Id).second)
                    return std::nullopt;
                PveNpcMeleeDoneTargetFact fact;
                fact.CasterGuid = source.Guid;
                fact.Spell = info->Id;
                fact.Recipient = snapshots[tank].Ticket.Actor;
                fact.RecipientPhaseMask = players[tank]->GetPhaseMask();
                fact.RecipientHealth = players[tank]->GetHealth();
                fact.RecipientMaximumHealth = players[tank]->GetMaxHealth();
                fact.Weapon = *cast.Input.WeaponPercentStage;
                fact.Done = ObservePveNpcMeleeDoneStage(*caster, *players[tank], *info, fact.Weapon);
                if (fact.Done)
                    fact.Taken = ObservePveNpcMeleeTakenStage(*caster, *players[tank], *info, *fact.Done);
                fact.Physical.RecipientArmor = players[tank]->GetArmor();
                if (fact.Taken)
                    fact.Physical = ObserveNpcPhysicalTargetStages(*caster, *players[tank],
                                                                   {fact.Taken->Minimum, fact.Taken->Maximum}, info);
                fact.SampledAt = MonotonicNow();
                result.push_back(std::move(fact));
            }
        }
    }
    return result.empty() ? std::nullopt : std::optional{std::move(result)};
}
std::optional<std::vector<PveNpcBasicMeleeTargetFact>> ObserveNpcBasicMeleeTargets(
    Map& map, PveStagedRunFrame const& frame, std::span<Player* const> players,
    std::span<PveReadinessSnapshot const> snapshots, std::optional<PveOpeningPackSnapshot> const& opening)
{
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (!opening || opening->Combat.empty() || opening->Combat.size() > sources.size())
        return std::nullopt;
    std::vector<PveNpcBasicMeleeTargetFact> result;
    std::set<std::pair<std::uint64_t, std::uint64_t>> seen;
    for (auto const& source : opening->Combat)
    {
        auto* caster = map.GetCreature(ObjectGuid(source.Guid));
        if (!caster)
            return std::nullopt;
        for (std::size_t tank = 0; tank < players.size(); ++tank)
        {
            if (frame.Members[tank].Role != Role::Tank)
                continue;
            if (!players[tank]->IsAlive() || !players[tank]->GetHealth() || !players[tank]->GetMaxHealth() ||
                players[tank]->GetHealth() > players[tank]->GetMaxHealth() ||
                result.size() >= PveNpcBasicMeleeTargetFact::MaximumFacts ||
                !seen.emplace(source.Guid, snapshots[tank].Ticket.Actor.Guid).second)
                return std::nullopt;
            PveNpcBasicMeleeTargetFact fact;
            fact.CasterGuid = source.Guid;
            fact.Recipient = snapshots[tank].Ticket.Actor;
            fact.RecipientPhaseMask = players[tank]->GetPhaseMask();
            fact.RecipientHealth = players[tank]->GetHealth();
            fact.RecipientMaximumHealth = players[tank]->GetMaxHealth();
            fact.Stage = ObservePveNpcBasicMeleeDamageStage(*caster, *players[tank]);
            fact.Physical.RecipientArmor = players[tank]->GetArmor();
            if (fact.Stage)
                fact.Physical =
                    ObserveNpcPhysicalTargetStages(*caster, *players[tank], {fact.Stage->Minimum, fact.Stage->Maximum});
            fact.SampledAt = MonotonicNow();
            result.push_back(std::move(fact));
        }
    }
    return result.empty() ? std::nullopt : std::optional{std::move(result)};
}

std::optional<std::vector<PveNpcDirectSpellTargetFact>> ObserveNpcDirectSpellTargets(
    Map& map, PveStagedRunFrame const& frame, std::span<Player* const> players,
    std::span<PveReadinessSnapshot const> snapshots, std::optional<PveOpeningPackSnapshot> const& opening)
{
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (!opening || opening->Combat.empty() || opening->Combat.size() > sources.size())
        return std::nullopt;
    std::vector<PveNpcDirectSpellTargetFact> result;
    std::set<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t, std::uint8_t>> seen;
    for (auto const& source : opening->Combat)
    {
        auto* caster = map.GetCreature(ObjectGuid(source.Guid));
        if (!caster || !source.ScheduledCasts || source.ScheduledCasts->size() > 128)
            return std::nullopt;
        for (auto const& cast : *source.ScheduledCasts)
            for (std::uint8_t effect = 0; effect < cast.Input.Effects.size(); ++effect)
            {
                auto const& base = cast.Input.Effects[effect];
                if (!base || base->Effect != SPELL_EFFECT_SCHOOL_DAMAGE)
                    continue;
                auto const* info = sSpellMgr->GetSpellInfo(cast.Input.Spell);
                if (!info)
                    return std::nullopt;
                for (std::size_t tank = 0; tank < players.size(); ++tank)
                {
                    if (frame.Members[tank].Role != Role::Tank)
                        continue;
                    if (!players[tank]->IsAlive() || !players[tank]->GetHealth() || !players[tank]->GetMaxHealth() ||
                        players[tank]->GetHealth() > players[tank]->GetMaxHealth() ||
                        result.size() >= PveNpcDirectSpellTargetFact::MaximumFacts ||
                        !seen.emplace(source.Guid, snapshots[tank].Ticket.Actor.Guid, info->Id, effect).second)
                        return std::nullopt;
                    PveNpcDirectSpellTargetFact fact;
                    fact.CasterGuid = source.Guid;
                    fact.Spell = info->Id;
                    fact.Effect = effect;
                    fact.Recipient = snapshots[tank].Ticket.Actor;
                    fact.RecipientPhaseMask = players[tank]->GetPhaseMask();
                    fact.RecipientHealth = players[tank]->GetHealth();
                    fact.RecipientMaximumHealth = players[tank]->GetMaxHealth();
                    fact.Base = *base;
                    fact.Stage = ObservePveNpcDirectSpellDamageStage(*caster, *players[tank], *info, effect);
                    fact.Physical.RecipientArmor = players[tank]->GetArmor();
                    if (fact.Stage)
                        fact.Physical = ObserveNpcPhysicalTargetStages(
                            *caster, *players[tank], {fact.Stage->Taken[0], fact.Stage->Taken[1]}, info);
                    fact.SampledAt = MonotonicNow();
                    result.push_back(std::move(fact));
                }
            }
    }
    return result.empty() ? std::nullopt : std::optional{std::move(result)};
}

std::optional<std::vector<PveMageDamagePercentTargetFact>> ObserveMageDamagePercentTargets(
    Map& map, PveStagedRunFrame const& frame, std::span<Player* const> players,
    std::span<PveReadinessSnapshot const> snapshots, std::optional<PveOpeningPackSnapshot> const& opening)
{
    auto sources = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    if (!opening || opening->Combat.empty() || opening->Combat.size() > sources.size())
        return std::nullopt;
    std::vector<PveMageDamagePercentTargetFact> result;
    std::set<std::tuple<std::uint64_t, std::uint64_t, std::uint32_t>> seen;
    for (std::size_t caster = 0; caster < players.size(); ++caster)
    {
        if (frame.Members[caster].Role != Role::Damage || snapshots[caster].Class != CLASS_MAGE)
            continue;
        for (auto const& spell : snapshots[caster].Spells)
        {
            if (!IsPveMageDirectSpellFact(spell))
                continue;
            auto const* info = sSpellMgr->GetSpellInfo(spell.LearnedSpell);
            if (!info)
                return std::nullopt;
            for (auto const& npc : opening->Combat)
            {
                if (!seen.emplace(snapshots[caster].Ticket.Actor.Guid, npc.Guid, spell.LearnedSpell).second)
                    continue;
                if (result.size() >= PveMageDamagePercentTargetFact::MaximumFacts)
                    return std::nullopt;
                auto* recipient = map.GetCreature(ObjectGuid(npc.Guid));
                if (!recipient || !recipient->IsAlive())
                    return std::nullopt;
                PveMageDamagePercentTargetFact fact;
                fact.Caster = snapshots[caster].Ticket.Actor;
                fact.RequestedSpell = spell.RequestedSpell;
                fact.LearnedSpell = spell.LearnedSpell;
                fact.CasterPhaseMask = players[caster]->GetPhaseMask();
                fact.CasterLevel = players[caster]->GetLevel();
                fact.CasterHealth = players[caster]->GetHealth();
                fact.CasterMaximumHealth = players[caster]->GetMaxHealth();
                fact.RecipientGuid = npc.Guid;
                fact.RecipientPhaseMask = recipient->GetPhaseMask();
                fact.RecipientLevel = recipient->GetLevel();
                fact.RecipientHealth = recipient->GetHealth();
                fact.RecipientMaximumHealth = recipient->GetMaxHealth();
                fact.Percent = ObserveSupportMageDamagePercentDone(*players[caster], *recipient, *info);
                fact.NativePower = ObserveSupportNativeDamagePower(*players[caster], *info);
                fact.CastInput = BuildPveCastWorkInput(snapshots[caster], spell);
                if (npc.SecondWind && npc.SecondWind->IsConsistent(recipient->GetMaxHealth()))
                    fact.InitialFrostboltTarget =
                        ObservePveUkFrostboltTarget(*players[caster], *recipient, *info, snapshots[caster]);
                for (std::uint8_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
                    if (info->Effects[effect].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE))
                    {
                        fact.Done[effect] =
                            ObserveSupportMageDamageDoneStage(*players[caster], *recipient, *info, effect);
                        if (fact.Done[effect])
                            fact.Taken[effect] = ObserveSupportMageDamageTakenStage(*players[caster], *recipient, *info,
                                                                                    *fact.Done[effect]);
                    }
                fact.SampledAt = MonotonicNow();
                result.push_back(std::move(fact));
            }
        }
    }
    return result.empty() ? std::nullopt : std::optional{std::move(result)};
}
}  // namespace

std::optional<PveRunMapReadiness> ObservePveRunMapReadiness(Map& map, PveStagedRunFrame const& frame, Milliseconds now,
                                                            PveOpeningApproachObservation* approach,
                                                            std::optional<std::array<float, 3>> contactDestination,
                                                            std::vector<PveReadinessSnapshot>* captured)
{
    if (captured)
        captured->clear();
    if (approach)
        *approach = {};
    now = std::max(now, MonotonicNow());
    auto const* profile = FindPveContentProfile(frame.ProfileId);
    if (!profile || !frame.Publication || !frame.IsCurrent(now) || map.IsRaid() != profile->Raid ||
        map.GetId() != frame.ProfileId || map.GetInstanceId() != frame.Instance ||
        map.GetDifficulty() != frame.Difficulty)
        return std::nullopt;
    std::vector<Player*> players(frame.Members.size(), nullptr);
    std::size_t scanned = 0;
    for (auto const& reference : map.GetPlayers())
    {
        if (++scanned > 128)
            return std::nullopt;
        auto* player = reference.GetSource();
        if (!player)
            continue;
        for (std::size_t index = 0; index < frame.Members.size(); ++index)
            if (player->GetGUID().GetRawValue() == frame.Members[index].Actor.Ticket.Actor.Guid)
                players[index] = player;
    }
    PveRunMapReadiness result;
    result.Control = frame.Control;
    result.Publication = frame.Publication;
    result.State = result.Cohesion = Readiness::Ready;
    std::uint32_t commonPhase = std::numeric_limits<std::uint32_t>::max();
    std::vector<PveReadinessSnapshot> snapshots;
    for (std::size_t index = 0; index < players.size(); ++index)
    {
        auto* player = players[index];
        auto const& expected = frame.Members[index].Actor;
        auto* session = player ? player->GetSession() : nullptr;
        auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
        if (!player || !session || !ai || player->GetMap() != &map || !player->IsInWorld() ||
            player->IsDuringRemoveFromWorld() || player->IsBeingTeleported() || session->IsLoggingOut() ||
            session->GetSessionOrigin() != SessionOrigin::Headless || ai->GetMaster() ||
            CapturePveActor(player, ai) != expected.Ticket.Actor || !player->GetGroup() ||
            player->GetGroup()->GetGUID().GetRawValue() != frame.Group || player->GetSubGroup() != expected.Subgroup ||
            !SharedPveActorClaims()->Owns(frame.Control, expected.Ticket.Actor.Guid) ||
            PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
            PlayerbotAdmin::IsSaving(player->GetGUID()) || !PlayerbotAccess::CanUse(player))
            return std::nullopt;
        SupportExecutionPolicy::Refresh(*ai);
        auto& state = ai->GetSupportState();
        if (state.ControlEpoch() != expected.AiControlEpoch || state.SpatialEpoch() != expected.AiSpatialEpoch ||
            state.CaptureControlAuthority() != expected.ControlAuthority ||
            state.CapturePveAuthority() != expected.Authority)
            return std::nullopt;
        auto ticket = expected.Ticket;
        ticket.SampledAt = MonotonicNow();
        snapshots.push_back(CapturePveReadiness(*player, ai, std::move(ticket)));
        commonPhase &= player->GetPhaseMask();
    }
    if (!commonPhase)
        result.Cohesion = Readiness::NotReady;
    if (!snapshots.empty() && snapshots.front().Content)
        result.Encounter = SelectPveDungeonEncounterGoal(*snapshots.front().Content, frame.Difficulty);
    // Native range is already three-dimensional. A separate five-yard height cap strands
    // a tank on ordinary stairs even with actual healer/caster LOS and range. Profile route
    // and ground geometry still independently gate movement and pulls.
    for (std::size_t left = 0; left < players.size(); ++left)
        for (std::size_t right = left + 1; right < players.size(); ++right)
            if (!players[left]->IsWithinDistInMap(players[right], 30.0f) ||
                !players[left]->IsWithinLOSInMap(players[right]))
                result.Cohesion = Readiness::NotReady;
    if (commonPhase && result.Encounter.State == PveObjectiveState::Pending)
        if (auto anchors = ObservePveDungeonGoalAnchors(map, frame.ProfileVersion, result.Encounter.Goal, commonPhase))
            result.Anchors = std::move(*anchors);
    if (commonPhase)
        if (auto packs = ObservePveOrderedPackGoals(map, frame.ProfileVersion, commonPhase))
        {
            result.OrderedPacks = SelectPveOrderedPackGoal(*packs, MonotonicNow());
            if (result.OrderedPacks.State != PveObjectiveState::Unknown)
            {
                result.OrderedPackAnchors = std::move(packs->Anchors);
                result.OrderedPackRespawns = std::move(packs->Respawns);
            }
        }
    if (commonPhase)
        if (auto opening = ObservePveOpeningPackGoals(map, frame.ProfileVersion, commonPhase))
        {
            result.OpeningPack = SelectPveOpeningPackGoal(*opening, MonotonicNow());
            if (result.OpeningPack.State != PveObjectiveState::Unknown)
                result.OpeningPackSource = std::move(*opening);
        }
    if (frame.ProfileId == 574 && frame.ProfileVersion == 1)
    {
        auto const window = ObservePveUkAuraWindow(players, PveUkAuraScope::Party);
        if (frame.Difficulty == DUNGEON_DIFFICULTY_NORMAL)
            result.NormalForgeOrFirstDrakeWindow =
                window.Spell == 6346 || IsUkShadowProtection(window.Spell) || window.Spell == 43039
                    ? ObservePveUkAuraWindow(players, PveUkAuraScope::NormalForgeOrFirstDrakePair)
                    : window;
        result.PartyAuraLifetimeMs = window.LifetimeMs;
        result.LimitingAuraSpell = window.Spell;
        result.LimitingAuraActor = window.Actor;
        result.OpeningActorControl = Readiness::Ready;
        for (std::size_t index = 0; index < players.size(); ++index)
        {
            auto* player = players[index];
            if (!player->IsAlive() || player->IsCrowdControlled() ||
                player->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PACIFIED) ||
                (frame.Members[index].Role != Role::Tank && player->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SILENCED)))
                result.OpeningActorControl = Readiness::NotReady;
        }
    }
    result.HealingTargets = ObserveHealingTargets(frame, players, snapshots);
    result.NpcMeleeDoneTargets = ObserveNpcMeleeDoneTargets(map, frame, players, snapshots, result.OpeningPackSource);
    result.NpcBasicMeleeTargets = ObserveNpcBasicMeleeTargets(map, frame, players, snapshots, result.OpeningPackSource);
    result.NpcDirectSpellTargets =
        ObserveNpcDirectSpellTargets(map, frame, players, snapshots, result.OpeningPackSource);
    result.MageDamagePercentTargets =
        ObserveMageDamagePercentTargets(map, frame, players, snapshots, result.OpeningPackSource);
    if (frame.ProfileId == 249)
        result.OnyxiaTargets = ObserveOnyxiaTargets(map, frame, players, snapshots, commonPhase);
    now = std::max(now, MonotonicNow());
    if (!frame.IsCurrent(now))
        return std::nullopt;
    result.SampledAt = now;
    if (result.OnyxiaTargets)
    {
        result.OnyxiaMetrics = MeasurePveOnyxiaTargets(result, frame, now);
        if (!result.OnyxiaMetrics)
            result.OnyxiaTargets.reset();
    }
    result.OpeningDamageForecast = ForecastPveUkOpeningDamage(result, frame, now);
    result.OpeningSupportForecast = ForecastPveUkOpeningSupport(result, frame, now);
    result.OpeningPartyEstimate = EstimatePveUkOpeningParty(result, frame, now);
    auto geometry = ObservePveUkOpeningApproachGeometry(map, frame, result, players, contactDestination);
    if (approach)
        *approach = geometry;
    auto openingGate = EvaluatePveUkOpeningEncounterGate(result, frame, now);
    auto openingSchedule =
        openingGate == Readiness::Ready ? ObserveOpeningCooldownSchedule(frame, players, now) : Readiness::Unknown;
    for (std::size_t index = 0; index < snapshots.size(); ++index)
    {
        auto const& snapshot = snapshots[index];
        PveMemberPullPolicy policy;
        policy.Actor = snapshot.Ticket.Actor;
        policy.SnapshotGeneration = snapshot.Ticket.Generation;
        policy.ProfileId = policy.MapId = frame.ProfileId;
        policy.ProfileVersion = frame.ProfileVersion;
        policy.GroupGuid = frame.Group;
        policy.InstanceId = frame.Instance;
        policy.Difficulty = frame.Difficulty;
        policy.PhaseMask = commonPhase ? commonPhase : frame.Members[index].Actor.PhaseMask;
        policy.AssignedRole = frame.Members[index].Role;
        policy.MinimumLevel = 1;  // Current native instance bounds are observed by Admission below.
        policy.ManaDamage =
            policy.AssignedRole == Role::Damage &&
            (snapshot.Class == CLASS_PALADIN || snapshot.Class == CLASS_HUNTER || snapshot.Class == CLASS_PRIEST ||
             snapshot.Class == CLASS_SHAMAN || snapshot.Class == CLASS_MAGE || snapshot.Class == CLASS_WARLOCK ||
             snapshot.Class == CLASS_DRUID);
        policy.RequiredEquipment = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
        if (policy.AssignedRole == Role::Tank && (snapshot.Class == CLASS_WARRIOR || snapshot.Class == CLASS_PALADIN))
            policy.RequiredEquipment.push_back(EQUIPMENT_SLOT_OFFHAND);
        if (policy.AssignedRole == Role::Tank && frame.ProfileId == 574 && frame.ProfileVersion == 1 &&
            result.OpeningPack.State != PveObjectiveState::Satisfied && !result.OpeningPartyEstimate)
        {
            // Missing/unsupported base inputs stay explicitly Unknown. This is only an initial
            // noncritical base-swing component; full encounter performance is still independently Unknown.
            policy.DamageWorkload = PveDamageWorkloadPolicy{};
            if (result.OpeningPackSource)
                if (auto work = BuildPveOpeningPackBaselineDamage(*result.OpeningPackSource, now))
                    policy.DamageWorkload = std::move(*work);
        }
        PveNativeReadinessChecks checks;
        checks.EncounterGate = openingGate;
        checks.SafeMuster = geometry.State;
        checks.CooldownSchedule = openingSchedule;
        auto equipment = EvaluatePveRoleEquipmentConstraints(snapshot, policy.AssignedRole);
        if (equipment != Readiness::Ready)
            checks.GearConfiguration = equipment;
        if (result.OpeningPartyEstimate)
        {
            checks.PerformanceBudget = result.OpeningPartyEstimate->State;
            // Both native item compatibility and this exact party's initial contribution/resource
            // estimate are required; neither item level nor structural equipment alone is sufficient.
            if (equipment == Readiness::Ready)
                checks.GearConfiguration = result.OpeningPartyEstimate->State;
        }
        // Exact current owned arrival was proven above. Observe the native level component without
        // re-running progression checks or reading any other group actor. Other profile/gear/
        // performance/schedule checks stay Unknown until their respective owner establishes them.
        checks.Admission = ObservePveNativeLevelRequirements(*players[index], map);
        auto actualRole =
            SelectPveCombatRole(snapshot.AiRoleMask & STRATEGY_TYPE_TANK, snapshot.AiRoleMask & STRATEGY_TYPE_HEAL,
                                snapshot.AiRoleMask & STRATEGY_TYPE_DPS);
        checks.RoleConfiguration =
            actualRole == policy.AssignedRole ? EvaluatePveCombatStrategyConstraints(snapshot) : Readiness::NotReady;
        if (result.Cohesion == Readiness::NotReady)
            checks.SafeMuster = Readiness::NotReady;
        auto report = EvaluatePveMember(snapshot, policy, checks, now);
        if (report.State == Readiness::NotReady ||
            (result.State == Readiness::Ready && report.State != Readiness::Ready))
            result.State = report.State;
        result.Members.push_back({snapshot.Ticket.Actor, policy.AssignedRole, std::move(report)});
    }
    if (captured)
        *captured = std::move(snapshots);
    return result;
}

bool NeedsPveRunRest(PlayerbotAI& ai, PveRestResource resource)
{
    auto* player = ai.GetBot();
    if (!player || !player->GetSession() || !player->IsInWorld() || player->IsBeingTeleported() ||
        player->IsDuringRemoveFromWorld() || player->GetSession()->IsLoggingOut() || !player->GetGroup() ||
        !player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->GetVehicle() ||
        player->GetTransport() || player->GetCharmerGUID() || ai.GetMaster() || ai.GetSupportState().IsPaused() ||
        PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
        PlayerbotAdmin::IsSaving(player->GetGUID()) || !PlayerbotAccess::CanUse(player))
        return false;
    SupportExecutionPolicy::Refresh(ai);
    auto now = MonotonicNow();
    auto& store = PveRunMapStore::Instance();
    auto frame =
        store.Read(player->GetGroup()->GetGUID().GetRawValue(), player->GetMapId(), player->GetInstanceId(), now);
    if (!frame)
        return false;
    auto actor = CapturePveActor(player, &ai);
    auto expected = std::find_if(frame->Members.begin(), frame->Members.end(),
                                 [&](auto const& member) { return member.Actor.Ticket.Actor == actor; });
    auto& state = ai.GetSupportState();
    if (expected == frame->Members.end() || state.ControlEpoch() != expected->Actor.AiControlEpoch ||
        state.SpatialEpoch() != expected->Actor.AiSpatialEpoch ||
        state.CaptureControlAuthority() != expected->Actor.ControlAuthority ||
        state.CapturePveAuthority() != expected->Actor.Authority ||
        !SharedPveActorClaims()->Owns(frame->Control, actor.Guid))
        return false;
    auto report = store.ReadReadiness(frame->Control, now);
    if (!report || report->Cohesion != Readiness::Ready)
        return false;
    auto member = std::find_if(report->Members.begin(), report->Members.end(),
                               [&](auto const& value) { return value.Actor == actor; });
    if (member == report->Members.end())
        return false;
    if (NeedsPveOwnedRestRenewal(ai, resource == PveRestResource::Health ? 1 : 2))
        return true;
    // A native stamina/health buff may create a new deficit after a completed meal,
    // above the ordinary pull-health minimum. Finish quiet owned preparation with
    // an actual usable food item; this never changes pull readiness or grants movement.
    if (resource == PveRestResource::Health && player->GetMaxHealth() && player->GetHealth() < player->GetMaxHealth() &&
        IsPveQuietProvisioningCohort(ai) && HasPveUsableSupply(*player, PveRecoverySupplyKind::Food))
        return true;
    auto reason = resource == PveRestResource::Health ? PveReadinessReason::LowHealth : PveReadinessReason::LowMana;
    for (auto const& issue : member->Report.Issues)
        if (issue.Reason == reason && issue.State == Readiness::NotReady && issue.Detail && issue.Detail <= 100)
        {
            auto maximum =
                resource == PveRestResource::Health ? player->GetMaxHealth() : player->GetMaxPower(POWER_MANA);
            auto current = resource == PveRestResource::Health ? player->GetHealth() : player->GetPower(POWER_MANA);
            return maximum && current <= maximum &&
                   std::uint64_t(current) * 100 < std::uint64_t(maximum) * issue.Detail;
        }
    return false;
}

void UpdatePveRunMapReadiness(Map* map, Milliseconds now)
{
    if (!map || !map->GetInstanceId())
        return;
    auto& store = PveRunMapStore::Instance();
    for (auto const& frame : store.ReadMap(map->GetId(), map->GetInstanceId(), now))
        if (auto report = ObservePveRunMapReadiness(*map, frame, now))
            store.PublishReadiness(std::move(*report), MonotonicNow());
}
}  // namespace PlayerbotPve

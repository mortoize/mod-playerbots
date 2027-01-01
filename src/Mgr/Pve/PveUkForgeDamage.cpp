/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkForgeDamage.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <set>

#include "Creature.h"
#include "CreatureGroups.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveReadinessRuntime.h"
#include "PveUkDrakeDamage.h"
#include "PveUkForgeAssistance.h"
#include "PveUkForgeHealing.h"
#include "PveUkGallery.h"
#include "PveUkPrince.h"
#include "PveUkRoomGuard.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint32_t MaximumHorizonMs = 120000;
constexpr std::uint32_t Frostbolt = 116;
constexpr std::uint8_t DamageEffect = 1;
}  // namespace

std::optional<PveUkForgeDamageEstimate> EstimatePveUkForgeDamage(
    std::span<PveUkOpeningDamageContribution const> casters, std::span<PveUkForgeDamageTarget const> targets,
    PveUkBoltPolicy policy)
{
    if (casters.size() != 3 || targets.empty() || targets.size() > MaximumPveUkForgeDamageSources)
        return std::nullopt;
    PveUkForgeDamageEstimate result;
    result.Damage.reserve(casters.size());
    std::set<std::uint64_t> seen;
    // UK normal world 105, spawn 125898: first Frostbolts at +7093/+7228 ms, third mage in melee.
    // Allow a second startup window and loss of any one mage's bolts per forge target.
    auto const startup = PveUkOpeningPartyEstimate{}.DamageStartupMs;
    auto const extra = policy == PveUkBoltPolicy::Forge ? startup : 0u;
    for (auto const& caster : casters)
    {
        auto const& input = caster.Input;
        if (!caster.Caster.IsValid() || caster.Caster.Human || !seen.insert(caster.Caster.Guid).second ||
            !caster.LearnedSpell || !input.IsValid() || !input.MaximumMana || input.Availability != Readiness::Ready ||
            !input.SingleCastMana || !input.PendingMana || !input.StartDelayMs || !input.CastOccupancyMs ||
            !*input.CastOccupancyMs || !input.GlobalCooldownMs)
            return std::nullopt;
        PveUkOpeningDamageContribution row;
        row.Caster = caster.Caster;
        row.LearnedSpell = caster.LearnedSpell;
        row.Input = input;
        row.MinimumDamage = std::numeric_limits<std::uint32_t>::max();
        row.IntervalMs = std::max(*input.GlobalCooldownMs, *input.CastOccupancyMs);
        std::uint64_t first = std::uint64_t{startup} + extra + *input.StartDelayMs + *input.CastOccupancyMs;
        if (first > MaximumHorizonMs)
            return std::nullopt;
        row.FirstDamageAtMs = static_cast<std::uint32_t>(first);
        // Any mage may still start early. Reserve that mana even when its damage is not credited.
        row.PlannedCasts = extra ? 1 + (extra - 1) / row.IntervalMs : 0;
        result.Damage.push_back(row);
    }
    for (auto const& target : targets)
    {
        if (!target.Guid || !seen.insert(target.Guid).second || !target.Health)
            return std::nullopt;
        result.EnemyHealth += target.Health;
        for (std::size_t i = 0; i < casters.size(); ++i)
        {
            if (!target.MinimumDamage[i])
                return std::nullopt;
            result.Damage[i].MinimumDamage = std::min(result.Damage[i].MinimumDamage, target.MinimumDamage[i]);
        }
    }

    // Focus one target at a time. Discard excess damage and allow a full new cast interval after each switch.
    for (auto const& target : targets)
    {
        auto completed = [&](PveUkOpeningDamageContribution const& row, std::uint32_t time)
        {
            auto first = result.HorizonMs ? std::max(row.FirstDamageAtMs, result.HorizonMs + row.IntervalMs)
                                          : row.FirstDamageAtMs;
            return time < first ? 0u : 1u + (time - first) / row.IntervalMs;
        };
        auto enough = [&](std::uint32_t time)
        {
            std::uint64_t damage = 0;
            std::uint64_t largest = 0;
            for (std::size_t i = 0; i < casters.size(); ++i)
            {
                auto contribution = std::uint64_t{completed(result.Damage[i], time)} * target.MinimumDamage[i];
                damage += contribution;
                largest = std::max(largest, contribution);
            }
            if (policy == PveUkBoltPolicy::Forge)
                damage -= largest;
            // Same 80 percent nominal landing credit as the entry estimate, with exact integer arithmetic.
            return damage * 4 >= std::uint64_t{target.Health} * 5;
        };
        bool fits = enough(MaximumHorizonMs);
        std::uint32_t low = result.HorizonMs, high = MaximumHorizonMs;
        while (fits && low < high)
        {
            auto middle = low + (high - low) / 2;
            if (enough(middle))
                high = middle;
            else
                low = middle + 1;
        }
        for (auto& row : result.Damage)
        {
            row.PlannedCasts += completed(row, high) + 1;  // Reserve one in-flight cast per target.
            row.PlannedMana = std::uint64_t{row.PlannedCasts} * *row.Input.SingleCastMana;
            auto reserve = (std::uint64_t{row.Input.MaximumMana} * 20 + 99) / 100;
            row.ManaFits = row.PlannedMana + reserve + *row.Input.PendingMana <= row.Input.Mana;
        }
        result.HorizonMs = high;
        if (!fits)
        {
            result.State = Readiness::NotReady;
            return result;
        }
        result.DefeatAtMs.push_back(high);
    }
    result.State = std::all_of(result.Damage.begin(), result.Damage.end(), [](auto const& row) { return row.ManaFits; })
                       ? Readiness::Ready
                       : Readiness::NotReady;
    return result;
}

bool IsPveUkPrinceSource(Creature& source, std::uint32_t phase)
{
    auto* map = source.FindMap();
    auto const* data = source.GetCreatureData();
    auto* script = map ? source.GetInstanceScript() : nullptr;
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || map->GetDifficulty() > DUNGEON_DIFFICULTY_HEROIC ||
        !script || script->GetBossState(0) != NOT_STARTED || !source.IsInWorld() || source.IsDuringRemoveFromWorld() ||
        !source.IsAlive() || !source.GetHealth() || source.GetHealth() != source.GetMaxHealth() ||
        source.GetEntry() != 23953 || source.GetSpawnId() != 126025 || !data || !data->dbData || data->mapid != 574 ||
        data->id != 23953 || !(data->spawnMask & (1u << map->GetDifficulty())) ||
        !(phase & data->phaseMask & source.GetPhaseMask()) || data != sObjectMgr->GetCreatureData(126025) ||
        source.GetScriptName() != "boss_keleseth" || !source.IsAIEnabled || !source.AI() || source.IsInCombat() ||
        source.IsEngaged() || source.IsInEvadeMode() || source.GetVictim() || source.IsControlledByPlayer() ||
        source.GetCharmerOrOwnerGUID() || source.GetVehicle() || source.GetVehicleKit() || source.GetTransport() ||
        source.IsCrowdControlled() || source.HasBreakableByDamageCrowdControlAura() ||
        source.IsNonMeleeSpellCast(false))
        return false;
    auto range = map->GetCreatureBySpawnIdStore().equal_range(126025);
    return range.first != range.second && std::next(range.first) == range.second && range.first->second == &source;
}

namespace
{
std::optional<PveUkForgeDamageEstimate> ObserveFocusDamage(std::span<Creature* const> sources,
                                                           std::span<Player* const> players,
                                                           std::span<PveReadinessSnapshot const> snapshots,
                                                           std::uint32_t phase,
                                                           bool (*eligible)(Creature&, std::uint32_t),
                                                           PveUkBoltPolicy policy = PveUkBoltPolicy::Focus)
{
    if (!phase || sources.empty() || sources.size() > MaximumPveUkForgeDamageSources || players.size() != 5 ||
        snapshots.size() != players.size() || !players.front() || !players.front()->GetGroup())
        return std::nullopt;
    auto* map = players.front()->FindMap();
    if (!map || map->GetId() != 574 || !map->GetInstanceId() || map->GetDifficulty() > 1)
        return std::nullopt;
    std::vector<PveUkForgeDamageTarget> targets;
    std::set<std::uint32_t> spawns;
    for (auto* source : sources)
    {
        if (!source || source->FindMap() != map || !eligible(*source, phase) ||
            !spawns.insert(source->GetSpawnId()).second || source->IsInCombat() || source->IsEngaged())
            return std::nullopt;
        targets.push_back({source->GetGUID().GetRawValue(), source->GetHealth(), {}});
    }
    std::vector<PveUkOpeningDamageContribution> casters;
    std::set<std::uint64_t> actors;
    auto now = MonotonicNow();
    unsigned warriors = 0, healers = 0;
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        auto* player = players[i];
        auto const& snapshot = snapshots[i];
        auto const& ticket = snapshot.Ticket;
        if (!player || player->FindMap() != map || !player->IsInWorld() || player->IsDuringRemoveFromWorld() ||
            player->IsBeingTeleported() || !player->IsAlive() || player->IsInCombat() ||
            player->GetGroup() != players.front()->GetGroup() || !(player->GetPhaseMask() & phase) ||
            !ticket.Actor.IsValid() || ticket.Actor.Human || !actors.insert(ticket.Actor.Guid).second ||
            !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveMageDamagePercentTargetFact::MaximumAge || snapshot.MapId != map->GetId() ||
            snapshot.InstanceId != map->GetInstanceId() || snapshot.Difficulty != map->GetDifficulty() ||
            snapshot.PhaseMask != player->GetPhaseMask() ||
            snapshot.GroupGuid != player->GetGroup()->GetGUID().GetRawValue() || snapshot.Class != player->getClass() ||
            snapshot.Level != player->GetLevel() || snapshot.ActiveSpec != player->GetActiveSpec() ||
            snapshot.Mana != player->GetPower(POWER_MANA) || snapshot.MaximumMana != player->GetMaxPower(POWER_MANA) ||
            !snapshot.Alive || snapshot.InCombat || !snapshot.Authority || !snapshot.ControlAuthority ||
            !snapshot.Authority->load(std::memory_order_acquire) ||
            !snapshot.ControlAuthority->load(std::memory_order_acquire))
            return std::nullopt;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        if (!ai || CapturePveActor(player, ai) != ticket.Actor ||
            ai->GetSupportState().CaptureControlAuthority() != snapshot.ControlAuthority ||
            ai->GetSupportState().CapturePveAuthority() != snapshot.Authority)
            return std::nullopt;
        warriors += snapshot.Class == CLASS_WARRIOR;
        healers += PveUkDirectHealRoot(snapshot.Class) != 0;
        if (snapshot.Class != CLASS_MAGE)
            continue;
        if (casters.size() >= 3 || snapshot.Spells.size() > SupportAbilityDefinitions.size() + 64)
            return std::nullopt;
        PveSpellFact const* bolt = nullptr;
        for (auto const& spell : snapshot.Spells)
            if (spell.RequestedSpell == Frostbolt)
            {
                if (bolt || !IsPveMageDirectSpellFact(spell))
                    return std::nullopt;
                bolt = &spell;
            }
        if (!bolt || !player->HasActiveSpell(bolt->LearnedSpell))
            return std::nullopt;
        auto const* info = sSpellMgr->GetSpellInfo(bolt->LearnedSpell);
        auto input = BuildPveCastWorkInput(snapshot, *bolt);
        if (!info || !info->Effects[DamageEffect].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE) || !input)
            return std::nullopt;
        for (std::size_t j = 0; j < sources.size(); ++j)
        {
            auto& target = *sources[j];
            if (!player->InSamePhase(&target) ||
                ObservePveUkFrostboltTarget(*player, target, *info, snapshot) != Readiness::Ready)
                return std::nullopt;
            auto done = ObserveSupportMageDamageDoneStage(*player, target, *info, DamageEffect);
            if (!done || !done->IsConsistent())
                return std::nullopt;
            auto taken = ObserveSupportMageDamageTakenStage(*player, target, *info, *done);
            if (!taken || !taken->IsConsistent() || taken->Input != *done)
                return std::nullopt;
            targets[j].MinimumDamage[casters.size()] = taken->Minimum;
        }
        casters.push_back({ticket.Actor, bolt->LearnedSpell, *input});
    }
    if (warriors != 1 || healers != 1)
        return std::nullopt;
    return EstimatePveUkForgeDamage(casters, targets, policy);
}
}  // namespace

std::optional<PveUkForgeDamageEstimate> ObservePveUkForgeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase)
{
    return ObserveFocusDamage(sources, players, snapshots, phase, IsPveUkForgeDamageSource, PveUkBoltPolicy::Forge);
}

std::optional<PveUkForgeDamageEstimate> ObservePveUkDrakeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase)
{
    return ObserveFocusDamage(sources, players, snapshots, phase, [](Creature& source, std::uint32_t mask)
                              { return IsPveUkDrakeDamageSource(source, mask); });
}

std::optional<PveUkForgeDamageEstimate> ObservePveUkPrinceDamage(Creature& boss, std::span<Player* const> party,
                                                                 std::span<PveReadinessSnapshot const> snapshots,
                                                                 std::uint32_t phase)
{
    std::array sources{&boss};
    return ObserveFocusDamage(sources, party, snapshots, phase, IsPveUkPrinceSource);
}
std::optional<PveUkForgeDamageEstimate> ObservePveUkGalleryDamage(Creature& ghoul, std::span<Player* const> party,
                                                                  std::span<PveReadinessSnapshot const> snapshots,
                                                                  std::uint32_t phase)
{
    std::array<Creature*, 1> targets{&ghoul};
    return ObserveFocusDamage(
        targets, party, snapshots, phase,
        [](Creature& source, std::uint32_t mask)
        {
            auto* map = source.FindMap();
            auto const* data = source.GetCreatureData();
            if (!IsPveUkGalleryGhoul(source.GetEntry(), source.GetSpawnId()) || !map || map->GetId() != 574 ||
                map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL || !map->GetInstanceId() || !data || !data->dbData ||
                data->mapid != 574 || data->id != 24084 || !(data->spawnMask & 1u) ||
                !(mask & data->phaseMask & source.GetPhaseMask()) ||
                data != sObjectMgr->GetCreatureData(source.GetSpawnId()) || !source.IsInWorld() ||
                source.IsDuringRemoveFromWorld() || source.GetFormation() || !source.IsAlive() || !source.GetHealth() ||
                source.GetHealth() != source.GetMaxHealth() || source.GetVictim() || source.IsInEvadeMode() ||
                source.GetCharmerOrOwnerGUID() || source.IsControlledByPlayer() || source.GetTransport() ||
                source.GetVehicle() || source.GetVehicleKit() || source.GetAIName() != "SmartAI" ||
                !source.IsAIEnabled || !source.AI() || !source.IsStopped() || source.IsCrowdControlled() ||
                source.IsNonMeleeSpellCast(false) || source.HasBreakableByDamageCrowdControlAura() ||
                source.GetExactDist(data->posX, data->posY, data->posZ) > 0.1f)
                return false;
            auto [first, last] = map->GetCreatureBySpawnIdStore().equal_range(source.GetSpawnId());
            return first != last && std::next(first) == last && first->second == &source;
        });
}

bool IsPveUkRoomSource(Creature& source, std::uint32_t phase)
{
    auto* map = source.FindMap();
    auto const* data = source.GetCreatureData();
    auto* group = source.GetFormation();
    if (!IsPveUkFirstFloorGuard(source.GetEntry(), source.GetSpawnId()) || !map || map->GetId() != 574 ||
        !map->GetInstanceId() || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL || !data || !data->dbData ||
        data->mapid != 574 || data->id != source.GetEntry() || !(data->spawnMask & 1u) ||
        !(phase & data->phaseMask & source.GetPhaseMask()) ||
        data != sObjectMgr->GetCreatureData(source.GetSpawnId()) || !source.IsInWorld() ||
        source.IsDuringRemoveFromWorld() || !source.IsAlive() || source.IsInCombat() || !source.GetHealth() ||
        source.GetHealth() != source.GetMaxHealth() || source.IsEngaged() || source.GetVictim() ||
        source.GetVehicle() || source.GetVehicleKit() || source.GetTransport() || source.IsInEvadeMode() ||
        source.GetCharmerOrOwnerGUID() || source.IsControlledByPlayer() || source.GetAIName() != "SmartAI" ||
        !source.AI() || !source.IsAIEnabled || !source.IsStopped() || source.IsCrowdControlled() ||
        source.IsNonMeleeSpellCast(false) || source.HasBreakableByDamageCrowdControlAura() ||
        source.GetExactDist(data->posX, data->posY, data->posZ) > 0.1f || source.HasAura(42740) ||
        source.HasAura(54965))
        return false;
    if (IsPveUkStairGuard(source.GetEntry(), source.GetSpawnId()))
    {
        auto range = map->GetCreatureBySpawnIdStore().equal_range(source.GetSpawnId());
        return !group && range.first != range.second && std::next(range.first) == range.second &&
               range.first->second == &source;
    }
    if (!group || group->GetMembers().empty() || group->GetMembers().size() > 4 ||
        !group->GetMembers().contains(&source))
        return false;
    for (auto const& [unit, info] : group->GetMembers())
        if (!unit || unit->FindMap() != map || info.leaderGUID != 126032 || info.groupAI != 5 ||
            !IsPveUkRoomGuard(unit->GetEntry(), unit->GetSpawnId()) ||
            (group->GetLeader() == unit) != (unit->GetSpawnId() == 126032))
            return false;
    auto range = map->GetCreatureBySpawnIdStore().equal_range(source.GetSpawnId());
    return range.first != range.second && std::next(range.first) == range.second && range.first->second == &source;
}

std::optional<PveUkForgeDamageEstimate> ObservePveUkRoomDamage(std::span<Creature* const> sources,
                                                               std::span<Player* const> players,
                                                               std::span<PveReadinessSnapshot const> snapshots,
                                                               std::uint32_t phase)
{
    return ObserveFocusDamage(sources, players, snapshots, phase, IsPveUkRoomSource);
}
}  // namespace PlayerbotPve

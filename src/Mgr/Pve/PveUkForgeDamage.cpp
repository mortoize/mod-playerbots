/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkForgeDamage.h"

#include <algorithm>
#include <limits>
#include <set>

#include "Creature.h"
#include "Group.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveReadinessRuntime.h"
#include "PveUkDrakeDamage.h"
#include "PveUkForgeAssistance.h"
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
    std::span<PveUkOpeningDamageContribution const> casters, std::span<PveUkForgeDamageTarget const> targets)
{
    if (casters.size() != 3 || targets.empty() || targets.size() > MaximumPveUkForgeDamageSources)
        return std::nullopt;
    PveUkForgeDamageEstimate result;
    result.Damage.reserve(casters.size());
    std::set<std::uint64_t> seen;
    auto const startup = PveUkOpeningPartyEstimate{}.DamageStartupMs;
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
        row.FirstDamageAtMs = startup + *input.StartDelayMs + *input.CastOccupancyMs;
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
            for (std::size_t i = 0; i < casters.size(); ++i)
                damage += std::uint64_t{completed(result.Damage[i], time)} * target.MinimumDamage[i];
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

namespace
{
std::optional<PveUkForgeDamageEstimate> ObserveFocusDamage(std::span<Creature* const> sources,
                                                           std::span<Player* const> players,
                                                           std::span<PveReadinessSnapshot const> snapshots,
                                                           std::uint32_t phase, bool drakeHall)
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
        if (!source || source->FindMap() != map ||
            !(drakeHall ? IsPveUkDrakeDamageSource(*source, phase) : IsPveUkForgeDamageSource(*source, phase)) ||
            !spawns.insert(source->GetSpawnId()).second || source->IsInCombat() || source->IsEngaged())
            return std::nullopt;
        targets.push_back({source->GetGUID().GetRawValue(), source->GetHealth(), {}});
    }
    std::vector<PveUkOpeningDamageContribution> casters;
    std::set<std::uint64_t> actors;
    auto now = MonotonicNow();
    unsigned warriors = 0, priests = 0;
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
        priests += snapshot.Class == CLASS_PRIEST;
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
    if (warriors != 1 || priests != 1)
        return std::nullopt;
    return EstimatePveUkForgeDamage(casters, targets);
}
}  // namespace

std::optional<PveUkForgeDamageEstimate> ObservePveUkForgeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase)
{
    return ObserveFocusDamage(sources, players, snapshots, phase, false);
}

std::optional<PveUkForgeDamageEstimate> ObservePveUkDrakeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase)
{
    return ObserveFocusDamage(sources, players, snapshots, phase, true);
}
}  // namespace PlayerbotPve

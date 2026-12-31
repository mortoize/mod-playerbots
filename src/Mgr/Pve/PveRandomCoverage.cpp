/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <algorithm>
#include <map>
#include <set>

#include "LFG.h"
#include "PveCandidateDiscovery.h"
#include "PveCastWorkInput.h"
#include "PveLfgCategory.h"
#include "PveResourceTargets.h"
#include "PveRunMapStore.h"
#include "PveUkForgeHealing.h"
#include "SharedDefines.h"

namespace PlayerbotPve
{
namespace
{
Readiness RequireBoth(Readiness a, Readiness b)
{
    if (a == Readiness::NotReady || b == Readiness::NotReady)
        return Readiness::NotReady;
    return a == Readiness::Ready && b == Readiness::Ready ? Readiness::Ready : Readiness::Unknown;
}

Readiness ResourceFloor(std::uint32_t current, std::uint32_t maximum, std::uint8_t percent)
{
    if (!maximum)
        return Readiness::Unknown;
    return current <= maximum &&
                   static_cast<std::uint64_t>(current) * 100 >= static_cast<std::uint64_t>(maximum) * percent
               ? Readiness::Ready
               : Readiness::NotReady;
}
}  // namespace

Readiness EvaluatePveRandomPrerequisites(PveReadinessSnapshot const& actor)
{
    auto role = actor.CandidateRole;
    auto cls = actor.Class;
    if ((role == Role::Tank && cls != CLASS_WARRIOR && cls != CLASS_PALADIN && cls != CLASS_DRUID &&
         cls != CLASS_DEATH_KNIGHT) ||
        (role == Role::Healer && cls != CLASS_PALADIN && cls != CLASS_PRIEST && cls != CLASS_SHAMAN &&
         cls != CLASS_DRUID))
        return Readiness::NotReady;
    // Match the owner-map preparation requirements before a group is formed.
    auto state = EvaluatePveRoleEquipmentConstraints(actor, role);
    constexpr std::array required{0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    for (auto index : required)
        if (!actor.Equipment[index].Guid || !actor.Equipment[index].Entry)
            return Readiness::NotReady;
    state = RequireBoth(
        state, ResourceFloor(actor.Health, actor.MaximumHealth,
                             role == Role::Damage ? DefaultDamageHealthPercent : DefaultTankHealerHealthPercent));
    bool manaDamage = role == Role::Damage &&
                      (cls == CLASS_PALADIN || cls == CLASS_HUNTER || cls == CLASS_PRIEST || cls == CLASS_SHAMAN ||
                       cls == CLASS_MAGE || cls == CLASS_WARLOCK || cls == CLASS_DRUID);
    if (role == Role::Healer || manaDamage)
    {
        if (actor.PendingCastMana && *actor.PendingCastMana > actor.Mana)
            return Readiness::NotReady;
        auto freeMana = actor.Mana - actor.PendingCastMana.value_or(0);
        state = RequireBoth(state, ResourceFloor(freeMana, actor.MaximumMana,
                                                 manaDamage ? DefaultManaDamagePercent : DefaultHealerManaPercent));
        if (!actor.PendingCastMana)
            state = RequireBoth(state, Readiness::Unknown);
    }
    return state;
}

namespace
{
std::uint32_t TankTaunt(std::uint8_t cls)
{
    switch (cls)
    {
        case CLASS_WARRIOR:
            return 355;
        case CLASS_PALADIN:
            return 62124;
        case CLASS_DRUID:
            return 6795;
        case CLASS_DEATH_KNIGHT:
            return 56222;
        default:
            return 0;
    }
}

bool IsDirectRoot(PveReadinessSnapshot const& actor, std::uint32_t root, bool uk)
{
    if (actor.CandidateRole == Role::Healer)
        return (actor.Class == CLASS_PRIEST && (root == 2060 || root == 2061)) ||
               (actor.Class == CLASS_PALADIN && (root == 635 || root == 19750)) ||
               (actor.Class == CLASS_SHAMAN && (root == 331 || root == 8004)) ||
               (actor.Class == CLASS_DRUID && root == 5185);
    return actor.CandidateRole == Role::Damage &&
           ((actor.Class == CLASS_MAGE && (root == 116 || (!uk && root == 133))) ||
            (actor.Class == CLASS_SHAMAN && root == 403) || (actor.Class == CLASS_PRIEST && root == 585) ||
            (actor.Class == CLASS_WARLOCK && root == 686) || (actor.Class == CLASS_DRUID && root == 5176));
}

void ObserveRandomWeapon(PveReadinessSnapshot const& actor, PveRandomActionWork& row)
{
    if (actor.CandidateRole == Role::Healer || actor.Combat.Data != Readiness::Ready || !actor.Combat.IsFinite())
        return;
    bool ranged = actor.Class == CLASS_HUNTER;
    auto const& weapon = actor.Combat.Weapons[ranged ? 2 : 0];
    auto const& item = actor.Equipment[ranged ? 17 : 15];
    if (!item.Guid || !item.Entry || !item.TemplateKnown || (item.MaximumDurability && !item.Durability) ||
        !item.NativeUseError || *item.NativeUseError || !weapon.NativeResetIntervalMs ||
        !*weapon.NativeResetIntervalMs || !weapon.NativeDamageParts)
        return;
    auto const& parts = *weapon.NativeDamageParts;
    row.WeaponResetMs = weapon.NativeResetIntervalMs;
    row.WeaponBaseMinimum = std::uint64_t{parts[0].MinimumRoll} + parts[1].MinimumRoll;
}

// Exact learned rank, one spell repeated in isolation. No simultaneous weapon credit, regeneration,
// self-healing bonuses, discounts, projectile arrival or target-specific modifiers.
void ObserveRandomCast(PveReadinessSnapshot const& actor, PveSpellFact const& spell, bool uk, PveRandomActionWork& row)
{
    auto root = spell.RequestedSpell;
    auto index = root == 116 ? 1u : 0u;
    if (!IsDirectRoot(actor, root, uk) || !spell.Effects[index] || !spell.Scaling ||
        spell.Scaling->EffectTypes[index] != spell.Effects[index]->Effect)
        return;
    auto const& effect = *spell.Effects[index];
    auto kind = actor.CandidateRole == Role::Healer ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE;
    if (effect.Effect != kind || effect.Minimum <= 0 || effect.Maximum < effect.Minimum || effect.Aura ||
        effect.TriggerSpell || effect.ComboPoints)
        return;
    auto input = BuildPveCastWorkInput(actor, spell);
    if (!input || input->Availability != Readiness::Ready || !input->SingleCastMana || !*input->SingleCastMana ||
        !input->PendingMana || *input->PendingMana > actor.Mana || !input->CastOccupancyMs ||
        !*input->CastOccupancyMs || !input->GlobalCooldownMs || !input->StartDelayMs)
        return;
    auto first = *input->StartDelayMs + *input->CastOccupancyMs;
    // Paired db_world.smart_scripts entry 23961 rows 2/3 first Ringing Slap at 4500-5000ms in either mode.
    // Count only completed casts strictly before that earliest trigger, never a guaranteed safe interval.
    auto last = uk ? 4499u : first;
    if (first > last)
        return;
    auto interval = std::max(*input->CastOccupancyMs, *input->GlobalCooldownMs);
    auto timed = 1u + (last - first) / interval;
    auto affordable = (actor.Mana - *input->PendingMana) / *input->SingleCastMana;
    auto casts = static_cast<std::uint32_t>(std::min<std::uint64_t>(timed, affordable));
    auto amount = std::uint64_t{casts} * effect.Minimum;
    auto cost = casts * *input->SingleCastMana;
    if (!casts || amount < row.DirectBaseMinimum || (amount == row.DirectBaseMinimum && cost >= row.ManaSpent))
        return;
    row.DirectRoot = root;
    row.Learned = spell.LearnedSpell;
    row.FirstCompletionMs = first;
    row.Casts = casts;
    row.ManaSpent = cost;
    row.DirectBaseMinimum = amount;
}
}  // namespace

namespace
{
// Paired Spell.dbc: warrior Taunt 355 (level 10) and Heroic Throw 57755
// (level 80). KnownRank uses HasActiveSpell. Neither has a replacement rank.
// ObservePrinceThrow and ObserveGalleryThrow require both on the normal route.
// No cooldown, range, threat or future readiness is inferred from knowledge.
Readiness UkTankLoadout(PveReadinessSnapshot const& actor)
{
    if (actor.Class != CLASS_WARRIOR)
        return Readiness::NotReady;
    auto const& query = actor.Ticket.Query;
    bool normal = query.ProfileId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
    if (actor.Level != 80 || !query.IsValid() || query.ProfileVersion != 1 ||
        (!normal && query.ProfileId != lfg::RANDOM_DUNGEON_HEROIC_WOTLK) ||
        actor.Spells.size() > SupportAbilityDefinitions.size() + 64)
        return Readiness::Unknown;
    auto state = Readiness::Ready;
    for (auto root : {355u, 57755u})
    {
        if (!std::binary_search(query.Spells.begin(), query.Spells.end(), root))
            return Readiness::Unknown;
        PveSpellFact const* fact = nullptr;
        for (auto const& spell : actor.Spells)
            if (spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == root)
            {
                if (fact)
                    return Readiness::Unknown;
                fact = &spell;
            }
        if (!fact || ((fact->Knowledge == Readiness::Ready) != bool(fact->LearnedSpell)) ||
            (fact->LearnedSpell && fact->LearnedSpell != root))
            return Readiness::Unknown;
        state = RequireBoth(state, fact->Knowledge);
    }
    // The heroic route has no equivalent pull contract yet. Prefer a measured
    // pair of actions but do not extrapolate a normal-route deficit to heroic.
    return !normal && state == Readiness::NotReady ? Readiness::Unknown : state;
}
}  // namespace

Readiness EvaluatePveRandomUkLoadout(PveReadinessSnapshot const& actor)
{
    if (actor.CandidateRole == Role::Tank)
        return UkTankLoadout(actor);
    if (actor.CandidateRole == Role::Healer)
    {
        auto root = PveUkDirectHealRoot(actor.Class);
        if (!root)
            return Readiness::NotReady;
        if (!actor.Ticket.Query.IsValid() ||
            !std::binary_search(actor.Ticket.Query.Spells.begin(), actor.Ticket.Query.Spells.end(), root))
            return Readiness::Unknown;
        PveSpellFact const* direct = nullptr;
        for (auto const& fact : actor.Spells)
            if (fact.RequestedSpell == root && fact.Family == AbilityFamily::Unknown)
            {
                if (direct)
                    return Readiness::Unknown;
                direct = &fact;
            }
        if (!direct)
            return Readiness::Unknown;
        if (direct->Knowledge != Readiness::Ready || !direct->LearnedSpell)
            return direct->Knowledge == Readiness::NotReady ? Readiness::NotReady : Readiness::Unknown;
        auto work = BuildPveCastWorkInput(actor, *direct);
        if (!work || !work->PendingMana || !work->SingleCastMana || !work->CastOccupancyMs || !*work->CastOccupancyMs)
            return Readiness::Unknown;
        if (*work->PendingMana > work->Mana || *work->SingleCastMana > work->Mana - *work->PendingMana)
            return Readiness::NotReady;
        return work->Availability;
    }
    if (actor.CandidateRole != Role::Damage || actor.Class != CLASS_MAGE)
        return Readiness::NotReady;
    if (actor.CombatStrategyData != Readiness::Ready || !actor.Ticket.Query.IsValid() ||
        !std::binary_search(actor.Ticket.Query.Spells.begin(), actor.Ticket.Query.Spells.end(), 116))
        return Readiness::Unknown;
    if (std::find(actor.CombatStrategies.begin(), actor.CombatStrategies.end(), "frost") ==
        actor.CombatStrategies.end())
        return Readiness::NotReady;
    PveSpellFact const* bolt = nullptr;
    for (auto const& spell : actor.Spells)
        if (spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == 116)
        {
            if (bolt)
                return Readiness::Unknown;
            bolt = &spell;
        }
    if (!bolt || ((bolt->Knowledge == Readiness::Ready) != bool(bolt->LearnedSpell)))
        return Readiness::Unknown;
    if (bolt->Knowledge != Readiness::Ready)
        return bolt->Knowledge;
    auto input = BuildPveCastWorkInput(actor, *bolt);
    if (!input || !input->PendingMana || !input->SingleCastMana)
        return Readiness::Unknown;
    if (*input->PendingMana > actor.Mana || *input->SingleCastMana > actor.Mana - *input->PendingMana)
        return Readiness::NotReady;
    return input->Availability;
}

std::optional<PveUkCastFloor> MeasurePveUkCastFloor(PveReadinessSnapshot const& actor)
{
    auto const& query = actor.Ticket.Query;
    bool heal = actor.CandidateRole == Role::Healer;
    bool bolt = actor.CandidateRole == Role::Damage && actor.Class == CLASS_MAGE;
    if ((!bolt && !heal) || !actor.MaximumMana || actor.Spells.size() > SupportAbilityDefinitions.size() + 64 ||
        query.ProfileVersion != 1 ||
        (query.ProfileId != lfg::RANDOM_DUNGEON_NORMAL_WOTLK && query.ProfileId != lfg::RANDOM_DUNGEON_HEROIC_WOTLK) ||
        EvaluatePveRandomUkLoadout(actor) != Readiness::Ready)
        return std::nullopt;

    // EvaluatePveRandomUkLoadout validated the active root, query and uniqueness.
    auto root = heal ? PveUkDirectHealRoot(actor.Class) : 116u;
    auto it = std::find_if(actor.Spells.begin(), actor.Spells.end(), [&](auto const& spell)
                           { return spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == root; });
    if (it == actor.Spells.end())
        return std::nullopt;

    auto const& spell = *it;
    auto index = heal ? 0u : 1u;
    auto const& effect = spell.Effects[index];
    if (!effect || !spell.Scaling || spell.Scaling->EffectTypes[index] != effect->Effect ||
        effect->Effect != (heal ? SPELL_EFFECT_HEAL : SPELL_EFFECT_SCHOOL_DAMAGE) || effect->Minimum <= 0 ||
        effect->Minimum > effect->Maximum || effect->TriggerSpell || effect->Aura || effect->ComboPoints)
        return std::nullopt;

    auto work = BuildPveCastWorkInput(actor, spell);
    if (!work || work->Availability != Readiness::Ready || !work->PendingMana || *work->PendingMana > work->Mana ||
        !work->SingleCastMana || !work->StartDelayMs || !work->GlobalCooldownMs || !work->CastOccupancyMs ||
        !*work->CastOccupancyMs)
        return std::nullopt;

    // EstimatePveUkOpeningParty and ForecastPveUkForgeHealing both retain ceil(20%).
    // No target scaling, regeneration, proc or future cost stability is assumed.
    return PveUkCastFloor{*work->StartDelayMs + *work->CastOccupancyMs,
                          work->Mana - *work->PendingMana,
                          (std::uint64_t{work->MaximumMana} * 20 + 99) / 100,
                          *work->SingleCastMana,
                          std::max(*work->CastOccupancyMs, *work->GlobalCooldownMs),
                          spell.LearnedSpell,
                          static_cast<std::uint64_t>(effect->Minimum)};
}

std::optional<PveRandomUkFirstCycle> MeasurePveUkFirstCycle(std::array<PveUkCastFloor, 3> const& damage,
                                                            PveUkCastFloor const& heal)
{
    // Match EstimatePveUkOpeningParty's startup, boundary inclusion and extra in-flight cast.
    auto const startup = PveUkOpeningPartyEstimate{}.DamageStartupMs;
    auto valid = [](PveUkCastFloor const& floor)
    {
        return floor.Learned && floor.BaseMinimum && floor.IntervalMs && floor.IntervalMs <= 120000 &&
               floor.FirstCompletionMs && floor.FirstCompletionMs <= 120000;
    };
    if (!valid(heal))
        return std::nullopt;
    PveRandomUkFirstCycle cycle;
    cycle.CompletionMs = heal.FirstCompletionMs;
    cycle.HealManaFits = heal.Fits(1);
    for (auto const& floor : damage)
    {
        if (!valid(floor) || startup + floor.FirstCompletionMs > 120000)
            return std::nullopt;
        cycle.CompletionMs = std::max(cycle.CompletionMs, startup + floor.FirstCompletionMs);
    }
    for (std::size_t i = 0; i < damage.size(); ++i)
    {
        auto const& floor = damage[i];
        cycle.Bolts[i] = 1u + (cycle.CompletionMs - startup - floor.FirstCompletionMs) / floor.IntervalMs;
        cycle.BoltManaFits[i] = floor.Fits(cycle.Bolts[i] + 1);
    }
    return cycle;
}

namespace
{
// Paired Spell.dbc 355 and 57755 use rage. Account for the two costs against
// ONE observed pool. Missing cost evidence is distinct from an empty rage bar.
Readiness UkPairRage(PveReadinessSnapshot const& actor)
{
    std::optional<std::uint32_t> current, maximum;
    std::uint64_t spent = 0;
    for (auto root : {355u, 57755u})
    {
        auto fact = std::find_if(actor.Spells.begin(), actor.Spells.end(), [&](auto const& spell)
                                 { return spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == root; });
        if (fact == actor.Spells.end() || !fact->PowerWithoutDiscounts)
            return Readiness::Unknown;
        auto const& power = *fact->PowerWithoutDiscounts;
        if (!power.IsValid() || power.Type != POWER_RAGE || !power.Maximum || power.ConsumesAll || power.RuneBased ||
            (current && *current != power.Current) || (maximum && *maximum != power.Maximum))
            return Readiness::Unknown;
        current = power.Current;
        maximum = power.Maximum;
        spent += power.CostUpperBound;
    }
    return current && spent <= *current ? Readiness::Ready : Readiness::NotReady;
}

// EstimatePveUkOpeningParty runs all three continuously, retaining one final cast per mage.
// Find the last shared millisecond before any scheduled completion would exceed that budget.
// Without live target stages, Second Wind and incoming damage this is diagnostic only.
PveRandomUkManaWindow MeasureUkManaWindow(std::array<std::optional<PveUkCastFloor>, 3> const& floors,
                                          std::optional<PveUkCastFloor> const& heal)
{
    PveRandomUkManaWindow window;
    auto const startup = PveUkOpeningPartyEstimate{}.DamageStartupMs;
    if (heal)
        window.FirstCycle = MeasurePveUkFirstCycle({*floors[0], *floors[1], *floors[2]}, *heal);
    std::uint64_t horizon = 120000;
    for (auto const& floor : floors)
    {
        if (!floor->Fits(1))
            return window;

        if (!floor->Cost)
            continue;

        auto funded = (floor->Available - floor->Reserve) / floor->Cost - 1;
        auto firstUnfunded = startup + floor->FirstCompletionMs + funded * floor->IntervalMs;
        horizon = std::min(horizon, firstUnfunded - 1);
    }

    window.HorizonMs = static_cast<std::uint32_t>(horizon);
    auto timed = [](PveUkCastFloor const& floor, std::uint32_t delay, std::uint32_t until)
    {
        auto first = delay + floor.FirstCompletionMs;
        return until < first ? 0u : 1u + (until - first) / floor.IntervalMs;
    };
    for (std::size_t i = 0; i < floors.size(); ++i)
    {
        auto const& floor = *floors[i];
        window.TimedBolts[i] = timed(floor, startup, window.HorizonMs);
        window.PreSlapBoltBase += timed(floor, startup, std::min(window.HorizonMs, 4499u)) * floor.BaseMinimum;
        window.CommittedMana[i] = (1u + window.TimedBolts[i]) * floor.Cost;
    }

    // Only the class-specific direct root, no emergency alternatives or target healing assumptions.
    if (heal)
    {
        window.DirectHeals = 0;
        if (heal->Fits(1))
        {
            auto count = timed(*heal, 0, window.HorizonMs);
            if (heal->Cost)
                count = std::min(count, static_cast<std::uint32_t>((heal->Available - heal->Reserve) / heal->Cost));

            window.DirectHeals = count;
        }
    }
    return window;
}
}  // namespace

std::optional<PveRandomPartyWork> MeasurePveRandomParty(PveRandomDungeonSlot const& slot,
                                                        std::span<PveFormationCandidate const> selected,
                                                        Milliseconds now, std::optional<PveRandomUkWork> uk)
{
    if (!now || selected.size() != 5 || !slot.DungeonId || !slot.MapId || !slot.ProfileVersion || slot.Difficulty > 1 ||
        (uk && (slot.MapId != 574 || slot.ProfileVersion != 1 || uk->Mode != slot.Difficulty ||
                uk->GuardTemplate != (uk->Mode ? 30747u : 23961u) || uk->Slap != (uk->Mode ? 59606u : 42780u) ||
                !uk->SlapMaximum || !uk->MinimumHealth || uk->MinimumHealth > uk->MaximumHealth)))
        return std::nullopt;
    PveRandomPartyWork result;
    if (uk)
    {
        result.PackMinimumHealth = 2ull * uk->MinimumHealth;
        result.PackMaximumHealth = 2ull * uk->MaximumHealth;
        result.RawSlapMargin = std::int64_t{selected.front().Actor.Health} - 2ll * uk->SlapMaximum;
    }
    auto category = slot.Difficulty ? lfg::RANDOM_DUNGEON_HEROIC_WOTLK : lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
    std::set<std::uint64_t> seen;
    for (std::size_t i = 0; i < selected.size(); ++i)
    {
        auto const& actor = selected[i].Actor;
        auto const& ticket = actor.Ticket;
        auto role = i == 0 ? Role::Tank : i == 1 ? Role::Healer : Role::Damage;
        if (actor.CandidateRole != role || !ticket.Actor.IsValid() || ticket.Actor.Human ||
            !seen.insert(ticket.Actor.Guid).second || !ticket.Query.IsValid() || ticket.Query.ProfileId != category ||
            ticket.Query.ProfileVersion != 1 || !ticket.Generation || !ticket.Sequence || !ticket.SampledAt ||
            now < ticket.SampledAt || now - ticket.SampledAt > PveReadinessStore::MaximumAge || !actor.Authority ||
            !actor.Authority->load() || !actor.ControlAuthority || !actor.ControlAuthority->load() ||
            !actor.AiControlEpoch || !actor.AiSpatialEpoch || !actor.Alive || actor.Ghost || actor.Paused ||
            actor.ControllerGuid || actor.GroupGuid || actor.InstanceId || actor.NativeBlocked || actor.InCombat ||
            actor.FormationAvailability != Readiness::Ready ||
            actor.Spells.size() > SupportAbilityDefinitions.size() + 64)
            return std::nullopt;
        auto& row = result.Members[i];
        row.Actor = ticket.Actor;
        ObserveRandomWeapon(actor, row);
        auto taunt = role == Role::Tank ? TankTaunt(actor.Class) : 0;
        std::set<std::uint32_t> roots;
        for (auto const& spell : actor.Spells)
        {
            auto root = spell.RequestedSpell;
            if (spell.Family != AbilityFamily::Unknown ||
                !std::binary_search(PveRandomActionRoots.begin(), PveRandomActionRoots.end(), root) ||
                !std::binary_search(ticket.Query.Spells.begin(), ticket.Query.Spells.end(), root))
                continue;
            if (!roots.insert(root).second || ((spell.Knowledge == Readiness::Ready) != bool(spell.LearnedSpell)))
                return std::nullopt;
            if (root == taunt)
            {
                row.Taunt = spell.LearnedSpell;
                row.TauntKnowledge = spell.Knowledge;
                auto power = spell.PowerWithoutDiscounts;
                if (row.Taunt && power && power->IsValid() && !power->ConsumesAll)
                {
                    if (power->Type != 0)
                        row.TauntAffordable = power->IsAffordable();
                    else if (power->Current == actor.Mana && power->Maximum == actor.MaximumMana &&
                             actor.PendingCastMana && *actor.PendingCastMana <= actor.Mana)
                        row.TauntAffordable = actor.Mana - *actor.PendingCastMana >= power->CostUpperBound;
                }
            }
            else if (spell.Knowledge == Readiness::Ready)
                ObserveRandomCast(actor, spell, uk.has_value(), row);
        }
        if (role == Role::Damage)
            result.CasterBaseMinimum += row.DirectBaseMinimum;
        // Current UK v1 map estimator supports a warrior, direct healer and three Frost mages only.
        // Unsupported actors may still have measurable abilities. Never treat those as full coverage.
        if (slot.MapId == 574 && slot.ProfileVersion == 1 && EvaluatePveRandomUkLoadout(actor) == Readiness::NotReady)
            result.Assessment.Capacity[i] = Readiness::NotReady;
    }
    if (slot.MapId == 574 && slot.ProfileVersion == 1)
    {
        auto& opening = result.UkOpening.emplace();
        auto const& tank = selected.front().Actor;
        opening.TankKnowledge = UkTankLoadout(tank);
        if (opening.TankKnowledge == Readiness::Ready)
            opening.PairRage = UkPairRage(tank);
        auto heal = MeasurePveUkCastFloor(selected[1].Actor);
        if (heal)
        {
            opening.FirstHealMs = heal->FirstCompletionMs;
            opening.HealCost = heal->Cost;
        }
        std::array<std::optional<PveUkCastFloor>, 3> floors;
        for (std::size_t i = 0; i < floors.size(); ++i)
        {
            floors[i] = MeasurePveUkCastFloor(selected[i + 2].Actor);
            if (floors[i] && !floors[i]->Fits(1))
                result.Assessment.Capacity[i + 2] = Readiness::NotReady;
        }
        // EstimatePveUkOpeningParty needs positive damage from at least one landing, plus
        // one in-flight cast per mage. Every caster tied for the earliest completion has
        // therefore spent at least two costs. An unmeasured peer may be faster.
        if (std::all_of(floors.begin(), floors.end(), [](auto const& floor) { return floor.has_value(); }))
        {
            result.UkManaWindow = MeasureUkManaWindow(floors, heal);
            if (auto const& cycle = result.UkManaWindow->FirstCycle; cycle)
                opening.CasterMana = cycle->Funded() ? Readiness::Ready : Readiness::NotReady;
            auto first =
                std::min({floors[0]->FirstCompletionMs, floors[1]->FirstCompletionMs, floors[2]->FirstCompletionMs});
            for (std::size_t i = 0; i < floors.size(); ++i)
                if (floors[i]->FirstCompletionMs == first && !floors[i]->Fits(2))
                    result.Assessment.Capacity[i + 2] = Readiness::NotReady;
        }

        // The normal pull contract requires the level-80 throw. Keep heroic and lower
        // levels separate. Never promote Assessment, even with all resources measured.
        if (!slot.Difficulty &&
            std::all_of(selected.begin(), selected.end(), [](auto const& member) { return member.Actor.Level == 80; }))
            opening.NormalResources =
                RequireBoth(opening.TankKnowledge, RequireBoth(opening.PairRage, opening.CasterMana));
    }
    return result;
}

std::optional<PveFormationRequest> AssessPveRandomFormation(PveRandomCategory const& category,
                                                            std::span<PveFormationCandidate> selected,
                                                            std::span<PveRandomLevelWindow const> windows,
                                                            PveRandomAccessProbe const& access, Milliseconds now,
                                                            PveRandomSlotEvaluator evaluate)
{
    if (selected.size() != 5 || !now || !access || category.Slots.size() > 64 ||
        windows.size() != category.Slots.size())
        return std::nullopt;
    auto request = BuildPveRandomFormationRequest(category);
    if (!request || request->Content != Readiness::Ready)
        return std::nullopt;
    auto& plan = *request->Random;
    std::set<std::uint64_t> seen;
    std::array<Readiness, 5> preparation;
    for (std::size_t i = 0; i < selected.size(); ++i)
    {
        auto const& actor = selected[i].Actor;
        auto const& ticket = actor.Ticket;
        if (actor.CandidateRole != request->Roles[i].AssignedRole || !ticket.Actor.IsValid() || ticket.Actor.Human ||
            !seen.insert(ticket.Actor.Guid).second || !ticket.Query.IsValid() ||
            ticket.Query.ProfileId != category.CategoryId || ticket.Query.ProfileVersion != request->ProfileVersion ||
            !ticket.Generation || !ticket.Sequence || !ticket.SampledAt || now < ticket.SampledAt ||
            now - ticket.SampledAt > PveReadinessStore::MaximumAge || !actor.AiControlEpoch || !actor.AiSpatialEpoch ||
            !actor.Authority || !actor.ControlAuthority || !actor.Authority->load(std::memory_order_acquire) ||
            !actor.ControlAuthority->load(std::memory_order_acquire) ||
            actor.FormationAvailability != Readiness::Ready || selected[i].Capacity == Readiness::NotReady)
            return std::nullopt;
        preparation[i] = EvaluatePveRandomPrerequisites(actor);
        plan.Cohort.push_back({ticket, actor.CandidateRole, actor.AiControlEpoch, actor.AiSpatialEpoch,
                               actor.ActiveSpec, actor.Authority, actor.ControlAuthority});
    }

    auto capacity = preparation;
    std::set<std::uint32_t> visited;
    bool commonAccess = false;
    for (std::size_t index = 0; index < windows.size(); ++index)
    {
        auto const& slot = category.Slots[index];
        auto const& window = windows[index];
        if (window.DungeonId != slot.DungeonId || window.Minimum > window.Maximum || window.Maximum > 255)
            return std::nullopt;
        if (!commonAccess && window.Enabled)
            commonAccess = std::all_of(selected.begin(), selected.end(),
                                       [&](auto const& candidate)
                                       {
                                           auto const& applicant = candidate.Applicant;
                                           return applicant && applicant->Actor == candidate.Actor.Ticket.Actor &&
                                                  candidate.Actor.Level >= window.Minimum &&
                                                  candidate.Actor.Level <= window.Maximum &&
                                                  applicant->AverageItemLevel >= window.MinimumItemLevel &&
                                                  access(slot, candidate) == Readiness::Ready;
                                       });

        // A lock on one destination does not remove its profile from the coverage contract.
        auto assessment = evaluate ? evaluate(slot, selected) : PveRandomSlotAssessment{};
        auto state = assessment.Mechanics;
        for (std::size_t i = 0; i < selected.size(); ++i)
        {
            auto member = RequireBoth(preparation[i], assessment.Capacity[i]);
            capacity[i] = RequireBoth(capacity[i], member);
            state = RequireBoth(state, member);
        }
        auto map = std::find_if(plan.Coverage.begin(), plan.Coverage.end(),
                                [&](auto const& value) { return value.MapId == slot.MapId; });
        if (map == plan.Coverage.end())
            return std::nullopt;
        // Several native dungeon IDs may resolve to the same map. None may erase another failure.
        map->Cohort = visited.insert(slot.MapId).second ? state : RequireBoth(map->Cohort, state);
    }
    if (!commonAccess)
        return std::nullopt;
    for (std::size_t i = 0; i < selected.size(); ++i)
        selected[i].Capacity = capacity[i];
    return request;
}

Readiness EvaluatePveRandomCoverage(PveRandomCategory const& category, std::span<PveRandomMapReadiness const> cohort)
{
    constexpr std::size_t maximumSlots = 64;
    if (!((category.CategoryId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK && category.Difficulty == 0) ||
          (category.CategoryId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK && category.Difficulty == 1)) ||
        category.Slots.empty() || category.Slots.size() > maximumSlots || cohort.size() > maximumSlots)
        return Readiness::Unknown;
    std::set<std::uint32_t> slots;
    std::map<std::uint32_t, PveRandomMapReadiness const*> maps;
    for (auto const& plan : cohort)
        if (!plan.MapId || !plan.ProfileVersion || plan.Difficulty != category.Difficulty ||
            !maps.emplace(plan.MapId, &plan).second)
            return Readiness::Unknown;
    bool unknown = false;
    bool blocked = false;
    for (auto const& slot : category.Slots)
    {
        if (!slot.DungeonId || slot.DungeonId > 0x00ffffff || !slot.MapId || slot.Difficulty != category.Difficulty ||
            !slots.insert(slot.DungeonId).second)
            return Readiness::Unknown;
        auto plan = maps.find(slot.MapId);
        if (!slot.ProfileVersion || slot.Content == Readiness::NotReady)
            blocked = true;
        else if (slot.Content != Readiness::Ready)
            unknown = true;
        if (plan == maps.end() || plan->second->ProfileVersion != slot.ProfileVersion)
            unknown = true;
        else if (plan->second->Cohort == Readiness::NotReady)
            blocked = true;
        else if (plan->second->Cohort != Readiness::Ready)
            unknown = true;
    }
    return blocked ? Readiness::NotReady : unknown ? Readiness::Unknown : Readiness::Ready;
}
}  // namespace PlayerbotPve

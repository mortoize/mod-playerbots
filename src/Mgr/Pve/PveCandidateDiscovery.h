/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H
#define PLAYERBOTS_PVE_CANDIDATE_DISCOVERY_H

#include <array>
#include <set>

#include "LFG.h"
#include "PveCombatStrategyConstraints.h"
#include "PveFormationPlanner.h"
#include "PveRoleEquipmentConstraints.h"

namespace PlayerbotPve
{
// Native prerequisites for discovery only. Ready is not a performance assessment.
Readiness EvaluatePveRandomPrerequisites(PveReadinessSnapshot const& actor);

// A profile evaluator runs synchronously on the actual five snapshots, in selector order.
// Missing individual measurements or a missing group mechanics plan cannot approve a slot.
struct PveRandomSlotAssessment
{
    std::array<Readiness, 5> Capacity{Readiness::Unknown, Readiness::Unknown, Readiness::Unknown, Readiness::Unknown,
                                      Readiness::Unknown};
    Readiness Mechanics = Readiness::Unknown;
};

// Selected first-rank roots, sorted for PveReadinessQuery. Other learned ranks come from the owner map.
inline constexpr std::array<std::uint32_t, 18> PveRandomActionRoots{
    116, 133, 331, 355, 403, 585, 635, 686, 2060, 2061, 5176, 5185, 6795, 8004, 19750, 56222, 57755, 62124};

struct PveRandomUkWork
{
    std::uint8_t Mode = 0;
    std::uint32_t GuardTemplate = 0;
    std::uint32_t MinimumHealth = 0;
    std::uint32_t MaximumHealth = 0;
    std::uint32_t Slap = 0;
    std::uint32_t SlapMaximum = 0;
};

struct PveRandomActionWork
{
    PveActorIdentity Actor;
    std::uint32_t Taunt = 0;
    Readiness TauntKnowledge = Readiness::Unknown;
    std::optional<bool> TauntAffordable;
    std::optional<std::uint32_t> WeaponResetMs;
    std::optional<std::uint64_t> WeaponBaseMinimum;
    std::uint32_t DirectRoot = 0;
    std::uint32_t Learned = 0;
    std::uint32_t Casts = 0;
    std::uint32_t FirstCompletionMs = 0;
    std::uint64_t ManaSpent = 0;
    std::uint64_t DirectBaseMinimum = 0;
};

// One direct heal and every mage's first completed Frostbolt, including all intervening
// bolts at the copied cadence and one further cast each. No hits or effective healing implied.
struct PveRandomUkFirstCycle
{
    std::uint32_t CompletionMs = 0;
    std::array<std::uint32_t, 3> Bolts{};
    std::array<bool, 3> BoltManaFits{};
    bool HealManaFits = false;

    bool Funded() const { return HealManaFits && BoltManaFits[0] && BoltManaFits[1] && BoltManaFits[2]; }
};

// Shared mana horizon for the opening model at the copied costs. Timed bolts are not hits.
// Entries correspond to party members 2..4. Each committed amount includes one extra cast.
struct PveRandomUkManaWindow
{
    std::uint32_t HorizonMs = 0;
    std::array<std::uint32_t, 3> TimedBolts{};
    std::array<std::uint64_t, 3> CommittedMana{};
    std::optional<std::uint32_t> DirectHeals;
    std::optional<PveRandomUkFirstCycle> FirstCycle;
    // At most the common mana horizon. The raw per-member isolated work has no startup or reserve.
    std::uint64_t PreSlapBoltBase = 0;
};

// Resource checks only, on the same fresh five tickets. CasterMana covers one direct
// heal and the shared first bolt cycle. The normal warrior pair is a separate cost
// check, without a cooldown, hit, timing, mitigation or target claim.
struct PveRandomUkOpeningInputs
{
    Readiness TankKnowledge = Readiness::Unknown;
    Readiness PairRage = Readiness::Unknown;
    Readiness CasterMana = Readiness::Unknown;
    Readiness NormalResources = Readiness::Unknown;
    std::optional<std::uint32_t> FirstHealMs;
    std::optional<std::uint64_t> HealCost;
};

struct PveRandomPartyWork
{
    std::array<PveRandomActionWork, 5> Members;
    PveRandomSlotAssessment Assessment;
    // Two original Ironhelms. Template maximum HP varies by heroic level. No live spawn or kill inference.
    std::uint64_t PackMinimumHealth = 0;
    std::uint64_t PackMaximumHealth = 0;
    std::int64_t RawSlapMargin = 0;
    std::uint64_t CasterBaseMinimum = 0;
    // Absent if any mage is unmeasured. Zero horizon means the initial extra casts do not fit.
    std::optional<PveRandomUkManaWindow> UkManaWindow;
    std::optional<PveRandomUkOpeningInputs> UkOpening;
};

// Exact current, undiscounted costs for a single UK role action. The selection hint
// cannot promote a candidate or stand in for the map's target and timing evidence.
struct PveUkCastFloor
{
    std::uint32_t FirstCompletionMs = 0;
    std::uint64_t Available = 0;
    std::uint64_t Reserve = 0;
    std::uint64_t Cost = 0;
    std::uint32_t IntervalMs = 0;

    std::uint32_t Learned = 0;
    std::uint64_t BaseMinimum = 0;

    bool Fits(std::uint32_t casts) const
    {
        return Available >= Reserve && (!Cost || casts <= (Available - Reserve) / Cost);
    }
};

std::optional<PveRandomUkFirstCycle> MeasurePveUkFirstCycle(std::array<PveUkCastFloor, 3> const& damage,
                                                            PveUkCastFloor const& heal);
std::optional<PveUkCastFloor> MeasurePveUkCastFloor(PveReadinessSnapshot const& actor);

// Match only the supported opening plan. No capacity or mechanics claim.
Readiness EvaluatePveRandomUkLoadout(PveReadinessSnapshot const& actor);

// One current action per actor, or the pre-Ringing Slap interval with exact UK template evidence.
// No target, hit, healing, movement, threat or complete encounter authority is implied.
std::optional<PveRandomPartyWork> MeasurePveRandomParty(PveRandomDungeonSlot const& slot,
                                                        std::span<PveFormationCandidate const> selected,
                                                        Milliseconds now, std::optional<PveRandomUkWork> uk = {});

// World owner only. Include native creature templates and original spell data where available.
std::optional<PveRandomPartyWork> MeasurePveNativeRandomParty(PveRandomDungeonSlot const& slot,
                                                              std::span<PveFormationCandidate const> selected);

using PveRandomSlotEvaluator = PveRandomSlotAssessment (*)(PveRandomDungeonSlot const&,
                                                           std::span<PveFormationCandidate const>);

// Call on the output of SelectPveRandomLevelCohort. No old coverage is transferred to a new selection.
std::optional<PveFormationRequest> AssessPveRandomFormation(PveRandomCategory const& category,
                                                            std::span<PveFormationCandidate> selected,
                                                            std::span<PveRandomLevelWindow const> windows,
                                                            PveRandomAccessProbe const& access, Milliseconds now,
                                                            PveRandomSlotEvaluator evaluate = nullptr);

inline constexpr Milliseconds PveDiscoveryProfileWindow = 10000;
static_assert(PveDiscoveryProfileWindow <= PveReadinessStore::RequestLifetime);

struct PveDiscoveryBatch
{
    bool Valid = false;
    std::size_t Requested = 0;
    std::size_t Pending = 0;
    std::size_t Unavailable = 0;
    std::vector<PveFormationCandidate> Candidates;
};

// Pointer-free observations for world-filtered random/headless identities. Requests never replace
// another live profile/owner request. This does not claim actors, assess capacity or submit a run.
inline PveDiscoveryBatch DiscoverPveFormationCandidates(PveReadinessStore& store, PveReadinessQuery const& query,
                                                        std::span<PveActorIdentity const> actors, Milliseconds now,
                                                        std::optional<Milliseconds> profileEnd = std::nullopt)
{
    PveDiscoveryBatch result;
    if (!now || !query.IsValid() || actors.size() > 128 ||
        (profileEnd && (*profileEnd <= now || *profileEnd - now > PveDiscoveryProfileWindow)))
        return result;
    std::set<std::uint64_t> unique;
    for (auto const& actor : actors)
        if (!actor.IsValid() || actor.Human || !unique.insert(actor.Guid).second)
            return result;  // Validate the entire input before issuing any request.
    result.Valid = true;
    for (auto const& actor : actors)
    {
        auto generation = store.RequestDiscovery(actor, query, now, profileEnd);
        if (!generation)
        {
            ++result.Unavailable;
            continue;
        }
        ++result.Requested;
        auto observed = store.Read(actor, generation, now);
        if (!observed || observed->FormationAvailability == Readiness::Unknown)
        {
            ++result.Pending;
            continue;
        }
        if (observed->FormationAvailability != Readiness::Ready || !observed->Authority ||
            !observed->ControlAuthority || !observed->ControlAuthority->load(std::memory_order_acquire) ||
            EvaluatePveRoleEquipmentConstraints(*observed, observed->CandidateRole) == Readiness::NotReady)
        {
            ++result.Unavailable;
            continue;
        }
        // Exclude known preparation failures before selecting by GUID. Otherwise a single
        // under-equipped tank can indefinitely hide an eligible second tank.
        if (query.ProfileId == lfg::RANDOM_DUNGEON_NORMAL_WOTLK || query.ProfileId == lfg::RANDOM_DUNGEON_HEROIC_WOTLK)
        {
            auto preparation = EvaluatePveRandomPrerequisites(*observed);
            if (preparation != Readiness::Ready)
            {
                if (preparation == Readiness::NotReady)
                    ++result.Unavailable;
                else
                    ++result.Pending;
                continue;
            }
        }
        auto behavior = EvaluatePveCombatStrategyConstraints(*observed);
        if (behavior == Readiness::Unknown)
        {
            ++result.Pending;
            continue;
        }
        if (behavior != Readiness::Ready)
        {
            ++result.Unavailable;
            continue;
        }
        // A current idle observation is not measured tank/heal/DPS capacity.
        result.Candidates.push_back({std::move(*observed), Readiness::Unknown});
    }
    return result;
}
}  // namespace PlayerbotPve

#endif

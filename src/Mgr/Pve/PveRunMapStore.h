/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_MAP_STORE_H
#define PLAYERBOTS_PVE_RUN_MAP_STORE_H

#include <map>
#include <shared_mutex>

#include "PveDungeonGoals.h"
#include "PveHealingTarget.h"
#include "PveNativeEntrance.h"
#include "PveOpeningPackGoals.h"
#include "PveOrderedPackGoals.h"
#include "PvePullReadiness.h"
#include "PveRunModel.h"
#include "SupportMageDamageTakenStage.h"

class Player;

namespace PlayerbotPve
{
// World-owned instance ownership, independent of living readiness or current map location.
// This is evidence for a recovery planner, never an action/movement/resurrection grant.
struct PveOwnedRunMember
{
    PveActorIdentity Actor;
    Role AssignedRole = Role::Unknown;
    std::uint64_t ControlEpoch = 0;
    PveAuthorityWitness ControlAuthority;
    std::uint8_t Subgroup = 0;
    bool operator==(PveOwnedRunMember const&) const = default;
};

struct PveOwnedRunFrame
{
    PveControlFence Control;
    std::uint64_t DatabaseRevision = 0;
    std::uint64_t Group = 0;
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint32_t Instance = 0;
    std::uint8_t Difficulty = 0;
    Milliseconds PublishedAt = 0;
    Milliseconds LeaseDeadline = 0;
    PveAuthorityWitness RunAuthority;
    PveAuthorityWitness Policy;
    PveAuthorityWitness GroupAuthority;
    std::vector<PveOwnedRunMember> Members;
    PveRunState State = PveRunState::Staging;
    // Exact actors whose native exit observation and corresponding durable ACK have committed.
    std::vector<PveActorIdentity> ReturnedActors;
    bool IsCurrent(Milliseconds now) const;
};

// Independently sampled current native recovery facts. Alive/combat/ghost are observations, not
// permission to release or resurrect. Exterior ghosts need not share the original instance map.
struct PveRunRecoveryFrame
{
    PveOwnedRunFrame Owner;
    std::vector<PveReadinessSnapshot> Members;
    bool IsCurrent(Milliseconds now) const;
};

// Values/atomic fences only: no native pointers, location assertions or authority reconstruction.
class PveRunOwnershipStore
{
public:
    static constexpr std::size_t MaximumFrames = 64;
    static constexpr Milliseconds MaximumAge = 1500;
    static PveRunOwnershipStore& Instance();
    bool Publish(PveOwnedRunFrame frame, Milliseconds now);
    bool PublishRecovery(PveRunRecoveryFrame frame, Milliseconds now);
    std::optional<PveRunRecoveryFrame> ReadRecovery(std::uint64_t group, PveActorIdentity const& actor,
                                                    Milliseconds now) const;
    bool RemoveRecovery(PveControlFence const& owner);
    std::optional<PveOwnedRunFrame> Read(std::uint64_t group, PveActorIdentity const& actor, Milliseconds now) const;
    bool Remove(PveControlFence const& owner);
    void Prune(Milliseconds now);
    std::size_t Size() const;

private:
    mutable std::shared_mutex _mutex;
    std::map<PveId, PveOwnedRunFrame> _frames;
    std::map<PveId, PveRunRecoveryFrame> _recovery;
};
std::shared_ptr<PveRunOwnershipStore> const& SharedPveRunOwnershipStore();

struct PveRunMapMember
{
    Role Role = Role::Damage;
    PveReadinessSnapshot Actor;
};

struct PveStagedRunFrame
{
    PveControlFence Control;
    std::uint64_t DatabaseRevision = 0;
    std::uint64_t Publication = 0;
    std::uint64_t Group = 0;
    std::uint32_t ProfileId = 0;
    std::uint32_t ProfileVersion = 0;
    std::uint32_t Instance = 0;
    std::uint8_t Difficulty = 0;
    std::optional<PveNativeEntrance> Entrance;
    Milliseconds PublishedAt = 0;
    Milliseconds LeaseDeadline = 0;
    PveAuthorityWitness RunAuthority;
    PveAuthorityWitness Policy;
    PveAuthorityWitness GroupAuthority;
    std::vector<PveRunMapMember> Members;
    // Store-owned origin of this unchanged source cohort; publication refresh never ages facts anew.
    Milliseconds SourcePublishedAt = 0;

    // Factual ownership/readiness observation only. No move, spell, pull, ready or clear permission.
    bool IsCurrent(Milliseconds now) const;
};

// A fresh map frame must name exactly the committed raid owner and its roster, independent of order.
bool MatchesPveRaidMapOwner(PveOwnedRunFrame const& owner, PveStagedRunFrame const& frame, Milliseconds now);

// Compare immutable observation sources, allowing only publication/time/sequence refreshes.
// Currentness and native action prerequisites are checked separately by their owners.
bool HasSamePveStagedRunSource(PveStagedRunFrame const& original, PveStagedRunFrame const& current);

struct PveRunMemberReadiness
{
    PveActorIdentity Actor;
    Role AssignedRole = Role::Unknown;
    PveMemberReadinessReport Report;
};

// Values only, for the current ordinary weapon-percent inputs against this assigned tank.
// Current copied native stages; optional unsupported inputs never imply zero mitigation or damage.
struct PveNpcPhysicalTargetStages
{
    std::uint32_t RecipientArmor = 0;
    std::optional<PveNpcArmorDamageStage> Armor;
    std::optional<PveNpcPhysicalCriticalStage> Critical;
    std::optional<PveNpcPhysicalCriticalChance> CriticalChance;
};

struct PveNpcMeleeDoneTargetFact
{
    static constexpr Milliseconds MaximumAge = 500;
    static constexpr std::size_t MaximumFacts = 256;
    std::uint64_t CasterGuid = 0;
    std::uint32_t Spell = 0;
    PveActorIdentity Recipient;
    std::uint32_t RecipientPhaseMask = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    Milliseconds SampledAt = 0;
    PveNpcWeaponPercentStage Weapon;
    std::optional<PveNpcMeleeDoneStage> Done;
    std::optional<PveNpcMeleeTakenStage> Taken;
    PveNpcPhysicalTargetStages Physical;
};

// Current physical mainhand white-swing input/bonus observation on this exact assigned tank.
// Optional unsupported stages remain unknown; no complete incoming workload or action authority.
struct PveNpcBasicMeleeTargetFact
{
    static constexpr Milliseconds MaximumAge = 500;
    static constexpr std::size_t MaximumFacts = 256;
    std::uint64_t CasterGuid = 0;
    PveActorIdentity Recipient;
    std::uint32_t RecipientPhaseMask = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    Milliseconds SampledAt = 0;
    std::optional<PveNpcMeleeTakenStage> Stage;
    PveNpcPhysicalTargetStages Physical;
};

// Materialized read-only native direct-school observations for this exact assigned tank.
// Values do not establish full incoming workload, future mitigation, performance or action authority.
struct PveNpcDirectSpellTargetFact
{
    static constexpr Milliseconds MaximumAge = 500;
    static constexpr std::size_t MaximumFacts = 256;
    std::uint64_t CasterGuid = 0;
    std::uint32_t Spell = 0;
    std::uint8_t Effect = 0;
    PveActorIdentity Recipient;
    std::uint32_t RecipientPhaseMask = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    Milliseconds SampledAt = 0;
    SupportEffectBaseRange Base;
    std::optional<PveNpcDirectSpellDamageStage> Stage;
    PveNpcPhysicalTargetStages Physical;
};

// Current caster-to-opening-NPC partial damage inputs; no final damage/DPS, future state or action grant.
struct PveMageDamagePercentTargetFact
{
    static constexpr Milliseconds MaximumAge = 500;
    static constexpr std::size_t MaximumFacts = 256;
    PveActorIdentity Caster;
    std::uint32_t RequestedSpell = 0;
    std::uint32_t LearnedSpell = 0;
    std::uint32_t CasterPhaseMask = 0;
    std::uint32_t CasterLevel = 0;
    std::uint32_t CasterHealth = 0;
    std::uint32_t CasterMaximumHealth = 0;
    std::uint64_t RecipientGuid = 0;
    std::uint32_t RecipientPhaseMask = 0;
    std::uint32_t RecipientLevel = 0;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    Milliseconds SampledAt = 0;
    // Unavailable/unsupported percent remains unknown; signed native values are observations.
    std::optional<float> Percent;
    // Independent checked raw spell power and per-effect caster Done ranges. Unknown stages stay absent.
    std::optional<std::int32_t> NativePower;
    std::array<std::optional<SupportMageDamageDoneStageRange>, 3> Done;
    std::array<std::optional<SupportMageDamageTakenStage>, 3> Taken;
    std::optional<PveCastWorkInput> CastInput;
    // Restricted original Frostbolt/current native target admission for an initial planning estimate.
    // Unknown never implies that an unobserved rotation or target can be credited.
    Readiness InitialFrostboltTarget = Readiness::Unknown;
};

bool IsPveNpcBasicMeleeTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                            Milliseconds now);

bool IsPveMageDirectSpellFact(PveSpellFact const& spell);

// Conditional current-stat stage work over one explicit window. No extra attacks, future modifier
// changes, scripts, final HP loss, healing, probability or performance/pull authority are inferred.
struct PveUkOpeningNpcDamageWindow
{
    std::uint64_t CasterGuid = 0;
    std::uint32_t MinimumMainhandIntervalMs = 0;
    std::uint32_t MainhandSlots = 0;
    std::uint32_t ReplacementSlots = 0;
    std::uint32_t DirectOpportunities = 0;
    std::uint32_t MainhandStageAmount = 0;
    std::uint32_t ReplacementStageAmount = 0;
    std::uint32_t DirectStageAmount = 0;
    std::uint64_t ConditionalStageDamage = 0;
    std::uint32_t NominalMainhandSlots = 0;
    std::optional<double> NominalCriticalWeightedStageWork;
    bool operator==(PveUkOpeningNpcDamageWindow const&) const = default;
};

struct PveUkOpeningDamageForecast
{
    std::uint32_t HorizonMs = 0;
    Milliseconds SampledAt = 0;
    PveActorIdentity Recipient;
    std::uint32_t RecipientHealth = 0;
    std::uint32_t RecipientMaximumHealth = 0;
    std::uint32_t RecipientArmor = 0;
    std::vector<PveUkOpeningNpcDamageWindow> Sources;
    std::uint64_t ConditionalStageDamage = 0;
    std::optional<double> NominalCriticalWeightedStageWork;
    bool operator==(PveUkOpeningDamageForecast const&) const = default;
};

// Conditional first-window resources for the distinct assigned healer and tank.
// Potential heal is after current absorb, before future overheal/scripts or target changes.
struct PveUkOpeningHealingWindow
{
    PveActorIdentity Caster;
    std::uint32_t RequestedSpell = 0;
    std::uint32_t LearnedSpell = 0;
    std::uint8_t Effect = 0;
    std::uint32_t StartDelayMs = 0;
    std::uint32_t FirstHealAtMs = 0;
    std::uint32_t IntervalMs = 0;
    std::uint32_t TimedCasts = 0;
    std::uint32_t AffordableCasts = 0;
    std::uint64_t ManaPerCast = 0;
    std::uint64_t ReservedMana = 0;
    std::uint64_t PendingMana = 0;
    std::uint64_t ManaSpent = 0;
    std::uint64_t PotentialHealingMinimum = 0;
    std::uint64_t PotentialHealingMaximum = 0;
    std::optional<double> NominalHealthMarginBeforeFirstHeal;
    std::optional<double> NominalHealthMarginAtEnd;
    bool operator==(PveUkOpeningHealingWindow const&) const = default;
};

struct PveUkOpeningSupportForecast
{
    std::uint32_t HorizonMs = 0;
    Milliseconds SampledAt = 0;
    PveActorIdentity Recipient;
    std::uint8_t RemainingManaPercent = 0;
    std::vector<PveUkOpeningHealingWindow> Alternatives;
    std::size_t Selected = 0;
    // These are estimates under the recorded current inputs, not survival or pull authority.
    bool operator==(PveUkOpeningSupportForecast const&) const = default;
};

struct PveUkOpeningDamageContribution
{
    PveActorIdentity Caster;
    std::uint32_t LearnedSpell = 0;
    PveCastWorkInput Input;
    std::uint32_t MinimumDamage = 0;
    std::uint32_t IntervalMs = 0;
    std::uint32_t FirstDamageAtMs = 0;
    std::uint32_t PlannedCasts = 0;
    std::uint64_t PlannedMana = 0;
    bool ManaFits = false;
    bool operator==(PveUkOpeningDamageContribution const&) const = default;
};

// Practical initial estimate for the explicit warrior/direct-healer/three-Frost-mage entry cohort.
// Constants are planning margins, not native outcome probabilities or a survival guarantee.
struct PveUkOpeningPartyEstimate
{
    Milliseconds SampledAt = 0;
    std::uint32_t HorizonMs = 0;
    std::uint64_t EnemyHealth = 0;
    std::uint64_t PotentialEnemyHealing = 0;
    std::uint64_t RequiredDamage = 0;
    std::vector<PveUkOpeningDamageContribution> Damage;
    std::size_t HealingAlternative = 0;
    PveActorIdentity HealingCaster;
    std::uint32_t HealingSpell = 0;
    double DamageLandingFraction = 0.8;
    double HealerUseFraction = 0.75;
    double IncomingFactor = 1.25;
    std::uint32_t DamageStartupMs = 3000;
    std::uint32_t ApproachAllowanceMs = 5000;
    std::uint64_t TankHealthReserve = 0;
    double HealthMarginBeforeFirstHeal = 0;
    double HealthMarginAtEnd = 0;
    bool AuraWindowStable = false;
    Readiness State = Readiness::Unknown;
    bool operator==(PveUkOpeningPartyEstimate const&) const = default;
};

// Current, owner-map Frostbolt damage stages only. No credit for hit, crit, resistance or projectile arrival.
struct PveOnyxiaBoltFact
{
    PveActorIdentity Caster;
    std::uint32_t Learned = 0;
    std::uint64_t Target = 0;
    PveCastWorkInput Input;
    SupportMageDamageTakenStage Taken;
    Milliseconds SampledAt = 0;
};

struct PveOnyxiaTargetSample
{
    PveOwnedRunFrame Owner;
    std::uint64_t Boss = 0;
    std::uint32_t Spawn = 0;
    std::uint32_t Template = 0;
    std::uint32_t Health = 0;
    std::uint32_t MaximumHealth = 0;
    std::uint32_t Phase = 0;
    Milliseconds SampledAt = 0;
    std::vector<PveOnyxiaBoltFact> Bolts;
};

struct PveOnyxiaTargetWindow
{
    PveActorIdentity Caster;
    std::uint64_t Recipient = 0;
    std::uint32_t Learned = 0;
    std::uint32_t FirstCompletionMs = 0;
    std::uint32_t Casts = 0;
    std::uint64_t ManaSpent = 0;
    std::uint64_t PotentialMinimum = 0;
    std::optional<std::uint32_t> FirstHealthGainIfUnchanged;
    bool operator==(PveOnyxiaTargetWindow const&) const = default;
};

struct PveOnyxiaTargetMetrics
{
    std::uint64_t Boss = 0;
    std::uint32_t BossHealth = 0;
    std::uint64_t ConditionalFrostboltMinimum = 0;
    std::vector<PveOnyxiaTargetWindow> Frostbolts;
    // Alternatives, one per healer/tank pair. Never sum a healer's resources against both tanks.
    std::vector<PveOnyxiaTargetWindow> Healing;
    bool operator==(PveOnyxiaTargetMetrics const&) const = default;
};

struct PveUkAuraWindow
{
    std::uint32_t Spell = 0;
    std::uint64_t Actor = 0;
    std::optional<std::uint32_t> LifetimeMs;
};

enum class PveUkAuraScope
{
    Party,
    NormalForgeOrFirstDrakePair
};

PveUkAuraWindow ObservePveUkAuraWindow(std::span<Player* const> players, PveUkAuraScope scope);

struct PveRunMapReadiness
{
    PveControlFence Control;
    std::uint64_t Publication = 0;
    Milliseconds SampledAt = 0;
    Readiness State = Readiness::Unknown;
    // Physical party cohesion is distinct from a profile's safe muster/route/hazard predicate.
    Readiness Cohesion = Readiness::Unknown;
    PveDungeonGoalDecision Encounter;
    PveDungeonGoalDecision OrderedPacks;
    std::vector<PveNativeAnchorObservation> OrderedPackAnchors;
    std::vector<PveNativeRespawnObservation> OrderedPackRespawns;
    std::vector<PveNativeAnchorObservation> Anchors;
    std::vector<PveRunMemberReadiness> Members;
    PveDungeonGoalDecision OpeningPack;
    // Retain the complete native source, including domain, freshness and actual engaged identities.
    std::optional<PveOpeningPackSnapshot> OpeningPackSource;
    // Optional bounded, current simple-heal stage facts for actual assigned healer/tank pairs.
    // Absent means unavailable/unsupported; these facts never establish full HPS or pull readiness.
    std::optional<std::vector<PveHealingTargetFact>> HealingTargets;
    // Partial current NPC done-damage observations; no incoming workload or capacity/action grant.
    std::optional<std::vector<PveNpcMeleeDoneTargetFact>> NpcMeleeDoneTargets;
    std::optional<std::vector<PveNpcDirectSpellTargetFact>> NpcDirectSpellTargets;
    std::optional<std::vector<PveNpcBasicMeleeTargetFact>> NpcBasicMeleeTargets;
    std::optional<std::vector<PveMageDamagePercentTargetFact>> MageDamagePercentTargets;
    std::optional<PveUkOpeningDamageForecast> OpeningDamageForecast;
    std::optional<PveUkOpeningSupportForecast> OpeningSupportForecast;
    // Minimum remaining lifetime of current applied auras across this exact sampled party.
    // UINT32_MAX means no finite aura. Unknown or expired-without-cleanup state stays absent.
    // Diagnostic only. Zero means no finite limiting aura was observed.
    std::uint32_t LimitingAuraSpell = 0;
    std::uint64_t LimitingAuraActor = 0;
    std::optional<std::uint32_t> PartyAuraLifetimeMs;
    std::optional<PveUkOpeningPartyEstimate> OpeningPartyEstimate;
    Readiness OpeningActorControl = Readiness::Unknown;
    std::optional<PveOnyxiaTargetSample> OnyxiaTargets;
    std::optional<PveOnyxiaTargetMetrics> OnyxiaMetrics;
    PveUkAuraWindow NormalForgeOrFirstDrakeWindow;
};

std::optional<PveOnyxiaTargetMetrics> MeasurePveOnyxiaTargets(PveRunMapReadiness const& report,
                                                              PveStagedRunFrame const& frame, Milliseconds now);

// Factual validation only, shared by map publication and an opening-pull planner. No native action grant.
bool IsPveOpeningPackReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame, Milliseconds now);
// Exact untouched native UK entry stage only; independent from safe position, schedule and capacity.
// A positive stage fact does not promote the entire content profile or authorize a pull.
Readiness EvaluatePveUkOpeningEncounterGate(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                            Milliseconds now);
bool IsPveNpcMeleeDoneTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                           Milliseconds now);

bool IsPveNpcDirectSpellTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                             Milliseconds now);

bool IsPveMageDamagePercentTargetsReportCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                                Milliseconds now);

std::optional<PveUkOpeningDamageForecast> ForecastPveUkOpeningDamage(PveRunMapReadiness const& report,
                                                                     PveStagedRunFrame const& frame, Milliseconds now,
                                                                     std::uint32_t horizonMs = 5000);
bool IsPveUkOpeningDamageForecastCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                         Milliseconds now);

std::optional<PveUkOpeningSupportForecast> ForecastPveUkOpeningSupport(PveRunMapReadiness const& report,
                                                                       PveStagedRunFrame const& frame, Milliseconds now,
                                                                       std::uint8_t remainingManaPercent = 20);
bool IsPveUkOpeningSupportForecastCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                          Milliseconds now);

std::optional<PveUkOpeningPartyEstimate> EstimatePveUkOpeningParty(PveRunMapReadiness const& report,
                                                                   PveStagedRunFrame const& frame, Milliseconds now);
bool IsPveUkOpeningPartyEstimateCurrent(PveRunMapReadiness const& report, PveStagedRunFrame const& frame,
                                        Milliseconds now);

// World publishes committed-stage values after native reconciliation; map readers copy only values
// and atomic witnesses. Never retain a Group/Player/Map pointer in this store. An entry does not
// authorize an action; the map planner must separately establish its current native prerequisites.
class PveRunMapStore
{
public:
    static constexpr std::size_t MaximumFrames = 64;
    static constexpr Milliseconds MaximumAge = 1500;
    static PveRunMapStore& Instance();
    bool Publish(PveStagedRunFrame frame, Milliseconds now);
    std::optional<PveStagedRunFrame> Read(std::uint64_t group, std::uint32_t map, std::uint32_t instance,
                                          Milliseconds now) const;
    std::vector<PveStagedRunFrame> ReadMap(std::uint32_t map, std::uint32_t instance, Milliseconds now) const;
    bool PublishReadiness(PveRunMapReadiness report, Milliseconds now);
    std::optional<PveRunMapReadiness> ReadReadiness(PveControlFence const& owner, Milliseconds now) const;
    bool Remove(PveControlFence const& owner);
    void Prune(Milliseconds now);
    std::size_t Size() const;

private:
    mutable std::shared_mutex _mutex;
    std::map<PveId, PveStagedRunFrame> _frames;
    std::map<PveId, PveRunMapReadiness> _readiness;
    std::uint64_t _publication = 0;
};
std::shared_ptr<PveRunMapStore> const& SharedPveRunMapStore();
}  // namespace PlayerbotPve

#endif

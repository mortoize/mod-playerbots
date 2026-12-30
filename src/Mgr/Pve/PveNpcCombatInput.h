/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_NPC_COMBAT_INPUT_H
#define PLAYERBOTS_PVE_NPC_COMBAT_INPUT_H

#include <array>
#include <vector>

#include "SupportAttackInterval.h"
#include "SupportEffectBaseRange.h"

class Creature;
class Player;

namespace PlayerbotPve
{
// Explicit current absence or source-qualified original UK Second Wind potential.
// An absent optional is unknown. A known absent passive has no period or healing credit.
struct PveNpcSecondWindStage
{
    bool Present = false;
    std::uint32_t MinimumPeriodMs = 0;
    std::uint32_t MaximumHealPerTick = 0;
    bool IsConsistent(std::uint32_t maximumHealth) const;
    bool operator==(PveNpcSecondWindStage const&) const = default;
};

std::optional<PveNpcSecondWindStage> PreviewPveUkSecondWindStage(std::uint32_t maximumHealth, bool present);
std::optional<PveNpcSecondWindStage> ObservePveUkGuardSecondWindStage(Creature const& guard);

// Current physical mainhand integer weapon stage, before done/taken bonuses, hit/crit and target mitigation.
struct PveNpcWeaponStageRange
{
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool operator==(PveNpcWeaponStageRange const&) const = default;
};

// Compatibility name for existing percent and white-swing stage consumers.
using PveNpcWeaponPercentStage = PveNpcWeaponStageRange;

// Current native mainhand calculation with and without TOTAL_PCT, each after native disarm/clamp/swap.
// BeforeTotalPercent is not an invertible baseline or a future modifier/lifetime projection.
// No RNG, timer reset, target bonus, attack/cast permission or capacity is produced.
struct PveNpcMainhandWeaponInput
{
    std::array<float, 2> BeforeTotalPercent{};
    std::array<float, 2> Current{};
    float TotalPercentMultiplier = 0.0f;
    SupportAttackInterval Interval;
    bool Disarmed = false;
};

// Stored fields are the ordinary white-swing source; recalculation may differ after native haste removal.
// Both stages are current observations, not an inverse modifier baseline or a future projection.
struct PveNpcMainhandWeaponObservation
{
    PveNpcMainhandWeaponInput Calculated;
    std::array<float, 2> Stored{};
};

std::optional<PveNpcMainhandWeaponObservation> ObservePveNpcMainhandWeaponObservation(Creature& caster);
// Strict legacy input remains unavailable when stored and recalculated fields differ.
std::optional<PveNpcMainhandWeaponInput> ObservePveNpcMainhandWeaponInput(Creature& caster);

// Native clamp/swap, inclusive integer weapon roll support and ordered float/truncation steps.
// No normalized/offhand/fixed/family-specific weapon path or final damage claim.
std::optional<PveNpcWeaponPercentStage> PreviewPveNpcWeaponPercentStage(float minimum, float maximum,
                                                                        SupportEffectBaseRange const& percent);

// Physical mainhand zero fixed-bonus path, including native final float/truncation steps.
// This does not substitute a fictitious percent effect for SPELL_EFFECT_WEAPON_DAMAGE.
std::optional<PveNpcWeaponStageRange> PreviewPveNpcZeroBonusWeaponStage(float minimum, float maximum);

// Current NPC melee done-damage stage for an explicit raw weapon range and recipient.
// No target taken bonuses, hit/crit, armor/absorb, final health or future throughput claim.
struct PveNpcMeleeDoneStage
{
    PveNpcWeaponPercentStage Input;
    std::int32_t FlatBenefit = 0;
    float Multiplier = 1.0f;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool IsConsistent() const;
    bool operator==(PveNpcMeleeDoneStage const&) const = default;
};

std::optional<PveNpcMeleeDoneStage> PreviewPveNpcMeleeDoneStage(PveNpcWeaponPercentStage input,
                                                                std::int32_t flatBenefit, float multiplier);
// Current unowned creature and same-map living player. Unsupported class-script modifiers stay unknown.
std::optional<PveNpcMeleeDoneStage> ObservePveNpcMeleeDoneStage(Creature const& caster, Player const& recipient,
                                                                SpellInfo const& info, PveNpcWeaponPercentStage input);

// Current recipient Taken stage, still before hit/crit, armor/resistance/absorb and final health.
struct PveNpcMeleeTakenStage
{
    PveNpcMeleeDoneStage Input;
    std::int32_t FlatBenefit = 0;
    float Multiplier = 1.0f;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool IsConsistent() const;
    bool operator==(PveNpcMeleeTakenStage const&) const = default;
};

std::optional<PveNpcMeleeTakenStage> PreviewPveNpcMeleeTakenStage(PveNpcMeleeDoneStage input, std::int32_t flatBenefit,
                                                                  float multiplier);
std::optional<PveNpcMeleeTakenStage> ObservePveNpcMeleeTakenStage(Creature const& caster, Player const& recipient,
                                                                  SpellInfo const& info, PveNpcMeleeDoneStage input);

// Native non-magic chain launch stage: all-AoE, NPC-only AoE, then chain factor1 float conversions.
// This stage is after Done/Taken and before target armor/critical/absorb.
struct PveNpcMeleeChainStage
{
    PveNpcWeaponStageRange Input;
    float AllAoeMultiplier = 1.0f;
    float NpcAoeMultiplier = 1.0f;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool IsConsistent() const;
    bool operator==(PveNpcMeleeChainStage const&) const = default;
};

std::optional<PveNpcMeleeChainStage> PreviewPveNpcMeleeChainStage(PveNpcWeaponStageRange input, float allAoeMultiplier,
                                                                  float npcAoeMultiplier);
// Original42724 Generic physical two-target chain with damage multiplier1; recaptures current Taken.
std::optional<PveNpcMeleeChainStage> ObservePveUkWeaponsmithCleaveStage(Creature const& caster, Player const& recipient,
                                                                        PveNpcMeleeTakenStage input);

// Direct current physical white-swing integer roll support, without spell-percent arithmetic.
std::optional<PveNpcWeaponPercentStage> PreviewPveNpcBasicMeleeWeaponRange(float minimum, float maximum);

// Physical mainhand white-swing Done/Taken on the current living recipient, with no spell identity.
// Direct native weapon roll bounds; spell-only caster/mechanic/ignore flags do not apply.
// No attack/RNG, scripts, hit/crit, armor/block/absorb, final HP, future state or throughput claim.
std::optional<PveNpcMeleeTakenStage> ObservePveNpcBasicMeleeDamageStage(Creature const& caster,
                                                                        Player const& recipient);

// Current simple physical NPC armor baseline, between Taken and conditional critical arithmetic.
// A known native bypass is distinct from an unavailable stage; no future mitigation or effect authority.
struct PveNpcArmorDamageStage
{
    PveNpcWeaponPercentStage Input;
    std::uint32_t AttackerLevel = 0;
    std::uint32_t Armor = 0;
    bool ArmorApplied = false;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool IsConsistent() const;
    bool operator==(PveNpcArmorDamageStage const&) const = default;
};

std::optional<PveNpcArmorDamageStage> PreviewPveNpcArmorDamageStage(PveNpcWeaponPercentStage input,
                                                                    std::uint32_t attackerLevel, std::uint32_t armor,
                                                                    bool armorApplied);
std::optional<PveNpcArmorDamageStage> ObservePveNpcArmorDamageStage(Creature const& caster, Player const& recipient,
                                                                    PveNpcWeaponPercentStage input,
                                                                    SpellInfo const* info = nullptr);

enum class PveNpcPhysicalCriticalPath : std::uint8_t
{
    BasicMelee,
    MeleeSpell
};

// Conditional critical arithmetic for an explicit post-armor per-hit input.
// No armor eligibility, hit/crit chance, scripts, block/resilience/absorb, final HP or future throughput claim.
struct PveNpcPhysicalCriticalStage
{
    static constexpr std::size_t MaximumNegativeRangeSamples = 256;
    PveNpcPhysicalCriticalPath Path = PveNpcPhysicalCriticalPath::BasicMelee;
    PveNpcWeaponPercentStage Input;
    float ModifierPercent = 0.0f;
    std::uint32_t Minimum = 0;
    std::uint32_t Maximum = 0;

    bool IsConsistent() const;
    bool operator==(PveNpcPhysicalCriticalStage const&) const = default;
};

std::optional<PveNpcPhysicalCriticalStage> PreviewPveNpcPhysicalCriticalStage(PveNpcPhysicalCriticalPath path,
                                                                              PveNpcWeaponPercentStage postArmor,
                                                                              float modifierPercent);
// Null spell follows white-swing multiplier arithmetic; physical melee spells use sums (Trap excluded).
// Unsafe unsigned negative-percent white-swing conversion remains unknown.
std::optional<PveNpcPhysicalCriticalStage> ObservePveNpcPhysicalCriticalStage(Creature const& caster,
                                                                              Player const& recipient,
                                                                              PveNpcWeaponPercentStage postArmor,
                                                                              SpellInfo const* info = nullptr);

// Current native critical-chance upper input, separate from a conditional critical damage amount.
// White one-roll avoidance can only reduce this chance; sitting/sleeping overrides non-miss white outcomes.
// No hit probability, full outcome table, scripts, future state or action authority is established.
struct PveNpcPhysicalCriticalChance
{
    PveNpcPhysicalCriticalPath Path = PveNpcPhysicalCriticalPath::BasicMelee;
    float NativeRawPercent = 0.0f;
    float UpperPercent = 0.0f;
    bool RecipientSittingOrSleeping = false;
    bool WhiteCriticalDisabled = false;
    bool CrushingPossible = false;
    bool IsConsistent() const;
    bool operator==(PveNpcPhysicalCriticalChance const&) const = default;
};

std::optional<PveNpcPhysicalCriticalChance> PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath path,
                                                                                float nativeRawPercent,
                                                                                bool recipientSittingOrSleeping,
                                                                                bool whiteCriticalDisabled,
                                                                                bool crushingPossible);
std::optional<PveNpcPhysicalCriticalChance> ObservePveNpcPhysicalCriticalChance(Creature const& caster,
                                                                                Player const& recipient,
                                                                                SpellInfo const* info = nullptr);

struct PveNpcSpellInput
{
    std::uint32_t Spell = 0;
    std::uint32_t SchoolMask = 0;
    std::uint32_t DamageClass = 0;
    std::array<std::optional<SupportEffectBaseRange>, 3> Effects;
    // Unavailable for unsupported weapon paths; raw spell inputs remain independent.
    std::optional<PveNpcWeaponPercentStage> WeaponPercentStage;
    // Separately qualified original22427 zero fixed-bonus plus stun shape; not a percent path.
    std::optional<PveNpcWeaponStageRange> ZeroBonusWeaponStage;
    // Exact current native physical-melee spell eligibility; absent is unsupported.
    std::optional<bool> ArmorApplies;
};

// Current unowned native creature, without player modifiers or required creature-level scaling.
// Raw effect amounts precede weapon/spell bonuses, scripts, mitigation, crits and final target effects.
std::optional<PveNpcSpellInput> ObservePveNpcSpellInput(Creature const& caster, SpellInfo const& info);

// Current direct school-damage bonus stages for an unowned generic NPC and one current player.
// No flat done/taken spell-power or AP-coefficient path, scripts, hit/crit, armor, absorb or final HP.
// Read-only native bonus functions are entered only after bounded numeric/source preflight.
struct PveNpcDirectSpellDamageStage
{
    std::uint32_t Spell = 0;
    std::uint8_t Effect = 0;
    SupportEffectBaseRange Base;
    std::array<std::uint32_t, 2> Done{};
    std::array<std::uint32_t, 2> Taken{};

    bool operator==(PveNpcDirectSpellDamageStage const&) const = default;
};

std::optional<PveNpcDirectSpellDamageStage> ObservePveNpcDirectSpellDamageStage(Creature& caster, Player& recipient,
                                                                                SpellInfo const& info,
                                                                                std::uint8_t effect);

// Separate current fire-spell bonus domain; never substitutes a physical armor/crit stage.
// This is not a proc source/count, cast permission, hit/crit/resist/absorb/future-lifetime or capacity proof.
struct PveNpcFireSpellDamageStage
{
    PveNpcDirectSpellDamageStage Bonus;
    bool operator==(PveNpcFireSpellDamageStage const&) const = default;
};

std::optional<PveNpcFireSpellDamageStage> ObservePveNpcFireSpellDamageStage(Creature& caster, Player& recipient,
                                                                            SpellInfo const& info, std::uint8_t effect);

// Copied current single-effect, permanent, uncharged, self-cast proc aura and merged native rule.
// Configured trigger only: no event eligibility, live cooldown, future opportunity/count, cast permission,
// durable aura identity, complete source coverage or capacity proof. An unavailable source is not known absence.
struct PveNpcSimpleProcAuraInput
{
    std::uint64_t Caster = 0;
    std::uint32_t AuraSpell = 0;
    std::uint32_t ConfiguredTriggerSpell = 0;
    std::uint32_t SchoolMask = 0;
    std::uint32_t SpellFamilyName = 0;
    std::array<std::uint32_t, 3> SpellFamilyMask{};
    std::uint32_t ProcFlags = 0;
    std::uint32_t SpellTypeMask = 0;
    std::uint32_t SpellPhaseMask = 0;
    std::uint32_t HitMask = 0;
    std::uint32_t AttributesMask = 0;
    std::uint32_t DisableEffectsMask = 0;
    float Chance = 0.0f;
    float ProcsPerMinute = 0.0f;
    std::uint32_t ConfiguredCooldownMs = 0;
    bool CanProcFromTriggered = false;

    bool operator==(PveNpcSimpleProcAuraInput const&) const = default;
};

std::optional<PveNpcSimpleProcAuraInput> ObservePveNpcSimpleProcAuraInput(Creature const& caster,
                                                                          std::uint32_t auraSpell);

struct PveNpcScheduledCast
{
    std::uint32_t Event = 0;
    PveNpcSpellInput Input;
    std::uint32_t InitialMinimumMs = 0;
    std::uint32_t InitialMaximumMs = 0;
    std::uint32_t RepeatMinimumMs = 0;
    std::uint32_t RepeatMaximumMs = 0;
    std::uint32_t RemainingMs = 0;
    std::uint32_t ChancePercent = 0;
    std::uint32_t CastFlags = 0;
    bool OneShot = false;
    bool AlreadyProcessed = false;
};

// Current base SmartAI event metadata for one native UK Metalworker, not complete NPC workload,
// condition/phase execution, future Enrage damage/haste, cast permission or encounter readiness.
struct PveNpcHealthSelfCastInput
{
    std::uint32_t Event = 0;
    PveNpcSpellInput Input;
    std::uint32_t MinimumHealthPercent = 0;
    std::uint32_t MaximumHealthPercent = 0;
    std::uint32_t ChancePercent = 0;
    std::uint32_t CastFlags = 0;
    std::uint32_t LinkEvent = 0;
    bool AlreadyProcessed = false;
};

struct PveUkMetalworkerCombatEvents
{
    PveNpcScheduledCast Sunder;
    PveNpcHealthSelfCastInput Enrage;
    std::uint32_t EnrageTalkEvent = 0;
};

std::optional<PveUkMetalworkerCombatEvents> ObservePveUkMetalworkerCombatEvents(Creature& caster, std::uint32_t phase);

// Current original Weaponsmith3victim casts plus its neutral on-aggro Talk, not complete encounter coverage.
struct PveUkWeaponsmithCombatEvents
{
    // Cleave, Concussion Blow, Disarm.
    std::array<PveNpcScheduledCast, 3> Casts;
    std::uint32_t AggroTalkEvent = 0;
    std::uint32_t AggroTalkChancePercent = 0;
};

std::optional<PveUkWeaponsmithCombatEvents> ObservePveUkWeaponsmithCombatEvents(Creature& caster, std::uint32_t phase);

// Only current UPDATE_IC/victim/cast events without links or script phases, at most128 native rows.
// Empty means the current native SmartAI has no events; unavailable means unsupported/missing input.
std::optional<std::vector<PveNpcScheduledCast>> ObservePveNpcScheduledCasts(Creature& caster, std::uint32_t phase);
// Fixed-snapshot inclusive upper bound for action opportunities over at most120s of continuous engagement.
// Native tick order, conditions, chance, cast failures and resets prevent an exact cast-time/damage claim.
std::optional<std::uint32_t> CountPveNpcScheduledCastOpportunities(PveNpcScheduledCast const& cast,
                                                                   std::uint32_t horizonMs);
}  // namespace PlayerbotPve

#endif

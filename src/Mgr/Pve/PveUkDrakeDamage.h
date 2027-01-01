/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_UK_DRAKE_DAMAGE_H
#define PLAYERBOTS_PVE_UK_DRAKE_DAMAGE_H

#include <algorithm>
#include <cmath>

#include "PveGroundPath.h"
#include "PveUkFirstFloor.h"
#include "PveUkForgeDamage.h"
#include "PveUkForgeHealing.h"

namespace PlayerbotPve
{
// Paired utgarde_keep.cpp Reset / UpdateAI. Earliest event times, including the
// horizon endpoint. Spell blocking, movement and missed attacks can reduce counts.
struct PveUkDrakeEvents
{
    std::uint32_t Rends = 0;
    std::uint32_t RendTicks = 0;
    std::uint32_t Breaths = 0;
    std::uint32_t Knocks = 0;
    std::uint32_t Throws = 0;
    std::uint32_t Strikes = 0;
    std::uint32_t PhysicalDebuffMs = 0;
};

inline std::optional<PveUkDrakeEvents> CountPveUkDrakeEvents(std::uint32_t entry, std::uint32_t horizon)
{
    if (!horizon || horizon > 120000 || (entry != 24083 && entry != 24082))
        return std::nullopt;
    auto count = [horizon](unsigned first, unsigned interval)
    { return horizon < first ? 0u : 1u + (horizon - first) / interval; };
    PveUkDrakeEvents result;
    if (entry == 24083)
    {
        result.Breaths = count(5500, 11000);
        result.Knocks = count(3500, 7000);
        result.Rends = count(2000, 15000);
        for (unsigned i = 0; i < result.Rends; ++i)
            result.RendTicks += std::min(5u, (horizon - 2000 - i * 15000) / 3000);
    }
    else
    {
        // db_world smart_scripts 24082 events 2,4,17. Independent opportunity
        // envelopes: the opener plus 8-25y throws cannot all coincide with melee.
        result.Throws = 1 + count(0, 2300);
        result.Strikes = count(2000, 8000);
        for (unsigned i = 0; i < result.Strikes; ++i)
            result.PhysicalDebuffMs += std::min(5000u, horizon - 2000 - i * 8000);
    }
    return result;
}

struct PveUkDrakeStage
{
    PveNativeSpawnAnchor Source;
    std::uint64_t Guid = 0;
    std::uint32_t HorizonMs = 0;
    PveUkDrakeEvents Events;
    std::uint32_t ResetMs = 0;
    std::uint32_t SwingOpportunities = 0;
    std::uint32_t RageSwingOpportunities = 0;
    std::uint32_t ArmoredWhiteMaximum = 0;
    std::uint64_t WhiteStage = 0;
    std::uint64_t FireStage = 0;
    std::uint64_t RendBase = 0;
    std::uint64_t ThrowStage = 0;
    std::uint32_t KnockWeaponBonus = 0;
    std::uint32_t StrikeWeaponPercent = 0;
    bool ExpiredExitRage = false;
};

// The normal 49722 knockback uses 7.5 horizontal and at most 18.7 vertical
// speed (Spell::EffectKnockBack). MotionMaster::MoveKnockbackFrom uses
// 2 * speedZ * speedXY / gravity = 14.54 yd on level ground. Reserve 16 yd
// per opportunity. Three or more displacements exceed the 40 yd clearance scan.
inline std::optional<std::array<float, 3>> PveUkDrakeRearPoint(std::array<float, 3> const& tank,
                                                               std::array<float, 3> const& source, std::uint32_t knocks)
{
    auto dx = tank[0] - source[0], dy = tank[1] - source[1];
    auto distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 1 || distance > 40 || !std::isfinite(tank[2] - source[2]) ||
        std::abs(tank[2] - source[2]) > 1 || knocks > 2)
        return std::nullopt;
    auto length = 16.0f * knocks;
    return std::array{tank[0] + length * dx / distance, tank[1] + length * dy / distance, tank[2]};
}

// A moving drake may turn in either direction. Keep allies outside even a
// full turn of its 15 yd breath (also covers the 10 yd radial knock) along
// the entire chase and displacement line, with one yard of tracking margin.
inline bool PveUkDrakeSupportOutside(std::array<float, 3> const& source, std::array<float, 3> const& rear,
                                     std::array<float, 3> const& ally, float combinedReach)
{
    auto dx = rear[0] - source[0], dy = rear[1] - source[1];
    auto square = dx * dx + dy * dy;
    if (!std::isfinite(square) || square < 1 || !std::isfinite(combinedReach) || combinedReach <= 0 ||
        !std::isfinite(ally[2] - source[2]) || std::abs(ally[2] - source[2]) > 2)
        return false;
    auto t = std::clamp(((ally[0] - source[0]) * dx + (ally[1] - source[1]) * dy) / square, 0.0f, 1.0f);
    auto distance = std::hypot(ally[0] - source[0] - t * dx, ally[1] - source[1] - t * dy);
    return std::isfinite(distance) && distance > 16.0f + combinedReach;
}

// Four adjacent, distinct support slots on one side of the swept line.
// Spell::CheckRange(strict) -> Unit::IsWithinCombatRange adds both
// combat reaches, with a strict boundary. Keep our half-yard margin and
// never add the relaxed spell-completion allowance. Only for ranged bolts.
inline bool PveUkBoltRange(float distance, float range, float casterReach, float targetReach)
{
    auto limit = range - 0.5f + casterReach + targetReach;
    return std::isfinite(limit) && std::isfinite(distance) && distance >= 0 && range > 0.5f && casterReach > 0 &&
           targetReach > 0 && distance < limit;
}

// Heroic Throw keeps the warrior at the launch point. The priest must
// cover the tank throughout displacement and recovery. Only hostile spells
// also need the incoming creature's origin and its entire approach.
template <class Points, class Covers>
bool PveUkDrakeCoversLane(bool healing, std::array<float, 3> const& tank, std::array<float, 3> const& rear,
                          Points const& space, std::array<float, 3> const& source, Points const& incoming,
                          Covers covers)
{
    return covers(tank) && covers(rear) && std::all_of(space.begin(), space.end(), covers) &&
           (healing || (covers(source) && std::all_of(incoming.begin(), incoming.end(), covers)));
}

// Evidence for a single formation. Only the next verified leg can be
// executed. The remainder is a planning check, never a movement ticket.
struct PveUkSpreadLegs
{
    std::optional<PveGroundPathObservation> Prefix;
    std::optional<PveGroundPathObservation> Complete;
    std::size_t Tail = 0;
};

inline bool PveUkSpreadLegFits(float length, float speed)
{
    return std::isfinite(length) && std::isfinite(speed) && length >= 1 && length <= 30 && length <= speed * 4;
}

std::optional<PveUkSpreadLegs> ObserveUkSpreadLegs(Player& player, Creature& drake, std::array<float, 3> const& rear,
                                                   PveGroundPathObservation path);

// Validate the complete schedule. Reassemble after each arrival, staging
// long paths before anyone tries the final step. Maintain pairwise LOS
// and the original 30 yd cohesion throughout each proposed leg.
template <class Visible>
std::optional<std::size_t> PveUkSpreadNext(std::array<PveUkSpreadLegs, 5> const& plans,
                                           std::array<std::array<float, 3>, 5> positions, Visible visible)
{
    std::optional<std::size_t> next;
    for (bool prefix : {true, false})
        for (std::size_t i = 0; i < plans.size(); ++i)
        {
            auto const& plan = plans[i];
            if (bool(plan.Prefix) != bool(plan.Tail) ||
                (plan.Prefix && (!plan.Complete || plan.Prefix->Points.empty())))
                return std::nullopt;
            auto const& path = prefix ? plan.Prefix : plan.Complete;
            if (!path)
                continue;
            auto start = prefix ? 0u : plan.Tail;
            if (start >= path->Points.size() || path->Points.size() > 32)
                return std::nullopt;
            for (std::size_t k = start; k < path->Points.size(); ++k)
            {
                auto const& p = path->Points[k];
                for (std::size_t j = 0; j < positions.size(); ++j)
                {
                    if (i == j)
                        continue;
                    auto const& q = positions[j];
                    auto gap = std::hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]);
                    if (!std::isfinite(gap) || gap > 30 || !visible(j, q, i, p))
                        return std::nullopt;
                }
            }
            positions[i] = path->Points.back();
            if (!next)
                next = i;
        }
    return next;
}

// The midpoint minimises the larger endpoint distance. Reserve a yard for
// native arrival tolerance beyond the all-facing exclusion radius.
// The second row can lose range to a ranged helper. Also try four
// distinct positions parallel to the corridor, preserving the same lateral
// clearance, with the longer-range healer assigned the end near the tank.
inline constexpr std::array PveUkDrakeShifts{0.0f, 0.0f, 1.5f, -1.5f, 2.25f, 3.75f, 4.5f, 5.25f};
inline constexpr unsigned PveUkDrakeLayouts = PveUkDrakeShifts.size();
inline std::optional<std::array<float, 3>> PveUkDrakeSpreadSlot(std::array<float, 3> const& source,
                                                                std::array<float, 3> const& rear, float combinedReach,
                                                                unsigned slot, int side, unsigned layout = 0)
{
    auto dx = source[0] - rear[0], dy = source[1] - rear[1];
    auto distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 1 || distance > 72 || layout >= PveUkDrakeLayouts || slot >= 4 ||
        (side != 1 && side != -1) || !std::isfinite(combinedReach) || combinedReach <= 0 || combinedReach > 12 ||
        !std::isfinite(source[2] - rear[2]) || std::abs(source[2] - rear[2]) > 1)
        return std::nullopt;
    auto lateral = side * (17.25f + combinedReach + (slot / 2) * 1.5f);
    auto along = slot % 2 ? 0.75f : -0.75f;
    if (layout)
    {
        lateral = side * (17.25f + combinedReach);
        float shift = PveUkDrakeShifts[layout];
        along = (float(slot) - 1.5f) * 1.5f + shift;
    }
    return std::array{(source[0] + rear[0]) * 0.5f + (along * dx - lateral * dy) / distance,
                      (source[1] + rear[1]) * 0.5f + (along * dy + lateral * dx) / distance, rear[2]};
}

// Keep the healer within reach of the retreat and the mages within
// reach of the incoming drake, away from the adjacent 125950 pack.
inline std::optional<std::array<float, 3>> PveUkSecondDrakeSlot(std::array<float, 3> const& source,
                                                               std::array<float, 3> const& rear, float reach,
                                                               unsigned slot)
{
    auto point = PveUkDrakeSpreadSlot(source, rear, reach, slot, -1, 4);
    if (!point)
        return std::nullopt;
    float dx = source[0] - rear[0], dy = source[1] - rear[1];
    float scale = (slot ? -6.5f : -4.0f) / std::hypot(dx, dy);
    (*point)[0] += scale * dx;
    (*point)[1] += scale * dy;
    return point;
}

// Conditional stress estimate using the native stage maxima. Include a second
// copy of physical and spell hits for crits. No dodge, block or dispel credit.
inline std::optional<double> PveUkDrakeIncoming(PveUkDrakeStage const& stage)
{
    auto events = CountPveUkDrakeEvents(stage.Source.Entry, stage.HorizonMs);
    if (!events || stage.Source.Entry != 24083 || !stage.Guid || !stage.ResetMs || !stage.ArmoredWhiteMaximum ||
        stage.KnockWeaponBonus != 30 || stage.SwingOpportunities != 1 + stage.HorizonMs / stage.ResetMs ||
        stage.RageSwingOpportunities != stage.SwingOpportunities ||
        stage.WhiteStage != std::uint64_t{stage.ArmoredWhiteMaximum} * stage.SwingOpportunities ||
        events->Knocks != stage.Events.Knocks || events->Breaths != stage.Events.Breaths ||
        events->RendTicks != stage.Events.RendTicks || bool(events->Breaths) != bool(stage.FireStage) ||
        bool(events->RendTicks) != bool(stage.RendBase))
        return std::nullopt;
    double knock = (double(stage.ArmoredWhiteMaximum) + stage.KnockWeaponBonus) * events->Knocks;
    return 2.0 * (stage.WhiteStage + knock + stage.FireStage + stage.RendBase);
}

// The five original 24082 ground handlers have no formation. SmartAI 2/4/17:
// independent ranged and melee maxima even though Throw and Debilitating Strike
// cannot both run at every opportunity. Only mage damage contributes to the
// clearance budget, so there is no tank DPS credit during the physical debuff.
// conditions.sql restricts the 43664 buff to drakes, never the isolated handler.
inline bool IsPveUkHandler(std::uint32_t entry, std::uint32_t spawn)
{
    return entry == 24082 && spawn >= 1971381 && spawn <= 1971385;
}

inline bool PveUkExitKeeper(std::uint32_t spawn)
{
    return spawn == 1971384 || spawn == 1971385;
}

// AnyAssistCreatureInRangeCheck uses centre-to-centre distance. Check the
// complete incoming lane, not just the first call before combat movement.
inline bool PveUkKeeperSeparated(std::uint32_t caller, std::uint32_t neighbour, float radius, double distance)
{
    return PveUkExitKeeper(caller) && caller != neighbour && (neighbour == 125948 || PveUkExitKeeper(neighbour)) &&
           radius > 0 && radius <= 10 && std::isfinite(distance) && distance > radius + 0.05;
}

inline std::optional<double> PveUkHandlerIncoming(PveUkDrakeStage const& stage)
{
    auto events = CountPveUkDrakeEvents(stage.Source.Entry, stage.HorizonMs);
    if (!events || !IsPveUkHandler(stage.Source.Entry, stage.Source.Spawn) || !stage.Guid || !stage.ResetMs ||
        !stage.ArmoredWhiteMaximum || stage.StrikeWeaponPercent != 100 ||
        stage.SwingOpportunities != 1 + stage.HorizonMs / stage.ResetMs ||
        stage.RageSwingOpportunities != stage.SwingOpportunities ||
        stage.WhiteStage != std::uint64_t{stage.ArmoredWhiteMaximum} * stage.SwingOpportunities ||
        stage.Events.Throws != events->Throws || stage.Events.Strikes != events->Strikes ||
        stage.Events.PhysicalDebuffMs != events->PhysicalDebuffMs || !stage.ThrowStage ||
        stage.ThrowStage % events->Throws || stage.Events.Breaths || stage.Events.Knocks || stage.Events.Rends ||
        stage.Events.RendTicks || stage.KnockWeaponBonus || stage.FireStage || stage.RendBase)
        return std::nullopt;
    return 2.0 *
           (double(stage.WhiteStage) + double(stage.ThrowStage) + double(stage.ArmoredWhiteMaximum) * events->Strikes);
}

// The native 43664 aura accelerates melee by 70%. ApplyAttackTimePercentMod
// scales both floats before GetAttackTime and resetAttackTimer truncate.
// This branch accepts only unmodified, integral base timers.
inline std::optional<unsigned> PveUkRageReset(unsigned reset)
{
    if (reset < 2 || reset > 120000)
        return std::nullopt;
    constexpr float speed = 100.0f / 170.0f;
    float field = reset * speed;
    auto base = static_cast<unsigned>(field / speed);
    auto result = static_cast<unsigned>(base * speed);
    return result ? std::optional{result} : std::nullopt;
}

// Charge the faster reset from time zero to the end of the observation,
// independent of which actor dies first. Never subtract 43664's self-DoT.
// No DPS credit from tanks affected by 37578 or from a future dispel.
inline std::optional<double> PveUkRageIncoming(PveUkDrakeStage const& drake)
{
    auto reset = PveUkRageReset(drake.ResetMs);
    if (drake.ExpiredExitRage)
    {
        if (!reset || drake.Source.Spawn != 125948 || (drake.ResetMs != 829 && drake.ResetMs != 830))
            return std::nullopt;
        reset = PveUkRageReset(*reset);
    }
    if (!reset || drake.RageSwingOpportunities != 1 + drake.HorizonMs / *reset ||
        drake.RageSwingOpportunities < drake.SwingOpportunities || drake.Events.Throws || drake.Events.Strikes ||
        drake.Events.PhysicalDebuffMs || drake.ThrowStage || drake.StrikeWeaponPercent ||
        std::none_of(PveUkDrakeSources.begin(), PveUkDrakeSources.end(), [&](auto const& row)
                     { return row.Source.Entry == 24083 && row.Source.Spawn == drake.Source.Spawn; }))
        return std::nullopt;
    auto baseline = drake;
    baseline.RageSwingOpportunities = baseline.SwingOpportunities;
    auto ordinary = PveUkDrakeIncoming(baseline);
    if (!ordinary)
        return std::nullopt;
    return *ordinary + 2.0 * drake.ArmoredWhiteMaximum * (drake.RageSwingOpportunities - drake.SwingOpportunities);
}

inline std::optional<double> PveUkMixedIncoming(PveUkDrakeStage const& first, PveUkDrakeStage const& second)
{
    if (first.Guid == second.Guid || first.HorizonMs != second.HorizonMs)
        return std::nullopt;
    auto drake = PveUkRageIncoming(first.Source.Entry == 24083 ? first : second);
    auto handler = PveUkHandlerIncoming(first.Source.Entry == 24083 ? second : first);
    if (!drake || !handler)
        return std::nullopt;
    return *drake + *handler;
}

// The stress model counts two copies of every white swing. Drop only
// the duplicate when the native attack table rules out both critical
// and crushing hits on this standing tank. Spell hits use a separate native check.
inline double PveUkWhiteDuplicate(PveUkDrakeStage const& stage, float upperPercent, bool crushing, bool seated,
                                  bool hasted)
{
    if (upperPercent != 0.0f || crushing || seated || !stage.ArmoredWhiteMaximum || !stage.SwingOpportunities ||
        stage.RageSwingOpportunities < stage.SwingOpportunities ||
        stage.WhiteStage != std::uint64_t{stage.ArmoredWhiteMaximum} * stage.SwingOpportunities)
        return 0;
    return double(stage.ArmoredWhiteMaximum) * (hasted ? stage.RageSwingOpportunities : stage.SwingOpportunities);
}

// Diagnostics only: Unit::RollMeleeOutcomeAgainst samples urand(0,10000)
// and tests roll < cumulative threshold. A block consumes its own slot.
// No special attacks, critical blocks, crushing or script-adjusted tables.
struct PveUkWhiteTable
{
    static constexpr unsigned Rolls = 10001;
    unsigned Miss = 0, Dodge = 0, Parry = 0, Block = 0, Crit = 0, Normal = 0;
    unsigned BlockValue = 0;
    bool Defending = false;
    double WeightedWhite = 0;
    double AdjustedWhite = 0;
};

inline std::optional<PveUkWhiteTable> PreviewPveUkWhiteTable(float miss, float dodge, float parry, float block,
                                                             float crit, int skillDiff, int expertise,
                                                             int dodgeModifier, float dodgeMultiplier, bool defending,
                                                             unsigned shield, unsigned armored, unsigned swings)
{
    auto valid = [](float percent) { return std::isfinite(percent) && std::abs(percent) <= 1000; };
    if (!armored || !swings || !valid(miss) || miss < 0 || miss > 60 || !valid(dodge) || !valid(parry) ||
        !valid(block) || !valid(crit) || crit < 0 || !std::isfinite(dodgeMultiplier) || dodgeMultiplier < 0 ||
        dodgeMultiplier > 100 || skillDiff < -1000 || skillDiff > 1000 || expertise < -10000 || expertise > 10000 ||
        dodgeModifier < -10000 || dodgeModifier > 10000)
        return std::nullopt;
    PveUkWhiteTable result;
    result.Defending = defending;
    result.BlockValue = shield;
    unsigned remaining = PveUkWhiteTable::Rolls;
    auto take = [&](int chance)
    {
        unsigned rolls = std::min(remaining, static_cast<unsigned>(std::max(0, chance)));
        remaining -= rolls;
        return rolls;
    };
    auto points = [](float percent) { return static_cast<int>(percent * 100.0f); };
    auto defend = [&](int value) { return defending && value > 0 ? take(value - skillDiff * 4) : 0u; };
    result.Miss = take(points(miss));
    result.Dodge = defend(
        static_cast<int>(static_cast<float>(points(dodge) - expertise * 25 + dodgeModifier * 100) * dodgeMultiplier));
    result.Parry = defend(points(parry) - expertise * 25);
    result.Block = defend(points(block));
    result.Crit = take(points(crit));
    result.Normal = remaining;
    // Unit::CalculateMeleeDamage applies armor before subtracting the shield.
    // Keep the existing maximum per swing, not an inferred average weapon roll.
    result.WeightedWhite = double(swings) *
                           (double(armored) * (result.Normal + 2 * result.Crit) +
                            double(armored - std::min(armored, shield)) * result.Block) /
                           PveUkWhiteTable::Rolls;
    result.AdjustedWhite = double(swings) * armored * (crit > 0 ? 2 : 1);
    return result;
}

std::optional<PveUkWhiteTable> ObservePveUkWhiteTable(Creature& source, Player& tank, PveUkDrakeStage const& stage);

// Reserve the aggro throw even at t=0: a pull may arrive before the first Unit::Update.
// The range event runs after that update (Creature::Update, SmartScript::UpdateTimer).
// Its first cast starts no earlier than t=0, later ones at least 2300 ms apart.
// Spell::update counts down on subsequent updates. Assume no projectile flight time
// and include the exact boundary even though the SmartAI timer uses a strict comparison.
inline std::uint32_t PveUkHandlerThrowLimit(std::uint32_t horizon, std::uint32_t raw, std::uint32_t castMs,
                                            bool verifiedEvents)
{
    auto events = CountPveUkDrakeEvents(24082, horizon);
    if (!verifiedEvents || castMs != 2000 || !events || events->Throws != raw)
        return raw;
    return 1u + (horizon < castMs ? 0u : 1u + (horizon - castMs) / 2300u);
}

// Correction to a validated, doubled pressure sample from this map tick.
double ObservePveUkPressureCorrection(Creature& source, Player& tank, PveUkDrakeStage const& stage);

// Diagnostics only. An assumed death cannot grant a pull or modify the full-window budget.
// utgarde_keep.cpp: earliest Rend at 2 s and every 15 s. Keep all five possible ticks
// from each application up to the report horizon, including ticks after the assumed death.
inline std::optional<unsigned> PveUkFocusRendTicks(unsigned aliveMs, unsigned horizonMs)
{
    if (!aliveMs || aliveMs > horizonMs || horizonMs > 120000)
        return std::nullopt;
    unsigned ticks = 0;
    for (unsigned cast = 2000; cast <= aliveMs; cast += 15000)
        ticks += std::min(5u, (horizonMs - cast) / 3000u);
    return ticks;
}

struct PveUkFocusExposure
{
    std::uint32_t FirstMs = 0;
    std::uint32_t HorizonMs = 0;
    unsigned RendTicks = 0;
    unsigned Knocks = 0;
    double First = 0;
    double Second = 0;
    std::optional<double> Weighted;
};

std::optional<PveUkFocusExposure> ObservePveUkFocusExposure(Creature& first, Creature& second, Player& tank,
                                                            std::uint32_t phase,
                                                            PveUkForgeDamageEstimate const& damage);

// NativeUkNormalDrakeFivePlayerSpreadAfterReturnTimingOnly, World56/63/85.
// These are noncombat staging hints only. Choose the closest measured
// origin, then project its sample onto current terrain. Never snap a bot.
inline std::optional<std::array<float, 3>> PveUkTankStageTarget(std::array<float, 3> const& start,
                                                                 std::uint32_t spawn = 125953)
{
    using Point = std::array<float, 3>;
    if (spawn == 125949)
    {
        // World120. Fresh floor, path, clearance and party checks still gate every move.
        constexpr Point origin{342.189f, 166.336f, 30.78f};
        if (std::hypot(start[0] - origin[0], start[1] - origin[1], start[2] - origin[2]) < 1.5f)
            return Point{origin[0] - 6.0f, origin[1] - 4.0f, origin[2]};
        return std::nullopt;
    }
    if (spawn != 125953)
        return std::nullopt;
    constexpr std::array origins{Point{359.703f, 127.234f, 30.7468f}, Point{361.445f, 123.115f, 30.7467f},
                                 Point{361.669f, 122.586f, 30.7467f}};
    // Keep the measured float additions, including rounding at y=128.
    constexpr std::array offsets{Point{-4, 6, 0}, Point{-6, 10, 0}, Point{-6, 10, 0}};
    std::optional<Point> result;
    float best = 1.5f;
    for (std::size_t i = 0; i < origins.size(); ++i)
    {
        auto const& p = origins[i];
        float offset = std::hypot(start[0] - p[0], start[1] - p[1], start[2] - p[2]);
        if (offset < best)
        {
            best = offset;
            result = Point{p[0] + offsets[i][0], p[1] + offsets[i][1], p[2]};
        }
    }
    return result;
}

inline bool PveUkTankStagePath(PveGroundPathObservation const& path, float speed, std::uint32_t spawn = 125953)
{
    auto hint = PveUkTankStageTarget(path.Start, spawn);
    if (!hint || path.Map != 574 || !path.Instance || !path.Actor || !path.Phase || path.Points.size() < 2 ||
        path.Points.size() > 32 || path.Length > 16 || !PveUkSpreadLegFits(path.Length, speed))
        return false;
    auto const& goal = path.Destination;
    auto const& end = path.Points.back();
    return goal[0] == (*hint)[0] && goal[1] == (*hint)[1] && std::abs(goal[2] - (*hint)[2]) <= 1 &&
           std::hypot(end[0] - goal[0], end[1] - goal[1], end[2] - goal[2]) <= 0.5f;
}

// Only the native helper of the rejected caller. A second direct obstacle
// farther along the route is not permission to start an additional fight.
inline std::optional<std::uint64_t> PveUkMixedHelper(std::span<PveUkDrakePresence const> scene, std::uint64_t caller,
                                                     std::uint32_t phase, Milliseconds now)
{
    auto selected = SelectPveUkDrakeBlockers(scene, phase, now);
    if (!caller || !selected || selected->size() != 2)
        return std::nullopt;
    auto first = std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Guid == caller; });
    auto other =
        std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Helper && row.Guid != caller; });
    if (first == scene.end() || !first->Direct || first->Helper || other == scene.end() ||
        !((first->Source.Entry == 24083 && other->Source.Entry == 24082) ||
          (first->Source.Entry == 24082 && other->Source.Entry == 24083)))
        return std::nullopt;
    return other->Guid;
}

// The rejected path still belongs to the handler. At the tank staging point
// the same two creatures can appear in the opposite order in the grid scan.
// Rebind the simulated pull only after the native reverse assistance check.
inline bool PveUkPreferStagedDrake(std::span<PveUkDrakePresence> scene, std::uint64_t handler, std::uint64_t drake,
                                   std::uint32_t phase, Milliseconds now, float distance, bool reciprocal)
{
    if (!reciprocal || !(distance >= 0 && distance <= 1.25f) || !drake || handler == drake ||
        PveUkMixedHelper(scene, handler, phase, now) != drake)
        return false;
    auto first = std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Guid == handler; });
    auto second = std::find_if(scene.begin(), scene.end(), [&](auto const& row) { return row.Guid == drake; });
    if (first == scene.end() || second == scene.end() || first->Source.Entry != 24082 ||
        first->Source.Spawn != 1971381 || second->Source.Entry != 24083 || second->Source.Spawn != 125953)
        return false;
    // Keep every original direct contact. The intended throw target is also direct.
    first->Helper = true;
    second->Helper = false;
    second->Direct = true;
    return true;
}

bool IsPveUkRageTargetVerified();

// Stack local to one ObserveDrakeThrow. No geometry, authority or route
// result is reused across map observations or at command dispatch.
struct PveUkReturnProbe
{
    bool Required = false;
    bool Attempted = false;
    bool Ready = false;
    std::vector<PveGroundPathObservation> Paths;

    template <class Observe, class Clear>
    bool Check(Observe observe, Clear clear)
    {
        if (!Required)
            return true;
        if (!Attempted)
        {
            Attempted = true;
            Paths = observe();
            Ready = Paths.size() == 30 && std::all_of(Paths.begin(), Paths.end(), clear);
        }
        return Ready;
    }
};

// Only a failed idle observation may defer the next planning attempt.
// A change of source, active action or clock rollback bypasses the delay.
inline bool PveUkRetryPending(Milliseconds now, Milliseconds failed, bool sameSource, bool busy)
{
    return !busy && sameSource && failed && now >= failed && now - failed < 750;
}

struct PveUkDrakeWatch
{
    std::uint64_t Blocker = 0;
    Milliseconds Since = 0;
    Milliseconds Last = 0;

    bool Observe(std::uint64_t blocker, Milliseconds now)
    {
        if (!blocker || !now || Blocker != blocker || !Last || now < Last || now - Last > 1500)
            Since = now;
        Blocker = blocker;
        Last = now;
        return blocker && Since && now - Since >= 6000;
    }
};

// A navmesh boundary alone can be a ledge, railing or missing tile.
// Require a body-height static wall behind each repeatable native stop.
// Observation from a projected landing, never a movement ticket.
std::optional<PveGroundPathObservation> ObserveUkReturnProjection(Player& player, std::array<float, 3> const& landing,
                                                                  std::array<float, 3> const& launch);
std::vector<PveGroundPathObservation> ObserveUkReturnLanes(Player& tank, Creature& drake);

struct PveUkDrakeWallLane
{
    float Body = 0;
    float Head = 0;
    float First = 0;
    float Repeat = 0;
};

inline bool PveUkDrakeWallAligned(std::span<PveUkDrakeWallLane const> lanes)
{
    if (lanes.size() != 5)
        return false;
    auto const& center = lanes[2];
    for (auto const& lane : lanes)
    {
        if (!std::isfinite(lane.Body) || !std::isfinite(lane.Head) || !std::isfinite(lane.First) ||
            !std::isfinite(lane.Repeat) || lane.First < 2.0f || lane.Body > 14.0f || lane.Head > 14.0f ||
            std::abs(lane.Body - lane.Head) > 0.35f || std::abs(lane.Body - center.Body) > 0.5f ||
            std::abs(lane.Repeat - center.Repeat) > 0.35f || lane.Repeat < lane.First - 0.02f ||
            lane.Repeat > lane.First + 0.20f || std::min(lane.Body, lane.Head) < lane.Repeat + 0.05f ||
            std::max(lane.Body, lane.Head) > lane.First + 2.5f)
            return false;
    }
    return true;
}

using PveUkDrakeWallWave = std::array<PveUkDrakeWallLane, 5>;

// Each wave contains cumulative distances from the original five launch points.
// A drift allowance is relative to the FIRST stop, never added again per knock.
inline bool PveUkDrakeWallSeriesAligned(std::span<PveUkDrakeWallWave const> waves, unsigned knocks)
{
    if (knocks < 3 || knocks > 17 || waves.size() != knocks)
        return false;
    for (std::size_t n = 0; n < waves.size(); ++n)
    {
        if (!PveUkDrakeWallAligned(waves[n]))
            return false;
        for (std::size_t i = 0; i < waves[n].size(); ++i)
        {
            auto const& lane = waves[n][i];
            auto const& origin = waves.front()[i];
            if (lane.First != origin.First || origin.Repeat != origin.First ||
                std::abs(lane.Body - origin.Body) > 0.35f || std::abs(lane.Head - origin.Head) > 0.35f ||
                std::min(origin.Body, origin.Head) < lane.Repeat + 0.05f ||
                (n && lane.Repeat < waves[n - 1][i].Repeat - 0.02f))
                return false;
        }
    }
    return true;
}

// Optional diagnostic for a rejected projection, with zero-based lane/wave.
// Body, Head and Repeat are cumulative distances from the original lane launch.
struct PveUkWallCheck
{
    std::string_view Check;
    std::size_t Lane = 0, Wave = 0;
    float Measured = 0, Limit = 0;
    PveUkDrakeWallLane Current, Center, Initial;
    std::array<float, 3> Start{}, Requested{}, Detour{}, Collision{};
    unsigned PathFlags = 0;
    std::size_t PathPoints = 0;
    bool HasDetour = false, HasCollision = false;

    bool Reject(std::string_view check, float measured, float limit)
    {
        Check = check;
        Measured = measured;
        Limit = limit;
        return false;
    }
};

inline PveUkWallCheck ExplainUkWallEdge(std::span<PveUkDrakeWallWave const> waves, unsigned knocks)
{
    PveUkWallCheck report;
    if (knocks < 3 || knocks > 17 || waves.size() != knocks)
    {
        report.Reject("wave-count", float(waves.size()), float(knocks));
        return report;
    }
    for (std::size_t n = 0; n < waves.size(); ++n)
    {
        auto const& center = waves[n][2];
        auto failure = [&](std::size_t i, std::string_view name, float measured, float limit)
        {
            report.Wave = n;
            report.Lane = i;
            report.Current = waves[n][i];
            report.Center = center;
            report.Initial = waves.front()[i];
            report.Reject(name, measured, limit);
            return report;
        };
        // Same order as the two predicates above: finish all lanes before comparing to wave zero.
        for (std::size_t i = 0; i < waves[n].size(); ++i)
        {
            auto const& lane = waves[n][i];
            if (!std::isfinite(lane.Body) || !std::isfinite(lane.Head) || !std::isfinite(lane.First) ||
                !std::isfinite(lane.Repeat))
                return failure(i, "nonfinite", 0, 0);
            if (lane.First < 2.0f)
                return failure(i, "first-short", lane.First, 2.0f);
            if (lane.Body > 14.0f)
                return failure(i, "body-far", lane.Body, 14.0f);
            if (lane.Head > 14.0f)
                return failure(i, "head-far", lane.Head, 14.0f);
            if (std::abs(lane.Body - lane.Head) > 0.35f)
                return failure(i, "body-head", std::abs(lane.Body - lane.Head), 0.35f);
            if (std::abs(lane.Body - center.Body) > 0.5f)
                return failure(i, "body-center", std::abs(lane.Body - center.Body), 0.5f);
            if (std::abs(lane.Repeat - center.Repeat) > 0.35f)
                return failure(i, "stop-center", std::abs(lane.Repeat - center.Repeat), 0.35f);
            if (lane.Repeat < lane.First - 0.02f)
                return failure(i, "first-retreat", lane.Repeat, lane.First - 0.02f);
            if (lane.Repeat > lane.First + 0.20f)
                return failure(i, "first-advance", lane.Repeat, lane.First + 0.20f);
            if (std::min(lane.Body, lane.Head) < lane.Repeat + 0.05f)
                return failure(i, "clearance", std::min(lane.Body, lane.Head), lane.Repeat + 0.05f);
            if (std::max(lane.Body, lane.Head) > lane.First + 2.5f)
                return failure(i, "wall-gap", std::max(lane.Body, lane.Head), lane.First + 2.5f);
        }
        for (std::size_t i = 0; i < waves[n].size(); ++i)
        {
            auto const& lane = waves[n][i];
            auto const& origin = waves.front()[i];
            if (lane.First != origin.First)
                return failure(i, "changed-first", lane.First, origin.First);
            if (origin.Repeat != origin.First)
                return failure(i, "initial-stop", origin.Repeat, origin.First);
            if (std::abs(lane.Body - origin.Body) > 0.35f)
                return failure(i, "body-shift", std::abs(lane.Body - origin.Body), 0.35f);
            if (std::abs(lane.Head - origin.Head) > 0.35f)
                return failure(i, "head-shift", std::abs(lane.Head - origin.Head), 0.35f);
            if (std::min(origin.Body, origin.Head) < lane.Repeat + 0.05f)
                return failure(i, "initial-clearance", std::min(origin.Body, origin.Head), lane.Repeat + 0.05f);
            if (n && lane.Repeat < waves[n - 1][i].Repeat - 0.02f)
                return failure(i, "step-retreat", lane.Repeat, waves[n - 1][i].Repeat - 0.02f);
        }
    }
    return report;
}

struct PveUkDrakeWall
{
    static constexpr float Lateral = 2.0f;
    std::optional<std::array<float, 3>> Rear;
    unsigned Lanes = 0;
    unsigned Projections = 0;
    std::string_view Reason = "not-probed";
};

// No movement, attack or immunity. A usable observation still requires
// the ordinary complete path, support range, LOS and hazard checks.
PveUkDrakeWall ObservePveUkDrakeWall(Player& tank, Creature& drake, PveUkDrakeStage const& stage);
PveUkDrakeWall ObservePveUkDrakeWall(Player& tank, Creature& drake, PveUkDrakeStage const& stage,
                                     PveUkWallCheck* diagnostic);

struct PveUkDrakePull
{
    std::vector<std::uint32_t> Focus;
    std::optional<PveUkForgeDamageEstimate> Damage;
    std::optional<PveUkForgeHealing> Healing;
    std::vector<PveUkDrakeStage> Stages;
    std::vector<PveActorIdentity> RadialExposure;
    std::vector<PveActorIdentity> BreathReach;
    std::optional<PveGroundPathObservation> ContactPath;
    Readiness SupportGeometry = Readiness::Unknown;
    bool RequiresCasterMove = false;
    PveUkDrakeWall Wall;
    unsigned Knocks = 0;
    // Diagnostic snapshot, never a movement or pull authority.
    std::optional<double> IncomingBeforeHeal;
    std::optional<double> IncomingTotal;
    std::optional<double> HealthBeforeHeal;
    std::optional<double> HealthAfterReserve;
    std::uint32_t AuraSpell = 0;
    std::uint32_t AuraMs = 0;
    std::string_view Admission = "not-assessed";
    std::string_view Reason = "source";
};

// Observation only. Check the original isolated lower drake's incoming lane, never issue a movement.
std::optional<PveGroundPathObservation> ObserveUkDrakeLane(Player& tank, Creature& drake,
                                                          PveGroundPathDiagnostic& diagnostic);

// Exact empty native vehicle kit only. Never treats a passenger or the special upper drake as trash.
bool IsPveUkIdleHallSource(Player& observer, Creature& enemy);

// Standing supports at a confirmed receiving position get the same
// motion allowance as their validated path. A rejected route, helper
// call or another pull never inherits this treatment.
inline bool PveUkAdjacentStaging(std::uint32_t caller, std::uint32_t neighbour, bool normal, float anchorDistance)
{
    return normal && caller == 125953 && (neighbour == 125950 || neighbour == 1971382) && anchorDistance >= 0 &&
           anchorDistance <= 1.25f;
}
// The grid can report the handler before its drake. Only the motion buffer of an idle
// neighbour is provisional. The caller must subsequently prove the reciprocal pair.
struct PveUkStagingClearance
{
    bool RequiresDrake = false;

    template <class Idle>
    bool Allows(std::uint32_t caller, std::uint32_t neighbour, bool normal, float anchorDistance, Idle idle)
    {
        if ((caller != 125953 && caller != 1971381) ||
            !PveUkAdjacentStaging(125953, neighbour, normal, anchorDistance) || !idle())
            return false;
        RequiresDrake |= caller == 1971381;
        return true;
    }

    bool Confirmed(std::uint32_t resolved) const { return !RequiresDrake || resolved == 125953; }
};

std::optional<std::array<float, 3>> ObserveUkSpreadFloor(Player& member, std::array<float, 3> point);
bool IsPveUnriddenUkDrake(Creature const& source);
bool IsPveUkDrakeDamageSource(Creature const& source, std::uint32_t phase);
std::optional<PveUkDrakeStage> ObservePveUkDrakeStage(Creature& source, Player& tank, std::uint32_t phase,
                                                      std::uint32_t horizon, bool handlerPresent);
std::optional<PveUkForgeDamageEstimate> ObservePveUkDrakeDamage(std::span<Creature* const> sources,
                                                                std::span<Player* const> players,
                                                                std::span<PveReadinessSnapshot const> snapshots,
                                                                std::uint32_t phase);
}  // namespace PlayerbotPve

#endif

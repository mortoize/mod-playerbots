/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TOCR_STRATEGY_H
#define PLAYERBOTS_TOCR_STRATEGY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "AttackAction.h"
#include "MovementActions.h"
#include "Multiplier.h"
#include "NamedObjectContext.h"
#include "Strategy.h"
#include "Trigger.h"

namespace Tocr
{
constexpr bool MovementAllowed(bool combatStay, bool idleStay, bool mobile)
{
    return mobile && !combatStay && !idleStay;
}
constexpr bool LeaderAllowsReactions(bool activeHuman, bool fighting, bool localGroup, bool priority, bool icon)
{
    return activeHuman && fighting && localGroup && !priority && !icon;
}
// SpellDifficulty 541: 30/40/30/45 seconds, refreshed every 11s unless
// Gormok is disarmed. Two stacks start a search, not a forced swap. Use a
// clean third tank if assigned. Never taunt back with a lingering bleed.
inline constexpr std::array<unsigned, 4> Impale{66331, 67477, 67478, 67479};
inline int NextTank(int active, unsigned stacks, std::array<bool, 3> const& eligible)
{
    if (active < 0 || active >= 3 || stacks < 2)
        return -1;
    for (int step = 1; step <= 2; ++step)
    {
        int next = (active + step) % 3;
        if (eligible[next])
            return next;
    }
    return -1;
}

// trial_of_the_crusader.h Locs[LOC_CENTER]. boss_northrend_beasts.cpp
// records the gaze at summon 35062, leaps back (66733), then charges
// to the wall. DoTrampleIfValid samples 12 yards every 100 ms. Use
// the entire lane, including the leap side, with a two-yard margin.
inline constexpr float CenterX = 563.672974f, CenterY = 139.571f, CenterZ = 393.837006f;
struct Lane
{
    float X, Y;
    float Side(float x, float y) const { return (y - CenterY) * X - (x - CenterX) * Y; }
    float Along(float x, float y) const { return (x - CenterX) * X + (y - CenterY) * Y; }
};

inline std::optional<Lane> ChargeLane(float x, float y)
{
    float dx = x - CenterX, dy = y - CenterY;
    float length = std::hypot(dx, dy);
    if (!std::isfinite(length) || length < 0.1f || length > 56.0f)
        return {};
    return Lane{dx / length, dy / length};
}

inline std::optional<std::array<float, 2>> Sidestep(Lane lane, float x, float y, int preferred, float offset)
{
    auto side = lane.Side(x, y);
    auto along = lane.Along(x, y);
    if (!std::isfinite(side) || !std::isfinite(along) || std::abs(side) >= 14.0f ||
        std::hypot(x - CenterX, y - CenterY) > 56.0f || (preferred != 1 && preferred != -1) || !std::isfinite(offset) ||
        std::abs(offset) > 8.0f)
        return {};
    // Never cut back across the lane. Near its centre split tied players by identity.
    if (std::abs(side) > 0.25f)
        preferred = side > 0 ? 1 : -1;
    float across = 16.0f * preferred;
    along = std::clamp(along + offset, -41.0f, 41.0f);
    return std::array{CenterX + lane.X * along - lane.Y * across, CenterY + lane.Y * along + lane.X * across};
}
// SpellDifficulty.dbc 605/606. Burning Bile itself is 66869 in all modes.
// spell_linked_spell links the periodic hit to removal of the corresponding toxin.
inline constexpr std::array<unsigned, 4> Toxin{66823, 67618, 67619, 67620};
inline constexpr std::array<unsigned, 4> Pulse{66870, 67621, 67622, 67623};

inline bool WormModel(bool acid, unsigned display)
{
    return acid ? display == 29815 || display == 29816 : display == 26935 || display == 24564;
}

// SpellAuraEffects.cpp 66882 scales the DBC 30 yard radius by
// (0.1 + 0.9 * tick/60) * 2/3. Include two upcoming ticks and a yard of clearance.
inline float PoolMargin(unsigned tick) { return 3.0f + 0.3f * (std::min(tick, 58u) + 2); }

inline int LastBilePulse(int duration, int next, int amplitude)
{
    if (amplitude != 2000 || duration <= 0 || next < 0 || next > amplitude || duration < next)
        return 0;
    return next + (duration - next) / amplitude * amplitude;
}

inline float PoolSegment(float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay;
    float length = dx * dx + dy * dy;
    float t = length > 0 ? std::clamp(-(ax * dx + ay * dy) / length, 0.0f, 1.0f) : 0.0f;
    return std::hypot(ax + t * dx, ay + t * dy);
}

struct Patient
{
    std::uint64_t Guid = 0;
    float X = 0;
    float Y = 0;
    int Slow = 0;
    int BileMs = 0;
    bool Tank = false;
    bool Mobile = false;
    float Speed = 0;
};

struct Meeting
{
    std::uint64_t Mover = 0;
    std::uint64_t Anchor = 0;
    std::uint64_t Carrier = 0;
    std::uint64_t Poisoned = 0;
    bool InRange = false;
};

// A fixed carrier can cleanse multiple approaching patients. A travelling
// carrier gets exactly one anchor. No tank or player-controlled actor is sent.
inline std::vector<Meeting> PairWorms(std::span<Patient const> party)
{
    std::vector<Meeting> result;
    if (party.size() > 25)
        return result;
    std::vector<Patient> patients;
    for (auto const& row : party)
    {
        if (!row.Guid || !std::isfinite(row.X) || !std::isfinite(row.Y) || !std::isfinite(row.Speed))
            return {};
        if (row.Slow > 0 && !row.BileMs)
            patients.push_back(row);
    }
    std::sort(patients.begin(), patients.end(),
              [](auto const& a, auto const& b)
              {
                  if ((a.Slow >= 100) != (b.Slow >= 100))
                      return a.Slow >= 100;
                  if (a.Tank != b.Tank)
                      return a.Tank;
                  return a.Slow != b.Slow ? a.Slow > b.Slow : a.Guid < b.Guid;
              });
    for (auto const& patient : patients)
    {
        Meeting best;
        float shortest = 0;
        for (auto const& carrier : party)
        {
            if (carrier.BileMs <= 0 || carrier.Guid == patient.Guid || carrier.Slow)
                continue;
            float distance = std::hypot(carrier.X - patient.X, carrier.Y - patient.Y);
            bool arrived = distance <= 8.5f;
            bool available = carrier.Mobile && !carrier.Tank && carrier.Speed > 0;
            bool covered = std::any_of(result.begin(), result.end(),
                                       [&](auto const& pair) { return pair.Carrier == carrier.Guid; });
            if (available && !arrived &&
                (covered || std::any_of(patients.begin(), patients.end(), [&](auto const& other)
                                        { return std::hypot(other.X - carrier.X, other.Y - carrier.Y) <= 8.5f; })))
                continue;
            if (!arrived && !available &&
                (patient.Slow >= 100 || !patient.Mobile || patient.Tank || patient.Speed <= 0))
                continue;
            auto const& mover = available ? carrier : patient;
            float seconds = arrived ? 0.0f : (distance - 7.0f) / mover.Speed;
            if ((!arrived && seconds * 1000 >= carrier.BileMs) ||
                (best.Carrier && (seconds > shortest || (seconds == shortest && carrier.Guid > best.Carrier))))
                continue;
            shortest = seconds;
            best = {mover.Guid, available ? patient.Guid : carrier.Guid, carrier.Guid, patient.Guid, arrived};
        }
        if (best.Carrier)
            result.push_back(best);
    }
    return result;
}

// Dreadscale keeps the main tank, Acidmaw the first assistant. Existing
// player tanks retain their targets. A single survivor can be picked up by
// either remaining available tank. Never send one tank after both.
inline int WormSlot(bool acid, bool partner, std::array<bool, 3> const& free)
{
    if (partner)
        return free[acid ? 1 : 0] ? (acid ? 1 : 0) : -1;
    for (int i = 0; i < 3; ++i)
        if (free[i])
            return i;
    return -1;
}
// Paired SpellDifficulty rows 241, 304, 349, 872, 873 and 783.
// Incinerate Flesh is an absorb (301), including at full health.
struct DemonSpells
{
    unsigned Fireball, Incinerate, Power, Warning, Trail, Kiss;
};
inline constexpr std::array<DemonSpells, 4> Demon{{{66532, 66237, 66228, 66197, 66199, 66334},
                                                   {66963, 67049, 67106, 68123, 68126, 67905},
                                                   {66964, 67050, 67107, 68124, 68127, 67906},
                                                   {66965, 67051, 67108, 68125, 68128, 67907}}};

struct Cure
{
    std::uint64_t Guid = 0;
    unsigned Spell = 0;
    unsigned CastMs = 0;
    unsigned Estimate = 0;
};
// Plan against remaining native absorption. A preparing direct cast is
// provisional coverage until the next observation. Never credit health
// gained, future procs, crits or a completed cast which may have missed.
inline bool NeedsCure(int left, int ms, unsigned incoming, Cure const& option)
{
    return left > 0 && ms > 0 && incoming < static_cast<unsigned>(left) && option.Guid && option.Spell &&
           option.Estimate && option.CastMs < static_cast<unsigned>(ms);
}

inline bool FasterCure(Cure const& a, Cure const& b, unsigned missing)
{
    if (!b.Guid)
        return true;
    bool aFits = a.Estimate >= missing, bFits = b.Estimate >= missing;
    if (aFits != bFits)
        return aFits;
    if (!aFits)
    {
        auto rateA = std::uint64_t(a.Estimate) * std::max(1u, b.CastMs);
        auto rateB = std::uint64_t(b.Estimate) * std::max(1u, a.CastMs);
        if (rateA != rateB)
            return rateA > rateB;
    }
    return a.CastMs != b.CastMs ? a.CastMs < b.CastMs : a.Guid < b.Guid;
}

struct Purger
{
    std::uint64_t Guid = 0;
    unsigned Spell = 0;
    bool Healer = false;
};
inline bool PreferredPurger(Purger const& option, Purger const& current)
{
    if (!option.Guid || !option.Spell)
        return false;
    if (!current.Guid)
        return true;
    if (option.Healer != current.Healer)
        return !option.Healer;
    if ((option.Spell == 30449) != (current.Spell == 30449))
        return option.Spell == 30449;
    return option.Guid < current.Guid;
}

// boss_lord_jaraxxus.cpp: Fel Streak resets threat, then gives a random target
// 50000 threat. The second assistant is preferred for infernals only if they
// can actually pick up this add. A pending human taunt takes precedence.
inline int DemonPickupSlot(unsigned entry, std::array<bool, 2> ready, bool claimed)
{
    if (claimed || (entry != 34826 && entry != 34815))
        return -1;
    int preferred = entry == 34815 ? 1 : 0;
    return ready[preferred] ? preferred : ready[1 - preferred] ? 1 - preferred : -1;
}

inline bool DemonIntervention(bool active, bool attackMe, bool targetsAdd, bool defense, bool targetsVictim)
{
    return active && ((attackMe && targetsAdd) || (defense && targetsVictim));
}

inline bool DemonEngage(bool newTarget, bool tank, bool attacking, bool taunt)
{
    return taunt || newTarget || (tank && !attacking);
}

inline bool ReserveDemonTaunt(unsigned entry, bool autonomous, bool assigned, bool held, bool pending)
{
    return autonomous && (entry == 34815 || entry == 34826) && (assigned || held || pending);
}

// NPCs summoned by Jaraxxus or his two spawners. Only heroic spawners
// persist beyond their original fixed duration. Native attack flags still win.
inline unsigned AddPriority(unsigned entry, bool heroic, bool tank, bool controlled, bool holding = false)
{
    if (entry == 34825 || entry == 34813)
        return heroic && !tank ? (entry == 34825 ? 1u : 2u) : 0u;
    // After taunt success the tank must actually build threat. Never pull
    // off another tank. A newly loose add outranks a held target.
    if (tank && controlled && holding && (entry == 34826 || entry == 34815))
        return entry == 34826 ? 5u : 6u;
    if ((entry != 34826 && entry != 34815) || tank == controlled)
        return 0;
    return entry == 34826 ? 3u : 4u;
}

// Spell 66201 triggers 66877 every second (3yd), with one yard clearance.
// The first segment may already start inside a patch. Do not cut through it.
inline bool ClearFire(float ax, float ay, float bx, float by, float radius)
{
    return radius > 0 && std::isfinite(radius) && std::isfinite(ax) && std::isfinite(ay) && std::isfinite(bx) &&
           std::isfinite(by) && PoolSegment(ax, ay, bx, by) + 0.05f >= std::min(radius, std::hypot(ax, ay));
}
// Paired trial_of_the_crusader.h and creature_template.ScriptName,
// grouped by boss_faction_champions.cpp AI constructor. Pets do not
// advance TYPE_FACTION_CHAMPIONS on death.
enum class ChampionRole
{
    Unknown,
    Heal,
    Melee,
    Ranged
};
struct ChampionSpec
{
    unsigned Alliance, Horde;
    std::string_view Script;
    ChampionRole Role;
};
inline constexpr std::array<ChampionSpec, 14> ChampionSpecs{{
    {34469, 34459, "npc_toc_druid", ChampionRole::Heal},
    {34470, 34444, "npc_toc_shaman", ChampionRole::Heal},
    {34465, 34445, "npc_toc_paladin", ChampionRole::Heal},
    {34466, 34447, "npc_toc_priest", ChampionRole::Heal},
    {34473, 34441, "npc_toc_shadow_priest", ChampionRole::Ranged},
    {34474, 34450, "npc_toc_warlock", ChampionRole::Ranged},
    {34468, 34449, "npc_toc_mage", ChampionRole::Ranged},
    {34467, 34448, "npc_toc_hunter", ChampionRole::Ranged},
    {34460, 34451, "npc_toc_boomkin", ChampionRole::Ranged},
    {34475, 34453, "npc_toc_warrior", ChampionRole::Melee},
    {34461, 34458, "npc_toc_dk", ChampionRole::Melee},
    {34472, 34454, "npc_toc_rogue", ChampionRole::Melee},
    {34463, 34455, "npc_toc_enh_shaman", ChampionRole::Melee},
    {34471, 34456, "npc_toc_retro_paladin", ChampionRole::Melee},
}};
inline ChampionRole ChampionType(unsigned entry, std::string_view script)
{
    for (auto const& spec : ChampionSpecs)
        if ((spec.Alliance == entry || spec.Horde == entry) && spec.Script == script)
            return spec.Role;
    return ChampionRole::Unknown;
}

struct EnemyChampion
{
    std::uint64_t Guid = 0;
    ChampionRole Role = ChampionRole::Unknown;
    unsigned Health = 0;
    unsigned Players = 0;
    unsigned HealerHealth = 101;
    bool Protected = false;
    bool Busy = false;
    bool Damaged = false;
};

// Respect a real player's current attack before applying a common
// execute / healer / melee policy. Never redirect onto a breakable CC.
inline bool PreferFocus(EnemyChampion const& a, EnemyChampion const& b)
{
    if (!a.Guid || a.Role == ChampionRole::Unknown || a.Protected || a.Health > 100)
        return false;
    if (!b.Guid)
        return true;
    if (a.Players != b.Players)
        return a.Players > b.Players;
    if ((a.Health <= 15) != (b.Health <= 15))
        return a.Health <= 15;
    if (a.Role != b.Role)
        return a.Role < b.Role;
    return a.Health != b.Health ? a.Health < b.Health : a.Guid < b.Guid;
}

inline unsigned PeelPriority(EnemyChampion const& enemy, std::uint64_t focus)
{
    if (!focus || !enemy.Guid || enemy.Guid == focus || enemy.Role == ChampionRole::Unknown || enemy.Protected ||
        enemy.Busy || enemy.Players)
        return 0;
    if (enemy.HealerHealth <= 40)
        return 1;
    if (enemy.HealerHealth <= 100 && enemy.Role == ChampionRole::Melee)
        return 2;
    if (enemy.Role == ChampionRole::Heal)
        return 3;
    return enemy.HealerHealth <= 100 ? 4 : 0;
}

struct Controller
{
    std::uint64_t Guid = 0;
    unsigned Spell = 0;
    unsigned CastMs = 0;
    bool Stun = false;
};

inline bool PreferControl(EnemyChampion const& enemy, Controller const& a, Controller const& b)
{
    if (!a.Guid || !a.Spell || (enemy.Damaged && !a.Stun))
        return false;
    if (!b.Guid)
        return true;
    if (a.Stun != b.Stun)
        return enemy.HealerHealth <= 100 ? a.Stun : !a.Stun;
    return a.CastMs != b.CastMs ? a.CastMs < b.CastMs : a.Guid < b.Guid;
}

// SpellDifficulty 811/812/824/825/829/870. These are native direct heals,
// not the instant HoTs or the priest's Mana Burn.
inline constexpr std::array<std::array<unsigned, 4>, 6> ChampionHeals{{{66066, 67965, 67966, 67967},
                                                                       {66067, 67968, 67969, 67970},
                                                                       {66113, 68008, 68009, 68010},
                                                                       {66112, 68011, 68012, 68013},
                                                                       {66104, 68023, 68024, 68025},
                                                                       {66055, 68115, 68116, 68117}}};
inline bool ChampionHeal(unsigned id, unsigned difficulty)
{
    return difficulty < 4 && std::any_of(ChampionHeals.begin(), ChampionHeals.end(),
                                         [&](auto const& row) { return row[difficulty] == id; });
}
// SpellDifficulty 881. AfterDispel in boss_faction_champions.cpp
// triggers 65813 on the dispeller (damage and a five-second silence).
inline constexpr std::array<unsigned, 4> Affliction{65812, 68154, 68155, 68156};
inline bool Backlash(bool partyPlayer, bool magic, unsigned aura, unsigned difficulty)
{
    return partyPlayer && magic && difficulty < Affliction.size() && Affliction[difficulty] == aura;
}
// boss_twin_valkyr.cpp: the active vortex shares its colour with the
// absorbing essence. Taking a new essence removes the opposite one and
// the Touch of its OWN colour. Keep a safe choice after the special.
enum class Colour
{
    None,
    Light,
    Dark
};
inline Colour ColourOf(bool light, bool dark)
{
    if (light == dark)
        return Colour::None;
    return light ? Colour::Light : Colour::Dark;
}
inline Colour Opposite(Colour colour) { return ColourOf(colour == Colour::Dark, colour == Colour::Light); }

struct TwinState
{
    Colour Essence, Vortex, Touch, Pact, Tank, Initial;
};

inline Colour Desired(TwinState const& state)
{
    if (state.Vortex != Colour::None)
        return state.Vortex;
    if (state.Touch != Colour::None)
        return state.Touch;
    if (state.Tank != Colour::None)
        return state.Tank;
    if (state.Pact != Colour::None)
        return Opposite(state.Pact);
    return state.Essence != Colour::None ? state.Essence : state.Initial;
}

inline Colour TwinTarget(TwinState const& state)
{
    if (state.Tank != Colour::None)
        return state.Tank;
    if (state.Pact != Colour::None)
        return state.Pact;
    return Opposite(state.Essence);
}

inline bool MayLeavePosition(TwinState const& state)
{
    // Do not drag a boss across the room or spend the shield window
    // running to a distant essence. Nearby clicks are still available.
    return state.Tank == Colour::None &&
           (state.Pact == Colour::None || state.Touch != Colour::None || state.Vortex != Colour::None);
}
inline bool PactKick(bool casting, bool shield) { return casting && !shield; }

inline bool EssenceRecord(unsigned entry, unsigned spell, unsigned flags, unsigned user)
{
    return flags == 3 && !user && ((entry == 34567 && spell == 65684) || (entry == 34568 && spell == 65686));
}
// boss_anubarak_trial.cpp spell_gen_leeching_swarm_aura. The
// native damage event, not this forecast, determines the boss heal.
inline unsigned SwarmTick(unsigned health, unsigned percent)
{
    return percent && percent <= 100 ? std::max(250u, static_cast<unsigned>(std::uint64_t(health) * percent / 100)) : 0;
}

// Include a simultaneous drain before each Cold hit. Read the actual
// effect amount and timers, not a phase inferred from boss health.
inline unsigned ColdNeed(unsigned health, int frost, int next, int duration, int swarm, int drain)
{
    if (!health || frost <= 0 || frost > 100000 || next < 0 || next > 3000 || next > duration || swarm < 0 ||
        swarm > 100 || (swarm && (drain < 0 || drain > 1000)))
        return 0;
    auto remaining = health;
    if (swarm)
        for (int t = drain; t <= next; t += 1000)
        {
            auto amount = SwarmTick(remaining, swarm);
            remaining = remaining > amount ? remaining - amount : 0;
        }
    auto reserve = static_cast<unsigned>(frost) + 1u;
    if (swarm)
        reserve += 250;
    return reserve > remaining ? reserve - remaining : 0;
}

inline bool NeedSphere(bool heroic, bool swarm, bool falling, unsigned patches, bool split = false)
{
    return !swarm && !falling && patches < (heroic && !split ? 1u : 2u);
}

// Pursuing Spikes checks 8 yd from a sphere. Aim beyond the landed
// patch, not at the spike or at a floating/falling sphere. The 6 yd
// Impale radius is not a stand point.
inline std::optional<std::array<float, 2>> BeyondIce(float sx, float sy, float ix, float iy)
{
    float dx = ix - sx, dy = iy - sy, distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance <= 8.0f || distance > 150)
        return {};
    return std::array{ix + dx * 10.0f / distance, iy + dy * 10.0f / distance};
}

inline bool HoldsLane(float sx, float sy, float x, float y, float ix, float iy)
{
    return std::isfinite(sx) && std::isfinite(sy) && std::isfinite(x) && std::isfinite(y) && std::isfinite(ix) &&
           std::isfinite(iy) && std::hypot(sx - x, sy - y) > 9 &&
           PoolSegment(sx - ix, sy - iy, x - ix, y - iy) < 6.0f && (x - ix) * (sx - ix) + (y - iy) * (sy - iy) < 0;
}

inline int BurrowerSlot(unsigned index, unsigned tanks)
{
    return tanks == 1 || tanks == 2 ? static_cast<int>(index % tanks) : -1;
}

inline int AnubRank(unsigned entry, bool underground, bool swarm, bool controlled, bool healer)
{
    if (entry == 34605)
        return healer ? 1 : (underground ? 2 : 3);
    if (entry == 34607 && controlled)
        return swarm ? 4 : 2;
    if (entry == 34564 && controlled && !underground)
        return swarm ? 2 : 4;
    return 0;
}
}  // namespace Tocr

class TocrStrategy : public Strategy
{
public:
    explicit TocrStrategy(PlayerbotAI* ai) : Strategy(ai) {}
    std::string const getName() override { return "wotlk-tocr"; }
    void InitTriggers(std::vector<TriggerNode*>& triggers) override;
    void InitMultipliers(std::vector<Multiplier*>& multipliers) override;
};

class TocrRiderTrigger : public Trigger
{
public:
    explicit TocrRiderTrigger(PlayerbotAI* ai) : Trigger(ai, "tocr snobold") {}
    bool IsActive() override;
};

class TocrRiderAction : public AttackAction
{
public:
    explicit TocrRiderAction(PlayerbotAI* ai) : AttackAction(ai, "tocr rescue carrier") {}
    Unit* GetTarget() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

class TocrImpaleTrigger : public Trigger
{
public:
    explicit TocrImpaleTrigger(PlayerbotAI* ai) : Trigger(ai, "tocr impale") {}
    bool IsActive() override;
};

class TocrGormokAction : public Action
{
public:
    explicit TocrGormokAction(PlayerbotAI* ai) : Action(ai, "tocr swap gormok") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool isPossible() override;
    bool Execute(Event event) override;
};

class TocrChargeTrigger : public Trigger
{
public:
    explicit TocrChargeTrigger(PlayerbotAI* ai) : Trigger(ai, "tocr charge") {}
    bool IsActive() override;
};

class TocrDodgeAction : public MovementAction
{
public:
    explicit TocrDodgeAction(PlayerbotAI* ai) : MovementAction(ai, "tocr dodge icehowl") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

class TocrBeastsMultiplier : public Multiplier
{
public:
    explicit TocrBeastsMultiplier(PlayerbotAI* ai) : Multiplier(ai, "tocr beasts") {}
    float GetValue(Action* action) override;
};

class TocrWormTrigger : public Trigger
{
public:
    TocrWormTrigger(PlayerbotAI* ai, bool move) : Trigger(ai, move ? "tocr worm hazard" : "tocr worms"), movement(move)
    {
    }
    bool IsActive() override;

private:
    bool movement;
};

class TocrWormMoveAction : public MovementAction
{
public:
    explicit TocrWormMoveAction(PlayerbotAI* ai) : MovementAction(ai, "tocr worm positioning") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

class TocrWormAction : public AttackAction
{
public:
    explicit TocrWormAction(PlayerbotAI* ai) : AttackAction(ai, "tocr worm target") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

enum class DemonJob
{
    Interrupt,
    Support,
    Move,
    Add
};

class TocrDemonTrigger : public Trigger
{
public:
    TocrDemonTrigger(PlayerbotAI* ai, std::string name, DemonJob task) : Trigger(ai, name, 0), job(task) {}
    bool IsActive() override;

private:
    DemonJob job;
};

class TocrDemonCastAction : public Action
{
public:
    TocrDemonCastAction(PlayerbotAI* ai, std::string name, bool kick) : Action(ai, name), interrupt(kick) {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool Execute(Event event) override;

private:
    bool interrupt;
};

class TocrDemonMoveAction : public MovementAction
{
public:
    explicit TocrDemonMoveAction(PlayerbotAI* ai) : MovementAction(ai, "tocr escape flame") {}
    bool isUseful() override;
    bool Execute(Event event) override;
};

class TocrDemonAddAction : public AttackAction
{
public:
    explicit TocrDemonAddAction(PlayerbotAI* ai) : AttackAction(ai, "tocr stop adds") {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool Execute(Event event) override;
};

enum class ChampionTask
{
    Kick,
    Peel,
    Focus
};

class TocrChampionTrigger : public Trigger
{
public:
    TocrChampionTrigger(PlayerbotAI* ai, std::string name, ChampionTask task) : Trigger(ai, name), job(task) {}
    bool IsActive() override;

private:
    ChampionTask job;
};

class TocrChampionAction : public AttackAction
{
public:
    TocrChampionAction(PlayerbotAI* ai, std::string name, ChampionTask task) : AttackAction(ai, name), job(task) {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool Execute(Event event) override;

private:
    ChampionTask job;
};

enum class TrialJob
{
    Essence,
    Pact,
    Twin,
    Spike,
    Strike,
    Sphere,
    Cold,
    Burrow
};

class TocrTrialTrigger : public Trigger
{
public:
    TocrTrialTrigger(PlayerbotAI* ai, std::string name, TrialJob task) : Trigger(ai, name), job(task) {}
    bool IsActive() override;

private:
    TrialJob job;
};
class TocrTrialAction : public AttackAction
{
public:
    TocrTrialAction(PlayerbotAI* ai, std::string name, TrialJob task) : AttackAction(ai, name), job(task) {}
    Unit* GetTarget() override;
    uint32 GetSupportSpellId() override;
    bool isUseful() override;
    bool Execute(Event event) override;

private:
    TrialJob job;
};

class TocrTriggers : public NamedObjectContext<Trigger>
{
public:
    TocrTriggers()
    {
        creators["tocr spike pursuit"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr spike pursuit", TrialJob::Spike); };
        creators["tocr shadow strike"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr shadow strike", TrialJob::Strike); };
        creators["tocr frost supply"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr frost supply", TrialJob::Sphere); };
        creators["tocr penetrating cold"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr penetrating cold", TrialJob::Cold); };
        creators["tocr anub formation"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr anub formation", TrialJob::Burrow); };
        creators["tocr twin essence"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr twin essence", TrialJob::Essence); };
        creators["tocr twin pact"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr twin pact", TrialJob::Pact); };
        creators["tocr twin focus"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrTrialTrigger(ai, "tocr twin focus", TrialJob::Twin); };
        creators["tocr champion heal"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrChampionTrigger(ai, "tocr champion heal", ChampionTask::Kick); };
        creators["tocr champion pressure"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrChampionTrigger(ai, "tocr champion pressure", ChampionTask::Peel); };
        creators["tocr champion target"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrChampionTrigger(ai, "tocr champion target", ChampionTask::Focus); };
        creators["tocr fel fireball"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrDemonTrigger(ai, "tocr fel fireball", DemonJob::Interrupt); };
        creators["tocr nether power or flesh"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrDemonTrigger(ai, "tocr nether power or flesh", DemonJob::Support); };
        creators["tocr legion flame"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrDemonTrigger(ai, "tocr legion flame", DemonJob::Move); };
        creators["tocr demon adds"] = [](PlayerbotAI* ai) -> Trigger*
        { return new TocrDemonTrigger(ai, "tocr demon adds", DemonJob::Add); };
        creators["tocr worms"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrWormTrigger(ai, false); };
        creators["tocr worm hazard"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrWormTrigger(ai, true); };
        creators["tocr impale"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrImpaleTrigger(ai); };
        creators["tocr charge"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrChargeTrigger(ai); };
        creators["tocr snobold"] = [](PlayerbotAI* ai) -> Trigger* { return new TocrRiderTrigger(ai); };
    }
};
class TocrActions : public NamedObjectContext<Action>
{
public:
    TocrActions()
    {
        creators["tocr guide spike"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr guide spike", TrialJob::Spike); };
        creators["tocr stop shadow strike"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr stop shadow strike", TrialJob::Strike); };
        creators["tocr drop sphere"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr drop sphere", TrialJob::Sphere); };
        creators["tocr heal cold"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr heal cold", TrialJob::Cold); };
        creators["tocr fight burrowers"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr fight burrowers", TrialJob::Burrow); };
        creators["tocr change essence"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr change essence", TrialJob::Essence); };
        creators["tocr interrupt pact"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr interrupt pact", TrialJob::Pact); };
        creators["tocr attack twin"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrTrialAction(ai, "tocr attack twin", TrialJob::Twin); };
        creators["tocr deny champion heal"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrChampionAction(ai, "tocr deny champion heal", ChampionTask::Kick); };
        creators["tocr control champion"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrChampionAction(ai, "tocr control champion", ChampionTask::Peel); };
        creators["tocr focus champion"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrChampionAction(ai, "tocr focus champion", ChampionTask::Focus); };
        creators["tocr interrupt fireball"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrDemonCastAction(ai, "tocr interrupt fireball", true); };
        creators["tocr assist jaraxxus"] = [](PlayerbotAI* ai) -> Action*
        { return new TocrDemonCastAction(ai, "tocr assist jaraxxus", false); };
        creators["tocr escape flame"] = [](PlayerbotAI* ai) -> Action* { return new TocrDemonMoveAction(ai); };
        creators["tocr stop adds"] = [](PlayerbotAI* ai) -> Action* { return new TocrDemonAddAction(ai); };
        creators["tocr worm target"] = [](PlayerbotAI* ai) -> Action* { return new TocrWormAction(ai); };
        creators["tocr worm positioning"] = [](PlayerbotAI* ai) -> Action* { return new TocrWormMoveAction(ai); };
        creators["tocr swap gormok"] = [](PlayerbotAI* ai) -> Action* { return new TocrGormokAction(ai); };
        creators["tocr dodge icehowl"] = [](PlayerbotAI* ai) -> Action* { return new TocrDodgeAction(ai); };
        creators["tocr rescue carrier"] = [](PlayerbotAI* ai) -> Action* { return new TocrRiderAction(ai); };
    }
};

#endif

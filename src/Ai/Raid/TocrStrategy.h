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
#include <vector>

#include "AttackAction.h"
#include "MovementActions.h"
#include "Multiplier.h"
#include "NamedObjectContext.h"
#include "Strategy.h"
#include "Trigger.h"

namespace Tocr
{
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

// NPCs summoned by Jaraxxus or his two spawners. Only heroic spawners
// persist beyond their original fixed duration. Native attack flags still win.
inline unsigned AddPriority(unsigned entry, bool heroic, bool tank, bool controlled)
{
    if (entry == 34825 || entry == 34813)
        return heroic && !tank ? (entry == 34825 ? 1u : 2u) : 0u;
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

class TocrTriggers : public NamedObjectContext<Trigger>
{
public:
    TocrTriggers()
    {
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

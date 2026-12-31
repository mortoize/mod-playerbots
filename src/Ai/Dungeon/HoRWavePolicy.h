/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HOR_WAVE_POLICY_H
#define PLAYERBOTS_HOR_WAVE_POLICY_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace HoRWave
{
// halls_of_reflection.h, instance_halls_of_reflection.cpp::StartNextWave.
// Boss waves 5 and 10, reset, hallucination and the chase have separate mechanics.
inline constexpr std::uint32_t WaveNumber = 8;
inline bool Active(std::uint32_t wave) { return (wave >= 1 && wave <= 4) || (wave >= 6 && wave <= 9); }

// db_world creature.sql (map 668, mask 3) and creature_template.ScriptName.
// Spawn order is not wave order. The instance chooses live members itself.
inline std::string_view Script(std::uint32_t entry, std::uint32_t spawn)
{
    if (entry == 38177 && spawn >= 1971985 && spawn <= 1971990)
        return "npc_shadowy_mercenary";
    if (entry == 38173 && spawn >= 1971991 && spawn <= 1972000)
        return "npc_spectral_footman";
    if (entry == 38176 && spawn >= 1972001 && spawn <= 1972006)
        return "npc_tortured_rifleman";
    if (entry == 38175 && spawn >= 1972007 && spawn <= 1972012)
        return "npc_ghostly_priest";
    if (entry == 38172 && spawn >= 1972013 && spawn <= 1972018)
        return "npc_phantom_mage";
    return {};
}

// halls_of_reflection.cpp, SpellDifficulty.dbc 2159, 2141, 2140, 2139.
// The native priest retries Dark Mending after 3s when nobody qualifies.
// Observe the cast itself. Shoot 72208/72211 has prevention type 2.
inline unsigned InterruptRank(std::uint32_t entry, std::uint32_t spell, bool heroic)
{
    // SpellDifficulty.dbc 1583/1585. Curse of Doom 70144/70183 is instant.
    if (entry == 36941)
        return spell == (heroic ? 70184u : 70145u) ? 4 : spell == (heroic ? 70182u : 70080u) ? 2 : 0;
    if (entry == 38175)
        return spell == (heroic ? 72324u : 72322u) ? 5 : spell == 72321 ? 4 : 0;
    if (entry != 38172)
        return 0;
    if (spell == (heroic ? 72170u : 72169u))
        return 3;
    if (spell == (heroic ? 72167u : 72166u))
        return 2;
    return spell == (heroic ? 72164u : 72163u) ? 1 : 0;
}

inline unsigned FocusRank(std::uint32_t entry, unsigned cast, bool attacksHealer)
{
    if (entry == 38175)
        return cast == 5 ? 7 : 6;
    if (entry != 38172 && entry != 38177 && entry != 38176 && entry != 38173)
        return 0;
    if (attacksHealer)
        return 5;
    return entry == 38172 ? 4 : entry == 38177 ? 3 : entry == 38176 ? 2 : 1;
}

// A configured or human order is a constraint, never permission to
// attack a dormant or crowd-controlled actor.
inline bool MayFocus(std::uint64_t guid, bool controlled, bool humanLed, std::uint64_t order)
{
    return guid && !controlled && (order ? guid == order : !humanLed);
}

// Emergency triage overrides routine pressure. Yield to another direct
// heal outside the critical range; the class healer retains normal care.
inline unsigned HealRank(float health, bool underAttack, bool periodic, bool incoming)
{
    if (!std::isfinite(health) || health <= 0 || health > 100 || (incoming && health > 25))
        return 0;
    if (health <= 30)
        return 3;
    if (health <= 50 && (underAttack || periodic))
        return 2;
    return health <= 65 && underAttack && periodic ? 1 : 0;
}

// halls_of_reflection.h::Data and instance_halls_of_reflection.cpp::StartNextWave.
// The wave number persists during the 8s activation delay and after Falric dies.
inline constexpr std::uint32_t Falric = 38112;
inline constexpr std::uint32_t Marwyn = 38113;
inline constexpr std::uint32_t Despair = 72426;
inline constexpr std::uint32_t Well = 72362;
inline bool BossWindow(std::uint32_t wave, std::uint32_t entry, std::uint32_t spawn, bool inProgress, bool falricDone)
{
    if (!inProgress)
        return false;
    return (wave == 5 && !falricDone && entry == Falric && spawn == 1971983) ||
           (wave == 10 && falricDone && entry == Marwyn && spawn == 1971984);
}

// boss_marwyn.cpp::spell_hor_shared_suffering_aura redistributes remaining ticks
// on AURA_REMOVE_BY_ENEMY_SPELL. Unit::RemoveAurasDueToSpellByDispel uses that mode.
inline bool ProtectShared(bool magicDispel, bool mass, bool onTarget, bool onParty)
{
    return magicDispel && (mass ? onParty : onTarget);
}

inline bool NeedsWellExit(float radius, float distance, float height, int remaining)
{
    return radius > 0 && radius <= 5 && distance >= 0 && distance <= radius + 0.5f && std::abs(height) <= 2 &&
           remaining > 0;
}

inline bool SafeExit(float radius, float initial, float finalDistance, float length, float vertical)
{
    return radius > 0 && radius <= 5 && initial >= 0 && initial <= radius + 0.5f && finalDistance >= radius + 1.5f &&
           finalDistance <= radius + 4 && length > 0 && length <= 8 && std::abs(vertical) <= 1.5f;
}

inline unsigned CleanseRank(bool falric, bool healer, bool victim, bool suffering, int duration, bool pending,
                            bool rescueNeeded)
{
    if (duration <= 0 || pending || rescueNeeded)
        return 0;
    if (falric ? healer : suffering)
        return 3;
    return victim ? 2 : 1;
}

// Pressure thresholds are tactical, not guarantees of survival. Use native
// current health after Corrupted Flesh and the current aura, never a timer.
inline unsigned BossHealRank(float health, bool victim, bool suffering, bool flesh, bool vulnerable, bool horror,
                             unsigned hopelessness, bool incoming)
{
    if (!std::isfinite(health) || health <= 0 || health > 100 || (incoming && health > 25))
        return 0;
    if (health <= 30)
        return 5;
    if ((suffering && flesh && health <= 85) || (victim && flesh && health <= 75) || (horror && health <= 65))
        return 4;
    if ((suffering && health <= 75) || (victim && vulnerable && health <= 70) || health <= 45)
        return 3;
    if ((victim && health <= 60) || (hopelessness >= 2 && health <= 70))
        return 2;
    return (hopelessness || flesh || vulnerable) && health <= 55 ? 1 : 0;
}

// halls_of_reflection.h::Data. DATA_LK_BATTLE is not returned by GetData.
// DATA_SYLVANAS_PART2 is the GUID slot for both teams after UpdateEntry.
inline constexpr std::uint32_t PursuerSlot = 2;
inline constexpr std::uint32_t EscortSlot = 22;
inline constexpr std::uint32_t Pursuer = 36954;
inline constexpr std::uint32_t Ghoul = 36940;
inline constexpr std::uint32_t Witch = 36941;
inline constexpr std::uint32_t Abomination = 37069;

inline bool EscapeWindow(bool marwynDone, bool active, unsigned wave, bool alive, bool harvest)
{
    return marwynDone && active && !wave && alive && !harvest;
}

inline bool OriginalEscort(std::uint32_t entry, std::uint32_t spawn, bool alliance)
{
    return spawn == 1972026 && entry == (alliance ? 36955u : 37554u);
}

// npc_hor_lich_king::JustSummoned assigns PathWaypoints[WP_STOP[1..4]].
// Confirm that home, not the current coordinates of the moving creature.
inline bool WallHome(float x, float y, float z)
{
    auto near = [&](float cx, float cy, float cz) { return std::hypot(x - cx, y - cy, z - cz) <= 0.5f; };
    return near(5558.183f, 2103.951f, 731.263f) || near(5513.573f, 1996.611f, 735.116f) ||
           near(5456.632f, 1902.801f, 747.221f) || near(5340.560f, 1772.791f, 766.478f);
}

// Spell.dbc: 69818 triggers 69817, and 69836/69835 are direct. SummonProperties
// row 64 goes through Spell::EffectSummonType::summonWild. WorldObject::SummonCreature
// passes zero as the created-by spell. Require the original summoner, AI and wall home.
inline std::string_view EscapeSummon(std::uint32_t entry, std::uint32_t spell, std::uint64_t caster, std::uint64_t king)
{
    if (!king || caster != king || spell)
        return {};
    if (entry == Ghoul)
        return "npc_hor_raging_ghoul";
    if (entry == Witch)
        return "npc_hor_risen_witch_doctor";
    if (entry == Abomination)
        return "npc_hor_lumbering_abomination";
    return {};
}

// npc_hor_lich_king::EVENT_LK_CHECK_COMBAT uses a signed coordinate sum.
// This is distinct from the 10 yd winter pulse and the 12.5 yd capture check.
inline bool ZapRisk(float dx, float dy) { return dx + dy > 20.0f; }

inline bool CaptureRisk(bool winter, float escortX, float distance)
{
    return winter && escortX < 5575 && distance <= 12.5f;
}

inline bool SafeSummonPosition(bool winter, float distance, float dx, float dy)
{
    return !winter ||
           (std::isfinite(distance) && distance >= 14 && std::isfinite(dx) && std::isfinite(dy) && dx + dy <= 15);
}

inline bool EscortMove(float distance, bool danger, bool humanLed, bool hasLivingLeader, bool stay)
{
    return !stay && std::isfinite(distance) && distance > (danger ? 3.0f : 9.0f) && (!humanLed || hasLivingLeader);
}

// The player can start inside the pulse. Permit only outward recovery in that case.
// For a healthy start also check the interior minimum of every proposed path segment.
inline bool EscapeSegment(float ax, float ay, float bx, float by)
{
    if (!std::isfinite(ax) || !std::isfinite(ay) || !std::isfinite(bx) || !std::isfinite(by))
        return false;
    float dx = bx - ax, dy = by - ay;
    float square = dx * dx + dy * dy;
    float dot = ax * dx + ay * dy;
    float t = square > 0 ? std::clamp(-dot / square, 0.0f, 1.0f) : 0;
    float closest = std::hypot(ax + t * dx, ay + t * dy);
    if (closest + 0.01f < std::min(13.0f, std::hypot(ax, ay)))
        return false;
    return bx + by <= std::max(15.0f, ax + ay);
}

inline unsigned EscapePriority(unsigned entry, bool healer, bool tank, bool loose, bool volley)
{
    if (entry != Ghoul && entry != Witch && entry != Abomination)
        return 0;
    if (tank && loose)
        return healer ? 9 : entry == Abomination ? 8 : 7;
    if (entry == Witch && volley)
        return 6;
    if (healer)
        return 5;
    return entry == Witch ? 4 : entry == Abomination ? 3 : 2;
}

// Save a threatened healer before a damage dealer. Witch doctors stay
// on the interrupt path. Never compete with a taunt or a human order.
inline unsigned EscapePickupRank(unsigned entry, std::uint64_t guid, bool healer, bool meleeVictim, bool covered,
                                 bool controlled, bool humanLed, std::uint64_t order)
{
    if ((entry != Ghoul && entry != Abomination) || !meleeVictim || covered ||
        !MayFocus(guid, controlled, humanLed, order))
        return 0;
    return EscapePriority(entry, healer, true, true, false);
}

struct Priority
{
    std::uint64_t Guid = 0;
    unsigned Rank = 0;
    std::uint32_t Urgency = 0;  // Lower remaining cast time or health wins ties.

    bool Better(Priority const& other) const
    {
        if (!Guid || !Rank)
            return false;
        if (Rank != other.Rank)
            return Rank > other.Rank;
        if (Urgency != other.Urgency)
            return Urgency < other.Urgency;
        return Guid < other.Guid;
    }
};
}  // namespace HoRWave

#endif

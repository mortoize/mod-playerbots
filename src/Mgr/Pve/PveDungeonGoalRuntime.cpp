/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cmath>

#include "Creature.h"
#include "GameTime.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PveDungeonGoals.h"
#include "PveOpeningPackGoals.h"
#include "PveOrderedPackGoals.h"
#include "SpellAuraEffects.h"
#include "SupportAttackInterval.h"
#include "TemporarySummon.h"

namespace PlayerbotPve
{
namespace
{
std::optional<std::vector<PveNativeAnchorObservation>> ObserveAnchors(Map& map,
                                                                      std::span<PveNativeSpawnAnchor const> anchors,
                                                                      std::uint32_t phase,
                                                                      std::uint32_t transformedEntry = 0)
{
    if (!map.GetInstanceId() || !phase || anchors.empty() || anchors.size() > 8)
        return std::nullopt;
    std::vector<PveNativeAnchorObservation> result;
    for (auto const& anchor : anchors)
    {
        auto const* data = sObjectMgr->GetCreatureData(anchor.Spawn);
        if (!data || !data->dbData || data->mapid != map.GetId() || data->id != anchor.Entry ||
            map.GetDifficulty() > 1 || !(data->spawnMask & (1u << map.GetDifficulty())))
            return std::nullopt;
        Creature* found = nullptr;
        auto range = map.GetCreatureBySpawnIdStore().equal_range(anchor.Spawn);
        std::size_t visited = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (++visited > 8)
                return std::nullopt;
            auto* creature = it->second;
            if (!creature || creature->GetMap() != &map || !creature->IsInWorld() ||
                !(creature->GetPhaseMask() & phase))
                continue;
            if (found || creature->GetSpawnId() != anchor.Spawn || creature->GetCreatureData() != data ||
                (creature->GetEntry() != anchor.Entry &&
                 (!transformedEntry || creature->GetEntry() != transformedEntry)))
                return std::nullopt;
            found = creature;
        }
        if (!found || !std::isfinite(found->GetPositionX()) || !std::isfinite(found->GetPositionY()) ||
            !std::isfinite(found->GetPositionZ()))
            return std::nullopt;  // Missing/unloaded or ambiguous is not a fabricated anchor or defeated boss.
        result.push_back({anchor,
                          found->GetGUID().GetRawValue(),
                          found->GetPhaseMask(),
                          {found->GetPositionX(), found->GetPositionY(), found->GetPositionZ()},
                          MonotonicNow(),
                          found->IsAlive(),
                          found->isTargetableForAttack()});
    }
    return result;
}

// Paired pit_of_saron.h and instance_pit_of_saron.cpp register Rimefang (14)
// and Tyrannus (15). vehicle_template_accessory.sql and Vehicle::InstallAccessory
// establish the actual summoner. The RP actor and an unrelated 36658 both fail.
std::optional<std::vector<PveNativeAnchorObservation>> ObserveTyrannus(Map& map, InstanceScript& instance,
                                                                       std::uint32_t phase)
{
    constexpr std::array<PveNativeSpawnAnchor, 1> rimefang{{{36661, 202135}}};
    auto mount = ObserveAnchors(map, rimefang, phase);
    if (!mount || !mount->front().Alive || instance.GetGuidData(14).GetRawValue() != mount->front().Guid)
        return std::nullopt;
    auto* boss = map.GetCreature(instance.GetGuidData(15));
    auto* summon = boss ? boss->ToTempSummon() : nullptr;
    if (!summon || summon->GetSummonerGUID().GetRawValue() != mount->front().Guid || boss->GetEntry() != 36658 ||
        boss->GetSpawnId() || boss->FindMap() != &map || !boss->IsInWorld() || boss->IsDuringRemoveFromWorld() ||
        !(boss->GetPhaseMask() & mount->front().Phase & phase) || boss->GetScriptName() != "boss_tyrannus" ||
        !boss->IsAIEnabled || !boss->AI() || boss->IsControlledByPlayer() || boss->GetCharmerGUID() ||
        !std::isfinite(boss->GetPositionX()) || !std::isfinite(boss->GetPositionY()) ||
        !std::isfinite(boss->GetPositionZ()))
        return std::nullopt;
    // No DB spawn ID for the accessory. A seated or hidden actor is not a pull target.
    bool targetable = boss->IsAlive() && boss->IsVisible() && !boss->GetVehicle() && !boss->IsImmuneToPC() &&
                      boss->isTargetableForAttack();
    return std::vector<PveNativeAnchorObservation>{{{36658, 0},
                                                    boss->GetGUID().GetRawValue(),
                                                    boss->GetPhaseMask(),
                                                    {boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ()},
                                                    MonotonicNow(),
                                                    boss->IsAlive(),
                                                    targetable}};
}
}  // namespace

std::optional<std::vector<PveNativeAnchorObservation>> ObservePveDungeonGoalAnchors(Map& map,
                                                                                    std::uint32_t profileVersion,
                                                                                    std::uint16_t goal,
                                                                                    std::uint32_t phase)
{
    auto* instanceMap = map.ToInstanceMap();
    auto* instance = instanceMap ? instanceMap->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    auto goals = FindPveDungeonEncounterGoals(map.GetId(), profileVersion);
    auto selected = std::find_if(goals.begin(), goals.end(), [&](auto const& value) { return value.Id == goal; });
    if (!content || content->ProfileVersion != profileVersion || selected == goals.end() ||
        selected->Anchors.size() > 2)
        return std::nullopt;
    if (selected->Source == PveDungeonGoalSource::Tyrannus)
        return ObserveTyrannus(map, *instance, phase);
    bool svala = map.GetId() == 575 && selected->Selector == "DATA_SVALA_SORROWGRAVE";
    auto anchors = ObserveAnchors(map, selected->Anchors, phase, svala ? 26668u : 0u);
    if (!anchors || map.GetId() == 574)
        return anchors;
    for (auto& observed : *anchors)
    {
        auto* creature = map.GetCreature(ObjectGuid(observed.Guid));
        if (!creature || creature->IsDuringRemoveFromWorld() || creature->IsControlledByPlayer() ||
            creature->GetCharmerGUID() || creature->GetOwnerGUID())
            return std::nullopt;
        observed.Targetable = observed.Targetable && observed.Alive &&
                              selected->Source == PveDungeonGoalSource::Spawn && creature->IsVisible() &&
                              !creature->IsImmuneToPC() && !creature->GetVehicle() &&
                              (!svala || creature->GetEntry() == 26668);
    }
    return anchors;
}

std::optional<PveOrderedPackSnapshot> ObservePveOrderedPackGoals(Map& map, std::uint32_t version, std::uint32_t phase)
{
    auto* instanceMap = map.ToInstanceMap();
    auto* instance = instanceMap ? instanceMap->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    auto goals = FindPveOrderedPackGoals(map.GetId(), version);
    if (!content || content->ProfileVersion != version || goals.empty() || goals.size() > 8 || map.GetDifficulty() > 1)
        return std::nullopt;
    PveOrderedPackSnapshot result;
    result.Content = std::move(*content);
    result.Instance = map.GetInstanceId();
    result.Phase = phase;
    result.Difficulty = map.GetDifficulty();
    if (!result.Instance || !phase)
        return std::nullopt;
    for (auto const& goal : goals)
    {
        auto const& source = goal.Anchor;
        auto const* data = sObjectMgr->GetCreatureData(source.Spawn);
        if (!data || !data->dbData || data->mapid != map.GetId() || data->id != source.Entry ||
            !(data->spawnMask & (1u << map.GetDifficulty())) || !(data->phaseMask & phase) ||
            !std::isfinite(data->posX) || !std::isfinite(data->posY) || !std::isfinite(data->posZ) ||
            std::hypot(data->posX - goal.Home[0], data->posY - goal.Home[1], data->posZ - goal.Home[2]) > 0.1f)
            return std::nullopt;  // Native forge identity is derived from its original home.
        auto anchor = ObserveAnchors(map, std::span(&source, 1), phase);
        if (anchor)
        {
            result.Anchors.push_back(anchor->front());
            continue;
        }
        // Never hide ambiguous, out-of-phase or otherwise invalid loaded objects with a respawn record.
        auto range = map.GetCreatureBySpawnIdStore().equal_range(source.Spawn);
        if (range.first != range.second)
            return std::nullopt;
        auto nativeNow = GameTime::GetGameTime().count();
        auto respawnAt = map.GetCreatureRespawnTime(source.Spawn);
        if (nativeNow <= 0 || respawnAt <= 0)
            return std::nullopt;
        PveNativeRespawnObservation respawn{source, data->phaseMask, MonotonicNow(),
                                            static_cast<std::uint64_t>(nativeNow),
                                            static_cast<std::uint64_t>(respawnAt)};
        if (!IsPveNativeRespawnPending(respawn, MonotonicNow()))
            return std::nullopt;
        result.Respawns.push_back(respawn);
    }
    result.SampledAt = MonotonicNow();
    return result;
}

std::optional<PveOpeningPackSnapshot> ObservePveOpeningPackGoals(Map& map, std::uint32_t version, std::uint32_t phase)
{
    auto* native = map.ToInstanceMap();
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    auto members = FindPveOpeningPackMembers(map.GetId(), version);
    if (!content || content->ProfileVersion != version || members.empty() || !map.GetInstanceId() || !phase ||
        map.GetDifficulty() > 1)
        return std::nullopt;
    PveOpeningPackSnapshot result;
    result.Content = std::move(*content);
    result.Map = map.GetId();
    result.Instance = map.GetInstanceId();
    result.Phase = phase;
    result.Difficulty = map.GetDifficulty();
    for (auto const& member : members)
    {
        auto const& source = member.Source;
        auto const* data = sObjectMgr->GetCreatureData(source.Spawn);
        if (!data || !data->dbData || data->mapid != map.GetId() || data->id != source.Entry ||
            !(data->spawnMask & (1u << map.GetDifficulty())) || !(data->phaseMask & phase) ||
            !std::isfinite(data->posX) || !std::isfinite(data->posY) || !std::isfinite(data->posZ) ||
            std::hypot(data->posX - member.Home[0], data->posY - member.Home[1], data->posZ - member.Home[2]) > 0.1f)
            return std::nullopt;
        auto observed = ObserveAnchors(map, std::span(&source, 1), phase);
        if (observed)
        {
            auto* actor = map.GetCreature(ObjectGuid(observed->front().Guid));
            if (!actor || actor->IsControlledByPlayer() || actor->GetOwnerGUID() || actor->GetCharmerGUID() ||
                actor->GetTransport() || actor->GetVehicle())
                return std::nullopt;
            auto const& home = actor->GetHomePosition();
            if (!std::isfinite(home.GetPositionX()) || !std::isfinite(home.GetPositionY()) ||
                !std::isfinite(home.GetPositionZ()) ||
                std::hypot(home.GetPositionX() - member.Home[0], home.GetPositionY() - member.Home[1],
                           home.GetPositionZ() - member.Home[2]) > 0.1f)
                return std::nullopt;
            result.Anchors.push_back(observed->front());
            if (actor->IsAlive())
            {
                PveOpeningNpcCombatFact fact;
                fact.Guid = observed->front().Guid;
                fact.SampledAt = observed->front().SampledAt;
                fact.Level = actor->GetLevel();
                fact.Health = actor->GetHealth();
                fact.MaximumHealth = actor->GetMaxHealth();
                fact.SchoolMask = actor->GetMeleeDamageSchoolMask();
                fact.MinimumDamage = {actor->GetFloatValue(UNIT_FIELD_MINDAMAGE),
                                      actor->GetFloatValue(UNIT_FIELD_MINOFFHANDDAMAGE)};
                fact.MaximumDamage = {actor->GetFloatValue(UNIT_FIELD_MAXDAMAGE),
                                      actor->GetFloatValue(UNIT_FIELD_MAXOFFHANDDAMAGE)};
                fact.Offhand = actor->haveOffhandWeapon();
                for (std::uint8_t weapon = 0; weapon < fact.NativeResetIntervalMs.size(); ++weapon)
                    if (auto interval = ObserveSupportAttackInterval(*actor, weapon))
                    {
                        fact.NativeResetIntervalMs[weapon] = interval->ResetIntervalMs;
                        fact.NativeBaseIntervalMs[weapon] = interval->BaseIntervalMs;
                    }
                if (auto const* creatureTemplate = actor->GetCreatureTemplate())
                    fact.ParryHasteEnabled = !creatureTemplate->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN);
                fact.ArmorBaseline = actor->GetAuraEffectsByType(SPELL_AURA_MOD_TARGET_RESISTANCE).empty() &&
                                     actor->GetAuraEffectsByType(SPELL_AURA_MOD_ABILITY_IGNORE_TARGET_RESIST).empty();
                fact.ScheduledCasts = ObservePveNpcScheduledCasts(*actor, phase);
                fact.SecondWind = ObservePveUkGuardSecondWindStage(*actor);
                result.Combat.push_back(fact);
            }
            if (actor->IsInCombat())
                result.Engaged.push_back(observed->front().Guid);
            continue;
        }
        // A loaded-but-invalid or ambiguous actor cannot be hidden behind its respawn time.
        auto range = map.GetCreatureBySpawnIdStore().equal_range(source.Spawn);
        if (range.first != range.second)
            return std::nullopt;
        auto nativeNow = GameTime::GetGameTime().count();
        auto respawnAt = map.GetCreatureRespawnTime(source.Spawn);
        if (nativeNow <= 0 || respawnAt <= 0)
            return std::nullopt;
        PveNativeRespawnObservation respawn{source, data->phaseMask, MonotonicNow(),
                                            static_cast<std::uint64_t>(nativeNow),
                                            static_cast<std::uint64_t>(respawnAt)};
        if (!IsPveNativeRespawnPending(respawn, MonotonicNow()))
            return std::nullopt;
        result.Respawns.push_back(respawn);
    }
    result.SampledAt = MonotonicNow();
    return SelectPveOpeningPackGoal(result, result.SampledAt).State != PveObjectiveState::Unknown
               ? std::optional{std::move(result)}
               : std::nullopt;
}

}  // namespace PlayerbotPve

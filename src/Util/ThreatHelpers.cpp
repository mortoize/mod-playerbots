/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ThreatHelpers.h"

#include "Creature.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContent.h"
#include "PveContentCatalog.h"
#include "ThreatManager.h"

namespace
{

char LowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool EqualsIgnoringAsciiCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;

    for (size_t i = 0; i < a.size(); ++i)
    {
        if (LowerAscii(a[i]) != LowerAscii(b[i]))
            return false;
    }

    return true;
}

} // end anonymous namespace

Unit* FindThreatTarget(Player* bot, std::string_view name)
{
    if (name.empty() || !bot->GetGroup())
        return nullptr;

    for (auto const& [guid, ref] : bot->GetThreatMgr().GetThreatenedByMeList())
    {
        Unit* unit = ref->GetOwner();
        if (unit && EqualsIgnoringAsciiCase(unit->GetName(), name))
            return unit->IsInWorld() ? unit : nullptr;
    }

    return nullptr;
}

Unit* FindNativeEncounterSource(Player* bot, NativeEncounterThreatSource const& source)
{
    auto* map = bot ? bot->FindMap() : nullptr;
    auto* native = map ? map->ToInstanceMap() : nullptr;
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    auto const* profile = PlayerbotPve::FindPveContentProfile(source.Map);
    if (!bot || !map || !instance || !profile || !source.Entry || source.InstanceScript.empty() ||
        profile->NativeScript != source.InstanceScript || !PlayerbotPve::IsPveContentCoreCurrent() ||
        !map->GetInstanceId() || map->GetId() != source.Map || map->GetDifficulty() > 1 || !native->GetScriptId() ||
        sObjectMgr->GetScriptName(native->GetScriptId()) != source.InstanceScript || !bot->GetGroup() ||
        !bot->IsInWorld() || !bot->IsAlive() || bot->IsDuringRemoveFromWorld() || bot->IsBeingTeleported())
        return nullptr;
    Creature* selected = nullptr;
    ObjectGuid nativeGuid;
    if (source.Kind == NativeThreatSourceKind::Spawn)
    {
        auto const* data = source.Selector ? sObjectMgr->GetCreatureData(source.Selector) : nullptr;
        if (!data || !data->dbData || data->mapid != source.Map || data->id != source.Entry ||
            !(data->spawnMask & (1u << map->GetDifficulty())) || !(data->phaseMask & bot->GetPhaseMask()))
            return nullptr;
        auto range = map->GetCreatureBySpawnIdStore().equal_range(source.Selector);
        std::size_t visited = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (++visited > 8)
                return nullptr;
            auto* candidate = it->second;
            if (!candidate || candidate->FindMap() != map || !candidate->IsInWorld() || !candidate->InSamePhase(bot))
                continue;
            if (selected || candidate->GetSpawnId() != source.Selector || candidate->GetCreatureData() != data ||
                candidate->GetEntry() != source.Entry)
                return nullptr;
            selected = candidate;
        }
    }
    else if (source.Kind == NativeThreatSourceKind::InstanceGuid)
    {
        nativeGuid = instance->GetGuidData(source.Selector);  // Zero can be a valid original selector.
        selected = nativeGuid ? map->GetCreature(nativeGuid) : nullptr;
    }
    else
        return nullptr;
    if (!selected || selected->FindMap() != map || !selected->IsInWorld() || !selected->IsAlive() ||
        selected->GetEntry() != source.Entry || !selected->InSamePhase(bot) || !selected->isTargetableForAttack() ||
        !bot->IsValidAttackTarget(selected))
        return nullptr;
    if (source.Kind == NativeThreatSourceKind::InstanceGuid && instance->GetGuidData(source.Selector) != nativeGuid)
        return nullptr;
    return selected;
}

Unit* FindNativeThreatTarget(Player* bot, NativeEncounterThreatSource const& source)
{
    auto* selected = FindNativeEncounterSource(bot, source);
    if (!selected)
        return nullptr;
    auto const& threatened = bot->GetThreatMgr().GetThreatenedByMeList();
    auto found = threatened.find(selected->GetGUID());
    if (found == threatened.end() || !found->second || found->second->GetOwner() != selected)
        return nullptr;
    return selected;
}

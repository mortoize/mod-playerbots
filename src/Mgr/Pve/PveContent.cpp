/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveContent.h"

#include <algorithm>
#include <charconv>

#include "AreaDefines.h"
#include "GitRevision.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PveContentCatalog.h"
#include "PveDungeonGoals.h"

namespace PlayerbotPve
{
namespace
{
std::string_view NextToken(std::string_view& text)
{
    constexpr std::string_view whitespace = " \t\r\n";
    auto start = text.find_first_not_of(whitespace);
    if (start == std::string_view::npos)
    {
        text = {};
        return {};
    }
    text.remove_prefix(start);
    auto end = text.find_first_of(whitespace);
    auto token = text.substr(0, end);
    text.remove_prefix(token.size());
    return token;
}
}  // namespace

bool IsPveContentCoreCurrent()
{
    static bool const current = []
    {
        std::string_view hash = GitRevision::GetHash();
        if (hash.ends_with('+'))
            hash.remove_suffix(1);
        return hash.size() >= 12 && hash.size() <= PveContentCoreCommit.size() &&
               PveContentCoreCommit.starts_with(hash);
    }();
    return current;
}

bool IsPveProfileReady(std::uint32_t profileId, std::uint32_t version, bool raid, std::uint8_t difficulty)
{
    auto* profile = FindPveContentProfile(profileId);
    return profile && profile->Version == version && profile->Raid == raid && difficulty < 4 &&
           (profile->DifficultyMask & (1u << difficulty)) && profile->Status == PveContentStatus::Ready;
}

std::optional<std::array<std::uint32_t, 4>> ParsePveVaultSave(std::string_view saved)
{
    constexpr std::size_t maximumSaveLength = 128;
    if (saved.size() > maximumSaveLength || NextToken(saved) != "V" || NextToken(saved) != "A")
        return std::nullopt;
    std::array<std::uint32_t, 4> states;
    for (auto& state : states)
    {
        auto token = NextToken(saved);
        if (token.empty())
            return std::nullopt;
        auto result = std::from_chars(token.data(), token.data() + token.size(), state);
        if (result.ec != std::errc{} || result.ptr != token.data() + token.size() || state > SPECIAL)
            return std::nullopt;
    }
    return NextToken(saved).empty() ? std::optional(states) : std::nullopt;
}

std::optional<PveContentObservation> CapturePveContent(InstanceScript& instance)
{
    auto* profile = instance.instance ? FindPveContentProfile(instance.instance->GetId()) : nullptr;
    auto* map = profile ? instance.instance->ToInstanceMap() : nullptr;
    if (!profile || !map || !IsPveContentCoreCurrent() || !map->GetScriptId() ||
        sObjectMgr->GetScriptName(map->GetScriptId()) != profile->NativeScript)
        return std::nullopt;
    std::optional<std::array<std::uint32_t, 4>> saved;
    if (std::any_of(profile->Selectors.begin(), profile->Selectors.end(),
                    [](auto const& selector) { return selector.Kind == PveNativeSelectorKind::SaveState; }))
        saved = ParsePveVaultSave(instance.GetSaveData());
    auto goals = FindPveDungeonEncounterGoals(profile->Id, profile->Version);
    PveContentObservation result{profile->Id, profile->Version, {}};
    result.Values.reserve(profile->Selectors.size());
    for (auto const& selector : profile->Selectors)
    {
        std::optional<std::uint32_t> value;
        switch (selector.Kind)
        {
            case PveNativeSelectorKind::BossState:
            {
                auto state = instance.GetBossState(selector.Value);
                // InstanceScript::GetBossState returns TO_BE_DECIDED for both an untouched
                // BossInfo and a missing index. GetBossBoundary returns a non-null address
                // for a registered slot even when its boundary set is empty. Preserve this
                // distinction for raid slots and scripted dungeon events (e.g. Nexus prison spheres).
                bool deferred = state == TO_BE_DECIDED && instance.GetBossBoundary(selector.Value) &&
                                (profile->Raid || std::any_of(goals.begin(), goals.end(),
                                                              [&](auto const& goal) {
                                                                  return goal.Source == PveDungeonGoalSource::Event &&
                                                                         goal.Selector == selector.Symbol;
                                                              }));
                if (state <= SPECIAL || deferred)
                    value = state;
                break;
            }
            case PveNativeSelectorKind::Data:
                value = instance.GetData(selector.Value);
                break;
            case PveNativeSelectorKind::SaveState:
                if (profile->Id == MAP_VAULT_OF_ARCHAVON && saved && selector.Value < saved->size())
                    value = (*saved)[selector.Value];
                break;
        }
        result.Values.push_back(value);
    }
    return result;
}
}  // namespace PlayerbotPve

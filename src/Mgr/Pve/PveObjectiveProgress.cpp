/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveObjectiveProgress.h"

#include <algorithm>

#include "InstanceScript.h"

namespace PlayerbotPve
{
PveObjectiveProgress EvaluatePveObjectives(PveContentObservation const& observed, std::uint8_t difficulty,
                                           std::span<std::string_view const> optional)
{
    auto* profile = FindPveContentProfile(observed.ProfileId);
    auto* objectives = FindPveObjectiveSet(observed.ProfileId);
    if (!profile || !objectives || observed.ProfileVersion != profile->Version ||
        objectives->ProfileVersion != profile->Version || observed.Values.size() != profile->Selectors.size() ||
        difficulty >= 4 || !(profile->DifficultyMask & (1u << difficulty)) || optional.size() > 64)
        return {};
    auto mask = 1u << difficulty;
    std::vector<std::uint16_t> chosen;
    chosen.reserve(optional.size());
    for (auto symbol : optional)
    {
        auto found = std::find_if(objectives->Rules.begin(), objectives->Rules.end(),
                                  [&](auto const& rule)
                                  {
                                      return rule.Optional && (rule.DifficultyMask & mask) &&
                                             rule.Selector < profile->Selectors.size() &&
                                             profile->Selectors[rule.Selector].Symbol == symbol;
                                  });
        if (found == objectives->Rules.end() ||
            std::find(chosen.begin(), chosen.end(), found->Selector) != chosen.end())
            return {};
        chosen.push_back(found->Selector);
    }
    PveObjectiveProgress result;
    for (auto const& rule : objectives->Rules)
    {
        if (!(rule.DifficultyMask & mask) ||
            (rule.Optional && std::find(chosen.begin(), chosen.end(), rule.Selector) == chosen.end()))
            continue;
        ++result.Required;
        auto value = rule.Selector < observed.Values.size() ? observed.Values[rule.Selector] : std::nullopt;
        if (!value || *value > SPECIAL)
            ++result.Unknown;
        else if (*value == DONE)
            ++result.Satisfied;
        else
            ++result.Pending;
    }
    if (!result.Required || result.Unknown)
        result.State = PveObjectiveState::Unknown;
    else
        result.State = result.Pending ? PveObjectiveState::Pending : PveObjectiveState::Satisfied;
    return result;
}
}  // namespace PlayerbotPve

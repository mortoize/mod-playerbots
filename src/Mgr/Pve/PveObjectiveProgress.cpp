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
        // A registered raid BossInfo may be untouched until its grid loads. This
        // blocks a clear, and cannot supply the NOT_STARTED/FAIL kill baseline.
        bool deferred = profile->Raid && value == TO_BE_DECIDED &&
                        profile->Selectors[rule.Selector].Kind == PveNativeSelectorKind::BossState;
        if (!value || (*value > SPECIAL && !deferred))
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
namespace
{
std::span<std::string_view const> RaidOrder(std::uint32_t map)
{
    switch (map)
    {
        case 249:
        {
            static constexpr std::string_view order[] = {"DATA_ONYXIA"};
            return order;
        }
        case 533:
        {
            static constexpr std::string_view order[] = {
                "BOSS_ANUB",      "BOSS_FAERLINA",  "BOSS_MAEXXNA",  "BOSS_NOTH",      "BOSS_HEIGAN",
                "BOSS_LOATHEB",   "BOSS_RAZUVIOUS", "BOSS_GOTHIK",   "BOSS_HORSEMAN",  "BOSS_PATCHWERK",
                "BOSS_GROBBULUS", "BOSS_GLUTH",     "BOSS_THADDIUS", "BOSS_SAPPHIRON", "BOSS_KELTHUZAD"};
            return order;
        }
        case 603:
        {
            static constexpr std::string_view order[] = {
                "BOSS_LEVIATHAN", "BOSS_RAZORSCALE", "BOSS_IGNIS",    "BOSS_XT002",  "BOSS_ASSEMBLY",
                "BOSS_KOLOGARN",  "BOSS_AURIAYA",    "BOSS_HODIR",    "BOSS_THORIM", "BOSS_FREYA",
                "BOSS_MIMIRON",   "BOSS_VEZAX",      "BOSS_YOGGSARON"};
            return order;
        }
        case 615:
        {
            static constexpr std::string_view order[] = {"DATA_SARTHARION"};
            return order;
        }
        case 616:
        {
            static constexpr std::string_view order[] = {"DATA_MALYGOS"};
            return order;
        }
        case 624:
        {
            static constexpr std::string_view order[] = {"EVENT_ARCHAVON", "EVENT_EMALON", "EVENT_KORALON",
                                                         "EVENT_TORAVON"};
            return order;
        }
        case 631:
        {
            static constexpr std::string_view order[] = {
                "DATA_LORD_MARROWGAR",        "DATA_LADY_DEATHWHISPER",  "DATA_ICECROWN_GUNSHIP_BATTLE",
                "DATA_DEATHBRINGER_SAURFANG", "DATA_FESTERGUT",          "DATA_ROTFACE",
                "DATA_PROFESSOR_PUTRICIDE",   "DATA_BLOOD_PRINCE_TRASH", "DATA_BLOOD_PRINCE_COUNCIL",
                "DATA_BLOOD_QUEEN_LANA_THEL", "DATA_SISTER_SVALNA",      "DATA_VALITHRIA_DREAMWALKER",
                "DATA_SINDRAGOSA_GAUNTLET",   "DATA_SINDRAGOSA",         "DATA_THE_LICH_KING"};
            return order;
        }
        case 649:
        {
            static constexpr std::string_view order[] = {"BOSS_NORTHREND_BEASTS", "BOSS_JARAXXUS",
                                                         "BOSS_FACTION_CHAMPIONS", "BOSS_TWIN_VALKYR", "BOSS_ANUBARAK"};
            return order;
        }
        case 724:
        {
            static constexpr std::string_view order[] = {"DATA_BALTHARUS_THE_WARBORN", "DATA_SAVIANA_RAGEFIRE",
                                                         "DATA_GENERAL_ZARITHRIAN", "DATA_HALION"};
            return order;
        }

        default:
            return {};
    }
}
}  // namespace

PveRaidGoal SelectPveRaidGoal(PveContentObservation const& observed, std::uint8_t difficulty)
{
    auto progress = EvaluatePveObjectives(observed, difficulty);
    auto order = RaidOrder(observed.ProfileId);
    if (observed.ProfileVersion != 1 || progress.State == PveObjectiveState::Unknown ||
        order.size() != progress.Required)
        return {};
    auto const* profile = FindPveContentProfile(observed.ProfileId);
    auto const* objectives = FindPveObjectiveSet(observed.ProfileId);
    PveRaidGoal result{progress.State, {}, PveObjectiveKind::Encounter, false};
    for (auto symbol : order)
    {
        auto rule = std::find_if(objectives->Rules.begin(), objectives->Rules.end(),
                                 [&](auto const& r) {
                                     return !r.Optional && (r.DifficultyMask & (1u << difficulty)) &&
                                            profile->Selectors[r.Selector].Symbol == symbol;
                                 });
        if (rule == objectives->Rules.end())
            return {};
        auto state = *observed.Values[rule->Selector];
        if (state == DONE)
            continue;
        if (state == IN_PROGRESS && result.InProgress)
            return {};
        if (result.Symbol.empty() || state == IN_PROGRESS)
            result = {PveObjectiveState::Pending, symbol, rule->Kind, state == IN_PROGRESS};
    }
    return result;
}
}  // namespace PlayerbotPve

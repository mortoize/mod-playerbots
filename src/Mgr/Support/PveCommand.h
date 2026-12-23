/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_COMMAND_H
#define PLAYERBOTS_PVE_COMMAND_H

#include <charconv>
#include <sstream>
#include <string>
#include <vector>

#include "SupportAbilityCatalog.h"

namespace PlayerbotPve
{
enum class PveCommandKind : std::uint8_t
{
    Invalid,
    Status,
    Explain,
    Pause,
    Resume,
    Release,
    Assign
};

struct PveCommand
{
    PveCommandKind Kind = PveCommandKind::Invalid;
    AbilityFamily Family = AbilityFamily::Unknown;
    std::string Target;
    std::uint32_t DelaySeconds = 0;
};

inline PveCommand ParsePveCommand(std::string const& text)
{
    if (text.size() > 200)
        return {};
    std::istringstream input(text);
    std::vector<std::string> tokens;
    for (std::string token; input >> token;)
    {
        if (tokens.size() >= 4)
            return {};
        tokens.push_back(std::move(token));
    }
    if (tokens.empty() || (tokens.size() == 1 && tokens[0] == "status"))
        return {PveCommandKind::Status, AbilityFamily::Unknown, {}, 0};
    if (tokens.size() == 1)
    {
        for (auto const& [name, kind] : {std::pair{"explain", PveCommandKind::Explain},
                                         {"pause", PveCommandKind::Pause},
                                         {"resume", PveCommandKind::Resume},
                                         {"release", PveCommandKind::Release}})
            if (tokens[0] == name)
                return {kind, AbilityFamily::Unknown, {}, 0};
        return {};
    }
    if (tokens[0] != "assign" || tokens.size() < 3)
        return {};
    for (auto& character : tokens[1])
        if (character >= 'a' && character <= 'z')
            character -= 'a' - 'A';
    auto family = FindSupportFamily(tokens[1]);
    if (family == AbilityFamily::Unknown)
        return {};
    std::uint32_t delay = 0;
    if (tokens.size() == 4)
    {
        auto const& value = tokens[3];
        auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), delay);
        if (error != std::errc{} || end != value.data() + value.size() || delay > 120)
            return {};
    }
    return {PveCommandKind::Assign, family, tokens[2], delay};
}
}  // namespace PlayerbotPve

#endif

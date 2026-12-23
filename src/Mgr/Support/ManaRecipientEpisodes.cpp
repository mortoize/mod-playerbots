/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ManaRecipientEpisodes.h"

#include <algorithm>

namespace PlayerbotPve
{
std::optional<std::vector<std::uint64_t>> OrderManaRecipients(std::span<ManaDemandMember const> members)
{
    if (members.size() > ManaRecipientEpisodes::MaximumRecipients)
        return std::nullopt;

    std::set<std::uint64_t> unique;
    std::vector<ManaDemandMember> healers;
    for (auto const& member : members)
    {
        if (!member.Guid || !member.Maximum || member.Current > member.Maximum || !unique.insert(member.Guid).second)
            return std::nullopt;

        if (member.Healer)
            healers.push_back(member);
    }
    std::sort(healers.begin(), healers.end(),
              [](auto const& left, auto const& right)
              {
                  auto first = static_cast<std::uint64_t>(left.Current) * right.Maximum;
                  auto second = static_cast<std::uint64_t>(right.Current) * left.Maximum;
                  return first == second ? left.Guid < right.Guid : first < second;
              });
    std::vector<std::uint64_t> ordered;
    for (auto const& healer : healers)
        ordered.push_back(healer.Guid);

    return ordered;
}

}  // namespace PlayerbotPve

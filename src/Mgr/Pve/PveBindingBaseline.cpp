/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveBindingBaseline.h"

#include <algorithm>

#include "CryptoHash.h"
#include "Util.h"

namespace PlayerbotPve
{
std::optional<std::string> PveNativeBindingFingerprint(std::span<PveNativeBindingSnapshot const> snapshots)
{
    constexpr std::size_t MaximumTargets = 25;
    if (snapshots.empty() || snapshots.size() > MaximumTargets)
        return std::nullopt;

    auto ordered = std::vector<PveNativeBindingSnapshot>(snapshots.begin(), snapshots.end());
    std::sort(ordered.begin(), ordered.end(), [](auto const& left, auto const& right) { return left.Map < right.Map; });
    std::vector<std::pair<std::uint64_t, std::uint64_t>> cohort;
    std::string canonical = "playerbots-bindings-v1;" + std::to_string(ordered.size()) + ';';
    std::uint32_t previousMap = 0;
    for (auto& snapshot : ordered)
    {
        if (!snapshot.Map || snapshot.Map == previousMap || !snapshot.Leader || snapshot.RequestedDifficulty > 3 ||
            snapshot.BindDifficulty > 3 || snapshot.Members.empty() || snapshot.Members.size() > 25)
            return std::nullopt;

        previousMap = snapshot.Map;
        std::sort(snapshot.Members.begin(), snapshot.Members.end(),
                  [](auto const& left, auto const& right) { return left.Guid < right.Guid; });
        std::vector<std::pair<std::uint64_t, std::uint64_t>> observed;
        std::uint64_t previousGuid = 0;
        bool hasLeader = false;
        canonical += std::to_string(snapshot.Map) + ',' + std::to_string(snapshot.RequestedDifficulty) + ',' +
                     std::to_string(snapshot.BindDifficulty) + ',' + std::to_string(snapshot.Leader) + ',' +
                     std::to_string(snapshot.DestinationInstance) + ',' + std::to_string(snapshot.Members.size()) + ';';
        for (auto const& member : snapshot.Members)
        {
            if (!member.Guid || member.Guid == previousGuid || !member.SessionEpoch ||
                (member.Instance && member.Instance != snapshot.DestinationInstance) ||
                (!member.Instance && (member.ResetAt || member.Permanent || member.Extended)))
                return std::nullopt;

            if (member.Guid == snapshot.Leader)
            {
                hasLeader = true;
                if (member.Instance != snapshot.DestinationInstance)
                    return std::nullopt;
            }
            previousGuid = member.Guid;
            observed.emplace_back(member.Guid, member.SessionEpoch);
            canonical += std::to_string(member.Guid) + ',' + std::to_string(member.SessionEpoch) + ',' +
                         std::to_string(member.Instance) + ',' + std::to_string(member.ResetAt) + ',' +
                         std::to_string(member.Permanent) + ',' + std::to_string(member.Extended) + ';';
        }
        if (!hasLeader || (!cohort.empty() && (observed != cohort || snapshot.Leader != ordered.front().Leader ||
                                               snapshot.RequestedDifficulty != ordered.front().RequestedDifficulty)))
            return std::nullopt;

        cohort = std::move(observed);
    }
    return "bindings-v1:" + ByteArrayToHexStr(Acore::Crypto::SHA256::GetDigestOf(canonical));
}

}  // namespace PlayerbotPve

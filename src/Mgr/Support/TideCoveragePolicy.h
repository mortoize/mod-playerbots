/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_TIDE_COVERAGE_POLICY_H
#define PLAYERBOTS_TIDE_COVERAGE_POLICY_H

#include <cstddef>
#include <cstdint>
#include <optional>

namespace PlayerbotPve
{
// A subgroup can spread after a human shaman drops Tide. Never infer that a missing observation
// means a free slot, or that observing coverage is evidence of mana delivery.
class TideCoveragePolicy
{
public:
    bool Add(std::optional<bool> covered, std::uint64_t source)
    {
        if (!_known || !covered || (_missing + _covered == 5) || (*covered && !source))
        {
            _known = false;
            return false;
        }
        if (*covered)
        {
            ++_covered;
            _source = source;
        }
        else
            ++_missing;

        return true;
    }

    bool NeedsComplement() const { return _known && _missing; }
    std::uint64_t CoveringSource() const { return _known && !_missing ? _source : 0; }
    bool CanServe(std::size_t reachableMissing, bool overlaps) const
    {
        return NeedsComplement() && reachableMissing && reachableMissing <= _missing && !overlaps;
    }

private:
    bool _known = true;
    std::size_t _missing = 0;
    std::size_t _covered = 0;
    std::uint64_t _source = 0;
};
}  // namespace PlayerbotPve

#endif

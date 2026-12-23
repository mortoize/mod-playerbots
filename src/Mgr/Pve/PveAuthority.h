/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_AUTHORITY_H
#define PLAYERBOTS_PVE_AUTHORITY_H

#include <atomic>
#include <memory>

namespace PlayerbotPve
{
using PveAuthorityWitness = std::shared_ptr<std::atomic<bool> const>;

// Capture and revoke on the actor's owner thread. Other threads only read the published atomic witness.
class PveAuthoritySource
{
public:
    PveAuthoritySource() = default;
    ~PveAuthoritySource() { Revoke(); }
    PveAuthoritySource(PveAuthoritySource const&) = delete;
    PveAuthoritySource& operator=(PveAuthoritySource const&) = delete;

    PveAuthorityWitness Capture()
    {
        if (!_current)
            _current = std::make_shared<std::atomic<bool>>(true);
        return _current;
    }

    void Revoke()
    {
        if (_current)
            _current->store(false, std::memory_order_release);
        _current.reset();
    }

private:
    std::shared_ptr<std::atomic<bool>> _current;
};
}  // namespace PlayerbotPve

#endif

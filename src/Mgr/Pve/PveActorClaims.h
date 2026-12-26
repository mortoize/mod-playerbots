/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_ACTOR_CLAIMS_H
#define PLAYERBOTS_PVE_ACTOR_CLAIMS_H

#include <limits>
#include <memory>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <span>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "PveAuthority.h"
#include "PveRunModel.h"

namespace PlayerbotPve
{
struct PveClaimedControl
{
    std::uint64_t Guid = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t AiEpoch = 0;
    std::uint64_t ControlEpoch = 0;
    PveAuthorityWitness Authority;
};

// Claims exclude other automatic organizers. They do not grant native or durable authority.
class PveActorClaims
{
    struct AutomaticOwner
    {
        std::thread::id Thread;
        std::uint32_t Depth = 0;
    };

    struct State
    {
        mutable std::shared_mutex Mutex;
        std::unordered_map<std::uint64_t, PveControlFence> Actors;
        std::unordered_map<std::uint64_t, PveClaimedControl> Controls;
        std::unordered_map<std::uint64_t, AutomaticOwner> Automatic;
    };

public:
    static constexpr std::size_t MaximumActors = 4096;

    class AutomaticUse
    {
    public:
        AutomaticUse() = default;
        AutomaticUse(AutomaticUse const&) = delete;
        AutomaticUse& operator=(AutomaticUse const&) = delete;
        AutomaticUse(AutomaticUse&& other) noexcept
            : _state(std::move(other._state)), _actor(std::exchange(other._actor, 0))
        {
        }
        ~AutomaticUse()
        {
            if (!_state)
                return;
            std::unique_lock lock(_state->Mutex);
            auto found = _state->Automatic.find(_actor);
            if (found != _state->Automatic.end() && !--found->second.Depth)
                _state->Automatic.erase(found);
        }
        explicit operator bool() const { return bool(_state); }

    private:
        friend class PveActorClaims;
        AutomaticUse(std::shared_ptr<State> state, std::uint64_t actor) : _state(std::move(state)), _actor(actor) {}
        std::shared_ptr<State> _state;
        std::uint64_t _actor = 0;
    };

    AutomaticUse BeginAutomatic(std::uint64_t actor)
    {
        if (!actor)
            return {};
        std::unique_lock lock(_state->Mutex);
        if (_state->Actors.contains(actor))
            return {};
        auto found = _state->Automatic.find(actor);
        if (found == _state->Automatic.end())
        {
            if (_state->Automatic.size() >= MaximumActors)
                return {};
            _state->Automatic.emplace(actor, AutomaticOwner{std::this_thread::get_id(), 1});
        }
        else
        {
            if (found->second.Thread != std::this_thread::get_id() ||
                found->second.Depth == std::numeric_limits<std::uint32_t>::max())
                return {};
            ++found->second.Depth;
        }
        return AutomaticUse(_state, actor);
    }

    bool Acquire(PveControlFence const& owner, std::vector<std::uint64_t> const& actors,
                 std::span<PveClaimedControl const> controls = {})
    {
        if (!owner.IsValid() || actors.empty() || actors.size() > 25)
            return false;
        std::set<std::uint64_t> unique(actors.begin(), actors.end());
        if (!*unique.begin() || unique.size() != actors.size())
            return false;
        std::set<std::uint64_t> controlled;
        if (!controls.empty() && (controls.size() != actors.size() ||
                                  std::any_of(controls.begin(), controls.end(),
                                              [&](auto const& value)
                                              {
                                                  return !unique.contains(value.Guid) ||
                                                         !controlled.insert(value.Guid).second || !value.SessionEpoch ||
                                                         !value.AiEpoch || !value.ControlEpoch || !value.Authority ||
                                                         !value.Authority->load(std::memory_order_acquire);
                                              })))
            return false;
        std::unique_lock lock(_state->Mutex);
        if (unique.size() > MaximumActors - _state->Actors.size() ||
            std::any_of(unique.begin(), unique.end(), [&](auto actor)
                        { return _state->Actors.contains(actor) || _state->Automatic.contains(actor); }))
            return false;
        auto next = _state->Actors;
        auto nextControls = _state->Controls;
        for (auto actor : unique)
            next.emplace(actor, owner);
        for (auto const& control : controls)
            nextControls.emplace(control.Guid, control);
        _state->Actors.swap(next);
        _state->Controls.swap(nextControls);
        return true;
    }

    bool Contains(std::uint64_t actor) const
    {
        std::shared_lock lock(_state->Mutex);
        return _state->Actors.contains(actor);
    }

    bool Owns(PveControlFence const& owner, std::uint64_t actor) const
    {
        std::shared_lock lock(_state->Mutex);
        auto found = _state->Actors.find(actor);
        return owner.IsValid() && found != _state->Actors.end() && found->second == owner;
    }

    // A waiting restriction only, never permission to act. Match the native owner's exact witness;
    // a new AI/session/control with the same GUID cannot inherit an old run's restriction.
    bool HoldsControl(PveClaimedControl const& current) const
    {
        std::shared_lock lock(_state->Mutex);
        auto found = _state->Controls.find(current.Guid);
        return found != _state->Controls.end() && _state->Actors.contains(current.Guid) &&
               found->second.SessionEpoch == current.SessionEpoch && found->second.AiEpoch == current.AiEpoch &&
               found->second.ControlEpoch == current.ControlEpoch && current.Authority &&
               found->second.Authority == current.Authority && current.Authority->load(std::memory_order_acquire);
    }

    std::size_t Release(PveControlFence const& owner)
    {
        if (!owner.IsValid())
            return 0;
        std::unique_lock lock(_state->Mutex);
        auto released = std::erase_if(_state->Actors, [&](auto const& entry) { return entry.second == owner; });
        std::erase_if(_state->Controls, [&](auto const& entry) { return !_state->Actors.contains(entry.first); });
        return released;
    }

    std::size_t Size() const
    {
        std::shared_lock lock(_state->Mutex);
        return _state->Actors.size();
    }

private:
    std::shared_ptr<State> _state = std::make_shared<State>();
};

inline std::shared_ptr<PveActorClaims> const& SharedPveActorClaims()
{
    static auto claims = std::make_shared<PveActorClaims>();
    return claims;
}

inline bool IsPveActorClaimed(std::uint64_t actor) { return SharedPveActorClaims()->Contains(actor); }
inline PveActorClaims::AutomaticUse BeginPveAutomaticUse(std::uint64_t actor)
{
    return SharedPveActorClaims()->BeginAutomatic(actor);
}
}  // namespace PlayerbotPve

#endif

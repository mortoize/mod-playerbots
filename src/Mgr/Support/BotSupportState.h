/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_BOT_SUPPORT_STATE_H
#define PLAYERBOTS_BOT_SUPPORT_STATE_H

#include <limits>

#include "PveAuthority.h"
#include "SupportReservations.h"

namespace PlayerbotPve
{
using SharedExecutionIntent = std::shared_ptr<ExecutionIntent const>;

struct SupportSpatialContext
{
    std::uint32_t MapId = 0;
    std::uint32_t InstanceId = 0;
    std::uint32_t PhaseMask = 0;
    std::uint64_t VehicleGuid = 0;
    std::uint32_t VehicleSeat = 0;
    std::uint64_t CharmerGuid = 0;
    std::uint64_t CharmGuid = 0;
    std::uint8_t SpecMask = 0;
    bool operator==(SupportSpatialContext const&) const = default;
};

class BotSupportState
{
public:
    void RefreshIdentity(BotIdentity const& identity, std::uint64_t controllerGuid,
                         std::uint64_t controllerSessionEpoch, std::uint64_t controllerGeneration = 0,
                         bool controllerInternal = false)
    {
        if (_identity == identity && _controllerGuid == controllerGuid &&
            _controllerSessionEpoch == controllerSessionEpoch && _controllerGeneration == controllerGeneration &&
            _controllerInternal == controllerInternal)
            return;
        _pveAuthority.Revoke();
        _controlAuthority.Revoke();
        if (_reservations)
            _reservations->CancelActor(_identity, SupportReason::StaleControl);
        _identity = identity;
        _controllerGuid = controllerGuid;
        _controllerSessionEpoch = controllerSessionEpoch;
        _controllerGeneration = controllerGeneration;
        _controllerInternal = controllerInternal;
        _dueIntent.reset();
        if (_controlEpoch == std::numeric_limits<std::uint64_t>::max())
        {
            _identity = {};
            _reservations.reset();
            return;
        }
        ++_controlEpoch;
        _reservations.reset();
    }

    BotIdentity const& Identity() const { return _identity; }
    std::uint64_t ControlEpoch() const { return _controlEpoch; }
    std::uint64_t ControllerGuid() const { return _controllerGuid; }
    std::uint64_t ControllerSessionEpoch() const { return _controllerSessionEpoch; }
    std::uint64_t SpatialEpoch() const { return _spatialEpoch; }
    PveAuthorityWitness CapturePveAuthority()
    {
        return _identity.IsValid() && !_paused ? _pveAuthority.Capture() : PveAuthorityWitness{};
    }
    // Owner-thread capture. This witness survives spatial/readiness invalidation only; it grants no spell,
    // travel or organizing authority. Control, identity, pause, public Reset and destruction still revoke it.
    PveAuthorityWitness CaptureControlAuthority()
    {
        return _identity.IsValid() && !_paused ? _controlAuthority.Capture() : PveAuthorityWitness{};
    }
    void RevokePveAuthority() { _pveAuthority.Revoke(); }
    void RefreshSpatial(SupportSpatialContext const& spatial)
    {
        if (_spatial == spatial)
            return;
        _pveAuthority.Revoke();
        if (_reservations)
            _reservations->CancelActor(_identity, SupportReason::StaleContext);
        _spatial = spatial;
        _dueIntent.reset();
        if (_spatialEpoch == std::numeric_limits<std::uint64_t>::max())
        {
            _identity = {};
            _controlAuthority.Revoke();
            _reservations.reset();
            return;
        }
        ++_spatialEpoch;
    }
    void InvalidateContext(SupportReason reason)
    {
        _pveAuthority.Revoke();
        if (_reservations)
            _reservations->CancelActor(_identity, reason);
        _dueIntent.reset();
        _reservations.reset();
        if (_spatialEpoch == std::numeric_limits<std::uint64_t>::max())
        {
            _identity = {};
            _controlAuthority.Revoke();
        }
        else
            ++_spatialEpoch;
    }
    bool IsPaused() const { return _paused; }
    void Revoke(SupportReason reason)
    {
        _pveAuthority.Revoke();
        _controlAuthority.Revoke();
        if (_reservations)
            _reservations->CancelActor(_identity, reason);
        _dueIntent.reset();
        _reservations.reset();
        if (_controlEpoch == std::numeric_limits<std::uint64_t>::max())
            _identity = {};
        else
            ++_controlEpoch;
    }
    bool SetPaused(bool paused)
    {
        if (_paused == paused)
            return true;
        _pveAuthority.Revoke();
        _controlAuthority.Revoke();
        if (_reservations)
            _reservations->CancelActor(_identity, SupportReason::Cancelled);
        _paused = paused;
        _dueIntent.reset();
        _reservations.reset();
        if (_controlEpoch == std::numeric_limits<std::uint64_t>::max())
        {
            _identity = {};
            return false;
        }
        ++_controlEpoch;
        return true;
    }
    SharedExecutionIntent const& Intent() const { return _intent; }
    SharedExecutionIntent const& DueIntent() const { return _dueIntent; }
    void SetDueIntent(SharedExecutionIntent intent) { _dueIntent = std::move(intent); }
    void SetIntent(SharedExecutionIntent intent) { _intent = std::move(intent); }

    bool Bind(std::shared_ptr<SupportReservations> reservations)
    {
        if (!reservations || !reservations->Context().IsValid() || !_identity.IsValid())
            return false;
        _reservations = std::move(reservations);
        return true;
    }

    void Unbind()
    {
        _reservations.reset();
        _dueIntent.reset();
    }
    std::shared_ptr<SupportReservations> const& Reservations() const { return _reservations; }
    bool HasReservations() const { return _reservations && _reservations->Size(); }

    SupportDecision CheckScope(Milliseconds now) const
    {
        if (!_intent || _intent->Origin == ExecutionOrigin::Automatic)
            return SupportDecision::Allow();
        if (_intent->Actor != _identity || !_identity.IsValid())
            return SupportDecision::Reject(SupportReason::InvalidIdentity);
        if (!_controlEpoch || _intent->ActorControlEpoch != _controlEpoch)
            return SupportDecision::Reject(SupportReason::StaleControl);
        if (_paused && _intent->Origin == ExecutionOrigin::AssignedTask)
            return SupportDecision::Reject(SupportReason::Cancelled);
        if (_intent->Origin == ExecutionOrigin::AssignedTask && _intent->Token.ActorSpatialEpoch != _spatialEpoch)
            return SupportDecision::Reject(SupportReason::StaleContext);
        if (_intent->Origin == ExecutionOrigin::Emergency && !IsEmergencyReason(_intent->Reason))
            return SupportDecision::Reject(SupportReason::UnsafeMechanic);
        if (_intent->Origin == ExecutionOrigin::AssignedTask || _intent->Origin == ExecutionOrigin::OwnedCleanup)
            return _reservations ? _reservations->CheckIntent(*_intent, _identity, _controlEpoch, now)
                                 : SupportDecision::Reject(SupportReason::StaleContext);
        return SupportDecision::Allow();
    }

    SupportDecision CheckSpell(std::uint32_t spell, std::uint64_t target, bool hasTarget, Milliseconds now,
                               TimeWindow usage = {}) const
    {
        auto decision = CheckScope(now);
        if (!decision.Allowed || !_reservations)
            return decision;
        auto resource = SupportResourceForSpell(spell);
        if (!resource)
            return SupportDecision::Allow();
        ExecutionIntent const automatic;
        auto const& intent = _intent ? *_intent : automatic;
        ResourceKey const key{_identity.Guid, ResourceKind::SpellCooldown, resource, 0};
        decision = usage.IsValid() ? _reservations->CheckUsage(key, usage, intent, _identity, _controlEpoch, now)
                                   : _reservations->CheckResource(key, intent, _identity, _controlEpoch, now);
        if (decision.Allowed && hasTarget)
            decision = _reservations->CheckTarget(intent, target);
        return decision;
    }

private:
    PveAuthoritySource _pveAuthority;
    PveAuthoritySource _controlAuthority;
    BotIdentity _identity;
    std::uint64_t _controllerGuid = 0;
    std::uint64_t _controllerSessionEpoch = 0;
    std::uint64_t _controllerGeneration = 0;
    bool _controllerInternal = false;
    std::uint64_t _controlEpoch = 1;
    bool _paused = false;
    SupportSpatialContext _spatial;
    std::uint64_t _spatialEpoch = 1;
    std::shared_ptr<SupportReservations> _reservations;
    SharedExecutionIntent _intent;
    SharedExecutionIntent _dueIntent;
};

class SupportExecutionScope
{
public:
    SupportExecutionScope(BotSupportState& state, SharedExecutionIntent intent)
        : _state(state), _previous(state.Intent())
    {
        if (intent)
            _state.SetIntent(std::move(intent));
    }

    ~SupportExecutionScope() { _state.SetIntent(std::move(_previous)); }
    SupportExecutionScope(SupportExecutionScope const&) = delete;
    SupportExecutionScope& operator=(SupportExecutionScope const&) = delete;

private:
    BotSupportState& _state;
    SharedExecutionIntent _previous;
};
}  // namespace PlayerbotPve

#endif

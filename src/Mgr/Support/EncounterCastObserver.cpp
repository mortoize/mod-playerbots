/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "EncounterCastObserver.h"

#include <limits>

#include "Creature.h"
#include "InstanceScript.h"
#include "Map.h"
#include "PveContent.h"
#include "Spell.h"
#include "SpellMgr.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint32_t IcecrownMap = 631;
constexpr std::uint32_t LichKingEntry = 36597;
constexpr std::uint32_t LichKingSelector = 12;
constexpr std::uint32_t InfestSpell = 70541;
constexpr Milliseconds SignalAfterImpact = 10000;
constexpr Milliseconds MissingExecutionGrace = 500;

bool CurrentEncounterSource(Map& map, Creature& source, std::uint32_t canonicalSpell)
{
    if (map.GetId() != IcecrownMap || source.GetMap() != &map || !source.IsInWorld() || !source.IsAlive() ||
        !source.IsInCombat() || source.GetEntry() != LichKingEntry || canonicalSpell != InfestSpell)
        return false;
    auto* instanceMap = map.ToInstanceMap();
    auto* instance = instanceMap ? instanceMap->GetInstanceScript() : nullptr;
    if (!instance || instance->GetBossState(LichKingSelector) != IN_PROGRESS ||
        instance->GetGuidData(LichKingSelector) != source.GetGUID())
        return false;
    auto observed = CapturePveContent(*instance);
    return observed && observed->ProfileId == IcecrownMap;
}
}  // namespace

void ObserveEncounterCast(Map& map, EncounterCastSignals& signals, std::uint64_t incarnation, Spell& spell,
                          EnemyCastLifecycle lifecycle, Milliseconds now)
{
    auto* caster = spell.GetCaster() ? spell.GetCaster()->ToCreature() : nullptr;
    auto const* info = spell.GetSpellInfo();
    if (!caster || !info || caster->GetMap() != &map || map.GetId() != IcecrownMap ||
        caster->GetEntry() != LichKingEntry || !incarnation)
        return;
    NativeEnemyCastKey key{incarnation, caster->GetGUID().GetRawValue(), info->Id,
                           static_cast<std::uint8_t>(spell.GetCurrentContainer()),
                           reinterpret_cast<std::uintptr_t>(&spell)};
    if (lifecycle == EnemyCastLifecycle::Cancelled)
    {
        signals.Cancelled(key);
        return;
    }
    if (lifecycle == EnemyCastLifecycle::Executed)
    {
        signals.Executed(key, now);
        return;
    }
    // Instant native spells can execute before OnSpellPrepare. They cannot provide an incoming cast window.
    if (spell.getState() != SPELL_STATE_PREPARING || spell.IsTriggered() || spell.GetCastTimeRemaining() <= 0 ||
        info->Id != sSpellMgr->GetSpellIdForDifficulty(InfestSpell, caster) ||
        !CurrentEncounterSource(map, *caster, InfestSpell))
        return;
    auto remaining = static_cast<Milliseconds>(spell.GetCastTimeRemaining());
    if (remaining > EncounterCastSignals::MaximumLifetime - SignalAfterImpact ||
        now > std::numeric_limits<Milliseconds>::max() - remaining - SignalAfterImpact)
        return;
    EncounterCastSignal observed;
    observed.Context = {map.GetId(), map.GetInstanceId(), incarnation};
    observed.SourceEntry = caster->GetEntry();
    observed.CanonicalSpell = InfestSpell;
    observed.NativeSpell = info->Id;
    observed.PhaseMask = caster->GetPhaseMask();
    observed.PreparedAt = now;
    observed.ImpactAt = now + remaining;
    observed.ExpiresAt = observed.ImpactAt + SignalAfterImpact;
    signals.Prepare(key, std::move(observed));
}

void RefreshEncounterCasts(Map& map, EncounterCastSignals& signals, Milliseconds now)
{
    signals.Expire(now);
    for (auto const& observed : signals.Snapshot(now))
    {
        auto* source = map.GetCreature(ObjectGuid(observed.Trigger.SourceGuid));
        if (!source || !CurrentEncounterSource(map, *source, observed.CanonicalSpell) ||
            source->GetPhaseMask() != observed.PhaseMask ||
            (!observed.Executed && now >= observed.ImpactAt && now - observed.ImpactAt > MissingExecutionGrace))
            signals.RevokeSource(observed.Trigger.SourceGuid);
    }
}
}  // namespace PlayerbotPve

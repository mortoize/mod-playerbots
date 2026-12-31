/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SUPPORT_EFFECT_OBSERVER_H
#define PLAYERBOTS_SUPPORT_EFFECT_OBSERVER_H

#include <cstdint>
#include <memory>
#include <optional>

#include "GroupSupportModel.h"

class Aura;
class AuraEffect;
class Map;
class Player;
class Spell;
class Unit;

namespace PlayerbotPve
{
class PveInterruptAssignments;
bool ArmPartySacrifice(Aura& redirect, Aura& shield);
void CheckPartySacrifice(Player& owner, Aura const* removedShield = nullptr);
bool IsDirectSupportAura(std::uint32_t spell);

struct HealPulseTicket
{
    TaskToken Token;
    PulseIdentity Pulse;
    std::uint64_t CasterGuid = 0;
    std::uint64_t CasterSessionEpoch = 0;
    std::uint32_t SpellId = 0;
    std::uint32_t SourceSpellId = 0;
    Milliseconds PreparedAt = 0;
};

struct ThreatProcTicket
{
    TaskToken Token;
    std::uint64_t CastGeneration = 0;
    std::uint64_t SourceGeneration = 0;
    std::uint32_t SpellId = 0;
    std::uint32_t SourceSpellId = 0;
    Milliseconds PreparedAt = 0;
};

// One instance per native map incarnation. All methods run on that map's thread.
// Native pointers are borrowed for a call only; retained observations contain values.
class SupportEffectObserver
{
public:
    SupportEffectObserver();
    ~SupportEffectObserver();
    PveInterruptAssignments& Interrupts();
    void Prepared(Player* caster, Spell* spell);
    void Beginning(Player* caster, Spell* spell);
    bool CheckCast(Player* caster, Spell* spell, bool strict);
    void PulsePreparing(Unit* caster, Spell* spell, AuraEffect const* source);
    std::optional<HealPulseTicket> TakeHealPulse(Spell* spell);
    void Executed(Unit* caster, Spell* spell);
    void Healed(Player* caster, Spell* spell, Unit* recipient, std::int32_t effectiveHeal);
    void HealedPulse(HealPulseTicket const& ticket, Spell* spell, Unit* recipient, std::int32_t effectiveHeal);
    void Cancelled(Player* caster, Spell* spell);
    void AuraHit(Player* caster, Spell* spell, Unit* recipient, Aura* aura);
    void ThreatSourceHit(Player* caster, Spell* spell, Unit* recipient, Aura* aura);
    void ThreatSourceChanged(Unit* recipient, Aura* aura, bool removed, bool normalRemoval = false);
    void RedirectApplied(Player* caster, Spell* spell, std::uintptr_t cookie);
    bool ActiveRedirect(Player& tank, std::uint32_t root) const;
    std::optional<ThreatProcTicket> TakeThreatProc(Spell* spell);
    void ThreatProcHit(ThreatProcTicket const& ticket, Spell* spell, Unit* recipient, Aura* aura);
    void AuraApplied(Unit* recipient, Aura* aura);
    void AuraRemoved(Unit* recipient, Aura* aura);
    void Resurrected(Player* player, float restorePercent, bool applySickness);
    bool OwnsAssignedChannel(Player* player, Spell* channel) const;
    void Update(Map* map);
    void Clear();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
}  // namespace PlayerbotPve

#endif

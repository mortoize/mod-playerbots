/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SHADOW_AURA_MASTERY_H
#define PLAYERBOTS_SHADOW_AURA_MASTERY_H

#include <span>

#include "EncounterCastSignals.h"

class Player;
class PlayerbotAI;

namespace PlayerbotPve
{
class SupportReservations;
struct GroupRosterSnapshot;

std::optional<TaskToken> ScheduleShadowMastery(std::span<Player* const> ordered, GroupRosterSnapshot const& roster,
                                               SupportReservations& ledger, EncounterCastSignal const& signal,
                                               std::span<std::uint64_t const> recipients, Milliseconds now);
bool ShadowMasteryStillNeeded(PlayerbotAI& ai, SupportTask const& task, SupportReservations& ledger, Milliseconds now);
std::uintptr_t AmplifiedShadowArea(Player& caster, SupportTask const& task);
}  // namespace PlayerbotPve

#endif

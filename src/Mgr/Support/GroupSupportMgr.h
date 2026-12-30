/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_GROUP_SUPPORT_MGR_H
#define PLAYERBOTS_GROUP_SUPPORT_MGR_H

#include <memory>

#include "SupportReservations.h"

class Map;
class PlayerbotAI;
class Spell;
class Unit;

namespace PlayerbotPve
{
class SupportEffectObserver;
enum class EnemyCastLifecycle : std::uint8_t;

struct SupportRequest
{
    AbilityFamily Family = AbilityFamily::Unknown;
    std::uint64_t TargetGuid = 0;
    std::vector<std::uint64_t> Recipients;
    TimeWindow CastWindow;
    TimeWindow EffectWindow;
    TimeWindow CoverageWindow;
    SupportTrigger Trigger{};
    // Only automatic threat openers bind a live enemy. Explicit assignments retain their own target policy.
    std::uint64_t OpenerEnemyGuid = 0;
};

struct SupportAssignment
{
    SupportDecision Decision;
    TaskToken Token;
};
class GroupSupportMgr
{
public:
    static GroupSupportMgr& Instance();
    ~GroupSupportMgr();
    void UpdateMap(Map* map);
    void DestroyMap(Map* map);
    std::shared_ptr<SupportReservations> Bind(PlayerbotAI& ai);
    std::shared_ptr<SupportEffectObserver> Observer(Map* map);
    void EnemyCast(Spell* spell, EnemyCastLifecycle lifecycle);
    void EnemySourceDied(Unit* source);
    bool IsTriggerCurrent(Map* map, SupportTrigger const& trigger);
    SupportAssignment Schedule(PlayerbotAI& ai, SupportRequest const& request,
                               std::shared_ptr<ExecutionIntent const> authority = {});

private:
    GroupSupportMgr();
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
}  // namespace PlayerbotPve

#endif

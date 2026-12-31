/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNexusSpheres.h"

#include <algorithm>
#include <iterator>

#include "Creature.h"
#include "GameObject.h"
#include "Group.h"
#include "GroupSupportMgr.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveNexusOpening.h"
#include "PveReadinessRuntime.h"
#include "PveWaterPreparation.h"
#include "SupportExecutionPolicy.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
// Paired nexus.h, instance_nexus.cpp and db_world/gameobject.sql in dungeon goal order.
// Each passage uses the matching orb state. The preceding boss unlocks its selectable flag.
constexpr std::array<PveNativeSpawnAnchor, 3> Spheres{{{188526, 65547}, {188527, 65548}, {188528, 65549}}};

bool ObserveParty(Player& actor, PveNexusSphereFacts& facts)
{
    auto* group = actor.GetGroup();
    if (!group || group->isRaidGroup() || !group->IsMember(actor.GetGUID()) || group->GetMembersCount() > 5)
        return false;
    std::size_t members = 0;
    for (auto const& ref : actor.GetMap()->GetPlayers())
    {
        auto* player = ref.GetSource();
        auto* session = player ? player->GetSession() : nullptr;
        if (++members > 5 || !session || session->GetSessionOrigin() != SessionOrigin::Headless ||
            session->IsLoggingOut() || !player->IsInWorld() || player->IsDuringRemoveFromWorld() ||
            player->IsBeingTeleported() || !player->IsAlive() || player->IsGameMaster() || player->IsInCombat() ||
            player->GetGroup() != group || !group->IsMember(player->GetGUID()) || !actor.InSamePhase(player) ||
            player->GetCharmerGUID() || player->GetVehicle() || !PlayerbotAccess::CanUse(player) ||
            PlayerbotAdmin::IsBlocked(player->GetGUID()) || PlayerbotAdmin::IsHeld(player->GetGUID()) ||
            PlayerbotAdmin::IsSaving(player->GetGUID()) || player->IsNonMeleeSpellCast(false))
            return false;
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        if (!ai || ai->GetBot() != player || ai->GetMaster() || ai->GetSupportState().IsPaused())
            return false;
        if (ai->HasStrategy("stay", BOT_STATE_NON_COMBAT) || ai->HasStrategy("guard", BOT_STATE_NON_COMBAT))
            facts.StayOrGuard = true;
    }
    return members && members == group->GetMembersCount();
}

}  // namespace

std::optional<PveNativeSpawnAnchor> SelectPveNexusSphere(PveContentObservation const& content, std::uint8_t difficulty,
                                                         std::uint16_t goal)
{
    if (content.ProfileId != 576 || content.ProfileVersion != 1 || goal < 4 || goal > 6)
        return std::nullopt;
    auto next = SelectPveDungeonEncounterGoal(content, difficulty);
    if (next.State != PveObjectiveState::Pending || next.InProgress || next.Goal != goal)
        return std::nullopt;
    auto goals = FindPveDungeonEncounterGoals(576, 1);
    auto const& selectors = FindPveContentProfile(576)->Selectors;
    if (goals.size() != 7)
        return std::nullopt;
    for (auto const& stage : goals)
    {
        auto it = std::find_if(selectors.begin(), selectors.end(),
                               [&](auto const& entry) { return entry.Symbol == stage.Selector; });
        if (it == selectors.end() || it->Kind != PveNativeSelectorKind::BossState)
            return std::nullopt;
        auto state = content.Values[std::distance(selectors.begin(), it)];
        if (stage.Id <= 3 && state != DONE)
            return std::nullopt;
        if (stage.Id == 7 && state != NOT_STARTED)
            return std::nullopt;
        if (stage.Id >= 4 && stage.Id <= 6 && state != DONE && state != TO_BE_DECIDED && state != NOT_STARTED)
            return std::nullopt;
    }
    return Spheres[goal - 4];
}

bool MatchesPveNexusSphere(PveContentObservation const& content, std::uint8_t difficulty,
                           PveNexusSphereObservation const& sphere, PveNexusSphereFacts const& facts)
{
    auto expected = SelectPveNexusSphere(content, difficulty, sphere.Goal);
    return expected && expected->Entry == sphere.Source.Entry && expected->Spawn == sphere.Source.Spawn &&
           sphere.Guid && sphere.Actor && sphere.Instance && sphere.SampledAt && facts.AutonomousParty &&
           !facts.StayOrGuard && facts.OriginalSelectableGoober && facts.FrozenKeristrasza &&
           facts.DirectUseAvailable && facts.InReach;
}

namespace
{
std::optional<PveNexusSphereObservation> ObserveSphere(PlayerbotAI& ai, PveNexusApproach* approach)
{
    auto* actor = ai.GetBot();
    if (!sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !IsPveContentCoreCurrent() ||
        !actor || !actor->IsInWorld() || actor->GetMapId() != 576 || !actor->GetInstanceId() ||
        sPlayerbotsMgr.GetLifecycleAI(actor) != &ai || actor->m_mover != actor || actor->IsMounted() ||
        actor->IsInFlight() || actor->IsFlying() || actor->GetTransport() ||
        (!approach && (!actor->IsStopped() || !actor->CanUseGameObjectNow())))
        return std::nullopt;
    PveNexusSphereFacts facts;
    facts.AutonomousParty = ObserveParty(*actor, facts);
    if (!facts.AutonomousParty || facts.StayOrGuard)
        return std::nullopt;
    auto* map = actor->GetMap()->ToInstanceMap();
    auto* instance = map ? map->GetInstanceScript() : nullptr;
    auto content = instance ? CapturePveContent(*instance) : std::nullopt;
    if (!content || map->GetDifficulty() > 1)
        return std::nullopt;
    auto mode = static_cast<std::uint8_t>(map->GetDifficulty());
    auto goal = SelectPveDungeonEncounterGoal(*content, mode).Goal;
    auto source = SelectPveNexusSphere(*content, mode, goal);
    if (!source)
        return std::nullopt;
    auto const* data = sObjectMgr->GetGameObjectData(source->Spawn);
    auto range = map->GetGameObjectBySpawnIdStore().equal_range(source->Spawn);
    if (!data || !data->dbData || data->mapid != 576 || data->id != source->Entry || data->spawnMask != 3 ||
        data->phaseMask != 1 || range.first == range.second || std::next(range.first) != range.second)
        return std::nullopt;
    auto* go = range.first->second;
    if (!go || go->GetGameObjectData() != data || go->GetMap() != map || !go->IsInWorld() ||
        go->GetEntry() != source->Entry || go->GetSpawnId() != source->Spawn || go->GetPhaseMask() != data->phaseMask ||
        !go->InSamePhase(actor) || !go->GetGOInfo() || go->GetOwnerGUID() || !go->AI() ||
        go->GetGOInfo()->AIName != "SmartGameObjectAI")
        return std::nullopt;
    facts.OriginalSelectableGoober =
        go->GetGoType() == GAMEOBJECT_TYPE_GOOBER && go->GetGOInfo()->GetLockId() == 0 && go->isSpawned() &&
        go->GetGoState() == GO_STATE_READY && go->getLootState() == GO_READY &&
        go->HasGameObjectFlag(GO_FLAG_NODESPAWN) && !go->HasGameObjectFlag(GO_FLAG_IN_USE) &&
        !go->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE) && !go->HasGameObjectFlag(GO_FLAG_INTERACT_COND) &&
        !go->HasGameObjectFlag(GO_FLAG_LOCKED);
    facts.InReach = go->IsWithinDistInMap(actor, go->GetInteractionDistance()) && actor->IsWithinLOSInMap(go);
    // The 4 in gameobject_template is size. Data0 is zero for all three
    // spheres. Spell::CheckCast rejects OPEN_LOCK for a lockless object.
    facts.DirectUseAvailable = go->CanBeUsedDirectlyBy(actor);
    // db_world/smart_scripts.sql sends SetData to nearest living 26723 within 100 yards.
    // boss_keristrasza.cpp removes the prison only when all three orb BossStates are DONE.
    auto anchors = ObservePveDungeonGoalAnchors(*map, 1, 7, actor->GetPhaseMask());
    if (!anchors || anchors->size() != 1)
        return std::nullopt;
    auto* boss = map->GetCreature(ObjectGuid(anchors->front().Guid));
    facts.FrozenKeristrasza = boss && boss->IsAlive() && boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE) &&
                              boss->HasAura(47854) && go->FindNearestCreature(26723, 100.0f) == boss;
    PveNexusSphereObservation result{
        goal,          *source, go->GetGUID().GetRawValue(), actor->GetGUID().GetRawValue(), map->GetInstanceId(),
        MonotonicNow()};
    if (approach)
    {
        if (!facts.OriginalSelectableGoober || !facts.FrozenKeristrasza || !facts.DirectUseAvailable || !result.Guid ||
            !result.Actor || !result.SampledAt || !result.Instance)
            return {};
        *approach = {static_cast<std::uint16_t>(200 + goal),
                     {go->GetPositionX(), go->GetPositionY(), go->GetPositionZ()},
                     facts.InReach,
                     boss->GetGUID().GetRawValue()};
        if (!InNexusChamber(approach->Destination))
            return {};
        return result;
    }
    if (!MatchesPveNexusSphere(*content, mode, result, facts))
        return std::nullopt;
    return result;
}

}  // namespace

std::optional<PveNexusSphereObservation> ObservePveNexusSphere(PlayerbotAI& ai) { return ObserveSphere(ai, nullptr); }

std::optional<PveNexusApproach> ObserveNexusApproach(PlayerbotAI& ai)
{
    PveNexusApproach approach;
    if (!IsPveQuietProvisioningCohort(ai) || !ObserveSphere(ai, &approach))
        return {};
    return approach;
}

namespace
{
std::optional<NexusOpening> CurrentOpening(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    if (!player || !player->IsInWorld() || player->GetMapId() != 576 || !player->GetGroup() ||
        !sPlayerbotAIConfig.AutonomousPveEnabled || !GroupSupportMgr::Instance().Observer(player->GetMap()))
        return {};
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != ExecutionOrigin::Automatic)
        return {};
    auto now = MonotonicNow();
    auto frame =
        PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), 576, player->GetInstanceId(), now);
    if (!frame || frame->Members.size() != 5 || frame->ProfileVersion != 1)
        return {};
    auto actor = CapturePveActor(player, &ai);
    auto tank =
        std::find_if(frame->Members.begin(), frame->Members.end(), [](auto const& m) { return m.Role == Role::Tank; });
    if (tank == frame->Members.end() || tank->Actor.Ticket.Actor != actor || !IsPveQuietProvisioningCohort(ai))
        return {};
    auto owner = PveRunOwnershipStore::Instance().Read(frame->Group, actor, now);
    if (!owner || (owner->State != PveRunState::Staging && owner->State != PveRunState::Running) ||
        owner->Control != frame->Control || owner->DatabaseRevision != frame->DatabaseRevision ||
        owner->ProfileId != 576 || owner->ProfileVersion != 1 || owner->Instance != frame->Instance ||
        owner->Difficulty != frame->Difficulty || owner->RunAuthority != frame->RunAuthority ||
        owner->Policy != frame->Policy || owner->GroupAuthority != frame->GroupAuthority)
        return {};
    // Never open the last prison while a party member is still approaching.
    for (auto const& ref : player->GetMap()->GetPlayers())
    {
        auto* p = ref.GetSource();
        if (!p || !p->IsStopped() || p->isMoving() || p->IsFalling() || p->GetTradeData() || !p->IsStandState() ||
            !p->GetMaxHealth() || uint64(p->GetHealth()) * 10 < uint64(p->GetMaxHealth()) * 9 ||
            !InNexusChamber({p->GetPositionX(), p->GetPositionY(), p->GetPositionZ()}) ||
            (p != player && (p->GetExactDist(player) > 8 || !p->IsWithinLOSInMap(player))))
            return {};
    }
    auto sphere = ObservePveNexusSphere(ai);
    if (!sphere || !frame->IsCurrent(MonotonicNow()) || !owner->IsCurrent(MonotonicNow()))
        return {};
    return NexusOpening{*sphere,
                        frame->Control,
                        actor,
                        frame->RunAuthority,
                        frame->Policy,
                        frame->GroupAuthority,
                        tank->Actor.Authority,
                        tank->Actor.ControlAuthority};
}
}  // namespace

bool SameNexusOpening(NexusOpening const& original, NexusOpening const& current, Milliseconds now)
{
    auto const& a = original.Sphere;
    auto const& b = current.Sphere;
    auto same = [](auto const& x, auto const& y) { return x && x == y && x->load(std::memory_order_acquire); };
    return a.SampledAt && a.SampledAt <= b.SampledAt && b.SampledAt <= now && now - a.SampledAt <= 3000 &&
           original.Actor.IsValid() && !original.Actor.Human && original.Actor == current.Actor &&
           a.Actor == original.Actor.Guid && a.Actor == b.Actor && a.Instance && a.Instance == b.Instance &&
           a.Goal == b.Goal && a.Guid && a.Guid == b.Guid && a.Source.Entry == b.Source.Entry &&
           a.Source.Spawn == b.Source.Spawn && original.Control.IsValid() && original.Control == current.Control &&
           same(original.Authority, current.Authority) && same(original.Group, current.Group) &&
           same(original.Policy, current.Policy) && same(original.Controller, current.Controller) &&
           same(original.Spatial, current.Spatial);
}

bool HasNexusOpening(PlayerbotAI& ai) { return CurrentOpening(ai).has_value(); }

bool NexusOpeningAction::Execute(Event)
{
    auto original = CurrentOpening(*botAI);
    if (!original || !SupportExecutionPolicy::AllowAction(*botAI, *this))
        return false;
    auto current = CurrentOpening(*botAI);
    if (!current || !SameNexusOpening(*original, *current, MonotonicNow()))
        return false;
    auto* player = botAI->GetBot();
    auto* map = player->GetMap()->ToInstanceMap();
    auto* instance = map ? map->GetInstanceScript() : nullptr;
    if (!instance || !player->GetSession() || player->GetSession()->GetPlayer() != player)
        return false;
    auto goals = FindPveDungeonEncounterGoals(576, 1);
    auto symbol = goals[current->Sphere.Goal - 1].Selector;
    auto selectors = FindPveContentProfile(576)->Selectors;
    auto it = std::find_if(selectors.begin(), selectors.end(), [&](auto const& row) { return row.Symbol == symbol; });
    if (it == selectors.end() || it->Kind != PveNativeSelectorKind::BossState)
        return false;
    // Mirror WorldSession::HandleGameObjectUseOpcode and the Ulduar harpoon action.
    // Only the original instance script may advance this exact objective.
    WorldPacket use(CMSG_GAMEOBJ_USE);
    use << ObjectGuid(current->Sphere.Guid);
    player->GetSession()->HandleGameObjectUseOpcode(use);
    return instance->GetBossState(it->Value) == DONE;
}
}  // namespace PlayerbotPve

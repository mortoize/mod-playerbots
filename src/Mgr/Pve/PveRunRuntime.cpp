/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRunRuntime.h"

#include <array>
#include <boost/uuid/random_generator.hpp>
#include <cmath>
#include <map>
#include <set>

#include "CreatureData.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "InstanceSaveMgr.h"
#include "LFGMgr.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveCandidateDiscovery.h"
#include "PveContentCatalog.h"
#include "PveCurrentRunRecovery.h"
#include "PveFormationPlanner.h"
#include "PveNativeBindings.h"
#include "PveNativeRecovery.h"
#include "PveNativeRunBridge.h"
#include "PveOnyxiaWorkload.h"
#include "PveRaidAssignments.h"
#include "PveReadinessRuntime.h"
#include "RBAC.h"
#include "RandomPlayerbotMgr.h"
#include "Realm.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "World.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
bool IsPvePoolSessionAvailable(Player const* player)
{
    auto* session = player ? player->GetSession() : nullptr;
    return session && session->GetSessionOrigin() == SessionOrigin::Headless && !session->IsLoggingOut() &&
           player->IsInWorld() && !player->IsDuringRemoveFromWorld() && !player->IsBeingTeleported();
}

namespace
{
struct Runtime
{
    PveNativeRunBridge Native;
    PveRunRepository Repository{PlayerbotsDatabase};
    std::unique_ptr<PveRunRecovery> Recovery;
    PveAuthoritySource RecoveryPolicy;
    std::unique_ptr<PveRunController> Controller;
    std::unique_ptr<PveCurrentRunRecovery> CurrentRecovery;
    PveAuthoritySource Policy;
    PveId Boot;
    PveRunLimits Limits;
    bool Active = false;
    std::optional<PveReadinessQuery> DiscoveryQuery;
    std::optional<PveFormationRequest> DiscoveryRequest;
    std::vector<PveActorIdentity> DiscoveryActors;
    PveDiscoveryBatch Discovery;
    Milliseconds NextDiscoveryScan = 0;
    Milliseconds NextDiscoveryProfile = 0;
    std::size_t DiscoveryProfile = 0;
    std::array<std::uint8_t, PveContentProfiles.size()> NextRaidDifficulty{};
    ObjectGuid DiscoveryCursor;
};

std::unique_ptr<Runtime> State;
bool ShuttingDown = false;
std::uint64_t RetryAt = 0;
Milliseconds NextReadinessPrune = 0;

PveRunLimits Limits()
{
    return {sPlayerbotAIConfig.AutonomousPveMaxDungeons, sPlayerbotAIConfig.AutonomousPveMaxRaids,
            static_cast<std::uint8_t>(std::min(sPlayerbotAIConfig.AutonomousPvePoolPercent, 100u))};
}

bool Available()
{
    return !ShuttingDown && sPlayerbotAIConfig.Enabled && sPlayerbotAIConfig.GroupSupportEnabled &&
           sPlayerbotAIConfig.AutonomousPvePoolPercent <= 100;
}

bool Enabled() { return Available() && sPlayerbotAIConfig.AutonomousPveEnabled; }

PveId RecoveryId()
{
    try
    {
        return GeneratePveId();
    }
    catch (std::exception const& error)
    {
        LOG_ERROR("playerbots", "Cannot create PvE recovery identity: {}", error.what());
        return {};
    }
}

PveRecoveryNativeProof RecoveryProof(PveStoredRun const& stored)
{
    auto policy = State->RecoveryPolicy.Capture();
    auto native = CapturePveNativeRecoveryProof(stored, policy);
    if (native.State != PveRecoveryNativeState::Cleared || !stored.NativeCleanupOperation.IsValid())
        return native;
    return State->Native.ObserveCleanupDatabaseAfter(stored, policy);
}

bool EnsureBase(std::uint64_t now)
{
    if (!Available() || now < RetryAt)
        return false;
    if (!State)
    {
        try
        {
            auto state = std::make_unique<Runtime>();
            state->Boot = GeneratePveId();
            State = std::move(state);
        }
        catch (std::exception const& error)
        {
            LOG_ERROR("playerbots", "Cannot initialize autonomous PvE identity: {}", error.what());
            RetryAt = now + 5000;
            return false;
        }
    }
    if (!State->Recovery)
        State->Recovery =
            std::make_unique<PveRunRecovery>(State->Repository, realm.Id.Realm, State->Boot, RecoveryProof, RecoveryId);
    return true;
}

bool Ensure(std::uint64_t now)
{
    if (!Enabled() || !EnsureBase(now))
        return false;
    auto recovery = State->Recovery->Statistics();
    // A previous boot's unresolved binding can collide with a newly allocated native
    // GUID. Do not organize new groups until the old owners have been reconciled.
    if (!recovery.StartupScanComplete || recovery.Unresolved || recovery.Stopped)
        return false;
    auto limits = Limits();
    if (State->Active && (State->Limits.Dungeons != limits.Dungeons || State->Limits.Raids != limits.Raids ||
                          State->Limits.PoolPercent != limits.PoolPercent))
    {
        State->Policy.Revoke();
        State->Controller->Stop();
        State->Active = false;
    }
    if (!State->Active && !State->Repository.Pending() && (!State->Controller || !State->Controller->Runs()))
    {
        // A stopped scheduler may still have the previous limit's query cached.
        State->NextDiscoveryProfile = 0;
        State->Limits = limits;
        State->CurrentRecovery.reset();
        State->Controller =
            std::make_unique<PveRunController>(State->Repository, State->Native, realm.Id.Realm, State->Boot, limits,
                                               SharedPveActorClaims(), GeneratePveId);
        State->Active = true;
    }
    return State->Active;
}

PveActorIdentity DiscoverableActor(Player* player)
{
    if (!IsPvePoolSessionAvailable(player) || !sRandomPlayerbotMgr.IsRandomBot(player) || player->GetGroup() ||
        player->GetGroupInvite() || PlayerbotAdmin::IsBlocked(player->GetGUID()) ||
        PlayerbotAdmin::IsHeld(player->GetGUID()) || PlayerbotAdmin::IsSaving(player->GetGUID()) ||
        SharedPveActorClaims()->Contains(player->GetGUID().GetRawValue()) ||
        sLFGMgr->GetState(player->GetGUID()) != lfg::LFG_STATE_NONE)
        return {};
    return CapturePveActor(player, sPlayerbotsMgr.GetLifecycleAI(player));
}

std::size_t EligiblePool()
{
    std::size_t count = 0;
    for (auto const& [guid, player] : sRandomPlayerbotMgr.GetAllBots())
    {
        if (!player || !player->GetSession() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
            !sRandomPlayerbotMgr.IsRandomBot(player))
            continue;
        // Count each claimed bot once, including during a native worldport.
        // For free bots use exactly the discovery predicate, including claims
        // made outside this controller. An unavailable bot cannot inflate the cap.
        if (State->Controller->Holds(guid.GetRawValue()) || DiscoverableActor(player).IsValid())
            ++count;
    }
    return count;
}
// World owner, read-only paired templates. Creature::SelectLevel, _GetHealthMod and
// CreatureBaseStats::GenerateHealth define this baseline, before spawn hooks or instance scaling.
// World thread. Paired db_world.creature, creature_template, smart_scripts and Creature::SelectLevel.
// This is template HP before spawning, not live creature state, remaining health or an instance reservation.
std::optional<PveRandomUkWork> CaptureRandomUkWork(std::uint8_t mode)
{
    if (mode > 1 || !IsPveContentCoreCurrent())
        return std::nullopt;
    for (auto spawn : {126047u, 126048u})
    {
        auto const* data = sObjectMgr->GetCreatureData(spawn);
        if (!data || data->spawnId != spawn || data->mapid != 574 || data->id != 23961 ||
            !(data->spawnMask & (1u << mode)) || !(data->phaseMask & 1))
            return std::nullopt;
    }
    auto const* normal = sObjectMgr->GetCreatureTemplate(23961);
    if (!normal || normal->DifficultyEntry[0] != 30747)
        return std::nullopt;
    auto const* guard = mode ? sObjectMgr->GetCreatureTemplate(30747) : normal;
    if (!guard || guard->Entry != (mode ? 30747u : 23961u) || guard->minlevel != (mode ? 80 : 70) ||
        guard->maxlevel != (mode ? 81 : 70) || guard->expansion != EXPANSION_WRATH_OF_THE_LICH_KING ||
        guard->rank != CREATURE_ELITE_ELITE || guard->unit_class != CLASS_WARRIOR || !(guard->ModHealth > 0))
        return std::nullopt;
    PveRandomUkWork work;
    work.Mode = mode;
    work.GuardTemplate = guard->Entry;
    auto rate = sWorld->getRate(RATE_CREATURE_ELITE_ELITE_HP);
    for (auto level = guard->minlevel; level <= guard->maxlevel; ++level)
    {
        auto const* stats = sObjectMgr->GetCreatureBaseStats(level, guard->unit_class);
        if (!stats)
            return std::nullopt;
        auto raw = std::ceil(stats->BaseHealth[guard->expansion] * guard->ModHealth);
        if (!(raw >= 1 && raw < 4294967296.0f))
            return std::nullopt;
        auto hp = stats->GenerateHealth(guard) * rate;
        if (!(hp >= 1 && hp < 4294967296.0f))
            return std::nullopt;
        auto value = static_cast<std::uint32_t>(hp);
        if (!work.MinimumHealth || value < work.MinimumHealth)
            work.MinimumHealth = value;
        work.MaximumHealth = std::max(work.MaximumHealth, value);
    }
    work.Slap = mode ? 59606u : 42780u;
    auto const* spell = sSpellMgr->GetSpellInfo(work.Slap);
    if (!spell || spell->SchoolMask != SPELL_SCHOOL_MASK_NORMAL)
        return std::nullopt;
    auto const& effect = spell->Effects[0];
    if (effect.Effect != SPELL_EFFECT_SCHOOL_DAMAGE || effect.RealPointsPerLevel != 0 ||
        effect.PointsPerComboPoint != 0 || effect.BasePoints < 0 || effect.DieSides < 1)
        return std::nullopt;
    work.SlapMaximum = static_cast<std::uint32_t>(effect.BasePoints) + static_cast<std::uint32_t>(effect.DieSides);
    return work;
}

PveRandomSlotAssessment AssessNativeRandomSlot(PveRandomDungeonSlot const& slot,
                                               std::span<PveFormationCandidate const> selected)
{
    auto report = MeasurePveNativeRandomParty(slot, selected);
    if (!report)
        return {};
    if (report->PackMinimumHealth)
        LOG_DEBUG("playerbots",
                  "RDF UK mode={} guards-template-hp={}-{} raw-double-slap-margin={} tank-taunt={} "
                  "tank-reset-ms={} direct-heal-rank={} heal-base={} heal-cost={} solo-base={} until-ms=4499",
                  unsigned(slot.Difficulty), report->PackMinimumHealth, report->PackMaximumHealth,
                  report->RawSlapMargin, report->Members[0].Taunt, report->Members[0].WeaponResetMs.value_or(0),
                  report->Members[1].Learned, report->Members[1].DirectBaseMinimum, report->Members[1].ManaSpent,
                  report->CasterBaseMinimum);
    if (auto const& window = report->UkManaWindow; window)
    {
        auto const& cycle = window->FirstCycle;
        LOG_DEBUG("playerbots",
                  "RDF UK mode={} shared-mana-ms={} timed-bolts={}/{}/{} bolt-mana-with-final={}/{}/{} "
                  "direct-heals-known={} direct-heals={} pre-slap-budgeted-bolt-base={} first-cycle-known={} "
                  "first-cycle-ms={} first-cycle-funded={} target-outcomes-unmeasured",
                  unsigned(slot.Difficulty), window->HorizonMs, window->TimedBolts[0], window->TimedBolts[1],
                  window->TimedBolts[2], window->CommittedMana[0], window->CommittedMana[1], window->CommittedMana[2],
                  window->DirectHeals.has_value(), window->DirectHeals.value_or(0), window->PreSlapBoltBase,
                  cycle.has_value(), cycle ? cycle->CompletionMs : 0, cycle && cycle->Funded());
    }
    if (auto const& opening = report->UkOpening; opening)
        LOG_DEBUG("playerbots",
                  "RDF UK mode={} tank-knowledge={} pair-rage={} first-heal-ms={} heal-cost-known={} heal-cost={} "
                  "caster-mana={} normal-resources={} resource-observation-only",
                  unsigned(slot.Difficulty), int(opening->TankKnowledge), int(opening->PairRage),
                  opening->FirstHealMs.value_or(0), opening->HealCost.has_value(), opening->HealCost.value_or(0),
                  int(opening->CasterMana), int(opening->NormalResources));
    return report->Assessment;
}

std::optional<PveOnyxiaWorkload> CaptureOnyxiaWorkload(std::uint8_t mode)
{
    if (mode > 1 || !IsPveContentCoreCurrent())
        return std::nullopt;
    auto creature = [mode](std::uint32_t base, std::uint32_t large, std::uint8_t level,
                           std::uint32_t rank) -> CreatureTemplate const*
    {
        auto const* original = sObjectMgr->GetCreatureTemplate(base);
        if (!original || original->DifficultyEntry[0] != large)
            return nullptr;
        auto const* info = mode ? sObjectMgr->GetCreatureTemplate(large) : original;
        return info && info->minlevel == level && info->maxlevel == level && info->unit_class == CLASS_WARRIOR &&
                       info->expansion == EXPANSION_WRATH_OF_THE_LICH_KING && info->rank == rank
                   ? info
                   : nullptr;
    };
    auto const* boss = creature(10184, 36538, 83, CREATURE_ELITE_WORLDBOSS);
    auto const* guard = creature(36561, 36571, 80, CREATURE_ELITE_ELITE);
    auto const* whelp = creature(11262, 36566, 80, CREATURE_ELITE_NORMAL);
    if (!boss || !guard || !whelp)
        return std::nullopt;
    auto health = [](CreatureTemplate const* info, float rate) -> std::uint32_t
    {
        auto const* stats = sObjectMgr->GetCreatureBaseStats(info->minlevel, CLASS_WARRIOR);
        if (!stats || !(rate > 0) || !(info->ModHealth > 0))
            return 0;
        auto raw = std::ceil(stats->BaseHealth[info->expansion] * info->ModHealth);
        if (!(raw >= 1 && raw < 4294967296.0f))
            return 0;
        auto result = stats->GenerateHealth(info) * rate;
        return result >= 1 && result < 4294967296.0f ? static_cast<std::uint32_t>(result) : 0;
    };
    // SpellMgr::GetSpellIdForDifficulty uses the caster map. Outdoor candidates are not Onyxia.
    // Read the verified normal-mode SpellDifficulty rows and the loaded SpellInfo directly.
    auto roll = [mode](std::uint32_t base, std::uint32_t large, std::size_t index,
                       std::uint32_t school) -> std::uint32_t
    {
        auto const* variants = sSpellDifficultyStore.LookupEntry(sSpellMgr->GetSpellDifficultyId(base));
        if (!variants || variants->SpellID[0] != static_cast<std::int32_t>(base) ||
            variants->SpellID[1] != static_cast<std::int32_t>(large))
            return 0;
        auto const* spell = sSpellMgr->GetSpellInfo(mode ? large : base);
        if (!spell || spell->SchoolMask != school || index >= spell->GetEffects().size())
            return 0;
        auto const& effect = spell->GetEffects()[index];
        if (effect.Effect != SPELL_EFFECT_SCHOOL_DAMAGE || effect.RealPointsPerLevel != 0 ||
            effect.PointsPerComboPoint != 0 || effect.BasePoints < 0 || effect.DieSides < 1)
            return 0;
        return static_cast<std::uint32_t>(effect.BasePoints) + static_cast<std::uint32_t>(effect.DieSides);
    };
    PveOnyxiaWorkload work;
    work.Mode = mode;
    work.BossHealth = health(boss, sWorld->getRate(RATE_CREATURE_ELITE_WORLDBOSS_HP));
    work.GuardHealth = health(guard, sWorld->getRate(RATE_CREATURE_ELITE_ELITE_HP));
    work.WhelpHealth = health(whelp, sWorld->getRate(RATE_CREATURE_NORMAL_HP));
    work.MainHandIntervalMs = boss->BaseAttackTime;
    work.BreathBaseMaximum = roll(18435, 68970, 0, SPELL_SCHOOL_MASK_FIRE);
    work.WingBaseMaximum = roll(18500, 69293, 1, SPELL_SCHOOL_MASK_NORMAL);
    work.FireballBaseMaximum = roll(18392, 68926, 0, SPELL_SCHOOL_MASK_FIRE);
    if (!work.Valid())
        return std::nullopt;
    return work;
}

bool ObserveOnyxiaBaseline(PveOnyxiaWorkload const& workload, std::span<PveReadinessSnapshot const> actors,
                           Milliseconds now)
{
    auto report = MeasurePveOnyxiaRoster(workload, actors, now);
    if (!report || report->TankBreathMargins.size() != 2)
        return false;
    for (auto const& actor : actors)
    {
        for (auto const& spell : actor.Spells)
        {
            if (spell.Family != AbilityFamily::Unknown || spell.Knowledge != Readiness::Ready ||
                !std::binary_search(PveOnyxiaRoots.begin(), PveOnyxiaRoots.end(), spell.RequestedSpell))
                continue;
            auto const* info = sSpellMgr->GetSpellInfo(spell.LearnedSpell);
            if (!info || !info->GetFirstRankSpell() || info->GetFirstRankSpell()->Id != spell.RequestedSpell ||
                info->GetRecoveryTime())
                return false;
        }
    }
    LOG_DEBUG("playerbots",
              "Onyxia {} normal baseline hp={} ground={} air={} guard={} initial-whelps={} "
              "air-dps-to-first-guard={} breath={} wing={} fireball={} swing-ms={} "
              "tank-breath-margins={}/{} direct-healers={} base-10s={} ranged-casters={} base-46s={}",
              actors.size(), workload.BossHealth, workload.GroundDamage(), workload.AirDamage(), workload.GuardHealth,
              workload.LiftoffWhelpHealth(), workload.AirDamagePerSecondBeforeGuard(), workload.BreathBaseMaximum,
              workload.WingBaseMaximum, workload.FireballBaseMaximum, workload.MainHandIntervalMs,
              report->TankBreathMargins[0].second, report->TankBreathMargins[1].second, report->DirectHeals.size(),
              report->HealingBase, report->AirCasts.size(), report->AirBase);
    // This profile needs a measured direct-heal response and a measured ranged response. Unknown
    // rotations cannot substitute. This is additive to the existing full capacity and content gates.
    auto const& warder = report->Warder;
    LOG_DEBUG("playerbots",
              "Onyxia {} normal warder main={} main-knows-throw={} throw-users={} active-healers={} "
              "solo-heal-cost-only={} frost-casters={} target-stages-unmeasured",
              actors.size(), warder.Primary, warder.PrimaryThrowKnown, warder.ThrowUsers, warder.ActiveHeals,
              warder.SoloHeals, warder.FrostCasters);
    return !report->DirectHeals.empty() && !report->AirCasts.empty() && warder.HasOpeningInputs(workload.Mode);
}

bool ObserveOnyxiaProposal(PveRunProposal const& proposal, Milliseconds now)
{
    auto const& run = proposal.Reservation.Run;
    auto workload = CaptureOnyxiaWorkload(run.Difficulty);
    if (!workload || run.Map != 249 || run.Profile != "ONY" || run.ProfileVersion != 1 ||
        proposal.Actors.size() != proposal.Reservation.Participants.size())
        return false;
    for (auto const& actor : proposal.Actors)
    {
        auto const& members = proposal.Reservation.Participants;
        auto const& id = actor.Ticket.Actor;
        auto role = actor.CandidateRole == Role::Tank     ? PveMemberRole::Tank
                    : actor.CandidateRole == Role::Healer ? PveMemberRole::Healer
                                                          : PveMemberRole::Damage;
        if (std::none_of(members.begin(), members.end(),
                         [&](auto const& member)
                         {
                             return member.Guid == id.Guid && member.SessionEpoch == id.SessionEpoch &&
                                    member.AiEpoch == id.AiEpoch && member.ControlEpoch == actor.AiControlEpoch &&
                                    member.Role == role;
                         }))
            return false;
    }
    return ObserveOnyxiaBaseline(*workload, proposal.Actors, now);
}

void DiscoverCandidates(Milliseconds now)
{
    if (!State || !State->Active || !State->Limits.PoolPercent || now < State->NextDiscoveryScan ||
        !IsPveContentCoreCurrent())
        return;
    State->NextDiscoveryScan = now + 1000;
    if (now >= State->NextDiscoveryProfile)
    {
        State->NextDiscoveryProfile = now + PveDiscoveryProfileWindow;
        State->DiscoveryQuery.reset();
        State->DiscoveryRequest.reset();
        State->DiscoveryActors.clear();
        State->Discovery = {};
        constexpr std::array RandomCategories{lfg::RANDOM_DUNGEON_NORMAL_WOTLK, lfg::RANDOM_DUNGEON_HEROIC_WOTLK};
        constexpr std::size_t targets = PveContentProfiles.size() + RandomCategories.size();
        for (std::size_t count = 0; count < targets; ++count)
        {
            auto target = State->DiscoveryProfile;
            State->DiscoveryProfile = (State->DiscoveryProfile + 1) % targets;
            if (target < PveContentProfiles.size())
            {
                auto const& profile = PveContentProfiles[target];
                // Individual dungeon profiles are covered by the complete native
                // categories below. They have no standalone formation request.
                if (!profile.Raid || !State->Limits.Raids || profile.Status != PveContentStatus::Ready)
                    continue;
                auto request =
                    NextPveRaidFormationRequest(profile.Id, profile.Version, State->NextRaidDifficulty[target]);
                if (!request || request->Content != Readiness::Ready)
                    continue;
                State->DiscoveryRequest = std::move(request);
                State->DiscoveryQuery = PveReadinessQuery{profile.Id, profile.Version, {}, {}};
                State->DiscoveryQuery->Spells = RaidRequiredSpells(State->DiscoveryRequest->Roles);
                State->DiscoveryQuery->Items = {PveRaidHearthstone};
                if (profile.Id == 249)
                {
                    auto& roots = State->DiscoveryQuery->Spells;
                    roots.push_back(PveOnyxiaThrowRoot);
                    roots.insert(roots.end(), PveOnyxiaRoots.begin(), PveOnyxiaRoots.end());
                    std::sort(roots.begin(), roots.end());
                    roots.erase(std::unique(roots.begin(), roots.end()), roots.end());
                }
            }
            else
            {
                if (!State->Limits.Dungeons)
                    continue;
                auto category = CapturePveRandomCategory(RandomCategories[target - PveContentProfiles.size()]);
                auto request = category ? BuildPveRandomFormationRequest(std::move(*category)) : std::nullopt;
                if (!request || request->Content != Readiness::Ready)
                    continue;
                State->DiscoveryQuery = PveReadinessQuery{request->ProfileId, request->ProfileVersion, {}, {}};
                State->DiscoveryQuery->Spells.assign(PveRandomActionRoots.begin(), PveRandomActionRoots.end());
                State->DiscoveryRequest = std::move(request);
            }
            break;
        }
    }
    if (!State->DiscoveryQuery)
        return;  // Declared profiles do not start native sampling or organize groups.
    // Keep bots on the wrong continent out of the 128 map-sampling slots. Read only the
    // exterior map number here. Distance, phase, movement and terrain belong to the actor's map.
    std::set<std::uint32_t> exteriors;
    if (State->DiscoveryRequest && State->DiscoveryRequest->Raid)
    {
        auto const& rows = sObjectMgr->GetAllAreaTriggerTeleports();
        if (rows.size() > 4096)
            return;
        for (auto const& [id, row] : rows)
            if (id && row.target_mapId == State->DiscoveryRequest->Map)
                if (auto const* area = sObjectMgr->GetAreaTrigger(id))
                    if (auto const* outer = sMapStore.LookupEntry(area->map); outer && outer->IsWorldMap())
                        exteriors.insert(area->map);
        if (exteriors.empty())
            return;
    }
    auto discover = [&](Player* player)
    {
        if (!exteriors.empty() && (!player || !player->IsInWorld() || player->IsBeingTeleported() ||
                                   player->IsDuringRemoveFromWorld() || !exteriors.contains(player->GetMapId())))
            return PveActorIdentity{};
        auto actor = DiscoverableActor(player);
        if (actor.IsValid() && !CanPreservePveSavesOnFormation(actor.Guid))
            return PveActorIdentity{};
        // Keep the native raid difficulty. A map snapshot describes the current map, not the player's raid preference.
        if (actor.IsValid() && State->DiscoveryRequest && State->DiscoveryRequest->Raid &&
            player->GetRaidDifficulty() != State->DiscoveryRequest->Difficulty)
            return PveActorIdentity{};
        return actor;
    };
    auto& bots = sRandomPlayerbotMgr;
    auto end = bots.GetPlayerBotsEnd();
    auto next = bots.GetPlayerBotsAfter(State->DiscoveryCursor);
    if (next == end)
        next = bots.GetPlayerBotsBegin();
    std::size_t visited = 0, inspected = 0;
    auto scanLimit = exteriors.empty() ? 32u : 128u;
    for (; next != end && visited < scanLimit && inspected < 32 && State->DiscoveryActors.size() < 128;
         ++next, ++visited)
    {
        auto const& [guid, player] = *next;
        State->DiscoveryCursor = guid;
        if (!exteriors.empty() && (!player || !player->IsInWorld() || !exteriors.contains(player->GetMapId())))
            continue;
        ++inspected;
        auto actor = discover(player);
        if (!actor.IsValid() || actor.Human ||
            std::any_of(State->DiscoveryActors.begin(), State->DiscoveryActors.end(),
                        [&](auto const& current) { return current.Guid == actor.Guid; }))
            continue;
        State->DiscoveryActors.push_back(actor);
    }
    std::erase_if(State->DiscoveryActors,
                  [&](auto const& actor) { return discover(bots.GetPlayerBot(ObjectGuid(actor.Guid))) != actor; });
    State->Discovery = DiscoverPveFormationCandidates(PveReadinessStore::Instance(), *State->DiscoveryQuery,
                                                      State->DiscoveryActors, now, State->NextDiscoveryProfile);
    if (!State->DiscoveryRequest || !State->Discovery.Valid)
        return;
    auto const& request = *State->DiscoveryRequest;
    PveFormationDecision decision;
    if (request.Raid)
    {
        if (!State->Limits.Raids || State->Discovery.Candidates.size() < request.Roles.size() ||
            !IsPveProfileReady(request.ProfileId, request.ProfileVersion, true, request.Difficulty))
            return;
        // Use the exact native mode; downscaling could change the size or share an unintended save.
        auto difficulty = static_cast<Difficulty>(request.Difficulty);
        auto const* entry = sMapStore.LookupEntry(request.Map);
        auto const* mode = GetMapDifficultyData(request.Map, difficulty);
        if (!entry || !entry->IsRaid() || !mode || !sObjectMgr->GetInstanceTemplate(request.Map))
            return;
        // InstanceMap::GetMaxPlayers falls back to Map.dbc when the mode has no explicit limit.
        PveRaidEntryWindow window{request.Map, request.Difficulty,
                                  mode->maxPlayers ? mode->maxPlayers : entry->maxPlayers, entry->Expansion()};
        if (auto const* access = sObjectMgr->GetAccessRequirement(request.Map, difficulty))
        {
            // Player::Satisfy uses the portal settings, independently of the dungeon finder.
            if (!sWorld->getBoolConfig(CONFIG_INSTANCE_IGNORE_LEVEL))
            {
                window.MinimumLevel = access->levelMin;
                window.MaximumLevel = access->levelMax;
            }
            if (sWorld->getBoolConfig(CONFIG_DUNGEON_ACCESS_REQUIREMENTS_PORTAL_CHECK_ILVL))
                window.MinimumItemLevel = access->reqItemLevel;
        }
        std::vector<PveRaidApplicant> applicants;
        for (auto const& candidate : State->Discovery.Candidates)
        {
            auto const& actor = candidate.Actor.Ticket.Actor;
            auto* player = bots.GetPlayerBot(ObjectGuid(actor.Guid));
            if (!player || discover(player) != actor || !player->IsInWorld() || player->IsBeingTeleported() ||
                player->IsDuringRemoveFromWorld() || player->IsGameMaster() ||
                player->GetLevel() != candidate.Actor.Level)
                continue;
            auto entrance = PveRaidApproachStore::Instance().ReadSolo(candidate.Actor, request.Difficulty, now);
            if (!entrance || !HasPveRaidHearthstone(player, actor) ||
                EvaluatePveRandomPrerequisites(candidate.Actor) != Readiness::Ready)
                continue;
            // Keep the requested mode even on shared-ID raids. The native capture normalizes bind
            // difficulty and rejects missing, expired or inconsistent save data.
            std::array member{actor.Guid};
            auto bind = CapturePveNativeBindings(request.Map, request.Difficulty, actor.Guid, member);
            if (!bind || bind->Members.front().SessionEpoch != actor.SessionEpoch)
                continue;
            applicants.push_back(
                {actor, static_cast<std::uint8_t>(player->GetTeamId()), player->GetSession()->Expansion(),
                 static_cast<std::uint8_t>(player->GetRaidDifficulty()), bind->DestinationInstance,
                 window.MinimumItemLevel ? player->GetAverageItemLevelForDF() : 0.0f, entrance->Trigger});
        }
        PveOnyxiaEntryProbe probe;
        if (request.Map == 249)
        {
            auto workload = CaptureOnyxiaWorkload(request.Difficulty);
            if (!workload)
                return;
            probe = [work = *workload, now](std::span<PveReadinessSnapshot const> actors)
            { return ObserveOnyxiaBaseline(work, actors, now); };
        }
        decision = PlanPveRaidEntry(request, State->Discovery.Candidates, window, applicants, now,
                                    sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP), probe);
    }
    else
    {
        auto category = CapturePveRandomCategory(request.ProfileId);
        if (!category || !request.Random || *category != request.Random->Category)
        {
            State->DiscoveryRequest.reset();
            State->DiscoveryQuery.reset();
            State->DiscoveryActors.clear();
            State->Discovery = {};
            State->NextDiscoveryProfile = now;
            return;
        }
        if (State->Discovery.Candidates.size() < 5)
            return;
        auto windows = CapturePveRandomLevelWindows(*category);
        if (!windows)
            return;
        // Do not let a lower GUID with a known unsupported opening loadout hide a compatible actor.
        // Match every potential map even when a native level lock would currently hide it.
        bool requiresUk = std::any_of(category->Slots.begin(), category->Slots.end(),
                                      [](auto const& slot) { return slot.MapId == 574 && slot.ProfileVersion == 1; });
        // The native finder calculates its own item level, including empty slots and heirlooms.
        // Capture once per current actor, never once per possible destination.
        for (auto& candidate : State->Discovery.Candidates)
        {
            if (requiresUk)
            {
                auto const& snapshot = candidate.Actor;
                if (EvaluatePveRandomUkLoadout(snapshot) == Readiness::NotReady)
                    candidate.Capacity = Readiness::NotReady;
                else if (snapshot.CandidateRole == Role::Damage)
                    if (auto floor = MeasurePveUkCastFloor(snapshot); floor && !floor->Fits(1))
                        candidate.Capacity = Readiness::NotReady;

                if (candidate.Capacity == Readiness::NotReady)
                    continue;
            }
            auto const& actor = candidate.Actor.Ticket.Actor;
            auto* player = bots.GetPlayerBot(ObjectGuid(actor.Guid));
            if (!player || discover(player) != actor || !player->IsInWorld() || player->IsBeingTeleported() ||
                player->IsDuringRemoveFromWorld() || player->GetLevel() != candidate.Actor.Level)
                continue;
            candidate.Applicant = PveRandomApplicant{
                actor, player->GetAverageItemLevelForDF(), static_cast<std::uint8_t>(player->GetTeamId()),
                static_cast<std::uint8_t>(player->GetDungeonDifficulty()), player->GetSession()->Expansion()};
        }
        // Discovery is synchronous, for one category/difficulty and unique actor GUIDs. Discard these
        // observations after this pass. The native queue refreshes actual grouped locks including hooks.
        struct ApplicantAccess
        {
            Readiness Permission = Readiness::Unknown;
            std::map<std::uint32_t, Readiness> Maps;
        };
        std::map<std::uint64_t, ApplicantAccess> applicants;
        std::map<std::uint32_t, DungeonProgressionRequirements const*> requirementsByMap;
        // Mirror LFGMgr::InitializeLockedDungeons for the prospective group, where the sole tank leads.
        // Even with CONFIG_LFG_ALLOW_COMPLETED we retain the module's stricter progress and binding guards.
        auto mapAccess = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate, Player* player)
        {
            auto difficulty = static_cast<Difficulty>(slot.Difficulty);
            if (slot.Difficulty &&
                sInstanceSaveMgr->PlayerIsPermBoundToInstance(player->GetGUID(), slot.MapId, difficulty))
                return Readiness::NotReady;
            auto [entry, inserted] = requirementsByMap.try_emplace(slot.MapId, nullptr);
            if (inserted)
                entry->second = sObjectMgr->GetAccessRequirement(slot.MapId, difficulty);
            auto const* requirements = entry->second;
            if (!requirements)
                return Readiness::Ready;
            auto meets = [&](auto const& list, auto has)
            {
                for (auto const* requirement : list)
                {
                    if (!requirement)
                        return false;
                    if (requirement->checkLeaderOnly && candidate.Actor.CandidateRole != Role::Tank)
                        continue;
                    if (requirement->faction != TEAM_NEUTRAL && requirement->faction != player->GetTeamId(true))
                        continue;
                    if (!has(requirement->id))
                        return false;
                }
                return true;
            };
            return meets(requirements->items, [&](auto id) { return player->HasItemCount(id, 1); }) &&
                           meets(requirements->quests, [&](auto id) { return player->GetQuestRewardStatus(id); }) &&
                           meets(requirements->achievements, [&](auto id) { return player->HasAchieved(id); })
                       ? Readiness::Ready
                       : Readiness::NotReady;
        };
        PveRandomAccessProbe access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
        {
            auto const& actor = candidate.Actor.Ticket.Actor;
            auto [entry, inserted] = applicants.try_emplace(actor.Guid);
            auto& applicant = entry->second;
            auto* player = bots.GetPlayerBot(ObjectGuid(actor.Guid));
            if (!player || !player->GetSession())
                return Readiness::Unknown;
            if (inserted)
            {
                if (discover(player) != actor)
                    return Readiness::Unknown;
                // Native login initializes finder permissions. A cold or invalidated
                // session must not cause a synchronous RBAC query on the discovery tick.
                auto const* permissions = player->GetSession()->GetRBACData();
                if (!permissions)
                    return Readiness::Unknown;
                bool denied = !permissions->HasPermission(rbac::RBAC_PERM_JOIN_DUNGEON_FINDER) ||
                              (player->IsClass(CLASS_DEATH_KNIGHT) && !player->IsGameMaster() &&
                               !player->IsQuestRewarded(13188) && !player->IsQuestRewarded(13189));
                applicant.Permission = denied ? Readiness::NotReady : Readiness::Ready;
            }
            if (applicant.Permission != Readiness::Ready)
                return applicant.Permission;
            auto [result, fresh] = applicant.Maps.try_emplace(slot.MapId, Readiness::Unknown);
            if (fresh)
                result->second = mapAccess(slot, candidate, player);
            return result->second;
        };
        auto selected =
            SelectPveRandomLevelCohort(request, State->Discovery.Candidates, *windows, now,
                                       sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP), access);
        if (selected.empty())
            return;
        // Bind this pass only. The cached discovery request must never inherit another cohort's evidence.
        auto assessed = AssessPveRandomFormation(*category, selected, *windows, access, now, AssessNativeRandomSlot);
        if (!assessed)
            return;
        decision = PlanPveFormation(*assessed, selected, now);
    }
    if (decision.Proposal && ProposeAutonomousPveRun(std::move(*decision.Proposal)))
    {
        State->DiscoveryRequest.reset();
        State->DiscoveryQuery.reset();
        State->DiscoveryActors.clear();
        State->Discovery = {};
        State->NextDiscoveryProfile = now;
    }
}
}  // namespace

std::optional<PveRandomPartyWork> MeasurePveNativeRandomParty(PveRandomDungeonSlot const& slot,
                                                              std::span<PveFormationCandidate const> selected)
{
    auto uk = slot.MapId == 574 && slot.ProfileVersion == 1 ? CaptureRandomUkWork(slot.Difficulty) : std::nullopt;
    return MeasurePveRandomParty(slot, selected, MonotonicNow(), uk);
}

PveId GeneratePveId()
{
    static boost::uuids::random_generator generator;
    auto uuid = generator();
    PveId id;
    std::copy(uuid.begin(), uuid.end(), id.Bytes.begin());
    return id;
}

std::optional<PveId> ProposeAutonomousPveRun(PveRunProposal proposal)
{
    if (!IsPveContentCoreCurrent())
        return std::nullopt;
    if (proposal.Random)
    {
        auto category = CapturePveRandomCategory(proposal.Random->Category.CategoryId);
        if (!category || *category != proposal.Random->Category || proposal.Raid || proposal.Reservation.Run.Map ||
            EvaluatePveRandomCoverage(*category, proposal.Random->Coverage) != Readiness::Ready ||
            EvaluatePveRandomCohortSource(*proposal.Random, proposal.Actors, proposal.Reservation.Participants,
                                          proposal.Reservation.Run.ProfileVersion, MonotonicNow()) != Readiness::Ready)
            return std::nullopt;
    }
    else if (!IsPveProfileReady(proposal.ProfileId, proposal.Reservation.Run.ProfileVersion, proposal.Raid,
                                proposal.Reservation.Run.Difficulty))
        return std::nullopt;
    auto now = MonotonicNow();
    if (!Ensure(now))
        return std::nullopt;
    if (proposal.Raid)
    {
        if (proposal.ProfileId == 249 && !ObserveOnyxiaProposal(proposal, now))
            return std::nullopt;
        std::optional<PveRaidEntrance> common;
        std::uint32_t phases = ~0u;
        for (auto const& actor : proposal.Actors)
        {
            auto entrance = PveRaidApproachStore::Instance().ReadSolo(actor, proposal.Reservation.Run.Difficulty, now);
            phases &= actor.PhaseMask;
            auto* player = sRandomPlayerbotMgr.GetPlayerBot(ObjectGuid(actor.Ticket.Actor.Guid));
            if (!entrance || !phases || (common && *common != *entrance) ||
                entrance->Destination != proposal.Reservation.Run.Map ||
                actor.Ticket.Query.ProfileVersion != proposal.Reservation.Run.ProfileVersion ||
                !HasPveRaidHearthstone(player, actor.Ticket.Actor) ||
                EvaluatePveRandomPrerequisites(actor) != Readiness::Ready)
                return std::nullopt;
            common = *entrance;
        }
    }
    std::vector<std::uint64_t> members;
    for (auto const& member : proposal.Reservation.Participants)
    {
        if (!CanPreservePveSavesOnFormation(member.Guid))
            return std::nullopt;
        members.push_back(member.Guid);
    }
    std::set<std::uint32_t> maps;
    if (proposal.Random)
        for (auto const& slot : proposal.Random->Category.Slots)
            maps.insert(slot.MapId);
    else
        maps.insert(proposal.Reservation.Run.Map);
    proposal.FormationBindings.clear();
    for (auto map : maps)
    {
        auto bindings =
            CapturePveNativeBindings(map, proposal.Reservation.Run.Difficulty, proposal.LeaderGuid, members);
        if (!bindings)
            return std::nullopt;
        proposal.FormationBindings.push_back(std::move(*bindings));
    }
    auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
    if (!fingerprint)
        return std::nullopt;
    proposal.Reservation.Event.Detail = std::move(*fingerprint);
    try
    {
        proposal.Reservation.Run.Control = {realm.Id.Realm, GeneratePveId(), State->Boot, 1, 1};
        proposal.Reservation.Event.Operation = GeneratePveId();
        proposal.Reservation.Event.Step = "reserve";
        proposal.CreateOperation = GeneratePveId();
        proposal.GroupOperations = PlanPveGroupAssembly(proposal);
        for (auto& operation : proposal.GroupOperations)
            operation.Id = GeneratePveId();
    }
    catch (std::exception const& error)
    {
        LOG_ERROR("playerbots", "Cannot create autonomous PvE identity: {}", error.what());
        return std::nullopt;
    }
    proposal.Policy = State->Policy.Capture();
    auto run = proposal.Reservation.Run.Control.Run;
    return State->Controller->Submit(std::move(proposal), EligiblePool(), now) ? std::optional(run) : std::nullopt;
}

std::optional<PveAdmissionProgress> InspectAutonomousPveRun(PveId const& run)
{
    return State && State->Controller ? State->Controller->Inspect(run) : std::nullopt;
}

void UpdateAutonomousPveRuns()
{
    auto now = MonotonicNow();
    auto& readiness = PveReadinessStore::Instance();
    if (readiness.HasRequests() && now >= NextReadinessPrune)
    {
        readiness.Prune(now);
        NextReadinessPrune = now + PveReadinessStore::SampleInterval;
    }
    if (State)
        State->Repository.Update();
    if (EnsureBase(now))
        State->Recovery->Update(now);
    else if (State && State->Recovery)
    {
        State->RecoveryPolicy.Revoke();
        State->Recovery->Stop();
        State->Recovery.reset();
        State->CurrentRecovery.reset();
    }
    if (!Enabled() && State && State->Active)
    {
        State->Policy.Revoke();
        State->Controller->Stop();
        State->Active = false;
    }
    if (Enabled() && Ensure(now))
        DiscoverCandidates(now);
    if (State && State->Controller)
        State->Controller->Update(now);
    if (Available() && State && State->Controller)
    {
        if (!State->CurrentRecovery)
            State->CurrentRecovery = std::make_unique<PveCurrentRunRecovery>(
                State->Repository, realm.Id.Realm, State->Boot, RecoveryProof, RecoveryId,
                PveCurrentRecoveryHooks{[] { return State->Controller->CleanupRuns(); },
                                        [](PveId const& run) { return State->Controller->CaptureCleanup(run); },
                                        [](PveControlFence const& fence)
                                        { return State->Controller->AcknowledgeReleased(fence, true, true); }});
        State->CurrentRecovery->Update(now);
    }
}

void StopAutonomousPveRuns()
{
    ShuttingDown = true;
    if (State)
    {
        State->RecoveryPolicy.Revoke();
        State->Native.StopPersistence();
        if (State->Recovery)
            State->Recovery->Stop();
        if (State->CurrentRecovery)
            State->CurrentRecovery->Stop();
        State->Policy.Revoke();
        State->Active = false;
        if (State->Controller)
            State->Controller->Stop();
    }
}
}  // namespace PlayerbotPve

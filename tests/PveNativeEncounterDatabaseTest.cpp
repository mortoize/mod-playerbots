/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <sstream>
#include <thread>
#include <tuple>

#include "AcceptResurrectAction.h"
#include "AiObjectContext.h"
#include "AttackersValue.h"
#include "AutomaticManaSupport.h"
#include "AutomaticThreatSupport.h"
#include "CellImpl.h"
#include "CharmInfo.h"
#include "CombatAI.h"
#include "Corpse.h"
#include "CreatureAIFactory.h"
#include "CreatureScript.h"
#include "CreatureTextMgr.h"
#include "DBCfmt.h"
#include "DatabaseEnv.h"
#include "DruidTriggers.h"
#include "DynamicObject.h"
#include "EncounterCastObserver.h"
#include "EncounterHelpers.h"
#include "EncounterMarkers.h"
#include "Engine.h"
#include "FoodActions.h"
#include "GameGraveyard.h"
#include "GameObject.h"
#include "GameObjectAIFactory.h"
#include "GameTime.h"
#include "GenericTriggers.h"
#include "Group.h"
#include "GroupMgr.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "GroupSupportAi.h"
#include "GroupSupportMgr.h"
#include "HeroismCoveragePolicy.h"
#include "HoRNative.h"
#include "HoRWavePolicy.h"
#include "HunterTriggers.h"
#include "IccBqlVampiricBiteAction.h"
#include "IccReaperWindow.h"
#include "InstanceSaveMgr.h"
#include "InstanceScript.h"
#include "Item.h"
#include "LFG.h"
#include "LFGMgr.h"
#include "MageTriggers.h"
#include "MapGrid.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "MoveSplineInit.h"
#include "MovementGenerator.h"
#include "MySQLThreading.h"
#include "NativeMapParty.h"
#include "NativeResurrectRequest.h"
#include "NewRpgAction.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "PartyMemberSnaredTargetValue.h"
#include "PartyMemberToHeal.h"
#include "PartyMemberToResurrect.h"
#include "PartyMemberValue.h"
#include "PassiveAI.h"
#include "PathGenerator.h"
#include "Pet.h"
#include "PetAI.h"
#include "PetsAction.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PoSActions.h"
#include "PoSTriggers.h"
#include "PriestTriggers.h"
#include "PveActorClaims.h"
#include "PveContent.h"
#include "PveCorpseEntrance.h"
#include "PveCorpseReturn.h"
#include "PveDungeonGoals.h"
#include "PveEntranceMuster.h"
#include "PveEntranceMusterAction.h"
#include "PveFormationPlanner.h"
#include "PveGroundMovement.h"
#include "PveGroundPath.h"
#include "PveHealingTarget.h"
#include "PveInterruptAssignments.h"
#include "PveManaWorkload.h"
#include "PveMusterClearance.h"
#include "PveNativeAdmission.h"
#include "PveNativeBindings.h"
#include "PveNativeLfgState.h"
#include "PveNativeRunBridge.h"
#include "PveNexusSpheres.h"
#include "PveNpcCombatInput.h"
#include "PveOnyxiaRoute.h"
#include "PveOnyxiaWarderContact.h"
#include "PveOnyxiaWarderPolicy.h"
#include "PveOpeningPackGoals.h"
#include "PveOpeningPull.h"
#include "PveOrderedPackGoals.h"
#include "PvePartyPreservation.h"
#include "PveRaidEntrance.h"
#include "PveReadinessRuntime.h"
#include "PveRestDelay.h"
#include "PveRoleEquipmentConstraints.h"
#include "PveRunActionGuard.h"
#include "PveRunMapRuntime.h"
#include "PveRunMapStore.h"
#include "PveRunRuntime.h"
#include "PveUkDrakeDamage.h"
#include "PveUkForgeAssistance.h"
#include "PveUkForgeBudget.h"
#include "PveUkForgePatrol.h"
#include "PveUkMetalworkerPotential.h"
#include "PveUkMetalworkerWindow.h"
#include "PveUkPrince.h"
#include "PveUkSunderArmorPotential.h"
#include "PveUkWeaponsmithWindow.h"
#include "PveWaterPreparation.h"
#include "RaceMgr.h"
#include "RandomMovementGenerator.h"
#include "RandomPlayerbotMgr.h"
#include "ReleaseSpiritAction.h"
#include "ReputationMgr.h"
#include "ReviveFromCorpseAction.h"
#include "ScriptDefines/DatabaseScript.h"
#include "ScriptDefines/PetScript.h"
#include "ScriptDefines/PlayerScript.h"
#include "ScriptDefines/UnitScript.h"
#include "ScriptMgr.h"
#include "SmartAI.h"
#include "SmartScript.h"
#include "SocialMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellMgr.h"
#include "SpellScriptLoader.h"
#include "SupportAttackInterval.h"
#include "SupportCapability.h"
#include "SupportCriticalHealStage.h"
#include "SupportDirectHealStage.h"
#include "SupportDirectHealTakenStage.h"
#include "SupportEffectObserver.h"
#include "SupportExecutionPolicy.h"
#include "SupportHealHealthStage.h"
#include "SupportHealingPercent.h"
#include "SupportMageDamagePercent.h"
#include "TargetValue.h"
#include "TemporarySummon.h"
#include "ThreatHelpers.h"
#include "ThreatManager.h"
#include "TocrStrategy.h"
#include "Totem.h"
#include "TotemAI.h"
#include "UKActions.h"
#include "UKDrake.h"
#include "UKMultipliers.h"
#include "UKTriggers.h"
#include "Util.h"
#include "WarlockTriggers.h"
#include "WaypointMovementGenerator.h"
#include "WorldPacket.h"
#include "WorldSession.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

void AddPlayerbotsPveResurrectObserverScript();
void AddSC_instance_icecrown_citadel();
void AddSC_instance_onyxias_lair();
void AddSC_instance_utgarde_keep();
void AddSC_instance_trial_of_the_crusader();
void AddSC_boss_northrend_beasts();
void AddSC_instance_halls_of_reflection();
void AddSC_instance_nexus();
void AddSC_boss_keristrasza();
void AddSC_boss_falric();
void AddSC_boss_marwyn();
void AddSC_instance_pit_of_saron();
void AddSC_boss_ick();
void AddSC_boss_tyrannus();
void AddSC_generic_spell_scripts();
void AddSC_utgarde_keep();
void AddSC_boss_keleseth();
void AddSC_boss_skarvald_dalronn();
void AddSC_boss_ingvar_the_plunderer();
void AddSC_shaman_spell_scripts();
void AddSC_druid_spell_scripts();
void AddSC_paladin_spell_scripts();
void AddSC_priest_spell_scripts();
void AddSC_hunter_spell_scripts();
void AddSC_rogue_spell_scripts();
void AddSC_warrior_spell_scripts();
void AddPlayerbotsPveCastObserverScripts();
void AddPlayerbotsPveHealObserverScript();
void AddPlayerbotsPveUnitObserverScript();

using namespace PlayerbotPve;

namespace
{
class NativeSupportSpellTick : public Unit
{
public:
    static void Update(Unit& unit, std::uint32_t elapsed)
    {
        auto update = &NativeSupportSpellTick::_UpdateSpells;
        (unit.*update)(elapsed);
    }
};

class NativeSupportBindingStorage : public InstanceSaveMgr
{
public:
    static bool Contains(ObjectGuid guid) { return playerBindStorage.contains(guid); }

    static bool EraseEmpty(ObjectGuid guid)
    {
        auto found = playerBindStorage.find(guid);
        if (found == playerBindStorage.end() || !found->second ||
            std::any_of(std::begin(found->second->m), std::end(found->second->m),
                        [](auto const& bindings) { return !bindings.empty(); }))
            return false;
        std::unique_ptr<BoundInstancesMapWrapper> owned(found->second);
        playerBindStorage.erase(found);
        return true;
    }
};

class NativeSupportInstanceMap : public InstanceMap
{
public:
    using InstanceMap::InstanceMap;

    void SupplyEmptyFixtureObjectGrid(GridCoord const& coord)
    {
        EnsureGridCreated(coord);
        _mapGridManager.GetGrid(coord.x_coord, coord.y_coord)->SetObjectDataLoaded();
    }

    template <class T>
    void InsertFixtureObject(T& object)
    {
        // Supply an empty object grid. Native aura selection still visits its registered units.
        Cell cell(object.GetPositionX(), object.GetPositionY());
        EnsureGridCreated(GridCoord(cell.GridX(), cell.GridY()));
        _mapGridManager.GetGrid(cell.GridX(), cell.GridY())->SetObjectDataLoaded();
        AddToGrid<T>(&object, cell);
    }
};

class NativeSupportWorldMap : public Map
{
public:
    using Map::Map;

    template <class T>
    void InsertFixtureObject(T& object)
    {
        Cell cell(object.GetPositionX(), object.GetPositionY());
        EnsureGridCreated(GridCoord(cell.GridX(), cell.GridY()));
        _mapGridManager.GetGrid(cell.GridX(), cell.GridY())->SetObjectDataLoaded();
        AddToGrid<T>(&object, cell);
    }
};

struct NativeUkPopulation
{
    std::vector<std::unique_ptr<Creature>> Creatures;
    std::vector<std::uint32_t> Spawns;
    ~NativeUkPopulation()
    {
        for (auto const& creature : Creatures)
        {
            creature->CleanupsBeforeDelete();
            if (creature->IsInWorld())
                creature->RemoveFromWorld();
            if (creature->IsInGrid())
                creature->RemoveFromGrid();
            creature->ResetMap();
        }
        Creatures.clear();
        for (auto spawn : Spawns)
            sObjectMgr->DeleteCreatureData(spawn);
    }

    void LoadData()
    {
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        ASSERT_TRUE(sObjectMgr->GetAllCreatureData().empty());
        sObjectMgr->LoadCreatures();

        for (auto const& [spawn, data] : sObjectMgr->GetAllCreatureData())
            Spawns.push_back(spawn);
        ASSERT_EQ(Spawns.size(), 163u);
    }

    void Spawn(NativeSupportInstanceMap& map)
    {
        for (auto const& name : {"NullCreatureAI", "AggressorAI"})
            if (!sCreatureAIRegistry->HasItem(name))
            {
                if (std::string_view(name) == "NullCreatureAI")
                    std::make_unique<CreatureAIFactory<NullCreatureAI>>(name).release()->RegisterSelf();
                else
                    std::make_unique<CreatureAIFactory<AggressorAI>>(name).release()->RegisterSelf();
            }
        // This scene supplies no active game events/pools. Preserve their original relation
        // rows and exclude those spawns rather than treating every base SQL row as active.
        auto active = WorldDatabase.Query(
            "SELECT c.guid FROM creature c LEFT JOIN game_event_creature e ON c.guid=e.guid "
            "LEFT JOIN pool_creature p ON c.guid=p.guid WHERE c.map=574 AND e.guid IS NULL "
            "AND p.guid IS NULL ORDER BY c.guid");
        ASSERT_TRUE(active);
        auto expectedPopulation = active->GetRowCount();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(RANDOM_MOTION_TYPE))
            std::make_unique<MovementGeneratorFactory<RandomMovementGenerator<Creature>>>(RANDOM_MOTION_TYPE)
                .release()
                ->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(WAYPOINT_MOTION_TYPE))
            std::make_unique<MovementGeneratorFactory<WaypointMovementGenerator<Creature>>>(WAYPOINT_MOTION_TYPE)
                .release()
                ->RegisterSelf();
        do
        {
            auto spawn = active->Fetch()[0].Get<std::uint32_t>();
            auto creature = std::make_unique<Creature>();
            ASSERT_TRUE(creature->LoadCreatureFromDB(spawn, &map, false, true)) << spawn;
            map.InsertFixtureObject<Creature>(*creature);
            creature->AddToWorld();
            Creatures.push_back(std::move(creature));
        } while (active->NextRow());
        ASSERT_EQ(Creatures.size(), expectedPopulation);
    }

    Creature* Find(std::uint32_t spawn) const
    {
        for (auto const& creature : Creatures)
            if (creature->GetSpawnId() == spawn)
                return creature.get();
        return nullptr;
    }
};

class NativeSupportFixtureGroup : public Group
{
public:
    explicit NativeSupportFixtureGroup(std::span<Player* const> players, std::uint32_t groupId = 960100)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(groupId);
        m_leaderGuid = players.front()->GetGUID();
        for (auto* player : players)
        {
            MemberSlot member;
            member.guid = player->GetGUID();
            member.group = member.flags = 0;
            member.roles = player == players.front() ? lfg::PLAYER_ROLE_TANK : lfg::PLAYER_ROLE_DAMAGE;
            m_memberSlots.push_back(member);
        }
    }
    bool SetFixtureMemberFlags(ObjectGuid guid, std::uint8_t flags)
    {
        for (auto& member : m_memberSlots)
            if (member.guid == guid)
            {
                member.flags = flags;
                return true;
            }
        return false;
    }
    // Supplied, isolated raid membership. Group::SetRaidDifficulty would
    // persist a real group difficulty; this fixture has no database group.
    void SetFixtureWarderRoles(Difficulty mode)
    {
        m_raidDifficulty = mode;
        unsigned index = 0;
        for (auto& slot : m_memberSlots)
        {
            slot.group = index / 5;
            slot.roles = index < 2                                                  ? lfg::PLAYER_ROLE_TANK
                         : index < (mode == RAID_DIFFICULTY_25MAN_NORMAL ? 8u : 5u) ? lfg::PLAYER_ROLE_HEALER
                                                                                    : lfg::PLAYER_ROLE_DAMAGE;
            slot.flags = index == 0 ? MEMBER_FLAG_MAINTANK : index == 1 ? MEMBER_FLAG_ASSISTANT : 0;
            ++index;
        }
    }
    void SetFixtureRaid(bool raid) { m_groupType = raid ? GROUPTYPE_RAID : GROUPTYPE_NORMAL; }
    void SetFixtureRaidSubgroups()
    {
        std::size_t index = 0;
        for (auto& member : m_memberSlots)
            member.group = static_cast<std::uint8_t>(index++ / 5);
    }
};

class NativeAdmissionHook : public PlayerScript
{
public:
    NativeAdmissionHook() : PlayerScript("playerbots_native_admission_fixture", {PLAYERHOOK_CAN_ENTER_MAP}) {}
    static inline bool Allowed = true;
    static inline std::uint32_t Calls = 0;
    static inline std::function<void()> OnEnter;

    bool OnPlayerCanEnterMap(Player*, MapEntry const*, InstanceTemplate const*, MapDifficulty const*, bool) override
    {
        ++Calls;
        if (OnEnter)
        {
            auto callback = std::move(OnEnter);
            callback();
        }
        return Allowed;
    }
};

class ScopedPveAuraApplySuppression
{
public:
    explicit ScopedPveAuraApplySuppression(bool enabled)
    {
        if (!enabled)
            return;
        auto& hooks = ScriptRegistry<UnitScript>::EnabledHooks[UNITHOOK_ON_AURA_APPLY];
        auto found = std::find_if(hooks.begin(), hooks.end(),
                                  [](UnitScript* script) { return script->GetName() == "PlayerbotPveUnitObserver"; });
        if (found != hooks.end())
        {
            _script = *found;
            _position = static_cast<std::size_t>(found - hooks.begin());
            hooks.erase(found);
        }
    }

    ~ScopedPveAuraApplySuppression()
    {
        if (_script)
        {
            auto& hooks = ScriptRegistry<UnitScript>::EnabledHooks[UNITHOOK_ON_AURA_APPLY];
            hooks.insert(hooks.begin() + std::min(_position, hooks.size()), _script);
        }
    }

    bool IsSuppressed() const { return _script != nullptr; }
    ScopedPveAuraApplySuppression(ScopedPveAuraApplySuppression const&) = delete;
    ScopedPveAuraApplySuppression& operator=(ScopedPveAuraApplySuppression const&) = delete;

private:
    UnitScript* _script = nullptr;
    std::size_t _position = 0;
};

class NativeEncounterCastHook : public AllSpellScript
{
public:
    NativeEncounterCastHook()
        : AllSpellScript(
              "playerbots_native_encounter_cast_fixture",
              {ALLSPELLHOOK_CAN_PREPARE, ALLSPELLHOOK_ON_PREPARE, ALLSPELLHOOK_ON_CAST, ALLSPELLHOOK_ON_CAST_CANCEL})
    {
    }

    static inline EncounterCastSignals* Signals = nullptr;
    static inline std::uint64_t Incarnation = 0;
    static inline std::vector<std::pair<ObjectGuid, ObjectGuid>> SharedDischarges;
    static inline std::vector<std::string> TideCasts;
    static inline std::vector<std::pair<ObjectGuid, std::uint8_t>> SmashTargets;
    static inline std::vector<std::pair<ObjectGuid, SpellMissInfo>> SmashMisses;
    static inline std::vector<ObjectGuid> MindSearTargets;
    struct GuardOutcome
    {
        std::uint64_t Caster;
        std::uint32_t Spell;
        ObjectGuid Target;
        SpellMissInfo Miss;
        bool Processed;
        bool Critical;
    };
    struct ThrowLaunch
    {
        ObjectGuid Caster;
        ObjectGuid Recipient;
        SpellMissInfo Roll;
        std::uint64_t Delay;
        bool Processed;
        bool Triggered;
    };
    static inline std::vector<ThrowLaunch> WarderLaunches;
    static inline std::vector<GuardOutcome> GuardOutcomes;
    struct ForgeProcOutcome
    {
        std::uint64_t Caster = 0;
        ObjectGuid Target;
        std::uint32_t SourceAura = 0;
        std::uint32_t SourceEffect = 0;
        ObjectGuid AuraCaster;
        std::uint32_t HealthBefore = 0;
        std::uint32_t HealthAfter = 0;
        std::int32_t PreCriticalDamage = 0;
        SpellMissInfo Miss = SPELL_MISS_NONE;
        bool Processed = false;
        bool Critical = false;
        bool Completed = false;
    };
    struct WeaponsmithOutcome
    {
        std::uint32_t Spell = 0;
        ObjectGuid Target;
        std::uint32_t HealthBefore = 0;
        std::uint32_t HealthAfter = 0;
        SpellMissInfo Miss = SPELL_MISS_NONE;
        bool Processed = false;
        bool Completed = false;
        std::optional<PlayerbotPve::PveNpcMeleeTakenStage> Taken;
        std::optional<PlayerbotPve::PveNpcArmorDamageStage> Armor;
        std::optional<PlayerbotPve::PveNpcPhysicalCriticalStage> Critical;
        std::optional<PlayerbotPve::PveNpcMeleeChainStage> Chain;
        std::uint32_t PreCriticalDamage = 0;
        bool CriticalHit = false;
        bool ObservationUnchanged = false;
    };
    static inline bool CaptureWeaponsmith = false;
    static inline bool CaptureWeaponsmithCandidates = false;
    static inline std::vector<WeaponsmithOutcome> WeaponsmithOutcomes;
    static inline bool CaptureForge = false;
    static inline std::vector<ForgeProcOutcome> ForgeProcs;
    static inline std::vector<std::pair<std::uint64_t, std::uint32_t>> ForgeCasts;
    static inline std::uint32_t ForgeUnmatched = 0;
    static inline std::vector<std::pair<std::uint64_t, std::uint32_t>> GuardCasts;
    static inline std::vector<std::tuple<std::uint64_t, std::uint32_t, ObjectGuid, SpellMissInfo>> GuardHits;

    bool CanPrepare(Spell* spell, SpellCastTargets const* targets, AuraEffect const* source) override
    {
        CaptureTide(spell, source, "prepare");
        auto* caster = spell && spell->GetCaster() ? spell->GetCaster()->ToCreature() : nullptr;
        auto* target = targets ? targets->GetUnitTarget() : nullptr;
        if (caster && target && caster->GetEntry() == HoRWave::Marwyn && spell->GetSpellInfo()->Id == 72373 &&
            SharedDischarges.size() < 8)
            SharedDischarges.emplace_back(caster->GetGUID(), target->GetGUID());
        if (CaptureWeaponsmith && caster && caster->GetEntry() == 24080 && target &&
            (spell->GetSpellInfo()->Id == 42724 || spell->GetSpellInfo()->Id == 22427 ||
             spell->GetSpellInfo()->Id == 6713) &&
            WeaponsmithOutcomes.size() < 128)
        {
            auto captureRecipient = [&](Unit* recipient)
            {
                if (!recipient || WeaponsmithOutcomes.size() >= 128)
                    return;
                WeaponsmithOutcomes.push_back(
                    {spell->GetSpellInfo()->Id, recipient->GetGUID(), recipient->GetHealth()});
                auto& captured = WeaponsmithOutcomes.back();
                if (auto* player = recipient->ToPlayer(); player && captured.Spell != 6713)
                {
                    auto health = player->GetHealth();
                    auto mana = player->GetPower(POWER_MANA);
                    auto timer = caster->getAttackTimer(BASE_ATTACK);
                    auto const& info = *spell->GetSpellInfo();
                    auto raw = PlayerbotPve::ObservePveNpcSpellInput(*caster, info);
                    auto stage = raw ? (raw->WeaponPercentStage ? raw->WeaponPercentStage : raw->ZeroBonusWeaponStage)
                                     : std::nullopt;
                    if (stage)
                        if (auto done = PlayerbotPve::ObservePveNpcMeleeDoneStage(*caster, *player, info, *stage))
                            captured.Taken = PlayerbotPve::ObservePveNpcMeleeTakenStage(*caster, *player, info, *done);
                    if (captured.Taken && captured.Spell == 42724)
                        captured.Chain =
                            PlayerbotPve::ObservePveUkWeaponsmithCleaveStage(*caster, *player, *captured.Taken);
                    auto postLaunch =
                        captured.Chain
                            ? PlayerbotPve::PveNpcWeaponStageRange{captured.Chain->Minimum, captured.Chain->Maximum}
                        : captured.Taken
                            ? PlayerbotPve::PveNpcWeaponStageRange{captured.Taken->Minimum, captured.Taken->Maximum}
                            : PlayerbotPve::PveNpcWeaponStageRange{};
                    if (captured.Taken)
                        captured.Armor =
                            PlayerbotPve::ObservePveNpcArmorDamageStage(*caster, *player, postLaunch, &info);
                    if (captured.Armor)
                        captured.Critical = PlayerbotPve::ObservePveNpcPhysicalCriticalStage(
                            *caster, *player, {captured.Armor->Minimum, captured.Armor->Maximum}, &info);
                    captured.ObservationUnchanged = player->GetHealth() == health &&
                                                    player->GetPower(POWER_MANA) == mana &&
                                                    caster->getAttackTimer(BASE_ATTACK) == timer;
                }
            };
            if (CaptureWeaponsmithCandidates && spell->GetSpellInfo()->Id == 42724)
            {
                for (auto const& reference : caster->GetMap()->GetPlayers())
                    if (auto* candidate = reference.GetSource())
                        captureRecipient(candidate);
            }
            else
                captureRecipient(target);
        }
        if (CaptureForge && caster && caster->GetEntry() == 24078 && spell->GetSpellInfo()->Id == 43928 && target &&
            ForgeProcs.size() < 128)
            ForgeProcs.push_back({caster->GetGUID().GetRawValue(), target->GetGUID(), source ? source->GetId() : 0,
                                  source ? source->GetEffIndex() : 0,
                                  source ? source->GetCasterGUID() : ObjectGuid::Empty, target->GetHealth()});
        return true;
    }

    void OnSpellPrepare(Spell* spell, Unit*, SpellInfo const*) override
    {
        Forward(spell, EnemyCastLifecycle::Prepared);
    }
    void OnSpellCast(Spell* spell, Unit*, SpellInfo const*, bool) override
    {
        // Spell::cast publishes this hook after SPELL_STATE_DELAYED,
        // before the missile impact. Never infer damage from the roll.
        if (spell && spell->GetSpellInfo()->Id == PveHeroicThrow && spell->GetCaster() &&
            spell->GetCaster()->GetMapId() == 249 && WarderLaunches.size() < 8)
            for (auto const& hit : *spell->GetUniqueTargetInfo())
                WarderLaunches.push_back({spell->GetCaster()->GetGUID(), hit.targetGUID, hit.missCondition,
                                          hit.timeDelay, hit.processed, spell->IsTriggered()});
        CaptureTide(spell, nullptr, "execute");
        auto id = spell->GetSpellInfo()->Id;
        if (auto* creature = spell->GetCaster() ? spell->GetCaster()->ToCreature() : nullptr)
            if (creature->GetEntry() == 23961 && (id == 57846 || id == 59607 || id == 42780 || id == 59606) &&
                GuardCasts.size() < 128)
            {
                GuardCasts.emplace_back(creature->GetGUID().GetRawValue(), id);
                for (auto const& target : *spell->GetUniqueTargetInfo())
                    if (GuardHits.size() < 128)
                    {
                        GuardHits.emplace_back(creature->GetGUID().GetRawValue(), id, target.targetGUID,
                                               target.missCondition);
                        if (GuardOutcomes.size() < 128)
                            GuardOutcomes.push_back({creature->GetGUID().GetRawValue(), id, target.targetGUID,
                                                     target.missCondition, target.processed, target.crit});
                    }
            }
        if (CaptureForge)
            if (auto* creature = spell->GetCaster() ? spell->GetCaster()->ToCreature() : nullptr;
                creature && (creature->GetEntry() == 24078 || creature->GetEntry() == 24080))
            {
                if (ForgeCasts.size() < 128)
                    ForgeCasts.emplace_back(creature->GetGUID().GetRawValue(), id);
                if (id == 43928)
                    for (auto const& target : *spell->GetUniqueTargetInfo())
                    {
                        auto found = std::find_if(ForgeProcs.rbegin(), ForgeProcs.rend(),
                                                  [&](auto const& value) {
                                                      return !value.Completed &&
                                                             value.Caster == creature->GetGUID().GetRawValue() &&
                                                             value.Target == target.targetGUID;
                                                  });
                        if (found == ForgeProcs.rend())
                        {
                            ++ForgeUnmatched;
                            continue;
                        }
                        auto* recipient = ObjectAccessor::GetUnit(*creature, target.targetGUID);
                        found->HealthAfter = recipient ? recipient->GetHealth() : 0;
                        found->PreCriticalDamage = target.damage;
                        found->Miss = target.missCondition;
                        found->Processed = target.processed;
                        found->Critical = target.crit;
                        found->Completed = true;
                    }
            }
        if (CaptureWeaponsmith)
            if (auto* creature = spell->GetCaster() ? spell->GetCaster()->ToCreature() : nullptr;
                creature && creature->GetEntry() == 24080)
                for (auto const& target : *spell->GetUniqueTargetInfo())
                {
                    auto found = std::find_if(
                        WeaponsmithOutcomes.rbegin(), WeaponsmithOutcomes.rend(), [&](auto const& value)
                        { return !value.Completed && value.Spell == id && value.Target == target.targetGUID; });
                    if (found == WeaponsmithOutcomes.rend())
                        continue;
                    auto* recipient = ObjectAccessor::GetUnit(*creature, target.targetGUID);
                    found->HealthAfter = recipient ? recipient->GetHealth() : 0;
                    found->Miss = target.missCondition;
                    found->Processed = target.processed;
                    found->PreCriticalDamage = target.damage;
                    found->CriticalHit = target.crit;
                    found->Completed = true;
                }
        auto const* firstRank = spell->GetSpellInfo()->GetFirstRankSpell();
        if (firstRank && firstRank->Id == 49821)
            for (auto const& target : *spell->GetUniqueTargetInfo())
                if (MindSearTargets.size() < 32 && (target.effectMask & 1u))
                    MindSearTargets.push_back(target.targetGUID);
        if (id == 42669 || id == 59706 || id == 42723 || id == 59709)
            for (auto const& target : *spell->GetUniqueTargetInfo())
                if (SmashTargets.size() < 32)
                {
                    SmashTargets.emplace_back(target.targetGUID, target.effectMask);
                    SmashMisses.emplace_back(target.targetGUID, target.missCondition);
                }
        Forward(spell, EnemyCastLifecycle::Executed);
    }
    void OnSpellCastCancel(Spell* spell, Unit*, SpellInfo const*, bool) override
    {
        Forward(spell, EnemyCastLifecycle::Cancelled);
    }

private:
    static void CaptureTide(Spell* spell, AuraEffect const* source, char const* stage)
    {
        if (!spell || !spell->GetCaster() || TideCasts.size() >= 80)
            return;
        auto id = spell->GetSpellInfo()->Id;
        if (id != 16190 && id != 16191 && id != 39610 && id != 39609)
            return;
        auto original = spell->GetOriginalCaster();
        TideCasts.push_back(std::string(stage) + " spell=" + std::to_string(id) +
                            " caster=" + std::to_string(spell->GetCaster()->GetGUID().GetRawValue()) +
                            " original=" + std::to_string(original ? original->GetGUID().GetRawValue() : 0) +
                            " aura=" + std::to_string(source ? source->GetId() : 0) +
                            " auraCaster=" + std::to_string(source ? source->GetCasterGUID().GetRawValue() : 0) +
                            " tick=" + std::to_string(source ? source->GetTickNumber() : 0) +
                            " direct=" + std::to_string(spell->HasTriggeredCastFlag(TRIGGERED_CAST_DIRECTLY)) +
                            " targets=" + std::to_string(spell->GetUniqueTargetInfo()->size()));
    }

    static void Forward(Spell* spell, EnemyCastLifecycle lifecycle)
    {
        if (Signals && Incarnation && spell && spell->GetCaster() && spell->GetCaster()->GetMapId() == 631)
            ObserveEncounterCast(*spell->GetCaster()->GetMap(), *Signals, Incarnation, *spell, lifecycle,
                                 MonotonicNow());
    }
};

class PveNativeEncounterDatabaseTest : public PlayerbotOwnedFixture
{
public:
    static void SetUpTestSuite()
    {
        auto* characters = std::getenv("PLAYERBOTS_NATIVE_GROUP_TEST_DB");
        auto* world = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_WORLD_DB");
        auto* dbc = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DBC");
        if (!characters || !world || !dbc)
            return;
        ASSERT_EQ(std::string_view(characters), ".;/pve-db/mysql.sock;root;;playerbots_native_characters_test");
        ASSERT_EQ(std::string_view(world), ".;/pve-db/mysql.sock;root;;playerbots_native_world_test");
        ASSERT_EQ(std::string_view(dbc), "/pve-dbc");
        ASSERT_FALSE(CharacterDatabase.GetConnectionInfo());
        ASSERT_FALSE(WorldDatabase.GetConnectionInfo());
        MySQL::Library_Init();
        CharacterDatabase.SetConnectionInfo(characters, 1, 1);
        ASSERT_EQ(CharacterDatabase.Open(), 0u);
        _charactersOpen = true;
        ASSERT_TRUE(CharacterDatabase.PrepareStatements());
        WorldDatabase.SetConnectionInfo(world, 1, 1);
        ASSERT_EQ(WorldDatabase.Open(), 0u);
        _worldOpen = true;
        std::filesystem::path root(dbc);
        auto load = [&](auto& store, char const* file)
        {
            auto path = (root / file).string();
            return !store.GetNumRows() && store.Load(path.c_str());
        };
        ASSERT_TRUE(load(sMapStore, "Map.dbc"));
        ASSERT_TRUE(load(sLFGDungeonStore, "LFGDungeons.dbc"));
        ASSERT_TRUE(load(sSpellStore, "Spell.dbc"));
        if (std::getenv("PLAYERBOTS_NATIVE_POS_BRAND_TEST"))
            sSpellStore.LoadFromDB("spell_dbc", sSpellStore.GetFormat());  // Original server-only69173 row.
        ASSERT_TRUE(load(sSpellRuneCostStore, "SpellRuneCost.dbc"));
        ASSERT_TRUE(load(sSpellShapeshiftFormStore, "SpellShapeshiftForm.dbc"));
        ASSERT_TRUE(load(sSpellCastTimesStore, "SpellCastTimes.dbc"));
        ASSERT_TRUE(load(sSpellCategoryStore, "SpellCategory.dbc"));
        ASSERT_TRUE(load(sSpellDurationStore, "SpellDuration.dbc"));
        ASSERT_TRUE(load(sSpellRadiusStore, "SpellRadius.dbc"));
        ASSERT_TRUE(load(sSpellRangeStore, "SpellRange.dbc"));
        ASSERT_TRUE(load(sSpellDifficultyStore, "SpellDifficulty.dbc"));
        sSpellDifficultyStore.LoadFromDB("spelldifficulty_dbc", sSpellDifficultyStore.GetFormat());
        ASSERT_TRUE(sSpellDifficultyStore.LookupEntry(42708));
        ASSERT_EQ(sSpellDifficultyStore.LookupEntry(42708)->SpellID[1], 59708);
        ASSERT_TRUE(load(sCreatureModelDataStore, "CreatureModelData.dbc"));
        ASSERT_TRUE(load(sCreatureDisplayInfoStore, "CreatureDisplayInfo.dbc"));
        ASSERT_TRUE(load(sTalentStore, "Talent.dbc"));
        ASSERT_TRUE(load(sSummonPropertiesStore, "SummonProperties.dbc"));
        ASSERT_TRUE(load(sChrRacesStore, "ChrRaces.dbc"));
        ASSERT_TRUE(load(sCreatureTypeStore, "CreatureType.dbc"));
        ASSERT_TRUE(load(sCreatureFamilyStore, "CreatureFamily.dbc"));
        ASSERT_TRUE(load(sItemStore, "Item.dbc"));
        ASSERT_TRUE(load(sSkillLineStore, "SkillLine.dbc"));
        ASSERT_TRUE(load(sChrClassesStore, "ChrClasses.dbc"));
        ASSERT_TRUE(load(sGtChanceToMeleeCritBaseStore, "gtChanceToMeleeCritBase.dbc"));
        ASSERT_TRUE(load(sGtChanceToMeleeCritStore, "gtChanceToMeleeCrit.dbc"));
        ASSERT_TRUE(load(sGtChanceToSpellCritBaseStore, "gtChanceToSpellCritBase.dbc"));
        ASSERT_TRUE(load(sGtChanceToSpellCritStore, "gtChanceToSpellCrit.dbc"));
        ASSERT_TRUE(load(sGtCombatRatingsStore, "gtCombatRatings.dbc"));
        ASSERT_TRUE(load(sGtOCTClassCombatRatingScalarStore, "gtOCTClassCombatRatingScalar.dbc"));
        ASSERT_TRUE(load(sGtRegenMPPerSptStore, "gtRegenMPPerSpt.dbc"));
        ASSERT_TRUE(load(sTotemCategoryStore, "TotemCategory.dbc"));
        ASSERT_TRUE(load(sFactionStore, "Faction.dbc"));
        ASSERT_TRUE(load(sVehicleSeatStore, "VehicleSeat.dbc"));
        if (std::getenv("PLAYERBOTS_NATIVE_BQL_TEST"))
            ASSERT_TRUE(load(sOverrideSpellDataStore, "OverrideSpellData.dbc"));
        if (std::getenv("PLAYERBOTS_NATIVE_POS_SOURCE_TEST") || std::getenv("PLAYERBOTS_NATIVE_UK_DRAKE_DAMAGE_TEST") ||
            std::getenv("PLAYERBOTS_NATIVE_BQL_TEST"))
            ASSERT_TRUE(load(sVehicleStore, "Vehicle.dbc"));
        ASSERT_TRUE(load(sAchievementStore, "Achievement.dbc"));
        if (std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
            ASSERT_TRUE(load(sGameObjectDisplayInfoStore, "GameObjectDisplayInfo.dbc"));
        ASSERT_TRUE(load(sLockStore, "Lock.dbc"));
        ASSERT_TRUE(load(sAreaTableStore, "AreaTable.dbc"));
        ASSERT_TRUE(load(sFactionTemplateStore, "FactionTemplate.dbc"));
        ASSERT_TRUE(sMapDifficultyMap.empty());
        DBCStorage<MapDifficultyEntry> difficulties(MapDifficultyEntryfmt);
        ASSERT_TRUE(difficulties.Load((root / "MapDifficulty.dbc").string().c_str()));
        for (auto const* difficulty : difficulties)
            sMapDifficultyMap.emplace(
                MAKE_PAIR32(difficulty->MapId, difficulty->Difficulty),
                MapDifficulty(difficulty->resetTime, difficulty->maxPlayers, difficulty->areaTriggerText[0] != '\0'));
        GameTime::UpdateGameTimers();
        // Initialize native hook vectors after the real map DBC is present; no synthetic map row is inserted.
        TestMap::EnsureDBC();
        ScriptRegistry<DatabaseScript>::InitEnabledHooksIfNeeded(DATABASEHOOK_END);
        if (std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST") || std::getenv("PLAYERBOTS_NATIVE_ONYXIA_WARDERS") ||
            std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
            ASSERT_TRUE(WorldDatabase.PrepareStatements());
        std::vector<std::uint32_t> ids(InfestVariants.begin(), InfestVariants.end());
        if (std::getenv("PLAYERBOTS_NATIVE_ONYXIA_TRIAL"))
            ids.insert(ids.end(), {836, 2479});  // Original LOGIN_EFFECT and Honorless Target on map attach.
        ids.insert(ids.end(), PungentVariants.begin(), PungentVariants.end());
        ids.insert(ids.end(), {48612, 48613, 43651, 48583, 48193, 43649, 43650, 52611, 52612});
        ids.insert(ids.end(), {42672, 42714, 48400, 42669, 59706, 42723, 59709, 5143,  7268,  116,   11366, 42708,
                               59708, 42729, 59734, 5504,  430,   53527, 53530, 64205, 70940, 16190, 16191, 39610,
                               39609, 55441, 29166, 12975, 12976, 63058, 25771, 2006,  72351, 8326,  21169, 15007});
        ids.insert(ids.end(), {44416, 48153});  // PS threat link and Guardian Spirit rescue heal.
        // Original provisioning rank chains and their actual on-use/triggered recovery spells.
        ids.insert(ids.end(),
                   {587,   597,   990,   6129,  10144, 10145, 28612, 33717, 5504,  5505,  5506,  6127,  10138, 10139,
                    10140, 27090, 37420, 42955, 42956, 433,   434,   435,   1127,  1129,  1131,  29073, 33725, 431,
                    432,   1133,  1135,  1137,  22734, 27089, 34291, 61828, 61829, 61830, 58648, 45548, 57073});
        std::set<std::uint32_t> catalogSpells(ids.begin(), ids.end());
        catalogSpells.insert(642);           // Divine Shield is a client spell.
        if (sSpellStore.LookupEntry(61988))  // Only present when the server spell_dbc table was loaded.
            catalogSpells.insert(61988);
        catalogSpells.insert(2061);  // Original Flash Heal preparing-cast observation input.
        // Original ground-spell roots used by the shared owned-waiting location policy controls.
        catalogSpells.insert({10, 5740, 16914});
        // Native mage area controls, including both Frost Nova ranks tested in UK.
        catalogSpells.insert({6343, 47502, 47437, 46968, 47520});
        catalogSpells.insert({122, 42842, 42917, 42921, 42931, 42940, 44457});
        for (auto const& definition : SupportAbilityDefinitions)
        {
            for (auto spells : {definition.SpellIds, definition.AuraIds, definition.LearnSpellIds,
                                definition.ProcAuraIds, definition.PulseSpellIds})
                catalogSpells.insert(spells.begin(), spells.end());
            if (definition.RequiredTalent)
                catalogSpells.insert(definition.RequiredTalent);
        }
        if (std::getenv("PLAYERBOTS_NATIVE_POS_SOURCE_TEST"))
            catalogSpells.insert(43979);  // Original Tyrannus start-fight full heal, not a fixture heal.
        if (std::getenv("PLAYERBOTS_NATIVE_POS_BRAND_TEST"))
            for (auto id : {69172u, 69173u, 69189u, 69190u, 585u, 2061u, 589u, 139u, 50411u})
                catalogSpells.insert(id);
        if (std::getenv("PLAYERBOTS_NATIVE_COMBAT_SPELL_INPUT_TEST"))
        {
            // Read only the original 159 records that this fixture adds for the thirteen combat roots.
            auto ranks = WorldDatabase.Query(
                "SELECT spell_id FROM spell_ranks WHERE first_spell_id IN "
                "(17,78,116,139,172,331,635,686,774,1752,2060,3044,45477)");
            ASSERT_TRUE(ranks);
            ASSERT_EQ(ranks->GetRowCount(), 159u);
            do
                catalogSpells.insert(ranks->Fetch()[0].Get<std::uint32_t>());
            while (ranks->NextRow());
            catalogSpells.insert(12051);  // Original Evocation has no rank-chain rows.
        }
        if (std::getenv("PLAYERBOTS_NATIVE_TEMPORAL_INPUT_TEST"))
            for (auto id : {755u, 50514u})
                catalogSpells.insert(id);
        if (std::getenv("PLAYERBOTS_NATIVE_BLIZZARD_CHANNEL_TEST") ||
            std::getenv("PLAYERBOTS_NATIVE_GROUND_CHANNEL_TEST"))
        {
            bool const allGround = std::getenv("PLAYERBOTS_NATIVE_GROUND_CHANNEL_TEST");
            bool const mindSear = std::getenv("PLAYERBOTS_NATIVE_MIND_SEAR_TEST");
            auto ranks = WorldDatabase.Query(
                mindSear ? "SELECT spell_id FROM spell_ranks WHERE first_spell_id IN (10,5740,1510,16914,48045,49821)"
                : allGround ? "SELECT spell_id FROM spell_ranks WHERE first_spell_id IN (10,5740,1510,16914)"
                            : "SELECT spell_id FROM spell_ranks WHERE first_spell_id=10");
            ASSERT_TRUE(ranks);
            ASSERT_EQ(ranks->GetRowCount(), mindSear ? 31u : allGround ? 27u : 9u);
            std::set<std::uint32_t> areaSpells{12051};
            do
                areaSpells.insert(ranks->Fetch()[0].Get<std::uint32_t>());
            while (ranks->NextRow());
            std::vector<std::uint32_t> pending(areaSpells.begin(), areaSpells.end());
            for (std::size_t index = 0; index < pending.size(); ++index)
            {
                ASSERT_LE(pending.size(), 128u);
                auto const* row = sSpellStore.LookupEntry(pending[index]);
                ASSERT_TRUE(row);
                for (auto trigger : row->EffectTriggerSpell)
                    if (trigger && areaSpells.insert(trigger).second)
                        pending.push_back(trigger);
            }
            catalogSpells.insert(areaSpells.begin(), areaSpells.end());
        }
        if (std::getenv("PLAYERBOTS_NATIVE_SCALING_INPUT_TEST"))
        {
            auto ranks = WorldDatabase.Query("SELECT spell_id FROM spell_ranks WHERE first_spell_id=7294");
            ASSERT_TRUE(ranks);
            ASSERT_EQ(ranks->GetRowCount(), 7u);
            do
                catalogSpells.insert(ranks->Fetch()[0].Get<std::uint32_t>());
            while (ranks->NextRow());
        }
        if (std::getenv("PLAYERBOTS_NATIVE_DIRECT_HEAL_STAGE_TEST"))
        {
            auto ranks = WorldDatabase.Query(
                "SELECT spell_id FROM spell_ranks WHERE first_spell_id IN (2061,19750,8004,5185,8936)");
            ASSERT_TRUE(ranks);
            ASSERT_EQ(ranks->GetRowCount(), 56u);
            do
                catalogSpells.insert(ranks->Fetch()[0].Get<std::uint32_t>());
            while (ranks->NextRow());
        }
        if (std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            for (auto id :
                 {57846u, 59607u, 42780u, 59606u, 871u,   42770u, 42771u, 15572u, 59608u, 8599u,  42724u, 22427u,
                  6713u,  43928u, 43929u, 31687u, 31707u, 33395u, 70907u, 22959u, 31213u, 32233u, 12960u, 43588u})
                catalogSpells.insert(id);
        catalogSpells.insert({42749, 42750, 42751, 59719, 59720});  // Original axe summon and pulses.
        if (std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            catalogSpells.insert({19801, 43664, 59694, 50653, 49722, 43931, 54983, 59696, 38621, 59695, 37578});
        // Paired boss_keleseth.cpp plus single-target taunts from Spell.dbc.
        catalogSpells.insert({43667, 59389, 42702, 59386, 42704, 355, 56222, 62124, 6795});
        catalogSpells.insert(ReaperVariants.begin(), ReaperVariants.end());
        catalogSpells.insert({69410, 871});
        if (std::getenv("PLAYERBOTS_NATIVE_BQL_TEST"))
            catalogSpells.insert(QueenSpells.begin(), QueenSpells.end());
        if (std::getenv("PLAYERBOTS_NATIVE_ONYXIA_WARDERS"))
            catalogSpells.insert({57755, 20203, 68969, 18958, 69308, 15284, 12097});
        if (std::getenv("PLAYERBOTS_NATIVE_WARDER_PARTY"))
            catalogSpells.insert({48063, 42842});
        // Original paired SpellDifficulty rows, including both modes. Indexing
        // is performed only for these loaded entries and reset by TearDownTestSuite.
        if (std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
            catalogSpells.insert({3365, 47854});
        std::set<std::uint32_t> horSpells;
        if (std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
        {
            horSpells = {527,   72395, 72396, 72397, 72426, 72428, 72362, 72373, 72321, 69780,
                         69781, 69817, 69818, 69835, 69836, 70070, 70653, 70150, 40505};
            for (auto index : {1582u, 1583u, 1584u, 1585u, 2134u, 2139u, 2140u, 2141u, 2144u, 2157u, 2159u, 2161u,
                               2162u, 2164u, 2167u, 2168u, 2173u, 2174u, 2175u})
            {
                auto const* row = sSpellDifficultyStore.LookupEntry(index);
                ASSERT_TRUE(row) << index;
                for (auto mode : {0, 1})
                {
                    ASSERT_GT(row->SpellID[mode], 0);
                    horSpells.insert(row->SpellID[mode]);
                }
            }
            catalogSpells.insert(horSpells.begin(), horSpells.end());
        }
        std::set<std::uint32_t> tocrSpells;
        if (std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        {
            // Paired SpellDifficulty.dbc for Northrend Beasts and Lord Jaraxxus.
            tocrSpells = {66869, 66734};
            for (auto index : {241u, 304u, 349u, 541u, 605u, 606u, 783u, 872u, 873u})
            {
                auto const* row = sSpellDifficultyStore.LookupEntry(index);
                ASSERT_TRUE(row) << index;
                for (auto spell : row->SpellID)
                {
                    ASSERT_GT(spell, 0);
                    tocrSpells.insert(spell);
                }
            }
            ASSERT_EQ(tocrSpells.size(), 38u);
            catalogSpells.insert(tocrSpells.begin(), tocrSpells.end());
        }
        if (std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
            catalogSpells.insert({57723, 57724});  // Original Exhaustion and Sated for both spell_sha scripts.
        ids.assign(catalogSpells.begin(), catalogSpells.end());
        for (auto id : ids)
        {
            ASSERT_FALSE(sSpellMgr->GetSpellInfo(id));
            auto const* row = sSpellStore.LookupEntry(id);
            ASSERT_TRUE(row) << "Missing original native SpellEntry id=" << id;
            auto info = std::make_unique<SpellInfo>(row);
            sSpellMgr->SetSpellInfoForTest(id, info.release());
            _spells.push_back(id);
        }
        for (auto const* difficulty : sSpellDifficultyStore)
            for (auto spell : difficulty->SpellID)
                if (std::find(InfestVariants.begin(), InfestVariants.end(), spell) != InfestVariants.end() ||
                    std::find(ReaperVariants.begin(), ReaperVariants.end(), spell) != ReaperVariants.end() ||
                    (std::getenv("PLAYERBOTS_NATIVE_BQL_TEST") &&
                     std::find(QueenSpells.begin(), QueenSpells.end(), spell) != QueenSpells.end()) ||
                    std::find(PungentVariants.begin(), PungentVariants.end(), spell) != PungentVariants.end() ||
                    (std::getenv("PLAYERBOTS_NATIVE_ONYXIA_WARDERS") &&
                     (spell == 20203 || spell == 68969 || spell == 18958 || spell == 69308)) ||
                    tocrSpells.contains(spell) || horSpells.contains(spell) || spell == 43667 || spell == 59389 ||
                    spell == SPELL_STAGGERING_ROAR_N || spell == SPELL_STAGGERING_ROAR_H ||
                    spell == SPELL_DREADFUL_ROAR_N || spell == SPELL_DREADFUL_ROAR_H || spell == SPELL_SMASH_N ||
                    spell == SPELL_SMASH_H || spell == SPELL_DARK_SMASH_N || spell == SPELL_DARK_SMASH_H)
                    sSpellMgr->SetSpellDifficultyId(spell, difficulty->ID);
        sGraveyard->LoadGraveyardFromDB();
        ASSERT_TRUE(sGraveyard->GetGraveyard(1364));
        ASSERT_TRUE(sGraveyard->GetGraveyard(1365));
        sSpellMgr->LoadSpellInfoCorrections();
        sSpellMgr->LoadSpellRanks();
        if (std::getenv("PLAYERBOTS_NATIVE_SCALING_INPUT_TEST"))
            sSpellMgr->LoadSpellBonuses();
        sSpellMgr->LoadSpellSpecificAndAuraState();
        sSpellMgr->LoadSpellInfoCustomAttributes();
        sSpellMgr->LoadSpellProcs();
        auto& names = sObjectMgr->GetScriptNames();
        ASSERT_TRUE(names.empty());
        names = {"",
                 "boss_ingvar_the_plunderer",
                 "boss_keleseth",
                 "boss_dalronn_the_controller",
                 "boss_skarvald_the_constructor",
                 "instance_icecrown_citadel",
                 "instance_utgarde_keep",
                 "npc_dragonflayer_forge_master",
                 "npc_enslaved_proto_drake",
                 "npc_frost_tomb",
                 "npc_vrykul_skeleton"};
        if (std::getenv("PLAYERBOTS_NATIVE_POS_SOURCE_TEST"))
            for (auto name : {"instance_pit_of_saron", "boss_ick", "boss_krick", "boss_tyrannus"})
                names.push_back(name);
        if (std::getenv("PLAYERBOTS_NATIVE_ONYXIA_TRIAL"))
            names.push_back("instance_onyxias_lair");
        if (std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
            for (auto name : {"instance_halls_of_reflection", "boss_falric", "boss_marwyn"})
                names.push_back(name);
        if (std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
            for (auto name : {"instance_trial_of_the_crusader", "boss_icehowl"})
                names.push_back(name);
        if (std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
            for (auto name :
                 {"instance_nexus", "boss_keristrasza", "achievement_intense_cold", "npc_crystalline_frayer"})
                names.push_back(name);
        std::sort(names.begin(), names.end());  // Native GetScriptId uses sorted names, before any registration.
        sObjectMgr->LoadInstanceTemplate();
        ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(631));
        AddSC_instance_icecrown_citadel();
        if (std::getenv("PLAYERBOTS_NATIVE_ONYXIA_TRIAL"))
        {
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(249));
            AddSC_instance_onyxias_lair();
        }
        if (std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
        {
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(576));
            AddSC_instance_nexus();
            AddSC_boss_keristrasza();
        }
        AddSC_instance_utgarde_keep();
        AddSC_utgarde_keep();
        AddSC_boss_keleseth();
        AddSC_boss_skarvald_dalronn();
        AddSC_boss_ingvar_the_plunderer();
        if (std::getenv("PLAYERBOTS_NATIVE_POS_SOURCE_TEST"))
        {
            AddSC_instance_pit_of_saron();
            AddSC_boss_ick();
            AddSC_boss_tyrannus();
        }
        if (std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
        {
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(668));
            AddSC_instance_halls_of_reflection();
            AddSC_boss_falric();
            AddSC_boss_marwyn();
        }
        if (std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        {
            ASSERT_TRUE(sObjectMgr->GetInstanceTemplate(649));
            AddSC_instance_trial_of_the_crusader();
            AddSC_boss_northrend_beasts();
        }
        ScriptRegistry<CreatureScript>::AddALScripts();
        ScriptRegistry<InstanceMapScript>::AddALScripts();
        ASSERT_TRUE(ScriptRegistry<InstanceMapScript>::GetScriptById(sObjectMgr->GetScriptId("instance_utgarde_keep")));
        names.push_back("playerbots_party_resurrect_offer_observer");
        names.push_back("playerbots_support_aura_observer");
        names.push_back("playerbots_support_threat_proc");
        names.push_back("playerbots_support_threat_source");
        names.push_back("spell_dru_barkskin");
        names.push_back("spell_dru_innervate");
        names.push_back("spell_frost_tomb_aura");
        if (std::getenv("PLAYERBOTS_NATIVE_POS_BRAND_TEST"))
        {
            names.push_back("spell_gen_overlords_brand");
            names.push_back("spell_gen_overlords_brand_dot");
        }
        if (std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
            names.push_back("spell_hor_shared_suffering_aura");
        names.push_back("spell_hun_misdirection");
        names.push_back("spell_hun_misdirection_proc");
        names.push_back("spell_pal_hand_of_protection");
        names.push_back("spell_pal_hand_of_sacrifice");
        names.push_back("spell_pri_guardian_spirit");
        if (std::getenv("PLAYERBOTS_NATIVE_MIND_SEAR_TEST"))
            names.push_back("spell_pri_mind_sear");
        names.push_back("spell_rog_tricks_of_the_trade");
        names.push_back("spell_rog_tricks_of_the_trade_proc");
        if (std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
        {
            names.push_back("spell_sha_bloodlust");
            names.push_back("spell_sha_heroism");
        }
        names.push_back("spell_sha_mana_tide");
        names.push_back("spell_sha_mana_tide_totem");
        names.push_back("spell_ticking_time_bomb_aura");
        names.push_back("spell_uk_second_wind");
        names.push_back("spell_warr_last_stand");
        ASSERT_TRUE(std::is_sorted(names.begin(), names.end()));
        ASSERT_NE(sObjectMgr->GetScriptId("spell_dru_innervate"), 0u);
        ASSERT_NE(sObjectMgr->GetScriptId("spell_sha_mana_tide"), 0u);
        ASSERT_NE(sObjectMgr->GetScriptId("spell_sha_mana_tide_totem"), 0u);
        sObjectMgr->LoadSpellScriptNames();
        AddSC_shaman_spell_scripts();
        AddSC_druid_spell_scripts();
        AddSC_paladin_spell_scripts();
        AddSC_priest_spell_scripts();
        AddSC_hunter_spell_scripts();
        AddSC_rogue_spell_scripts();
        AddSC_warrior_spell_scripts();
        if (std::getenv("PLAYERBOTS_NATIVE_POS_BRAND_TEST"))
        {
            sSpellMgr->LoadSpellLinked();
            AddSC_generic_spell_scripts();
        }
        AddPlayerbotsPveHealObserverScript();
        AddPlayerbotsPveResurrectObserverScript();
        ScriptRegistry<SpellScriptLoader>::AddALScripts();
        sObjectMgr->ValidateSpellScripts();
        // Match World startup: derive crit, rank-stack and validity caches from the loaded
        // original spell data. No test-only SetCritCapable(true) or original DBC edits.
        sObjectMgr->InitializeSpellInfoPrecomputedData();
        std::make_unique<NativeEncounterCastHook>().release();
        std::make_unique<NativeAdmissionHook>().release();
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        NativeEncounterCastHook::Signals = nullptr;
        NativeEncounterCastHook::Incarnation = 0;
        for (auto id : _spells)
        {
            sSpellMgr->SetSpellInfoForTest(id, nullptr);
            sSpellMgr->SetSpellDifficultyId(id, 0);
        }
        _spells.clear();
        sMapDifficultyMap.clear();
        if (_worldOpen)
            WorldDatabase.Close();
        if (_charactersOpen)
            CharacterDatabase.Close();
        _ready = _worldOpen = _charactersOpen = false;
    }

protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        // Native kill/XP code reads the production WotLK level cap; an unstubbed mock returns zero.
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_MAX_PLAYER_LEVEL)).WillByDefault(::testing::Return(80));
        NativeEncounterCastHook::TideCasts.clear();
        NativeEncounterCastHook::SmashTargets.clear();
        NativeEncounterCastHook::SmashMisses.clear();
        NativeEncounterCastHook::MindSearTargets.clear();
        NativeEncounterCastHook::GuardCasts.clear();
        NativeEncounterCastHook::GuardHits.clear();
        NativeEncounterCastHook::GuardOutcomes.clear();
        NativeEncounterCastHook::CaptureForge = false;
        NativeEncounterCastHook::ForgeProcs.clear();
        NativeEncounterCastHook::ForgeCasts.clear();
        NativeEncounterCastHook::ForgeUnmatched = 0;
        NativeAdmissionHook::Allowed = true;
        NativeAdmissionHook::Calls = 0;
        NativeAdmissionHook::OnEnter = {};
        if (!_ready)
            GTEST_SKIP() << "Requires the isolated native encounter database and read-only DBC fixture";
        static bool lfgLoaded = false;
        if (!lfgLoaded)
        {
            // The native manager constructor reads world configuration. The actual fixture world
            // is installed by per-case SetUp, after static suite initialization.
            sObjectMgr->LoadAreaTriggers();
            sObjectMgr->LoadAreaTriggerTeleports();
            sLFGMgr->LoadLFGDungeons();
            lfgLoaded = true;
        }
    }

    void CreateEncounter(std::uint8_t difficulty = 0, bool festergut = false, bool queen = false)
    {
        ASSERT_FALSE(_map);
        NativeEncounterCastHook::TideCasts.clear();
        NativeEncounterCastHook::SmashTargets.clear();
        NativeEncounterCastHook::SmashMisses.clear();
        NativeEncounterCastHook::MindSearTargets.clear();
        NativeEncounterCastHook::GuardCasts.clear();
        NativeEncounterCastHook::GuardHits.clear();
        NativeEncounterCastHook::GuardOutcomes.clear();
        NativeEncounterCastHook::CaptureForge = false;
        NativeEncounterCastHook::ForgeProcs.clear();
        NativeEncounterCastHook::ForgeCasts.clear();
        NativeEncounterCastHook::ForgeUnmatched = 0;
        _base = std::make_unique<Map>(631, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(631, 960080 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        EXPECT_EQ(_map->GetScriptName(), "instance_icecrown_citadel");
        auto selector = queen ? 8u : festergut ? 4u : 12u;
        auto entry = queen ? 37955u : festergut ? 36626u : 36597u;
        _instance->SetBossState(selector, NOT_STARTED);
        ASSERT_TRUE(_instance->SetBossState(selector, IN_PROGRESS));
        _player = CreateTestPlayer(960080 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _source = CreateTestCreature(960090 + difficulty, entry, TEST_FACTION_HOSTILE_TO_ALL);
        // The native test helper initializes the GUID entry, but leaves OBJECT_FIELD_ENTRY unset.
        _source->SetEntry(entry);
        _source->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _source->SetInWorld(false);
        _source->ResetMap();
        _source->SetTestMap(_map.get());
        _source->SetInWorld(true);
        _source->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _source->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _source->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _map->GetObjectsStore().Insert<Creature>(_source->GetGUID(), _source);
        _instance->OnCreatureCreate(_source);
        ASSERT_EQ(_instance->GetGuidData(selector), _source->GetGUID());
        ASSERT_TRUE(_source->GetCombatManager().SetInCombatWith(_player));
        ASSERT_TRUE(_source->Attack(_player, true));
        ++_incarnation;
        _signals.SetContext({631, _map->GetInstanceId(), _incarnation});
        NativeEncounterCastHook::Signals = &_signals;
        NativeEncounterCastHook::Incarnation = _incarnation;
    }

    std::optional<float> _blizzardPreviousSight;

    void PrepareNativeAreaChannelActor(std::uint8_t actorClass = CLASS_MAGE)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter());
        _blizzardPreviousSight = sPlayerbotAIConfig.SightDistance;
        sPlayerbotAIConfig.SightDistance = 60.0f;
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, actorClass);
        _player->setPowerType(POWER_MANA);
        _player->SetCreateMana(3268);
        _player->SetMaxPower(POWER_MANA, 20000);
        _player->SetPower(POWER_MANA, 20000);
        _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _player->Relocate(0.0f, 0.0f, 0.0f);
        _source->Relocate(2.0f, 0.0f, 0.0f);
        _source->SetMaxHealth(100000);
        _source->SetHealth(100000);
        AiObjectContext::BuildAllSharedContexts();
        _supportPlayers.push_back(_player);
        _supportAis.push_back(std::make_unique<PlayerbotAI>(_player));
        auto* attackers = _supportAis.front()->GetAiObjectContext()->GetValue<GuidVector>("attackers");
        attackers->Get();
        // Explicit cached attacker input, with an actual native hostile on this map.
        attackers->Set({_source->GetGUID()});
        ASSERT_EQ(attackers->Get().size(), 1u);
        ASSERT_EQ(_supportAis.front()->GetUnit(_source->GetGUID()), _source);
        ASSERT_TRUE(_source->IsAlive());
        ASSERT_LE(_source->GetDistance(_player->GetPosition()), sPlayerbotAIConfig.SightDistance);
        ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(),
                                        sPlayerbotAIConfig.SightDistance, 1));
    }

    float _mindSearRadius = 0.0f;
    std::uint32_t _mindSearPulse = 0;

    void StartNativeMindSear(std::uint32_t spell, bool secondary = false, float secondaryX = 21.0f)
    {
        ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_PRIEST));
        _player->SetObjectScale(1.0f);
        _source->SetObjectScale(1.0f);
        _source->SetFloatValue(UNIT_FIELD_BOUNDINGRADIUS, DEFAULT_WORLD_OBJECT_SIZE);
        ASSERT_GT(_source->GetCollisionWidth(), 0.0f);
        _source->Relocate(20.0f, 0.0f, 0.0f);
        if (secondary)
        {
            _clone = CreateTestCreature(960091, 36597, TEST_FACTION_HOSTILE_TO_ALL);
            _clone->SetEntry(36597);
            _clone->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
            _clone->SetInWorld(false);
            _clone->ResetMap();
            _clone->SetTestMap(_map.get());
            _clone->Relocate(secondaryX, 0.0f, 0.0f);
            _clone->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            _clone->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            _clone->SetObjectScale(1.0f);
            _clone->SetFloatValue(UNIT_FIELD_BOUNDINGRADIUS, DEFAULT_WORLD_OBJECT_SIZE);
            _clone->SetMaxHealth(100000);
            _clone->SetHealth(100000);
            _clone->SetInWorld(true);
            ASSERT_GT(_clone->GetCollisionWidth(), 0.0f);
            _map->GetObjectsStore().Insert<Creature>(_clone->GetGUID(), _clone);
            _supportAis.front()
                ->GetAiObjectContext()
                ->GetValue<GuidVector>("attackers")
                ->Set({_source->GetGUID(), _clone->GetGUID()});
        }
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        ASSERT_TRUE(info);
        ASSERT_EQ(info->GetFirstRankSpell()->Id, 48045u);
        ASSERT_EQ(info->Effects[EFFECT_0].ApplyAuraName, SPELL_AURA_PERIODIC_TRIGGER_SPELL);
        _mindSearPulse = info->Effects[EFFECT_0].TriggerSpell;
        auto const* pulse = sSpellMgr->GetSpellInfo(_mindSearPulse);
        ASSERT_TRUE(pulse);
        ASSERT_EQ(pulse->GetFirstRankSpell()->Id, 49821u);
        ASSERT_EQ(pulse->Effects[EFFECT_0].Effect, SPELL_EFFECT_SCHOOL_DAMAGE);
        ASSERT_TRUE(pulse->Effects[EFFECT_0].TargetA.GetTarget() == TARGET_UNIT_DEST_AREA_ENEMY ||
                    pulse->Effects[EFFECT_0].TargetB.GetTarget() == TARGET_UNIT_DEST_AREA_ENEMY);
        _mindSearRadius = pulse->Effects[EFFECT_0].CalcRadius(_player);
        ASSERT_GT(_mindSearRadius, 0.0f);
        ASSERT_EQ(_player->CastSpell(_source, spell, false), SPELL_CAST_OK);
        _player->m_Events.Update(1);
        auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        ASSERT_TRUE(channel);
        ASSERT_EQ(channel->GetSpellInfo()->Id, spell);
        ASSERT_TRUE(_source->GetAura(spell, _player->GetGUID()));
        ASSERT_EQ(channel->m_targets.GetUnitTargetGUID(), _source->GetGUID());
        ASSERT_EQ(_player->GetGuidValue(UNIT_FIELD_CHANNEL_OBJECT), _source->GetGUID());
        ASSERT_FALSE(_player->GetDynObject(spell));
    }

    void ClearEncounter()
    {
        if (_blizzardPreviousSight)
        {
            sPlayerbotAIConfig.SightDistance = *_blizzardPreviousSight;
            _blizzardPreviousSight.reset();
        }
        if (!_map)
            return;
        for (auto const& [guid, map, difficulty] : _boundMembers)
            sInstanceSaveMgr->PlayerUnbindInstance(ObjectGuid(guid), map, static_cast<Difficulty>(difficulty), true);
        _boundMembers.clear();
        for (auto guid : _ownedBindingStorage)
            EXPECT_TRUE(NativeSupportBindingStorage::EraseEmpty(ObjectGuid(guid)));
        _ownedBindingStorage.clear();
        _signals.Clear();
        PveReadinessStore::Instance().Clear();
        GroupSupportMgr::Instance().DestroyMap(_map.get());
        for (auto* player : _supportPlayers)
        {
            player->UnsummonAllTotems();
            player->DestroyItemCount(5177, 1, true);
        }
        for (auto guid : _ownedSummons)
            if (auto* creature = _map->GetCreature(guid))
                if (auto* summon = creature->ToTempSummon())
                    summon->UnSummon();
        _ownedSummons.clear();
        _map->RemoveAllObjectsInRemoveList();
        for (auto* player : _supportPlayers)
        {
            player->InterruptNonMeleeSpells(true);
            player->m_Events.KillAllEvents(true);
            player->RemoveAllAuras();
            player->GetCombatManager().EndAllCombat();
            player->SetGroup(nullptr);
        }
        _supportAis.clear();
        if (_admissionGroupRegistered)
        {
            sGroupMgr->RemoveGroup(_supportGroup.get());
            _admissionGroupRegistered = false;
        }
        _supportGroup.reset();
        GroupRosterStore::Instance().Clear();
        NativeEncounterCastHook::Signals = nullptr;
        NativeEncounterCastHook::Incarnation = 0;
        for (auto* creature : {_source, _clone})
            if (creature)
            {
                creature->InterruptNonMeleeSpells(true);
                creature->m_Events.KillAllEvents(true);
                creature->RemoveAllAuras();
                creature->AttackStop();
                creature->GetCombatManager().EndAllCombat();
                if (creature->IsInGrid())
                    creature->RemoveFromGrid();
                _map->GetObjectsStore().Remove<Creature>(creature->GetGUID());
                creature->SetInWorld(false);
                creature->ResetMap();
                creature->SetTestMap(GetTestMap());
            }
        auto players = _supportPlayers;
        if (players.empty() && _player)
            players.push_back(_player);
        for (auto* player : players)
        {
            player->InterruptNonMeleeSpells(true);
            player->m_Events.KillAllEvents(true);
            player->RemoveAllAuras();
            player->GetCombatManager().EndAllCombat();
            // These map-owned ground objects are normally swept by the World update loop.
            // Drain their native removal queue while the fixture's original map still exists.
            player->RemoveAllDynObjects();
            _map->RemoveAllObjectsInRemoveList();
            if (player->IsInGrid())
                player->RemoveFromGrid();
            player->RemoveFromWorld();
            player->GetMapRef().unlink();
            player->ResetMap();
            player->SetMap(GetTestMap());
        }
        _supportPlayers.clear();
        _source = _clone = nullptr;
        _player = nullptr;
        _instance = nullptr;
        _map.reset();
        _base.reset();
    }

    void TearDown() override
    {
        NativeAdmissionHook::OnEnter = {};
        ClearEncounter();
        if (_supportConfigured)
        {
            sPlayerbotAIConfig.Enabled = _enabled;
            sPlayerbotAIConfig.GroupSupportEnabled = _supportEnabled;
            sPlayerbotAIConfig.MediumMana = _mediumMana;
            sPlayerbotAIConfig.HighMana = _highMana;
        }
        PlayerbotOwnedFixture::TearDown();
    }

    void CheckNativeAutomaticQuietRest(unsigned probe, bool health = false)
    {
        EnableSupport();
        struct RestoreRanges
        {
            float Spell = sPlayerbotAIConfig.SpellDistance, Heal = sPlayerbotAIConfig.HealDistance;
            std::uint32_t Iterations = sPlayerbotAIConfig.IterationsPerTick;
            ~RestoreRanges()
            {
                sPlayerbotAIConfig.SpellDistance = Spell;
                sPlayerbotAIConfig.HealDistance = Heal;
                sPlayerbotAIConfig.IterationsPerTick = Iterations;
            }
        } restore;
        sPlayerbotAIConfig.IterationsPerTick = 10;  // Original configured native Engine iteration budget.
        sPlayerbotAIConfig.MediumMana = 40;
        sPlayerbotAIConfig.HighMana = 65;
        sPlayerbotAIConfig.SpellDistance = 28.5f;
        sPlayerbotAIConfig.HealDistance = 38.5f;
        sObjectMgr->LoadItemTemplates();
        auto const itemEntry = health ? 1113u : 5350u;
        auto const supply = health ? PveRecoverySupplyKind::Food : PveRecoverySupplyKind::Water;
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(itemEntry));
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 964000 + probe, REGULAR_DIFFICULTY, _base.get());
        Map* location = probe == 4 ? static_cast<Map*>(GetTestMap()) : _map.get();
        for (std::uint32_t index = 0; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(964100 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(location);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                 index == 0   ? CLASS_WARRIOR
                                 : index == 1 ? CLASS_PRIEST
                                              : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetMaxHealth(10000);
            player->SetFullHealth();
            player->setPowerType(index == 0 ? POWER_RAGE : POWER_MANA);
            player->SetMaxPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->Relocate(150.0f + index, 150.0f, 45.0f);
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            if (location == _map.get())
                _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(location, player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* player : _supportPlayers)
        {
            player->SetGroup(_supportGroup.get(), 0);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(_supportAis.back());
        }
        auto index = health ? (probe == 6 || probe == 7 ? 0u : probe >= 8 ? 1u : 2u) : probe == 5 ? 2u : 1u;
        _player = static_cast<TestPlayer*>(_supportPlayers[index]);
        auto* ai = _supportAis[index].get();
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy(health ? (index == 0   ? "+tank assist"
                                     : index == 1 ? "+disc"
                                                  : "+arcane")
                                  : (probe == 5 ? "+arcane" : "+disc"),
                           BOT_STATE_COMBAT);
        ai->ClearStrategies(BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+food", BOT_STATE_NON_COMBAT);
        ai->ChangeEngine(BOT_STATE_NON_COMBAT);
        ASSERT_EQ(PlayerbotAI::IsHeal(_player), health ? index == 1 : probe != 5);
        ASSERT_FALSE(ai->HasCheat(BotCheatMask::food));
        ASSERT_FALSE(HasPveAutomaticRunHold(*ai));
        auto const healthPercent = probe == 5 ? 80u : probe == 6 || probe == 8 ? 89u : probe >= 7 ? 90u : 79u;
        if (health)
            _player->SetHealth(_player->GetMaxHealth() * healthPercent / 100);  // Supplied resource input.
        else
            _player->SetPower(POWER_MANA, probe == 6 ? 7000 : 6000);  // Supplied resource-floor inputs.
        if (probe != 3)
        {
            ASSERT_TRUE(_player->AddItem(itemEntry, 20));  // Original native food/water, not an item-use bypass.
            ASSERT_TRUE(ObservePveRecoveryItem(*_player, supply));
        }
        if (probe == 1)
            _supportPlayers.back()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        if (probe == 2)
        {
            _source = CreateTestCreature(964500, 36597, TEST_FACTION_HOSTILE_TO_ALL);
            _source->SetInWorld(false);
            _source->ResetMap();
            _source->SetTestMap(_map.get());
            _source->SetInWorld(true);
            _map->GetObjectsStore().Insert<Creature>(_source->GetGUID(), _source);
            ASSERT_TRUE(_source->GetCombatManager().SetInCombatWith(_supportPlayers.back()));
            ASSERT_TRUE(_supportPlayers.back()->IsInCombat());
        }
        bool const expected = health ? probe == 0 || probe == 6 || probe == 8 : probe == 0;
        auto const before = _player->GetItemCount(itemEntry, false);
        bool const acted = ai->GetCurrentEngine()->DoNextAction(nullptr);
        _player->Unit::Update(100);
        auto const consumed = before - _player->GetItemCount(itemEntry, false);
        EXPECT_EQ(acted, expected);
        EXPECT_EQ(consumed, expected ? 1u : 0u);
        bool manualPositiveControl = false;
        if (expected && !consumed)
        {
            // Original native item action remains a positive control when automatic selection
            // does not request it. This cannot make the failed automatic EXPECT pass.
            manualPositiveControl = true;
            EXPECT_EQ(ai->GetCurrentEngine()->ExecuteAction(health ? "eat" : "drink"), ACTION_RESULT_OK);
            _player->Unit::Update(100);
            EXPECT_LT(_player->GetItemCount(itemEntry, false), before);
        }
        if (health)
        {
            RecordProperty("native_quiet_health_rest_supplied_health_percent", healthPercent);
            RecordProperty("native_quiet_health_rest_automatic_consumed", consumed);
            RecordProperty("native_quiet_health_rest_manual_positive_control", manualPositiveControl ? 1 : 0);
        }
        else
        {
            RecordProperty("native_quiet_healer_rest_supplied_mana_percent", probe == 6 ? 70 : 60);
            RecordProperty("native_quiet_healer_rest_automatic_consumed", consumed);
            RecordProperty("native_quiet_healer_rest_manual_positive_control", manualPositiveControl ? 1 : 0);
        }
    }

    void CheckOriginalOnyxiaWarders(std::uint8_t difficulty, bool approach = false, bool raid = false)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_ONYXIA_WARDERS"))
            GTEST_SKIP() << "Requires the isolated original Onyxia warder data";
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_ONYXIA_TRIAL"));
        auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        ASSERT_EQ(std::string_view(assets), "/pve-client-data");
        struct Directory
        {
            std::filesystem::path Previous = std::filesystem::current_path();
            ~Directory() { std::filesystem::current_path(Previous); }
        } directory;
        std::filesystem::current_path(assets);
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(WAYPOINT_MOTION_TYPE))
            std::make_unique<MovementGeneratorFactory<WaypointMovementGenerator<Creature>>>(WAYPOINT_MOTION_TYPE)
                .release()
                ->RegisterSelf();

        if (approach)
        {
            ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_WARDER_THROW"));
            ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
            ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_PLAYER_LEVEL)).WillByDefault(::testing::Return(1));
            ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_HEROIC_PLAYER_LEVEL))
                .WillByDefault(::testing::Return(55));
            ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_ELITE_ELITE_HP)).WillByDefault(::testing::Return(1.0f));
            ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_AGGRO)).WillByDefault(::testing::Return(1.0f));
            ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
                .WillByDefault(::testing::Return(10.0f));
            ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY))
                .WillByDefault(::testing::Return(2000));
            sRaceMgr->LoadRaces();
            sObjectMgr->LoadPlayerInfo();
            sObjectMgr->LoadItemTemplates();
            sSpellMgr->LoadSpellBonuses();
            ASSERT_TRUE(sObjectMgr->GetItemTemplate(25));
        }
        // Reuse only the shared RAII destruction of map-owned objects and spawn data.
        // The socket fixture also contains UK templates, none of those actors enter 249.
        NativeUkPopulation scene;
        sSpellMgr->LoadSpellThreats();
        sSpellMgr->LoadCreatureImmunities();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        ASSERT_TRUE(sObjectMgr->GetAllCreatureData().empty());
        sObjectMgr->LoadCreatures();
        std::set<std::uint32_t> warders;
        for (auto const& [spawn, data] : sObjectMgr->GetAllCreatureData())
        {
            scene.Spawns.push_back(spawn);
            if (data.mapid == 249)
            {
                EXPECT_EQ(data.id, 12129u);
                EXPECT_EQ(data.spawnMask, 3u);
                warders.insert(spawn);
            }
        }
        ASSERT_EQ(warders, (std::set<std::uint32_t>{12550, 12551, 12552, 12553}));
        for (auto id : {125500u, 125510u, 125520u})
            sWaypointMgr->ReloadPath(id);
        sWaypointMgr->LoadWaypointAddons();
        sObjectMgr->LoadCreatureTemplateAddons();
        sObjectMgr->LoadCreatureAddons();
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(249, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(249, 974525 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_onyxias_lair");
        ASSERT_EQ(_instance->GetBossState(0), TO_BE_DECIDED);
        ASSERT_FALSE(_instance->GetCreature(0));
        ASSERT_TRUE(_map->GetMapCollisionData().GetMMapData().GetNavMesh());
        ASSERT_TRUE(_map->GetMapCollisionData().GetStaticTreeSharedPtr());
        std::array<std::uint32_t, 4> expected{20203, 18958, 15284, 12097};
        std::array<std::uint32_t, 4> initial{1000, 5000, 7000, 3000};
        std::array<std::uint32_t, 4> repeat{12000, 20000, 9000, 35000};
        std::array<std::uint32_t, 4> chances{100, 90, 80, 95};
        for (auto spawn : warders)
        {
            auto ptr = std::make_unique<Creature>();
            ASSERT_TRUE(ptr->LoadCreatureFromDB(spawn, _map.get(), false, false)) << spawn;
            auto& unit = *scene.Creatures.emplace_back(std::move(ptr));
            _map->InsertFixtureObject<Creature>(unit);
            unit.AddToWorld();
            ASSERT_EQ(_map->GetCreatureBySpawnIdStore().count(spawn), 1u);
            ASSERT_EQ(_map->GetCreature(unit.GetGUID()), &unit);
            ASSERT_TRUE(unit.IsAlive());
            ASSERT_EQ(unit.GetEntry(), 12129u);
            ASSERT_TRUE(unit.GetCreatureTemplate());
            EXPECT_EQ(unit.GetCreatureTemplate()->Entry, difficulty ? 36572u : 12129u);
            EXPECT_EQ(unit.GetResistance(SPELL_SCHOOL_FIRE), 250u);
            EXPECT_EQ(unit.GetResistance(SPELL_SCHOOL_NATURE), 90u);
            EXPECT_EQ(unit.GetWaypointPath(), spawn == 12553 ? 0u : spawn * 10);
            ASSERT_TRUE(IsPveOnyxiaWarderMotion(unit, difficulty)) << spawn;
            EXPECT_FALSE(IsPveOnyxiaWarderMotion(unit, 1 - difficulty));
            EXPECT_TRUE(unit.GetThreatMgr().IsThreatListEmpty(true));
            EXPECT_FALSE(unit.IsInCombat());
            auto* smart = dynamic_cast<SmartAI*>(unit.AI());
            ASSERT_TRUE(smart);
            auto const& events = smart->GetScript()->GetEvents();
            ASSERT_EQ(events.size(), 4u) << spawn;
            std::set<std::uint32_t> observed;
            for (auto const& event : events)
            {
                auto i = event.event_id;
                ASSERT_LT(i, expected.size());
                ASSERT_TRUE(observed.insert(i).second);
                EXPECT_EQ(event.action.type, SMART_ACTION_CAST);
                EXPECT_EQ(event.action.cast.spell, expected[i]);
                EXPECT_EQ(event.target.type, i ? SMART_TARGET_VICTIM : SMART_TARGET_SELF);
                EXPECT_EQ(event.event.type, SMART_EVENT_UPDATE_IC);
                EXPECT_EQ(event.event.event_chance, chances[i]);
                EXPECT_EQ(event.event.minMaxRepeat.min, initial[i]);
                EXPECT_EQ(event.event.minMaxRepeat.max, initial[i]);
                EXPECT_EQ(event.event.minMaxRepeat.repeatMin, repeat[i]);
                EXPECT_EQ(event.event.minMaxRepeat.repeatMax, i == 2 ? 11000u : repeat[i]);
            }
            EXPECT_EQ(sSpellMgr->GetSpellIdForDifficulty(20203, &unit), difficulty ? 68969u : 20203u);
            EXPECT_EQ(sSpellMgr->GetSpellIdForDifficulty(18958, &unit), difficulty ? 69308u : 18958u);
        }

        // Real movement generators, elapsed time only. No injected spline or destination.
        std::set<std::uint32_t> moved;
        for (unsigned tick = 0; tick < 400 && moved.size() < 3; ++tick)
        {
            GameTime::UpdateGameTimers();
            for (auto const& actor : scene.Creatures)
                actor->Update(25);
            _map->MoveAllCreaturesInMoveList();
            for (auto const& actor : scene.Creatures)
            {
                auto const& home = OnyxiaRoute[actor->GetSpawnId() - 12550].Home;
                if (actor->GetExactDist(home[0], home[1], home[2]) > 1.0f)
                    moved.insert(actor->GetSpawnId());
            }
        }
        ASSERT_EQ(moved, (std::set<std::uint32_t>{12550, 12551, 12552}));
        for (auto const& actor : scene.Creatures)
            ASSERT_TRUE(IsPveOnyxiaWarderMotion(*actor, difficulty)) << actor->GetSpawnId();

        if (approach)
        {
            ASSERT_NO_FATAL_FAILURE(CheckOriginalWarderThrow(scene, difficulty, raid));
            return;
        }

        // Supply two adjacent recipients and explicit threat amounts. No spell hit or
        // attack is simulated. The native threat manager handles modifiers and selection.
        auto* enemy = scene.Find(12550);
        ASSERT_TRUE(enemy);
        for (unsigned i = 0; i < 2; ++i)
        {
            auto* player = CreateTestPlayer(974540 + 10 * difficulty + i, i ? "OnyChallenger" : "OnyTank");
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            player->SetRaceForTest(RACE_HUMAN);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetMaxHealth(30000);
            player->SetFullHealth();
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetObjectScale(1.0f);
            player->Relocate(enemy->GetPositionX() + 1.0f + i, enemy->GetPositionY(), enemy->GetPositionZ(), 0);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
            ASSERT_TRUE(enemy->IsWithinMeleeRange(player));
            ASSERT_TRUE(enemy->IsValidAttackTarget(player));
        }
        auto* tank = _supportPlayers[0];
        auto* challenger = _supportPlayers[1];
        auto const* spell = sSpellMgr->GetSpellInfo(PveHeroicThrow);
        auto const* rule = sSpellMgr->GetSpellThreatEntry(PveHeroicThrow);
        ASSERT_TRUE(spell && rule);
        ASSERT_FLOAT_EQ(rule->pctMod, 1.5f);
        auto& threat = enemy->GetThreatMgr();
        ASSERT_TRUE(threat.IsThreatListEmpty(true));
        threat.AddThreat(tank, 100.0f, spell);
        threat.Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        ASSERT_FLOAT_EQ(threat.GetThreat(tank), 150.0f);
        ASSERT_EQ(threat.GetLastVictim(), tank);
        threat.AddThreat(challenger, 165.0f);
        threat.Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        EXPECT_FLOAT_EQ(threat.GetThreat(challenger), 165.0f);
        EXPECT_EQ(threat.GetLastVictim(), tank);
        threat.AddThreat(challenger, 1.0f);
        threat.Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        EXPECT_EQ(threat.GetLastVictim(), challenger);
        EXPECT_FLOAT_EQ(threat.GetThreat(challenger), 166.0f);
        OnyxiaWarder::Demand demand;
        demand.Tank = tank->GetGUID().GetRawValue();
        demand.Enemy = enemy->GetGUID().GetRawValue();
        demand.ThreatPerThrowDamage = rule->pctMod;
        demand.Include({challenger->GetGUID().GetRawValue(), 116, 1000, 0, 166, threat.GetThreat(challenger)});
        EXPECT_EQ(demand.RequiredThrowDamage(), 101.0);
        EXPECT_FALSE(_instance->GetCreature(0));
        EXPECT_EQ(_instance->GetBossState(0), TO_BE_DECIDED);
        RecordProperty("native_warder_patrol_count", static_cast<int>(moved.size()));
    }

    void SupplyWarderRaid(std::uint8_t difficulty, AreaTriggerTeleport const& landing)
    {
        auto count = difficulty ? 25u : 10u;
        auto healers = difficulty ? 6u : 3u;
        ASSERT_EQ(_supportPlayers.size(), 1u);
        for (unsigned index = 1; index < count; ++index)
        {
            auto* p = CreateTestPlayer(974600 + 100 * difficulty + index);
            p->RemoveFromWorld();
            p->ResetMap();
            p->SetMap(_map.get());
            p->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            p->SetRaceForTest(RACE_HUMAN);
            p->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                            index == 1            ? CLASS_WARRIOR
                            : index < 2 + healers ? CLASS_PRIEST
                                                  : CLASS_MAGE);
            p->InitRunes();
            p->SetLevel(80);
            p->setPowerType(index == 1 ? POWER_RAGE : POWER_MANA);
            p->InitStatsForLevel();
            p->SetCanModifyStats(true);
            ASSERT_TRUE(p->UpdateAllStats());
            p->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            p->SetFullHealth();
            p->SetRaidDifficulty(static_cast<Difficulty>(difficulty));
            p->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            p->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            p->SetObjectScale(1.0f);
            if (index == 1)
            {
                p->SetSkill(SKILL_SWORDS, 0, 400, 400);
                std::uint16_t dest = 0;
                ASSERT_EQ(p->CanEquipNewItem(EQUIPMENT_SLOT_MAINHAND, dest, 25, false), EQUIP_ERR_OK);
                ASSERT_TRUE(p->EquipNewItem(dest, 25, true));
            }
            p->Relocate(landing.target_X, landing.target_Y, landing.target_Z, landing.target_Orientation);
            _map->InsertFixtureObject<Player>(*p);
            p->AddToWorld();
            p->GetMapRef().link(_map.get(), p);
            ObjectAccessor::AddObject<Player>(p);
            p->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(p);
            if (index == 1)
                p->learnSpell(PveHeroicThrow, false);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 974600 + difficulty);
        _supportGroup->SetFixtureRaid(true);
        _supportGroup->SetFixtureWarderRoles(static_cast<Difficulty>(difficulty));
        std::vector<OnyxiaWarder::Slot> roles;
        for (auto const& slot : _supportGroup->GetMemberSlots())
        {
            auto* p = _supportPlayers.at(roles.size());
            ASSERT_EQ(slot.guid, p->GetGUID());
            ASSERT_EQ(slot.group, roles.size() / 5);
            p->SetGroup(_supportGroup.get(), slot.group);
            roles.push_back({slot.guid.GetRawValue(), slot.roles == lfg::PLAYER_ROLE_TANK,
                             slot.roles == lfg::PLAYER_ROLE_HEALER, (slot.flags & MEMBER_FLAG_MAINTANK) != 0});
        }
        auto assigned = OnyxiaWarder::Tanks(difficulty, roles);
        ASSERT_TRUE(assigned);
        EXPECT_EQ((*assigned)[0], _supportPlayers[0]->GetGUID().GetRawValue());
        EXPECT_EQ((*assigned)[1], _supportPlayers[1]->GetGUID().GetRawValue());
        EXPECT_EQ(_map->GetPlayers().getSize(), count);
        EXPECT_EQ(_supportGroup->GetMembersCount(), count);
        EXPECT_EQ(_supportGroup->GetRaidDifficulty(), difficulty);
    }

    // Match WarderBolt's exact centre-to-centre gate. The Heroic Throw
    // combat-reach check alone does not put a following mage in spell range.
    static bool WarderBoltGeometry(Player& mage, Creature& enemy, float margin, bool facing)
    {
        auto const* info = sSpellMgr->GetSpellInfo(42842);
        if (!info || mage.getClass() != CLASS_MAGE || !mage.IsWithinLOSInMap(&enemy) ||
            (facing && !mage.HasInArc(float(M_PI), &enemy)))
            return false;
        auto range = ObserveSupportSpellMaximumRange(mage, enemy, *info);
        auto distance = mage.GetExactDist(&enemy);
        return range && std::isfinite(distance) && distance >= mage.GetSpellMinRangeForTarget(&enemy, info) &&
               distance + margin <= std::min(*range, mage.GetSpellMaxRangeForTarget(&enemy, info)) &&
               mage.IsWithinDistInMap(&enemy, *range);
    }

    void CheckWarderSpacing(NativeUkPopulation& scene, Creature& enemy, bool final)
    {
        auto* tank = _supportPlayers.front();
        auto count = _supportPlayers.size();
        auto delay = sWorld->getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY);
        ASSERT_EQ(delay, 2000u);
        // Match PlayerbotAI::UpdateAI after landing and completed downhill splines.
        // This fixture advances Unit updates without the bot AI or client movement packets.
        for (auto* member : _supportPlayers)
        {
            ASSERT_TRUE(member->movespline->Finalized());
            ASSERT_FALSE(member->Unit::IsFalling());
            member->SetFallInformation(0, member->GetPositionZ());
        }
        ASSERT_EQ(scene.Creatures.size(), 4u);
        std::size_t pairs = 0, proximity = 0, visible = 0, bolts = 0, heals = 0;
        float maxSeparation = 0, farthestBolt = 0;
        std::size_t readyBolts = 0;
        for (auto const& npc : scene.Creatures)
        {
            auto sample = ObservePveWarderExposure(*tank, *npc, _supportPlayers, delay);
            if (!sample)
            {
                EXPECT_TRUE(tank->GetGroup());
                EXPECT_TRUE(_supportGroup->isRaidGroup());
                EXPECT_FALSE(_supportGroup->isLFGGroup());
                EXPECT_EQ(_map->Is25ManRaid(), count == 25);
                EXPECT_EQ(_map->GetPlayers().getSize(), count);
                EXPECT_FALSE(npc->IsInCombat());
                EXPECT_FALSE(npc->IsEngaged());
                EXPECT_FALSE(npc->GetCharmerOrOwnerGUID());
                EXPECT_FALSE(npc->IsInEvadeMode());
                EXPECT_TRUE(IsPveOnyxiaWarderMotion(*npc, _map->GetSpawnMode()));
                for (auto* member : _supportPlayers)
                {
                    SCOPED_TRACE(member->GetGUID().GetCounter());
                    EXPECT_TRUE(member->IsInWorld());
                    EXPECT_EQ(member->FindMap(), tank->FindMap());
                    EXPECT_EQ(member->GetGroup(), _supportGroup.get());
                    EXPECT_TRUE(member->IsAlive());
                    EXPECT_FALSE(member->IsDuringRemoveFromWorld());
                    EXPECT_FALSE(member->IsBeingTeleported());
                    EXPECT_TRUE(member->IsStopped());
                    EXPECT_FALSE(member->isMoving());
                    EXPECT_FALSE(member->IsFalling());
                    EXPECT_FALSE(member->IsInCombat());
                    EXPECT_TRUE(member->InSamePhase(npc.get()));
                    EXPECT_TRUE(member->IsWithinDistInMap(tank, 30));
                    if (final)
                        EXPECT_TRUE(member->IsWithinLOSInMap(tank));
                }
            }
            ASSERT_TRUE(sample) << npc->GetSpawnId() << " final=" << final;
            ASSERT_EQ(sample->Spacing.size(), count);
            ASSERT_TRUE(sample->NativeAttack.empty()) << npc->GetSpawnId();
            EXPECT_EQ(sample->Guid, npc->GetGUID().GetRawValue());
            EXPECT_FLOAT_EQ(sample->TankRange, tank->GetExactDist(npc.get()));
            EXPECT_EQ(sample->TankLos, tank->IsWithinLOSInMap(npc.get()));
            for (std::size_t i = 0; i < count; ++i)
            {
                auto* member = _supportPlayers[i];
                auto const& row = sample->Spacing[i];
                EXPECT_EQ(row.Guid, member->GetGUID().GetRawValue());
                EXPECT_EQ(row.Position,
                          (std::array{member->GetPositionX(), member->GetPositionY(), member->GetPositionZ()}));
                EXPECT_FLOAT_EQ(row.EnemyDistance, member->GetExactDist(npc.get()));
                EXPECT_FLOAT_EQ(row.TankDistance, member->GetExactDist(tank));
                EXPECT_EQ(row.EnemyLos, member->IsWithinLOSInMap(npc.get()));
                EXPECT_EQ(row.TankLos, member == tank || member->IsWithinLOSInMap(tank));
                if (final)
                    EXPECT_TRUE(row.TankLos);
                EXPECT_FLOAT_EQ(row.AggroRadius, npc->GetAggroRange(member));
                EXPECT_GT(row.AggroRadius, 0.0f);
                EXPECT_GT(row.EnemyDistance, row.AggroRadius);
                EXPECT_FALSE(npc->CanStartAttack(member));
                float expected = std::max(row.AggroRadius, npc->GetAttackDistance(member)) + npc->GetCombatReach() +
                                 member->GetCombatReach() + 2;
                if (npc->GetWaypointPath())
                    expected += npc->GetSpeed(MOVE_RUN) * 3;
                auto const& risk = sample->PatrolProximity;
                EXPECT_EQ(std::find(risk.begin(), risk.end(), row.Guid) != risk.end(), row.EnemyDistance <= expected);
                ++pairs;
                if (npc.get() != &enemy)
                    continue;
                maxSeparation = std::max(maxSeparation, row.TankDistance);
                visible += row.EnemyLos;
                if (!final || i < 2)
                    continue;
                bool healer = member->getClass() == CLASS_PRIEST;
                Unit* recipient = healer ? static_cast<Unit*>(tank) : static_cast<Unit*>(&enemy);
                auto const* info = sSpellMgr->GetSpellInfo(healer ? 48063 : 42842);
                ASSERT_TRUE(info);
                auto range = ObserveSupportSpellMaximumRange(*member, *recipient, *info);
                ASSERT_TRUE(range);
                bool inRange = member->IsWithinDistInMap(recipient, *range) && member->IsWithinLOSInMap(recipient);
                if (healer)
                    heals += inRange;
                else
                {
                    bolts += inRange;
                    farthestBolt = std::max(farthestBolt, row.EnemyDistance);
                    readyBolts += WarderBoltGeometry(*member, enemy, 0, true);
                }
            }
            proximity += sample->PatrolProximity.size();
        }
        EXPECT_EQ(pairs, count * 4);
        if (!final)
            return;
        EXPECT_GT(maxSeparation, 1.0f);
        EXPECT_GT(visible, 0u);
        EXPECT_GT(proximity, 0u);
        EXPECT_EQ(heals, count == 25 ? 6u : 3u);
        auto expectedMages = count == 25 ? 17u : 5u;
        ASSERT_EQ(bolts, expectedMages) << "farthest=" << farthestBolt;
        ASSERT_EQ(readyBolts, expectedMages) << "farthest=" << farthestBolt;
        RecordProperty("native_warder_party_frostbolt_facing_range_los", static_cast<int>(readyBolts));
        RecordProperty("native_warder_party_farthest_frostbolt", std::to_string(farthestBolt));
        EXPECT_TRUE(ObservePveWarderThrow(*_supportPlayers[1], enemy).InRange);
        RecordProperty("native_warder_party_pairs", static_cast<int>(pairs));
        RecordProperty("native_warder_party_visible", static_cast<int>(visible));
        RecordProperty("native_warder_party_patrol_risks", static_cast<int>(proximity));
        RecordProperty("native_warder_party_max_tank_distance", std::to_string(maxSeparation));
        RecordProperty("native_warder_party_frostbolt_geometry", static_cast<int>(bolts));
        RecordProperty("native_warder_party_heal_geometry", static_cast<int>(heals));
        RecordProperty("native_warder_party_permission", 0);
        auto incorrect = _supportPlayers;
        incorrect.back() = incorrect.front();
        EXPECT_FALSE(ObservePveWarderExposure(*tank, enemy, incorrect, delay));
        incorrect.pop_back();
        EXPECT_FALSE(ObservePveWarderExposure(*tank, enemy, incorrect, delay));
        EXPECT_FALSE(ObservePveWarderExposure(*tank, enemy, _supportPlayers, 10001));
    }

    void CheckOriginalWarderThrow(NativeUkPopulation& scene, std::uint8_t difficulty, bool raid)
    {
        auto const* landing = sObjectMgr->GetAreaTriggerTeleport(2848);
        ASSERT_TRUE(landing);
        ASSERT_EQ(landing->target_mapId, 249u);
        auto* enemy = scene.Find(12550);
        ASSERT_TRUE(enemy);
        ASSERT_GT(enemy->GetHealth(), 1000u);
        auto* tank = CreateTestPlayer(974582 + difficulty, "WarderThrow");
        tank->RemoveFromWorld();
        tank->ResetMap();
        tank->SetMap(_map.get());
        tank->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        tank->SetRaceForTest(RACE_HUMAN);
        tank->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        tank->InitRunes();
        tank->SetLevel(80);
        tank->setPowerType(POWER_RAGE);
        tank->InitStatsForLevel();
        tank->SetCanModifyStats(true);
        ASSERT_TRUE(tank->UpdateAllStats());
        EXPECT_EQ(tank->GetCreateHealth(), 8121u);
        EXPECT_EQ(tank->GetCreateStat(STAT_STRENGTH), 174);
        tank->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        tank->SetFullHealth();
        tank->SetRaidDifficulty(static_cast<Difficulty>(difficulty));
        tank->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        tank->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        tank->SetObjectScale(1.0f);
        tank->SetSkill(SKILL_SWORDS, 0, 400, 400);
        std::uint16_t dest = 0;
        ASSERT_EQ(tank->CanEquipNewItem(EQUIPMENT_SLOT_MAINHAND, dest, 25, false), EQUIP_ERR_OK);
        ASSERT_TRUE(tank->EquipNewItem(dest, 25, true));
        ASSERT_TRUE(tank->HasMainhandWeaponForAttack());
        // Single supplied entry position. After this point only the core
        // advances actors. No raid authorization or scripted boss state.
        tank->Relocate(landing->target_X, landing->target_Y, landing->target_Z, landing->target_Orientation);
        _map->InsertFixtureObject<Player>(*tank);
        tank->AddToWorld();
        tank->GetMapRef().link(_map.get(), tank);
        ObjectAccessor::AddObject<Player>(tank);
        tank->GetMotionMaster()->Initialize();
        _supportPlayers.push_back(tank);
        ASSERT_FALSE(tank->GetGroup());
        if (raid)
        {
            ASSERT_NO_FATAL_FAILURE(SupplyWarderRaid(difficulty, *landing));
            ASSERT_NO_FATAL_FAILURE(CheckWarderSpacing(scene, *enemy, false));
        }
        std::vector<std::array<float, 3>> trail{{landing->target_X, landing->target_Y, landing->target_Z}};
        ASSERT_GT(tank->GetTotalAttackPowerValue(BASE_ATTACK), 0.0f);
        ASSERT_FALSE(ObservePveWarderThrow(*tank, *enemy).Available);
        tank->learnSpell(PveHeroicThrow, false);
        ASSERT_TRUE(tank->HasActiveSpell(PveHeroicThrow));
        auto const* spell = sSpellMgr->GetSpellInfo(PveHeroicThrow);
        auto const* coeff = sSpellMgr->GetSpellBonusData(PveHeroicThrow);
        auto const* threat = sSpellMgr->GetSpellThreatEntry(PveHeroicThrow);
        ASSERT_TRUE(spell && coeff && threat);
        ASSERT_EQ(spell->Effects[EFFECT_0].Effect, SPELL_EFFECT_SCHOOL_DAMAGE);
        ASSERT_FLOAT_EQ(coeff->ap_bonus, 0.5f);
        ASSERT_FLOAT_EQ(threat->pctMod, 1.5f);
        ASSERT_GT(spell->Speed, 0.0f);
        auto start = ObservePveWarderThrow(*tank, *enemy);
        ASSERT_GT(start.Range, 0);
        ASSERT_FALSE(start.InRange);
        ASSERT_GT(tank->GetExactDist(enemy), 80.0f);
        auto advance = [&]
        {
            GameTime::UpdateGameTimers();
            for (auto* member : _supportPlayers)
                member->Unit::Update(25);
            for (auto const& npc : scene.Creatures)
                npc->Update(25);
            _map->MoveAllCreaturesInMoveList();
        };

        // This isolated formation exercises the same physical path and
        // movement spline as PveGroundMovement.cpp, without any raid grant.
        // Move at the original 0/1/2-step offsets until the first throw
        // opportunity. Then close only the rear gap, using the same two
        // independently observed breadcrumb paths. The patrol keeps moving.
        // Re-evaluate the exact party geometry after every completed spline.
        unsigned steps = 0;
        float travelled = 0;
        auto initial = enemy->GetPositionX();
        unsigned mageLag = 2, mageSplines = 0, closingSteps = 0, closingTicks = 0;
        bool closing = false;
        auto countBolts = [&](float margin)
        {
            return std::count_if(_supportPlayers.begin(), _supportPlayers.end(),
                                 [&](Player* p) { return WarderBoltGeometry(*p, *enemy, margin, false); });
        };
        auto mageCount = std::count_if(_supportPlayers.begin(), _supportPlayers.end(),
                                       [](Player* p) { return p->getClass() == CLASS_MAGE; });
        while (true)
        {
            auto shot = ObservePveWarderThrow(*tank, *enemy);
            if (shot.InRange && !raid)
                break;
            if (shot.InRange && !closing)
            {
                closing = true;
                ASSERT_EQ(mageCount, difficulty ? 17 : 5);
                ASSERT_GE(trail.size(), 3u);
                RecordProperty("native_warder_first_throw_mages", static_cast<int>(countBolts(0)));
                RecordProperty("native_warder_first_throw_range", std::to_string(tank->GetExactDist(enemy)));
                RecordProperty("native_warder_first_throw_rear",
                               std::to_string(_supportPlayers.back()->GetExactDist(enemy)));
            }
            // Leave half a yard for the 25ms final facing update. Never use
            // this margin to extend the actual spell or throw range.
            if (closing && !mageLag && shot.InRange && countBolts(0.5f) == mageCount &&
                ObservePveWarderThrow(*_supportPlayers[1], *enemy).InRange)
                break;
            ASSERT_FALSE(tank->IsInCombat());
            ASSERT_TRUE(tank->IsStopped());
            PveGroundPathDiagnostic diag;
            std::optional<PveGroundPathObservation> next;
            if (closing && mageLag)
                --mageLag;  // Tanks and healers hold while lagging mages move one trail point at a time.
            else
            {
                ASSERT_LT(steps++, 96u);
                if (closing)
                    ASSERT_LT(closingSteps++, 12u)
                        << "tank=" << tank->GetExactDist(enemy) << " bolts=" << countBolts(0);
                next = ObservePveWarderStep(*tank, *enemy, &diag);
                ASSERT_TRUE(next) << "step=" << steps << " reason=" << diag.Reason << " type=" << diag.PathType
                                  << " actor=" << tank->GetPositionX() << "/" << tank->GetPositionY() << "/"
                                  << tank->GetPositionZ() << " enemy=" << enemy->GetPositionX() << "/"
                                  << enemy->GetPositionY() << "/" << enemy->GetPositionZ()
                                  << " floor=" << diag.ObservedHeight;
                ASSERT_EQ(next->Actor, tank->GetGUID().GetRawValue());
                ASSERT_EQ(next->Instance, _map->GetInstanceId());
                ASSERT_GE(next->Length, 1.0f);
                ASSERT_LE(next->Length, 6.0f);
                auto checked = ObservePveGroundPath(*tank, next->Destination, &diag);
                ASSERT_TRUE(checked) << diag.Reason;
                ASSERT_EQ(checked->Points, next->Points);
                ::Movement::PointsArray points;
                for (auto const& point : checked->Points)
                    points.emplace_back(point[0], point[1], point[2]);
                ::Movement::MoveSplineInit movement(tank);
                movement.MovebyPath(points);
                movement.SetWalk(false);
                ASSERT_GT(movement.Launch(), 0);
                ASSERT_FALSE(tank->movespline->Finalized());
                trail.push_back(next->Destination);
            }
            std::vector<std::array<float, 3>> goals{trail.back()};
            for (std::size_t index = 1; index < _supportPlayers.size(); ++index)
            {
                auto* member = _supportPlayers[index];
                std::size_t lag = index == 1 ? 0u : member->getClass() == CLASS_PRIEST ? 1u : mageLag;
                auto const& goal = trail[trail.size() - 1 - std::min(lag, trail.size() - 1)];
                goals.push_back(goal);
                ASSERT_TRUE(member->IsStopped());
                if (member->GetExactDist(goal[0], goal[1], goal[2]) <= 1)
                    continue;
                auto path = ObservePveGroundPath(*member, goal, &diag);
                ASSERT_TRUE(path) << "actor=" << index << " step=" << steps << " " << diag.Reason;
                ASSERT_EQ(path->Actor, member->GetGUID().GetRawValue());
                ASSERT_EQ(path->Instance, _map->GetInstanceId());
                ASSERT_LE(path->Length, 12.0f);
                ASSERT_TRUE(std::all_of(path->Points.begin(), path->Points.end(), WithinOnyxiaRoute));
                ::Movement::PointsArray line;
                for (auto const& point : path->Points)
                    line.emplace_back(point[0], point[1], point[2]);
                ::Movement::MoveSplineInit follow(member);
                follow.MovebyPath(line);
                follow.SetWalk(false);
                if (closing && !next && member->getClass() == CLASS_MAGE)
                    ++mageSplines;
                ASSERT_GT(follow.Launch(), 0);
            }
            auto moving = [&]
            {
                return std::any_of(_supportPlayers.begin(), _supportPlayers.end(),
                                   [](auto* actor) { return !actor->movespline->Finalized(); });
            };
            for (unsigned tick = 0; tick < 100 && moving(); ++tick)
            {
                if (closing)
                    ++closingTicks;
                advance();
                for (auto* actor : _supportPlayers)
                {
                    ASSERT_FALSE(actor->IsBeingTeleported());
                    ASSERT_FALSE(actor->IsInCombat());
                    ASSERT_TRUE(
                        WithinOnyxiaRoute({actor->GetPositionX(), actor->GetPositionY(), actor->GetPositionZ()}));
                    ASSERT_LE(actor->GetExactDist(tank), 30.0f);
                    for (auto const& npc : scene.Creatures)
                        ASSERT_FALSE(npc->CanStartAttack(actor))
                            << npc->GetSpawnId() << " range=" << npc->GetExactDist(actor);
                }
            }
            ASSERT_TRUE(tank->movespline->Finalized());
            ASSERT_FALSE(moving());
            for (std::size_t i = 0; i < goals.size(); ++i)
            {
                auto const& p = goals[i];
                ASSERT_LE(_supportPlayers[i]->GetExactDist(p[0], p[1], p[2]), 1.0f);
            }
            if (raid)
                ASSERT_NO_FATAL_FAILURE(CheckWarderSpacing(scene, *enemy, false));
            if (next)
                travelled += next->Length;
        }
        EXPECT_GT(travelled, 40.0f);
        EXPECT_GT(std::abs(enemy->GetPositionX() - initial), 1.0f);
        if (raid)
        {
            ASSERT_GE(mageSplines, static_cast<unsigned>(mageCount));
            ASSERT_GT(closingTicks, 0u);
            RecordProperty("native_warder_mage_catchup_splines", static_cast<int>(mageSplines));
            RecordProperty("native_warder_extra_tank_steps", static_cast<int>(closingSteps));
            RecordProperty("native_warder_formation_elapsed_ms", static_cast<int>(closingTicks * 25));
            for (auto* actor : _supportPlayers)
                if (actor->getClass() == CLASS_MAGE || actor == _supportPlayers[1])
                    actor->SetFacingToObject(enemy);
        }
        tank->SetFacingToObject(enemy);
        advance();
        auto sample = ObservePveWarderThrow(*tank, *enemy);
        ASSERT_TRUE(sample.Available && sample.Facing && sample.InRange)
            << "available=" << sample.Available << " face=" << sample.Facing
            << " distance=" << tank->GetExactDist(enemy);
        ASSERT_TRUE(enemy->GetThreatMgr().IsThreatListEmpty(true));
        ASSERT_FALSE(tank->IsInCombat());
        ASSERT_FALSE(enemy->CanStartAttack(tank));
        ASSERT_FALSE(tank->IsWithinMeleeRange(enemy));
        if (raid)
        {
            ASSERT_TRUE(ObservePveWarderThrow(*_supportPlayers[1], *enemy).Facing);
            ASSERT_NO_FATAL_FAILURE(CheckWarderSpacing(scene, *enemy, true));
        }
        auto health = enemy->GetHealth();
        NativeEncounterCastHook::WarderLaunches.clear();
        auto result = tank->CastSpell(enemy, PveHeroicThrow, TRIGGERED_NONE);
        ASSERT_EQ(static_cast<unsigned>(result), static_cast<unsigned>(SPELL_CAST_OK));
        for (unsigned tick = 0; tick < 10 && NativeEncounterCastHook::WarderLaunches.empty(); ++tick)
            advance();
        ASSERT_EQ(NativeEncounterCastHook::WarderLaunches.size(), 1u);
        auto const launch = NativeEncounterCastHook::WarderLaunches.front();
        ASSERT_EQ(launch.Caster, tank->GetGUID());
        ASSERT_EQ(launch.Recipient, enemy->GetGUID());
        EXPECT_FALSE(launch.Triggered);
        EXPECT_FALSE(launch.Processed);
        ASSERT_GT(launch.Delay, 0u);
        ASSERT_LT(launch.Delay, 3000u);
        EXPECT_EQ(enemy->GetHealth(), health);
        ASSERT_TRUE(tank->GetSpellHistory()->HasCooldown(PveHeroicThrow));
        // Let SpellEvent process the actual missile, including any
        // native miss. Do not retry, clear cooldowns or inject threat.
        for (unsigned ms = 0; ms < launch.Delay + 150; ms += 25)
            advance();
        auto& ledger = enemy->GetThreatMgr();
        ledger.Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        ASSERT_LE(enemy->GetHealth(), health);
        auto damage = health - enemy->GetHealth();
        auto amount = ledger.GetThreat(tank);
        ASSERT_TRUE(std::isfinite(amount));
        ASSERT_GE(amount, 0);
        RecordProperty("native_warder_route_steps", static_cast<int>(steps));
        RecordProperty("native_warder_throw_delay_ms", static_cast<int>(launch.Delay));
        RecordProperty("native_warder_throw_roll", static_cast<int>(launch.Roll));
        RecordProperty("native_warder_throw_damage", static_cast<int>(damage));
        RecordProperty("native_warder_throw_threat", std::to_string(amount));
        if (launch.Roll == SPELL_MISS_NONE)
        {
            ASSERT_GT(damage, 0u);
            ASSERT_GT(amount, 0);
            EXPECT_NEAR(amount, static_cast<float>(damage) * threat->pctMod, 0.5f);
            EXPECT_EQ(ledger.GetLastVictim(), tank);
            EXPECT_TRUE(enemy->IsInCombatWith(tank));
            RecordProperty("native_warder_throw_hit", 1);
        }
        else
        {
            EXPECT_TRUE(launch.Roll == SPELL_MISS_MISS || launch.Roll == SPELL_MISS_DODGE ||
                        launch.Roll == SPELL_MISS_PARRY || launch.Roll == SPELL_MISS_BLOCK ||
                        launch.Roll == SPELL_MISS_RESIST || launch.Roll == SPELL_MISS_DEFLECT)
                << static_cast<unsigned>(launch.Roll);
            EXPECT_EQ(damage, 0u);
            RecordProperty("native_warder_throw_hit", 0);
        }
        EXPECT_EQ(NativeEncounterCastHook::WarderLaunches.size(), 1u);
        EXPECT_FALSE(ObservePveWarderThrow(*tank, *enemy).Available);
        EXPECT_FALSE(ObservePveWarderStep(*tank, *enemy).has_value() && enemy->IsInCombat());
        if (raid)
        {
            for (std::size_t i = 1; i < _supportPlayers.size(); ++i)
                EXPECT_FLOAT_EQ(ledger.GetThreat(_supportPlayers[i]), 0.0f);
            if (enemy->IsInCombat())
                EXPECT_FALSE(ObservePveWarderExposure(*tank, *enemy, _supportPlayers, 2000));
        }
        EXPECT_FALSE(_instance->GetCreature(0));
        EXPECT_EQ(_instance->GetBossState(0), TO_BE_DECIDED);
    }

    void CheckOnyxiaEntry(std::uint8_t difficulty)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_ONYXIA_TRIAL"))
            GTEST_SKIP() << "Requires the isolated Onyxia template and exterior database fixture";
        EnableSupport();
        ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_INSTANCE_IGNORE_RAID)).WillByDefault(Return(false));
        auto cursor = difficulty;
        auto request = NextPveRaidFormationRequest(249, 1, cursor);
        ASSERT_TRUE(request);
        ASSERT_TRUE(request->Raid);
        ASSERT_EQ(request->Difficulty, difficulty);
        auto count = difficulty ? 25u : 10u;
        ASSERT_EQ(request->Roles.size(), count);
        auto const* mode = GetMapDifficultyData(249, static_cast<Difficulty>(difficulty));
        ASSERT_TRUE(mode);
        ASSERT_EQ(mode->maxPlayers, count);
        auto const* entry = sObjectMgr->GetAreaTrigger(2848);
        auto const* exit = sObjectMgr->GetAreaTriggerTeleport(2848);
        ASSERT_TRUE(entry && exit);
        ASSERT_EQ(entry->map, 1u);
        ASSERT_EQ(exit->target_mapId, 249u);
        ASSERT_TRUE(ScriptRegistry<InstanceMapScript>::GetScriptById(sObjectMgr->GetScriptId("instance_onyxias_lair")));
        static bool initialized = false;
        if (!initialized)
        {
            sGroupMgr->InitGroupIds();
            initialized = true;
        }
        auto const* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        ASSERT_EQ(std::string_view(assets), "/pve-client-data");
        struct WorkingDirectory
        {
            std::filesystem::path Previous = std::filesystem::current_path();
            ~WorkingDirectory() { std::filesystem::current_path(Previous); }
        } directory;
        std::filesystem::current_path(assets);
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        // Same isolated native map/session fixture pattern as PveNativeLfgDatabaseTest.
        // The real MapMgr allocates the instance, its save and each temporary player bind.
        bool borrowedMap = false;
        sMapMgr->DoForAllMaps([&](Map*) { borrowedMap = true; });
        ASSERT_FALSE(borrowedMap);
        ASSERT_FALSE(sMapMgr->FindBaseMap(249));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_MAX_INSTANCES_PER_HOUR)).WillByDefault(Return(5));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(Return(2));
        auto nativeMode = static_cast<Difficulty>(difficulty);
        ASSERT_GT(mode->resetTime, 0u);
        auto previousReset = sInstanceSaveMgr->GetResetTimeFor(249, nativeMode);
        auto previousExtended = sInstanceSaveMgr->GetExtendedResetTimeFor(249, nativeMode);
        // Calendar input only. Same initialization as LoadResetTimes for an empty fixture
        // with a one-times reset rate and midnight reset hour. No synthetic instance or binding.
        auto today = GameTime::GetGameTime().count() / DAY * DAY;
        auto reset = today + mode->resetTime;
        sInstanceSaveMgr->SetResetTimeFor(249, nativeMode, reset);
        sInstanceSaveMgr->SetExtendedResetTimeFor(249, nativeMode, reset + mode->resetTime);
        static bool idsInitialized = false;
        if (!idsInitialized)
        {
            sMapMgr->InitInstanceIds();
            idsInitialized = true;
        }
        std::vector<TestPlayer*> supplied;
        auto exterior = std::make_unique<NativeSupportWorldMap>(1, 0, REGULAR_DIFFICULTY, nullptr);
        Group* group = nullptr;
        struct Cleanup
        {
            std::function<void()> Release;
            ~Cleanup() { Release(); }
        } cleanup{[&]
                  {
                      if (group)
                          group->Disband(true);
                      GroupSupportMgr::Instance().DestroyMap(exterior.get());
                      GroupRosterStore::Instance().Clear();
                      PveReadinessStore::Instance().Clear();
                      _supportAis.clear();
                      for (auto* player : supplied)
                      {
                          auto* current = player->FindMap();
                          if (current && player->IsInWorld() && player->IsInGrid())
                              current->RemovePlayerFromMap(player, false);
                          else if (player->IsInWorld())
                              player->RemoveFromWorld();
                          if (current && current != GetTestMap())
                          {
                              player->ResetMap();
                              player->SetMap(GetTestMap());
                          }
                          player->SetSocialForTest(nullptr);
                          sSocialMgr->RemovePlayerSocial(player->GetGUID());
                      }
                      _supportPlayers.clear();
                      // The two native tests run in a private process with no borrowed active maps.
                      // Release map refs before unbinding only the disposable fixture characters.
                      sMapMgr->UnloadAll();
                      for (auto* player : supplied)
                      {
                          auto guid = player->GetGUID();
                          if (sInstanceSaveMgr->PlayerGetBoundInstance(guid, 249, nativeMode))
                              sInstanceSaveMgr->PlayerUnbindInstance(guid, 249, nativeMode, true);
                          EXPECT_TRUE(NativeSupportBindingStorage::EraseEmpty(guid));
                      }
                      sInstanceSaveMgr->SetResetTimeFor(249, nativeMode, previousReset);
                      sInstanceSaveMgr->SetExtendedResetTimeFor(249, nativeMode, previousExtended);
                  }};
        PveAuthoritySource runAuthority, policy;
        auto run = runAuthority.Capture();
        PveRunProposal proposal;
        proposal.Policy = policy.Capture();
        proposal.ProfileId = request->ProfileId;
        proposal.Raid = true;
        proposal.Roles = request->Roles;
        auto& reservation = proposal.Reservation;
        reservation.Run.Profile = request->Profile;
        reservation.Run.ProfileVersion = request->ProfileVersion;
        reservation.Run.Map = request->Map;
        reservation.Run.Difficulty = difficulty;
        auto& owner = reservation.Run.Control;
        owner.Realm = 42;
        owner.Run.Bytes.back() = 71 + difficulty;
        owner.Boot.Bytes.back() = 99;
        owner.AuthorityEpoch = owner.ParticipantRevision = 1;

        // Fixture input is an exterior scene at the actual trigger, not a path or a completed worldport.
        for (auto const& role : request->Roles)
        {
            auto* player =
                CreateTestPlayer(974000 + difficulty * 100 + role.Slot, "OnyTrial" + std::to_string(role.Slot));
            ASSERT_FALSE(NativeSupportBindingStorage::Contains(player->GetGUID()));
            sInstanceSaveMgr->PlayerCreateBoundInstancesMaps(player->GetGUID());
            supplied.push_back(player);
            player->SetSocialForTest(sSocialMgr->LoadFromDB(nullptr, player->GetGUID()));
            ASSERT_TRUE(player->GetSocial());
            player->SetRaceForTest(RACE_HUMAN);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
            player->SetFactionForRace(RACE_HUMAN);
            player->SetObjectScale(1.0f);
            player->SetSpecsCount(1);
            player->SetActiveSpec(0);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(exterior.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                 role.AssignedRole == Role::Tank     ? CLASS_WARRIOR
                                 : role.AssignedRole == Role::Healer ? CLASS_PRIEST
                                                                     : CLASS_MAGE);
            player->SetLevel(80);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetMaxHealth(10000);
            player->SetFullHealth();
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetObjectScale(1.0f);
            ASSERT_GT(player->GetCollisionHeight(), 0.0f);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->Relocate(entry->x, entry->y, entry->z, 0.0f);
            player->SetRaidDifficulty(static_cast<Difficulty>(difficulty));
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            exterior->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(exterior.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
            ASSERT_TRUE(player->IsInAreaTriggerRadius(entry));
            EXPECT_FALSE(ObservePveRaidPortalAtActor(*player, 2848, 249, difficulty));
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            if (_supportAis.size() == 1)
            {
                // Exercise both engines in the exterior fixture. No encounter may fire on this map.
                auto verify = [&](uint32 map, std::string const& selected)
                {
                    ai->ApplyInstanceStrategies(map);
                    for (auto state : {BOT_STATE_COMBAT, BOT_STATE_NON_COMBAT})
                        for (auto name : {"wotlk-tocr", "wotlk-toc", "wotlk-hor"})
                            EXPECT_EQ(ai->HasStrategy(name, state), selected == name) << map << " " << name;
                };
                struct RestoreInstanceConfig
                {
                    bool Previous = sPlayerbotAIConfig.ApplyInstanceStrategies;
                    ~RestoreInstanceConfig() { sPlayerbotAIConfig.ApplyInstanceStrategies = Previous; }
                } restoreConfig;
                sPlayerbotAIConfig.ApplyInstanceStrategies = false;
                verify(649, "");
                sPlayerbotAIConfig.ApplyInstanceStrategies = true;
                verify(649, "wotlk-tocr");
                auto* context = ai->GetAiObjectContext();
                for (auto name : {"tocr assist jaraxxus",    "tocr attack twin",        "tocr change essence",
                                  "tocr control champion",   "tocr deny champion heal", "tocr dodge icehowl",
                                  "tocr drop sphere",        "tocr escape flame",       "tocr fight burrowers",
                                  "tocr focus champion",     "tocr guide spike",        "tocr heal cold",
                                  "tocr interrupt fireball", "tocr interrupt pact",     "tocr rescue carrier",
                                  "tocr stop adds",          "tocr stop shadow strike", "tocr swap gormok",
                                  "tocr worm positioning",   "tocr worm target"})
                    ASSERT_TRUE(context->GetAction(name)) << name;
                EXPECT_FALSE(context->GetAction("tocr rescue carrier")->isUseful());
                for (auto name : {"tocr anub formation",
                                  "tocr champion heal",
                                  "tocr champion pressure",
                                  "tocr champion target",
                                  "tocr charge",
                                  "tocr demon adds",
                                  "tocr fel fireball",
                                  "tocr frost supply",
                                  "tocr impale",
                                  "tocr legion flame",
                                  "tocr nether power or flesh",
                                  "tocr penetrating cold",
                                  "tocr shadow strike",
                                  "tocr snobold",
                                  "tocr spike pursuit",
                                  "tocr twin essence",
                                  "tocr twin focus",
                                  "tocr twin pact",
                                  "tocr worm hazard",
                                  "tocr worms"})
                {
                    ASSERT_TRUE(context->GetTrigger(name)) << name;
                    EXPECT_FALSE(context->GetTrigger(name)->IsActive()) << name;
                }
                verify(650, "wotlk-toc");
                verify(668, "wotlk-hor");
                for (auto name : {"hor wave heal", "hor wave interrupt", "hor wave focus", "hor marwyn well",
                                  "hor boss cleanse", "hor falric shield", "hor escort regroup"})
                {
                    ASSERT_TRUE(context->GetAction(name));
                    ASSERT_TRUE(context->GetTrigger(name));
                    EXPECT_FALSE(context->GetTrigger(name)->IsActive());
                }
                verify(player->GetMapId(), "");
            }
            SupportExecutionPolicy::Refresh(*ai);
            auto actor = CapturePveActor(player, ai);
            ASSERT_TRUE(actor.IsValid());
            auto snapshot = CapturePveReadiness(*player, ai, {actor, {249, 1, {}, {}}, 1, 1, MonotonicNow()});
            ASSERT_TRUE(snapshot.ControlAuthority && snapshot.ControlAuthority->load());
            PveLeaseParticipant member;
            member.Guid = actor.Guid;
            member.SessionEpoch = actor.SessionEpoch;
            member.AiEpoch = actor.AiEpoch;
            member.ControlEpoch = snapshot.AiControlEpoch;
            member.Role = role.AssignedRole == Role::Tank     ? PveMemberRole::Tank
                          : role.AssignedRole == Role::Healer ? PveMemberRole::Healer
                                                              : PveMemberRole::Damage;
            ASSERT_TRUE(role.Subgroup);
            member.Subgroup = *role.Subgroup;
            reservation.Participants.push_back(member);
            proposal.Actors.push_back(std::move(snapshot));
        }
        auto members = BindingMembers();
        proposal.LeaderGuid = members.front();
        auto baseline = CapturePveNativeBindings(249, difficulty, proposal.LeaderGuid, members);
        ASSERT_TRUE(baseline);
        ASSERT_FALSE(baseline->DestinationInstance);
        proposal.FormationBindings.push_back(*baseline);
        auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
        ASSERT_TRUE(fingerprint);
        reservation.Event.Detail = *fingerprint;
        ASSERT_TRUE(ValidPveFormationBaseline(proposal));
        proposal.GroupOperations = PlanPveGroupAssembly(proposal);
        // Only the isolated player pool is supplied. Native group, binding, session, AI and owner checks stay active.
        PveNativeRunBridge bridge(
            [&](Player* player)
            { return std::find(_supportPlayers.begin(), _supportPlayers.end(), player) != _supportPlayers.end(); });
        auto permit = bridge.ValidateFormationOwner(proposal, 0, run, MonotonicNow());
        ASSERT_TRUE(permit && permit->IsValid());
        PveGroupOperation create;
        create.Actor = proposal.LeaderGuid;
        create.Id.Bytes.back() = 1;
        auto result = bridge.ApplyGroupOperationDetailed(proposal, create, 0);
        ASSERT_EQ(result.Outcome, PveGroupNativeOutcome::Applied);
        auto raw = result.Group;
        group = sGroupMgr->GetGroupByGUID(ObjectGuid(raw).GetCounter());
        ASSERT_TRUE(group);
        ASSERT_TRUE(bridge.ObserveGroupOperation(proposal, create, raw));
        std::uint8_t operationId = 2;
        for (auto& operation : proposal.GroupOperations)
        {
            operation.Id.Bytes.back() = operationId++;
            auto permission = bridge.ValidateFormationOwner(proposal, raw, run, MonotonicNow());
            ASSERT_TRUE(permission && permission->IsValid());
            auto applied = bridge.ApplyGroupOperationDetailed(proposal, operation, raw);
            ASSERT_EQ(applied.Outcome, PveGroupNativeOutcome::Applied);
            ASSERT_EQ(applied.Group, raw);
            ASSERT_TRUE(bridge.ObserveGroupOperation(proposal, operation, raw));
            std::array<unsigned, 8> membersPerGroup{};
            for (auto const& slot : group->GetMemberSlots())
            {
                ASSERT_LT(slot.group, membersPerGroup.size());
                ASSERT_LE(++membersPerGroup[slot.group], 5u);
            }
        }
        ASSERT_TRUE(group->isRaidGroup());
        ASSERT_EQ(group->GetRaidDifficulty(), difficulty);
        ASSERT_EQ(group->GetMemberSlots().size(), count);
        std::array<unsigned, 5> subgroups{};
        unsigned tanks = 0, healers = 0, damage = 0, mainTanks = 0;
        for (auto const& slot : group->GetMemberSlots())
        {
            ASSERT_LT(slot.group, count / 5);
            ++subgroups[slot.group];
            tanks += slot.roles == lfg::PLAYER_ROLE_TANK;
            healers += slot.roles == lfg::PLAYER_ROLE_HEALER;
            damage += slot.roles == lfg::PLAYER_ROLE_DAMAGE;
            if (slot.flags & MEMBER_FLAG_MAINTANK)
            {
                ++mainTanks;
                EXPECT_EQ(slot.guid.GetRawValue(), proposal.LeaderGuid);
            }
        }
        EXPECT_EQ(tanks, 2u);
        EXPECT_EQ(healers, difficulty ? 6u : 3u);
        EXPECT_EQ(damage, difficulty ? 17u : 5u);
        EXPECT_EQ(mainTanks, 1u);
        for (unsigned index = 0; index < count / 5; ++index)
            EXPECT_EQ(subgroups[index], 5u);
        for (auto const& operation : proposal.GroupOperations)
            ASSERT_TRUE(bridge.ObserveGroupOperation(proposal, operation, raw));
        ASSERT_TRUE(MatchesPveNativeBindings(*baseline));
        auto finalOwner = bridge.ValidateFormationOwner(proposal, raw, run, MonotonicNow());
        ASSERT_TRUE(finalOwner && finalOwner->IsValid());
        auto entrance = ObservePveRaidPortalAtActor(*_supportPlayers.front(), 2848, 249, difficulty);
        ASSERT_TRUE(entrance);
        EXPECT_EQ(entrance->Map, 1u);
        EXPECT_FLOAT_EQ(entrance->Exit[0], exit->target_X);
        {
            // Independent, unaffiliated geometry probe. Original exterior scene points from paired
            // creature.sql spawns 31464,31532,31610,31466,31465,30491. No raid member is repositioned.
            auto* probe = CreateTestPlayer(974090 + 100 * difficulty, "OnySurvey");
            probe->RemoveFromWorld();
            probe->ResetMap();
            probe->SetMap(exterior.get());
            Cleanup releaseProbe{[&]
                                 {
                                     if (probe->IsInGrid())
                                         probe->RemoveFromGrid();
                                     if (probe->IsInWorld())
                                         probe->RemoveFromWorld();
                                     probe->GetMapRef().unlink();
                                     probe->ResetMap();
                                     probe->SetMap(GetTestMap());
                                 }};
            probe->SetLevel(80);
            probe->SetMaxHealth(10000);
            probe->SetFullHealth();
            probe->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            probe->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            probe->SetObjectScale(1.0f);
            ASSERT_GT(probe->GetCollisionHeight(), 0.0f);
            probe->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            std::array<std::array<float, 3>, 6> starts{{{-4674.56f, -3748.92f, 48.0541f},
                                                        {-4781.92f, -3652.35f, 47.7042f},
                                                        {-4682.76f, -3683.4f, 46.3789f},
                                                        {-4714.32f, -3646.9f, 46.702f},
                                                        {-4653.64f, -3718.34f, 44.729f},
                                                        {-4711.8f, -3639.68f, 47.7498f}}};
            std::optional<PveGroundPathObservation> route;
            float remaining = 0;
            std::ostringstream details;
            for (auto const& start : starts)
            {
                auto floor = exterior->GetHeight(1, start[0], start[1], start[2] + 1, true, 3);
                details << " start=" << start[0] << " floor=" << floor;
                if (!std::isfinite(floor) || floor <= INVALID_HEIGHT || std::abs(floor - start[2]) > 1.5f)
                    continue;
                if (probe->IsInGrid())
                    probe->RemoveFromGrid();
                probe->Relocate(start[0], start[1], floor, 0.0f);
                exterior->InsertFixtureObject<Player>(*probe);
                if (!probe->IsInWorld())
                {
                    probe->AddToWorld();
                    probe->GetMapRef().link(exterior.get(), probe);
                    probe->GetMotionMaster()->Initialize();
                }
                ASSERT_GT(probe->GetExactDist(entry->x, entry->y, entry->z), 80.0f);
                auto before = probe->GetPosition();
                PveGroundPathDiagnostic check;
                route = ObservePveRaidPortalStep(*probe, *entrance, remaining, &check);
                details << " reason=" << check.Reason << " type=" << check.PathType << " count=" << check.PointCount
                        << " height=" << check.ObservedHeight;
                EXPECT_FLOAT_EQ(probe->GetPositionX(), before.GetPositionX());
                EXPECT_FLOAT_EQ(probe->GetPositionY(), before.GetPositionY());
                EXPECT_FLOAT_EQ(probe->GetPositionZ(), before.GetPositionZ());
                if (route)
                    break;
            }
            EXPECT_TRUE(route) << details.str();
            if (route)
            {
                EXPECT_GT(remaining, 80.0f);
                EXPECT_LE(remaining, PveRaidCorridorLimit);
                EXPECT_GE(route->Length, 1.0f);
                EXPECT_LE(route->Length, 6.0f);
                EXPECT_EQ(route->Actor, probe->GetGUID().GetRawValue());
                EXPECT_EQ(route->Map, 1u);
                EXPECT_FALSE(probe->IsBeingTeleported());
                auto wrong = *entrance;
                wrong.Map = 571;
                EXPECT_FALSE(ObservePveRaidPortalStep(*probe, wrong, remaining));
                EXPECT_EQ(remaining, 0.0f);
            }
        }
        {
            // Independent interior fixture. No raid member enters, moves, receives a binding or owns this map.
            // Paired areatrigger_teleport 2848, creature 12550 and Kalimdor/OnyxiasLair/onyxias_lair.h.
            auto base = std::make_unique<Map>(249, 0, REGULAR_DIFFICULTY, nullptr);
            auto interior =
                std::make_unique<NativeSupportInstanceMap>(249, 974291 + difficulty, difficulty, base.get());
            interior->CreateInstanceScript(false, {}, 0);
            auto* script = interior->GetInstanceScript();
            ASSERT_TRUE(script);
            ASSERT_EQ(interior->GetScriptName(), "instance_onyxias_lair");
            ASSERT_TRUE(interior->IsRaid());
            ASSERT_EQ(interior->GetDifficulty(), difficulty);
            // DATA_ONYXIA is selector 0 for both APIs. The isolated grid has no boss spawn or AI Reset.
            // Never manufacture NOT_STARTED or treat this empty geometry fixture as a live route grant.
            constexpr std::uint32_t onyxia = 0;
            EXPECT_EQ(script->GetBossState(onyxia), TO_BE_DECIDED);
            EXPECT_FALSE(script->GetCreature(onyxia));

            auto* scout = CreateTestPlayer(974091 + 100 * difficulty, "OnyInterior");
            scout->RemoveFromWorld();
            scout->ResetMap();
            scout->SetMap(interior.get());
            Cleanup releaseScout{[&]
                                 {
                                     if (scout->IsInGrid())
                                         scout->RemoveFromGrid();
                                     if (scout->IsInWorld())
                                         scout->RemoveFromWorld();
                                     scout->GetMapRef().unlink();
                                     scout->ResetMap();
                                     scout->SetMap(GetTestMap());
                                 }};
            scout->SetLevel(80);
            scout->SetMaxHealth(10000);
            scout->SetFullHealth();
            scout->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            scout->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            scout->SetObjectScale(1.0f);
            ASSERT_GT(scout->GetCollisionHeight(), 0.0f);
            scout->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            scout->SetRaidDifficulty(static_cast<Difficulty>(difficulty));
            auto const& landing = entrance->Exit;
            std::array start{landing[0], landing[1], landing[2]};
            ASSERT_TRUE(WithinOnyxiaRoute(start));
            scout->Relocate(start[0], start[1], start[2], landing[3]);
            interior->InsertFixtureObject<Player>(*scout);
            scout->AddToWorld();
            scout->GetMapRef().link(interior.get(), scout);
            scout->GetMotionMaster()->Initialize();
            ASSERT_FALSE(scout->GetGroup());
            ASSERT_EQ(interior->GetPlayers().getSize(), 1u);
            auto const& warder = OnyxiaRoute.front();
            ASSERT_EQ(warder.Spawn, 12550u);
            ASSERT_EQ(warder.Entry, 12129u);
            ASSERT_TRUE(WithinOnyxiaRoute(warder.Home));
            for (auto const& point : {start, warder.Home})
            {
                auto floor = interior->GetHeight(scout->GetPhaseMask(), point[0], point[1], point[2] + 1, true, 3);
                ASSERT_TRUE(std::isfinite(floor));
                ASSERT_GT(floor, INVALID_HEIGHT);
                ASSERT_NEAR(floor, point[2], 1.5f);
            }
            // A complete native corridor may span >80 yards. Only a short independently checked step is executable.
            ASSERT_GT(scout->GetExactDist(warder.Home[0], warder.Home[1], warder.Home[2]), 80.0f);
            PveGroundPathDiagnostic diagnostic;
            EXPECT_FALSE(ObservePveGroundPath(*scout, warder.Home, &diagnostic));
            EXPECT_EQ(diagnostic.Reason, "ground-direct-distance");
            auto step = ObservePveLivingRouteStep(*scout, warder.Home, &diagnostic);
            ASSERT_TRUE(step) << diagnostic.Reason << " type=" << diagnostic.PathType
                              << " points=" << diagnostic.PointCount << " length=" << diagnostic.Length
                              << " floor=" << diagnostic.ObservedHeight << " startZ=" << diagnostic.NativeStart[2];
            EXPECT_EQ(step->Actor, scout->GetGUID().GetRawValue());
            EXPECT_EQ(step->Map, 249u);
            EXPECT_EQ(step->Instance, interior->GetInstanceId());
            EXPECT_EQ(step->Phase, scout->GetPhaseMask());
            EXPECT_EQ(step->Start, start);
            EXPECT_GE(step->Length, 1.0f);
            EXPECT_LE(step->Length, 6.0f);
            EXPECT_TRUE(WithinOnyxiaRoute(step->Destination));
            ASSERT_GE(step->Points.size(), 2u);
            EXPECT_TRUE(std::all_of(step->Points.begin(), step->Points.end(), WithinOnyxiaRoute));
            auto recheck = ObservePveGroundPath(*scout, step->Destination, &diagnostic);
            ASSERT_TRUE(recheck) << diagnostic.Reason;
            EXPECT_EQ(recheck->Destination, step->Destination);
            EXPECT_EQ(recheck->Start, start);
            EXPECT_FALSE(ObservePveLivingRouteStep(*scout, {start[0], start[1], start[2] + 100.0f}));
            EXPECT_EQ((std::array{scout->GetPositionX(), scout->GetPositionY(), scout->GetPositionZ()}), start);
            EXPECT_TRUE(scout->IsStopped());
            EXPECT_FALSE(scout->IsBeingTeleported());
            // Sample the floor from successive verified endpoints on the empty fixture only.
            // No threat, engagement or movement grant can be inferred from this survey.
            unsigned segments = 0;
            for (auto const& target : OnyxiaRoute)
            {
                auto const& end = target.Home;
                unsigned leg = 0;
                while (scout->GetExactDist(end[0], end[1], end[2]) > 2.0f)
                {
                    ASSERT_LT(leg++, 160u) << target.Spawn;
                    PveGroundPathDiagnostic check;
                    auto path = ObservePveLivingRouteStep(*scout, end, &check);
                    ASSERT_TRUE(path) << "spawn=" << target.Spawn << " leg=" << leg << " " << check.Reason
                                      << " xyz=" << scout->GetPositionX() << "/" << scout->GetPositionY() << "/"
                                      << scout->GetPositionZ() << " type=" << check.PathType
                                      << " length=" << check.Length << " height=" << check.ObservedHeight
                                      << " origin=" << check.NativeStart[0] << "/" << check.NativeStart[1] << "/"
                                      << check.NativeStart[2];
                    ASSERT_TRUE(std::all_of(path->Points.begin(), path->Points.end(), WithinOnyxiaRoute));
                    ASSERT_GE(path->Length, 1.0f);
                    ASSERT_LE(path->Length, 6.0f);
                    auto const& to = path->Destination;
                    auto repeat = ObservePveGroundPath(*scout, to, &check);
                    ASSERT_TRUE(repeat) << check.Reason;
                    ASSERT_EQ(repeat->Points, path->Points);
                    ASSERT_TRUE(scout->IsStopped());
                    scout->RemoveFromGrid();
                    auto const& landed = path->Points.back();
                    scout->Relocate(landed[0], landed[1], landed[2], 0.0f);
                    interior->InsertFixtureObject<Player>(*scout);
                    ++segments;
                }
                EXPECT_GT(leg, 0u);
            }
            RecordProperty("native_onyxia_survey_segments", static_cast<int>(segments));
            EXPECT_TRUE(MatchesPveNativeBindings(*baseline));
        }
        for (auto* player : _supportPlayers)
        {
            EXPECT_EQ(ObservePveRaidPortalAtActor(*player, 2848, 249, difficulty), entrance);
            EXPECT_FALSE(ObservePveRaidPortalAtActor(*player, 1064, 249, difficulty));
            EXPECT_FALSE(ObservePveRaidPortalAtActor(*player, 2848, 249, 1 - difficulty));
        }

        auto checked = CheckPveNativeAdmission(*baseline, raw);
        ASSERT_EQ(checked.State, Readiness::Ready);
        ASSERT_EQ(checked.Members.size(), count);
        EXPECT_EQ(NativeAdmissionHook::Calls, count);
        for (auto const& member : checked.Members)
        {
            EXPECT_EQ(member.NativeReason, Map::CAN_ENTER);
            EXPECT_EQ(member.DestinationInstance, 0u);
        }
        NativeAdmissionHook::Allowed = false;
        auto denied = CheckPveNativeAdmission(*baseline, raw);
        ASSERT_EQ(denied.State, Readiness::NotReady);
        ASSERT_EQ(denied.Members.size(), 1u);
        EXPECT_EQ(denied.Members.front().NativeReason, Map::CANNOT_ENTER_UNSPECIFIED_REASON);
        NativeAdmissionHook::Allowed = true;
        PveRaidTransit transit;
        transit.Owner = owner;
        transit.Portal = *entrance;
        transit.Group = raw;
        transit.Order = members;
        transit.Deadline = MonotonicNow() + 180000;
        ASSERT_TRUE(transit.Accepts(*baseline, *baseline));
        auto outside = bridge.ObserveRaidTransitRoster(proposal, transit);
        ASSERT_TRUE(outside && *outside == *baseline);
        auto missingRole = proposal;
        missingRole.GroupOperations.pop_back();
        EXPECT_FALSE(bridge.ObserveRaidTransitRoster(missingRole, transit));
        auto wrongRole = proposal;
        wrongRole.Reservation.Participants.back().Role = PveMemberRole::Tank;
        EXPECT_FALSE(bridge.ObserveRaidTransitRoster(wrongRole, transit));
        auto wrongTrigger = transit;
        wrongTrigger.Portal.Trigger = 1064;
        EXPECT_FALSE(bridge.ObserveRaidTransitRoster(proposal, wrongTrigger));
        // No committed travel intent. Native admission, roles and volume alone must never start a worldport.
        EXPECT_EQ(bridge.DispatchRaidPortal(proposal, transit, run, transit.Deadline), false);
        EXPECT_FALSE(bridge.ObserveRaidArrival(proposal, transit, run, MonotonicNow()));
        EXPECT_FALSE(transit.Dispatched);
        EXPECT_EQ(transit.Confirmed, 0u);
        auto* marker = _supportPlayers.front();
        auto* last = _supportPlayers.back();
        ASSERT_TRUE(EncounterHelpers::SetBotEncounterIcon(marker, group, 7, last->GetGUID()));
        EXPECT_EQ(group->GetTargetIcon(7), last->GetGUID());
        last->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(EncounterHelpers::SetBotEncounterIcon(marker, group, 7, ObjectGuid::Empty));
        EXPECT_FALSE(EncounterHelpers::SetBotEncounterIcon(marker, group, 7, marker->GetGUID()));
        EXPECT_EQ(group->GetTargetIcon(7), last->GetGUID());
        EXPECT_FALSE(ObservePveRaidPortalAtActor(*last, 2848, 249, difficulty));
        EXPECT_FALSE(bridge.ObserveRaidTransitRoster(proposal, transit));
        EXPECT_FALSE(bridge.ValidateFormationOwner(proposal, raw, run, MonotonicNow()));
        EXPECT_EQ(CheckPveNativeAdmission(*baseline, raw).State, Readiness::Unknown);
        last->GetSession()->SetSessionOrigin(SessionOrigin::Headless);

        // A local operation ID is not a committed intent. This profile is still declared.
        // Never relax the real controller gate to exercise the underlying session protocol.
        auto pending = transit;
        PveId operation;
        operation.Bytes.back() = 120;
        ASSERT_TRUE(pending.Arm(operation, MonotonicNow()));
        ASSERT_FALSE(IsPveProfileReady(249, 1, true, difficulty));
        ASSERT_FALSE(bridge.ValidateRaidTransit(proposal, pending, run, MonotonicNow()));
        ASSERT_EQ(bridge.DispatchRaidPortal(proposal, pending, run, pending.Deadline), false);
        ASSERT_FALSE(pending.Dispatched);
        ASSERT_EQ(pending.Confirmed, 0u);

        // Independent core protocol fixture. No autonomous intent or arrival is asserted.
        // Paired MiscHandler.cpp checks range, scripts and PlayerCannotEnter. Player.cpp
        // checks admission a second time before removing a far traveller from the old map.
        auto* leader = _supportPlayers.front();
        ASSERT_EQ(transit.Next(), proposal.LeaderGuid);
        ASSERT_EQ(leader->GetGUID().GetRawValue(), proposal.LeaderGuid);
        ASSERT_EQ(group->GetLeaderGUID(), leader->GetGUID());
        auto* session = leader->GetSession();
        ASSERT_TRUE(session && session->GetPlayer() == leader);
        ASSERT_EQ(session->GetSessionOrigin(), SessionOrigin::Headless);
        ASSERT_TRUE(session->GetRBACData());
        auto dispatchFixturePacket = [&]()
        {
            auto permit = bridge.ValidateFormationOwner(proposal, raw, run, MonotonicNow());
            ASSERT_TRUE(permit && permit->IsValid());
            ASSERT_TRUE(MatchesPveNativeBindings(*baseline));
            for (auto* player : _supportPlayers)
            {
                ASSERT_EQ(player->GetGroup(), group);
                ASSERT_TRUE(player->IsInGrid());
                ASSERT_EQ(ObservePveRaidPortalAtActor(*player, 2848, 249, difficulty), entrance);
            }
            WorldPacket packet(CMSG_AREATRIGGER, sizeof(std::uint32_t));
            packet << entrance->Trigger;
            ASSERT_TRUE(permit->IsValid());
            session->HandleAreaTriggerOpcode(packet);
        };
        // A rejection by the native map hook must leave every member physically outside.
        auto beforeDenied = NativeAdmissionHook::Calls;
        NativeAdmissionHook::Allowed = false;
        ASSERT_NO_FATAL_FAILURE(dispatchFixturePacket());
        NativeAdmissionHook::Allowed = true;
        ASSERT_EQ(NativeAdmissionHook::Calls, beforeDenied + 1);
        ASSERT_TRUE(leader->IsInWorld() && leader->IsInGrid());
        ASSERT_FALSE(leader->IsBeingTeleported());
        ASSERT_TRUE(MatchesPveNativeBindings(*baseline));

        auto rechecked = CheckPveNativeAdmission(*baseline, raw);
        ASSERT_EQ(rechecked.State, Readiness::Ready);
        ASSERT_EQ(rechecked.Members.size(), count);
        auto beforeAllowed = NativeAdmissionHook::Calls;
        ASSERT_NO_FATAL_FAILURE(dispatchFixturePacket());
        ASSERT_EQ(NativeAdmissionHook::Calls, beforeAllowed + 2);
        ASSERT_TRUE(leader->IsBeingTeleportedFar());
        EXPECT_FALSE(leader->IsInWorld());
        EXPECT_FALSE(leader->IsInGrid());
        auto const& target = leader->GetTeleportDest();
        EXPECT_EQ(target.GetMapId(), entrance->Destination);
        EXPECT_FLOAT_EQ(target.GetPositionX(), exit->target_X);
        EXPECT_FLOAT_EQ(target.GetPositionY(), exit->target_Y);
        EXPECT_FLOAT_EQ(target.GetPositionZ(), exit->target_Z);
        EXPECT_FLOAT_EQ(target.GetOrientation(), exit->target_Orientation);
        EXPECT_EQ(ObjectAccessor::FindConnectedPlayer(leader->GetGUID()), leader);
        EXPECT_EQ(leader->GetGroup(), group);
        EXPECT_EQ(group->GetMemberSlots().size(), count);
        EXPECT_EQ(group->GetRaidDifficulty(), difficulty);
        EXPECT_EQ(session->GetSessionEpoch(), proposal.Actors.front().Ticket.Actor.SessionEpoch);
        EXPECT_FALSE(ObservePveRaidPortalAtActor(*leader, 2848, 249, difficulty));
        EXPECT_FALSE(bridge.ObserveRaidArrival(proposal, pending, run, MonotonicNow()));
        EXPECT_FALSE(pending.Dispatched);
        EXPECT_EQ(pending.Confirmed, 0u);
        EXPECT_EQ(pending.Next(), proposal.LeaderGuid);
        EXPECT_EQ(pending.Instance, 0u);
        RecordProperty("onyxia_native_leader_transfer_pending", 1);
        RecordProperty("onyxia_autonomous_dispatch_proven", 0);

        // Independent, synchronous protocol trial only. UpdateSessions uses the real bot AI
        // worldport acknowledgement. No direct ACK handler, movement command or manual map placement.
        struct TrialHolder final : PlayerbotHolder
        {
            void OnBotLoginInternal(Player* const) override {}
        };
        auto observed = transit;
        auto binding = *baseline;
        auto observedProposal = proposal;
        std::uint32_t instance = 0;
        for (std::size_t i = 0; i < _supportPlayers.size(); ++i)
        {
            SCOPED_TRACE(i);
            auto* entrant = _supportPlayers[i];
            auto* ai = _supportAis[i].get();
            auto const& source = proposal.Actors[i];
            ASSERT_EQ(observed.Next(), entrant->GetGUID().GetRawValue());
            ASSERT_EQ(sPlayerbotsMgr.GetPlayerbotAI(entrant), ai);
            ASSERT_EQ(CapturePveActor(entrant, ai), source.Ticket.Actor);
            ASSERT_TRUE(source.ControlAuthority && source.ControlAuthority->load());
            ASSERT_TRUE(observed.Accepts(*baseline, binding));
            auto live = bridge.ValidateFormationOwner(observedProposal, raw, run, MonotonicNow());
            ASSERT_TRUE(live && live->IsValid());
            if (i)
            {
                ASSERT_EQ(ObservePveRaidPortalAtActor(*entrant, 2848, 249, difficulty), entrance);
                ASSERT_EQ(sInstanceSaveMgr->PlayerGetDestinationInstanceId(entrant, 249, nativeMode), instance);
                ASSERT_TRUE(MatchesPveNativeBindings(binding));
                WorldPacket packet(CMSG_AREATRIGGER, sizeof(std::uint32_t));
                packet << entrance->Trigger;
                ASSERT_TRUE(live->IsValid());
                entrant->GetSession()->HandleAreaTriggerOpcode(packet);
            }
            ASSERT_TRUE(entrant->IsBeingTeleportedFar());
            auto const& destination = entrant->GetTeleportDest();
            ASSERT_EQ(destination.GetMapId(), 249u);
            ASSERT_FLOAT_EQ(destination.GetPositionX(), exit->target_X);
            ASSERT_FLOAT_EQ(destination.GetPositionY(), exit->target_Y);
            ASSERT_FLOAT_EQ(destination.GetPositionZ(), exit->target_Z);
            ASSERT_TRUE(live->IsValid());
            // Compare the actual pending worldport with the production observation. This
            // copy describes the packet already seen and never enters a controller write path.
            ASSERT_FALSE(bridge.ObserveRaidTransitRoster(proposal, observed));
            auto crossing = observed;
            PveId packetId;
            packetId.Bytes.back() = static_cast<std::uint8_t>(i + 1);
            ASSERT_TRUE(crossing.Arm(packetId, MonotonicNow()));
            ASSERT_TRUE(crossing.Consume(MonotonicNow()));
            auto inFlight = bridge.ObserveRaidTransitRoster(proposal, crossing);
            ASSERT_TRUE(inFlight && *inFlight == binding);
            auto redirected = crossing;
            redirected.Portal.Exit[0] += 1.0f;
            EXPECT_FALSE(bridge.ObserveRaidTransitRoster(proposal, redirected));
            TrialHolder holder;
            holder.AdoptPlayerBot(entrant);
            holder.UpdateSessions();
            ASSERT_TRUE(entrant->IsInWorld() && entrant->IsInGrid());
            ASSERT_FALSE(entrant->IsBeingTeleported());
            ASSERT_EQ(entrant->GetMapId(), 249u);
            ASSERT_NE(entrant->GetInstanceId(), 0u);
            if (!i)
                instance = entrant->GetInstanceId();
            ASSERT_EQ(entrant->GetInstanceId(), instance);
            ASSERT_EQ(entrant->FindMap(), sMapMgr->FindMap(249, instance));
            ASSERT_EQ(entrant->GetMap()->GetDifficulty(), difficulty);
            ASSERT_EQ(entrant->GetMap()->GetPlayers().getSize(), i + 1);
            ASSERT_TRUE(entrant->GetMap()->ToInstanceMap()->GetInstanceScript());
            ASSERT_EQ(entrant->GetGroup(), group);
            ASSERT_EQ(entrant->GetGroup()->GetLeaderGUID(), leader->GetGUID());
            ASSERT_EQ(CapturePveActor(entrant, ai), source.Ticket.Actor);
            ASSERT_EQ(ai->GetSupportState().ControlEpoch(), source.AiControlEpoch);
            ASSERT_TRUE(source.ControlAuthority->load());
            EXPECT_FLOAT_EQ(entrant->GetPositionX(), exit->target_X);
            EXPECT_FLOAT_EQ(entrant->GetPositionY(), exit->target_Y);
            EXPECT_FLOAT_EQ(entrant->GetPositionZ(), exit->target_Z + entrant->GetHoverHeight());
            auto* bind = sInstanceSaveMgr->PlayerGetBoundInstance(entrant->GetGUID(), 249, nativeMode);
            ASSERT_TRUE(bind && bind->save && !bind->perm && !bind->extended);
            ASSERT_EQ(bind->save->GetInstanceId(), instance);
            ASSERT_EQ(bind->save->GetResetTime(), reset);

            // Only observations from the attached native actor may advance this local comparison.
            // No fabricated controller operation, dispatch state or committed ACK.
            auto attached = bridge.ObserveRaidTransitRoster(proposal, crossing);
            ASSERT_TRUE(attached && attached->DestinationInstance == instance);
            ASSERT_FALSE(bridge.ObserveRaidTransitRoster(proposal, observed));
            observed.Instance = instance;
            observed.Confirmed = i + 1;
            auto current = bridge.ObserveRaidTransitRoster(proposal, observed);
            ASSERT_TRUE(current && *current == *attached && observed.Accepts(*baseline, *current));
            auto wrongInstance = observed;
            ++wrongInstance.Instance;
            EXPECT_FALSE(bridge.ObserveRaidTransitRoster(proposal, wrongInstance));
            if (i + 1 < count)
            {
                auto ahead = observed;
                ++ahead.Confirmed;
                EXPECT_FALSE(bridge.ObserveRaidTransitRoster(proposal, ahead));
            }
            binding = *current;
            observedProposal.FormationBindings = {binding};
            auto key = PveNativeBindingFingerprint(observedProposal.FormationBindings);
            ASSERT_TRUE(key);
            observedProposal.Reservation.Event.Detail = *key;
            for (std::size_t j = 0; j < _supportPlayers.size(); ++j)
            {
                auto* member = _supportPlayers[j];
                ASSERT_EQ(member->GetGroup(), group);
                ASSERT_TRUE(member->IsInWorld() && !member->IsBeingTeleported());
                ASSERT_EQ(member->GetMapId(), j <= i ? 249u : 1u);
                ASSERT_EQ(member->GetInstanceId(), j <= i ? instance : 0u);
            }
        }
        ASSERT_FALSE(observed.Next());
        ASSERT_TRUE(MatchesPveNativeBindings(binding));
        ASSERT_FALSE(MatchesPveNativeBindings(*baseline));
        auto arrivedOwner = bridge.ValidateFormationOwner(observedProposal, raw, run, MonotonicNow());
        ASSERT_TRUE(arrivedOwner && arrivedOwner->IsValid());
        ASSERT_FALSE(bridge.ObserveRaidArrival(proposal, pending, run, MonotonicNow()));
        EXPECT_FALSE(pending.Dispatched);
        EXPECT_EQ(pending.Confirmed, 0u);
        RecordProperty("onyxia_native_transit_rosters", static_cast<int>(3 * observed.Confirmed + 1));
        RecordProperty("onyxia_native_session_arrivals", static_cast<int>(observed.Confirmed));
        RecordProperty("onyxia_native_session_instance", static_cast<int>(instance));
        RecordProperty("onyxia_durable_arrival_proven", 0);
        auto afterTransfers = NativeAdmissionHook::Calls;
        runAuthority.Revoke();
        EXPECT_FALSE(finalOwner->IsValid());
        EXPECT_FALSE(arrivedOwner->IsValid());
        EXPECT_FALSE(bridge.ValidateFormationOwner(observedProposal, raw, run, MonotonicNow()));
        EXPECT_EQ(bridge.DispatchRaidPortal(proposal, pending, run, pending.Deadline), false);
        EXPECT_EQ(NativeAdmissionHook::Calls, afterTransfers);
        EXPECT_TRUE(MatchesPveNativeBindings(binding));
    }

    void CheckNativeRaidRunMapRoster(std::size_t count, std::uint8_t difficulty, bool defense = false,
                                     bool healing = false)
    {
        EnableSupport();
        if (defense)
        {
            sObjectMgr->LoadCreatureModelInfo();
            sObjectMgr->LoadCreatureClassLevelStats();
            sObjectMgr->LoadCreatureTemplates();
        }
        auto mode = static_cast<Difficulty>(difficulty);
        _base = std::make_unique<Map>(631, 0, mode, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(631, 965000 + difficulty, mode, _base.get());
        auto healers = count == 10 ? 2u : 4u;
        for (std::size_t index = 0; index < count; ++index)
        {
            auto* player = CreateTestPlayer(965100 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                 index < 2             ? CLASS_WARRIOR
                                 : index < 2 + healers ? CLASS_PRIEST
                                                       : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetMaxHealth(10000);
            player->SetFullHealth();
            if (healing && index < 2)
                player->SetHealth(index == 0 ? 8000 : 9000);
            if (healing && index >= 2 && index < 2 + healers)
            {
                auto const* info = sSpellMgr->GetSpellInfo(2060);
                ASSERT_TRUE(info && info->GetNextRankSpell());
                while (info->GetNextRankSpell())
                    info = info->GetNextRankSpell();
                player->addSpell(2060, SPEC_MASK_ALL, true);
                player->addSpell(info->Id, SPEC_MASK_ALL, true);
                ASSERT_TRUE(player->HasActiveSpell(info->Id));
                player->ApplySpellPowerBonus(1111, true);
            }
            player->setPowerType(index < 2 ? POWER_RAGE : POWER_MANA);
            player->SetMaxPower(POWER_MANA, index < 2 ? 0 : 10000);
            player->SetPower(POWER_MANA, index < 2 ? 0 : 10000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->Relocate(100.0f + index % 5, 100.0f + index / 5, 45.0f);
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        _supportGroup->SetFixtureRaid(true);
        _supportGroup->SetFixtureRaidSubgroups();
        for (std::size_t index = 0; index < count; ++index)
        {
            auto* player = _supportPlayers[index];
            player->SetGroup(_supportGroup.get(), static_cast<std::uint8_t>(index / 5));
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            ai->ClearStrategies(BOT_STATE_COMBAT);
            ai->ChangeStrategy(index < 2             ? "+tank assist"
                               : index < 2 + healers ? "+disc"
                                                     : "+arcane",
                               BOT_STATE_COMBAT);
            SupportExecutionPolicy::Refresh(*ai);
        }
        PveControlFence owner;
        owner.Realm = 42;
        owner.Run.Bytes.back() = static_cast<std::uint8_t>(81 + difficulty);
        owner.Boot.Bytes.back() = 99;
        owner.ParticipantRevision = owner.AuthorityEpoch = 1;
        struct Release
        {
            PveControlFence Owner;
            ~Release()
            {
                PveRunMapStore::Instance().Remove(Owner);
                SharedPveActorClaims()->Release(Owner);
                PveReadinessStore::Instance().Clear();
            }
        } release{owner};
        PveStagedRunFrame frame;
        frame.Control = owner;
        frame.DatabaseRevision = 45;  // Supplied frame boundary, not a native raid-admission/DB commit claim.
        frame.Group = _supportGroup->GetGUID().GetRawValue();
        frame.ProfileId = 631;
        frame.ProfileVersion = 1;
        frame.Instance = _map->GetInstanceId();
        frame.Difficulty = difficulty;
        frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
        std::vector<std::uint64_t> guids;
        std::vector<PveClaimedControl> controls;
        for (std::size_t index = 0; index < count; ++index)
        {
            auto& ai = *_supportAis[index];
            auto* player = ai.GetBot();
            auto actor = CapturePveActor(player, &ai);
            auto& state = ai.GetSupportState();
            guids.push_back(actor.Guid);
            controls.push_back(
                {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
            PveReadinessTicket ticket{actor, {631, 1, {}, {}}, 1, 1, MonotonicNow()};
            auto snapshot = CapturePveReadiness(*player, &ai, ticket);
            frame.Members.push_back({index < 2             ? Role::Tank
                                     : index < 2 + healers ? Role::Healer
                                                           : Role::Damage,
                                     std::move(snapshot)});
        }
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, guids, controls));
        frame.PublishedAt = MonotonicNow();
        frame.LeaseDeadline = frame.PublishedAt + 35000;
        auto& store = PveRunMapStore::Instance();
        ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
        auto published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
        ASSERT_TRUE(published);
        frame = *published;
        auto observed = ObservePveRunMapReadiness(*_map, frame, MonotonicNow());
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Members.size(), count);
        if (healing)
        {
            ASSERT_TRUE(observed->HealingTargets);
            EXPECT_EQ(observed->HealingTargets->size(), healers * 2u);
            EXPECT_TRUE(IsPveHealingTargetsReportCurrent(*observed, frame, MonotonicNow()));
            for (auto const& fact : *observed->HealingTargets)
            {
                EXPECT_EQ(fact.CanonicalRoot, 2060u);
                auto caster = std::find_if(_supportPlayers.begin(), _supportPlayers.end(), [&](auto* p)
                                           { return p->GetGUID().GetRawValue() == fact.Source.Caster.Guid; });
                auto target = std::find_if(_supportPlayers.begin(), _supportPlayers.end(), [&](auto* p)
                                           { return p->GetGUID().GetRawValue() == fact.Source.Recipient.Guid; });
                ASSERT_NE(caster, _supportPlayers.end());
                ASSERT_NE(target, _supportPlayers.end());
                EXPECT_EQ(fact.RecipientHealth, (*target)->GetHealth());
                EXPECT_EQ(fact.CasterHealth, (*caster)->GetHealth());
                auto const* info = sSpellMgr->GetSpellInfo(fact.Source.LearnedSpell);
                ASSERT_TRUE(info);
                auto reference = ObserveSupportDirectHealStage(**caster, **target, *info, fact.Source.Effect);
                ASSERT_TRUE(reference);
                EXPECT_EQ(fact.Done.Minimum, reference->Minimum);
                EXPECT_EQ(fact.Done.Maximum, reference->Maximum);
            }
            RecordProperty("native_healing_target_raid_members", static_cast<unsigned>(count));
            RecordProperty("native_healing_target_raid_pair_facts", static_cast<unsigned>(healers * 2u));
            RecordProperty("native_healing_target_raid_capacity_granted", 0);
        }

        EXPECT_NE(observed->State, Readiness::Ready);  // Supplied health/roles do not make real gear/capacity Ready.
        ASSERT_TRUE(store.PublishReadiness(*observed, MonotonicNow()));
        EXPECT_TRUE(store.ReadReadiness(owner, MonotonicNow()));
        if (defense)
        {
            ASSERT_TRUE(store.Remove(owner));
            ASSERT_TRUE(SharedPveActorClaims()->Release(owner));
            _source = CreateTestCreature(965090 + difficulty, 36597, TEST_FACTION_HOSTILE_TO_ALL);
            _source->SetEntry(36597);  // Supplied threat-test creature, not an original ICC encounter.
            _source->SetInWorld(false);
            _source->ResetMap();
            _source->SetTestMap(_map.get());
            _source->SetInWorld(true);
            _source->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            _source->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            auto* responder = _supportPlayers.back();
            _source->Relocate(responder->GetPositionX() + 2.0f, responder->GetPositionY(), responder->GetPositionZ());
            _map->GetObjectsStore().Insert<Creature>(_source->GetGUID(), _source);
            auto* ai = _supportAis.back().get();
            ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(_source);
            ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyDefense(responder, _supportPlayers.front(), _source, ai));
            return;
        }
        // Native local subgroup change, before a fresh source publication, must invalidate observation.
        _supportPlayers.front()->GetGroupRef().setSubGroup(1);
        EXPECT_FALSE(ObservePveRunMapReadiness(*_map, frame, MonotonicNow()));
        _supportPlayers.front()->GetGroupRef().setSubGroup(0);
        auto missing = _supportPlayers.back();
        missing->GetMapRef().unlink();
        EXPECT_FALSE(ObservePveRunMapReadiness(*_map, frame, MonotonicNow()));
        missing->GetMapRef().link(_map.get(), missing);
        auto foreign = frame;
        foreign.Difficulty =
            difficulty == RAID_DIFFICULTY_10MAN_NORMAL ? RAID_DIFFICULTY_10MAN_HEROIC : RAID_DIFFICULTY_10MAN_NORMAL;
        EXPECT_FALSE(ObservePveRunMapReadiness(*_map, foreign, MonotonicNow()));
        RecordProperty("native_raid_run_map_observed_members", count);
        RecordProperty("native_raid_run_map_difficulty", difficulty);
        RecordProperty("native_raid_run_map_readiness_granted", 0);
    }

    void CheckNativeGenericPartyValues(std::uint8_t size, bool snared = false, bool tanks = false,
                                       bool tankRoles = false)
    {
        EnableSupport();
        struct Restore
        {
            float Spell = sPlayerbotAIConfig.SpellDistance;
            ~Restore() { sPlayerbotAIConfig.SpellDistance = Spell; }
        } restore;
        sPlayerbotAIConfig.SpellDistance = 30.0f;
        auto mapId = size == 5 ? 574u : 631u;
        auto difficulty = size == 25 ? RAID_DIFFICULTY_25MAN_NORMAL : REGULAR_DIFFICULTY;
        _base = std::make_unique<Map>(mapId, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(mapId, 983000 + size, difficulty, _base.get());
        ASSERT_EQ(_map->GetMaxPlayers(), size);
        for (std::uint32_t index = 0; index < size; ++index)
        {
            auto* player = CreateTestPlayer(983100 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, tanks && index >= 1 && index <= 3 ? CLASS_WARRIOR : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetMaxHealth(1000);
            player->SetHealth(1000);
            player->Relocate(150.0f + index * 0.1f, 150.0f, 45.0f);
            player->GetSession()->SetSessionOrigin(index % 2 ? SessionOrigin::HumanClient : SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 983200 + size);
        _supportGroup->SetFixtureRaid(size != 5);
        for (auto* player : _supportPlayers)
            player->SetGroup(_supportGroup.get(), 0);
        _player = static_cast<TestPlayer*>(_supportPlayers.front());
        sPlayerbotsMgr.AddPlayerbotData(_player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
        auto* ai = _supportAis.front().get();
        ASSERT_TRUE(ai);
        if (tanks)
        {
            struct RestoreSupport
            {
                bool Enabled = sPlayerbotAIConfig.GroupSupportEnabled;
                ~RestoreSupport() { sPlayerbotAIConfig.GroupSupportEnabled = Enabled; }
            } restoreSupport;
            auto* primary = _supportPlayers[1];  // Human nomination, independent of automatic spec heuristics.
            auto* assistant = _supportPlayers[2];
            auto* secondary = _supportPlayers[3];
            for (auto* tank : {assistant, secondary})
            {
                sPlayerbotsMgr.AddPlayerbotData(tank, true);
                _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(tank));
                ASSERT_TRUE(_supportAis.back());
                _supportAis.back()->ClearStrategies(BOT_STATE_COMBAT);
                _supportAis.back()->ChangeStrategy("+tank assist", BOT_STATE_COMBAT);
                ASSERT_TRUE(PlayerbotAI::IsTank(tank));
            }
            ASSERT_TRUE(_supportGroup->SetFixtureMemberFlags(primary->GetGUID(), MEMBER_FLAG_MAINTANK));
            ASSERT_TRUE(_supportGroup->SetFixtureMemberFlags(assistant->GetGUID(), MEMBER_FLAG_ASSISTANT));
            auto publish = [&] { return PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()); };
            auto& rosters = GroupRosterStore::Instance();
            struct ClearRoster
            {
                ~ClearRoster() { GroupRosterStore::Instance().Clear(); }
            } clear;
            ASSERT_TRUE(publish());  // Explicit world publication boundary; no map-side native slot traversal.
            if (tankRoles)
            {
                secondary->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                ASSERT_TRUE(publish());
                ASSERT_TRUE(PlayerbotAI::IsMainTank(primary));
                ASSERT_TRUE(PlayerbotAI::IsExplicitMainTank(primary));
                ASSERT_FALSE(PlayerbotAI::IsMainTank(assistant));
                ASSERT_TRUE(PlayerbotAI::IsAssistTank(assistant));
                ASSERT_TRUE(PlayerbotAI::IsAssistTankOfIndex(assistant, 0));
                ASSERT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                EXPECT_EQ(PlayerbotAI::GetAssistTankIndex(assistant), 0);
                EXPECT_EQ(PlayerbotAI::GetAssistTankIndex(secondary), 1);
                EXPECT_EQ(PlayerbotAI::GetAssistTankIndex(_player), -1);
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 2u);
                EXPECT_TRUE(PlayerbotAI::IsBotMainTank(assistant));
                EXPECT_FALSE(PlayerbotAI::IsBotMainTank(secondary));
                EXPECT_FALSE(PlayerbotAI::IsBotMainTank(primary));
                // Supplied death state: stable default indices and explicitly compressed living-only indices.
                assistant->SetHealth(0);
                assistant->setDeathState(DeathState::Corpse);
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(assistant, 0));
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                EXPECT_FALSE(PlayerbotAI::IsAssistTankOfIndex(assistant, 0, true));
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 0, true));
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 1u);
                EXPECT_TRUE(PlayerbotAI::IsBotMainTank(secondary));
                assistant->setDeathState(DeathState::Alive);
                assistant->SetHealth(1000);
                assistant->SetPhaseMask(2, false);
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 1u);
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 0));
                assistant->SetPhaseMask(1, false);
                assistant->GetMapRef().unlink();
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 1u);
                EXPECT_FALSE(PlayerbotAI::IsAssistTank(assistant));
                EXPECT_FALSE(PlayerbotAI::IsMainTank(assistant));
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 0));
                assistant->GetMapRef().link(_map.get(), assistant);
                ASSERT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                rosters.MarkDirty(_supportGroup->GetGUID().GetRawValue());
                EXPECT_FALSE(PlayerbotAI::IsMainTank(primary));
                EXPECT_FALSE(PlayerbotAI::IsExplicitMainTank(primary));
                EXPECT_FALSE(PlayerbotAI::IsAssistTank(assistant));
                EXPECT_FALSE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                EXPECT_EQ(PlayerbotAI::GetAssistTankIndex(assistant), -1);
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 0u);
                EXPECT_FALSE(PlayerbotAI::IsBotMainTank(assistant));
                ASSERT_TRUE(publish());
                auto source = rosters.Snapshot(_supportGroup->GetGUID().GetRawValue(), MonotonicNow());
                ASSERT_TRUE(source);
                auto stale = std::find_if(source->Members.begin(), source->Members.end(), [&](auto const& value)
                                          { return value.Guid == secondary->GetGUID().GetRawValue(); });
                ASSERT_NE(stale, source->Members.end());
                ++stale->SessionEpoch;
                ASSERT_TRUE(rosters.Publish(*source, source->Revision, MonotonicNow()));
                EXPECT_FALSE(PlayerbotAI::IsMainTank(primary));
                EXPECT_FALSE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                EXPECT_EQ(PlayerbotAI::GetGroupTankNum(_player), 0u);
                ASSERT_TRUE(publish());
                EXPECT_TRUE(PlayerbotAI::IsAssistTankOfIndex(secondary, 1));
                RecordProperty("native_tank_role_predicate_members", static_cast<int>(size));
                RecordProperty("native_tank_role_predicate_mixed", 1);
                RecordProperty("native_tank_role_predicate_supplied_death_state", 1);
                return;
            }
            ASSERT_EQ(EncounterHelpers::GetGroupMainTank(_player), primary);
            ASSERT_EQ(EncounterHelpers::GetGroupAssistTank(_player, 0), assistant);
            ASSERT_EQ(EncounterHelpers::GetGroupAssistTank(_player, 1), secondary);
            primary->SetPhaseMask(2, false);
            EXPECT_FALSE(EncounterHelpers::GetGroupMainTank(_player));
            primary->SetPhaseMask(1, false);
            primary->GetMapRef().unlink();
            EXPECT_FALSE(EncounterHelpers::GetGroupMainTank(_player));
            primary->GetMapRef().link(_map.get(), primary);
            ASSERT_EQ(EncounterHelpers::GetGroupMainTank(_player), primary);
            assistant->SetPhaseMask(2, false);
            EXPECT_EQ(EncounterHelpers::GetGroupAssistTank(_player, 0), secondary);
            assistant->SetPhaseMask(1, false);
            assistant->GetMapRef().unlink();
            EXPECT_EQ(EncounterHelpers::GetGroupAssistTank(_player, 0), secondary);
            assistant->GetMapRef().link(_map.get(), assistant);
            ASSERT_EQ(EncounterHelpers::GetGroupAssistTank(_player, 0), assistant);
            rosters.MarkDirty(_supportGroup->GetGUID().GetRawValue());
            EXPECT_FALSE(EncounterHelpers::GetGroupMainTank(_player));
            EXPECT_FALSE(EncounterHelpers::GetGroupAssistTank(_player, 0));
            ASSERT_TRUE(publish());
            auto snapshot = rosters.Snapshot(_supportGroup->GetGUID().GetRawValue(), MonotonicNow());
            ASSERT_TRUE(snapshot);
            auto member = std::find_if(snapshot->Members.begin(), snapshot->Members.end(), [&](auto const& value)
                                       { return value.Guid == primary->GetGUID().GetRawValue(); });
            ASSERT_NE(member, snapshot->Members.end());
            ++member->SessionEpoch;  // Supplied stale world identity; the real native session does not change.
            auto revision = snapshot->Revision;
            ASSERT_TRUE(rosters.Publish(*snapshot, revision, MonotonicNow()));
            EXPECT_FALSE(EncounterHelpers::GetGroupMainTank(_player));
            ASSERT_TRUE(publish());
            sPlayerbotAIConfig.GroupSupportEnabled = false;
            EXPECT_TRUE(publish());  // Factual role observation must also serve ordinary AI with support casting off.
            sPlayerbotAIConfig.GroupSupportEnabled = true;
            ASSERT_TRUE(publish());
            ASSERT_TRUE(_supportGroup->SetFixtureMemberFlags(primary->GetGUID(), 0));
            ASSERT_TRUE(publish());
            ASSERT_FALSE(PlayerbotAI::IsTank(primary));
            EXPECT_EQ(EncounterHelpers::GetGroupMainTank(_player), assistant);  // Stable GUID-order local fallback.
            RecordProperty("native_tank_helper_source_members", static_cast<int>(size));
            RecordProperty("native_tank_helper_source_mixed", 1);
            RecordProperty("native_tank_helper_supplied_role_flags", 1);
            return;
        }
        if (snared)
        {
            class SnaredProbe : public PartyMemberSnaredTargetValue
            {
            public:
                using PartyMemberSnaredTargetValue::Calculate;
                using PartyMemberSnaredTargetValue::PartyMemberSnaredTargetValue;
            } value(ai);
            auto* near = _supportPlayers[1];
            auto* other = _supportPlayers[2];
            // Supplied native root state tests selection; no root spell or freedom/dispel cast is implied.
            _player->SetControlled(true, UNIT_STATE_ROOT);
            near->SetControlled(true, UNIT_STATE_ROOT);
            other->SetControlled(true, UNIT_STATE_ROOT);
            ASSERT_TRUE(_player->IsRooted() && near->IsRooted() && other->IsRooted());
            ASSERT_EQ(value.Calculate(), near);  // Closest eligible peer, excluding the observer itself.
            near->SetPhaseMask(2, false);
            EXPECT_EQ(value.Calculate(), other);
            near->SetPhaseMask(1, false);
            ASSERT_EQ(value.Calculate(), near);
            near->GetMapRef().unlink();
            EXPECT_EQ(value.Calculate(), other);
            near->GetMapRef().link(_map.get(), near);
            ASSERT_EQ(value.Calculate(), near);
            near->SetControlled(false, UNIT_STATE_ROOT);
            EXPECT_EQ(value.Calculate(), other);
            other->SetControlled(false, UNIT_STATE_ROOT);
            EXPECT_FALSE(value.Calculate());  // The still-rooted observer is never its own party target.
            _player->SetControlled(false, UNIT_STATE_ROOT);
            RecordProperty("native_snared_party_source_members", static_cast<int>(size));
            RecordProperty("native_snared_party_source_mixed", 1);
            RecordProperty("native_snared_party_supplied_root_state", 1);
            return;
        }
        class Probe : public PartyMemberValue
        {
        public:
            using PartyMemberValue::FindPartyMember;
            using PartyMemberValue::PartyMemberValue;
            Unit* Calculate() override { return nullptr; }
        } probe(ai);
        class Match : public FindPlayerPredicate
        {
        public:
            Unit* Wanted = nullptr;
            std::uint32_t MatchedCalls = 0;
            bool Check(Unit* unit) override
            {
                if (unit != Wanted)
                    return false;
                ++MatchedCalls;
                return true;
            }
        } match;
        auto* patient = _supportPlayers[1];  // Current local human party member; the caster is headless.
        match.Wanted = patient;
        ASSERT_EQ(probe.FindPartyMember(match), patient);
        match.MatchedCalls = 0;
        patient->SetPhaseMask(2, false);
        EXPECT_FALSE(probe.FindPartyMember(match));
        EXPECT_EQ(match.MatchedCalls, 0u);  // A foreign-phase actor must not reach a role/action predicate.
        patient->SetPhaseMask(1, false);
        ASSERT_EQ(probe.FindPartyMember(match), patient);
        match.MatchedCalls = 0;
        patient->GetMapRef().unlink();
        EXPECT_FALSE(probe.FindPartyMember(match));
        EXPECT_EQ(match.MatchedCalls, 0u);  // Cached group/native object membership is not a map-presence receipt.
        patient->GetMapRef().link(_map.get(), patient);
        ASSERT_EQ(probe.FindPartyMember(match), patient);
        class ResurrectionProbe : public PartyMemberToResurrect
        {
        public:
            using PartyMemberToResurrect::Calculate;
            using PartyMemberToResurrect::PartyMemberToResurrect;
        } resurrect(ai);
        // Supplied corpse state tests target selection, not damage/death, a resurrection cast or acceptance.
        patient->SetHealth(0);
        patient->setDeathState(DeathState::Corpse);
        ASSERT_EQ(patient->getDeathState(), DeathState::Corpse);
        ASSERT_EQ(resurrect.Calculate(), patient);
        patient->SetPhaseMask(2, false);
        EXPECT_FALSE(resurrect.Calculate());
        patient->SetPhaseMask(1, false);
        EXPECT_EQ(resurrect.Calculate(), patient);
        patient->setDeathState(DeathState::Alive);
        patient->SetHealth(1000);
        RecordProperty("native_generic_party_source_members", static_cast<int>(size));
        RecordProperty("native_generic_party_source_mixed", 1);
        RecordProperty("native_generic_party_supplied_corpse_state", 1);
    }

    void CheckNativeHealingPartySelection(std::uint8_t size)
    {
        EnableSupport();
        struct RestoreConfig
        {
            float Heal = sPlayerbotAIConfig.HealDistance;
            float Spell = sPlayerbotAIConfig.SpellDistance;
            float MediumHealth = sPlayerbotAIConfig.MediumHealth;
            ~RestoreConfig()
            {
                sPlayerbotAIConfig.HealDistance = Heal;
                sPlayerbotAIConfig.SpellDistance = Spell;
                sPlayerbotAIConfig.MediumHealth = MediumHealth;
            }
        } restore;
        sPlayerbotAIConfig.HealDistance = 38.5f;
        sPlayerbotAIConfig.SpellDistance = 28.5f;
        ASSERT_TRUE(sCreatureDisplayInfoStore.LookupEntry(49));
        sPlayerbotAIConfig.MediumHealth = 80.0f;
        auto mapId = size == 5 ? 574u : 631u;
        _base = std::make_unique<Map>(mapId, 0, REGULAR_DIFFICULTY, nullptr);
        auto difficulty = size == 25 ? RAID_DIFFICULTY_25MAN_NORMAL : REGULAR_DIFFICULTY;
        _map = std::make_unique<NativeSupportInstanceMap>(mapId, 963000 + size, difficulty, _base.get());
        ASSERT_EQ(_map->GetMaxPlayers(), size);  // Actual normal5/raid10/raid25 map difficulty data.
        for (std::uint32_t index = 0; index < size; ++index)
        {
            auto* player = CreateTestPlayer(963100 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, index < 3 ? CLASS_PRIEST : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            // Supplied native patient resources and positions test target selection, not class capacity.
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->SetMaxHealth(1000);
            player->SetHealth(1000);
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 1000);
            player->SetPower(POWER_MANA, 1000);
            player->Relocate(150.0f + index * 0.1f, 150.0f, 45.0f);
            player->GetSession()->SetSessionOrigin(index % 2 ? SessionOrigin::HumanClient : SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            _supportPlayers.push_back(player);
        }
        _player = static_cast<TestPlayer*>(_supportPlayers.front());
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        _supportGroup->SetFixtureRaid(size != 5);
        for (auto* player : _supportPlayers)
            player->SetGroup(_supportGroup.get(), 0);
        for (std::size_t index : {0u, 2u})
        {
            auto* player = _supportPlayers[index];
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(_supportAis.back());
            _supportAis.back()->ClearStrategies(BOT_STATE_COMBAT);
            _supportAis.back()->ChangeStrategy("+disc", BOT_STATE_COMBAT);
        }
        auto* ai = _supportAis.front().get();
        auto* human = _supportPlayers[1];
        auto* headless = _supportPlayers[2];
        ASSERT_TRUE(PlayerbotAI::IsHeal(human));
        ASSERT_TRUE(PlayerbotAI::IsHeal(headless));
        ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(human));
        ASSERT_TRUE(sPlayerbotsMgr.GetLifecycleAI(headless));
        human->SetHealth(250);
        headless->SetHealth(50);
        human->SetPower(POWER_MANA, 350);
        headless->SetPower(POWER_MANA, 50);
        class HealProbe : public PartyMemberToHeal
        {
        public:
            using PartyMemberToHeal::Calculate;
            using PartyMemberToHeal::PartyMemberToHeal;
        } heal(ai);
        class ShieldProbe : public PartyMemberToShield
        {
        public:
            using PartyMemberToShield::Calculate;
            using PartyMemberToShield::PartyMemberToShield;
        } shield(ai);
        class ManaProbe : public HealerLowMana
        {
        public:
            using HealerLowMana::Calculate;
            using HealerLowMana::HealerLowMana;
        } mana(ai);
        class ProtectProbe : public PartyMemberToProtect
        {
        public:
            using PartyMemberToProtect::Calculate;
            using PartyMemberToProtect::PartyMemberToProtect;
        } protect(ai);
        _source = CreateTestCreature(963500, 36597, TEST_FACTION_HOSTILE_TO_ALL);
        _clone = CreateTestCreature(963501, 36597, TEST_FACTION_HOSTILE_TO_ALL);
        for (auto const& [enemy, patient] : {std::pair{_source, human}, std::pair{_clone, headless}})
        {
            enemy->SetInWorld(false);
            enemy->ResetMap();
            enemy->SetTestMap(_map.get());
            enemy->Relocate(patient->GetPosition());
            enemy->SetInWorld(true);
            _map->GetObjectsStore().Insert<Creature>(enemy->GetGUID(), enemy);
            ASSERT_TRUE(enemy->Attack(patient, true));  // Supplied attacker input, not a native pull proof.
        }
        EXPECT_EQ(protect.Calculate(), headless);
        EXPECT_EQ(heal.Calculate(), headless);
        EXPECT_EQ(shield.Calculate(), headless);
        EXPECT_EQ(mana.Calculate(), headless);
        headless->SetPhaseMask(2, false);
        EXPECT_EQ(heal.Calculate(), human);
        EXPECT_EQ(shield.Calculate(), human);
        EXPECT_EQ(mana.Calculate(), human);
        EXPECT_EQ(protect.Calculate(), human);
        headless->SetPhaseMask(1, false);
        // Missing native map membership is supplied explicitly; this is not a teleport/reconnect claim.
        headless->GetMapRef().unlink();
        EXPECT_EQ(heal.Calculate(), human);
        EXPECT_EQ(shield.Calculate(), human);
        EXPECT_EQ(mana.Calculate(), human);
        EXPECT_EQ(protect.Calculate(), human);
        headless->GetMapRef().link(_map.get(), headless);
        EXPECT_EQ(heal.Calculate(), headless);
        EXPECT_EQ(mana.Calculate(), headless);
        ai->ChangeStrategy("+focus heal targets", BOT_STATE_COMBAT);
        auto* focus = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("focus heal targets");
        ASSERT_TRUE(focus);
        focus->Set({headless->GetGUID(), human->GetGUID()});
        headless->SetPhaseMask(2, false);
        EXPECT_EQ(heal.Calculate(), human);
        focus->Set({headless->GetGUID()});
        EXPECT_FALSE(heal.Calculate());  // Explicit focus never falls back to another patient.
        focus->Set(std::list<ObjectGuid>(41, human->GetGUID()));
        EXPECT_FALSE(heal.Calculate());  // An over-budget focus list is Unknown, never partially selected.
        ai->ChangeStrategy("-focus heal targets", BOT_STATE_COMBAT);
        headless->SetPhaseMask(1, false);
        _player->GetMapRef().unlink();
        EXPECT_FALSE(heal.Calculate());
        EXPECT_FALSE(mana.Calculate());
        EXPECT_FALSE(protect.Calculate());
        _player->GetMapRef().link(_map.get(), _player);
        EXPECT_EQ(heal.Calculate(), headless);
        class HealingSpellPredicate : public SpellEntryPredicate
        {
        public:
            bool Check(SpellInfo const* info) override
            {
                return std::any_of(std::begin(info->Effects), std::end(info->Effects),
                                   [](SpellEffectInfo const& effect) { return effect.Effect == SPELL_EFFECT_HEAL; });
            }
        } healingSpell;
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(2061));
        if (!headless->HasSpell(2061))
            ASSERT_TRUE(headless->addSpell(2061, SPEC_MASK_ALL, true));
        headless->SetPower(POWER_MANA, 1000);     // Explicit caster input, not AI mana restoration.
        headless->CastSpell(human, 2061, false);  // Original native preparing heal, supplied as observation input.
        ASSERT_TRUE(headless->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_TRUE(heal.IsTargetOfSpellCast(human, healingSpell));
        headless->SetPhaseMask(2, false);
        ASSERT_TRUE(headless->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_FALSE(heal.IsTargetOfSpellCast(human, healingSpell));
        headless->SetPhaseMask(1, false);
        headless->GetMapRef().unlink();
        EXPECT_FALSE(heal.IsTargetOfSpellCast(human, healingSpell));
        headless->GetMapRef().link(_map.get(), headless);
        EXPECT_TRUE(heal.IsTargetOfSpellCast(human, healingSpell));
        _player->GetMapRef().unlink();
        EXPECT_FALSE(heal.IsTargetOfSpellCast(human, healingSpell));
        _player->GetMapRef().link(_map.get(), _player);
        headless->InterruptNonMeleeSpells(true);
        RecordProperty("native_healing_selection_supplied_original_preparing_heal", 2061);
        RecordProperty("native_healing_selection_group_size", size);
        RecordProperty("native_healing_selection_map_maximum_players", _map->GetMaxPlayers());
        RecordProperty("native_healing_selection_mixed_human_and_headless", 1);
        RecordProperty("native_healing_selection_supplied_patient_resources", 1);
        RecordProperty("native_healing_selection_supplied_phase_and_membership", 1);
        RecordProperty("native_healing_selection_casts_or_capacity_proven", 0);
    }

    void CheckUkNativeGroundGeometry(bool executeMovement, bool stairValidation = false)
    {
        auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        ASSERT_EQ(std::string_view(assets), "/pve-client-data");
        struct WorkingDirectory
        {
            std::filesystem::path Previous = std::filesystem::current_path();
            ~WorkingDirectory() { std::filesystem::current_path(Previous); }
        } workingDirectory;
        std::filesystem::current_path(assets);  // Native MMapMgr's unconfigured DataDir defaults to '.'.
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        EnableSupport();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 960575, DUNGEON_DIFFICULTY_NORMAL, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_TRUE(_map->GetMapCollisionData().GetMMapData().GetNavMesh());
        ASSERT_TRUE(_map->GetMapCollisionData().GetStaticTreeSharedPtr());
        _player = CreateTestPlayer(960575);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        // Supplied original Keleseth room position, native terrain/path computation; no boss combat.
        _player->Relocate(193.121f, 197.492f, 40.815f, 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        if (stairValidation)
        {
            // Supplied positions reproduce the native post-guard catch-up failure. No NPC,
            // movement command, route clearance or pull permission is introduced.
            _player->Relocate(187.098f, -73.2074f, 17.3232f, 0.0f);
            auto const start = std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
            auto const destination = std::array{209.336f, -66.7284f, 24.6786f};
            PveGroundPathDiagnostic diagnostic;
            auto observed = ObservePveGroundPath(*_player, destination, &diagnostic);
            ASSERT_TRUE(observed) << diagnostic.Reason << " length=" << diagnostic.Length;
            EXPECT_GT(diagnostic.ClimbSubdivisions, 0u);
            EXPECT_LE(diagnostic.ClimbSubdivisions, 128u);
            EXPECT_LE(observed->Points.size(), 32u);
            EXPECT_LE(observed->Length, 40.0f);
            EXPECT_EQ(observed->Start, start);
            EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}), start);
            EXPECT_TRUE(_player->IsStopped());
            EXPECT_FALSE(ObservePveGroundPath(*_player, {start[0], start[1], start[2] + 30.0f}));
            EXPECT_FALSE(ObservePveGroundPath(*_player, {start[0] + 1000.0f, start[1], start[2]}));
            EXPECT_FALSE(ObservePveGroundPath(*_player, {std::numeric_limits<float>::quiet_NaN(), start[1], start[2]}));
            _player->AddUnitState(UNIT_STATE_IGNORE_PATHFINDING);
            EXPECT_FALSE(ObservePveGroundPath(*_player, destination));
            _player->ClearUnitState(UNIT_STATE_IGNORE_PATHFINDING);
            // Both pairs of supporters recorded in the native forge trial after the last Weaponsmith.
            // Test actual UK navmesh, terrain and LOS without issuing any movement or combat command.
            std::array const rally{315.469f, -40.1032f, 23.068f};
            std::array const master{349.556f, -39.3328f, 24.7641f};
            auto distance = [](auto const& a, auto const& b)
            { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
            for (auto const& support :
                 {std::array{309.769f, -46.2918f, 24.6769f}, std::array{309.452f, -46.536f, 24.6765f}})
            {
                _player->Relocate(support[0], support[1], support[2], 0.0f);
                auto gap = distance(support, rally);
                ASSERT_TRUE(PveForgeTrailingSupport(gap, distance(rally, master), distance(support, master),
                                                    support[2] - rally[2]));
                PveGroundPathDiagnostic climb;
                auto step = ObservePveLivingRouteStep(*_player, rally, &climb);
                ASSERT_TRUE(step) << climb.Reason << " from " << support[0] << " height=" << climb.ObservedHeight
                                  << " point=" << climb.Point[0] << ',' << climb.Point[1] << ',' << climb.Point[2];
                EXPECT_GT(step->Length, 1.0f);
                EXPECT_LE(step->Length, 6.0f);
                EXPECT_LT(distance(step->Destination, rally) + 0.25f, gap);
                EXPECT_EQ(step->Start, support);
                EXPECT_TRUE(ObservePveGroundPath(*_player, step->Destination));
                EXPECT_TRUE(_player->IsStopped());
                EXPECT_EQ(_player->GetPositionX(), support[0]);
            }
            // Observed fourth caster and tank positions. Check the real spline with a supplied
            // twelve-yard aggro radius. The live gate independently measures the actual worker.
            std::array const trailing{267.561f, -58.7446f, 24.6786f};
            _player->Relocate(trailing[0], trailing[1], trailing[2], 0.0f);
            PveGroundPathDiagnostic retreat;
            auto movingAway = ObservePveLivingRouteStep(*_player, {287.098f, -46.7841f, 24.6786f}, &retreat);
            ASSERT_TRUE(movingAway) << retreat.Reason;
            EXPECT_TRUE(PveForgeOutwardRegroup({268.927f, -73.4635f, 24.7641f}, 12.0f, trailing, movingAway->Points))
                << movingAway->Destination[0] << "/" << movingAway->Destination[1];
            EXPECT_FALSE(PveForgeOutwardRegroup({268.927f, -73.4635f, 24.7641f}, 13.0f, trailing, movingAway->Points));
            // Original positions from the second controller trial. In the actual
            // native mesh the first point is about 0.45 yd off the player's feet.
            std::array const ledge{280.248f, -52.9655f, 25.8149f};
            _player->Relocate(ledge[0], ledge[1], ledge[2], 0.0f);
            PveGroundPathDiagnostic projection;
            auto full = ObservePveGroundPath(*_player, {295.806f, -45.5709f, 24.6786f}, &projection);
            ASSERT_TRUE(full) << projection.Reason << " group=" << bool(_player->GetGroup())
                              << " projected=" << projection.NativeStart[0] << "/" << projection.NativeStart[1];
            ASSERT_TRUE(projection.StartRebased);
            auto offset = std::hypot(projection.NativeStart[0] - ledge[0], projection.NativeStart[1] - ledge[1]);
            EXPECT_GT(offset, 0.4f);
            EXPECT_LE(offset, 0.5f);
            ASSERT_FALSE(full->Points.empty());
            EXPECT_EQ(full->Points.front(), ledge);
            auto regroup = ObservePveLivingRouteStep(*_player, {289.892f, -46.5832f, 24.6786f}, &projection);
            ASSERT_TRUE(regroup) << projection.Reason;
            EXPECT_EQ(regroup->Start, ledge);
            EXPECT_LE(regroup->Length, 6);
            EXPECT_EQ(_player->GetPositionX(), ledge[0]);
            // The whole party converged here after three fights. Reproduce the native
            // corridor without issuing a single gameplay or movement command.
            unsigned checked = 0;
            for (float x : {255.9746f, 255.975f, 255.9754f})
            {
                std::array cursor{x, -43.6545f, 24.6786f};
                for (unsigned iteration = 0; iteration < 12 && cursor[0] < 268.0f; ++iteration)
                {
                    _player->Relocate(cursor[0], cursor[1], cursor[2], 0.0f);
                    PveGroundPathDiagnostic diag;
                    auto leg = ObservePveLivingRouteStep(*_player, master, &diag);
                    ASSERT_TRUE(leg) << diag.Reason << " start=" << cursor[0] << "," << cursor[1]
                                     << " point=" << diag.Point[0] << "," << diag.Point[1] << "," << diag.Point[2]
                                     << " floor=" << diag.ObservedHeight;
                    ASSERT_FALSE(leg->Points.empty());
                    auto next = leg->Points.back();
                    ASSERT_GT(distance(cursor, leg->Destination), 1.0f) << cursor[0] << "," << cursor[1];
                    ASSERT_GT(distance(cursor, next), 1.0f) << cursor[0] << "," << cursor[1];
                    ASSERT_LE(leg->Length, 6.0f);
                    ASSERT_TRUE(ObservePveGroundPath(*_player, leg->Destination));
                    cursor = next;
                    ++checked;
                }
                EXPECT_GE(cursor[0], 268.0f);
            }
            // Observed after 125894 died with worker 125895 hidden behind the corner.
            std::array tank{257.089f, -40.6014f, 24.6786f}, worker{254.023f, -27.6519f, 24.7646f};
            _player->Relocate(tank[0], tank[1], tank[2], 0);
            unsigned exits = 0;
            for (unsigned i = 0; i < 5; ++i)
            {
                auto q = PveForgeWorkerExit(tank, worker, master, i);
                if (!q)
                    continue;
                (*q)[2] = _map->GetHeight(_player->GetPhaseMask(), (*q)[0], (*q)[1], tank[2] + 2.0f, true, 4.0f);
                if (auto leg = ObservePveGroundPath(*_player, *q);
                    leg && leg->Length <= 6.0f && PveForgeOutwardRegroup(worker, 10, tank, leg->Points) &&
                    distance(leg->Points.back(), worker) > 16)
                    ++exits;
            }
            EXPECT_GT(exits, 0u);
            RecordProperty("native_uk_forge_worker_exit_paths", exits);
            // Recorded after the fourth Weaponsmith. Replay short member steps
            // against the actual collision map, never change the tank position.
            using Point = std::array<float, 3>;
            std::array<Point, 5> party{{{278.566f, -46.7789f, 24.6786f},
                                        {280.273f, -52.0026f, 24.6786f},
                                        {287.417f, -49.6126f, 24.6786f},
                                        {286.247f, -51.9226f, 24.6786f},
                                        {287.417f, -49.6126f, 24.6786f}}};
            auto los = [&](Point const& a, Point const& b)
            {
                auto h = _player->GetCollisionHeight();
                return _map->isInLineOfSight(a[0], a[1], a[2] + h, b[0], b[1], b[2] + h, _player->GetPhaseMask(),
                                             LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing);
            };
            auto replay = [&](auto positions, char const* property, unsigned expected)
            {
                unsigned steps = 0;
                for (; steps < 12; ++steps)
                {
                    unsigned chosen = 0;
                    for (unsigned i = 1; i < positions.size(); ++i)
                    {
                        if (distance(positions[i], positions[0]) <= 1 ||
                            distance(positions[i], positions[0]) <= distance(positions[chosen], positions[0]))
                            continue;
                        for (auto const& other : positions)
                            if (!los(positions[i], other) || !los(other, positions[i]))
                                chosen = i;
                    }
                    if (!chosen)
                        break;
                    auto& start = positions[chosen];
                    _player->Relocate(start[0], start[1], start[2], 0);
                    PveGroundPathDiagnostic diag;
                    auto path = ObservePveLivingRouteStep(*_player, positions[0], &diag);
                    ASSERT_TRUE(path) << diag.Reason << " actor=" << chosen << " x=" << start[0] << " y=" << start[1];
                    ASSERT_LE(path->Length, 6);
                    ASSERT_GT(path->Length, 1);
                    ASSERT_LT(distance(path->Destination, positions[0]) + 0.25f, distance(start, positions[0]));
                    start = path->Destination;
                }
                for (auto const& a : positions)
                    for (auto const& b : positions)
                        EXPECT_TRUE(los(a, b));
                if (expected)
                    EXPECT_EQ(steps, expected);
                else
                    EXPECT_GT(steps, 0u);
                RecordProperty(property, steps);
            };
            ASSERT_NO_FATAL_FAILURE(replay(party, "native_uk_post_patrol_regroup_steps", 1));
            // An interrupted group step at forge two left two mages behind the corner.
            std::array<Point, 5> second{{{376.057f, -37.6098f, 24.6481f},
                                         {376.054f, -37.2253f, 24.6763f},
                                         {372.262f, -39.89f, 24.6341f},
                                         {376.057f, -37.6098f, 24.6481f},
                                         {372.262f, -39.89f, 24.6341f}}};
            ASSERT_NO_FATAL_FAILURE(replay(second, "native_uk_second_forge_regroup_steps", 2));
            // Five actual positions after the third original forge death.
            std::array<Point, 5> third{{{359.976f, 3.5047f, 24.6786f},
                                        {369.44f, 6.00585f, 24.6786f},
                                        {380.668f, 6.71209f, 23.1702f},
                                        {368.957f, 5.97546f, 24.6786f},
                                        {380.668f, 6.71209f, 23.1702f}}};
            ASSERT_GT(distance(third[0], third[2]), 16.0f);
            ASSERT_LT(distance(third[0], third[2]), 25.0f);
            ASSERT_NO_FATAL_FAILURE(replay(third, "native_uk_post_forge_regroup_steps", 0));
            // The smoothed path to a point less than a yard away went 7.11 yards
            // around the second portal. Replay from the measured position toward 125905.
            Point secondMaster{385.775f, -16.2345f, 24.7641f};
            unsigned turnLegs = 0;
            for (Point cursor : {Point{374.537f, -39.1491f, 24.5934f}, Point{373.587f, -39.4586f, 24.6412f},
                                 Point{372.262f, -39.89f, 24.6341f}})
            {
                for (unsigned attempt = 0; attempt < 7 && cursor[1] < -32.0f; ++attempt)
                {
                    _player->Relocate(cursor[0], cursor[1], cursor[2], 0);
                    PveGroundPathDiagnostic diag;
                    auto leg = ObservePveLivingRouteStep(*_player, secondMaster, &diag);
                    ASSERT_TRUE(leg) << diag.Reason << " from " << cursor[0] << "," << cursor[1];
                    ASSERT_FALSE(leg->Points.empty());
                    auto next = leg->Points.back();
                    ASSERT_GT(distance(cursor, next), 1.0f);
                    ASSERT_GT(distance(cursor, leg->Destination), 1.0f);
                    ASSERT_LE(leg->Length, 6.0f);
                    auto rechecked = ObservePveGroundPath(*_player, leg->Destination);
                    ASSERT_TRUE(rechecked);
                    ASSERT_LE(rechecked->Length, 6.0f);
                    ASSERT_LT(distance(next, secondMaster), distance(cursor, secondMaster));
                    cursor = next;
                    ++turnLegs;
                }
                EXPECT_GE(cursor[1], -32.0f);
            }
            RecordProperty("native_uk_second_turn_legs", turnLegs);
            RecordProperty("native_uk_forge_turn_steps", checked);
            RecordProperty("native_uk_forge_ledge_offset_milliyards", static_cast<int>(offset * 1000));
            RecordProperty("native_uk_forge_ramp_support_starts", 2);
            RecordProperty("native_uk_stair_climb_subdivisions", diagnostic.ClimbSubdivisions);
            RecordProperty("native_uk_stair_supplied_positions", 1);
            RecordProperty("native_uk_stair_observer_movement_or_pull_grants", 0);
            return;
        }
        auto start = std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
        std::optional<PveGroundPathObservation> observed;
        std::ostringstream diagnostics;
        diagnostics << "collision height=" << _player->GetCollisionHeight()
                    << " start ground=" << _map->GetHeight(1, start[0], start[1], start[2] + 1.0f, true, 3.0f);
        for (auto offset :
             {std::array{4.0f, 0.0f}, std::array{-4.0f, 0.0f}, std::array{0.0f, 4.0f}, std::array{0.0f, -4.0f}})
        {
            PathGenerator native(_player);
            native.SetSlopeCheck(false);
            native.SetPathLengthLimit(80.0f);
            auto x = start[0] + offset[0], y = start[1] + offset[1];
            auto built = native.CalculatePath(x, y, start[2], false);
            diagnostics << " endpoint=" << x << "," << y
                        << " ground=" << _map->GetHeight(1, x, y, start[2] + 1.0f, true, 3.0f) << " built=" << built
                        << " type=" << native.GetPathType() << " points=" << native.GetPath().size();
            for (auto const& point : native.GetPath())
                diagnostics << " [" << point.x << "," << point.y << "," << point.z
                            << " floor=" << _map->GetHeight(1, point.x, point.y, point.z + 1.0f, true, 3.0f) << "]";
            if (auto path = ObservePveGroundPath(*_player, {start[0] + offset[0], start[1] + offset[1], start[2]}))
            {
                observed = std::move(path);
                break;
            }
        }
        ASSERT_TRUE(observed) << diagnostics.str();
        EXPECT_EQ(observed->Actor, _player->GetGUID().GetRawValue());
        EXPECT_EQ(observed->Map, 574u);
        EXPECT_EQ(observed->Instance, 960575u);
        EXPECT_GE(observed->Points.size(), 2u);
        EXPECT_GT(observed->Length, 1.0f);
        EXPECT_LE(observed->Length, 80.0f);
        EXPECT_EQ(observed->Start, start);
        EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}), start);
        EXPECT_TRUE(_player->IsStopped());  // Observation emitted no motion, spell, pull or teleport.
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        EXPECT_TRUE(ObservePveGroundPath(*_player, observed->Destination));  // Real headless native filter too.
        EXPECT_FALSE(ObservePveGroundPath(*_player, {start[0], start[1], start[2] + 30.0f}));
        EXPECT_FALSE(ObservePveGroundPath(*_player, {start[0] + 1000.0f, start[1], start[2]}));
        EXPECT_FALSE(ObservePveGroundPath(*_player, {std::numeric_limits<float>::quiet_NaN(), start[1], start[2]}));
        _player->AddUnitState(UNIT_STATE_IGNORE_PATHFINDING);
        EXPECT_FALSE(ObservePveGroundPath(*_player, observed->Destination));
        _player->ClearUnitState(UNIT_STATE_IGNORE_PATHFINDING);
        ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_ENABLE_MMAPS)).WillByDefault(::testing::Return(false));
        EXPECT_FALSE(ObservePveGroundPath(*_player, observed->Destination));
        ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_ENABLE_MMAPS)).WillByDefault(::testing::Return(true));
        if (executeMovement)
        {
            // Supplied issuer authorization isolates the executor. This is not a profile/muster grant,
            // hostile/hazard clearance, autonomous route, AI scheduling or boss-clear acceptance.
            sPlayerbotsMgr.AddPlayerbotData(_player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
            _supportPlayers.push_back(_player);
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            auto authorization = std::make_shared<std::atomic<bool>>(true);
            auto issue = [&]
            {
                SupportExecutionPolicy::Refresh(*ai);
                auto& state = ai->GetSupportState();
                auto task = std::make_shared<PveGroundMovementTask>();
                task->Source.Actor = CapturePveActor(_player, ai);
                task->Source.ControlEpoch = state.ControlEpoch();
                task->Source.SpatialEpoch = state.SpatialEpoch();
                task->Source.ControlAuthority = state.CaptureControlAuthority();
                task->Source.SpatialAuthority = state.CapturePveAuthority();
                task->Source.Authorization = authorization;
                task->Source.MapIncarnation = PveGroundMovementMapIncarnation(*_map);
                task->Source.TaskId = NextPveGroundMovementTaskId(*_map);
                task->Source.Map = _map->GetId();
                task->Source.Instance = _map->GetInstanceId();
                task->Source.Phase = _player->GetPhaseMask();
                task->Source.Deadline = MonotonicNow() + 5000;
                return task;
            };
            auto task = issue();
            ASSERT_TRUE(_player->GetMotionMaster()->empty());
            EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, task));
            _player->GetMotionMaster()->Initialize();  // Native login initializes motion; TestPlayer does not.
            ASSERT_FALSE(_player->GetMotionMaster()->empty());
            auto wrongActor = issue();
            ++wrongActor->Source.Actor.SessionEpoch;
            EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, wrongActor));
            auto unissued = issue();
            unissued->Source.TaskId += 100000;
            EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, unissued));
            authorization->store(false);
            EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, task));
            authorization->store(true);
            ASSERT_TRUE(StartPveGroundMovement(*ai, observed->Destination, task));
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Moving);
            EXPECT_FALSE(_player->IsStopped());
            EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}), start);
            for (std::size_t tick = 0; tick < 200 && task->Status == PveGroundMovementStatus::Moving; ++tick)
                _player->Unit::Update(25);  // Actual native spline update and native server position.
            ASSERT_EQ(task->Status, PveGroundMovementStatus::Arrived);
            EXPECT_LE(
                _player->GetExactDist(observed->Destination[0], observed->Destination[1], observed->Destination[2]),
                1.0f);
            EXPECT_GT(_player->GetExactDist(start[0], start[1], start[2]), 2.0f);
            EXPECT_TRUE(_player->IsStopped());
            EXPECT_EQ(_player->GetMotionMaster()->GetCurrentMovementGeneratorType(), IDLE_MOTION_TYPE);
            auto replay = std::make_shared<PveGroundMovementTask>(*task);
            replay->Status = PveGroundMovementStatus::Pending;
            EXPECT_FALSE(StartPveGroundMovement(*ai, start, replay));
            task = issue();
            PathGenerator reverseNative(_player);
            reverseNative.SetPathLengthLimit(80.0f);
            auto reverseBuilt = reverseNative.CalculatePath(start[0], start[1], start[2], false);
            std::ostringstream reverseTrace;
            reverseTrace << "built=" << reverseBuilt << " type=" << reverseNative.GetPathType()
                         << " ignore=" << _player->HasUnitState(UNIT_STATE_IGNORE_PATHFINDING)
                         << " phase=" << _player->GetPhaseMask() << " height=" << _player->GetCollisionHeight();
            auto previous = std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
            for (auto const& point : reverseNative.GetPath())
            {
                reverseTrace << " [" << point.x << "," << point.y << "," << point.z << " climb="
                             << reverseNative.IsWalkableClimb(previous[0], previous[1], previous[2], point.x, point.y,
                                                              point.z)
                             << " floor=" << _map->GetHeight(1, point.x, point.y, point.z + 1.0f, true, 3.0f) << " los="
                             << _map->isInLineOfSight(previous[0], previous[1],
                                                      previous[2] + _player->GetCollisionHeight(), point.x, point.y,
                                                      point.z + _player->GetCollisionHeight(), 1,
                                                      LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing)
                             << "]";
                previous = {point.x, point.y, point.z};
            }
            SCOPED_TRACE(reverseTrace.str());
            auto reverse = ObservePveGroundPath(*_player, start);
            ASSERT_TRUE(reverse) << "native arrived=" << _player->GetPositionX() << "," << _player->GetPositionY()
                                 << "," << _player->GetPositionZ() << " stopped=" << _player->IsStopped()
                                 << " flying=" << _player->IsFlying() << " swimming=" << _player->isSwimming()
                                 << " combat=" << _player->IsInCombat();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            auto stoppedAt = std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
            authorization->store(false);
            _player->Unit::Update(1);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->IsStopped());
            EXPECT_TRUE(_player->movespline->Finalized());
            EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}),
                      stoppedAt);
            authorization = std::make_shared<std::atomic<bool>>(true);
            task = issue();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            auto ownedSpline = _player->movespline->GetId();
            _player->GetMotionMaster()->MovePoint(77, start[0], start[1], start[2], FORCED_MOVEMENT_NONE, 0.0f, 0.0f,
                                                  true, false);
            auto foreignSpline = _player->movespline->GetId();
            EXPECT_NE(foreignSpline, ownedSpline);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Moving);  // Await the native observer callback.
            EXPECT_FALSE(_player->movespline->Finalized());
            _player->Unit::Update(1);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            authorization->store(false);  // An old grant's cancellation must not clear the new command.
            _player->Unit::Update(1);
            EXPECT_EQ(_player->movespline->GetId(), foreignSpline);
            EXPECT_FALSE(_player->movespline->Finalized());
            _player->GetMotionMaster()->Clear(false);
            _player->StopMoving();
            authorization = std::make_shared<std::atomic<bool>>(true);
            task = issue();
            task->Source.Deadline = MonotonicNow() + 100;
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            _player->Unit::Update(200);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->movespline->Finalized());
            task = issue();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            _player->SetSpeed(MOVE_RUN, _player->GetSpeedRate(MOVE_RUN) * 1.1f);
            _player->Unit::Update(1);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->IsStopped());
            task = issue();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            ++task->Source.TaskId;  // A reused shared result cannot retarget the running generator.
            _player->Unit::Update(1);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->IsStopped());
            task = issue();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            _player->SetPhaseMask(2, false);
            _player->Unit::Update(1);
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->IsStopped());
            _player->SetPhaseMask(1, false);
            task = issue();
            ASSERT_TRUE(StartPveGroundMovement(*ai, start, task));
            auto oldMapIncarnation = task->Source.MapIncarnation;
            GroupSupportMgr::Instance().DestroyMap(_map.get());
            EXPECT_EQ(task->Status, PveGroundMovementStatus::Cancelled);
            EXPECT_TRUE(_player->IsStopped());
            EXPECT_NE(PveGroundMovementMapIncarnation(*_map), oldMapIncarnation);
            task->Status = PveGroundMovementStatus::Pending;
            EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        }
        ClearEncounter();
    }

    void CheckNativePartyCorpseWait(Player* fallen, Player* ally, Creature* enemy, PlayerbotAI* ai)
    {
        class ReleaseDecision : public AutoReleaseSpiritAction
        {
        public:
            using AutoReleaseSpiritAction::AutoReleaseSpiritAction;
            using AutoReleaseSpiritAction::ShouldAutoRelease;
        };
        sObjectMgr->LoadItemTemplates();
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(6610));
        fallen->SetSkill(SKILL_CLOTH, 0, 400, 400);
        std::uint16_t destination = 0;
        ASSERT_EQ(fallen->CanEquipNewItem(EQUIPMENT_SLOT_CHEST, destination, 6610, false), EQUIP_ERR_OK);
        auto* robe = fallen->EquipNewItem(destination, 6610, true);
        ASSERT_TRUE(robe);
        struct OwnedRobe
        {
            Player* Owner;
            ~OwnedRobe() { Owner->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_CHEST, true); }
        } ownedRobe{fallen};
        ASSERT_GT(robe->GetUInt32Value(ITEM_FIELD_MAXDURABILITY), 1u);
        EXPECT_TRUE(IsPveInstancePartyParticipant(fallen));
        EXPECT_FALSE(IsPveInstancePartyParticipant(nullptr));
        ASSERT_TRUE(ai->GetAiObjectContext()->GetTrigger("pve party corpse"));
        EXPECT_FALSE(ai->GetAiObjectContext()->GetTrigger("pve party corpse")->IsActive());
        fallen->DurabilityPointsLoss(robe, robe->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) / 2);
        Unit::DealDamage(enemy, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        ASSERT_FALSE(fallen->IsAlive());
        ASSERT_EQ(fallen->getDeathState(), DeathState::JustDied);
        fallen->KillPlayer();  // Original transition performed by Player::Update in the full native world.
        ASSERT_EQ(fallen->getDeathState(), DeathState::Corpse);
        ASSERT_NE(ai->GetState(), BOT_STATE_DEAD);
        ai->SetNextCheckDelay(60000);  // Supplied outstanding living action, not an accelerated death timer.
        ai->UpdateAI(25);
        ASSERT_EQ(ai->GetState(), BOT_STATE_DEAD);  // Physical death must wake the ordinary AI immediately.
        {
            struct RestoreRandomActivities
            {
                float Previous = sPlayerbotAIConfig.RandomChangeMultiplier;
                ~RestoreRandomActivities() { sPlayerbotAIConfig.RandomChangeMultiplier = Previous; }
            } restore;
            sPlayerbotAIConfig.RandomChangeMultiplier = 0;
            EXPECT_FALSE(ai->GetAiObjectContext()->GetTrigger("often")->IsActive());
            for (std::size_t sample = 0; sample < 8; ++sample)
                EXPECT_TRUE(ai->GetAiObjectContext()->GetTrigger("pve party corpse")->IsActive());
        }
        auto sequence = ai->GetDeathSequence();
        ASSERT_NE(sequence, 0u);
        auto origin = ReadPveDeathOrigin(*ai);
        ASSERT_TRUE(origin);
        EXPECT_EQ(origin->Actor, CapturePveActor(fallen, ai));
        EXPECT_NE(origin->NativeDeathEpoch, 0u);
        EXPECT_EQ(origin->Map, 574u);
        EXPECT_EQ(origin->Instance, _map->GetInstanceId());
        EXPECT_EQ(origin->Difficulty, _map->GetDifficulty());
        EXPECT_EQ(origin->Group, fallen->GetGroup()->GetGUID().GetRawValue());
        ai->ChangeEngine(BOT_STATE_DEAD);
        EXPECT_EQ(ai->GetDeathSequence(), sequence);
        EXPECT_EQ(ReadPveDeathOrigin(*ai), origin);
        RemovePveDeathOrigin(fallen->GetGUID().GetRawValue(), ai->GetInstanceEpoch() + 1);
        EXPECT_EQ(ReadPveDeathOrigin(*ai), origin);
        auto const now = std::chrono::steady_clock::now();
        ReleaseDecision release(ai);
        // Supplied native combat reference, not a complete encounter/recovery trial.
        ally->EngageWithTarget(enemy);
        ASSERT_TRUE(ally->IsInCombat());
        EXPECT_FALSE(release.ShouldAutoRelease(now));
        EXPECT_FALSE(release.isUseful());
        EXPECT_FALSE(release.Execute(Event()));
        EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        ally->CombatStop();
        ASSERT_FALSE(ally->IsInCombat());
        EXPECT_TRUE(release.ShouldAutoRelease(now));  // No known resurrection spell yet.
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(2006));
        ASSERT_FALSE(ally->HasActiveSpell(2006));
        ASSERT_TRUE(ally->addSpell(2006, SPEC_MASK_ALL, true));
        EXPECT_FALSE(release.ShouldAutoRelease(now));
        EXPECT_FALSE(release.ShouldAutoRelease(now + std::chrono::milliseconds(119999)));
        auto const beforeEngineChange = ai->GetDeathSequence();
        ai->ChangeEngine(BOT_STATE_NON_COMBAT);
        ai->ChangeEngine(BOT_STATE_DEAD);
        EXPECT_NE(ai->GetDeathSequence(), beforeEngineChange);
        EXPECT_EQ(ReadPveDeathOrigin(*ai), origin);
        EXPECT_TRUE(release.ShouldAutoRelease(now + std::chrono::seconds(120)));
        // A real subsequent native death still gets its own fresh wait; engine churn cannot extend this one.

        ReleaseDecision separated(ai);
        ally->SetPhaseMask(2, false);
        EXPECT_TRUE(separated.ShouldAutoRelease(now));
        ally->SetPhaseMask(1, false);
        ally->SetGroup(nullptr);
        EXPECT_TRUE(separated.ShouldAutoRelease(now));
        ally->SetGroup(_supportGroup.get(), 0);
        EXPECT_FALSE(separated.ShouldAutoRelease(now));

        auto const originalMap = fallen->GetMap();
        auto const originalGroup = fallen->GetGroup();
        auto const originalHealth = fallen->GetHealth();
        sRandomPlayerbotMgr.Revive(fallen);
        EXPECT_EQ(fallen->GetMap(), originalMap);
        EXPECT_EQ(fallen->GetGroup(), originalGroup);
        EXPECT_EQ(fallen->GetHealth(), originalHealth);
        EXPECT_FALSE(fallen->IsAlive());
        EXPECT_FALSE(fallen->IsBeingTeleported());
        EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));

        auto const durability = robe->GetUInt32Value(ITEM_FIELD_DURABILITY);
        auto const money = fallen->GetMoney();
        auto* deaths = ai->GetAiObjectContext()->GetValue<std::uint32_t>("death count");
        auto const deathCount = deaths->Get();
        ally->SetPhaseMask(2, false);                 // No remaining party resurrection opportunity in this phase.
        ASSERT_TRUE(fallen->AddAura(72351, fallen));  // Original Fury of Frostmourne release prohibition.
        ASSERT_TRUE(fallen->HasPreventResurectionAura());
        ReleaseSpiritAction manual(ai);
        EXPECT_FALSE(release.isUseful());
        EXPECT_FALSE(manual.Execute(Event()));
        EXPECT_FALSE(release.Execute(Event()));
        EXPECT_EQ(deaths->Get(), deathCount);
        EXPECT_EQ(robe->GetUInt32Value(ITEM_FIELD_DURABILITY), durability);
        EXPECT_EQ(fallen->GetMoney(), money);
        EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        EXPECT_FALSE(fallen->GetCorpse());
        EXPECT_EQ(fallen->GetMap(), originalMap);
        EXPECT_EQ(fallen->GetGroup(), originalGroup);

        fallen->SetUInt32Value(PLAYER_SELF_RES_SPELL, 21169);  // Original Reincarnation request, no cast supplied.
        SelfResurrectAction selfRes(ai);
        EXPECT_FALSE(selfRes.isUseful());
        EXPECT_FALSE(selfRes.Execute(Event()));
        EXPECT_EQ(fallen->GetUInt32Value(PLAYER_SELF_RES_SPELL), 21169u);
        fallen->RemoveAurasDueToSpell(72351);
        EXPECT_TRUE(selfRes.isUseful());
        fallen->SetUInt32Value(PLAYER_SELF_RES_SPELL, 0);

        // Actual native release/corpse creation, not a supplied ghost flag or resurrection.
        ASSERT_TRUE(_map->GetSpawnMode() == DUNGEON_DIFFICULTY_NORMAL ? manual.Execute(Event())
                                                                      : release.Execute(Event()));
        EXPECT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        EXPECT_FALSE(fallen->IsAlive());
        ASSERT_TRUE(fallen->GetCorpse());
        EXPECT_EQ(fallen->GetCorpse()->GetType(), CORPSE_RESURRECTABLE_PVE);
        EXPECT_EQ(fallen->GetCorpse()->GetMapId(), 574u);
        EXPECT_EQ(fallen->GetCorpse()->GetInstanceId(), originalMap->GetInstanceId());
        EXPECT_EQ(robe->GetUInt32Value(ITEM_FIELD_DURABILITY), durability);
        EXPECT_EQ(fallen->GetMoney(), money);
        EXPECT_EQ(deaths->Get(), deathCount + 1);
        EXPECT_FALSE(release.isUseful());
        fallen->SetUInt32Value(PLAYER_SELF_RES_SPELL, 21169);
        EXPECT_FALSE(selfRes.isUseful());
        EXPECT_FALSE(selfRes.Execute(Event()));
        EXPECT_EQ(fallen->GetUInt32Value(PLAYER_SELF_RES_SPELL), 21169u);
        fallen->SetUInt32Value(PLAYER_SELF_RES_SPELL, 0);
        {
            // Supplied exterior-map transition, not a claimed native worldport/corpse-run result.
            auto exterior = std::make_unique<Map>(571, 0, REGULAR_DIFFICULTY, nullptr);
            ASSERT_FALSE(exterior->IsDungeon());
            ASSERT_FALSE(exterior->IsRaid());
            auto const wasInWorld = fallen->IsInWorld();
            auto const wasInGrid = fallen->IsInGrid();
            struct RestoreMap
            {
                std::function<void()> Restore;
                ~RestoreMap() { Restore(); }
            } restore{[&, wasInWorld, wasInGrid]
                      {
                          fallen->ResetMap();
                          fallen->SetMap(_map.get());
                          if (wasInGrid)
                              _map->InsertFixtureObject<Player>(*fallen);
                          if (wasInWorld)
                          {
                              fallen->AddToWorld();
                              fallen->GetMapRef().link(_map.get(), fallen);
                          }
                      }};
            if (fallen->IsInWorld())
                fallen->RemoveFromWorld();
            if (fallen->IsInGrid())
                fallen->RemoveFromGrid();
            fallen->GetMapRef().unlink();
            fallen->ResetMap();
            fallen->SetMap(exterior.get());
            EXPECT_FALSE(fallen->GetCorpse());
            ASSERT_TRUE(fallen->HasCorpse());
            EXPECT_EQ(fallen->GetCorpseLocation().GetMapId(), 574u);
            EXPECT_FALSE(ReadPveDeathOrigin(*ai));  // Detached fixture actor has no current recovery observation.
            fallen->SetGroup(nullptr);
            EXPECT_FALSE(IsPveInstancePartyParticipant(fallen));
            fallen->SetGroup(originalGroup, 0);
            ASSERT_TRUE(IsPveInstancePartyParticipant(fallen));
            ASSERT_EQ(sPlayerbotsMgr.GetPlayerbotAI(fallen), ai);
            auto const health = fallen->GetHealth();
            auto const mana = fallen->GetPower(POWER_MANA);
            sRandomPlayerbotMgr.Refresh(fallen);
            sRandomPlayerbotMgr.Revive(fallen);
            EXPECT_FALSE(fallen->IsAlive());
            EXPECT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
            EXPECT_FALSE(ai->GetAiObjectContext()->GetTrigger("pve party corpse")->IsActive());
            EXPECT_EQ(fallen->GetMap(), exterior.get());
            EXPECT_EQ(fallen->GetCorpseLocation().GetMapId(), 574u);
            EXPECT_EQ(fallen->GetGroup(), originalGroup);
            EXPECT_EQ(fallen->GetHealth(), health);
            EXPECT_EQ(fallen->GetPower(POWER_MANA), mana);
            EXPECT_EQ(fallen->GetMoney(), money);
            EXPECT_EQ(robe->GetUInt32Value(ITEM_FIELD_DURABILITY), durability);
        }
        EXPECT_EQ(ReadPveDeathOrigin(*ai), origin);  // Original instance fact survived the exterior-map interval.
        // Retire only this fixture's actual corpse through the public native lifecycle.
        fallen->SpawnCorpseBones(false);
        EXPECT_FALSE(fallen->GetCorpse());
        EXPECT_FALSE(ReadPveDeathOrigin(*ai));
        EXPECT_FALSE(manual.Execute(Event()));  // Ghost rejection does not depend on a locally visible corpse.
        EXPECT_EQ(deaths->Get(), deathCount + 1);
    }

    enum class PartyRecoveryProbe
    {
        None,
        CorpseRetention,
        ResurrectOffer,
        ResurrectOfferChangedParty,
        ResurrectOfferMissingDeathOrigin,
        ResurrectOfferCasterSessionChanged,
        ResurrectOfferCasterSessionChangedAndDecline,
        ResurrectOfferCasterSessionChangedAndQueuedDecline,
        SpiritHealer,
        GhostGround,
        OwnedGhostGround,
        OwnedRelease,
        OwnedDefense,
        OwnedTomb,
        PairBalance,
        SkeletonPickup
    };

    void CheckNativePartyResurrectOffer(Player* fallen, Player* caster, Creature* enemy, PlayerbotAI* ai,
                                        PartyRecoveryProbe probe = PartyRecoveryProbe::ResurrectOffer)
    {
        fallen->GetCombatManager().EndAllCombat();
        caster->GetCombatManager().EndAllCombat();
        // Tomb death removes48400; the original42672 stun still has its own native lifetime.
        if (auto const* root = caster->GetAura(42672))
        {
            auto const remaining = root->GetDuration();
            ASSERT_GT(remaining, 0);
            ASSERT_LE(remaining, 60000);
            for (std::size_t tick = 0; tick < static_cast<std::size_t>(remaining / 25 + 2) && caster->HasAura(42672);
                 ++tick)
            {
                caster->m_Events.Update(25);
                NativeSupportSpellTick::Update(*caster, 25);
            }
        }
        ASSERT_FALSE(caster->HasAura(42672));
        caster->GetSession()->SetSessionOrigin(
            _map->GetSpawnMode() == DUNGEON_DIFFICULTY_NORMAL ? SessionOrigin::HumanClient : SessionOrigin::Headless);
        ASSERT_TRUE(caster->addSpell(2006, SPEC_MASK_ALL, true));
        caster->SetUInt32Value(UNIT_FIELD_BASE_MANA, 4000);
        caster->SetMaxPower(POWER_MANA, 10000);
        caster->SetPower(POWER_MANA, 10000);
        fallen->SetMaxPower(POWER_MANA, 1000);
        fallen->SetPower(POWER_MANA, 0);
        Unit::DealDamage(enemy, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        fallen->KillPlayer();
        ai->ChangeEngine(BOT_STATE_DEAD);
        ASSERT_FALSE(fallen->IsAlive());
        ASSERT_TRUE(fallen->IsInWorld());
        ASSERT_FALSE(ai->GetMaster());
        auto firstOrigin = ReadPveDeathOrigin(*ai);
        ASSERT_TRUE(firstOrigin);
        SupportExecutionPolicy::Refresh(*ai);
        PveControlFence owner{42, {}, {}, 1, 1};
        owner.Run.Bytes.back() = 80 + _map->GetSpawnMode();
        owner.Boot.Bytes.back() = 99;
        struct ReleaseClaim
        {
            PveControlFence Owner;
            ~ReleaseClaim() { SharedPveActorClaims()->Release(Owner); }
        } cleanup{owner};
        auto& state = ai->GetSupportState();
        PveClaimedControl control{fallen->GetGUID().GetRawValue(), fallen->GetSession()->GetSessionEpoch(),
                                  ai->GetInstanceEpoch(), state.ControlEpoch(), state.CaptureControlAuthority()};
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, {control.Guid}, std::vector<PveClaimedControl>{control}));
        ASSERT_TRUE(IsPveRunWaiting(*ai));
        AcceptResurrectAction accept(ai);
        ReleaseSpiritAction release(ai);
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, release));
        ASSERT_FALSE(fallen->isResurrectRequested());
        auto const casterMana = caster->GetPower(POWER_MANA);
        auto const castResult = caster->CastSpell(fallen, 2006, TRIGGERED_NONE);
        ASSERT_EQ(static_cast<unsigned>(castResult), static_cast<unsigned>(SPELL_CAST_OK))
            << "casterCombat=" << caster->IsInCombat() << ";targetCombat=" << fallen->IsInCombat()
            << ";casterPowerType=" << caster->getPowerType() << ";casterMana=" << caster->GetPower(POWER_MANA)
            << ";distance=" << caster->GetExactDist(fallen) << ";los=" << caster->IsWithinLOSInMap(fallen)
            << ";casterFaction=" << caster->GetFaction() << ";targetFaction=" << fallen->GetFaction()
            << ";casterTombRoot=" << caster->HasAura(42672) << ";casterTomb=" << caster->HasAura(53527);
        for (std::size_t tick = 0; tick < 1000 && !fallen->isResurrectRequested(); ++tick)
        {
            caster->m_Events.Update(25);
            NativeSupportSpellTick::Update(*caster, 25);
            fallen->m_Events.Update(25);
            NativeSupportSpellTick::Update(*fallen, 25);
        }
        ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        EXPECT_LT(caster->GetPower(POWER_MANA), casterMana);
        ASSERT_FALSE(fallen->HasCorpseReclaimDelay());
        auto const groupGuid = _supportGroup->GetGUID().GetRawValue();
        auto& rosters = GroupRosterStore::Instance();
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        ASSERT_TRUE(AllowPveRunWaitingAction(*ai, accept));
        if (probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChanged ||
            probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndDecline ||
            probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline)
        {
            auto* previous = caster->GetSession();
            auto replacement = std::make_unique<WorldSession>(
                previous->GetAccountId(), std::string("ReconnectedResurrector"), 0, nullptr, SEC_PLAYER,
                EXPANSION_WRATH_OF_THE_LICH_KING, 0, LOCALE_enUS, 0, false, false, 0);
            replacement->InitRBACDataForTest();
            replacement->SetSessionOrigin(previous->GetSessionOrigin());
            replacement->SetPlayer(caster);
            struct RestoreSession
            {
                Player* Caster;
                WorldSession* Previous;
                WorldSession* Replacement;
                ~RestoreSession()
                {
                    Caster->SetSession(Previous);
                    Replacement->SetPlayer(nullptr);
                }
            } restore{caster, previous, replacement.get()};
            caster->SetSession(replacement.get());
            ASSERT_NE(previous->GetSessionEpoch(), caster->GetSession()->GetSessionEpoch());
            // Real native sessions, same player GUID, and the original saved offer left intact.
            ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            EXPECT_TRUE(FindNativePartyResurrectCaster(*fallen).IsEmpty());
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
            WorldPacket currentOffer(SMSG_RESURRECT_REQUEST);
            currentOffer << caster->GetGUID();
            EXPECT_FALSE(accept.Execute(Event("resurrect request", currentOffer)));
            EXPECT_FALSE(fallen->IsAlive());
            EXPECT_FALSE(fallen->IsBeingTeleported());
            EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
            auto const* resurrectInfo = sSpellMgr->GetSpellInfo(2006);
            ASSERT_TRUE(resurrectInfo);
            auto const readyDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (caster->GetSpellHistory()->HasGlobalCooldown(resurrectInfo) &&
                   std::chrono::steady_clock::now() < readyDeadline)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                GameTime::UpdateGameTimers();
            }
            ASSERT_FALSE(caster->GetSpellHistory()->HasGlobalCooldown(resurrectInfo));
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            ASSERT_EQ(static_cast<unsigned>(caster->CastSpell(fallen, 2006, TRIGGERED_NONE)),
                      static_cast<unsigned>(SPELL_CAST_OK));
            for (std::size_t tick = 0; tick < 1000 && caster->IsNonMeleeSpellCast(false); ++tick)
            {
                caster->m_Events.Update(25);
                NativeSupportSpellTick::Update(*caster, 25);
                fallen->m_Events.Update(25);
                NativeSupportSpellTick::Update(*fallen, 25);
            }
            ASSERT_FALSE(caster->IsNonMeleeSpellCast(false));
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            // The core keeps the old pending offer; a later ineffective cast cannot bless it anew.
            EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
            EXPECT_TRUE(FindNativePartyResurrectCaster(*fallen).IsEmpty());
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
            EXPECT_FALSE(accept.Execute(Event("resurrect request", currentOffer)));
            EXPECT_FALSE(fallen->IsBeingTeleported());
            if (probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndDecline ||
                probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline)
            {
                auto* decline = ai->GetAiObjectContext()->GetAction("decline stale resurrect");
                ASSERT_TRUE(decline);
                ASSERT_TRUE(decline->isUseful());
                rosters.MarkDirty(groupGuid);
                EXPECT_FALSE(decline->isUseful());
                EXPECT_FALSE(decline->Execute(Event()));
                EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                caster->SetPhaseMask(2, false);
                EXPECT_FALSE(decline->Execute(Event()));
                EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
                caster->SetPhaseMask(1, false);
                caster->GetMapRef().unlink();
                EXPECT_FALSE(decline->Execute(Event()));
                EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
                caster->GetMapRef().link(_map.get(), caster);
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                if (probe == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline)
                {
                    ASSERT_EQ(ai->GetState(), BOT_STATE_DEAD);
                    struct RestoreIterations
                    {
                        std::uint32_t Value = sPlayerbotAIConfig.IterationsPerTick;
                        ~RestoreIterations() { sPlayerbotAIConfig.IterationsPerTick = Value; }
                    } restoreIterations;
                    // Original Playerbots.IterationsPerTick default from config loading is10.
                    // This minimal native fixture does not load the full production config.
                    sPlayerbotAIConfig.IterationsPerTick = 10;
                    RecordProperty("native_stale_offer_queue_supplied_iterations_per_tick", 10);
                    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                    while (fallen->isResurrectRequested() && std::chrono::steady_clock::now() < deadline)
                    {
                        GameTime::UpdateGameTimers();
                        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                        ai->GetCurrentEngine()->DoNextAction(nullptr);
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                    ASSERT_FALSE(fallen->isResurrectRequested())
                        << ai->GetCurrentEngine()->ListStrategies()
                        << ";iterations=" << sPlayerbotAIConfig.IterationsPerTick << ";useful=" << decline->isUseful()
                        << ";allowed=" << SupportExecutionPolicy::AllowAction(*ai, *decline)
                        << ";waiting=" << IsPveRunWaiting(*ai) << ";hold=" << HasPveAutomaticRunHold(*ai);
                    RecordProperty("native_stale_offer_pending_trigger_queue", 1);
                    RecordProperty("native_stale_offer_decline_action_directly_invoked", 0);
                }
                else
                    ASSERT_TRUE(ai->DoSpecificAction("decline stale resurrect", Event(), true));
                EXPECT_FALSE(fallen->isResurrectRequested());
                EXPECT_FALSE(fallen->IsAlive());
                EXPECT_FALSE(fallen->IsBeingTeleported());
                EXPECT_FALSE(decline->Execute(Event()));
                // Only a genuinely new ordinary native cast may supply the replacement-session offer.
                auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                while (caster->GetSpellHistory()->HasGlobalCooldown(resurrectInfo) &&
                       std::chrono::steady_clock::now() < deadline)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    GameTime::UpdateGameTimers();
                }
                ASSERT_FALSE(caster->GetSpellHistory()->HasGlobalCooldown(resurrectInfo));
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                ASSERT_EQ(static_cast<unsigned>(caster->CastSpell(fallen, 2006, TRIGGERED_NONE)),
                          static_cast<unsigned>(SPELL_CAST_OK));
                for (std::size_t tick = 0; tick < 1000 && !fallen->isResurrectRequested(); ++tick)
                {
                    caster->m_Events.Update(25);
                    NativeSupportSpellTick::Update(*caster, 25);
                    fallen->m_Events.Update(25);
                    NativeSupportSpellTick::Update(*fallen, 25);
                }
                ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                EXPECT_EQ(FindNativePartyResurrectCaster(*fallen), caster->GetGUID());
                EXPECT_FALSE(decline->isUseful());
                ASSERT_TRUE(ai->DoSpecificAction("accept resurrect", Event(), true));
                if (fallen->IsBeingTeleportedNear())
                    ai->HandleTeleportAck();
                ASSERT_TRUE(fallen->IsAlive());
                EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
                EXPECT_EQ(fallen->FindMap(), _map.get());
                EXPECT_EQ(fallen->GetGroup(), _supportGroup.get());
                RecordProperty("native_stale_offer_declined", 1);
                RecordProperty("native_replacement_caster_fresh_offer_accepted", 1);
            }
            RecordProperty("native_resurrect_offer_pending_recast_does_not_refresh", 1);
            RecordProperty("native_resurrect_offer_caster_session_replaced", 1);
            RecordProperty("native_resurrect_offer_network_reconnect_acceptance", 0);
            return;
        }
        if (probe == PartyRecoveryProbe::ResurrectOfferChangedParty ||
            probe == PartyRecoveryProbe::ResurrectOfferMissingDeathOrigin)
        {
            if (probe == PartyRecoveryProbe::ResurrectOfferChangedParty)
            {
                auto replacement = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 960101);
                for (auto* member : _supportPlayers)
                {
                    member->SetGroup(nullptr);
                    member->SetGroup(replacement.get(), 0);
                }
                rosters.MarkDirty(groupGuid);
                _supportGroup = std::move(replacement);
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                SupportExecutionPolicy::Refresh(*ai);
                EXPECT_FALSE(ReadPveDeathOrigin(*ai));
            }
            else
                RemovePveDeathOrigin(fallen->GetGUID().GetRawValue(), ai->GetInstanceEpoch());
            // The old native request remains. A current party alone cannot establish its original death context.
            ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
            WorldPacket currentOffer(SMSG_RESURRECT_REQUEST);
            currentOffer << caster->GetGUID();
            EXPECT_FALSE(accept.Execute(Event("resurrect request", currentOffer)));
            EXPECT_FALSE(fallen->IsAlive());
            EXPECT_FALSE(fallen->IsBeingTeleported());
            return;
        }
        // Explicit stale-value inputs, with the original native offer and sessions unchanged.
        for (auto guid : {fallen->GetGUID(), caster->GetGUID()})
        {
            auto roster = rosters.Snapshot(groupGuid, MonotonicNow());
            ASSERT_TRUE(roster);
            auto wrong = *roster;
            auto member = std::find_if(wrong.Members.begin(), wrong.Members.end(),
                                       [&](auto const& value) { return value.Guid == guid.GetRawValue(); });
            ASSERT_NE(member, wrong.Members.end());
            ++member->SessionEpoch;
            ASSERT_TRUE(rosters.Publish(std::move(wrong), roster->Revision, MonotonicNow()));
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
            EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            EXPECT_TRUE(AllowPveRunWaitingAction(*ai, accept));
        }
        rosters.MarkDirty(groupGuid);
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        caster->SetPhaseMask(2, false);
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        caster->SetPhaseMask(1, false);
        caster->SetGroup(nullptr);
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        caster->SetGroup(_supportGroup.get(), 0);
        WorldPacket malformed(SMSG_RESURRECT_REQUEST);
        malformed << uint8(0);
        EXPECT_FALSE(accept.Execute(Event("resurrect request", malformed)));
        WorldPacket stale(SMSG_RESURRECT_REQUEST);
        stale << fallen->GetGUID();
        EXPECT_FALSE(accept.Execute(Event("resurrect request", stale)));
        EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        ASSERT_TRUE(fallen->AddAura(72351, fallen));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        EXPECT_FALSE(accept.Execute(Event()));
        EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        fallen->RemoveAurasDueToSpell(72351);
        // Supplied native delay input, then real native clock expiry; never clear/reset the request.
        fallen->SendCorpseReclaimDelay(2000);
        ASSERT_TRUE(fallen->HasCorpseReclaimDelay());
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, accept));
        WorldPacket currentOffer(SMSG_RESURRECT_REQUEST);
        currentOffer << caster->GetGUID();
        EXPECT_FALSE(accept.Execute(
            Event("resurrect request", currentOffer)));  // Retain the real sender while native timer blocks.
        EXPECT_FALSE(accept.Execute(Event()));
        EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (fallen->HasCorpseReclaimDelay() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            GameTime::UpdateGameTimers();
        }
        ASSERT_FALSE(fallen->HasCorpseReclaimDelay());
        // Direct/retried actions must recheck the same fresh source as the engine gate.
        // A cached native sender GUID and a valid packet cannot borrow a dirty roster or phase.
        rosters.MarkDirty(groupGuid);
        EXPECT_FALSE(accept.Execute(Event()));
        ASSERT_FALSE(fallen->IsAlive());
        ASSERT_FALSE(fallen->IsBeingTeleported());
        ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        caster->SetPhaseMask(2, false);
        EXPECT_FALSE(accept.Execute(Event("resurrect request", currentOffer)));
        ASSERT_FALSE(fallen->IsAlive());
        ASSERT_FALSE(fallen->IsBeingTeleported());
        ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        caster->SetPhaseMask(1, false);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        if (_map->IsHeroic())
        {
            // A landed native offer remains usable when its headless caster subsequently dies.
            Unit::DealDamage(enemy, caster, caster->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            caster->KillPlayer();
            ASSERT_FALSE(caster->IsAlive());
            ASSERT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        }
        ASSERT_TRUE(AllowPveRunWaitingAction(*ai, accept));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, release));
        ASSERT_TRUE(ai->DoSpecificAction("accept resurrect", Event(), true));
        if (fallen->IsBeingTeleportedNear())
            ai->HandleTeleportAck();
        ASSERT_TRUE(fallen->IsAlive());
        EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        // This core retains the saved request until the next JustDied transition; alive is not reusable.
        EXPECT_TRUE(fallen->isResurrectRequestedBy(caster->GetGUID()));
        EXPECT_FALSE(fallen->GetCorpse());
        EXPECT_EQ(fallen->GetMap(), _map.get());
        EXPECT_EQ(fallen->GetGroup(), _supportGroup.get());
        EXPECT_GT(fallen->GetHealth(), 0u);
        EXPECT_LT(fallen->GetHealth(), fallen->GetMaxHealth());
        EXPECT_GT(fallen->GetPower(POWER_MANA), 0);
        EXPECT_LT(fallen->GetPower(POWER_MANA), fallen->GetMaxPower(POWER_MANA));
        EXPECT_TRUE(SharedPveActorClaims()->Owns(owner, control.Guid));
        EXPECT_FALSE(accept.Execute(Event()));
        auto const engineDeathSequence = ai->GetDeathSequence();
        Unit::DealDamage(enemy, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        fallen->KillPlayer();
        // The native death fence advances before another AI engine transition can observe the death.
        auto nextOrigin = ReadPveDeathOrigin(*ai);
        ASSERT_TRUE(nextOrigin);
        EXPECT_EQ(ai->GetDeathSequence(), engineDeathSequence);
        EXPECT_NE(nextOrigin->NativeDeathEpoch, firstOrigin->NativeDeathEpoch);
        EXPECT_FALSE(IsPveDeathOriginCurrent(*ai, *firstOrigin));
        ai->ChangeEngine(BOT_STATE_DEAD);
        ASSERT_FALSE(fallen->IsAlive());
        EXPECT_FALSE(fallen->isResurrectRequested());
        EXPECT_FALSE(accept.Execute(Event()));
        EXPECT_FALSE(ai->DoSpecificAction("accept resurrect", Event(), true));
        EXPECT_FALSE(fallen->IsAlive());
    }

    void CheckNativeSpiritHealerCost(Player* fallen, Creature* enemy, PlayerbotAI* ai)
    {
        sObjectMgr->LoadItemTemplates();
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(6610));
        ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(6491));
        fallen->SetSkill(SKILL_CLOTH, 0, 400, 400);
        std::uint16_t destination = 0;
        ASSERT_EQ(fallen->CanEquipNewItem(EQUIPMENT_SLOT_CHEST, destination, 6610, false), EQUIP_ERR_OK);
        auto* robe = fallen->EquipNewItem(destination, 6610, true);
        ASSERT_TRUE(robe);
        struct OwnedRobe
        {
            Player* Owner;
            ~OwnedRobe() { Owner->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_CHEST, true); }
        } cleanupRobe{fallen};
        Unit::DealDamage(enemy, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        fallen->KillPlayer();
        ai->ChangeEngine(BOT_STATE_DEAD);
        fallen->BuildPlayerRepop();  // Native ghost/corpse creation in a controlled NPC-interaction scene.
        ASSERT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        ASSERT_TRUE(fallen->GetCorpse());
        ASSERT_TRUE(fallen->IsInWorld());
        fallen->DurabilityPointsLoss(robe, robe->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) / 2);
        auto const durability = robe->GetUInt32Value(ITEM_FIELD_DURABILITY);
        auto const money = fallen->GetMoney();
        ASSERT_FALSE(fallen->HasAura(15007));
        ON_CALL(*GetWorldMock(), getRate(RATE_DURABILITY_LOSS_ON_SPIRIT_RESURRECT))
            .WillByDefault(::testing::Return(25.0f));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_DEATH_SICKNESS_LEVEL)).WillByDefault(::testing::Return(11));
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        // Original NPC/template/model, supplied placement; no real graveyard spawn or return-route claim.
        NativeUkPopulation ownedNpc;
        auto healer = std::make_unique<Creature>();
        ASSERT_TRUE(healer->Create(_map->GenerateLowGuid<HighGuid::Unit>(), _map.get(), fallen->GetPhaseMask(), 6491, 0,
                                   fallen->GetPositionX() + 2.0f, fallen->GetPositionY(), fallen->GetPositionZ(),
                                   fallen->GetOrientation()));
        _map->InsertFixtureObject<Creature>(*healer);
        healer->AddToWorld();
        auto const healerGuid = healer->GetGUID();
        ownedNpc.Creatures.push_back(std::move(healer));
        ASSERT_TRUE(fallen->GetNPCIfCanInteractWith(healerGuid, UNIT_NPC_FLAG_SPIRITHEALER));
        auto* nearest = ai->GetAiObjectContext()->GetValue<GuidVector>("nearest npcs");
        nearest->Reset();
        auto const candidates = nearest->Get();
        ASSERT_NE(std::find(candidates.begin(), candidates.end(), healerGuid), candidates.end());
        auto const group = fallen->GetGroup();
        SpiritHealerAction action(ai);
        ASSERT_TRUE(action.isUseful());
        ASSERT_TRUE(action.Execute(Event()));
        ASSERT_TRUE(fallen->IsAlive());
        EXPECT_FALSE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        EXPECT_FALSE(fallen->HasCorpse());
        EXPECT_FALSE(fallen->GetCorpse());
        EXPECT_EQ(fallen->GetGroup(), group);
        EXPECT_TRUE(fallen->HasAura(15007));
        auto const loss = std::max(1u, robe->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) / 4);
        ASSERT_GT(durability, loss);
        EXPECT_EQ(robe->GetUInt32Value(ITEM_FIELD_DURABILITY), durability - loss);
        EXPECT_EQ(fallen->GetMoney(), money);
        EXPECT_FALSE(action.isUseful());
        EXPECT_FALSE(action.Execute(Event()));
    }

    void CheckNativeOwnedPartyDefense(Player* responder, Player* tank, Creature* enemy, PlayerbotAI* ai,
                                      Creature* tomb = nullptr)
    {
        ASSERT_TRUE(responder && tank && enemy && ai);
        auto raid = _map->IsRaid();
        ASSERT_TRUE(raid ? _supportPlayers.size() == 10 || _supportPlayers.size() == 25 : _supportPlayers.size() == 5);
        responder->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        tank->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        tank->Relocate(enemy->GetPositionX() + 2.0f, enemy->GetPositionY(), enemy->GetPositionZ());
        responder->GetMotionMaster()->Initialize();
        ASSERT_TRUE(PublishWorldGroupRoster(responder->GetGroup(), MonotonicNow()));
        auto roster =
            GroupRosterStore::Instance().Snapshot(responder->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster);
        PveControlFence control{42, GeneratePveId(), GeneratePveId(), 1, 1};
        PveOwnedRunFrame owner;
        owner.Control = control;
        owner.DatabaseRevision = 45;  // Supplied owner; production controller has separate real RDF coverage.
        owner.Group = responder->GetGroup()->GetGUID().GetRawValue();
        owner.ProfileId = _map->GetId();
        owner.ProfileVersion = 1;
        owner.Instance = _map->GetInstanceId();
        owner.Difficulty = static_cast<std::uint8_t>(_map->GetDifficulty());
        owner.PublishedAt = MonotonicNow();
        owner.LeaseDeadline = owner.PublishedAt + 35000;
        owner.RunAuthority = std::make_shared<std::atomic<bool>>(true);
        auto policy = std::make_shared<std::atomic<bool>>(true);
        owner.Policy = policy;
        owner.GroupAuthority = roster->Authority;
        std::vector<std::uint64_t> guids;
        std::vector<PveClaimedControl> controls;
        for (std::size_t index = 0; index < _supportPlayers.size(); ++index)
        {
            auto* member = _supportPlayers[index];
            auto* memberAi = sPlayerbotsMgr.GetLifecycleAI(member);
            ASSERT_TRUE(memberAi);
            SupportExecutionPolicy::Refresh(*memberAi);
            auto actor = CapturePveActor(member, memberAi);
            auto& state = memberAi->GetSupportState();
            auto healers = _supportPlayers.size() == 10 ? 2u : 4u;
            auto role = raid ? (index < 2             ? Role::Tank
                                : index < 2 + healers ? Role::Healer
                                                      : Role::Damage)
                             : (index == 1   ? Role::Tank
                                : index == 2 ? Role::Healer
                                             : Role::Damage);
            owner.Members.push_back(
                {actor, role, state.ControlEpoch(), state.CaptureControlAuthority(), member->GetSubGroup()});
            guids.push_back(actor.Guid);
            controls.push_back(
                {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
        }
        for (auto spell : {10u, 5740u, 16914u})
        {
            ASSERT_TRUE(sSpellMgr->GetSpellInfo(spell));
            EXPECT_TRUE(SupportExecutionPolicy::AllowLocationSpell(*ai, spell));  // No autonomous run owns the actor.
        }
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(control, guids, controls));
        struct CleanupDefense
        {
            PveControlFence Owner;
            ~CleanupDefense()
            {
                PveRunOwnershipStore::Instance().Remove(Owner);
                SharedPveActorClaims()->Release(Owner);
            }
        } cleanup{control};
        owner.PublishedAt = MonotonicNow();
        ASSERT_TRUE(PveRunOwnershipStore::Instance().Publish(owner, owner.PublishedAt));
        ASSERT_TRUE(IsPveRunWaiting(*ai));
        if (tomb)
        {
            ASSERT_FALSE(raid);
            ASSERT_FALSE(responder->IsInCombat());
            ASSERT_FALSE(tomb->IsEngagedBy(responder));
            auto* rescue = ai->GetAiObjectContext()->GetAction("attack frost tomb");
            ASSERT_TRUE(dynamic_cast<AttackFrostTombAction*>(rescue));
            ASSERT_EQ(rescue->GetTarget(), tomb);
            EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, *rescue));
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 5143, tomb));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 2812, tomb));
            auto* absent = _supportPlayers.back();
            absent->GetMapRef().unlink();
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, *rescue));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, tomb));
            absent->GetMapRef().link(_map.get(), absent);
            auto* priority = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
            priority->Set({enemy->GetGUID()});
            EXPECT_FALSE(rescue->GetTarget());
            EXPECT_FALSE(rescue->Execute(Event{}));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, tomb));
            priority->Reset();
            ASSERT_EQ(rescue->GetTarget(), tomb);
            ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("attack frost tomb"), ACTION_RESULT_OK);
            EXPECT_EQ(responder->GetVictim(), tomb);
            EXPECT_EQ(ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get(), tomb);
            EXPECT_TRUE(tank->HasAura(SPELL_FROST_TOMB, tomb->GetGUID()));
            policy->store(false);
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, *rescue));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, tomb));
            return;
        }
        MeleeAction melee(ai);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));  // An unengaged source cannot be pulled.
        ASSERT_FALSE(responder->IsInCombat());
        std::uint32_t blockedLocations = 0;
        for (auto spell : {10u, 5740u, 16914u})
        {
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, spell, nullptr));
            bool blocked = !SupportExecutionPolicy::AllowLocationSpell(*ai, spell);
            EXPECT_TRUE(blocked);
            blockedLocations += blocked ? 1u : 0u;
        }
        RecordProperty("native_owned_waiting_location_spells_rejected", blockedLocations);
        RecordProperty("native_owned_waiting_location_casts_supplied", 0);
        {
            auto mage = std::find_if(_supportPlayers.begin(), _supportPlayers.end(),
                                     [](auto* member) { return member->getClass() == CLASS_MAGE; });
            ASSERT_NE(mage, _supportPlayers.end());
            auto* guardianOwner = *mage;
            ASSERT_FALSE(guardianOwner->GetGuardianPet());
            ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(510));
            ScriptRegistry<PetScript>::InitEnabledHooksIfNeeded(PETHOOK_END);
            if (!sCreatureAIRegistry->HasItem("PetAI"))
                std::make_unique<CreatureAIFactory<PetAI>>("PetAI").release()->RegisterSelf();
            auto const* original = sSpellStore.LookupEntry(70907);
            ASSERT_TRUE(original);
            auto const* properties = sSummonPropertiesStore.LookupEntry(original->EffectMiscValueB[0]);
            ASSERT_TRUE(properties);
            Position supplied(responder->GetPositionX() + 1.0f, responder->GetPositionY(), responder->GetPositionZ());
            auto* summon = _map->SummonCreature(510, supplied, properties, 30000, guardianOwner, 70907);
            ASSERT_TRUE(summon);
            _ownedSummons.push_back(summon->GetGUID());
            auto* guardian = guardianOwner->GetGuardianPet();
            ASSERT_TRUE(guardian && guardian == summon);
            ASSERT_FALSE(guardianOwner->GetPet());
            auto* opponent = CreateTestCreature(969900 + _supportPlayers.size() + _map->GetDifficulty(), 23961,
                                                TEST_FACTION_HOSTILE_TO_ALL);
            opponent->SetEntry(23961);
            opponent->SetInWorld(false);
            opponent->ResetMap();
            opponent->SetTestMap(_map.get());
            opponent->SetInWorld(true);
            opponent->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            opponent->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            opponent->Relocate(responder->GetPositionX() + 2.0f, responder->GetPositionY(), responder->GetPositionZ());
            _map->GetObjectsStore().Insert<Creature>(opponent->GetGUID(), opponent);
            struct RestoreGuardianDefense
            {
                PlayerbotAI* Ai;
                Unit* OriginalTarget;
                TestCreature* Opponent;
                Guardian* Companion;
                Map* NativeMap;
                Map* FixtureMap;
                decltype(sPlayerbotAIConfig.BotActiveAlone) Active = sPlayerbotAIConfig.BotActiveAlone;
                bool Smart = sPlayerbotAIConfig.BotActiveAloneSmartScale;
                float Sight = sPlayerbotAIConfig.SightDistance;
                ~RestoreGuardianDefense()
                {
                    Ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(OriginalTarget);
                    Opponent->AttackStop();
                    Opponent->GetCombatManager().EndAllCombat();
                    Companion->GetCombatManager().EndAllCombat();
                    Companion->ToTempSummon()->UnSummon();
                    NativeMap->RemoveAllObjectsInRemoveList();
                    NativeMap->GetObjectsStore().Remove<Creature>(Opponent->GetGUID());
                    Opponent->SetInWorld(false);
                    Opponent->ResetMap();
                    Opponent->SetTestMap(FixtureMap);
                    sPlayerbotAIConfig.BotActiveAlone = Active;
                    sPlayerbotAIConfig.BotActiveAloneSmartScale = Smart;
                    sPlayerbotAIConfig.SightDistance = Sight;
                }
            } restore{ai, enemy, opponent, guardian, _map.get(), GetTestMap()};
            ASSERT_TRUE(responder->IsValidAttackTarget(opponent));
            ASSERT_FALSE(opponent->IsInCombat());
            ASSERT_FALSE(guardian->IsInCombat());
            ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(opponent);
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, opponent));
            sPlayerbotAIConfig.BotActiveAlone = 0;
            sPlayerbotAIConfig.BotActiveAloneSmartScale = false;
            std::uint32_t active = 0;
            for (auto kind : {ALL_ACTIVITY, REACT_ACTIVITY, PARTY_ACTIVITY, DETAILED_MOVE_ACTIVITY})
            {
                bool allowed = ai->AllowActivity(kind, true);
                EXPECT_TRUE(allowed);
                active += allowed ? 1u : 0u;
            }
            // Existing instance scheduling also keeps out-of-party work active.
            EXPECT_TRUE(ai->AllowActivity(OUT_OF_PARTY_ACTIVITY, true));
            // Separate selector input from the preceding activity observation.
            sPlayerbotAIConfig.BotActiveAlone = 100;
            sPlayerbotAIConfig.SightDistance = 60.0f;
            ASSERT_TRUE(ai->AllowActivity(ALL_ACTIVITY, true));
            opponent->EngageWithTarget(guardian);  // Supplied native contact, not autonomous aggro.
            ASSERT_TRUE(guardian->IsInCombat());
            ASSERT_TRUE(opponent->IsEngagedBy(guardian));
            auto const& threatened = guardian->GetThreatMgr().GetThreatenedByMeList();
            auto native = threatened.find(opponent->GetGUID());
            ASSERT_NE(native, threatened.end());
            ASSERT_TRUE(native->second && native->second->GetOwner() == opponent);
            std::uint32_t directPlayers = 0;
            for (auto* member : _supportPlayers)
                directPlayers += member->GetThreatMgr().GetThreatenedByMeList().contains(opponent->GetGUID()) ? 1u : 0u;
            bool actionAllowed = SupportExecutionPolicy::AllowAction(*ai, melee);
            bool spellAllowed = SupportExecutionPolicy::AllowSpell(*ai, 5143, opponent);
            EXPECT_TRUE(actionAllowed);
            EXPECT_TRUE(spellAllowed);
            AttackersValue attackers(ai);
            auto candidates = attackers.Calculate();
            bool found = std::find(candidates.begin(), candidates.end(), opponent->GetGUID()) != candidates.end();
            EXPECT_TRUE(found);
            auto discovered = [&]
            {
                auto values = attackers.Calculate();
                return std::find(values.begin(), values.end(), opponent->GetGUID()) != values.end();
            };
            guardian->SetPhaseMask(2, false);
            EXPECT_FALSE(discovered());
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, opponent));
            guardian->SetPhaseMask(1, false);
            EXPECT_TRUE(discovered());
            EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
            guardianOwner->SetPhaseMask(2, false);
            EXPECT_FALSE(discovered());
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            guardianOwner->SetPhaseMask(1, false);
            EXPECT_TRUE(discovered());
            policy->store(false, std::memory_order_release);
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, opponent));
            policy->store(true, std::memory_order_release);
            EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
            RecordProperty("native_owned_guardian_defense_phase_and_control_fences", 1);
            RecordProperty("native_owned_guardian_defense_active_kinds", active);
            RecordProperty("native_owned_guardian_defense_direct_player_threat_sources", directPlayers);
            RecordProperty("native_owned_guardian_defense_melee_allowed", actionAllowed ? 1 : 0);
            RecordProperty("native_owned_guardian_defense_spell_allowed", spellAllowed ? 1 : 0);
            RecordProperty("native_owned_guardian_defense_attacker_discovered", found ? 1 : 0);
            RecordProperty("native_owned_guardian_defense_supplied_native_contact", 1);
            RecordProperty("native_owned_guardian_defense_supplied_attacks_casts_damage", 0);
        }

        enemy->EngageWithTarget(tank);  // Explicit native party engagement input, not autonomous pull success.
        responder->CombatStop();        // Actual own threat-loss/noncombat state while the party remains attacked.
        ASSERT_TRUE(tank->IsInCombat());
        ASSERT_TRUE(enemy->IsEngagedBy(tank));
        ASSERT_FALSE(enemy->IsEngagedBy(responder));
        ASSERT_FALSE(responder->IsInCombat());
        ASSERT_EQ(ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get(), enemy);
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(5143));
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(2812));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 5143, enemy));
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 2812, enemy));  // Area damage gains no opening grant.
        tank->SetPhaseMask(2, false);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
        tank->SetPhaseMask(1, false);
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
        if (raid)
        {
            auto subgroup = tank->GetSubGroup();
            tank->GetGroupRef().setSubGroup(static_cast<std::uint8_t>((subgroup + 1) % 5));
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            tank->GetGroupRef().setSubGroup(subgroup);
            EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
            tank->GetMapRef().unlink();
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
            tank->GetMapRef().link(_map.get(), tank);
            EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
        }
        if (!raid)
        {
            auto* mage = _supportPlayers.back();
            auto* mageAi = sPlayerbotsMgr.GetLifecycleAI(mage);
            ASSERT_TRUE(mageAi && mage->getClass() == CLASS_MAGE);
            ASSERT_TRUE(IsPveRunWaiting(*mageAi));
            mage->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
            // Supplied combat against Ingvar. The caster initially stands beside
            // an idle Keleseth in another room. An explicit enemy is not an area grant.
            enemy->EngageWithTarget(mage);
            ASSERT_TRUE(mage->IsInCombat());
            for (auto spell : {122u, 42917u, 42921u, 42931u, 44457u})
            {
                ASSERT_TRUE(sSpellMgr->GetSpellInfo(spell));
                EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*mageAi, spell, enemy)) << spell;
            }
            EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(*mageAi, 42940));
            auto original = mage->GetPosition();
            mage->Relocate(responder->GetPosition());
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*mageAi, 42842, enemy));
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*mageAi, 42917, enemy));
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*mageAi, 42921, enemy));
            EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(*mageAi, 42940));
            policy->store(false, std::memory_order_release);
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*mageAi, 42917, enemy));
            policy->store(true, std::memory_order_release);
            mage->Relocate(original);
            mage->CombatStop();
        }
        ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("melee"), ACTION_RESULT_OK);
        EXPECT_EQ(responder->GetVictim(), enemy);
        EXPECT_TRUE(responder->HasUnitState(UNIT_STATE_MELEE_ATTACKING));
        enemy->EngageWithTarget(responder);  // Supplied native contact with the already owned combat source.
        ASSERT_TRUE(responder->IsInCombat());
        NewRpgStatusUpdateAction idleTransition(ai);
        NewRpgGoGrindAction grind(ai);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, idleTransition));
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, grind));
        for (auto spell : {10u, 5740u, 16914u})
            EXPECT_EQ(SupportExecutionPolicy::AllowLocationSpell(*ai, spell),
                      raid || responder->getClass() != CLASS_MAGE || spell != 10u)
                << spell;
        {
            auto* untouched =
                CreateTestCreature(969810 + _map->GetDifficulty(), enemy->GetEntry(), TEST_FACTION_HOSTILE_TO_ALL);
            untouched->SetEntry(enemy->GetEntry());
            untouched->SetInWorld(false);
            untouched->ResetMap();
            untouched->SetTestMap(_map.get());
            untouched->SetInWorld(true);
            untouched->Relocate(responder->GetPositionX() + 3.0f, responder->GetPositionY(), responder->GetPositionZ());
            _map->GetObjectsStore().Insert<Creature>(untouched->GetGUID(), untouched);
            struct RestoreUntouched
            {
                TestCreature* Probe;
                Unit* Original;
                PlayerbotAI* Ai;
                Map* NativeMap;
                Map* FixtureMap;
                ~RestoreUntouched()
                {
                    Ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(Original);
                    Probe->AttackStop();
                    Probe->GetCombatManager().EndAllCombat();
                    NativeMap->GetObjectsStore().Remove<Creature>(Probe->GetGUID());
                    Probe->SetInWorld(false);
                    Probe->ResetMap();
                    Probe->SetTestMap(FixtureMap);
                }
            } restore{untouched, enemy, ai, _map.get(), GetTestMap()};
            ASSERT_TRUE(responder->IsValidAttackTarget(untouched));
            ASSERT_FALSE(untouched->IsInCombat());
            ASSERT_FALSE(untouched->IsEngaged());
            ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(untouched);
            bool spellRejected = !SupportExecutionPolicy::AllowSpell(*ai, 5143, untouched);
            bool meleeRejected = !SupportExecutionPolicy::AllowAction(*ai, melee);
            EXPECT_TRUE(spellRejected);
            EXPECT_TRUE(meleeRejected);
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 5143, enemy));
            EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 2812, enemy));  // AoE remains a separate policy.
            EXPECT_FALSE(untouched->IsInCombat());
            if (!raid)
            {
                auto* mage = _supportPlayers.back();
                auto* mageAi = sPlayerbotsMgr.GetLifecycleAI(mage);
                auto original = mage->GetPosition();
                mage->Relocate(responder->GetPosition());
                enemy->EngageWithTarget(mage);
                ASSERT_TRUE(mage->IsInCombat());
                ASSERT_TRUE(mage->IsValidAttackTarget(untouched));
                EXPECT_TRUE(AllowPveRunWaitingSpell(*mageAi, 42917, mage));
                auto* warrior = _supportPlayers.at(3);
                auto* warriorAi = sPlayerbotsMgr.GetLifecycleAI(warrior);
                ASSERT_TRUE(warriorAi && warrior->getClass() == CLASS_WARRIOR);
                auto oldPosition = warrior->GetPosition();
                warrior->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
                warrior->Relocate(mage->GetPosition());
                enemy->EngageWithTarget(warrior);
                ASSERT_TRUE(warrior->IsInCombat());
                for (auto id : {6343u, 47502u, 47437u, 46968u})
                {
                    ASSERT_TRUE(sSpellMgr->GetSpellInfo(id));
                    EXPECT_TRUE(AllowPveRunWaitingSpell(*warriorAi, id, enemy)) << id;
                }
                ASSERT_TRUE(sSpellMgr->GetSpellInfo(47520));
                EXPECT_FALSE(AllowPveRunWaitingSpell(*warriorAi, 47520, enemy));
                // Supplied large model: outside the nominal ten-yard DBC radius, but
                // inside the core's effective source radius once reach is included.
                untouched->Relocate(mage->GetPositionX() + 15.45f, mage->GetPositionY(), mage->GetPositionZ());
                untouched->SetFloatValue(UNIT_FIELD_COMBATREACH, 6.0f);
                _map->InsertFixtureObject<Creature>(*untouched);
                EXPECT_FALSE(AllowPveRunWaitingSpell(*mageAi, 42917, mage));
                EXPECT_FALSE(AllowPveRunWaitingSpell(*mageAi, 42917, nullptr));
                EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*mageAi, 42917, enemy));
                EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*mageAi, 42842, enemy));
                EXPECT_FALSE(untouched->IsInCombat());
                untouched->RemoveFromGrid();
                EXPECT_TRUE(AllowPveRunWaitingSpell(*mageAi, 42917, mage));
                untouched->Relocate(warrior->GetPositionX() + 4, warrior->GetPositionY(), warrior->GetPositionZ());
                _map->InsertFixtureObject<Creature>(*untouched);
                for (auto id : {6343u, 47502u, 47437u, 46968u})
                    EXPECT_FALSE(AllowPveRunWaitingSpell(*warriorAi, id, enemy)) << id;
                untouched->RemoveFromGrid();
                EXPECT_FALSE(untouched->IsInCombat());
                warrior->CombatStop();
                warrior->Relocate(oldPosition);
                RecordProperty("native_uk_warrior_areas_checked", 4);
                mage->Relocate(original);
                mage->CombatStop();
            }
            RecordProperty("native_owned_combat_unengaged_npc_spell_rejected", spellRejected ? 1 : 0);
            RecordProperty("native_owned_combat_unengaged_npc_melee_rejected", meleeRejected ? 1 : 0);
            RecordProperty("native_owned_combat_supplied_contact_to_existing_enemy", 1);
            RecordProperty("native_owned_combat_supplied_unengaged_probe", 1);
            RecordProperty("native_owned_combat_probe_casts_or_attacks", 0);
        }

        responder->CombatStop();
        ASSERT_FALSE(responder->IsInCombat());
        policy->store(false, std::memory_order_release);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 5143, enemy));
        RecordProperty("native_owned_defensive_party_engagement", 1);
        RecordProperty("native_owned_defensive_observer_started_in_combat", 0);
        RecordProperty("native_owned_defensive_supplied_observer_attacks", 0);
        RecordProperty("native_owned_defensive_supplied_damage", 0);
    }

    void CheckNativeOwnedCorpseRelease(Player* fallen, Creature* enemy, Creature* boss, PlayerbotAI* ai)
    {
        ASSERT_EQ(_supportPlayers.size(), 5u);
        // Establish native NPC combat before the party death, so native wipe/evade does not
        // retire the encounter first. Its opposing faction is an explicit fixture input.
        auto const originalFaction = enemy->GetFaction();
        struct RestoreFaction
        {
            Creature* Actor;
            std::uint32_t Faction;
            ~RestoreFaction() { Actor->SetFaction(Faction); }
        } restoreFaction{enemy, originalFaction};
        enemy->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        boss->EngageWithTarget(enemy);
        ASSERT_TRUE(boss->IsInCombat());
        ASSERT_TRUE(enemy->IsInCombat());
        ASSERT_TRUE(_instance->IsEncounterInProgress());
        RecordProperty("native_owned_release_event_input", "Native NPC engagement with supplied opposing faction");
        fallen->EnvironmentalDamage(DAMAGE_FALL, fallen->GetHealth());
        ASSERT_FALSE(fallen->IsAlive());
        fallen->KillPlayer();
        ai->ChangeEngine(BOT_STATE_DEAD);
        ASSERT_TRUE(ReadPveDeathOrigin(*ai));
        AutoReleaseSpiritAction release(ai);
        PveControlFence control{42, GeneratePveId(), GeneratePveId(), 1, 1};
        std::vector<std::uint64_t> actors;
        for (auto* member : _supportPlayers)
            actors.push_back(member->GetGUID().GetRawValue());
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(control, actors));
        struct CleanupRecovery
        {
            PveControlFence Owner;
            ~CleanupRecovery()
            {
                PveRunOwnershipStore::Instance().Remove(Owner);
                SharedPveActorClaims()->Release(Owner);
            }
        } cleanup{control};
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, release));
        EXPECT_FALSE(release.isUseful());
        ASSERT_TRUE(PublishWorldGroupRoster(fallen->GetGroup(), MonotonicNow()));
        auto roster =
            GroupRosterStore::Instance().Snapshot(fallen->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster);
        PveOwnedRunFrame owner;
        owner.Control = control;
        owner.DatabaseRevision = 45;  // Supplied owner; production controller publication has separate RDF coverage.
        owner.Group = fallen->GetGroup()->GetGUID().GetRawValue();
        owner.ProfileId = 574;
        owner.ProfileVersion = 1;
        owner.Instance = _map->GetInstanceId();
        owner.Difficulty = static_cast<std::uint8_t>(_map->GetDifficulty());
        owner.PublishedAt = MonotonicNow();
        owner.LeaseDeadline = owner.PublishedAt + 35000;
        owner.RunAuthority = std::make_shared<std::atomic<bool>>(true);
        owner.Policy = std::make_shared<std::atomic<bool>>(true);
        owner.GroupAuthority = roster->Authority;
        for (std::size_t index = 0; index < _supportPlayers.size(); ++index)
        {
            auto* member = _supportPlayers[index];
            auto* memberAi = sPlayerbotsMgr.GetLifecycleAI(member);
            ASSERT_TRUE(memberAi);
            SupportExecutionPolicy::Refresh(*memberAi);
            owner.Members.push_back({CapturePveActor(member, memberAi),
                                     index == 0   ? Role::Tank
                                     : index == 1 ? Role::Healer
                                                  : Role::Damage,
                                     memberAi->GetSupportState().ControlEpoch(),
                                     memberAi->GetSupportState().CaptureControlAuthority()});
        }
        auto& store = PveRunOwnershipStore::Instance();
        ASSERT_TRUE(store.Publish(owner, owner.PublishedAt));
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));  // Ownership is not fresh native cohort recovery evidence.
        auto publish = [&]
        {
            owner.PublishedAt = MonotonicNow();
            ASSERT_TRUE(store.Publish(owner, owner.PublishedAt));
            PveRunRecoveryFrame recovery;
            recovery.Owner = owner;
            for (auto* member : _supportPlayers)
            {
                auto* memberAi = sPlayerbotsMgr.GetLifecycleAI(member);
                auto actor = CapturePveActor(member, memberAi);
                auto generation = PveReadinessStore::Instance().Request(actor, {574, 1, {}, {}}, MonotonicNow());
                PublishRequestedPveReadiness(member);  // Actual native map-side producer, including vital invalidation.
                auto current = PveReadinessStore::Instance().Read(actor, generation, MonotonicNow());
                // A vital change advances generation. Re-read under the same current query after native sampling.
                if (!current)
                {
                    generation = PveReadinessStore::Instance().Request(actor, {574, 1, {}, {}}, MonotonicNow());
                    current = PveReadinessStore::Instance().Read(actor, generation, MonotonicNow());
                }
                ASSERT_TRUE(current);
                recovery.Members.push_back(*current);
            }
            ASSERT_TRUE(store.PublishRecovery(std::move(recovery), MonotonicNow()));
        };
        ASSERT_NO_FATAL_FAILURE(publish());
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));  // The actual boss/event remains in progress.
        for (auto* member : _supportPlayers)
            member->GetCombatManager().EndAllCombat();
        ASSERT_NO_FATAL_FAILURE(publish());
        ASSERT_TRUE(_instance->IsEncounterInProgress());
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));  // Quiet players alone cannot erase a native encounter.
        boss->AI()->EnterEvadeMode();
        enemy->AI()->EnterEvadeMode();
        for (auto* member : _supportPlayers)
            member->GetCombatManager().EndAllCombat();
        ASSERT_FALSE(_instance->IsEncounterInProgress());
        ASSERT_NO_FATAL_FAILURE(publish());
        ASSERT_TRUE(CanPveOwnedCorpseRelease(*ai));
        EXPECT_TRUE(AllowPveRunWaitingAction(*ai, release));
        SpiritHealerAction healer(ai);
        SelfResurrectAction selfRes(ai);
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, healer));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, selfRes));
        enemy->SetFaction(originalFaction);
        for (std::size_t tick = 0; tick < 200 && enemy->IsInEvadeMode(); ++tick)
            enemy->Update(25);  // Actual native home movement retires evade; no Unit-state override.
        ASSERT_FALSE(enemy->IsInEvadeMode());
        ASSERT_TRUE(_supportPlayers[2]->GetCombatManager().SetInCombatWith(enemy));
        ASSERT_NO_FATAL_FAILURE(publish());
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));
        _supportPlayers[2]->GetCombatManager().EndAllCombat();
        ASSERT_NO_FATAL_FAILURE(publish());
        ASSERT_TRUE(CanPveOwnedCorpseRelease(*ai));
        ASSERT_TRUE(fallen->AddAura(72351, fallen));
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));
        EXPECT_FALSE(release.isUseful());
        fallen->RemoveAurasDueToSpell(72351);
        ASSERT_TRUE(store.RemoveRecovery(control));
        EXPECT_FALSE(CanPveOwnedCorpseRelease(*ai));
        EXPECT_FALSE(release.isUseful());
        // Eligibility only: no supplied repop/ghost/teleport or shortened native party wait.
    }

    void CheckNativeExteriorGhostGround(Player* fallen, Creature* enemy, PlayerbotAI* ai, bool owned = false)
    {
        sObjectMgr->LoadAreaTriggers();
        sObjectMgr->LoadAreaTriggerTeleports();
        auto const* entrance = sObjectMgr->GetAreaTrigger(4745);
        auto const* teleport = sObjectMgr->GetAreaTriggerTeleport(4745);
        ASSERT_TRUE(entrance);
        ASSERT_TRUE(teleport);
        ASSERT_EQ(entrance->map, 571u);
        ASSERT_EQ(teleport->target_mapId, 574u);
        Unit::DealDamage(enemy, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        fallen->KillPlayer();
        ai->ChangeEngine(BOT_STATE_DEAD);
        fallen->BuildPlayerRepop();
        ASSERT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        ASSERT_TRUE(fallen->GetCorpse());
        auto exterior = std::make_unique<NativeSupportWorldMap>(571, 0, REGULAR_DIFFICULTY, nullptr);
        auto const original = fallen->GetPosition();
        struct RestoreMap
        {
            std::function<void()> Restore;
            ~RestoreMap() { Restore(); }
        } restore{[&, original]
                  {
                      GroupSupportMgr::Instance().DestroyMap(exterior.get());
                      if (fallen->IsInWorld())
                          fallen->RemoveFromWorld();
                      if (fallen->IsInGrid())
                          fallen->RemoveFromGrid();
                      fallen->GetMapRef().unlink();
                      fallen->ResetMap();
                      fallen->SetMap(_map.get());
                      fallen->Relocate(original.GetPositionX(), original.GetPositionY(), original.GetPositionZ(),
                                       original.GetOrientation());
                      _map->InsertFixtureObject<Player>(*fallen);
                      fallen->AddToWorld();
                      fallen->GetMapRef().link(_map.get(), fallen);
                      fallen->SpawnCorpseBones(false);
                  }};
        fallen->RemoveFromWorld();
        if (fallen->IsInGrid())
            fallen->RemoveFromGrid();
        fallen->GetMapRef().unlink();
        fallen->ResetMap();
        fallen->SetMap(exterior.get());
        auto const floor = exterior->GetHeight(1, entrance->x, entrance->y, entrance->z + 10.0f, true, 30.0f);
        ASSERT_GT(floor, INVALID_HEIGHT);
        fallen->Relocate(entrance->x, entrance->y, floor, 0.0f);  // Supplied exterior scene, not worldport proof.
        exterior->InsertFixtureObject<Player>(*fallen);
        fallen->AddToWorld();
        fallen->GetMapRef().link(exterior.get(), fallen);
        ASSERT_FALSE(fallen->GetCorpse());
        ASSERT_TRUE(fallen->HasCorpse());
        ASSERT_EQ(fallen->GetCorpseLocation().GetMapId(), 574u);
        ASSERT_TRUE(exterior->GetMapCollisionData().GetMMapData().GetNavMesh());
        ASSERT_TRUE(exterior->GetMapCollisionData().GetStaticTreeSharedPtr());
        auto portal = ObservePveCorpseEntrance(*fallen);
        ASSERT_TRUE(portal);
        EXPECT_EQ(portal->Trigger, 4745u);
        EXPECT_EQ(portal->Map, 571u);
        EXPECT_EQ(portal->CorpseMap, 574u);
        EXPECT_TRUE(IsPveCorpseEntranceCurrent(*fallen, *portal));
        EXPECT_TRUE(IsAtPveCorpseEntrance(*fallen, *portal));
        auto wrongPortal = *portal;
        ++wrongPortal.CorpseMap;
        EXPECT_FALSE(IsPveCorpseEntranceCurrent(*fallen, wrongPortal));
        wrongPortal = *portal;
        wrongPortal.Exit[0] += 1.0f;
        EXPECT_FALSE(IsAtPveCorpseEntrance(*fallen, wrongPortal));
        wrongPortal = *portal;
        wrongPortal.Ground[0] += 1.0f;
        EXPECT_FALSE(IsPveCorpseEntranceCurrent(*fallen, wrongPortal));
        auto const portalPosition = fallen->GetPosition();
        fallen->Relocate(1140.255981f, -4962.872559f, 29.707806f, 0);  // Actual native World intermediate step.
        fallen->UpdatePositionData();
        auto route = ObservePveCorpseEntranceRouteStep(*fallen, *portal);
        PathGenerator corridor(fallen);
        corridor.SetUseStraightPath(true);
        corridor.SetPathLengthLimit(1200.0f);
        auto built = corridor.CalculatePath(portal->Ground[0], portal->Ground[1], portal->Ground[2], false);
        std::ostringstream routeTrace;
        routeTrace << "built=" << built << ";type=" << corridor.GetPathType() << ";points=" << corridor.GetPath().size()
                   << ";speed=" << fallen->GetSpeed(MOVE_RUN) << ";swimming=" << fallen->isSwimming()
                   << ";flying=" << fallen->IsFlying() << ";floor="
                   << exterior->GetHeight(1, fallen->GetPositionX(), fallen->GetPositionY(), fallen->GetPositionZ() + 1,
                                          true, 3);
        for (auto const& point : corridor.GetPath())
            routeTrace << " [" << point.x << ',' << point.y << ',' << point.z
                       << ";floor=" << exterior->GetHeight(1, point.x, point.y, point.z + 1, true, 3) << ']';
        if (!route && !corridor.GetPath().empty())
        {
            auto const goal = corridor.GetPath().back();
            PathGenerator complete(fallen);
            complete.SetUseStraightPath(true);
            complete.SetPathLengthLimit(1200);
            auto completeBuilt = complete.CalculatePath(goal.x, goal.y, goal.z, false);
            routeTrace << " complete=" << completeBuilt << '/' << complete.GetPathType();
            for (float distance : {30.0f, 20.0f, 10.0f, 5.0f, 2.0f, 1.0f})
            {
                auto previous = std::array{fallen->GetPositionX(), fallen->GetPositionY(), fallen->GetPositionZ()};
                float remaining = distance;
                for (auto const& point : complete.GetPath())
                {
                    auto const length = std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
                    if (length >= remaining && length > 0)
                    {
                        auto ratio = remaining / length;
                        auto x = previous[0] + (point.x - previous[0]) * ratio;
                        auto y = previous[1] + (point.y - previous[1]) * ratio;
                        auto z = previous[2] + (point.z - previous[2]) * ratio;
                        z = exterior->GetHeight(1, x, y, z + 1, true, 3);
                        PathGenerator local(fallen);
                        local.SetPathLengthLimit(80);
                        auto localBuilt = local.CalculatePath(x, y, z, false);
                        auto checked = ObservePveCorpseGroundPath(*fallen, {x, y, z});
                        routeTrace << " local=" << distance << ':' << x << ',' << y << ',' << z << ';' << localBuilt
                                   << '/' << local.GetPathType() << ";checked=" << bool(checked);
                        auto p = std::array{fallen->GetPositionX(), fallen->GetPositionY(), fallen->GetPositionZ()};
                        for (auto const& q : local.GetPath())
                        {
                            routeTrace << " {" << q.x << ',' << q.y << ',' << q.z
                                       << ";floor=" << exterior->GetHeight(1, q.x, q.y, q.z + 1, true, 3) << ";climb="
                                       << (p == std::array{q.x, q.y, q.z} ||
                                           local.IsWalkableClimb(p[0], p[1], p[2], q.x, q.y, q.z))
                                       << '}';
                            p = {q.x, q.y, q.z};
                        }
                        break;
                    }
                    remaining -= length;
                    previous = {point.x, point.y, point.z};
                }
            }
        }
        fallen->Relocate(portalPosition.GetPositionX(), portalPosition.GetPositionY(), portalPosition.GetPositionZ(),
                         portalPosition.GetOrientation());
        fallen->UpdatePositionData();
        ASSERT_TRUE(route) << routeTrace.str();
        auto const start = std::array{fallen->GetPositionX(), fallen->GetPositionY(), fallen->GetPositionZ()};
        std::optional<PveGroundPathObservation> observed;
        for (auto offset :
             {std::array{4.0f, 0.0f}, std::array{-4.0f, 0.0f}, std::array{0.0f, 4.0f}, std::array{0.0f, -4.0f}})
        {
            auto const x = start[0] + offset[0], y = start[1] + offset[1];
            auto const z = exterior->GetHeight(1, x, y, floor + 3.0f, true, 5.0f);
            if (z > INVALID_HEIGHT)
                if (auto path = ObservePveCorpseGroundPath(*fallen, {x, y, z}))
                {
                    observed = std::move(path);
                    break;
                }
        }
        ASSERT_TRUE(observed) << "native exterior ghost floor=" << floor;
        EXPECT_FALSE(ObservePveGroundPath(*fallen, observed->Destination));  // Living admission stays separate.
        SupportExecutionPolicy::Refresh(*ai);
        auto& state = ai->GetSupportState();
        auto authorization = std::make_shared<std::atomic<bool>>(true);
        auto issue = [&]
        {
            auto task = std::make_shared<PveGroundMovementTask>();
            auto& source = task->Source;
            source.Actor = CapturePveActor(fallen, ai);
            source.ControlEpoch = state.ControlEpoch();
            source.SpatialEpoch = state.SpatialEpoch();
            source.ControlAuthority = state.CaptureControlAuthority();
            source.SpatialAuthority = state.CapturePveAuthority();
            source.Authorization = authorization;
            source.MapIncarnation = PveGroundMovementMapIncarnation(*exterior);
            source.TaskId = NextPveGroundMovementTaskId(*exterior);
            source.Map = 571;
            source.Phase = fallen->GetPhaseMask();
            source.Deadline = MonotonicNow() + 5000;
            source.Purpose = PveGroundMovementPurpose::CorpseReturn;
            auto origin = ReadPveDeathOrigin(*ai);
            source.NativeDeathEpoch = origin ? origin->NativeDeathEpoch : 0;
            source.GroupGuid = fallen->GetGroup()->GetGUID().GetRawValue();
            source.CorpseMap = fallen->GetCorpseLocation().GetMapId();
            source.CorpsePosition = {fallen->GetCorpseLocation().GetPositionX(),
                                     fallen->GetCorpseLocation().GetPositionY(),
                                     fallen->GetCorpseLocation().GetPositionZ()};
            source.DeathOrigin = origin;
            return task;
        };
        fallen->GetMotionMaster()->Initialize();
        ASSERT_TRUE(IsPveSelfCorpseReturnCandidate(*ai));
        auto const activeAlone = sPlayerbotAIConfig.BotActiveAlone;
        sPlayerbotAIConfig.BotActiveAlone = 0;
        EXPECT_TRUE(ai->AllowActivity(ALL_ACTIVITY, true));
        EXPECT_TRUE(ai->AllowActivity(REACT_ACTIVITY, true));
        EXPECT_TRUE(ai->AllowActivity(DETAILED_MOVE_ACTIVITY, true));
        sPlayerbotAIConfig.BotActiveAlone = activeAlone;
        ASSERT_TRUE(PublishWorldGroupRoster(fallen->GetGroup(), MonotonicNow()));
        auto roster =
            GroupRosterStore::Instance().Snapshot(fallen->GetGroup()->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster);
        auto self = issue();
        self->Source.SelfRecovery = true;
        self->Source.SelfRecoveryRosterRevision = roster->Revision;
        self->Source.ContextAuthority = {roster->Authority};
        ASSERT_TRUE(IsPveSelfCorpseReturnContextCurrent(*ai, self->Source));
        FindCorpseAction find(ai);
        SpiritHealerAction healer(ai);
        EXPECT_TRUE(find.isUseful());  // The actual corpse is on another native map.
        EXPECT_TRUE(AllowPveRunWaitingAction(*ai, find));
        EXPECT_FALSE(AllowPveRunWaitingAction(*ai, healer));
        auto foreign = self->Source;
        ++foreign.Actor.SessionEpoch;
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, foreign));
        foreign = self->Source;
        foreign.ContextAuthority.clear();
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, foreign));
        foreign.ContextAuthority = {std::make_shared<std::atomic<bool>>(true)};
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, foreign));
        foreign = self->Source;
        ++foreign.SelfRecoveryRosterRevision;
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, foreign));
        GroupRosterStore::Instance().MarkDirty(self->Source.GroupGuid);
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, self->Source));
        ASSERT_TRUE(PublishWorldGroupRoster(fallen->GetGroup(), MonotonicNow()));
        roster = GroupRosterStore::Instance().Snapshot(self->Source.GroupGuid, MonotonicNow());
        ASSERT_TRUE(roster);
        self->Source.ContextAuthority = {roster->Authority};
        self->Source.SelfRecoveryRosterRevision = roster->Revision;
        EXPECT_TRUE(IsPveSelfCorpseReturnContextCurrent(*ai, self->Source));
        PveControlFence recoveryOwner{42, GeneratePveId(), GeneratePveId(), 1, 1};
        struct ReleaseRecoveryClaim
        {
            PveControlFence Owner;
            ~ReleaseRecoveryClaim() { SharedPveActorClaims()->Release(Owner); }
        } recoveryClaim{recoveryOwner};
        std::vector<std::uint64_t> claimed{self->Source.Actor.Guid};
        if (owned)
            for (auto* member : _supportPlayers)
                if (member != fallen)
                    claimed.push_back(member->GetGUID().GetRawValue());
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(recoveryOwner, claimed));
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, self->Source));
        EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, self));
        std::shared_ptr<PveCorpseReturnState> recovery;
        EXPECT_FALSE(ExecutePveCorpseReturn(*ai, recovery));
        if (owned)
        {
            ASSERT_EQ(_supportPlayers.size(), 5u);
            // Supplied recovery ownership isolates the map issuer. Actual controller DB/native
            // ownership publication is independently exercised by the17-case native RDF suite.
            PveOwnedRunFrame owner;
            owner.Control = recoveryOwner;
            owner.DatabaseRevision = 45;
            owner.Group = self->Source.GroupGuid;
            owner.ProfileId = 574;
            owner.ProfileVersion = 1;
            owner.Instance = _map->GetInstanceId();
            owner.PublishedAt = MonotonicNow();
            owner.LeaseDeadline = owner.PublishedAt + 35000;
            auto run = std::make_shared<std::atomic<bool>>(true);
            owner.RunAuthority = run;
            owner.Policy = std::make_shared<std::atomic<bool>>(true);
            owner.GroupAuthority = roster->Authority;
            for (std::size_t index = 0; index < _supportPlayers.size(); ++index)
            {
                auto* member = _supportPlayers[index];
                auto* memberAi = sPlayerbotsMgr.GetLifecycleAI(member);
                ASSERT_TRUE(memberAi);
                SupportExecutionPolicy::Refresh(*memberAi);
                owner.Members.push_back({CapturePveActor(member, memberAi),
                                         index == 0   ? Role::Tank
                                         : index == 1 ? Role::Healer
                                                      : Role::Damage,
                                         memberAi->GetSupportState().ControlEpoch(),
                                         memberAi->GetSupportState().CaptureControlAuthority()});
            }
            struct RemoveOwner
            {
                PveControlFence Owner;
                ~RemoveOwner() { PveRunOwnershipStore::Instance().Remove(Owner); }
            } removeOwner{owner.Control};
            auto& owners = PveRunOwnershipStore::Instance();
            ASSERT_TRUE(owners.Publish(owner, owner.PublishedAt));
            ASSERT_TRUE(IsPveOwnedCorpseReturnCandidate(*ai));
            EXPECT_TRUE(AllowPveRunWaitingAction(*ai, find));
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, healer));
            AutoReleaseSpiritAction release(ai);
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, release));
            auto directive = issue();
            directive->Source.RecoveryOwner = owner.Control;
            directive->Source.RecoveryDatabaseRevision = owner.DatabaseRevision;
            directive->Source.SelfRecoveryRosterRevision = roster->Revision;
            directive->Source.ContextAuthority = {roster->Authority, owner.RunAuthority, owner.Policy,
                                                  owner.GroupAuthority};
            ASSERT_TRUE(IsPveOwnedCorpseReturnContextCurrent(*ai, directive->Source));
            using Mutation = std::function<void(PveGroundMovementSource&)>;
            for (auto const& change :
                 std::vector<Mutation>{[](auto& value) { ++value.RecoveryOwner.AuthorityEpoch; }, [](auto& value)
                                       { ++value.RecoveryDatabaseRevision; }, [](auto& value) { ++value.GroupGuid; },
                                       [](auto& value) { ++value.Actor.SessionEpoch; }, [](auto& value)
                                       { ++value.ControlEpoch; }, [](auto& value) { ++value.DeathOrigin->Instance; },
                                       [](auto& value) { value.SelfRecovery = true; }, [](auto& value)
                                       { value.ContextAuthority[1] = std::make_shared<std::atomic<bool>>(true); }})
            {
                auto wrong = directive->Source;
                change(wrong);
                EXPECT_FALSE(IsPveOwnedCorpseReturnContextCurrent(*ai, wrong));
            }
            ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, _map->GetInstanceId(), false, DUNGEON_DIFFICULTY_NORMAL, 574));
            fallen->Relocate(1140.255981f, -4962.872559f, 29.707806f, 0);
            fallen->UpdatePositionData();
            auto next = ObservePveCorpseEntranceRouteStep(*fallen, *portal);
            ASSERT_TRUE(next);
            auto before = fallen->GetPosition();
            ASSERT_TRUE(ExecutePveCorpseReturn(*ai, recovery));
            for (std::size_t tick = 0; tick < 200; ++tick)
                fallen->Unit::Update(25);
            EXPECT_LE(fallen->GetExactDist(next->Destination[0], next->Destination[1], next->Destination[2]), 1.0f);
            EXPECT_GT(fallen->GetExactDist(before.GetPositionX(), before.GetPositionY(), before.GetPositionZ()), 0.1f);
            EXPECT_FALSE(fallen->IsAlive());
            EXPECT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
            ASSERT_TRUE(owners.Remove(owner.Control));
            EXPECT_FALSE(IsPveOwnedCorpseReturnContextCurrent(*ai, directive->Source));
            EXPECT_FALSE(AllowPveRunWaitingAction(*ai, find));
            EXPECT_FALSE(ExecutePveCorpseReturn(*ai, recovery));
            return;
        }
        EXPECT_EQ(SharedPveActorClaims()->Release(recoveryOwner), 1u);
        auto const hadStay = ai->HasStrategy("stay", BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);
        EXPECT_FALSE(IsPveSelfCorpseReturnContextCurrent(*ai, self->Source));
        if (!hadStay)
            ai->ChangeStrategy("-stay", BOT_STATE_NON_COMBAT);
        SupportExecutionPolicy::Refresh(*ai);
        auto living = issue();
        living->Source.Purpose = PveGroundMovementPurpose::LivingRun;
        EXPECT_FALSE(StartPveGroundMovement(*ai, observed->Destination, living));
        auto task = issue();  // Supplied authorization isolates the executor; no automatic recovery directive.
        ASSERT_TRUE(task->Source.DeathOrigin);
        EXPECT_EQ(task->Source.DeathOrigin->Map, 574u);
        EXPECT_EQ(task->Source.DeathOrigin->Instance, _map->GetInstanceId());
        ASSERT_TRUE(StartPveGroundMovement(*ai, observed->Destination, task));
        for (std::size_t tick = 0; tick < 200 && task->Status == PveGroundMovementStatus::Moving; ++tick)
            fallen->Unit::Update(25);
        ASSERT_EQ(task->Status, PveGroundMovementStatus::Arrived);
        EXPECT_LE(fallen->GetExactDist(observed->Destination[0], observed->Destination[1], observed->Destination[2]),
                  1.0f);
        EXPECT_FALSE(fallen->IsAlive());
        EXPECT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        EXPECT_EQ(fallen->GetCorpseLocation().GetMapId(), 574u);
        auto replay = std::make_shared<PveGroundMovementTask>(*task);
        replay->Status = PveGroundMovementStatus::Pending;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, replay));
        task = issue();
        ++task->Source.NativeDeathEpoch;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        task = issue();
        ++task->Source.CorpseMap;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        task = issue();
        task->Source.CorpsePosition[0] += 1.0f;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        task = issue();
        ++task->Source.GroupGuid;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        task = issue();
        ++task->Source.DeathOrigin->Instance;
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        task = issue();
        task->Source.DeathOrigin.reset();
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        auto entry = issue();
        entry->Source.Deadline = MonotonicNow() + 20000;
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));
        entry = issue();
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, wrongPortal, entry->Source));
        ASSERT_TRUE(fallen->AddAura(72351, fallen));
        entry = issue();
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));
        fallen->RemoveAurasDueToSpell(72351);
        entry = issue();
        NativeAdmissionHook::Allowed = false;  // Supplied native admission veto, not successful worldport proof.
        struct RestoreAdmission
        {
            ~RestoreAdmission() { NativeAdmissionHook::Allowed = true; }
        } restoreAdmission;
        auto const admissions = NativeAdmissionHook::Calls;
        auto changedDifficulty = issue();
        fallen->SetDungeonDifficulty(DUNGEON_DIFFICULTY_HEROIC);
        EXPECT_FALSE(ReadPveDeathOrigin(*ai));
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, changedDifficulty));
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, changedDifficulty->Source));
        EXPECT_EQ(NativeAdmissionHook::Calls, admissions);
        fallen->SetDungeonDifficulty(DUNGEON_DIFFICULTY_NORMAL);
        EXPECT_EQ(ReadPveDeathOrigin(*ai), entry->Source.DeathOrigin);
        ASSERT_FALSE(IsPveCorpseDestinationCurrent(*ai, *entry->Source.DeathOrigin));
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));  // Would create a new instance.
        EXPECT_EQ(NativeAdmissionHook::Calls, admissions);
        ASSERT_NO_FATAL_FAILURE(
            BindFixtureMember(0, _map->GetInstanceId() + 10, false, DUNGEON_DIFFICULTY_NORMAL, 574));
        entry = issue();
        EXPECT_FALSE(IsPveCorpseDestinationCurrent(*ai, *entry->Source.DeathOrigin));
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));  // Different native destination.
        EXPECT_EQ(NativeAdmissionHook::Calls, admissions);
        ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, _map->GetInstanceId(), false, DUNGEON_DIFFICULTY_NORMAL, 574));
        entry = issue();
        ASSERT_TRUE(IsPveCorpseDestinationCurrent(*ai, *entry->Source.DeathOrigin));
        bool reentered = true;
        NativeAdmissionHook::OnEnter = [&] { reentered = DispatchPveCorpseEntrance(*ai, *portal, entry->Source); };
        ASSERT_TRUE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));
        EXPECT_FALSE(reentered);
        EXPECT_EQ(NativeAdmissionHook::Calls, admissions + 1);
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, entry->Source));
        EXPECT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Unmanaged);
        EXPECT_EQ(NativeAdmissionHook::Calls, admissions + 1);
        EXPECT_FALSE(fallen->IsAlive());
        EXPECT_TRUE(fallen->HasPlayerFlag(PLAYER_FLAGS_GHOST));
        EXPECT_FALSE(fallen->IsBeingTeleported());
        EXPECT_EQ(fallen->GetCorpseLocation().GetMapId(), 574u);
        authorization->store(false);
        task = issue();
        EXPECT_FALSE(StartPveGroundMovement(*ai, start, task));
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, task->Source));
    }

    void CheckUkForgeSpellReferences(std::uint8_t difficulty)
    {
        using namespace PlayerbotPve;
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original spell metadata and the private native UK fixture";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 985574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto* caster = scene.Find(126047);
        auto* target = scene.Find(126048);
        ASSERT_TRUE(caster && target);
        auto level = static_cast<std::int32_t>(caster->GetLevel());
        auto const* nativeTemplate = caster->GetCreatureTemplate();
        ASSERT_TRUE(nativeTemplate);
        ASSERT_GE(level, static_cast<std::int32_t>(nativeTemplate->minlevel));
        ASSERT_LE(level, static_cast<std::int32_t>(nativeTemplate->maxlevel));
        // Controlled spell/aura references use native original actors, not forge NPC AI.
        // No ordinary combat loop, autonomous pull or weapon damage outcome is claimed here.
        auto const* enrage = sSpellMgr->GetSpellInfo(8599);
        auto const* sunder = sSpellMgr->GetSpellInfo(difficulty ? 59608 : 15572);
        auto const* cleave = sSpellMgr->GetSpellInfo(42724);
        auto const* stun = sSpellMgr->GetSpellInfo(22427);
        auto const* disarm = sSpellMgr->GetSpellInfo(6713);
        ASSERT_TRUE(enrage && sunder && cleave && stun && disarm);
        EXPECT_EQ(enrage->Effects[0].ApplyAuraName, SPELL_AURA_MOD_DAMAGE_PERCENT_DONE);
        EXPECT_EQ(enrage->Effects[1].ApplyAuraName, SPELL_AURA_MOD_MELEE_HASTE);
        EXPECT_EQ(enrage->Effects[0].CalcValue(caster), level + 9);
        EXPECT_EQ(enrage->Effects[1].CalcValue(caster), 30);
        auto beforeInterval = ObserveSupportAttackInterval(*caster, 0);
        ASSERT_TRUE(beforeInterval);
        auto* rage = caster->AddAura(enrage->Id, caster);
        ASSERT_TRUE(rage && rage->GetEffect(EFFECT_0) && rage->GetEffect(EFFECT_1));
        EXPECT_EQ(rage->GetEffect(EFFECT_0)->GetAmount(), level + 9);
        EXPECT_EQ(rage->GetEffect(EFFECT_1)->GetAmount(), 30);
        auto enragedInterval = ObserveSupportAttackInterval(*caster, 0);
        ASSERT_TRUE(enragedInterval);
        EXPECT_LT(enragedInterval->ResetIntervalMs, beforeInterval->ResetIntervalMs);
        caster->resetAttackTimer(BASE_ATTACK);
        EXPECT_EQ(static_cast<std::uint32_t>(caster->getAttackTimer(BASE_ATTACK)), enragedInterval->ResetIntervalMs);
        caster->RemoveAurasDueToSpell(enrage->Id);

        target->SetCanModifyStats(true);
        target->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, 20000.0f);
        target->SetStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, 0.0f);
        target->SetStatPctModifier(UNIT_MOD_ARMOR, BASE_PCT, 1.0f);
        target->SetStatPctModifier(UNIT_MOD_ARMOR, TOTAL_PCT, 1.0f);
        target->UpdateArmor();
        ASSERT_EQ(target->GetArmor(), 20000u);
        EXPECT_EQ(sunder->Effects[0].ApplyAuraName, SPELL_AURA_MOD_RESISTANCE);
        ASSERT_EQ(sunder->StackAmount, 5u);
        auto reduction = difficulty ? -1500 : -12 * (level - 1);
        EXPECT_EQ(sunder->Effects[0].CalcValue(caster), reduction);
        for (std::uint32_t application = 1; application <= 7; ++application)
        {
            auto stacks = std::min(application, 5u);
            auto* armor = caster->AddAura(sunder->Id, target);
            ASSERT_TRUE(armor && armor->GetEffect(EFFECT_0));
            EXPECT_EQ(armor->GetStackAmount(), stacks);
            EXPECT_EQ(armor->GetEffect(EFFECT_0)->GetAmount(), reduction * static_cast<std::int32_t>(stacks));
            EXPECT_EQ(target->GetArmor(),
                      static_cast<std::uint32_t>(20000 + reduction * static_cast<std::int32_t>(stacks)));
        }
        target->RemoveAurasDueToSpell(sunder->Id);
        EXPECT_EQ(target->GetArmor(), 20000u);

        EXPECT_EQ(cleave->Effects[0].Effect, SPELL_EFFECT_WEAPON_PERCENT_DAMAGE);
        EXPECT_EQ(cleave->Effects[0].CalcValue(caster), 150);
        EXPECT_EQ(stun->Effects[0].Effect, SPELL_EFFECT_WEAPON_DAMAGE);
        EXPECT_EQ(stun->Effects[0].CalcValue(caster), 0);
        EXPECT_EQ(stun->Effects[1].ApplyAuraName, SPELL_AURA_MOD_STUN);
        EXPECT_EQ(stun->GetDuration(), 5000);
        auto* concussion = caster->AddAura(stun->Id, target);
        ASSERT_TRUE(concussion);
        EXPECT_TRUE(target->HasUnitState(UNIT_STATE_STUNNED));
        target->RemoveAurasDueToSpell(stun->Id);
        EXPECT_FALSE(target->HasUnitState(UNIT_STATE_STUNNED));
        EXPECT_EQ(disarm->Effects[0].ApplyAuraName, SPELL_AURA_MOD_DISARM);
        EXPECT_EQ(disarm->GetDuration(), 5000);
        auto* disarmed = caster->AddAura(disarm->Id, target);
        ASSERT_TRUE(disarmed);
        EXPECT_TRUE(target->HasUnitFlag(UNIT_FLAG_DISARMED));
        target->RemoveAurasDueToSpell(disarm->Id);
        EXPECT_FALSE(target->HasUnitFlag(UNIT_FLAG_DISARMED));
        RecordProperty("native_uk_forge_reference_caster_level", level);
        RecordProperty("native_uk_forge_reference_enrage_percent", level + 9);
        RecordProperty("native_uk_forge_reference_sunder_per_stack", reduction);
        RecordProperty("native_uk_forge_reference_sunder_stack_applications", 7);
        RecordProperty("native_uk_forge_reference_weapon_damage_outcomes", 0);
        RecordProperty("native_uk_forge_reference_actual_forge_ai", 0);
    }

    void CheckUkNativeWeaponsmithCombat(std::uint8_t difficulty, bool multiTargetAvoidance = false,
                                        bool durationReduction = false)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original private native forge fixtures";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sCreatureTextMgr->LoadCreatureTexts();
        sSmartScriptMgr->LoadSmartAIFromDB();
        sObjectMgr->LoadItemTemplates();
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(25));
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 987574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto* caster = scene.Find(125906);
        ASSERT_TRUE(caster && caster->GetEntry() == 24080 && dynamic_cast<SmartAI*>(caster->AI()));
        auto events = PlayerbotPve::ObservePveUkWeaponsmithCombatEvents(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(events) << "Original Weaponsmith current SmartAI base events";
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcScheduledCasts(*caster, caster->GetPhaseMask()));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkWeaponsmithCombatEvents(*caster, 0));
        EXPECT_EQ(events->AggroTalkChancePercent, 50u);
        std::array<std::uint32_t, 3> spells{42724, 22427, 6713};
        std::array<std::uint32_t, 3> opportunityBounds{};
        for (std::size_t index = 0; index < spells.size(); ++index)
        {
            EXPECT_EQ(events->Casts[index].Input.Spell, spells[index]);
            EXPECT_EQ(events->Casts[index].CastFlags, 1u);
            auto count = PlayerbotPve::CountPveNpcScheduledCastOpportunities(events->Casts[index], 35000);
            ASSERT_TRUE(count);
            opportunityBounds[index] = *count;
        }
        _player = CreateTestPlayer(987590 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetRaceForTest(RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        auto level = std::min<std::uint32_t>(80, caster->GetLevel());
        _player->SetLevel(level);
        _player->SetSkill(SKILL_SWORDS, 0, level * 5, level * 5);
        std::uint16_t destination = 0;
        ASSERT_EQ(_player->CanEquipNewItem(EQUIPMENT_SLOT_MAINHAND, destination, 25, false), EQUIP_ERR_OK);
        ASSERT_TRUE(_player->EquipNewItem(destination, 25, true));
        ASSERT_TRUE(_player->HasMainhandWeaponForAttack());
        _player->SetMaxHealth(1000000);
        _player->SetHealth(1000000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->Relocate(caster->GetPositionX() + 1.0f, caster->GetPositionY(), caster->GetPositionZ(), 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();
        bool invalidDurationRejected = false;
        if (durationReduction)
        {
            auto* ironWill = _player->AddAura(12960, _player);
            auto* weaponChain = _player->AddAura(43588, _player);
            ASSERT_TRUE(ironWill && ironWill->GetEffect(EFFECT_1) && weaponChain && weaponChain->GetEffect(EFFECT_0));
            EXPECT_EQ(ironWill->GetEffect(EFFECT_1)->GetAmount(), -20);
            EXPECT_EQ(weaponChain->GetEffect(EFFECT_0)->GetAmount(), -50);
            auto* effect = ironWill->GetEffect(EFFECT_1);
            auto amount = effect->GetAmount();
            effect->SetAmount(-101);
            invalidDurationRejected =
                !PlayerbotPve::ObservePveUkWeaponsmithControlDurations(*caster, *_player, caster->GetPhaseMask());
            EXPECT_TRUE(invalidDurationRejected);
            effect->SetAmount(std::numeric_limits<std::int32_t>::min());
            EXPECT_FALSE(
                PlayerbotPve::ObservePveUkWeaponsmithControlDurations(*caster, *_player, caster->GetPhaseMask()));
            effect->SetAmount(amount);
        }
        auto durationInputs =
            PlayerbotPve::ObservePveUkWeaponsmithControlDurations(*caster, *_player, caster->GetPhaseMask());
        ASSERT_TRUE(durationInputs);
        EXPECT_EQ((*durationInputs)[0].CurrentPreDiminishingMaximumMs, durationReduction ? 4000u : 5000u);
        EXPECT_EQ((*durationInputs)[1].CurrentPreDiminishingMaximumMs, durationReduction ? 2500u : 5000u);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkWeaponsmithControlDurations(*caster, *_player, 0));
        auto initialHealth = _player->GetHealth();
        auto initialMana = _player->GetPower(POWER_MANA);
        auto initialTimer = caster->getAttackTimer(BASE_ATTACK);
        auto window = PlayerbotPve::ObservePveUkWeaponsmithWindow(*caster, *_player, caster->GetPhaseMask(), 35000,
                                                                  _player->GetArmor());
        ASSERT_TRUE(window);
        EXPECT_EQ(_player->GetHealth(), initialHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), initialMana);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), initialTimer);
        std::array<Creature*, 1> singleSmith{caster};
        auto smithOnly =
            PlayerbotPve::ObservePveUkForgeTankWindow(singleSmith, *_player, caster->GetPhaseMask(), 35000);
        ASSERT_TRUE(smithOnly && smithOnly->Nominal && window->NominalPhysicalStageDamage);
        EXPECT_DOUBLE_EQ(smithOnly->Nominal->PhysicalStage, *window->NominalPhysicalStageDamage);
        EXPECT_GT(smithOnly->Nominal->PhysicalStage, 0.0);
        EXPECT_LE(smithOnly->Nominal->PhysicalStage, smithOnly->PhysicalStage);
        EXPECT_DOUBLE_EQ(smithOnly->Nominal->FireStageWithCritical, 0.0);
        EXPECT_EQ(smithOnly->FireStageWithCritical, 0u);
        // A four-level gap permits crushing blows. The conditional envelope must still survive.
        _player->SetLevel(level - 4);
        auto crushing = PlayerbotPve::ObservePveUkForgeTankWindow(singleSmith, *_player, caster->GetPhaseMask(), 35000);
        _player->SetLevel(level);
        ASSERT_TRUE(crushing);
        EXPECT_GT(crushing->PhysicalStage, 0u);
        EXPECT_FALSE(crushing->Nominal);
        RecordProperty("native_forge_smith_nominal_physical_stage", std::to_string(smithOnly->Nominal->PhysicalStage));
        RecordProperty("native_forge_smith_crushing_nominal_unknown", crushing->Nominal ? 0 : 1);
        EXPECT_LE(window->MaximumActionLostMs, 35000u);
        EXPECT_LE(window->MaximumMainhandLostMs, 35000u);
        EXPECT_GE(window->MaximumMainhandLostMs, window->MaximumActionLostMs);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkWeaponsmithWindow(*caster, *_player, caster->GetPhaseMask(), 120001,
                                                                 _player->GetArmor()));
        std::array<Player*, 3> otherPlayers{};
        bool invalidAoeModifierRejected = false;
        if (multiTargetAvoidance)
        {
            _supportPlayers.push_back(_player);
            auto* all = _player->AddAura(31213, _player);
            auto* npc = _player->AddAura(32233, _player);
            ASSERT_TRUE(all && npc && all->GetEffect(EFFECT_0) && npc->GetEffect(EFFECT_0));
            EXPECT_EQ(all->GetEffect(EFFECT_0)->GetAmount(), -30);
            EXPECT_EQ(npc->GetEffect(EFFECT_0)->GetAmount(), -90);
            auto const* info = sSpellMgr->GetSpellInfo(42724);
            ASSERT_TRUE(info);
            auto raw = PlayerbotPve::ObservePveNpcSpellInput(*caster, *info);
            ASSERT_TRUE(raw && raw->WeaponPercentStage);
            auto done = PlayerbotPve::ObservePveNpcMeleeDoneStage(*caster, *_player, *info, *raw->WeaponPercentStage);
            ASSERT_TRUE(done);
            auto taken = PlayerbotPve::ObservePveNpcMeleeTakenStage(*caster, *_player, *info, *done);
            ASSERT_TRUE(taken);
            auto observed = PlayerbotPve::ObservePveUkWeaponsmithCleaveStage(*caster, *_player, *taken);
            ASSERT_TRUE(observed);
            auto* effect = all->GetEffect(EFFECT_0);
            auto amount = effect->GetAmount();
            effect->SetAmount(std::numeric_limits<std::int32_t>::min());
            invalidAoeModifierRejected = !PlayerbotPve::ObservePveUkWeaponsmithCleaveStage(*caster, *_player, *taken);
            effect->SetAmount(amount);
            EXPECT_TRUE(invalidAoeModifierRejected);
            EXPECT_EQ(PlayerbotPve::ObservePveUkWeaponsmithCleaveStage(*caster, *_player, *taken), observed);

            std::array<std::array<float, 2>, 3> offsets{{{2.5f, 0.5f}, {-2.5f, 0.0f}, {25.0f, 0.0f}}};
            for (std::size_t index = 0; index < offsets.size(); ++index)
            {
                auto* player = CreateTestPlayer(987700 + difficulty * 10 + index);
                otherPlayers[index] = player;
                player->RemoveFromWorld();
                player->ResetMap();
                player->SetMap(_map.get());
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                player->SetRaceForTest(RACE_HUMAN);
                player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
                player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
                player->SetLevel(level);
                player->SetMaxHealth(1000000);
                player->SetHealth(1000000);
                player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                player->SetObjectScale(1.0f);
                player->Relocate(caster->GetPositionX() + offsets[index][0], caster->GetPositionY() + offsets[index][1],
                                 caster->GetPositionZ(), 0.0f);
                _map->InsertFixtureObject<Player>(*player);
                player->AddToWorld();
                player->GetMapRef().link(_map.get(), player);
                ObjectAccessor::AddObject<Player>(player);
                player->GetMotionMaster()->Initialize();
                _supportPlayers.push_back(player);
            }
        }
        struct CaptureScope
        {
            explicit CaptureScope(bool candidates)
            {
                NativeEncounterCastHook::CaptureWeaponsmith = true;
                NativeEncounterCastHook::CaptureWeaponsmithCandidates = candidates;
            }
            ~CaptureScope()
            {
                NativeEncounterCastHook::CaptureWeaponsmith = false;
                NativeEncounterCastHook::CaptureWeaponsmithCandidates = false;
            }
        } capture(multiTargetAvoidance);
        NativeEncounterCastHook::WeaponsmithOutcomes.clear();
        // Supplied target placement/level/health/native weapon and initial aggro isolate original NPC AI.
        caster->SetFacingToObject(_player);  // Explicit initial formation input; AI owns later facing.
        caster->AI()->AttackStart(_player);
        ASSERT_EQ(caster->GetVictim(), _player);
        bool stunSeen = false, stunRecovered = false, disarmSeen = false, disarmRecovered = false;
        std::uint32_t maximumStunMs = 0, maximumDisarmMs = 0;
        for (std::uint32_t tick = 0; tick < 1400 && _player->IsAlive(); ++tick)
        {
            GameTime::UpdateGameTimers();
            caster->Update(25);
            _player->Unit::Update(25);
            for (auto* player : otherPlayers)
                if (player)
                {
                    player->Unit::Update(25);
                    EXPECT_FALSE(player->HasAura(22427, caster->GetGUID()));
                    EXPECT_FALSE(player->HasAura(6713, caster->GetGUID()));
                }
            if (auto* aura = _player->GetAura(22427, caster->GetGUID()))
            {
                stunSeen = true;
                EXPECT_TRUE(_player->HasUnitState(UNIT_STATE_STUNNED));
                EXPECT_GT(aura->GetDuration(), 0);
                EXPECT_LE(aura->GetMaxDuration(), (*durationInputs)[0].CurrentPreDiminishingMaximumMs);
                maximumStunMs = std::max(maximumStunMs, static_cast<std::uint32_t>(aura->GetMaxDuration()));
            }
            else if (stunSeen)
                stunRecovered = true;
            if (auto* aura = _player->GetAura(6713, caster->GetGUID()))
            {
                disarmSeen = true;
                EXPECT_TRUE(_player->HasUnitFlag(UNIT_FLAG_DISARMED));
                EXPECT_FALSE(_player->HasMainhandWeaponForAttack());
                EXPECT_GT(aura->GetDuration(), 0);
                EXPECT_LE(aura->GetMaxDuration(), (*durationInputs)[1].CurrentPreDiminishingMaximumMs);
                maximumDisarmMs = std::max(maximumDisarmMs, static_cast<std::uint32_t>(aura->GetMaxDuration()));
            }
            else if (disarmSeen && _player->HasMainhandWeaponForAttack())
                disarmRecovered = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        EXPECT_TRUE(_player->IsAlive());
        if (!multiTargetAvoidance)
            EXPECT_LE(initialHealth - _player->GetHealth(), window->ConditionalPhysicalStageDamage);

        EXPECT_TRUE(stunSeen);
        EXPECT_TRUE(stunRecovered);
        EXPECT_TRUE(disarmSeen);
        EXPECT_TRUE(disarmRecovered);
        EXPECT_EQ(maximumStunMs, (*durationInputs)[0].CurrentPreDiminishingMaximumMs);
        EXPECT_EQ(maximumDisarmMs, (*durationInputs)[1].CurrentPreDiminishingMaximumMs);
        for (std::size_t index = 0; index < spells.size(); ++index)
        {
            auto attempts =
                std::count_if(NativeEncounterCastHook::WeaponsmithOutcomes.begin(),
                              NativeEncounterCastHook::WeaponsmithOutcomes.end(), [&](auto const& value)
                              { return value.Spell == spells[index] && value.Target == _player->GetGUID(); });
            auto hits = std::count_if(NativeEncounterCastHook::WeaponsmithOutcomes.begin(),
                                      NativeEncounterCastHook::WeaponsmithOutcomes.end(),
                                      [&](auto const& value)
                                      {
                                          return value.Spell == spells[index] && value.Target == _player->GetGUID() &&
                                                 value.Completed && value.Processed && value.Miss == SPELL_MISS_NONE;
                                      });
            EXPECT_GE(attempts, 2);
            EXPECT_GE(hits, 1);
            EXPECT_LE(attempts, opportunityBounds[index]);
            RecordProperty("native_weaponsmith_spell_" + std::to_string(spells[index]) + "_attempts", attempts);
            RecordProperty("native_weaponsmith_spell_" + std::to_string(spells[index]) + "_hits", hits);
        }
        std::uint64_t cleaveDamage = 0, concussionDamage = 0;
        std::uint32_t modeledHits = 0, secondaryHits = 0, secondarySelections = 0;
        for (auto const& hit : NativeEncounterCastHook::WeaponsmithOutcomes)
        {
            if (!multiTargetAvoidance)
                EXPECT_EQ(hit.Target, _player->GetGUID());
            if (multiTargetAvoidance && hit.Spell == 42724 && hit.Completed)
            {
                EXPECT_TRUE(hit.Target == _player->GetGUID() || hit.Target == otherPlayers[0]->GetGUID());
                if (hit.Target == otherPlayers[0]->GetGUID())
                    ++secondarySelections;
            }

            if (!hit.Completed || !hit.Processed || hit.Miss != SPELL_MISS_NONE)
                continue;
            ASSERT_GE(hit.HealthBefore, hit.HealthAfter);
            auto damage = hit.HealthBefore - hit.HealthAfter;
            if (hit.Spell == 42724 || hit.Spell == 22427)
            {
                ASSERT_TRUE(hit.Taken && hit.Armor && hit.Critical) << hit.Spell;
                EXPECT_TRUE(hit.ObservationUnchanged);
                auto preMinimum = hit.Chain ? hit.Chain->Minimum : hit.Taken->Minimum;
                auto preMaximum = hit.Chain ? hit.Chain->Maximum : hit.Taken->Maximum;
                EXPECT_GE(hit.PreCriticalDamage, preMinimum);
                EXPECT_LE(hit.PreCriticalDamage, preMaximum);
                if (hit.Spell == 42724)
                {
                    ASSERT_TRUE(hit.Chain && hit.Chain->IsConsistent());
                    if (multiTargetAvoidance && hit.Target != _player->GetGUID())
                    {
                        EXPECT_EQ(hit.Target, otherPlayers[0]->GetGUID());
                        ++secondaryHits;
                    }
                    if (multiTargetAvoidance && hit.Target == _player->GetGUID())
                    {
                        EXPECT_FLOAT_EQ(hit.Chain->AllAoeMultiplier, 0.7f);
                        EXPECT_NEAR(hit.Chain->NpcAoeMultiplier, 0.1f, 0.00001f);
                    }
                }
                auto minimum = hit.CriticalHit ? hit.Critical->Minimum : hit.Armor->Minimum;
                auto maximum = hit.CriticalHit ? hit.Critical->Maximum : hit.Armor->Maximum;
                EXPECT_GE(damage, minimum) << hit.Spell;
                EXPECT_LE(damage, maximum) << hit.Spell;
                ++modeledHits;
            }
            if (hit.Spell == 42724)
            {
                EXPECT_GT(damage, 0u);
                cleaveDamage += damage;
            }
            else if (hit.Spell == 22427)
            {
                EXPECT_GT(damage, 0u);
                concussionDamage += damage;
            }
        }
        if (multiTargetAvoidance)
        {
            EXPECT_GT(secondaryHits, 0u);
            EXPECT_EQ(otherPlayers[1]->GetHealth(), otherPlayers[1]->GetMaxHealth());
            EXPECT_EQ(otherPlayers[2]->GetHealth(), otherPlayers[2]->GetMaxHealth());
            for (auto* player : otherPlayers)
            {
                EXPECT_TRUE(player->IsAlive());
                player->GetCombatManager().EndAllCombat();
            }
        }
        EXPECT_GT(cleaveDamage, 0u);
        EXPECT_GT(concussionDamage, 0u);
        RecordProperty("native_weaponsmith_original_spawn", 125906);
        RecordProperty("native_weaponsmith_caster_level", unsigned(caster->GetLevel()));
        RecordProperty("native_weaponsmith_cleave_isolated_hp", cleaveDamage);
        RecordProperty("native_weaponsmith_concussion_isolated_hp", concussionDamage);
        RecordProperty("native_weaponsmith_maximum_stun_ms", maximumStunMs);
        RecordProperty("native_weaponsmith_maximum_disarm_ms", maximumDisarmMs);
        RecordProperty("native_weaponsmith_actual_native_weapon_input", 25);
        RecordProperty("native_weaponsmith_modeled_actual_spell_hits", modeledHits);
        RecordProperty("native_weaponsmith_supplied_multi_target_avoidance", multiTargetAvoidance ? 1 : 0);
        RecordProperty("native_weaponsmith_actual_secondary_cleave_hits", secondaryHits);
        RecordProperty("native_weaponsmith_actual_secondary_cleave_selections", secondarySelections);
        RecordProperty("native_weaponsmith_tracked_native_control_players", _supportPlayers.size());
        RecordProperty("native_weaponsmith_invalid_aoe_modifier_rejected_and_restored",
                       invalidAoeModifierRejected ? 1 : 0);
        RecordProperty("native_weaponsmith_manual_npc_casts", 0);
        RecordProperty("native_weaponsmith_supplied_duration_reduction", durationReduction ? 1 : 0);
        RecordProperty("native_weaponsmith_invalid_duration_rejected_and_restored", invalidDurationRejected ? 1 : 0);
        RecordProperty("native_weaponsmith_window_mainhand_slots", window->MainhandOpportunities);
        RecordProperty("native_weaponsmith_window_nominal_mainhand_slots", window->NominalMainhandOpportunities);
        RecordProperty("native_weaponsmith_window_physical_stage_upper", window->ConditionalPhysicalStageDamage);
        RecordProperty("native_weaponsmith_window_action_lost_ms", window->MaximumActionLostMs);
        RecordProperty("native_weaponsmith_window_mainhand_lost_ms", window->MaximumMainhandLostMs);
        RecordProperty("native_weaponsmith_supplied_initial_aggro", 1);
        RecordProperty("native_weaponsmith_full_workload", 0);
        RecordProperty("native_weaponsmith_pull_permission", 0);
        caster->AttackStop();
        caster->GetCombatManager().EndAllCombat();
        _player->GetCombatManager().EndAllCombat();
    }

    void CheckUkNativeForgeAssistanceUnloadedGrid(std::uint8_t difficulty)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires the original private native forge fixture";
        auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        struct Directory
        {
            std::filesystem::path Previous = std::filesystem::current_path();
            ~Directory() { std::filesystem::current_path(Previous); }
        } directory;
        std::filesystem::current_path(assets);
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
            .WillByDefault(::testing::Return(100.0f));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY))
            .WillByDefault(::testing::Return(2000u));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_PERIOD))
            .WillByDefault(::testing::Return(3000u));
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 989574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        auto actor = std::make_unique<Creature>();
        ASSERT_TRUE(actor->LoadCreatureFromDB(125894, _map.get(), false, true));
        _map->InsertFixtureObject<Creature>(*actor);
        actor->AddToWorld();
        auto* caller = actor.get();
        scene.Creatures.push_back(std::move(actor));
        ASSERT_TRUE(dynamic_cast<SmartAI*>(caller->AI()));
        _player = CreateTestPlayer(989690 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetRaceForTest(RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(80);
        _player->SetMaxHealth(1000);
        _player->SetHealth(1000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->Relocate(caller->GetPositionX() + 1.0f, caller->GetPositionY(), caller->GetPositionZ());
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        std::set<std::pair<std::uint32_t, std::uint32_t>> missing;
        for (float dx : {-100.0f, 100.0f})
            for (float dy : {-100.0f, 100.0f})
            {
                auto coord = Acore::ComputeGridCoord(caller->GetPositionX() + dx, caller->GetPositionY() + dy);
                if (!_map->IsGridLoaded(coord))
                    missing.emplace(coord.x_coord, coord.y_coord);
            }
        ASSERT_FALSE(missing.empty());
        auto health = caller->GetHealth();
        auto timer = caller->getAttackTimer(BASE_ATTACK);
        auto mana = _player->GetPower(POWER_MANA);
        bool rejectedMissing = !PlayerbotPve::ObservePveUkForgeInitialAssistance(*caller, *_player, 1);
        EXPECT_TRUE(rejectedMissing);
        for (auto const& [x, y] : missing)
        {
            EXPECT_FALSE(_map->IsGridLoaded(GridCoord(x, y)));  // Observation cannot load object data.
            _map->EnsureGridCreated(GridCoord(x, y));
            ASSERT_TRUE(_map->IsGridCreated(GridCoord(x, y)));
            EXPECT_FALSE(_map->IsGridLoaded(GridCoord(x, y)));  // Terrain creation is still incomplete.
        }
        bool rejectedTerrain = !PlayerbotPve::ObservePveUkForgeInitialAssistance(*caller, *_player, 1);
        EXPECT_TRUE(rejectedTerrain);
        ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
            .WillByDefault(::testing::Return(0.0f));
        auto disabled = PlayerbotPve::ObservePveUkForgeInitialAssistance(*caller, *_player, 1);
        ASSERT_TRUE(disabled);
        EXPECT_TRUE(disabled->CurrentEligible.empty());
        ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
            .WillByDefault(::testing::Return(100.0f));
        for (auto const& [x, y] : missing)
            _map->SupplyEmptyFixtureObjectGrid(GridCoord(x, y));  // Explicit empty private-fixture object grids.
        auto observed = PlayerbotPve::ObservePveUkForgeInitialAssistance(*caller, *_player, 1);
        ASSERT_TRUE(observed);
        EXPECT_TRUE(observed->CurrentEligible.empty());
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
        RecordProperty("native_forge_live_proximity_missing_original_sources_rejected", 1);
        EXPECT_EQ(caller->GetHealth(), health);
        EXPECT_EQ(caller->getAttackTimer(BASE_ATTACK), timer);
        EXPECT_EQ(_player->GetHealth(), 1000u);
        EXPECT_EQ(_player->GetPower(POWER_MANA), mana);
        EXPECT_FALSE(caller->IsInCombat());
        EXPECT_FALSE(_player->IsInCombat());
        RecordProperty("native_forge_assistance_missing_object_grids", missing.size());
        RecordProperty("native_forge_assistance_missing_grid_rejected", rejectedMissing ? 1 : 0);
        RecordProperty("native_forge_assistance_terrain_only_grid_rejected", rejectedTerrain ? 1 : 0);
        RecordProperty("native_forge_assistance_disabled_empty_without_grid_load", 1);
        RecordProperty("native_forge_assistance_explicit_empty_fixture_grid_control", 1);
        RecordProperty("native_forge_assistance_grid_probe_supplied_attacks_or_casts", 0);
    }

    void CheckUkNativeGuardianProximity(NativeUkPopulation& scene, std::uint8_t difficulty)
    {
        auto* first = scene.Find(125894);
        ASSERT_TRUE(first);
        std::optional<PlayerbotPve::PveNativeEntrance> entrance;
        for (auto const* row : sLFGDungeonStore)
            if (auto const* native = sLFGMgr->GetLFGDungeon(row->ID))
                if (native->map == 574 && native->difficulty == difficulty &&
                    (native->type == lfg::LFG_TYPE_DUNGEON || native->type == lfg::LFG_TYPE_HEROIC))
                {
                    ASSERT_FALSE(entrance);
                    entrance = PlayerbotPve::CapturePveNativeEntrance({native->id, 574, difficulty});
                }
        ASSERT_TRUE(entrance);
        _player = CreateTestPlayer(989710 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetRaceForTest(RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->setPowerType(POWER_MANA);
        _player->SetMaxPower(POWER_MANA, 20000);
        _player->SetPower(POWER_MANA, 20000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        auto const& entry = entrance->Position;
        _player->Relocate(entry[0], entry[1], entry[2], entry[3]);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        auto ownerInput = PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1);
        ASSERT_TRUE(ownerInput);
        EXPECT_TRUE(ownerInput->RecipientIsPlayer);
        EXPECT_EQ(ownerInput->RecipientOwner, 0u);
        EXPECT_TRUE(std::none_of(ownerInput->OriginalForge.begin(), ownerInput->OriginalForge.end(),
                                 [](auto const& member) { return member.NativeProximityCandidate; }));
        ScriptRegistry<PetScript>::InitEnabledHooksIfNeeded(PETHOOK_END);
        if (!sCreatureAIRegistry->HasItem("PetAI"))
            std::make_unique<CreatureAIFactory<PetAI>>("PetAI").release()->RegisterSelf();
        auto const* original = sSpellStore.LookupEntry(70907);
        ASSERT_TRUE(original);
        ASSERT_EQ(original->Effect[0], SPELL_EFFECT_SUMMON);
        ASSERT_EQ(original->EffectMiscValue[0], 510);
        auto const* properties = sSummonPropertiesStore.LookupEntry(original->EffectMiscValueB[0]);
        ASSERT_TRUE(properties);
        ASSERT_EQ(properties->Category, SUMMON_CATEGORY_PET);
        Position supplied(first->GetPositionX() + 1.0f, first->GetPositionY(), first->GetPositionZ(), 0.0f);
        // Explicit native summon and separate position input, not a bot cast or following proof.
        auto* summon = _map->SummonCreature(510, supplied, properties, 30000, _player, 70907);
        ASSERT_TRUE(summon);
        _ownedSummons.push_back(summon->GetGUID());
        auto* guardian = _player->GetGuardianPet();
        ASSERT_TRUE(guardian);
        ASSERT_EQ(guardian, summon);
        ASSERT_FALSE(_player->GetPet());
        ASSERT_EQ(guardian->GetOwnerGUID(), _player->GetGUID());
        ASSERT_FALSE(guardian->IsInCombat());
        ASSERT_FALSE(_player->IsInCombat());
        auto ownerHealth = _player->GetHealth();
        auto ownerMana = _player->GetPower(POWER_MANA);
        auto guardianHealth = guardian->GetHealth();
        auto guardianTimer = guardian->getAttackTimer(BASE_ATTACK);
        auto observed = PlayerbotPve::ObservePveUkForgeInitialProximity(*guardian, 1);
        ASSERT_TRUE(observed);
        EXPECT_FALSE(observed->RecipientIsPlayer);
        EXPECT_EQ(observed->Recipient, guardian->GetGUID().GetRawValue());
        EXPECT_EQ(observed->RecipientOwner, _player->GetGUID().GetRawValue());
        EXPECT_EQ(observed->RecipientLevel, guardian->GetLevel());
        std::size_t candidates = 0;
        for (auto const& member : observed->OriginalForge)
        {
            auto* source = scene.Find(member.Source.Spawn);
            ASSERT_TRUE(source);
            EXPECT_EQ(member.NativeProximityCandidate,
                      source->HasReactState(REACT_AGGRESSIVE) && source->CanStartAttack(guardian));
            candidates += member.NativeProximityCandidate ? 1u : 0u;
        }
        EXPECT_GT(candidates, 0u);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*first, 1));  // Unowned NPC is not a recipient.
        EXPECT_EQ(_player->GetHealth(), ownerHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), ownerMana);
        EXPECT_EQ(guardian->GetHealth(), guardianHealth);
        EXPECT_EQ(guardian->getAttackTimer(BASE_ATTACK), guardianTimer);
        EXPECT_FALSE(guardian->IsInCombat());
        EXPECT_FALSE(guardian->GetVictim());
        EXPECT_FALSE(_player->IsInCombat());
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgePartyProximity(*_player, 1));
        _supportPlayers.push_back(_player);
        for (std::uint32_t index = 1; index < 5; ++index)
        {
            auto* peer = CreateTestPlayer(989720 + index);
            peer->RemoveFromWorld();
            peer->ResetMap();
            peer->SetMap(_map.get());
            peer->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            peer->SetRaceForTest(RACE_HUMAN);
            peer->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
            peer->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            peer->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
            peer->SetLevel(80);
            peer->SetMaxHealth(100000);
            peer->SetHealth(100000);
            peer->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            peer->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            peer->SetObjectScale(1.0f);
            peer->Relocate(entry[0], entry[1], entry[2], entry[3]);
            _map->InsertFixtureObject<Player>(*peer);
            peer->AddToWorld();
            peer->GetMapRef().link(_map.get(), peer);
            ObjectAccessor::AddObject<Player>(peer);
            _supportPlayers.push_back(peer);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* peer : _supportPlayers)
            peer->SetGroup(_supportGroup.get(), 0);
        auto* observer = _supportPlayers.back();
        auto sample = [&] { return PlayerbotPve::ObservePveUkForgePartyProximity(*observer, 1); };
        auto party = sample();
        ASSERT_TRUE(party);
        ASSERT_EQ(party->Recipients.size(), 6u);
        EXPECT_EQ(party->Group, _supportGroup->GetGUID().GetRawValue());
        EXPECT_EQ(party->Recipients[1].RecipientOwner, _player->GetGUID().GetRawValue());
        EXPECT_EQ(party->Recipients[1].Recipient, guardian->GetGUID().GetRawValue());
        ASSERT_EQ(party->CurrentCandidates.size(), candidates);
        std::vector<std::uint32_t> expected;
        for (auto const& member : observed->OriginalForge)
            if (member.NativeProximityCandidate)
                expected.push_back(member.Source.Spawn);
        auto* second = _map->SummonCreature(510, supplied, properties, 30000, observer, 70907);
        ASSERT_TRUE(second);
        _ownedSummons.push_back(second->GetGUID());
        auto combined = sample();
        ASSERT_TRUE(combined);
        ASSERT_EQ(combined->Recipients.size(), 7u);
        EXPECT_EQ(combined->Recipients.back().Recipient, second->GetGUID().GetRawValue());
        ASSERT_EQ(combined->CurrentCandidates.size(), expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index)
            EXPECT_EQ(combined->CurrentCandidates[index].Spawn, expected[index]);
        EXPECT_EQ(std::count_if(combined->Recipients.back().OriginalForge.begin(),
                                combined->Recipients.back().OriginalForge.end(),
                                [](auto const& member) { return member.NativeProximityCandidate; }),
                  candidates);
        guardian->SetPhaseMask(2, false);
        EXPECT_FALSE(sample());
        guardian->SetPhaseMask(1, false);
        _supportPlayers[2]->GetMapRef().unlink();
        EXPECT_FALSE(sample());
        _supportPlayers[2]->GetMapRef().link(_map.get(), _supportPlayers[2]);
        auto pet = _player->GetPetGUID();
        _player->SetPetGUID(ObjectGuid::Empty);
        EXPECT_FALSE(sample());
        auto stale = ObjectGuid::Create<HighGuid::Unit>(510, 990000);
        _player->SetPetGUID(stale);
        EXPECT_FALSE(EncounterHelpers::FindNativeMainGuardian(*_player));
        EXPECT_FALSE(sample());
        EXPECT_EQ(_player->GetPetGUID(), stale);
        _player->SetPetGUID(second->GetGUID());
        EXPECT_FALSE(EncounterHelpers::FindNativeMainGuardian(*_player));
        EXPECT_FALSE(sample());
        _player->SetPetGUID(pet);
        EXPECT_EQ(EncounterHelpers::FindNativeMainGuardian(*_player), guardian);
        ASSERT_TRUE(sample());
        EXPECT_FALSE(guardian->IsInCombat());
        EXPECT_FALSE(second->IsInCombat());
        // Supplied corpse and timer exercise accounting independently of real combat.
        auto* stationary = scene.Find(125910);
        ASSERT_TRUE(stationary && stationary->GetEntry() == 24080);
        ASSERT_EQ(stationary->GetDefaultMovementType(), IDLE_MOTION_TYPE);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgePatrolLeg(*stationary));
        ASSERT_EQ(observed->OriginalForge.size(), 17u);
        EXPECT_EQ(observed->OriginalForge.back().Source.Spawn, 125910u);
        auto* fallen = scene.Find(125906);
        ASSERT_TRUE(fallen);
        GameTime::UpdateGameTimers();
        fallen->SetHealth(0);
        fallen->setDeathState(DeathState::Corpse);
        fallen->SetRespawnTime(0);
        EXPECT_FALSE(sample());
        fallen->SetRespawnTime(1);
        EXPECT_FALSE(sample());
        fallen->SetRespawnTime(600);
        auto after = sample();
        ASSERT_TRUE(after);
        ASSERT_EQ(after->Recipients.size(), combined->Recipients.size());
        for (auto const& recipient : after->Recipients)
        {
            EXPECT_EQ(recipient.OriginalForge.size(), 16u);
            ASSERT_EQ(recipient.Respawns.size(), 1u);
            EXPECT_EQ(recipient.Respawns.front().Source.Spawn, 125906u);
        }
        EXPECT_TRUE(std::none_of(after->CurrentCandidates.begin(), after->CurrentCandidates.end(),
                                 [](auto const& member) { return member.Spawn == 125906; }));
        fallen->SetPhaseMask(2, false);
        EXPECT_FALSE(sample());
        fallen->SetPhaseMask(1, false);
        RecordProperty("native_forge_supplied_corpse_pending", 125906);
        RecordProperty("native_forge_party_proximity_recipients", combined->Recipients.size());
        RecordProperty("native_forge_party_proximity_unique_candidates", combined->CurrentCandidates.size());
        RecordProperty("native_forge_party_proximity_incomplete_rejected", 1);
        RecordProperty("native_forge_guardian_proximity_sources", observed->OriginalForge.size());
        RecordProperty("native_forge_guardian_proximity_candidates", candidates);
        RecordProperty("native_forge_guardian_proximity_level", observed->RecipientLevel);
        RecordProperty("native_forge_guardian_owner_proximity_candidates", 0);
        RecordProperty("native_forge_guardian_native_main_guardian_without_pet_pointer", 1);
        RecordProperty("native_forge_guardian_proximity_supplied_summon_and_position", 1);
        RecordProperty("native_forge_guardian_proximity_supplied_attacks_or_casts", 0);
        RecordProperty("native_forge_guardian_proximity_actual_follow_arrival", 0);
    }

    void CheckUkNativeForgeAssistanceScene(NativeUkPopulation& scene, std::uint8_t difficulty, bool disabled,
                                           bool proximity = false)
    {
        float radius = disabled ? 0.0f : 10.0f;
        ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
            .WillByDefault(::testing::Return(radius));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY))
            .WillByDefault(::testing::Return(2000u));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_PERIOD))
            .WillByDefault(::testing::Return(3000u));
        auto* first = scene.Find(125894);
        ASSERT_TRUE(first && dynamic_cast<SmartAI*>(first->AI()));
        std::vector<Creature*> forge;
        for (std::uint32_t spawn = 125894; spawn <= 125910; ++spawn)
        {
            auto* creature = scene.Find(spawn);
            ASSERT_TRUE(creature);
            ASSERT_TRUE(creature->IsAlive());
            ASSERT_FALSE(creature->IsInCombat());
            ASSERT_FALSE(creature->IsEngaged());
            ASSERT_FALSE(creature->GetCharmerOrOwnerGUID());
            forge.push_back(creature);
        }
        _player = CreateTestPlayer(988690 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetRaceForTest(RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(proximity ? 80u : std::min<std::uint32_t>(80, first->GetLevel()));
        _player->SetMaxHealth(10000000);  // Supplied observation recipient, no party/capacity claim.
        _player->SetHealth(10000000);
        _player->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, 20000.0f);
        _player->UpdateArmor();
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->Relocate(first->GetPositionX() + 1.0f, first->GetPositionY(), first->GetPositionZ(), 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();
        std::set<std::uint32_t> initialCandidates;
        for (auto const& candidate : scene.Creatures)
            if (candidate.get() != first && candidate->CanAssistTo(first, _player) &&
                first->IsWithinDistInMap(candidate.get(), radius, true, false, false) &&
                first->IsWithinLOSInMap(candidate.get()))
                initialCandidates.insert(candidate->GetSpawnId());
        if (disabled)
            ASSERT_TRUE(initialCandidates.empty());
        else
            ASSERT_EQ(initialCandidates, (std::set<std::uint32_t>{125908}));
        auto observedHealth = _player->GetHealth();
        auto observedMana = _player->GetPower(POWER_MANA);
        auto observedArmor = _player->GetArmor();
        std::vector<std::int32_t> observedTimers;
        for (auto* creature : forge)
            observedTimers.push_back(creature->getAttackTimer(BASE_ATTACK));
        auto input = PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask());
        ASSERT_TRUE(input);
        std::set<std::uint32_t> observedProximity;
        if (proximity)
        {
            auto observed = PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1);
            ASSERT_TRUE(observed);
            ASSERT_EQ(observed->OriginalForge.size(), 17u);
            EXPECT_EQ(observed->Recipient, _player->GetGUID().GetRawValue());
            EXPECT_EQ(observed->RecipientLevel, 80u);
            EXPECT_TRUE(observed->RecipientIsPlayer);
            EXPECT_EQ(observed->RecipientOwner, 0u);
            EXPECT_EQ(observed->Instance, _map->GetInstanceId());
            for (auto const& member : observed->OriginalForge)
            {
                auto* source = scene.Find(member.Source.Spawn);
                ASSERT_TRUE(source);
                EXPECT_EQ(member.Source.Guid, source->GetGUID().GetRawValue());
                EXPECT_EQ(member.Source.Level, source->GetLevel());
                EXPECT_FLOAT_EQ(member.NativeAggroRadius, source->GetAggroRange(_player));
                EXPECT_FLOAT_EQ(member.CombatDistance, source->m_CombatDistance);
                if (member.NativeProximityCandidate)
                    observedProximity.insert(member.Source.Spawn);
            }
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 0));
            for (float invalid : {-1.0f, std::numeric_limits<float>::quiet_NaN()})
            {
                ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_AGGRO)).WillByDefault(::testing::Return(invalid));
                EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
            }
            ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_AGGRO)).WillByDefault(::testing::Return(0.0f));
            auto disabledProximity = PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1);
            ASSERT_TRUE(disabledProximity);
            EXPECT_TRUE(std::none_of(disabledProximity->OriginalForge.begin(), disabledProximity->OriginalForge.end(),
                                     [](auto const& member) { return member.NativeProximityCandidate; }));
            ON_CALL(*GetWorldMock(), getRate(RATE_CREATURE_AGGRO)).WillByDefault(::testing::Return(1.0f));
            auto originalPhase = forge.back()->GetPhaseMask();
            forge.back()->SetPhaseMask(2, false);
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
            forge.back()->SetPhaseMask(originalPhase, false);
            ASSERT_TRUE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
            RecordProperty("native_forge_live_proximity_sources", observed->OriginalForge.size());
            RecordProperty("native_forge_live_proximity_candidates", observedProximity.size());
            RecordProperty("native_forge_live_proximity_invalid_rate_phase_rejected", 1);
            RecordProperty("native_forge_live_proximity_disabled_rate_known_empty", 1);
        }
        EXPECT_EQ(input->Caller.Guid, first->GetGUID().GetRawValue());
        EXPECT_EQ(input->Caller.Spawn, 125894u);
        EXPECT_EQ(input->Recipient, _player->GetGUID().GetRawValue());
        EXPECT_EQ(input->Instance, _map->GetInstanceId());
        EXPECT_EQ(input->Radius, radius);
        EXPECT_EQ(input->DelayMs, 2000u);
        EXPECT_EQ(input->PeriodMs, 3000u);
        EXPECT_LE(input->Visited, PlayerbotPve::PveUkForgeAssistanceInput::MaximumVisited);
        std::set<std::uint32_t> copiedCandidates;
        for (auto const& candidate : input->CurrentEligible)
            copiedCandidates.insert(candidate.Spawn);
        EXPECT_EQ(copiedCandidates, initialCandidates);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, 0));
        for (float invalid : {-1.0f, 101.0f, std::numeric_limits<float>::quiet_NaN()})
        {
            ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
                .WillByDefault(::testing::Return(invalid));
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        }
        ON_CALL(*GetWorldMock(), getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS))
            .WillByDefault(::testing::Return(radius));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY))
            .WillByDefault(::testing::Return(120001u));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_DELAY))
            .WillByDefault(::testing::Return(2000u));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_PERIOD))
            .WillByDefault(::testing::Return(120001u));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_PERIOD))
            .WillByDefault(::testing::Return(3000u));
        ASSERT_TRUE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        EXPECT_EQ(_player->GetHealth(), observedHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), observedMana);
        EXPECT_EQ(_player->GetArmor(), observedArmor);
        for (std::size_t index = 0; index < forge.size(); ++index)
            EXPECT_EQ(forge[index]->getAttackTimer(BASE_ATTACK), observedTimers[index]);
        RecordProperty("native_forge_assistance_live_input_candidates", input->CurrentEligible.size());
        RecordProperty("native_forge_assistance_live_input_visited", input->Visited);
        RecordProperty("native_forge_assistance_live_invalid_config_rejected", 1);
        {
            NativeUkPopulation ambiguous;
            auto duplicate = std::make_unique<Creature>();
            ASSERT_TRUE(duplicate->LoadCreatureFromDB(125894, _map.get(), false, true));
            _map->InsertFixtureObject<Creature>(*duplicate);
            duplicate->AddToWorld();
            ASSERT_NE(duplicate->GetGUID(), first->GetGUID());
            ambiguous.Creatures.push_back(std::move(duplicate));
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
            if (proximity)
                EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
        }
        ASSERT_TRUE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        RecordProperty("native_forge_assistance_live_ambiguous_source_rejected_and_restored", 1);
        std::map<std::uint32_t, std::uint32_t> firstContact, directContact;
        std::set<std::uint32_t> initialDirect;
        std::uint32_t visibilityNotifications = 0;
        auto notify = [&](std::uint32_t elapsed)
        {
            for (auto* creature : forge)
            {
                bool engaged = creature->IsEngaged() || creature->IsInCombat();
                creature->AI()->MoveInLineOfSight_Safe(_player);  // Supplied native visibility notification only.
                ++visibilityNotifications;
                if (!engaged && (creature->IsEngaged() || creature->IsInCombat()))
                {
                    directContact.try_emplace(creature->GetSpawnId(), elapsed);
                    firstContact.try_emplace(creature->GetSpawnId(), elapsed);
                }
            }
        };
        if (proximity)
        {
            for (auto* creature : forge)
                if (creature->HasReactState(REACT_AGGRESSIVE) && creature->CanStartAttack(_player))
                    initialDirect.insert(creature->GetSpawnId());
            ASSERT_GE(initialDirect.size(), 2u);
            EXPECT_EQ(observedProximity, initialDirect);
            RecordProperty("native_forge_proximity_native_aggro_rate",
                           std::to_string(sWorld->getRate(RATE_CREATURE_AGGRO)));
            for (auto* creature : forge)
            {
                auto prefix = "native_forge_proximity_source_" + std::to_string(creature->GetSpawnId());
                RecordProperty(prefix + "_level", static_cast<std::uint32_t>(creature->GetLevel()));
                RecordProperty(prefix + "_initial_aggro_range", std::to_string(creature->GetAggroRange(_player)));
            }
            notify(0);
            std::set<std::uint32_t> entered;
            for (auto const& [spawn, at] : directContact)
                entered.insert(spawn);
            EXPECT_EQ(entered, initialDirect);
        }
        else
        {
            firstContact.emplace(125894, 0);
            first->AI()->AttackStart(_player);  // Only supplied initial aggro in the assistance-only controls.
        }
        ASSERT_TRUE(first->IsEngaged());
        if (proximity)
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialProximity(*_player, 1));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeInitialAssistance(*first, *_player, _player->GetPhaseMask()));
        for (std::uint32_t tick = 0; tick < 2400 && _player->IsAlive(); ++tick)
        {
            auto elapsed = (tick + 1u) * 25u;
            GameTime::UpdateGameTimers();
            if (proximity)
                notify(elapsed);
            for (auto* creature : forge)
                creature->Update(25);  // Native delayed callbacks, periodic search, own AI/chase/patrol.
            _player->Unit::Update(25);
            _map->MoveAllCreaturesInMoveList();
            for (auto const& creature : scene.Creatures)
                if (creature->IsEngaged() || creature->IsInCombat())
                {
                    ASSERT_GE(creature->GetSpawnId(), 125894u) << "Unexpected outside-forge source";
                    ASSERT_LE(creature->GetSpawnId(), 125910u) << "Unexpected outside-forge source";
                    firstContact.try_emplace(creature->GetSpawnId(), elapsed);
                    if (auto* victim = creature->GetVictim())
                        EXPECT_EQ(victim, _player);
                }
        }
        ASSERT_TRUE(_player->IsAlive());
        if (proximity)
        {
            EXPECT_GE(firstContact.size(), initialDirect.size());
            if (disabled)
                EXPECT_EQ(firstContact.size(), directContact.size());
        }
        else if (disabled)
            EXPECT_EQ(firstContact.size(), 1u);
        else
        {
            ASSERT_TRUE(firstContact.contains(125908));
            EXPECT_GE(firstContact.at(125908), 2000u);
            EXPECT_LE(firstContact.at(125908), 2050u);
        }
        std::uint32_t laterRecruits = 0;
        for (auto const& [spawn, at] : firstContact)
        {
            if (spawn != 125894 && !initialCandidates.contains(spawn) && !directContact.contains(spawn))
            {
                EXPECT_GT(at, proximity ? 0u : 2000u);
                ++laterRecruits;
            }
            RecordProperty("native_forge_assistance_spawn_" + std::to_string(spawn) + "_first_contact_ms", at);
        }
        if (disabled)
            EXPECT_EQ(laterRecruits, 0u);
        else if (!proximity)
            EXPECT_GT(laterRecruits, 0u);
        RecordProperty("native_forge_assistance_original_sources_observed", forge.size());
        RecordProperty("native_forge_assistance_initial_candidates", initialCandidates.size());
        RecordProperty("native_forge_assistance_actual_engaged_sources", firstContact.size());
        RecordProperty("native_forge_assistance_later_recruits", laterRecruits);
        RecordProperty("native_forge_assistance_supplied_radius", disabled ? 0 : 10);
        RecordProperty("native_forge_assistance_disabled_control", disabled ? 1 : 0);
        RecordProperty("native_forge_assistance_supplied_delay_ms", 2000);
        RecordProperty("native_forge_assistance_supplied_period_ms", 3000);
        RecordProperty("native_forge_assistance_supplied_initial_aggro", proximity ? 0 : 1);
        RecordProperty("native_forge_proximity_enabled", proximity ? 1 : 0);
        RecordProperty("native_forge_proximity_recipient_level", static_cast<std::uint32_t>(_player->GetLevel()));
        RecordProperty("native_forge_proximity_initial_native_candidates", initialDirect.size());
        RecordProperty("native_forge_proximity_actual_direct_contacts", directContact.size());
        RecordProperty("native_forge_proximity_supplied_visibility_notifications", visibilityNotifications);
        for (auto const& [spawn, at] : directContact)
            RecordProperty("native_forge_proximity_spawn_" + std::to_string(spawn) + "_first_contact_ms", at);
        RecordProperty("native_forge_assistance_manual_npc_casts_or_movement", 0);
        RecordProperty("native_forge_assistance_simulated_ms", 60000);
        RecordProperty("native_forge_assistance_full_map_npc_update", 0);
        RecordProperty("native_forge_assistance_exact_future_cohort", 0);
        RecordProperty("native_forge_assistance_pull_permission", 0);
        for (auto* creature : forge)
        {
            creature->AttackStop();
            creature->GetCombatManager().EndAllCombat();
        }
        _player->GetCombatManager().EndAllCombat();
    }

    void CheckUkDrakePickup(Creature* drake, Creature* handler, Player* hunter, Player* rogue)
    {
        // The fixture's original first slot is the assigned warrior tank.
        // Leave the hunter human while the AI protects the live victim.
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        hunter->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        sPlayerbotsMgr.AddPlayerbotData(_player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
        auto* tank = _supportAis.back().get();
        ASSERT_TRUE(tank);
        tank->ClearStrategies(BOT_STATE_COMBAT);
        tank->ChangeStrategy("+tank", BOT_STATE_COMBAT);
        if (!_player->HasActiveSpell(355))
        {
            ASSERT_TRUE(_player->addSpell(355, SPEC_MASK_ALL, true));
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        auto* pickup = tank->GetAiObjectContext()->GetAction("uk drake pickup");
        auto* trigger = tank->GetAiObjectContext()->GetTrigger("uk loose drake hall");
        auto* current = tank->GetAiObjectContext()->GetValue<Unit*>("current target");
        auto* order = tank->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
        struct Cleanup
        {
            std::function<void()> Restore;
            ~Cleanup() { Restore(); }
        } cleanup{[&]
                  {
                      hunter->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                      _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                      order->Reset();
                      current->Set(nullptr);
                      for (auto* enemy : {drake, handler})
                      {
                          enemy->InterruptNonMeleeSpells(true);
                          enemy->AttackStop();
                          enemy->GetCombatManager().EndAllCombat();
                      }
                  }};
        ASSERT_TRUE(dynamic_cast<UkDrakePickupAction*>(pickup));
        ASSERT_TRUE(dynamic_cast<UkDrakeLooseTrigger*>(trigger));
        EXPECT_EQ(pickup->GetSupportSpellId(), 355u);
        current->Set(drake);
        EXPECT_FALSE(pickup->GetTarget());
        drake->GetThreatMgr().AddThreat(_player, 100.0f);
        ASSERT_TRUE(drake->Attack(_player, true));
        drake->GetThreatMgr().Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        ASSERT_EQ(drake->GetThreatMgr().GetLastVictim(), _player);
        EXPECT_FALSE(trigger->IsActive());
        handler->GetThreatMgr().AddThreat(rogue, 500.0f);
        ASSERT_TRUE(handler->Attack(rogue, true));
        ASSERT_EQ(handler->GetVictim(), rogue);
        handler->GetThreatMgr().Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        ASSERT_EQ(handler->GetThreatMgr().GetLastVictim(), rogue);
        EXPECT_EQ(pickup->GetTarget(), handler);
        EXPECT_EQ(current->Get(), drake);
        drake->AttackStop();
        drake->GetThreatMgr().AddThreat(hunter, 1000.0f);
        ASSERT_TRUE(drake->Attack(hunter, true));
        ASSERT_EQ(drake->GetVictim(), hunter);
        ASSERT_EQ(drake->GetThreatMgr().GetLastVictim(), _player);
        EXPECT_EQ(pickup->GetTarget(), handler);
        drake->GetThreatMgr().Update(ThreatManager::THREAT_UPDATE_INTERVAL);
        ASSERT_EQ(drake->GetThreatMgr().GetLastVictim(), hunter);
        EXPECT_TRUE(trigger->IsActive());
        EXPECT_EQ(pickup->GetTarget(), drake);
        order->Set({handler->GetGUID()});
        EXPECT_FALSE(pickup->Execute(Event{}));
        order->Reset();
        EXPECT_EQ(drake->GetVictim(), hunter);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(pickup->GetTarget());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ASSERT_TRUE(_supportGroup->SetFixtureMemberFlags(rogue->GetGUID(), MEMBER_FLAG_MAINTANK));
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        EXPECT_FALSE(pickup->GetTarget());

        // Return the tank assignment to the warrior. Supply a defensive stance and hit
        // budget for this deterministic success case, never the taunt aura or transfer.
        ASSERT_TRUE(_supportGroup->SetFixtureMemberFlags(rogue->GetGUID(), 0));
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        _player->SetShapeshiftForm(FORM_DEFENSIVESTANCE);
        _player->m_modSpellHitChance = 17.0f;
        _player->SetFacingToObject(drake);
        _player->SetSelection(handler->GetGUID());
        auto& threat = drake->GetThreatMgr();
        auto original = threat.GetThreat(hunter, true);
        ASSERT_GT(original, threat.GetThreat(_player, true));
        ASSERT_EQ(pickup->GetTarget(), drake);
        ASSERT_TRUE(pickup->isPossible());
        ASSERT_TRUE(pickup->Execute(Event{}));
        _player->m_Events.Update(1);
        NativeSupportSpellTick::Update(*_player, 1);
        ASSERT_TRUE(drake->HasAura(355, _player->GetGUID()));
        EXPECT_FALSE(handler->HasAura(355, _player->GetGUID()));
        EXPECT_EQ(threat.GetCurrentVictim(), _player);
        EXPECT_GE(threat.GetThreat(_player, true), original);
        EXPECT_EQ(threat.GetThreat(hunter, true), original);
        EXPECT_EQ(_player->GetTarget(), handler->GetGUID());
        EXPECT_EQ(current->Get(), drake);
        EXPECT_FALSE(pickup->GetTarget());
        EXPECT_GT(_player->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(355)), 0u);
        RecordProperty("native_drake_pickup_spell", 355);
    }

    void CheckUkDrakeHall(NativeUkPopulation& scene, std::uint8_t difficulty)
    {
        // Original active rows (event/pool rows already excluded by NativeUkPopulation).
        for (auto spawn : {125948u, 125949u, 125950u, 125951u, 125953u, 1971380u})
        {
            auto* drake = scene.Find(spawn);
            ASSERT_TRUE(drake) << spawn;
            EXPECT_EQ(drake->GetEntry(), 24083u);
            EXPECT_EQ(drake->GetScriptName(), "npc_enslaved_proto_drake");
        }
        for (auto spawn : {1971381u, 1971382u, 1971383u, 1971384u, 1971385u})
        {
            auto* handler = scene.Find(spawn);
            ASSERT_TRUE(handler) << spawn;
            EXPECT_EQ(handler->GetEntry(), 24082u);
            EXPECT_EQ(handler->GetAIName(), "SmartAI");
        }
        auto* drake = scene.Find(125953);
        auto* handler = scene.Find(1971381);
        auto* breath = sSpellMgr->GetSpellInfo(50653);
        ASSERT_TRUE(breath);
        EXPECT_EQ(breath->CalcCastTime(drake), 0u);
        EXPECT_FLOAT_EQ(breath->Effects[EFFECT_0].CalcRadius(drake), 15.0f);
        drake->SetOrientation(0.0f);
        for (unsigned i = 0; i < 3; ++i)
        {
            auto* actor = CreateTestPlayer(989950 + difficulty * 3 + i);
            actor->RemoveFromWorld();
            actor->ResetMap();
            actor->SetMap(_map.get());
            actor->GetSession()->SetSessionOrigin(i ? SessionOrigin::Headless : SessionOrigin::HumanClient);
            actor->SetRaceForTest(RACE_HUMAN);
            actor->SetByteValue(UNIT_FIELD_BYTES_0, 1, i == 1 ? CLASS_HUNTER : i ? CLASS_ROGUE : CLASS_WARRIOR);
            actor->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            actor->SetLevel(80);
            actor->SetMaxHealth(100000);
            actor->SetHealth(100000);
            actor->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            actor->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            actor->SetObjectScale(1.0f);
            actor->Relocate(drake->GetPositionX() + (i == 1 ? 15.0f : 2.0f), drake->GetPositionY(),
                            drake->GetPositionZ(), 0.0f);
            _map->InsertFixtureObject<Player>(*actor);
            actor->AddToWorld();
            actor->GetMapRef().link(_map.get(), actor);
            ObjectAccessor::AddObject<Player>(actor);
            actor->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(actor);
        }
        _player = static_cast<TestPlayer*>(_supportPlayers.front());
        if (difficulty == DUNGEON_DIFFICULTY_NORMAL && std::getenv("PLAYERBOTS_NATIVE_UK_DRAKE_DAMAGE_TEST"))
        {
            ASSERT_TRUE(IsPveUnriddenUkDrake(*drake));
            EXPECT_FALSE(IsPveUnriddenUkDrake(*scene.Find(1971380)));
            EXPECT_FALSE(IsPveUkForgeDamageSource(*drake, 1));
            EXPECT_FALSE(IsPveUkDrakeDamageSource(*handler, 2));
            auto stage = ObservePveUkDrakeStage(*drake, *_player, 1, 35000, true);
            ASSERT_TRUE(stage);
            EXPECT_EQ(stage->Events.Breaths, 3u);
            EXPECT_EQ(stage->Events.Knocks, 5u);
            EXPECT_EQ(stage->Events.RendTicks, 11u);
            EXPECT_GT(stage->RendBase, 43u * 11u);
            EXPECT_GT(stage->FireStage, 0u);
            EXPECT_GT(stage->WhiteStage, 0u);
            EXPECT_GT(stage->RageSwingOpportunities, stage->SwingOpportunities);
            auto beforeWall = _player->GetPosition();
            auto wall = ObservePveUkDrakeWall(*_player, *drake, *stage);
            EXPECT_NE(wall.Reason, "not-probed");
            EXPECT_EQ(bool(wall.Rear), wall.Reason == "wall-clipped");
            if (wall.Rear)
            {
                EXPECT_EQ(wall.Lanes, 5u);
                EXPECT_LT(_player->GetExactDist((*wall.Rear)[0], (*wall.Rear)[1], (*wall.Rear)[2]), 14.5f);
            }
            auto stale = *stage;
            stale.Guid = handler->GetGUID().GetRawValue();
            EXPECT_EQ(ObservePveUkDrakeWall(*_player, *drake, stale).Reason, "wall-source");
            EXPECT_EQ(ObservePveUkDrakeWall(*_player, *handler, *stage).Reason, "wall-source");
            stale = *stage;
            stale.Events.Knocks = 2;
            EXPECT_FALSE(ObservePveUkDrakeWall(*_player, *drake, stale).Rear);
            EXPECT_EQ(_player->GetExactDist(&beforeWall), 0.0f);
            EXPECT_FALSE(_player->IsInCombat());
            auto handlerStage = ObservePveUkDrakeStage(*handler, *_player, 1, 35000, true);
            ASSERT_TRUE(handlerStage);
            EXPECT_EQ(handlerStage->Events.Strikes, 5u);
            EXPECT_EQ(handlerStage->Events.Throws, 17u);
            EXPECT_GT(handlerStage->ThrowStage, 0u);
            EXPECT_FALSE(handler->GetFormation());
            auto pressure = PveUkHandlerIncoming(*handlerStage);
            ASSERT_TRUE(pressure);
            EXPECT_EQ(*pressure, 2.0 * (handlerStage->WhiteStage + handlerStage->ThrowStage +
                                        5.0 * handlerStage->ArmoredWhiteMaximum));
            EXPECT_FALSE(PveUkHandlerIncoming(*stage));
            auto combined = PveUkMixedIncoming(*stage, *handlerStage);
            ASSERT_TRUE(combined);
            auto plain = ObservePveUkDrakeStage(*drake, *_player, 1, 35000, false);
            ASSERT_TRUE(plain);
            auto normal = PveUkDrakeIncoming(*plain);
            ASSERT_TRUE(normal);
            EXPECT_EQ(*combined, *pressure + *normal +
                                     2.0 * stage->ArmoredWhiteMaximum *
                                         (stage->RageSwingOpportunities - stage->SwingOpportunities));
            EXPECT_EQ(combined, PveUkMixedIncoming(*handlerStage, *stage));
            auto const* rage = sSpellMgr->GetSpellInfo(43664);
            ASSERT_TRUE(rage);
            EXPECT_EQ(rage->Effects[0].TargetA.GetTarget(), TARGET_UNIT_NEARBY_ENTRY);
            EXPECT_EQ(rage->Effects[1].TargetA.GetTarget(), TARGET_UNIT_NEARBY_ENTRY);
            EXPECT_EQ(rage->GetMaxRange(true), 20.0f);
            EXPECT_EQ(rage->GetMaxRange(false), 20.0f);
            if (!rage->Effects[0].ImplicitTargetConditions || !rage->Effects[1].ImplicitTargetConditions)
                EXPECT_FALSE(IsPveUkRageTargetVerified());
            else
                EXPECT_TRUE(IsPveUkRageTargetVerified());
        }
        else if (difficulty != DUNGEON_DIFFICULTY_NORMAL)
            EXPECT_FALSE(IsPveUkDrakeDamageSource(*drake, 1));
        auto* hunter = _supportPlayers[1];
        auto* rogue = _supportPlayers[2];
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* actor : _supportPlayers)
        {
            actor->SetGroup(_supportGroup.get(), 0);
            if (actor == _player)
                continue;
            sPlayerbotsMgr.AddPlayerbotData(actor, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(actor));
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            ai->ClearStrategies(BOT_STATE_COMBAT);
            ai->ChangeStrategy("+dps assist", BOT_STATE_COMBAT);
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(hunter);
        auto* melee = sPlayerbotsMgr.GetLifecycleAI(rogue);
        ASSERT_TRUE(ai && melee);
        ASSERT_TRUE(hunter->addSpell(19801, SPEC_MASK_ALL, true));
        auto* shot = ai->GetAiObjectContext()->GetAction("uk drake tranquilize");
        auto* flank = melee->GetAiObjectContext()->GetAction("uk drake flank");
        ASSERT_TRUE(dynamic_cast<UkDrakeTranqAction*>(shot));
        ASSERT_TRUE(dynamic_cast<UkDrakeFlankAction*>(flank));
        auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
        current->Set(handler);
        melee->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(drake);
        EXPECT_FALSE(shot->GetTarget());
        EXPECT_FALSE(flank->isUseful());
        // Supply native threat and a landed aura. Neither ammunition nor a successful dispel is inferred.
        drake->GetThreatMgr().AddThreat(_player, 100.0f);
        ASSERT_TRUE(drake->Attack(_player, true));
        drake->GetThreatMgr().AddThreat(hunter, 1.0f);
        drake->GetThreatMgr().AddThreat(rogue, 1.0f);
        EXPECT_FALSE(shot->GetTarget());
        ASSERT_TRUE(flank->isUseful());
        rogue->Relocate(drake->GetPositionX() - 2.0f, drake->GetPositionY(), drake->GetPositionZ(), 0.0f);
        EXPECT_FALSE(flank->Execute(Event{}));
        auto rage = difficulty ? 59694u : 43664u;
        auto beforeRage = ObserveSupportAttackInterval(*drake, BASE_ATTACK);
        ASSERT_TRUE(handler->AddAura(rage, drake));
        if (difficulty == DUNGEON_DIFFICULTY_NORMAL && std::getenv("PLAYERBOTS_NATIVE_UK_DRAKE_DAMAGE_TEST"))
        {
            auto afterRage = ObserveSupportAttackInterval(*drake, BASE_ATTACK);
            ASSERT_TRUE(beforeRage);
            ASSERT_TRUE(afterRage);
            EXPECT_EQ(PveUkRageReset(beforeRage->ResetIntervalMs), std::optional{afterRage->ResetIntervalMs});
        }
        ASSERT_EQ(shot->GetTarget(), drake);
        EXPECT_EQ(current->Get(), handler);
        EXPECT_EQ(shot->GetSupportSpellId(), 19801u);
        auto* priority = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
        priority->Set({handler->GetGUID()});
        EXPECT_FALSE(shot->Execute(Event{}));
        priority->Reset();
        EXPECT_EQ(shot->GetTarget(), drake);
        hunter->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(shot->GetTarget());
        hunter->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        handler->SetPhaseMask(2, false);
        EXPECT_FALSE(shot->GetTarget());
        handler->SetPhaseMask(1, false);
        drake->RemoveAurasDueToSpell(rage);
        ASSERT_TRUE(drake->AddAura(rage, drake));
        EXPECT_FALSE(shot->GetTarget());
        EXPECT_EQ(current->Get(), handler);
        drake->RemoveAurasDueToSpell(rage);
        drake->AttackStop();
        drake->GetCombatManager().EndAllCombat();
        current->Set(nullptr);
        melee->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(nullptr);
        ASSERT_NO_FATAL_FAILURE(CheckUkDrakePickup(drake, handler, hunter, rogue));
    }

    void CheckUkNativeOriginalForgePatrol(std::uint8_t difficulty, std::uint8_t assistance = 0)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original private native forge fixtures";
        auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        struct Directory
        {
            std::filesystem::path Previous = std::filesystem::current_path();
            ~Directory() { std::filesystem::current_path(Previous); }
        } directory;
        std::filesystem::current_path(assets);
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sCreatureTextMgr->LoadCreatureTexts();
        sSmartScriptMgr->LoadSmartAIFromDB();
        std::array<std::uint32_t, 4> spawns{125906, 125907, 125908, 125909};
        std::array<std::size_t, 4> expectedNodes{6, 5, 5, 8};
        for (std::size_t index = 0; index < spawns.size(); ++index)
        {
            auto pathId = spawns[index] * 10u;
            // No creature from the previous fixture survives here; replace rather than append.
            sWaypointMgr->ReloadPath(pathId);
            auto const* path = sWaypointMgr->GetPath(pathId);
            ASSERT_TRUE(path);
            ASSERT_EQ(path->Id, pathId);
            ASSERT_EQ(path->Nodes.size(), expectedNodes[index]);
            for (auto const& node : path->Nodes)
            {
                EXPECT_FALSE(node.SmoothTransition);
                EXPECT_EQ(node.EventId, 0u);
                bool delayed = index == 0 ? node.Id == 3 || node.Id == 6 : index < 3 && (node.Id == 1 || node.Id == 4);
                EXPECT_EQ(node.Delay, delayed ? 15000u : 0u);
                EXPECT_EQ(node.MoveType, WAYPOINT_MOVE_TYPE_WALK);
                EXPECT_TRUE(node.SplinePoints.empty());
            }
        }
        sWaypointMgr->LoadWaypointAddons();  // Original source has no addon rows for these3paths.
        sObjectMgr->LoadCreatureAddons();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 988574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_TRUE(_map->GetMapCollisionData().GetMMapData().GetNavMesh());
        ASSERT_TRUE(_map->GetMapCollisionData().GetStaticTreeSharedPtr());
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        if (assistance == 6)
        {
            ASSERT_NO_FATAL_FAILURE(CheckUkDrakeHall(scene, difficulty));
            return;
        }
        if (assistance == 5)
        {
            ASSERT_NO_FATAL_FAILURE(CheckUkNativeGuardianProximity(scene, difficulty));
            return;
        }
        if (assistance)
        {
            ASSERT_NO_FATAL_FAILURE(CheckUkNativeForgeAssistanceScene(
                scene, difficulty, assistance == 2 || assistance == 4, assistance >= 3));
            return;
        }
        std::array<Creature*, 4> patrols{};
        std::array<std::set<std::uint32_t>, 4> visited;
        std::array<std::set<std::uint32_t>, 4> splines;
        std::array<std::uint32_t, 4> previousNode{};
        std::array<std::uint32_t, 4> pauseMs{}, consecutivePauseMs{}, longestPauseMs{};
        std::array<bool, 4> wrapped{}, moved{}, homeChanged{};
        std::array<std::array<float, 3>, 4> initial{}, originalHome{}, minimum{}, maximum{};
        for (std::size_t index = 0; index < patrols.size(); ++index)
        {
            auto* creature = scene.Find(spawns[index]);
            ASSERT_TRUE(creature && creature->GetEntry() == 24080 && dynamic_cast<SmartAI*>(creature->AI()));
            ASSERT_TRUE(PlayerbotPve::ObservePveUkWeaponsmithCombatEvents(*creature, creature->GetPhaseMask()));
            ASSERT_EQ(creature->GetWaypointPath(), spawns[index] * 10u);
            ASSERT_EQ(creature->GetDefaultMovementType(), WAYPOINT_MOTION_TYPE);
            ASSERT_EQ(creature->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_IDLE), WAYPOINT_MOTION_TYPE);
            patrols[index] = creature;
            initial[index] = {creature->GetPositionX(), creature->GetPositionY(), creature->GetPositionZ()};
            minimum[index] = maximum[index] = initial[index];
            float x, y, z, o;
            creature->GetHomePosition(x, y, z, o);
            originalHome[index] = {x, y, z};
        }
        std::array<std::array<float, 3>, 4> referenceMinimum = initial, referenceMaximum = initial;
        std::uint32_t referenceEdges = 0, referencePoints = 0;
        for (std::size_t index = 0; index < patrols.size(); ++index)
        {
            auto const* path = sWaypointMgr->GetPath(spawns[index] * 10u);
            ASSERT_TRUE(path);
            for (std::size_t node = 0; node < path->Nodes.size(); ++node)
            {
                auto const& from = path->Nodes[node];
                auto const& to = path->Nodes[(node + 1u) % path->Nodes.size()];
                PathGenerator native(patrols[index]);
                ASSERT_TRUE(native.CalculatePath(from.X, from.Y, from.Z, to.X, to.Y, to.Z, false));
                ASSERT_EQ(native.GetPathType(), PATHFIND_NORMAL) << spawns[index] << " edge=" << node;
                ASSERT_GE(native.GetPath().size(), 2u);
                ASSERT_LE(native.GetPath().size(), 256u);
                ++referenceEdges;
                for (auto const& point : native.GetPath())
                {
                    std::array<float, 3> values{point.x, point.y, point.z};
                    for (std::size_t axis = 0; axis < values.size(); ++axis)
                    {
                        ASSERT_TRUE(std::isfinite(values[axis]));
                        referenceMinimum[index][axis] = std::min(referenceMinimum[index][axis], values[axis]);
                        referenceMaximum[index][axis] = std::max(referenceMaximum[index][axis], values[axis]);
                    }
                    ++referencePoints;
                }
            }
        }
        std::uint32_t ticks = 0, linearSamples = 0;
        for (; ticks < 4800 && !std::all_of(wrapped.begin(), wrapped.end(), [](bool value) { return value; }); ++ticks)
        {
            GameTime::UpdateGameTimers();
            for (auto* creature : patrols)
                creature->Update(25);            // Original waypoint generator owns every movement command.
            _map->MoveAllCreaturesInMoveList();  // Flush native relocation queue, no supplied destination.
            for (std::size_t index = 0; index < patrols.size(); ++index)
            {
                auto* creature = patrols[index];
                ASSERT_TRUE(creature->IsAlive());
                ASSERT_FALSE(creature->IsInCombat());
                ASSERT_FALSE(creature->GetVictim());
                if (creature->movespline->Finalized() && !creature->HasUnitState(UNIT_STATE_ROAMING_MOVE))
                {
                    pauseMs[index] += 25;
                    consecutivePauseMs[index] += 25;
                    longestPauseMs[index] = std::max(longestPauseMs[index], consecutivePauseMs[index]);
                }
                else
                    consecutivePauseMs[index] = 0;
                auto waypoint = creature->GetCurrentWaypointInfo();
                EXPECT_EQ(waypoint.second, spawns[index] * 10u);
                if (waypoint.first)
                {
                    if (visited[index].size() == expectedNodes[index] && waypoint.first == 1 &&
                        previousNode[index] != 1)
                        wrapped[index] = true;
                    visited[index].insert(waypoint.first);
                    previousNode[index] = waypoint.first;
                }
                std::array<float, 3> position{creature->GetPositionX(), creature->GetPositionY(),
                                              creature->GetPositionZ()};
                for (std::size_t axis = 0; axis < position.size(); ++axis)
                {
                    ASSERT_TRUE(std::isfinite(position[axis]));
                    EXPECT_GE(position[axis], referenceMinimum[index][axis] - 0.5f);
                    EXPECT_LE(position[axis], referenceMaximum[index][axis] + 0.5f);
                    minimum[index][axis] = std::min(minimum[index][axis], position[axis]);
                    maximum[index][axis] = std::max(maximum[index][axis], position[axis]);
                }
                if (creature->GetExactDist(initial[index][0], initial[index][1], initial[index][2]) > 5.0f)
                    moved[index] = true;
                float x, y, z, o;
                creature->GetHomePosition(x, y, z, o);
                if (std::hypot(x - originalHome[index][0], y - originalHome[index][1], z - originalHome[index][2]) >
                    1.0f)
                    homeChanged[index] = true;
                if (creature->movespline->Initialized() && !creature->movespline->Finalized())
                {
                    auto const& spline = creature->movespline->_Spline();
                    ASSERT_EQ(spline.mode(), Movement::SplineBase::ModeLinear);
                    ASSERT_GE(spline.first(), 0);
                    ASSERT_GT(spline.last(), spline.first());
                    ASSERT_LE(spline.last(), 256);
                    EXPECT_FALSE(creature->movespline->onTransport);
                    EXPECT_FALSE(creature->movespline->isFalling());
                    EXPECT_FALSE(creature->movespline->isParabolic());
                    splines[index].insert(creature->movespline->GetId());
                    auto leg = PlayerbotPve::ObservePveUkForgePatrolLeg(*creature);
                    ASSERT_TRUE(leg);
                    auto horizon = leg->back().ArrivalMs;
                    ASSERT_EQ(horizon, static_cast<std::uint32_t>(creature->movespline->timeElapsed()));
                    auto end = creature->movespline->FinalDestination();
                    PlayerbotPve::PveUkForgePatrolPoint destination{{end.x, end.y, end.z}, 0, horizon};
                    auto forecast =
                        PlayerbotPve::ForecastPveUkForgePatrolContact(*leg, std::span{&destination, 1}, horizon, 0.01f);
                    ASSERT_TRUE(forecast && forecast->FirstContactMs);
                    EXPECT_LE(*forecast->FirstContactMs, horizon);
                    EXPECT_NEAR(forecast->MinimumDistance, 0.0, 0.001);
                    ++linearSamples;
                }
            }
        }
        for (std::size_t index = 0; index < patrols.size(); ++index)
        {
            EXPECT_TRUE(wrapped[index]) << spawns[index];
            EXPECT_TRUE(moved[index]) << spawns[index];
            EXPECT_TRUE(homeChanged[index]) << spawns[index];
            if (index < 3)
            {
                EXPECT_GE(pauseMs[index], 29900u);
                EXPECT_GE(longestPauseMs[index], 14950u);
                EXPECT_LE(longestPauseMs[index], 15100u);
            }
            else
                EXPECT_LE(longestPauseMs[index], 100u);
            EXPECT_EQ(visited[index].size(), expectedNodes[index]);
            EXPECT_GE(splines[index].size(), expectedNodes[index]);
            auto label = "native_forge_patrol_" + std::to_string(spawns[index]) + "_";
            RecordProperty(label + "visited_nodes", visited[index].size());
            RecordProperty(label + "native_splines", splines[index].size());
            RecordProperty(label + "completed_loop", wrapped[index] ? 1 : 0);
            RecordProperty(label + "home_changed", homeChanged[index] ? 1 : 0);
            RecordProperty(label + "native_paused_ms", pauseMs[index]);
            RecordProperty(label + "longest_native_pause_ms", longestPauseMs[index]);
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                RecordProperty(label + "min_" + std::to_string(axis), std::to_string(minimum[index][axis]));
                RecordProperty(label + "max_" + std::to_string(axis), std::to_string(maximum[index][axis]));
            }
        }
        EXPECT_EQ(referenceEdges, 24u);
        RecordProperty("native_forge_patrol_native_reference_edges", referenceEdges);
        RecordProperty("native_forge_patrol_native_reference_points", referencePoints);
        RecordProperty("native_forge_patrol_simulated_ms", ticks * 25u);
        RecordProperty("native_forge_patrol_linear_samples", linearSamples);
        RecordProperty("native_forge_patrol_supplied_npc_movement_commands", 0);
        RecordProperty("native_forge_patrol_supplied_aggro", 0);
        RecordProperty("native_forge_patrol_exact_assistance_cohort", 0);
        RecordProperty("native_forge_patrol_pull_permission", 0);
    }

    enum class ForgeCheck
    {
        Workers,
        FirstMaster,
        OrderedMasters
    };

    void CheckUkNativeSharedSunderCombat(std::uint8_t difficulty, ForgeCheck check = ForgeCheck::Workers)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original private native forge fixtures";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sObjectMgr->LoadCreatureAddons();
        sCreatureTextMgr->LoadCreatureTexts();
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 988574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        std::array<Creature*, 2> casters{scene.Find(125894), scene.Find(125895)};
        auto spell = difficulty ? 59608u : 15572u;
        auto const* info = sSpellMgr->GetSpellInfo(spell);
        ASSERT_TRUE(info && info->HasAttribute(SPELL_ATTR0_CU_SINGLE_AURA_STACK));
        ASSERT_EQ(info->StackAmount, 5u);
        for (auto* caster : casters)
        {
            ASSERT_TRUE(caster && caster->GetEntry() == 24078 && dynamic_cast<SmartAI*>(caster->AI()));
            auto events = PlayerbotPve::ObservePveUkMetalworkerCombatEvents(*caster, caster->GetPhaseMask());
            ASSERT_TRUE(events && events->Sunder.Input.Spell == spell);
        }
        _player = CreateTestPlayer(988590 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetRaceForTest(RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(std::min<std::uint32_t>(80, casters[0]->GetLevel()));
        _player->SetMaxHealth(1000000);
        _player->SetHealth(1000000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->SetCanModifyStats(true);
        _player->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, 20000.0f);
        _player->SetStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, 0.0f);
        _player->SetStatPctModifier(UNIT_MOD_ARMOR, BASE_PCT, 1.0f);
        _player->SetStatPctModifier(UNIT_MOD_ARMOR, TOTAL_PCT, 1.0f);
        _player->UpdateArmor();
        ASSERT_EQ(_player->GetArmor(), 20000u);
        auto* master = scene.Find(125904);
        ASSERT_TRUE(master);
        auto* firstTarget = check == ForgeCheck::Workers ? casters[0] : master;
        _player->Relocate(firstTarget->GetPositionX() + 1.0f, firstTarget->GetPositionY(), firstTarget->GetPositionZ(),
                          0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();
        struct CaptureScope
        {
            CaptureScope() { NativeEncounterCastHook::CaptureForge = true; }
            ~CaptureScope() { NativeEncounterCastHook::CaptureForge = false; }
        } capture;
        NativeEncounterCastHook::ForgeCasts.clear();
        NativeEncounterCastHook::ForgeProcs.clear();
        if (check == ForgeCheck::OrderedMasters)
        {
            using namespace PlayerbotPve;
            // The focused fixture has no class-level stats for XP rewards. Keep
            // this simulated attacker at the same level through all three kills.
            _player->SetPlayerFlag(PLAYER_FLAGS_NO_XP_GAIN);
            auto goals = FindPveOrderedPackGoals(574, 1);
            ASSERT_EQ(goals.size(), 3u);
            auto observe = [&] { return ObservePveUkQuietForgeGoal(*_map, 1); };
            for (std::size_t i = 0; i < goals.size(); ++i)
            {
                auto* current = scene.Find(goals[i].Anchor.Spawn);
                ASSERT_TRUE(current && current->AI());
                ASSERT_EQ(observe(), goals[i].Id);
                for (std::size_t j = 0; j < goals.size(); ++j)
                {
                    auto* other = scene.Find(goals[j].Anchor.Spawn);
                    ASSERT_TRUE(other);
                    EXPECT_EQ(IsPveUkForgeDamageSource(*other, 1), i == j);
                }
                auto home = current->GetHomePosition();
                current->SetHomePosition(scene.Find(goals[(i + 1) % goals.size()].Anchor.Spawn)->GetHomePosition());
                EXPECT_FALSE(observe());
                current->SetHomePosition(home);
                std::array<Creature*, 1> single{current};
                auto window = ObservePveUkForgeTankWindow(single, *_player, 1, 10000);
                ASSERT_TRUE(window && window->Nominal);
                EXPECT_GT(window->Nominal->PhysicalStage, 0.0);
                EXPECT_EQ(window->FireStageWithCritical, 0u);
                _player->Relocate(home.GetPositionX() + 1.0f, home.GetPositionY(), home.GetPositionZ(), 0.0f);
                current->EngageWithTarget(_player);
                ASSERT_EQ(_instance->GetData(100 + i), goals[i].ActiveMask);
                EXPECT_FALSE(observe());
                // Supply the killing hit; the original master and instance handle mask and respawn.
                Unit::DealDamage(_player, current, current->GetHealth(), nullptr, DIRECT_DAMAGE,
                                 SPELL_SCHOOL_MASK_NORMAL, nullptr, false);
                ASSERT_FALSE(current->IsAlive());
                ASSERT_EQ(_instance->GetData(100 + i), goals[i].ActiveMask);
                if (i + 1 < goals.size())
                {
                    EXPECT_EQ(observe(), goals[i + 1].Id);
                    auto remaining =
                        _map->GetCreatureRespawnTime(current->GetSpawnId()) - GameTime::GetGameTime().count();
                    ASSERT_GT(remaining, 30);
                    // Probe local timer skew on an actual corpse without rewriting the saved map deadline.
                    current->SetRespawnTime(1);
                    EXPECT_FALSE(observe());
                    current->SetRespawnTime(static_cast<std::uint32_t>(remaining + 1));
                    EXPECT_FALSE(observe());
                    current->SetRespawnTime(static_cast<std::uint32_t>(remaining - 10));
                    EXPECT_EQ(observe(), goals[i + 1].Id);
                    current->SetRespawnTime(static_cast<std::uint32_t>(remaining));
                    current->RemoveFromWorld();
                    EXPECT_EQ(observe(), goals[i + 1].Id);
                }
            }
            EXPECT_FALSE(observe());
            RecordProperty("native_forge_ordered_masters", 3);
            return;
        }
        if (check == ForgeCheck::FirstMaster)
        {
            using namespace PlayerbotPve;
            ASSERT_EQ(master->GetEntry(), 24079u);
            ASSERT_EQ(master->GetScriptName(), "npc_dragonflayer_forge_master");
            ASSERT_TRUE(master->AI());
            auto* next = scene.Find(125905);
            ASSERT_TRUE(next);
            EXPECT_FALSE(IsPveUkForgeDamageSource(*next, 1));
            EXPECT_FALSE(IsPveUkForgeDamageSource(*master, 0));
            ASSERT_TRUE(IsPveUkForgeDamageSource(*master, 1));
            std::array<Creature*, 1> single{master};
            auto observe = [&](std::uint32_t time) { return ObservePveUkForgeTankWindow(single, *_player, 1, time); };
            // Finish the native spawn tick before engagement. JustRespawned resets the forge bit.
            master->Update(1);
            ASSERT_FALSE(master->IsEngaged());
            auto timer = master->getAttackTimer(BASE_ATTACK);
            auto interval = ObserveSupportAttackInterval(*master, BASE_ATTACK);
            ASSERT_TRUE(interval);
            ASSERT_GT(interval->ResetIntervalMs, 1u);
            auto first = observe(interval->ResetIntervalMs - 1);
            auto second = observe(interval->ResetIntervalMs);
            auto window = observe(10000);
            ASSERT_TRUE(first && second && window);
            ASSERT_TRUE(first->Nominal && second->Nominal && window->Nominal);
            EXPECT_DOUBLE_EQ(second->Nominal->PhysicalStage, first->Nominal->PhysicalStage * 2);
            EXPECT_GT(window->Nominal->PhysicalStage, 0.0);
            EXPECT_LE(window->Nominal->PhysicalStage, window->PhysicalStage);
            EXPECT_EQ(window->FireStageWithCritical, 0u);
            EXPECT_EQ(window->ActionLostMs, 0u);
            EXPECT_EQ(window->MainhandLostMs, 0u);
            EXPECT_EQ(window->SecondaryCleaveOpportunities, 0u);
            EXPECT_EQ(window->MinimumArmor, _player->GetArmor());
            EXPECT_EQ(timer, master->getAttackTimer(BASE_ATTACK));
            EXPECT_FALSE(master->IsEngaged());
            EXPECT_EQ(_instance->GetData(100), 0u);
            auto before = _player->GetHealth();
            master->EngageWithTarget(_player);
            ASSERT_EQ(_instance->GetData(100), 1u);
            for (unsigned tick = 0; tick < 400 && _player->IsAlive(); ++tick)
            {
                GameTime::UpdateGameTimers();
                master->Update(25);
                _player->Unit::Update(25);
            }
            EXPECT_EQ(_instance->GetData(100), 1u);
            EXPECT_EQ(master->GetVictim(), _player);
            EXPECT_TRUE(master->GetThreatMgr().IsThreatenedBy(_player));
            EXPECT_FALSE(observe(10000));
            EXPECT_LT(_player->GetHealth(), before);
            EXPECT_LE(before - _player->GetHealth(), window->PhysicalStage);
            RecordProperty("native_forge_master_damage", before - _player->GetHealth());
            RecordProperty("native_forge_master_reset_ms", interval->ResetIntervalMs);
            return;
        }
        auto cohortHealth = _player->GetHealth();
        auto cohortMana = _player->GetPower(POWER_MANA);
        auto cohortArmor = _player->GetArmor();
        std::array<std::int32_t, 2> cohortTimers{casters[0]->getAttackTimer(BASE_ATTACK),
                                                 casters[1]->getAttackTimer(BASE_ATTACK)};
        auto initialCohort =
            PlayerbotPve::ObservePveUkSunderArmorCohortPotential(casters, *_player, _player->GetPhaseMask(), 35000);
        double physical = 0.0, fire = 0.0;
        ASSERT_TRUE(initialCohort);
        for (auto* caster : casters)
        {
            auto window = PlayerbotPve::ObservePveUkMetalworkerCohortWindow(*caster, *_player, casters,
                                                                            _player->GetPhaseMask(), 35000);
            ASSERT_TRUE(window);
            ASSERT_TRUE(window->NominalPhysicalStageDamage);
            physical += *window->NominalPhysicalStageDamage;
            fire += window->NominalFireStageDamageWithCritical;
            EXPECT_EQ(window->ArmorSourceCasters, 2u);
            EXPECT_GE(window->SharedSunderCastOpportunities, window->SunderCastOpportunities);
            EXPECT_EQ(window->MaximumSunderStacks, 5u);
            EXPECT_EQ(window->MinimumConditionalArmor, *std::min_element(initialCohort->Armor.ArmorByStacks.begin(),
                                                                         initialCohort->Armor.ArmorByStacks.end()));
        }

        auto* smith = scene.Find(125906);
        ASSERT_TRUE(smith);
        std::array<Creature*, 3> mixed{smith, casters[0], casters[1]};
        auto assess = [&] { return PlayerbotPve::ObservePveUkForgeTankWindow(mixed, *_player, 1, 35000); };
        auto combined = assess();
        ASSERT_TRUE(combined);
        auto workers = PlayerbotPve::ObservePveUkForgeTankWindow(casters, *_player, 1, 35000);
        ASSERT_TRUE(workers);
        auto weapon = PlayerbotPve::ObservePveUkWeaponsmithWindow(*smith, *_player, 1, 35000, workers->MinimumArmor);
        ASSERT_TRUE(weapon);
        ASSERT_TRUE(workers->Nominal && combined->Nominal && weapon->NominalPhysicalStageDamage);
        EXPECT_DOUBLE_EQ(workers->Nominal->PhysicalStage, physical);
        EXPECT_DOUBLE_EQ(workers->Nominal->FireStageWithCritical, fire);
        EXPECT_DOUBLE_EQ(combined->Nominal->PhysicalStage, physical + *weapon->NominalPhysicalStageDamage);
        EXPECT_DOUBLE_EQ(combined->Nominal->FireStageWithCritical, fire);
        EXPECT_GT(combined->Nominal->PhysicalStage, physical);
        EXPECT_GT(combined->Nominal->FireStageWithCritical, 0.0);
        EXPECT_LE(combined->Nominal->PhysicalStage, combined->PhysicalStage);
        EXPECT_LE(combined->Nominal->FireStageWithCritical, combined->FireStageWithCritical);
        EXPECT_LT(combined->MinimumArmor, cohortArmor);
        EXPECT_EQ(combined->PhysicalStage, workers->PhysicalStage + weapon->ConditionalPhysicalStageDamage);
        EXPECT_EQ(combined->FireStageWithCritical, workers->FireStageWithCritical);
        EXPECT_GT(combined->FireStageWithCritical, 0u);
        EXPECT_GT(combined->ActionLostMs, 0u);
        EXPECT_GT(combined->SecondaryCleaveOpportunities, 0u);
        std::reverse(mixed.begin(), mixed.end());
        auto reversed = assess();
        ASSERT_TRUE(reversed);
        EXPECT_EQ(reversed->PhysicalStage, combined->PhysicalStage);
        ASSERT_TRUE(reversed->Nominal);
        EXPECT_EQ(reversed->Nominal->PhysicalStage, combined->Nominal->PhysicalStage);
        EXPECT_EQ(reversed->Nominal->FireStageWithCritical, combined->Nominal->FireStageWithCritical);
        auto level = _player->GetLevel();
        _player->SetLevel(level - 4);
        auto crushing = assess();
        _player->SetLevel(level);
        ASSERT_TRUE(crushing);
        EXPECT_FALSE(crushing->Nominal);
        EXPECT_GT(crushing->FireStageWithCritical, 0u);
        RecordProperty("native_forge_mixed_nominal_physical_stage", std::to_string(combined->Nominal->PhysicalStage));
        RecordProperty("native_forge_mixed_nominal_fire_stage",
                       std::to_string(combined->Nominal->FireStageWithCritical));
        RecordProperty("native_forge_mixed_crushing_nominal_unknown", crushing->Nominal ? 0 : 1);
        mixed.front() = mixed.back();
        EXPECT_FALSE(assess());
        mixed.front() = master;
        if (difficulty == DUNGEON_DIFFICULTY_HEROIC)
            EXPECT_FALSE(assess());
        else
        {
            std::array<Creature*, 4> pack{smith, casters[0], master, casters[1]};
            auto full = PlayerbotPve::ObservePveUkForgeTankWindow(pack, *_player, 1, 35000);
            ASSERT_TRUE(full && full->Nominal);
            EXPECT_EQ(full->MinimumArmor, combined->MinimumArmor);
            EXPECT_GT(full->PhysicalStage, combined->PhysicalStage);
            EXPECT_GT(full->Nominal->PhysicalStage, combined->Nominal->PhysicalStage);
            EXPECT_EQ(full->FireStageWithCritical, combined->FireStageWithCritical);
            EXPECT_EQ(full->SecondaryCleaveOpportunities, combined->SecondaryCleaveOpportunities);
            EXPECT_EQ(full->MainhandLostMs, combined->MainhandLostMs);
            EXPECT_EQ(full->ActionLostMs, combined->ActionLostMs);
            pack[2] = scene.Find(125905);
            EXPECT_FALSE(PlayerbotPve::ObservePveUkForgeTankWindow(pack, *_player, 1, 35000));
        }
        RecordProperty("native_forge_mixed_minimum_armor", combined->MinimumArmor);
        RecordProperty("native_forge_mixed_action_loss_ms", combined->ActionLostMs);
        RecordProperty("native_forge_mixed_physical_stage", std::to_string(combined->PhysicalStage));
        RecordProperty("native_forge_mixed_fire_stage", std::to_string(combined->FireStageWithCritical));

        EXPECT_TRUE(initialCohort->UsesWorstNewAuraCaster);
        EXPECT_EQ(initialCohort->CasterCount, 2u);
        EXPECT_EQ(initialCohort->ActiveAuraCaster, 0u);
        EXPECT_EQ(initialCohort->Armor.PerStack,
                  std::min(info->Effects[0].CalcValue(casters[0]), info->Effects[0].CalcValue(casters[1])));
        EXPECT_EQ(_player->GetHealth(), cohortHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), cohortMana);
        EXPECT_EQ(_player->GetArmor(), cohortArmor);
        for (std::size_t index = 0; index < casters.size(); ++index)
            EXPECT_EQ(casters[index]->getAttackTimer(BASE_ATTACK), cohortTimers[index]);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkSunderArmorCohortPotential(casters, *_player, 0, 1000));
        std::array<Creature*, 17> oversized{};
        oversized.fill(casters[0]);
        EXPECT_FALSE(
            PlayerbotPve::ObservePveUkSunderArmorCohortPotential(oversized, *_player, _player->GetPhaseMask(), 1000));

        EXPECT_FALSE(PlayerbotPve::ObservePveUkSunderArmorCohortPotential(std::span<Creature* const>{}, *_player,
                                                                          _player->GetPhaseMask(), 1000));
        std::array<Creature*, 2> duplicate{casters[0], casters[0]};
        EXPECT_FALSE(
            PlayerbotPve::ObservePveUkSunderArmorCohortPotential(duplicate, *_player, _player->GetPhaseMask(), 1000));
        casters[0]->AI()->AttackStart(_player);  // Explicit initial aggro; NPC2 starts one native tick later.
        ObjectGuid originalAuraCaster;
        std::uint32_t maximumStacks = 0, observedChanges = 0;
        std::uint32_t lastStacks = 0;
        bool foreignSingleCasterRejected = false;
        std::uint32_t lastWindowStacks = 0, windowSamples = 0, pendingWindowSamples = 0;
        std::uint32_t crossSourcePendingRejections = 0;
        for (std::uint32_t tick = 0; tick < 1400 && _player->IsAlive(); ++tick)
        {
            GameTime::UpdateGameTimers();
            if (tick == 1)
                casters[1]->AI()->AttackStart(_player);  // Supplied staggered initial aggro, no cast/timer writes.
            for (auto* caster : casters)
                caster->Update(25);
            _player->Unit::Update(25);
            if (auto* aura = _player->GetAura(spell))
            {
                auto source = std::find_if(casters.begin(), casters.end(),
                                           [&](auto* caster) { return caster->GetGUID() == aura->GetCasterGUID(); });
                ASSERT_NE(source, casters.end());
                if (!originalAuraCaster)
                    originalAuraCaster = aura->GetCasterGUID();
                EXPECT_EQ(aura->GetCasterGUID(), originalAuraCaster);
                EXPECT_EQ(aura->GetOwner(), _player);
                ASSERT_TRUE(aura->GetEffect(EFFECT_0));
                std::uint32_t instances = 0;
                for (auto const& [id, application] : _player->GetAppliedAuras())
                    if (application && application->GetBase()->GetId() == spell)
                        ++instances;
                EXPECT_EQ(instances, 1u);
                auto stacks = aura->GetStackAmount();
                EXPECT_GE(stacks, 1u);
                EXPECT_LE(stacks, 5u);
                EXPECT_GE(stacks, lastStacks);
                auto perStack = info->Effects[0].CalcValue(*source);
                EXPECT_EQ(aura->GetEffect(EFFECT_0)->GetAmount(), perStack * static_cast<std::int32_t>(stacks));
                EXPECT_EQ(_player->GetArmor(),
                          static_cast<std::uint32_t>(20000 + perStack * static_cast<std::int32_t>(stacks)));
                if (stacks != lastStacks)
                {
                    ++observedChanges;
                    auto owned =
                        PlayerbotPve::ObservePveUkSunderArmorPotential(**source, *_player, (*source)->GetPhaseMask());
                    ASSERT_TRUE(owned);
                    EXPECT_EQ(owned->CurrentStacks, stacks);
                    EXPECT_EQ(owned->CurrentArmor, _player->GetArmor());
                    EXPECT_EQ(owned->ArmorByStacks[stacks], _player->GetArmor());
                    auto* other = casters[source == casters.begin() ? 1 : 0];
                    foreignSingleCasterRejected =
                        !PlayerbotPve::ObservePveUkSunderArmorPotential(*other, *_player, other->GetPhaseMask());
                    EXPECT_TRUE(foreignSingleCasterRejected);
                    auto cohort = PlayerbotPve::ObservePveUkSunderArmorCohortPotential(casters, *_player,
                                                                                       _player->GetPhaseMask(), 1000);
                    ASSERT_TRUE(cohort);
                    EXPECT_FALSE(cohort->UsesWorstNewAuraCaster);
                    EXPECT_EQ(cohort->ActiveAuraCaster, originalAuraCaster.GetRawValue());
                    EXPECT_EQ(cohort->ReferenceCaster, originalAuraCaster.GetRawValue());
                    EXPECT_EQ(cohort->Armor.ArmorByStacks, owned->ArmorByStacks);

                    EXPECT_GE(_player->GetArmor(), initialCohort->Armor.ArmorByStacks[stacks]);
                    std::array<Creature*, 1> foreignOnly{other};
                    EXPECT_FALSE(PlayerbotPve::ObservePveUkSunderArmorCohortPotential(foreignOnly, *_player,
                                                                                      _player->GetPhaseMask(), 1000));
                    EXPECT_FALSE(PlayerbotPve::ObservePveUkSunderArmorCohortPotential(casters, *_player,
                                                                                      _player->GetPhaseMask(), 120000));
                }
                // Aura application occurs before native spell-container cleanup. Do not treat that
                // transition as a quiescent forecast input or cancel the NPC's own spell.
                auto pending = [](Creature* caster)
                {
                    return caster->GetCurrentSpell(CURRENT_MELEE_SPELL) ||
                           caster->GetCurrentSpell(CURRENT_GENERIC_SPELL) ||
                           caster->GetCurrentSpell(CURRENT_CHANNELED_SPELL) ||
                           caster->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
                };
                bool anyPending = std::any_of(casters.begin(), casters.end(), pending);
                if (anyPending)
                    for (auto* caster : casters)
                    {
                        ++pendingWindowSamples;
                        if (!pending(caster))
                            ++crossSourcePendingRejections;
                        ASSERT_FALSE(PlayerbotPve::ObservePveUkMetalworkerCohortWindow(*caster, *_player, casters,
                                                                                       _player->GetPhaseMask(), 1000))
                            << "pending shared source with observed spawn=" << caster->GetSpawnId()
                            << " ownPending=" << pending(caster);
                    }
                if (!anyPending && stacks != lastWindowStacks)
                {
                    auto health = _player->GetHealth();
                    auto mana = _player->GetPower(POWER_MANA);
                    auto armor = _player->GetArmor();
                    std::array<std::int32_t, 2> timers{casters[0]->getAttackTimer(BASE_ATTACK),
                                                       casters[1]->getAttackTimer(BASE_ATTACK)};
                    for (auto* caster : casters)
                    {
                        auto window = PlayerbotPve::ObservePveUkMetalworkerCohortWindow(*caster, *_player, casters,
                                                                                        _player->GetPhaseMask(), 1000);
                        ASSERT_TRUE(window) << "quiescent spawn=" << caster->GetSpawnId();
                        EXPECT_EQ(window->ArmorSourceCasters, 2u);
                        EXPECT_LE(window->MinimumConditionalArmor, _player->GetArmor());
                        std::array<Creature*, 1> missing{caster == casters[0] ? casters[1] : casters[0]};
                        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerCohortWindow(*caster, *_player, missing,
                                                                                       _player->GetPhaseMask(), 1000));
                    }
                    EXPECT_EQ(_player->GetHealth(), health);
                    EXPECT_EQ(_player->GetPower(POWER_MANA), mana);
                    EXPECT_EQ(_player->GetArmor(), armor);
                    for (std::size_t index = 0; index < casters.size(); ++index)
                        EXPECT_EQ(casters[index]->getAttackTimer(BASE_ATTACK), timers[index]);
                    lastWindowStacks = stacks;
                    ++windowSamples;
                }
                maximumStacks = std::max(maximumStacks, static_cast<std::uint32_t>(stacks));
                lastStacks = stacks;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        EXPECT_TRUE(_player->IsAlive());
        EXPECT_TRUE(originalAuraCaster);
        EXPECT_EQ(maximumStacks, 5u);
        EXPECT_GT(observedChanges, 1u);
        EXPECT_TRUE(foreignSingleCasterRejected);
        EXPECT_GT(windowSamples, 1u);
        EXPECT_GT(pendingWindowSamples, 0u);
        EXPECT_GT(crossSourcePendingRejections, 0u);
        EXPECT_EQ(lastWindowStacks, 5u);
        RecordProperty("native_shared_sunder_quiescent_window_samples", windowSamples);
        RecordProperty("native_shared_sunder_pending_window_rejections", pendingWindowSamples);
        RecordProperty("native_shared_sunder_other_caster_pending_window_rejections", crossSourcePendingRejections);
        for (auto* caster : casters)
        {
            auto casts =
                std::count_if(NativeEncounterCastHook::ForgeCasts.begin(), NativeEncounterCastHook::ForgeCasts.end(),
                              [&](auto const& value)
                              { return value.first == caster->GetGUID().GetRawValue() && value.second == spell; });
            EXPECT_GE(casts, 2);
            RecordProperty("native_shared_sunder_spawn_" + std::to_string(caster->GetSpawnId()) + "_casts", casts);
            caster->AttackStop();
            caster->GetCombatManager().EndAllCombat();
        }
        _player->GetCombatManager().EndAllCombat();
        RecordProperty("native_shared_sunder_spell", spell);
        RecordProperty("native_shared_sunder_original_aura_caster", originalAuraCaster.GetRawValue());
        RecordProperty("native_shared_sunder_maximum_stacks", maximumStacks);
        RecordProperty("native_shared_sunder_observed_stack_changes", observedChanges);
        RecordProperty("native_shared_sunder_foreign_single_caster_rejected", foreignSingleCasterRejected ? 1 : 0);
        RecordProperty("native_shared_sunder_supplied_initial_aggro_casters", 2);
        RecordProperty("native_shared_sunder_manual_npc_casts", 0);
        RecordProperty("native_shared_sunder_full_workload", 0);
        RecordProperty("native_shared_sunder_pull_permission", 0);
        RecordProperty("native_shared_sunder_cohort_initial_uses_worst_source",
                       initialCohort->UsesWorstNewAuraCaster ? 1 : 0);
        RecordProperty("native_shared_sunder_cohort_initial_reference_caster", initialCohort->ReferenceCaster);
        RecordProperty("native_shared_sunder_cohort_stack_snapshot_controls", observedChanges);
    }

    void CheckUkNativeFieryWeaponProc(std::uint8_t difficulty, bool enraged = false, bool shieldWall = false,
                                      bool sunderArmor = false, bool scaledArmor = false,
                                      bool criticalVulnerability = false)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original forge SmartAI and spell metadata in the private fixture";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sObjectMgr->LoadCreatureAddons();
        sCreatureTextMgr->LoadCreatureTexts();
        sSmartScriptMgr->LoadSmartAIFromDB();
        ASSERT_EQ(sSmartScriptMgr->GetScript(24078, SMART_SCRIPT_TYPE_CREATURE).size(), 4u);
        ASSERT_EQ(sSmartScriptMgr->GetScript(24080, SMART_SCRIPT_TYPE_CREATURE).size(), 4u);
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 986574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto* caster = scene.Find(125895);
        ASSERT_TRUE(caster && caster->IsAlive() && dynamic_cast<SmartAI*>(caster->AI()));
        ASSERT_EQ(caster->GetEntry(), 24078u);
        auto* aura = caster->GetAura(43929, caster->GetGUID());
        auto const* passive = sSpellMgr->GetSpellInfo(43929);
        auto const* fire = sSpellMgr->GetSpellInfo(43928);
        ASSERT_TRUE(passive);
        ASSERT_TRUE(fire);
        ASSERT_TRUE(aura) << "Original spawn addon must apply its own43929";
        ASSERT_TRUE(aura->GetEffect(EFFECT_0));
        EXPECT_EQ(passive->Effects[0].ApplyAuraName, SPELL_AURA_PROC_TRIGGER_SPELL);
        EXPECT_EQ(passive->Effects[0].TriggerSpell, 43928u);
        auto combatEvents = PlayerbotPve::ObservePveUkMetalworkerCombatEvents(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(combatEvents);
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcScheduledCasts(*caster, caster->GetPhaseMask()));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerCombatEvents(*caster, 0));
        EXPECT_EQ(combatEvents->Sunder.Input.Spell, difficulty ? 59608u : 15572u);
        EXPECT_EQ(combatEvents->Sunder.InitialMinimumMs, 2000u);
        EXPECT_EQ(combatEvents->Sunder.InitialMaximumMs, 2000u);
        EXPECT_EQ(combatEvents->Sunder.RepeatMinimumMs, 7000u);
        EXPECT_EQ(combatEvents->Sunder.RepeatMaximumMs, 7000u);
        EXPECT_EQ(combatEvents->Sunder.RemainingMs, 2000u);
        EXPECT_FALSE(combatEvents->Sunder.OneShot);
        EXPECT_EQ(combatEvents->Enrage.Input.Spell, 8599u);
        EXPECT_EQ(combatEvents->Enrage.MinimumHealthPercent, 0u);
        EXPECT_EQ(combatEvents->Enrage.MaximumHealthPercent, 30u);
        EXPECT_EQ(combatEvents->Enrage.ChancePercent, 100u);
        EXPECT_FALSE(combatEvents->Enrage.AlreadyProcessed);
        EXPECT_EQ(combatEvents->Enrage.LinkEvent, combatEvents->EnrageTalkEvent);
        auto sunderOpportunities = PlayerbotPve::CountPveNpcScheduledCastOpportunities(combatEvents->Sunder, 30000);
        ASSERT_TRUE(sunderOpportunities);
        EXPECT_EQ(*sunderOpportunities, 5u);
        EXPECT_EQ(passive->ProcFlags, PROC_FLAG_DONE_MELEE_AUTO_ATTACK | PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS);
        EXPECT_FLOAT_EQ(passive->ProcChance, 100.0f);
        auto const* nativeRule = sSpellMgr->GetSpellProcEntry(43929);
        ASSERT_TRUE(nativeRule);
        auto observeWeapon = [&]() -> std::optional<PlayerbotPve::PveNpcMainhandWeaponInput>
        {
            auto health = caster->GetHealth();
            auto mana = caster->GetPower(POWER_MANA);
            auto timer = caster->getAttackTimer(BASE_ATTACK);
            auto fieldMinimum = caster->GetFloatValue(UNIT_FIELD_MINDAMAGE);
            auto fieldMaximum = caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE);
            auto observed = PlayerbotPve::ObservePveNpcMainhandWeaponInput(*caster);
            EXPECT_EQ(caster->GetHealth(), health);
            EXPECT_EQ(caster->GetPower(POWER_MANA), mana);
            EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), timer);
            EXPECT_FLOAT_EQ(caster->GetFloatValue(UNIT_FIELD_MINDAMAGE), fieldMinimum);
            EXPECT_FLOAT_EQ(caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE), fieldMaximum);
            if (observed)
            {
                std::array<float, 2> reference{};
                caster->CalculateMinMaxDamage(BASE_ATTACK, false, false, reference[0], reference[1], 0);
                EXPECT_EQ(observed->BeforeTotalPercent, reference);
                caster->CalculateMinMaxDamage(BASE_ATTACK, false, true, reference[0], reference[1], 0);
                EXPECT_EQ(observed->Current, reference);
                EXPECT_FLOAT_EQ(observed->Current[0], fieldMinimum);
                EXPECT_FLOAT_EQ(observed->Current[1], fieldMaximum);
                EXPECT_EQ(observed->Interval.BaseIntervalMs, caster->GetAttackTime(BASE_ATTACK));
                EXPECT_FLOAT_EQ(observed->Interval.SpeedMultiplier, caster->m_modAttackSpeedPct[BASE_ATTACK]);
            }
            return observed;
        };
        auto initialWeapon = observeWeapon();
        ASSERT_TRUE(initialWeapon);
        EXPECT_FLOAT_EQ(initialWeapon->TotalPercentMultiplier, 1.0f);
        EXPECT_FALSE(initialWeapon->Disarmed);
        EXPECT_GT(initialWeapon->Current[0], 0.0f);
        auto initialEnragePotential =
            PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(initialEnragePotential);
        EXPECT_FALSE(initialEnragePotential->EnrageActive);
        EXPECT_EQ(initialEnragePotential->CurrentWeapon.Current, initialWeapon->Current);
        EXPECT_GT(initialEnragePotential->EnragedWeapon[0], initialWeapon->Current[0]);
        EXPECT_LT(initialEnragePotential->EnragedResetIntervalMs, initialWeapon->Interval.ResetIntervalMs);
        auto beforeSourceHealth = caster->GetHealth();
        auto beforeSourceMana = caster->GetPower(POWER_MANA);
        auto beforeSourceTimer = caster->getAttackTimer(BASE_ATTACK);
        auto procSource = PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 43929);
        ASSERT_TRUE(procSource);
        EXPECT_EQ(procSource->Caster, caster->GetGUID().GetRawValue());
        EXPECT_EQ(procSource->AuraSpell, 43929u);
        EXPECT_EQ(procSource->ConfiguredTriggerSpell, 43928u);
        EXPECT_EQ(procSource->ProcFlags, nativeRule->ProcFlags);
        EXPECT_EQ(procSource->ProcFlags, PROC_FLAG_DONE_MELEE_AUTO_ATTACK | PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS);
        EXPECT_EQ(procSource->SpellTypeMask, nativeRule->SpellTypeMask);
        EXPECT_EQ(procSource->SpellPhaseMask, nativeRule->SpellPhaseMask);
        EXPECT_EQ(procSource->HitMask, nativeRule->HitMask);
        EXPECT_EQ(procSource->AttributesMask, nativeRule->AttributesMask);
        EXPECT_EQ(procSource->DisableEffectsMask, nativeRule->DisableEffectsMask);
        EXPECT_EQ(procSource->SchoolMask, nativeRule->SchoolMask);
        EXPECT_EQ(procSource->SpellFamilyName, nativeRule->SpellFamilyName);
        for (std::size_t index = 0; index < 3; ++index)
            EXPECT_EQ(procSource->SpellFamilyMask[index], nativeRule->SpellFamilyMask[index]);
        EXPECT_FLOAT_EQ(procSource->Chance, nativeRule->Chance);
        EXPECT_FLOAT_EQ(procSource->ProcsPerMinute, nativeRule->ProcsPerMinute);
        EXPECT_EQ(procSource->ConfiguredCooldownMs, nativeRule->Cooldown.count());
        EXPECT_EQ(procSource->CanProcFromTriggered, passive->HasAttribute(SPELL_ATTR3_CAN_PROC_FROM_PROCS));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 0));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 42780));
        EXPECT_EQ(caster->GetHealth(), beforeSourceHealth);
        EXPECT_EQ(caster->GetPower(POWER_MANA), beforeSourceMana);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), beforeSourceTimer);
        EXPECT_EQ(aura->GetCharges(), 0u);
        EXPECT_EQ(fire->SchoolMask, SPELL_SCHOOL_MASK_FIRE);
        EXPECT_EQ(fire->Effects[0].Effect, SPELL_EFFECT_SCHOOL_DAMAGE);
        EXPECT_EQ(fire->Effects[0].CalcValue(caster), 200);

        _player = CreateTestPlayer(986590 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, sunderArmor ? CLASS_WARRIOR : CLASS_PRIEST);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(std::min<std::uint32_t>(80, caster->GetLevel()));
        _player->SetMaxHealth(1000000);
        _player->SetHealth(1000000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->Relocate(caster->GetPositionX() + 1.0f, caster->GetPositionY(), caster->GetPositionZ(), 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();
        if (sunderArmor)
        {
            // Supplied native stat inputs, not a raw armor field that the next aura would overwrite.
            _player->SetCanModifyStats(true);
            _player->SetStat(STAT_AGILITY, scaledArmor ? 123.0f : 0.0f);
            _player->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, 20000.0f);
            _player->SetStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, scaledArmor ? 250.25f : 0.0f);
            _player->SetStatPctModifier(UNIT_MOD_ARMOR, BASE_PCT, scaledArmor ? 1.13f : 1.0f);
            _player->SetStatPctModifier(UNIT_MOD_ARMOR, TOTAL_PCT, scaledArmor ? 1.17f : 1.0f);
            _player->UpdateArmor();
            if (!scaledArmor)
                ASSERT_EQ(_player->GetArmor(), 20000u);
        }
        ASSERT_EQ(_player->GetResistance(SPELL_SCHOOL_FIRE), 0);
        if (shieldWall)
            ASSERT_TRUE(_player->AddAura(871, _player));  // Supplied original target modifier, not cast authority.
        if (criticalVulnerability)
        {
            auto* vulnerability = caster->AddAura(22959, _player);
            ASSERT_TRUE(vulnerability && vulnerability->GetEffect(EFFECT_0));
            auto* effect = vulnerability->GetEffect(EFFECT_0);
            ASSERT_TRUE(effect->GetAuraType() == SPELL_AURA_MOD_ATTACKER_SPELL_CRIT_CHANCE ||
                        effect->GetAuraType() == SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE)
                << "original22959 auraType=" << effect->GetAuraType();
            effect->ChangeAmount(200);  // Explicit target vulnerability input, not an NPC cast/damage result.
        }
        if (enraged)
            caster->SetHealth(std::max(1u, caster->GetMaxHealth() * 30u / 100u));  // Original health event selects8599.
        auto targetHealth = _player->GetHealth();
        auto targetMana = _player->GetPower(POWER_MANA);
        auto stage = PlayerbotPve::ObservePveNpcFireSpellDamageStage(*caster, *_player, *fire, EFFECT_0);
        ASSERT_TRUE(stage);
        EXPECT_EQ(stage->Bonus.Spell, 43928u);
        EXPECT_EQ(stage->Bonus.Base.Minimum, 200);
        EXPECT_EQ(stage->Bonus.Base.Maximum, 200);
        EXPECT_EQ(stage->Bonus.Done[0], 200u);
        EXPECT_EQ(stage->Bonus.Done[1], 200u);
        float takenMultiplier = 1.0f;
        if (shieldWall)
            AddPct(takenMultiplier, -60.0f);
        auto expectedTaken = static_cast<std::uint32_t>(200.0f * takenMultiplier);
        EXPECT_EQ(stage->Bonus.Taken[0], expectedTaken);
        EXPECT_EQ(stage->Bonus.Taken[1], expectedTaken);
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcDirectSpellDamageStage(*caster, *_player, *fire, EFFECT_0));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcFireSpellDamageStage(*caster, *_player, *fire, MAX_SPELL_EFFECTS));
        auto const* physical = sSpellMgr->GetSpellInfo(42780);
        ASSERT_TRUE(physical);
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcFireSpellDamageStage(*caster, *_player, *physical, EFFECT_0));
        EXPECT_EQ(_player->GetHealth(), targetHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), targetMana);

        auto beforeWindowCasterHealth = caster->GetHealth();
        auto beforeWindowCasterMana = caster->GetPower(POWER_MANA);
        auto beforeWindowCasterTimer = caster->getAttackTimer(BASE_ATTACK);
        auto initialWindow =
            PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, caster->GetPhaseMask(), 60000);
        ASSERT_TRUE(initialWindow)
            << "fireClass=" << unsigned(fire->DmgClass) << " fireTarget=" << fire->Effects[0].TargetA.GetTarget()
            << " sunderClass=" << unsigned(sSpellMgr->GetSpellInfo(difficulty ? 59608 : 15572)->DmgClass)
            << " sunderTarget=" << sSpellMgr->GetSpellInfo(difficulty ? 59608 : 15572)->Effects[0].TargetA.GetTarget()
            << " sunderExtra1=" << sSpellMgr->GetSpellInfo(difficulty ? 59608 : 15572)->Effects[1].Effect
            << " sunderExtra2=" << sSpellMgr->GetSpellInfo(difficulty ? 59608 : 15572)->Effects[2].Effect;
        EXPECT_EQ(caster->GetHealth(), beforeWindowCasterHealth);
        EXPECT_EQ(caster->GetPower(POWER_MANA), beforeWindowCasterMana);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), beforeWindowCasterTimer);
        EXPECT_EQ(_player->GetHealth(), targetHealth);
        EXPECT_EQ(_player->GetPower(POWER_MANA), targetMana);
        EXPECT_EQ(initialWindow->HorizonMs, 60000u);
        EXPECT_EQ(initialWindow->SunderCastOpportunities, 9u);
        EXPECT_EQ(initialWindow->MaximumSunderStacks, 5u);
        EXPECT_EQ(initialWindow->CurrentFireStage.Bonus, stage->Bonus);
        EXPECT_FLOAT_EQ(initialWindow->NativeFireDoneCritPercent, -100.0f);
        EXPECT_FLOAT_EQ(
            initialWindow->NativeFireTakenCritPercent,
            _player->SpellTakenCritChance(caster, fire, fire->GetSchoolMask(), -100.0f, BASE_ATTACK, false));
        auto expectedCritical = criticalVulnerability && initialWindow->FireCriticalChanceUpperPercent >= 100.0f;
        auto expectedFireMinimum = expectedCritical
                                       ? Unit::SpellCriticalDamageBonus(caster, fire, stage->Bonus.Taken[0], _player)
                                       : stage->Bonus.Taken[0];
        auto expectedFireMaximum = expectedCritical
                                       ? Unit::SpellCriticalDamageBonus(caster, fire, stage->Bonus.Taken[1], _player)
                                       : stage->Bonus.Taken[1];
        if (!criticalVulnerability)
            EXPECT_FLOAT_EQ(initialWindow->FireCriticalChanceUpperPercent, 0.0f);
        else if (fire->DmgClass == SPELL_DAMAGE_CLASS_MAGIC && fire->IsCritCapable() &&
                 !fire->HasAttribute(SPELL_ATTR2_CANT_CRIT))
            EXPECT_TRUE(expectedCritical);
        auto zeroWindow = PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, caster->GetPhaseMask(), 0);
        ASSERT_TRUE(zeroWindow);
        EXPECT_EQ(zeroWindow->MainhandOpportunities, 1u);
        EXPECT_EQ(zeroWindow->NominalMainhandOpportunities, 1u);
        EXPECT_GE(initialWindow->MainhandOpportunities, initialWindow->NominalMainhandOpportunities);
        EXPECT_GE(initialWindow->MaximumFieryProcOpportunities, initialWindow->NominalFieryProcOpportunities);
        EXPECT_GT(initialWindow->PhysicalStagePerSwingUpper, 0u);
        EXPECT_EQ(zeroWindow->SunderCastOpportunities, 0u);
        EXPECT_EQ(zeroWindow->MaximumFieryProcOpportunities, 1u);
        EXPECT_EQ(zeroWindow->MinimumConditionalArmor, _player->GetArmor());
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, caster->GetPhaseMask(), 120001));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, 0, 1000));

        if (criticalVulnerability)
        {
            auto* vulnerability = _player->GetAura(22959, caster->GetGUID());
            ASSERT_TRUE(vulnerability && vulnerability->GetEffect(EFFECT_0));
            auto* effect = vulnerability->GetEffect(EFFECT_0);
            auto savedAmount = effect->GetAmount();
            effect->SetAmount(std::numeric_limits<std::int32_t>::min());  // Explicit raw invalid modifier input.
            EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, caster->GetPhaseMask(), 1000));
            effect->SetAmount(savedAmount);
            ASSERT_TRUE(PlayerbotPve::ObservePveUkMetalworkerWindow(*caster, *_player, caster->GetPhaseMask(), 1000));
            EXPECT_EQ(_player->GetHealth(), targetHealth);
            EXPECT_EQ(_player->GetPower(POWER_MANA), targetMana);
            EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), beforeWindowCasterTimer);
            RecordProperty("native_forge_window_invalid_crit_modifier_rejected_and_restored", 1);
        }

        struct CaptureScope
        {
            CaptureScope() { NativeEncounterCastHook::CaptureForge = true; }
            ~CaptureScope() { NativeEncounterCastHook::CaptureForge = false; }
        } capture;
        NativeEncounterCastHook::ForgeProcs.clear();
        NativeEncounterCastHook::ForgeCasts.clear();
        NativeEncounterCastHook::ForgeUnmatched = 0;
        // Supplied placement, target level/health and initial aggro isolate original NPC AI.
        // No NPC spell, attack timer, hit/crit result or damage value is supplied.
        caster->AI()->AttackStart(_player);
        ASSERT_EQ(caster->GetVictim(), _player);
        auto successful = []
        {
            return std::count_if(NativeEncounterCastHook::ForgeProcs.begin(), NativeEncounterCastHook::ForgeProcs.end(),
                                 [](auto const& value)
                                 { return value.Completed && value.Processed && value.Miss == SPELL_MISS_NONE; });
        };
        auto sunder = difficulty ? 59608u : 15572u;
        auto const* sunderInfo = sSpellMgr->GetSpellInfo(sunder);
        ASSERT_TRUE(sunderInfo);
        auto initialArmorPotential =
            PlayerbotPve::ObservePveUkSunderArmorPotential(*caster, *_player, caster->GetPhaseMask());
        ASSERT_TRUE(initialArmorPotential);
        EXPECT_EQ(initialArmorPotential->CurrentStacks, 0u);
        EXPECT_EQ(initialArmorPotential->ArmorByStacks[0], _player->GetArmor());
        std::set<std::uint32_t> sunderStacks;
        std::uint32_t armorReferences = 0;
        auto observeArmor = [&]
        {
            if (!sunderArmor)
                return;
            auto* active = _player->GetAura(sunder, caster->GetGUID());
            auto stacks = active ? static_cast<std::uint32_t>(active->GetStackAmount()) : 0u;
            if (!sunderStacks.insert(stacks).second)
                return;
            ASSERT_LE(stacks, 5u);
            auto perStack = difficulty ? -1500 : -12 * (static_cast<std::int32_t>(caster->GetLevel()) - 1);
            EXPECT_EQ(sunderInfo->Effects[0].CalcValue(caster), perStack);
            if (active)
            {
                ASSERT_TRUE(active->GetEffect(EFFECT_0));
                EXPECT_EQ(active->GetEffect(EFFECT_0)->GetAmount(), perStack * static_cast<std::int32_t>(stacks));
            }
            auto expectedArmor = _player->GetArmor();
            if (!scaledArmor)
                EXPECT_EQ(expectedArmor,
                          static_cast<std::uint32_t>(20000 + perStack * static_cast<std::int32_t>(stacks)));
            auto beforePotentialHealth = _player->GetHealth();
            auto beforePotentialMana = _player->GetPower(POWER_MANA);
            auto potential = PlayerbotPve::ObservePveUkSunderArmorPotential(*caster, *_player, caster->GetPhaseMask());
            ASSERT_TRUE(potential);
            EXPECT_EQ(potential->CurrentStacks, stacks);
            EXPECT_EQ(potential->ArmorByStacks, initialArmorPotential->ArmorByStacks);
            EXPECT_EQ(initialArmorPotential->ArmorByStacks[stacks], expectedArmor);
            EXPECT_EQ(_player->GetHealth(), beforePotentialHealth);
            EXPECT_EQ(_player->GetPower(POWER_MANA), beforePotentialMana);
            EXPECT_EQ(_player->GetArmor(), expectedArmor);
            EXPECT_FALSE(PlayerbotPve::ObservePveUkSunderArmorPotential(*caster, *_player, 0));
            auto health = _player->GetHealth();
            auto mana = _player->GetPower(POWER_MANA);
            for (auto amount : {1u, 127u, 1000u, 10000u})
            {
                auto armor = PlayerbotPve::ObservePveNpcArmorDamageStage(*caster, *_player, {amount, amount});
                ASSERT_TRUE(armor);
                EXPECT_EQ(armor->Armor, expectedArmor);
                EXPECT_TRUE(armor->ArmorApplied);
                EXPECT_TRUE(armor->IsConsistent());
                auto reference =
                    Unit::CalcArmorReducedDamage(caster, _player, amount, nullptr, caster->GetLevel(), BASE_ATTACK);
                EXPECT_EQ(armor->Minimum, reference);
                EXPECT_EQ(armor->Maximum, reference);
                ++armorReferences;
            }
            EXPECT_EQ(_player->GetHealth(), health);
            EXPECT_EQ(_player->GetPower(POWER_MANA), mana);
        };
        observeArmor();
        auto maximumTicks = sunderArmor ? 2000u : 800u;
        for (std::uint32_t tick = 0;
             tick < maximumTicks && (successful() < 3 || (sunderArmor && !sunderStacks.contains(5))) &&
             _player->IsAlive();
             ++tick)
        {
            GameTime::UpdateGameTimers();
            caster->Update(25);
            _player->Unit::Update(25);
            observeArmor();
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        ASSERT_GE(successful(), 3);
        if (sunderArmor)
        {
            EXPECT_EQ(sunderStacks, (std::set<std::uint32_t>{0, 1, 2, 3, 4, 5}));
            EXPECT_EQ(armorReferences, 24u);
            RecordProperty("native_forge_sunder_actual_stack_states", sunderStacks.size());
            RecordProperty("native_forge_sunder_native_armor_references", armorReferences);
            RecordProperty("native_forge_sunder_original_npc_casts_supplied", 0);
            RecordProperty("native_forge_sunder_supplied_native_base_armor", 20000);
            RecordProperty("native_forge_sunder_final_current_armor", _player->GetArmor());
            RecordProperty("native_forge_sunder_future_capacity_granted", 0);
            RecordProperty("native_forge_sunder_stack_armor_alternatives_match_native", 6);
            RecordProperty("native_forge_sunder_supplied_scaled_armor_fixture", scaledArmor ? 1 : 0);
            if (scaledArmor)
            {
                auto beforeClampArmor = _player->GetArmor();
                std::array savedArmorInputs{_player->GetStat(STAT_AGILITY),
                                            _player->GetFlatModifierValue(UNIT_MOD_ARMOR, BASE_VALUE),
                                            _player->GetFlatModifierValue(UNIT_MOD_ARMOR, TOTAL_VALUE),
                                            _player->GetPctModifierValue(UNIT_MOD_ARMOR, BASE_PCT),
                                            _player->GetPctModifierValue(UNIT_MOD_ARMOR, TOTAL_PCT)};
                auto* ownSunder = _player->GetAura(sunder, caster->GetGUID());
                ASSERT_TRUE(ownSunder && ownSunder->GetEffect(EFFECT_0));
                _player->SetStat(STAT_AGILITY, 0.0f);
                _player->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, 100.0f);
                _player->SetStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE,
                                             static_cast<float>(ownSunder->GetEffect(EFFECT_0)->GetAmount()));
                _player->SetStatPctModifier(UNIT_MOD_ARMOR, BASE_PCT, 1.0f);
                _player->SetStatPctModifier(UNIT_MOD_ARMOR, TOTAL_PCT, 1.0f);
                _player->UpdateArmor();  // Explicit native clamp fixture, not a product-side armor correction.
                EXPECT_EQ(_player->GetArmor(), 0u);
                auto clamped =
                    PlayerbotPve::ObservePveUkSunderArmorPotential(*caster, *_player, caster->GetPhaseMask());
                ASSERT_TRUE(clamped);
                EXPECT_EQ(clamped->ArmorByStacks[0], 100u);
                for (std::size_t stack = 1; stack < clamped->ArmorByStacks.size(); ++stack)
                    EXPECT_EQ(clamped->ArmorByStacks[stack], 0u);
                _player->SetStat(STAT_AGILITY, savedArmorInputs[0]);
                _player->SetStatFlatModifier(UNIT_MOD_ARMOR, BASE_VALUE, savedArmorInputs[1]);
                _player->SetStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, savedArmorInputs[2]);
                _player->SetStatPctModifier(UNIT_MOD_ARMOR, BASE_PCT, savedArmorInputs[3]);
                _player->SetStatPctModifier(UNIT_MOD_ARMOR, TOTAL_PCT, savedArmorInputs[4]);
                _player->UpdateArmor();
                EXPECT_EQ(_player->GetArmor(), beforeClampArmor);
                RecordProperty("native_forge_sunder_native_negative_armor_clamp", 1);
                RecordProperty("native_forge_sunder_explicit_clamp_fixture_restored", 1);
            }
        }
        EXPECT_EQ(NativeEncounterCastHook::ForgeUnmatched, 0u);
        std::uint64_t fireHealthLoss = 0;
        for (auto const& value : NativeEncounterCastHook::ForgeProcs)
        {
            EXPECT_EQ(value.Caster, caster->GetGUID().GetRawValue());
            EXPECT_EQ(value.Target, _player->GetGUID());
            EXPECT_EQ(value.SourceAura, 43929u);
            EXPECT_EQ(value.SourceEffect, 0u);
            EXPECT_EQ(value.AuraCaster, caster->GetGUID());
            if (!value.Completed || !value.Processed || value.Miss != SPELL_MISS_NONE)
                continue;
            EXPECT_EQ(value.Critical, expectedCritical);
            ASSERT_GE(value.HealthBefore, value.HealthAfter);
            auto loss = value.HealthBefore - value.HealthAfter;
            EXPECT_GT(loss, 0u);
            ASSERT_GE(value.PreCriticalDamage, 0);
            EXPECT_GE(static_cast<std::uint32_t>(value.PreCriticalDamage), stage->Bonus.Taken[0]);
            EXPECT_LE(static_cast<std::uint32_t>(value.PreCriticalDamage), stage->Bonus.Taken[1]);
            auto criticalReference =
                value.Critical ? Unit::SpellCriticalDamageBonus(
                                     caster, fire, static_cast<std::uint32_t>(value.PreCriticalDamage), _player)
                               : static_cast<std::uint32_t>(value.PreCriticalDamage);
            EXPECT_EQ(loss, criticalReference);
            EXPECT_GE(loss, expectedFireMinimum);
            EXPECT_LE(loss, expectedFireMaximum);
            fireHealthLoss += loss;
        }
        if (enraged)
        {
            EXPECT_TRUE(caster->HasAura(8599));
            auto events = PlayerbotPve::ObservePveUkMetalworkerCombatEvents(*caster, caster->GetPhaseMask());
            ASSERT_TRUE(events);
            EXPECT_TRUE(events->Enrage.AlreadyProcessed);
            auto current = PlayerbotPve::ObservePveNpcFireSpellDamageStage(*caster, *_player, *fire, EFFECT_0);
            ASSERT_TRUE(current);
            EXPECT_EQ(current->Bonus, stage->Bonus);  // Physical Enrage must not amplify the fire component.
            auto enragedWeapon = observeWeapon();
            ASSERT_TRUE(enragedWeapon);
            auto* enrage = caster->GetAura(8599, caster->GetGUID());
            ASSERT_TRUE(enrage && enrage->GetEffect(EFFECT_0) && enrage->GetEffect(EFFECT_1));
            EXPECT_EQ(enrage->GetEffect(EFFECT_0)->GetAuraType(), SPELL_AURA_MOD_DAMAGE_PERCENT_DONE);
            EXPECT_EQ(enrage->GetEffect(EFFECT_1)->GetAuraType(), SPELL_AURA_MOD_MELEE_HASTE);
            EXPECT_EQ(enrage->GetEffect(EFFECT_0)->GetAmount(), static_cast<std::int32_t>(caster->GetLevel()) + 9);
            EXPECT_EQ(enrage->GetEffect(EFFECT_1)->GetAmount(), 30);
            float percent = 1.0f;
            AddPct(percent, enrage->GetEffect(EFFECT_0)->GetAmount());
            EXPECT_FLOAT_EQ(enragedWeapon->TotalPercentMultiplier, percent);
            for (std::size_t edge = 0; edge < 2; ++edge)
                EXPECT_FLOAT_EQ(enragedWeapon->Current[edge], enragedWeapon->BeforeTotalPercent[edge] * percent);
            EXPECT_GT(enragedWeapon->Current[0], initialWeapon->Current[0]);
            EXPECT_LT(enragedWeapon->Interval.ResetIntervalMs, initialWeapon->Interval.ResetIntervalMs);
            EXPECT_FLOAT_EQ(enragedWeapon->Interval.SpeedMultiplier, initialWeapon->Interval.SpeedMultiplier / 1.3f);
            RecordProperty("native_forge_weapon_before_total_pct_min", enragedWeapon->BeforeTotalPercent[0]);
            RecordProperty("native_forge_weapon_current_min", enragedWeapon->Current[0]);
            RecordProperty("native_forge_weapon_current_total_pct", enragedWeapon->TotalPercentMultiplier);
            RecordProperty("native_forge_weapon_initial_reset_ms", initialWeapon->Interval.ResetIntervalMs);
            RecordProperty("native_forge_weapon_enraged_reset_ms", enragedWeapon->Interval.ResetIntervalMs);
            RecordProperty("native_forge_weapon_initial_base_ms", initialWeapon->Interval.BaseIntervalMs);
            RecordProperty("native_forge_weapon_enraged_base_ms", enragedWeapon->Interval.BaseIntervalMs);
            auto currentPotential =
                PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask());
            ASSERT_TRUE(currentPotential);
            EXPECT_TRUE(currentPotential->EnrageActive);
            EXPECT_EQ(currentPotential->EnragedWeapon, initialEnragePotential->EnragedWeapon);
            EXPECT_EQ(currentPotential->EnragedWeapon, enragedWeapon->Current);
            EXPECT_EQ(currentPotential->EnragedResetIntervalMs, enragedWeapon->Interval.ResetIntervalMs);
            EXPECT_EQ(currentPotential->EnragedResetIntervalMs, initialEnragePotential->EnragedResetIntervalMs);
            RecordProperty("native_forge_enrage_potential_matches_actual_without_reapplication", 1);
            RecordProperty("native_forge_enrage_potential_reset_ms", currentPotential->EnragedResetIntervalMs);
        }

        EXPECT_GE(std::count_if(NativeEncounterCastHook::ForgeCasts.begin(), NativeEncounterCastHook::ForgeCasts.end(),
                                [&](auto const& value) { return value.second == sunder; }),
                  1);
        EXPECT_LE(NativeEncounterCastHook::ForgeProcs.size(), initialWindow->MaximumFieryProcOpportunities);
        EXPECT_LE(fireHealthLoss, initialWindow->ConditionalFireStageDamage);
        EXPECT_LE(fireHealthLoss, initialWindow->ConditionalFireStageDamageWithCritical);
        RecordProperty("native_forge_window_native_fire_done_crit_percent", initialWindow->NativeFireDoneCritPercent);
        RecordProperty("native_forge_window_native_fire_taken_crit_percent", initialWindow->NativeFireTakenCritPercent);
        RecordProperty("native_forge_window_fire_critical_chance_upper_percent",
                       initialWindow->FireCriticalChanceUpperPercent);
        RecordProperty("native_forge_window_fire_critical_per_proc", initialWindow->FireCriticalStagePerProc);
        RecordProperty("native_forge_window_expected_current_proc_crit", expectedCritical ? 1 : 0);
        RecordProperty("native_forge_window_supplied_target_crit_vulnerability", criticalVulnerability ? 1 : 0);
        RecordProperty("native_forge_window_expected_current_proc_damage", expectedFireMaximum);
        RecordProperty("native_forge_window_conditional_fire_with_critical",
                       initialWindow->ConditionalFireStageDamageWithCritical);
        auto totalHealthLoss = static_cast<std::uint64_t>(targetHealth) - _player->GetHealth();
        ASSERT_GE(totalHealthLoss, fireHealthLoss);
        auto physicalHealthLoss = totalHealthLoss - fireHealthLoss;
        EXPECT_LE(physicalHealthLoss, initialWindow->ConditionalPhysicalStageDamage);
        RecordProperty("native_forge_window_observed_physical_health_loss", physicalHealthLoss);
        RecordProperty("native_forge_window_conditional_physical_stage_damage",
                       initialWindow->ConditionalPhysicalStageDamage);
        RecordProperty("native_forge_window_nominal_mainhand_opportunities",
                       initialWindow->NominalMainhandOpportunities);
        RecordProperty("native_forge_window_nominal_fiery_opportunities", initialWindow->NominalFieryProcOpportunities);
        RecordProperty("native_forge_window_nominal_fire_stage_damage", initialWindow->NominalFireStageDamage);
        RecordProperty("native_forge_window_horizon_ms", initialWindow->HorizonMs);
        RecordProperty("native_forge_window_minimum_mainhand_interval_ms", initialWindow->MinimumMainhandIntervalMs);
        RecordProperty("native_forge_window_mainhand_opportunities", initialWindow->MainhandOpportunities);
        RecordProperty("native_forge_window_sunder_cast_opportunities", initialWindow->SunderCastOpportunities);
        RecordProperty("native_forge_window_sunder_proc_opportunities", initialWindow->SunderProcOpportunities);
        RecordProperty("native_forge_window_maximum_fiery_procs", initialWindow->MaximumFieryProcOpportunities);
        RecordProperty("native_forge_window_conditional_fire_stage_damage", initialWindow->ConditionalFireStageDamage);
        RecordProperty("native_forge_window_observed_fire_health_loss", fireHealthLoss);
        RecordProperty("native_forge_window_full_npc_workload", 0);
        RecordProperty("native_forge_window_pull_permission", 0);
        auto procs = NativeEncounterCastHook::ForgeProcs.size();
        auto health = _player->GetHealth();
        caster->RemoveAurasDueToSpell(43929);  // Explicit negative control; ordinary NPC AI remains active.
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        ASSERT_FALSE(caster->HasAura(43929));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 43929));
        for (std::uint32_t tick = 0; tick < 200 && _player->IsAlive(); ++tick)
        {
            GameTime::UpdateGameTimers();
            caster->Update(25);
            _player->Unit::Update(25);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        EXPECT_EQ(NativeEncounterCastHook::ForgeProcs.size(), procs);
        EXPECT_LT(_player->GetHealth(), health);
        EXPECT_TRUE(_player->IsAlive());
        RecordProperty("native_forge_proc_original_spawn", 125895);
        RecordProperty("native_forge_proc_caster_level", unsigned(caster->GetLevel()));
        RecordProperty("native_forge_proc_supplied_target_level", unsigned(_player->GetLevel()));
        RecordProperty("native_forge_proc_successful_triggered_hits", successful());
        RecordProperty("native_forge_proc_isolated_trigger_health_loss", fireHealthLoss);
        RecordProperty("native_forge_proc_aura_removed_control", 1);
        RecordProperty("native_forge_proc_manual_npc_spell_casts", 0);
        RecordProperty("native_forge_proc_supplied_initial_aggro", 1);
        RecordProperty("native_forge_proc_automatic_pull_authority", 0);
        RecordProperty("native_forge_proc_native_enrage_observed", enraged ? 1 : 0);
        RecordProperty("native_forge_proc_supplied_caster_health", enraged ? 1 : 0);
        RecordProperty("native_forge_proc_supplied_target_shield_wall", shieldWall ? 1 : 0);
        RecordProperty("native_forge_proc_observed_taken_stage", stage->Bonus.Taken[1]);
        RecordProperty("native_forge_current_sunder_initial_ms", combatEvents->Sunder.RemainingMs);
        RecordProperty("native_forge_current_sunder_repeat_ms", combatEvents->Sunder.RepeatMinimumMs);
        RecordProperty("native_forge_current_sunder_opportunities_30s", *sunderOpportunities);
        RecordProperty("native_forge_current_enrage_hp_max_percent", combatEvents->Enrage.MaximumHealthPercent);
        RecordProperty("native_forge_current_enrage_linked_talk_event", combatEvents->EnrageTalkEvent);
        RecordProperty("native_forge_combat_event_input_planner_permission", 0);
        RecordProperty("native_forge_proc_current_rule_flags", procSource->ProcFlags);
        RecordProperty("native_forge_proc_current_rule_types", procSource->SpellTypeMask);
        RecordProperty("native_forge_proc_current_rule_phases", procSource->SpellPhaseMask);
        RecordProperty("native_forge_proc_current_rule_hits", procSource->HitMask);
        RecordProperty("native_forge_proc_current_rule_attributes", procSource->AttributesMask);
        RecordProperty("native_forge_proc_current_rule_chance", procSource->Chance);
        RecordProperty("native_forge_proc_current_rule_cooldown_ms", procSource->ConfiguredCooldownMs);
        // Explicit post-fight negative source inputs, after ordinary no-aura damage was verified.
        ASSERT_TRUE(_player->AddAura(43929, caster));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 43929));
        caster->RemoveAurasDueToSpell(43929);
        auto* finite = caster->AddAura(43929, caster);
        ASSERT_TRUE(finite);
        finite->SetMaxDuration(1000);
        finite->SetDuration(1000);
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcSimpleProcAuraInput(*caster, 43929));
        caster->RemoveAurasDueToSpell(43929);
        // Explicit post-fight source controls, separate from the actual SmartAI Enrage proof above.
        ASSERT_TRUE(caster->AddAura(43929, caster));
        ASSERT_TRUE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        ASSERT_TRUE(caster->AddAura(871, caster));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        caster->RemoveAurasDueToSpell(871);
        auto hadOwnEnrage = caster->HasAura(8599, caster->GetGUID());
        caster->RemoveAurasDueToSpell(8599);
        ASSERT_TRUE(_player->AddAura(8599, caster));
        EXPECT_FALSE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        caster->RemoveAurasDueToSpell(8599);
        auto cacheHealth = caster->GetHealth();
        auto cacheMana = caster->GetPower(POWER_MANA);
        auto cacheTimer = caster->getAttackTimer(BASE_ATTACK);
        auto cachedWeapon = PlayerbotPve::ObservePveNpcMainhandWeaponObservation(*caster);
        ASSERT_TRUE(cachedWeapon);
        if (!enraged)
        {
            EXPECT_NE(cachedWeapon->Stored, cachedWeapon->Calculated.Current);
            EXPECT_FALSE(PlayerbotPve::ObservePveNpcMainhandWeaponInput(*caster));
        }
        RecordProperty("native_forge_weapon_cache_matches_recalculated",
                       cachedWeapon->Stored == cachedWeapon->Calculated.Current ? 1 : 0);
        EXPECT_FLOAT_EQ(cachedWeapon->Stored[0], caster->GetFloatValue(UNIT_FIELD_MINDAMAGE));
        EXPECT_FLOAT_EQ(cachedWeapon->Stored[1], caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE));
        std::array<float, 2> recalculated{};
        caster->CalculateMinMaxDamage(BASE_ATTACK, false, true, recalculated[0], recalculated[1], 0);
        EXPECT_EQ(cachedWeapon->Calculated.Current, recalculated);
        EXPECT_EQ(caster->GetHealth(), cacheHealth);
        EXPECT_EQ(caster->GetPower(POWER_MANA), cacheMana);
        EXPECT_EQ(caster->getAttackTimer(BASE_ATTACK), cacheTimer);
        RecordProperty("native_forge_weapon_cache_distinct_current_inputs_observed", 1);
        // Explicit stored-field fixture proves ordinary native swings use the cache, not recalculation.
        caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, 127.75f);
        caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, 127.75f);
        auto constantCache = PlayerbotPve::ObservePveNpcMainhandWeaponObservation(*caster);
        ASSERT_TRUE(constantCache);
        EXPECT_FLOAT_EQ(constantCache->Stored[0], 127.75f);
        EXPECT_EQ(constantCache->Calculated.Current, recalculated);
        EXPECT_EQ(caster->CalculateDamage(BASE_ATTACK, false, true, 0), 127u);
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcMainhandWeaponInput(*caster));
        caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, cachedWeapon->Stored[0]);
        caster->SetFloatValue(UNIT_FIELD_MAXDAMAGE, cachedWeapon->Stored[1]);
        RecordProperty("native_forge_weapon_cache_explicit_constant_roll_reference", 1);
        RecordProperty("native_forge_weapon_cache_observer_mutates_npc", 0);
        auto afterForeignPotential =
            PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(afterForeignPotential);
        EXPECT_FALSE(afterForeignPotential->EnrageActive);
        EXPECT_EQ(afterForeignPotential->StoredWeapon, cachedWeapon->Stored);
        EXPECT_EQ(afterForeignPotential->CurrentWeapon.Current, cachedWeapon->Calculated.Current);
        EXPECT_GE(afterForeignPotential->MaximumWeaponDamage, cachedWeapon->Stored[1]);
        EXPECT_GE(afterForeignPotential->MaximumWeaponDamage, afterForeignPotential->EnragedWeapon[1]);
        // Explicit post-fight native aura reference, not a second automatic SmartAI cast.
        ASSERT_TRUE(caster->AddAura(8599, caster));
        EXPECT_FLOAT_EQ(caster->GetFloatValue(UNIT_FIELD_MINDAMAGE), afterForeignPotential->EnragedWeapon[0]);
        EXPECT_FLOAT_EQ(caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE), afterForeignPotential->EnragedWeapon[1]);
        auto actualAfterForeignInterval = PlayerbotPve::ObserveSupportAttackInterval(*caster, BASE_ATTACK);
        ASSERT_TRUE(actualAfterForeignInterval);
        EXPECT_EQ(actualAfterForeignInterval->ResetIntervalMs, afterForeignPotential->EnragedResetIntervalMs);
        auto activeAfterForeign = PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(activeAfterForeign);
        EXPECT_TRUE(activeAfterForeign->EnrageActive);
        EXPECT_EQ(activeAfterForeign->StoredWeapon[1], caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE));
        EXPECT_GE(activeAfterForeign->MaximumWeaponDamage, caster->GetFloatValue(UNIT_FIELD_MAXDAMAGE));
        RecordProperty("native_forge_enrage_cache_state_base_ms", cachedWeapon->Calculated.Interval.BaseIntervalMs);
        RecordProperty("native_forge_enrage_cache_state_reset_prediction_ms",
                       afterForeignPotential->EnragedResetIntervalMs);
        RecordProperty("native_forge_enrage_cache_state_native_reapply_reference", 1);
        RecordProperty("native_forge_enrage_cache_state_npc_stat_mutations_by_product", 0);
        auto* expiringEnrage = caster->GetAura(8599, caster->GetGUID());
        ASSERT_TRUE(expiringEnrage);
        expiringEnrage->SetDuration(1);  // Explicit shortened fixture duration; native Unit update performs expiry.
        GameTime::UpdateGameTimers();
        caster->Unit::Update(25);
        ASSERT_FALSE(caster->HasAura(8599));
        auto expiredWeapon = PlayerbotPve::ObservePveNpcMainhandWeaponObservation(*caster);
        auto expiredPotential = PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask());
        ASSERT_TRUE(expiredWeapon);
        ASSERT_TRUE(expiredPotential);
        EXPECT_FALSE(expiredPotential->EnrageActive);
        EXPECT_EQ(expiredPotential->StoredWeapon, expiredWeapon->Stored);
        EXPECT_EQ(expiredPotential->CurrentWeapon.Current, expiredWeapon->Calculated.Current);
        EXPECT_GE(expiredPotential->MaximumWeaponDamage, expiredWeapon->Stored[1]);
        RecordProperty("native_forge_enrage_cache_native_unit_expiry_observed", 1);
        RecordProperty("native_forge_enrage_cache_expiry_duration_supplied_ms", 1);
        RecordProperty("native_forge_enrage_cache_expired_base_ms", expiredWeapon->Calculated.Interval.BaseIntervalMs);
        // Restore only the explicitly supplied post-fight fixture for the remaining old controls.
        caster->SetAttackTime(BASE_ATTACK, initialWeapon->Interval.BaseIntervalMs);
        caster->UpdateDamagePhysical(BASE_ATTACK);
        if (hadOwnEnrage)
            ASSERT_TRUE(caster->AddAura(8599, caster));
        ASSERT_TRUE(PlayerbotPve::ObservePveUkMetalworkerEnragePotential(*caster, caster->GetPhaseMask()));
        RecordProperty("native_forge_enrage_post_fight_fixture_restored_with_native_api", 1);
        caster->RemoveAurasDueToSpell(43929);
        // Explicit post-fight invalid numeric and stale-field controls; restore every supplied field.
        auto savedMultiplier = caster->GetPctModifierValue(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_PCT);
        caster->SetStatPctModifier(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_PCT, std::numeric_limits<float>::quiet_NaN());
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcMainhandWeaponInput(*caster));
        caster->SetStatPctModifier(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_PCT, savedMultiplier);
        auto savedMinimum = caster->GetFloatValue(UNIT_FIELD_MINDAMAGE);
        caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, savedMinimum + 1.0f);
        EXPECT_FALSE(PlayerbotPve::ObservePveNpcMainhandWeaponInput(*caster));
        caster->SetFloatValue(UNIT_FIELD_MINDAMAGE, savedMinimum);
        ASSERT_TRUE(observeWeapon());
        RecordProperty("native_forge_weapon_read_only_references", 1);
        RecordProperty("native_forge_weapon_numeric_stale_negative_controls", 2);
        RecordProperty("native_forge_weapon_future_projection_granted", 0);
        RecordProperty("native_forge_enrage_potential_source_negative_controls", 5);
        RecordProperty("native_forge_enrage_potential_full_workload_granted", 0);
        RecordProperty("native_forge_enrage_potential_pull_permission", 0);
        RecordProperty("native_forge_proc_current_source_negative_controls", 5);
        RecordProperty("native_forge_proc_future_opportunity_granted", 0);
        caster->AttackStop();
        caster->GetCombatManager().EndAllCombat();
        _player->GetCombatManager().EndAllCombat();
    }

    void CheckUkNativeMeleeDoneTargets(std::uint8_t difficulty, bool isolateHits = false, bool sittingCritical = false,
                                       std::uint32_t armorControl = 0, bool initialParty = false)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original smart_scripts guard rows in the private fixture";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 984574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto* guard = scene.Find(126047);
        ASSERT_TRUE(guard && guard->IsAlive());
        for (std::size_t index = 0; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(984600 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                 index == 0   ? CLASS_WARRIOR
                                 : index == 1 ? CLASS_PRIEST
                                              : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetObjectScale(1.0f);
            player->SetMaxHealth(10000);
            player->SetFullHealth();
            player->setPowerType(index == 0 ? POWER_RAGE : POWER_MANA);
            player->SetMaxPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->Relocate(guard->GetPositionX() + 1.0f + index, guard->GetPositionY(), guard->GetPositionZ());
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 984700 + difficulty);
        _supportGroup->SetDungeonDifficulty(static_cast<Difficulty>(difficulty));
        for (std::size_t index = 0; index < _supportPlayers.size(); ++index)
        {
            auto* player = _supportPlayers[index];
            player->SetGroup(_supportGroup.get(), 0);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            ai->ClearStrategies(BOT_STATE_COMBAT);
            ai->ChangeStrategy(index == 0     ? "+tank assist"
                               : index == 1   ? "+disc"
                               : initialParty ? "+frost"
                                              : "+arcane",
                               BOT_STATE_COMBAT);
            SupportExecutionPolicy::Refresh(*ai);
        }
        unsigned relocationControls = 0;
        for (auto* player : _supportPlayers)
        {
            ASSERT_TRUE(IsPveInstancePartyParticipant(player));
            auto* map = player->FindMap();
            auto* group = player->GetGroup();
            auto position = player->GetPosition();
            auto health = player->GetHealth();
            sRandomPlayerbotMgr.RandomTeleportForLevel(player);
            sRandomPlayerbotMgr.RandomTeleportGrindForLevel(player);
            sRandomPlayerbotMgr.RandomTeleportForRpg(player);
            relocationControls += 3;
            EXPECT_EQ(player->FindMap(), map);
            EXPECT_EQ(player->GetGroup(), group);
            EXPECT_EQ(player->GetHealth(), health);
            EXPECT_FALSE(player->IsBeingTeleported());
            EXPECT_FLOAT_EQ(player->GetPositionX(), position.GetPositionX());
            EXPECT_FLOAT_EQ(player->GetPositionY(), position.GetPositionY());
            EXPECT_FLOAT_EQ(player->GetPositionZ(), position.GetPositionZ());
        }
        RecordProperty("native_instance_random_teleport_entry_controls", relocationControls);
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(42842));
        for (std::size_t index = 2; index < _supportPlayers.size(); ++index)
        {
            auto* player = _supportPlayers[index];
            if (!player->HasActiveSpell(42842))
                ASSERT_TRUE(player->addSpell(42842, SPEC_MASK_ALL, true));
            ASSERT_TRUE(player->HasActiveSpell(42842));
            player->ApplySpellPowerBonus(1111, true);  // Supplied current build, never future buff/gear credit.
        }
        // Supplied learned original heal and base mana qualify this current estimate, not healer AI throughput.
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(48063));
        ASSERT_TRUE(_supportPlayers[1]->addSpell(48063, SPEC_MASK_ALL, true));
        _supportPlayers[1]->SetCreateMana(5000);
        _supportPlayers[1]->ApplySpellPowerBonus(1111, true);
        // Supplied original aura is a Taken-stage precondition; this does not prove a bot cast or shield eligibility.
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(871));
        _supportPlayers[0]->SetArmor(20000);  // Supplied current tank armor, not future gear credit.
        auto* shieldWall = _supportPlayers[0]->AddAura(871, _supportPlayers[0]);
        ASSERT_TRUE(shieldWall);
        PveControlFence owner;
        owner.Realm = 42;
        owner.Run.Bytes.back() = static_cast<std::uint8_t>(91 + difficulty);
        owner.Boot.Bytes.back() = 99;
        owner.ParticipantRevision = owner.AuthorityEpoch = 1;
        struct Release
        {
            PveControlFence Owner;
            ~Release()
            {
                PveRunMapStore::Instance().Remove(Owner);
                SharedPveActorClaims()->Release(Owner);
                PveReadinessStore::Instance().Clear();
            }
        } release{owner};
        PveStagedRunFrame frame;
        frame.Control = owner;
        frame.DatabaseRevision = 45;  // Supplied committed boundary, not a native autonomous formation claim.
        frame.Group = _supportGroup->GetGUID().GetRawValue();
        frame.ProfileId = 574;
        frame.ProfileVersion = 1;
        frame.Instance = _map->GetInstanceId();
        frame.Difficulty = difficulty;
        frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
        std::vector<std::uint64_t> guids;
        std::vector<PveClaimedControl> controls;
        for (std::size_t index = 0; index < _supportAis.size(); ++index)
        {
            auto& ai = *_supportAis[index];
            auto* player = ai.GetBot();
            auto actor = CapturePveActor(player, &ai);
            auto& state = ai.GetSupportState();
            guids.push_back(actor.Guid);
            controls.push_back(
                {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
            PveReadinessQuery query{574, 1, {index == 1 ? 2060u : 116u}, {}};
            PveReadinessTicket ticket{actor, query, 1, 1, MonotonicNow()};
            auto snapshot = CapturePveReadiness(*player, &ai, ticket);
            frame.Members.push_back({index == 0   ? Role::Tank
                                     : index == 1 ? Role::Healer
                                                  : Role::Damage,
                                     std::move(snapshot)});
        }
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, guids, controls));
        frame.PublishedAt = MonotonicNow();
        frame.LeaseDeadline = frame.PublishedAt + 35000;
        auto& store = PveRunMapStore::Instance();
        ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
        auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
        ASSERT_TRUE(current);
        auto observed = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
        ASSERT_TRUE(observed && observed->NpcMeleeDoneTargets);
        ASSERT_EQ(observed->NpcMeleeDoneTargets->size(), 2u);
        EXPECT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(*observed, *current, MonotonicNow()));
        ASSERT_TRUE(observed->NpcDirectSpellTargets);
        ASSERT_EQ(observed->NpcDirectSpellTargets->size(), 2u);
        EXPECT_TRUE(IsPveNpcDirectSpellTargetsReportCurrent(*observed, *current, MonotonicNow()));
        unsigned physicalMapReferences = 0;
        auto checkPhysical = [&](std::uint64_t casterGuid, PveActorIdentity const& target,
                                 PveNpcWeaponPercentStage taken, PveNpcPhysicalTargetStages const& physical,
                                 SpellInfo const* info)
        {
            auto* caster = _map->GetCreature(ObjectGuid(casterGuid));
            auto found = std::find_if(_supportPlayers.begin(), _supportPlayers.end(),
                                      [&](auto* player) { return player->GetGUID().GetRawValue() == target.Guid; });
            ASSERT_TRUE(caster && found != _supportPlayers.end());
            auto* recipient = *found;
            ASSERT_TRUE(physical.Armor && physical.Critical);
            EXPECT_EQ(physical.RecipientArmor, 20000u);
            EXPECT_EQ(physical.RecipientArmor, recipient->GetArmor());
            EXPECT_EQ(physical.Armor, ObservePveNpcArmorDamageStage(*caster, *recipient, taken, info));
            EXPECT_EQ(physical.Critical,
                      ObservePveNpcPhysicalCriticalStage(*caster, *recipient,
                                                         {physical.Armor->Minimum, physical.Armor->Maximum}, info));
            EXPECT_TRUE(physical.Armor->IsConsistent());
            EXPECT_TRUE(physical.Critical->IsConsistent());
            ASSERT_TRUE(physical.CriticalChance && physical.CriticalChance->IsConsistent());
            float raw =
                info ? recipient->SpellTakenCritChance(
                           caster, info, info->GetSchoolMask(),
                           caster->SpellDoneCritChance(recipient, info, info->GetSchoolMask(), BASE_ATTACK, false),
                           BASE_ATTACK, false)
                     : caster->GetUnitCriticalChance(BASE_ATTACK, recipient);
            EXPECT_FLOAT_EQ(physical.CriticalChance->NativeRawPercent, raw);
            EXPECT_FLOAT_EQ(physical.CriticalChance->UpperPercent, std::clamp(raw, 0.0f, 100.0f));
            EXPECT_EQ(physical.Critical->Path,
                      info ? PveNpcPhysicalCriticalPath::MeleeSpell : PveNpcPhysicalCriticalPath::BasicMelee);
            for (std::uint64_t reference = 0; reference < 16; ++reference)
            {
                auto amount =
                    taken.Minimum + static_cast<std::uint32_t>((taken.Maximum - taken.Minimum) * reference / 15);
                auto native = physical.Armor->ArmorApplied
                                  ? Unit::CalcArmorReducedDamage(caster, recipient, amount, info, 0, BASE_ATTACK)
                                  : amount;
                EXPECT_GE(native, physical.Armor->Minimum);
                EXPECT_LE(native, physical.Armor->Maximum);
                ++physicalMapReferences;
            }
        };
        for (auto const& fact : *observed->NpcMeleeDoneTargets)
        {
            ASSERT_TRUE(fact.Taken);
            checkPhysical(fact.CasterGuid, fact.Recipient, {fact.Taken->Minimum, fact.Taken->Maximum}, fact.Physical,
                          sSpellMgr->GetSpellInfo(fact.Spell));
        }
        unsigned directMapReferences = 0;
        for (auto const& fact : *observed->NpcDirectSpellTargets)
        {
            EXPECT_EQ(fact.Spell, difficulty ? 59606u : 42780u);
            EXPECT_EQ(fact.Effect, 0u);
            ASSERT_TRUE(fact.Stage);
            checkPhysical(fact.CasterGuid, fact.Recipient, {fact.Stage->Taken[0], fact.Stage->Taken[1]}, fact.Physical,
                          sSpellMgr->GetSpellInfo(fact.Spell));
            auto* caster = _map->GetCreature(ObjectGuid(fact.CasterGuid));
            auto target = std::find_if(_supportPlayers.begin(), _supportPlayers.end(), [&](auto* player)
                                       { return player->GetGUID().GetRawValue() == fact.Recipient.Guid; });
            ASSERT_TRUE(caster && target != _supportPlayers.end());
            auto* recipient = *target;
            auto const* info = sSpellMgr->GetSpellInfo(fact.Spell);
            ASSERT_TRUE(info);
            for (std::uint32_t reference = 0; reference < 16; ++reference)
            {
                auto amount = static_cast<std::uint32_t>(fact.Base.Minimum) +
                              static_cast<std::uint32_t>(fact.Base.Maximum - fact.Base.Minimum) * reference / 15;
                auto done = caster->SpellDamageBonusDone(recipient, info, amount, SPELL_DIRECT_DAMAGE, fact.Effect);
                auto taken = recipient->SpellDamageBonusTaken(caster, info, done, SPELL_DIRECT_DAMAGE);
                EXPECT_GE(done, fact.Stage->Done[0]);
                EXPECT_LE(done, fact.Stage->Done[1]);
                EXPECT_GE(taken, fact.Stage->Taken[0]);
                EXPECT_LE(taken, fact.Stage->Taken[1]);
                ++directMapReferences;
            }
        }
        EXPECT_EQ(directMapReferences, 32u);
        ASSERT_TRUE(observed->NpcBasicMeleeTargets);
        ASSERT_EQ(observed->NpcBasicMeleeTargets->size(), 2u);
        EXPECT_TRUE(IsPveNpcBasicMeleeTargetsReportCurrent(*observed, *current, MonotonicNow()));
        ASSERT_TRUE(observed->OpeningDamageForecast);
        EXPECT_TRUE(IsPveUkOpeningDamageForecastCurrent(*observed, *current, MonotonicNow()));
        auto const& forecast = *observed->OpeningDamageForecast;
        if (initialParty)
        {
            ASSERT_TRUE(observed->MageDamagePercentTargets);
            ASSERT_EQ(observed->MageDamagePercentTargets->size(), 6u);
            for (auto const& fact : *observed->MageDamagePercentTargets)
            {
                EXPECT_TRUE(fact.CastInput);
                EXPECT_EQ(fact.InitialFrostboltTarget, Readiness::Ready);
            }
            for (std::size_t index = 2; index < _supportPlayers.size(); ++index)
                for (auto const& fact : *observed->MageDamagePercentTargets)
                    if (fact.Caster.Guid == _supportPlayers[index]->GetGUID().GetRawValue())
                    {
                        auto* target = _map->GetCreature(ObjectGuid(fact.RecipientGuid));
                        auto const* info = sSpellMgr->GetSpellInfo(fact.LearnedSpell);
                        ASSERT_TRUE(target && info);
                        auto maximum = ObserveSupportSpellMaximumRange(*_supportPlayers[index], *target, *info);
                        ASSERT_TRUE(maximum);
                        EXPECT_FLOAT_EQ(*maximum, _supportPlayers[index]->GetSpellMaxRangeForTarget(target, info));
                    }
            auto const* nativeHeal = sSpellMgr->GetSpellInfo(48063);
            ASSERT_TRUE(nativeHeal);
            auto healRange = ObserveSupportSpellMaximumRange(*_supportPlayers[1], *_supportPlayers[0], *nativeHeal);
            ASSERT_TRUE(healRange);
            EXPECT_FLOAT_EQ(*healRange, _supportPlayers[1]->GetSpellMaxRangeForTarget(_supportPlayers[0], nativeHeal));
            RecordProperty("native_uk_opening_original_spell_range_references", 7);
            ASSERT_TRUE(observed->PartyAuraLifetimeMs);
            ASSERT_TRUE(observed->OpeningPartyEstimate);
            EXPECT_GT(observed->OpeningPartyEstimate->HorizonMs, 0u);
            EXPECT_EQ(observed->OpeningPartyEstimate->Damage.size(), 3u);
            EXPECT_TRUE(IsPveUkOpeningPartyEstimateCurrent(*observed, *current, MonotonicNow()));
            // The supplied short Shield Wall must not be silently credited beyond its lifetime.
            if (*observed->PartyAuraLifetimeMs <
                observed->OpeningPartyEstimate->HorizonMs + observed->OpeningPartyEstimate->ApproachAllowanceMs)
                EXPECT_EQ(observed->OpeningPartyEstimate->State, Readiness::Unknown);
            RecordProperty("native_uk_initial_party_estimate_current_sources", 3);
            RecordProperty("native_uk_initial_party_estimate_horizon_ms", observed->OpeningPartyEstimate->HorizonMs);
            RecordProperty("native_uk_initial_party_estimate_actual_opening", 0);
        }

        EXPECT_EQ(forecast.HorizonMs, 5000u);
        EXPECT_EQ(forecast.RecipientArmor, 20000u);
        ASSERT_EQ(forecast.Sources.size(), 2u);
        std::uint64_t conditionalWork = 0;
        for (auto const& row : forecast.Sources)
        {
            auto* caster = _map->GetCreature(ObjectGuid(row.CasterGuid));
            ASSERT_TRUE(caster && caster->GetCreatureTemplate());
            auto interval = ObserveSupportAttackInterval(*caster, 0);
            ASSERT_TRUE(interval);
            auto expected = interval->ResetIntervalMs;
            if (!caster->GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN))
                expected = std::min(expected, static_cast<std::uint32_t>(caster->GetAttackTime(BASE_ATTACK) * 0.20f));
            ASSERT_GT(expected, 0u);
            EXPECT_EQ(row.MinimumMainhandIntervalMs, expected);
            EXPECT_EQ(row.MainhandSlots, 1u + 5000u / expected);
            conditionalWork += row.ConditionalStageDamage;
        }
        EXPECT_EQ(forecast.ConditionalStageDamage, conditionalWork);
        ASSERT_TRUE(forecast.NominalCriticalWeightedStageWork);
        EXPECT_GT(*forecast.NominalCriticalWeightedStageWork, 0.0);
        EXPECT_LT(*forecast.NominalCriticalWeightedStageWork, forecast.ConditionalStageDamage);
        RecordProperty("native_npc_critical_chance_original_map_facts", 6);
        RecordProperty("native_npc_critical_weighted_nominal_stage_work",
                       std::to_string(*forecast.NominalCriticalWeightedStageWork));
        RecordProperty("native_npc_critical_weighted_full_capacity_granted", 0);
        RecordProperty("native_uk_opening_damage_forecast_sources", 2);
        RecordProperty("native_uk_opening_damage_forecast_window_ms", 5000);
        RecordProperty("native_uk_opening_damage_forecast_stage_work", std::to_string(conditionalWork));
        RecordProperty("native_uk_opening_damage_forecast_capacity_granted", 0);
        ASSERT_TRUE(observed->HealingTargets && !observed->HealingTargets->empty());
        auto const& heal = observed->HealingTargets->front();
        ASSERT_TRUE(heal.CastInput && heal.CastInput->SingleCastMana && heal.CastInput->CastOccupancyMs);
        auto const* healInfo = sSpellMgr->GetSpellInfo(heal.Source.LearnedSpell);
        ASSERT_TRUE(healInfo);
        EXPECT_EQ(heal.Source.LearnedSpell, 48063u);
        EXPECT_EQ(heal.CastInput->Mana, _supportPlayers[1]->GetPower(POWER_MANA));
        EXPECT_EQ(heal.CastInput->MaximumMana, _supportPlayers[1]->GetMaxPower(POWER_MANA));
        EXPECT_EQ(*heal.CastInput->SingleCastMana,
                  static_cast<std::uint32_t>(healInfo->CalcPowerCost(_supportPlayers[1], healInfo->GetSchoolMask())));
        EXPECT_EQ(*heal.CastInput->CastOccupancyMs, healInfo->CalcCastTime(_supportPlayers[1]));
        EXPECT_EQ(heal.CastInput->Availability, Readiness::Ready);
        ASSERT_TRUE(observed->OpeningSupportForecast);
        EXPECT_TRUE(IsPveUkOpeningSupportForecastCurrent(*observed, *current, MonotonicNow()));
        auto const& support = *observed->OpeningSupportForecast;
        ASSERT_EQ(support.Alternatives.size(), 1u);
        auto const& plannedHeal = support.Alternatives.front();
        EXPECT_EQ(plannedHeal.TimedCasts, 1u);
        EXPECT_EQ(plannedHeal.AffordableCasts, 1u);
        EXPECT_EQ(plannedHeal.PotentialHealingMinimum, heal.IfTakenUnchanged->AfterAbsorb.Minimum);
        EXPECT_EQ(plannedHeal.PotentialHealingMaximum, heal.IfTakenUnchanged->AfterAbsorb.Maximum);
        EXPECT_EQ(heal.IfTakenUnchanged->HealthGainIfUnchanged.Maximum, 0u);
        EXPECT_GT(plannedHeal.PotentialHealingMinimum, 0u);
        ASSERT_TRUE(plannedHeal.NominalHealthMarginBeforeFirstHeal && plannedHeal.NominalHealthMarginAtEnd);
        RecordProperty("native_uk_opening_support_current_original_heal", heal.Source.LearnedSpell);
        RecordProperty("native_uk_opening_support_affordable_casts", plannedHeal.AffordableCasts);
        RecordProperty("native_uk_opening_support_potential_minimum",
                       std::to_string(plannedHeal.PotentialHealingMinimum));
        RecordProperty("native_uk_opening_support_full_capacity_granted", 0);

        auto* healCaster = _supportPlayers[1];
        auto healMana = healCaster->GetPower(POWER_MANA);
        ASSERT_EQ(healCaster->CastSpell(healCaster, 48063, TRIGGERED_NONE), SPELL_CAST_OK);
        auto* occupiedHeal = healCaster->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(occupiedHeal);
        auto remainingHeal = occupiedHeal->GetCastTimeRemaining();
        ASSERT_GT(remainingHeal, 2500);
        auto pendingMana = occupiedHeal->GetPowerCost();
        ASSERT_GT(pendingMana, 0);
        auto busy = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
        ASSERT_TRUE(busy && busy->OpeningSupportForecast);
        auto const& delayed = busy->OpeningSupportForecast->Alternatives.front();
        EXPECT_GE(delayed.StartDelayMs, static_cast<std::uint32_t>(remainingHeal));
        EXPECT_GT(delayed.FirstHealAtMs, 5000u);
        EXPECT_EQ(delayed.TimedCasts, 0u);
        EXPECT_EQ(delayed.PendingMana, static_cast<std::uint32_t>(pendingMana));
        EXPECT_EQ(delayed.AffordableCasts, 0u);
        EXPECT_EQ(delayed.PotentialHealingMinimum, 0u);
        for (unsigned sample = 0; sample < 100; ++sample)
        {
            EXPECT_EQ(ObserveSupportCastStartDelay(*healCaster, *healInfo), static_cast<std::uint32_t>(remainingHeal));
            EXPECT_EQ(healCaster->GetCurrentSpell(CURRENT_GENERIC_SPELL), occupiedHeal);
            EXPECT_EQ(occupiedHeal->GetCastTimeRemaining(), remainingHeal);
            EXPECT_EQ(ObserveSupportPendingCastMana(*healCaster), static_cast<std::uint32_t>(pendingMana));
            EXPECT_EQ(healCaster->GetPower(POWER_MANA), healMana);
        }
        RecordProperty("native_uk_opening_support_actual_cast_start_delay", delayed.StartDelayMs);
        RecordProperty("native_uk_opening_support_delayed_casts", delayed.AffordableCasts);
        RecordProperty("native_uk_opening_support_actual_pending_mana", pendingMana);
        healCaster->InterruptNonMeleeSpells(false);
        healCaster->m_Events.KillAllEvents(true);

        unsigned basicReferences = 0;
        for (auto const& fact : *observed->NpcBasicMeleeTargets)
        {
            auto* caster = _map->GetCreature(ObjectGuid(fact.CasterGuid));
            auto target = std::find_if(_supportPlayers.begin(), _supportPlayers.end(), [&](auto* player)
                                       { return player->GetGUID().GetRawValue() == fact.Recipient.Guid; });
            ASSERT_TRUE(caster && target != _supportPlayers.end());
            auto* recipient = *target;
            auto stage = ObservePveNpcBasicMeleeDamageStage(*caster, *recipient);
            ASSERT_TRUE(stage && stage->IsConsistent() && fact.Stage);
            EXPECT_EQ(fact.Stage, stage);
            checkPhysical(fact.CasterGuid, fact.Recipient, {stage->Minimum, stage->Maximum}, fact.Physical, nullptr);
            for (std::uint64_t reference = 0; reference < 16; ++reference)
            {
                auto const& raw = stage->Input.Input;
                auto amount = raw.Minimum + static_cast<std::uint32_t>((raw.Maximum - raw.Minimum) * reference / 15);
                auto done = caster->MeleeDamageBonusDone(recipient, amount, BASE_ATTACK, nullptr);
                auto taken = recipient->MeleeDamageBonusTaken(caster, done, BASE_ATTACK, nullptr);
                EXPECT_GE(done, stage->Input.Minimum);
                EXPECT_LE(done, stage->Input.Maximum);
                EXPECT_GE(taken, stage->Minimum);
                EXPECT_LE(taken, stage->Maximum);
                ++basicReferences;
            }
        }
        EXPECT_EQ(basicReferences, 32u);
        EXPECT_EQ(physicalMapReferences, 96u);
        RecordProperty("native_npc_physical_original_map_reference_samples", physicalMapReferences);
        RecordProperty("native_npc_physical_original_map_facts", 6);
        RecordProperty("native_npc_physical_original_map_supplied_armor", 20000);
        RecordProperty("native_npc_physical_original_map_capacity_granted", 0);
        RecordProperty("native_npc_basic_melee_original_map_reference_samples", basicReferences);
        RecordProperty("native_npc_basic_melee_original_map_facts", 2);
        RecordProperty("native_npc_basic_melee_original_map_capacity_granted", 0);
        RecordProperty("native_npc_direct_spell_original_map_facts", 2);
        RecordProperty("native_npc_direct_spell_original_map_reference_samples", directMapReferences);
        RecordProperty("native_npc_direct_spell_original_map_capacity_granted", 0);

        ASSERT_TRUE(observed->MageDamagePercentTargets);
        ASSERT_EQ(observed->MageDamagePercentTargets->size(), 6u);
        EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(*observed, *current, MonotonicNow()));
        unsigned mageReferences = 0;
        unsigned mageDoneReferences = 0;
        unsigned mageTakenReferences = 0;
        for (auto const& fact : *observed->MageDamagePercentTargets)
        {
            auto caster = std::find_if(_supportPlayers.begin(), _supportPlayers.end(), [&](auto* player)
                                       { return player->GetGUID().GetRawValue() == fact.Caster.Guid; });
            auto* recipient = _map->GetCreature(ObjectGuid(fact.RecipientGuid));
            auto const* info = sSpellMgr->GetSpellInfo(fact.LearnedSpell);
            ASSERT_NE(caster, _supportPlayers.end());
            ASSERT_TRUE(recipient && info && fact.Percent);
            EXPECT_EQ(fact.RequestedSpell, 116u);
            EXPECT_EQ(fact.LearnedSpell, 42842u);
            EXPECT_EQ(info->GetFirstRankSpell()->Id, 116u);
            EXPECT_FLOAT_EQ(*fact.Percent, (*caster)->SpellPctDamageModsDone(recipient, info, SPELL_DIRECT_DAMAGE));
            ASSERT_TRUE(fact.NativePower);
            EXPECT_EQ(*fact.NativePower, 1111);
            EXPECT_EQ(*fact.NativePower, (*caster)->SpellBaseDamageBonusDone(info->GetSchoolMask()));
            // Original Frostbolt places its slow aura in effect0 and direct damage in effect1.
            ASSERT_TRUE(info->Effects[1].IsEffect(SPELL_EFFECT_SCHOOL_DAMAGE));
            ASSERT_TRUE(fact.Done[1]);
            EXPECT_TRUE(fact.Done[1]->IsConsistent());
            EXPECT_FALSE(fact.Done[0]);
            EXPECT_FALSE(fact.Done[2]);
            ASSERT_TRUE(fact.Taken[1]);
            EXPECT_TRUE(fact.Taken[1]->IsConsistent());
            EXPECT_EQ(fact.Taken[1]->Input, *fact.Done[1]);
            EXPECT_FALSE(fact.Taken[0]);
            EXPECT_FALSE(fact.Taken[2]);
            auto health = (*caster)->GetHealth();
            auto mana = (*caster)->GetPower(POWER_MANA);
            for (unsigned sample = 0; sample < 32; ++sample)
            {
                auto base = info->Effects[1].CalcValue(*caster);
                ASSERT_GE(base, 0);
                auto native = (*caster)->SpellDamageBonusDone(recipient, info, static_cast<std::uint32_t>(base),
                                                              SPELL_DIRECT_DAMAGE, 1);
                EXPECT_GE(native, fact.Done[1]->Minimum);
                EXPECT_LE(native, fact.Done[1]->Maximum);
                auto taken = recipient->SpellDamageBonusTaken(*caster, info, native, SPELL_DIRECT_DAMAGE);
                EXPECT_GE(taken, fact.Taken[1]->Minimum);
                EXPECT_LE(taken, fact.Taken[1]->Maximum);
                ++mageDoneReferences;
                ++mageTakenReferences;
            }
            EXPECT_EQ((*caster)->GetHealth(), health);
            EXPECT_EQ((*caster)->GetPower(POWER_MANA), mana);
            ++mageReferences;
        }
        RecordProperty("native_mage_percent_original_target_references", mageReferences);
        RecordProperty("native_mage_done_original_rank", 42842);
        RecordProperty("native_mage_done_original_power", 1111);
        RecordProperty("native_mage_done_original_target_references", mageDoneReferences);
        RecordProperty("native_mage_taken_original_target_references", mageTakenReferences);
        RecordProperty("native_mage_percent_original_production_capacity_granted", 0);
        std::uint32_t references = 0;
        for (auto const& fact : *observed->NpcMeleeDoneTargets)
        {
            EXPECT_EQ(fact.Recipient, current->Members[0].Actor.Ticket.Actor);
            ASSERT_TRUE(fact.Done);
            EXPECT_TRUE(fact.Done->IsConsistent());
            ASSERT_TRUE(fact.Taken);
            EXPECT_TRUE(fact.Taken->IsConsistent());
            EXPECT_EQ(fact.Taken->Input, *fact.Done);
            EXPECT_LT(fact.Taken->Multiplier, 1.0f);
            auto* caster = _map->GetCreature(ObjectGuid(fact.CasterGuid));
            auto const* info = sSpellMgr->GetSpellInfo(fact.Spell);
            ASSERT_TRUE(caster && info);
            for (unsigned sample = 0; sample < 64; ++sample)
            {
                auto native = static_cast<std::int32_t>(caster->CalculateDamage(BASE_ATTACK, false, true));
                native = static_cast<std::int32_t>(static_cast<float>(native) * 1.0f);
                float modifier = 100.0f;
                ApplyPct(modifier, info->Effects[0].CalcValue(caster));
                ApplyPct(native, modifier);
                ApplyPct(native, 100.0f);
                auto done = caster->MeleeDamageBonusDone(_supportPlayers[0], static_cast<std::uint32_t>(native),
                                                         BASE_ATTACK, info);
                EXPECT_GE(done, fact.Done->Minimum);
                EXPECT_LE(done, fact.Done->Maximum);
                auto taken = _supportPlayers[0]->MeleeDamageBonusTaken(caster, done, BASE_ATTACK, info);
                EXPECT_GE(taken, fact.Taken->Minimum);
                EXPECT_LE(taken, fact.Taken->Maximum);
                ++references;
            }
        }
        EXPECT_NE(observed->State, Readiness::Ready);
        ASSERT_TRUE(store.PublishReadiness(*observed, MonotonicNow()));
        auto retained = store.ReadReadiness(owner, MonotonicNow());
        ASSERT_TRUE(retained && retained->NpcMeleeDoneTargets);
        EXPECT_EQ(references, 128u);
        RecordProperty("native_npc_melee_done_original_target_facts", 2);
        RecordProperty("native_npc_melee_done_original_reference_samples", references);
        RecordProperty("native_npc_melee_done_original_production_capacity_granted", 0);
        RecordProperty("native_npc_melee_taken_original_target_facts", 2);
        RecordProperty("native_npc_melee_taken_original_reference_samples", references);
        RecordProperty("native_npc_melee_taken_original_production_capacity_granted", 0);

        if (initialParty)
        {
            auto issueState = [](PveRunMapReadiness const& report, PveReadinessReason reason)
            {
                auto const& issues = report.Members.front().Report.Issues;
                auto issue = std::find_if(issues.begin(), issues.end(),
                                          [&](auto const& value) { return value.Reason == reason; });
                return issue == issues.end() ? Readiness::Ready : issue->State;
            };
            EXPECT_EQ(issueState(*observed, PveReadinessReason::EncounterGate), Readiness::Ready);
            EXPECT_EQ(issueState(*observed, PveReadinessReason::CooldownSchedule), Readiness::Unknown);
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            GroupSupportMgr::Instance().UpdateMap(_map.get());
            auto scheduleObservation = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            ASSERT_TRUE(scheduleObservation);
            EXPECT_EQ(issueState(*scheduleObservation, PveReadinessReason::CooldownSchedule), Readiness::Ready);
            auto& casterState = _supportAis[1]->GetSupportState();
            auto ledger = casterState.Reservations();
            ASSERT_TRUE(ledger && ledger->Context().IsValid());
            ASSERT_EQ(ledger->Size(), 0u);
            // Supplied ledger conflict only; this does not assert an eligible PI talent/cast.
            SupportTask reserved;
            reserved.Token.Context = ledger->Context();
            reserved.Token.Actor = casterState.Identity();
            reserved.Token.Id = 999001;
            reserved.Token.Revision = 1;
            reserved.Token.ActorControlEpoch = casterState.ControlEpoch();
            reserved.Token.ActorSpatialEpoch = casterState.SpatialEpoch();
            reserved.Family = AbilityFamily::PowerInfusion;
            reserved.TargetGuid = _supportPlayers[2]->GetGUID().GetRawValue();
            reserved.Recipients = {reserved.TargetGuid};
            auto scheduledAt = MonotonicNow();
            reserved.CastWindow = reserved.EffectWindow = {scheduledAt, scheduledAt + 1000};
            reserved.Claims = {
                {{reserved.Token.Actor.Guid, ResourceKind::SpellCooldown, 10060, 0}, reserved.CastWindow}};
            ASSERT_TRUE(ledger->Reserve(reserved, scheduledAt).Allowed);
            scheduleObservation = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            ASSERT_TRUE(scheduleObservation);
            EXPECT_EQ(issueState(*scheduleObservation, PveReadinessReason::CooldownSchedule), Readiness::NotReady);
            ASSERT_TRUE(ledger->Find(reserved.Token));
            EXPECT_EQ(ledger->Find(reserved.Token)->State, TaskState::Reserved);
            EXPECT_EQ(ledger->CancelActor(reserved.Token.Actor, SupportReason::StaleContext), 1u);
            scheduleObservation = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            ASSERT_TRUE(scheduleObservation);
            EXPECT_EQ(issueState(*scheduleObservation, PveReadinessReason::CooldownSchedule), Readiness::Ready);
            GroupRosterStore::Instance().MarkDirty(current->Group);
            scheduleObservation = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            ASSERT_TRUE(scheduleObservation);
            EXPECT_EQ(issueState(*scheduleObservation, PveReadinessReason::CooldownSchedule), Readiness::Unknown);
            RecordProperty("native_uk_opening_encounter_gate_current", 1);
            RecordProperty("native_uk_opening_schedule_empty_reserved_cancelled_and_dirty_roster", 4);
            // The original creature_addon rows for both exact entry guards apply42770.
            // Earlier isolated actors omitted this passive and hid the real World qualification gap.
            auto const* secondWind = sSpellMgr->GetSpellInfo(42770);
            ASSERT_TRUE(secondWind);
            ASSERT_TRUE(secondWind->IsPassive());
            auto const* secondWindHeal = sSpellMgr->GetSpellInfo(42771);
            ASSERT_TRUE(secondWindHeal);
            RecordProperty("native_uk_second_wind_heal_critical_capability", secondWindHeal->IsCritCapable() ? 1 : 0);
            std::uint32_t nativeHealingReferences = 0;
            for (auto const& anchor : observed->OpeningPackSource->Anchors)
            {
                auto* original = _map->GetCreature(ObjectGuid(anchor.Guid));
                ASSERT_TRUE(original);
                ASSERT_TRUE(original->AddAura(secondWind->Id, original));
                ASSERT_TRUE(original->HasAura(secondWind->Id));
                auto recovery = ObservePveUkGuardSecondWindStage(*original);
                ASSERT_TRUE(recovery);
                EXPECT_TRUE(recovery->Present);
                EXPECT_TRUE(recovery->IsConsistent(original->GetMaxHealth()));
                EXPECT_EQ(recovery->MinimumPeriodMs, 1000u);
                auto& effectInfo = const_cast<SpellInfo*>(secondWindHeal)->Effects[0];
                auto targetA = effectInfo.TargetA;
                auto targetB = effectInfo.TargetB;
                effectInfo.TargetA = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
                EXPECT_FALSE(ObservePveUkGuardSecondWindStage(*original));
                effectInfo.TargetA = targetA;
                effectInfo.TargetB = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
                EXPECT_FALSE(ObservePveUkGuardSecondWindStage(*original));
                effectInfo.TargetB = targetB;
                EXPECT_EQ(ObservePveUkGuardSecondWindStage(*original), recovery);
                auto health = original->GetHealth();
                original->SetHealth(original->GetMaxHealth() / 2);
                auto before = original->GetHealth();
                auto tick = original->CountPctFromMaxHealth(1);
                original->CastSpell(original, secondWindHeal->Id, true);
                auto* active = original->GetAuraEffect(secondWindHeal->Id, EFFECT_0);
                ASSERT_TRUE(active);
                EXPECT_EQ(active->GetAmount(), 1);
                EXPECT_EQ(active->GetAmplitude(), 1000);
                RecordProperty("native_uk_second_wind_actual_tick_critical_chance",
                               std::to_string(active->GetCritChance()));
                EXPECT_TRUE(ObservePveUkGuardSecondWindStage(*original));
                active->SetCritChance(1.0f);
                EXPECT_FALSE(ObservePveUkGuardSecondWindStage(*original));
                active->SetCritChance(0.0f);
                active->SetAmount(2);
                EXPECT_FALSE(ObservePveUkGuardSecondWindStage(*original));
                active->SetAmount(1);
                EXPECT_TRUE(ObservePveUkGuardSecondWindStage(*original));
                // Update only the native Unit aura clock; ordinary out-of-combat creature regeneration
                // and NPC AI are outside this isolated original HoT reference.
                for (unsigned tickIndex = 0; tickIndex < 5; ++tickIndex)
                    original->Unit::Update(1000);
                EXPECT_EQ(original->GetHealth() - before, 5u * tick);
                EXPECT_GE(5u * recovery->MaximumHealPerTick, original->GetHealth() - before);
                original->RemoveAurasDueToSpell(secondWindHeal->Id);
                original->SetHealth(health);
                ASSERT_TRUE(original->AddAura(871, original));
                EXPECT_FALSE(ObservePveUkGuardSecondWindStage(*original));
                original->RemoveAurasDueToSpell(871);
                EXPECT_EQ(ObservePveUkGuardSecondWindStage(*original), recovery);
                ++nativeHealingReferences;
            }
            RecordProperty("native_uk_second_wind_supplied_original_hot_references", nativeHealingReferences);
            RecordProperty("native_uk_second_wind_unknown_crit_amount_and_foreign_aura", 6);
            RecordProperty("native_uk_second_wind_altered_implicit_targets_rejected", 4);
            auto withSecondWind = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            ASSERT_TRUE(withSecondWind && withSecondWind->MageDamagePercentTargets);
            ASSERT_EQ(withSecondWind->MageDamagePercentTargets->size(), 6u);
            for (auto const& fact : *withSecondWind->MageDamagePercentTargets)
                EXPECT_EQ(fact.InitialFrostboltTarget, Readiness::Ready);
            RecordProperty("native_uk_original_second_wind_target_qualification", 6);

            // Supplied spatial controls only: native 3D range and LOS remain mandatory.
            // Six yards of stairs must not independently invalidate an otherwise local cohort.
            auto* heightTank = _supportPlayers[0];
            auto position = heightTank->GetPosition();
            auto phase = heightTank->GetPhaseMask();
            heightTank->Relocate(position.GetPositionX(), position.GetPositionY(), position.GetPositionZ() + 6.0f);
            for (std::size_t index = 1; index < _supportPlayers.size(); ++index)
            {
                EXPECT_TRUE(heightTank->IsWithinDistInMap(_supportPlayers[index], 30.0f));
                EXPECT_TRUE(heightTank->IsWithinLOSInMap(_supportPlayers[index]));
            }
            auto verticalCohort = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            EXPECT_TRUE(verticalCohort);
            if (verticalCohort)
                EXPECT_EQ(verticalCohort->Cohesion, Readiness::Ready);
            heightTank->Relocate(position.GetPositionX(), position.GetPositionY(), position.GetPositionZ() + 100.0f);
            auto farCohort = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            EXPECT_TRUE(farCohort);
            if (farCohort)
                EXPECT_EQ(farCohort->Cohesion, Readiness::NotReady);
            heightTank->Relocate(position.GetPositionX(), position.GetPositionY(), position.GetPositionZ(),
                                 position.GetOrientation());
            heightTank->SetPhaseMask(phase == 1u ? 2u : 1u, false);
            auto foreignPhase = ObservePveRunMapReadiness(*_map, *current, MonotonicNow());
            // Refresh may reject the old captured spatial authority before returning a report.
            EXPECT_TRUE(!foreignPhase || foreignPhase->Cohesion == Readiness::NotReady);
            heightTank->SetPhaseMask(phase, false);
            RecordProperty("native_uk_cohesion_vertical_range_phase_controls", 3);
        }

        if (!isolateHits)
            return;
        // Isolate actual outcomes. Native next-swing dispatch replaces basic melee; no rotation/healing tick runs here.
        // Trigger flags bypass cost/cooldown admission; CAST_DIRECTLY is excluded for next-swing queue/dispatch.
        // These supplied requests do not prove normal timing/mana, sustained DPS or AI execution.
        auto* tank = _supportPlayers[0];
        if (sittingCritical)
            tank->SetMaxHealth(100000);
        tank->SetArmor(armorControl);
        guard->SetFacingToObject(tank);
        ASSERT_EQ(tank->GetArmor(), armorControl);
        ASSERT_EQ(tank->GetShieldBlockValue(), 0u);
        NativeEncounterCastHook::GuardCasts.clear();
        NativeEncounterCastHook::GuardHits.clear();
        NativeEncounterCastHook::GuardOutcomes.clear();
        std::uint32_t casts = 0;
        std::uint32_t meleeDispatches = 0;
        std::uint32_t strikeHits = 0;
        std::uint32_t slapHits = 0;
        std::uint32_t noncriticalStrikeReferences = 0;
        std::uint32_t criticalHits = 0;
        std::uint32_t criticalStrikeReferences = 0;
        std::uint64_t measuredHealthLoss = 0;
        std::uint32_t directSpellReferences = 0;
        std::uint32_t conditionalCriticalReferences = 0;
        std::uint32_t armorReferences = 0;
        for (auto id : {difficulty ? 59607u : 57846u, difficulty ? 59606u : 42780u})
        {
            auto const* info = sSpellMgr->GetSpellInfo(id);
            ASSERT_TRUE(info);
            ASSERT_EQ(info->Speed, 0.0f);
            bool nextSwing = info->HasAttribute(SPELL_ATTR0_ON_NEXT_SWING_NO_DAMAGE);
            if (sittingCritical)
                ASSERT_TRUE(info->IsCritCapable());
            for (unsigned sample = 0; sample < 32; ++sample)
            {
                tank->SetFullHealth();
                if (sittingCritical)
                    tank->SetStandState(UNIT_STAND_STATE_SIT);
                if (!sample && id == (difficulty ? 59606u : 42780u))
                {
                    auto direct = ObservePveNpcDirectSpellDamageStage(*guard, *tank, *info, 0);
                    ASSERT_TRUE(direct) << id << ':' << info->SpellFamilyName;
                    EXPECT_EQ(direct->Base.Minimum, difficulty ? 4750 : 950);
                    EXPECT_EQ(direct->Base.Maximum, difficulty ? 5250 : 1050);
                    for (std::uint32_t reference = 0; reference < 16; ++reference)
                    {
                        auto amount =
                            static_cast<std::uint32_t>(direct->Base.Minimum) +
                            static_cast<std::uint32_t>(direct->Base.Maximum - direct->Base.Minimum) * reference / 15;
                        auto done = guard->SpellDamageBonusDone(tank, info, amount, SPELL_DIRECT_DAMAGE, 0);
                        auto taken = tank->SpellDamageBonusTaken(guard, info, done, SPELL_DIRECT_DAMAGE);
                        EXPECT_GE(done, direct->Done[0]);
                        EXPECT_LE(done, direct->Done[1]);
                        EXPECT_GE(taken, direct->Taken[0]);
                        EXPECT_LE(taken, direct->Taken[1]);
                        ++directSpellReferences;
                    }
                }
                std::optional<PveNpcMeleeTakenStage> criticalTaken;
                if (sittingCritical && id == (difficulty ? 59607u : 57846u))
                {
                    auto raw = ObservePveNpcSpellInput(*guard, *info);
                    ASSERT_TRUE(raw && raw->WeaponPercentStage);
                    auto done = ObservePveNpcMeleeDoneStage(*guard, *tank, *info, *raw->WeaponPercentStage);
                    ASSERT_TRUE(done);
                    criticalTaken = ObservePveNpcMeleeTakenStage(*guard, *tank, *info, *done);
                    ASSERT_TRUE(criticalTaken);
                }
                PveNpcWeaponPercentStage beforeArmor;
                if (nextSwing)
                {
                    auto raw = ObservePveNpcSpellInput(*guard, *info);
                    ASSERT_TRUE(raw && raw->WeaponPercentStage);
                    auto done = ObservePveNpcMeleeDoneStage(*guard, *tank, *info, *raw->WeaponPercentStage);
                    ASSERT_TRUE(done);
                    auto taken = ObservePveNpcMeleeTakenStage(*guard, *tank, *info, *done);
                    ASSERT_TRUE(taken);
                    beforeArmor = {taken->Minimum, taken->Maximum};
                }
                else
                {
                    auto stage = ObservePveNpcDirectSpellDamageStage(*guard, *tank, *info, 0);
                    ASSERT_TRUE(stage);
                    beforeArmor = {stage->Taken[0], stage->Taken[1]};
                }
                auto armored = ObservePveNpcArmorDamageStage(*guard, *tank, beforeArmor, info);
                ASSERT_TRUE(armored && armored->IsConsistent());
                EXPECT_EQ(armored->Armor, armorControl);
                for (std::uint64_t reference = 0; reference < 16; ++reference)
                {
                    auto amount =
                        beforeArmor.Minimum +
                        static_cast<std::uint32_t>((beforeArmor.Maximum - beforeArmor.Minimum) * reference / 15);
                    auto native = armored->ArmorApplied
                                      ? Unit::CalcArmorReducedDamage(guard, tank, amount, info, 0, BASE_ATTACK)
                                      : amount;
                    EXPECT_GE(native, armored->Minimum);
                    EXPECT_LE(native, armored->Maximum);
                    ++armorReferences;
                }
                auto conditionalCritical =
                    ObservePveNpcPhysicalCriticalStage(*guard, *tank, {armored->Minimum, armored->Maximum}, info);
                ASSERT_TRUE(conditionalCritical && conditionalCritical->IsConsistent());
                auto chance = ObservePveNpcPhysicalCriticalChance(*guard, *tank, info);
                ASSERT_TRUE(chance && chance->IsConsistent());
                EXPECT_FLOAT_EQ(chance->UpperPercent, sittingCritical ? 100.0f : 0.0f);
                ASSERT_FALSE(guard->CanApplyResilience());
                ASSERT_EQ(tank->GetArmor(), armorControl);
                ASSERT_TRUE(tank->HasAura(871));
                auto health = tank->GetHealth();
                auto count = NativeEncounterCastHook::GuardOutcomes.size();
                auto flags =
                    nextSwing ? TriggerCastFlags(TRIGGERED_FULL_MASK & ~TRIGGERED_CAST_DIRECTLY) : TRIGGERED_FULL_MASK;
                ASSERT_EQ(guard->CastSpell(tank, id, flags), SPELL_CAST_OK);
                if (nextSwing)
                {
                    ASSERT_TRUE(guard->GetCurrentSpell(CURRENT_MELEE_SPELL));
                    EXPECT_EQ(tank->GetHealth(), health);
                    guard->AttackerStateUpdate(tank, BASE_ATTACK);
                    ++meleeDispatches;
                }
                ASSERT_EQ(NativeEncounterCastHook::GuardOutcomes.size(), count + 1);
                auto const& outcome = NativeEncounterCastHook::GuardOutcomes.back();
                EXPECT_EQ(outcome.Caster, guard->GetGUID().GetRawValue());
                EXPECT_EQ(outcome.Spell, id);
                EXPECT_EQ(outcome.Target, tank->GetGUID());
                ASSERT_TRUE(outcome.Processed);
                ASSERT_LE(tank->GetHealth(), health);
                auto loss = health - tank->GetHealth();
                ++casts;
                if (outcome.Miss != SPELL_MISS_NONE)
                {
                    EXPECT_EQ(loss, 0u);
                    continue;
                }
                ASSERT_GT(loss, 0u);
                measuredHealthLoss += loss;
                if (outcome.Critical)
                {
                    ++criticalHits;
                    EXPECT_GE(loss, conditionalCritical->Minimum);
                    EXPECT_LE(loss, conditionalCritical->Maximum);
                    ++conditionalCriticalReferences;
                }
                if (sittingCritical)
                    EXPECT_TRUE(outcome.Critical);
                if (id == (difficulty ? 59607u : 57846u))
                {
                    ++strikeHits;
                    if (sittingCritical)
                    {
                        ASSERT_TRUE(criticalTaken);
                        if (!armorControl)
                        {
                            EXPECT_GE(loss, 2u * criticalTaken->Minimum);
                            EXPECT_LE(loss, 2u * criticalTaken->Maximum);
                        }
                        ++criticalStrikeReferences;
                    }
                    else if (!outcome.Critical)
                    {
                        auto fact = std::find_if(observed->NpcMeleeDoneTargets->begin(),
                                                 observed->NpcMeleeDoneTargets->end(), [&](auto const& value)
                                                 { return value.CasterGuid == outcome.Caster && value.Spell == id; });
                        ASSERT_NE(fact, observed->NpcMeleeDoneTargets->end());
                        ASSERT_TRUE(fact->Taken);
                        EXPECT_GE(loss, fact->Taken->Minimum);
                        EXPECT_LE(loss, fact->Taken->Maximum);
                        ++noncriticalStrikeReferences;
                    }
                }
                else
                    ++slapHits;
            }
        }
        EXPECT_EQ(casts, 64u);
        EXPECT_GT(strikeHits, 0u);
        EXPECT_GT(slapHits, 0u);
        if (sittingCritical)
        {
            EXPECT_EQ(noncriticalStrikeReferences, 0u);
            EXPECT_EQ(criticalStrikeReferences, strikeHits);
            EXPECT_EQ(criticalHits, strikeHits + slapHits);
        }
        else
            EXPECT_GT(noncriticalStrikeReferences, 0u);
        tank->SetStandState(UNIT_STAND_STATE_STAND);
        EXPECT_GT(measuredHealthLoss, 0u);
        EXPECT_EQ(meleeDispatches, 32u);
        RecordProperty("native_npc_isolated_supplied_cast_requests", casts);
        RecordProperty("native_npc_isolated_native_melee_dispatches", meleeDispatches);
        RecordProperty("native_npc_isolated_triggered_slap_requests", 32);
        RecordProperty("native_npc_isolated_strike_hits", strikeHits);
        RecordProperty("native_npc_isolated_slap_hits", slapHits);
        RecordProperty("native_npc_isolated_noncritical_strike_references", noncriticalStrikeReferences);
        RecordProperty("native_npc_isolated_observed_critical_hits", criticalHits);
        EXPECT_EQ(conditionalCriticalReferences, criticalHits);
        RecordProperty("native_npc_physical_conditional_critical_actual_hit_references", conditionalCriticalReferences);
        RecordProperty("native_npc_isolated_critical_strike_references", criticalStrikeReferences);
        RecordProperty("native_npc_isolated_supplied_sitting_target", sittingCritical ? 1 : 0);
        EXPECT_EQ(armorReferences, 1024u);
        RecordProperty("native_npc_armor_original_source_references", armorReferences);
        RecordProperty("native_npc_isolated_supplied_armor", armorControl);
        RecordProperty("native_npc_critical_chance_isolated_spell_references", 64);
        RecordProperty("native_npc_isolated_actual_health_loss", measuredHealthLoss);
        EXPECT_EQ(directSpellReferences, 16u);
        RecordProperty("native_npc_direct_spell_done_taken_original_references", directSpellReferences);
        RecordProperty("native_npc_isolated_autonomous_casts", 0);
        RecordProperty("native_npc_isolated_full_capacity_granted", 0);
    }

    void CheckUkNativeScheduledCasts(std::uint8_t difficulty, bool executeSpells = false)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_NPC_COMBAT_INPUT_TEST"))
            GTEST_SKIP() << "Requires original smart_scripts guard rows in the private fixture";
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        for (auto id : {57846u, 59607u, 42780u, 59606u})
            ASSERT_TRUE(sSpellMgr->GetSpellInfo(id)) << id;
        auto const* nativeTemplate = sObjectMgr->GetCreatureTemplate(23961);
        ASSERT_TRUE(nativeTemplate);
        ASSERT_EQ(nativeTemplate->AIName, "SmartAI");
        sSmartScriptMgr->LoadSmartAIFromDB();
        ASSERT_EQ(sSmartScriptMgr->GetScript(23961, SMART_SCRIPT_TYPE_CREATURE).size(), 4u);
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 983574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto snapshot = ObservePveOpeningPackGoals(*_map, 1, 1);
        ASSERT_TRUE(snapshot);
        ASSERT_EQ(snapshot->Combat.size(), 2u);
        std::uint32_t casts = 0;
        std::uint32_t weaponStageReferences = 0;
        for (auto const& fact : snapshot->Combat)
        {
            auto* guard = _map->GetCreature(ObjectGuid(fact.Guid));
            ASSERT_TRUE(guard);
            auto* ai = dynamic_cast<SmartAI*>(guard->AI());
            ASSERT_TRUE(ai);
            ASSERT_EQ(ai->GetScript()->GetEvents().size(), 2u);
            ASSERT_TRUE(fact.ScheduledCasts);
            ASSERT_EQ(fact.ScheduledCasts->size(), 2u);
            for (auto const& cast : *fact.ScheduledCasts)
            {
                EXPECT_FALSE(cast.OneShot);
                EXPECT_FALSE(cast.AlreadyProcessed);
                EXPECT_EQ(cast.ChancePercent, 100u);
                EXPECT_EQ(cast.CastFlags, SMARTCAST_INTERRUPT_PREVIOUS);
                EXPECT_EQ(cast.Input.DamageClass, SPELL_DAMAGE_CLASS_MELEE);
                EXPECT_EQ(cast.Input.SchoolMask, SPELL_SCHOOL_MASK_NORMAL);
                ASSERT_TRUE(cast.Input.Effects[0]);
                auto const* info = sSpellMgr->GetSpellInfo(cast.Input.Spell);
                ASSERT_TRUE(info);
                for (unsigned sample = 0; sample < 16; ++sample)
                {
                    auto native = info->Effects[0].CalcValue(guard);
                    EXPECT_GE(native, cast.Input.Effects[0]->Minimum);
                    EXPECT_LE(native, cast.Input.Effects[0]->Maximum);
                }
                if (cast.Input.Spell == (difficulty ? 59607u : 57846u))
                {
                    EXPECT_EQ(cast.Event, difficulty ? 1u : 0u);
                    EXPECT_EQ(cast.Input.Effects[0]->Effect, SPELL_EFFECT_WEAPON_PERCENT_DAMAGE);
                    EXPECT_EQ(cast.Input.Effects[0]->Minimum, difficulty ? 175 : 110);
                    EXPECT_EQ(cast.Input.Effects[0]->Maximum, difficulty ? 175 : 110);
                    ASSERT_TRUE(cast.Input.WeaponPercentStage) << info->SpellFamilyName;
                    for (unsigned sample = 0; sample < 32; ++sample)
                    {
                        auto native = static_cast<std::int32_t>(guard->CalculateDamage(BASE_ATTACK, false, true));
                        native = static_cast<std::int32_t>(static_cast<float>(native) * 1.0f);
                        float modifier = 100.0f;
                        ApplyPct(modifier, info->Effects[0].CalcValue(guard));
                        ApplyPct(native, modifier);
                        ApplyPct(native, 100.0f);
                        EXPECT_GE(native, cast.Input.WeaponPercentStage->Minimum);
                        EXPECT_LE(native, cast.Input.WeaponPercentStage->Maximum);
                        ++weaponStageReferences;
                    }
                    EXPECT_EQ(cast.RemainingMs, 2000u);
                    EXPECT_EQ(cast.RepeatMinimumMs, 7000u);
                    EXPECT_EQ(cast.RepeatMaximumMs, 7000u);
                    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 17u);
                }
                else
                {
                    ASSERT_EQ(cast.Input.Spell, difficulty ? 59606u : 42780u);
                    EXPECT_EQ(cast.Event, difficulty ? 3u : 2u);
                    EXPECT_EQ(cast.Input.Effects[0]->Effect, SPELL_EFFECT_SCHOOL_DAMAGE);
                    EXPECT_FALSE(cast.Input.WeaponPercentStage);
                    EXPECT_EQ(cast.Input.Effects[0]->Minimum, difficulty ? 4750 : 950);
                    EXPECT_EQ(cast.Input.Effects[0]->Maximum, difficulty ? 5250 : 1050);
                    ASSERT_TRUE(cast.Input.Effects[1]);
                    EXPECT_EQ(cast.Input.Effects[1]->Effect, SPELL_EFFECT_INTERRUPT_CAST);
                    EXPECT_GE(cast.RemainingMs, 4500u);
                    EXPECT_LE(cast.RemainingMs, 5000u);
                    EXPECT_EQ(cast.RepeatMinimumMs, 8500u);
                    EXPECT_EQ(cast.RepeatMaximumMs, 10000u);
                    EXPECT_EQ(CountPveNpcScheduledCastOpportunities(cast, 120000), 14u);
                }
                ++casts;
            }
        }
        EXPECT_EQ(casts, 4u);
        RecordProperty("native_npc_combat_original_guard_sources", 2);
        RecordProperty("native_npc_combat_original_scheduled_casts", 4);
        RecordProperty("native_npc_combat_original_base_reference_samples", 64);
        EXPECT_EQ(weaponStageReferences, 64u);
        RecordProperty("native_npc_weapon_percent_original_reference_samples", weaponStageReferences);
        RecordProperty("native_npc_combat_actual_ability_casts", 0);
        RecordProperty("native_npc_combat_complete_capacity_granted", 0);
        if (!executeSpells)
            return;
        auto* guard = scene.Find(126047);
        ASSERT_TRUE(guard && guard->IsAlive() && guard->AI());
        _player = CreateTestPlayer(983590 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(guard->GetLevel());
        _player->SetMaxHealth(1000000);
        _player->SetHealth(1000000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->Relocate(guard->GetPositionX() + 1.0f, guard->GetPositionY(), guard->GetPositionZ(), 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        ASSERT_EQ(ObjectAccessor::GetUnit(*guard, _player->GetGUID()), _player);
        ASSERT_GT(_player->GetCollisionHeight(), 0.0f);
        _player->GetMotionMaster()->Initialize();
        _player->setPowerType(POWER_MANA);
        _player->SetMaxPower(POWER_MANA, 1000000);
        _player->SetPower(POWER_MANA, 1000000);
        _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _player->addSpell(2060, SPEC_MASK_ALL, true);
        ASSERT_TRUE(_player->HasActiveSpell(2060));
        NativeEncounterCastHook::GuardCasts.clear();
        NativeEncounterCastHook::GuardHits.clear();
        // Supply only the target and initial aggro. The original SmartAI chooses and casts its spells.
        guard->AI()->AttackStart(_player);
        ASSERT_EQ(guard->GetVictim(), _player);
        auto health = _player->GetHealth();
        std::uint32_t suppliedHeals = 0;
        std::uint32_t eligibleInterrupts = 0;
        std::uint32_t observedSchoolLocks = 0;
        auto started = std::chrono::steady_clock::now();
        for (unsigned tick = 0; tick < 1000 && _player->IsAlive() && guard->IsAlive(); ++tick)
        {
            GameTime::UpdateGameTimers();
            auto* smart = dynamic_cast<SmartAI*>(guard->AI());
            ASSERT_TRUE(smart);
            auto const& events = smart->GetScript()->GetEvents();
            auto slap = std::find_if(events.begin(), events.end(), [&](auto const& event)
                                     { return event.action.cast.spell == (difficulty ? 59606u : 42780u); });
            ASSERT_NE(slap, events.end());
            // Supply a normal-time target cast before the original NPC interrupt is due.
            if (slap->timer && slap->timer <= 1500 && !_player->GetCurrentSpell(CURRENT_GENERIC_SPELL) &&
                !_player->GetSpellHistory()->IsSchoolLocked(SPELL_SCHOOL_MASK_HOLY))
                if (_player->CastSpell(_player, 2060, TRIGGERED_NONE) == SPELL_CAST_OK)
                    ++suppliedHeals;
            bool targetHealing = false;
            if (auto* active = _player->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                targetHealing = active->GetSpellInfo()->Id == 2060 &&
                                (active->getState() == SPELL_STATE_CASTING ||
                                 (active->getState() == SPELL_STATE_PREPARING && active->GetCastTime() > 0));
            auto hitCount = NativeEncounterCastHook::GuardHits.size();
            guard->Update(25);
            for (std::size_t hit = hitCount; hit < NativeEncounterCastHook::GuardHits.size(); ++hit)
            {
                auto const& [caster, spell, recipient, miss] = NativeEncounterCastHook::GuardHits[hit];
                if (!targetHealing || caster != guard->GetGUID().GetRawValue() ||
                    spell != (difficulty ? 59606u : 42780u) || recipient != _player->GetGUID() ||
                    miss != SPELL_MISS_NONE)
                    continue;
                ++eligibleInterrupts;
                auto* active = _player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                EXPECT_TRUE(!active || active->getState() == SPELL_STATE_FINISHED);
                bool locked = _player->GetSpellHistory()->IsSchoolLocked(SPELL_SCHOOL_MASK_HOLY);
                EXPECT_TRUE(locked);
                auto const* healInfo = sSpellMgr->GetSpellInfo(2060);
                ASSERT_TRUE(healInfo);
                EXPECT_EQ(ObserveSupportSchoolAvailability(*_player, *healInfo), false);
                EXPECT_FALSE(ForecastAvailableSupportBudget(*_player, 2060));
                if (locked)
                    ++observedSchoolLocks;
            }
            _player->Unit::Update(25);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
        std::uint32_t strikes = 0;
        std::uint32_t slaps = 0;
        for (auto const& [caster, spell] : NativeEncounterCastHook::GuardCasts)
            if (caster == guard->GetGUID().GetRawValue())
            {
                if (spell == (difficulty ? 59607u : 57846u))
                    ++strikes;
                if (spell == (difficulty ? 59606u : 42780u))
                    ++slaps;
            }
        EXPECT_GE(strikes, 2u);
        EXPECT_GE(slaps, 2u);
        EXPECT_GE(suppliedHeals, 1u);
        EXPECT_GE(eligibleInterrupts, 1u);
        EXPECT_EQ(observedSchoolLocks, eligibleInterrupts);
        EXPECT_TRUE(_player->IsAlive());
        EXPECT_LT(_player->GetHealth(), health);
        EXPECT_EQ(guard->GetVictim(), _player);
        RecordProperty("native_npc_ai_completed_heroic_strikes", strikes);
        RecordProperty("native_npc_ai_completed_ringing_slaps", slaps);
        RecordProperty("native_npc_ai_observed_health_loss", health - _player->GetHealth());
        RecordProperty("native_npc_ai_supplied_target_maximum_health", 1000000);
        RecordProperty("native_npc_ai_nominal_tick_ms", 25);
        RecordProperty("native_npc_ai_nominal_ticks", 1000);
        RecordProperty("native_npc_ai_elapsed_wall_ms", static_cast<std::uint64_t>(elapsed));
        RecordProperty("native_npc_ai_manual_npc_spell_casts", 0);
        RecordProperty("native_npc_ai_supplied_target_heal_casts", suppliedHeals);
        RecordProperty("native_npc_ai_eligible_ringing_interrupts", eligibleInterrupts);
        RecordProperty("native_npc_ai_observed_holy_school_locks", observedSchoolLocks);
        RecordProperty("native_npc_ai_automatic_pull_authority", 0);
        RecordProperty("native_npc_ai_isolated_ability_damage_budget", 0);
        guard->AttackStop();
        guard->GetCombatManager().EndAllCombat();
        _player->GetCombatManager().EndAllCombat();
    }

    void CheckUkOpeningPack(std::uint8_t difficulty)
    {
        EnableSupport();
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 981574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto observe = [&]
        {
            auto snapshot = ObservePveOpeningPackGoals(*_map, 1, 1);
            EXPECT_TRUE(snapshot);
            return snapshot ? SelectPveOpeningPackGoal(*snapshot, MonotonicNow()) : PveDungeonGoalDecision{};
        };
        auto initial = ObservePveOpeningPackGoals(*_map, 1, 1);
        ASSERT_TRUE(initial);
        ASSERT_EQ(initial->Anchors.size(), 2u);
        ASSERT_EQ(initial->Combat.size(), 2u);
        auto baseline = BuildPveOpeningPackBaselineDamage(*initial, MonotonicNow());
        ASSERT_TRUE(baseline);
        std::size_t nativeWeapons = 0;
        for (auto const& fact : initial->Combat)
        {
            auto* guard = _map->GetCreature(ObjectGuid(fact.Guid));
            ASSERT_TRUE(guard);
            EXPECT_EQ(fact.Level, guard->GetLevel());
            EXPECT_EQ(fact.Health, guard->GetHealth());
            EXPECT_EQ(fact.MaximumHealth, guard->GetMaxHealth());
            EXPECT_EQ(fact.SchoolMask, guard->GetMeleeDamageSchoolMask());
            EXPECT_FLOAT_EQ(fact.MaximumDamage[0], guard->GetFloatValue(UNIT_FIELD_MAXDAMAGE));
            EXPECT_FLOAT_EQ(fact.MaximumDamage[1], guard->GetFloatValue(UNIT_FIELD_MAXOFFHANDDAMAGE));
            EXPECT_EQ(fact.Offhand, guard->haveOffhandWeapon());
            for (std::uint8_t weapon = 0; weapon < (fact.Offhand ? 2u : 1u); ++weapon)
            {
                ASSERT_TRUE(fact.NativeResetIntervalMs[weapon]);
                auto attack = static_cast<WeaponAttackType>(weapon);
                auto previousTimer = guard->getAttackTimer(attack);
                guard->resetAttackTimer(attack);  // Explicit original-creature reference only in the test.
                EXPECT_EQ(*fact.NativeResetIntervalMs[weapon],
                          static_cast<std::uint32_t>(guard->getAttackTimer(attack)));
                guard->setAttackTimer(attack, previousTimer);
            }
            nativeWeapons += fact.Offhand ? 2 : 1;
        }
        EXPECT_EQ(baseline->Hits.size(), nativeWeapons);
        auto timedBaseline = BuildPveOpeningPackBaselineDamage(*initial, MonotonicNow(), 5000);
        ASSERT_TRUE(timedBaseline);
        EXPECT_EQ(timedBaseline->Hits.size(), nativeWeapons);
        RecordProperty("native_original_guard_base_pressure_sources", 2);
        RecordProperty("native_original_guard_base_pressure_actual_attacks", 0);
        RecordProperty("native_original_guard_complete_performance_granted", 0);
        EXPECT_EQ(observe().Goal, PveUkEntryGuardGoal);
        EXPECT_FALSE(observe().InProgress);
        EXPECT_FALSE(ObservePveOpeningPackGoals(*_map, 2, 1));
        EXPECT_FALSE(ObservePveOpeningPackGoals(*_map, 1, 2));
        auto& changed = sObjectMgr->NewOrExistCreatureData(126047);
        auto originalX = changed.posX;
        changed.posX += 1.0f;
        EXPECT_FALSE(ObservePveOpeningPackGoals(*_map, 1, 1));
        changed.posX = originalX;
        ASSERT_EQ(observe().Goal, PveUkEntryGuardGoal);
        _player = CreateTestPlayer(981570 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        for (auto const& expected : initial->Anchors)
        {
            auto* guard = _map->GetCreature(ObjectGuid(expected.Guid));
            ASSERT_TRUE(guard);
            ASSERT_EQ(guard->GetEntry(), 23961u);
            _player->Relocate(guard->GetPositionX() + 1.0f, guard->GetPositionY(), guard->GetPositionZ(), 0.0f);
            ASSERT_TRUE(guard->GetCombatManager().SetInCombatWith(_player));
            ASSERT_TRUE(guard->Attack(_player, true));
            EXPECT_TRUE(observe().InProgress);
            // Supplied native damage, not an AI pull/clear. Observe the actual native corpse state.
            Unit::DealDamage(_player, guard, guard->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            ASSERT_FALSE(guard->IsAlive());
        }
        EXPECT_EQ(observe().State, PveObjectiveState::Satisfied);
        auto content = CapturePveContent(*_instance);
        ASSERT_TRUE(content);
        EXPECT_EQ(SelectPveDungeonEncounterGoal(*content, difficulty).Goal, 1u);
        auto* removed = _map->GetCreature(ObjectGuid(initial->Anchors.back().Guid));
        ASSERT_TRUE(removed);
        auto respawnAt = _map->GetCreatureRespawnTime(removed->GetSpawnId());
        ASSERT_GT(respawnAt, GameTime::GetGameTime().count() + 2);
        removed->RemoveFromWorld();
        auto absent = ObservePveOpeningPackGoals(*_map, 1, 1);
        ASSERT_TRUE(absent);
        EXPECT_EQ(absent->Respawns.size(), 1u);
        EXPECT_EQ(SelectPveOpeningPackGoal(*absent, MonotonicNow()).State, PveObjectiveState::Satisfied);
    }

    void CheckUkCachedOpeningReadiness(std::uint8_t difficulty, std::uint8_t actorLevel = 80,
                                       std::optional<bool> expectedLevelAdmission = std::nullopt,
                                       bool ignoreNativeLevels = false)
    {
        EnableSupport();
        struct Restore
        {
            bool Enabled = sPlayerbotAIConfig.AutonomousPveEnabled;
            ~Restore() { sPlayerbotAIConfig.AutonomousPveEnabled = Enabled; }
        } restore;
        sPlayerbotAIConfig.AutonomousPveEnabled = true;
        NativeUkPopulation scene;
        ASSERT_NO_FATAL_FAILURE(scene.LoadData());
        if (expectedLevelAdmission)
        {
            sObjectMgr->LoadAccessRequirements();
            auto const* nativeLevel = sObjectMgr->GetAccessRequirement(574, static_cast<Difficulty>(difficulty));
            ASSERT_TRUE(nativeLevel);
            ASSERT_EQ(nativeLevel->levelMin, difficulty == DUNGEON_DIFFICULTY_NORMAL ? 65 : 80);
            ASSERT_EQ(nativeLevel->levelMax, 0u);
            ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_INSTANCE_IGNORE_LEVEL))
                .WillByDefault(::testing::Return(ignoreNativeLevels));
        }
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 982574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_NO_FATAL_FAILURE(scene.Spawn(*_map));
        auto opening = ObservePveOpeningPackGoals(*_map, 1, 1);
        ASSERT_TRUE(opening && opening->Anchors.size() == 2);
        auto* guard = _map->GetCreature(ObjectGuid(opening->Anchors.front().Guid));
        ASSERT_TRUE(guard && guard->GetSpawnId() == 126047);
        for (std::size_t index = 0; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(982100 + difficulty * 10 + index);
            // ForceInitValues bypasses normal login stat initialization; supply its neutral cast-speed field.
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                 index == 0   ? CLASS_WARRIOR
                                 : index == 1 ? CLASS_PRIEST
                                              : CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(actorLevel);
            player->SetMaxHealth(10000);
            player->SetFullHealth();
            player->setPowerType(index == 0 ? POWER_RAGE : POWER_MANA);
            player->SetMaxPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetPower(POWER_MANA, index == 0 ? 0 : 10000);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetObjectScale(1.0f);
            player->SetStandState(UNIT_STAND_STATE_STAND);
            player->Relocate(guard->GetPositionX() + 1.0f, guard->GetPositionY() + index * 0.1f, guard->GetPositionZ());
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 982200 + difficulty);
        for (std::size_t index = 0; index < _supportPlayers.size(); ++index)
        {
            auto* player = _supportPlayers[index];
            player->SetGroup(_supportGroup.get(), 0);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            auto* ai = _supportAis.back().get();
            ASSERT_TRUE(ai);
            ai->ClearStrategies(BOT_STATE_COMBAT);
            ai->ChangeStrategy(index == 0 ? "+tank assist" : index == 1 ? "+disc" : "+fire", BOT_STATE_COMBAT);
            SupportExecutionPolicy::Refresh(*ai);
        }
        PveControlFence owner;
        owner.Realm = 42;
        owner.Run.Bytes.back() = static_cast<std::uint8_t>(91 + difficulty);
        owner.Boot.Bytes.back() = 99;
        owner.ParticipantRevision = owner.AuthorityEpoch = 1;
        struct Release
        {
            PveControlFence Owner;
            ~Release()
            {
                PveRunMapStore::Instance().Remove(Owner);
                SharedPveActorClaims()->Release(Owner);
                PveReadinessStore::Instance().Clear();
            }
        } release{owner};
        PveStagedRunFrame frame;
        frame.Control = owner;
        frame.DatabaseRevision = 45;  // Supplied owner boundary; no durable native commit/admission claim.
        frame.Group = _supportGroup->GetGUID().GetRawValue();
        frame.ProfileId = 574;
        frame.ProfileVersion = 1;
        frame.Instance = _map->GetInstanceId();
        frame.Difficulty = difficulty;
        frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
        std::vector<std::uint64_t> guids;
        std::vector<PveClaimedControl> controls;
        for (std::size_t index = 0; index < 5; ++index)
        {
            auto& ai = *_supportAis[index];
            auto* player = _supportPlayers[index];
            auto actor = CapturePveActor(player, &ai);
            auto& state = ai.GetSupportState();
            guids.push_back(actor.Guid);
            controls.push_back(
                {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
            PveReadinessTicket ticket{actor, {574, 1, {}, {}}, 1, 1, MonotonicNow()};
            frame.Members.push_back({index == 0   ? Role::Tank
                                     : index == 1 ? Role::Healer
                                                  : Role::Damage,
                                     CapturePveReadiness(*player, &ai, ticket)});
        }
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, guids, controls));
        frame.PublishedAt = MonotonicNow();
        frame.LeaseDeadline = frame.PublishedAt + 35000;
        auto& store = PveRunMapStore::Instance();
        ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
        auto published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
        ASSERT_TRUE(published);
        auto report = ObservePveRunMapReadiness(*_map, *published, MonotonicNow());
        ASSERT_TRUE(report);
        ASSERT_EQ(report->Cohesion, Readiness::Ready);
        ASSERT_NE(report->State, Readiness::Ready);
        if (expectedLevelAdmission)
        {
            auto admission =
                std::find_if(report->Members.front().Report.Issues.begin(), report->Members.front().Report.Issues.end(),
                             [](auto const& issue) { return issue.Reason == PveReadinessReason::NativeAdmission; });
            if (*expectedLevelAdmission)
                EXPECT_EQ(admission, report->Members.front().Report.Issues.end());
            else
            {
                ASSERT_NE(admission, report->Members.front().Report.Issues.end());
                EXPECT_EQ(admission->State, Readiness::NotReady);
            }
            RecordProperty("native_level_requirement_actor_level", static_cast<unsigned>(actorLevel));
            RecordProperty("native_level_requirement_expected_admitted", *expectedLevelAdmission ? 1 : 0);
            RecordProperty("native_level_requirement_ignore_level", ignoreNativeLevels ? 1 : 0);
            RecordProperty("native_level_requirement_full_performance_granted", 0);
        }
        ASSERT_TRUE(report->OpeningPackSource);
        ASSERT_TRUE(BuildPveOpeningPackBaselineDamage(*report->OpeningPackSource, MonotonicNow()));
        auto* tank = _supportPlayers.front();
        tank->SetHealth(1);  // Supplied low-health input; no NPC attack or completed performance model.
        auto lowHealth = ObservePveRunMapReadiness(*_map, *published, MonotonicNow());
        tank->SetFullHealth();
        ASSERT_TRUE(lowHealth);
        ASSERT_EQ(lowHealth->Members.front().AssignedRole, Role::Tank);
        auto issue = std::find_if(lowHealth->Members.front().Report.Issues.begin(),
                                  lowHealth->Members.front().Report.Issues.end(),
                                  [](auto const& value) { return value.Reason == PveReadinessReason::DamageWorkload; });
        ASSERT_NE(issue, lowHealth->Members.front().Report.Issues.end());
        EXPECT_EQ(issue->State, Readiness::NotReady);
        EXPECT_TRUE(std::any_of(
            lowHealth->Members.front().Report.Issues.begin(), lowHealth->Members.front().Report.Issues.end(),
            [](auto const& value)
            { return value.Reason == PveReadinessReason::PerformanceBudget && value.State == Readiness::Unknown; }));
        RecordProperty("native_original_guard_damage_budget_rejected_low_health", 1);
        RecordProperty("native_original_guard_damage_budget_full_performance_granted", 0);
        ASSERT_TRUE(store.PublishReadiness(*report, MonotonicNow()));
        auto& tankAi = *_supportAis.front();
        PveOpeningPullAction action(&tankAi);
        EXPECT_FALSE(action.isUseful());
        EXPECT_FALSE(action.Execute(Event()));
        // Explicit cached assessment input only. The actual native observer/providers stay untouched.
        for (auto& member : report->Members)
            member.Report = {Readiness::Ready, {}};
        report->State = Readiness::Ready;
        ASSERT_TRUE(store.PublishReadiness(*report, MonotonicNow()));
        ASSERT_TRUE(HasPveOpeningPullTask(tankAi));
        EXPECT_TRUE(action.isUseful());
        EXPECT_TRUE(action.isPossible());
        EXPECT_EQ(action.GetTarget(), guard);
        EXPECT_FALSE(action.Execute(Event()));  // Fresh native readiness is still genuinely not Ready.
        EXPECT_FALSE(_supportPlayers.front()->GetVictim());
        EXPECT_FALSE(_supportPlayers.front()->IsInCombat());
        EXPECT_TRUE(guard->IsAlive());
        EXPECT_FALSE(guard->IsInCombat());
        auto actual = ObservePveRunMapReadiness(*_map, *published, MonotonicNow());
        ASSERT_TRUE(actual);
        EXPECT_NE(actual->State, Readiness::Ready);
        RecordProperty("native_opening_pull_supplied_cached_ready", 1);
        RecordProperty("native_opening_pull_current_native_ready", 0);
        RecordProperty("native_opening_pull_new_attacks", 0);
    }

    void CheckUkOrderedForges(std::uint8_t difficulty, bool reset)
    {
        EnableSupport();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 980574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        struct Scene
        {
            std::vector<std::unique_ptr<Creature>> Creatures;
            std::vector<std::uint32_t> Spawns;
            ~Scene()
            {
                for (auto const& creature : Creatures)
                {
                    creature->CleanupsBeforeDelete();
                    if (creature->IsInWorld())
                        creature->RemoveFromWorld();
                    if (creature->IsInGrid())
                        creature->RemoveFromGrid();
                    creature->ResetMap();
                }
                Creatures.clear();
                for (auto spawn : Spawns)
                    sObjectMgr->DeleteCreatureData(spawn);
            }
        } scene;
        // Exact original creature.sql home positions; native templates, difficulty variants,
        // forge-master AI and instance script supply all subsequent state changes.
        std::array<std::array<float, 3>, 3> homes{
            {{349.556f, -39.3328f, 24.7641f}, {385.775f, -16.2345f, 24.7641f}, {347.623f, 4.63357f, 24.7349f}}};
        auto goals = FindPveOrderedPackGoals(574, 1);
        ASSERT_EQ(goals.size(), 3u);
        EXPECT_FALSE(ObservePveOrderedPackGoals(*_map, 1, 1));
        for (std::size_t index = 0; index < goals.size(); ++index)
        {
            auto const& source = goals[index].Anchor;
            ASSERT_FALSE(sObjectMgr->GetCreatureData(source.Spawn));
            auto& row = sObjectMgr->NewOrExistCreatureData(source.Spawn);
            row.spawnId = source.Spawn;
            row.mapid = 574;
            row.id = source.Entry;
            row.phaseMask = 1;
            row.spawnMask = 3;
            row.posX = homes[index][0];
            row.posY = homes[index][1];
            row.posZ = homes[index][2];
            row.spawntimesecs = 86400;
            row.curhealth = 35928;
            scene.Spawns.push_back(source.Spawn);
            auto creature = std::make_unique<Creature>();
            ASSERT_TRUE(creature->LoadCreatureFromDB(source.Spawn, _map.get(), false, true));
            _map->InsertFixtureObject<Creature>(*creature);
            creature->AddToWorld();
            ASSERT_TRUE(creature->AI());
            ASSERT_EQ(creature->GetScriptName(), "npc_dragonflayer_forge_master");
            scene.Creatures.push_back(std::move(creature));
        }
        _player = CreateTestPlayer(980800 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(80);
        _player->Relocate(homes[0][0] + 1, homes[0][1], homes[0][2], 0);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _supportPlayers.push_back(_player);
        auto observe = [&]
        {
            auto snapshot = ObservePveOrderedPackGoals(*_map, 1, 1);
            EXPECT_TRUE(snapshot);
            return snapshot ? SelectPveOrderedPackGoal(*snapshot, MonotonicNow()) : PveDungeonGoalDecision{};
        };
        ASSERT_EQ(observe().Goal, 4u);
        auto& changedHome = sObjectMgr->NewOrExistCreatureData(goals[0].Anchor.Spawn);
        auto originalHomeX = changedHome.posX;
        changedHome.posX += 100.0f;  // Supplied contradictory spawn metadata; native actor and progress stay intact.
        EXPECT_FALSE(ObservePveOrderedPackGoals(*_map, 1, 1));
        changedHome.posX = originalHomeX;
        ASSERT_EQ(observe().Goal, 4u);
        if (reset)
        {
            scene.Creatures[2]->EngageWithTarget(_player);
            EXPECT_EQ(_instance->GetData(102), 0u);  // Native third-master precondition refuses the pull.
            EXPECT_EQ(observe().Goal, 4u);
            scene.Creatures[0]->EngageWithTarget(_player);
            ASSERT_EQ(_instance->GetData(100), 1u);
            EXPECT_TRUE(observe().InProgress);
            scene.Creatures[0]->AI()->EnterEvadeMode();
            EXPECT_EQ(_instance->GetData(100), 0u);
            EXPECT_EQ(observe().Goal, 4u);
            EXPECT_FALSE(observe().InProgress);
            return;
        }
        for (std::size_t index = 0; index < goals.size(); ++index)
        {
            auto* forge = scene.Creatures[index].get();
            _player->Relocate(homes[index][0] + 1, homes[index][1], homes[index][2], 0);
            forge->EngageWithTarget(_player);
            ASSERT_EQ(_instance->GetData(100 + index), goals[index].ActiveMask);
            EXPECT_EQ(observe().Goal, goals[index].Id);
            EXPECT_TRUE(observe().InProgress);
            Unit::DealDamage(_player, forge, forge->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            ASSERT_FALSE(forge->IsAlive());
            ASSERT_EQ(_instance->GetData(100 + index), goals[index].ActiveMask);
            EXPECT_EQ(observe().State, index == 2 ? PveObjectiveState::Satisfied : PveObjectiveState::Pending);
            if (index != 2)
                EXPECT_EQ(observe().Goal, goals[index + 1].Id);
        }
        auto respawnAt = _map->GetCreatureRespawnTime(goals.back().Anchor.Spawn);
        ASSERT_GT(respawnAt, GameTime::GetGameTime().count() + 2);
        scene.Creatures.back()->RemoveFromWorld();
        auto absent = ObservePveOrderedPackGoals(*_map, 1, 1);
        ASSERT_TRUE(absent);  // Explicit native pending respawn, never absence alone or an invented actor.
        ASSERT_EQ(absent->Respawns.size(), 1u);
        EXPECT_EQ(absent->Anchors.size(), 2u);
        EXPECT_EQ(absent->Respawns.front().RespawnAtSeconds, static_cast<std::uint64_t>(respawnAt));
        EXPECT_EQ(SelectPveOrderedPackGoal(*absent, MonotonicNow()).State, PveObjectiveState::Satisfied);
        scene.Creatures.back()->AddToWorld();
        EXPECT_EQ(observe().State, PveObjectiveState::Satisfied);
        EXPECT_FALSE(ObservePveOrderedPackGoals(*_map, 2, 1));
        EXPECT_FALSE(ObservePveOrderedPackGoals(*_map, 1, 2));
    }

    void CheckNativePosBrandProc(Creature& tyrannus)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_POS_BRAND_TEST"));
        auto createHuman = [&](std::uint32_t guid, std::uint8_t playerClass, float offset)
        {
            auto* player = CreateTestPlayer(guid);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, playerClass);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
            player->SetLevel(80);
            player->SetMaxHealth(100000);
            player->SetHealth(100000);
            player->setPowerType(POWER_MANA);
            player->SetCreateMana(100000);
            player->SetMaxPower(POWER_MANA, 100000);
            player->SetPower(POWER_MANA, 100000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
            player->Relocate(tyrannus.GetPositionX() + offset, tyrannus.GetPositionY(), tyrannus.GetPositionZ());
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();  // ForceInitValues skipped the original movement initialization.
            _supportPlayers.push_back(player);
            return player;
        };
        auto* caster = createHuman(961680 + _map->GetSpawnMode(), CLASS_PRIEST, 5.0f);
        auto* tank = createHuman(961690 + _map->GetSpawnMode(), CLASS_WARRIOR, 3.0f);
        for (auto* player : _supportPlayers)
            player->SetGroup(nullptr);
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* player : _supportPlayers)
            player->SetGroup(_supportGroup.get(), 0);
        ASSERT_TRUE(tyrannus.Attack(tank, true));  // Explicit native victim input, not an autonomous pull.
        ASSERT_EQ(tyrannus.GetVictim(), tank);
        ASSERT_TRUE(caster->addSpell(585, SPEC_MASK_ALL, true));
        ASSERT_TRUE(caster->addSpell(2061, SPEC_MASK_ALL, true));
        SpellCastResult brandCast = SPELL_CAST_OK;
        auto applyBrand = [&]
        {
            for (std::size_t attempt = 0; attempt < 64 && !caster->HasAura(69172); ++attempt)
            {
                brandCast = tyrannus.CastSpell(caster, 69172, true);  // Actual hostile aura and linked69173.
                tyrannus.m_Events.Update(25);
                NativeSupportSpellTick::Update(tyrannus, 25);
                caster->m_Events.Update(25);
                NativeSupportSpellTick::Update(*caster, 25);
            }
            return caster->GetAura(69172, tyrannus.GetGUID()) && caster->GetAura(69173, tyrannus.GetGUID());
        };
        SpellCastResult lastControlCast = SPELL_CAST_OK;
        auto cast = [&](Player& owner, Unit& target, std::uint32_t spell)
        {
            owner.SetFacingToObject(&target);  // Ordinary native casting preparation, not a bypass.
            for (std::size_t tick = 0; tick < 20 && !owner.HasInArc(static_cast<float>(M_PI), &target); ++tick)
                owner.Unit::Update(25);  // Public native unit pipeline applies the queued facing spline.
            auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            do
            {
                GameTime::UpdateGameTimers();
                auto result = owner.CastSpell(&target, spell, TRIGGERED_NONE);
                lastControlCast = result;
                if (result == SPELL_CAST_OK)
                    return true;
                if (result != SPELL_FAILED_NOT_READY && result != SPELL_FAILED_SPELL_IN_PROGRESS)
                    return false;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            } while (std::chrono::steady_clock::now() < deadline);
            return false;
        };
        auto finish = [&](Player& owner)
        {
            // Original spell/event updates only. No AI autoattacks, fixture heal, proc call or resource reset.
            for (std::size_t tick = 0; tick < 160; ++tick)
            {
                owner.m_Events.Update(25);
                NativeSupportSpellTick::Update(owner, 25);
                tank->m_Events.Update(25);
                NativeSupportSpellTick::Update(*tank, 25);
                if (tick && !owner.IsNonMeleeSpellCast(false))
                    break;
            }
        };
        ASSERT_TRUE(applyBrand()) << "native_cast=" << static_cast<unsigned>(brandCast)
                                  << ";root=" << caster->HasAura(69172) << ";linked=" << caster->HasAura(69173)
                                  << ";root_source=" << bool(caster->GetAura(69172, tyrannus.GetGUID()))
                                  << ";linked_source=" << bool(caster->GetAura(69173, tyrannus.GetGUID()))
                                  << ";native_target=" << tyrannus.IsValidAttackTarget(caster);
        std::uint32_t bossBeforeDamage = tyrannus.GetHealth(), tankBeforeDamage = tank->GetHealth();
        for (std::size_t attempt = 0; attempt < 16 && tank->GetHealth() == tankBeforeDamage; ++attempt)
        {
            ASSERT_TRUE(applyBrand());
            ASSERT_TRUE(cast(*caster, tyrannus, 585))
                << "native_cast=" << static_cast<unsigned>(lastControlCast) << ";known=" << caster->HasSpell(585)
                << ";native_target=" << caster->IsValidAttackTarget(&tyrannus)
                << ";mana=" << caster->GetPower(POWER_MANA) << ";distance=" << caster->GetExactDist(&tyrannus)
                << ";moving=" << caster->isMoving() << ";can_see=" << caster->CanSeeOrDetect(&tyrannus);
            finish(*caster);
        }
        ASSERT_LT(tyrannus.GetHealth(), bossBeforeDamage);
        ASSERT_LT(tank->GetHealth(), tankBeforeDamage);
        auto bossBeforeHeal = tyrannus.GetHealth(), tankBeforeHeal = tank->GetHealth();
        ASSERT_TRUE(applyBrand());
        ASSERT_TRUE(cast(*caster, *tank, 2061)) << "native_cast=" << static_cast<unsigned>(lastControlCast);
        finish(*caster);
        ASSERT_GT(tank->GetHealth(), tankBeforeHeal);
        ASSERT_GT(tyrannus.GetHealth(), bossBeforeHeal);
        auto expireBrand = [&]
        {
            for (std::size_t tick = 0; tick < 1600 && (caster->HasAura(69172) || caster->HasAura(69173)); ++tick)
            {
                caster->m_Events.Update(25);
                NativeSupportSpellTick::Update(*caster, 25);
            }
            return !caster->HasAura(69172) && !caster->HasAura(69173);
        };
        auto redirectedHeal = tyrannus.GetHealth() - bossBeforeHeal;
        ASSERT_TRUE(expireBrand());  // Original aura timers; no fixture removal or duration shortening.
        caster->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        sPlayerbotsMgr.AddPlayerbotData(caster, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(caster));
        auto* ai = _supportAis.back().get();
        ASSERT_TRUE(ai);
        ai->ClearStrategies(BOT_STATE_REACTION);
        ai->ChangeStrategy("+react", BOT_STATE_REACTION);
        ASSERT_EQ(ai->GetStrategies(BOT_STATE_REACTION), std::vector<std::string>{"react"});
        SupportExecutionPolicy::Refresh(*ai);
        ASSERT_FALSE(HasNativeTyrannusBrand(caster));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 585, &tyrannus));
        ASSERT_TRUE(cast(*caster, tyrannus, 585));
        ASSERT_TRUE(caster->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        ASSERT_TRUE(caster->Attack(&tyrannus, true));
        ASSERT_TRUE(applyBrand());
        ASSERT_TRUE(HasNativeTyrannusBrand(caster));
        tyrannus.GetThreatMgr().ClearThreat(caster);  // Landed aura remains source-bound without own threat.
        EXPECT_TRUE(HasNativeTyrannusBrand(caster));
        EXPECT_EQ(FindPitOfSaronThreatTarget(caster, NPC_TYRANNUS), nullptr);
        tyrannus.SetPhaseMask(2, false);
        EXPECT_FALSE(HasNativeTyrannusBrand(caster));
        tyrannus.SetPhaseMask(1, false);
        ASSERT_TRUE(HasNativeTyrannusBrand(caster));
        EXPECT_TRUE(IsNativeTyrannusBrandRisk(585));
        EXPECT_TRUE(IsNativeTyrannusBrandRisk(2061));
        EXPECT_TRUE(IsNativeTyrannusBrandRisk(589));  // Original Shadow Word: Pain periodic damage.
        EXPECT_TRUE(IsNativeTyrannusBrandRisk(139));  // Original Renew periodic heal.
        EXPECT_TRUE(IsNativeTyrannusBrandRisk(0));
        EXPECT_FALSE(IsNativeTyrannusBrandRisk(22812));  // Native Barkskin is mitigation, not healing.
        auto manaBeforeBlocked = caster->GetPower(POWER_MANA);
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 585, &tyrannus));
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 2061, tank));
        EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(*ai, 585));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 22812, caster));
        MeleeAction melee(ai);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
        EXPECT_FALSE(melee.Execute(Event()));
        TyrannusAction spread(ai);
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, spread));
        auto* stop = ai->GetAiObjectContext()->GetAction("tyrannus brand stop");
        ASSERT_TRUE(dynamic_cast<TyrannusBrandStopAction*>(stop));
        ASSERT_TRUE(stop->isUseful());
        for (std::size_t tick = 0; tick < 12 && NeedsNativeTyrannusBrandStop(caster); ++tick)
            ai->UpdateAIReaction(100, false, true);  // Actual reaction engine, not a direct stop-action call.
        EXPECT_FALSE(caster->GetVictim());
        EXPECT_FALSE(caster->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_FALSE(NeedsNativeTyrannusBrandStop(caster));
        EXPECT_FALSE(stop->Execute(Event()));
        ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(&tyrannus);
        EXPECT_FALSE(melee.Execute(Event()));
        EXPECT_FALSE(caster->GetVictim());
        {
            auto invalidManual = std::make_shared<ExecutionIntent>();
            invalidManual->Origin = ExecutionOrigin::AuthorizedManual;
            SupportExecutionScope scope(ai->GetSupportState(), invalidManual);
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 585, &tyrannus));
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*ai, 22812, caster));
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, melee));
        }
        EXPECT_EQ(caster->GetPower(POWER_MANA), manaBeforeBlocked);
        EXPECT_FALSE(ai->CastSpell(585, &tyrannus));
        EXPECT_FALSE(ai->CastSpell(2061, tank));
        EXPECT_EQ(caster->GetPower(POWER_MANA), manaBeforeBlocked);
        ASSERT_TRUE(expireBrand());
        EXPECT_FALSE(HasNativeTyrannusBrand(caster));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 585, &tyrannus));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(*ai, 2061, tank));
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, melee));
        RecordProperty("native_pos_brand_ai_reaction_and_expiry", 1);
        RecordProperty("native_pos_brand_direct_damage_redirect", tankBeforeDamage - tankBeforeHeal);
        RecordProperty("native_pos_brand_direct_heal_redirect", redirectedHeal);
        RecordProperty("native_pos_brand_supplied_procs", 0);
        RecordProperty("native_pos_brand_supplied_heals", 0);
        RecordProperty("native_pos_brand_linked_dot_aura",
                       1);  // Presence only; periodic effect execution is not proved here.
    }

    void CheckNativeTocr(std::uint8_t difficulty)
    {
        ASSERT_LT(difficulty, 4);
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("AggressorAI"))
            std::make_unique<CreatureAIFactory<AggressorAI>>("AggressorAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        _base = std::make_unique<Map>(649, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(649, 976490 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_trial_of_the_crusader");
        ASSERT_EQ(_map->GetSpawnMode(), difficulty);
        ASSERT_EQ(_map->GetMaxPlayers(), difficulty % 2 ? 25u : 10u);

        // A colocated human is the supplied gaze target. Neither player is an automatic raid roster.
        for (std::uint32_t index = 0; index < 2; ++index)
        {
            auto* player = CreateTestPlayer(976500 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetMaxHealth(10000);
            player->SetHealth(10000);
            player->Relocate(Tocr::CenterX + 20.0f + index, Tocr::CenterY, Tocr::CenterZ);
            player->GetSession()->SetSessionOrigin(index ? SessionOrigin::HumanClient : SessionOrigin::Headless);
            _map->InsertFixtureObject<Player>(*player);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMotionMaster()->Initialize();
            _supportPlayers.push_back(player);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 976600 + difficulty);
        _supportGroup->SetFixtureRaid(true);
        for (auto* player : _supportPlayers)
            player->SetGroup(_supportGroup.get(), 0);
        _player = static_cast<TestPlayer*>(_supportPlayers.front());
        auto* human = _supportPlayers.back();
        sPlayerbotsMgr.AddPlayerbotData(_player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
        auto* ai = _supportAis.front().get();
        ASSERT_TRUE(ai);

        auto initialContent = PlayerbotPve::CapturePveContent(*_instance);
        ASSERT_TRUE(initialContent);
        auto firstGoal = PlayerbotPve::SelectPveRaidGoal(*initialContent, difficulty);
        EXPECT_EQ(firstGoal.State, PlayerbotPve::PveObjectiveState::Pending);
        EXPECT_EQ(firstGoal.Symbol, "BOSS_NORTHREND_BEASTS");
        EXPECT_FALSE(firstGoal.InProgress);

        // instance_trial_of_the_crusader.cpp releases Icehowl by summon. Supply the encounter
        // position and state explicitly, without playing Tirion's timed introduction.
        Position const center(Tocr::CenterX, Tocr::CenterY, Tocr::CenterZ, 0.0f);
        auto* ice = _map->SummonCreature(34797, center, nullptr, 60000);
        ASSERT_TRUE(ice);
        _ownedSummons.push_back(ice->GetGUID());
        ASSERT_EQ(_instance->GetCreature(8), ice);
        ASSERT_TRUE(ice->AI());
        ASSERT_EQ(ice->GetScriptName(), "boss_icehowl");
        ASSERT_TRUE(ice->HasReactState(REACT_PASSIVE));
        ASSERT_EQ(ice->GetDisplayId(), 21601u);

        auto native = [&](uint32 spell) { return sSpellMgr->GetSpellIdForDifficulty(spell, ice); };
        EXPECT_EQ(native(66331), Tocr::Impale[difficulty]);
        EXPECT_EQ(native(66823), Tocr::Toxin[difficulty]);
        auto const* bile = sSpellMgr->GetSpellInfo(66869);
        ASSERT_TRUE(bile);
        ASSERT_EQ(bile->Effects[EFFECT_0].TriggerSpell, 66870u);
        EXPECT_EQ(native(bile->Effects[EFFECT_0].TriggerSpell), Tocr::Pulse[difficulty]);
        auto const& demon = Tocr::Demon[difficulty];
        EXPECT_EQ(native(66532), demon.Fireball);
        EXPECT_EQ(native(66237), demon.Incinerate);
        EXPECT_EQ(native(66228), demon.Power);
        EXPECT_EQ(native(66197), demon.Warning);
        EXPECT_EQ(native(66199), demon.Trail);
        EXPECT_EQ(native(66334), demon.Kiss);
        auto const* absorb = sSpellMgr->GetSpellInfo(demon.Incinerate);
        ASSERT_TRUE(absorb);
        EXPECT_EQ(absorb->Effects[EFFECT_0].ApplyAuraName, SPELL_AURA_SCHOOL_HEAL_ABSORB);
        auto const* impale = sSpellMgr->GetSpellInfo(Tocr::Impale[difficulty]);
        ASSERT_TRUE(impale);
        EXPECT_EQ(impale->Effects[EFFECT_1].ApplyAuraName, SPELL_AURA_PERIODIC_DAMAGE);

        ASSERT_TRUE(ice->GetCombatManager().SetInCombatWith(_player));
        ASSERT_FALSE(ice->GetVictim());
        TocrChargeTrigger charge(ai);
        TocrDodgeAction dodge(ai);
        EXPECT_FALSE(charge.IsActive());
        // boss_northrend_beasts.cpp uses a 20s 35062 TempSummon at the gaze target.
        auto summonMark = [&](Creature* owner)
        {
            auto* mark = owner->SummonCreature(35062, *human, TEMPSUMMON_TIMED_DESPAWN, 20000);
            if (mark)
                _ownedSummons.insert(_ownedSummons.begin(), mark->GetGUID());
            return mark;
        };
        ai->ChangeStrategy("-stay", BOT_STATE_COMBAT);
        ai->ChangeStrategy("-stay", BOT_STATE_NON_COMBAT);
        auto* mark = summonMark(ice);
        ASSERT_TRUE(mark);
        ASSERT_EQ(mark->GetSummonerGUID(), ice->GetGUID());
        EXPECT_FALSE(charge.IsActive());
        _instance->SetBossState(0, NOT_STARTED);
        ASSERT_TRUE(_instance->SetBossState(0, IN_PROGRESS));
        ASSERT_TRUE(charge.IsActive());
        ASSERT_TRUE(dodge.isUseful());
        ai->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);
        ASSERT_TRUE(ai->HasStrategy("stay", BOT_STATE_NON_COMBAT));
        EXPECT_FALSE(charge.IsActive());
        EXPECT_FALSE(dodge.isUseful());
        ai->ChangeStrategy("-stay", BOT_STATE_NON_COMBAT);
        ASSERT_TRUE(charge.IsActive());
        human->Relocate(Tocr::CenterX, Tocr::CenterY + 20.0f, Tocr::CenterZ);
        EXPECT_TRUE(charge.IsActive());  // The recorded mark, not the current human position.
        mark->SetPhaseMask(2, false);
        EXPECT_FALSE(dodge.isUseful());
        mark->SetPhaseMask(1, false);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(charge.IsActive());
        EXPECT_FALSE(dodge.isUseful());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _player->AddUnitState(UNIT_STATE_ROOT);
        EXPECT_FALSE(charge.IsActive());
        _player->ClearUnitState(UNIT_STATE_ROOT);
        ASSERT_TRUE(charge.IsActive());
        auto* second = summonMark(ice);
        ASSERT_TRUE(second);
        EXPECT_FALSE(charge.IsActive());
        second->SetPhaseMask(2, false);
        EXPECT_TRUE(charge.IsActive());
        _player->Relocate(Tocr::CenterX + 20.0f, Tocr::CenterY + 16.0f, Tocr::CenterZ);
        EXPECT_FALSE(charge.IsActive());
        EXPECT_FALSE(dodge.isUseful());
        EXPECT_EQ(_instance->GetBossState(0), IN_PROGRESS);
    }

    void CheckNativeNexus(std::uint8_t difficulty)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"));
        if (!sCreatureAIRegistry->HasItem("AggressorAI"))
            std::make_unique<CreatureAIFactory<AggressorAI>>("AggressorAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("SmartAI"))
            std::make_unique<CreatureAIFactory<SmartAI>>("SmartAI").release()->RegisterSelf();
        if (!sGameObjectAIRegistry->HasItem("SmartGameObjectAI"))
            std::make_unique<GameObjectAIFactory<SmartGameObjectAI>>("SmartGameObjectAI").release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(RANDOM_MOTION_TYPE))
            std::make_unique<MovementGeneratorFactory<RandomMovementGenerator<Creature>>>(RANDOM_MOTION_TYPE)
                .release()
                ->RegisterSelf();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        sObjectMgr->LoadGameObjectTemplate();
        sObjectMgr->LoadGameObjectTemplateAddons();
        ASSERT_TRUE(sObjectMgr->GetAllCreatureData().empty());
        ASSERT_TRUE(sObjectMgr->GetAllGOData().empty());
        sObjectMgr->LoadCreatures();
        NativeUkPopulation scene;
        for (auto const& [spawn, data] : sObjectMgr->GetAllCreatureData())
            scene.Spawns.push_back(spawn);
        struct Spheres
        {
            std::vector<std::unique_ptr<GameObject>> Objects;
            std::vector<std::uint32_t> Spawns;
            ~Spheres()
            {
                for (auto& go : Objects)
                {
                    go->CleanupsBeforeDelete();
                    if (go->IsInWorld())
                        go->RemoveFromWorld();
                    if (go->IsInGrid())
                        go->RemoveFromGrid();
                    go->ResetMap();
                }
                Objects.clear();
                for (auto spawn : Spawns)
                    sObjectMgr->DeleteGOData(spawn);
            }
        } spheres;
        sObjectMgr->LoadGameobjects();
        for (auto const& [spawn, data] : sObjectMgr->GetAllGOData())
            spheres.Spawns.push_back(spawn);
        ASSERT_EQ(spheres.Spawns.size(), 3u);
        sSmartScriptMgr->LoadSmartAIFromDB();
        _base = std::make_unique<Map>(576, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(576, 975760 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_nexus");
        ASSERT_EQ(_map->IsHeroic(), difficulty == DUNGEON_DIFFICULTY_HEROIC);
        auto owned = std::make_unique<Creature>();
        ASSERT_TRUE(owned->LoadCreatureFromDB(126453, _map.get(), false, true));
        auto* boss = owned.get();
        scene.Creatures.push_back(std::move(owned));
        _map->InsertFixtureObject<Creature>(*boss);
        boss->AddToWorld();
        ASSERT_EQ(boss->GetEntry(), 26723u);
        ASSERT_EQ(boss->GetScriptName(), "boss_keristrasza");
        ASSERT_TRUE(boss->AI());
        ASSERT_TRUE(boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE));
        ASSERT_TRUE(boss->HasAura(47854));
        ASSERT_EQ(_instance->GetBossState(3), NOT_STARTED);
        for (std::uint32_t i = 0; i < 3; ++i)
        {
            auto object = std::make_unique<GameObject>();
            ASSERT_TRUE(object->LoadGameObjectFromDB(65547 + i, _map.get(), false));
            auto* go = object.get();
            spheres.Objects.push_back(std::move(object));
            _map->InsertFixtureObject<GameObject>(*go);
            go->AddToWorld();
            go->Update(1);
            ASSERT_TRUE(dynamic_cast<SmartGameObjectAI*>(go->AI()));
            ASSERT_EQ(go->GetEntry(), 188526u + i);
            ASSERT_EQ(go->GetGoType(), GAMEOBJECT_TYPE_GOOBER);
            ASSERT_TRUE(go->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE));
            ASSERT_TRUE(go->HasGameObjectFlag(GO_FLAG_NODESPAWN));
            ASSERT_FLOAT_EQ(go->GetGOInfo()->size, 4.0f);
            ASSERT_EQ(go->GetGOInfo()->GetLockId(), 0u);
            ASSERT_EQ(go->FindNearestCreature(26723, 100.0f), boss);
            ASSERT_NE(_instance->GetBossState(5 + i), DONE);
        }

        // Supply a human session and positions only. No bot authority or path completion is inferred.
        _player = CreateTestPlayer(975770 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        auto position = [&](GameObject& go)
        {
            if (_player->IsInGrid())
                _player->RemoveFromGrid();
            _player->Relocate(go.GetPositionX() + 1, go.GetPositionY(), go.GetPositionZ(), 0);
            _map->InsertFixtureObject<Player>(*_player);
        };
        position(*spheres.Objects.front());
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();
        ASSERT_EQ(_player->GetSession()->GetPlayer(), _player);
        auto click = [&](GameObject& go)
        {
            WorldPacket packet(CMSG_GAMEOBJ_USE, sizeof(std::uint64_t));
            packet << go.GetGUID();
            _player->GetSession()->HandleGameObjectUseOpcode(packet);
        };
        ASSERT_FALSE(spheres.Objects.front()->CanBeUsedDirectlyBy(_player));
        click(*spheres.Objects.front());
        ASSERT_NE(_instance->GetBossState(5), DONE);

        // Only prerequisite boss states are fixture inputs. The GO flags, three orb states and prison
        // come from instance_nexus.cpp, the original SmartAI links and boss_keristrasza.cpp.
        for (std::uint32_t i = 0; i < 3; ++i)
        {
            _instance->SetBossState(i, NOT_STARTED);
            ASSERT_TRUE(_instance->SetBossState(i, DONE));
            for (std::uint32_t j = 0; j < 3; ++j)
                ASSERT_EQ(spheres.Objects[j]->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE), j > i);
        }
        auto const* opening = sSpellMgr->GetSpellInfo(3365);
        ASSERT_TRUE(opening);
        ASSERT_EQ(opening->Effects[0].Effect, SPELL_EFFECT_OPEN_LOCK);
        ASSERT_EQ(opening->Effects[0].TargetA.GetTarget(), TARGET_GAMEOBJECT_TARGET);
        ASSERT_TRUE(_player->addSpell(3365, SPEC_MASK_ALL, true));
        ASSERT_TRUE(_player->HasActiveSpell(3365));
        for (std::uint16_t i = 0; i < 3; ++i)
        {
            auto* go = spheres.Objects[i].get();
            auto content = CapturePveContent(*_instance);
            ASSERT_TRUE(content);
            auto goal = static_cast<std::uint16_t>(4 + i);
            auto expected = SelectPveNexusSphere(*content, difficulty, goal);
            ASSERT_TRUE(expected);
            ASSERT_EQ(expected->Entry, go->GetEntry());
            ASSERT_EQ(expected->Spawn, go->GetSpawnId());
            if (i)
            {
                ASSERT_FALSE(go->IsWithinDistInMap(_player, go->GetInteractionDistance()));
                click(*go);
                ASSERT_NE(_instance->GetBossState(5 + i), DONE);
                position(*go);
            }
            ASSERT_TRUE(_player->CanUseGameObjectNow());
            ASSERT_TRUE(go->IsWithinDistInMap(_player, go->GetInteractionDistance()));
            ASSERT_TRUE(go->CanBeUsedDirectlyBy(_player));
            ASSERT_EQ(go->GetGoState(), GO_STATE_READY);
            ASSERT_EQ(go->getLootState(), GO_READY);
            PveNexusSphereObservation sample{goal,
                                             *expected,
                                             go->GetGUID().GetRawValue(),
                                             _player->GetGUID().GetRawValue(),
                                             _map->GetInstanceId(),
                                             MonotonicNow()};
            PveNexusSphereFacts facts;
            facts.OriginalSelectableGoober = go->isSpawned() && !go->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE);
            facts.FrozenKeristrasza = boss->HasAura(47854) && boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
            facts.DirectUseAvailable = go->CanBeUsedDirectlyBy(_player);
            facts.InReach = go->IsWithinDistInMap(_player, go->GetInteractionDistance());
            ASSERT_FALSE(MatchesPveNexusSphere(*content, difficulty, sample, facts));  // Human session.
            ASSERT_TRUE(facts.OriginalSelectableGoober && facts.FrozenKeristrasza && facts.DirectUseAvailable);
            if (!i)
            {
                // Spell::CheckCast rejects OPEN_LOCK because Data0 is zero.
                ASSERT_EQ(_player->CastSpell(go, 3365, false), SPELL_FAILED_BAD_TARGETS);
                _player->m_Events.Update(25);
                NativeSupportSpellTick::Update(*_player, 25);
                ASSERT_NE(_instance->GetBossState(5), DONE);
                ASSERT_TRUE(boss->HasAura(47854));
            }
            click(*go);
            ASSERT_EQ(_instance->GetBossState(5 + i), DONE);
            EXPECT_EQ(go->GetGoState(), GO_STATE_ACTIVE);
            EXPECT_TRUE(go->HasGameObjectFlag(GO_FLAG_IN_USE));
            EXPECT_FALSE(go->CanBeUsedDirectlyBy(_player));
            EXPECT_EQ(boss->HasAura(47854), i != 2);
            EXPECT_EQ(boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE), i != 2);
            click(*go);
            auto after = CapturePveContent(*_instance);
            ASSERT_TRUE(after);
            EXPECT_FALSE(SelectPveNexusSphere(*after, difficulty, goal));
            EXPECT_EQ(SelectPveDungeonEncounterGoal(*after, difficulty).Goal, goal + 1u);
        }
        EXPECT_TRUE(boss->IsAlive());
        EXPECT_EQ(_instance->GetBossState(3), NOT_STARTED);
    }

    void CheckNativeHor(std::uint8_t difficulty)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"));
        if (!sCreatureAIRegistry->HasItem("AggressorAI"))
            std::make_unique<CreatureAIFactory<AggressorAI>>("AggressorAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        ASSERT_TRUE(sObjectMgr->GetAllCreatureData().empty());
        sObjectMgr->LoadCreatures();
        NativeUkPopulation scene;  // Reuse RAII, not the UK population selector.
        for (auto const& [spawn, data] : sObjectMgr->GetAllCreatureData())
            scene.Spawns.push_back(spawn);
        _base = std::make_unique<Map>(668, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(668, 976680 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_halls_of_reflection");
        ASSERT_EQ(_instance->GetData(HoRWave::WaveNumber), 0u);
        ASSERT_FALSE(_instance->IsEncounterInProgress());
        for (auto spawn : {1971983u, 1971984u})
        {
            auto const* data = sObjectMgr->GetCreatureData(spawn);
            ASSERT_TRUE(data);
            ASSERT_EQ(data->mapid, 668u);
            ASSERT_EQ(data->spawnMask, 3u);
            ASSERT_EQ(data->id, spawn == 1971983 ? HoRWave::Falric : HoRWave::Marwyn);
            auto owned = std::make_unique<Creature>();
            ASSERT_TRUE(owned->LoadCreatureFromDB(spawn, _map.get(), false, true)) << spawn;
            auto* boss = owned.get();
            scene.Creatures.push_back(std::move(owned));
            _map->InsertFixtureObject<Creature>(*boss);
            boss->AddToWorld();
            ASSERT_TRUE(boss->AI());
            EXPECT_EQ(boss->GetScriptName(), spawn == 1971983 ? "boss_falric" : "boss_marwyn");
            EXPECT_EQ(_instance->GetGuidData(spawn - 1971983), boss->GetGUID());
            EXPECT_FALSE(boss->IsVisible());
            EXPECT_TRUE(boss->IsImmuneToPC());
        }
        auto content = CapturePveContent(*_instance);
        ASSERT_TRUE(content);
        // No escape has run. The untouched but registered LK slot must not hide a known Falric.
        ASSERT_EQ(_instance->GetBossState(2), TO_BE_DECIDED);
        EXPECT_EQ(SelectPveDungeonEncounterGoal(*content, difficulty).Goal, 1u);
        for (std::uint16_t goal : {1, 2})
        {
            auto anchors = ObservePveDungeonGoalAnchors(*_map, 1, goal, 1);
            ASSERT_TRUE(anchors);
            ASSERT_EQ(anchors->size(), 1u);
            EXPECT_EQ(anchors->front().Guid, _instance->GetGuidData(goal - 1).GetRawValue());
            EXPECT_FALSE(anchors->front().Targetable);  // Hidden and immune until the original wave.
            EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, goal, 2));
        }
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 3, 1));  // No escape actor in this fixture.
        auto* falric = scene.Find(1971983);
        auto* marwyn = scene.Find(1971984);
        ASSERT_TRUE(falric && marwyn);
        bool heroic = difficulty == DUNGEON_DIFFICULTY_HEROIC;
        EXPECT_EQ(_map->IsHeroic(), heroic);
        auto native = [&](uint32 spell) { return sSpellMgr->GetSpellIdForDifficulty(spell, marwyn); };
        auto* mending = sSpellMgr->GetSpellInfo(native(72322));
        auto* volley = sSpellMgr->GetSpellInfo(native(70145));
        auto* shoot = sSpellMgr->GetSpellInfo(native(72208));
        auto* doom = sSpellMgr->GetSpellInfo(native(70144));
        auto* spray = sSpellMgr->GetSpellInfo(native(70176));
        ASSERT_TRUE(mending && volley && shoot && doom && spray);
        EXPECT_TRUE(InterruptibleCreatureSpell(*mending, false));
        EXPECT_TRUE(InterruptibleCreatureSpell(*volley, false));
        EXPECT_FALSE(InterruptibleCreatureSpell(*shoot, false));
        EXPECT_TRUE(mending->HasEffect(SPELL_EFFECT_HEAL));
        EXPECT_EQ(mending->CalcCastTime(), 2500u);
        EXPECT_EQ(volley->CalcCastTime(), 2000u);
        EXPECT_EQ(HoRWave::InterruptRank(38175, mending->Id, heroic), 5u);
        EXPECT_EQ(HoRWave::InterruptRank(HoRWave::Witch, volley->Id, heroic), 4u);
        EXPECT_EQ(HoRWave::InterruptRank(38176, shoot->Id, heroic), 0u);
        EXPECT_EQ(doom->Dispel, DISPEL_CURSE);
        EXPECT_EQ(doom->CalcCastTime(), 0u);
        EXPECT_EQ(doom->Effects[EFFECT_0].Amplitude, 10000u);
        EXPECT_EQ(spray->Dispel, DISPEL_DISEASE);
        EXPECT_EQ(sSpellMgr->GetSpellInfo(69818)->Effects[EFFECT_0].TriggerSpell, 69817u);
        for (auto id : {69817u, 69836u, 69835u})
        {
            auto const& effect = sSpellMgr->GetSpellInfo(id)->Effects[EFFECT_0];
            EXPECT_EQ(effect.Effect, SPELL_EFFECT_SUMMON);
            EXPECT_EQ(effect.MiscValueB, 64);
            EXPECT_EQ(effect.MiscValue, id == 69817 ? 36940 : id == 69836 ? 36941 : 37069);
        }
        auto const* summon = sSummonPropertiesStore.LookupEntry(64);
        ASSERT_TRUE(summon);
        EXPECT_EQ(summon->Category, SUMMON_CATEGORY_WILD);
        EXPECT_EQ(summon->Type, 0u);
        EXPECT_EQ(summon->Flags, 0u);
        auto const* horror = sSpellMgr->GetSpellInfo(native(72435));
        auto const* well = sSpellMgr->GetSpellInfo(72362);
        ASSERT_TRUE(horror && well);
        EXPECT_EQ(horror->Id, heroic ? 72452u : 72435u);
        EXPECT_FLOAT_EQ(horror->Effects[EFFECT_0].CalcRadius(), 200.0f);
        EXPECT_FLOAT_EQ(horror->Effects[EFFECT_1].CalcRadius(), 200.0f);
        EXPECT_FLOAT_EQ(well->Effects[EFFECT_0].CalcRadius(), 3.0f);
        EXPECT_EQ(well->Effects[EFFECT_0].Amplitude, 2000u);
        EXPECT_EQ(well->GetDuration(), 8000);
        auto curse = native(well->Effects[EFFECT_0].TriggerSpell);
        ASSERT_EQ(curse, heroic ? 72450u : 72383u);
        ASSERT_EQ(sSpellMgr->GetSpellInfo(curse)->Dispel, DISPEL_CURSE);
        auto shared = native(72368);
        ASSERT_EQ(shared, heroic ? 72369u : 72368u);
        auto scripts = sObjectMgr->GetSpellScriptsBounds(shared);
        ASSERT_NE(scripts.first, scripts.second);
        auto scriptId = sObjectMgr->GetScriptId("spell_hor_shared_suffering_aura");
        ASSERT_NE(scriptId, 0u);
        EXPECT_TRUE(
            std::any_of(scripts.first, scripts.second, [&](auto const& row) { return row.second == scriptId; }));
        ASSERT_TRUE(ScriptRegistry<SpellScriptLoader>::GetScriptById(scriptId));

        // Supplied aura applications on an actual player, without forcing a wave,
        // starting a fight, editing immunities or awarding any completion.
        _player = CreateTestPlayer(976690 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(70000);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _player->Relocate(marwyn->GetPositionX() + 3, marwyn->GetPositionY(), marwyn->GetPositionZ(), 0);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _player->GetMotionMaster()->Initialize();

        EXPECT_FALSE(HoRNative::Despair(*_player, *falric));
        ASSERT_TRUE(marwyn->AddAura(72426, _player));
        EXPECT_FALSE(HoRNative::Despair(*_player, *falric));
        _player->RemoveAurasDueToSpell(72426);
        ASSERT_TRUE(falric->AddAura(72426, _player));
        auto* despair = HoRNative::Despair(*_player, *falric);
        ASSERT_TRUE(despair);
        EXPECT_EQ(despair->GetDuration(), 6000);
        EXPECT_EQ(despair->GetSpellInfo()->Effects[EFFECT_0].Amplitude, 6000u);
        _player->RemoveAurasDueToSpellByDispel(72426, 527, falric->GetGUID(), _player);
        EXPECT_FALSE(HoRNative::Despair(*_player, *falric));
        EXPECT_FALSE(_player->HasAura(72428));

        NativeEncounterCastHook::SharedDischarges.clear();
        ASSERT_TRUE(falric->AddAura(shared, _player));
        EXPECT_FALSE(HoRNative::Shared(*_player, *marwyn));
        EXPECT_EQ(HoRNative::BossPressure(*_player, *marwyn, false), 0u);
        _player->RemoveAurasDueToSpell(shared);
        ASSERT_TRUE(marwyn->AddAura(shared, _player));
        EXPECT_TRUE(HoRNative::Shared(*_player, *marwyn));
        EXPECT_EQ(HoRNative::BossPressure(*_player, *marwyn, false), 3u);
        EXPECT_EQ(HoRNative::BossPressure(*_player, *marwyn, true), 0u);
        EXPECT_EQ(_player->GetHealth(), 70000u);
        _player->RemoveAurasDueToSpell(shared);
        // SpellAuras.cpp handles remaining ticks on early removal, targeting the caster.
        auto& discharge = NativeEncounterCastHook::SharedDischarges;
        auto nativeRequest = std::pair{marwyn->GetGUID(), marwyn->GetGUID()};
        auto scriptRequest = std::pair{marwyn->GetGUID(), _player->GetGUID()};
        ASSERT_EQ(discharge.size(), 1u);
        EXPECT_EQ(discharge.front(), nativeRequest);
        discharge.clear();
        ASSERT_TRUE(marwyn->AddAura(shared, _player));
        // Use the native dispel-removal path as a controlled negative control.
        // CanPrepare observes the actual linked 72373 request; this is not a hit assertion.
        _player->RemoveAurasDueToSpellByDispel(shared, 527, marwyn->GetGUID(), _player);
        EXPECT_FALSE(HoRNative::Shared(*_player, *marwyn));
        // The boss script additionally targets the dispelled player. Callback order is irrelevant.
        ASSERT_EQ(discharge.size(), 2u);
        EXPECT_EQ(std::count(discharge.begin(), discharge.end(), nativeRequest), 1);
        EXPECT_EQ(std::count(discharge.begin(), discharge.end(), scriptRequest), 1);
        RecordProperty("native_hor_early_dispel_requests", static_cast<int>(discharge.size()));
        discharge.clear();
        EXPECT_NE(_instance->GetBossState(0), DONE);
        EXPECT_NE(_instance->GetBossState(1), DONE);
        RecordProperty("native_hor_supplied_auras", 1);
        RecordProperty("native_hor_boss_clears", 0);
    }

    void CheckNativePosSources(std::uint8_t difficulty, bool brand = false)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_POS_SOURCE_TEST"));
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("AggressorAI"))
            std::make_unique<CreatureAIFactory<AggressorAI>>("AggressorAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadEquipmentTemplates();
        ASSERT_TRUE(sObjectMgr->GetAllCreatureData().empty());
        sObjectMgr->LoadCreatures();
        NativeUkPopulation scene;  // Existing native creature/map cleanup, not a UK population claim.
        for (auto const& [spawn, data] : sObjectMgr->GetAllCreatureData())
            scene.Spawns.push_back(spawn);
        auto const* nativeIck = sObjectMgr->GetCreatureData(202042);
        ASSERT_TRUE(nativeIck);
        ASSERT_EQ(nativeIck->id, 36476u);
        ASSERT_EQ(nativeIck->mapid, 658u);
        _base = std::make_unique<Map>(658, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(658, 960658 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_pit_of_saron");
        _player = CreateTestPlayer(960658 + difficulty);
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        // Original Player::LoadFromDB requires this flag. ForceInitValues does not perform native login.
        _player->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);  // Explicit controlled observer capacity; no full-fight claim.
        _player->SetHealth(100000);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _player->Relocate(nativeIck->posX + 3.0f, nativeIck->posY, nativeIck->posZ, 0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _supportPlayers.push_back(_player);
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        _player->SetGroup(_supportGroup.get(), 0);
        sPlayerbotsMgr.AddPlayerbotData(_player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
        auto* ai = _supportAis.back().get();
        ASSERT_TRUE(ai);
        IckAndKrickTrigger ickTrigger(ai);
        TyrannusTrigger tyrannusTrigger(ai);
        EXPECT_FALSE(ickTrigger.IsActive());
        EXPECT_FALSE(tyrannusTrigger.IsActive());
        auto ickOwner = std::make_unique<Creature>();
        ASSERT_TRUE(ickOwner->LoadCreatureFromDB(202042, _map.get(), false, true));
        auto* ick = ickOwner.get();
        scene.Creatures.push_back(std::move(ickOwner));
        _map->InsertFixtureObject<Creature>(*ick);
        ick->AddToWorld();
        ASSERT_EQ(ick->GetScriptName(), "boss_ick");
        auto anchors = ObservePveDungeonGoalAnchors(*_map, 1, 2, 1);
        ASSERT_TRUE(anchors);
        ASSERT_EQ(anchors->size(), 1u);
        EXPECT_EQ(anchors->front().Guid, ick->GetGUID().GetRawValue());
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 2, 2));
        ASSERT_TRUE(ick->GetVehicleKit());  // Actual native Vehicle522 and its original DBC seats.
        EXPECT_FALSE(ickTrigger.IsActive());
        ick->GetThreatMgr().AddThreat(_player, 100.0f);  // Explicit native threat input, not autonomous engagement.
        ASSERT_EQ(FindPitOfSaronThreatTarget(_player, NPC_ICK), ick);
        EXPECT_TRUE(ickTrigger.IsActive());
        ick->SetName("Localized Ick");
        EXPECT_TRUE(ickTrigger.IsActive());
        ick->SetPhaseMask(2, false);
        EXPECT_FALSE(ickTrigger.IsActive());
        ick->SetPhaseMask(1, false);
        ick->GetThreatMgr().ClearThreat(_player);
        EXPECT_FALSE(ickTrigger.IsActive());
        auto tyrannusOwner = std::make_unique<Creature>();
        // Controlled placement at the original start-fight exit. The RP/vehicle event chain is not supplied as success.
        ASSERT_TRUE(tyrannusOwner->Create(_map->GenerateLowGuid<HighGuid::Unit>(), _map.get(), 1, NPC_TYRANNUS, 0,
                                          1023.46f, 159.12f, 628.2f, 5.23f));
        auto* tyrannus = tyrannusOwner.get();
        scene.Creatures.push_back(std::move(tyrannusOwner));
        _map->InsertFixtureObject<Creature>(*tyrannus);
        tyrannus->AddToWorld();  // Original OnCreatureCreate registers the actual instance GUID15.
        ASSERT_EQ(tyrannus->GetScriptName(), "boss_tyrannus");
        // The script GUID alone cannot turn the fixture's directly placed actor into a
        // vehicle accessory. Rimefang and its native summoner relationship are absent.
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 3, 1));
        ASSERT_EQ(_instance->GetGuidData(15), tyrannus->GetGUID());
        ASSERT_TRUE(tyrannus->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE));
        tyrannus->GetThreatMgr().AddThreat(_player, 100.0f);
        EXPECT_FALSE(tyrannusTrigger.IsActive());
        _player->Relocate(1020.46f, 159.12f, 628.2f, 0.0f);  // Controlled source-only scene placement.
        tyrannus->AI()->DoAction(1);  // Original ACTION_START_TYRANNUS_FIGHT, no direct flag removal or supplied heal.
        ASSERT_FALSE(tyrannus->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE));
        ASSERT_TRUE(tyrannus->IsImmuneToNPC());  // Preserve the original boss immunity, test a real player source.
        ASSERT_TRUE(_player->IsValidAttackTarget(tyrannus));
        tyrannus->GetThreatMgr().AddThreat(_player, 100.0f);
        ASSERT_EQ(FindPitOfSaronThreatTarget(_player, NPC_TYRANNUS), tyrannus);
        EXPECT_TRUE(tyrannusTrigger.IsActive());
        tyrannus->SetName("Localized Tyrannus");
        EXPECT_TRUE(tyrannusTrigger.IsActive());
        tyrannus->SetPhaseMask(2, false);
        EXPECT_FALSE(tyrannusTrigger.IsActive());
        tyrannus->SetPhaseMask(1, false);
        tyrannus->GetThreatMgr().ClearThreat(_player);
        EXPECT_FALSE(tyrannusTrigger.IsActive());
        if (brand)
            ASSERT_NO_FATAL_FAILURE(CheckNativePosBrandProc(*tyrannus));
        RecordProperty("native_pos_original_instance_sources", 1);
        RecordProperty("native_pos_supplied_start_action", 1);
        RecordProperty("native_pos_supplied_lethal_damage", 0);
    }

    void CheckNativeUkSkeletons(PlayerbotAI* ai, Creature* boss)
    {
        ASSERT_EQ(_supportPlayers.size(), 5u);
        auto* healer = _supportPlayers[1];
        healer->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        for (auto* player : _supportPlayers)
        {
            player->Relocate(156.2f, 259.1f, 42.9f, 0.0f);
            player->GetMotionMaster()->Initialize();
            _supportGroup->SetLfgRoles(player->GetGUID(), player == _player  ? lfg::PLAYER_ROLE_TANK
                                                          : player == healer ? lfg::PLAYER_ROLE_HEALER
                                                                             : lfg::PLAYER_ROLE_DAMAGE);
        }
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy("+tank", BOT_STATE_COMBAT);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        ASSERT_TRUE(_player->addSpell(56222, SPEC_MASK_ALL, true));
        auto* action = ai->GetAiObjectContext()->GetAction("uk skeleton pickup");
        ASSERT_TRUE(dynamic_cast<UkSkeletonPickupAction*>(action));
        auto* trigger = ai->GetAiObjectContext()->GetTrigger("uk loose skeleton");
        ASSERT_TRUE(trigger);
        auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
        // TempSummon::UnSummon notifies its live owner. Drain this wave before the outer
        // scene destroys the boss, also on a fatal gtest assertion inside this helper.
        std::list<Creature*> wave;
        struct WaveCleanup
        {
            std::function<void()> Restore;
            ~WaveCleanup() { Restore(); }
        } cleanup{[&]
                  {
                      _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                      current->Set(nullptr);
                      for (auto* skeleton : wave)
                      {
                          skeleton->InterruptNonMeleeSpells(true);
                          skeleton->AttackStop();
                          skeleton->GetCombatManager().EndAllCombat();
                          if (auto* summon = skeleton->ToTempSummon())
                              summon->UnSummon();
                      }
                      _map->RemoveAllObjectsInRemoveList();
                  }};
        current->Set(boss);
        boss->SetFullHealth();
        ASSERT_TRUE(IsPveUkPrinceSource(*boss, 1));
        EXPECT_FALSE(IsPveUkPrinceSource(*boss, 2));
        auto shadow = ObservePveUkPrinceBolt(*boss, *_player);
        ASSERT_TRUE(shadow);
        EXPECT_EQ(shadow->Spell, _map->IsHeroic() ? 59389u : 43667u);
        EXPECT_GT(shadow->Taken[1], 0u);
        boss->EngageWithTarget(_player);
        ASSERT_EQ(_instance->GetBossState(0), IN_PROGRESS);
        EXPECT_FALSE(IsPveUkPrinceSource(*boss, 1));
        EXPECT_FALSE(ObservePveUkPrinceBolt(*boss, *_player));
        ASSERT_EQ(FindUtgardeKeepThreatTarget(_player, 23953), boss);
        EXPECT_FALSE(trigger->IsActive());

        // Execute boss_keleseth's 4s AddEventAtOffset, not a fixture-created skeleton.
        boss->m_Events.Update(4000);
        _player->GetCreatureListWithEntryInGrid(wave, 23970, 30.0f);
        ASSERT_EQ(wave.size(), 5u);
        for (auto* skeleton : wave)
        {
            ASSERT_TRUE(skeleton->ToTempSummon());
            ASSERT_EQ(skeleton->ToTempSummon()->GetSummonerGUID(), boss->GetGUID());
            ASSERT_EQ(skeleton->GetScriptName(), "npc_vrykul_skeleton");
            ASSERT_TRUE(skeleton->AI());
            skeleton->GetThreatMgr().AddThreat(_player, 100.0f);
            skeleton->AI()->AttackStart(_player);
            ASSERT_EQ(skeleton->GetVictim(), _player);
        }
        EXPECT_FALSE(action->GetTarget());
        auto* loose = wave.front();
        auto* other = wave.back();
        // CreatureAI::UpdateVictim reads ThreatManager's cached selection. This fixture
        // drives UpdateAI without Creature::Update, so also run the native threat tick.
        auto raiseThreat = [](Creature* skeleton, Player* victim, float amount)
        {
            auto& threat = skeleton->GetThreatMgr();
            threat.AddThreat(victim, amount);
            threat.Update(ThreatManager::THREAT_UPDATE_INTERVAL);
            ASSERT_EQ(threat.GetCurrentVictim(), victim);
            skeleton->AI()->UpdateAI(25);
            ASSERT_EQ(skeleton->GetVictim(), victim);
        };
        ASSERT_NO_FATAL_FAILURE(raiseThreat(other, _supportPlayers[2], 500.0f));
        ASSERT_EQ(action->GetTarget(), other);
        ASSERT_NO_FATAL_FAILURE(raiseThreat(loose, healer, 500.0f));
        ASSERT_EQ(action->GetTarget(), loose);
        EXPECT_TRUE(trigger->IsActive());
        EXPECT_EQ(action->GetSupportSpellId(), 56222u);
        EXPECT_EQ(current->Get(), boss);
        ASSERT_NO_FATAL_FAILURE(raiseThreat(other, _player, 1000.0f));
        auto* order = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
        order->Set({boss->GetGUID()});
        EXPECT_FALSE(action->Execute(Event{}));
        order->Reset();
        EXPECT_EQ(action->GetTarget(), loose);

        // Only threat and lethal input are supplied. Native UpdateAI runs the original
        // repeated feign/rise/rearm events. No direct flag writes or artificial revival.
        for (unsigned cycle = 0; cycle < 2; ++cycle)
        {
            Unit::DealDamage(_player, loose, loose->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            ASSERT_TRUE(loose->IsAlive());
            ASSERT_TRUE(loose->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH));
            EXPECT_FALSE(action->Execute(Event{}));
            for (unsigned tick = 0; tick < 479; ++tick)
                loose->AI()->UpdateAI(25);
            ASSERT_TRUE(loose->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH));
            // A simultaneous Decrepify event may consume the first due slot.
            for (unsigned tick = 0; tick < 4 && loose->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH); ++tick)
                loose->AI()->UpdateAI(25);
            ASSERT_FALSE(loose->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH));
            ASSERT_TRUE(loose->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE));
            EXPECT_FALSE(action->GetTarget());
            for (unsigned tick = 0; tick < 119; ++tick)
                loose->AI()->UpdateAI(25);
            EXPECT_FALSE(action->GetTarget());
            loose->AI()->UpdateAI(25);
            ASSERT_FALSE(loose->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE));
            ASSERT_EQ(loose->GetVictim(), healer);
            EXPECT_EQ(action->GetTarget(), loose);
            EXPECT_EQ(current->Get(), boss);
        }
        _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(action->GetTarget());
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        struct SightScope
        {
            float Before = sPlayerbotAIConfig.SightDistance;
            ~SightScope() { sPlayerbotAIConfig.SightDistance = Before; }
        } sight;
        sPlayerbotAIConfig.SightDistance = 60.0f;
        _player->setPowerType(POWER_RUNIC_POWER);
        _player->SetMaxPower(POWER_RUNIC_POWER, 1000);
        ASSERT_FALSE(loose->IsImmunedToSpell(sSpellMgr->GetSpellInfo(56222)));
        _player->m_modSpellHitChance = 17.0f;
        _player->SetFacingToObject(loose);
        _player->SetSelection(boss->GetGUID());
        auto& threat = loose->GetThreatMgr();
        auto prior = threat.GetThreat(healer, true);
        ASSERT_GT(prior, threat.GetThreat(_player, true));
        ASSERT_EQ(action->GetTarget(), loose);
        ASSERT_TRUE(action->isPossible());
        ASSERT_TRUE(action->Execute(Event{}));
        _player->m_Events.Update(1);
        NativeSupportSpellTick::Update(*_player, 1);
        ASSERT_TRUE(loose->HasAura(56222, _player->GetGUID()));
        EXPECT_FALSE(other->HasAura(56222, _player->GetGUID()));
        EXPECT_EQ(threat.GetCurrentVictim(), _player);
        EXPECT_GE(threat.GetThreat(_player, true), prior);
        EXPECT_EQ(threat.GetThreat(healer, true), prior);
        EXPECT_EQ(_player->GetTarget(), boss->GetGUID());
        EXPECT_EQ(current->Get(), boss);
        EXPECT_FALSE(action->GetTarget());
        EXPECT_GT(_player->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(56222)), 0u);
        RecordProperty("native_skeleton_pickup_spell", 56222);
    }

    void CheckNativeUkDalronnWave(PlayerbotAI* ai, Creature* dalronn, Creature* skarvald)
    {
        auto* tank = _supportPlayers[2];
        auto* healer = _supportPlayers[4];
        auto* human = _supportPlayers[1];
        auto* tankAi = sPlayerbotsMgr.GetLifecycleAI(tank);
        auto* other = sPlayerbotsMgr.GetLifecycleAI(_supportPlayers[3]);
        ASSERT_TRUE(tankAi && other);
        ASSERT_EQ(tank->getClass(), CLASS_WARRIOR);
        tankAi->ClearStrategies(BOT_STATE_COMBAT);
        tankAi->ChangeStrategy("+tank", BOT_STATE_COMBAT);
        ASSERT_TRUE(tank->addSpell(355, SPEC_MASK_ALL, true));
        auto* pickup = tankAi->GetAiObjectContext()->GetAction("uk skeleton pickup");
        ASSERT_TRUE(dynamic_cast<UkSkeletonPickupAction*>(pickup));
        EXPECT_FALSE(pickup->GetTarget());
        auto* order = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
        auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
        std::list<Creature*> wave;
        struct Cleanup
        {
            std::function<void()> Restore;
            ~Cleanup() { Restore(); }
        } cleanup{[&]
                  {
                      order->Reset();
                      current->Set(nullptr);
                      _player->AttackStop();
                      for (auto* add : wave)
                      {
                          add->InterruptNonMeleeSpells(true);
                          add->AttackStop();
                          add->GetCombatManager().EndAllCombat();
                          if (auto* summon = add->ToTempSummon())
                              summon->UnSummon();
                      }
                      _map->RemoveAllObjectsInRemoveList();
                  }};
        // Supply the native summon cast, not the event timer. The paired
        // Original DBC property 61 becomes 64 in SpellInfoCorrections.
        for (auto spell : {52611u, 52612u})
        {
            auto* info = sSpellMgr->GetSpellInfo(spell);
            ASSERT_TRUE(info);
            EXPECT_EQ(info->Effects[0].MiscValueB, 64);
            EXPECT_EQ(info->Effects[0].MiscValue, 28878);
        }
        dalronn->CastSpell(static_cast<Unit*>(nullptr), 52611, true);
        dalronn->m_Events.Update(1);
        dalronn->GetCreatureListWithEntryInGrid(wave, 28878, 20.0f);
        ASSERT_EQ(wave.size(), 2u);
        for (auto* add : wave)
        {
            auto* summon = add->ToTempSummon();
            ASSERT_TRUE(summon);
            EXPECT_EQ(summon->GetSummonerGUID(), dalronn->GetGUID());
            EXPECT_EQ(summon->GetSummonType(), TEMPSUMMON_TIMED_DESPAWN);
            EXPECT_GT(summon->GetTimer(), 0u);
            EXPECT_LE(summon->GetTimer(), 120000u);
            EXPECT_FALSE(add->GetOwnerGUID());
            EXPECT_FALSE(add->HasUnitTypeMask(UNIT_MASK_GUARDIAN));
            EXPECT_EQ(add->GetUInt32Value(UNIT_CREATED_BY_SPELL), 0u);
        }
        auto focus = [](Creature* add, Player* victim, float amount)
        {
            add->AttackStop();
            add->GetThreatMgr().AddThreat(victim, amount);
            add->GetThreatMgr().Update(ThreatManager::THREAT_UPDATE_INTERVAL);
            add->AI()->AttackStart(victim);
            ASSERT_EQ(add->GetVictim(), victim);
        };
        auto* first = wave.front();
        auto* second = wave.back();
        ASSERT_NO_FATAL_FAILURE(focus(first, human, 500.0f));
        ASSERT_NO_FATAL_FAILURE(focus(second, healer, 500.0f));
        EXPECT_EQ(pickup->GetTarget(), second);
        EXPECT_EQ(pickup->GetSupportSpellId(), 355u);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(ai), second);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), skarvald);
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(sPlayerbotsMgr.GetLifecycleAI(human)));
        EXPECT_EQ(human->GetVictim(), skarvald);
        order->Set({skarvald->GetGUID()});
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(ai));
        order->Reset();
        auto* attack = ai->GetAiObjectContext()->GetAction("attack dalronn");
        ASSERT_TRUE(attack);
        ASSERT_TRUE(attack->Execute(Event{}));
        EXPECT_EQ(_player->GetVictim(), second);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(ai), second);
        EXPECT_FALSE(attack->isUseful());
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), skarvald);
        ASSERT_NO_FATAL_FAILURE(focus(second, tank, 2000.0f));
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(ai));
        _player->AttackStop();
        current->Set(nullptr);
        EXPECT_EQ(pickup->GetTarget(), first);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(ai), first);
        ASSERT_NO_FATAL_FAILURE(focus(first, tank, 2000.0f));
        EXPECT_FALSE(pickup->GetTarget());
        EXPECT_EQ(SelectUtgardeKeepPairTarget(ai), skarvald);
        EXPECT_EQ(human->GetVictim(), skarvald);
    }

    void CheckNativeUkPair(PlayerbotAI* ai, std::uint8_t difficulty)
    {
        ASSERT_EQ(_supportPlayers.size(), 5u);
        auto* skarvald = _map->GetCreature(_instance->GetGuidData(6));
        auto* dalronn = _map->GetCreature(_instance->GetGuidData(5));
        ASSERT_TRUE(skarvald && dalronn);
        auto* tank = _supportPlayers[2];
        auto* human = _supportPlayers[1];
        auto* other = sPlayerbotsMgr.GetLifecycleAI(_supportPlayers[3]);
        ASSERT_TRUE(other);
        human->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        for (auto* player : _supportPlayers)
        {
            player->Relocate(skarvald->GetPositionX() + 1.0f, skarvald->GetPositionY(), skarvald->GetPositionZ());
            player->GetMotionMaster()->Initialize();
            _supportGroup->SetLfgRoles(player->GetGUID(), player == tank                 ? lfg::PLAYER_ROLE_TANK
                                                          : player == _supportPlayers[4] ? lfg::PLAYER_ROLE_HEALER
                                                                                         : lfg::PLAYER_ROLE_DAMAGE);
            auto* memberAi = sPlayerbotsMgr.GetLifecycleAI(player);
            ASSERT_TRUE(memberAi);
            memberAi->ClearStrategies(BOT_STATE_COMBAT);
            memberAi->ChangeStrategy("+shadow,+dps assist", BOT_STATE_COMBAT);
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        auto* action = ai->GetAiObjectContext()->GetAction("attack dalronn");
        ASSERT_TRUE(dynamic_cast<AttackDalronnAction*>(action));
        auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
        current->Set(nullptr);
        EXPECT_FALSE(action->GetTarget());
        skarvald->SetFullHealth();
        dalronn->SetFullHealth();
        skarvald->EngageWithTarget(tank);
        ASSERT_EQ(_instance->GetData(1), IN_PROGRESS);
        ASSERT_TRUE(dalronn->IsEngagedBy(tank));
        ASSERT_TRUE(human->Attack(dalronn, true));
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(sPlayerbotsMgr.GetLifecycleAI(human)));
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(sPlayerbotsMgr.GetLifecycleAI(tank)));
        EXPECT_FALSE(SelectUtgardeKeepPairTarget(sPlayerbotsMgr.GetLifecycleAI(_supportPlayers[4])));
        EXPECT_EQ(action->GetTarget(), skarvald);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), dalronn);
        ASSERT_TRUE(human->Attack(skarvald, true));
        EXPECT_EQ(action->GetTarget(), dalronn);
        EXPECT_EQ(human->GetVictim(), skarvald);
        human->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        EXPECT_EQ(action->GetTarget(), skarvald);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(sPlayerbotsMgr.GetLifecycleAI(human)), dalronn);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), dalronn);
        human->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        auto* order = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
        order->Set({skarvald->GetGUID()});
        EXPECT_FALSE(action->Execute(Event{}));
        order->Reset();
        _player->SetHealth(1);
        EXPECT_FALSE(action->GetTarget());
        _player->SetFullHealth();
        skarvald->SetPhaseMask(2, false);
        EXPECT_FALSE(action->Execute(Event{}));
        skarvald->SetPhaseMask(1, false);
        dalronn->SetHealth(dalronn->GetMaxHealth() / 2);
        ASSERT_EQ(action->GetTarget(), skarvald);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), skarvald);
        ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("attack dalronn"), ACTION_RESULT_OK);
        EXPECT_EQ(_player->GetVictim(), skarvald);
        EXPECT_EQ(human->GetVictim(), skarvald);
        for (auto* member : _supportPlayers)
            member->SetPlayerFlag(PLAYER_FLAGS_NO_XP_GAIN);
        if (difficulty == DUNGEON_DIFFICULTY_HEROIC && std::getenv("PLAYERBOTS_NATIVE_UK_PAIR_ADDS_TEST"))
            ASSERT_NO_FATAL_FAILURE(CheckNativeUkDalronnWave(ai, dalronn, skarvald));
        // Deliberate first-death input. The production scripts choose the ghost and keep the encounter active.
        bool const heroic = difficulty == DUNGEON_DIFFICULTY_HEROIC;
        auto* fallen = heroic ? skarvald : dalronn;
        auto* survivor = heroic ? dalronn : skarvald;
        Unit::DealDamage(tank, fallen, fallen->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr,
                         false);
        ASSERT_FALSE(fallen->IsAlive());
        ASSERT_EQ(_instance->GetData(1), IN_PROGRESS);
        auto* ghost = _map->GetCreature(_instance->GetGuidData(heroic ? 8 : 7));
        ASSERT_TRUE(ghost);
        ASSERT_TRUE(ghost->ToTempSummon());
        EXPECT_EQ(ghost->GetEntry(), heroic ? 27390u : 27389u);
        EXPECT_EQ(action->GetTarget(), survivor);
        EXPECT_EQ(SelectUtgardeKeepPairTarget(other), survivor);
        EXPECT_NE(action->GetTarget(), ghost);
        current->Set(nullptr);
        ghost->ToTempSummon()->UnSummon();
        _map->RemoveAllObjectsInRemoveList();
    }

    void CheckUkNativeGoalsAndCombat(std::uint8_t difficulty, std::uint32_t physicalSpell = 0, bool rescueTomb = false,
                                     PartyRecoveryProbe recovery = PartyRecoveryProbe::None, bool ingvarHazards = false)
    {
        struct PhysicalScene
        {
            std::function<void()> Restore;
            ~PhysicalScene()
            {
                if (Restore)
                    Restore();
            }
        } physicalScene;
        if (physicalSpell || recovery == PartyRecoveryProbe::GhostGround ||
            recovery == PartyRecoveryProbe::OwnedGhostGround)
        {
            auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
            ASSERT_TRUE(assets);
            auto previousDirectory = std::filesystem::current_path();
            auto wait = sPlayerbotAIConfig.MaxWaitForMove;
            auto search = sPlayerbotAIConfig.MaxMovementSearchTime;
            auto spline = sPlayerbotAIConfig.DisableMoveSplinePath;
            auto contact = sPlayerbotAIConfig.ContactDistance;
            physicalScene.Restore = [=]
            {
                std::filesystem::current_path(previousDirectory);
                sPlayerbotAIConfig.MaxWaitForMove = wait;
                sPlayerbotAIConfig.MaxMovementSearchTime = search;
                sPlayerbotAIConfig.DisableMoveSplinePath = spline;
                sPlayerbotAIConfig.ContactDistance = contact;
            };
            std::filesystem::current_path(assets);
            ON_CALL(*GetWorldMock(), GetDataPath())
                .WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
            for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
                ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
            // Same configured defaults as production; the isolated fixture does not load module config.
            sPlayerbotAIConfig.MaxWaitForMove = 5000;
            sPlayerbotAIConfig.MaxMovementSearchTime = 3;
            sPlayerbotAIConfig.DisableMoveSplinePath = 0;
            sPlayerbotAIConfig.ContactDistance = 0.45f;
        }
        EnableSupport();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map = std::make_unique<NativeSupportInstanceMap>(574, 960574 + difficulty, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        ASSERT_EQ(_map->GetScriptName(), "instance_utgarde_keep");
        auto content = CapturePveContent(*_instance);
        ASSERT_TRUE(content);
        EXPECT_EQ(SelectPveDungeonEncounterGoal(*content, difficulty).State, PveObjectiveState::Unknown);
        // A fresh BossState stays TO_BE_DECIDED until its actual BossAI Reset initializes it.
        if (!sCreatureAIRegistry->HasItem("NullCreatureAI"))
            std::make_unique<CreatureAIFactory<NullCreatureAI>>("NullCreatureAI").release()->RegisterSelf();
        if (!sCreatureAIRegistry->HasItem("AggressorAI"))
            std::make_unique<CreatureAIFactory<AggressorAI>>("AggressorAI").release()->RegisterSelf();
        struct Scene
        {
            std::vector<std::unique_ptr<Creature>> Creatures;
            std::vector<std::uint32_t> Spawns;
            ~Scene()
            {
                for (auto const& creature : Creatures)
                {
                    creature->CleanupsBeforeDelete();
                    if (creature->IsInWorld())
                        creature->RemoveFromWorld();
                    if (creature->IsInGrid())
                        creature->RemoveFromGrid();
                    creature->ResetMap();
                }
                Creatures.clear();
                for (auto spawn : Spawns)
                    sObjectMgr->DeleteCreatureData(spawn);
            }
        } scene;
        auto data = [&](std::uint32_t spawn, std::uint32_t entry, float x, float y, float z)
        {
            EXPECT_FALSE(sObjectMgr->GetCreatureData(spawn));
            auto& row = sObjectMgr->NewOrExistCreatureData(spawn);
            row.spawnId = spawn;
            row.mapid = 574;
            row.id = entry;
            row.phaseMask = 1;
            row.spawnMask = 3;
            row.posX = x;
            row.posY = y;
            row.posZ = z;
            row.spawntimesecs = 86400;
            row.curhealth = 1;
            scene.Spawns.push_back(spawn);
        };
        // Supplied identity/position inputs from the pinned creature rows; templates/models and the actual
        // UK instance script are loaded from original SQL/DBC. No boss AI combat/clear is claimed.
        data(126025, 23953, 193.121f, 197.492f, 40.815f);
        data(126023, 24200, 109.516f, -33.658f, 118.861f);
        data(126024, 24201, 112.023f, -40.2865f, 118.861f);
        data(126026, 23954, 242.677f, -333.595f, 180.56f);
        auto load = [&](std::uint32_t spawn)
        {
            auto creature = std::make_unique<Creature>();
            if (!creature->LoadCreatureFromDB(spawn, _map.get(), false, true))
                return static_cast<Creature*>(nullptr);
            auto* raw = creature.get();
            scene.Creatures.push_back(std::move(creature));
            _map->InsertFixtureObject<Creature>(*raw);
            raw->AddToWorld();
            return raw;
        };
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 1, 1));
        auto* keleseth = load(126025);
        ASSERT_TRUE(keleseth);
        content = CapturePveContent(*_instance);
        ASSERT_TRUE(content);
        EXPECT_EQ(SelectPveDungeonEncounterGoal(*content, difficulty).Goal, 1u);
        auto observed = ObservePveDungeonGoalAnchors(*_map, 1, 1, 1);
        ASSERT_TRUE(observed);
        ASSERT_EQ(observed->size(), 1u);
        EXPECT_EQ(observed->front().Guid, keleseth->GetGUID().GetRawValue());
        EXPECT_EQ(observed->front().Source.Spawn, 126025u);
        auto x = keleseth->GetPositionX();
        keleseth->Relocate(x + 1.0f, keleseth->GetPositionY(), keleseth->GetPositionZ());
        observed = ObservePveDungeonGoalAnchors(*_map, 1, 1, 1);
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(observed->front().Position[0],
                        x + 1.0f);  // Current native position, not DB home; no patrol execution claim.
        keleseth->SetPhaseMask(2, false);
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 1, 1));
        EXPECT_TRUE(ObservePveDungeonGoalAnchors(*_map, 1, 1, 2));
        keleseth->SetPhaseMask(1, false);
        ASSERT_TRUE(load(126023));
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 2, 1));
        ASSERT_TRUE(load(126024));
        auto pair = ObservePveDungeonGoalAnchors(*_map, 1, 2, 1);
        ASSERT_TRUE(pair);
        ASSERT_EQ(pair->size(), 2u);
        EXPECT_NE((*pair)[0].Guid, (*pair)[1].Guid);
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 2, 2, 1));
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 99, 1));
        auto* ingvar = load(126026);
        ASSERT_TRUE(ingvar);
        ASSERT_GT(ingvar->GetMaxHealth(), 1u);
        ingvar->SetFullHealth();  // Supplied fresh-fixture health before real channel effects; no product healing.
        _player = CreateTestPlayer(960574 + difficulty);
        _player->SetDungeonDifficulty(static_cast<Difficulty>(difficulty));  // Supplied native entry difficulty.
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                              recovery == PartyRecoveryProbe::SkeletonPickup
                                  ? CLASS_DEATH_KNIGHT
                                  : (rescueTomb ? CLASS_PRIEST : CLASS_MAGE));
        if (recovery == PartyRecoveryProbe::SkeletonPickup)
            _player->InitRunes();  // AtExitCombat resets DK rune grace periods.
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        _player->SetLevel(80);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _player->Relocate(ingvar->GetPositionX() + 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        ingvar->SetOrientation(0.0f);
        _map->InsertFixtureObject<Player>(*_player);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _supportPlayers.push_back(_player);
        Player* prisoner = nullptr;
        if (rescueTomb)
        {
            prisoner = CreateTestPlayer(960720 + difficulty);
            prisoner->RemoveFromWorld();
            prisoner->ResetMap();
            prisoner->SetMap(_map.get());
            prisoner->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
            prisoner->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            prisoner->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            prisoner->SetObjectScale(1.0f);
            prisoner->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            prisoner->SetLevel(80);
            prisoner->SetMaxHealth(100000);
            prisoner->SetHealth(100000);
            prisoner->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
            prisoner->Relocate(keleseth->GetPositionX() + 2.0f, keleseth->GetPositionY(), keleseth->GetPositionZ(),
                               0.0f);
            _map->InsertFixtureObject<Player>(*prisoner);
            prisoner->AddToWorld();
            prisoner->GetMapRef().link(_map.get(), prisoner);
            ObjectAccessor::AddObject<Player>(prisoner);
            _supportPlayers.push_back(prisoner);
        }
        if (recovery == PartyRecoveryProbe::OwnedGhostGround || recovery == PartyRecoveryProbe::OwnedRelease ||
            recovery == PartyRecoveryProbe::OwnedDefense || recovery == PartyRecoveryProbe::OwnedTomb ||
            recovery == PartyRecoveryProbe::PairBalance || recovery == PartyRecoveryProbe::SkeletonPickup)
        {
            ASSERT_TRUE(prisoner);
            prisoner->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            for (std::uint32_t index = 2; index < 5; ++index)
            {
                auto* member = CreateTestPlayer(960740 + index);
                member->RemoveFromWorld();
                member->ResetMap();
                member->SetMap(_map.get());
                member->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
                member->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                                     recovery == PartyRecoveryProbe::PairBalance && index == 2 &&
                                             difficulty == DUNGEON_DIFFICULTY_HEROIC &&
                                             std::getenv("PLAYERBOTS_NATIVE_UK_PAIR_ADDS_TEST")
                                         ? CLASS_WARRIOR
                                     : recovery == PartyRecoveryProbe::OwnedDefense && index == 3 ? CLASS_WARRIOR
                                     : recovery == PartyRecoveryProbe::OwnedDefense && index == 4 ? CLASS_MAGE
                                                                                                  : CLASS_PRIEST);
                member->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                member->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                member->SetLevel(80);
                member->SetMaxHealth(100000);
                member->SetHealth(100000);
                member->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                member->Relocate(prisoner->GetPosition());
                _map->InsertFixtureObject<Player>(*member);
                member->AddToWorld();
                member->GetMapRef().link(_map.get(), member);
                ObjectAccessor::AddObject<Player>(member);
                _supportPlayers.push_back(member);
            }
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* player : _supportPlayers)
            player->SetGroup(_supportGroup.get(), 0);
        if (recovery == PartyRecoveryProbe::OwnedGhostGround || recovery == PartyRecoveryProbe::OwnedRelease ||
            recovery == PartyRecoveryProbe::OwnedDefense || recovery == PartyRecoveryProbe::OwnedTomb ||
            recovery == PartyRecoveryProbe::PairBalance || recovery == PartyRecoveryProbe::SkeletonPickup)
            for (auto* member : _supportPlayers)
                if (member != _player)
                {
                    sPlayerbotsMgr.AddPlayerbotData(member, true);
                    _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(member));
                    ASSERT_TRUE(_supportAis.back());
                    SupportExecutionPolicy::Refresh(*_supportAis.back());
                }
        sPlayerbotsMgr.AddPlayerbotData(_player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
        auto* ai = _supportAis.back().get();
        ASSERT_TRUE(ai);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy("+dps assist", BOT_STATE_COMBAT);
        auto* current = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
        ASSERT_TRUE(current);
        current->Set(ingvar);
        if (recovery == PartyRecoveryProbe::SkeletonPickup)
        {
            ASSERT_NO_FATAL_FAILURE(CheckNativeUkSkeletons(ai, keleseth));
            return;
        }
        if (recovery == PartyRecoveryProbe::PairBalance)
        {
            ASSERT_NO_FATAL_FAILURE(CheckNativeUkPair(ai, difficulty));
            return;
        }
        if (recovery == PartyRecoveryProbe::OwnedDefense)
        {
            ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyDefense(_player, prisoner, ingvar, ai));
            return;
        }
        if (recovery == PartyRecoveryProbe::OwnedRelease)
        {
            // Isolate release policy before the tomb-rescue scenario's intentional combat/evade transitions.
            ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedCorpseRelease(_player, ingvar, keleseth, ai));
            return;
        }
        if (rescueTomb)
        {
            ASSERT_TRUE(prisoner);
            _player->Relocate(keleseth->GetPositionX() + 1.0f, keleseth->GetPositionY(), keleseth->GetPositionZ(),
                              0.0f);
            _player->GetMotionMaster()->Initialize();
            KelesethFrostTombTrigger tombTrigger(ai);
            auto* rescue = ai->GetAiObjectContext()->GetAction("attack frost tomb");
            ASSERT_TRUE(dynamic_cast<AttackFrostTombAction*>(rescue));
            EXPECT_FALSE(tombTrigger.IsActive());
            // A level80 player can resist the original normal-level boss spell. Establish a
            // landed native input with bounded actual casts; never insert an aura or force a hit.
            std::size_t nativeAttempts = 0;
            for (; nativeAttempts < 64 && !prisoner->HasAura(42672); ++nativeAttempts)
                keleseth->CastSpell(prisoner, 42672, true);
            RecordProperty("native_frost_tomb_root_cast_attempts", static_cast<int>(nativeAttempts));
            ASSERT_TRUE(prisoner->HasAura(42672));
            std::list<Creature*> tombs;
            for (std::size_t tick = 0; tick < 100 && !prisoner->HasAura(SPELL_FROST_TOMB); ++tick)
            {
                prisoner->m_Events.Update(25);
                NativeSupportSpellTick::Update(*prisoner, 25);
                tombs.clear();
                prisoner->GetCreatureListWithEntryInGrid(tombs, NPC_FROST_TOMB, 10.0f);
                for (auto* creature : tombs)
                {
                    if (std::find(_ownedSummons.begin(), _ownedSummons.end(), creature->GetGUID()) ==
                        _ownedSummons.end())
                        _ownedSummons.push_back(creature->GetGUID());
                    creature->m_Events.Update(25);
                    NativeSupportSpellTick::Update(*creature, 25);
                }
            }
            auto* aura = prisoner->GetAura(SPELL_FROST_TOMB);
            ASSERT_TRUE(aura) << "native summoned tombs=" << tombs.size();
            auto* tomb = _map->GetCreature(aura->GetCasterGUID());
            ASSERT_TRUE(tomb);
            ASSERT_TRUE(tomb->ToTempSummon());
            EXPECT_EQ(tomb->GetEntry(), static_cast<std::uint32_t>(NPC_FROST_TOMB));
            EXPECT_EQ(tomb->ToTempSummon()->GetSummonerGUID(), prisoner->GetGUID());
            EXPECT_FALSE(tombTrigger.IsActive());  // An unrelated unengaged boss cannot authorize a pull.
            // Actual native engagement belongs to another party member. A rescuer fighting adds
            // need not first damage the boss before it can recognize this party's native Tomb.
            keleseth->EngageWithTarget(prisoner);
            // Native BossAI zones the party into combat. Retire only the rescuer's native
            // reference to supply the threat-loss scenario; keep the actual prisoner engagement.
            _player->CombatStop();
            ASSERT_EQ(_instance->GetBossState(0), IN_PROGRESS);
            ASSERT_TRUE(prisoner->IsInCombat());
            ASSERT_TRUE(keleseth->IsEngagedBy(prisoner));
            ASSERT_FALSE(keleseth->IsEngagedBy(_player));
            EXPECT_FALSE(FindUtgardeKeepThreatTarget(_player, 23953));
            if (recovery == PartyRecoveryProbe::OwnedTomb)
            {
                _supportGroup->SetLfgRoles(_player->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
                _supportGroup->SetLfgRoles(prisoner->GetGUID(), lfg::PLAYER_ROLE_TANK);
                _supportGroup->SetLfgRoles(_supportPlayers[2]->GetGUID(), lfg::PLAYER_ROLE_HEALER);
                ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyDefense(_player, prisoner, keleseth, ai, tomb));
                return;
            }
            if (_supportPlayers.size() == 2)
            {
                auto setRole = [&](std::uint8_t role)
                {
                    _supportGroup->SetLfgRoles(_player->GetGUID(), role);
                    return PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow());
                };
                ASSERT_TRUE(setRole(lfg::PLAYER_ROLE_TANK));
                EXPECT_FALSE(tombTrigger.IsActive());
                EXPECT_FALSE(rescue->Execute(Event{}));
                ASSERT_TRUE(setRole(lfg::PLAYER_ROLE_HEALER));
                EXPECT_FALSE(rescue->isUseful());
                ASSERT_TRUE(setRole(lfg::PLAYER_ROLE_DAMAGE));
                ASSERT_EQ(rescue->GetTarget(), tomb);
                auto* priority = ai->GetAiObjectContext()->GetValue<GuidVector>("prioritized targets");
                priority->Set({keleseth->GetGUID()});
                EXPECT_FALSE(tombTrigger.IsActive());
                EXPECT_FALSE(rescue->Execute(Event{}));
                EXPECT_EQ(priority->Get(), GuidVector{keleseth->GetGUID()});
                priority->Reset();
                _player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                EXPECT_FALSE(rescue->Execute(Event{}));
                _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                EXPECT_EQ(rescue->GetTarget(), tomb);
            }
            EXPECT_EQ(FindUtgardeKeepFrostTomb(_player), tomb);
            EXPECT_TRUE(tombTrigger.IsActive());
            auto localParty = EncounterHelpers::ObserveCurrentMapParty(_player, 5);
            ASSERT_TRUE(localParty);
            EXPECT_EQ(localParty->size(), _supportPlayers.size());
            EXPECT_FALSE(EncounterHelpers::ObserveCurrentMapParty(_player, 1));
            EXPECT_FALSE(EncounterHelpers::ObserveCurrentMapParty(_player, 0));
            EXPECT_FALSE(EncounterHelpers::ObserveCurrentMapParty(_player, 41));
            EXPECT_FALSE(EncounterHelpers::ObserveCurrentMapParty(nullptr, 5));
            // Supplied missing owner-map membership input, not a native teleport claim.
            // The world group reference still exists; it must not supply a local prisoner.
            prisoner->GetMapRef().unlink();
            EXPECT_FALSE(FindUtgardeKeepFrostTomb(_player));
            localParty = EncounterHelpers::ObserveCurrentMapParty(_player, 5);
            ASSERT_TRUE(localParty);
            EXPECT_EQ(localParty->size(), _supportPlayers.size() - 1);
            prisoner->GetMapRef().link(_map.get(), prisoner);
            ASSERT_EQ(FindUtgardeKeepFrostTomb(_player), tomb);
            prisoner->SetPhaseMask(2, false);
            localParty = EncounterHelpers::ObserveCurrentMapParty(_player, 5);
            ASSERT_TRUE(localParty);
            EXPECT_EQ(localParty->size(), _supportPlayers.size() - 1);
            EXPECT_FALSE(FindUtgardeKeepFrostTomb(_player));
            prisoner->SetPhaseMask(1, false);
            prisoner->SetGroup(nullptr);
            EXPECT_FALSE(FindUtgardeKeepFrostTomb(_player));
            prisoner->SetGroup(_supportGroup.get(), 0);
            EXPECT_EQ(FindUtgardeKeepFrostTomb(_player), tomb);
            keleseth->GetThreatMgr().AddThreat(_player, 100.0f);
            ASSERT_EQ(FindUtgardeKeepThreatTarget(_player, 23953), keleseth);
            EXPECT_EQ(FindUtgardeKeepFrostTomb(_player), tomb);
            EXPECT_TRUE(tombTrigger.IsActive());
            EXPECT_TRUE(rescue->isUseful());
            current->Set(keleseth);
            ai->ChangeStrategy("-dps assist,+tank assist", BOT_STATE_COMBAT);
            EXPECT_FALSE(tombTrigger.IsActive());
            EXPECT_FALSE(rescue->isUseful());
            EXPECT_FALSE(rescue->Execute(Event()));
            EXPECT_EQ(current->Get(), keleseth);
            ai->ChangeStrategy("-tank assist,+disc", BOT_STATE_COMBAT);
            ASSERT_TRUE(PlayerbotAI::IsHeal(_player));
            EXPECT_FALSE(tombTrigger.IsActive());
            EXPECT_FALSE(rescue->isUseful());
            EXPECT_FALSE(rescue->Execute(Event()));
            EXPECT_EQ(current->Get(), keleseth);
            ai->ChangeStrategy("-disc,+shadow,+dps assist", BOT_STATE_COMBAT);
            ASSERT_FALSE(PlayerbotAI::IsHeal(_player));
            ASSERT_TRUE(PlayerbotAI::IsDps(_player));
            tomb->SetPhaseMask(2, false);
            EXPECT_FALSE(tombTrigger.IsActive());
            EXPECT_FALSE(rescue->Execute(Event()));
            tomb->SetPhaseMask(1, false);
            prisoner->SetGroup(nullptr);
            EXPECT_FALSE(tombTrigger.IsActive());
            prisoner->SetGroup(_supportGroup.get(), 0);
            ASSERT_TRUE(tombTrigger.IsActive());
            _player->setPowerType(POWER_MANA);
            _player->SetMaxPower(POWER_MANA, 100000);
            _player->SetPower(POWER_MANA, 100000);
            _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            _player->SetFacingToObject(keleseth);
            // Supplied original class spells exercise actual native preparing/channel state.
            uint32 const oldSpellId = difficulty == DUNGEON_DIFFICULTY_HEROIC ? 5143 : 11366;
            auto const oldSpellKind =
                difficulty == DUNGEON_DIFFICULTY_HEROIC ? CURRENT_CHANNELED_SPELL : CURRENT_GENERIC_SPELL;
            ASSERT_TRUE(_player->addSpell(oldSpellId, SPEC_MASK_ALL, true));
            _player->CastSpell(keleseth, oldSpellId, false);
            auto* oldSpell = _player->GetCurrentSpell(oldSpellKind);
            ASSERT_TRUE(oldSpell);
            ASSERT_EQ(oldSpell->m_targets.GetUnitTargetGUID(), keleseth->GetGUID());
            auto const powerBeforeSwitch = _player->GetPower(POWER_MANA);
            tomb->SetPhaseMask(2, false);
            EXPECT_FALSE(rescue->Execute(Event()));
            EXPECT_EQ(_player->GetCurrentSpell(oldSpellKind), oldSpell);
            tomb->SetPhaseMask(1, false);
            ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("attack frost tomb"), ACTION_RESULT_OK);
            EXPECT_FALSE(_player->GetCurrentSpell(oldSpellKind));
            EXPECT_EQ(current->Get(), tomb);
            EXPECT_EQ(_player->GetVictim(), tomb);
            EXPECT_EQ(_player->GetPower(POWER_MANA), powerBeforeSwitch);
            current->Set(keleseth);
            // Supplied lethal damage exercises the native boss death/DONE transition while its
            // player-owned tomb remains alive. It does not establish a class DPS or boss-clear trial.
            Unit::DealDamage(_player, keleseth, keleseth->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            ASSERT_FALSE(keleseth->IsAlive());
            ASSERT_EQ(_instance->GetBossState(0), DONE);
            ASSERT_TRUE(prisoner->HasAura(SPELL_FROST_TOMB));
            EXPECT_FALSE(FindUtgardeKeepThreatTarget(_player, 23953));
            ASSERT_EQ(FindUtgardeKeepFrostTomb(_player), tomb);
            ASSERT_TRUE(tombTrigger.IsActive());
            ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("attack frost tomb"), ACTION_RESULT_OK);
            EXPECT_EQ(current->Get(), tomb);
            EXPECT_EQ(_player->GetVictim(), tomb);
            // Supplied lethal damage exercises the native tomb death/release handler; no full fight claim.
            Unit::DealDamage(_player, tomb, tomb->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            EXPECT_FALSE(tomb->IsAlive());
            EXPECT_FALSE(prisoner->HasAura(SPELL_FROST_TOMB));
            EXPECT_FALSE(tombTrigger.IsActive());
            EXPECT_FALSE(rescue->isUseful());
            if (recovery == PartyRecoveryProbe::CorpseRetention)
                ASSERT_NO_FATAL_FAILURE(CheckNativePartyCorpseWait(_player, prisoner, ingvar, ai));
            if (recovery == PartyRecoveryProbe::ResurrectOffer ||
                recovery == PartyRecoveryProbe::ResurrectOfferChangedParty ||
                recovery == PartyRecoveryProbe::ResurrectOfferMissingDeathOrigin ||
                recovery == PartyRecoveryProbe::ResurrectOfferCasterSessionChanged ||
                recovery == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndDecline ||
                recovery == PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline)
                ASSERT_NO_FATAL_FAILURE(CheckNativePartyResurrectOffer(_player, prisoner, ingvar, ai, recovery));
            if (recovery == PartyRecoveryProbe::SpiritHealer)
                ASSERT_NO_FATAL_FAILURE(CheckNativeSpiritHealerCost(_player, ingvar, ai));
            if (recovery == PartyRecoveryProbe::GhostGround || recovery == PartyRecoveryProbe::OwnedGhostGround)
                ASSERT_NO_FATAL_FAILURE(CheckNativeExteriorGhostGround(
                    _player, ingvar, ai, recovery == PartyRecoveryProbe::OwnedGhostGround));
            return;
        }
        NotBehindIngvarTrigger behind(ai);
        EXPECT_FALSE(behind.IsActive());  // An unengaged native spawn is not acquired as a new pull.
        ingvar->GetThreatMgr().AddThreat(_player, 100.0f);
        ASSERT_EQ(FindUtgardeKeepThreatTarget(_player, 23954), ingvar);
        if (ingvarHazards)
        {
            auto* escape = ai->GetAiObjectContext()->GetAction("ingvar escape");
            ASSERT_TRUE(dynamic_cast<IngvarEscapeAction*>(escape));
            IngvarEscapeTrigger trigger(ai);
            EXPECT_FALSE(trigger.IsActive());
            for (auto smash : {SPELL_SMASH_N, SPELL_DARK_SMASH_N})
            {
                _player->Relocate(ingvar->GetPositionX() + 8.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
                ingvar->SetOrientation(0.0f);
                ingvar->CastSpell(static_cast<Unit*>(nullptr), smash, false);
                ASSERT_TRUE(IngvarSmashCastRemaining(_player));
                current->Set(keleseth);  // An unrelated target must not redirect a local escape.
                auto intent = ObserveIngvarEscape(_player);
                ASSERT_TRUE(intent);
                EXPECT_NEAR(intent->Distance, 5.0f, 0.01f);
                EXPECT_TRUE(trigger.IsActive());
                EXPECT_TRUE(escape->isUseful());
                _player->Relocate(ingvar->GetPositionX() - 8.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
                EXPECT_FALSE(trigger.IsActive());
                EXPECT_FALSE(escape->Execute(Event()));
                _player->Relocate(ingvar->GetPositionX() + 20.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
                EXPECT_FALSE(trigger.IsActive());
                ingvar->InterruptNonMeleeSpells(false);
                current->Set(ingvar);
            }
            // Supply phase/equipment and the original template's periodic spell. Exercise the
            // actual summon relationship, radius, phase and action, without advancing an axe timer.
            auto living = ingvar->GetDisplayId();
            auto weapon = ingvar->GetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID);
            ASSERT_EQ(living, 21953u);
            ingvar->SetDisplayId(26351);
            ingvar->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID, 0);
            auto* axe = _map->SummonCreature(23997, _player->GetPosition(), nullptr, 30000, ingvar, 42749);
            ASSERT_TRUE(axe);
            _ownedSummons.push_back(axe->GetGUID());
            auto aura = difficulty ? 59719u : 42750u;
            axe->CastSpell(axe, aura, true);
            ASSERT_TRUE(axe->HasAura(aura));
            ASSERT_TRUE(trigger.IsActive());
            auto intent = ObserveIngvarEscape(_player);
            ASSERT_TRUE(intent);
            EXPECT_NEAR(intent->Distance, 8.0f, 0.01f);
            axe->SetPhaseMask(2, false);
            EXPECT_FALSE(escape->isUseful());
            EXPECT_FALSE(escape->Execute(Event()));
            axe->SetPhaseMask(1, false);
            EXPECT_TRUE(trigger.IsActive());
            axe->RemoveAurasDueToSpell(aura);
            EXPECT_FALSE(trigger.IsActive());
            ingvar->SetDisplayId(living);
            ingvar->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID, weapon);
            // Original DamageTaken prevents death until resurrection. Even another lethal
            // hit during the transition must not advance native DATA_INGVAR to DONE.
            for (unsigned hit = 0; hit < 2; ++hit)
            {
                Unit::DealDamage(_player, ingvar, ingvar->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                                 nullptr, false);
                EXPECT_TRUE(ingvar->IsAlive());
                EXPECT_EQ(ingvar->GetHealth(), 1u);
                EXPECT_TRUE(ingvar->HasUnitFlag2(UNIT_FLAG2_FEIGN_DEATH));
                EXPECT_EQ(_instance->GetData(2), IN_PROGRESS);
                EXPECT_FALSE(FindUtgardeKeepThreatTarget(_player, 23954));
                EXPECT_FALSE(trigger.IsActive());
            }
            return;
        }
        NativeEncounterThreatSource nativeSpawn{574, 23954, "instance_utgarde_keep", NativeThreatSourceKind::Spawn,
                                                126026};
        ASSERT_EQ(FindNativeThreatTarget(_player, nativeSpawn), ingvar);
        auto wrongSource = nativeSpawn;
        wrongSource.Map = 658;
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        wrongSource = nativeSpawn;
        wrongSource.InstanceScript = "instance_pit_of_saron";
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        wrongSource = nativeSpawn;
        wrongSource.Entry = 23953;
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        wrongSource = nativeSpawn;
        wrongSource.Selector = 126025;
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        auto dalronnGuid = _instance->GetGuidData(5);  // Original DATA_DALRONN, registered by Creature::AddToWorld.
        auto* dalronn = _map->GetCreature(dalronnGuid);
        ASSERT_TRUE(dalronn);
        NativeEncounterThreatSource nativeInstance{574, 24201, "instance_utgarde_keep",
                                                   NativeThreatSourceKind::InstanceGuid, 5};
        EXPECT_FALSE(FindNativeThreatTarget(_player, nativeInstance));
        dalronn->GetThreatMgr().AddThreat(_player, 100.0f);  // Explicit native threat input, not a boss fight.
        ASSERT_EQ(FindNativeThreatTarget(_player, nativeInstance), dalronn);
        dalronn->SetName("Localized Dalronn");
        EXPECT_EQ(FindNativeThreatTarget(_player, nativeInstance), dalronn);
        dalronn->SetPhaseMask(2, false);
        EXPECT_FALSE(FindNativeThreatTarget(_player, nativeInstance));
        dalronn->SetPhaseMask(1, false);
        wrongSource = nativeInstance;
        wrongSource.Selector = 6;  // Original Skarvald GUID cannot supply Dalronn's identity.
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        wrongSource = nativeInstance;
        wrongSource.Kind = static_cast<NativeThreatSourceKind>(255);
        EXPECT_FALSE(FindNativeThreatTarget(_player, wrongSource));
        dalronn->GetThreatMgr().ClearThreat(_player);
        EXPECT_FALSE(FindNativeThreatTarget(_player, nativeInstance));
        ingvar->SetName("Localized Ingvar");
        EXPECT_EQ(FindNativeThreatTarget(_player, nativeSpawn), ingvar);
        EXPECT_TRUE(behind.IsActive());  // Front of actual current native boss; no English name dependency.
        _player->Relocate(ingvar->GetPositionX() - 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        EXPECT_FALSE(behind.IsActive());  // Already behind: no repeated set-behind request.
        _player->Relocate(ingvar->GetPositionX() + 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        current->Set(keleseth);
        EXPECT_FALSE(behind.IsActive());
        current->Set(ingvar);
        ai->ChangeStrategy("-dps assist,+tank assist", BOT_STATE_COMBAT);
        EXPECT_FALSE(behind.IsActive());
        ai->ChangeStrategy("-tank assist,+dps assist", BOT_STATE_COMBAT);
        _player->Relocate(ingvar->GetPositionX() + 30.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        EXPECT_FALSE(behind.IsActive());  // The melee positioning action cannot drag a ranged caster in.
        _player->Relocate(ingvar->GetPositionX() + 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        ingvar->SetPhaseMask(2, false);
        EXPECT_FALSE(behind.IsActive());
        ingvar->SetPhaseMask(1, false);
        _player->setPowerType(POWER_MANA);
        _player->SetMaxPower(POWER_MANA, 100000);
        _player->SetPower(POWER_MANA, 100000);
        _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        _player->SetFacingToObject(ingvar);
        ASSERT_TRUE(_player->addSpell(11366, SPEC_MASK_ALL, true));
        _player->CastSpell(ingvar, 11366, false);
        auto* own = _player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(own);
        ASSERT_EQ(own->GetSpellInfo()->Id, 11366u);
        auto* stop = ai->GetAiObjectContext()->GetAction("ingvar stop casting");
        ASSERT_TRUE(dynamic_cast<IngvarStopCastingAction*>(stop));
        IngvarDreadfulRoarTrigger roar(ai);
        EXPECT_FALSE(roar.IsActive());
        EXPECT_FALSE(stop->Execute(Event()));
        EXPECT_EQ(_player->GetCurrentSpell(CURRENT_GENERIC_SPELL), own);
        ingvar->CastSpell(static_cast<Unit*>(nullptr), 42708, false);
        auto* incoming = ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(incoming);
        EXPECT_EQ(incoming->GetSpellInfo()->Id, difficulty ? 59708u : 42708u);
        ASSERT_TRUE(IngvarRoarCastRemaining(_player));
        ingvar->SetPhaseMask(2, false);
        EXPECT_FALSE(stop->Execute(Event()));
        EXPECT_EQ(_player->GetCurrentSpell(CURRENT_GENERIC_SPELL), own);
        ingvar->SetPhaseMask(1, false);
        EXPECT_TRUE(roar.IsActive());
        EXPECT_TRUE(stop->isUseful());
        own->SetExecutedCurrently(true);  // Supplied native reentrancy fence: Unit::InterruptSpell must refuse it.
        bool refused = stop->Execute(Event());
        own->SetExecutedCurrently(false);
        EXPECT_FALSE(refused);
        EXPECT_EQ(_player->GetCurrentSpell(CURRENT_GENERIC_SPELL), own);
        EXPECT_EQ(ai->GetCurrentEngine()->ExecuteAction("ingvar stop casting"), ACTION_RESULT_OK);
        EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_GENERIC_SPELL));
        EXPECT_EQ(ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL), incoming);
        EXPECT_FALSE(stop->Execute(Event()));
        ingvar->InterruptNonMeleeSpells(false);
        ASSERT_TRUE(_player->addSpell(116, SPEC_MASK_ALL, true));
        auto* frostbolt = sSpellMgr->GetSpellInfo(116);
        ASSERT_TRUE(frostbolt);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (_player->GetSpellHistory()->HasGlobalCooldown(frostbolt) && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            GameTime::UpdateGameTimers();
        }
        ASSERT_FALSE(_player->GetSpellHistory()->HasGlobalCooldown(frostbolt));
        _player->CastSpell(ingvar, 116, false);
        own = _player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(own);
        ASSERT_EQ(own->GetSpellInfo()->Id, 116u);
        ingvar->CastSpell(static_cast<Unit*>(nullptr), 42708, false);
        ASSERT_TRUE(IngvarRoarCastRemaining(_player));
        ASSERT_LT(own->GetCastTimeRemaining() + IngvarCastStopMargin, *IngvarRoarCastRemaining(_player));
        EXPECT_FALSE(roar.IsActive());
        EXPECT_FALSE(stop->Execute(Event()));  // Native short cast finishes before the visible roar.
        EXPECT_EQ(_player->GetCurrentSpell(CURRENT_GENERIC_SPELL), own);
        IngvarThePlundererMultiplier multiplier(ai);
        auto* quick = ai->GetAiObjectContext()->GetAction("frostbolt");
        auto* slow = ai->GetAiObjectContext()->GetAction("pyroblast");
        ASSERT_TRUE(quick);
        ASSERT_TRUE(slow);
        EXPECT_FLOAT_EQ(multiplier.GetValue(quick), 1.0f);
        EXPECT_FLOAT_EQ(multiplier.GetValue(slow), 0.0f);
        _player->InterruptNonMeleeSpells(false);
        ingvar->InterruptNonMeleeSpells(false);
        ASSERT_TRUE(_player->addSpell(5143, SPEC_MASK_ALL, true));
        _player->CastSpell(ingvar, 5143, false);
        _player->m_Events.Update(1);  // Actual native SpellEvent starts the channel after preparation.
        auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        ASSERT_TRUE(channel);
        ASSERT_EQ(channel->GetSpellInfo()->Id, 5143u);
        ASSERT_EQ(channel->getState(), SPELL_STATE_CASTING);
        ASSERT_GT(channel->GetCastTimeRemaining(), 0);
        EXPECT_FALSE(stop->isUseful());
        ingvar->CastSpell(static_cast<Unit*>(nullptr), 42729, false);
        incoming = ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(incoming);
        EXPECT_EQ(incoming->GetSpellInfo()->Id, difficulty ? 59734u : 42729u);
        auto* missiles = ai->GetAiObjectContext()->GetAction("arcane missiles");
        ASSERT_TRUE(missiles);
        EXPECT_EQ(missiles->GetSupportSpellId(), 5143u);
        EXPECT_FLOAT_EQ(multiplier.GetValue(missiles), 0.0f);
        EXPECT_TRUE(stop->isUseful()) << "channel state=" << channel->getState()
                                      << " remaining=" << channel->GetCastTimeRemaining()
                                      << " incoming state=" << incoming->getState()
                                      << " remaining=" << incoming->GetCastTimeRemaining();
        EXPECT_EQ(ai->GetCurrentEngine()->ExecuteAction("ingvar stop casting"), ACTION_RESULT_OK);
        EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
        EXPECT_EQ(ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL), incoming);
        ingvar->InterruptNonMeleeSpells(false);
        ai->ChangeStrategy("-dps assist,+tank assist", BOT_STATE_COMBAT);
        current->Set(ingvar);
        IngvarSmashTankTrigger smash(ai);
        IngvarSmashTankReturnTrigger returnAfterSmash(ai);
        auto* dodge = ai->GetAiObjectContext()->GetAction("ingvar dodge smash");
        auto* moveBack = ai->GetAiObjectContext()->GetAction("ingvar smash return");
        auto* follow = ai->GetAiObjectContext()->GetAction("follow");
        ASSERT_TRUE(dynamic_cast<IngvarDodgeSmashAction*>(dodge));
        ASSERT_TRUE(dynamic_cast<IngvarSmashReturnAction*>(moveBack));
        ASSERT_TRUE(dynamic_cast<MovementAction*>(follow));
        FleeAction flee(ai);
        AvoidAoeAction avoid(ai);
        EXPECT_FALSE(smash.IsActive());
        EXPECT_FALSE(dodge->isUseful());
        for (auto spell : {SPELL_SMASH_N, SPELL_DARK_SMASH_N})
        {
            SCOPED_TRACE(spell);
            _player->Relocate(ingvar->GetPositionX() + 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
            ingvar->SetOrientation(0.0f);
            ingvar->CastSpell(static_cast<Unit*>(nullptr), spell, false);
            auto* activeSmash = ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            ASSERT_TRUE(activeSmash);
            auto expected = spell == SPELL_SMASH_N ? (difficulty ? SPELL_SMASH_H : SPELL_SMASH_N)
                                                   : (difficulty ? SPELL_DARK_SMASH_H : SPELL_DARK_SMASH_N);
            EXPECT_EQ(activeSmash->GetSpellInfo()->Id, static_cast<std::uint32_t>(expected));
            ASSERT_TRUE(IngvarSmashCastRemaining(_player));
            EXPECT_TRUE(smash.IsActive());
            EXPECT_TRUE(dodge->isUseful());
            if (physicalSpell == spell)
            {
                if (_player->GetMotionMaster()->empty())
                    _player->GetMotionMaster()->Initialize();
                auto initial = std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
                auto* frontal = CreateTestPlayer(960700 + difficulty * 10 + (spell == SPELL_DARK_SMASH_N ? 1 : 0));
                frontal->RemoveFromWorld();
                frontal->ResetMap();
                frontal->SetMap(_map.get());
                frontal->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
                frontal->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
                frontal->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                frontal->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                frontal->SetObjectScale(1.0f);
                frontal->SetLevel(80);
                frontal->SetMaxHealth(100000);
                frontal->SetHealth(100000);
                frontal->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                frontal->Relocate(ingvar->GetPositionX() + 2.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
                frontal->AddToWorld();
                frontal->GetMapRef().link(_map.get(), frontal);
                ObjectAccessor::AddObject<Player>(frontal);
                _map->InsertFixtureObject<Player>(*frontal);
                frontal->GetMotionMaster()->Initialize();
                _supportPlayers.push_back(frontal);
                ingvar->GetThreatMgr().AddThreat(frontal, 1.0f);
                auto dodgerHealth = _player->GetHealth();
                auto frontalHealth = frontal->GetHealth();
                ASSERT_TRUE(ingvar->HasInArc(static_cast<float>(M_PI), frontal));
                ASSERT_FALSE(_player->HasUnitState(UNIT_STATE_IGNORE_PATHFINDING));
                ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("ingvar dodge smash"), ACTION_RESULT_OK);
                EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}),
                          initial);
                ASSERT_FALSE(_player->movespline->Finalized());
                for (std::size_t tick = 0; tick < 100 && !_player->movespline->Finalized(); ++tick)
                {
                    ingvar->m_Events.Update(25);
                    NativeSupportSpellTick::Update(*ingvar, 25);
                    _player->Unit::Update(25);
                    frontal->Unit::Update(25);
                }
                ASSERT_TRUE(_player->movespline->Finalized());
                EXPECT_GT(_player->GetExactDist(initial[0], initial[1], initial[2]), 1.0f);
                EXPECT_FALSE(ingvar->HasInArc(static_cast<float>(M_PI), _player));
                EXPECT_LE(std::abs(_player->GetPositionZ() - initial[2]), 1.5f);
                EXPECT_TRUE(IngvarSmashCastRemaining(_player));
                for (std::size_t tick = 0; tick < 200 && ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL); ++tick)
                {
                    ingvar->m_Events.Update(25);
                    NativeSupportSpellTick::Update(*ingvar, 25);
                    _player->Unit::Update(25);
                    frontal->Unit::Update(25);
                }
                ASSERT_FALSE(ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL));
                auto maskFor = [](ObjectGuid guid)
                {
                    std::uint8_t mask = 0;
                    for (auto const& [target, effects] : NativeEncounterCastHook::SmashTargets)
                        if (target == guid)
                            mask |= effects;
                    return mask;
                };
                auto missFor = [](ObjectGuid guid) -> std::optional<SpellMissInfo>
                {
                    for (auto const& [target, miss] : NativeEncounterCastHook::SmashMisses)
                        if (target == guid)
                            return miss;
                    return std::nullopt;
                };
                // Native target selection does not imply a landed hit. Preserve the actual roll
                // and every geometry/damage assertion. A landed control is required within a
                // bounded series of real casts, without resetting health, cooldowns or hit results.
                std::size_t controlMisses = 0, dodgerMisses = 0;
                bool landedControl = false;
                for (std::size_t attempt = 0; attempt < 64; ++attempt)
                {
                    EXPECT_EQ(maskFor(_player->GetGUID()) & (1u << EFFECT_0), 0u);
                    EXPECT_NE(maskFor(frontal->GetGUID()) & (1u << EFFECT_0), 0u);
                    auto controlMiss = missFor(frontal->GetGUID());
                    ASSERT_TRUE(controlMiss);
                    bool const controlHit = *controlMiss == SPELL_MISS_NONE;
                    if (controlHit)
                        EXPECT_LT(frontal->GetHealth(), frontalHealth) << "native control hit";
                    else
                    {
                        ++controlMisses;
                        EXPECT_EQ(frontal->GetHealth(), frontalHealth)
                            << "native control miss=" << static_cast<unsigned>(*controlMiss);
                    }
                    bool dodgerHit = true;
                    if (spell == SPELL_DARK_SMASH_N)
                    {
                        EXPECT_NE(maskFor(_player->GetGUID()) & (1u << EFFECT_2), 0u);
                        auto dodgerMiss = missFor(_player->GetGUID());
                        ASSERT_TRUE(dodgerMiss);
                        dodgerHit = *dodgerMiss == SPELL_MISS_NONE;
                        if (dodgerHit)
                            EXPECT_LT(_player->GetHealth(), dodgerHealth) << "native area hit";
                        else
                        {
                            ++dodgerMisses;
                            EXPECT_EQ(_player->GetHealth(), dodgerHealth)
                                << "native area miss=" << static_cast<unsigned>(*dodgerMiss);
                        }
                    }
                    else
                        EXPECT_EQ(_player->GetHealth(), dodgerHealth);
                    ASSERT_FALSE(HasFailure());  // Never retry a geometry or landed-damage failure.
                    if (controlHit && dodgerHit)
                    {
                        landedControl = true;
                        RecordProperty("smash_control_attempts_" + std::to_string(expected),
                                       std::to_string(attempt + 1));
                        break;
                    }
                    if (attempt + 1 == 64)
                        break;
                    ASSERT_TRUE(_player->IsAlive());
                    ASSERT_TRUE(frontal->IsAlive());
                    dodgerHealth = _player->GetHealth();
                    frontalHealth = frontal->GetHealth();
                    NativeEncounterCastHook::SmashTargets.clear();
                    NativeEncounterCastHook::SmashMisses.clear();
                    NativeEncounterCastHook::MindSearTargets.clear();
                    ingvar->CastSpell(static_cast<Unit*>(nullptr), spell, false);
                    ASSERT_TRUE(ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL));
                    for (std::size_t tick = 0; tick < 200 && ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL); ++tick)
                    {
                        ingvar->m_Events.Update(25);
                        NativeSupportSpellTick::Update(*ingvar, 25);
                        _player->Unit::Update(25);
                        frontal->Unit::Update(25);
                    }
                    ASSERT_FALSE(ingvar->GetCurrentSpell(CURRENT_GENERIC_SPELL));
                }
                ASSERT_TRUE(landedControl) << "No native landed frontal/area control within64 casts";
                RecordProperty("smash_control_misses_" + std::to_string(expected), std::to_string(controlMisses));
                RecordProperty("smash_area_misses_" + std::to_string(expected), std::to_string(dodgerMisses));
                // Original Dark Smash has an unavoidable caster-area damage/knockdown component
                // in addition to its frontal cone. Assert the native selected effects separately.
                EXPECT_EQ(maskFor(_player->GetGUID()) & (1u << EFFECT_0), 0u);
                EXPECT_NE(maskFor(frontal->GetGUID()) & (1u << EFFECT_0), 0u);
                EXPECT_LT(frontal->GetHealth(), frontalHealth) << "original spell=" << expected;
                if (spell == SPELL_DARK_SMASH_N)
                {
                    EXPECT_NE(maskFor(_player->GetGUID()) & (1u << EFFECT_2), 0u);
                    EXPECT_LT(_player->GetHealth(), dodgerHealth);
                    EXPECT_LT(dodgerHealth - _player->GetHealth(), frontalHealth - frontal->GetHealth());
                }
                else
                    EXPECT_EQ(_player->GetHealth(), dodgerHealth);
                EXPECT_TRUE(returnAfterSmash.IsActive());
                auto behindPosition =
                    std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()};
                ActionResult returned = ACTION_RESULT_UNKNOWN;
                // Respect the actual movement throttle and native Dark Smash knockdown expiry.
                // No last-movement timestamp, aura or position is changed to grant permission.
                for (std::size_t tick = 0; tick < 240; ++tick)
                {
                    returned = ai->GetCurrentEngine()->ExecuteAction("ingvar smash return");
                    if (returned == ACTION_RESULT_OK)
                        break;
                    _player->Unit::Update(25);
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                }
                ASSERT_EQ(returned, ACTION_RESULT_OK);
                EXPECT_EQ((std::array{_player->GetPositionX(), _player->GetPositionY(), _player->GetPositionZ()}),
                          behindPosition);
                ASSERT_FALSE(_player->movespline->Finalized());
                for (std::size_t tick = 0; tick < 100 && !_player->movespline->Finalized(); ++tick)
                    _player->Unit::Update(25);
                ASSERT_TRUE(_player->movespline->Finalized());
                EXPECT_TRUE(ingvar->HasInArc(static_cast<float>(M_PI), _player));
                EXPECT_TRUE(_player->IsWithinMeleeRange(ingvar));
                EXPECT_LE(std::abs(_player->GetPositionZ() - initial[2]), 1.5f);
                EXPECT_FALSE(returnAfterSmash.IsActive());
                // Native spell targets, damage, expiry and both spline arrivals are observed.
                continue;
            }
            EXPECT_FALSE(returnAfterSmash.IsActive());
            EXPECT_FALSE(moveBack->isUseful());
            _player->AddUnitMovementFlag(MOVEMENTFLAG_FORWARD);  // Supplied already-moving priority boundary.
            EXPECT_FLOAT_EQ(multiplier.GetValue(dodge), 1.0f);
            EXPECT_FLOAT_EQ(multiplier.GetValue(follow), 0.0f);
            EXPECT_FLOAT_EQ(multiplier.GetValue(&flee), 1.0f);
            EXPECT_FLOAT_EQ(multiplier.GetValue(&avoid), 1.0f);
            _player->RemoveUnitMovementFlag(MOVEMENTFLAG_FORWARD);
            current->Set(keleseth);
            EXPECT_FALSE(smash.IsActive());
            EXPECT_FALSE(dodge->Execute(Event()));
            EXPECT_FLOAT_EQ(multiplier.GetValue(follow), 1.0f);
            current->Set(ingvar);
            ingvar->SetPhaseMask(2, false);
            EXPECT_FALSE(smash.IsActive());
            EXPECT_FALSE(dodge->Execute(Event()));
            ingvar->SetPhaseMask(1, false);
            _player->Relocate(ingvar->GetPositionX() + 30.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
            EXPECT_FALSE(smash.IsActive());
            EXPECT_FALSE(dodge->isUseful());
            _player->Relocate(ingvar->GetPositionX() - 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
            EXPECT_FALSE(smash.IsActive());
            EXPECT_FALSE(dodge->isUseful());
            EXPECT_FALSE(returnAfterSmash.IsActive());
            EXPECT_FALSE(moveBack->Execute(Event()));  // No early crossing back into the pending frontal hit.
            ingvar->InterruptNonMeleeSpells(false);
            EXPECT_FALSE(IngvarSmashCastRemaining(_player));
            EXPECT_TRUE(returnAfterSmash.IsActive());
            EXPECT_TRUE(moveBack->isUseful());
            EXPECT_FLOAT_EQ(multiplier.GetValue(follow), 1.0f);
            current->Set(keleseth);
            EXPECT_FALSE(returnAfterSmash.IsActive());
            EXPECT_FALSE(moveBack->Execute(Event()));
            current->Set(ingvar);
        }
        ai->ChangeStrategy("-tank assist,+dps assist", BOT_STATE_COMBAT);
        EXPECT_FALSE(returnAfterSmash.IsActive());
        EXPECT_FALSE(moveBack->isUseful());
        _player->Relocate(ingvar->GetPositionX() + 1.0f, ingvar->GetPositionY(), ingvar->GetPositionZ(), 0.0f);
        // Predicate cases isolate source/role/arc gates. The dedicated physical cases also run
        // native movement and original spell effects; boss AI scheduling/full fights remain separate.
        ASSERT_TRUE(load(126026));
        EXPECT_FALSE(behind.IsActive());  // Duplicate native source cannot be selected by name/proximity.
        ASSERT_TRUE(load(126025));        // Native duplicate-spawn path; ambiguity is not resolved by proximity.
        EXPECT_FALSE(ObservePveDungeonGoalAnchors(*_map, 1, 1, 1));
    }

    void CheckUkNativeEntrancePopulation(std::uint8_t difficulty, bool horde)
    {
        auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
        ASSERT_TRUE(assets);
        auto previous = std::filesystem::current_path();
        struct Directory
        {
            std::filesystem::path Previous;
            ~Directory() { std::filesystem::current_path(Previous); }
        } directory{previous};
        std::filesystem::current_path(assets);
        ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
        for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
            ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
        EnableSupport();
        NativeUkPopulation population;
        ASSERT_NO_FATAL_FAILURE(population.LoadData());
        _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
        _map =
            std::make_unique<NativeSupportInstanceMap>(574, 960780 + difficulty * 2 + horde, difficulty, _base.get());
        _map->CreateInstanceScript(false, {}, 0);
        _instance = _map->GetInstanceScript();
        ASSERT_TRUE(_instance);
        std::uint32_t dungeon = 0;
        for (auto const* row : sLFGDungeonStore)
            if (auto const* native = sLFGMgr->GetLFGDungeon(row->ID))
                if (native->map == 574 && native->difficulty == difficulty)
                {
                    ASSERT_EQ(dungeon, 0u);
                    dungeon = native->id;
                }
        ASSERT_NE(dungeon, 0u);
        auto entrance = CapturePveNativeEntrance({dungeon, 574, difficulty});
        ASSERT_TRUE(entrance);
        auto const& point = entrance->Position;
        auto* nativeActor = CreateTestPlayer(960780 + difficulty * 2 + horde);
        _player = nativeActor;
        _player->RemoveFromWorld();
        _player->ResetMap();
        _player->SetMap(_map.get());
        nativeActor->SetRaceForTest(horde ? RACE_ORC : RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 0, horde ? RACE_ORC : RACE_HUMAN);
        ASSERT_EQ(_player->getRace(true), horde ? RACE_ORC : RACE_HUMAN);
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        _player->SetFactionForRace(horde ? RACE_ORC : RACE_HUMAN);
        _player->SetLevel(80);
        _player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        _player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        _player->SetObjectScale(1.0f);
        _player->SetMaxHealth(100000);
        _player->SetHealth(100000);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _player->GetReputationMgr().LoadFromDB({});
        _player->Relocate(point[0], point[1], point[2], point[3]);
        _player->AddToWorld();
        _player->GetMapRef().link(_map.get(), _player);
        ObjectAccessor::AddObject<Player>(_player);
        _supportPlayers.push_back(_player);
        _map->InsertFixtureObject<Player>(*_player);
        ASSERT_NO_FATAL_FAILURE(population.Spawn(*_map));
        auto* marrah = population.Find(1971386);
        ASSERT_TRUE(marrah);
        EXPECT_EQ(marrah->GetEntry(), 24137u);
        EXPECT_EQ(marrah->GetFaction(), 118u);
        EXPECT_EQ(marrah->IsHostileTo(_player), !horde);
        EXPECT_EQ(_player->IsHostileTo(marrah), !horde);
        EXPECT_FALSE(marrah->CanStartAttack(_player));
        RecordProperty("native_marrah_aggro_range", marrah->GetAggroRange(_player));
        RecordProperty("native_marrah_distance", marrah->GetExactDist(_player));
        RecordProperty("native_loaded_creature_population", static_cast<int>(population.Creatures.size()));
        EXPECT_EQ(ObservePveMusterClearance(*_player, {point[0], point[1], point[2]}), Readiness::Ready);
        if (!horde)
        {
            auto pathZ = _map->GetHeight(1, point[0] + 4.0f, point[1], point[2] + 1.0f, true, 3.0f);
            ASSERT_TRUE(std::isfinite(pathZ));
            ASSERT_GT(pathZ, INVALID_HEIGHT);
            _player->Relocate(point[0] + 4.0f, point[1], pathZ, point[3]);  // Supplied path-start input.
            ASSERT_TRUE(ObservePveGroundPath(*_player, {point[0], point[1], point[2]}));
            EXPECT_EQ(ObservePveMusterClearance(*_player, {point[0], point[1], point[2]}), Readiness::Ready);
            _player->Relocate(point[0], point[1], point[2], point[3]);
            // Supplied near-NPC scene: the exact same source must still block insufficient clearance.
            auto angle = _player->GetAngle(marrah);
            _player->Relocate(point[0] + 10.0f * std::cos(angle), point[1] + 10.0f * std::sin(angle), point[2],
                              point[3]);
            EXPECT_EQ(ObservePveMusterClearance(*_player, {point[0], point[1], point[2]}), Readiness::NotReady);
            _player->Relocate(point[0], point[1], point[2], point[3]);
            marrah->GetMotionMaster()->MovePoint(960780, marrah->GetPositionX() + 1.0f, marrah->GetPositionY(),
                                                 marrah->GetPositionZ());
            EXPECT_EQ(ObservePveMusterClearance(*_player, {point[0], point[1], point[2]}), Readiness::NotReady);
        }
        EXPECT_TRUE(_player->IsStopped());
        EXPECT_FALSE(_player->IsInCombat());
        // This observes original current spawn positions and native faction/reputation/aggro only.
        // Full SmartAI/patrol, gameobject and staged five-actor gameplay acceptance remain separate.
    }

    void EnableSupport()
    {
        _enabled = sPlayerbotAIConfig.Enabled;
        _supportEnabled = sPlayerbotAIConfig.GroupSupportEnabled;
        _mediumMana = sPlayerbotAIConfig.MediumMana;
        _highMana = sPlayerbotAIConfig.HighMana;
        _supportConfigured = true;
        sPlayerbotAIConfig.Enabled = sPlayerbotAIConfig.GroupSupportEnabled = true;
        sPlayerbotAIConfig.MediumMana = 40;
        sPlayerbotAIConfig.HighMana = 80;
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        AiObjectContext::BuildAllSharedContexts();
        static bool registered = false;
        if (!registered)
        {
            AddPlayerbotsPveCastObserverScripts();
            AddPlayerbotsPveUnitObserverScript();
            registered = true;
        }
    }

    void CheckNativeOwnedGuardianControl(bool follow)
    {
        if (!std::getenv("PLAYERBOTS_NATIVE_GUARDIAN_PREPARATION_TEST"))
            GTEST_SKIP() << "Requires original water elemental template and spells in the private fixture";
        ASSERT_NO_FATAL_FAILURE(CreateEncounter());
        EnableSupport();
        _source->AttackStop();
        _source->GetCombatManager().EndAllCombat();
        _player->GetCombatManager().EndAllCombat();
        _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
        _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        _player->setPowerType(POWER_MANA);
        _player->SetMaxPower(POWER_MANA, 20000);
        _player->SetPower(POWER_MANA, 20000);
        _supportPlayers.push_back(_player);
        _supportAis.push_back(std::make_unique<PlayerbotAI>(_player));
        auto& ai = *_supportAis.front();
        SupportExecutionPolicy::Refresh(ai);
        auto authority = ai.GetSupportState().CaptureControlAuthority();
        auto epoch = ai.GetSupportState().ControlEpoch();
        PveControlFence owner;
        owner.Realm = 42;
        owner.Run.Bytes.back() = 131;
        owner.Boot.Bytes.back() = 99;
        owner.ParticipantRevision = owner.AuthorityEpoch = 1;
        struct Restore
        {
            PveControlFence Owner;
            int32 Stance;
            ~Restore()
            {
                SharedPveActorClaims()->Release(Owner);
                sPlayerbotAIConfig.DefaultPetStance = Stance;
            }
        } restore{owner, sPlayerbotAIConfig.DefaultPetStance};
        PveClaimedControl control{_player->GetGUID().GetRawValue(), _player->GetSession()->GetSessionEpoch(),
                                  ai.GetInstanceEpoch(), epoch, authority};
        ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, {control.Guid}, std::vector<PveClaimedControl>{control}));
        ASSERT_TRUE(IsPveRunWaiting(ai));
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(510));
        // Match ScriptMgr::Initialize for this newly exercised native guardian hook domain.
        ScriptRegistry<PetScript>::InitEnabledHooksIfNeeded(PETHOOK_END);
        if (!sCreatureAIRegistry->HasItem("PetAI"))
            std::make_unique<CreatureAIFactory<PetAI>>("PetAI").release()->RegisterSelf();
        auto const* original = sSpellStore.LookupEntry(70907);
        ASSERT_TRUE(original);
        ASSERT_EQ(original->Effect[0], SPELL_EFFECT_SUMMON);
        ASSERT_EQ(original->EffectMiscValue[0], 510);
        auto const* properties = sSummonPropertiesStore.LookupEntry(original->EffectMiscValueB[0]);
        ASSERT_TRUE(properties);
        ASSERT_EQ(properties->Category, SUMMON_CATEGORY_PET);
        // Explicit isolated native summon input, not a bot cast, cooldown or lifetime proof.
        auto* summon = _map->SummonCreature(510, _player->GetPosition(), properties, 30000, _player, 70907);
        ASSERT_TRUE(summon);
        _ownedSummons.push_back(summon->GetGUID());
        auto* guardian = _player->GetGuardianPet();
        ASSERT_TRUE(guardian);
        ASSERT_EQ(guardian, summon);
        ASSERT_FALSE(_player->GetPet());
        ASSERT_TRUE(guardian->GetCharmInfo());
        ASSERT_TRUE(guardian->HasReactState(REACT_AGGRESSIVE));
        ASSERT_EQ(guardian->GetOwnerGUID(), _player->GetGUID());
        NewPetTrigger trigger(&ai);
        EXPECT_TRUE(trigger.IsActive());
        EXPECT_FALSE(trigger.IsActive());
        SetPetStanceAction stance(&ai);
        PetAttackAction attack(&ai);
        for (auto configured : {1, 0})
        {
            sPlayerbotAIConfig.DefaultPetStance = configured;
            ASSERT_TRUE(SupportExecutionPolicy::AllowAction(ai, stance));
            ASSERT_TRUE(ai.DoSpecificAction("set pet stance", Event(), true));
            auto expected = configured == 1 ? REACT_DEFENSIVE : REACT_PASSIVE;
            EXPECT_EQ(guardian->GetReactState(), expected);
            EXPECT_EQ(guardian->GetCharmInfo()->GetPlayerReactState(), expected);
            EXPECT_FALSE(SupportExecutionPolicy::AllowAction(ai, attack));
            EXPECT_FALSE(guardian->IsInCombat());
            EXPECT_FALSE(guardian->GetVictim());
            EXPECT_FALSE(_player->IsInCombat());
        }
        sPlayerbotAIConfig.DefaultPetStance = 2;
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(ai, stance));
        EXPECT_FALSE(ai.DoSpecificAction("set pet stance", Event(), true));
        EXPECT_TRUE(guardian->HasReactState(REACT_PASSIVE));
        if (follow)
        {
            sPlayerbotAIConfig.DefaultPetStance = 1;
            ASSERT_TRUE(ai.DoSpecificAction("set pet stance", Event(), true));
            auto* charm = guardian->GetCharmInfo();
            charm->SetCommandState(COMMAND_STAY);
            charm->SetIsCommandAttack(true);
            charm->SetIsAtStay(true);
            charm->SetIsReturning(false);
            charm->SetIsCommandFollow(false);
            charm->SetIsFollowing(true);
            charm->SetForcedSpell(31707);
            charm->SetForcedTargetGUID(_source->GetGUID());
            // Explicit queued-command input; no attack/cast or simulated arrival is supplied.
            ai.PetFollow();
            EXPECT_TRUE(charm->HasCommandState(COMMAND_FOLLOW));
            EXPECT_FALSE(charm->IsCommandAttack());
            EXPECT_FALSE(charm->IsAtStay());
            EXPECT_TRUE(charm->IsReturning());
            EXPECT_TRUE(charm->IsCommandFollow());
            EXPECT_FALSE(charm->IsFollowing());
            EXPECT_EQ(charm->GetForcedSpell(), 0);
            EXPECT_TRUE(charm->GetForcedTarget().IsEmpty());
            EXPECT_EQ(guardian->GetMotionMaster()->GetCurrentMovementGeneratorType(), FOLLOW_MOTION_TYPE);
            EXPECT_TRUE(guardian->HasReactState(REACT_DEFENSIVE));
            EXPECT_FALSE(guardian->GetVictim());
            EXPECT_FALSE(guardian->IsInCombat());
            RecordProperty("native_guardian_follow_command_invoked", 1);
            RecordProperty("native_guardian_follow_actual_arrival", 0);
        }
        EXPECT_EQ(ai.GetSupportState().CaptureControlAuthority(), authority);
        EXPECT_EQ(ai.GetSupportState().ControlEpoch(), epoch);
        EXPECT_TRUE(IsPveRunWaiting(ai));
        RecordProperty("native_guardian_original_entry", guardian->GetEntry());
        RecordProperty("native_guardian_original_summon_spell", 70907);
        RecordProperty("native_guardian_actual_pet_pointer", _player->GetPet() ? 1 : 0);
        RecordProperty("native_guardian_native_initial_aggressive", 1);
        RecordProperty("native_guardian_safe_stance_controls", 2);
        RecordProperty("native_guardian_aggressive_action_rejected", 1);
        RecordProperty("native_guardian_supplied_initial_summon", 1);
        RecordProperty("native_guardian_unintended_frontier_combat_resolved", 0);
    }

    void CreateTideGroup(bool plan = true, bool queen = false)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter(0, false, queen));
        EnableSupport();
        if (!sCreatureAIRegistry->HasItem("TotemAI"))
            std::make_unique<CreatureAIFactory<TotemAI>>("TotemAI").release()->RegisterSelf();
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadPlayerTotemModels();
        sObjectMgr->LoadItemTemplates();
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(5177));
        ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(10467));
        ASSERT_EQ(sObjectMgr->GetCreatureTemplate(10467)->spells[0], 16191u);
        _supportPlayers.push_back(_player);
        for (std::uint32_t index = 1; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(960200 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_DRAENEI);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_SHAMAN);
            player->SetLevel(80);
            player->SetMaxHealth(100000);
            player->SetHealth(100000);
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 100000);
            player->SetCreateMana(100000);
            player->SetPower(POWER_MANA, index == 1 ? 10000 : 90000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            _supportPlayers.push_back(player);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(_supportAis.back());
            ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(_source));
            ASSERT_TRUE(player->addSpell(16190, SPEC_MASK_ALL, true));
            ASSERT_TRUE(player->StoreNewItemInBestSlots(5177, 1));
            ASSERT_TRUE(player->HasItemTotemCategory(5));
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        _supportGroup->SetLfgRoles(_supportPlayers[1]->GetGUID(), lfg::PLAYER_ROLE_HEALER);
        for (auto* player : _supportPlayers)
        {
            player->SetGroup(_supportGroup.get(), 0);
            _map->InsertFixtureObject<Player>(*player);
        }
        _map->InsertFixtureObject<Creature>(*_source);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        if (plan)
            GroupSupportMgr::Instance().UpdateMap(_map.get());
    }

    void CheckNativeDivineGuardian(bool suppressApply, bool festergut = false, bool mixedArea = false,
                                   bool lateHuman = false)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter(0, festergut));
        EnableSupport();
        _supportPlayers.push_back(_player);
        for (std::uint32_t index = 1; index < 5; ++index)
        {
            auto* player = CreateTestPlayer(960100 + index);
            player->RemoveFromWorld();
            player->ResetMap();
            player->SetMap(_map.get());
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
            player->SetLevel(80);
            player->SetMaxHealth(100000);
            player->SetHealth(100000);
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 100000);
            player->SetPower(POWER_MANA, 100000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            player->AddToWorld();
            player->GetMapRef().link(_map.get(), player);
            ObjectAccessor::AddObject<Player>(player);
            _supportPlayers.push_back(player);
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(_supportAis.back());
            ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(_source));
            ASSERT_TRUE(player->addSpell(64205, SPEC_MASK_ALL, true));
            auto talent =
                std::make_unique<PlayerTalent>(PlayerTalent{PLAYERSPELL_NEW, player->GetActiveSpecMask(), 0, false});
            auto& talents = const_cast<PlayerTalentMap&>(player->GetTalentMap());
            ASSERT_FALSE(talents.count(53530));
            talents.emplace(53530, talent.release());
        }
        if (mixedArea)
        {
            // Human and one other member form a remote wing beyond the other three paladins' 30-yard area.
            _player->Relocate(45.0f, 0.0f, 0.0f);
            _supportPlayers.back()->Relocate(41.0f, 0.0f, 0.0f);
        }
        if (mixedArea || lateHuman)
        {
            _player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
            _player->setPowerType(POWER_MANA);
            _player->SetMaxPower(POWER_MANA, 100000);
            _player->SetPower(POWER_MANA, 100000);
            ASSERT_TRUE(_player->addSpell(64205, SPEC_MASK_ALL, true));
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
        for (auto* player : _supportPlayers)
        {
            player->SetGroup(_supportGroup.get(), 0);
            _map->InsertFixtureObject<Player>(*player);
        }
        _map->InsertFixtureObject<Creature>(*_source);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        auto roster = GroupRosterStore::Instance().Snapshot(_supportGroup->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster);
        ASSERT_EQ(roster->Members.front().Kind, RosterMemberKind::Human);
        for (auto const& member : roster->Members)
            ASSERT_NE(member.Kind, RosterMemberKind::Unknown);
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        for (auto const& ai : _supportAis)
        {
            ASSERT_EQ(ai->GetBot()->CastSpell(ai->GetBot(), 53530, true), SPELL_CAST_OK);
            ASSERT_TRUE(ai->GetBot()->HasAura(53530));
            ASSERT_EQ(KnownSupportSpell(*ai->GetBot(), AbilityFamily::DivineGuardian), 64205u);
            ASSERT_TRUE(_source->IsValidAttackTarget(ai->GetBot()));
            ASSERT_TRUE(ai->GetBot()->IsInCombatWith(_source));
            ASSERT_FALSE(ai->GetSupportState().IsPaused());
            ASSERT_TRUE(ai->CanCastSpell(64205, ai->GetBot()));
        }
        if (mixedArea)
        {
            ASSERT_EQ(_player->GetSession()->GetSessionOrigin(), SessionOrigin::HumanClient);
            ASSERT_EQ(_player->CastSpell(_player, 53530, true), SPELL_CAST_OK);
            ASSERT_EQ(_player->CastSpell(_player, 64205, false), SPELL_CAST_OK);
            ASSERT_TRUE(_player->HasAura(64205, _player->GetGUID()));
            ASSERT_TRUE(_player->HasAura(70940, _player->GetGUID()));
            ASSERT_TRUE(_supportPlayers.back()->HasAura(70940, _player->GetGUID()));
            ASSERT_FALSE(_supportPlayers[1]->HasAura(70940));
        }
        ASSERT_EQ(_source->CastSpell(_source, festergut ? 69195u : 70541u, false), SPELL_CAST_OK);
        std::this_thread::sleep_for(std::chrono::milliseconds(260));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto ledger = _supportAis.front()->GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        auto tasks = ledger->Snapshot();
        ASSERT_EQ(tasks.size(), 1u);
        auto token = tasks.front().Token;
        EXPECT_TRUE(GroupSupportMgr::Instance().IsTriggerCurrent(_map.get(), tasks.front().Trigger));
        auto stripped = tasks.front().Trigger;
        stripped.SourceExecutedAt.reset();
        EXPECT_FALSE(GroupSupportMgr::Instance().IsTriggerCurrent(_map.get(), stripped));
        ASSERT_EQ(tasks.front().Family, AbilityFamily::DivineGuardian);
        EXPECT_EQ(tasks.front().Recipients.size(), mixedArea ? 3u : 5u);
        if (mixedArea)
        {
            auto const& recipients = tasks.front().Recipients;
            for (auto* remote : {_supportPlayers.front(), _supportPlayers.back()})
                EXPECT_EQ(std::find(recipients.begin(), recipients.end(), remote->GetGUID().GetRawValue()),
                          recipients.end());
        }
        auto actor = std::find_if(_supportAis.begin(), _supportAis.end(), [&](auto const& ai)
                                  { return ai->GetBot()->GetGUID().GetRawValue() == token.Actor.Guid; });
        ASSERT_NE(actor, _supportAis.end());
        auto& ai = **actor;
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        if (lateHuman)
        {
            auto spare = std::find_if(_supportAis.begin(), _supportAis.end(),
                                      [&](auto const& other) { return other.get() != &ai; });
            ASSERT_NE(spare, _supportAis.end());
            auto& backup = **spare;
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 64205, backup.GetBot()));
            ASSERT_EQ(_player->GetSession()->GetSessionOrigin(), SessionOrigin::HumanClient);
            ASSERT_EQ(_player->CastSpell(_player, 53530, true), SPELL_CAST_OK);
            ASSERT_EQ(_player->CastSpell(_player, 64205, false), SPELL_CAST_OK);
            for (auto* recipient : _supportPlayers)
                ASSERT_TRUE(recipient->HasAura(70940, _player->GetGUID()));

            {
                SupportExecutionScope scope(ai.GetSupportState(), due);
                AssignedSupportCastAction cast(&ai);
                EXPECT_FALSE(cast.Execute(Event{}));
            }
            ResourceKey const cooldown{token.Actor.Guid, ResourceKind::SpellCooldown, 64205, 0};
            ASSERT_TRUE(ledger->HasResource(cooldown));
            ledger->Expire(tasks.front().CastWindow.End);
            EXPECT_FALSE(ledger->HasResource(cooldown));
            auto const* expired = ledger->Find(token);
            ASSERT_TRUE(expired);
            EXPECT_EQ(expired->State, TaskState::Expired);
            EXPECT_EQ(expired->CastIncarnation, 0u);
            EXPECT_EQ(expired->ObservedEvidence, 0u);
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 64205, backup.GetBot()));
            EXPECT_TRUE(_player->HasAura(64205, _player->GetGUID()));
            for (auto const& other : _supportAis)
                EXPECT_EQ(other->GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(64205)), 0u);
            return;
        }
        {
            ScopedPveAuraApplySuppression suppressed(suppressApply);
            ASSERT_EQ(suppressed.IsSuppressed(), suppressApply);
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto const* task = ledger->Find(token);
        ASSERT_TRUE(task);
        EXPECT_NE(task->CastIncarnation, 0u);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_REDIRECT_CANCELLED);
        EXPECT_FALSE(ai.GetBot()->HasAura(64205));
        for (auto* recipient : _supportPlayers)
        {
            auto* owner =
                mixedArea && (recipient == _player || recipient == _supportPlayers.back()) ? _player : ai.GetBot();
            EXPECT_TRUE(recipient->HasAura(70940, owner->GetGUID()));
        }
        if (mixedArea)
            EXPECT_TRUE(_player->HasAura(64205, _player->GetGUID()));
        EXPECT_GT(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(64205)), 0u);
        ASSERT_TRUE(task->Trigger.SourceExecutedAt);
        EXPECT_EQ(task->Trigger.SourceExecutedAt->load(), 0u);
        EXPECT_EQ(task->Outcome, TaskOutcome::Pending);
        if (suppressApply)
            return;  // Cleanup is required even if recipient-coverage callbacks were missed.
        auto previous = std::chrono::steady_clock::now();
        auto deadline = previous + std::chrono::seconds(4);
        while (std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            auto now = std::chrono::steady_clock::now();
            auto elapsed = static_cast<std::uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - previous).count());
            previous = now;
            _source->m_Events.Update(elapsed);
            NativeSupportSpellTick::Update(*_source, elapsed);
            for (auto* player : _supportPlayers)
            {
                player->m_Events.Update(elapsed);
                NativeSupportSpellTick::Update(*player, elapsed);
            }
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            GroupSupportMgr::Instance().UpdateMap(_map.get());
            task = ledger->Find(token);
            ASSERT_TRUE(task);
            if (task->Outcome == TaskOutcome::Success)
                break;
        }
        EXPECT_GT(task->Trigger.SourceExecutedAt->load(), task->CastAt);
        EXPECT_EQ(task->Outcome, TaskOutcome::Success);
        EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
    }

    void CheckNativeDivineSacrifice(bool assigned)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        for (auto const& actor : _supportAis)
            actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
        auto& ai = *_supportAis.front();
        auto* caster = ai.GetBot();
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        ASSERT_TRUE(caster->addSpell(64205, SPEC_MASK_ALL, true));
        ASSERT_EQ(KnownSupportSpell(*caster, AbilityFamily::DivineSacrifice), 64205u);
        ASSERT_EQ(KnownSupportSpell(*caster, AbilityFamily::DivineGuardian), 0u);
        if (assigned)
        {
            auto now = MonotonicNow();
            SupportRequest request{AbilityFamily::DivineSacrifice,
                                   caster->GetGUID().GetRawValue(),
                                   {},
                                   {now, now + 1000},
                                   {now, now + 20000},
                                   {}};
            auto result = GroupSupportMgr::Instance().Schedule(ai, request);
            ASSERT_TRUE(result.Decision.Allowed);
            auto due = ai.GetSupportState().DueIntent();
            ASSERT_TRUE(due);
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
            auto const* task = ai.GetSupportState().Reservations()->FindObservation(result.Token);
            ASSERT_TRUE(task);
            EXPECT_FALSE(task->ObservedEvidence & EVIDENCE_REDIRECT_CANCELLED);
        }
        else
            ASSERT_EQ(caster->CastSpell(caster, 64205, false), SPELL_CAST_OK);
        EXPECT_TRUE(caster->HasAura(64205, caster->GetGUID()));
        EXPECT_FALSE(caster->HasAura(70940));
    }

    void CheckNativeTankExternal(bool guardian, bool humanTank, bool reserved = false)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        struct RestoreThreshold
        {
            uint32 Previous = sPlayerbotAIConfig.CriticalHealth;
            ~RestoreThreshold() { sPlayerbotAIConfig.CriticalHealth = Previous; }
        } restore;
        sPlayerbotAIConfig.CriticalHealth = 25;
        auto& ai = *_supportAis.front();
        auto* caster = ai.GetBot();
        uint32 const id = guardian ? 47788u : 33206u;
        uint32 const other = guardian ? 33206u : 47788u;
        for (auto const& actor : _supportAis)
        {
            auto* priest = actor->GetBot();
            priest->removeSpell(16190, SPEC_MASK_ALL, false);
            priest->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
            priest->SetPower(POWER_MANA, priest->GetMaxPower(POWER_MANA));
            ASSERT_TRUE(priest->addSpell(id, SPEC_MASK_ALL, true));
        }
        if (!humanTank)
        {
            _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            sPlayerbotsMgr.AddPlayerbotData(_player, true);
            _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
            ASSERT_TRUE(_supportAis.back());
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        _source->GetThreatMgr().AddThreat(_player, 10000.0f, nullptr, true);
        ASSERT_EQ(_source->GetVictim(), _player);
        if (reserved)
        {
            GroupSupportMgr::Instance().UpdateMap(_map.get());
            auto now = MonotonicNow();
            SupportRequest existing;
            existing.Family = AbilityFamily::GuardianSpirit;
            existing.TargetGuid = _player->GetGUID().GetRawValue();
            existing.CastWindow = {now + 2000, now + 3000};
            existing.EffectWindow = {now + 2000, now + 13000};
            auto assigned = GroupSupportMgr::Instance().Schedule(ai, existing);
            ASSERT_TRUE(assigned.Decision.Allowed);
            _player->SetHealth(10000);
            std::this_thread::sleep_for(std::chrono::milliseconds(260));
            GroupSupportMgr::Instance().UpdateMap(_map.get());
            auto tasks = ai.GetSupportState().Reservations()->Snapshot();
            ASSERT_EQ(tasks.size(), 1u);
            EXPECT_EQ(tasks.front().Token, assigned.Token);
            EXPECT_EQ(tasks.front().Outcome, TaskOutcome::Pending);
            EXPECT_EQ(tasks.front().CastIncarnation, 0u);
            return;
        }
        _player->SetHealth(25000);
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto ledger = ai.GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        auto tasks = ledger->Snapshot();
        ASSERT_EQ(tasks.size(), 1u);
        EXPECT_EQ(tasks.front().Family, guardian ? AbilityFamily::GuardianSpirit : AbilityFamily::PainSuppression);
        EXPECT_EQ(tasks.front().TargetGuid, _player->GetGUID().GetRawValue());
        EXPECT_EQ(tasks.front().ObservedEvidence, 0u);
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_supportAis[1], id, _player));
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.isUseful());
            _player->SetHealth(25001);
            EXPECT_FALSE(cast.Execute(Event{}));
            _player->SetHealth(25000);
            ASSERT_TRUE(_source->Attack(_supportPlayers[2], true));
            EXPECT_FALSE(cast.Execute(Event{}));
            ASSERT_TRUE(_source->Attack(_player, true));
            ASSERT_TRUE(_player->AddAura(other, _player));
            EXPECT_FALSE(cast.Execute(Event{}));
            EXPECT_TRUE(_player->HasAura(other, _player->GetGUID()));
            _player->RemoveAurasDueToSpell(other);
            if (!guardian)
            {
                _source->GetThreatMgr().AddThreat(caster, 9600.0f, nullptr, true);
                EXPECT_FALSE(cast.Execute(Event{}));
                _source->GetThreatMgr().AddThreat(_player, 10000.0f, nullptr, true);
            }
            EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(id)), 0u);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto* aura = _player->GetAura(id, caster->GetGUID());
        ASSERT_TRUE(aura);
        EXPECT_GT(aura->GetDuration(), 0);
        ASSERT_TRUE(aura->GetEffect(EFFECT_0));
        EXPECT_EQ(aura->GetEffect(EFFECT_0)->GetAmount(), guardian ? 40 : -40);
        if (guardian)
        {
            ASSERT_TRUE(aura->GetEffect(EFFECT_1));
            EXPECT_EQ(aura->GetEffect(EFFECT_1)->GetAmount(), -1);
        }
        GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
        auto const* task = ledger->FindObservation(tasks.front().Token);
        ASSERT_TRUE(task);
        EXPECT_NE(task->CastIncarnation, 0u);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CAST_EXECUTED);
        EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
        EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(id)), 0u);
    }

    void CheckAutomaticSacrifice(bool refresh, bool preferGuardian)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        struct RestoreThreshold
        {
            uint32 Previous = sPlayerbotAIConfig.CriticalHealth;
            ~RestoreThreshold() { sPlayerbotAIConfig.CriticalHealth = Previous; }
        } restore;
        sPlayerbotAIConfig.CriticalHealth = 25;
        for (auto const& actor : _supportAis)
        {
            auto* bot = actor->GetBot();
            bot->removeSpell(16190, SPEC_MASK_ALL, false);
            bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));
        }
        auto& ai = *_supportAis.front();
        auto* caster = ai.GetBot();
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
        ASSERT_TRUE(caster->addSpell(6940, SPEC_MASK_ALL, true));
        _source->GetThreatMgr().AddThreat(_player, 10000.0f, nullptr, true);
        ASSERT_EQ(_source->GetVictim(), _player);
        _player->SetHealth(25000);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto ledger = ai.GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        EXPECT_TRUE(ledger->Snapshot().empty());
        auto* shield = caster->AddAura(642, caster);
        ASSERT_TRUE(shield);
        ASSERT_TRUE(caster->IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_ALL));
        if (preferGuardian)
        {
            auto* priest = _supportAis[1]->GetBot();
            priest->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
            ASSERT_TRUE(priest->addSpell(47788, SPEC_MASK_ALL, true));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(260));
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto tasks = ledger->Snapshot();
        ASSERT_EQ(tasks.size(), 1u);
        if (preferGuardian)
        {
            EXPECT_EQ(tasks.front().Family, AbilityFamily::GuardianSpirit);
            EXPECT_FALSE(ai.GetSupportState().DueIntent());
            return;
        }
        ASSERT_EQ(tasks.front().Family, AbilityFamily::HandOfSacrifice);
        EXPECT_EQ(tasks.front().TargetGuid, _player->GetGUID().GetRawValue());
        EXPECT_TRUE(tasks.front().CoverageWindow.IsValid());
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            auto duration = shield->GetDuration();
            shield->SetDuration(500);
            EXPECT_FALSE(cast.Execute(Event{}));
            shield->SetDuration(duration);
            ASSERT_TRUE(_player->AddAura(1044, _player));
            EXPECT_FALSE(cast.Execute(Event{}));
            EXPECT_TRUE(_player->HasAura(1044));
            _player->RemoveAurasDueToSpell(1044);
            ASSERT_TRUE(_player->AddAura(33206, _player));
            EXPECT_FALSE(cast.Execute(Event{}));
            _player->RemoveAurasDueToSpell(33206);
            EXPECT_FALSE(caster->GetSpellHistory()->HasCooldown(6940));
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto* hand = _player->GetAura(6940, caster->GetGUID());
        ASSERT_TRUE(hand);
        ASSERT_TRUE(hand->GetEffect(EFFECT_0));
        EXPECT_EQ(hand->GetEffect(EFFECT_0)->GetAmount(), 30);
        auto const* task = ledger->FindObservation(tasks.front().Token);
        ASSERT_TRUE(task);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_CAST_EXECUTED);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
        EXPECT_FALSE(task->HasExactCoverage(MonotonicNow()));
        auto observer = GroupSupportMgr::Instance().Observer(_map.get());
        ASSERT_TRUE(observer);
        if (refresh)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(2050));
            observer->Update(_map.get());
            EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
            EXPECT_EQ(task->Outcome, TaskOutcome::Success);
            ASSERT_EQ(caster->AddAura(6940, _player), hand);
        }

        // A tank swap must never transfer or re-target an already applied Hand.
        _source->GetThreatMgr().AddThreat(_supportPlayers[2], 50000.0f, nullptr, true);
        if (_source->GetVictim() != _supportPlayers[2])
            ASSERT_TRUE(_source->Attack(_supportPlayers[2], true));
        ASSERT_EQ(_source->GetVictim(), _supportPlayers[2]);
        ASSERT_TRUE(_player->HasAura(6940, caster->GetGUID()));
        EXPECT_FALSE(_supportPlayers[2]->HasAura(6940));
        caster->RemoveAurasDueToSpell(642);
        observer->Update(_map.get());
        EXPECT_EQ(_player->HasAura(6940, caster->GetGUID()), refresh);
        EXPECT_EQ(task->HasExactCoverage(MonotonicNow()), refresh);
        EXPECT_EQ(bool(task->ObservedEvidence & EVIDENCE_REDIRECT_CANCELLED), !refresh);
        EXPECT_TRUE(caster->IsAlive());
        EXPECT_TRUE(caster->GetSpellHistory()->HasCooldown(6940));
    }

    void CheckNativeDirectAura(bool refresh)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        for (auto const& actor : _supportAis)
            actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
        auto& ai = *_supportAis.front();
        auto* caster = ai.GetBot();
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_NIGHTELF);
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DRUID);
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        ASSERT_TRUE(caster->addSpell(22812, SPEC_MASK_ALL, true));
        auto now = MonotonicNow();
        SupportRequest request{AbilityFamily::Barkskin, caster->GetGUID().GetRawValue(), {}, {now, now + 1000},
                               {now, now + 5000},       {now + 200, now + 300}};
        auto assigned = GroupSupportMgr::Instance().Schedule(ai, request);
        ASSERT_TRUE(assigned.Decision.Allowed);
        auto ledger = ai.GetSupportState().Reservations();
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto* aura = caster->GetAura(22812, caster->GetGUID());
        ASSERT_TRUE(aura);
        ASSERT_TRUE(aura->GetEffect(EFFECT_1));
        EXPECT_EQ(aura->GetEffect(EFFECT_1)->GetAmount(), -20);
        EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(22812)), 0u);
        ASSERT_LT(MonotonicNow(), request.CoverageWindow.Begin);
        if (refresh)
        {
            ASSERT_TRUE(caster->AddAura(22812, caster));
            ASSERT_EQ(caster->GetAura(22812, caster->GetGUID()), aura);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
        auto const* task = ledger->FindObservation(assigned.Token);
        ASSERT_TRUE(task);
        EXPECT_NE(task->CastIncarnation, 0u);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
        if (refresh)
        {
            EXPECT_NE(task->Outcome, TaskOutcome::Success);
            EXPECT_FALSE(task->HasExactCoverage(MonotonicNow()));
        }
        else
        {
            EXPECT_EQ(task->Outcome, TaskOutcome::Success);
            EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
        }
        // The original native Barkskin AuraScript must still own its glyph cleanup.
        ASSERT_TRUE(caster->AddAura(63058, caster));
        EXPECT_TRUE(caster->HasAura(63058));
        caster->RemoveAurasDueToSpell(22812);
        EXPECT_FALSE(caster->HasAura(63058));
    }

    void CheckHumanRedirect(AbilityFamily family, uint32 root, uint32 proc, uint8 playerClass)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        auto* candidate = _supportPlayers[1];
        auto* tank = _supportPlayers[2];
        auto* other = _supportPlayers[3];
        auto* human = _player;
        ASSERT_EQ(human->GetSession()->GetSessionOrigin(), SessionOrigin::HumanClient);
        human->SetByteValue(UNIT_FIELD_BYTES_0, 0, playerClass == CLASS_HUNTER ? RACE_NIGHTELF : RACE_HUMAN);
        human->SetByteValue(UNIT_FIELD_BYTES_0, 1, playerClass);
        auto power = playerClass == CLASS_ROGUE ? POWER_ENERGY : POWER_MANA;
        human->setPowerType(power);
        human->SetMaxPower(power, playerClass == CLASS_ROGUE ? 100 : 100000);
        human->SetPower(power, human->GetMaxPower(power));
        ASSERT_TRUE(human->addSpell(root, SPEC_MASK_ALL, true));
        for (auto const& actor : _supportAis)
            actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);

        auto& ai = *_supportAis.front();
        ASSERT_EQ(candidate, ai.GetBot());
        candidate->SetByteValue(UNIT_FIELD_BYTES_0, 0, playerClass == CLASS_HUNTER ? RACE_NIGHTELF : RACE_HUMAN);
        candidate->SetByteValue(UNIT_FIELD_BYTES_0, 1, playerClass);
        candidate->setPowerType(power);
        candidate->SetMaxPower(power, playerClass == CLASS_ROGUE ? 100 : 100000);
        candidate->SetPower(power, candidate->GetMaxPower(power));
        ASSERT_TRUE(candidate->addSpell(root, SPEC_MASK_ALL, true));
        tank->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _supportGroup->SetLfgRoles(candidate->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
        ASSERT_TRUE(_source->Attack(tank, true));
        ai.GetAiObjectContext()->GetValue<Unit*>("current target")->Set(_source);
        _supportGroup->SetLfgRoles(human->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
        _supportGroup->SetLfgRoles(tank->GetGUID(), lfg::PLAYER_ROLE_TANK);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto observer = GroupSupportMgr::Instance().Observer(_map.get());
        ASSERT_TRUE(observer);
        ASSERT_TRUE(ThreatOpenerAvailable(*candidate, *tank, family));
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        auto ledger = ai.GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        auto const* task = ledger->Find(due->Token);
        ASSERT_TRUE(task);
        ASSERT_EQ(task->Family, family);
        ASSERT_EQ(task->OpenerEnemyGuid, _source->GetGUID().GetRawValue());
        ASSERT_EQ(task->TargetGuid, tank->GetGUID().GetRawValue());
        auto yields = [&]()
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            EXPECT_FALSE(cast.Execute(Event{}));
            EXPECT_EQ(task->CastIncarnation, 0u);
            EXPECT_FALSE(candidate->GetThreatMgr().HasRedirects());
            EXPECT_EQ(candidate->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(root)), 0u);
        };
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.isUseful());
            ASSERT_TRUE(cast.isPossible());
        }
        // Simulate human input through a normal native cast. No assignment or AI action is issued to this session.
        ASSERT_EQ(human->CastSpell(tank, root, false), SPELL_CAST_OK);
        ASSERT_TRUE(human->GetThreatMgr().HasRedirects());
        ASSERT_TRUE(human->HasAura(root, human->GetGUID()));
        ASSERT_FALSE(tank->HasAura(57933));
        EXPECT_TRUE(observer->ActiveRedirect(*tank, root));
        yields();
        EXPECT_FALSE(ThreatOpenerAvailable(*candidate, *tank, family));
        EXPECT_TRUE(ThreatOpenerAvailable(*candidate, *other, family));
        EXPECT_TRUE(ThreatOpenerAvailable(
            *candidate, *tank, root == 34477 ? AbilityFamily::TricksOfTheTrade : AbilityFamily::Misdirection));
        auto phase = human->GetPhaseMask();
        human->SetPhaseMask(2, false);
        EXPECT_TRUE(ThreatOpenerAvailable(*candidate, *tank, family));
        human->SetPhaseMask(phase, false);
        DamageInfo damage(human, _source, 100, nullptr, SPELL_SCHOOL_MASK_NORMAL, DIRECT_DAMAGE);
        Unit::ProcSkillsAndAuras(human, _source, PROC_FLAG_DONE_MELEE_AUTO_ATTACK, 0, PROC_EX_NORMAL_HIT, 100,
                                 BASE_ATTACK, nullptr, nullptr, -1, nullptr, &damage);
        ASSERT_TRUE(human->HasAura(proc, human->GetGUID()));
        EXPECT_FALSE(human->HasAura(root));
        EXPECT_TRUE(observer->ActiveRedirect(*tank, root));
        yields();
        EXPECT_FALSE(ThreatOpenerAvailable(*candidate, *tank, family));
        human->RemoveAurasDueToSpell(proc);
        EXPECT_FALSE(observer->ActiveRedirect(*tank, root));
        EXPECT_FALSE(human->GetThreatMgr().HasRedirects());
        EXPECT_EQ(ThreatOpenerAvailable(*candidate, *tank, family), !tank->HasAura(57933));
        ai.GetAiObjectContext()->GetValue<Unit*>("current target")->Set(nullptr);
        _source->AttackStop();
    }

    void CheckNativeThreatTransfer(AbilityFamily family, std::uint32_t root, std::uint32_t proc,
                                   std::uint8_t casterClass, std::uint32_t targetBuff = 0, unsigned unrelated = 0)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
        for (auto const& actor : _supportAis)
            actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
        auto& ai = *_supportAis.front();
        auto* caster = ai.GetBot();
        auto* tank = _supportPlayers[2];
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, casterClass == CLASS_HUNTER ? RACE_NIGHTELF : RACE_HUMAN);
        caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, casterClass);
        auto power = casterClass == CLASS_ROGUE ? POWER_ENERGY : POWER_MANA;
        caster->setPowerType(power);
        caster->SetMaxPower(power, casterClass == CLASS_ROGUE ? 100 : 100000);
        caster->SetPower(power, caster->GetMaxPower(power));
        tank->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
        tank->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        _supportGroup->SetLfgRoles(caster->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
        _supportGroup->SetLfgRoles(tank->GetGUID(), lfg::PLAYER_ROLE_TANK);
        if (unrelated >= 5)
        {
            if (unrelated == 6)
            {
                ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
                GroupSupportMgr::Instance().UpdateMap(_map.get());
                ASSERT_TRUE(GroupSupportMgr::Instance().Observer(_map.get()));
            }
            else
                ASSERT_FALSE(GroupSupportMgr::Instance().Observer(_map.get()));
            ASSERT_TRUE(caster->AddAura(root, caster));
            if (unrelated == 6)
                GroupSupportMgr::Instance().DestroyMap(_map.get());
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        // Bind before learning the root so this case supplies the assignment, not the opener planner.
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        ASSERT_TRUE(caster->addSpell(root, SPEC_MASK_ALL, true));
        if (unrelated >= 5)
        {
            // Native aura application correctly holds the cooldown. Reset is an explicit
            // fixture input isolating source ownership across an existing aura lifecycle.
            ASSERT_FALSE(ObserveSupportCooldown(*caster, *sSpellMgr->GetSpellInfo(root)));
            caster->GetSpellHistory()->ResetCooldown(root);
        }
        auto ledger = ai.GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        auto now = MonotonicNow();
        SupportRequest request{family, tank->GetGUID().GetRawValue(), {}, {now, now + 1000}, {now, now + 20000}, {}};
        auto assigned = GroupSupportMgr::Instance().Schedule(ai, request);
        ASSERT_TRUE(assigned.Decision.Allowed) << static_cast<unsigned>(assigned.Decision.Reason);
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        ASSERT_EQ(due->Token, assigned.Token);
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        ASSERT_TRUE(caster->HasAura(root, caster->GetGUID()));
        ASSERT_TRUE(caster->GetThreatMgr().HasRedirects());
        ASSERT_TRUE(ledger->FindObservation(assigned.Token));
        EXPECT_NE(ledger->FindObservation(assigned.Token)->CastIncarnation, 0u);
        EXPECT_NE(ledger->FindObservation(assigned.Token)->Outcome, TaskOutcome::Success);
        auto beforeTank = _source->GetThreatMgr().GetThreat(tank, true);
        auto beforeCaster = _source->GetThreatMgr().GetThreat(caster, true);
        if (unrelated == 1)
        {
            // A native aura with the expected ID is not a child of this assigned cast.
            ASSERT_TRUE(caster->AddAura(proc, caster));
            if (targetBuff)
                ASSERT_TRUE(caster->AddAura(targetBuff, tank));
            GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
            EXPECT_NE(ledger->FindObservation(assigned.Token)->Outcome, TaskOutcome::Success);
            return;
        }
        if (unrelated == 2 || unrelated >= 5)
        {
            // The core can refresh the same native Aura object without an OnAuraApply callback.
            auto* previous = caster->GetAura(root, caster->GetGUID());
            ASSERT_TRUE(caster->AddAura(root, caster));
            ASSERT_EQ(caster->GetAura(root, caster->GetGUID()), previous);
        }
        if (unrelated == 3)
            tank->ApplySpellImmune(57933, IMMUNITY_ID, 57933, true);
        if (unrelated == 4)
            tank->SetPhaseMask(2, false);
        // Native proc input is a fixture damage event; native scripts own child casts and source removal.
        DamageInfo damage(caster, _source, 100, nullptr, SPELL_SCHOOL_MASK_NORMAL, DIRECT_DAMAGE);
        Unit::ProcSkillsAndAuras(caster, _source, PROC_FLAG_DONE_MELEE_AUTO_ATTACK, 0, PROC_EX_NORMAL_HIT, 100,
                                 BASE_ATTACK, nullptr, nullptr, -1, nullptr, &damage);
        ASSERT_TRUE(caster->HasAura(proc, caster->GetGUID()));
        EXPECT_FALSE(caster->HasAura(root, caster->GetGUID()));
        if (targetBuff)
            EXPECT_EQ(tank->HasAura(targetBuff, caster->GetGUID()), unrelated != 3);
        _source->GetThreatMgr().AddThreat(caster, 100.0f, nullptr, true);
        EXPECT_FLOAT_EQ(_source->GetThreatMgr().GetThreat(tank, true) - beforeTank, unrelated == 4 ? 0.0f : 100.0f);
        EXPECT_FLOAT_EQ(_source->GetThreatMgr().GetThreat(caster, true) - beforeCaster, 0.0f);
        EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(root)), 0u);
        GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
        auto const* task = ledger->FindObservation(assigned.Token);
        ASSERT_TRUE(task);
        if (unrelated)
            EXPECT_NE(task->Outcome, TaskOutcome::Success);
        else
            EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    }

    void CheckNativeHeroism(std::uint32_t firstSpell, bool humanFirst)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"));
        ASSERT_NO_FATAL_FAILURE(CreateEncounter());
        EnableSupport();
        auto const secondSpell = firstSpell == 32182 ? 2825u : 32182u;
        auto const firstLock = firstSpell == 32182 ? 57723u : 57724u;
        auto const secondLock = firstSpell == 32182 ? 57724u : 57723u;
        for (auto id : {firstSpell, secondSpell})
        {
            auto const* info = sSpellMgr->GetSpellInfo(id);
            ASSERT_TRUE(info);
            ASSERT_EQ(info->GetDuration(), 40000);
            ASSERT_EQ(info->ExcludeTargetAuraSpell, id == 32182 ? 57723u : 57724u);
            ASSERT_TRUE(info->HasAttribute(SPELL_ATTR2_IGNORE_LINE_OF_SIGHT));
            auto scripts = sObjectMgr->GetSpellScriptsBounds(id);
            auto scriptId = sObjectMgr->GetScriptId(id == 32182 ? "spell_sha_heroism" : "spell_sha_bloodlust");
            ASSERT_NE(scriptId, 0u);
            ASSERT_TRUE(
                std::any_of(scripts.first, scripts.second, [&](auto const& row) { return row.second == scriptId; }));
            ASSERT_TRUE(ScriptRegistry<SpellScriptLoader>::GetScriptById(scriptId));
        }
        // Supplied ten-player formation, one HumanClient and nine headless players.
        // Train exactly two shamans. The other faction's spell is an independent
        // shaman's root, sharing a native group and faction in this cross-faction fixture.
        _supportPlayers.push_back(_player);
        for (std::uint32_t i = 0; i < 10; ++i)
        {
            auto* player = i ? CreateTestPlayer(974100 + i) : _player;
            auto id = i == 1 ? (humanFirst ? secondSpell : firstSpell)
                             : (humanFirst && i == 0 ? firstSpell : (!humanFirst && i == 6 ? secondSpell : 0u));
            if (i)
            {
                player->RemoveFromWorld();
                player->ResetMap();
                player->SetMap(_map.get());
                player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
                player->SetLevel(80);
                player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                player->SetMaxHealth(100000);
                player->SetHealth(100000);
                player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            }
            player->SetByteValue(UNIT_FIELD_BYTES_0, 0, id == 2825 ? RACE_ORC : RACE_DRAENEI);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, id ? CLASS_SHAMAN : CLASS_MAGE);
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 100000);
            player->SetCreateMana(100000);
            player->SetPower(POWER_MANA, 100000);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            // The stripped test player has no equipped attack times. Native haste
            // rescales all three live timers by the current nonzero interval.
            for (auto attack : {BASE_ATTACK, OFF_ATTACK, RANGED_ATTACK})
                player->SetAttackTime(attack, 2000);
            player->Relocate(2.0f + i, 3.0f, 0.0f);
            if (i)
            {
                player->AddToWorld();
                player->GetMapRef().link(_map.get(), player);
                ObjectAccessor::AddObject<Player>(player);
                _supportPlayers.push_back(player);
                sPlayerbotsMgr.AddPlayerbotData(player, true);
                _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
                ASSERT_TRUE(_supportAis.back());
                ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(_source));
            }
            if (id)
                ASSERT_TRUE(player->addSpell(id, SPEC_MASK_ALL, true));
            ASSERT_EQ(KnownSupportSpell(*player, AbilityFamily::Heroism), id);
            ASSERT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Available);
        }
        _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers, 974130);
        _supportGroup->SetFixtureRaid(true);
        _supportGroup->SetFixtureRaidSubgroups();
        for (std::size_t i = 0; i < _supportPlayers.size(); ++i)
        {
            _supportPlayers[i]->SetGroup(_supportGroup.get(), static_cast<std::uint8_t>(i / 5));
            _map->InsertFixtureObject<Player>(*_supportPlayers[i]);
        }
        _map->InsertFixtureObject<Creature>(*_source);
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        auto roster = GroupRosterStore::Instance().Snapshot(_supportGroup->GetGUID().GetRawValue(), MonotonicNow());
        ASSERT_TRUE(roster && roster->Raid);
        ASSERT_EQ(roster->Members.size(), 10u);
        auto& ai = *_supportAis.front();
        auto* bot = ai.GetBot();
        auto* backup = _supportPlayers[6];
        auto& backupAi = *_supportAis[5];
        ASSERT_NE(bot->GetSubGroup(), backup->GetSubGroup());
        auto const botSpell = humanFirst ? secondSpell : firstSpell;
        auto ledger = ai.GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, botSpell, bot));
        auto now = MonotonicNow();
        SupportRequest request{
            AbilityFamily::Heroism, bot->GetGUID().GetRawValue(), {}, {now, now + 3000}, {now, now + 5000}, {}};
        for (auto* member : _supportPlayers)
            if (humanFirst || member != backup)
                request.Recipients.push_back(member->GetGUID().GetRawValue());
        auto assignment = GroupSupportMgr::Instance().Schedule(ai, request);
        ASSERT_TRUE(assignment.Decision.Allowed) << static_cast<int>(assignment.Decision.Reason);
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        ASSERT_TRUE(ledger->HasResource(HeroismGroupKey(roster->GroupGuid)));
        auto* first = humanFirst ? static_cast<Player*>(_player) : bot;
        if (humanFirst)
        {
            // The original human cast wins after the other shaman was assigned.
            ASSERT_EQ(first->GetSession()->GetSessionOrigin(), SessionOrigin::HumanClient);
            ASSERT_EQ(first->CastSpell(first, firstSpell, TRIGGERED_NONE), SPELL_CAST_OK);
        }
        else
        {
            auto competing = request;
            competing.TargetGuid = backup->GetGUID().GetRawValue();
            EXPECT_EQ(GroupSupportMgr::Instance().Schedule(backupAi, competing).Decision.Reason,
                      SupportReason::ResourceReserved);
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backupAi, secondSpell, backup));
            EXPECT_FALSE(backup->GetSpellHistory()->HasCooldown(secondSpell));
            // Miss only the second shaman. The other subgroup still has four recipients.
            backup->SetPhaseMask(2, false);
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        ASSERT_TRUE(first->GetSpellHistory()->HasCooldown(firstSpell));
        for (auto* member : _supportPlayers)
        {
            if (!humanFirst && member == backup)
            {
                EXPECT_EQ(ObserveHeroismStatus(*member), HeroismStatus::Available);
                continue;
            }
            auto* haste = member->GetAura(firstSpell, first->GetGUID());
            ASSERT_TRUE(haste) << member->GetGUID().GetRawValue();
            ASSERT_TRUE(haste->GetEffect(EFFECT_0));
            ASSERT_TRUE(haste->GetEffect(EFFECT_2));
            EXPECT_EQ(haste->GetEffect(EFFECT_0)->GetAuraType(), SPELL_AURA_MOD_MELEE_RANGED_HASTE);
            EXPECT_EQ(haste->GetEffect(EFFECT_2)->GetAuraType(), SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK);
            EXPECT_GT(haste->GetEffect(EFFECT_0)->GetAmount(), 0);
            EXPECT_GT(haste->GetEffect(EFFECT_2)->GetAmount(), 0);
            EXPECT_LT(member->GetFloatValue(UNIT_FIELD_BASEATTACKTIME), 2000.0f);
            EXPECT_LT(member->GetFloatValue(UNIT_MOD_CAST_SPEED), 1.0f);
            // spell_sha_*::ApplyDebuff is an AfterHit self-cast on each actual recipient.
            auto* lockout = member->GetAura(firstLock, member->GetGUID());
            ASSERT_TRUE(lockout) << member->GetGUID().GetRawValue();
            EXPECT_EQ(lockout->GetMaxDuration(), 600000);
            EXPECT_FALSE(member->HasAura(secondLock));
            EXPECT_FALSE(member->HasAura(secondSpell));
        }
        auto const* task = ledger->FindObservation(assignment.Token);
        ASSERT_TRUE(task);
        if (humanFirst)
        {
            EXPECT_FALSE(CanDeliverHeroism(*bot, botSpell, *roster, request.Recipients));
            {
                SupportExecutionScope scope(ai.GetSupportState(), due);
                AssignedSupportCastAction cast(&ai);
                EXPECT_FALSE(cast.isPossible());
                EXPECT_FALSE(cast.Execute(Event{}));
            }
            EXPECT_FALSE(bot->GetSpellHistory()->HasCooldown(botSpell));
            EXPECT_FALSE(task->CastIncarnation);
            EXPECT_TRUE(task->Effects.empty());
            EXPECT_NE(task->Outcome, TaskOutcome::Success);
            for (auto* member : _supportPlayers)
            {
                member->RemoveAurasDueToSpell(firstSpell);
                EXPECT_EQ(ObserveHeroismStatus(*member), HeroismStatus::Locked);
            }
            EXPECT_FALSE(CanDeliverHeroism(*bot, botSpell, *roster, {}));
            SupportExecutionScope scope(ai.GetSupportState(), due);
            EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, botSpell, bot));
            return;
        }

        ASSERT_TRUE(task->CastIncarnation);
        EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
        EXPECT_EQ(task->Outcome, TaskOutcome::Success);
        EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
        EXPECT_EQ(task->ObservedRecipients.size(), request.Recipients.size());
        backup->SetPhaseMask(1, false);
        EXPECT_FALSE(CanDeliverHeroism(*backup, secondSpell, *roster, {}));
        // A newly attached player can cast directly. Remove a single haste buff
        // to prove that even the opposite debuff alone prevents a second hit.
        _player->RemoveAurasDueToSpell(firstSpell);
        ASSERT_TRUE(_player->HasAura(firstLock));
        backup->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backupAi, secondSpell, backup));
        ASSERT_EQ(backup->CastSpell(backup, secondSpell, TRIGGERED_NONE), SPELL_CAST_OK);
        EXPECT_TRUE(backup->HasAura(secondSpell, backup->GetGUID()));
        EXPECT_TRUE(backup->HasAura(secondLock, backup->GetGUID()));
        EXPECT_FALSE(backup->HasAura(firstLock));
        for (auto* member : _supportPlayers)
            if (member != backup)
            {
                EXPECT_FALSE(member->HasAura(secondSpell));
                EXPECT_FALSE(member->HasAura(secondLock));
                EXPECT_TRUE(member->HasAura(firstLock, member->GetGUID()));
            }
        EXPECT_EQ(task->ObservedRecipients.size(), request.Recipients.size());
    }

    void CheckNativeTideRotation(bool interrupt)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
        auto ledger = _supportAis.front()->GetSupportState().Reservations();
        ASSERT_TRUE(ledger);
        auto tasks = ledger->Snapshot();
        ASSERT_EQ(tasks.size(), 1u);
        auto token = tasks.front().Token;
        auto actor = std::find_if(_supportAis.begin(), _supportAis.end(), [&](auto const& ai)
                                  { return ai->GetBot()->GetGUID().GetRawValue() == token.Actor.Guid; });
        ASSERT_NE(actor, _supportAis.end());
        auto& ai = **actor;
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        {
            SupportExecutionScope scope(ai.GetSupportState(), due);
            AssignedSupportCastAction cast(&ai);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto summon = ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
        auto* totem = ObjectAccessor::GetCreature(*ai.GetBot(), summon);
        ASSERT_TRUE(totem);
        auto const* task = ledger->FindObservation(token);
        ASSERT_TRUE(task);
        ASSERT_EQ(task->NativeSourceGuid, summon.GetRawValue());
        auto firstWindowEnd = task->EffectWindow.End;
        auto healerMana = _supportPlayers[1]->GetPower(POWER_MANA);
        auto began = std::chrono::steady_clock::now();
        auto previous = began;
        bool changed = false;
        bool interrupted = false;
        while (MonotonicNow() <= firstWindowEnd + 500)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            auto now = std::chrono::steady_clock::now();
            auto elapsed = static_cast<std::uint32_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - previous).count());
            previous = now;
            if (ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] == summon)
                totem->Update(elapsed);
            for (auto* player : _supportPlayers)
            {
                player->m_Events.Update(elapsed);
                NativeSupportSpellTick::Update(*player, elapsed);
            }
            task = ledger->FindObservation(token);
            ASSERT_TRUE(task);
            if (interrupt && !interrupted && !task->Effects.empty() && !task->Effects.front().Pulses.empty())
            {
                totem->ToTotem()->UnSummon();
                interrupted = true;
            }
            if (!changed && now - began >= std::chrono::milliseconds(500))
            {
                _supportGroup->SetLfgRoles(_supportPlayers[2]->GetGUID(), lfg::PLAYER_ROLE_NONE);
                changed = true;
            }
            ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
            GroupSupportMgr::Instance().UpdateMap(_map.get());
        }
        EXPECT_TRUE(changed);
        EXPECT_EQ(interrupted, interrupt);
        EXPECT_FALSE(ledger->Find(token));
        task = ledger->FindObservation(token);
        ASSERT_TRUE(task);
        EXPECT_TRUE(task->AssignmentRevoked);
        EXPECT_FALSE(ledger->CheckIntent(*due, token.Actor, token.ActorControlEpoch, MonotonicNow()).Allowed);
        EXPECT_GT(task->NativeSourceEndedAt, task->CastAt);
        EXPECT_TRUE(ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
        EXPECT_FALSE(totem->HasAura(16191));
        EXPECT_GT(_supportPlayers[1]->GetPower(POWER_MANA), healerMana);
        ASSERT_FALSE(task->Effects.empty());
        auto expectedPulses = interrupt ? 1u : 4u;
        EXPECT_TRUE(std::all_of(task->Effects.begin(), task->Effects.end(),
                                [&](auto const& effect) { return effect.Pulses.size() == expectedPulses; }));
        EXPECT_EQ(task->Outcome, interrupt ? TaskOutcome::Partial : TaskOutcome::Success);
        EXPECT_EQ(task->HasExactCoverage(MonotonicNow()), !interrupt);
        RecordProperty("native_tide_root_duration_ms", sSpellMgr->GetSpellInfo(16190)->GetDuration());
        RecordProperty("native_tide_observed_pulses", static_cast<int>(task->Effects.front().Pulses.size()));
        EXPECT_GT(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
        auto rotated = ledger->Snapshot();
        ASSERT_EQ(rotated.size(), 2u);
        auto nextTask =
            std::find_if(rotated.begin(), rotated.end(), [&](auto const& value) { return value.Token != token; });
        ASSERT_NE(nextTask, rotated.end());
        EXPECT_EQ(nextTask->Family, AbilityFamily::ManaTide);
        EXPECT_NE(nextTask->Token.Actor.Guid, token.Actor.Guid);
        auto nextActor =
            std::find_if(_supportAis.begin(), _supportAis.end(), [&](auto const& value)
                         { return value->GetBot()->GetGUID().GetRawValue() == nextTask->Token.Actor.Guid; });
        ASSERT_NE(nextActor, _supportAis.end());
        auto& nextAi = **nextActor;
        auto nextDue = nextAi.GetSupportState().DueIntent();
        ASSERT_TRUE(nextDue);
        {
            SupportExecutionScope scope(nextAi.GetSupportState(), nextDue);
            AssignedSupportCastAction cast(&nextAi);
            ASSERT_TRUE(cast.Execute(Event{}));
        }
        auto secondSummon = nextAi.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
        EXPECT_NE(secondSummon, summon);
        auto* secondTotem = ObjectAccessor::GetCreature(*nextAi.GetBot(), secondSummon);
        ASSERT_TRUE(secondTotem);
        EXPECT_EQ(secondTotem->GetOwnerGUID(), nextAi.GetBot()->GetGUID());
        EXPECT_TRUE(secondTotem->HasAura(16191));
        EXPECT_GT(nextAi.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
        EXPECT_EQ(ledger->Snapshot().size(), 2u);
    }

    std::vector<std::uint64_t> BindingMembers() const
    {
        std::vector<std::uint64_t> members;
        for (auto* player : _supportPlayers)
            members.push_back(player->GetGUID().GetRawValue());
        return members;
    }

    void PrepareAdmissionGroup(bool raid = true)
    {
        ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
        _source->AttackStop();
        _source->GetCombatManager().EndAllCombat();
        for (auto* player : _supportPlayers)
        {
            player->GetCombatManager().EndAllCombat();
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            player->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_NORMAL);
            player->RemoveFromGrid();
            player->RemoveFromWorld();
            player->GetMapRef().unlink();
            player->ResetMap();
            player->SetMap(GetTestMap());
            player->AddToWorld();
            player->GetMapRef().link(GetTestMap(), player);
        }
        _supportGroup->SetFixtureRaid(raid);
        ASSERT_FALSE(sGroupMgr->GetGroupByGUID(_supportGroup->GetGUID().GetCounter()));
        sGroupMgr->AddGroup(_supportGroup.get());
        _admissionGroupRegistered = true;
    }

    bool _admissionGroupRegistered = false;

    void BindFixtureMember(std::size_t member, std::uint32_t instance, bool permanent,
                           Difficulty difficulty = RAID_DIFFICULTY_10MAN_NORMAL, std::uint32_t map = 631)
    {
        ASSERT_LT(member, _supportPlayers.size());
        auto* save = sInstanceSaveMgr->AddInstanceSave(map, instance, difficulty);
        ASSERT_TRUE(save);
        auto const* nativeDifficulty = GetMapDifficultyData(map, difficulty);
        ASSERT_TRUE(nativeDifficulty);
        if (nativeDifficulty->resetTime)
            save->SetResetTime(GameTime::GetGameTime().count() + nativeDifficulty->resetTime);
        auto* player = _supportPlayers[member];
        if (!NativeSupportBindingStorage::Contains(player->GetGUID()))
            _ownedBindingStorage.push_back(player->GetGUID().GetRawValue());
        sInstanceSaveMgr->PlayerCreateBoundInstancesMaps(player->GetGUID());
        ASSERT_TRUE(sInstanceSaveMgr->PlayerBindToInstance(player->GetGUID(), save, permanent, player));
        _boundMembers.emplace_back(player->GetGUID().GetRawValue(), map,
                                   static_cast<std::uint8_t>(save->GetDifficulty()));
    }

    static constexpr std::array<std::uint32_t, 4> PungentVariants{69195, 71219, 73031, 73032};
    static constexpr std::array<std::uint32_t, 4> ReaperVariants{69409, 73797, 73798, 73799};
    static constexpr std::array<std::uint32_t, 14> QueenSpells{70867, 71473, 71532, 71533, 70879, 71525, 71530,
                                                               71531, 70877, 71474, 70946, 71475, 71476, 71477};
    static constexpr std::array<std::uint32_t, 4> InfestVariants{70541, 73779, 73780, 73781};
    static inline bool _charactersOpen = false;
    static inline bool _worldOpen = false;
    static inline bool _ready = false;
    static inline std::vector<std::uint32_t> _spells;
    std::uint64_t _incarnation = 0;
    EncounterCastSignals _signals;
    std::unique_ptr<Map> _base;
    std::unique_ptr<NativeSupportInstanceMap> _map;
    InstanceScript* _instance = nullptr;
    TestPlayer* _player = nullptr;
    TestCreature* _source = nullptr;
    TestCreature* _clone = nullptr;
    bool _supportConfigured = false;
    bool _enabled = false;
    bool _supportEnabled = false;
    std::uint32_t _mediumMana = 0;
    std::uint32_t _highMana = 0;
    std::vector<std::tuple<std::uint64_t, std::uint32_t, std::uint8_t>> _boundMembers;
    std::vector<std::uint64_t> _ownedBindingStorage;
    std::vector<Player*> _supportPlayers;
    std::vector<ObjectGuid> _ownedSummons;
    std::vector<std::unique_ptr<PlayerbotAI>> _supportAis;
    std::unique_ptr<NativeSupportFixtureGroup> _supportGroup;
};

TEST_F(PveNativeEncounterDatabaseTest, NativeTocrIcehowl10Normal)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        GTEST_SKIP() << "Requires the isolated Trial of the Crusader fixture";
    CheckNativeTocr(0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTocrIcehowl25Normal)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        GTEST_SKIP() << "Requires the isolated Trial of the Crusader fixture";
    CheckNativeTocr(1);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTocrIcehowl10Heroic)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        GTEST_SKIP() << "Requires the isolated Trial of the Crusader fixture";
    CheckNativeTocr(2);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTocrIcehowl25Heroic)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_TOCR_TEST"))
        GTEST_SKIP() << "Requires the isolated Trial of the Crusader fixture";
    CheckNativeTocr(3);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNexusNormalSphereInteractions)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
        GTEST_SKIP();
    CheckNativeNexus(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNexusHeroicSphereInteractions)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_NEXUS_TEST"))
        GTEST_SKIP();
    CheckNativeNexus(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHorNormalBossSourcesAndDispelResponse)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
        GTEST_SKIP() << "Requires the isolated Halls of Reflection fixture";
    CheckNativeHor(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHorHeroicBossSourcesAndDispelResponse)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HOR_TEST"))
        GTEST_SKIP() << "Requires the isolated Halls of Reflection fixture";
    CheckNativeHor(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, ActualNativeIccScriptPublishesTypedEncounterStateWithoutClearAuthority)
{
    ASSERT_NO_FATAL_FAILURE(CreateEncounter());
    auto content = CapturePveContent(*_instance);
    ASSERT_TRUE(content);
    EXPECT_EQ(content->ProfileId, 631u);
    EXPECT_GT(content->Values.size(), 12u);
    EXPECT_EQ(_instance->GetBossState(12), IN_PROGRESS);
    EXPECT_FALSE(IsPveProfileReady(content->ProfileId, content->ProfileVersion, true, 0));
}

TEST_F(PveNativeEncounterDatabaseTest, NativePungentBlightTriggersTheFourOriginalDifficultyVariants)
{
    constexpr std::array<std::uint32_t, 4> variants{69195, 71219, 73031, 73032};
    for (std::uint8_t mode = 0; mode < variants.size(); ++mode)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter(mode, true));
        ASSERT_EQ(_source->CastSpell(_source, 69195, false), SPELL_CAST_OK);
        auto observations = _signals.Snapshot(MonotonicNow());
        ASSERT_EQ(observations.size(), 1u);
        auto const& cast = observations.front();
        EXPECT_EQ(cast.CanonicalSpell, 69195u);
        EXPECT_EQ(cast.NativeSpell, variants[mode]);
        EXPECT_EQ(cast.SourceEntry, 36626u);
        EXPECT_EQ(cast.Trigger.SourceGuid, _source->GetGUID().GetRawValue());
        EXPECT_EQ(cast.ImpactAt - cast.PreparedAt, 3000u);
        ClearEncounter();
        EXPECT_FALSE(cast.Trigger.IsCurrent());
    }
}

TEST_F(PveNativeEncounterDatabaseTest, NativePungentBlightQueuesDivineGuardianWithOwnedRedirectCleanup)
{
    CheckNativeDivineGuardian(false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeLichKingAurasMatchSourceAndDifficulty)
{
    for (std::uint8_t difficulty = 0; difficulty < ReaperVariants.size(); ++difficulty)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter(difficulty));
        auto spell = ReaperVariants[difficulty];
        ASSERT_EQ(sSpellMgr->GetSpellIdForDifficulty(69409, _source), spell);
        ASSERT_TRUE(_player->AddAura(spell, _player));
        EXPECT_FALSE(ObserveIccReaper(*_player));
        _player->RemoveAurasDueToSpell(spell);
        ASSERT_TRUE(_source->AddAura(spell, _player));
        auto mark = ObserveIccReaper(*_player);
        ASSERT_TRUE(mark);
        EXPECT_EQ(mark->Spell, spell);
        EXPECT_EQ(mark->Remaining, 5000u);
        EXPECT_EQ(mark->Holder, _player->GetGUID().GetRawValue());
        EXPECT_EQ(mark->Boss, _source->GetGUID().GetRawValue());
        ASSERT_TRUE(_source->AddAura(InfestVariants[difficulty], _player));
        EXPECT_TRUE(HasIccInfest(*_player));
        _player->RemoveAurasDueToSpell(spell);
        EXPECT_FALSE(ObserveIccReaper(*_player));
        ClearEncounter();
    }
}

TEST_F(PveNativeEncounterDatabaseTest, NativeReaperSwapRequiresTwoAutonomousAssignedTanks)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    _supportGroup->SetFixtureRaid(true);
    auto* next = _supportPlayers[2];
    _supportGroup->SetLfgRoles(next->GetGUID(), lfg::PLAYER_ROLE_TANK);
    EXPECT_FALSE(AutonomousIccReaperPair(*next, *_player));
    _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    sPlayerbotsMgr.AddPlayerbotData(_player, true);
    _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
    ASSERT_TRUE(_supportAis.back());
    EXPECT_TRUE(AutonomousIccReaperPair(*next, *_player));
    _supportGroup->SetLfgRoles(_supportPlayers[3]->GetGUID(), lfg::PLAYER_ROLE_TANK);
    EXPECT_FALSE(AutonomousIccReaperPair(*next, *_player));
    _supportGroup->SetLfgRoles(next->GetGUID(), lfg::PLAYER_ROLE_DAMAGE);
    EXPECT_FALSE(AutonomousIccReaperPair(*next, *_player));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeReaperProtectsMarkedHumanAfterBossChangesVictim)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    auto& ai = *_supportAis.front();
    auto* caster = ai.GetBot();
    caster->removeSpell(16190, SPEC_MASK_ALL, false);
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
    caster->SetPower(POWER_MANA, caster->GetMaxPower(POWER_MANA));
    ASSERT_TRUE(caster->addSpell(47788, SPEC_MASK_ALL, true));
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    ASSERT_TRUE(_source->AddAura(69409, _player));
    ASSERT_TRUE(_source->Attack(_supportPlayers[2], true));
    ASSERT_EQ(_player->GetHealthPct(), 100.0f);
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& task = tasks.front();
    EXPECT_EQ(task.Family, AbilityFamily::GuardianSpirit);
    EXPECT_EQ(task.TargetGuid, _player->GetGUID().GetRawValue());
    EXPECT_EQ(task.CoverageWindow.Begin, task.CastWindow.Begin + 5000);
    EXPECT_TRUE(GroupSupportMgr::Instance().IsTriggerCurrent(_map.get(), task.Trigger));
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    ASSERT_TRUE(_player->AddAura(871, _player));
    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_TRUE(_player->HasAura(871));
    _player->RemoveAurasDueToSpell(871);
    ASSERT_TRUE(cast.Execute(Event{}));
    EXPECT_TRUE(_player->HasAura(47788, caster->GetGUID()));
    EXPECT_FALSE(_supportPlayers[2]->HasAura(47788));
    _player->RemoveAurasDueToSpell(69409);
    EXPECT_FALSE(GroupSupportMgr::Instance().IsTriggerCurrent(_map.get(), task.Trigger));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBloodQueenBiteHonorsLiveHumanSelection)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_BQL_TEST"));
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false, true));
    _supportGroup->SetFixtureRaid(true);
    auto* actor = _supportPlayers[1];
    auto* first = _supportPlayers[2];
    auto* second = _supportPlayers[3];
    auto* third = _supportPlayers[4];
    ASSERT_TRUE(actor->AddAura(70877, actor));
    ASSERT_TRUE(actor->HasSpell(70946));
    ASSERT_TRUE(_player->AddAura(70877, _player));
    IccBqlVampiricBiteAction bite(_supportAis.front().get());
    _player->SetSelection(first->GetGUID());
    EXPECT_EQ(bite.FindBestBiteTarget(_supportGroup.get()), second);
    _player->SetSelection(second->GetGUID());
    EXPECT_TRUE(bite.IsInvalidTarget(second));
    EXPECT_EQ(bite.FindBestBiteTarget(_supportGroup.get()), first);
    first->SetPhaseMask(2, false);
    EXPECT_TRUE(bite.IsInvalidTarget(first));
    first->SetPhaseMask(1, false);
    ASSERT_TRUE(first->AddAura(70867, first));
    EXPECT_TRUE(bite.IsInvalidTarget(first));
    EXPECT_EQ(bite.FindBestBiteTarget(_supportGroup.get()), third);
    ASSERT_TRUE(third->AddAura(70879, third));
    EXPECT_FALSE(bite.FindBestBiteTarget(_supportGroup.get()));
    EXPECT_EQ(_player->GetTarget(), second->GetGUID());
    _player->SetSelection(ObjectGuid::Empty);
    EXPECT_EQ(bite.FindBestBiteTarget(_supportGroup.get()), second);
    actor->RemoveAurasDueToSpell(70877);
    EXPECT_FALSE(bite.FindBestBiteTarget(_supportGroup.get()));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBloodQueenBiteAssignmentsRemainDistinct)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_BQL_TEST"));
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false, true));
    _supportGroup->SetFixtureRaid(true);
    _player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    sPlayerbotsMgr.AddPlayerbotData(_player, true);
    _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(_player));
    ASSERT_TRUE(_supportAis.back());
    for (auto index : {1u, 2u})
    {
        auto* member = _supportPlayers[index];
        ASSERT_TRUE(member->AddAura(70877, member));
        ASSERT_TRUE(member->HasSpell(70946));
    }
    IccBqlVampiricBiteAction first(_supportAis[0].get());
    IccBqlVampiricBiteAction second(_supportAis[1].get());
    auto* group = _supportGroup.get();
    auto* a = first.FindBestBiteTarget(group);
    auto* b = second.FindBestBiteTarget(group);
    ASSERT_EQ(a, _supportPlayers[3]);
    ASSERT_EQ(b, _supportPlayers[4]);
    ASSERT_TRUE(a->AddAura(70879, a));
    EXPECT_TRUE(first.IsInvalidTarget(a));
    EXPECT_EQ(first.FindBestBiteTarget(group), b);
    EXPECT_EQ(second.FindBestBiteTarget(group), _player);
    EXPECT_FALSE(second.CastVampiricBite(b));
    ASSERT_TRUE(b->AddAura(70867, b));
    EXPECT_EQ(first.FindBestBiteTarget(group), _player);
    EXPECT_FALSE(second.FindBestBiteTarget(group));
}

TEST_F(PveNativeEncounterDatabaseTest, RealNativeInfestPreparationUsesAllFourDifficultyVariants)
{
    for (std::uint8_t difficulty = 0; difficulty < InfestVariants.size(); ++difficulty)
    {
        ASSERT_NO_FATAL_FAILURE(CreateEncounter(difficulty));
        ASSERT_EQ(_source->CastSpell(_source, 70541, false), SPELL_CAST_OK);
        auto observations = _signals.Snapshot(MonotonicNow());
        ASSERT_EQ(observations.size(), 1u);
        EXPECT_EQ(observations.front().CanonicalSpell, 70541u);
        EXPECT_EQ(observations.front().NativeSpell, InfestVariants[difficulty]);
        EXPECT_EQ(observations.front().Trigger.SourceGuid, _source->GetGUID().GetRawValue());
        EXPECT_EQ(observations.front().ImpactAt - observations.front().PreparedAt, 2000u);
        auto witness = observations.front().Trigger;
        ClearEncounter();
        EXPECT_FALSE(witness.IsCurrent());
    }
}

TEST_F(PveNativeEncounterDatabaseTest, NativeCancellationAndEncounterResetRevokeTheirExactSource)
{
    ASSERT_NO_FATAL_FAILURE(CreateEncounter());
    ASSERT_EQ(_source->CastSpell(_source, 70541, false), SPELL_CAST_OK);
    auto first = _signals.Snapshot(MonotonicNow());
    ASSERT_EQ(first.size(), 1u);
    _source->InterruptNonMeleeSpells(true);
    EXPECT_FALSE(first.front().Trigger.IsCurrent());
    EXPECT_TRUE(_signals.Snapshot(MonotonicNow()).empty());
    ASSERT_EQ(_source->CastSpell(_source, 70541, false), SPELL_CAST_OK);
    auto next = _signals.Snapshot(MonotonicNow());
    ASSERT_EQ(next.size(), 1u);
    EXPECT_NE(next.front().Trigger.Occurrence, first.front().Trigger.Occurrence);
    ASSERT_TRUE(_instance->SetBossState(12, NOT_STARTED));
    RefreshEncounterCasts(*_map, _signals, MonotonicNow());
    EXPECT_FALSE(next.front().Trigger.IsCurrent());
}

TEST_F(PveNativeEncounterDatabaseTest, AnIdenticalCreatureEntryWithoutTheNativeInstanceGuidCannotCreateAnIncomingSignal)
{
    ASSERT_NO_FATAL_FAILURE(CreateEncounter());
    _clone = CreateTestCreature(960099, 36597, TEST_FACTION_HOSTILE_TO_ALL);
    _clone->SetEntry(36597);
    _clone->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    _clone->SetInWorld(false);
    _clone->ResetMap();
    _clone->SetTestMap(_map.get());
    _clone->SetInWorld(true);
    _clone->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    _map->GetObjectsStore().Insert<Creature>(_clone->GetGUID(), _clone);
    ASSERT_TRUE(_clone->GetCombatManager().SetInCombatWith(_player));
    ASSERT_TRUE(_clone->Attack(_player, true));
    ASSERT_NE(_instance->GetGuidData(12), _clone->GetGUID());
    ASSERT_EQ(_clone->CastSpell(_clone, 70541, false), SPELL_CAST_OK);
    EXPECT_TRUE(_signals.Snapshot(MonotonicNow()).empty());
}

TEST_F(PveNativeEncounterDatabaseTest, ActualNativeExecutionRetainsTheEffectObservationWindowUntilEncounterReset)
{
    ASSERT_NO_FATAL_FAILURE(CreateEncounter());
    ASSERT_EQ(_source->CastSpell(_source, 70541, false), SPELL_CAST_OK);
    auto first = _signals.Snapshot(MonotonicNow());
    ASSERT_EQ(first.size(), 1u);
    auto previous = std::chrono::steady_clock::now();
    auto deadline = previous + std::chrono::seconds(3);
    while (_source->GetCurrentSpell(CURRENT_GENERIC_SPELL) && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - previous).count();
        _source->m_Events.Update(static_cast<std::uint32_t>(elapsed));
        previous = now;
    }
    auto executed = _signals.Snapshot(MonotonicNow());
    ASSERT_EQ(executed.size(), 1u);
    EXPECT_TRUE(executed.front().Executed);
    EXPECT_TRUE(first.front().Trigger.IsCurrent());
    ASSERT_TRUE(_instance->SetBossState(12, NOT_STARTED));
    RefreshEncounterCasts(*_map, _signals, MonotonicNow());
    EXPECT_FALSE(first.front().Trigger.IsCurrent());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeInfestLateHumanGuardianLeavesBothAssignedAndBackupCooldownsUnused)
{
    CheckNativeDivineGuardian(false, false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeInfestGuardianComplementsHumanAreaWithoutClaimingItsRecipients)
{
    CheckNativeDivineGuardian(false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeInfestQueuesAndExecutesDivineGuardianWithOwnedRedirectCleanup)
{
    CheckNativeDivineGuardian(false);
}

TEST_F(PveNativeEncounterDatabaseTest, AssignedDivineGuardianCleansItsRedirectWithoutGenericAuraRegistration)
{
    CheckNativeDivineGuardian(true);
}

TEST_F(PveNativeEncounterDatabaseTest, AssignedNativeDivineSacrificeKeepsItsDamageRedirect)
{
    CheckNativeDivineSacrifice(true);
}

TEST_F(PveNativeEncounterDatabaseTest, UnassignedNativeDivineSacrificeKeepsItsDamageRedirect)
{
    CheckNativeDivineSacrifice(false);
}

TEST_F(PveNativeEncounterDatabaseTest, DemandTideUsesAnActualNativeSummonAndAllFourNativePulses)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    auto ledger = _supportAis.front()->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    ASSERT_EQ(tasks.front().Family, AbilityFamily::ManaTide);
    auto token = tasks.front().Token;
    auto actor = std::find_if(_supportAis.begin(), _supportAis.end(), [&](auto const& ai)
                              { return ai->GetBot()->GetGUID().GetRawValue() == token.Actor.Guid; });
    ASSERT_NE(actor, _supportAis.end());
    auto& ai = **actor;
    ASSERT_EQ(KnownSupportSpell(*ai.GetBot(), AbilityFamily::ManaTide), 16190u);
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    auto summon = ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
    ASSERT_FALSE(summon.IsEmpty());
    auto* totem = ObjectAccessor::GetCreature(*ai.GetBot(), summon);
    ASSERT_TRUE(totem);
    ASSERT_TRUE(totem->IsTotem());
    EXPECT_EQ(totem->GetEntry(), 10467u);
    EXPECT_EQ(totem->GetOwnerGUID(), ai.GetBot()->GetGUID());
    EXPECT_EQ(totem->GetUInt32Value(UNIT_CREATED_BY_SPELL), 16190u);
    ASSERT_TRUE(totem->HasAura(16191));
    EXPECT_EQ(totem->GetAura(16191)->GetCasterGUID(), totem->GetGUID());
    auto coverage = ObserveExistingManaTideCoverage(*ai.GetBot(), *_supportPlayers[1]);
    ASSERT_TRUE(coverage.has_value());
    EXPECT_TRUE(*coverage);
    auto* outer = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(39610));
    ASSERT_TRUE(outer);
    std::uint8_t radiusEffect = MAX_SPELL_EFFECTS;
    for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
        if (outer->Effects[index].IsEffect(SPELL_EFFECT_DUMMY))
        {
            radiusEffect = index;
            break;
        }
    ASSERT_LT(radiusEffect, MAX_SPELL_EFFECTS);
    {
        struct RestoreRadius
        {
            SpellEffectInfo& Effect;
            SpellRadiusEntry const* Entry;
            ~RestoreRadius() { Effect.RadiusEntry = Entry; }
        } restore{outer->Effects[radiusEffect], outer->Effects[radiusEffect].RadiusEntry};
        ASSERT_TRUE(restore.Entry);
        outer->Effects[radiusEffect].RadiusEntry = nullptr;  // Supplied unavailable metadata; no native mutation call.
        EXPECT_FALSE(ObserveExistingManaTideCoverage(*ai.GetBot(), *_supportPlayers[1]).has_value());
        EXPECT_FALSE(HasExistingManaTide(*ai.GetBot(), *_supportPlayers[1]));
        EXPECT_EQ(ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER], summon);
        EXPECT_TRUE(totem->HasAura(16191));
    }
    EXPECT_EQ(ObserveExistingManaTideCoverage(*ai.GetBot(), *_supportPlayers[1]), std::optional<bool>(true));
    RecordProperty("native_tide_live_source_unknown_radius_preserved", 1);
    auto* task = ledger->Find(token);
    ASSERT_TRUE(task);
    ASSERT_NE(task->CastIncarnation, 0u);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_SUMMON);
    EXPECT_NE(task->Outcome, TaskOutcome::Success);
    auto healerMana = _supportPlayers[1]->GetPower(POWER_MANA);
    auto previous = std::chrono::steady_clock::now();
    auto deadline = previous + std::chrono::seconds(13);
    while (std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto now = std::chrono::steady_clock::now();
        auto elapsed =
            static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - previous).count());
        previous = now;
        totem->m_Events.Update(elapsed);
        NativeSupportSpellTick::Update(*totem, elapsed);
        for (auto* player : _supportPlayers)
        {
            player->m_Events.Update(elapsed);
            NativeSupportSpellTick::Update(*player, elapsed);
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
        task = ledger->Find(token);
        ASSERT_TRUE(task);
        if (task->Outcome == TaskOutcome::Success)
            break;
    }
    std::string trace;
    for (auto const& cast : NativeEncounterCastHook::TideCasts)
        trace += cast + '\n';
    SCOPED_TRACE(trace);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
    EXPECT_GE(task->Effects.size(), task->Recipients.size());
    EXPECT_GT(_supportPlayers[1]->GetPower(POWER_MANA), healerMana);
    auto healer = _supportPlayers[1]->GetGUID().GetRawValue();
    auto observation = std::find_if(task->ManaObservations.begin(), task->ManaObservations.end(),
                                    [healer](auto const& entry) { return entry.Before.Guid == healer; });
    ASSERT_NE(observation, task->ManaObservations.end());
    EXPECT_EQ(observation->Latest.Current, _supportPlayers[1]->GetPower(POWER_MANA));
    EXPECT_GT(observation->ObservedResourceChange(), 0);
    EXPECT_FALSE(observation->AttributedGain);
    RecordProperty("native_tide_measured_mana_change", static_cast<int>(observation->ObservedResourceChange()));
    EXPECT_TRUE(std::all_of(task->Effects.begin(), task->Effects.end(),
                            [](auto const& effect) { return effect.Pulses.size() >= 4; }));
    EXPECT_GT(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
    EXPECT_EQ(ledger->Snapshot().size(), 1u);
}

TEST_F(PveNativeEncounterDatabaseTest, RealTotemLifetimeAndRosterRefreshAllowASecondShamanWithoutInventedCoverage)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeTideRotation(false));
}

TEST_F(PveNativeEncounterDatabaseTest, AnActuallyInterruptedTotemRotatesWithoutCreditingItsMissingThreePulses)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeTideRotation(true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHumanTideKeepsItsHealerWhileTheRemoteBotCoversTheSecond)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    auto* first = _supportPlayers[1];
    auto* human = _supportPlayers[2];
    auto* second = _supportPlayers[3];
    first->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    human->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _supportGroup->SetLfgRoles(second->GetGUID(), lfg::PLAYER_ROLE_HEALER);
    second->SetPower(POWER_MANA, 10000);
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    ASSERT_EQ(human->CastSpell(human, 16190, false), SPELL_CAST_OK);
    auto original = human->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
    ASSERT_TRUE(original);
    ASSERT_TRUE(HasExistingManaTide(*human, *first));
    ASSERT_TRUE(HasExistingManaTide(*human, *second));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto& ai = *_supportAis[2];
    ASSERT_EQ(ai.GetBot(), second);
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    EXPECT_TRUE(ledger->Snapshot().empty());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, second));

    second->Relocate(48.0f, 0.0f, 0.0f);
    ASSERT_FALSE(HasExistingManaTide(*human, *second));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Family, AbilityFamily::ManaTide);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, second->GetGUID().GetRawValue());
    ASSERT_EQ(tasks.front().Recipients.size(), 1u);
    EXPECT_EQ(tasks.front().Recipients.front(), second->GetGUID().GetRawValue());
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        // Only the first healer moves. The required second recipient remains reachable throughout.
        first->Relocate(24.0f, 0.0f, 0.0f);
        ASSERT_TRUE(HasExistingManaTide(*human, *first));
        EXPECT_FALSE(cast.Execute(Event{}));
        EXPECT_TRUE(second->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
        first->Relocate(0.0f, 0.0f, 0.0f);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    EXPECT_EQ(human->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER], original);
    EXPECT_TRUE(HasExistingManaTide(*human, *first));
    EXPECT_TRUE(HasExistingManaTide(*second, *second));
    EXPECT_FALSE(HasExistingManaTide(*second, *first));
    auto const* task = ledger->FindObservation(tasks.front().Token);
    ASSERT_TRUE(task);
    EXPECT_NE(task->CastIncarnation, 0u);
    EXPECT_EQ(task->Outcome, TaskOutcome::Pending);
    EXPECT_EQ(task->MinimumPulses, 4u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeLoneShamanResumesAfterLateHumanTideOutlastsItsQueuedOrder)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    auto* healer = _supportPlayers[1];
    auto* human = _supportPlayers[2];
    healer->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    human->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _supportPlayers[4]->removeSpell(16190, SPEC_MASK_ALL, false);
    auto& ai = *_supportAis[2];
    auto* bot = ai.GetBot();
    ASSERT_EQ(bot, _supportPlayers[3]);
    auto refresh = [&]()
    {
        ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
        GroupSupportMgr::Instance().UpdateMap(_map.get());
    };
    ASSERT_NO_FATAL_FAILURE(refresh());
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto first = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(first);
    auto const* task = ledger->Find(first->Token);
    ASSERT_TRUE(task);
    ASSERT_EQ(task->Family, AbilityFamily::ManaTide);
    ASSERT_EQ(human->CastSpell(human, 16190, false), SPELL_CAST_OK);
    ASSERT_TRUE(HasExistingManaTide(*human, *healer));
    {
        SupportExecutionScope scope(ai.GetSupportState(), first);
        AssignedSupportCastAction cast(&ai);
        EXPECT_FALSE(cast.Execute(Event{}));
    }
    ledger->Expire(task->CastWindow.End);
    EXPECT_FALSE(ledger->HasResource({first->Token.Actor.Guid, ResourceKind::SpellCooldown, 16190, 0}));
    EXPECT_FALSE(ledger->HasResource({first->Token.Actor.Guid, ResourceKind::TotemSlot, SUMMON_SLOT_TOTEM_WATER, 0}));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    ASSERT_NO_FATAL_FAILURE(refresh());
    EXPECT_FALSE(ai.GetSupportState().DueIntent());
    ASSERT_TRUE(HasExistingManaTide(*human, *healer));
    human->UnsummonAllTotems();
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    ASSERT_NO_FATAL_FAILURE(refresh());
    auto next = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(next);
    EXPECT_NE(next->Token, first->Token);
    EXPECT_EQ(next->Token.Actor, first->Token.Actor);
    EXPECT_EQ(task->State, TaskState::Expired);
    EXPECT_EQ(task->CastIncarnation, 0u);
    EXPECT_TRUE(task->ManaObservations.empty());
    {
        SupportExecutionScope scope(ai.GetSupportState(), next);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    EXPECT_TRUE(HasExistingManaTide(*bot, *healer));
    EXPECT_GT(bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
}

TEST_F(PveNativeEncounterDatabaseTest, FinalNativeTideCastWaitsForItsRequiredHealerWithoutSpendingTheCooldown)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    _supportPlayers[1]->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto* humanShaman = _supportPlayers[2];
    humanShaman->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto ledger = _supportAis.front()->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    auto actor = std::find_if(_supportAis.begin(), _supportAis.end(), [&](auto const& ai)
                              { return ai->GetBot()->GetGUID().GetRawValue() == tasks.front().Token.Actor.Guid; });
    ASSERT_NE(actor, _supportAis.end());
    auto& ai = **actor;
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    auto* healer = _supportPlayers[1];
    auto* caster = ai.GetBot();
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    healer->Relocate(100.0f, 0.0f, 0.0f);
    EXPECT_FALSE(cast.Execute(Event{}));
    healer->Relocate(0.0f, 0.0f, 0.0f);
    auto phase = healer->GetPhaseMask();
    healer->SetPhaseMask(2, false);
    EXPECT_FALSE(cast.Execute(Event{}));
    healer->SetPhaseMask(phase, false);
    healer->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, true);
    EXPECT_FALSE(cast.Execute(Event{}));
    healer->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, false);
    healer->SetPower(POWER_MANA, healer->GetMaxPower(POWER_MANA));
    EXPECT_FALSE(cast.Execute(Event{}));
    healer->SetPower(POWER_MANA, 10000);
    EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
    EXPECT_TRUE(caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
    EXPECT_EQ(ledger->Find(tasks.front().Token)->CastIncarnation, 0u);

    auto manaBeforeUnknown = caster->GetPower(POWER_MANA);
    {
        struct RestoreSummon
        {
            Player& Owner;
            ObjectGuid Guid;
            ~RestoreSummon() { Owner.m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = Guid; }
        } restore{*humanShaman, humanShaman->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER]};
        ASSERT_TRUE(restore.Guid.IsEmpty());
        humanShaman->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = ObjectGuid::Create<HighGuid::Player>(991234);
        EXPECT_FALSE(ObserveExistingManaTideCoverage(*humanShaman, *healer).has_value());
        EXPECT_FALSE(cast.Execute(Event{}));
        EXPECT_EQ(caster->GetPower(POWER_MANA), manaBeforeUnknown);
        EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
        EXPECT_TRUE(caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
        EXPECT_EQ(ledger->Find(tasks.front().Token)->CastIncarnation, 0u);
    }
    ASSERT_EQ(humanShaman->CastSpell(humanShaman, 16190, false), SPELL_CAST_OK);
    auto humanSummon = humanShaman->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER];
    auto* humanTotem = ObjectAccessor::GetCreature(*humanShaman, humanSummon);
    ASSERT_TRUE(humanTotem);
    ASSERT_TRUE(humanTotem->HasAura(16191));

    {
        auto* outer = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(39610));
        ASSERT_TRUE(outer);
        std::uint8_t index = MAX_SPELL_EFFECTS;
        for (std::uint8_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
            if (outer->Effects[effect].IsEffect(SPELL_EFFECT_DUMMY))
            {
                index = effect;
                break;
            }
        ASSERT_LT(index, MAX_SPELL_EFFECTS);
        struct RestoreRadius
        {
            SpellEffectInfo& Effect;
            SpellRadiusEntry const* Entry;
            ~RestoreRadius() { Effect.RadiusEntry = Entry; }
        } restore{outer->Effects[index], outer->Effects[index].RadiusEntry};
        ASSERT_TRUE(restore.Entry);
        outer->Effects[index].RadiusEntry = nullptr;
        EXPECT_FALSE(ObserveExistingManaTideCoverage(*humanShaman, *healer).has_value());
        EXPECT_FALSE(cast.Execute(Event{}));
        EXPECT_EQ(caster->GetPower(POWER_MANA), manaBeforeUnknown);
        EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
        EXPECT_TRUE(caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
        EXPECT_EQ(humanShaman->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER], humanSummon);
        EXPECT_TRUE(humanTotem->HasAura(16191));
        EXPECT_EQ(ledger->Find(tasks.front().Token)->CastIncarnation, 0u);
    }
    EXPECT_EQ(ObserveExistingManaTideCoverage(*humanShaman, *healer), std::optional<bool>(true));
    RecordProperty("native_tide_final_unknown_source_radius_rejections", 2);
    RecordProperty("native_tide_final_unknown_mana_spent", 0);

    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
    EXPECT_TRUE(caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
    humanShaman->UnsummonAllTotems();
    ASSERT_TRUE(cast.Execute(Event{}));
    EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
    EXPECT_FALSE(caster->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
    EXPECT_NE(ledger->Find(tasks.front().Token)->CastIncarnation, 0u);
}

TEST_F(PveNativeEncounterDatabaseTest, AutomaticInnervateTargetsTheAssignedHumanHealerAndUsesActualNativeMana)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    for (auto const& ai : _supportAis)
        ai->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);

    auto* caster = _supportPlayers.front();
    auto* target = _supportPlayers[1];
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_TAUREN);
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DRUID);
    caster->setPowerType(POWER_MANA);
    caster->SetMaxPower(POWER_MANA, 100000);
    caster->SetCreateMana(100000);
    caster->SetPower(POWER_MANA, 100000);
    caster->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    caster->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    target->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    sPlayerbotsMgr.AddPlayerbotData(caster, true);
    _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(caster));
    ASSERT_TRUE(_supportAis.back());
    auto& ai = *_supportAis.back();
    ASSERT_TRUE(caster->addSpell(29166, SPEC_MASK_ALL, true));
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Family, AbilityFamily::Innervate);
    EXPECT_EQ(tasks.front().TargetGuid, target->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().Token.Actor.Guid, caster->GetGUID().GetRawValue());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_supportAis[1], 29166, target));
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    auto before = target->GetPower(POWER_MANA);
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    ASSERT_TRUE(target->HasAura(29166, caster->GetGUID()));
    auto* effect = target->GetAura(29166, caster->GetGUID())->GetEffect(EFFECT_0);
    ASSERT_TRUE(effect);
    ASSERT_GT(effect->GetTotalTicks(), 0u);
    auto expectedPulse = static_cast<std::int32_t>(
        CalculatePct(caster->GetCreatePowers(POWER_MANA),
                     sSpellMgr->GetSpellInfo(29166)->GetEffect(EFFECT_0).CalcValue(caster, nullptr, target)) /
        effect->GetTotalTicks());
    EXPECT_EQ(effect->GetAmount(), expectedPulse);
    EXPECT_FALSE(caster->HasAura(29166));
    EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(29166)), 0u);
    auto previous = std::chrono::steady_clock::now();
    auto deadline = previous + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline && target->GetPower(POWER_MANA) <= before)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto now = std::chrono::steady_clock::now();
        auto elapsed =
            static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - previous).count());
        previous = now;
        target->m_Events.Update(elapsed);
        NativeSupportSpellTick::Update(*target, elapsed);
    }
    EXPECT_GT(target->GetPower(POWER_MANA), before);
    EXPECT_EQ(target->GetPower(POWER_MANA) - before,
              std::min(static_cast<std::uint32_t>(expectedPulse), target->GetMaxPower(POWER_MANA) - before));
    auto const* task = ledger->Find(tasks.front().Token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_EQ(ledger->Snapshot().size(), 1u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHumanMisdirectionSuppressesOnlyTheSameRecipientBeforeAndAfterProc)
{
    CheckHumanRedirect(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHumanTricksSuppressesOnlyTheSameRecipientBeforeAndAfterProc)
{
    CheckHumanRedirect(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMisdirectionProcRoutesThreatToTheAssignedHumanTank)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTricksProcRoutesThreatAndBuffToTheAssignedHumanTank)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933);
}

TEST_F(PveNativeEncounterDatabaseTest, UnrelatedNativeMisdirectionProcCannotAcknowledgeTheAssignedCast)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER, 0, 1);
}

TEST_F(PveNativeEncounterDatabaseTest, UnrelatedNativeTricksAurasCannotAcknowledgeTheAssignedCast)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933, 1);
}

TEST_F(PveNativeEncounterDatabaseTest, ReappliedNativeMisdirectionSourceCannotBorrowTheOldAssignment)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER, 0, 2);
}

TEST_F(PveNativeEncounterDatabaseTest, ReappliedNativeTricksSourceCannotBorrowTheOldAssignment)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933, 2);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTricksProcWithoutTheAssignedTankBuffCannotComplete)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933, 3);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMisdirectionProcCannotCreditATankInAnotherPhase)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER, 0, 4);
}

TEST_F(PveNativeEncounterDatabaseTest, MisdirectionAuraCreatedBeforeTheObserverTracksLaterReapplications)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER, 0, 5);
}

TEST_F(PveNativeEncounterDatabaseTest, TricksAuraCreatedBeforeTheObserverTracksLaterReapplications)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933, 5);
}

TEST_F(PveNativeEncounterDatabaseTest, MisdirectionAuraUsesTheRecreatedObserversSourceGeneration)
{
    CheckNativeThreatTransfer(AbilityFamily::Misdirection, 34477, 35079, CLASS_HUNTER, 0, 6);
}

TEST_F(PveNativeEncounterDatabaseTest, TricksAuraUsesTheRecreatedObserversSourceGeneration)
{
    CheckNativeThreatTransfer(AbilityFamily::TricksOfTheTrade, 57934, 59628, CLASS_ROGUE, 57933, 6);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBarkskinHitProvesActualProtectionCoverageAndPreservesTheCoreScript)
{
    CheckNativeDirectAura(false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBarkskinSameAuraRefreshCannotExtendAnOldAssignmentsCoverage)
{
    CheckNativeDirectAura(true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnspentGuardianFailureRotatesToPainSuppressionForHumanTank)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    struct RestoreThreshold
    {
        uint32 Previous = sPlayerbotAIConfig.CriticalHealth;
        ~RestoreThreshold() { sPlayerbotAIConfig.CriticalHealth = Previous; }
    } restore;
    sPlayerbotAIConfig.CriticalHealth = 25;
    auto& primary = *_supportAis.front();
    auto& backup = *_supportAis[1];
    for (auto const& actor : _supportAis)
    {
        auto* player = actor->GetBot();
        player->removeSpell(16190, SPEC_MASK_ALL, false);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PRIEST);
        player->SetPower(POWER_MANA, player->GetMaxPower(POWER_MANA));
    }
    ASSERT_TRUE(primary.GetBot()->addSpell(47788, SPEC_MASK_ALL, true));
    ASSERT_TRUE(backup.GetBot()->addSpell(33206, SPEC_MASK_ALL, true));
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    _source->GetThreatMgr().AddThreat(_player, 10000.0f, nullptr, true);
    ASSERT_EQ(_source->GetVictim(), _player);
    _player->SetHealth(25000);
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto ledger = primary.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    ASSERT_EQ(tasks[0].Family, AbilityFamily::GuardianSpirit);
    ASSERT_EQ(tasks[0].Token.Actor.Guid, primary.GetBot()->GetGUID().GetRawValue());
    ASSERT_EQ(ledger->CancelActor(tasks[0].Token.Actor, SupportReason::NativeUnavailable), 1u);
    ASSERT_FALSE(_player->HasAura(47788));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 2u);
    EXPECT_EQ(tasks[0].Outcome, TaskOutcome::Failed);
    ASSERT_EQ(tasks[1].Family, AbilityFamily::PainSuppression);
    ASSERT_EQ(tasks[1].Token.Actor.Guid, backup.GetBot()->GetGUID().GetRawValue());
    auto due = backup.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    {
        SupportExecutionScope scope(backup.GetSupportState(), due);
        AssignedSupportCastAction cast(&backup);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    ASSERT_TRUE(_player->HasAura(33206, backup.GetBot()->GetGUID()));
    EXPECT_FALSE(_player->HasAura(47788));
    GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
    auto* task = ledger->FindObservation(tasks[1].Token);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
    EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
    EXPECT_GT(backup.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(33206)), 0u);
    EXPECT_EQ(primary.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(47788)), 0u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticPainSuppressionRechecksHumanTankThreatAndAura)
{
    CheckNativeTankExternal(false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticGuardianSpiritUsesTheExactHeadlessTankAura)
{
    CheckNativeTankExternal(true, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHandOfSacrificeSplitIncludesTheFinalCapCrossingHit)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    auto* paladin = _supportAis.front()->GetBot();
    paladin->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
    paladin->SetMaxHealth(10000);
    paladin->SetHealth(10000);
    auto* hand = paladin->AddAura(6940, _player);
    ASSERT_TRUE(hand);
    ASSERT_TRUE(hand->GetScriptByName("spell_pal_hand_of_sacrifice"));
    ASSERT_TRUE(hand->GetScriptByName("playerbots_support_aura_observer"));
    ASSERT_TRUE(hand->GetEffect(EFFECT_0));
    ASSERT_EQ(hand->GetEffect(EFFECT_0)->GetAmount(), 30);
    ASSERT_FALSE(paladin->IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_NORMAL));
    DamageInfo before(_source, _player, 1000, nullptr, SPELL_SCHOOL_MASK_NORMAL, DIRECT_DAMAGE);
    Unit::CalcAbsorbResist(before);
    EXPECT_EQ(before.GetDamage(), 700u);
    EXPECT_EQ(before.GetAbsorb(), 300u);
    ASSERT_EQ(paladin->GetHealth(), 9700u);
    ASSERT_TRUE(_player->HasAura(6940, paladin->GetGUID()));
    ASSERT_TRUE(paladin->AddAura(642, paladin));
    ASSERT_TRUE(paladin->IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_ALL));
    DamageInfo protectedHit(_source, _player, 1000, nullptr, SPELL_SCHOOL_MASK_NORMAL, DIRECT_DAMAGE);
    Unit::CalcAbsorbResist(protectedHit);
    EXPECT_EQ(protectedHit.GetDamage(), 700u);
    EXPECT_EQ(protectedHit.GetAbsorb(), 300u);
    EXPECT_EQ(paladin->GetHealth(), 9700u);
    ASSERT_TRUE(_player->HasAura(6940, paladin->GetGUID()));
    // The pinned aura removes itself on this hit. Its last split exceeds the caster's remaining health.
    DamageInfo finalHit(_source, _player, 33000, nullptr, SPELL_SCHOOL_MASK_NORMAL, DIRECT_DAMAGE);
    Unit::CalcAbsorbResist(finalHit);
    EXPECT_EQ(finalHit.GetDamage(), 23100u);
    EXPECT_EQ(finalHit.GetAbsorb(), 9900u);
    EXPECT_FALSE(_player->HasAura(6940, paladin->GetGUID()));
    EXPECT_TRUE(paladin->IsAlive());
    EXPECT_EQ(paladin->GetHealth(), 9700u);
    EXPECT_TRUE(paladin->HasAura(642, paladin->GetGUID()));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticHandOfSacrificeProtectsTheOriginalHumanTank)
{
    CheckAutomaticSacrifice(false, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticHandOfSacrificeCannotCancelAReappliedHand)
{
    CheckAutomaticSacrifice(true, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticHandOfSacrificeYieldsToGuardianSpirit)
{
    CheckAutomaticSacrifice(false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAutomaticTankExternalLeavesAnExplicitFutureAssignmentIntact)
{
    CheckNativeTankExternal(true, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeDirectAuraAcknowledgesTheCoresScaledRecipientRank)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    for (auto const& actor : _supportAis)
        actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
    auto& ai = *_supportAis.front();
    auto* caster = ai.GetBot();
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_PALADIN);
    _player->SetLevel(10);
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    ASSERT_TRUE(caster->addSpell(10278, SPEC_MASK_ALL, true));
    auto const* root = sSpellMgr->GetSpellInfo(10278);
    ASSERT_TRUE(root);
    auto const* scaled = root->GetAuraRankForLevel(_player->GetLevel());
    ASSERT_TRUE(scaled);
    ASSERT_NE(scaled->Id, root->Id);
    ASSERT_TRUE(root->IsRankOf(scaled));
    auto now = MonotonicNow();
    SupportRequest request{AbilityFamily::HandOfProtection,
                           _player->GetGUID().GetRawValue(),
                           {},
                           {now, now + 1000},
                           {now, now + 5000},
                           {}};
    auto assigned = GroupSupportMgr::Instance().Schedule(ai, request);
    ASSERT_TRUE(assigned.Decision.Allowed);
    auto ledger = ai.GetSupportState().Reservations();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    ASSERT_TRUE(_player->HasAura(scaled->Id, caster->GetGUID()));
    EXPECT_FALSE(_player->HasAura(root->Id, caster->GetGUID()));
    auto const* task = ledger->FindObservation(assigned.Token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->ObservedEvidence & EVIDENCE_AURA);
    EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(root), 0u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAssignedHeroismSharedLockout)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
        GTEST_SKIP() << "Requires the isolated shaman shared-lockout fixture";
    CheckNativeHeroism(32182, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAssignedBloodlustSharedLockout)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
        GTEST_SKIP() << "Requires the isolated shaman shared-lockout fixture";
    CheckNativeHeroism(2825, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHumanHeroismSharedLockout)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
        GTEST_SKIP() << "Requires the isolated shaman shared-lockout fixture";
    CheckNativeHeroism(32182, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHumanBloodlustSharedLockout)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_HEROISM_TEST"))
        GTEST_SKIP() << "Requires the isolated shaman shared-lockout fixture";
    CheckNativeHeroism(2825, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeCommandingShoutProvesEveryRequestedPartyRecipient)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    for (auto const& actor : _supportAis)
        actor->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
    auto& ai = *_supportAis.front();
    auto* caster = ai.GetBot();
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    caster->setPowerType(POWER_RAGE);
    caster->SetMaxPower(POWER_RAGE, 1000);
    caster->SetPower(POWER_RAGE, 1000);
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    ASSERT_TRUE(caster->addSpell(47440, SPEC_MASK_ALL, true));
    auto now = MonotonicNow();
    SupportRequest request{
        AbilityFamily::CommandingShout, caster->GetGUID().GetRawValue(), {}, {now, now + 1000}, {now, now + 5000},
        {now + 200, now + 300}};
    for (auto* player : _supportPlayers)
        request.Recipients.push_back(player->GetGUID().GetRawValue());
    auto assigned = GroupSupportMgr::Instance().Schedule(ai, request);
    ASSERT_TRUE(assigned.Decision.Allowed);
    auto ledger = ai.GetSupportState().Reservations();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    NativeSupportSpellTick::Update(*caster, 1);
    for (auto* player : _supportPlayers)
        ASSERT_TRUE(player->HasAura(47440, caster->GetGUID())) << player->GetGUID().GetRawValue();
    ASSERT_LT(MonotonicNow(), request.CoverageWindow.Begin);
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    GroupSupportMgr::Instance().Observer(_map.get())->Update(_map.get());
    auto const* task = ledger->FindObservation(assigned.Token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(task->HasExactCoverage(MonotonicNow()));
    EXPECT_EQ(task->ObservedRecipients.size(), _supportPlayers.size());
    EXPECT_LT(caster->GetPower(POWER_RAGE), 1000u);
}

TEST_F(PveNativeEncounterDatabaseTest, AllSupportCatalogEffectsResolveThroughCorrectedNativeSpellInfo)
{
    for (auto const& definition : SupportAbilityDefinitions)
    {
        for (auto spells : {definition.SpellIds, definition.LearnSpellIds, definition.PulseSpellIds})
            for (auto id : spells)
                EXPECT_NE(sSpellMgr->GetSpellInfo(id), nullptr) << definition.Code << ' ' << id;
        for (auto auras : {definition.AuraIds, definition.ProcAuraIds})
            for (auto id : auras)
            {
                auto const* info = sSpellMgr->GetSpellInfo(id);
                ASSERT_NE(info, nullptr) << definition.Code << ' ' << id;
                auto const& effects = info->GetEffects();
                EXPECT_TRUE(
                    std::any_of(effects.begin(), effects.end(), [](auto const& effect) { return effect.IsAura(); }))
                    << definition.Code << ' ' << id;
            }
        if (definition.RequiredTalent)
            EXPECT_NE(sSpellMgr->GetSpellInfo(definition.RequiredTalent), nullptr) << definition.Code;
    }
}

TEST_F(PveNativeEncounterDatabaseTest, AssignedLastStandObservesTheNativeTriggeredHealthAura)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    for (auto const& ai : _supportAis)
        ai->GetBot()->removeSpell(16190, SPEC_MASK_ALL, false);
    auto& ai = *_supportAis.front();
    auto* caster = ai.GetBot();
    caster->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    caster->SetCanModifyStats(true);
    caster->SetCreateHealth(100000);
    caster->UpdateMaxHealth();
    caster->SetHealth(caster->GetMaxHealth());
    ASSERT_TRUE(caster->addSpell(12975, SPEC_MASK_ALL, true));
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto now = MonotonicNow();
    SupportRequest request{
        AbilityFamily::LastStand, caster->GetGUID().GetRawValue(), {}, {now, now + 1000}, {now, now + 25000}, {}};
    auto assigned = GroupSupportMgr::Instance().Schedule(ai, request);
    ASSERT_TRUE(assigned.Decision.Allowed);
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    ASSERT_EQ(due->Token, assigned.Token);
    auto maximum = caster->GetMaxHealth();
    auto health = caster->GetHealth();
    auto expected = CalculatePct(maximum, sSpellMgr->GetSpellInfo(12975)->GetEffect(EFFECT_0).CalcValue(caster));
    {
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        ASSERT_TRUE(cast.Execute(Event{}));
    }
    auto* aura = caster->GetAura(12976, caster->GetGUID());
    ASSERT_TRUE(aura);
    ASSERT_TRUE(aura->GetEffect(EFFECT_0));
    EXPECT_EQ(aura->GetEffect(EFFECT_0)->GetAmount(), expected);
    EXPECT_EQ(caster->GetMaxHealth(), maximum + expected);
    EXPECT_EQ(caster->GetHealth(), health + expected);
    EXPECT_FALSE(caster->HasAura(12975));
    EXPECT_GT(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(12975)), 0u);
    auto const* task = ledger->FindObservation(assigned.Token);
    ASSERT_TRUE(task);
    EXPECT_EQ(task->Outcome, TaskOutcome::Success);
    EXPECT_NE(task->CastIncarnation, 0u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnboundCohortHasOneFreshDestinationWithoutEntryAuthority)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    auto members = BindingMembers();
    auto observed = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->DestinationInstance, 0u);
    EXPECT_EQ(observed->Members.size(), members.size());
    members.push_back(members.back());
    EXPECT_FALSE(CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members));
}

TEST_F(PveNativeEncounterDatabaseTest, ConflictingNativePermanentBindsCannotFormOneAutonomousCohort)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, 960310, true));
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(1, 960311, true));
    EXPECT_TRUE(CanPreservePveSavesOnFormation(_supportPlayers[1]->GetGUID().GetRawValue()));
    auto members = BindingMembers();
    EXPECT_FALSE(CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members));
    auto* existing =
        sInstanceSaveMgr->PlayerGetBoundInstance(_supportPlayers[1]->GetGUID(), 631, RAID_DIFFICULTY_10MAN_NORMAL);
    ASSERT_TRUE(existing);
    EXPECT_EQ(existing->save->GetInstanceId(), 960311u);
    EXPECT_TRUE(existing->perm);
}

TEST_F(PveNativeEncounterDatabaseTest, TemporaryNativeProgressIsNotDiscardedForAnUnboundLeader)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    EXPECT_TRUE(CanPreservePveSavesOnFormation(_supportPlayers[1]->GetGUID().GetRawValue()));
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(1, 960312, false));
    EXPECT_FALSE(CanPreservePveSavesOnFormation(_supportPlayers[1]->GetGUID().GetRawValue()));
    auto members = BindingMembers();
    EXPECT_FALSE(CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members));
    auto* existing =
        sInstanceSaveMgr->PlayerGetBoundInstance(_supportPlayers[1]->GetGUID(), 631, RAID_DIFFICULTY_10MAN_NORMAL);
    ASSERT_TRUE(existing);
    EXPECT_EQ(existing->save->GetInstanceId(), 960312u);
    EXPECT_FALSE(existing->perm);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeSharedIccBindingKeepsRequestedHeroicDifficultySeparate)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_INSTANCE_SHARED_ID)).WillByDefault(Return(true));
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, 960313, true, RAID_DIFFICULTY_10MAN_HEROIC));
    auto members = BindingMembers();
    auto observed = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_HEROIC, members.front(), members);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->DestinationInstance, 960313u);
    EXPECT_EQ(observed->RequestedDifficulty, RAID_DIFFICULTY_10MAN_HEROIC);
    EXPECT_EQ(observed->BindDifficulty, RAID_DIFFICULTY_10MAN_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBindRevokesReadinessWithoutRevokingGeneralSupportControl)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    auto& ai = *_supportAis.front();
    auto* player = ai.GetBot();
    auto actor = CapturePveActor(player, &ai);
    auto now = MonotonicNow();
    auto& store = PveReadinessStore::Instance();
    ASSERT_NE(store.Request(actor, {631, 1, {}, {}}, now), 0u);
    auto ticket = store.Begin(actor, now);
    ASSERT_TRUE(ticket);
    auto sampled = CapturePveReadiness(*player, &ai, *ticket);
    ASSERT_TRUE(store.Publish(sampled, now));
    ASSERT_TRUE(sampled.Authority);
    ASSERT_TRUE(sampled.Authority->load());
    auto control = ai.GetSupportState().ControlEpoch();
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(1, 960314, true));
    EXPECT_FALSE(sampled.Authority->load());
    EXPECT_FALSE(store.Read(actor, ticket->Generation, MonotonicNow()));
    EXPECT_EQ(ai.GetSupportState().ControlEpoch(), control);
}

TEST_F(PveNativeEncounterDatabaseTest, ACompatibleNewNativeSaveCannotReplaceTheCapturedFreshDestination)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    EXPECT_TRUE(MatchesPveNativeBindings(*expected));
    std::reverse(expected->Members.begin(), expected->Members.end());
    EXPECT_TRUE(MatchesPveNativeBindings(*expected));
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, 960315, true));
    auto current = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->DestinationInstance, 960315u);
    EXPECT_FALSE(MatchesPveNativeBindings(*expected));
    EXPECT_TRUE(MatchesPveNativeBindings(*current));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnbindCannotSilentlyReplaceTheCapturedProgressWithAFreshRun)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup());
    ASSERT_NO_FATAL_FAILURE(BindFixtureMember(0, 960316, false));
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    EXPECT_TRUE(MatchesPveNativeBindings(*expected));
    sInstanceSaveMgr->PlayerUnbindInstance(ObjectGuid(members.front()), 631, RAID_DIFFICULTY_10MAN_NORMAL, true);
    auto current = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->DestinationInstance, 0u);
    EXPECT_FALSE(MatchesPveNativeBindings(*expected));
    EXPECT_TRUE(MatchesPveNativeBindings(*current));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidAdmissionKeepsTheActualNotInRaidDenial)
{
    ASSERT_NO_FATAL_FAILURE(PrepareAdmissionGroup(false));
    ON_CALL(*GetWorldMock(), getBoolConfig(CONFIG_INSTANCE_IGNORE_RAID)).WillByDefault(Return(false));
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    auto report = CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue());
    EXPECT_EQ(report.State, Readiness::NotReady);
    ASSERT_EQ(report.Members.size(), 1u);
    EXPECT_EQ(report.Members.front().NativeReason, Map::CANNOT_ENTER_NOT_IN_RAID);
    EXPECT_EQ(NativeAdmissionHook::Calls, 1u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativePremadePreflightChecksEveryMemberWithoutClaimingEntry)
{
    ASSERT_NO_FATAL_FAILURE(PrepareAdmissionGroup());
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    auto report = CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue());
    EXPECT_EQ(report.State, Readiness::Ready);
    EXPECT_EQ(report.Members.size(), members.size());
    EXPECT_EQ(NativeAdmissionHook::Calls, members.size());
    for (auto const& member : report.Members)
    {
        EXPECT_EQ(member.NativeReason, Map::CAN_ENTER);
        EXPECT_EQ(member.DestinationInstance, 0u);
    }
    EXPECT_NE(_supportPlayers.front()->GetMapId(), 631u);
    _supportPlayers.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_EQ(CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue()).State, Readiness::Unknown);
    EXPECT_EQ(NativeAdmissionHook::Calls, members.size());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeScriptAdmissionVetoIsPreservedAndCanBeReevaluated)
{
    ASSERT_NO_FATAL_FAILURE(PrepareAdmissionGroup());
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    NativeAdmissionHook::Allowed = false;
    auto denied = CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue());
    EXPECT_EQ(denied.State, Readiness::NotReady);
    ASSERT_EQ(denied.Members.size(), 1u);
    EXPECT_EQ(denied.Members.front().NativeReason, Map::CANNOT_ENTER_UNSPECIFIED_REASON);
    NativeAdmissionHook::Allowed = true;
    EXPECT_EQ(CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue()).State, Readiness::Ready);
    EXPECT_EQ(NativeAdmissionHook::Calls, members.size() + 1);
}

TEST_F(PveNativeEncounterDatabaseTest, ABindChangedByTheNativeAdmissionHookInvalidatesTheWholePreflight)
{
    ASSERT_NO_FATAL_FAILURE(PrepareAdmissionGroup());
    auto members = BindingMembers();
    auto expected = CapturePveNativeBindings(631, RAID_DIFFICULTY_10MAN_NORMAL, members.front(), members);
    ASSERT_TRUE(expected);
    NativeAdmissionHook::OnEnter = [&] { BindFixtureMember(0, 960317, true); };
    auto report = CheckPveNativeAdmission(*expected, _supportGroup->GetGUID().GetRawValue());
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_TRUE(report.Members.empty());
    EXPECT_EQ(NativeAdmissionHook::Calls, 1u);
    EXPECT_FALSE(MatchesPveNativeBindings(*expected));
}
TEST_F(PveNativeEncounterDatabaseTest, AnOwnedRunUsesItsActualDrinkItemRatherThanTheConfiguredFoodCheat)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    _source->AttackStop();
    _source->GetCombatManager().EndAllCombat();
    for (auto* player : _supportPlayers)
    {
        player->AttackStop();
        player->GetCombatManager().EndAllCombat();
    }
    auto& ai = *_supportAis.front();
    auto* player = ai.GetBot();
    ASSERT_FALSE(ai.GetMaster());
    ASSERT_FALSE(player->IsInCombat());
    ASSERT_TRUE(sObjectMgr->GetItemTemplate(159));
    auto const* nativeDrink = sSpellMgr->GetSpellInfo(430);
    ASSERT_TRUE(nativeDrink);
    ASSERT_TRUE(nativeDrink->IsPositive());
    EXPECT_EQ(nativeDrink->GetExplicitTargetMask(), 0u);
    SupportExecutionPolicy::Refresh(ai);
    PveControlFence owner;
    owner.Realm = 42;
    owner.Run.Bytes.back() = 72;
    owner.Boot.Bytes.back() = 99;
    owner.ParticipantRevision = owner.AuthorityEpoch = 1;
    struct ReleaseClaim
    {
        PveControlFence Owner;
        ~ReleaseClaim() { SharedPveActorClaims()->Release(Owner); }
    } cleanup{owner};
    auto& state = ai.GetSupportState();
    PveClaimedControl control{player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch(),
                              ai.GetInstanceEpoch(), state.ControlEpoch(), state.CaptureControlAuthority()};
    ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, {control.Guid}, std::vector<PveClaimedControl>{control}));
    ASSERT_TRUE(IsPveRunWaiting(ai));
    state.SetPaused(true);
    state.SetPaused(false);
    ASSERT_FALSE(IsPveRunWaiting(ai));
    ASSERT_TRUE(SharedPveActorClaims()->Owns(owner, player->GetGUID().GetRawValue()));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 430, nullptr));
    ai.SetCheat(BotCheatMask::food);
    ASSERT_TRUE(ai.HasCheat(BotCheatMask::food));
    ASSERT_TRUE(player->StoreNewItemInBestSlots(159, 2));
    ASSERT_EQ(player->GetItemCount(159, false), 2u);
    ASSERT_EQ(ObservePveUsableDrinkCount(*player), std::optional<std::uint32_t>{2});
    auto* water = player->GetItemByEntry(159);
    ASSERT_TRUE(water);
    EXPECT_EQ(ObservePveUsableDrinkCount(*player, 0, water->GetGUID().GetRawValue()), std::optional<std::uint32_t>{0});
    EXPECT_EQ(ObservePveUsableDrinkCount(*player, water->GetTemplate()->RequiredLevel + 1),
              std::optional<std::uint32_t>{0});
    auto mana = player->GetPower(POWER_MANA);
    auto health = player->GetHealth();
    DrinkAction drink(&ai);
    ASSERT_TRUE(SupportExecutionPolicy::AllowAction(ai, drink));
    ASSERT_TRUE(drink.isUseful());
    ASSERT_TRUE(drink.isPossible());
    ASSERT_TRUE(drink.Execute(Event()));
    player->m_Events.Update(1);
    NativeSupportSpellTick::Update(*player, 1);
    EXPECT_TRUE(player->HasAura(430));
    EXPECT_FALSE(player->HasAura(25990));
    EXPECT_EQ(player->GetItemCount(159, false), 1u);
    EXPECT_EQ(ObservePveUsableDrinkCount(*player), std::optional<std::uint32_t>{1});
    EXPECT_EQ(player->GetPower(POWER_MANA), mana);  // Aura application is not an invented attributed gain.
    EXPECT_EQ(player->GetHealth(), health);
    player->RemoveAurasDueToSpell(430);
    player->DestroyItemCount(159, player->GetItemCount(159, false), true);
    EXPECT_EQ(ObservePveUsableDrinkCount(*player), std::optional<std::uint32_t>{0});
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalPosBrandRedirectsOriginalDamageAndHealing)
{
    CheckNativePosSources(DUNGEON_DIFFICULTY_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicPosBrandRedirectsOriginalDamageAndHealing)
{
    CheckNativePosSources(DUNGEON_DIFFICULTY_HEROIC, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalPosBossSourcesUseOriginalScriptSpawnAndStartAction)
{
    CheckNativePosSources(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicPosBossSourcesUseOriginalScriptSpawnAndStartAction)
{
    CheckNativePosSources(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkGoalAnchorsUseExactLoadedSpawnsAndRejectMissingOrAmbiguousActors)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkIngvarConeAxeAndLivingFeignDeath)
{
    CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, false, PartyRecoveryProbe::None, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkIngvarConeAxeAndLivingFeignDeath)
{
    CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, false, PartyRecoveryProbe::None, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkUsesActualDifficultyRoarsAndChannelCancellation)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkGroundPathRequiresActualGeometryWithoutShortcutOrMovement)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGroundGeometry(false));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkStairCatchUpUsesBoundedShortClimbChecks)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGroundGeometry(false, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedGroundMotionRequiresRealArrivalAndPreservesForeignCommands)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGroundGeometry(true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedFoodRefreshmentUsesActualItemsAndYoungerRecipientUsability)
{
    // Per-test SetUp initializes world config. As in World startup, CREATE_ITEM
    // validity must be computed with the original item templates already present.
    sObjectMgr->LoadItemTemplates();
    sObjectMgr->InitializeSpellInfoPrecomputedData();
    ASSERT_TRUE(sSpellMgr->GetSpellInfo(5504));
    ASSERT_TRUE(sSpellMgr->GetSpellInfo(5504)->IsSpellValid());
    EnableSupport();
    _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
    _map = std::make_unique<NativeSupportInstanceMap>(574, 960660, DUNGEON_DIFFICULTY_NORMAL, _base.get());
    _map->CreateInstanceScript(false, {}, 0);
    _instance = _map->GetInstanceScript();
    ASSERT_TRUE(_instance);
    std::uint32_t dungeon = 0;
    for (auto const* row : sLFGDungeonStore)
        if (auto const* native = sLFGMgr->GetLFGDungeon(row->ID))
            if (native->map == 574 && native->difficulty == DUNGEON_DIFFICULTY_NORMAL &&
                native->type == lfg::LFG_TYPE_DUNGEON)
            {
                ASSERT_EQ(dungeon, 0u);
                dungeon = native->id;
            }
    ASSERT_NE(dungeon, 0u);
    auto entrance = CapturePveNativeEntrance({dungeon, 574, DUNGEON_DIFFICULTY_NORMAL});
    ASSERT_TRUE(entrance);
    for (std::size_t index = 0; index < 5; ++index)
    {
        auto* player = CreateTestPlayer(960660 + index);
        if (!index)
            _player = player;
        player->RemoveFromWorld();
        player->ResetMap();
        player->SetMap(_map.get());
        player->SetRaceForTest(RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
        player->SetFactionForRace(RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                             index == 0   ? CLASS_WARRIOR
                             : index == 1 ? CLASS_PRIEST
                                          : CLASS_MAGE);
        player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        player->SetObjectScale(1.0f);
        player->SetLevel(index == 1 ? 68 : 80);
        player->GetReputationMgr().LoadFromDB({});
        player->SetMaxHealth(100000);
        player->SetHealth(100000);
        player->setPowerType(index ? POWER_MANA : POWER_RAGE);
        player->SetMaxPower(POWER_MANA, index ? 100000 : 0);
        player->SetPower(POWER_MANA, index ? 100000 : 0);
        player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        player->Relocate(entrance->Position[0], entrance->Position[1], entrance->Position[2], entrance->Position[3]);
        player->AddToWorld();
        player->GetMapRef().link(_map.get(), player);
        ObjectAccessor::AddObject<Player>(player);
        _map->InsertFixtureObject<Player>(*player);
        player->GetMotionMaster()->Initialize();
        _supportPlayers.push_back(player);
        sPlayerbotsMgr.AddPlayerbotData(player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
        auto* ai = _supportAis.back().get();
        ASSERT_TRUE(ai);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy(index == 0 ? "+tank assist" : index == 1 ? "+heal" : "+frost", BOT_STATE_COMBAT);
        ai->ClearStrategies(BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+group support", BOT_STATE_NON_COMBAT);
        if (player->getClass() == CLASS_MAGE)
            player->learnSpell(5504, false);
    }
    _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
    _supportGroup->SetLfgRoles(_supportPlayers[1]->GetGUID(), lfg::PLAYER_ROLE_HEALER);
    for (auto* player : _supportPlayers)
        player->SetGroup(_supportGroup.get(), 0);
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    PveControlFence owner;
    owner.Realm = 42;
    owner.Run.Bytes.back() = 74;
    owner.Boot.Bytes.back() = 99;
    owner.ParticipantRevision = owner.AuthorityEpoch = 1;
    struct Release
    {
        PveControlFence Owner;
        ~Release()
        {
            PveRunMapStore::Instance().Remove(Owner);
            SharedPveActorClaims()->Release(Owner);
        }
    } release{owner};
    PveStagedRunFrame frame;
    frame.Control = owner;
    frame.DatabaseRevision = 45;  // Explicit fixture boundary; no claim of an actual DB ownership transition here.
    frame.Group = _supportGroup->GetGUID().GetRawValue();
    frame.ProfileId = 574;
    frame.ProfileVersion = 1;
    frame.Instance = _map->GetInstanceId();
    frame.Entrance = *entrance;
    frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
    std::vector<std::uint64_t> guids;
    std::vector<PveClaimedControl> controls;
    for (std::size_t index = 0; index < 5; ++index)
    {
        auto& ai = *_supportAis[index];
        auto* player = ai.GetBot();
        SupportExecutionPolicy::Refresh(ai);
        auto& state = ai.GetSupportState();
        auto actor = CapturePveActor(player, &ai);
        guids.push_back(actor.Guid);
        controls.push_back(
            {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
        auto now = MonotonicNow();
        auto& snapshots = PveReadinessStore::Instance();
        ASSERT_NE(snapshots.Request(actor, {574, 1, {}, {}}, now), 0u);
        auto ticket = snapshots.Begin(actor, now);
        ASSERT_TRUE(ticket);
        auto sampled = CapturePveReadiness(*player, &ai, *ticket);
        ASSERT_TRUE(snapshots.Publish(sampled, MonotonicNow()));
        frame.Members.push_back({index == 0   ? Role::Tank
                                 : index == 1 ? Role::Healer
                                              : Role::Damage,
                                 std::move(sampled)});
    }
    ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, guids, controls));
    frame.PublishedAt = MonotonicNow();
    frame.LeaseDeadline = frame.PublishedAt + 35000;
    auto& store = PveRunMapStore::Instance();
    ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
    auto published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
    ASSERT_TRUE(published);
    frame = *published;
    {
        struct AutonomyScope
        {
            bool Previous = sPlayerbotAIConfig.AutonomousPveEnabled;
            int32 PreviousTrading = sPlayerbotAIConfig.EnableRandomBotTrading;
            ~AutonomyScope()
            {
                sPlayerbotAIConfig.AutonomousPveEnabled = Previous;
                sPlayerbotAIConfig.EnableRandomBotTrading = PreviousTrading;
            }
        } autonomyScope;
        sPlayerbotAIConfig.AutonomousPveEnabled = true;
        auto& mageAi = *_supportAis[2];
        auto* mage = mageAi.GetBot();
        ASSERT_TRUE(IsPveQuietProvisioningCohort(mageAi));
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(5504));
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(5350));
        ASSERT_TRUE(mage->HasActiveSpell(5504));
        auto spell = FindPveWaterPreparationSpell(mageAi);
        ASSERT_EQ(spell, 5504u);
        auto const* nativeSpell = sSpellMgr->GetSpellInfo(spell);
        ASSERT_TRUE(nativeSpell);
        std::uint32_t waterEntry = 0;
        for (auto const& effect : nativeSpell->Effects)
            if (effect.Effect == SPELL_EFFECT_CREATE_ITEM)
                waterEntry = effect.ItemType;
        ASSERT_NE(waterEntry, 0u);
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(waterEntry, 1));
        EXPECT_EQ(ObservePveUsableDrinkCount(*mage), std::optional<std::uint32_t>{1});
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), spell);
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(waterEntry, 1));
        EXPECT_EQ(ObservePveUsableDrinkCount(*mage), std::optional<std::uint32_t>{2});
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
        mage->DestroyItemCount(waterEntry, 2, true);
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), spell);
        // Supplied native inventory/knowledge verifies selection and permission; these items
        // are not evidence of automatic creation. The separate full world observes that path.
        mage->learnSpell(33717, false);
        mage->learnSpell(37420, false);
        mage->learnSpell(27090, false);
        mage->learnSpell(42956, false);
        ASSERT_TRUE(mage->HasSpell(37420));
        // Original OnPlayerLearnSpell revokes the old readiness witness. Never reuse that
        // earlier authorization after a real knowledge change, even inside a fixture.
        EXPECT_FALSE(IsPveQuietProvisioningCohort(mageAi));
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
        EXPECT_EQ(FindPveFoodPreparationSpell(mageAi), 0u);
        auto currentActor = CapturePveActor(mage, &mageAi);
        auto& currentSnapshots = PveReadinessStore::Instance();
        auto sampleAt = MonotonicNow();
        ASSERT_NE(currentSnapshots.Request(currentActor, {574, 1, {}, {}}, sampleAt), 0u);
        auto currentTicket = currentSnapshots.Begin(currentActor, sampleAt);
        ASSERT_TRUE(currentTicket);
        auto currentSample = CapturePveReadiness(*mage, &mageAi, *currentTicket);
        ASSERT_TRUE(currentSnapshots.Publish(currentSample, MonotonicNow()));
        frame.Members[2].Actor = std::move(currentSample);
        frame.Publication = 0;
        frame.PublishedAt = MonotonicNow();
        ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
        published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
        ASSERT_TRUE(published);
        frame = *published;
        ASSERT_TRUE(IsPveQuietProvisioningCohort(mageAi));
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 42956u);
        EXPECT_EQ(FindPveFoodPreparationSpell(mageAi), 42956u);
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(43523, 2));
        auto* refreshment = mage->GetItemByEntry(43523);
        ASSERT_TRUE(refreshment);
        EXPECT_EQ(GetPveRecoveryItemMask(*mage, refreshment->GetTemplate()), 3u);
        EXPECT_EQ(ObservePveUsableFoodCount(*mage), std::optional<std::uint32_t>{2});
        EXPECT_EQ(ObservePveUsableDrinkCount(*mage), std::optional<std::uint32_t>{2});
        auto* younger = _supportPlayers[1];
        ASSERT_EQ(younger->GetLevel(), 68u);
        EXPECT_EQ(GetPveRecoveryItemMask(*younger, refreshment->GetTemplate()), 0u);
        sPlayerbotAIConfig.EnableRandomBotTrading = 0;
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
        EXPECT_EQ(FindPveFoodPreparationSpell(mageAi), 0u);
        sPlayerbotAIConfig.EnableRandomBotTrading = 1;
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 27090u);
        EXPECT_EQ(FindPveFoodPreparationSpell(mageAi), 33717u);
        EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(mageAi, 58648, mage));
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(mageAi, 58648, mage, refreshment));
        EXPECT_FALSE(IsPveRecoveryItemUseAllowed(mageAi, 58648, younger, refreshment));
        EXPECT_FALSE(IsPveRecoveryItemUseAllowed(mageAi, 5504, mage, refreshment));
        EXPECT_FALSE(IsPveRecoveryItemUseAllowed(*_supportAis[1], 58648, younger, refreshment));
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(22018, 2));
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(22019, 2));
        auto lowerWater = ObservePveConjuredSupplyStack(*mage, *younger, PveRecoverySupplyKind::Water);
        auto lowerFood = ObservePveConjuredSupplyStack(*mage, *younger, PveRecoverySupplyKind::Food);
        ASSERT_TRUE(lowerWater && lowerFood);
        EXPECT_EQ(lowerWater->Entry, 22018u);
        EXPECT_EQ(lowerFood->Entry, 22019u);
        EXPECT_EQ(lowerWater->RecoveryMask, 2u);
        EXPECT_EQ(lowerFood->RecoveryMask, 1u);
        PveConjuredWaterStack both{refreshment->GetGUID().GetRawValue(), 43523, 2, 80, 3};
        EXPECT_FALSE(HasPveRecoverySupplyReserve(*mage, both));
        auto selectedDrink = ObservePveRecoveryItem(*mage, PveRecoverySupplyKind::Water);
        auto selectedFood = ObservePveRecoveryItem(*mage, PveRecoverySupplyKind::Food);
        ASSERT_TRUE(selectedDrink && selectedFood);
        EXPECT_EQ(selectedDrink->Entry, 43523u);
        EXPECT_EQ(selectedFood->Entry, 43523u);
        auto healthBefore = mage->GetHealth(), manaBefore = mage->GetPower(POWER_MANA);
        // Controlled maximum-health growth after a completed meal. The full world separately
        // observes original Fortitude causing this state; no aura/cast is claimed by this setup.
        mage->SetMaxHealth(healthBefore + 700);
        auto topUp = ObservePveRunMapReadiness(*_map, frame, MonotonicNow());
        ASSERT_TRUE(topUp);
        ASSERT_EQ(topUp->Cohesion, Readiness::Ready);
        ASSERT_TRUE(store.PublishReadiness(*topUp, MonotonicNow()));
        EXPECT_TRUE(NeedsPveRunRest(mageAi, PveRestResource::Health));
        sPlayerbotAIConfig.AutonomousPveEnabled = false;
        EXPECT_FALSE(NeedsPveRunRest(mageAi, PveRestResource::Health));
        sPlayerbotAIConfig.AutonomousPveEnabled = true;
        mage->SetHealth(mage->GetMaxHealth());
        EXPECT_FALSE(NeedsPveRunRest(mageAi, PveRestResource::Health));
        mage->SetMaxHealth(healthBefore);
        mage->SetHealth(healthBefore);
        mage->SetHealth(mage->GetMaxHealth() * 7 / 10);  // Explicit controlled item-use inputs.
        mage->SetPower(POWER_MANA, mage->GetMaxPower(POWER_MANA) * 7 / 10);
        DrinkAction nativeRefreshment(&mageAi);
        ASSERT_TRUE(nativeRefreshment.isPossible());
        ASSERT_TRUE(nativeRefreshment.Execute(Event()));
        mage->m_Events.Update(1);
        NativeSupportSpellTick::Update(*mage, 1);
        EXPECT_EQ(mage->GetItemCount(43523, false), 1u);
        ASSERT_TRUE(mage->HasAura(45548));
        ASSERT_TRUE(mage->HasAura(57073));
        mageAi.SetActionDuration(&nativeRefreshment);
        WakeCompletedPveRest(mageAi);  // Observe the actual native health/mana aura identities.
        EXPECT_FALSE(NeedsPveOwnedRestRenewal(mageAi, 1));
        EXPECT_FALSE(NeedsPveOwnedRestRenewal(mageAi, 2));
        // Explicit short native lifetime input; the original Aura update emits EXPIRE.
        // Never invoke the expiry observer directly or insert a completion/resource change.
        mage->GetAura(45548)->SetDuration(1);
        mage->GetAura(57073)->SetDuration(1);
        mage->m_Events.Update(2);
        NativeSupportSpellTick::Update(*mage, 2);
        ASSERT_FALSE(mage->HasAura(45548));
        ASSERT_FALSE(mage->HasAura(57073));
        WakeCompletedPveRest(mageAi);
        EXPECT_TRUE(NeedsPveOwnedRestRenewal(mageAi, 1));
        EXPECT_TRUE(NeedsPveOwnedRestRenewal(mageAi, 2));
        EXPECT_FALSE(mageAi.IsActionDurationActive());
        mageAi.SetNextCheckDelay(900);  // An independent replacement wait is never the old rest.
        WakeCompletedPveRest(mageAi);
        EXPECT_FALSE(NeedsPveOwnedRestRenewal(mageAi, 1));
        EXPECT_FALSE(NeedsPveOwnedRestRenewal(mageAi, 2));
        EXPECT_TRUE(mageAi.IsActionDurationActive());
        mage->RemoveAurasDueToSpell(45548);
        mage->RemoveAurasDueToSpell(57073);
        mage->SetHealth(healthBefore);
        mage->SetPower(POWER_MANA, manaBefore);
        mage->DestroyItemCount(43523, mage->GetItemCount(43523, false), true);
        mage->DestroyItemCount(22018, 2, true);
        mage->DestroyItemCount(22019, 2, true);
        // A real dual-resource meal on a warrior. Supply the health transition only,
        // keeping both auras active so waiting for their expiry cannot satisfy the case.
        auto& warriorAi = *_supportAis.front();
        auto* warrior = warriorAi.GetBot();
        ASSERT_EQ(warrior->getClass(), CLASS_WARRIOR);
        ASSERT_EQ(warrior->GetMaxPower(POWER_MANA), 0u);
        ASSERT_TRUE(warrior->StoreNewItemInBestSlots(43523, 2));
        warrior->SetHealth(warrior->GetMaxHealth() - 700);
        EatAction meal(&warriorAi);
        ASSERT_TRUE(meal.isPossible());
        ASSERT_TRUE(meal.Execute(Event()));
        warrior->m_Events.Update(1);
        NativeSupportSpellTick::Update(*warrior, 1);
        ASSERT_TRUE(warrior->HasAura(45548));
        ASSERT_TRUE(warrior->HasAura(57073));
        ASSERT_EQ(warrior->GetItemCount(43523, false), 1u);
        warriorAi.SetActionDuration(&meal);
        WakeCompletedPveRest(warriorAi);
        EXPECT_TRUE(warriorAi.IsActionDurationActive());
        warrior->SetFullHealth();
        WakeCompletedPveRest(warriorAi);
        EXPECT_FALSE(warriorAi.IsActionDurationActive());
        EXPECT_TRUE(warrior->HasAura(45548));
        EXPECT_TRUE(warrior->HasAura(57073));
        EXPECT_FALSE(NeedsPveOwnedRestRenewal(warriorAi, 2));
        RecordProperty("native_warrior_refreshment_no_mana_wait", 1);
        sPlayerbotAIConfig.AutonomousPveEnabled = false;
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
        EXPECT_EQ(FindPveFoodPreparationSpell(mageAi), 0u);
    }
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedEntryMusterUsesActualEntranceAndRegisteredAiWithoutPullReadiness)
{
    auto* assets = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_DATA");
    ASSERT_TRUE(assets);
    struct WorkingDirectory
    {
        std::filesystem::path Previous = std::filesystem::current_path();
        ~WorkingDirectory() { std::filesystem::current_path(Previous); }
    } workingDirectory;
    std::filesystem::current_path(assets);
    ON_CALL(*GetWorldMock(), GetDataPath()).WillByDefault(::testing::ReturnRefOfCopy(std::string(assets) + "/"));
    for (auto option : {CONFIG_ENABLE_MMAPS, CONFIG_VMAP_ENABLE_LOS, CONFIG_VMAP_ENABLE_HEIGHT})
        ON_CALL(*GetWorldMock(), getBoolConfig(option)).WillByDefault(::testing::Return(true));
    EnableSupport();
    struct IterationBudget
    {
        std::uint32_t Previous = sPlayerbotAIConfig.IterationsPerTick;
        ~IterationBudget() { sPlayerbotAIConfig.IterationsPerTick = Previous; }
    } iterationBudget;
    // The isolated fixture does not load module config; native production default is10.
    sPlayerbotAIConfig.IterationsPerTick = 10;
    _base = std::make_unique<Map>(574, 0, REGULAR_DIFFICULTY, nullptr);
    _map = std::make_unique<NativeSupportInstanceMap>(574, 960650, DUNGEON_DIFFICULTY_NORMAL, _base.get());
    _map->CreateInstanceScript(false, {}, 0);
    _instance = _map->GetInstanceScript();
    ASSERT_TRUE(_instance);
    std::uint32_t dungeon = 0;
    for (auto const* row : sLFGDungeonStore)
        if (auto const* native = sLFGMgr->GetLFGDungeon(row->ID))
            if (native->map == 574 && native->difficulty == DUNGEON_DIFFICULTY_NORMAL &&
                native->type == lfg::LFG_TYPE_DUNGEON)
            {
                ASSERT_EQ(dungeon, 0u);
                dungeon = native->id;
            }
    ASSERT_NE(dungeon, 0u);
    auto entrance = CapturePveNativeEntrance({dungeon, 574, DUNGEON_DIFFICULTY_NORMAL});
    ASSERT_TRUE(entrance);
    auto const* nativeEntrance = sLFGMgr->GetLFGDungeon(dungeon);
    ASSERT_TRUE(nativeEntrance);
    EXPECT_EQ(entrance->Position,
              (std::array{nativeEntrance->x, nativeEntrance->y, nativeEntrance->z, nativeEntrance->o}));
    std::array<float, 3> center{entrance->Position[0], entrance->Position[1], entrance->Position[2]};
    std::array<float, 3> start{};
    for (std::size_t index = 0; index < 5; ++index)
    {
        auto* player = CreateTestPlayer(960650 + index);
        if (!index)
            _player = player;
        player->RemoveFromWorld();
        player->ResetMap();
        player->SetMap(_map.get());
        player->SetRaceForTest(RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 0, RACE_HUMAN);
        player->SetFactionForRace(RACE_HUMAN);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1,
                             index == 0   ? CLASS_WARRIOR
                             : index == 1 ? CLASS_PRIEST
                                          : CLASS_MAGE);
        player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
        player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
        player->SetObjectScale(1.0f);
        player->SetLevel(80);
        player->GetReputationMgr().LoadFromDB({});
        player->SetMaxHealth(100000);
        player->SetHealth(100000);
        player->setPowerType(POWER_MANA);
        player->SetMaxPower(POWER_MANA, 100000);
        player->SetPower(POWER_MANA, 100000);
        player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        player->AddToWorld();
        player->GetMapRef().link(_map.get(), player);
        ObjectAccessor::AddObject<Player>(player);
        if (!index)
        {
            bool found = false;
            for (auto offset :
                 {std::array{4.0f, 0.0f}, std::array{-4.0f, 0.0f}, std::array{0.0f, 4.0f}, std::array{0.0f, -4.0f}})
            {
                auto x = center[0] + offset[0], y = center[1] + offset[1];
                auto z = _map->GetHeight(1, x, y, center[2] + 1.0f, true, 3.0f);
                if (!std::isfinite(z) || z <= INVALID_HEIGHT || std::abs(z - center[2]) > 1.5f)
                    continue;
                player->Relocate(x, y, z, 0.0f);  // Supplied initial scene, not a product arrival.
                if (ObservePveGroundPath(*player, center))
                {
                    start = {x, y, z};
                    found = true;
                    break;
                }
            }
            ASSERT_TRUE(found);
            EXPECT_EQ(ObservePveMusterClearance(*player, center), Readiness::Unknown);
        }
        player->Relocate(start[0], start[1], start[2], 0.0f);
        _supportPlayers.push_back(player);
        // Initial actor grid; original native creature population is added before planning.
        _map->InsertFixtureObject<Player>(*player);
        player->GetMotionMaster()->Initialize();
        sPlayerbotsMgr.AddPlayerbotData(player, true);
        _supportAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
        auto* ai = _supportAis.back().get();
        ASSERT_TRUE(ai);
        ai->ClearStrategies(BOT_STATE_COMBAT);
        ai->ChangeStrategy(index == 0 ? "+tank assist" : index == 1 ? "+heal" : "+frost", BOT_STATE_COMBAT);
        ai->ClearStrategies(BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+group support", BOT_STATE_NON_COMBAT);
        if (player->getClass() == CLASS_MAGE)
            player->learnSpell(5504, false);  // Explicit known native provisioning spell in this supplied scene.
    }
    _supportGroup = std::make_unique<NativeSupportFixtureGroup>(_supportPlayers);
    _supportGroup->SetLfgRoles(_supportPlayers[1]->GetGUID(), lfg::PLAYER_ROLE_HEALER);
    for (auto* player : _supportPlayers)
        player->SetGroup(_supportGroup.get(), 0);
    ASSERT_TRUE(PublishWorldGroupRoster(_supportGroup.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(_map.get());
    NativeUkPopulation population;
    ASSERT_NO_FATAL_FAILURE(population.LoadData());
    ASSERT_NO_FATAL_FAILURE(population.Spawn(*_map));
    ASSERT_EQ(population.Creatures.size(), 162u);
    auto* entryNpc = population.Find(1971386);
    ASSERT_TRUE(entryNpc);
    for (auto* player : _supportPlayers)
    {
        ASSERT_TRUE(entryNpc->IsHostileTo(player));
        ASSERT_FALSE(entryNpc->CanStartAttack(player));
    }
    PveControlFence owner;
    owner.Realm = 42;
    owner.Run.Bytes.back() = 73;
    owner.Boot.Bytes.back() = 99;
    owner.ParticipantRevision = owner.AuthorityEpoch = 1;
    struct Release
    {
        PveControlFence Owner;
        ~Release()
        {
            PveRunMapStore::Instance().Remove(Owner);
            SharedPveActorClaims()->Release(Owner);
        }
    } release{owner};
    std::vector<std::uint64_t> guids;
    std::vector<PveClaimedControl> controls;
    PveStagedRunFrame frame;
    frame.Control = owner;
    frame.DatabaseRevision = 45;  // Supplied committed-frame boundary; real DB->arrival is the separate RDF fixture.
    frame.Group = _supportGroup->GetGUID().GetRawValue();
    frame.ProfileId = 574;
    frame.ProfileVersion = 1;
    frame.Instance = _map->GetInstanceId();
    frame.Entrance = *entrance;
    frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
    for (std::size_t index = 0; index < _supportAis.size(); ++index)
    {
        auto& ai = *_supportAis[index];
        auto* player = ai.GetBot();
        SupportExecutionPolicy::Refresh(ai);
        auto& state = ai.GetSupportState();
        auto actor = CapturePveActor(player, &ai);
        guids.push_back(actor.Guid);
        controls.push_back(
            {actor.Guid, actor.SessionEpoch, actor.AiEpoch, state.ControlEpoch(), state.CaptureControlAuthority()});
        auto now = MonotonicNow();
        auto& store = PveReadinessStore::Instance();
        ASSERT_NE(store.Request(actor, {574, 1, {}, {}}, now), 0u);
        auto ticket = store.Begin(actor, now);
        ASSERT_TRUE(ticket);
        auto sampled = CapturePveReadiness(*player, &ai, *ticket);
        ASSERT_TRUE(store.Publish(sampled, MonotonicNow()));
        auto role = index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage;
        frame.Members.push_back({role, std::move(sampled)});
    }
    ASSERT_TRUE(SharedPveActorClaims()->Acquire(owner, guids, controls));
    frame.PublishedAt = MonotonicNow();
    frame.LeaseDeadline = frame.PublishedAt + 35000;
    auto& store = PveRunMapStore::Instance();
    ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
    auto published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
    ASSERT_TRUE(published);
    frame = *published;
    {
        struct AutonomyScope
        {
            bool Previous = sPlayerbotAIConfig.AutonomousPveEnabled;
            ~AutonomyScope() { sPlayerbotAIConfig.AutonomousPveEnabled = Previous; }
        } autonomyScope;
        sPlayerbotAIConfig.AutonomousPveEnabled = true;
        auto& mageAi = *_supportAis[2];
        auto* mage = mageAi.GetBot();
        ASSERT_TRUE(IsPveQuietProvisioningCohort(mageAi));
        ASSERT_TRUE(sSpellMgr->GetSpellInfo(5504));
        ASSERT_TRUE(sObjectMgr->GetItemTemplate(5350));
        ASSERT_TRUE(mage->HasActiveSpell(5504));
        auto spell = FindPveWaterPreparationSpell(mageAi);
        ASSERT_EQ(spell, 5504u);
        auto const* nativeSpell = sSpellMgr->GetSpellInfo(spell);
        ASSERT_TRUE(nativeSpell);
        std::uint32_t waterEntry = 0;
        for (auto const& effect : nativeSpell->Effects)
            if (effect.Effect == SPELL_EFFECT_CREATE_ITEM)
                waterEntry = effect.ItemType;
        ASSERT_NE(waterEntry, 0u);
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(waterEntry, 1));
        EXPECT_EQ(ObservePveUsableDrinkCount(*mage), std::optional<std::uint32_t>{1});
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), spell);
        ASSERT_TRUE(mage->StoreNewItemInBestSlots(waterEntry, 1));
        EXPECT_EQ(ObservePveUsableDrinkCount(*mage), std::optional<std::uint32_t>{2});
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
        mage->DestroyItemCount(waterEntry, 2, true);
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), spell);
        sPlayerbotAIConfig.AutonomousPveEnabled = false;
        EXPECT_EQ(FindPveWaterPreparationSpell(mageAi), 0u);
    }
    EXPECT_EQ(ObservePveMusterClearance(*_player, center), Readiness::Ready);
    auto observation = ObservePveEntranceMuster(*_map, frame);
    ASSERT_TRUE(observation);
    EXPECT_EQ(observation->Members.size(), 5u);
    _source = CreateTestCreature(960650, 23953, TEST_FACTION_HOSTILE_TO_ALL);
    _source->SetEntry(23953);
    _source->SetInWorld(false);
    _source->ResetMap();
    _source->SetTestMap(_map.get());
    _source->Relocate(center[0] + 20.0f, center[1], center[2], 0.0f);
    _source->SetInWorld(true);
    _map->GetObjectsStore().Insert<Creature>(_source->GetGUID(), _source);
    _map->InsertFixtureObject<Creature>(*_source);
    EXPECT_EQ(ObservePveMusterClearance(*_player, center), Readiness::NotReady);
    UpdatePveEntranceMuster(*_map);
    EXPECT_FALSE(HasPveEntranceMusterTask(*_supportAis.front()));
    _source->SetInWorld(false);
    _source->RemoveFromGrid();
    UpdatePveEntranceMuster(*_map);
    for (auto const& ai : _supportAis)
    {
        ASSERT_TRUE(HasPveEntranceMusterTask(*ai));
        auto* action = ai->GetAiObjectContext()->GetAction("pve entry muster");
        ASSERT_TRUE(dynamic_cast<PveEntranceMusterAction*>(action));
        ASSERT_TRUE(ai->GetCurrentEngine()->HasStrategy("group support"));
        auto* trigger = ai->GetAiObjectContext()->GetTrigger("pve entry muster");
        ASSERT_TRUE(dynamic_cast<PveEntranceMusterTrigger*>(trigger));
        EXPECT_TRUE(trigger->IsActive());
        EXPECT_TRUE(SupportExecutionPolicy::AllowAction(*ai, *action));
    }
    // One participant's revoked native observation invalidates every pending group task before
    // another map-planner tick. Logical run control remains owned; only fresh native snapshots may
    // establish a new spatial plan. Never reactivate an old atomic witness.
    auto& changedAi = *_supportAis.front();
    changedAi.GetSupportState().RevokePveAuthority();
    for (auto const& ai : _supportAis)
    {
        EXPECT_FALSE(HasPveEntranceMusterTask(*ai));
        auto* action = ai->GetAiObjectContext()->GetAction("pve entry muster");
        ASSERT_TRUE(action);
        EXPECT_FALSE(SupportExecutionPolicy::AllowAction(*ai, *action));
        EXPECT_TRUE(ai->GetBot()->IsStopped());
    }
    auto now = MonotonicNow();
    auto actor = CapturePveActor(changedAi.GetBot(), &changedAi);
    auto& nativeSnapshots = PveReadinessStore::Instance();
    nativeSnapshots.MarkDirty(actor.Guid);
    ASSERT_NE(nativeSnapshots.Request(actor, {574, 1, {}, {}}, now), 0u);
    auto ticket = nativeSnapshots.Begin(actor, now);
    ASSERT_TRUE(ticket);
    auto sampled = CapturePveReadiness(*changedAi.GetBot(), &changedAi, *ticket);
    ASSERT_TRUE(nativeSnapshots.Publish(sampled, MonotonicNow()));
    frame.Members.front().Actor = std::move(sampled);
    frame.Publication = 0;
    frame.PublishedAt = MonotonicNow();
    ASSERT_TRUE(store.Publish(frame, frame.PublishedAt));
    published = store.Read(frame.Group, frame.ProfileId, frame.Instance, MonotonicNow());
    ASSERT_TRUE(published);
    frame = *published;
    UpdatePveEntranceMuster(*_map);
    for (auto const& ai : _supportAis)
        ASSERT_TRUE(HasPveEntranceMusterTask(*ai));
    // Independent actors can dispatch in reverse serial order without borrowing another actor's task.
    for (auto it = _supportAis.rbegin(); it != _supportAis.rend(); ++it)
        ASSERT_TRUE((*it)->GetCurrentEngine()->DoNextAction(nullptr)) << (*it)->GetCurrentEngine()->GetLastAction();
    for (std::size_t tick = 0; tick < 200; ++tick)
        for (auto* player : _supportPlayers)
            player->Unit::Update(25);
    for (auto* player : _supportPlayers)
    {
        EXPECT_LE(player->GetExactDist(center[0], center[1], center[2]), 1.0f);
        EXPECT_TRUE(player->IsStopped());
        EXPECT_FALSE(player->IsInCombat());
    }
    observation = ObservePveEntranceMuster(*_map, frame);
    ASSERT_TRUE(observation);
    EXPECT_TRUE(observation->Members.empty());
    auto readiness = ObservePveRunMapReadiness(*_map, frame, MonotonicNow());
    ASSERT_TRUE(readiness);
    EXPECT_NE(readiness->State, Readiness::Ready);
    UpdatePveEntranceMuster(*_map);
    for (auto const& ai : _supportAis)
        EXPECT_FALSE(HasPveEntranceMusterTask(*ai));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkTankPhysicallyCrossesBehindTheCurrentSmashSource)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, SPELL_SMASH_N));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkTankPhysicallyCrossesBehindTheCurrentSmashSource)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, SPELL_SMASH_N));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkTankPhysicallyCrossesBehindTheCurrentDarkSmashSource)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, SPELL_DARK_SMASH_N));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkTankPhysicallyCrossesBehindTheCurrentDarkSmashSource)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, SPELL_DARK_SMASH_N));
}

}  // namespace

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkDpsRescuesTheActualHumanPrisonerWithoutTakingTheTankAway)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkDpsRescuesTheActualHumanPrisonerWithoutTakingTheTankAway)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkSkeletonWaveResurrectionAndTankPickupSelection)
{
    CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::SkeletonPickup);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkSkeletonWaveResurrectionAndTankPickupSelection)
{
    CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::SkeletonPickup);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkPairBalancesHumanDamageAndKeepsSkarvaldAfterDalronnDies)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::PairBalance));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkPairBalancesHumanDamageAndKeepsDalronnAfterSkarvaldDies)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::PairBalance));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalOwnedUkRescueRequiresTheExactPartyAndPrisoner)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::OwnedTomb));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicOwnedUkRescueRequiresTheExactPartyAndPrisoner)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::OwnedTomb));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkDeadBotWaitsForItsActualPartyWithoutFactoryResurrection)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::CorpseRetention));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkDeadBotWaitsForItsActualPartyWithoutFactoryResurrection)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::CorpseRetention));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkOwnedDeadBotAcceptsItsCurrentHumanPartyResurrection)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::ResurrectOffer));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkOwnedDeadBotAcceptsItsCurrentHeadlessPartyResurrection)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::ResurrectOffer));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkPendingQueueDeclinesStaleOfferBeforeFreshReplacementSessionOffer)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(
        DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkPendingQueueDeclinesStaleOfferBeforeFreshReplacementSessionOffer)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(
        DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndQueuedDecline));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkDeclinesStaleOfferAndAcceptsFreshReplacementSessionOffer)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(
        DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndDecline));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkDeclinesStaleOfferAndAcceptsFreshReplacementSessionOffer)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(
        DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::ResurrectOfferCasterSessionChangedAndDecline));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkOwnedResurrectRejectsReplacementCasterSession)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferCasterSessionChanged));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkOwnedResurrectRejectsReplacementCasterSession)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferCasterSessionChanged));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkOwnedResurrectRejectsChangedParty)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferChangedParty));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkOwnedResurrectRejectsMissingDeathOrigin)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferMissingDeathOrigin));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkOwnedResurrectRejectsChangedParty)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferChangedParty));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkOwnedResurrectRejectsMissingDeathOrigin)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true,
                                                        PartyRecoveryProbe::ResurrectOfferMissingDeathOrigin));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkSpiritHealerUsesOriginalNpcSicknessAndDurabilityCost)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::SpiritHealer));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkSpiritHealerUsesOriginalNpcSicknessAndDurabilityCost)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::SpiritHealer));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeExteriorGhostGroundStepUsesCurrentDeathCorpseAndOwnerAuthority)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::GhostGround));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedCorpseReleaseRequiresFreshQuietCohortAndAnIdleOriginalInstance)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::OwnedRelease));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicOwnedCorpseReleaseRequiresFreshQuietCohortAndAnIdleOriginalInstance)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_HEROIC, 0, true, PartyRecoveryProbe::OwnedRelease));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedExteriorGhostRequiresItsCurrentRunAndUsesTheCorpseIssuer)
{
    ASSERT_NO_FATAL_FAILURE(
        CheckUkNativeGoalsAndCombat(DUNGEON_DIFFICULTY_NORMAL, 0, true, PartyRecoveryProbe::OwnedGhostGround));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkEntranceObservesOriginalPopulationAndAllianceReaction)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeEntrancePopulation(DUNGEON_DIFFICULTY_NORMAL, false));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkEntranceObservesOriginalPopulationAndHordeReaction)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeEntrancePopulation(DUNGEON_DIFFICULTY_NORMAL, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkEntranceObservesOriginalPopulationAndAllianceReaction)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeEntrancePopulation(DUNGEON_DIFFICULTY_HEROIC, false));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkEntranceObservesOriginalPopulationAndHordeReaction)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeEntrancePopulation(DUNGEON_DIFFICULTY_HEROIC, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestStartsAboveGenericMediumMana)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(0));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestPreservesHumanPeerControl)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(1));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestWaitsForEngagedPeers)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(2));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestNeedsActualUsableWater)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(3));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestDoesNotChangeOutdoorPolicy)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(4));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestDoesNotRaiseDpsDrinkThreshold)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(5));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUnclaimedDungeonHealerRestDoesNotConsumeAtExistingHealerFloor)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeAutomaticQuietRest(6));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMixed5HealingManaAndProtectionSelectionRequireCurrentMapPhaseMembership)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeHealingPartySelection(5));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMixed10HealingManaAndProtectionSelectionRequireCurrentMapPhaseMembership)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeHealingPartySelection(10));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMixed25HealingManaAndProtectionSelectionRequireCurrentMapPhaseMembership)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeHealingPartySelection(25));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeEquippedShieldUseTracksProficiencyLevelOwnershipAndRealDurabilityLoss)
{
    sObjectMgr->LoadItemTemplates();
    auto const* original = sObjectMgr->GetItemTemplate(1203);
    ASSERT_TRUE(original);
    EXPECT_EQ(original->InventoryType, static_cast<std::uint32_t>(INVTYPE_SHIELD));
    auto* player = CreateTestPlayer(960812);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetRaceForTest(RACE_HUMAN);
    player->SetFactionForRace(RACE_HUMAN);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->SetSkill(SKILL_SHIELD, 0, 400, 400);
    ASSERT_EQ(player->GetSkillValue(SKILL_SHIELD), 400u);
    std::uint16_t destination = 0;
    ASSERT_EQ(player->CanEquipNewItem(EQUIPMENT_SLOT_OFFHAND, destination, 1203, false), EQUIP_ERR_OK);
    auto* shield = player->EquipNewItem(destination, 1203, true);
    ASSERT_TRUE(shield);
    ASSERT_EQ(player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND), shield);
    auto capture = [&]
    {
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        return CapturePveReadiness(*player, nullptr, ticket);
    };
    auto equipped = capture();
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(equipped, Role::Tank), Readiness::Ready);
    auto const& fact = equipped.Equipment[EQUIPMENT_SLOT_OFFHAND];
    ASSERT_TRUE(fact.NativeUseError);
    EXPECT_EQ(*fact.NativeUseError, static_cast<std::uint32_t>(EQUIP_ERR_OK));
    EXPECT_EQ(fact.Guid, shield->GetGUID().GetRawValue());
    EXPECT_EQ(fact.Entry, 1203u);
    EXPECT_EQ(fact.Durability, original->MaxDurability);
    auto const* wall = sSpellMgr->GetSpellInfo(871);
    ASSERT_TRUE(wall);
    EXPECT_EQ(ObserveSupportItems(*player, *wall).Equipment, true);
    player->SetSkill(SKILL_SHIELD, 0, 0, 0);
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(capture(), Role::Tank), Readiness::NotReady);
    EXPECT_EQ(capture().Equipment[EQUIPMENT_SLOT_OFFHAND].NativeUseError,
              static_cast<std::uint32_t>(EQUIP_ERR_NO_REQUIRED_PROFICIENCY));
    player->SetSkill(SKILL_SHIELD, 0, 400, 400);
    player->SetLevel(1);
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(capture(), Role::Tank), Readiness::NotReady);
    EXPECT_EQ(capture().Equipment[EQUIPMENT_SLOT_OFFHAND].NativeUseError,
              static_cast<std::uint32_t>(EQUIP_ERR_CANT_EQUIP_LEVEL_I));
    player->SetLevel(80);
    player->DurabilityPointsLoss(shield, static_cast<std::int32_t>(original->MaxDurability));
    ASSERT_TRUE(shield->IsBroken());
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(capture(), Role::Tank), Readiness::NotReady);
    EXPECT_EQ(capture().Equipment[EQUIPMENT_SLOT_OFFHAND].Durability, 0u);
    // Native CheckItems accepts a broken-but-still-equipped shield for this aura. Keep that
    // factual cast predicate distinct from the independent BrokenEquipment pull failure.
    Spell nativeWall(player, wall, TRIGGERED_NONE);
    EXPECT_EQ(nativeWall.CheckItems(), SPELL_CAST_OK);
    EXPECT_EQ(ObserveSupportItems(*player, *wall).Equipment, true);
    EXPECT_EQ(fact.Durability, original->MaxDurability);  // Older published facts stay immutable.
    shield->SetOwnerGUID(ObjectGuid::Create<HighGuid::Player>(960813));
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(capture(), Role::Tank), Readiness::Unknown);
    EXPECT_FALSE(capture().Equipment[EQUIPMENT_SLOT_OFFHAND].NativeUseError);
    shield->SetOwnerGUID(player->GetGUID());
    player->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND, true);
    EXPECT_EQ(EvaluatePveRoleEquipmentConstraints(capture(), Role::Tank), Readiness::NotReady);
    EXPECT_EQ(capture().Equipment[EQUIPMENT_SLOT_OFFHAND].Entry, 0u);
    EXPECT_EQ(ObserveSupportItems(*player, *wall).Equipment, false);
    Spell withoutShield(player, wall, TRIGGERED_NONE);
    EXPECT_EQ(withoutShield.CheckItems(), SPELL_FAILED_EQUIPPED_ITEM_CLASS);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, 871));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOriginalLevel80ClassStatisticsUseActualRaceAndClassData)
{
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_PLAYER_LEVEL)).WillByDefault(::testing::Return(1));
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_HEROIC_PLAYER_LEVEL)).WillByDefault(::testing::Return(55));
    sRaceMgr->LoadRaces();
    sObjectMgr->LoadPlayerInfo();
    struct OriginalClass
    {
        std::uint8_t Class;
        std::uint8_t Race;
        Powers Power;
        std::uint32_t BaseHealth;
        std::uint32_t BaseMana;
        std::array<std::uint32_t, MAX_STATS> Stats;
    };
    // Pinned player_class_stats level80 plus original player_race_stats offsets, not supplied runtime stats.
    std::array<OriginalClass, 10> classes{
        {{CLASS_WARRIOR, RACE_HUMAN, POWER_RAGE, 8121, 0, {174, 113, 159, 36, 59}},
         {CLASS_PALADIN, RACE_HUMAN, POWER_MANA, 6934, 4394, {151, 90, 143, 98, 105}},
         {CLASS_HUNTER, RACE_DWARF, POWER_MANA, 7324, 5046, {79, 177, 129, 89, 96}},
         {CLASS_ROGUE, RACE_HUMAN, POWER_ENERGY, 7604, 0, {113, 189, 105, 43, 67}},
         {CLASS_PRIEST, RACE_HUMAN, POWER_MANA, 6960, 3863, {43, 51, 67, 174, 181}},
         {CLASS_DEATH_KNIGHT, RACE_HUMAN, POWER_RUNIC_POWER, 8121, 0, {175, 112, 160, 35, 59}},
         {CLASS_SHAMAN, RACE_ORC, POWER_MANA, 6939, 4396, {123, 71, 137, 125, 145}},
         {CLASS_MAGE, RACE_HUMAN, POWER_MANA, 6963, 3268, {36, 43, 59, 181, 174}},
         {CLASS_WARLOCK, RACE_HUMAN, POWER_MANA, 7136, 3856, {59, 67, 89, 159, 166}},
         {CLASS_DRUID, RACE_NIGHTELF, POWER_MANA, 7417, 3496, {85, 86, 98, 143, 159}}}};
    for (auto const& original : classes)
    {
        SCOPED_TRACE(static_cast<unsigned>(original.Class));
        auto* player = CreateTestPlayer(960820 + original.Class);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetRaceForTest(original.Race);
        player->SetFactionForRace(original.Race);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, original.Class);
        // Normal native Player::Create also initializes DK rune state before later combat cleanup.
        player->InitRunes();
        player->SetLevel(80);
        player->setPowerType(original.Power);
        player->InitStatsForLevel();
        player->SetCanModifyStats(true);
        ASSERT_TRUE(player->UpdateAllStats());
        EXPECT_EQ(player->GetCreateHealth(), original.BaseHealth);
        EXPECT_EQ(player->GetCreateMana(), original.BaseMana);
        for (std::size_t stat = 0; stat < MAX_STATS; ++stat)
        {
            EXPECT_EQ(player->GetCreateStat(static_cast<Stats>(stat)), original.Stats[stat]);
            EXPECT_EQ(player->GetStat(static_cast<Stats>(stat)), original.Stats[stat]);
        }
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto observed = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(observed.Class, original.Class);
        EXPECT_EQ(observed.Race, original.Race);
        EXPECT_EQ(observed.Combat.Data, Readiness::Ready);
        for (std::size_t stat = 0; stat < MAX_STATS; ++stat)
            EXPECT_FLOAT_EQ(observed.Combat.Attributes[stat], original.Stats[stat]);
        EXPECT_EQ(observed.CombatStrategyData, Readiness::Unknown);
        EXPECT_EQ(observed.Armor, original.Stats[STAT_AGILITY] * 2);
        EXPECT_GT(observed.MaximumHealth, original.BaseHealth);
        EXPECT_GT(observed.Combat.Weapons[BASE_ATTACK].AttackPower, 0.0f);
        EXPECT_EQ(observed.Combat.Weapons[BASE_ATTACK].BaseIntervalMs, 2000u);
        EXPECT_FLOAT_EQ(observed.Combat.Weapons[BASE_ATTACK].EffectiveIntervalMs, 2000.0f);
        // Level initialization does not train defense. The native -16 percentage-point skill
        // deficit clamps these untrained actors to zero dodge, despite valid class/race stats.
        EXPECT_EQ(observed.DefenseSkill, 0u);
        EXPECT_FLOAT_EQ(observed.Combat.DodgeChance, 0.0f);
        if (original.Power == POWER_MANA)
        {
            EXPECT_GT(observed.MaximumMana, original.BaseMana);
            EXPECT_GT(observed.Combat.SpellCriticalChance[SPELL_SCHOOL_HOLY], 0.0f);
            EXPECT_GT(observed.Combat.ManaRegenPerSecond, 0.0f);
            EXPECT_FLOAT_EQ(observed.Combat.ManaRegenInterruptedPerSecond, 0.0f);
            // Supplied stat modifier, native recalculation and removal: no invented aura/spell result.
            player->HandleStatFlatModifier(UNIT_MOD_STAT_SPIRIT, TOTAL_VALUE, 100.0f, true);
            auto spirit = CapturePveReadiness(*player, nullptr, ticket);
            ASSERT_EQ(spirit.Combat.Data, Readiness::Ready);
            EXPECT_FLOAT_EQ(spirit.Combat.Attributes[STAT_SPIRIT], original.Stats[STAT_SPIRIT] + 100.0f);
            EXPECT_GT(spirit.Combat.ManaRegenPerSecond, observed.Combat.ManaRegenPerSecond);
            EXPECT_FLOAT_EQ(spirit.Combat.ManaRegenInterruptedPerSecond, observed.Combat.ManaRegenInterruptedPerSecond);
            player->HandleStatFlatModifier(UNIT_MOD_STAT_SPIRIT, TOTAL_VALUE, 100.0f, false);
            auto removed = CapturePveReadiness(*player, nullptr, ticket);
            EXPECT_FLOAT_EQ(removed.Combat.ManaRegenPerSecond, observed.Combat.ManaRegenPerSecond);
        }
        EXPECT_EQ(observed.ActiveTalentPoints, 0u);
        EXPECT_TRUE(std::all_of(observed.Equipment.begin(), observed.Equipment.end(),
                                [](auto const& item) { return !item.Entry; }));
        // Separate supplied training boundary, using the original native skill and recalculation.
        player->SetSkill(SKILL_DEFENSE, 0, 400, 400);
        player->UpdateDefenseBonusesMod();
        auto trained = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(trained.DefenseSkill, 400u);
        EXPECT_GE(trained.Combat.DodgeChance, observed.Combat.DodgeChance);
        if (original.Class == CLASS_WARRIOR)
            EXPECT_GT(trained.Combat.DodgeChance, 0.0f);
        EXPECT_FLOAT_EQ(observed.Combat.DodgeChance, 0.0f);
    }
}

TEST_F(PveNativeEncounterDatabaseTest, NativeManaTideToolAvailabilityDoesNotInventKnowledgeOrConsumeTheActualTotem)
{
    ASSERT_NO_FATAL_FAILURE(CreateTideGroup(false));
    auto* ai = _supportAis.front().get();
    auto* player = ai->GetBot();
    auto const* info = sSpellMgr->GetSpellInfo(16190);
    ASSERT_TRUE(info);
    ASSERT_NE(KnownSupportSpell(*player, AbilityFamily::ManaTide), 0u);
    ASSERT_TRUE(player->HasItemCount(5177, 1, false));
    ASSERT_TRUE(ObserveSupportItems(*player, *info).IsReady());
    ASSERT_TRUE(ForecastAvailableSupportBudget(*player, 16190));
    ASSERT_TRUE(player->GetSpellModList(SPELLMOD_COST).empty());
    auto power = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(power);
    EXPECT_EQ(power->CostUpperBound, static_cast<std::uint32_t>(info->CalcPowerCost(player, info->GetSchoolMask())));
    ASSERT_EQ(power->CostUpperBound, 0u);  // The actual pinned native Tide has no mana cost.
    auto originalMana = player->GetPower(POWER_MANA);
    player->SetPower(POWER_MANA, 0);
    EXPECT_TRUE(ForecastAvailableSupportBudget(*player, 16190));
    player->SetPower(POWER_MANA, originalMana);
    EXPECT_EQ(power->Current, originalMana);
    player->DestroyItemCount(5177, 1, true);
    ASSERT_FALSE(player->HasItemTotemCategory(5));
    auto missing = ObserveSupportItems(*player, *info);
    EXPECT_FALSE(missing.TotemCategories);
    EXPECT_TRUE(missing.Equipment.value_or(false) && missing.Reagents && missing.Totems);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, 16190));
    EXPECT_TRUE(ForecastSupportBudget(*player, 16190));
    EXPECT_NE(KnownSupportSpell(*player, AbilityFamily::ManaTide), 0u);
    PveReadinessTicket ticket{CapturePveActor(player, ai), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
    auto observed = CapturePveReadiness(*player, ai, ticket);
    auto fact = std::find_if(observed.Spells.begin(), observed.Spells.end(),
                             [](auto const& spell) { return spell.Family == AbilityFamily::ManaTide; });
    ASSERT_NE(fact, observed.Spells.end());
    EXPECT_EQ(fact->Knowledge, Readiness::Ready);
    EXPECT_EQ(fact->Tools, Readiness::NotReady);
    ASSERT_TRUE(player->StoreNewItemInBestSlots(5177, 1));
    EXPECT_TRUE(ForecastAvailableSupportBudget(*player, 16190));
    EXPECT_TRUE(ObserveSupportItems(*player, *info).IsReady());
    EXPECT_EQ(player->GetItemCount(5177, false), 1u);
    EXPECT_EQ(fact->Tools, Readiness::NotReady);  // Current inventory cannot rewrite an older observation.
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBoneShieldPowerForecastRequiresTypedRunesAndAllowsDeathSubstitution)
{
    auto const* info = sSpellMgr->GetSpellInfo(49222);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->PowerType, POWER_RUNE);
    ASSERT_NE(info->RuneCostID, 0u);
    auto* player = CreateTestPlayer(960849);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DEATH_KNIGHT);
    player->SetLevel(80);
    player->InitRunes();
    auto originalState = player->GetRunesState();
    auto ready = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(ready);
    ASSERT_TRUE(ready->RuneBased);
    ASSERT_TRUE(ready->IsAffordable());
    std::uint32_t required = 0;
    for (auto value : ready->RunesRequired)
        required += value;
    ASSERT_GT(required, 0u);
    ASSERT_LE(required, static_cast<std::uint32_t>(MAX_RUNES));
    Spell native(player, info, TRIGGERED_NONE);
    EXPECT_EQ(native.CheckRuneCost(info->RuneCostID), SPELL_CAST_OK);
    EXPECT_EQ(player->GetRunesState(), originalState);
    for (std::uint8_t slot = 0; slot < MAX_RUNES; ++slot)
        player->SetRuneCooldown(slot, 10000);
    auto missing = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(missing);
    EXPECT_FALSE(missing->IsAffordable());
    EXPECT_EQ(native.CheckRuneCost(info->RuneCostID), SPELL_FAILED_NO_POWER);
    for (std::uint8_t slot = 0; slot < required; ++slot)
    {
        player->SetCurrentRune(slot, RUNE_DEATH);
        player->SetRuneCooldown(slot, 0);
    }
    auto substituted = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(substituted);
    EXPECT_TRUE(substituted->IsAffordable());
    EXPECT_EQ(native.CheckRuneCost(info->RuneCostID), SPELL_CAST_OK);
    EXPECT_FALSE(missing->IsAffordable());
    for (std::uint8_t slot = required; slot < MAX_RUNES; ++slot)
        EXPECT_EQ(player->GetRuneCooldown(slot), 10000u);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeCommandingShoutPowerForecastUsesActualRageCostAndCurrentFunding)
{
    auto const* info = sSpellMgr->GetSpellInfo(47440);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->PowerType, POWER_RAGE);
    auto* player = CreateTestPlayer(960850);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->setPowerType(POWER_RAGE);
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    player->SetMaxPower(POWER_RAGE, 1000);
    player->SetPower(POWER_RAGE, 1000);
    auto power = ForecastSupportPower(*player, *info);
    ASSERT_TRUE(power);
    ASSERT_GT(power->CostUpperBound, 0u);
    EXPECT_EQ(power->CostUpperBound, static_cast<std::uint32_t>(info->CalcPowerCost(player, info->GetSchoolMask())));
    EXPECT_TRUE(power->IsAffordable());
    player->SetPower(POWER_RAGE, power->CostUpperBound - 1);
    EXPECT_FALSE(ForecastAvailableSupportBudget(*player, 47440));
    player->SetPower(POWER_RAGE, power->CostUpperBound);
    EXPECT_TRUE(ForecastAvailableSupportBudget(*player, 47440));
    EXPECT_EQ(player->GetPower(POWER_RAGE), power->CostUpperBound);
    EXPECT_EQ(power->Current, 1000u);
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeShieldWallFormRequiresOriginalDefensiveStance)
{
    auto const* info = sSpellMgr->GetSpellInfo(871);
    ASSERT_TRUE(info);
    ASSERT_NE(info->Stances, 0u);
    EnableSupport();  // Registers the production native form-change hook.
    auto* player = CreateTestPlayer(960851);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    player->SetLevel(80);
    player->setPowerType(POWER_RAGE);
    auto& store = PveReadinessStore::Instance();
    struct ReleaseReadiness
    {
        ~ReleaseReadiness() { PveReadinessStore::Instance().Clear(); }
    } cleanup;
    auto actor = CapturePveActor(player, nullptr);
    for (auto form : {FORM_NONE, FORM_BATTLESTANCE, FORM_DEFENSIVESTANCE, FORM_BERSERKERSTANCE})
    {
        SCOPED_TRACE(static_cast<unsigned>(form));
        auto now = MonotonicNow();
        auto generation = store.Request(actor, {574, 1, {}, {}}, now);
        ASSERT_NE(generation, 0u);
        auto ticket = store.Begin(actor, now);
        ASSERT_TRUE(ticket);
        auto previous = CapturePveReadiness(*player, nullptr, *ticket);
        ASSERT_TRUE(store.Publish(previous, now));
        ASSERT_TRUE(store.Read(actor, generation, now));
        auto oldForm = previous.Form;
        player->SetShapeshiftForm(form);
        EXPECT_FALSE(store.Read(actor, generation, now));
        EXPECT_EQ(previous.Form, oldForm);  // Published value remains immutable, authority is retired.

        EXPECT_EQ(ObserveSupportForm(*player, *info), info->CheckShapeshift(form) == SPELL_CAST_OK);
        EXPECT_EQ(ObserveSupportForm(*player, *info), form == FORM_DEFENSIVESTANCE);
        EXPECT_EQ(player->GetShapeshiftForm(), form);
    }
    player->SetShapeshiftForm(FORM_NONE);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFrenziedRegenerationFormUsesOriginalBearAndDireBearRequirements)
{
    auto const* info = sSpellMgr->GetSpellInfo(22842);
    ASSERT_TRUE(info);
    auto* player = CreateTestPlayer(960852);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DRUID);
    player->SetLevel(80);
    for (auto form : {FORM_NONE, FORM_CAT, FORM_BEAR, FORM_DIREBEAR, FORM_TREE, FORM_MOONKIN})
    {
        SCOPED_TRACE(static_cast<unsigned>(form));
        player->SetShapeshiftForm(form);
        EXPECT_EQ(ObserveSupportForm(*player, *info), info->CheckShapeshift(form) == SPELL_CAST_OK);
        EXPECT_EQ(ObserveSupportForm(*player, *info), form == FORM_BEAR || form == FORM_DIREBEAR);
        EXPECT_EQ(player->GetShapeshiftForm(), form);
    }
    player->SetShapeshiftForm(FORM_NONE);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkForgeOrderUsesActualEngagementMasksAndOriginalSpawnDeaths)
{
    CheckUkOrderedForges(0, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkForgeOrderUsesActualEngagementMasksAndOriginalSpawnDeaths)
{
    CheckUkOrderedForges(1, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkForgeWrongOrderAndEvadeCannotAdvanceTheRoute)
{
    CheckUkOrderedForges(0, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkForgeWrongOrderAndEvadeCannotAdvanceTheRoute)
{
    CheckUkOrderedForges(1, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalOwnedBotDefendsItsActuallyEngagedPartyWithoutPullingAQuietBoss)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(0, 0, true, PartyRecoveryProbe::OwnedDefense));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicOwnedBotDefendsItsActuallyEngagedPartyWithoutPullingAQuietBoss)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeGoalsAndCombat(1, 0, true, PartyRecoveryProbe::OwnedDefense));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodDamageBelowEighty)
{
    CheckNativeAutomaticQuietRest(0, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodHumanPeerBlocksDemand)
{
    CheckNativeAutomaticQuietRest(1, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodEngagedPeerBlocksDemand)
{
    CheckNativeAutomaticQuietRest(2, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodMissingFoodBlocksDemand)
{
    CheckNativeAutomaticQuietRest(3, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodOutdoorKeepsLegacyPolicy)
{
    CheckNativeAutomaticQuietRest(4, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodDamageAtEighty)
{
    CheckNativeAutomaticQuietRest(5, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodTankBelowNinety)
{
    CheckNativeAutomaticQuietRest(6, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodTankAtNinety) { CheckNativeAutomaticQuietRest(7, true); }

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodHealerBelowNinety)
{
    CheckNativeAutomaticQuietRest(8, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQuietInstanceFoodHealerAtNinety)
{
    CheckNativeAutomaticQuietRest(9, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTenOriginalWarderRaidAndHeroicThrow)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_WARDER_PARTY"))
        GTEST_SKIP() << "Requires the isolated full party warder fixture";
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_10MAN_NORMAL, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTwentyFiveOriginalWarderRaidAndHeroicThrow)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_WARDER_PARTY"))
        GTEST_SKIP() << "Requires the isolated full party warder fixture";
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_25MAN_NORMAL, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTenOriginalWarderApproachAndHeroicThrow)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_WARDER_THROW"))
        GTEST_SKIP() << "Requires original weapon and Heroic Throw coefficient";
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_10MAN_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTwentyFiveOriginalWarderApproachAndHeroicThrow)
{
    if (!std::getenv("PLAYERBOTS_NATIVE_WARDER_THROW"))
        GTEST_SKIP() << "Requires original weapon and Heroic Throw coefficient";
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_25MAN_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTenOriginalWarderPatrolAndThreat)
{
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_10MAN_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTwentyFiveOriginalWarderPatrolAndThreat)
{
    CheckOriginalOnyxiaWarders(RAID_DIFFICULTY_25MAN_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTenRolesPortalPreflightAndRevokedOwner)
{
    CheckOnyxiaEntry(RAID_DIFFICULTY_10MAN_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOnyxiaTwentyFiveRolesPortalPreflightAndRevokedOwner)
{
    CheckOnyxiaEntry(RAID_DIFFICULTY_25MAN_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidRunMapRosterTenNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_NORMAL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidRunMapRosterTwentyFiveNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_NORMAL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidRunMapRosterTenHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_HEROIC));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidRunMapRosterTwentyFiveHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_HEROIC));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidOwnedPartyDefenseTenNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_NORMAL, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidOwnedPartyDefenseTwentyFiveNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_NORMAL, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidOwnedPartyDefenseTenHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_HEROIC, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRaidOwnedPartyDefenseTwentyFiveHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_HEROIC, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTenClassCombatRootsUseActualLearnedRanksAndDoNotSpendResources)
{
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_PLAYER_LEVEL)).WillByDefault(::testing::Return(1));
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_HEROIC_PLAYER_LEVEL)).WillByDefault(::testing::Return(55));
    sRaceMgr->LoadRaces();
    sObjectMgr->LoadPlayerInfo();
    struct ClassSpell
    {
        std::uint8_t Class;
        std::uint8_t Race;
        Powers Power;
        std::uint32_t Root;
    };
    std::array<ClassSpell, 10> inputs{{
        {CLASS_WARRIOR, RACE_HUMAN, POWER_RAGE, 78},
        {CLASS_PALADIN, RACE_HUMAN, POWER_MANA, 635},
        {CLASS_HUNTER, RACE_DWARF, POWER_MANA, 3044},
        {CLASS_ROGUE, RACE_HUMAN, POWER_ENERGY, 1752},
        {CLASS_PRIEST, RACE_HUMAN, POWER_MANA, 2060},
        {CLASS_DEATH_KNIGHT, RACE_HUMAN, POWER_RUNIC_POWER, 45477},
        {CLASS_SHAMAN, RACE_ORC, POWER_MANA, 331},
        {CLASS_MAGE, RACE_HUMAN, POWER_MANA, 116},
        {CLASS_WARLOCK, RACE_HUMAN, POWER_MANA, 686},
        {CLASS_DRUID, RACE_NIGHTELF, POWER_MANA, 774},
    }};
    for (auto const& input : inputs)
    {
        SCOPED_TRACE(static_cast<unsigned>(input.Class));
        auto const* highest = sSpellMgr->GetSpellInfo(input.Root);
        ASSERT_TRUE(highest);
        ASSERT_TRUE(highest->GetNextRankSpell());
        while (highest->GetNextRankSpell())
            highest = highest->GetNextRankSpell();
        auto* player = CreateTestPlayer(960860 + input.Class);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetRaceForTest(input.Race);
        player->SetFactionForRace(input.Race);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
        player->InitRunes();
        player->SetLevel(80);
        player->setPowerType(input.Power);
        player->InitStatsForLevel();
        player->SetCanModifyStats(true);
        ASSERT_TRUE(player->UpdateAllStats());
        player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        // Supplied training with original native rank data; no spell cast or resource grant.
        player->addSpell(input.Root, SPEC_MASK_ALL, true);
        ASSERT_TRUE(player->HasSpell(input.Root));
        player->addSpell(highest->Id, SPEC_MASK_ALL, true);
        ASSERT_TRUE(player->HasSpell(highest->Id));
        ASSERT_TRUE(player->HasActiveSpell(highest->Id));
        auto mana = player->GetPower(POWER_MANA);
        auto health = player->GetHealth();
        auto cooldowns = player->GetSpellHistory()->GetSpellCooldowns().size();
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
        auto fact =
            std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(), [&](auto const& value)
                         { return value.Family == AbilityFamily::Unknown && value.RequestedSpell == input.Root; });
        ASSERT_NE(fact, snapshot.Spells.end());
        EXPECT_EQ(fact->Knowledge, Readiness::Ready);
        EXPECT_EQ(fact->LearnedSpell, highest->Id);
        EXPECT_TRUE(fact->CastTime.has_value());
        EXPECT_TRUE(fact->Timing.has_value());
        EXPECT_TRUE(fact->AuraPowerRate.has_value());
        for (std::uint8_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
        {
            SCOPED_TRACE(static_cast<unsigned>(effect));
            if (!highest->Effects[effect].IsEffect())
            {
                EXPECT_FALSE(fact->Effects[effect]);
                continue;
            }
            ASSERT_TRUE(fact->Effects[effect]);
            auto const& range = *fact->Effects[effect];
            EXPECT_EQ(range.Effect, highest->Effects[effect].Effect);
            EXPECT_EQ(range.Aura, highest->Effects[effect].ApplyAuraName);
            EXPECT_EQ(range.BasePeriod, highest->Effects[effect].Amplitude);
            for (unsigned sample = 0; sample < 16; ++sample)
            {
                auto native = highest->Effects[effect].CalcValue(player);
                EXPECT_GE(native, range.Minimum);
                EXPECT_LE(native, range.Maximum);
            }
        }
        if (input.Power == POWER_MANA)
        {
            ASSERT_TRUE(fact->Power);
            ASSERT_TRUE(fact->PowerWithoutDiscounts);
            EXPECT_GE(fact->PowerWithoutDiscounts->CostUpperBound, fact->Power->CostUpperBound);
            std::array<PveManaSpellWork, 1> work{{{AbilityFamily::Unknown, input.Root, 3, 0}}};
            auto estimate = EstimatePveManaWorkloadCost(snapshot, work);
            ASSERT_TRUE(estimate);
            EXPECT_EQ(estimate->TotalMana, static_cast<std::uint64_t>(fact->PowerWithoutDiscounts->CostUpperBound) * 3);
            // Supplied workload arithmetic only, not an observed AI rotation or sustained capacity.
        }
        if (input.Class == CLASS_MAGE)
        {
            auto originalCost = fact->PowerWithoutDiscounts->CostUpperBound;
            ASSERT_GT(originalCost, 0u);
            // Supplied original Power Infusion aura input; no priest cast or buff-planner acceptance.
            ASSERT_TRUE(player->AddAura(10060, player));
            auto discounted = CapturePveReadiness(*player, nullptr, ticket);
            auto buffed = std::find_if(discounted.Spells.begin(), discounted.Spells.end(),
                                       [&](auto const& value) { return value.RequestedSpell == input.Root; });
            ASSERT_NE(buffed, discounted.Spells.end());
            ASSERT_TRUE(buffed->Power);
            ASSERT_TRUE(buffed->PowerWithoutDiscounts);
            EXPECT_LT(buffed->Power->CostUpperBound, originalCost);
            EXPECT_EQ(buffed->PowerWithoutDiscounts->CostUpperBound, originalCost);
            player->RemoveAurasDueToSpell(10060);
            auto restored = ForecastSupportPower(*player, *highest);
            ASSERT_TRUE(restored);
            EXPECT_EQ(restored->CostUpperBound, originalCost);
        }
        EXPECT_EQ(player->GetPower(POWER_MANA), mana);
        EXPECT_EQ(player->GetHealth(), health);
        EXPECT_EQ(player->GetSpellHistory()->GetSpellCooldowns().size(), cooldowns);
        EXPECT_LE(snapshot.Spells.size(), SupportAbilityDefinitions.size() + 64);
        ticket.Query.Spells = {input.Root};
        auto explicitRequest = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(
            std::count_if(explicitRequest.Spells.begin(), explicitRequest.Spells.end(), [&](auto const& value)
                          { return value.Family == AbilityFamily::Unknown && value.RequestedSpell == input.Root; }),
            1);
    }
    RecordProperty("native_combat_spell_input_classes", 10);
    RecordProperty("native_combat_base_range_reference_samples_per_effect", 16);
    RecordProperty("native_combat_spell_input_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativePeriodicHealingDamageAbsorbAndManaRootsRemainObservations)
{
    struct SpellInput
    {
        std::uint8_t Class;
        std::uint32_t Root;
    };
    constexpr std::array<SpellInput, 4> inputs{
        {{CLASS_PRIEST, 139}, {CLASS_WARLOCK, 172}, {CLASS_PRIEST, 17}, {CLASS_MAGE, 12051}}};
    std::size_t index = 0;
    for (auto const& input : inputs)
    {
        SCOPED_TRACE(input.Root);
        auto* player = CreateTestPlayer(960880 + index++);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
        player->SetLevel(80);
        player->setPowerType(POWER_MANA);
        player->SetUInt32Value(UNIT_FIELD_BASE_MANA, 4000);
        player->SetMaxPower(POWER_MANA, 10000);
        player->SetPower(POWER_MANA, 7000);
        player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        ASSERT_TRUE(player->addSpell(input.Root, SPEC_MASK_ALL, true));
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
        auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                                 [&](auto const& value) { return value.LearnedSpell == input.Root; });
        ASSERT_NE(fact, snapshot.Spells.end());
        EXPECT_EQ(fact->Knowledge, Readiness::Ready);
        ASSERT_TRUE(fact->Timing);
        ASSERT_TRUE(fact->AuraPowerRate);
        EXPECT_EQ(fact->AuraPowerRate->PerSecond, 0u);
        if (input.Root == 12051)
        {
            EXPECT_EQ(fact->Timing->ChannelDuration, 8000u);
            EXPECT_GE(fact->Timing->CastOccupancy, 8000u);
        }
        EXPECT_EQ(player->GetPower(POWER_MANA), 7000);
        EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    }
    RecordProperty("native_periodic_absorb_mana_root_inputs", 4);
    RecordProperty("native_combat_spell_input_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeGargoyleAuraDrainsItsOriginalRunicRateAndFunnelRemainsEffectSpecific)
{
    auto const* info = sSpellMgr->GetSpellInfo(50514);
    auto const* funnel = sSpellMgr->GetSpellInfo(755);
    ASSERT_TRUE(info);
    ASSERT_TRUE(funnel);
    auto* player = CreateTestPlayer(960899);
    player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_DEATH_KNIGHT);
    player->InitRunes();
    player->SetLevel(80);
    player->setPowerType(POWER_RUNIC_POWER);
    player->SetMaxPower(POWER_RUNIC_POWER, 1000);
    player->SetPower(POWER_RUNIC_POWER, 600);
    auto rate = ObserveSupportAuraPowerRate(*player, *info);
    ASSERT_TRUE(rate);
    EXPECT_EQ(rate->Type, POWER_RUNIC_POWER);
    EXPECT_EQ(rate->PerSecond, 30u);
    EXPECT_FALSE(ObserveSupportAuraPowerRate(*player, *funnel));
    EXPECT_EQ(player->GetPower(POWER_RUNIC_POWER), 600u);
    // Original aura plus an explicit update tick: native drain, not an AI Gargoyle summon.
    auto* aura = player->AddAura(info->Id, player);
    ASSERT_TRUE(aura);
    ASSERT_GT(aura->GetDuration(), 1000);
    aura->Update(1000, player);
    EXPECT_EQ(player->GetPower(POWER_RUNIC_POWER), 570u);
    EXPECT_EQ(ObserveSupportAuraPowerRate(*player, *info)->PerSecond, 30u);
    player->RemoveAurasDueToSpell(info->Id);
    RecordProperty("native_generic_aura_cost_rate", 30);
    RecordProperty("supplied_native_aura_update_tick_ms", 1000);
    RecordProperty("native_ai_gargoyle_cast", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHighestRankBlizzardRecognizesAnInsufficientGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    auto const* info = sSpellMgr->GetSpellInfo(42940);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->GetFirstRankSpell()->Id, 10u);
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, info->Id, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_EQ(channel->GetSpellInfo()->Id, info->Id);
    auto* area = _player->GetDynObject(info->Id);
    ASSERT_TRUE(area);
    ASSERT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    BlizzardChannelCheckTrigger trigger(_supportAis.front().get(), 2);
    EXPECT_TRUE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBlizzardDoesNotCountACasterSideEnemyOutsideItsGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 10, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    auto* area = _player->GetDynObject(10);
    ASSERT_TRUE(area);
    ASSERT_TRUE(
        HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), sPlayerbotAIConfig.SightDistance, 1));
    ASSERT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    BlizzardChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBlizzardRetainsAnActuallyOccupiedGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    _source->Relocate(20.0f, 0.0f, 0.0f);
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 10, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(10);
    ASSERT_TRUE(area);
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    BlizzardChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBlizzardCancellationCheckLeavesEvocationAlone)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    ASSERT_EQ(_player->CastSpell(_player, 12051, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_EQ(channel->GetSpellInfo()->Id, 12051u);
    auto const* nextInfo = sSpellMgr->GetSpellInfo(42940);
    ASSERT_TRUE(nextInfo);
    auto remaining = channel->GetCastTimeRemaining();
    ASSERT_GT(remaining, 0);
    auto power = _player->GetPower(POWER_MANA);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        EXPECT_EQ(ObserveSupportCastStartDelay(*_player, *nextInfo), static_cast<std::uint32_t>(remaining));
        EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
        EXPECT_EQ(channel->GetCastTimeRemaining(), remaining);
        EXPECT_EQ(_player->GetPower(POWER_MANA), power);
        EXPECT_EQ(ObserveSupportPendingCastMana(*_player), 0u);
    }
    RecordProperty("native_current_channel_start_delay", remaining);
    RecordProperty("native_current_channel_start_delay_observer_repetitions", 100);
    BlizzardChannelCheckTrigger trigger(_supportAis.front().get(), 2);
    EXPECT_FALSE(trigger.IsActive());
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQueuedBlizzardCancellationCannotStopANewEvocation)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    auto* ai = _supportAis.front().get();
    for (auto const* name :
         {"cancel blizzard", "cancel rain of fire", "cancel volley", "cancel hurricane", "cancel mind sear"})
        ASSERT_TRUE(ai->GetAiObjectContext()->GetAction(name)) << name;
    ASSERT_EQ(_player->CastSpell(_player, 12051, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_EQ(channel->GetSpellInfo()->Id, 12051u);
    auto mana = _player->GetPower(POWER_MANA);
    auto cooldowns = _player->GetSpellHistory()->GetSpellCooldowns().size();
    for (auto const* name :
         {"cancel blizzard", "cancel rain of fire", "cancel volley", "cancel hurricane", "cancel mind sear"})
        EXPECT_FALSE(ai->GetAiObjectContext()->GetAction(name)->isUseful()) << name;
    auto* action = ai->GetAiObjectContext()->GetAction("cancel blizzard");
    ASSERT_TRUE(action);
    // Supplied stale queued action, now facing a different actual native channel.
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("blizzard channel check")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
    EXPECT_EQ(_player->GetPower(POWER_MANA), mana);
    EXPECT_EQ(_player->GetSpellHistory()->GetSpellCooldowns().size(), cooldowns);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeBoundBlizzardCancellationStillStopsItsEmptyHighestRank)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 42940, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel blizzard");
    ASSERT_TRUE(action);
    EXPECT_TRUE(action->isUseful());
    EXPECT_TRUE(action->Execute(Event("blizzard channel check")));
    EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeQueuedCancellationRechecksANewOccupiedBlizzardArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    _source->Relocate(20.0f, 0.0f, 0.0f);
    _clone = CreateTestCreature(960091, 36597, TEST_FACTION_HOSTILE_TO_ALL);
    _clone->SetEntry(36597);
    _clone->SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_WARRIOR);
    _clone->SetInWorld(false);
    _clone->ResetMap();
    _clone->SetTestMap(_map.get());
    _clone->Relocate(21.0f, 0.0f, 0.0f);
    _clone->SetMaxHealth(100000);
    _clone->SetHealth(100000);
    _clone->SetInWorld(true);
    _map->GetObjectsStore().Insert<Creature>(_clone->GetGUID(), _clone);
    auto* ai = _supportAis.front().get();
    auto* attackers = ai->GetAiObjectContext()->GetValue<GuidVector>("attackers");
    attackers->Get();
    attackers->Set({_source->GetGUID(), _clone->GetGUID()});
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 42940, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    auto* area = _player->GetDynObject(42940);
    ASSERT_TRUE(area);
    ASSERT_TRUE(HasEnoughAoeTargets(ai, area->GetPosition(), area->GetRadius(), 2));
    auto* action = ai->GetAiObjectContext()->GetAction("cancel blizzard");
    ASSERT_TRUE(action);
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("blizzard channel check")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeExplicitGenericCancellationKeepsItsManualEvocationBehavior)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    ASSERT_EQ(_player->CastSpell(_player, 12051, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel channel");
    ASSERT_TRUE(action);
    EXPECT_TRUE(action->Execute(Event("explicit manual cancellation")));
    EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountDoesNotCountACachedGuidTwice)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    auto* ai = _supportAis.front().get();
    auto* attackers = ai->GetAiObjectContext()->GetValue<GuidVector>("attackers");
    attackers->Set({_source->GetGUID(), _source->GetGUID()});
    ASSERT_EQ(attackers->Get().size(), 2u);
    EXPECT_TRUE(HasEnoughAoeTargets(ai, _player->GetPosition(), 10.0f, 1));
    EXPECT_FALSE(HasEnoughAoeTargets(ai, _player->GetPosition(), 10.0f, 2));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountRejectsACachedOtherPhaseUnit)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    auto* ai = _supportAis.front().get();
    _source->SetPhaseMask(2, false);
    ASSERT_EQ(ai->GetUnit(_source->GetGUID()), _source);
    ASSERT_FALSE(_source->GetPhaseMask() & _player->GetPhaseMask());
    EXPECT_FALSE(HasEnoughAoeTargets(ai, _player->GetPosition(), 10.0f, 1));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountRejectsACachedRemovedUnit)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    auto* ai = _supportAis.front().get();
    _source->SetInWorld(false);
    ASSERT_EQ(ai->GetUnit(_source->GetGUID()), _source);
    ASSERT_FALSE(_source->IsInWorld());
    EXPECT_FALSE(HasEnoughAoeTargets(ai, _player->GetPosition(), 10.0f, 1));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountRejectsACachedNowFriendlyUnit)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    _source->SetFaction(_player->GetFaction());
    ASSERT_TRUE(_player->IsFriendlyTo(_source));
    EXPECT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 10.0f, 1));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountRejectsACachedNowUnattackableUnit)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    _source->SetUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
    ASSERT_FALSE(_source->isTargetableForAttack(true, _player));
    EXPECT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 10.0f, 1));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeAoeTargetCountRetainsOneCurrentHostile)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor());
    ASSERT_TRUE(_source->isTargetableForAttack(true, _player));
    ASSERT_FALSE(_player->IsFriendlyTo(_source));
    EXPECT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 10.0f, 1));
    EXPECT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 10.0f, 2));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRainOfFireIgnoresACasterSideEnemyOutsideItsGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_WARLOCK));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 5740, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(5740);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 60.0f, 1));
    ASSERT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    RainOfFireChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel rain of fire");
    ASSERT_TRUE(action);
    EXPECT_TRUE(action->isUseful());
    EXPECT_TRUE(action->Execute(Event("native ground area cancellation")));
    EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRainOfFireRetainsItsOccupiedHighestRankArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_WARLOCK));
    _source->Relocate(20.0f, 0.0f, 0.0f);
    auto const* info = sSpellMgr->GetSpellInfo(47820);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->GetFirstRankSpell()->Id, 5740u);
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 47820, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(47820);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    RainOfFireChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeRainOfFireRequiresTheCurrentGroundAreaPhase)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_WARLOCK));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 47820, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(47820);
    ASSERT_TRUE(area);
    area->SetPhaseMask(2, false);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_FALSE(area->GetPhaseMask() & _player->GetPhaseMask());
    RainOfFireChannelCheckTrigger trigger(_supportAis.front().get(), 2);
    EXPECT_FALSE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel rain of fire");
    ASSERT_TRUE(action);
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("native ground area cancellation")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeVolleyIgnoresACasterSideEnemyOutsideItsGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_HUNTER));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 1510, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(1510);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 60.0f, 1));
    ASSERT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    VolleyChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel volley");
    ASSERT_TRUE(action);
    EXPECT_TRUE(action->isUseful());
    EXPECT_TRUE(action->Execute(Event("native ground area cancellation")));
    EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeVolleyRetainsItsOccupiedHighestRankArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_HUNTER));
    _source->Relocate(20.0f, 0.0f, 0.0f);
    auto const* info = sSpellMgr->GetSpellInfo(58434);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->GetFirstRankSpell()->Id, 1510u);
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 58434, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(58434);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    VolleyChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeVolleyRequiresTheCurrentGroundAreaPhase)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_HUNTER));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 58434, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(58434);
    ASSERT_TRUE(area);
    area->SetPhaseMask(2, false);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_FALSE(area->GetPhaseMask() & _player->GetPhaseMask());
    VolleyChannelCheckTrigger trigger(_supportAis.front().get(), 2);
    EXPECT_FALSE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel volley");
    ASSERT_TRUE(action);
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("native ground area cancellation")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHurricaneIgnoresACasterSideEnemyOutsideItsGroundArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_DRUID));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 16914, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(16914);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), _player->GetPosition(), 60.0f, 1));
    ASSERT_FALSE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    HurricaneChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel hurricane");
    ASSERT_TRUE(action);
    EXPECT_TRUE(action->isUseful());
    EXPECT_TRUE(action->Execute(Event("native ground area cancellation")));
    EXPECT_FALSE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHurricaneRetainsItsOccupiedHighestRankArea)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_DRUID));
    _source->Relocate(20.0f, 0.0f, 0.0f);
    auto const* info = sSpellMgr->GetSpellInfo(48467);
    ASSERT_TRUE(info);
    ASSERT_EQ(info->GetFirstRankSpell()->Id, 16914u);
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 48467, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(48467);
    ASSERT_TRUE(area);
    ASSERT_TRUE(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL));
    ASSERT_TRUE(HasEnoughAoeTargets(_supportAis.front().get(), area->GetPosition(), area->GetRadius(), 1));
    HurricaneChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHurricaneRequiresTheCurrentGroundAreaPhase)
{
    ASSERT_NO_FATAL_FAILURE(PrepareNativeAreaChannelActor(CLASS_DRUID));
    ASSERT_EQ(_player->CastSpell(20.0f, 0.0f, 0.0f, 48467, false), SPELL_CAST_OK);
    _player->m_Events.Update(1);
    auto* area = _player->GetDynObject(48467);
    ASSERT_TRUE(area);
    area->SetPhaseMask(2, false);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    ASSERT_FALSE(area->GetPhaseMask() & _player->GetPhaseMask());
    HurricaneChannelCheckTrigger trigger(_supportAis.front().get(), 2);
    EXPECT_FALSE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel hurricane");
    ASSERT_TRUE(action);
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("native ground area cancellation")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearDoesNotCountItsPrimaryChannelTarget)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(48045));
    MindSearChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearIgnoresACasterSideEnemyOutsideThePrimaryArea)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(53023, true, 2.0f));
    ASSERT_GT(_clone->GetDistance(_source), _mindSearRadius);
    MindSearChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_TRUE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearRetainsAnActualSecondaryTarget)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(53023, true));
    ASSERT_LE(_clone->GetDistance(_source), _mindSearRadius);
    MindSearChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearKeepsItsNativeCenterAfterAnAiTargetChange)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(53023, true));
    auto* ai = _supportAis.front().get();
    auto* currentTarget = ai->GetAiObjectContext()->GetValue<Unit*>("current target");
    currentTarget->Get();
    currentTarget->Set(_player);
    ASSERT_EQ(currentTarget->Get(), _player);
    ASSERT_EQ(_player->GetGuidValue(UNIT_FIELD_CHANNEL_OBJECT), _source->GetGUID());
    MindSearChannelCheckTrigger trigger(ai, 1);
    EXPECT_FALSE(trigger.IsActive());
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearRefusesAnInconsistentPrimaryPhase)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(48045));
    _source->SetPhaseMask(2, false);
    auto* channel = _player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    ASSERT_TRUE(channel);
    MindSearChannelCheckTrigger trigger(_supportAis.front().get(), 1);
    EXPECT_FALSE(trigger.IsActive());
    auto* action = _supportAis.front()->GetAiObjectContext()->GetAction("cancel mind sear");
    ASSERT_TRUE(action);
    EXPECT_FALSE(action->isUseful());
    EXPECT_FALSE(action->Execute(Event("native Mind Sear target phase")));
    EXPECT_EQ(_player->GetCurrentSpell(CURRENT_CHANNELED_SPELL), channel);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeMindSearOriginalPulseExcludesThePrimaryAndSelectsASecondary)
{
    ASSERT_NO_FATAL_FAILURE(StartNativeMindSear(53023, true));
    _map->InsertFixtureObject<Creature>(*_source);
    _map->InsertFixtureObject<Creature>(*_clone);
    auto* aura = _source->GetAura(53023, _player->GetGUID());
    ASSERT_TRUE(aura);
    NativeEncounterCastHook::MindSearTargets.clear();
    // Explicit native periodic update; the original spell script selects real grid-registered actors.
    aura->UpdateOwner(1000, _source);
    EXPECT_NE(std::find(NativeEncounterCastHook::MindSearTargets.begin(),
                        NativeEncounterCastHook::MindSearTargets.end(), _clone->GetGUID()),
              NativeEncounterCastHook::MindSearTargets.end());
    EXPECT_EQ(std::find(NativeEncounterCastHook::MindSearTargets.begin(),
                        NativeEncounterCastHook::MindSearTargets.end(), _source->GetGUID()),
              NativeEncounterCastHook::MindSearTargets.end());
    RecordProperty("native_mind_sear_pulse", _mindSearPulse);
    RecordProperty("supplied_native_aura_owner_update_ms", 1000);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFivePlayerTankRolePredicatesKeepCurrentSourcesAndDeathIndices)
{
    CheckNativeGenericPartyValues(5, false, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTenPlayerTankRolePredicatesKeepCurrentSourcesAndDeathIndices)
{
    CheckNativeGenericPartyValues(10, false, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTwentyFivePlayerTankRolePredicatesKeepCurrentSourcesAndDeathIndices)
{
    CheckNativeGenericPartyValues(25, false, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFivePlayerTankHelpersUseCurrentMapAndRosterSources)
{
    CheckNativeGenericPartyValues(5, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTenPlayerTankHelpersUseCurrentMapAndRosterSources)
{
    CheckNativeGenericPartyValues(10, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTwentyFivePlayerTankHelpersUseCurrentMapAndRosterSources)
{
    CheckNativeGenericPartyValues(25, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFivePlayerSnaredPartyTargetUsesCurrentMapSources)
{
    CheckNativeGenericPartyValues(5, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTenPlayerSnaredPartyTargetUsesCurrentMapSources)
{
    CheckNativeGenericPartyValues(10, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTwentyFivePlayerSnaredPartyTargetUsesCurrentMapSources)
{
    CheckNativeGenericPartyValues(25, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFivePlayerGenericPartyAndResurrectionUseCurrentMapSources)
{
    CheckNativeGenericPartyValues(5);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTenPlayerGenericPartyAndResurrectionUseCurrentMapSources)
{
    CheckNativeGenericPartyValues(10);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeTwentyFivePlayerGenericPartyAndResurrectionUseCurrentMapSources)
{
    CheckNativeGenericPartyValues(25);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkCachedReadyCannotBypassActualOpeningPullReadiness)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkCachedReadyCannotBypassActualOpeningPullReadiness)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkOpeningPackUsesOriginalGuardsAndActualDeathRespawn)
{
    CheckUkOpeningPack(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkOpeningPackUsesOriginalGuardsAndActualDeathRespawn)
{
    CheckUkOpeningPack(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkLevel65UsesOriginalNativeAdmissionThreshold)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_NORMAL, 65, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeNormalUkLevel68IsNotRejectedByAMaxLevelReadinessDefault)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_NORMAL, 68, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkLevel79RetainsOriginalNativeAdmissionRejection)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_HEROIC, 79, false);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkLevel80MeetsOnlyTheOriginalNativeLevelRequirement)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_HEROIC, 80, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHeroicUkLevel79HonorsOriginalInstanceIgnoreLevelConfiguration)
{
    CheckUkCachedOpeningReadiness(DUNGEON_DIFFICULTY_HEROIC, 79, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeScalingInputsUseOriginalHighRankOverridesInsteadOfRootCoefficients)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_SCALING_INPUT_TEST"));
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
        std::uint32_t Learned;
        float RootCoefficient;
        float LearnedCoefficient;
    };
    std::array<Input, 4> inputs{{{CLASS_MAGE, 116, 42842, 0.172f, 0.857f},
                                 {CLASS_SHAMAN, 331, 49273, 0.231f, 1.611f},
                                 {CLASS_PALADIN, 635, 48782, 0.481f, 1.66f},
                                 {CLASS_WARLOCK, 686, 47809, 0.14f, 0.857f}}};
    for (auto const& input : inputs)
    {
        SCOPED_TRACE(input.Learned);
        auto const* info = sSpellMgr->GetSpellInfo(input.Learned);
        ASSERT_TRUE(info);
        ASSERT_EQ(info->GetFirstRankSpell()->Id, input.Root);
        auto const* rootBonus = sSpellMgr->GetSpellBonusData(input.Root);
        ASSERT_TRUE(rootBonus);
        EXPECT_FLOAT_EQ(rootBonus->direct_damage, input.RootCoefficient);
        auto* player = CreateTestPlayer(960920 + input.Class);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
        player->SetLevel(80);
        player->setPowerType(POWER_MANA);
        player->SetUInt32Value(UNIT_FIELD_BASE_MANA, 4000);
        player->SetMaxPower(POWER_MANA, 10000);
        player->SetPower(POWER_MANA, 7000);
        player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        ASSERT_TRUE(player->addSpell(input.Root, SPEC_MASK_ALL, true));
        // Native addSpell can return false after learning and superseding an active lower rank.
        player->addSpell(input.Learned, SPEC_MASK_ALL, true);
        ASSERT_TRUE(player->HasSpell(input.Learned));
        ASSERT_TRUE(player->HasActiveSpell(input.Learned));
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto snapshot = CapturePveReadiness(*player, nullptr, ticket);
        auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                                 [&](auto const& value) { return value.RequestedSpell == input.Root; });
        ASSERT_NE(fact, snapshot.Spells.end());
        ASSERT_EQ(fact->LearnedSpell, input.Learned);
        ASSERT_TRUE(fact->Scaling);
        EXPECT_EQ(fact->Scaling->Spell, input.Learned);
        ASSERT_TRUE(fact->Scaling->OutputSpellModifiers);
        EXPECT_EQ(fact->Scaling->OutputSpellModifiers->Spell, input.Learned);
        EXPECT_FLOAT_EQ(fact->Scaling->OutputSpellModifiers->Direct.Multiplier, 1.0f);
        EXPECT_EQ(fact->Scaling->OutputSpellModifiers->Direct.Flat, 0);
        EXPECT_EQ(fact->Scaling->SchoolMask, info->SchoolMask);
        EXPECT_EQ(fact->Scaling->DamageClass, info->DmgClass);
        EXPECT_FLOAT_EQ(fact->Scaling->LevelPenalty, player->CalculateLevelPenalty(info));
        for (std::size_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
            EXPECT_FLOAT_EQ(fact->Scaling->EffectBonusMultipliers[effect], info->Effects[effect].BonusMultiplier);
        ASSERT_TRUE(fact->Scaling->DatabaseOverride);
        EXPECT_FLOAT_EQ(fact->Scaling->DatabaseOverride->DirectSpellPower, input.LearnedCoefficient);
        EXPECT_NE(fact->Scaling->DatabaseOverride->DirectSpellPower, input.RootCoefficient);
        EXPECT_FLOAT_EQ(fact->Scaling->DatabaseOverride->PeriodicSpellPower, 0.0f);
        EXPECT_FLOAT_EQ(fact->Scaling->DatabaseOverride->DirectAttackPower, 0.0f);
        EXPECT_FLOAT_EQ(fact->Scaling->DatabaseOverride->PeriodicAttackPower, 0.0f);
        EXPECT_EQ(player->GetPower(POWER_MANA), 7000u);
        EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
    }
    RecordProperty("native_scaling_original_rank_pairs", 4);
    RecordProperty("native_scaling_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeScalingInputsKeepOriginalFirstRankFallbackAndMissingOverrideDistinct)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_SCALING_INPUT_TEST"));
    auto* player = CreateTestPlayer(960939);
    player->SetLevel(80);
    auto const* root = sSpellMgr->GetSpellInfo(7294);
    auto const* learned = sSpellMgr->GetSpellInfo(54043);
    ASSERT_TRUE(root);
    ASSERT_TRUE(learned);
    ASSERT_EQ(learned->GetFirstRankSpell(), root);
    ASSERT_FALSE(WorldDatabase.Query("SELECT entry FROM spell_bonus_data WHERE entry=54043"));
    auto input = ObserveSupportSpellScalingInput(*player, *learned);
    ASSERT_TRUE(input);
    ASSERT_TRUE(input->DatabaseOverride);
    EXPECT_EQ(input->Spell, 54043u);
    EXPECT_EQ(sSpellMgr->GetSpellBonusData(54043), sSpellMgr->GetSpellBonusData(7294));
    EXPECT_FLOAT_EQ(input->DatabaseOverride->DirectSpellPower, 0.025f);
    EXPECT_FLOAT_EQ(input->DatabaseOverride->PeriodicSpellPower, 0.0f);
    for (auto id : {17u, 48066u, 12051u})
    {
        SCOPED_TRACE(id);
        auto const* info = sSpellMgr->GetSpellInfo(id);
        ASSERT_TRUE(info);
        ASSERT_FALSE(sSpellMgr->GetSpellBonusData(id));
        auto missing = ObserveSupportSpellScalingInput(*player, *info);
        ASSERT_TRUE(missing);
        EXPECT_FALSE(missing->DatabaseOverride);
    }
    RecordProperty("native_scaling_original_root_fallback", 1);
    RecordProperty("native_scaling_original_absent_overrides", 3);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeFourHealerFamiliesUseCurrentRecipientPercentWithoutHealing)
{
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
        bool Periodic;
    };
    constexpr std::array<Input, 4> inputs{{{CLASS_PALADIN, 635, false},
                                           {CLASS_PRIEST, 2060, false},
                                           {CLASS_SHAMAN, 331, false},
                                           {CLASS_DRUID, 774, true}}};
    std::uint32_t nextActor = 961100;
    for (auto const& input : inputs)
    {
        SCOPED_TRACE(input.Root);
        auto const* info = sSpellMgr->GetSpellInfo(input.Root);
        ASSERT_TRUE(info);
        while (info->GetNextRankSpell())
            info = info->GetNextRankSpell();
        auto* caster = CreateTestPlayer(nextActor++);
        auto* recipient = CreateTestPlayer(nextActor++);
        for (auto* player : {caster, recipient})
        {
            player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
            player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
            player->SetLevel(80);
            player->SetFaction(35);  // Original friendly faction, from the original client DBC.
            player->SetMaxHealth(1000);
            player->SetHealth(1000);
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 1000);
            player->SetPower(POWER_MANA, 500);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        }
        caster->addSpell(input.Root, SPEC_MASK_ALL, true);
        caster->addSpell(info->Id, SPEC_MASK_ALL, true);
        ASSERT_TRUE(caster->HasActiveSpell(info->Id));
        ASSERT_TRUE(caster->IsFriendlyTo(recipient));
        auto observed = ObserveSupportHealingPercentDone(*caster, *recipient, *info, input.Periodic);
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, caster->SpellPctHealingModsDone(recipient, info, input.Periodic ? DOT : HEAL));
        EXPECT_FLOAT_EQ(*observed, 1.0f);
        PveReadinessTicket ticket{CapturePveActor(caster, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto snapshot = CapturePveReadiness(*caster, nullptr, ticket);
        auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                                 [&](auto const& value) { return value.RequestedSpell == input.Root; });
        ASSERT_NE(fact, snapshot.Spells.end());
        ASSERT_EQ(fact->LearnedSpell, info->Id);
        auto self = input.Periodic ? fact->SelfPeriodicHealingPercentDone : fact->SelfDirectHealingPercentDone;
        ASSERT_TRUE(self);
        EXPECT_FLOAT_EQ(*self, 1.0f);
        recipient->SetPhaseMask(2, false);
        caster->SetPhaseMask(1, false);
        EXPECT_FALSE(ObserveSupportHealingPercentDone(*caster, *recipient, *info, input.Periodic));
        EXPECT_EQ(caster->GetHealth(), 1000u);
        EXPECT_EQ(recipient->GetHealth(), 1000u);
        EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
        EXPECT_TRUE(caster->GetSpellHistory()->GetSpellCooldowns().empty());
    }
    RecordProperty("native_healing_percent_original_healer_families", 4);
    RecordProperty("native_healing_percent_actual_healing", 0);
    RecordProperty("native_healing_percent_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeSimpleDirectHealsMatchOriginalDoneHealingStageAcrossLearnedRanks)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_DIRECT_HEAL_STAGE_TEST"));
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
    };
    constexpr std::array<Input, 8> inputs{{{CLASS_PALADIN, 635},
                                           {CLASS_PALADIN, 19750},
                                           {CLASS_PRIEST, 2060},
                                           {CLASS_PRIEST, 2061},
                                           {CLASS_SHAMAN, 331},
                                           {CLASS_SHAMAN, 8004},
                                           {CLASS_DRUID, 5185},
                                           {CLASS_DRUID, 8936}}};
    std::uint32_t nextActor = 961200;
    std::uint32_t tested = 0;
    for (auto const& input : inputs)
        for (bool highest : {false, true})
        {
            auto const* info = sSpellMgr->GetSpellInfo(input.Root);
            ASSERT_TRUE(info);
            if (highest)
            {
                ASSERT_TRUE(info->GetNextRankSpell());
                while (info->GetNextRankSpell())
                    info = info->GetNextRankSpell();
            }
            SCOPED_TRACE(info->Id);
            SCOPED_TRACE(info->DmgClass);
            auto* caster = CreateTestPlayer(nextActor++);
            auto* recipient = CreateTestPlayer(nextActor++);
            for (auto* player : {caster, recipient})
            {
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
                player->SetLevel(80);
                player->SetFaction(35);
                player->SetMaxHealth(1000);
                player->SetHealth(1000);
                player->setPowerType(POWER_MANA);
                player->SetMaxPower(POWER_MANA, 1000);
                player->SetPower(POWER_MANA, 500);
                player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            }
            caster->ApplySpellPowerBonus(1111, true);  // Actual native stat API; supplied test input only.
            caster->addSpell(input.Root, SPEC_MASK_ALL, true);
            caster->addSpell(info->Id, SPEC_MASK_ALL, true);
            ASSERT_TRUE(caster->HasActiveSpell(info->Id));
            std::uint8_t effect = MAX_SPELL_EFFECTS;
            for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
                if (info->Effects[index].IsEffect(SPELL_EFFECT_HEAL))
                {
                    effect = index;
                    break;
                }
            ASSERT_LT(effect, MAX_SPELL_EFFECTS);
            auto observed = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
            ASSERT_TRUE(observed);
            EXPECT_FALSE(recipient->HasSpell(info->Id));
            auto taken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *observed);
            ASSERT_TRUE(taken);
            for (unsigned sample = 0; sample < 16; ++sample)
            {
                auto base = info->Effects[effect].CalcValue(caster);
                ASSERT_GE(base, 0);
                // Mutable full native calculation only as this controlled uncharged reference.
                auto native = caster->SpellHealingBonusDone(recipient, info, base, HEAL, effect);
                EXPECT_GE(native, observed->Minimum);
                EXPECT_LE(native, observed->Maximum);
                auto nativeTaken = recipient->SpellHealingBonusTaken(caster, info, native, HEAL);
                EXPECT_GE(nativeTaken, taken->Minimum);
                EXPECT_LE(nativeTaken, taken->Maximum);
            }
            PveReadinessTicket ticket{CapturePveActor(caster, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
            auto snapshot = CapturePveReadiness(*caster, nullptr, ticket);
            auto fact = std::find_if(snapshot.Spells.begin(), snapshot.Spells.end(),
                                     [&](auto const& value) { return value.RequestedSpell == input.Root; });
            ASSERT_NE(fact, snapshot.Spells.end());
            ASSERT_EQ(fact->LearnedSpell, info->Id);
            ASSERT_TRUE(fact->SelfDirectHealStage[effect]);
            EXPECT_EQ(fact->SelfDirectHealStage[effect]->Minimum, observed->Minimum);
            EXPECT_EQ(fact->SelfDirectHealStage[effect]->Maximum, observed->Maximum);
            EXPECT_EQ(caster->GetHealth(), 1000u);
            EXPECT_EQ(recipient->GetHealth(), 1000u);
            EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
            EXPECT_TRUE(caster->GetSpellHistory()->GetSpellCooldowns().empty());
            ++tested;
        }
    EXPECT_EQ(tested, 16u);
    RecordProperty("native_direct_heal_stage_original_root_rank_cases", 16);
    RecordProperty("native_direct_heal_stage_native_samples_per_case", 16);
    RecordProperty("native_direct_heal_stage_actual_healing", 0);
    RecordProperty("native_direct_heal_stage_production_capacity_granted", 0);
    RecordProperty("native_direct_heal_taken_stage_original_root_rank_cases", 16);
    RecordProperty("native_direct_heal_taken_stage_native_samples_per_case", 16);
    RecordProperty("native_direct_heal_taken_stage_actual_healing", 0);
    RecordProperty("native_direct_heal_taken_stage_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeSimpleDirectHealStageBoundsActualNoncriticalHealthGains)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_DIRECT_HEAL_STAGE_TEST"));
    auto const* display = sCreatureDisplayInfoStore.LookupEntry(49);
    ASSERT_TRUE(display && sCreatureModelDataStore.LookupEntry(display->ModelId));
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
    };
    constexpr std::array<Input, 8> inputs{{{CLASS_PALADIN, 635},
                                           {CLASS_PALADIN, 19750},
                                           {CLASS_PRIEST, 2060},
                                           {CLASS_PRIEST, 2061},
                                           {CLASS_SHAMAN, 331},
                                           {CLASS_SHAMAN, 8004},
                                           {CLASS_DRUID, 5185},
                                           {CLASS_DRUID, 8936}}};
    std::uint32_t nextActor = 971200;
    std::uint32_t tested = 0;
    for (auto const& input : inputs)
        for (bool highest : {false, true})
        {
            auto const* info = sSpellMgr->GetSpellInfo(input.Root);
            ASSERT_TRUE(info);
            if (highest)
            {
                ASSERT_TRUE(info->GetNextRankSpell());
                while (info->GetNextRankSpell())
                    info = info->GetNextRankSpell();
            }
            SCOPED_TRACE(info->Id);
            SCOPED_TRACE(info->DmgClass);
            auto* caster = CreateTestPlayer(nextActor++);
            auto* recipient = CreateTestPlayer(nextActor++);
            for (auto* player : {caster, recipient})
            {
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
                player->SetLevel(80);
                player->SetFaction(35);
                // ForceInitValues bypasses normal login/model initialization. Native LOS needs
                // an actual loaded display/model, as in the existing native encounter fixture.
                player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                player->SetObjectScale(1.0f);
                ASSERT_GT(player->GetCollisionHeight(), 0.0f);
                player->GetMapRef().link(player->GetMap(), player);
                ObjectAccessor::AddObject<Player>(player);
                player->SetMaxHealth(1000);
                player->SetHealth(1000);
                player->setPowerType(POWER_MANA);
                player->SetMaxPower(POWER_MANA, 1000);
                player->SetPower(POWER_MANA, 500);
                player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            }
            ASSERT_EQ(ObjectAccessor::GetUnit(*caster, recipient->GetGUID()), recipient);
            recipient->SetMaxHealth(100000);
            recipient->SetHealth(10000);
            for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 0.0f);
            caster->ApplySpellPowerBonus(1111, true);  // Actual native stat API; supplied test input only.
            caster->addSpell(input.Root, SPEC_MASK_ALL, true);
            caster->addSpell(info->Id, SPEC_MASK_ALL, true);
            ASSERT_TRUE(caster->HasActiveSpell(info->Id));
            std::uint8_t effect = MAX_SPELL_EFFECTS;
            for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
                if (info->Effects[index].IsEffect(SPELL_EFFECT_HEAL))
                {
                    effect = index;
                    break;
                }
            ASSERT_LT(effect, MAX_SPELL_EFFECTS);
            auto observed = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
            ASSERT_TRUE(observed);
            EXPECT_FALSE(recipient->HasSpell(info->Id));
            auto taken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *observed);
            ASSERT_TRUE(taken);
            for (unsigned sample = 0; sample < 4; ++sample)
            {
                // Supplied controlled preconditions: no crit stats, no world tick between casts,
                // large missing-health window, and native triggered flags bypass timing/power costs.
                recipient->SetHealth(10000);
                for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                    caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 0.0f);
                auto currentDone = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
                ASSERT_TRUE(currentDone);
                auto currentTaken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *currentDone);
                ASSERT_TRUE(currentTaken);
                auto before = recipient->GetHealth();
                ASSERT_EQ(caster->CastSpell(recipient, info, TRIGGERED_FULL_MASK), SPELL_CAST_OK);
                auto after = recipient->GetHealth();
                ASSERT_GT(after, before);
                auto gain = after - before;
                EXPECT_GE(gain, currentTaken->Minimum);
                EXPECT_LE(gain, currentTaken->Maximum);
                EXPECT_EQ(caster->GetHealth(), 1000u);
                EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
            }
            ++tested;
        }
    EXPECT_EQ(tested, 16u);
    RecordProperty("native_simple_heal_physical_original_root_rank_cases", 16);
    RecordProperty("native_simple_heal_physical_supplied_native_display_id", 49);
    RecordProperty("native_simple_heal_physical_native_target_guid_resolution", 1);
    RecordProperty("native_simple_heal_physical_casts_per_case", 4);
    RecordProperty("native_simple_heal_physical_total_casts", 64);
    RecordProperty("native_simple_heal_physical_crit_school_fields_supplied_zero", 1);
    RecordProperty("native_simple_heal_physical_triggered_timing_power_bypass", 1);
    RecordProperty("native_simple_heal_physical_world_ticks_between_casts", 0);
    RecordProperty("native_simple_heal_physical_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeHealingTargetRunMapTenNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_NORMAL, false, true));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeHealingTargetRunMapTwentyFiveNormal)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_NORMAL, false, true));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeHealingTargetRunMapTenHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(10, RAID_DIFFICULTY_10MAN_HEROIC, false, true));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeHealingTargetRunMapTwentyFiveHeroic)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeRaidRunMapRoster(25, RAID_DIFFICULTY_25MAN_HEROIC, false, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeSimpleDirectHealCriticalStageBoundsActualCriticalHealthGains)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_DIRECT_HEAL_STAGE_TEST"));
    auto const* display = sCreatureDisplayInfoStore.LookupEntry(49);
    ASSERT_TRUE(display && sCreatureModelDataStore.LookupEntry(display->ModelId));
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
    };
    constexpr std::array<Input, 8> inputs{{{CLASS_PALADIN, 635},
                                           {CLASS_PALADIN, 19750},
                                           {CLASS_PRIEST, 2060},
                                           {CLASS_PRIEST, 2061},
                                           {CLASS_SHAMAN, 331},
                                           {CLASS_SHAMAN, 8004},
                                           {CLASS_DRUID, 5185},
                                           {CLASS_DRUID, 8936}}};
    std::uint32_t nextActor = 972200;
    std::uint32_t tested = 0;
    for (auto const& input : inputs)
        for (bool highest : {false, true})
        {
            auto const* info = sSpellMgr->GetSpellInfo(input.Root);
            ASSERT_TRUE(info);
            if (highest)
            {
                ASSERT_TRUE(info->GetNextRankSpell());
                while (info->GetNextRankSpell())
                    info = info->GetNextRankSpell();
            }
            SCOPED_TRACE(info->Id);
            SCOPED_TRACE(info->DmgClass);
            auto* caster = CreateTestPlayer(nextActor++);
            auto* recipient = CreateTestPlayer(nextActor++);
            for (auto* player : {caster, recipient})
            {
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
                player->SetLevel(80);
                player->SetFaction(35);
                // ForceInitValues bypasses normal login/model initialization. Native LOS needs
                // an actual loaded display/model, as in the existing native encounter fixture.
                player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                player->SetObjectScale(1.0f);
                ASSERT_GT(player->GetCollisionHeight(), 0.0f);
                player->GetMapRef().link(player->GetMap(), player);
                ObjectAccessor::AddObject<Player>(player);
                player->SetMaxHealth(1000);
                player->SetHealth(1000);
                player->setPowerType(POWER_MANA);
                player->SetMaxPower(POWER_MANA, 1000);
                player->SetPower(POWER_MANA, 500);
                player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            }
            ASSERT_EQ(ObjectAccessor::GetUnit(*caster, recipient->GetGUID()), recipient);
            recipient->SetMaxHealth(100000);
            recipient->SetHealth(10000);
            for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 100.0f);
            caster->ApplySpellPowerBonus(1111, true);  // Actual native stat API; supplied test input only.
            caster->addSpell(input.Root, SPEC_MASK_ALL, true);
            caster->addSpell(info->Id, SPEC_MASK_ALL, true);
            ASSERT_TRUE(caster->HasActiveSpell(info->Id));
            std::uint8_t effect = MAX_SPELL_EFFECTS;
            for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
                if (info->Effects[index].IsEffect(SPELL_EFFECT_HEAL))
                {
                    effect = index;
                    break;
                }
            ASSERT_LT(effect, MAX_SPELL_EFFECTS);
            auto observed = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
            ASSERT_TRUE(observed);
            EXPECT_FALSE(recipient->HasSpell(info->Id));
            auto taken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *observed);
            ASSERT_TRUE(taken);
            for (unsigned sample = 0; sample < 4; ++sample)
            {
                // Supplied controlled preconditions: 100-percent crit stats, no world tick between casts,
                // large missing-health window, and native triggered flags bypass timing/power costs.
                recipient->SetHealth(10000);
                for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                    caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 100.0f);
                auto currentDone = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
                ASSERT_TRUE(currentDone);
                auto currentTaken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *currentDone);
                ASSERT_TRUE(currentTaken);
                auto critical = ObserveSupportCriticalHealStage(*caster, *info, *currentTaken);
                ASSERT_TRUE(critical);
                ASSERT_TRUE(info->IsCritCapable());
                auto before = recipient->GetHealth();
                ASSERT_EQ(caster->CastSpell(recipient, info, TRIGGERED_FULL_MASK), SPELL_CAST_OK);
                auto after = recipient->GetHealth();
                ASSERT_GT(after, before);
                auto gain = after - before;
                EXPECT_GT(gain, currentTaken->Maximum);
                EXPECT_GE(gain, critical->Minimum);
                EXPECT_LE(gain, critical->Maximum);
                EXPECT_EQ(caster->GetHealth(), 1000u);
                EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
            }
            ++tested;
        }
    EXPECT_EQ(tested, 16u);
    RecordProperty("native_simple_heal_critical_physical_original_root_rank_cases", 16);
    RecordProperty("native_simple_heal_critical_physical_supplied_native_display_id", 49);
    RecordProperty("native_simple_heal_critical_physical_native_target_guid_resolution", 1);
    RecordProperty("native_simple_heal_critical_physical_casts_per_case", 4);
    RecordProperty("native_simple_heal_critical_physical_total_casts", 64);
    RecordProperty("native_simple_heal_critical_physical_crit_school_fields_supplied_hundred", 1);
    RecordProperty("native_simple_heal_critical_physical_triggered_timing_power_bypass", 1);
    RecordProperty("native_simple_heal_critical_physical_world_ticks_between_casts", 0);
    RecordProperty("native_simple_heal_critical_physical_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeSimpleDirectHealCurrentHealthStageBoundsActualCriticalOverheal)
{
    ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_DIRECT_HEAL_STAGE_TEST"));
    auto const* display = sCreatureDisplayInfoStore.LookupEntry(49);
    ASSERT_TRUE(display && sCreatureModelDataStore.LookupEntry(display->ModelId));
    struct Input
    {
        std::uint8_t Class;
        std::uint32_t Root;
    };
    constexpr std::array<Input, 8> inputs{{{CLASS_PALADIN, 635},
                                           {CLASS_PALADIN, 19750},
                                           {CLASS_PRIEST, 2060},
                                           {CLASS_PRIEST, 2061},
                                           {CLASS_SHAMAN, 331},
                                           {CLASS_SHAMAN, 8004},
                                           {CLASS_DRUID, 5185},
                                           {CLASS_DRUID, 8936}}};
    std::uint32_t nextActor = 974200;
    std::uint32_t tested = 0;
    for (auto const& input : inputs)
        for (bool highest : {false, true})
        {
            auto const* info = sSpellMgr->GetSpellInfo(input.Root);
            ASSERT_TRUE(info);
            if (highest)
            {
                ASSERT_TRUE(info->GetNextRankSpell());
                while (info->GetNextRankSpell())
                    info = info->GetNextRankSpell();
            }
            SCOPED_TRACE(info->Id);
            SCOPED_TRACE(info->DmgClass);
            auto* caster = CreateTestPlayer(nextActor++);
            auto* recipient = CreateTestPlayer(nextActor++);
            for (auto* player : {caster, recipient})
            {
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
                player->SetByteValue(UNIT_FIELD_BYTES_0, 1, input.Class);
                player->SetLevel(80);
                player->SetFaction(35);
                // ForceInitValues bypasses normal login/model initialization. Native LOS needs
                // an actual loaded display/model, as in the existing native encounter fixture.
                player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
                player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
                player->SetObjectScale(1.0f);
                ASSERT_GT(player->GetCollisionHeight(), 0.0f);
                player->GetMapRef().link(player->GetMap(), player);
                ObjectAccessor::AddObject<Player>(player);
                player->SetMaxHealth(1000);
                player->SetHealth(1000);
                player->setPowerType(POWER_MANA);
                player->SetMaxPower(POWER_MANA, 1000);
                player->SetPower(POWER_MANA, 500);
                player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            }
            ASSERT_EQ(ObjectAccessor::GetUnit(*caster, recipient->GetGUID()), recipient);
            recipient->SetMaxHealth(100000);
            recipient->SetHealth(10000);
            for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 100.0f);
            caster->ApplySpellPowerBonus(1111, true);  // Actual native stat API; supplied test input only.
            caster->addSpell(input.Root, SPEC_MASK_ALL, true);
            caster->addSpell(info->Id, SPEC_MASK_ALL, true);
            ASSERT_TRUE(caster->HasActiveSpell(info->Id));
            std::uint8_t effect = MAX_SPELL_EFFECTS;
            for (std::uint8_t index = 0; index < MAX_SPELL_EFFECTS; ++index)
                if (info->Effects[index].IsEffect(SPELL_EFFECT_HEAL))
                {
                    effect = index;
                    break;
                }
            ASSERT_LT(effect, MAX_SPELL_EFFECTS);
            auto observed = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
            ASSERT_TRUE(observed);
            EXPECT_FALSE(recipient->HasSpell(info->Id));
            auto taken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *observed);
            ASSERT_TRUE(taken);
            for (unsigned sample = 0; sample < 4; ++sample)
            {
                // Supplied controlled preconditions: 100-percent crit stats, no world tick between casts,
                // large missing-health window, and native triggered flags bypass timing/power costs.
                recipient->SetHealth(100000 - std::array<std::uint32_t, 4>{0, 1, 25, 90000}[sample]);
                for (std::uint16_t school = 0; school < MAX_SPELL_SCHOOL; ++school)
                    caster->SetFloatValue(static_cast<std::uint16_t>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school, 100.0f);
                auto currentDone = ObserveSupportDirectHealStage(*caster, *recipient, *info, effect);
                ASSERT_TRUE(currentDone);
                auto currentTaken = ObserveSupportDirectHealTakenStage(*caster, *recipient, *info, *currentDone);
                ASSERT_TRUE(currentTaken);
                auto critical = ObserveSupportCriticalHealStage(*caster, *info, *currentTaken);
                ASSERT_TRUE(critical);
                ASSERT_TRUE(info->IsCritCapable());
                auto healthStage = ObserveSupportHealHealthStage(*caster, *recipient, *info, *critical);
                ASSERT_TRUE(healthStage);
                EXPECT_EQ(healthStage->MatchingAbsorb, 0u);
                auto before = recipient->GetHealth();
                ASSERT_EQ(caster->CastSpell(recipient, info, TRIGGERED_FULL_MASK), SPELL_CAST_OK);
                auto after = recipient->GetHealth();
                ASSERT_GE(after, before);
                auto gain = after - before;
                EXPECT_GE(gain, healthStage->HealthGainIfUnchanged.Minimum);
                EXPECT_LE(gain, healthStage->HealthGainIfUnchanged.Maximum);
                if (sample < 3)
                    EXPECT_EQ(gain, (std::array<std::uint32_t, 4>{0, 1, 25, 90000}[sample]));
                else
                    EXPECT_GT(gain, currentTaken->Maximum);
                EXPECT_EQ(caster->GetHealth(), 1000u);
                EXPECT_EQ(caster->GetPower(POWER_MANA), 500u);
            }
            ++tested;
        }
    EXPECT_EQ(tested, 16u);
    RecordProperty("native_simple_heal_health_physical_original_root_rank_cases", 16);
    RecordProperty("native_simple_heal_health_physical_supplied_native_display_id", 49);
    RecordProperty("native_simple_heal_health_physical_native_target_guid_resolution", 1);
    RecordProperty("native_simple_heal_health_physical_casts_per_case", 4);
    RecordProperty("native_simple_heal_health_physical_total_casts", 64);
    RecordProperty("native_simple_heal_health_physical_crit_school_fields_supplied_hundred", 1);
    RecordProperty("native_simple_heal_health_physical_triggered_timing_power_bypass", 1);
    RecordProperty("native_simple_heal_health_physical_world_ticks_between_casts", 0);
    RecordProperty("native_simple_heal_health_physical_production_capacity_granted", 0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalSittingTankReceivesOriginalGuardSpellCriticalHits)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_NORMAL, true, true));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicSittingTankReceivesOriginalGuardSpellCriticalHits)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_HEROIC, true, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalOriginalGuardSpellsProduceIsolatedActualHealthLoss)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_NORMAL, true));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicOriginalGuardSpellsProduceIsolatedActualHealthLoss)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_HEROIC, true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMeleeDoneStagesUseActualAssignedTankAndNativeModifiers)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_NORMAL));
}
TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMeleeDoneStagesUseActualAssignedTankAndNativeModifiers)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_HEROIC));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalGuardSmartEventsUseOriginalCurrentTimersAndSpellInputs)
{
    CheckUkNativeScheduledCasts(0);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicGuardSmartEventsUseOriginalCurrentTimersAndSpellInputs)
{
    CheckUkNativeScheduledCasts(1);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalGuardSmartAIExecutesOriginalRepeatedCombatSpells)
{
    CheckUkNativeScheduledCasts(0, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicGuardSmartAIExecutesOriginalRepeatedCombatSpells)
{
    CheckUkNativeScheduledCasts(1, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalArmoredTankReceivesOriginalGuardCriticalHits)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_NORMAL, true, true, 20000));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicArmoredTankReceivesOriginalGuardCriticalHits)
{
    ASSERT_NO_FATAL_FAILURE(CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_HEROIC, true, true, 20000));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalInitialPartyEstimateUsesOriginalCurrentFrostTargets)
{
    CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_NORMAL, false, false, 0, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicInitialPartyEstimateUsesOriginalCurrentFrostTargets)
{
    CheckUkNativeMeleeDoneTargets(DUNGEON_DIFFICULTY_HEROIC, false, false, 0, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalForgeTrashOriginalAuraAndSpellReferences)
{
    CheckUkForgeSpellReferences(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicForgeTrashOriginalAuraAndSpellReferences)
{
    CheckUkForgeSpellReferences(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedGuardianPreparationSetsSafeNativeStance)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedGuardianControl(false));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeOwnedGuardianFollowReturnsToOwnerWithoutPetPointer)
{
    ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedGuardianControl(true));
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalOriginalMetalworkerFieryWeaponProcDealsActualDamage)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicOriginalMetalworkerFieryWeaponProcDealsActualDamage)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMetalworkerSmartSunderChangesActualTankArmor)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL, false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMetalworkerSmartSunderChangesActualTankArmor)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC, false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMetalworkerSunderPredictsNativeScaledArmor)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL, false, false, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMetalworkerSunderPredictsNativeScaledArmor)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC, false, false, true, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalOriginalWeaponsmithSmartAIExecutesDamageStunAndDisarm)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicOriginalWeaponsmithSmartAIExecutesDamageStunAndDisarm)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalWeaponsmithDurationModifiersReduceActualStunAndDisarm)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_NORMAL, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicWeaponsmithDurationModifiersReduceActualStunAndDisarm)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_HEROIC, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalForgeAssistanceRejectsUnloadedObjectGrids)
{
    CheckUkNativeForgeAssistanceUnloadedGrid(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicForgeAssistanceRejectsUnloadedObjectGrids)
{
    CheckUkNativeForgeAssistanceUnloadedGrid(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalUsesNativeProximityAndAssistance)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, 3);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalNativeProximityStillEngagesWithAssistanceDisabled)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, 4);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicUsesNativeProximityAndAssistance)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, 3);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicNativeProximityStillEngagesWithAssistanceDisabled)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, 4);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalOwnedGuardianHasItsOwnNativeProximityInput)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, 5);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicOwnedGuardianHasItsOwnNativeProximityInput)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, 5);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalDisabledAssistanceDoesNotRecruitOriginalPatrols)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, 2);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicDisabledAssistanceDoesNotRecruitOriginalPatrols)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, 2);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalForgeUsesNativeDelayedAndPeriodicAssistance)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicForgeUsesNativeDelayedAndPeriodicAssistance)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalDrakeHallUsesHandlerRageAndMeleeFrontal)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL, 6);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicDrakeHallUsesHandlerRageAndMeleeFrontal)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC, 6);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalFourOriginalWeaponsmithsFollowTheirNativePatrols)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicFourOriginalWeaponsmithsFollowTheirNativePatrols)
{
    CheckUkNativeOriginalForgePatrol(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalFirstForgeMasterUsesMeleeAndMarksEngagementBeforeDeath)
{
    CheckUkNativeSharedSunderCombat(DUNGEON_DIFFICULTY_NORMAL, ForgeCheck::FirstMaster);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalOrderedMastersRequireTheirOwnHomesAndPriorDeaths)
{
    CheckUkNativeSharedSunderCombat(DUNGEON_DIFFICULTY_NORMAL, ForgeCheck::OrderedMasters);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalTwoOriginalMetalworkersShareOneSunderStackAura)
{
    CheckUkNativeSharedSunderCombat(DUNGEON_DIFFICULTY_NORMAL);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicTwoOriginalMetalworkersShareOneSunderStackAura)
{
    CheckUkNativeSharedSunderCombat(DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalWeaponsmithCleaveUsesNativeAoeModifiersAndFrontChainTarget)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicWeaponsmithCleaveUsesNativeAoeModifiersAndFrontChainTarget)
{
    CheckUkNativeWeaponsmithCombat(DUNGEON_DIFFICULTY_HEROIC, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMetalworkerFieryWeaponUsesNativeCritVulnerability)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL, false, false, false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMetalworkerFireCritMatchesShieldWallDamage)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC, false, true, false, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMetalworkerEnrageKeepsItsFireDamageStage)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMetalworkerEnrageKeepsItsFireDamageStage)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkNormalMetalworkerFireStageMatchesShieldWallHealthLoss)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_NORMAL, false, true);
}

TEST_F(PveNativeEncounterDatabaseTest, NativeUkHeroicMetalworkerFireStageMatchesShieldWallHealthLoss)
{
    CheckUkNativeFieryWeaponProc(DUNGEON_DIFFICULTY_HEROIC, false, true);
}

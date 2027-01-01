/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <errmsg.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <thread>
#include <tuple>
#include <vector>

#include "AccountMgr.h"
#include "AiFactory.h"
#include "AiObjectContext.h"
#include "BattlegroundMgr.h"
#include "BotActivityLocation.h"
#include "BotActivityRuntime.h"
#include "CharacterCache.h"
#include "CharacterChangeMgr.h"
#include "CombatManager.h"
#include "Config.h"
#include "Creature.h"
#include "CreatureAI.h"
#include "DatabaseEnv.h"
#include "DatabaseLoader.h"
#include "FeatureAccessMgr.h"
#include "GameObject.h"
#include "GameTime.h"
#include "Group.h"
#include "GroupMgr.h"
#include "InstanceSaveMgr.h"
#include "InstanceScript.h"
#include "Item.h"
#include "LFG.h"
#include "LFGMgr.h"
#include "LFGPackets.h"
#include "LfgActions.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "ModuleMgr.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "MySQLPreparedStatement.h"
#include "MySQLThreading.h"
#include "Northrend/UtgardeKeep/UtgardeKeep/utgarde_keep.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "OutdoorPvPMgr.h"
#include "PathGenerator.h"
#include "Pet.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotFactory.h"
#include "PlayerbotMgr.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "PlayerbotsDatabase.h"
#include "PveActorClaims.h"
#include "PveCandidateDiscovery.h"
#include "PveContentCatalog.h"
#include "PveCorpseEntrance.h"
#include "PveCorpseReturn.h"
#include "PveCurrentRunRecovery.h"
#include "PveDungeonGoals.h"
#include "PveFormationPlanner.h"
#include "PveGroundMovement.h"
#include "PveGroundPath.h"
#include "PveLfgCategory.h"
#include "PveLfgDemand.h"
#include "PveLfgProposal.h"
#include "PveLfgReward.h"
#include "PveMusterClearance.h"
#include "PveNativeBindings.h"
#include "PveNativeRecovery.h"
#include "PveNativeRunBridge.h"
#include "PveOpeningPackGoals.h"
#include "PveOpeningPull.h"
#include "PveReadinessRuntime.h"
#include "PveRouteApproach.h"
#include "PveRunActionGuard.h"
#include "PveRunMapRuntime.h"
#include "PveRunMapStore.h"
#include "PveRunRuntime.h"
#include "PveRunStatements.h"
#include "PveUkDrakeDamage.h"
#include "PveUkDrakeRecovery.h"
#include "PveUkPrince.h"
#include "PveUkShield.h"
#include "PveUkWhiteTail.h"
#include "PveWaterPreparation.h"
#include "QueryCallback.h"
#include "QuestDef.h"
#include "RandomPlayerbotMgr.h"
#include "RBAC.h"
#include "Realm.h"
#include "ReleaseSpiritAction.h"
#include "ScriptDefines/AllSpellScript.h"
#include "ScriptDefines/PlayerScript.h"
#include "ScriptDefines/ServerScript.h"
#include "ScriptLoader.h"
#include "ScriptMgr.h"
#include "SecretMgr.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "Timer.h"
#include "TradeData.h"
#include "World.h"
#include "WorldSession.h"

// The generated module loader is linked into the same native test executable.
void AddModulesScripts();

#include <gtest/gtest.h>

namespace
{
class NativeLfgRoleProbe : public LfgJoinAction
{
public:
    using LfgJoinAction::GetRoles;
    using LfgJoinAction::LfgJoinAction;
};

// The ordinary module DB still runs the full startup/identity path. This additional
// owned four-table namespace isolates repeated controller cases and retains their histories.
class NativeControllerConnection : public PlayerbotsDatabaseConnection
{
public:
    explicit NativeControllerConnection(MySQLConnectionInfo& info) : PlayerbotsDatabaseConnection(info) {}
    NativeControllerConnection(ProducerConsumerQueue<SQLOperation*>* queue, MySQLConnectionInfo& info,
                               std::shared_ptr<std::atomic_bool> lostCommit)
        : PlayerbotsDatabaseConnection(queue, info), _lostCommit(std::move(lostCommit))
    {
    }

    bool Execute(std::string_view sql) override
    {
        bool success = MySQLConnection::Execute(sql);
        if (success && sql == "COMMIT" && _lostCommit && _lostCommit->exchange(false))
        {
            // Test-only: the private DB committed, but its caller loses this one ACK.
            _lastStatementError = CR_SERVER_LOST;
            _lastQuerySucceeded = false;
            return false;
        }
        return success;
    }

protected:
    void DoPrepareStatements() override
    {
        m_stmts.resize(MAX_PLAYERBOTS_STATEMENTS);
        for (auto const& definition : PlayerbotPve::PveStatements)
            PrepareStatement(definition.Index, definition.Sql, CONNECTION_BOTH);
    }

private:
    std::shared_ptr<std::atomic_bool> _lostCommit;
};

class NativeControllerPool : public PlayerbotsDatabasePool
{
public:
    std::shared_ptr<std::atomic_bool> LostCommitNext = std::make_shared<std::atomic_bool>(false);

protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override
    {
        return new NativeControllerConnection(info);
    }
    MySQLConnection* CreateAsyncConnection(ProducerConsumerQueue<SQLOperation*>* queue,
                                           MySQLConnectionInfo& info) override
    {
        return new NativeControllerConnection(queue, info, LostCommitNext);
    }
};

void WriteForgeRecord(std::ostream& trace, std::uint64_t elapsed, std::string_view event, Unit& unit, ObjectGuid link)
{
    auto* creature = unit.ToCreature();
    auto* victim = unit.GetVictim();
    trace << elapsed << '\t' << event << '\t' << unit.GetGUID().GetRawValue() << '\t'
          << unit.GetOwnerGUID().GetRawValue() << '\t' << unit.GetEntry() << '\t'
          << (creature ? creature->GetSpawnId() : 0) << '\t' << unit.GetHealth() << '\t'
          << unit.GetPower(POWER_MANA) << '\t' << unit.IsInCombat() << '\t'
          << (victim ? victim->GetGUID().GetRawValue() : 0) << '\t' << unit.GetPositionX() << '\t'
          << unit.GetPositionY() << '\t' << unit.GetPositionZ() << '\t' << link.GetRawValue() << '\t';
}

void WriteForgeEstimate(std::ostream& trace, PlayerbotPve::PveForgeContactEstimate const& forge)
{
    using namespace PlayerbotPve;
    trace << ",blocker=" << forge.Blocker << ",budget=" << int(forge.Budget.State)
          << ",aura=" << forge.AuraLifetimeMs.value_or(0)
          << ",auraSpell=" << forge.LimitingAuraSpell
          << ",auraActor=" << forge.LimitingAuraActor << ",throwCd=" << forge.ThrowCooldownMs
          << ",step=" << forge.Step << ",support=" << forge.SupportBlocker
          << ",secondary=" << forge.SecondaryBlocker << ",direct=" << forge.Direct
          << ",helpers=" << forge.Helpers << ",worker=" << forge.WorkerHelper
          << ",patrol=" << bool(forge.FirstPatrolContactMs)
          << ",horizon=" << (forge.Damage ? forge.Damage->HorizonMs : 0)
          << ",heals=" << (forge.Healing ? int(forge.Healing->Casts) : -1)
          << ",prefix=" << forge.Budget.BeforeFirstHeal
          << ",reserve=" << forge.Budget.AfterReserve << ",spawns=";
    for (auto spawn : forge.Spawns)
        trace << spawn << '/';
    if (forge.Healing)
    {
        auto const& heal = *forge.Healing;
        trace << ",healPlan=" << heal.Caster.Guid << ':' << heal.Recipient.Guid << ':'
              << heal.Spell << ':' << heal.FirstHealAtMs << ':' << heal.CadenceMs << ':'
              << heal.HealingPerCastMinimum << ':' << heal.ManaPerCast;
    }
    if (forge.Damage)
    {
        trace << ",mageExtraMs=" << PveUkOpeningPartyEstimate{}.DamageStartupMs
              << ",mageCredit=weakest-two";
        trace << ",enemyHp=" << forge.Damage->EnemyHealth << ",magePlan=";
        for (auto const& row : forge.Damage->Damage)
            trace << row.Caster.Guid << ':' << row.LearnedSpell << ':' << row.MinimumDamage
                  << ':' << row.FirstDamageAtMs << ':' << row.IntervalMs << ':'
                  << row.PlannedCasts << ':' << row.PlannedMana << '/';
    }
}

// A stationary throw can be authorized and consumed between two route polls.
// Spell::prepare calls this on the owner map while the dispatch scope still exists.
// Copy only the live diagnostic. A prepare is not a hit or a successful pull.
class NativeForgeThrowProbe : public AllSpellScript
{
public:
    NativeForgeThrowProbe() : AllSpellScript("pve_native_forge_throw_probe", {ALLSPELLHOOK_ON_PREPARE}) {}

    void Begin(ObjectGuid tank, ObjectGuid group, uint32 instance, std::chrono::steady_clock::time_point started)
    {
        std::lock_guard lock(_mutex);
        _tank = tank;
        _group = group;
        _instance = instance;
        _started = started;
        _pending.clear();
    }

    void End()
    {
        std::lock_guard lock(_mutex);
        _instance = 0;
    }

    void Drain(std::ostream& trace)
    {
        std::lock_guard lock(_mutex);
        if (!_pending.empty())
        {
            trace << _pending;
            _pending.clear();
        }
    }

    void OnSpellPrepare(Spell* spell, Unit* caster, SpellInfo const* info) override
    {
        using namespace PlayerbotPve;
        if (!info || info->Id != PveHeroicThrow || !spell || spell->IsTriggered() || !caster || !caster->IsPlayer())
            return;
        std::lock_guard lock(_mutex);
        auto* map = caster->FindMap();
        if (!_instance || caster->GetGUID() != _tank || !map || map->GetId() != 574 ||
            map->GetInstanceId() != _instance || !_pending.empty())
            return;
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - _started).count();
        auto frame = PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, _instance, MonotonicNow());
        if (!frame)
            return;
        auto progress = ReadPveRouteProgressDiagnostic(*map, frame->Control.Run, _tank.GetRawValue());
        auto target = spell->m_targets.GetUnitTargetGUID();
        if (!progress || !progress->TaskId || !progress->TaskAuthorized || !progress->TaskOpeningPull ||
            !progress->Forge || progress->Forge->Step != "heroic-throw" || !target ||
            progress->Forge->Blocker != target.GetRawValue())
            return;
        std::ostringstream row;
        WriteForgeRecord(row, elapsed, "route", *caster, target);
        row << "frame=" << bool(frame) << ",progress=" << bool(progress) << ",goal=" << progress->Goal
            << ",task=" << progress->TaskId << ",authorized=" << progress->TaskAuthorized << ",prepare=" << info->Id;
        WriteForgeEstimate(row, *progress->Forge);
        row << '\n';
        _pending = row.str();
    }

private:
    std::mutex _mutex;
    ObjectGuid _tank, _group;
    uint32 _instance = 0;
    std::chrono::steady_clock::time_point _started{};
    std::string _pending;
};

// Test-only observation of the original core packets, before its socket check.
// No spell binding, combat input, packet mutation or production observer is added.
class NativeCombatPacketCapture
{
public:
    ~NativeCombatPacketCapture() { End(); }

    bool Begin(std::string path, ObjectGuid recipient, std::chrono::steady_clock::time_point started)
    {
        std::lock_guard lock(_mutex);
        EndLocked();
        _path = std::move(path);
        _recipient = recipient;
        _started = started;
        _packets = _bytes = 0;
        _truncated = false;
        _stream.open(_path);
        _stream << "# pve-native-packets-v1: milliseconds\trecipient\topcode\thex_payload\n";
        return bool(_stream);
    }

    void End()
    {
        std::lock_guard lock(_mutex);
        EndLocked();
    }

    // A forced shutdown may never reach End(). Publish only the flushed
    // byte boundaries of a completed pack, never a successful test result.
    void Checkpoint(std::streamoff routeBytes)
    {
        std::lock_guard lock(_mutex);
        if (!_stream.is_open() || _truncated || !_packets || routeBytes <= 0)
            return;
        _stream.flush();
        std::streamoff const packetBytes = _stream.tellp();
        if (!_stream || packetBytes <= 0)
            return;
        auto finalName = _path + ".prefix.json";
        auto tempName = finalName + ".tmp";
        std::ofstream out(tempName);
        out << "{\"format\":\"pve-native-prefix-v1\",\"recipient_guid\":" << _recipient.GetRawValue()
            << ",\"packets\":" << _packets << ",\"payload_bytes\":" << _bytes << ",\"packet_bytes\":" << packetBytes
            << ",\"route_bytes\":" << routeBytes << "}" << std::endl;
        out.close();
        if (out)
        {
            std::error_code ec;
            std::filesystem::rename(tempName, finalName, ec);
        }
    }

    void Observe(WorldSession* session, WorldPacket const& packet, bool includeCasts = false)
    {
        if (!session || !session->GetPlayer())
            return;
        auto opcode = packet.GetOpcode();
        if (opcode != SMSG_SPELLNONMELEEDAMAGELOG && opcode != SMSG_SPELLHEALLOG && opcode != SMSG_PERIODICAURALOG &&
            opcode != SMSG_ATTACKERSTATEUPDATE &&
            !(includeCasts && (opcode == SMSG_SPELL_START || opcode == SMSG_SPELL_GO)))
            return;
        std::lock_guard lock(_mutex);
        if (!_stream.is_open() || session->GetPlayer()->GetGUID() != _recipient)
            return;
        if (_bytes + packet.size() > 16 * 1024 * 1024)
        {
            _truncated = true;
            return;
        }
        auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - _started).count();
        _stream << elapsed << '\t' << _recipient.GetRawValue() << '\t' << uint32(opcode) << '\t';
        constexpr char hex[] = "0123456789abcdef";
        for (std::size_t index = 0; index < packet.size(); ++index)
        {
            auto byte = packet.contents()[index];
            _stream << hex[byte >> 4] << hex[byte & 15];
        }
        _stream << '\n';
        ++_packets;
        _bytes += packet.size();
    }

private:
    void EndLocked()
    {
        if (!_stream.is_open())
            return;
        _stream.close();
        bool const completeWrite = bool(_stream);
        std::ofstream metadata(_path + ".json");
        metadata << "{\"format\":\"pve-native-packets-v1\",\"recipient_guid\":" << _recipient.GetRawValue()
                 << ",\"packets\":" << _packets << ",\"payload_bytes\":" << _bytes
                 << ",\"truncated\":" << (_truncated ? "true" : "false")
                 << ",\"complete_write\":" << (completeWrite ? "true" : "false")
                 << ",\"limits\":\"One native recipient visibility stream; not all-map capture or performance "
                    "acceptance\"}\n";
    }

    std::mutex _mutex;
    std::ofstream _stream;
    std::string _path;
    ObjectGuid _recipient;
    std::chrono::steady_clock::time_point _started{};
    std::size_t _packets = 0;
    std::size_t _bytes = 0;
    bool _truncated = false;
};

class NativeCombatPacketProbe : public ServerScript
{
public:
    NativeCombatPacketProbe(std::shared_ptr<NativeCombatPacketCapture> capture,
                            std::shared_ptr<NativeCombatPacketCapture> priest)
        : ServerScript("pve_native_combat_packet_probe", {SERVERHOOK_ON_PACKET_SENT}),
          _priest(std::move(priest)),
          _capture(std::move(capture))
    {
    }

    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        _capture->Observe(session, packet);
        _priest->Observe(session, packet, true);
    }

private:
    std::shared_ptr<NativeCombatPacketCapture> _priest;
    std::shared_ptr<NativeCombatPacketCapture> _capture;
};

struct NativeWaterCreation
{
    std::uint64_t Actor = 0;
    std::uint64_t SessionEpoch = 0;
    std::uint64_t ItemGuid = 0;
    std::uint32_t Item = 0;
    std::uint32_t Count = 0;
    std::uint32_t Map = 0;
    std::uint32_t Instance = 0;
};

struct NativeWaterCreations
{
    std::mutex Mutex;
    std::vector<NativeWaterCreation> Items;
    std::set<std::pair<std::uint64_t, std::uint64_t>> NativeTradeCompletions;
    bool Overflow = false;
};

// Observe the original Spell::DoCreateItem hook. No items, costs or spell outcomes are supplied.
class NativeWaterCreationProbe : public PlayerScript
{
public:
    explicit NativeWaterCreationProbe(std::shared_ptr<NativeWaterCreations> state)
        : PlayerScript("pve_native_water_creation_probe", {PLAYERHOOK_ON_CREATE_ITEM}), _state(std::move(state))
    {
    }

    void OnPlayerCreateItem(Player* player, Item* item, uint32 count) override
    {
        if (!player || !item || !count || player->getClass() != CLASS_MAGE || !player->GetSession() ||
            player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless ||
            !item->GetTemplate()->IsConjuredConsumable() || item->GetTemplate()->SubClass != ITEM_SUBCLASS_FOOD)
            return;
        std::lock_guard lock(_state->Mutex);
        if (_state->Items.size() >= 256)
        {
            _state->Overflow = true;
            return;
        }
        _state->Items.push_back({player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch(),
                                 item->GetGUID().GetRawValue(), item->GetEntry(), count, player->GetMapId(),
                                 player->GetInstanceId()});
    }

private:
    std::shared_ptr<NativeWaterCreations> _state;
};

// Observe original native completion packets on both headless sessions; never emulate accepts.
class NativeWaterTradeProbe : public ServerScript
{
public:
    explicit NativeWaterTradeProbe(std::shared_ptr<NativeWaterCreations> state)
        : ServerScript("pve_native_water_trade_probe", {SERVERHOOK_ON_PACKET_SENT}), _state(std::move(state))
    {
    }
    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        if (!session || session->GetSessionOrigin() != SessionOrigin::Headless || !session->GetPlayer() ||
            packet.GetOpcode() != SMSG_TRADE_STATUS || packet.size() < sizeof(std::uint32_t) ||
            packet.read<std::uint32_t>(0) != TRADE_STATUS_TRADE_COMPLETE)
            return;
        std::lock_guard lock(_state->Mutex);
        if (_state->NativeTradeCompletions.size() >= 256)
        {
            _state->Overflow = true;
            return;
        }
        _state->NativeTradeCompletions.emplace(session->GetPlayer()->GetGUID().GetRawValue(),
                                               session->GetSessionEpoch());
    }

private:
    std::shared_ptr<NativeWaterCreations> _state;
};

// Only observe actual outgoing server packets. The human-origin fixture has no socket.
class NativeMixedProposalProbe : public ServerScript
{
public:
    NativeMixedProposalProbe() : ServerScript("pve_mixed_proposal_probe", {SERVERHOOK_ON_PACKET_SENT}) {}

    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        if (packet.GetOpcode() != SMSG_LFG_PROPOSAL_UPDATE || !session || !session->GetPlayer())
            return;
        std::lock_guard lock(_mutex);
        _last.insert_or_assign(session->GetPlayer()->GetGUID(), packet);
    }

    std::optional<WorldPacket> Last(ObjectGuid guid)
    {
        std::lock_guard lock(_mutex);
        auto it = _last.find(guid);
        if (it == _last.end())
            return std::nullopt;
        return it->second;
    }

private:
    std::mutex _mutex;
    std::map<ObjectGuid, WorldPacket> _last;
};

struct NativeCorpseWorldportDelay
{
    std::atomic<std::uint64_t> Actor{0};
    std::atomic<std::uint64_t> Milliseconds{0};
};

// Test-only real scheduling stall after the original portal has selected its native destination.
// Observe the immutable packet; do not change positions, clocks, guards or the worldport handler.
class NativeCorpseWorldportDelayProbe : public ServerScript
{
public:
    explicit NativeCorpseWorldportDelayProbe(std::shared_ptr<NativeCorpseWorldportDelay> delay)
        : ServerScript("pve_native_corpse_worldport_delay_probe", {SERVERHOOK_ON_PACKET_SENT}), _delay(std::move(delay))
    {
    }

    void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
    {
        auto actor = _delay->Actor.load(std::memory_order_acquire);
        auto* player = session ? session->GetPlayer() : nullptr;
        if (!actor || !player || session->GetSessionOrigin() != SessionOrigin::Headless ||
            player->GetGUID().GetRawValue() != actor || packet.GetOpcode() != SMSG_NEW_WORLD ||
            packet.size() < sizeof(uint32) || packet.read<uint32>(0) != 574 || player->IsAlive() ||
            !player->HasPlayerFlag(PLAYER_FLAGS_GHOST) || !player->HasCorpse() ||
            !_delay->Actor.compare_exchange_strong(actor, 0, std::memory_order_acq_rel))
            return;
        auto const started = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(11000));
        _delay->Milliseconds.store(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count(),
            std::memory_order_release);
    }

private:
    std::shared_ptr<NativeCorpseWorldportDelay> _delay;
};

// This suite uses the real World, scripts, original complete databases and real Player login.
// It must run alone in a fresh process. It starts no socket listener or client connection.
class PveNativeWorldGameplayTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        char const* config = std::getenv("PLAYERBOTS_NATIVE_FULL_WORLD_CONFIG");
        if (!config)
            GTEST_SKIP() << "Requires the isolated complete native world integration fixture";
        ASSERT_EQ(std::string_view(config), "/usr/local/etc/worldserver.conf");
        ASSERT_NE(dynamic_cast<World*>(sWorld.get()), nullptr);
        sConfigMgr->Configure(config, {"playerbots-native-world-integration"}, "playerbots.conf");
        ASSERT_TRUE(sConfigMgr->LoadAppConfigs());
        sLog->Initialize(nullptr);
        ASSERT_TRUE(sConfigMgr->LoadModulesConfigs());
        sLog->LoadAdditionalFromConfig();
        ASSERT_FALSE(sConfigMgr->isDryRun());
        std::string actorFixtureSuffix;
        if (auto* suffix = std::getenv("PLAYERBOTS_NATIVE_ACTOR_FIXTURE_SUFFIX"))
        {
            actorFixtureSuffix = suffix;
            ASSERT_FALSE(actorFixtureSuffix.empty());
            ASSERT_LE(actorFixtureSuffix.size(), 24u);
            ASSERT_TRUE(std::all_of(actorFixtureSuffix.begin(), actorFixtureSuffix.end(), [](char value)
                                    { return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9'); }));
            RecordProperty("native_actor_fixture_suffix", actorFixtureSuffix);
        }
        for (auto const& [key, database] : std::initializer_list<std::pair<char const*, char const*>>{
                 {"Login", "auth"}, {"Character", "characters"}, {"World", "world"}, {"Playerbots", "playerbots"}})
        {
            auto expected = std::string(".;/pve-db/mysql.sock;root;;playerbots_native_full_") + database + "_test";
            if (!actorFixtureSuffix.empty() &&
                (std::string_view(database) == "characters" || std::string_view(database) == "playerbots"))
                expected += "_" + actorFixtureSuffix;
            ASSERT_EQ(sConfigMgr->GetOption<std::string>(std::string(key) + "DatabaseInfo", ""), expected);
        }
        ASSERT_FALSE(sConfigMgr->GetOption<bool>("Playerbots.RandomBotAutologin", true));
        ASSERT_EQ(sConfigMgr->GetOption<uint32>("Playerbots.MaxRandomBots", 1), 0u);
        ASSERT_EQ(sConfigMgr->GetOption<uint32>("Playerbots.CommandServerPort", 8888), 0u);
        ASSERT_EQ(sConfigMgr->GetOption<std::string>("Playerbots.BotCheats", "unexpected"), "");
        ASSERT_EQ(sConfigMgr->GetOption<bool>("Playerbots.AutonomousPve.Enabled", true),
                  std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ROUTE_APPROACH") != nullptr ||
                      std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_OPENING") != nullptr);

        GameTime::UpdateGameTimers();
        sScriptMgr->SetScriptLoader(AddScripts);
        sScriptMgr->SetModulesLoader(AddModulesScripts);
        sScriptMgr->Initialize();
        _scripts = true;
        _combatCapture = std::make_shared<NativeCombatPacketCapture>();
        _priestCapture = std::make_shared<NativeCombatPacketCapture>();
        new NativeCombatPacketProbe(_combatCapture, _priestCapture);
        _forgeThrow = new NativeForgeThrowProbe();
        if (std::getenv("PLAYERBOTS_NATIVE_MIXED_HEROIC_PARTY"))
            _mixedProbe = new NativeMixedProposalProbe();
        _corpseWorldportDelay = std::make_shared<NativeCorpseWorldportDelay>();
        new NativeCorpseWorldportDelayProbe(_corpseWorldportDelay);
        _waterCreations = std::make_shared<NativeWaterCreations>();
        new NativeWaterCreationProbe(_waterCreations);
        new NativeWaterTradeProbe(_waterCreations);
        MySQL::Library_Init();
        _mysql = true;
        DatabaseLoader loader("server.worldserver", DatabaseLoader::DATABASE_MASK_ALL, "mod-playerbots");
        loader.AddDatabase(LoginDatabase, "Login")
            .AddDatabase(CharacterDatabase, "Character")
            .AddDatabase(WorldDatabase, "World");
        _databases = true;
        ASSERT_TRUE(loader.Load());
        ASSERT_TRUE(sScriptMgr->OnModuleDatabasesLoading());
        _moduleDatabase = true;
        realm.Id.Realm = 1;
        sWorld->LoadDBVersion();
        sScriptMgr->OnAfterDatabasesLoaded(loader.GetUpdateFlags());
        Acore::Module::SetEnableModulesList("mod-playerbots");
        sSecretMgr->Initialize();
        sWorld->SetInitialWorldSettings();
        _world = true;
        // A cold original item cache is populated asynchronously during native World startup.
        // Fence that fixture prerequisite before measuring character admission, with a real ACK
        // on its single native worker. QueueSize alone can be zero while a batch still executes.
        ASSERT_EQ(sConfigMgr->GetOption<uint8>("PlayerbotsDatabase.WorkerThreads", 1), 1u);
        bool startupAcknowledged = false;
        auto barrier = PlayerbotsDatabase.AsyncQuery("SELECT 1");
        barrier.WithCallback([&](QueryResult result)
                             { startupAcknowledged = result && result->Fetch()[0].Get<uint32>() == 1; });
        auto started = std::chrono::steady_clock::now();
        auto deadline = started + std::chrono::seconds(300);
        while (!barrier.InvokeIfReady() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ASSERT_TRUE(startupAcknowledged);
        RecordProperty("native_startup_module_db_barrier_milliseconds",
                       std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now() - started)
                                          .count()));
        ASSERT_TRUE(sPlayerbotAIConfig.Enabled);
        ASSERT_TRUE(sObjectMgr->GetCreatureTemplate(23953));
        ASSERT_FALSE(World::IsStopped());
    }

    void TearDown() override
    {
        if (_priestCapture)
            _priestCapture->End();
        if (_combatCapture)
            _combatCapture->End();
        if (_group)
            if (auto* group = sGroupMgr->GetGroupByGUID(_group.GetCounter()))
                group->Disband();
        if (_started)
        {
            sScriptMgr->OnShutdown();
            FeatureAccessMgr::Instance().Shutdown();
            CharacterChangeMgr::Instance().Shutdown();
        }
        if (_world)
        {
            sWorld->SaveSessionEnd(true);
            sBattlegroundMgr->DeleteAllBattlegrounds();
            sOutdoorPvPMgr->Die();
            sMapMgr->UnloadAll();
            sScriptMgr->OnAfterUnloadAllMaps();
        }
        if (_moduleDatabase)
            sScriptMgr->OnModuleDatabasesClosing();
        if (_databases)
        {
            CharacterDatabase.Close();
            WorldDatabase.Close();
            LoginDatabase.Close();
        }
        if (_scripts)
            sScriptMgr->Unload();
        if (_mysql)
            MySQL::Library_End();
    }

    void Tick()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        GameTime::UpdateGameTimers();
        uint32 now = getMSTime();
        uint32 diff = getMSTimeDiff(_lastTick, now);
        _lastTick = now;
        sWorld->Update(diff);
    }

    template <class Predicate>
    bool WaitUntil(Predicate ready, std::chrono::seconds timeout)
    {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        do
        {
            if (ready())
                return true;
            Tick();
        } while (std::chrono::steady_clock::now() < deadline && !World::IsStopped());
        return ready();
    }

    void CreateCharacter(uint32 account, std::string const& name, uint8 playerClass)
    {
        ASSERT_EQ(ObjectMgr::CheckPlayerName(name, true, LOCALE_enUS), CHAR_NAME_SUCCESS) << name;
        auto session =
            std::make_unique<WorldSession>(account, "", 0, nullptr, SEC_PLAYER, EXPANSION_WRATH_OF_THE_LICH_KING,
                                           time_t(0), LOCALE_enUS, 0, false, false, 0);
        session->SetSessionOrigin(SessionOrigin::Headless);
        auto cleanup = [](Player* player)
        {
            player->CleanupsBeforeDelete();
            delete player;
        };
        std::unique_ptr<Player, decltype(cleanup)> player(new Player(session.get()), cleanup);
        player->GetMotionMaster()->Initialize();
        CharacterCreateInfo info(name, RACE_HUMAN, playerClass, GENDER_MALE);
        ASSERT_TRUE(player->Create(sObjectMgr->GetGenerator<HighGuid::Player>().Generate(), &info));
        player->setCinematic(2);
        player->SetAtLoginFlag(AT_LOGIN_NONE);
        auto& changes = CharacterChangeMgr::Instance();
        auto operation = changes.Begin(account, 0, name);
        ASSERT_TRUE(operation);
        auto transaction = CharacterDatabase.BeginTransaction();
        player->SaveToDB(transaction, true, false);
        CharacterChangeSnapshot snapshot;
        snapshot.Guid = player->GetGUID().GetCounter();
        snapshot.AccountId = account;
        snapshot.Name = name;
        snapshot.Gender = player->getGender();
        snapshot.Race = player->getRace();
        snapshot.Class = playerClass;
        snapshot.Level = player->GetLevel();
        snapshot.Witness = CharacterChangeWitness::FreshGuid;
        auto committed = changes.CommitDirect(operation, transaction, std::move(snapshot), true);
        bool complete = committed.IsCommitted() && operation->IsComplete();
        _characters.push_back(player->GetGUID());
        ASSERT_TRUE(complete);
        ASSERT_EQ(sCharacterCache->GetCharacterAccountIdByGuid(_characters.back()), account);
    }

    void WriteNativeCapacityInputs(Player& player, PlayerbotAI& ai, uint32 build,
                                   PlayerbotPve::PveReadinessSnapshot const& facts)
    {
        // Read-only configured actor inputs, before controlled combat; never capacity/pull authority.
        std::string const path = "/pve-runtime/native-capacity-inputs.tsv";
        bool const header = !std::filesystem::exists(path);
        std::ofstream output(path, std::ios::app);
        ASSERT_TRUE(output);
        if (header)
            output << "actor\tclass\tbuild\tcontext\tcategory\tindex\tkey\tvalue\n";
        auto write = [&](std::string_view category, std::size_t index, std::string_view key, auto value)
        {
            output << player.GetGUID().GetRawValue() << '\t' << unsigned(player.getClass()) << '\t' << build << '\t'
                   << (player.GetGroup() ? "configured_group" : "configured_solo") << '\t' << category << '\t' << index
                   << '\t' << key << '\t' << value << '\n';
        };
        write("actor", 0, "level", facts.Level);
        write("actor", 0, "race", unsigned(facts.Race));
        write("actor", 0, "active_spec", unsigned(facts.ActiveSpec));
        write("actor", 0, "candidate_role", unsigned(facts.CandidateRole));
        write("actor", 0, "ai_role_mask", facts.AiRoleMask);
        write("actor", 0, "maximum_health", facts.MaximumHealth);
        write("actor", 0, "maximum_mana", facts.MaximumMana);
        write("actor", 0, "armor", facts.Armor);
        write("actor", 0, "defense_skill", facts.DefenseSkill);
        write("actor", 0, "active_talent_points", facts.ActiveTalentPoints);
        write("actor", 0, "free_talent_points", facts.FreeTalentPoints);
        write("combat", 0, "data", unsigned(facts.Combat.Data));
        write("combat", 0, "mana_regen_per_second", facts.Combat.ManaRegenPerSecond);
        write("combat", 0, "mana_regen_interrupted_per_second", facts.Combat.ManaRegenInterruptedPerSecond);
        write("combat", 0, "mana_regen_world_multiplier", facts.Combat.ManaRegenWorldMultiplier);
        write("combat", 0, "recent_mana_use", facts.Combat.RecentManaUse);
        write("combat", 0, "mana_regen_prevented", facts.Combat.ManaRegenPrevented);
        for (std::size_t stat = 0; stat < facts.Combat.Attributes.size(); ++stat)
            write("attribute", stat, "current", facts.Combat.Attributes[stat]);
        write("actor", 0, "combat_strategy_data", unsigned(facts.CombatStrategyData));
        for (std::size_t strategy = 0; strategy < facts.CombatStrategies.size(); ++strategy)
            write("observed_combat_strategy", strategy, "name", facts.CombatStrategies[strategy]);
        write("combat", 0, "cast_time_multiplier", facts.Combat.CastTimeMultiplier);
        write("combat", 0, "spell_hit_chance", facts.Combat.SpellHitChance);
        write("combat", 0, "dodge_chance", facts.Combat.DodgeChance);
        write("combat", 0, "parry_chance", facts.Combat.ParryChance);
        write("combat", 0, "block_chance", facts.Combat.BlockChance);
        write("combat", 0, "shield_block_value", facts.Combat.ShieldBlockValue);
        for (std::size_t index = 0; index < facts.Combat.Weapons.size(); ++index)
        {
            auto const& weapon = facts.Combat.Weapons[index];
            write("weapon", index, "attack_power", weapon.AttackPower);
            write("weapon", index, "minimum_damage", weapon.MinimumDamage);
            write("weapon", index, "maximum_damage", weapon.MaximumDamage);
            write("weapon", index, "effective_interval_ms", weapon.EffectiveIntervalMs);
            write("weapon", index, "base_interval_ms", weapon.BaseIntervalMs);
            write("weapon", index, "speed_multiplier", weapon.SpeedMultiplier);
            write("weapon", index, "critical_chance", weapon.CriticalChance);
            write("weapon", index, "hit_chance", weapon.HitChance);
            write("weapon", index, "expertise_reduction", weapon.ExpertiseReduction);
        }
        for (std::size_t school = 0; school < facts.Combat.SpellDamageBonus.size(); ++school)
        {
            write("school", school, "damage_bonus", facts.Combat.SpellDamageBonus[school]);
            write("school", school, "healing_bonus", facts.Combat.SpellHealingBonus[school]);
            write("school", school, "critical_chance", facts.Combat.SpellCriticalChance[school]);
            write("school", school, "resistance", facts.Combat.Resistances[school]);
        }
        for (std::size_t slot = 0; slot < facts.Equipment.size(); ++slot)
        {
            auto const& item = facts.Equipment[slot];
            write("equipment", slot, "guid", item.Guid);
            write("equipment", slot, "entry", item.Entry);
            write("equipment", slot, "template_known", item.TemplateKnown);
            write("equipment", slot, "durability", item.Durability);
            write("equipment", slot, "maximum_durability", item.MaximumDurability);
            write("equipment", slot, "native_use_known", item.NativeUseError.has_value());
            if (item.NativeUseError)
                write("equipment", slot, "native_use_error", *item.NativeUseError);
            if (auto* native = player.GetItemByPos(INVENTORY_SLOT_BAG_0, static_cast<uint8>(slot)))
            {
                write("equipment", slot, "random_property", native->GetItemRandomPropertyId());
                write("equipment", slot, "suffix_factor", native->GetItemSuffixFactor());
            }
            for (std::size_t enchantment = 0; enchantment < item.Enchantments.size(); ++enchantment)
                write("equipment", slot, "enchantment_" + std::to_string(enchantment), item.Enchantments[enchantment]);
        }
        ASSERT_LE(facts.Talents.size(), 128u);
        for (std::size_t index = 0; index < facts.Talents.size(); ++index)
        {
            auto const& talent = facts.Talents[index];
            write("talent", index, "id", talent.Talent);
            write("talent", index, "spell", talent.Spell);
            write("talent", index, "tab", talent.Tab);
            write("talent", index, "points", unsigned(talent.Points));
        }
        for (std::size_t slot = 0; slot < facts.Glyphs.size(); ++slot)
            write("glyph", slot, "id", facts.Glyphs[slot]);
        ASSERT_LE(player.GetSpellMap().size(), 4096u);
        for (auto const& spell : player.GetSpellMap())
            if (player.HasSpell(spell.first))
                write("known_spell", spell.first, "known", 1);
        for (auto state : {BOT_STATE_NON_COMBAT, BOT_STATE_COMBAT})
        {
            auto strategies = ai.GetStrategies(state);
            ASSERT_LE(strategies.size(), 64u);
            std::sort(strategies.begin(), strategies.end());
            for (std::size_t index = 0; index < strategies.size(); ++index)
            {
                ASSERT_EQ(strategies[index].find_first_of("\t\r\n"), std::string::npos);
                write("strategy", index, std::to_string(unsigned(state)), strategies[index]);
            }
        }
        write("config", 0, "global_cooldown", sPlayerbotAIConfig.GlobalCoolDown);
        write("config", 0, "react_delay", sPlayerbotAIConfig.ReactDelay);
        write("config", 0, "spell_distance", sPlayerbotAIConfig.SpellDistance);
        write("config", 0, "heal_distance", sPlayerbotAIConfig.HealDistance);
        write("config", 0, "save_mana_threshold", sPlayerbotAIConfig.SaveManaThreshold);
        ASSERT_TRUE(output);
    }

    void ConfigureNativeBot(Player* player, uint32 spec, uint8 level = 80, bool incremental = false)
    {
        ASSERT_TRUE(player);
        auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
        ASSERT_TRUE(ai);
        ASSERT_TRUE(level == 68 || level == 80);
        if (incremental)
            ASSERT_EQ(AiFactory::GetPlayerSpecTab(player), spec);
        player->GiveLevel(level);
        player->InitTalentForLevel();
        auto const talentPoints = static_cast<uint32>(level - 9);
        if (incremental)
            ASSERT_LE(player->GetFreeTalentPoints(), talentPoints);
        else
            ASSERT_EQ(player->GetFreeTalentPoints(), talentPoints);
        std::ifstream builds("/pve-class-builds.tsv");
        ASSERT_TRUE(builds);
        bool configured = false;
        for (std::string line; std::getline(builds, line);)
        {
            std::istringstream row(line);
            unsigned cls = 0, build = 0;
            std::string name, link;
            ASSERT_TRUE(row >> cls >> build);
            ASSERT_TRUE(std::getline(row, name, '\t'));
            ASSERT_TRUE(std::getline(row, name, '\t'));
            ASSERT_TRUE(std::getline(row, link));
            if (cls != player->getClass() || build != spec)
                continue;
            ASSERT_FALSE(configured);
            auto order = PlayerbotAIConfig::ParseTempTalentsOrder(cls, link);
            ASSERT_FALSE(order.empty());
            if (player->GetFreeTalentPoints())
                PlayerbotFactory::InitTalentsByParsedSpecLink(player, order, false);
            configured = true;
        }
        ASSERT_TRUE(configured);
        ASSERT_EQ(player->GetFreeTalentPoints(), 0u);
        PlayerbotFactory factory(player, level, ITEM_QUALITY_RARE, 200);
        factory.InitClassSpells();
        bool stable = false;
        for (uint32 attempt = 0; attempt < 16; ++attempt)
        {
            auto count = player->GetSpellMap().size();
            factory.InitAvailableSpells();
            if (player->GetSpellMap().size() == count)
            {
                stable = true;
                break;
            }
        }
        ASSERT_TRUE(stable);
        auto maximumSkill = player->GetMaxSkillValueForLevel();
        std::vector<uint16> skills{SKILL_DEFENSE};
        if (player->getClass() == CLASS_WARRIOR)
        {
            skills.insert(skills.end(), {SKILL_SWORDS, SKILL_MACES});
            player->SetSkill(SKILL_PLATE_MAIL, 0, 1, 1);
            player->SetSkill(SKILL_SHIELD, 0, 1, 1);
        }
        else
        {
            skills.insert(skills.end(), {SKILL_STAVES, SKILL_DAGGERS, SKILL_WANDS});
            skills.push_back(player->getClass() == CLASS_PRIEST ? SKILL_MACES : SKILL_SWORDS);
        }
        for (auto skill : skills)
            player->SetSkill(skill, player->HasSkill(skill) ? player->GetSkillStep(skill) : 1, maximumSkill,
                             maximumSkill);
        player->UpdateDefenseBonusesMod();
        if (level == 80)
        {
            std::ifstream gear("/pve-class-gear.tsv");
            ASSERT_TRUE(gear);
            std::map<uint8, uint32> slots;
            for (unsigned cls = 0, build = 0, slot = 0, item = 0; gear >> cls >> build >> slot >> item;)
                if (cls == player->getClass() && build == spec)
                {
                    ASSERT_LT(slot, EQUIPMENT_SLOT_END);
                    ASSERT_TRUE(slots.emplace(slot, item).second);
                }
            ASSERT_FALSE(slots.empty());
            auto oldHealth = player->GetMaxHealth();
            for (auto const& [slot, entry] : slots)
            {
                SCOPED_TRACE("slot=" + std::to_string(slot) + " entry=" + std::to_string(entry));
                if (player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                    player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
                uint16 destination = 0;
                auto equipResult = player->CanEquipNewItem(slot, destination, entry, false);
                ASSERT_EQ(static_cast<unsigned>(equipResult), static_cast<unsigned>(EQUIP_ERR_OK))
                    << "class=" << unsigned(player->getClass()) << " level=" << unsigned(player->GetLevel())
                    << " casting=" << player->IsNonMeleeSpellCast(false);
                auto* item = player->EquipNewItem(destination, entry, true);
                ASSERT_TRUE(item);
                ASSERT_EQ(player->CanUseItem(item), EQUIP_ERR_OK);
                ASSERT_EQ(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot), item);
                if (slot == EQUIPMENT_SLOT_MAINHAND && player->getClass() == CLASS_WARRIOR)
                {
                    ASSERT_NE(item->GetSkill(), 0u);
                    ASSERT_GE(player->GetSkillValue(item->GetSkill()), maximumSkill);
                }
            }
            ASSERT_TRUE(player->UpdateAllStats());
            EXPECT_GT(player->GetMaxHealth(), oldHealth);
        }
        else
        {
            bool nativeGear = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE_NATIVE_GEAR");
            if (nativeGear)
            {
                // Explicit pre-scene comparison input, using the module's actual level68 gear factory.
                // Keep the starter-inventory mode available as the retained unsuccessful control.
                factory.InitEquipment(false, false);
                ASSERT_TRUE(player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND));
                std::ofstream equipment("/pve-runtime/owned-party-defense-equipment.tsv", std::ios::app);
                ASSERT_TRUE(equipment);
                for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
                    if (auto* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                    {
                        auto const* info = item->GetTemplate();
                        ASSERT_TRUE(info);
                        EXPECT_LE(info->RequiredLevel, level);
                        EXPECT_EQ(player->CanUseItem(item), EQUIP_ERR_OK);
                        equipment << player->GetGUID().GetRawValue() << '\t' << unsigned(player->getClass()) << '\t'
                                  << spec << '\t' << unsigned(slot) << '\t' << item->GetEntry() << '\t'
                                  << info->ItemLevel << '\t' << info->RequiredLevel << '\t'
                                  << item->GetUInt32Value(ITEM_FIELD_DURABILITY) << '\n';
                    }
                if (player->getClass() == CLASS_WARRIOR)
                {
                    auto* shield = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
                    ASSERT_TRUE(shield && shield->GetTemplate());
                    ASSERT_EQ(shield->GetTemplate()->InventoryType, INVTYPE_SHIELD);
                }
            }
            if (!nativeGear && player->getClass() == CLASS_WARRIOR)
            {
                // Explicit noncombat fixture inputs. Native two-handed starter gear cannot
                // coexist with a shield; use the original basic one-hander if necessary.
                auto* main = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
                auto const* mainInfo = main ? main->GetTemplate() : nullptr;
                RecordProperty("native_controller_rdf_original_mainhand", main ? main->GetEntry() : 0);
                bool oneHanded =
                    mainInfo && mainInfo->Class == ITEM_CLASS_WEAPON &&
                    (mainInfo->InventoryType == INVTYPE_WEAPON || mainInfo->InventoryType == INVTYPE_WEAPONMAINHAND) &&
                    player->CanUseItem(main) == EQUIP_ERR_OK;
                if (!oneHanded)
                {
                    if (main)
                        player->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND, true);
                    uint16 destination = 0;
                    ASSERT_EQ(player->CanEquipNewItem(EQUIPMENT_SLOT_MAINHAND, destination, 25, false), EQUIP_ERR_OK);
                    auto* sword = player->EquipNewItem(destination, 25, true);
                    ASSERT_TRUE(sword);
                    ASSERT_EQ(player->CanUseItem(sword), EQUIP_ERR_OK);
                    _basicMainHandSupplied = true;
                }
                if (!player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND))
                {
                    uint16 destination = 0;
                    ASSERT_EQ(player->CanEquipNewItem(EQUIPMENT_SLOT_OFFHAND, destination, 2362, false), EQUIP_ERR_OK);
                    auto* shield = player->EquipNewItem(destination, 2362, true);
                    ASSERT_TRUE(shield && shield->GetTemplate());
                    ASSERT_EQ(shield->GetTemplate()->InventoryType, INVTYPE_SHIELD);
                    ASSERT_EQ(player->CanUseItem(shield), EQUIP_ERR_OK);
                    _basicShieldSupplied = true;
                }
            }
            if (player->getClass() == CLASS_WARRIOR)
            {
                RecordProperty("native_controller_rdf_basic_mainhand_supplied", _basicMainHandSupplied ? 1 : 0);
                RecordProperty("native_controller_rdf_basic_shield_supplied", _basicShieldSupplied ? 1 : 0);
            }
            ASSERT_TRUE(player->UpdateAllStats());
            RecordProperty("native_controller_rdf_actor_level", 68);
            RecordProperty("native_controller_rdf_actor_talent_points", talentPoints);
            RecordProperty(
                "native_controller_rdf_actor_equipment",
                nativeGear
                    ? "explicit pre-scene native level68 factory equipment"
                    : "native starter inventory; original basic warrior sword25/shield2362 supplied when needed");
        }
        // Explicit initial private-scene resources, never a refill during a fight.
        player->SetFullHealth();
        player->SetPower(player->getPowerType(), player->GetMaxPower(player->getPowerType()));
        // The incremental fixture input keeps its already active same-spec strategies.
        // A full reset temporarily removes the role and correctly revokes current run ownership.
        if (!incremental)
            ai->ResetStrategies();
        EXPECT_EQ(AiFactory::GetPlayerSpecTab(player), spec);
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT), player->getClass() == CLASS_WARRIOR);
        bool const groupedHealer = player->getClass() == CLASS_PRIEST && player->GetGroup();
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT), groupedHealer);
        if (player->getClass() == CLASS_PRIEST && !player->GetGroup())
        {
            // The original random-bot defaults intentionally switch a solo healer to holy DPS.
            EXPECT_TRUE(ai->HasStrategy("holy dps", BOT_STATE_COMBAT));
            EXPECT_FALSE(ai->HasStrategy("disc", BOT_STATE_COMBAT));
        }
        if (player->getClass() == CLASS_MAGE)
            EXPECT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
        if (!player->GetGroup() && !ai->HasGameClientMaster())
            EXPECT_FALSE(ai->HasStrategy("avoid aoe", BOT_STATE_COMBAT));
        PlayerbotPve::PveReadinessTicket ticket{
            PlayerbotPve::CapturePveActor(player, ai), {574, 1, {}, {}}, 1, 1, PlayerbotPve::MonotonicNow()};
        auto facts = PlayerbotPve::CapturePveReadiness(*player, ai, ticket);
        EXPECT_EQ(facts.Combat.Data, PlayerbotPve::Readiness::Ready);
        EXPECT_EQ(facts.ActiveTalentPoints, talentPoints);
        EXPECT_EQ(facts.CandidateRole, player->getClass() == CLASS_WARRIOR  ? PlayerbotPve::Role::Tank
                                       : player->getClass() == CLASS_PRIEST ? PlayerbotPve::Role::Healer
                                                                            : PlayerbotPve::Role::Damage);
        if (player->getClass() == CLASS_PRIEST && !player->GetGroup())
        {
            EXPECT_EQ(facts.AiRoleMask & STRATEGY_TYPE_HEAL, 0u);
            EXPECT_NE(facts.AiRoleMask & STRATEGY_TYPE_DPS, 0u);
            EXPECT_EQ(NativeLfgRoleProbe(ai).GetRoles(), lfg::PLAYER_ROLE_HEALER);
        }
        std::string prefix = "native_" + std::to_string(player->getClass()) + "_" + std::to_string(spec) + "_";
        unsigned weaponPartReferences = 0;
        unsigned nonphysicalParts = 0;
        for (std::uint8_t weapon = 0; weapon < MAX_ATTACK; ++weapon)
        {
            SCOPED_TRACE(static_cast<unsigned>(weapon));
            auto attack = static_cast<WeaponAttackType>(weapon);
            auto const& parts = facts.Combat.Weapons[weapon].NativeDamageParts;
            ASSERT_TRUE(parts);
            auto timer = player->getAttackTimer(attack);
            for (std::uint8_t index = 0; index < MAX_ITEM_PROTO_DAMAGES; ++index)
            {
                auto const& part = (*parts)[index];
                ASSERT_TRUE(part.IsConsistent());
                EXPECT_EQ(part.SchoolMask, player->GetMeleeDamageSchoolMask(attack, index));
                if (part.MaximumRoll && !(part.SchoolMask & SPELL_SCHOOL_MASK_NORMAL))
                    ++nonphysicalParts;
                for (unsigned sample = 0; sample < 16; ++sample)
                {
                    auto native =
                        player->CalculateDamage(attack, false, (part.SchoolMask & SPELL_SCHOOL_MASK_NORMAL) != 0,
                                                static_cast<std::uint8_t>(1u << index));
                    EXPECT_GE(native, part.MinimumRoll);
                    EXPECT_LE(native, part.MaximumRoll);
                    ++weaponPartReferences;
                }
            }
            EXPECT_EQ(player->getAttackTimer(attack), timer);
        }
        RecordProperty(prefix + "weapon_part_roll_references", weaponPartReferences);
        RecordProperty(prefix + "nonphysical_weapon_parts", nonphysicalParts);
        RecordProperty(prefix + "maximum_health", std::to_string(facts.MaximumHealth));
        RecordProperty(prefix + "maximum_mana", std::to_string(facts.MaximumMana));
        RecordProperty(prefix + "armor", std::to_string(facts.Armor));
        if (level == 80)
            ASSERT_NO_FATAL_FAILURE(WriteNativeCapacityInputs(*player, *ai, spec, facts));
    }

    // Exercise the real discovery store, selector and assessment. The private world
    // provides six native builds and a requested mode, never the party or matching result.
    void DiscoverNativeEntry(PlayerbotPve::PveRandomCategory category,
                             std::vector<PlayerbotPve::PveFormationCandidate>& candidates,
                             PlayerbotPve::PveFormationRequest& formation)
    {
        using namespace PlayerbotPve;
        auto& bots = sRandomPlayerbotMgr;
        std::vector<PveActorIdentity> actors;
        for (auto const& [guid, player] : bots.GetAllBots())
        {
            ASSERT_TRUE(IsPvePoolSessionAvailable(player) && bots.IsRandomBot(player));
            ASSERT_TRUE(!player->GetGroup() && !player->GetGroupInvite());
            ASSERT_FALSE(PlayerbotAdmin::IsBlocked(guid) || PlayerbotAdmin::IsHeld(guid) ||
                         PlayerbotAdmin::IsSaving(guid) || SharedPveActorClaims()->Contains(guid.GetRawValue()));
            ASSERT_EQ(sLFGMgr->GetState(guid), lfg::LFG_STATE_NONE);
            ASSERT_TRUE(CanPreservePveSavesOnFormation(guid.GetRawValue()));
            auto actor = CapturePveActor(player, sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(actor.IsValid() && !actor.Human && actor.Guid == guid.GetRawValue());
            actors.push_back(actor);
        }
        ASSERT_EQ(actors.size(), 6u);
        ASSERT_EQ(actors.size(), _characters.size());
        // Keep discovery order independent of the order of the role requirements.
        std::reverse(actors.begin(), actors.end());
        PveReadinessQuery query{category.CategoryId, 1, {}, {}};
        query.Spells.assign(PveRandomActionRoots.begin(), PveRandomActionRoots.end());
        auto batch = DiscoverPveFormationCandidates(PveReadinessStore::Instance(), query, actors, MonotonicNow());
        ASSERT_TRUE(batch.Valid);
        ASSERT_EQ(batch.Requested, actors.size());
        ASSERT_EQ(batch.Candidates.size(), actors.size())
            << "pending=" << batch.Pending << ";unavailable=" << batch.Unavailable;
        auto windows = CapturePveRandomLevelWindows(category);
        ASSERT_TRUE(windows);
        bool const requiresUk = std::any_of(category.Slots.begin(), category.Slots.end(),
                                            [](auto const& s) { return s.MapId == 574 && s.ProfileVersion == 1; });
        for (auto& candidate : batch.Candidates)
        {
            auto const& snapshot = candidate.Actor;
            auto const& actor = snapshot.Ticket.Actor;
            auto* p = bots.GetPlayerBot(ObjectGuid(actor.Guid));
            ASSERT_TRUE(IsPvePoolSessionAvailable(p));
            ASSERT_EQ(CapturePveActor(p, sPlayerbotsMgr.GetLifecycleAI(p)), actor);
            ASSERT_EQ(p->GetLevel(), snapshot.Level);
            ASSERT_EQ(candidate.Capacity, Readiness::Unknown);
            if (requiresUk)
            {
                ASSERT_NE(EvaluatePveRandomUkLoadout(snapshot), Readiness::NotReady) << actor.Guid;
                if (snapshot.CandidateRole == Role::Damage)
                    if (auto floor = MeasurePveUkCastFloor(snapshot))
                        ASSERT_TRUE(floor->Fits(1));
            }
            candidate.Applicant = PveRandomApplicant{actor, p->GetAverageItemLevelForDF(), uint8(p->GetTeamId()),
                                                       uint8(p->GetDungeonDifficulty()), p->GetSession()->Expansion()};
        }
        // Existing solo lock maps were just refreshed for all six. Conservative:
        // no simulated removal of locks for leader-only gates or completed instances.
        PveRandomAccessProbe access = [&](PveRandomDungeonSlot const& slot, PveFormationCandidate const& candidate)
        {
            auto const& actor = candidate.Actor.Ticket.Actor;
            auto* p = bots.GetPlayerBot(ObjectGuid(actor.Guid));
            auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
            if (!IsPvePoolSessionAvailable(p) || !native || uint32(native->map) != slot.MapId ||
                native->difficulty != slot.Difficulty || CapturePveActor(p, sPlayerbotsMgr.GetLifecycleAI(p)) != actor)
                return Readiness::Unknown;
            auto const* rbacData = p->GetSession()->GetRBACData();
            if (!rbacData)
                return Readiness::Unknown;
            return rbacData->HasPermission(rbac::RBAC_PERM_JOIN_DUNGEON_FINDER) &&
                           !sLFGMgr->GetLockedDungeons(p->GetGUID()).contains(native->Entry())
                       ? Readiness::Ready
                       : Readiness::NotReady;
        };
        // Input one: enable the declared destination profiles for this fixture only.
        for (auto& slot : category.Slots)
        {
            auto const* profile = FindPveContentProfile(slot.MapId);
            ASSERT_TRUE(profile && !profile->Raid && profile->Version && profile->Version == slot.ProfileVersion);
            ASSERT_TRUE(profile->DifficultyMask & (1u << slot.Difficulty));
            if (profile->Status == PveContentStatus::Declared)
                slot.Content = Readiness::Ready;
            ASSERT_EQ(slot.Content, Readiness::Ready);
        }
        auto request = BuildPveRandomFormationRequest(category);
        ASSERT_TRUE(request && request->Random && request->Random->Cohort.empty());
        // The first five cannot form. Put the sole tank last without replacing
        // any native identity, lock, role, equipment or readiness observation.
        std::stable_partition(batch.Candidates.begin(), batch.Candidates.end(),
                              [](auto const& c) { return c.Actor.CandidateRole != Role::Tank; });
        auto const now = MonotonicNow();
        auto const crossFaction = sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP);
        auto select = [&](std::span<PveFormationCandidate const> pool)
        { return SelectPveRandomLevelCohort(*request, pool, *windows, now, crossFaction, access); };
        ASSERT_EQ(batch.Candidates.back().Actor.CandidateRole, Role::Tank);
        ASSERT_TRUE(select(std::span(batch.Candidates).first(5)).empty());
        candidates = select(batch.Candidates);
        ASSERT_EQ(candidates.size(), 5u);
        auto count = [&](Role role)
        {
            return std::count_if(candidates.begin(), candidates.end(),
                                 [role](auto const& c) { return c.Actor.CandidateRole == role; });
        };
        ASSERT_EQ(count(Role::Tank), 1);
        ASSERT_EQ(count(Role::Healer), 1);
        ASSERT_EQ(count(Role::Damage), 3);
        std::set<std::uint64_t> selectedIds;
        for (auto const& picked : candidates)
        {
            ASSERT_TRUE(selectedIds.insert(picked.Actor.Ticket.Actor.Guid).second);
            ASSERT_NE(std::find(actors.begin(), actors.end(), picked.Actor.Ticket.Actor), actors.end());
        }
        for (auto const& candidate : batch.Candidates)
            if (!selectedIds.contains(candidate.Actor.Ticket.Actor.Guid))
            {
                ASSERT_FALSE(_entryReserve.Guid);
                ASSERT_EQ(candidate.Actor.CandidateRole, Role::Damage);
                _entryReserve = candidate.Actor.Ticket.Actor;
            }
        ASSERT_TRUE(_entryReserve.IsValid());
        // Prove the extra applicant is a genuine choice. This counterfactual
        // uses the same snapshots and never replaces the actual selection.
        auto alternative = batch.Candidates;
        auto out = std::find_if(alternative.begin(), alternative.end(), [&](auto const& candidate)
                                {
                                    return candidate.Actor.CandidateRole == Role::Damage &&
                                           selectedIds.contains(candidate.Actor.Ticket.Actor.Guid);
                                });
        ASSERT_NE(out, alternative.end());
        alternative.erase(out);
        auto substitute = select(alternative);
        ASSERT_EQ(substitute.size(), 5u);
        ASSERT_TRUE(std::any_of(substitute.begin(), substitute.end(),
                                [&](auto const& c) { return c.Actor.Ticket.Actor == _entryReserve; }));
        RecordProperty("native_five_entry_prefix_blocked", 1);
        RecordProperty("native_five_entry_reserve_eligible", 1);
        RecordProperty("native_five_entry_reserve", std::to_string(_entryReserve.Guid));
        std::ostringstream ids;
        for (auto id : selectedIds)
            ids << id << ' ';
        RecordProperty("native_five_entry_selected_guids", ids.str());
        // Even a full accessible roster cannot form without a slot assessment.
        auto unassessed = candidates;
        auto blocked = AssessPveRandomFormation(category, unassessed, *windows, access, now);
        ASSERT_TRUE(blocked);
        ASSERT_FALSE(PlanPveFormation(*blocked, unassessed, now).Proposal);
        // Input two: fill only unknown performance and mechanics for this protocol
        // probe. Preserve every negative measurement and every failed native check.
        auto fixture = [](PveRandomDungeonSlot const& slot, std::span<PveFormationCandidate const> selected)
        {
            auto work = MeasurePveNativeRandomParty(slot, selected);
            if (!work)
                return PveRandomSlotAssessment{};
            if (slot.MapId == 574)
            {
                EXPECT_TRUE(work->UkOpening);
                EXPECT_GT(work->PackMinimumHealth, 0u);
                EXPECT_GE(work->PackMaximumHealth, work->PackMinimumHealth);
                RecordProperty("native_five_entry_uk_min_hp", std::to_string(work->PackMinimumHealth));
                RecordProperty("native_five_entry_uk_max_hp", std::to_string(work->PackMaximumHealth));
                RecordProperty("native_five_entry_uk_slap_margin", std::to_string(work->RawSlapMargin));
                if (auto window = work->UkManaWindow; window && window->FirstCycle)
                {
                    RecordProperty("native_five_entry_uk_first_ms", int(window->FirstCycle->CompletionMs));
                    RecordProperty("native_five_entry_uk_funded", int(window->FirstCycle->Funded()));
                }
            }
            auto assessment = work->Assessment;
            for (auto& state : assessment.Capacity)
                if (state == Readiness::Unknown)
                    state = Readiness::Ready;
            if (assessment.Mechanics == Readiness::Unknown)
                assessment.Mechanics = Readiness::Ready;
            return assessment;
        };
        auto assessed = AssessPveRandomFormation(category, candidates, *windows, access, MonotonicNow(), fixture);
        ASSERT_TRUE(assessed && assessed->Random);
        ASSERT_EQ(assessed->Random->Cohort.size(), candidates.size());
        formation = std::move(*assessed);
        RecordProperty("native_five_entry_discovered", int(batch.Candidates.size()));
        RecordProperty("native_five_entry_selected", int(candidates.size()));
        RecordProperty("native_five_entry_unassessed_blocked", 1);
        RecordProperty("native_five_entry_supplied_profile_capacity", 1);
    }

    void CheckNativeEntryActivity(PlayerbotPve::PveRunRecord const& run, std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        auto const started = MonotonicNow();
        ASSERT_EQ(run.GroupGuid, _group.GetRawValue());
        ASSERT_EQ(_characters.size(), 5u);
        std::vector<BotActivityEntry> samples;
        bool current = true;
        // PlayerbotAI::UpdateAI and the world hook sample independently every two
        // seconds. Require both samples after arrival, while the actual owner is live.
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!(current = updateOwner()))
                    return true;
                samples = BotActivityStore::Instance().Snapshot();
                if (samples.size() != _characters.size() + 1)
                    return false;
                for (auto const& entry : samples)
                    if (!entry.Local || !entry.World || entry.Local->SampledAt <= started ||
                        entry.World->SampledAt <= started)
                        return false;
                return true;
            },
            std::chrono::seconds(6))) << DescribeNativeParty();
        ASSERT_TRUE(current) << DescribeNativeParty();
        auto const now = MonotonicNow();
        for (auto guid : _characters)
        {
            auto* p = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(p && p->IsInWorld() && !p->IsBeingTeleported() && p->GetGroup());
            ASSERT_EQ(p->GetGroup()->GetGUID(), _group);
            auto const identity = CaptureIdentity(p, sPlayerbotsMgr.GetLifecycleAI(p));
            ASSERT_TRUE(identity.IsValid());
            auto sample = std::find_if(samples.begin(), samples.end(),
                                       [&](auto const& entry) { return entry.Identity == identity; });
            ASSERT_NE(sample, samples.end());
            auto const& local = *sample->Local;
            auto const& world = *sample->World;
            ASSERT_TRUE(local.Identity == identity && world.Identity == identity);
            ASSERT_TRUE(IsFresh(local.SampledAt, now, ActivityMaximumAge));
            ASSERT_TRUE(IsFresh(world.SampledAt, now, ActivityMaximumAge));
            ASSERT_GT(local.Sequence, 0u);
            ASSERT_EQ(local.Location.Kind, Place::Dungeon);
            ASSERT_EQ(local.Location.MapId, run.Map);
            ASSERT_EQ(local.Location.InstanceId, run.Instance);
            ASSERT_EQ(local.Location.Difficulty, run.Difficulty);
            ASSERT_EQ(local.Location.MapId, p->GetMapId());
            ASSERT_EQ(local.Location.InstanceId, p->GetInstanceId());
            ASSERT_EQ(local.Location.Difficulty, p->GetMap()->GetDifficulty());
            ASSERT_EQ(world.Kind, BotKind::Random);
            ASSERT_EQ(world.GroupGuid, run.GroupGuid);
            ASSERT_EQ(world.GroupBots, 5u);
            ASSERT_FALSE(world.GroupHumans || world.GroupUnknown || world.Queued || world.RaidGroup);
        }
        // The unused applicant stays online through the real proposal, teleport
        // and periodic manager report. It must not be reserved, grouped or queued.
        auto spare = ObjectGuid(_entryReserve.Guid);
        auto* player = sRandomPlayerbotMgr.GetPlayerBot(spare);
        ASSERT_TRUE(IsPvePoolSessionAvailable(player) && sRandomPlayerbotMgr.IsRandomBot(player));
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
        ASSERT_EQ(CapturePveActor(player, ai), _entryReserve);
        ASSERT_FALSE(player->GetGroup() || player->GetGroupInvite() || SharedPveActorClaims()->Contains(_entryReserve.Guid));
        ASSERT_EQ(sLFGMgr->GetState(spare), lfg::LFG_STATE_NONE);
        auto identity = CaptureIdentity(player, ai);
        auto spareSample = std::find_if(samples.begin(), samples.end(),
                                        [&](auto const& e) { return e.Identity == identity; });
        ASSERT_NE(spareSample, samples.end());
        ASSERT_TRUE(spareSample->World->Identity == identity && spareSample->Local->Identity == identity);
        ASSERT_TRUE(IsFresh(spareSample->World->SampledAt, now, ActivityMaximumAge));
        ASSERT_TRUE(IsFresh(spareSample->Local->SampledAt, now, ActivityMaximumAge));
        ASSERT_EQ(spareSample->World->Kind, BotKind::Random);
        ASSERT_FALSE(spareSample->World->GroupGuid || spareSample->World->Queued || spareSample->World->RaidGroup);
        auto const& outside = spareSample->Local->Location;
        ASSERT_EQ(outside.Kind, Place::World);
        ASSERT_EQ(outside.MapId, player->GetMapId());
        ASSERT_EQ(outside.InstanceId, 0u);
        RecordProperty("native_five_entry_reserve_map", int(outside.MapId));
        RecordProperty("native_five_entry_reserve_free", 1);
        auto const summary = SummarizeActivity(samples, now);
        ASSERT_EQ(summary.Fresh, 6u);
        ASSERT_EQ(summary.World, 1u);
        ASSERT_EQ(summary.Dungeon, 5u);
        ASSERT_EQ(summary.DungeonGroups, 1u);
        ASSERT_EQ(summary.BotOnlyGroups, 1u);
        ASSERT_FALSE(summary.MixedGroups || summary.UnknownGroups || summary.RosterUnknown);
        ASSERT_EQ(summary.Locations.size(), 2u);
        ASSERT_EQ(summary.Locations.at(outside), 1u);
        auto dungeon = std::find_if(summary.Locations.begin(), summary.Locations.end(),
                                    [](auto const& pair) { return pair.first.Kind == Place::Dungeon; });
        ASSERT_NE(dungeon, summary.Locations.end());
        ASSERT_EQ(dungeon->second, 5u);
        auto const& location = dungeon->first;
        auto const details = DescribeBotLocations(samples, now);
        auto const assignments =
            DescribeActivityAssignments(samples, now, [](auto group, auto const& actor, auto at)
                                        { return PveRunOwnershipStore::Instance().Read(group, actor, at); });
        ASSERT_TRUE(details.contains(location) && assignments.contains(location));
        auto const& detail = details.at(location);
        auto const& roles = assignments.at(location);
        ASSERT_EQ(detail.BotOnly, 5u);
        ASSERT_EQ(detail.LfgTanks, 1u);
        ASSERT_EQ(detail.LfgHealers, 1u);
        ASSERT_EQ(detail.LfgDamage, 3u);
        ASSERT_FALSE(detail.Mixed || detail.Unclassified);
        ASSERT_EQ(roles.Tanks, 1u);
        ASSERT_EQ(roles.Healers, 1u);
        ASSERT_EQ(roles.Damage, 3u);
        ASSERT_FALSE(roles.Other || roles.Unknown);
        RecordProperty("native_five_entry_activity_group", std::to_string(run.GroupGuid));
        RecordProperty("native_five_entry_activity_wait_ms", std::to_string(now - started));
        RecordProperty("native_five_entry_activity_zone", std::to_string(location.ZoneId));
        RecordProperty("native_five_entry_activity_area", std::to_string(location.AreaId));
        // Use the ordinary statistics path with a local timer. Never enable the
        // autologin service in this isolated six-character world.
        std::time_t last = 0;
        ASSERT_FALSE(ShouldPrintBotStats(true, 60, 1000, last));
        ASSERT_EQ(last, 1000);
        ASSERT_FALSE(ShouldPrintBotStats(true, 60, 1060, last));
        ASSERT_TRUE(ShouldPrintBotStats(true, 60, 1061, last));
        LOG_INFO("playerbots", "Native RDF activity begin group={}", run.GroupGuid);
        sRandomPlayerbotMgr.PrintStats();
        LOG_INFO("playerbots", "Native RDF activity end group={}", run.GroupGuid);
    }

    void CheckNativeControllerGroup()
    {
        using namespace PlayerbotPve;
        auto const* entryMode = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ENTRY");
        bool const heroicEntry = entryMode && std::string_view(entryMode) == "heroic";
        bool const ownedRdfCycle = entryMode || std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_CYCLE");
        auto const categoryId = heroicEntry ? lfg::RANDOM_DUNGEON_HEROIC_WOTLK : lfg::RANDOM_DUNGEON_NORMAL_WOTLK;
        std::set<std::uint32_t> commonDungeons;
        bool const partyWipe = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_WIPE");
        bool const routeApproach = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ROUTE_APPROACH");
        bool const ownedOpening = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_OPENING");
        ASSERT_FALSE(routeApproach && (partyWipe || !ownedRdfCycle));
        ASSERT_FALSE(partyWipe && !ownedRdfCycle);
        auto boot = GeneratePveId();
        auto* connection = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_DATABASE");
        ASSERT_TRUE(connection);
        ASSERT_TRUE(
            std::string_view(connection).starts_with(".;/pve-db/mysql.sock;root;;playerbots_native_controller_"));
        NativeControllerPool pool;
        pool.SetConnectionInfo(connection, 2, 1);
        ASSERT_EQ(pool.Open(), 0u);
        ASSERT_TRUE(pool.PrepareStatements());
        PveRunRepository repository(pool);
        std::optional<std::uint64_t> recoveredGroup;
        bool const initialRecovery = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_INITIAL_RECOVERY");
        if (initialRecovery || std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RECOVERY"))
        {
            auto* expected = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RECOVERY_GROUP_GUID");
            std::uint64_t raw = 0;
            if (!initialRecovery)
            {
                ASSERT_TRUE(expected);
                std::string_view value(expected);
                auto parsed = std::from_chars(value.data(), value.data() + value.size(), raw);
                ASSERT_EQ(parsed.ec, std::errc{});
                ASSERT_EQ(parsed.ptr, value.data() + value.size());
                ASSERT_TRUE(ObjectGuid(raw).IsGroup());
            }
            for (auto guid : _characters)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
                ASSERT_TRUE(ai && !player->GetGroup());
                ai->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);
                player->GetMotionMaster()->Clear();
                player->GetMotionMaster()->MoveIdle();
                player->StopMoving();
            }
            // Fixture-only: these five fresh actors were selected before the old-boot scan.
            // Hold their ordinary automatic relocation/grouping during that wait, through the
            // existing claim guard. This grants no DB ownership or native acting permission.
            struct FreshActorHold
            {
                std::shared_ptr<PveActorClaims> Claims;
                PveControlFence Fence;
                ~FreshActorHold() { Claims->Release(Fence); }
            } freshHold{SharedPveActorClaims(), {42, GeneratePveId(), boot, 1, 1}};
            std::vector<std::uint64_t> freshActors;
            for (auto actor : _characters)
                freshActors.push_back(actor.GetRawValue());
            ASSERT_TRUE(freshHold.Claims->Acquire(freshHold.Fence, freshActors));
            PveAuthoritySource recoveryPolicy;
            std::uint64_t observedGroup = 0;
            std::size_t offlineMembers = 0;
            std::vector<ObjectGuid> oldActors;
            if (initialRecovery)
            {
                auto* old = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_INITIAL_OLD_ACTORS");
                ASSERT_TRUE(old);
                std::string_view list(old);
                while (!list.empty())
                {
                    auto end = list.find(',');
                    auto part = list.substr(0, end);
                    std::uint64_t guid = 0;
                    auto parsed = std::from_chars(part.data(), part.data() + part.size(), guid);
                    ASSERT_EQ(parsed.ec, std::errc{});
                    ASSERT_EQ(parsed.ptr, part.data() + part.size());
                    ASSERT_NE(guid, 0u);
                    ObjectGuid actor(guid);
                    ASSERT_TRUE(actor.IsPlayer());
                    ASSERT_EQ(std::find(oldActors.begin(), oldActors.end(), actor), oldActors.end());
                    ASSERT_EQ(std::find(_characters.begin(), _characters.end(), actor), _characters.end());
                    ASSERT_FALSE(ObjectAccessor::FindConnectedPlayer(actor));
                    oldActors.push_back(actor);
                    ASSERT_LE(oldActors.size(), 5u);
                    if (end == std::string_view::npos)
                        break;
                    list.remove_prefix(end + 1);
                }
                ASSERT_EQ(oldActors.size(), 5u);
                offlineMembers = oldActors.size();
            }
            unsigned nativeProbes = 0;
            PveRunRecovery recovery(
                repository, 42, boot,
                [&](PveStoredRun const& stored)
                {
                    ++nativeProbes;
                    auto proof = CapturePveNativeRecoveryProof(stored, recoveryPolicy.Capture());
                    if (proof.State == PveRecoveryNativeState::Cleared)
                    {
                        observedGroup = stored.Run.GroupGuid;
                        offlineMembers = 0;
                        for (auto const& member : stored.Members)
                        {
                            auto* old = ObjectAccessor::FindConnectedPlayer(ObjectGuid(member.Member.Guid));
                            EXPECT_FALSE(old);  // Prior process actors stay offline; they are not adopted.
                            offlineMembers += !old;
                        }
                    }
                    return proof;
                },
                GeneratePveId);
            bool cleared = WaitUntil(
                [&]
                {
                    recovery.Update(MonotonicNow());
                    auto statistics = recovery.Statistics();
                    return statistics.StartupScanComplete && !statistics.Unresolved && statistics.Released == 1;
                },
                std::chrono::seconds(100));
            auto statistics = recovery.Statistics();
            std::ostringstream recoveryTrace;
            recoveryTrace << "examined=" << statistics.Examined << ";released=" << statistics.Released
                          << ";observedReleased=" << statistics.ObservedReleased
                          << ";unresolved=" << statistics.Unresolved << ";oldGroup=" << observedGroup
                          << ";expectedGroup=" << raw << ";offlineMembers=" << offlineMembers
                          << ";nativeProbes=" << nativeProbes;
            RecordProperty("native_controller_recovery_trace", recoveryTrace.str());
            ASSERT_TRUE(cleared) << recoveryTrace.str();
            ASSERT_EQ(observedGroup, raw);
            ASSERT_EQ(offlineMembers, 5u);
            ASSERT_EQ(repository.Pending(), 0u);
            if (initialRecovery)
            {
                EXPECT_EQ(nativeProbes, 0u);
                for (auto actor : oldActors)
                    EXPECT_FALSE(ObjectAccessor::FindConnectedPlayer(actor));
                RecordProperty("native_controller_initial_recovery", 1);
            }
            else
            {
                recoveredGroup = raw;
                RecordProperty("native_controller_recovered_old_binding", 1);
            }
        }
        PveAuthoritySource policy;
        PveRunProposal proposal;
        proposal.Reservation.Run.Control = {42, GeneratePveId(), boot, 1, 1};
        proposal.Reservation.Run.Profile = heroicEntry ? "random-heroic-wotlk"
                                          : ownedRdfCycle ? "rdf-random-normal"
                                                          : "utgarde-keep-normal";
        proposal.Reservation.Run.Difficulty = heroicEntry ? DUNGEON_DIFFICULTY_HEROIC : DUNGEON_DIFFICULTY_NORMAL;
        proposal.Reservation.Run.ProfileVersion = 1;
        proposal.Reservation.Run.Map = ownedRdfCycle ? 0 : 574;
        proposal.Reservation.Event.Operation = GeneratePveId();
        proposal.Reservation.Event.Step = "reserve";
        proposal.ProfileId = ownedRdfCycle ? categoryId : 574;
        if (!entryMode)
            proposal.LeaderGuid = _characters.front().GetRawValue();
        proposal.CreateOperation = GeneratePveId();
        proposal.Policy = policy.Capture();
        // Content and combat capacity are explicit protocol/recovery fixture inputs.
        // Production composition is selected from current native builds by the real formation planner.
        std::vector<PveFormationCandidate> formationCandidates;
        std::vector<std::uint64_t> guids;
        std::vector<std::uint64_t> initialControl;
        std::vector<PveAuthorityWitness> initialAuthority;
        auto now = MonotonicNow();
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
            auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
            ASSERT_TRUE(ai && !player->GetGroup() && player->IsAlive() && !player->IsInCombat())
                << "fresh actor=" << _characters[index].GetRawValue() << ";ai=" << bool(ai)
                << ";group=" << (player && player->GetGroup() ? player->GetGroup()->GetGUID().GetRawValue() : 0)
                << ";alive=" << (player && player->IsAlive()) << ";combat=" << (player && player->IsInCombat())
                << ";map=" << (player ? player->GetMapId() : 0);
            // The requested mode is independent of which actor the planner will select to lead.
            if (entryMode)
                player->SetDungeonDifficulty(static_cast<Difficulty>(proposal.Reservation.Run.Difficulty));
            if (ownedRdfCycle)
                ai->SetNextCheckDelay(1000);  // Fixture scheduling; no captured control/strategy mutation.
            else
                ai->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);  // Controlled fixture parking before reservation.
            player->GetMotionMaster()->Clear();
            player->GetMotionMaster()->MoveIdle();
            player->StopMoving();
            SupportExecutionPolicy::Refresh(*ai);
            auto actor = CapturePveActor(player, ai);
            auto& store = PveReadinessStore::Instance();
            PveReadinessQuery query{proposal.ProfileId, 1, {}, {}};
            if (ownedRdfCycle)
                query.Spells.assign(PveRandomActionRoots.begin(), PveRandomActionRoots.end());
            ASSERT_NE(entryMode ? store.RequestDiscovery(actor, query, now) : store.Request(actor, query, now), 0u);
            auto ticket = store.Begin(actor, now);
            ASSERT_TRUE(ticket);
            auto facts = CapturePveReadiness(*player, ai, *ticket);
            ASSERT_EQ(facts.ActiveTalentPoints, ownedRdfCycle && !entryMode ? 59u : 71u);
            ASSERT_TRUE(store.Publish(facts, now));
            if (!entryMode)
            {
                auto role = index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage;
                ASSERT_EQ(facts.CandidateRole, role);
                auto slot = static_cast<std::uint16_t>(index + 1);
                proposal.Roles.push_back({slot, role, {}, 0});
                formationCandidates.push_back({facts, Readiness::Ready});
            }
            guids.push_back(actor.Guid);
            initialControl.push_back(facts.AiControlEpoch);
            initialAuthority.push_back(facts.Authority);
        }
        PveFormationRequest formation;
        if (ownedRdfCycle)
        {
            auto category = CapturePveRandomCategory(categoryId);
            ASSERT_TRUE(category);
            if (!entryMode)
            {
                // Observe the actual L68 solo actors before any fixture slot override.
                // No second sampling request, no transfer of the supplied capacity.
                auto uk = std::find_if(category->Slots.begin(), category->Slots.end(),
                                       [](auto const& slot) { return slot.MapId == 574 && slot.Difficulty == 0; });
                ASSERT_NE(uk, category->Slots.end());
                auto measured = MeasurePveRandomParty(*uk, formationCandidates, MonotonicNow());
                ASSERT_TRUE(measured && measured->UkOpening);
                auto const& opening = *measured->UkOpening;
                EXPECT_EQ(opening.TankKnowledge, Readiness::Unknown);
                EXPECT_EQ(opening.NormalResources, Readiness::Unknown);
                EXPECT_EQ(measured->Assessment.Mechanics, Readiness::Unknown);
                for (std::size_t i = 0; i < formationCandidates.size(); ++i)
                {
                    EXPECT_EQ(measured->Members[i].Actor, formationCandidates[i].Actor.Ticket.Actor);
                    EXPECT_NE(measured->Assessment.Capacity[i], Readiness::Ready);
                }
                auto const& window = measured->UkManaWindow;
                if (window && window->FirstCycle)
                {
                    EXPECT_TRUE(opening.HealCost && opening.FirstHealMs);
                    EXPECT_EQ(opening.CasterMana, window->FirstCycle->Funded() ? Readiness::Ready : Readiness::NotReady);
                }
                else
                    EXPECT_EQ(opening.CasterMana, Readiness::Unknown);
                RecordProperty("native_rdf_l68_uk_caster_mana", int(opening.CasterMana));
                RecordProperty("native_rdf_l68_uk_first_heal_ms", int(opening.FirstHealMs.value_or(0)));
                RecordProperty("native_rdf_l68_uk_heal_cost", std::to_string(opening.HealCost.value_or(0)));
                RecordProperty("native_rdf_l68_uk_first_cycle_ms",
                               int(window && window->FirstCycle ? window->FirstCycle->CompletionMs : 0));
                proposal.Random = PveRdfPlan{*category, {}};
                std::set<std::uint32_t> maps;
                for (auto& slot : proposal.Random->Category.Slots)
                {
                    slot.Content = Readiness::Ready;  // Fixture content decision; no production profile is enabled.
                    if (maps.insert(slot.MapId).second)
                    {
                        proposal.Random->Coverage.push_back(
                            {slot.MapId, slot.ProfileVersion, slot.Difficulty, Readiness::Ready});
                        auto binding = CapturePveNativeBindings(slot.MapId, slot.Difficulty, proposal.LeaderGuid, guids);
                        ASSERT_TRUE(binding);
                        proposal.FormationBindings.push_back(*binding);
                    }
                }
            }
            for (auto guid : _characters)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                ASSERT_EQ(player->GetLevel(), entryMode ? 80u : 68u);
                sLFGMgr->InitializeLockedDungeons(player);
                auto const& locks = sLFGMgr->GetLockedDungeons(guid);
                std::vector<std::uint32_t> eligible;
                for (auto const& slot : category->Slots)
                {
                    auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
                    ASSERT_TRUE(native);
                    if (!locks.contains(native->Entry()))
                        eligible.push_back(entryMode ? slot.DungeonId : native->map);
                }
                if (!entryMode)
                    ASSERT_EQ(eligible, (std::vector<std::uint32_t>{574}));
                ASSERT_FALSE(eligible.empty());
                if (guid == _characters.front())
                    commonDungeons.insert(eligible.begin(), eligible.end());
                else
                    std::erase_if(commonDungeons, [&](auto id)
                    { return std::find(eligible.begin(), eligible.end(), id) == eligible.end(); });
                ASSERT_FALSE(commonDungeons.empty());
            }
            if (entryMode)
            {
                ASSERT_NO_FATAL_FAILURE(DiscoverNativeEntry(*category, formationCandidates, formation));
                // Keep fixture indexing (warrior, priest, three mages) and all
                // parallel diagnostics aligned with the actual selected subset.
                auto reserve = std::find(guids.begin(), guids.end(), _entryReserve.Guid);
                ASSERT_NE(reserve, guids.end());
                auto index = std::distance(guids.begin(), reserve);
                ASSERT_EQ(_characters[index].GetRawValue(), _entryReserve.Guid);
                guids.erase(reserve);
                _characters.erase(_characters.begin() + index);
                initialControl.erase(initialControl.begin() + index);
                initialAuthority.erase(initialAuthority.begin() + index);
                ASSERT_EQ(_characters.size(), 5u);
                for (auto const& candidate : formationCandidates)
                    ASSERT_NE(std::find(guids.begin(), guids.end(), candidate.Actor.Ticket.Actor.Guid), guids.end());
            }
        }
        else
        {
            auto bindings = CapturePveNativeBindings(574, DUNGEON_DIFFICULTY_NORMAL, proposal.LeaderGuid, guids);
            ASSERT_TRUE(bindings);
            proposal.FormationBindings.push_back(*bindings);
        }
        if (proposal.Random)
        {
            // Bind the supplied fixture capacity/content assessment to these exact native facts.
            // This does not measure capacity or enable a production profile.
            for (auto const& candidate : formationCandidates)
            {
                auto const& actor = candidate.Actor;
                proposal.Random->Cohort.push_back({actor.Ticket, actor.CandidateRole, actor.AiControlEpoch,
                                                   actor.AiSpatialEpoch, actor.ActiveSpec, actor.Authority,
                                                   actor.ControlAuthority});
            }
            RecordProperty("native_controller_fixture_cohort_sources",
                           static_cast<int>(proposal.Random->Cohort.size()));
        }
        if (!entryMode)
        {
            formation.ProfileId = proposal.ProfileId;
            formation.ProfileVersion = proposal.Reservation.Run.ProfileVersion;
            formation.Profile = proposal.Reservation.Run.Profile;
            formation.Map = proposal.Reservation.Run.Map;
            formation.Difficulty = proposal.Reservation.Run.Difficulty;
            formation.Content = Readiness::Ready;  // Fixture decision; production profiles remain Declared.
            formation.Roles = proposal.Roles;
            formation.Random = proposal.Random;
        }
        auto planNow = MonotonicNow();
        auto selected = PlanPveFormation(formation, formationCandidates, planNow);
        RecordProperty("native_controller_fixture_formation_age_ms", std::to_string(planNow - now));
        ASSERT_TRUE(selected.Proposal) << "state=" << int(selected.Composition.State)
                                       << ";reason=" << int(selected.Composition.Reason)
                                       << ";cohort=" << (formation.Random ? formation.Random->Cohort.size() : 0)
                                       << ";snapshot_age_ms=" << (planNow - now);
        if (entryMode)
        {
            auto& planned = *selected.Proposal;
            ASSERT_TRUE(planned.Random && planned.LeaderGuid);
            ASSERT_EQ(planned.ProfileId, categoryId);
            ASSERT_EQ(planned.Reservation.Run.Difficulty, proposal.Reservation.Run.Difficulty);
            ASSERT_EQ(EvaluatePveRandomCohortSource(*planned.Random, planned.Actors, planned.Reservation.Participants,
                                                    planned.Reservation.Run.ProfileVersion, planNow),
                      Readiness::Ready);
            proposal.LeaderGuid = planned.LeaderGuid;
            proposal.Reservation.Run.Profile = planned.Reservation.Run.Profile;
            proposal.Reservation.Run.ProfileVersion = planned.Reservation.Run.ProfileVersion;
            proposal.Roles = std::move(planned.Roles);
            proposal.Random = std::move(planned.Random);
            for (auto const& map : proposal.Random->Coverage)
            {
                auto binding = CapturePveNativeBindings(map.MapId, map.Difficulty, proposal.LeaderGuid, guids);
                ASSERT_TRUE(binding);
                proposal.FormationBindings.push_back(*binding);
            }
            RecordProperty("native_controller_fixture_cohort_sources", int(proposal.Random->Cohort.size()));
        }
        else
            ASSERT_EQ(selected.Proposal->LeaderGuid, proposal.LeaderGuid);
        proposal.Reservation.Participants = std::move(selected.Proposal->Reservation.Participants);
        proposal.Actors = std::move(selected.Proposal->Actors);
        proposal.Composition = std::move(selected.Composition);
        RecordProperty("native_controller_formation_planner", 1);
        auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
        ASSERT_TRUE(fingerprint);
        proposal.Reservation.Event.Detail = *fingerprint;
        proposal.GroupOperations = PlanPveGroupAssembly(proposal);
        for (auto& operation : proposal.GroupOperations)
            operation.Id = GeneratePveId();
        PveNativeRunBridge::FormationPolicy contentInput;
        if (ownedRdfCycle)
            contentInput = [](PveRunProposal const& current)
            {
                if (!ValidPveFormationBaseline(current) || !current.Random)
                    return false;
                auto category = CapturePveRandomCategory(current.Random->Category.CategoryId);
                if (!category)
                    return false;
                for (auto& slot : category->Slots)
                    slot.Content = Readiness::Ready;  // Explicit fixture-only content decision.
                return *category == current.Random->Category &&
                       std::all_of(current.FormationBindings.begin(), current.FormationBindings.end(),
                                   MatchesPveNativeBindings);
            };
        PveNativeRunBridge native({}, std::move(contentInput));
        // Use the production claim scope: native AI waiting guards must see this exact owner.
        // The global proposal scheduler stays disabled; all five actors belong to this isolated fixture.
        auto claims = SharedPveActorClaims();
        PveRunController controller(repository, native, 42, boot, {1, 1, 100}, claims, GeneratePveId);
        auto run = proposal.Reservation.Run.Control.Run;
        bool const lostReservationAck = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_LOST_RESERVATION_ACK");
        if (lostReservationAck)
            pool.LostCommitNext->store(true);
        ASSERT_TRUE(controller.Submit(proposal, _characters.size(), MonotonicNow()));
        bool assembled = false;
        bool cancelled = false;
        std::optional<PveAdmissionPhase> lastPhase;
        auto const admissionStarted = MonotonicNow();
        auto phaseStarted = admissionStarted;
        PlayerbotPve::Milliseconds longestTick = 0;
        bool const cancelBeforeCreate = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CANCEL_BEFORE_CREATE");
        std::optional<std::chrono::steady_clock::time_point> settledAt;
        auto currentRole = [](PlayerbotAI* ai)
        {
            return ai ? SelectPveCombatRole(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT),
                                            ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT),
                                            ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT))
                      : Role::Unknown;
        };
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        do
        {
            auto const tickStarted = MonotonicNow();
            if (!controller.Update(tickStarted))
                break;
            Tick();
            longestTick = std::max(longestTick, MonotonicNow() - tickStarted);
            if (auto* leader = ObjectAccessor::FindConnectedPlayer(_characters.front()))
                if (auto* group = leader->GetGroup())
                    _group = group->GetGUID();
            auto progress = controller.Inspect(run);
            if (!progress)
                break;
            if (progress->Phase == PveAdmissionPhase::Quarantined)
            {
                cancelled = lostReservationAck && !progress->Run.Revision && !progress->ConfirmedOperations &&
                            !progress->NativeMayExist && !progress->NativeGroup;
                break;
            }
            if (cancelBeforeCreate && !lostReservationAck && progress->Phase == PveAdmissionPhase::Reserved)
            {
                cancelled = true;
                break;  // The following controller update would persist its create intent.
            }
            if (lastPhase != progress->Phase)
            {
                lastPhase = progress->Phase;
                phaseStarted = MonotonicNow();
            }
            bool configured = _group && (ownedRdfCycle ? progress->Phase == PveAdmissionPhase::RdfStaged
                                                       : progress->Phase == PveAdmissionPhase::Assembled ||
                                                             progress->Phase == PveAdmissionPhase::ReadyForTravel);
            for (std::size_t index = 0; configured && index < _characters.size(); ++index)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
                configured = player && player->GetGroup() && player->GetGroup()->GetGUID() == _group &&
                             currentRole(ai) == (index == 0   ? Role::Tank
                                                 : index == 1 ? Role::Healer
                                                              : Role::Damage);
            }
            if (!configured)
                settledAt.reset();
            else if (!settledAt)
                settledAt = std::chrono::steady_clock::now();
            else
                assembled = std::chrono::steady_clock::now() - *settledAt >=
                            std::chrono::milliseconds(PveReadinessStore::SampleInterval);
        } while (!assembled && std::chrono::steady_clock::now() < deadline);
        auto progress = controller.Inspect(run);
        std::ostringstream trace;
        trace << "phase=" << (progress ? static_cast<int>(progress->Phase) : -1)
              << ";revision=" << (progress ? progress->Run.Revision : 0)
              << ";confirmed=" << (progress ? progress->ConfirmedOperations : 0)
              << ";lastActivePhase=" << (lastPhase ? static_cast<int>(*lastPhase) : -1)
              << ";phaseMs=" << MonotonicNow() - phaseStarted << ";admissionMs=" << MonotonicNow() - admissionStarted
              << ";longestTickMs=" << longestTick;
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
            auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
            trace << ";actor=" << _characters[index].GetRawValue() << ",control=" << initialControl[index] << "->"
                  << (ai ? ai->GetSupportState().ControlEpoch() : 0)
                  << ",source=" << (initialAuthority[index] && initialAuthority[index]->load())
                  << ",group=" << (player && player->GetGroup() ? player->GetGroup()->GetGUID().GetRawValue() : 0)
                  << ",role=" << static_cast<int>(currentRole(ai));
        }
        RecordProperty("native_controller_group_trace", trace.str());
        if (ownedRdfCycle)
        {
            ASSERT_TRUE(assembled && progress) << trace.str();
            ASSERT_EQ(progress->Phase, PveAdmissionPhase::RdfStaged);
            if (entryMode)
            {
                ASSERT_FALSE(commonDungeons.empty());
                ASSERT_EQ(progress->Run.Difficulty, proposal.Reservation.Run.Difficulty);
                for (auto guid : _characters)
                {
                    auto* member = ObjectAccessor::FindConnectedPlayer(guid);
                    ASSERT_TRUE(member && member->IsAlive() && member->IsInWorld() && !member->IsBeingTeleported());
                    ASSERT_EQ(member->GetLevel(), 80u);
                    ASSERT_TRUE(member->GetGroup() && member->GetGroup()->isLFGGroup());
                    ASSERT_EQ(member->GetGroup()->GetGUID(), _group);
                    ASSERT_EQ(member->GetMapId(), progress->Run.Map);
                    ASSERT_EQ(member->GetInstanceId(), progress->Run.Instance);
                    ASSERT_EQ(member->GetMap()->GetDifficulty(), progress->Run.Difficulty);
                    ASSERT_EQ(sLFGMgr->GetState(guid), lfg::LFG_STATE_DUNGEON);
                }
                auto dungeon = sLFGMgr->GetDungeon(_group);
                ASSERT_TRUE(commonDungeons.contains(dungeon));
                auto const* destination = sLFGMgr->GetLFGDungeon(dungeon);
                ASSERT_TRUE(destination);
                ASSERT_EQ(destination->map, progress->Run.Map);
                ASSERT_EQ(destination->difficulty, progress->Run.Difficulty);
                RecordProperty("native_five_entry_category", int(categoryId));
                RecordProperty("native_five_entry_candidates", int(commonDungeons.size()));
                RecordProperty("native_five_entry_dungeon", int(dungeon));
                RecordProperty("native_five_entry_map", int(progress->Run.Map));
                RecordProperty("native_five_entry_difficulty", int(progress->Run.Difficulty));
                RecordProperty("native_five_entry_bots", int(_characters.size()));
            }
            else
                ASSERT_EQ(progress->Run.Map, 574u);
            ASSERT_NE(progress->Run.Instance, 0u);
            ASSERT_EQ(progress->Run.Revision, 45u);
            auto originalInstance = progress->Run.Instance;
            auto updateOwner = [&]
            {
                if (!controller.Update(MonotonicNow()))
                    return false;
                auto current = controller.Inspect(run);
                return current && current->Phase == PveAdmissionPhase::RdfStaged;
            };
            if (entryMode)
                ASSERT_NO_FATAL_FAILURE(CheckNativeEntryActivity(progress->Run, updateOwner));
            if (ownedOpening)
            {
                ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedOpening(updateOwner));
                if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_COMBAT"))
                {
                    ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedForgeCombat(updateOwner, originalInstance));
                    if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_PRINCE"))
                    {
                        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ALL_FORGES"));
                        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_MASTER"));
                        ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPrince(updateOwner, originalInstance));
                    }
                }
                else if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_FRONTIER"))
                    ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedForgeFrontier(updateOwner));
            }
            else if (routeApproach)
            {
                ASSERT_NO_FATAL_FAILURE(CheckNativeRouteApproach(updateOwner));
                ASSERT_NO_FATAL_FAILURE(CheckNativeWaterPreparation(updateOwner));
                if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE"))
                    ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyCombat(updateOwner));
            }
            else if (partyWipe)
                ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyWipe(updateOwner));
            else if (!entryMode)
                ASSERT_NO_FATAL_FAILURE(CheckNativeCorpsePortal(true, true, true, updateOwner));
            if (routeApproach)
                ASSERT_NO_FATAL_FAILURE(CheckNativeLfgRewardNotifications(updateOwner));
            bool observeCompletion = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETION_OBSERVATION");
            if (observeCompletion)
                ASSERT_NO_FATAL_FAILURE(CheckNativeRdfCompletionObservation(controller, run));
            if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_NATIVE_RETURN"))
                ASSERT_NO_FATAL_FAILURE(CheckNativeRdfReturn(controller, run));
            if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETE_CLEANUP"))
                ASSERT_NO_FATAL_FAILURE(CheckNativeRdfCleanup(controller, repository, native, run, boot, claims));
            else
            {
                auto current = controller.Inspect(run);
                ASSERT_TRUE(current && current->Phase == (observeCompletion ? PveAdmissionPhase::RdfReturning
                                                                            : PveAdmissionPhase::RdfStaged))
                    << DescribeNativeParty();
                EXPECT_EQ(current->Run.Instance, originalInstance);
                for (auto guid : _characters)
                    EXPECT_TRUE(controller.Holds(guid.GetRawValue()));
            }
            RecordProperty("native_controller_rdf_corpse_cycle", entryMode || partyWipe || routeApproach || ownedOpening ? 0 : 1);
            RecordProperty("native_controller_rdf_owned_opening", ownedOpening ? 1 : 0);
            RecordProperty("native_controller_rdf_route_approach", routeApproach ? 1 : 0);
            RecordProperty("native_controller_rdf_party_wipe", partyWipe ? 1 : 0);
            RecordProperty("native_controller_rdf_original_instance", originalInstance);
        }
        controller.Stop();
        auto drain = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (repository.Pending() && std::chrono::steady_clock::now() < drain)
        {
            controller.Update(MonotonicNow());
            Tick();
        }
        ASSERT_EQ(repository.Pending(), 0u);
        ASSERT_EQ(cancelled, cancelBeforeCreate) << trace.str();
        ASSERT_EQ(assembled, !cancelBeforeCreate) << trace.str();
        if (cancelBeforeCreate)
        {
            ASSERT_TRUE(progress);
            EXPECT_EQ(progress->Run.Revision, lostReservationAck ? 0u : 1u);
            EXPECT_EQ(progress->ConfirmedOperations, 0u);
            EXPECT_FALSE(pool.LostCommitNext->load());
            EXPECT_FALSE(progress->NativeMayExist);
            EXPECT_EQ(progress->NativeGroup, 0u);
            EXPECT_FALSE(_group);
            for (auto guid : _characters)
                EXPECT_FALSE(ObjectAccessor::FindConnectedPlayer(guid)->GetGroup());
        }
        if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CURRENT_CLEANUP"))
        {
            ASSERT_EQ(controller.Runs(), 1u);
            auto owner = controller.CaptureCleanup(run);
            ASSERT_TRUE(owner && owner->IsCurrent());
            EXPECT_EQ(owner->ReservationAcknowledged, !lostReservationAck);
            if (lostReservationAck)
            {
                EXPECT_EQ(controller.Inspect(run)->Run.Revision, 0u);
                for (auto const& member : owner->Participants)
                    EXPECT_EQ(member.Generation, 1u);
            }
            PveStoredRun facts;
            facts.Run.Control = owner->Control;
            facts.Run.GroupGuid = owner->NativeGroup;
            for (auto const& participant : owner->Participants)
            {
                PveStoredMember member;
                member.Member = participant;
                facts.Members.push_back(member);
            }
            PveAuthoritySource recoveryPolicy;
            if (cancelBeforeCreate)
            {
                EXPECT_EQ(owner->Native, PveCleanupNativeDisposition::NeverDispatched);
                EXPECT_EQ(CapturePveNativeRecoveryProof(facts, recoveryPolicy.Capture()).State,
                          PveRecoveryNativeState::Unknown);  // Unknown GUID is not native absence evidence.
            }
            else
            {
                EXPECT_EQ(owner->Native, PveCleanupNativeDisposition::KnownGroup);
                EXPECT_EQ(CapturePveNativeRecoveryProof(facts, recoveryPolicy.Capture()).State,
                          PveRecoveryNativeState::Present);
                auto* group = sGroupMgr->GetGroupByGUID(_group.GetCounter());
                ASSERT_TRUE(group);
                group->Disband();  // Controlled disappearance; the recovery code never disbands a group.
                _group.Clear();
            }
            unsigned nativeProbes = 0;
            PveCurrentRunRecovery recovery(
                repository, 42, boot,
                [&](PveStoredRun const& stored)
                {
                    ++nativeProbes;
                    return CapturePveNativeRecoveryProof(stored, recoveryPolicy.Capture());
                },
                GeneratePveId,
                PveCurrentRecoveryHooks{[&] { return controller.QuarantinedCleanupRuns(); }, [&](PveId const& id)
                                        { return controller.CaptureCleanup(id); }, [&](PveControlFence const& fence)
                                        { return controller.AcknowledgeReleased(fence, true, true); }});
            ASSERT_TRUE(WaitUntil(
                [&]
                {
                    controller.Update(MonotonicNow());
                    recovery.Update(MonotonicNow());
                    return recovery.Statistics().ClaimsReleased == 1;
                },
                std::chrono::seconds(10)));
            auto statistics = recovery.Statistics();
            EXPECT_EQ(statistics.Released, 1u);
            EXPECT_EQ(statistics.ObservedReleased, 0u);
            EXPECT_EQ(statistics.UnknownCommits, 0u);
            EXPECT_EQ(nativeProbes, cancelBeforeCreate ? 0u : 1u);
            EXPECT_EQ(controller.Runs(), 0u);
            EXPECT_FALSE(owner->IsCurrent());
            for (auto guid : _characters)
            {
                EXPECT_FALSE(controller.Holds(guid.GetRawValue()));
                EXPECT_TRUE(claims->BeginAutomatic(guid.GetRawValue()));
            }
            ASSERT_EQ(repository.Pending(), 0u);
            RecordProperty("native_controller_current_cleanup", 1);
        }
        else
        {
            // Fixture-only claim cleanup. Durable history remains for the old-boot recovery case.
            claims->Release(proposal.Reservation.Run.Control);
        }
        if (lostReservationAck)
        {
            if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_PRESERVE_INITIAL"))
                RecordProperty("native_controller_preserved_initial_reservation", 1);
            else
                RecordProperty("native_controller_unknown_reservation_cleanup", 1);
        }
        if (cancelBeforeCreate)
            RecordProperty("native_controller_cancelled_before_create", 1);
        else
            RecordProperty("native_controller_group_assembled", 1);
        if (recoveredGroup)
        {
            ASSERT_EQ(_group.GetRawValue(), *recoveredGroup) << trace.str();
            RecordProperty("native_controller_reused_group_guid", 1);
        }
    }

    static uint32 NativeUkEncounterState(InstanceScript& script, uint32 encounter)
    {
        return encounter == DATA_KELESETH ? uint32(script.GetBossState(DATA_KELESETH)) : script.GetData(encounter);
    }

    std::string DescribeNativeParty()
    {
        std::ostringstream result;
        for (auto guid : _characters)
        {
            result << " [" << guid.GetCounter();
            if (auto* player = ObjectAccessor::FindConnectedPlayer(guid))
            {
                auto* map = player->FindMap();
                result << ":" << player->GetName() << ";world=" << player->IsInWorld() << ";map=" << player->GetMapId()
                       << ";instance=" << player->GetInstanceId() << ";teleport=" << player->IsBeingTeleported()
                       << ";alive=" << player->IsAlive() << ";ghost=" << player->HasPlayerFlag(PLAYER_FLAGS_GHOST)
                       << ";combat=" << player->IsInCombat() << ";phase=" << player->GetPhaseMask()
                       << ";offer=" << player->isResurrectRequested()
                       << ";prevent=" << player->HasPreventResurectionAura() << ";health=" << player->GetHealth() << '/'
                       << player->GetMaxHealth() << ";mana=" << player->GetPower(POWER_MANA) << '/'
                       << player->GetMaxPower(POWER_MANA);
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                {
                    auto origin = PlayerbotPve::ReadPveDeathOrigin(*ai);
                    result << ";ai=" << int(ai->GetState()) << ";engineDeath=" << ai->GetDeathSequence()
                           << ";nativeDeath=" << (origin ? origin->NativeDeathEpoch : 0)
                           << ";supportPaused=" << ai->GetSupportState().IsPaused()
                           << ";actionDelay=" << ai->IsActionDurationActive()
                           << ";activity=" << ai->IsActivityAllowedCached();
                }
                else
                    result << ";ai=missing";
            }
            else
                result << ";player=missing";
            result << ']';
        }
        return result.str();
    }

    // Same explicit human queue input as PveNativeLfgDatabaseTest, now after native
    // level-80 login, training and CanEquipNewItem/EquipNewItem. No external socket,
    // lock overrides, supplied RBAC grants, queue result, matching or entry claim.
    void CheckMixedHeroicDemand()
    {
        using namespace PlayerbotPve;
        constexpr uint32 category = lfg::RANDOM_DUNGEON_HEROIC_WOTLK;
        auto* healer = ObjectAccessor::FindConnectedPlayer(_characters[1]);
        auto* applicant = ObjectAccessor::FindConnectedPlayer(_characters[4]);
        ASSERT_TRUE(healer && applicant && healer != applicant);
        ASSERT_EQ(healer->getClass(), CLASS_PRIEST);
        ASSERT_EQ(applicant->getClass(), CLASS_MAGE);
        ASSERT_TRUE(sPlayerbotAIConfig.RandomBotJoinLfg);
        ASSERT_TRUE(PlayerbotWorldThreadProcessor::instance().IsEnabled());
        auto* ai = sPlayerbotsMgr.GetPlayerbotAI(applicant);
        ASSERT_TRUE(ai);
        ASSERT_EQ(NativeLfgRoleProbe(ai).GetRoles(), lfg::PLAYER_ROLE_DAMAGE);

        auto slots = CapturePveRandomCategory(category);
        ASSERT_TRUE(slots);
        auto uk = std::find_if(slots->Slots.begin(), slots->Slots.end(),
                               [](auto const& slot)
                               { return slot.MapId == 574 && slot.Difficulty == DUNGEON_DIFFICULTY_HEROIC; });
        ASSERT_NE(uk, slots->Slots.end());
        auto const* native = sLFGMgr->GetLFGDungeon(uk->DungeonId);
        ASSERT_TRUE(native);
        auto windows = CapturePveRandomLevelWindows(*slots);
        ASSERT_TRUE(windows);
        auto access = std::find_if(windows->begin(), windows->end(),
                                   [&](auto const& window) { return window.DungeonId == uk->DungeonId; });
        ASSERT_NE(access, windows->end());
        ASSERT_TRUE(access->Enabled);
        ASSERT_GT(access->MinimumItemLevel, 0u);
        for (auto* p : {healer, applicant})
        {
            ASSERT_EQ(p->GetLevel(), 80u);
            ASSERT_TRUE(p->GetSession() && p->GetSocial() && p->IsInWorld() && !p->GetGroup());
            ASSERT_EQ(p->GetSession()->GetSessionOrigin(), SessionOrigin::Headless);
            ASSERT_EQ(sLFGMgr->GetState(p->GetGUID()), lfg::LFG_STATE_NONE);
            ASSERT_GE(p->GetAverageItemLevelForDF(), access->MinimumItemLevel);
            sLFGMgr->InitializeLockedDungeons(p);
            ASSERT_FALSE(sLFGMgr->GetLockedDungeons(p->GetGUID()).contains(native->Entry()));
        }
        RecordProperty("native_mixed_heroic_required_ilvl", int(access->MinimumItemLevel));
        RecordProperty("native_mixed_heroic_healer_ilvl", int(healer->GetAverageItemLevelForDF()));
        RecordProperty("native_mixed_heroic_bot_ilvl", int(applicant->GetAverageItemLevelForDF()));

        // Isolated fixture, no world ticks during this temporary input. A login
        // origin alone does not populate RandomPlayerbotMgr's real-client list.
        auto& demand = sRandomPlayerbotMgr.LfgDungeons[applicant->GetTeamId()];
        ASSERT_TRUE(demand.empty());
        struct Restore
        {
            Player* Healer;
            Player* Applicant;
            std::vector<uint32>& Demand;
            ~Restore()
            {
                for (auto* p : {Applicant, Healer})
                    if (sLFGMgr->GetState(p->GetGUID()) == lfg::LFG_STATE_QUEUED)
                        sLFGMgr->LeaveLfg(p->GetGUID());
                PlayerbotPve::ClearPveRandomDemand();
                Demand.clear();
                Healer->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            }
        } restore{healer, applicant, demand};

        ASSERT_FALSE(CanFillPveRandomDemand(*applicant, category, lfg::PLAYER_ROLE_DAMAGE));
        healer->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
        packet.Roles = lfg::PLAYER_ROLE_HEALER;
        packet.Slots.push_back(category);
        healer->GetSession()->HandleLfgJoinOpcode(packet);
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_QUEUED);
        ASSERT_EQ(sLFGMgr->GetRoles(healer->GetGUID()), lfg::PLAYER_ROLE_HEALER);
        auto const selected = sLFGMgr->GetSelectedDungeons(healer->GetGUID());
        ASSERT_EQ(selected, lfg::LfgDungeonSet({category}));
        demand.assign(selected.begin(), selected.end());
        ObservePveRandomDemand(*healer, category);
        ASSERT_FALSE(CanFillPveRandomDemand(*applicant, category, lfg::PLAYER_ROLE_HEALER));
        ASSERT_TRUE(CanFillPveRandomDemand(*applicant, category, lfg::PLAYER_ROLE_DAMAGE));
        ASSERT_TRUE(LfgJoinAction(ai).Execute(Event{}));
        PlayerbotWorldThreadProcessor::instance().Update(50);
        ASSERT_EQ(sLFGMgr->GetState(applicant->GetGUID()), lfg::LFG_STATE_QUEUED);
        ASSERT_EQ(sLFGMgr->GetRoles(applicant->GetGUID()), lfg::PLAYER_ROLE_DAMAGE);
        ASSERT_EQ(sLFGMgr->GetSelectedDungeons(applicant->GetGUID()), selected);
        ASSERT_FALSE(sLFGMgr->GetLockedDungeons(applicant->GetGUID()).contains(native->Entry()));
        ASSERT_FALSE(sLFGMgr->GetLockedDungeons(healer->GetGUID()).contains(native->Entry()));
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_QUEUED);
        ASSERT_FALSE(applicant->GetGroup() || healer->GetGroup());
        sLFGMgr->LeaveLfg(applicant->GetGUID());
        ASSERT_EQ(sLFGMgr->GetState(applicant->GetGUID()), lfg::LFG_STATE_NONE);
        ASSERT_TRUE(CanFillPveRandomDemand(*applicant, category, lfg::PLAYER_ROLE_DAMAGE));
        sLFGMgr->LeaveLfg(healer->GetGUID());
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_NONE);
        EXPECT_FALSE(CanFillPveRandomDemand(*applicant, category, lfg::PLAYER_ROLE_DAMAGE));
        RecordProperty("native_mixed_heroic_queued", int(category));
        RecordProperty("native_mixed_heroic_common_map", int(native->map));
    }

    void LogoutNativeParty()
    {
        // Logout remains the real asynchronous persistence fence, before map/DB teardown.
        auto online = _characters;
        if (_entryReserve.Guid)
            online.emplace_back(_entryReserve.Guid);
        for (auto guid : online)
            PlayerbotAdmin::RequestLogout(guid);
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                return std::all_of(online.begin(), online.end(),
                                   [](auto guid) { return !PlayerbotHolder::GetOwnedSession(guid); });
            },
            std::chrono::seconds(60)));
    }

    // Standalone fresh world. One supplied human-origin input, four automatic solo applicants.
    // No world tick while the priest carries that temporary origin. No destination is supplied.
    void CheckMixedHeroicParty()
    {
        using namespace PlayerbotPve;
        constexpr uint32 category = lfg::RANDOM_DUNGEON_HEROIC_WOTLK;
        constexpr std::array<uint8, 5> roles{lfg::PLAYER_ROLE_TANK, lfg::PLAYER_ROLE_HEALER, lfg::PLAYER_ROLE_DAMAGE,
                                             lfg::PLAYER_ROLE_DAMAGE, lfg::PLAYER_ROLE_DAMAGE};
        ASSERT_TRUE(_mixedProbe && sPlayerbotAIConfig.RandomBotJoinLfg);
        ASSERT_TRUE(PlayerbotWorldThreadProcessor::instance().IsEnabled());
        ASSERT_EQ(_characters.size(), roles.size());
        std::array<Player*, 5> players{};
        std::set<ObjectGuid> distinct;
        for (size_t i = 0; i < players.size(); ++i)
        {
            auto* p = players[i] = ObjectAccessor::FindConnectedPlayer(_characters[i]);
            ASSERT_TRUE(p && distinct.insert(p->GetGUID()).second);
            ASSERT_TRUE(p->GetSession() && p->GetSocial() && p->IsInWorld() && !p->GetGroup());
            ASSERT_EQ(p->GetSession()->GetSessionOrigin(), SessionOrigin::Headless);
            ASSERT_EQ(p->GetTeamId(), players.front()->GetTeamId());
            ASSERT_EQ(p->getClass(), i == 0 ? CLASS_WARRIOR : i == 1 ? CLASS_PRIEST : CLASS_MAGE);
            ASSERT_EQ(p->GetLevel(), 80u);
            ASSERT_GT(p->GetAverageItemLevelForDF(), 0u);
            ASSERT_EQ(sLFGMgr->GetState(p->GetGUID()), lfg::LFG_STATE_NONE);
            sLFGMgr->InitializeLockedDungeons(p);
        }
        auto slots = CapturePveRandomCategory(category);
        ASSERT_TRUE(slots);
        auto windows = CapturePveRandomLevelWindows(*slots);
        ASSERT_TRUE(windows);
        std::map<uint32, uint32> common;
        for (auto const& slot : slots->Slots)
        {
            auto const* native = sLFGMgr->GetLFGDungeon(slot.DungeonId);
            ASSERT_TRUE(native);
            auto it = std::find_if(windows->begin(), windows->end(),
                                   [&](auto const& w) { return w.DungeonId == slot.DungeonId; });
            ASSERT_NE(it, windows->end());
            if (it->Enabled && slot.Difficulty == DUNGEON_DIFFICULTY_HEROIC &&
                std::all_of(players.begin(), players.end(), [&](Player* p)
                {
                    return p->GetLevel() >= it->Minimum && (!it->Maximum || p->GetLevel() <= it->Maximum) &&
                           p->GetAverageItemLevelForDF() >= it->MinimumItemLevel &&
                           !sLFGMgr->GetLockedDungeons(p->GetGUID()).contains(native->Entry());
                }))
                common.emplace(slot.DungeonId, slot.MapId);
        }
        ASSERT_FALSE(common.empty());
        auto* healer = players[1];
        auto& random = sRandomPlayerbotMgr;
        auto const& demand = random.LfgDungeons[healer->GetTeamId()];
        ASSERT_TRUE(random.GetPlayers().empty() && demand.empty());
        auto const account = healer->GetSession()->GetAccountId();
        auto& accounts = sPlayerbotAIConfig.RandomBotAccounts;
        ASSERT_TRUE(sPlayerbotAIConfig.IsInRandomAccountList(account));
        ASSERT_TRUE(random.IsRandomBot(healer));
        ASSERT_EQ(random.GetPlayerBot(healer->GetGUID()), healer);
        auto* healerAI = sPlayerbotsMgr.GetLifecycleAI(healer);
        ASSERT_TRUE(healerAI && healerAI == sPlayerbotsMgr.GetPlayerbotAI(healer));
        for (auto* p : players)
        {
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(p);
            ASSERT_TRUE(ai && !ai->GetMaster());
        }
        // All five fresh actors share this fixture account. Supply a non-pool account
        // only for synchronous player registration. Do not edit the live bot set,
        // currentBots events, queue state or the production classification rules.
        auto loginAccounts = accounts;
        std::erase(loginAccounts, account);
        struct Restore
        {
            std::array<Player*, 5> const& Players;
            bool LoginAttempted = false;
            ~Restore()
            {
                for (auto state : {lfg::LFG_STATE_PROPOSAL, lfg::LFG_STATE_QUEUED})
                    for (auto* p : Players)
                        if (sLFGMgr->GetState(p->GetGUID()) == state)
                            sLFGMgr->LeaveLfg(p->GetGUID());
                // OnPlayerLogout must run while the priest is still AI-free:
                // DisablePlayerBot then leaves the owned headless session intact.
                if (LoginAttempted)
                    sRandomPlayerbotMgr.OnPlayerLogout(Players[1]);
                sRandomPlayerbotMgr.CheckLfgQueue();
                Players[1]->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                if (!sPlayerbotsMgr.GetLifecycleAI(Players[1]))
                    sPlayerbotsMgr.AddPlayerbotData(Players[1], true);
            }
        } restore{players};

        // No world tick until the registry, account classification and AI are restored.
        delete healerAI;
        healer->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(healer));
        ASSERT_TRUE(IsRealPlayer(healer));
        {
            struct RestoreAccounts
            {
                std::vector<uint32>& Current;
                std::vector<uint32>& Original;
                ~RestoreAccounts() { Current.swap(Original); }
            } scope{accounts, loginAccounts};
            accounts.swap(loginAccounts);
            ASSERT_FALSE(random.IsRandomBot(healer));
            restore.LoginAttempted = true;
            random.OnPlayerLogin(healer);
        }
        ASSERT_EQ(random.GetPlayers(), std::vector<Player*>({healer}));
        ASSERT_TRUE(sPlayerbotAIConfig.IsInRandomAccountList(account));
        ASSERT_TRUE(random.IsRandomBot(healer));
        random.CheckLfgQueue();
        ASSERT_TRUE(demand.empty());
        ASSERT_FALSE(CanFillPveRandomDemand(*players.front(), category, lfg::PLAYER_ROLE_TANK));
        WorldPackets::LFG::LFGJoin packet{WorldPacket(CMSG_LFG_JOIN)};
        packet.Roles = lfg::PLAYER_ROLE_HEALER;
        packet.Slots.push_back(category);
        healer->GetSession()->HandleLfgJoinOpcode(packet);
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_QUEUED);
        auto const selected = sLFGMgr->GetSelectedDungeons(healer->GetGUID());
        ASSERT_EQ(selected, lfg::LfgDungeonSet({category}));
        ASSERT_TRUE(demand.empty());
        ASSERT_FALSE(CanFillPveRandomDemand(*players.front(), category, lfg::PLAYER_ROLE_TANK));
        random.CheckLfgQueue();
        ASSERT_EQ(demand, std::vector<uint32>({category}));
        RecordProperty("native_mixed_party_registered_demand", int(demand.front()));
        for (size_t i = 0; i < players.size(); ++i)
        {
            auto* p = players[i];
            if (p != healer)
            {
                auto* ai = sPlayerbotsMgr.GetPlayerbotAI(p);
                ASSERT_TRUE(ai);
                ASSERT_EQ(NativeLfgRoleProbe(ai).GetRoles(), roles[i]);
                ASSERT_TRUE(CanFillPveRandomDemand(*p, category, roles[i]));
                ASSERT_TRUE(LfgJoinAction(ai).Execute(Event{}));
                PlayerbotWorldThreadProcessor::instance().Update(50);
            }
            ASSERT_FALSE(p->GetGroup());
            ASSERT_EQ(sLFGMgr->GetState(p->GetGUID()), lfg::LFG_STATE_QUEUED);
            ASSERT_EQ(sLFGMgr->GetRoles(p->GetGUID()), roles[i]);
            ASSERT_EQ(sLFGMgr->GetSelectedDungeons(p->GetGUID()), selected);
        }

        // LFGQueue::FindGroups processes one new queue entry per update, including solo joins.
        for (size_t i = 0; i < players.size(); ++i)
        {
            sLFGMgr->Update(0, 1);
            sLFGMgr->Update(0, 2);
            if (_mixedProbe->Last(healer->GetGUID()))
                break;
        }
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_PROPOSAL);
        random.CheckLfgQueue();
        ASSERT_TRUE(demand.empty());
        ASSERT_EQ(random.GetPlayers(), std::vector<Player*>({healer}));
        RecordProperty("native_mixed_party_proposal_demand_cleared", 1);
        auto offer = _mixedProbe->Last(healer->GetGUID());
        ASSERT_TRUE(offer && offer->size() == 15 + MAXGROUPSIZE * 9);
        offer->rpos(0);
        uint32 displayed, proposal, encounters;
        uint8 state, silent, count;
        *offer >> displayed >> state >> proposal >> encounters >> silent >> count;
        ASSERT_EQ(displayed & 0xFFFFFFu, category);
        ASSERT_EQ(state, lfg::LFG_PROPOSAL_INITIATING);
        ASSERT_GT(proposal, 0u);
        ASSERT_EQ(encounters, 0u);
        ASSERT_FALSE(silent);
        ASSERT_EQ(count, players.size());
        unsigned selfCount = 0;
        for (unsigned i = 0; i < count; ++i)
        {
            uint32 role;
            uint8 self, inside, together, answered, accepted;
            *offer >> role >> self >> inside >> together >> answered >> accepted;
            ASSERT_FALSE(inside || together || answered || accepted);
            if (self)
            {
                ASSERT_EQ(role & ~lfg::PLAYER_ROLE_LEADER, lfg::PLAYER_ROLE_HEALER);
                ++selfCount;
            }
        }
        ASSERT_EQ(selfCount, 1u);
        unsigned botAnswers = 0;
        for (size_t i = 0; i < players.size(); ++i)
        {
            auto* p = players[i];
            ASSERT_EQ(sLFGMgr->GetState(p->GetGUID()), lfg::LFG_STATE_PROPOSAL);
            ASSERT_FALSE(p->GetGroup());
            if (p == healer)
                continue;
            auto* ai = sPlayerbotsMgr.GetPlayerbotAI(p);
            ASSERT_TRUE(ai);
            auto source = ReadLatestPveLfgProposal(CapturePveActor(p, ai), MonotonicNow());
            ASSERT_TRUE(source && !source->GroupGuid && !source->SameGroupMembers && !source->Silent);
            ASSERT_EQ(source->Id, proposal);
            ASSERT_EQ(source->DungeonEntry, displayed);
            ASSERT_EQ(source->Role & ~lfg::PLAYER_ROLE_LEADER, roles[i]);
            auto update = _mixedProbe->Last(p->GetGUID());
            ASSERT_TRUE(update);
            ASSERT_TRUE(LfgAcceptAction(ai).Execute(Event("lfg proposal", *update)));
            PlayerbotWorldThreadProcessor::instance().Update(50);
            ASSERT_TRUE(ObservePveLfgProposalAnswer(*source, true, MonotonicNow()));
            ++botAnswers;
        }
        ASSERT_EQ(sLFGMgr->GetState(healer->GetGUID()), lfg::LFG_STATE_PROPOSAL);
        WorldPacket answer(CMSG_LFG_PROPOSAL_RESULT);
        answer << proposal << true;
        healer->GetSession()->HandleLfgProposalResultOpcode(answer);
        auto* group = healer->GetGroup();
        ASSERT_TRUE(group);
        _group = group->GetGUID();
        ASSERT_TRUE(group->IsLfgRandomInstance() && group->IsLfgHeroic());
        ASSERT_EQ(group->GetDungeonDifficulty(), DUNGEON_DIFFICULTY_HEROIC);
        ASSERT_EQ(group->GetMembersCount(), players.size());
        ASSERT_EQ(sLFGMgr->GetState(_group), lfg::LFG_STATE_DUNGEON);
        auto dungeon = sLFGMgr->GetDungeon(_group);
        ASSERT_TRUE(common.contains(dungeon)) << dungeon;
        auto map = common.at(dungeon);
        auto ack = [&](Player* p)
        {
            ASSERT_TRUE(p->IsBeingTeleportedFar());
            if (p == healer)
                p->GetSession()->HandleMoveWorldportAck();
            else
            {
                auto* ai = sPlayerbotsMgr.GetPlayerbotAI(p);
                ASSERT_TRUE(ai);
                ai->HandleTeleportAck();
            }
            ASSERT_TRUE(p->IsInWorld() && !p->IsBeingTeleported() && p->IsAlive());
        };
        auto* leader = ObjectAccessor::FindConnectedPlayer(group->GetLeaderGUID());
        ASSERT_TRUE(leader && distinct.contains(leader->GetGUID()));
        ASSERT_NO_FATAL_FAILURE(ack(leader));
        auto instance = leader->GetInstanceId();
        ASSERT_GT(instance, 0u);
        unsigned entered = 0;
        for (size_t i = 0; i < players.size(); ++i)
        {
            auto* p = players[i];
            if (p != leader)
                ASSERT_NO_FATAL_FAILURE(ack(p));
            ASSERT_EQ(p->GetGroup(), group);
            auto const& members = group->GetMemberSlots();
            auto slot = std::find_if(members.begin(), members.end(),
                                     [&](auto const& m) { return m.guid == p->GetGUID(); });
            ASSERT_NE(slot, members.end());
            ASSERT_EQ(slot->roles & ~lfg::PLAYER_ROLE_LEADER, roles[i]);
            ASSERT_EQ(sLFGMgr->GetState(p->GetGUID()), lfg::LFG_STATE_DUNGEON);
            ASSERT_EQ(p->GetMapId(), map);
            ASSERT_EQ(p->GetInstanceId(), instance);
            ASSERT_EQ(p->GetMap()->GetDifficulty(), DUNGEON_DIFFICULTY_HEROIC);
            ++entered;
        }
        // The temporary human registry must not cross a world tick. The four headless
        // sessions published their own map samples on ACK. Let the independent world
        // sampler become due without dispatching AI or updating the simulated client.
        std::this_thread::sleep_for(std::chrono::milliseconds(ActivitySampleInterval + 1));
        UpdateWorldActivity();
        auto samples = BotActivityStore::Instance().Snapshot();
        ASSERT_EQ(samples.size(), 4u);
        auto now = MonotonicNow();
        for (auto const& sample : samples)
        {
            ASSERT_NE(sample.Identity.Guid, healer->GetGUID().GetRawValue());
            ASSERT_TRUE(sample.Local && sample.World);
            ASSERT_EQ(sample.World->GroupGuid, _group.GetRawValue());
            ASSERT_EQ(sample.World->GroupHumans, 1u);
            ASSERT_EQ(sample.World->GroupBots, 4u);
            ASSERT_FALSE(sample.World->GroupUnknown || sample.World->Queued);
            ASSERT_EQ(sample.Local->Location.MapId, map);
            ASSERT_EQ(sample.Local->Location.InstanceId, instance);
        }
        auto details = DescribeBotLocations(samples, now);
        ASSERT_EQ(details.size(), 1u);
        auto const& [location, detail] = *details.begin();
        ASSERT_EQ(detail.Mixed, 4u);
        ASSERT_EQ(detail.LfgTanks, 1u);
        ASSERT_EQ(detail.LfgHealers, 0u);
        ASSERT_EQ(detail.LfgDamage, 3u);
        RecordProperty("native_mixed_party_group", std::to_string(_group.GetRawValue()));
        RecordProperty("native_mixed_party_zone", std::to_string(location.ZoneId));
        RecordProperty("native_mixed_party_area", std::to_string(location.AreaId));
        LOG_INFO("playerbots", "Native RDF activity begin group={}", _group.GetRawValue());
        PrintActivityStats();
        LOG_INFO("playerbots", "Native RDF activity end group={}", _group.GetRawValue());

        unsigned returned = 0;
        for (auto* p : players)
        {
            auto point = p->GetEntryPoint();
            ASSERT_NE(point.GetMapId(), MAPID_INVALID);
            WorldPacket out(CMSG_LFG_TELEPORT);
            out << true;
            p->GetSession()->HandleLfgTeleportOpcode(out);
            ASSERT_NO_FATAL_FAILURE(ack(p));
            ASSERT_EQ(p->GetMapId(), point.GetMapId());
            ASSERT_EQ(p->GetInstanceId(), 0u);
            ASSERT_LT(p->GetDistance(point), 1.1f);
            ++returned;
        }
        ASSERT_TRUE(IsRealPlayer(healer));
        RecordProperty("native_mixed_party_ai_free_healer", 1);
        RecordProperty("native_mixed_party_category", int(category));
        RecordProperty("native_mixed_party_proposal", std::to_string(proposal));
        RecordProperty("native_mixed_party_bot_answers", int(botAnswers));
        RecordProperty("native_mixed_party_human_fixture_answers", 1);
        RecordProperty("native_mixed_party_common", int(common.size()));
        RecordProperty("native_mixed_party_dungeon", int(dungeon));
        RecordProperty("native_mixed_party_map", int(map));
        RecordProperty("native_mixed_party_instance", std::to_string(instance));
        RecordProperty("native_mixed_party_entered", int(entered));
        RecordProperty("native_mixed_party_returned", int(returned));
        RecordProperty("client_connections", 0);
    }

    void CheckNativeLfgRewardNotifications(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        ASSERT_TRUE(updateOwner());
        auto* leader = ObjectAccessor::FindConnectedPlayer(_characters.front());
        ASSERT_TRUE(leader && leader->FindMap() && leader->GetGroup());
        auto* map = leader->FindMap();
        auto* instance = leader->GetInstanceScript();
        ASSERT_TRUE(instance);
        ASSERT_EQ(map->GetId(), 574u);
        ASSERT_EQ(map->GetDifficulty(), DUNGEON_DIFFICULTY_NORMAL);
        ASSERT_EQ(sLFGMgr->GetDungeon(_group), 202u);
        ASSERT_NE(instance->GetData(DATA_INGVAR), DONE);
        ASSERT_EQ(sLFGMgr->GetState(_group), lfg::LFG_STATE_DUNGEON);
        bool missing = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_MISSING_REWARD");
        auto suppressed = _characters.front();

        auto read = [&](ObjectGuid guid)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
            auto actor = CapturePveActor(player, ai);
            auto owner = PveRunOwnershipStore::Instance().Read(_group.GetRawValue(), actor, MonotonicNow());
            return owner ? PveLfgRewardStore::Instance().Read(*owner, actor, MonotonicNow()) : std::nullopt;
        };
        auto const* reward = sLFGMgr->GetRandomDungeonReward(lfg::RANDOM_DUNGEON_NORMAL_WOTLK, leader->GetLevel());
        ASSERT_TRUE(reward);
        auto const* quest = sObjectMgr->GetQuestTemplate(reward->firstQuest);
        ASSERT_TRUE(quest);
        std::vector<std::uint64_t> controlEpochs;
        std::vector<std::uint8_t> nativeRoles;
        std::vector<PveActorIdentity> actors;
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
            ASSERT_TRUE(player && ai && player->FindMap() == map);
            ASSERT_TRUE(IsPveActorClaimed(guid.GetRawValue()));
            EXPECT_FALSE(read(guid));
            actors.push_back(CapturePveActor(player, ai));
            controlEpochs.push_back(ai->GetSupportState().ControlEpoch());
            auto before = CapturePveNativeLfgState(actors.back());
            ASSERT_TRUE(before);
            nativeRoles.push_back(before->GroupMemberRoles & ~lfg::PLAYER_ROLE_LEADER);
            auto const* foreign = sLFGMgr->GetLFGDungeon(206);
            auto const* category = sLFGMgr->GetLFGDungeon(lfg::RANDOM_DUNGEON_HEROIC_WOTLK);
            ASSERT_TRUE(foreign && category);
            player->GetSession()->SendLfgPlayerReward(
                lfg::LfgPlayerRewardData(category->Entry(), foreign->Entry(), false, quest));
            EXPECT_FALSE(read(guid));
        }
        // Supplied protocol preconditions call the original native finish branch, never product reward replay.
        sLFGMgr->FinishDungeon(_group, 206, map);
        EXPECT_EQ(sLFGMgr->GetState(_group), lfg::LFG_STATE_DUNGEON);
        for (auto guid : _characters)
            EXPECT_FALSE(read(guid));
        ASSERT_FALSE(leader->HasPlayerFlag(PLAYER_FLAGS_NO_PLAY_TIME));
        if (missing)
            leader->SetPlayerFlag(PLAYER_FLAGS_NO_PLAY_TIME);
        sLFGMgr->FinishDungeon(_group, 202, map);
        if (missing)
            leader->RemovePlayerFlag(PLAYER_FLAGS_NO_PLAY_TIME);
        ASSERT_EQ(sLFGMgr->GetState(_group), lfg::LFG_STATE_FINISHED_DUNGEON);
        std::vector<PveLfgRewardObservation> observed;
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto guid = _characters[index];
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
            ASSERT_TRUE(player && ai);
            auto fact = read(guid);
            if (missing && guid == suppressed)
                EXPECT_FALSE(fact);
            else
            {
                ASSERT_TRUE(fact) << "Missing original native reward notification for " << guid.GetRawValue();
                EXPECT_EQ(fact->Member.Actor, actors[index]);
                EXPECT_EQ(fact->Notification.RandomEntry & 0x00ffffffu, lfg::RANDOM_DUNGEON_NORMAL_WOTLK);
                EXPECT_EQ(fact->Notification.DungeonEntry & 0x00ffffffu, 202u);
                observed.push_back(*fact);
            }
            EXPECT_EQ(ai->GetSupportState().ControlEpoch(), controlEpochs[index]);
            EXPECT_EQ(sLFGMgr->GetState(guid), lfg::LFG_STATE_FINISHED_DUNGEON);
            auto native = CapturePveNativeLfgState(actors[index]);
            ASSERT_TRUE(native);
            EXPECT_EQ(native->Roles, 0u);
            EXPECT_TRUE(native->Selected.empty());
            EXPECT_TRUE(native->NativeLfgGroup);
            EXPECT_FALSE(native->BackendLfgGroup);
            EXPECT_TRUE(MatchesPveNativeLfgOwnedGroup(*native, true));
            EXPECT_FALSE(MatchesPveNativeLfgOwnedGroup(*native, false));
            EXPECT_TRUE(MatchesPveNativeLfgOwnedRole(*native, nativeRoles[index]));
            EXPECT_EQ(player->FindMap(), map);
        }
        EXPECT_EQ(observed.size(), missing ? 4u : 5u);
        sLFGMgr->FinishDungeon(_group, 202, map);
        for (auto const& original : observed)
        {
            auto fact = read(ObjectGuid(original.Member.Actor.Guid));
            ASSERT_TRUE(fact);
            EXPECT_EQ(fact->ObservedAt, original.ObservedAt);
            EXPECT_EQ(fact->Notification, original.Notification);
        }
        if (missing)
            EXPECT_FALSE(read(suppressed));
        std::ostringstream ownershipTrace;
        for (auto const& fact : observed)
            ownershipTrace << "actor=" << fact.Member.Actor.Guid << ",run=" << fact.RunAuthority->load()
                           << ",policy=" << fact.Policy->load() << ",group-source=" << fact.GroupAuthority->load()
                           << ",control-source=" << fact.Member.ControlAuthority->load() << ';';
        std::vector<std::uint64_t> guids;
        for (auto guid : _characters)
            guids.push_back(guid.GetRawValue());
        auto binding = CapturePveNativeBindings(574, 0, leader->GetGroup()->GetLeaderGUID().GetRawValue(), guids);
        ownershipTrace << "binding=" << bool(binding) << ",instance=" << (binding ? binding->DestinationInstance : 0)
                       << ';';
        if (binding)
            for (auto const& member : binding->Members)
                ownershipTrace << "bound=" << member.Guid << ':' << member.Instance << ';';
        bool currentOwner = updateOwner();
        RecordProperty("native_lfg_reward_post_finish_ownership_trace", ownershipTrace.str());
        ASSERT_TRUE(currentOwner) << ownershipTrace.str();
        EXPECT_FALSE(PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, map->GetInstanceId(), MonotonicNow()));
        for (auto const& actor : actors)
        {
            auto owner = PveRunOwnershipStore::Instance().Read(_group.GetRawValue(), actor, MonotonicNow());
            ASSERT_TRUE(owner);
            auto fact = PveLfgRewardStore::Instance().Read(*owner, actor, MonotonicNow());
            EXPECT_EQ(fact.has_value(), !missing || actor.Guid != suppressed.GetRawValue());
        }
        RecordProperty("native_lfg_finished_staged_gameplay_context", 0);
        RecordProperty("native_lfg_finished_recovery_ownership_actors", actors.size());
        EXPECT_NE(instance->GetData(DATA_INGVAR), DONE);
        RecordProperty("native_lfg_reward_original_finish_supplied_precondition", 1);
        RecordProperty("native_lfg_reward_original_notifications", observed.size());
        RecordProperty("native_lfg_reward_missing_notifications", actors.size() - observed.size());
        RecordProperty("native_lfg_reward_supplied_no_play_time_actors", missing ? 1 : 0);
        RecordProperty("native_lfg_reward_foreign_sender_rejections", _characters.size());
        RecordProperty("native_lfg_reward_autonomous_clear", 0);
        RecordProperty("native_lfg_reward_final_currency_item_delta_qualified", 0);
        RecordProperty("native_lfg_reward_exit_dispatched", 0);
    }

    void CheckNativeRdfCompletionObservation(PlayerbotPve::PveRunController& controller, PlayerbotPve::PveId const& run)
    {
        using namespace PlayerbotPve;
        auto initial = controller.Inspect(run);
        ASSERT_TRUE(initial && initial->Phase == PveAdmissionPhase::RdfStaged);
        auto negativeUntil = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        bool invalidPending = false;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!controller.Update(MonotonicNow()))
                    invalidPending = true;
                auto current = controller.Inspect(run);
                if (!current || current->Phase != PveAdmissionPhase::RdfStaged ||
                    current->Run.State != PveRunState::Staging ||
                    PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, initial->Run.Instance, MonotonicNow()))
                    invalidPending = true;
                return invalidPending || std::chrono::steady_clock::now() >= negativeUntil;
            },
            std::chrono::seconds(4)));
        ASSERT_FALSE(invalidPending) << DescribeNativeParty();
        auto actor = [&]
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters.front());
            return CapturePveActor(player, player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr);
        };
        auto recovery = PveRunOwnershipStore::Instance().ReadRecovery(_group.GetRawValue(), actor(), MonotonicNow());
        ASSERT_TRUE(recovery);
        ASSERT_EQ(recovery->Members.size(), 5u);
        ASSERT_TRUE(recovery->Members.front().Content);
        EXPECT_NE(SelectPveDungeonEncounterGoal(*recovery->Members.front().Content, 0).State,
                  PveObjectiveState::Satisfied);
        // Supplied protocol preconditions, not original NPC kills or autonomous-clear acceptance.
        // Match the ORIGINAL UK selectors: Keleseth BossState, paired bosses/Ingvar GetData.
        auto* player = ObjectAccessor::FindConnectedPlayer(_characters.front());
        auto* instance = player ? player->GetInstanceScript() : nullptr;
        ASSERT_TRUE(instance);
        ASSERT_TRUE(instance->SetBossState(DATA_KELESETH, DONE));
        instance->SetData(DATA_DALRONN_AND_SKARVALD, DONE);
        instance->SetData(DATA_INGVAR, DONE);
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!controller.Update(MonotonicNow()))
                    return false;
                auto current = controller.Inspect(run);
                return current && (current->Phase == PveAdmissionPhase::RdfReturning ||
                                   current->Phase == PveAdmissionPhase::Quarantined);
            },
            std::chrono::seconds(10)));
        auto current = controller.Inspect(run);
        ASSERT_TRUE(current);
        ASSERT_EQ(current->Phase, PveAdmissionPhase::RdfReturning) << DescribeNativeParty();
        EXPECT_EQ(current->Run.State, PveRunState::Returning);
        EXPECT_EQ(current->Run.Revision, 47u);
        EXPECT_EQ(current->Run.Instance, initial->Run.Instance);
        EXPECT_FALSE(PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, initial->Run.Instance, MonotonicNow()));
        for (auto guid : _characters)
        {
            auto* member = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(member);
            EXPECT_EQ(member->GetMapId(), 574u);
            EXPECT_EQ(member->GetInstanceId(), initial->Run.Instance);
            EXPECT_TRUE(controller.Holds(guid.GetRawValue()));
        }
        RecordProperty("native_rdf_completion_recorded_state", static_cast<unsigned>(current->Run.State));
        RecordProperty("native_rdf_completion_recorded_revision", current->Run.Revision);
        RecordProperty("native_rdf_completion_pending_bosses_blocked", 1);
        RecordProperty("native_rdf_completion_supplied_boss_states", 3);
        RecordProperty("native_rdf_completion_independent_recovery_content", 1);
        unsigned notifications = 0;
        for (auto guid : _characters)
        {
            auto* member = ObjectAccessor::FindConnectedPlayer(guid);
            auto identity = CapturePveActor(member, member ? sPlayerbotsMgr.GetPlayerbotAI(member) : nullptr);
            auto owner = PveRunOwnershipStore::Instance().Read(_group.GetRawValue(), identity, MonotonicNow());
            ASSERT_TRUE(owner);
            notifications += PveLfgRewardStore::Instance().Read(*owner, identity, MonotonicNow()).has_value();
        }
        EXPECT_EQ(notifications, std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_MISSING_REWARD") ? 4u : 5u);
        RecordProperty("native_rdf_completion_original_notifications", notifications);
        RecordProperty("native_rdf_completion_missing_notifications", 5u - notifications);
        RecordProperty("native_rdf_completion_autonomous_clear", 0);
        RecordProperty("native_rdf_completion_native_exit_dispatched", 0);
    }

    std::optional<uint64> NativeRdfCleanupPersistentRows(ObjectGuid group)
    {
        auto result = CharacterDatabase.Query(
            "SELECT CAST((SELECT COUNT(*) FROM `groups` WHERE guid={})+"
            "(SELECT COUNT(*) FROM group_member WHERE guid={})+"
            "(SELECT COUNT(*) FROM lfg_data WHERE guid={}) AS UNSIGNED)",
            group.GetCounter(), group.GetCounter(), group.GetCounter());
        return result ? std::optional<uint64>{result->Fetch()[0].Get<uint64>()} : std::nullopt;
    }

    void SupplyNativeRdfCleanupDatabaseMismatch()
    {
        auto* native = sGroupMgr->GetGroupByGUID(_group.GetCounter());
        ASSERT_TRUE(native);
        auto leader = native->GetLeaderGUID();
        auto other = std::find_if(_characters.begin(), _characters.end(), [&](auto guid) { return guid != leader; });
        ASSERT_NE(other, _characters.end());
        auto before = CharacterDatabase.Query("SELECT CAST(leaderGuid AS UNSIGNED) FROM `groups` WHERE guid={}",
                                              _group.GetCounter());
        ASSERT_TRUE(before);
        ASSERT_EQ(before->Fetch()[0].Get<uint64>(), leader.GetCounter());
        // Supplied fault in the owned private original database. Native RAM leadership stays unchanged.
        CharacterDatabase.DirectExecute("UPDATE `groups` SET leaderGuid={} WHERE guid={}", other->GetCounter(),
                                        _group.GetCounter());
        auto changed = CharacterDatabase.Query("SELECT CAST(leaderGuid AS UNSIGNED) FROM `groups` WHERE guid={}",
                                               _group.GetCounter());
        ASSERT_TRUE(changed);
        ASSERT_EQ(changed->Fetch()[0].Get<uint64>(), other->GetCounter());
        RecordProperty("native_rdf_cleanup_supplied_database_leader_mismatch", 1);
    }

    void CheckNativeRdfReturn(PlayerbotPve::PveRunController& controller, PlayerbotPve::PveId const& run)
    {
        using namespace PlayerbotPve;
        auto initial = controller.Inspect(run);
        ASSERT_TRUE(initial && initial->Phase == PveAdmissionPhase::RdfReturning);
        if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_DATABASE_FAULTS"))
            ASSERT_NO_FATAL_FAILURE(SupplyNativeRdfCleanupDatabaseMismatch());
        bool homebindReturn = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_HOMEBIND_RETURN");
        if (homebindReturn)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters.back());
            ASSERT_TRUE(player);
            ASSERT_NE(player->GetEntryPoint().GetMapId(), MAPID_INVALID);
            // Explicit private-fixture input: one absent original entry point. The underlying player is mutable.
            // No teleport, homebind modification, control change or return operation is supplied here.
            const_cast<WorldLocation&>(player->GetEntryPoint()).m_mapId = MAPID_INVALID;
            RecordProperty("native_rdf_return_supplied_missing_entry_points", 1);
        }
        std::map<ObjectGuid, WorldLocation> expected;
        unsigned saved = 0, homebind = 0;
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            auto const& entry = player->GetEntryPoint();
            if (entry.GetMapId() != MAPID_INVALID)
            {
                expected.emplace(guid, entry);
                ++saved;
            }
            else
            {
                expected.emplace(guid, WorldLocation(player->m_homebindMapId, player->m_homebindX, player->m_homebindY,
                                                     player->m_homebindZ, player->GetOrientation()));
                ++homebind;
            }
        }
        if (homebindReturn)
        {
            EXPECT_EQ(saved, 4u);
            EXPECT_EQ(homebind, 1u);
        }
        bool quarantined = false;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!controller.Update(MonotonicNow()))
                    return false;
                auto current = controller.Inspect(run);
                quarantined = !current || current->Phase == PveAdmissionPhase::Quarantined;
                return quarantined ||
                       (current->Phase == PveAdmissionPhase::RdfReturning && current->Run.Revision == 57);
            },
            std::chrono::seconds(70)))
            << DescribeNativeParty();
        ASSERT_FALSE(quarantined) << DescribeNativeParty();
        auto current = controller.Inspect(run);
        ASSERT_TRUE(current);
        EXPECT_EQ(current->Run.Revision, 57u);
        EXPECT_EQ(current->Run.State, PveRunState::Returning);
        unsigned outside = 0;
        for (auto const& [guid, point] : expected)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            EXPECT_FALSE(player->IsBeingTeleported());
            EXPECT_EQ(player->GetMapId(), point.GetMapId());
            EXPECT_EQ(player->GetInstanceId(), 0u);
            EXPECT_LT(player->GetDistance(point), 1.1f);
            EXPECT_EQ(player->GetEntryPoint().GetMapId(), MAPID_INVALID);
            EXPECT_EQ(player->GetGroup() ? player->GetGroup()->GetGUID() : ObjectGuid::Empty, _group);
            EXPECT_TRUE(controller.Holds(guid.GetRawValue()));
            auto actor = CapturePveActor(player, sPlayerbotsMgr.GetPlayerbotAI(player));
            auto owner = PveRunOwnershipStore::Instance().Read(_group.GetRawValue(), actor, MonotonicNow());
            ASSERT_TRUE(owner);
            EXPECT_EQ(owner->ReturnedActors.size(), 5u);
            outside += player->GetMapId() == point.GetMapId() && !player->GetInstanceId();
        }
        RecordProperty("native_rdf_return_actual_outside", outside);
        RecordProperty("native_rdf_return_durable_revision", current->Run.Revision);
        RecordProperty("native_rdf_return_saved_points", saved);
        RecordProperty("native_rdf_return_homebind_points", homebind);
        RecordProperty("native_rdf_return_observer_teleports", 0);
        RecordProperty("native_rdf_return_cleanup_release", 0);
    }

    void CheckNativeRdfCleanup(PlayerbotPve::PveRunController& controller, PlayerbotPve::PveRunRepository& repository,
                               PlayerbotPve::PveNativeRunBridge& bridge, PlayerbotPve::PveId const& run,
                               PlayerbotPve::PveId const& boot,
                               std::shared_ptr<PlayerbotPve::PveActorClaims> const& claims)
    {
        using namespace PlayerbotPve;
        auto initial = controller.Inspect(run);
        ASSERT_TRUE(initial && initial->Phase == PveAdmissionPhase::RdfReturning);
        ASSERT_EQ(initial->Run.Revision, 57u);
        auto group = _group;
        bool databaseFaults = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_DATABASE_FAULTS");
        if (databaseFaults)
        {
            // The wrong committed leader was supplied before return, before any valid cleanup preimage.
            bool advanced = WaitUntil(
                [&]
                {
                    if (!controller.Update(MonotonicNow()))
                        return true;
                    auto current = controller.Inspect(run);
                    return !current || current->Phase != PveAdmissionPhase::RdfReturning ||
                           current->Run.Revision != 57 || !sGroupMgr->GetGroupByGUID(group.GetCounter()) ||
                           std::any_of(_characters.begin(), _characters.end(),
                                       [&](auto guid) { return !controller.Holds(guid.GetRawValue()); });
                },
                std::chrono::seconds(2));
            ASSERT_FALSE(advanced) << "A foreign native database preimage must not permit group disband";
            auto* native = sGroupMgr->GetGroupByGUID(group.GetCounter());
            ASSERT_TRUE(native);
            auto leader = native->GetLeaderGUID().GetCounter();
            CharacterDatabase.DirectExecute("UPDATE `groups` SET leaderGuid={} WHERE guid={}", leader,
                                            group.GetCounter());
            auto restored = CharacterDatabase.Query("SELECT CAST(leaderGuid AS UNSIGNED) FROM `groups` WHERE guid={}",
                                                    group.GetCounter());
            ASSERT_TRUE(restored);
            ASSERT_EQ(restored->Fetch()[0].Get<uint64>(), leader);
            RecordProperty("native_rdf_cleanup_foreign_database_preimage_blocked", 1);
        }
        bool orphanInserted = false, orphanRemoved = false;
        unsigned orphanProbes = 0;
        PveAuthoritySource recoveryPolicy;
        unsigned probes = 0, pending = 0;
        bool nativeDatabaseBefore = false, nativeDatabaseAfter = false;
        PveCurrentRunRecovery recovery(
            repository, 42, boot,
            [&](PveStoredRun const& stored)
            {
                ++probes;
                auto policy = recoveryPolicy.Capture();
                auto memory = CapturePveNativeRecoveryProof(stored, policy);
                if (memory.State != PveRecoveryNativeState::Cleared)
                    return memory;
                auto proof = bridge.ObserveCleanupDatabaseAfter(stored, policy);
                if (orphanInserted && !orphanRemoved)
                {
                    ++orphanProbes;
                    EXPECT_NE(proof.State, PveRecoveryNativeState::Cleared);
                    EXPECT_FALSE(proof.NativeDatabaseAbsent);
                }
                nativeDatabaseAfter |= proof.State == PveRecoveryNativeState::Cleared && proof.NativeDatabaseAbsent;
                return proof;
            },
            GeneratePveId,
            PveCurrentRecoveryHooks{[&] { return controller.CleanupRuns(); }, [&](PveId const& id)
                                    { return controller.CaptureCleanup(id); }, [&](PveControlFence const& fence)
                                    { return controller.AcknowledgeReleased(fence, true, true); }});
        bool quarantined = false;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                controller.Update(MonotonicNow());
                auto current = controller.Inspect(run);
                if (current)
                {
                    quarantined |= current->Phase == PveAdmissionPhase::Quarantined;
                    if (current->Phase == PveAdmissionPhase::RdfCleanupPending)
                    {
                        ++pending;
                        EXPECT_EQ(current->Run.Revision, 58u);
                        auto context = controller.CaptureCleanup(run);
                        EXPECT_TRUE(context && context->IsCurrent() && context->CompletedRdfReturn);
                        if (context && context->NativeCleanupBefore)
                        {
                            nativeDatabaseBefore = true;
                            auto const& before = *context->NativeCleanupBefore;
                            EXPECT_TRUE(before.GroupPresent && before.LfgPresent);
                            EXPECT_EQ(before.Group, group.GetCounter());
                            EXPECT_EQ(before.Members.size(), 5u);
                            EXPECT_EQ(before.LfgState, lfg::LFG_STATE_FINISHED_DUNGEON);
                        }
                        EXPECT_FALSE(sGroupMgr->GetGroupByGUID(group.GetCounter()));
                        if (databaseFaults && !orphanInserted)
                        {
                            // Original asynchronous deletion must finish before the supplied orphan.
                            // Recovery has never been polled, so no successful absence is qualified.
                            bool absent = WaitUntil(
                                [&]
                                {
                                    auto rows = NativeRdfCleanupPersistentRows(group);
                                    return rows && *rows == 0;
                                },
                                std::chrono::seconds(5));
                            EXPECT_TRUE(absent);
                            if (!absent)
                                return true;
                            CharacterDatabase.DirectExecute("INSERT INTO group_member (guid,memberGuid) VALUES({},{})",
                                                            group.GetCounter(), _characters.front().GetCounter());
                            auto rows = NativeRdfCleanupPersistentRows(group);
                            EXPECT_TRUE(rows && *rows == 1);
                            if (!rows || *rows != 1)
                                return true;
                            orphanInserted = true;
                        }
                    }
                }
                recovery.Update(MonotonicNow());
                if (orphanInserted && !orphanRemoved)
                {
                    EXPECT_EQ(recovery.Statistics().Released, 0u);
                    EXPECT_EQ(recovery.Statistics().ClaimsReleased, 0u);
                    for (auto guid : _characters)
                        EXPECT_TRUE(controller.Holds(guid.GetRawValue()));
                    if (orphanProbes >= 2)
                    {
                        // Only the supplied private orphan is repaired; require fresh product absence.
                        CharacterDatabase.DirectExecute("DELETE FROM group_member WHERE guid={} AND memberGuid={}",
                                                        group.GetCounter(), _characters.front().GetCounter());
                        auto rows = NativeRdfCleanupPersistentRows(group);
                        EXPECT_TRUE(rows && *rows == 0);
                        orphanRemoved = rows && *rows == 0;
                    }
                }
                return quarantined || recovery.Statistics().ClaimsReleased == 1;
            },
            std::chrono::seconds(databaseFaults ? 25 : 15)))
            << DescribeNativeParty();
        ASSERT_FALSE(quarantined);
        auto statistics = recovery.Statistics();
        EXPECT_GT(pending, 0u);
        EXPECT_GT(probes, 0u);
        EXPECT_EQ(statistics.Released, 1u);
        EXPECT_EQ(statistics.UnknownCommits, 0u);
        EXPECT_EQ(statistics.ClaimsReleased, 1u);
        EXPECT_EQ(controller.Runs(), 0u);
        EXPECT_FALSE(sGroupMgr->GetGroupByGUID(group.GetCounter()));
        EXPECT_EQ(sLFGMgr->GetState(group), lfg::LFG_STATE_NONE);
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            EXPECT_FALSE(player->GetGroup());
            EXPECT_EQ(sLFGMgr->GetState(guid), lfg::LFG_STATE_NONE);
            EXPECT_FALSE(controller.Holds(guid.GetRawValue()));
            EXPECT_FALSE(claims->Owns(initial->Run.Control, guid.GetRawValue()));
            EXPECT_TRUE(claims->BeginAutomatic(guid.GetRawValue()));
        }
        std::optional<PveSnapshotRead> stored;
        ASSERT_TRUE(repository.ReadSnapshot(42, run, [&](auto value) { stored = std::move(value); }));
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                repository.Update();
                return stored.has_value();
            },
            std::chrono::seconds(5)));
        ASSERT_TRUE(stored->Status == PveReadStatus::Present && stored->Snapshot);
        EXPECT_EQ(stored->Snapshot->Run.State, PveRunState::Released);
        EXPECT_EQ(stored->Snapshot->Run.Revision, 59u);
        EXPECT_EQ(stored->Snapshot->Outcome, static_cast<unsigned>(PveRunOutcome::Clear));
        _group.Clear();  // Observation only: the product already disbanded the original group.
        EXPECT_TRUE(nativeDatabaseBefore);
        EXPECT_TRUE(nativeDatabaseAfter);
        RecordProperty("native_rdf_cleanup_native_database_before", nativeDatabaseBefore ? 1 : 0);
        RecordProperty("native_rdf_cleanup_native_database_absent", nativeDatabaseAfter ? 1 : 0);
        RecordProperty("native_rdf_cleanup_original_group_absent", 1);
        RecordProperty("native_rdf_cleanup_normal_pending_observed", pending > 0 ? 1 : 0);
        RecordProperty("native_rdf_cleanup_actor_claims_released", 5);
        RecordProperty("native_rdf_cleanup_durable_state", static_cast<unsigned>(stored->Snapshot->Run.State));
        RecordProperty("native_rdf_cleanup_durable_revision", stored->Snapshot->Run.Revision);
        RecordProperty("native_rdf_cleanup_preserved_clear", static_cast<unsigned>(stored->Snapshot->Outcome));
        RecordProperty("native_rdf_cleanup_observer_disbands", 0);
        if (databaseFaults)
        {
            EXPECT_TRUE(orphanInserted && orphanRemoved);
            EXPECT_GE(orphanProbes, 2u);
            RecordProperty("native_rdf_cleanup_supplied_database_orphan", orphanInserted ? 1 : 0);
            RecordProperty("native_rdf_cleanup_database_orphan_blocked_probes", orphanProbes);
            RecordProperty("native_rdf_cleanup_database_orphan_repaired", orphanRemoved ? 1 : 0);
            RecordProperty("native_rdf_cleanup_database_fault_observer_disbands", 0);
        }
    }

    void CheckNativeOwnedForgeCombat(std::function<bool()> const& updateOwner, std::uint32_t instance)
    {
        using namespace PlayerbotPve;
        ASSERT_EQ(_characters.size(), 5u);
        auto started = std::chrono::steady_clock::now();
        std::ofstream trace("/pve-runtime/forge-combat.tsv");
        ASSERT_TRUE(trace);
        trace << "ms\tevent\tguid\towner\tentry\tspawn\thealth\tmana\tcombat\tvictim\tx\ty\tz\tlink\tinfo\n";
        auto* priest = ObjectAccessor::FindConnectedPlayer(_characters[1]);
        ASSERT_TRUE(priest && priest->getClass() == CLASS_PRIEST);
        ASSERT_TRUE(_priestCapture->Begin("/pve-runtime/forge-priest-packets.tsv", _characters[1], started));
        ASSERT_TRUE(_combatCapture->Begin("/pve-runtime/forge-combat-packets.tsv", _characters.front(), started));
        _forgeThrow->Begin(_characters.front(), _group, instance, started);
        struct EndForgeProbe
        {
            NativeForgeThrowProbe& Probe;
            ~EndForgeProbe() { Probe.End(); }
        } endForgeProbe{*_forgeThrow};
        std::map<ObjectGuid, std::uint32_t> engaged;
        std::set<ObjectGuid> dead;
        std::set<std::pair<ObjectGuid, ObjectGuid>> links;
        std::optional<std::uint64_t> first;
        std::optional<std::uint64_t> quietSince;
        std::uint64_t elapsed = 0, nextSample = 0;
        std::string_view failure;
        unsigned survivors = 0;
        std::optional<PveRouteApproachDiagnostic> blocked;
        std::uint64_t blockedSince = 0;
        bool firstWeaponsmith = false;
        bool const series = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_SERIES") != nullptr;
        bool const master = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_FORGE_MASTER") != nullptr;
        bool const allForges = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ALL_FORGES") != nullptr;
        constexpr std::array<unsigned, 3> masters{125904, 125905, 125903};
        constexpr std::array<unsigned, 3> fires{65412, 65413, 65411};
        constexpr std::array<unsigned, 3> fireEntries{186692, 186693, 186691};
        std::size_t confirmed = 0;
        bool masterDead = false;
        std::size_t packs = 0, lastClearCount = 0;
        auto record = [&](std::string_view event, Unit& unit, ObjectGuid link = {})
        {
            WriteForgeRecord(trace, elapsed, event, unit, link);
        };
        auto fail = [&](std::string_view reason)
        {
            failure = reason;
            return true;
        };
        bool observed = WaitUntil(
            [&]
            {
                _forgeThrow->Drain(trace);
                elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                if (!updateOwner())
                    return fail("owner");

                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                auto* map = tank ? tank->FindMap() : nullptr;
                if (!map || map->GetId() != 574 || map->GetInstanceId() != instance)
                    return fail("instance");

                bool quiet = true;
                bool sample = elapsed >= nextSample;
                survivors = 0;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || player->FindMap() != map || !player->GetGroup() ||
                        player->GetGroup()->GetGUID() != _group || !IsPveActorClaimed(guid.GetRawValue()))
                        return fail("party");

                    survivors += player->IsAlive() ? 1u : 0u;
                    for (Unit* body : std::array<Unit*, 2>{player, player->GetGuardianPet()})
                    {
                        if (!body)
                            continue;

                        if (sample || !body->IsAlive())
                        {
                            record(body == player ? "player" : "guardian", *body);
                            if (body == tank)
                                trace << "maxHp=" << tank->GetMaxHealth()
                                      << ",medium=" << sPlayerbotAIConfig.MediumHealth
                                      << ",almost=" << sPlayerbotAIConfig.AlmostFullHealth
                                      << ",shield=" << bool(tank->GetAuraOfRankedSpell(17, _characters[1]))
                                      << ",renew=" << bool(tank->GetAuraOfRankedSpell(139, _characters[1]));
                            if (body == player && guid == _characters[1])
                            {
                                auto* cast = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                                trace << "cast=" << (cast ? cast->GetSpellInfo()->Id : 0)
                                      << ",target=" << (cast ? cast->m_targets.GetUnitTargetGUID().GetRawValue() : 0);
                            }
                            if (auto* pet = body->ToCreature())
                            {
                                auto* cast = pet->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                                auto* charm = pet->GetCharmInfo();
                                trace << "react=" << unsigned(pet->GetReactState())
                                      << ",command=" << (charm && charm->IsCommandAttack())
                                      << ",cast=" << (cast ? cast->GetSpellInfo()->Id : 0)
                                      << ",selected=" << player->GetTarget().GetRawValue();
                            }
                            trace << '\n';
                        }
                        auto const& threats = body->GetThreatMgr().GetThreatenedByMeList();
                        if (threats.size() > 32)
                            return fail("threat-limit");

                        quiet &= !body->IsInCombat() && threats.empty();
                        for (auto const& [enemyGuid, reference] : threats)
                        {
                            auto* owner = reference ? reference->GetOwner() : nullptr;
                            auto* npc = owner ? owner->ToCreature() : nullptr;
                            if (!npc || npc->GetGUID() != enemyGuid || npc->FindMap() != map ||
                                !npc->IsEngagedBy(body) || !npc->IsAlive())
                                continue;

                            if (links.emplace(enemyGuid, body->GetGUID()).second)
                            {
                                record("engaged", *npc, body->GetGUID());
                                trace << reference->GetThreat() << '\n';
                                record("recipient", *body, enemyGuid);
                                trace << '\n';
                            }
                            auto spawn = npc->GetSpawnId();
                            auto expected = spawn <= 125902 ? 24078u : spawn <= 125905 ? 24079u : 24080u;
                            if (spawn < 125894 || spawn > 125910 || npc->GetEntry() != expected ||
                                npc->IsControlledByPlayer() || dead.contains(enemyGuid))
                                return fail("unexpected-source");

                            if (!first)
                                first = elapsed;
                            if (elapsed == *first && expected == 24080)
                                firstWeaponsmith = true;

                            auto [found, inserted] = engaged.emplace(enemyGuid, spawn);
                            if (found->second != spawn || engaged.size() > 17 || links.size() > 512)
                                return fail("source-identity");

                            if (inserted)
                                sample = true;
                        }
                    }
                }
                if (survivors != _characters.size())
                    return fail("party-death");

                for (auto const& [guid, spawn] : engaged)
                {
                    auto* npc = map->GetCreature(guid);
                    if (!npc)
                    {
                        if (dead.contains(guid))
                            continue;

                        return fail("lost-source");
                    }
                    if (npc->GetSpawnId() != spawn || (npc->IsAlive() && dead.contains(guid)))
                        return fail("source-replaced");

                    if (!npc->IsAlive() && dead.insert(guid).second)
                    {
                        record("death", *npc);
                        if (allForges && npc->GetEntry() == 24079)
                        {
                            if (confirmed >= masters.size() || masters[confirmed] != spawn || masterDead)
                                return fail("forge-order");
                            masterDead = true;
                        }
                        else if (!allForges)
                            masterDead |= spawn == 125904;
                        trace << '\n';
                    }
                    else if (sample && npc->IsAlive())
                    {
                        record("source", *npc);
                        auto const& ledger = npc->GetThreatMgr();
                        auto* last = ledger.GetLastVictim();
                        trace << "lastVictim=" << (last ? last->GetGUID().GetRawValue() : 0)
                              << ",taunted=" << npc->HasAuraType(SPELL_AURA_MOD_TAUNT);
                        for (auto actorGuid : _characters)
                        {
                            auto* actor = ObjectAccessor::FindConnectedPlayer(actorGuid);
                            if (!actor || actor->FindMap() != map)
                                continue;
                            trace << ",threat" << actorGuid.GetRawValue() << '=' << ledger.GetThreat(actor) << ",melee"
                                  << actorGuid.GetRawValue() << '=' << npc->IsWithinMeleeRange(actor);
                            if (auto* pet = actor->GetGuardianPet(); pet && pet->FindMap() == map)
                                trace << ",petThreat" << pet->GetGUID().GetRawValue() << '=' << ledger.GetThreat(pet);
                        }
                        trace << '\n';
                    }
                }
                if (!quiet)
                    blocked.reset();
                if (sample)
                {
                    auto frame = PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, instance, MonotonicNow());
                    auto progress =
                        frame ? ReadPveRouteProgressDiagnostic(*map, frame->Control.Run, tank->GetGUID().GetRawValue())
                              : std::nullopt;
                    record("route", *tank);
                    trace << "frame=" << bool(frame) << ",progress=" << bool(progress);
                    if (!frame || progress)
                        blocked.reset();
                    if (frame && !progress && quiet)
                    {
                        PveRouteApproachDiagnostic stop;
                        PveRouteCapture capture;
                        auto forward = ObservePveRouteApproach(*map, *frame, std::nullopt, &stop, &capture);
                        // Only shorten a failed observation when the same native path repeatedly fails unchanged.
                        if (allForges && !forward && stop.Reason == "ground-path" && stop.Actor)
                        {
                            if (!blocked || blocked->Actor != stop.Actor || blocked->Goal != stop.Goal ||
                                blocked->Ground.Reason != stop.Ground.Reason ||
                                blocked->Ground.Previous != stop.Ground.Previous ||
                                blocked->Ground.NativeStart != stop.Ground.NativeStart ||
                                blocked->Ground.Point != stop.Ground.Point ||
                                blocked->Ground.Destination != stop.Ground.Destination)
                            {
                                blocked = stop;
                                blockedSince = elapsed;
                            }
                            else if (elapsed - blockedSince >= 60000)
                                return fail("persistent-ground-refusal");
                        }
                        else
                            blocked.reset();
                        trace << ",forward=" << bool(forward) << ",stop=" << stop.Reason << ",goal=" << stop.Goal
                              << ",blocker=" << stop.Blocker << ",actor=" << stop.Actor
                              << ",ground=" << stop.Ground.Reason << ",pathType=" << stop.Ground.PathType
                              << ",height=" << stop.Ground.ObservedHeight << ",length=" << stop.Ground.Length
                              << ",destination=" << stop.Ground.Destination[0] << '/' << stop.Ground.Destination[1]
                              << '/' << stop.Ground.Destination[2] << ",point=" << stop.Ground.Point[0] << '/'
                              << stop.Ground.Point[1] << '/' << stop.Ground.Point[2];
                        if (capture.Report)
                            trace << ",cohesion=" << int(capture.Report->Cohesion)
                                  << ",opening=" << int(capture.Report->OpeningPack.State)
                                  << ",ordered=" << int(capture.Report->OrderedPacks.State);
                    }
                    if (progress)
                    {
                        trace << ",goal=" << progress->Goal << ",task=" << progress->TaskId
                              << ",authorized=" << progress->TaskAuthorized;
                        if (progress->Stop && !progress->Forge)
                        {
                            auto const& stop = *progress->Stop;
                            auto const& ground = stop.Ground;
                            trace << ",stop=" << stop.Reason << ",actor=" << stop.Actor << ",blockedBy=" << stop.Blocker
                                  << ",ground=" << ground.Reason << ",pathType=" << ground.PathType
                                  << ",goalX=" << ground.Destination[0] << ",goalY=" << ground.Destination[1]
                                  << ",endX=" << ground.Point[0] << ",endY=" << ground.Point[1]
                                  << ",length=" << ground.Length;
                        }
                        if (progress->Forge)
                        {
                            auto const& forge = *progress->Forge;
                            // A pending task alone must never open the general spell path.
                            auto* actor = tank;
                            auto* ai = actor ? sPlayerbotsMgr.GetLifecycleAI(actor) : nullptr;
                            auto* enemy = actor ? actor->GetMap()->GetCreature(ObjectGuid(forge.Blocker)) : nullptr;
                            if (ai && enemy && !actor->IsInCombat() && !enemy->IsInCombat() && IsPveRunWaiting(*ai))
                                EXPECT_FALSE(AllowPveRunWaitingSpell(*ai, PveHeroicThrow, enemy));
                            WriteForgeEstimate(trace, forge);
                        }
                    }
                    trace << '\n';
                    trace.flush();
                    nextSample = elapsed + (first ? 250 : 500);
                }
                if (!quiet || !first || dead.size() != engaged.size())
                    quietSince.reset();
                else if (!quietSince)
                    quietSince = elapsed;
                if (!quietSince || elapsed - *quietSince < 1000 || dead.size() == lastClearCount)
                    return false;
                lastClearCount = dead.size();
                record("pack-cleared", *tank);
                trace << ++packs << std::endl;
                _priestCapture->Checkpoint(trace.tellp());
                _combatCapture->Checkpoint(trace.tellp());
                if (master)
                {
                    if (!masterDead)
                        return false;
                    auto* script = tank->GetInstanceScript();
                    // UK DATA_FORGE_1 goes active on engagement too. Require the exact original death above.
                    if (!script || script->GetData(100) != 1)
                        return fail("forge-mask");
                    if (allForges)
                    {
                        // Paired instance_utgarde_keep.cpp toggles the fire on engagement.
                        // Require its actual object state as well as death and a quiet boundary.
                        for (std::size_t i = 0; i <= confirmed; ++i)
                        {
                            if (script->GetData(100 + i) != (1u << i))
                                return fail("forge-bit");
                            auto& objects = map->GetGameObjectBySpawnIdStore();
                            auto [it, end] = objects.equal_range(fires[i]);
                            if (it == end || std::next(it) != end || !it->second || !it->second->IsInWorld() ||
                                it->second->GetMap() != map || it->second->GetEntry() != fireEntries[i] ||
                                it->second->GetGoState() != GO_STATE_ACTIVE)
                                return fail("forge-fire");
                        }
                        masterDead = false;
                        RecordProperty("native_owned_forges_confirmed", static_cast<int>(++confirmed));
                        if (confirmed < masters.size())
                            return false;
                    }
                    RecordProperty("native_owned_forge_master_spawn", 125904);
                    return true;
                }
                return !series || packs == 2;
            },
            std::chrono::seconds(allForges ? 1200
                                 : master  ? 600
                                 : series  ? 480
                                           : 240));
        _priestCapture->End();
        _combatCapture->End();
        trace.flush();
        RecordProperty("native_owned_forge_combat_status", !failure.empty()    ? std::string(failure)
                                                           : !observed         ? "timeout"
                                                           : !firstWeaponsmith ? "first-contact-not-weaponsmith"
                                                                               : "cleared");
        RecordProperty("native_owned_forge_combat_elapsed_ms", std::to_string(elapsed));
        RecordProperty("native_owned_forge_combat_first_ms", std::to_string(first.value_or(0)));
        RecordProperty("native_owned_forge_combat_packs", packs);
        RecordProperty("native_owned_forge_combat_sources", engaged.size());
        RecordProperty("native_owned_forge_combat_deaths", dead.size());
        RecordProperty("native_owned_forge_combat_survivors", survivors);
        RecordProperty("native_owned_forge_combat_links", links.size());
        RecordProperty("native_owned_forge_combat_observer_commands", 0);
        ASSERT_TRUE(trace.good());
        ASSERT_TRUE(observed && failure.empty() && firstWeaponsmith && quietSince)
            << failure << " elapsed=" << elapsed << " sources=" << engaged.size() << " dead=" << dead.size()
            << DescribeNativeParty();
        ASSERT_EQ(dead.size(), engaged.size());
        ASSERT_EQ(survivors, 5u);
    }

    static void TraceUkPriestShield(std::ostream& out, Player& tank, ObjectGuid expectedPriest,
                                    PlayerbotPve::PveUkDrakePull const* pull = nullptr)
    {
        auto shield = PlayerbotPve::ObservePveUkShield(tank);
        if (!shield)
        {
            out << ",pws=unknown";
            return;
        }
        out << ",pws=" << shield->Spell << ",pwsOwner=" << shield->Priest
            << ",pwsAssigned=" << (shield->Priest == expectedPriest.GetRawValue())
            << ",pwsRemaining=" << shield->Remaining << ",pwsMs=" << shield->DurationMs
            << ",pwsOtherAbsorbs=" << shield->OtherAbsorbs;
        // Duration only, relative to this observation. Contact delay and earlier hits remain unknown.
        if (shield->Spell && pull && pull->Healing && pull->Damage)
            out << ",pwsTimePastFirstHeal=" << shield->LastsThrough(pull->Healing->FirstHealAtMs)
                << ",pwsTimePastHorizon=" << shield->LastsThrough(pull->Damage->HorizonMs);
    }

    // Continue the same normal RDF run after the three ordered forge proofs. The owner and
    // ordinary world ticks drive every action. No observer placement, engagement or boss-state writes.
    void CheckNativeOwnedPrince(std::function<bool()> const& updateOwner, std::uint32_t instance)
    {
        using namespace PlayerbotPve;
        ASSERT_EQ(_characters.size(), 5u);
        ASSERT_NE(instance, 0u);
        auto started = std::chrono::steady_clock::now();
        std::ofstream trace("/pve-runtime/owned-prince.tsv");
        ASSERT_TRUE(trace);
        trace << "ms\tevent\tinstance\tboss\tspawn\tentry\thealth\tstate\tactor\tx\ty\tz\tinfo\n";
        ASSERT_TRUE(_combatCapture->Begin("/pve-runtime/owned-prince-packets.tsv", _characters.front(), started));
        ASSERT_TRUE(_priestCapture->Begin("/pve-runtime/owned-prince-priest-packets.tsv", _characters[1], started));
        std::set<std::uint64_t> previousDrakes;
        ObjectGuid prince;
        std::string_view failure;
        std::uint64_t elapsed = 0, nextSample = 0;
        bool engaged = false, dead = false;
        unsigned living = 0;
        auto fail = [&](std::string_view reason)
        {
            failure = reason;
            return true;
        };
        bool observed = WaitUntil(
            [&]
            {
                elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                if (!updateOwner())
                    return fail("owner");

                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                auto* map = tank && tank->FindMap() ? tank->FindMap()->ToInstanceMap() : nullptr;
                if (!map || map->GetId() != 574 || map->GetInstanceId() != instance ||
                    map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL ||
                    map->GetScriptName() != "instance_utgarde_keep")
                    return fail("instance");

                auto* script = map->GetInstanceScript();
                if (!script || script->GetData(DATA_FORGE_1) != 1 || script->GetData(DATA_FORGE_2) != 2 ||
                    script->GetData(DATA_FORGE_3) != 4)
                    return fail("forge-mask");

                // boss_keleseth.cpp uses BossAI::_JustEngagedWith and _JustDied.
                // instance_utgarde_keep.cpp GetData reads a different array for this encounter.
                auto state = NativeUkEncounterState(*script, DATA_KELESETH);
                auto [it, end] = map->GetCreatureBySpawnIdStore().equal_range(126025);
                auto* boss = it == end ? nullptr : it->second;
                if (it != end &&
                    (!boss || std::next(it) != end || boss->FindMap() != map || boss->GetEntry() != 23953 ||
                     boss->GetSpawnId() != 126025 || boss->GetCreatureData() != sObjectMgr->GetCreatureData(126025) ||
                     boss->GetScriptName() != "boss_keleseth" || (prince && boss->GetGUID() != prince)))
                    return fail("prince-identity");

                auto row = [&](std::string_view event, Player& actor)
                {
                    trace << elapsed << '\t' << event << '\t' << instance << '\t'
                          << (boss ? boss->GetGUID().GetRawValue() : 0) << '\t' << (boss ? boss->GetSpawnId() : 0)
                          << '\t' << (boss ? boss->GetEntry() : 0) << '\t' << (boss ? boss->GetHealth() : 0) << '\t'
                          << state << '\t' << actor.GetGUID().GetRawValue() << '\t' << actor.GetPositionX() << '\t'
                          << actor.GetPositionY() << '\t' << actor.GetPositionZ() << '\t';
                };
                bool const sample = elapsed >= nextSample;
                bool quiet = true;
                Player* contact = nullptr;
                living = 0;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || player->FindMap() != map || !player->GetSession() || !player->IsInWorld() ||
                        player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless || !player->GetGroup() ||
                        player->GetGroup()->GetGUID() != _group || !IsPveActorClaimed(guid.GetRawValue()))
                        return fail("party");

                    living += player->IsAlive() ? 1u : 0u;
                    quiet &= !player->IsInCombat();
                    if (boss && boss->IsAlive() && boss->IsEngagedBy(player) && player->IsInCombatWith(boss))
                        contact = player;

                    if (sample || !player->IsAlive())
                    {
                        row("member", *player);
                        auto* victim = player->GetVictim();
                        trace << "hp=" << player->GetHealth() << ",mana=" << player->GetPower(POWER_MANA)
                              << ",combat=" << player->IsInCombat() << ",tomb=" << player->HasAura(48400)
                              << ",victim=" << (victim ? victim->GetEntry() : 0) << '\n';
                    }
                }
                if (living != 5)
                    return fail("party-death");

                // Observe actual contact on every owner update, independently of the slower route samples.
                std::set<std::uint64_t> activeDrakes;
                for (auto const& [guid, combat] : tank->GetCombatManager().GetPvECombatRefs())
                {
                    auto* unit = combat ? combat->GetOther(tank) : nullptr;
                    auto* source = unit ? unit->ToCreature() : nullptr;
                    if (!source || source->GetGUID() != guid || source->FindMap() != map ||
                        (source->GetEntry() != 24082 && source->GetEntry() != 24083) || !source->IsInCombatWith(tank) ||
                        !source->GetCreatureData() ||
                        source->GetCreatureData() != sObjectMgr->GetCreatureData(source->GetSpawnId()) ||
                        std::none_of(PveUkDrakeSources.begin(), PveUkDrakeSources.end(),
                                     [&](auto const& entry) {
                                         return entry.Source.Spawn == source->GetSpawnId() &&
                                                entry.Source.Entry == source->GetEntry();
                                     }))
                        continue;
                    activeDrakes.insert(guid.GetRawValue());
                    if (previousDrakes.contains(guid.GetRawValue()))
                        continue;
                    row("drake-contact", *tank);
                    trace << "source=" << guid.GetRawValue() << ",spawn=" << source->GetSpawnId()
                          << ",entry=" << source->GetEntry() << ",hp=" << tank->GetHealth();
                    TraceUkPriestShield(trace, *tank, _characters[1]);
                    trace << std::endl;
                }
                // A vanished combat reference can also mean evade, loss of threat or grid removal.
                // Keep native death and packet evidence independent. Flush both views at this boundary
                // even if the remaining route stalls before the next fight.
                bool ended = false;
                for (auto raw : previousDrakes)
                {
                    if (activeDrakes.contains(raw))
                        continue;
                    ended = true;
                    auto* source = map->GetCreature(ObjectGuid(raw));
                    if (!source || source->GetGUID().GetRawValue() != raw || source->FindMap() != map ||
                        source->IsAlive() || source->GetHealth() || !source->GetCreatureData() ||
                        source->GetCreatureData() != sObjectMgr->GetCreatureData(source->GetSpawnId()))
                        continue;
                    row("drake-death", *tank);
                    trace << "source=" << raw << ",spawn=" << source->GetSpawnId() << ",entry=" << source->GetEntry()
                          << ",hp=" << source->GetHealth() << std::endl;
                }
                if (ended)
                {
                    trace.flush();
                    _priestCapture->Checkpoint(trace.tellp());
                    _combatCapture->Checkpoint(trace.tellp());
                }
                previousDrakes.swap(activeDrakes);

                if (state == NOT_STARTED && !engaged)
                {
                    if (!prince && boss && IsPveUkPrinceSource(*boss, tank->GetPhaseMask()))
                    {
                        prince = boss->GetGUID();
                        row("original", *tank);
                        trace << "boss_keleseth" << std::endl;
                    }
                }
                else if (state == IN_PROGRESS)
                {
                    if (!prince || !boss || !boss->IsAlive() || !boss->GetHealth())
                        return fail("unobserved-start");

                    if (!engaged && contact)
                    {
                        engaged = true;
                        row("contact", *contact);
                        trace << "native-threat" << std::endl;
                    }
                }
                else if (state == DONE)
                {
                    if (!engaged || !boss || boss->IsAlive() || boss->GetHealth())
                        return fail("missing-death");

                    row("death", *tank);
                    trace << "native-done" << std::endl;
                    dead = true;
                    return true;
                }
                else
                    return fail("boss-reset-or-state");

                if (!sample)
                    return false;

                nextSample = elapsed + (quiet ? 1000 : 500);
                auto frame = PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, instance, MonotonicNow());
                row("route", *tank);
                trace << "frame=" << bool(frame) << ",quiet=" << quiet;
                if (frame)
                {
                    auto progress =
                        ReadPveRouteProgressDiagnostic(*map, frame->Control.Run, tank->GetGUID().GetRawValue());
                    if (progress)
                        trace << ",goal=" << progress->Goal << ",task=" << progress->TaskId
                              << ",authorized=" << progress->TaskAuthorized;

                    if (quiet && (!progress || progress->Stop))
                    {
                        PveRouteApproachDiagnostic stop;
                        PveRouteCapture capture;
                        auto step = ObservePveRouteApproach(*map, *frame, std::nullopt, &stop, &capture);
                        trace << ",step=" << bool(step) << ",stop=" << stop.Reason << ",goal=" << stop.Goal
                              << ",actor=" << stop.Actor << ",blocker=" << stop.Blocker
                              << ",ground=" << stop.Ground.Reason;
                        if (capture.Drake)
                        {
                            auto const& drake = *capture.Drake;
                            trace << ",drake=" << drake.Reason << ",spawn=" << drake.Source.Spawn
                                  << ",blockers=" << drake.Blockers.size() << ",spread=" << bool(drake.Spread)
                                  << ",throw=" << bool(drake.Throw) << ",clear=" << int(drake.PrinceClearance);
                            TraceUkPriestShield(trace, *tank, _characters[1], drake.Pull ? &*drake.Pull : nullptr);
                            if (auto const& pull = drake.Pull; pull)
                            {
                                trace << ",admission=" << pull->Admission << ",auraSpell=" << pull->AuraSpell
                                      << ",auraMs=" << pull->AuraMs << ",knocks=" << pull->Knocks;
                                if (pull->IncomingBeforeHeal && pull->IncomingTotal)
                                    trace << ",beforeHealDamage=" << *pull->IncomingBeforeHeal
                                          << ",totalDamage=" << *pull->IncomingTotal;
                                // Parallel measurement only. Retain all non-white pressure and
                                // replace the corrected white subtotal once per original attacker.
                                if (pull->IncomingTotal && pull->Stages.size() == drake.Blockers.size() &&
                                    !pull->Stages.empty() && pull->Stages.size() <= 2)
                                {
                                    std::vector<UkRearSeries> rear;
                                    double white = 0, weighted = 0;
                                    std::set<std::uint64_t> sampled;
                                    for (auto const& stage : pull->Stages)
                                    {
                                        auto* enemy = map->GetCreature(ObjectGuid(stage.Guid));
                                        if (!enemy || !pull->Damage || stage.HorizonMs != pull->Damage->HorizonMs ||
                                            std::find(drake.Blockers.begin(), drake.Blockers.end(), stage.Guid) ==
                                                drake.Blockers.end() ||
                                            sampled.count(stage.Guid))
                                            break;
                                        auto table = ObservePveUkWhiteTable(*enemy, *tank, stage);
                                        if (!table)
                                            break;
                                        sampled.insert(stage.Guid);
                                        if (auto row = ObserveUkRearSeries(*enemy, *tank, stage))
                                            rear.push_back(*row);
                                        white += table->AdjustedWhite;
                                        weighted += table->WeightedWhite;
                                        trace << ",white" << stage.Source.Spawn << '=' << table->Miss << ':'
                                              << table->Dodge << ':' << table->Parry << ':' << table->Block << ':'
                                              << table->Crit << ':' << table->Normal << ':' << table->BlockValue << ':'
                                              << table->Defending << ':' << stage.RageSwingOpportunities << ':'
                                              << stage.ArmoredWhiteMaximum;
                                    }
                                    if (sampled.size() == pull->Stages.size() && *pull->IncomingTotal >= white)
                                        trace << ",adjustedWhite=" << white << ",weightedWhite=" << weighted
                                              << ",weightedDamage=" << (*pull->IncomingTotal - white + weighted);
                                    if (rear.size() == pull->Stages.size() && *pull->IncomingTotal >= white)
                                    {
                                        auto tail = PreviewUkRearTail(rear);
                                        if (tail)
                                        {
                                            auto nonWhite = *pull->IncomingTotal - white;
                                            trace << ",rearMean=" << nonWhite + tail->Mean
                                                  << ",rearP95=" << nonWhite + tail->P95
                                                  << ",rearP99=" << nonWhite + tail->P99;
                                        }
                                    }
                                }
                                // Conditional diagnostic only. The actual aura is neither applied nor assumed by
                                // admission.
                                if (pull->Damage && pull->Healing && pull->Focus.size() == 2 &&
                                    pull->Focus[0] == 125953 && pull->Focus[1] == 1971381 && pull->Stages.size() == 2)
                                {
                                    auto* dragon = map->GetCreature(ObjectGuid(pull->Stages.front().Guid));
                                    auto* keeper = map->GetCreature(ObjectGuid(pull->Stages.back().Guid));
                                    if (dragon && keeper && dragon->GetSpawnId() == 125953 &&
                                        keeper->GetSpawnId() == 1971381)
                                        if (auto held = UkHeldPressure(*dragon, *keeper, *tank, tank->GetPhaseMask(),
                                                                       *pull->Damage))
                                        {
                                            auto policy = PveUkOpeningPartyEstimate{};
                                            auto reserve = (std::uint64_t{tank->GetMaxHealth()} * 20 + 99) / 100;
                                            double margin =
                                                tank->GetHealth() +
                                                policy.HealerUseFraction * pull->Healing->PotentialHealingMinimum -
                                                policy.IncomingFactor * held->Total() - reserve;
                                            trace << ",ifHeldMs=" << held->Interval.Held
                                                  << ",ifHeldTotal=" << held->Total() << ",ifHeldMargin=" << margin;
                                        }
                                }
                                if (pull->HealthBeforeHeal && pull->HealthAfterReserve)
                                    trace << ",beforeHealHp=" << *pull->HealthBeforeHeal
                                          << ",afterReserveHp=" << *pull->HealthAfterReserve;
                                if (pull->Healing)
                                    trace << ",healCount=" << pull->Healing->Casts
                                          << ",healingCapacity=" << pull->Healing->PotentialHealingMinimum;
                                if (pull->Damage && pull->Damage->DefeatAtMs.size() == pull->Focus.size())
                                {
                                    trace << ",focus=";
                                    for (std::size_t i = 0; i < pull->Focus.size(); ++i)
                                        trace << pull->Focus[i] << ':' << pull->Damage->DefeatAtMs[i] << '/';
                                }
                            }
                        }
                    }
                }
                trace << std::endl;
                return false;
            },
            std::chrono::seconds(1200));
        _priestCapture->End();
        _combatCapture->End();
        trace.flush();
        RecordProperty("native_owned_prince_status", !failure.empty() ? std::string(failure)
                                                     : dead           ? "done"
                                                                      : "timeout");
        RecordProperty("native_owned_prince_elapsed_ms", std::to_string(elapsed));
        RecordProperty("native_owned_prince_instance", instance);
        RecordProperty("native_owned_prince_guid", std::to_string(prince.GetRawValue()));
        RecordProperty("native_owned_prince_survivors", living);
        RecordProperty("native_owned_prince_observer_commands", 0);
        ASSERT_TRUE(trace.good());
        ASSERT_TRUE(observed && failure.empty() && prince && engaged && dead && living == 5)
            << failure << " elapsed=" << elapsed << " contact=" << engaged << DescribeNativeParty();
    }

    void CheckNativeOwnedForgeFrontier(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        auto started = std::chrono::steady_clock::now();
        std::ofstream party("/pve-runtime/forge-frontier-party.tsv");
        std::ofstream npcs("/pve-runtime/forge-frontier-npcs.tsv");
        std::ofstream units("/pve-runtime/forge-frontier-units.tsv");
        ASSERT_TRUE(party && npcs && units);
        units << "ms\trole\tguid\tentry\tlevel\thealth\tcombat\tx\ty\tz\towner\tcharmer"
                 "\tvictim\tvictim_entry\ttarget\treact\tthreat_count\tthreats\n";
        auto sampleUnit = [&](std::uint64_t elapsed, std::string_view role, Unit* unit)
        {
            if (!unit)
                return;
            auto* creature = unit->ToCreature();
            auto* victim = unit->GetVictim();
            units << elapsed << '\t' << role << '\t' << unit->GetGUID().GetRawValue() << '\t' << unit->GetEntry()
                  << '\t' << unsigned(unit->GetLevel()) << '\t' << unit->GetHealth() << '\t' << unit->IsInCombat()
                  << '\t' << unit->GetPositionX() << '\t' << unit->GetPositionY() << '\t' << unit->GetPositionZ()
                  << '\t' << unit->GetOwnerGUID().GetRawValue() << '\t' << unit->GetCharmerGUID().GetRawValue() << '\t'
                  << (victim ? victim->GetGUID().GetRawValue() : 0) << '\t' << (victim ? victim->GetEntry() : 0) << '\t'
                  << unit->GetTarget().GetRawValue() << '\t' << (creature ? int(creature->GetReactState()) : -1) << '\t'
                  << unit->GetThreatMgr().GetThreatListSize() << '\t';
            std::size_t visited = 0;
            for (auto const* reference : unit->GetThreatMgr().GetUnsortedThreatList())
            {
                if (++visited > 16)
                {
                    units << "limit";
                    break;
                }
                units << reference->GetVictim()->GetGUID().GetRawValue() << ':' << reference->GetThreat() << ',';
            }
            units << '\n';
        };
        party << "ms\tactor\thealth\tmana\tcombat\tx\ty\tz\treason\tblocker\tdiagnostic_actor"
                 "\tground_reason\tground_length\tground_previous_x\tground_previous_y\tground_previous_z"
                 "\tground_point_x\tground_point_y\tground_point_z\tai\ttask_present\ttask_due\ttask_goal"
                 "\ttask_status\ttask_id\ttask_deadline\ttask_refreshed\ttask_authorized\ttask_opening"
                 "\tprogress_present\tprogress_resumed\tprogress_goal\tprogress_x\tprogress_y\tprogress_z\tprogress_"
                 "reason\tprogress_"
                 "ground_reason\n";
        npcs << "ms\tspawn\tguid\tentry\tlevel\thealth\tcombat\tx\ty\tz\tfaction\tmovement\tspeed"
                "\tassist_radius\tcan_assist\twithin_radius\tblocker_distance\tauras\n";
        std::optional<std::uint64_t> heldAt;
        std::uint64_t nextSample = 0;
        std::uint32_t blockerSpawn = 0, blockerEntry = 0;
        bool failed = false, scanComplete = true;
        std::optional<PveForgeContactEstimate> contact;
        bool observed = WaitUntil(
            [&]
            {
                if (!updateOwner())
                {
                    failed = true;
                    return true;
                }
                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                auto* map = tank ? tank->FindMap() : nullptr;
                if (!tank || !map || map->GetId() != 574 || !map->GetInstanceId())
                    return false;
                auto elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                auto frame =
                    PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, map->GetInstanceId(), MonotonicNow());
                auto report = frame ? ObservePveRunMapReadiness(*map, *frame, MonotonicNow()) : std::nullopt;
                PveRouteApproachDiagnostic diagnostic;
                auto route = frame ? ObservePveRouteApproach(*map, *frame, std::nullopt, &diagnostic) : std::nullopt;
                auto* blocker = diagnostic.Blocker ? map->GetCreature(ObjectGuid(diagnostic.Blocker)) : nullptr;
                PveRouteApproachDiagnostic storedDiagnostic;
                auto stored =
                    frame ? ReadPveRouteProgressDiagnostic(*map, frame->Control.Run, tank->GetGUID().GetRawValue())
                          : std::nullopt;
                if (elapsed >= nextSample && frame && stored && stored->Destination)
                    ObservePveRouteApproach(*map, *frame, stored->Destination, &storedDiagnostic);
                bool sample = elapsed >= nextSample || failed;
                for (auto guid : _characters)
                    if (auto* player = ObjectAccessor::FindConnectedPlayer(guid); player && player->IsInCombat())
                        sample = true;
                if (sample)
                    sampleUnit(elapsed, "route-blocker", blocker);
                bool quiet = true, cohesive = true;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || !player->IsAlive() || player->FindMap() != map || !player->GetGroup() ||
                        player->GetGroup()->GetGUID() != _group || !IsPveActorClaimed(guid.GetRawValue()))
                    {
                        failed = true;
                        return true;
                    }
                    quiet = quiet && !player->IsInCombat() && player->IsStopped();
                    cohesive = cohesive && player->GetExactDist(tank) <= 6.0f && player->IsWithinLOSInMap(tank);
                    if (player->IsInCombat())
                        failed = true;
                    if (sample)
                    {
                        sampleUnit(elapsed, "player", player);
                        sampleUnit(elapsed, "guardian", player->GetGuardianPet());
                        auto progress =
                            frame ? ReadPveRouteProgressDiagnostic(*map, frame->Control.Run, guid.GetRawValue())
                                  : std::nullopt;
                        auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
                        party << elapsed << '\t' << guid.GetRawValue() << '\t' << player->GetHealth() << '\t'
                              << player->GetPower(POWER_MANA) << '\t' << player->IsInCombat() << '\t'
                              << player->GetPositionX() << '\t' << player->GetPositionY() << '\t'
                              << player->GetPositionZ() << '\t' << diagnostic.Reason << '\t' << diagnostic.Blocker
                              << '\t' << diagnostic.Actor << '\t' << diagnostic.Ground.Reason << '\t'
                              << diagnostic.Ground.Length << '\t' << diagnostic.Ground.Previous[0] << '\t'
                              << diagnostic.Ground.Previous[1] << '\t' << diagnostic.Ground.Previous[2] << '\t'
                              << diagnostic.Ground.Point[0] << '\t' << diagnostic.Ground.Point[1] << '\t'
                              << diagnostic.Ground.Point[2] << '\t' << (ai ? int(ai->GetState()) : -1) << '\t'
                              << bool(progress && progress->TaskStatus) << '\t' << (ai && HasPveRouteApproachTask(*ai))
                              << '\t' << (progress ? progress->TaskGoal : 0) << '\t'
                              << (progress && progress->TaskStatus ? int(*progress->TaskStatus) : -1) << '\t'
                              << (progress ? progress->TaskId : 0) << '\t' << (progress ? progress->TaskDeadline : 0)
                              << '\t' << (progress ? progress->TaskRefreshedAt : 0) << '\t'
                              << (progress && progress->TaskAuthorized) << '\t'
                              << (progress && progress->TaskOpeningPull) << '\t' << bool(stored) << '\t'
                              << (stored && stored->ResumedClearedOpening) << '\t' << (stored ? stored->Goal : 0);
                        for (std::size_t axis = 0; axis < 3; ++axis)
                            party << '\t' << (stored && stored->Destination ? (*stored->Destination)[axis] : 0.0f);
                        party << '\t' << storedDiagnostic.Reason << '\t' << storedDiagnostic.Ground.Reason << '\n';
                    }
                }
                bool held = quiet && cohesive && report && report->OpeningPack.State == PveObjectiveState::Satisfied &&
                            report->OrderedPacks.State == PveObjectiveState::Pending &&
                            report->OrderedPacks.Goal == 4 && !report->OrderedPacks.InProgress && !route &&
                            diagnostic.Reason == "native-aggro-clearance" && blocker &&
                            (blocker->GetEntry() == 24078 || blocker->GetEntry() == 24080);
                if (held)
                {
                    if (!heldAt)
                        heldAt = elapsed;
                    if (stored && stored->Forge && stored->Forge->Blocker == diagnostic.Blocker)
                        contact = stored->Forge;
                    blockerSpawn = blocker->GetSpawnId();
                    blockerEntry = blocker->GetEntry();
                }
                else
                {
                    heldAt.reset();
                    contact.reset();
                }
                if (sample)
                {
                    std::size_t visited = 0;
                    auto radius = sWorld->getFloatConfig(CONFIG_CREATURE_FAMILY_ASSISTANCE_RADIUS);
                    for (auto const& [spawn, npc] : map->GetCreatureBySpawnIdStore())
                    {
                        if (++visited > 256)
                        {
                            scanComplete = false;
                            break;
                        }
                        if (!npc || !npc->IsInWorld() || !npc->IsAlive() || !npc->InSamePhase(tank) ||
                            npc->GetExactDist(tank) > 80.0f)
                            continue;
                        sampleUnit(elapsed, "original-npc", npc);
                        npcs << elapsed << '\t' << spawn << '\t' << npc->GetGUID().GetRawValue() << '\t'
                             << npc->GetEntry() << '\t' << unsigned(npc->GetLevel()) << '\t' << npc->GetHealth() << '\t'
                             << npc->IsInCombat() << '\t' << npc->GetPositionX() << '\t' << npc->GetPositionY() << '\t'
                             << npc->GetPositionZ() << '\t' << npc->GetFaction() << '\t'
                             << unsigned(npc->GetDefaultMovementType()) << '\t' << npc->GetSpeed(MOVE_RUN) << '\t'
                             << radius << '\t' << (blocker && npc != blocker && npc->CanAssistTo(blocker, tank)) << '\t'
                             << (blocker && npc->IsWithinDistInMap(blocker, radius)) << '\t'
                             << (blocker ? npc->GetExactDist(blocker) : -1.0f) << '\t';
                        std::size_t auras = 0;
                        for (auto const& [spell, application] : npc->GetAppliedAuras())
                        {
                            if (++auras > 32)
                            {
                                npcs << "limit";
                                break;
                            }
                            npcs << spell << ',';
                        }
                        npcs << '\n';
                    }
                    party.flush();
                    npcs.flush();
                    units.flush();
                    nextSample = elapsed + 500;
                }
                return failed || (heldAt && elapsed - *heldAt >= 5000);
            },
            std::chrono::seconds(90));
        RecordProperty("native_owned_forge_frontier_observed", observed && !failed ? 1 : 0);
        RecordProperty("native_owned_forge_frontier_scan_complete", scanComplete ? 1 : 0);
        RecordProperty("native_owned_forge_frontier_first_blocker_spawn", blockerSpawn);
        RecordProperty("native_owned_forge_frontier_first_blocker_entry", blockerEntry);
        RecordProperty("native_owned_forge_frontier_first_guard_clear_preserved", 1);
        RecordProperty("native_owned_forge_frontier_actual_new_pull", 0);
        ASSERT_TRUE(observed && !failed && scanComplete) << DescribeNativeParty();
        ASSERT_TRUE(contact);
        EXPECT_GE(contact->Bodies, 5u);
        EXPECT_LE(contact->Bodies, 10u);
        EXPECT_GE(contact->Spawns.size(), contact->Helpers + 1);
        EXPECT_LE(contact->Spawns.size(), contact->Helpers + contact->Direct + contact->MovingPatrols + 1);
        EXPECT_TRUE(std::binary_search(contact->Spawns.begin(), contact->Spawns.end(), blockerSpawn));
        RecordProperty("native_owned_forge_contact_bodies", contact->Bodies);
        RecordProperty("native_owned_forge_contact_direct", contact->Direct);
        RecordProperty("native_owned_forge_contact_helpers", contact->Helpers);
        RecordProperty("native_owned_forge_contact_moving_patrols", contact->MovingPatrols);
        RecordProperty("native_owned_forge_contact_union", contact->Spawns.size());
        RecordProperty("native_owned_forge_tank_window", contact->TankWindow ? 1 : 0);
        RecordProperty("native_owned_forge_horizon_ms", contact->Damage ? contact->Damage->HorizonMs : 0);
        RecordProperty("native_owned_forge_healing_casts", contact->Healing ? int(contact->Healing->Casts) : -1);
        RecordProperty("native_owned_forge_budget", static_cast<int>(contact->Budget.State));
        RecordProperty("native_owned_forge_before_heal", std::to_string(contact->Budget.BeforeFirstHeal));
        RecordProperty("native_owned_forge_after_reserve", std::to_string(contact->Budget.AfterReserve));
        if (contact->TankWindow)
        {
            auto const& window = *contact->TankWindow;
            EXPECT_GT(window.PhysicalStage, 0u);
            RecordProperty("native_owned_forge_minimum_armor", window.MinimumArmor);
            RecordProperty("native_owned_forge_action_loss_ms", window.ActionLostMs);
            RecordProperty("native_owned_forge_physical_stage", std::to_string(window.PhysicalStage));
            RecordProperty("native_owned_forge_fire_stage", std::to_string(window.FireStageWithCritical));
        }
    }

    void CheckNativeOwnedOpening(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        // Observe the ordinary pre-combat buff/rest completion before replacing fixture items.
        // CanEquipNewItem correctly refuses armor changes during an active native spell.
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!updateOwner())
                    return false;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || !player->IsAlive() || player->IsInCombat() || player->GetMapId() != 574 ||
                        player->GetLevel() != 68 || !player->IsStopped() || player->IsNonMeleeSpellCast(false) ||
                        player->GetTradeData())
                        return false;
                }
                return true;
            },
            std::chrono::seconds(60)));
        RecordProperty("native_owned_opening_precombat_quiet_observed", 5);
        // Explicit pre-scene build input after native level68 RDF admission. The native locks
        // select UK at68 without RNG/lock overrides. Product code never levels/equips these actors.
        // Keep the existing Frost/warrior/priest specs and spend only newly available native points.
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
            ASSERT_TRUE(player && player->IsAlive() && !player->IsInCombat());
            ASSERT_EQ(player->GetLevel(), 68u);
            ASSERT_EQ(player->GetMapId(), 574u);
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            ASSERT_TRUE(ai);
            auto controlEpoch = ai->GetSupportState().ControlEpoch();
            auto control = ai->GetSupportState().CaptureControlAuthority();
            ASSERT_TRUE(control && control->load(std::memory_order_acquire));
            ASSERT_NO_FATAL_FAILURE(ConfigureNativeBot(player, index == 1 ? 0u : 2u, 80, true));
            ASSERT_EQ(ai->GetSupportState().ControlEpoch(), controlEpoch);
            ASSERT_EQ(ai->GetSupportState().CaptureControlAuthority(), control);
            ASSERT_TRUE(control->load(std::memory_order_acquire));
        }
        RecordProperty("native_owned_opening_precombat_control_preserved", 5);
        RecordProperty("native_owned_opening_native_admission_level", 68);
        RecordProperty("native_owned_opening_precombat_level68_to80_input", 5);
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
            auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
            ASSERT_TRUE(player && ai);
            ASSERT_EQ(player->GetLevel(), 80u);
            if (index >= 2)
                ASSERT_TRUE(ai->HasStrategy("frost", BOT_STATE_COMBAT));
        }
        RecordProperty("native_owned_opening_actor_level", 80);
        RecordProperty("native_owned_opening_actual_frost_mages", 3);
        auto started = std::chrono::steady_clock::now();
        ASSERT_TRUE(_combatCapture->Begin("/pve-runtime/owned-opening-packets.tsv", _characters.front(), started));
        std::ofstream samples("/pve-runtime/owned-opening.tsv");
        ASSERT_TRUE(samples);
        samples << "milliseconds\tactor\thealth\tmana\tcombat\tx\ty\tz\tready\tgeometry\treason\tissues\tfacts\n";
        std::array<ObjectGuid, 2> guards{};
        std::array<std::uint32_t, 2> spawns{};
        std::set<ObjectGuid> deaths;
        std::uint32_t instance = 0, predictedWindow = 0;
        bool failed = false, readySeen = false, contactSeen = false, combatSeen = false;
        bool contactRouteSeen = false;
        std::optional<std::chrono::steady_clock::time_point> combatAt;
        std::uint64_t nextSample = 0, nextRouteDiagnostic = 0;
        PveRouteApproachDiagnostic routeDiagnostic;
        bool routePlanned = false;
        std::size_t routeMembers = 0;
        bool complete = WaitUntil(
            [&]
            {
                if (!updateOwner())
                {
                    failed = true;
                    return true;
                }
                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                auto* map = tank ? tank->FindMap() : nullptr;
                if (!tank || !map || map->GetId() != 574 || !map->GetInstanceId())
                    return false;
                instance = map->GetInstanceId();
                auto elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                auto frame = PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, instance, MonotonicNow());
                PveOpeningApproachObservation geometry;
                auto report = frame ? ObservePveRunMapReadiness(*map, *frame, MonotonicNow(), &geometry) : std::nullopt;
                if (frame && !combatSeen && elapsed >= nextRouteDiagnostic)
                {
                    auto route = ObservePveRouteApproach(*map, *frame, std::nullopt, &routeDiagnostic);
                    routePlanned = route.has_value();
                    routeMembers = route ? route->Members.size() : 0;
                    nextRouteDiagnostic = elapsed + 2000;
                }
                if (report && report->OpeningPackSource && (!guards.front() || !guards.back()))
                {
                    auto expected = FindPveOpeningPackMembers(574, 1);
                    if (expected.size() != guards.size())
                    {
                        failed = true;
                        return true;
                    }
                    for (std::size_t index = 0; index < guards.size(); ++index)
                    {
                        auto anchor = std::find_if(report->OpeningPackSource->Anchors.begin(),
                                                   report->OpeningPackSource->Anchors.end(),
                                                   [&](auto const& value) {
                                                       return value.Source.Entry == expected[index].Source.Entry &&
                                                              value.Source.Spawn == expected[index].Source.Spawn;
                                                   });
                        if (anchor == report->OpeningPackSource->Anchors.end())
                            return false;
                        guards[index] = ObjectGuid(anchor->Guid);
                        spawns[index] = anchor->Source.Spawn;
                    }
                }
                if (report && report->State == Readiness::Ready && !combatSeen)
                {
                    readySeen = true;
                    if (report->OpeningPartyEstimate)
                        predictedWindow = report->OpeningPartyEstimate->HorizonMs;
                }
                auto* tankAi = sPlayerbotsMgr.GetLifecycleAI(tank);
                if (tankAi && IsPveOpeningContactMoving(*tankAi) && tank->movespline && !tank->movespline->Finalized())
                {
                    contactSeen = true;
                    contactRouteSeen =
                        contactRouteSeen || bool(frame && ReadPveRouteProgressDiagnostic(
                                                              *map, frame->Control.Run, tank->GetGUID().GetRawValue()));
                }
                for (std::size_t index = 0; index < guards.size(); ++index)
                {
                    if (!guards[index])
                        continue;
                    auto* guard = map->GetCreature(guards[index]);
                    if (!guard)
                    {
                        if (!deaths.contains(guards[index]))
                        {
                            failed = true;
                            return true;
                        }
                        continue;
                    }
                    if (guard->GetSpawnId() != spawns[index])
                    {
                        failed = true;
                        return true;
                    }
                    if (guard->IsInCombat() && !combatAt)
                        combatAt = std::chrono::steady_clock::now();
                    combatSeen = combatSeen || guard->IsInCombat();
                    if (!guard->IsAlive())
                        deaths.insert(guards[index]);
                }
                bool quiet = true;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || !player->IsAlive() || player->GetMapId() != 574 ||
                        player->GetInstanceId() != instance || !player->GetGroup() ||
                        player->GetGroup()->GetGUID() != _group || !IsPveActorClaimed(guid.GetRawValue()))
                    {
                        failed = true;
                        return true;
                    }
                    quiet = quiet && !player->IsInCombat() && player->GetThreatMgr().GetThreatenedByMeList().empty();
                    auto const& threatened = player->GetThreatMgr().GetThreatenedByMeList();
                    if (threatened.size() > 32)
                    {
                        failed = true;
                        return true;
                    }
                    for (auto const& [enemyGuid, reference] : threatened)
                    {
                        auto* owner = reference ? reference->GetOwner() : nullptr;
                        auto* enemy = owner ? owner->ToCreature() : nullptr;
                        if (enemy && !enemy->IsControlledByPlayer() && enemy->IsEngagedBy(player) &&
                            std::find(guards.begin(), guards.end(), enemyGuid) == guards.end())
                        {
                            RecordProperty("native_owned_opening_unexpected_spawn", enemy->GetSpawnId());
                            failed = true;
                            return true;
                        }
                    }
                    if (elapsed >= nextSample)
                    {
                        samples << elapsed << '\t' << guid.GetRawValue() << '\t' << player->GetHealth() << '\t'
                                << player->GetPower(POWER_MANA) << '\t' << player->IsInCombat() << '\t'
                                << player->GetPositionX() << '\t' << player->GetPositionY() << '\t'
                                << player->GetPositionZ() << '\t' << (report ? int(report->State) : -1) << '\t'
                                << int(geometry.State) << '\t' << geometry.Reason << '\t';
                        if (report)
                            for (auto const& member : report->Members)
                                if (member.Actor.Guid == guid.GetRawValue())
                                    for (auto const& issue : member.Report.Issues)
                                        samples << int(issue.Reason) << ':' << int(issue.State) << ',';
                        samples << '\t';
                        if (report)
                        {
                            samples << "aura=";
                            if (report->PartyAuraLifetimeMs)
                                samples << *report->PartyAuraLifetimeMs;
                            else
                                samples << '?';
                            samples << ";control=" << int(report->OpeningActorControl) << ";melee="
                                    << (report->NpcMeleeDoneTargets ? int(report->NpcMeleeDoneTargets->size()) : -1)
                                    << ";basic="
                                    << (report->NpcBasicMeleeTargets ? int(report->NpcBasicMeleeTargets->size()) : -1)
                                    << ";direct="
                                    << (report->NpcDirectSpellTargets ? int(report->NpcDirectSpellTargets->size()) : -1)
                                    << ";heals=" << (report->HealingTargets ? int(report->HealingTargets->size()) : -1)
                                    << ";mages="
                                    << (report->MageDamagePercentTargets ? int(report->MageDamagePercentTargets->size())
                                                                         : -1)
                                    << ";incoming=" << bool(report->OpeningDamageForecast) << ";weighted="
                                    << bool(report->OpeningDamageForecast &&
                                            report->OpeningDamageForecast->NominalCriticalWeightedStageWork)
                                    << ";support=" << bool(report->OpeningSupportForecast) << ";estimate="
                                    << (report->OpeningPartyEstimate ? int(report->OpeningPartyEstimate->State) : -1);
                            samples << ";route_planned=" << routePlanned << ";route_members=" << routeMembers
                                    << ";route_reason=" << routeDiagnostic.Reason
                                    << ";route_actor=" << routeDiagnostic.Actor
                                    << ";route_blocker=" << routeDiagnostic.Blocker
                                    << ";route_ground_reason=" << routeDiagnostic.Ground.Reason
                                    << ";route_ground_height=" << routeDiagnostic.Ground.ObservedHeight
                                    << ";route_ground_length=" << routeDiagnostic.Ground.Length
                                    << ";route_ground_start_rebased=" << routeDiagnostic.Ground.StartRebased;
                            for (auto value : routeDiagnostic.Ground.Destination)
                                samples << ";route_ground_destination=" << value;
                            for (auto value : routeDiagnostic.Ground.Previous)
                                samples << ";route_ground_previous=" << value;
                            for (auto value : routeDiagnostic.Ground.Point)
                                samples << ";route_ground_point=" << value;
                            samples << ";geometry_actor=" << geometry.DiagnosticActor
                                    << ";geometry_target=" << geometry.DiagnosticTarget
                                    << ";geometry_range=" << geometry.DiagnosticRange
                                    << ";geometry_distance=" << geometry.DiagnosticDistance;
                            samples << ";ground_reason=" << geometry.Ground.Reason
                                    << ";ground_type=" << geometry.Ground.PathType
                                    << ";ground_points=" << geometry.Ground.PointCount
                                    << ";ground_length=" << geometry.Ground.Length
                                    << ";ground_height=" << geometry.Ground.ObservedHeight
                                    << ";ground_start_rebased=" << geometry.Ground.StartRebased
                                    << ";ground_native_start=";
                            for (auto value : geometry.Ground.NativeStart)
                                samples << value << ',';
                            samples << ";ground_destination=";
                            for (auto value : geometry.Ground.Destination)
                                samples << value << ',';
                            samples << ";ground_previous=";
                            for (auto value : geometry.Ground.Previous)
                                samples << value << ',';
                            samples << ";ground_point=";
                            for (auto value : geometry.Ground.Point)
                                samples << value << ',';
                            if (report->OpeningPartyEstimate)
                                samples << ";horizon=" << report->OpeningPartyEstimate->HorizonMs
                                        << ";enemy_health=" << report->OpeningPartyEstimate->EnemyHealth
                                        << ";enemy_healing=" << report->OpeningPartyEstimate->PotentialEnemyHealing
                                        << ";required_damage=" << report->OpeningPartyEstimate->RequiredDamage;
                            if (report->OpeningPackSource)
                                for (auto const& npc : report->OpeningPackSource->Combat)
                                {
                                    samples << ";recovery=" << npc.Guid << '/';
                                    if (npc.SecondWind)
                                        samples << npc.SecondWind->Present << '/' << npc.SecondWind->MaximumHealPerTick
                                                << '/' << npc.SecondWind->MinimumPeriodMs;
                                    else
                                        samples << '?';
                                }
                            if (report->MageDamagePercentTargets)
                                for (auto const& fact : *report->MageDamagePercentTargets)
                                    if (fact.Caster.Guid == guid.GetRawValue() && fact.RequestedSpell == 116)
                                    {
                                        samples << ";frost=" << fact.LearnedSpell << '/' << fact.RecipientGuid << '/'
                                                << int(fact.InitialFrostboltTarget) << '/' << bool(fact.Percent) << '/'
                                                << bool(fact.NativePower) << '/' << bool(fact.Done[1]) << '/'
                                                << bool(fact.Taken[1]) << '/' << bool(fact.CastInput);
                                        if (fact.CastInput)
                                            samples << '/' << int(fact.CastInput->Availability) << '/'
                                                    << bool(fact.CastInput->SingleCastMana) << '/'
                                                    << bool(fact.CastInput->PendingMana) << '/'
                                                    << bool(fact.CastInput->StartDelayMs) << '/'
                                                    << bool(fact.CastInput->CastOccupancyMs) << '/'
                                                    << bool(fact.CastInput->GlobalCooldownMs);
                                    }
                        }
                        samples << ";auras=";
                        std::size_t visited = 0;
                        for (auto const& [spellId, application] : player->GetAppliedAuras())
                        {
                            if (++visited > 256)
                            {
                                samples << "limit";
                                break;
                            }
                            auto const* aura = application ? application->GetBase() : nullptr;
                            samples << spellId << ':' << (aura ? aura->GetDuration() : 0) << ',';
                        }
                        samples << '\n';
                    }
                }
                if (elapsed >= nextSample)
                {
                    nextSample = elapsed + 250;
                    samples.flush();
                }
                return deaths.size() == 2 && quiet;
            },
            std::chrono::seconds(240));
        _combatCapture->End();
        samples.flush();
        RecordProperty("native_owned_opening_current_ready_before_combat", readySeen ? 1 : 0);
        RecordProperty("native_owned_opening_owned_tank_contact_spline", contactSeen ? 1 : 0);
        RecordProperty("native_owned_opening_route_progress_before_contact", contactRouteSeen ? 1 : 0);
        RecordProperty("native_owned_opening_native_combat", combatSeen ? 1 : 0);
        RecordProperty("native_owned_opening_original_native_deaths", static_cast<int>(deaths.size()));
        RecordProperty("native_owned_opening_predicted_window_ms", predictedWindow);
        RecordProperty("native_owned_opening_actual_combat_window_ms",
                       combatAt ? std::chrono::duration_cast<std::chrono::milliseconds>(
                                      std::chrono::steady_clock::now() - *combatAt)
                                      .count()
                                : 0);
        for (std::size_t index = 0; index < guards.size(); ++index)
        {
            RecordProperty("native_owned_opening_guard_guid_" + std::to_string(index),
                           std::to_string(guards[index].GetRawValue()));
            RecordProperty("native_owned_opening_guard_spawn_" + std::to_string(index), spawns[index]);
        }
        for (std::size_t index = 0; index < _characters.size(); ++index)
            RecordProperty("native_owned_opening_actor_guid_" + std::to_string(index),
                           std::to_string(_characters[index].GetRawValue()));
        for (auto name : {"attacks", "casts", "damage", "heals", "movement", "post_arrival_placement",
                          "in_combat_resource_changes", "combat_or_threat_grants"})
            RecordProperty("native_owned_opening_supplied_" + std::string(name), 0);
        RecordProperty("native_owned_opening_full_dungeon_clear", 0);
        ASSERT_TRUE(complete && !failed) << DescribeNativeParty();
        ASSERT_TRUE(readySeen && contactSeen && combatSeen);
        ASSERT_EQ(deaths.size(), 2u);
        ASSERT_GT(predictedWindow, 0u);
        RecordProperty("native_owned_opening_completed", 1);
    }

    void CheckNativeWaterPreparation(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        ASSERT_TRUE(_waterCreations);
        std::set<std::uint64_t> supplied;
        std::set<std::uint64_t> nativeReceivers, suppliedFood, nativeFoodReceivers;
        auto complete = WaitUntil(
            [&]
            {
                if (!updateOwner())
                    return false;
                std::vector<NativeWaterCreation> observed;
                std::set<std::pair<std::uint64_t, std::uint64_t>> nativeCompletions;
                {
                    std::lock_guard lock(_waterCreations->Mutex);
                    if (_waterCreations->Overflow)
                        return false;
                    observed = _waterCreations->Items;
                    nativeCompletions = _waterCreations->NativeTradeCompletions;
                }
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || !player->IsAlive() || player->IsInCombat() || player->GetMapId() != 574 ||
                        !player->GetGroup() || player->GetGroup()->GetGUID() != _group ||
                        !IsPveActorClaimed(guid.GetRawValue()))
                        return false;
                    if (player->getClass() != CLASS_MAGE)
                        for (auto const& created : observed)
                            if (created.Map == 574 && created.Instance == player->GetInstanceId() &&
                                nativeCompletions.contains({created.Actor, created.SessionEpoch}) &&
                                nativeCompletions.contains(
                                    {guid.GetRawValue(), player->GetSession()->GetSessionEpoch()}))
                                if (auto* item = player->GetItemByGuid(ObjectGuid(created.ItemGuid));
                                    item && item->GetEntry() == created.Item && item->GetCount() &&
                                    item->GetOwnerGUID() == player->GetGUID())
                                {
                                    auto mask = GetPveRecoveryItemMask(*player, item->GetTemplate());
                                    if (player->getClass() == CLASS_PRIEST && (mask & 2))
                                        nativeReceivers.insert(guid.GetRawValue());
                                    if (mask & 1)
                                        nativeFoodReceivers.insert(guid.GetRawValue());
                                }
                    if (player->getClass() != CLASS_MAGE)
                        continue;
                    auto const* first = sSpellMgr->GetSpellInfo(5504);
                    std::set<std::uint32_t> nativeWaterItems;
                    std::size_t visited = 0;
                    for (auto const* spell = first ? first->GetFirstRankSpell() : nullptr; spell;
                         spell = spell->GetNextRankSpell())
                    {
                        if (++visited > 16)
                            return false;
                        if (player->HasActiveSpell(spell->Id))
                            for (auto const& effect : spell->Effects)
                                if (effect.Effect == SPELL_EFFECT_CREATE_ITEM && effect.ItemType)
                                    nativeWaterItems.insert(effect.ItemType);
                    }
                    std::set<std::uint32_t> nativeFoodItems;
                    auto const* foodFirst = sSpellMgr->GetSpellInfo(587);
                    visited = 0;
                    for (auto const* spell = foodFirst ? foodFirst->GetFirstRankSpell() : nullptr; spell;
                         spell = spell->GetNextRankSpell())
                    {
                        if (++visited > 16)
                            return false;
                        if (player->HasSpell(spell->Id))
                            for (auto const& effect : spell->Effects)
                                if (effect.Effect == SPELL_EFFECT_CREATE_ITEM && effect.ItemType)
                                    nativeFoodItems.insert(effect.ItemType);
                    }
                    if (HasPveUsableSupply(*player, PveRecoverySupplyKind::Food) &&
                        std::any_of(observed.begin(), observed.end(),
                                    [&](auto const& item)
                                    {
                                        return item.Actor == guid.GetRawValue() &&
                                               item.SessionEpoch == player->GetSession()->GetSessionEpoch() &&
                                               item.Map == 574 && item.Instance == player->GetInstanceId() &&
                                               item.Count > 0 && nativeFoodItems.contains(item.Item) &&
                                               player->GetItemCount(item.Item, false) > 0;
                                    }))
                        suppliedFood.insert(guid.GetRawValue());
                    if (HasPveUsableDrink(*player) &&
                        std::any_of(observed.begin(), observed.end(),
                                    [&](auto const& item)
                                    {
                                        return item.Actor == guid.GetRawValue() &&
                                               item.SessionEpoch == player->GetSession()->GetSessionEpoch() &&
                                               item.Map == 574 && item.Instance == player->GetInstanceId() &&
                                               item.Count > 0 && nativeWaterItems.contains(item.Item) &&
                                               player->GetItemCount(item.Item, false) > 0;
                                    }))
                        supplied.insert(guid.GetRawValue());
                }
                return supplied.size() == 3 && nativeReceivers.size() == 1 && suppliedFood.size() == 3 &&
                       nativeFoodReceivers.size() == 2;
            },
            std::chrono::seconds(30));
        RecordProperty("native_automatic_water_created_mages", static_cast<int>(supplied.size()));
        RecordProperty("native_automatic_water_trade_receivers", static_cast<int>(nativeReceivers.size()));
        RecordProperty("native_automatic_food_created_mages", static_cast<int>(suppliedFood.size()));
        RecordProperty("native_automatic_food_trade_receivers", static_cast<int>(nativeFoodReceivers.size()));
        RecordProperty("native_food_preparation_supplied_items", 0);
        RecordProperty("native_food_preparation_supplied_casts", 0);
        RecordProperty("native_food_trade_supplied_handshake", 0);
        RecordProperty("native_food_trade_supplied_inventory_transfer", 0);
        RecordProperty("native_water_trade_supplied_handshake", 0);
        RecordProperty("native_water_trade_supplied_inventory_transfer", 0);
        RecordProperty("native_water_preparation_supplied_items", 0);
        RecordProperty("native_water_preparation_supplied_mana", 0);
        RecordProperty("native_water_preparation_supplied_casts", 0);
        ASSERT_TRUE(complete) << DescribeNativeParty();
        ASSERT_EQ(supplied.size(), 3u);
        ASSERT_EQ(nativeReceivers.size(), 1u);
        ASSERT_EQ(suppliedFood.size(), 3u);
        ASSERT_EQ(nativeFoodReceivers.size(), 2u);
        if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE_NATIVE_GEAR"))
        {
            // Complete the original buff phase before supplying artificial damage. A late
            // original Fortitude must not move this separate recovery probe's maximum-health goal.
            auto* priest = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
            ASSERT_TRUE(priest);
            auto caster = priest->GetGUID();
            bool independentPreparation = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_DEFENSE_EPISODE");
            std::ofstream buffs("/pve-runtime/owned-party-defense-buffs.tsv");
            ASSERT_TRUE(buffs);
            buffs << "milliseconds\tactor\thealth\tmaximum_health\toriginal_fortitude\tcombat\n";
            auto buffsStarted = std::chrono::steady_clock::now();
            std::uint64_t nextBuffSample = 0;
            ASSERT_TRUE(WaitUntil(
                [&]
                {
                    if (!updateOwner())
                        return false;
                    auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                  std::chrono::steady_clock::now() - buffsStarted)
                                                                  .count());
                    bool sample = elapsed >= nextBuffSample;
                    if (sample)
                        nextBuffSample = elapsed + 1000;
                    bool ready = true;
                    for (auto guid : _characters)
                    {
                        auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                        if (!player || !player->IsAlive() || player->IsInCombat())
                            return false;
                        bool fortitude = player->GetAuraOfRankedSpell(1243, caster);
                        if (sample)
                            buffs << elapsed << '\t' << guid.GetRawValue() << '\t' << player->GetHealth() << '\t'
                                  << player->GetMaxHealth() << '\t' << fortitude << '\t' << player->IsInCombat()
                                  << '\n';
                        // Independent combat uses the existing separate90s initial resource window
                        // for full health. The original artificial-damage probe keeps full health here.
                        ready = ready && fortitude &&
                                (independentPreparation || player->GetHealth() == player->GetMaxHealth());
                    }
                    return ready;
                },
                std::chrono::seconds(60)))
                << DescribeNativeParty();
            RecordProperty("native_preparation_original_fortitude_actors", 5);
            RecordProperty("native_preparation_supplied_buff_casts", 0);
            if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_DEFENSE_EPISODE"))
            {
                auto* currentPriest = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
                ASSERT_TRUE(currentPriest);
                RecordProperty("native_owned_party_defense_independent_preparation", 1);
                RecordProperty("native_preparation_supplied_environment_damage", 0);
                ASSERT_NO_FATAL_FAILURE(
                    CheckNativeOwnedPartyResources(updateOwner, currentPriest->GetInstanceId(), false));
                return;  // The separate original damage/mana-drain probe remains unchanged in its own mode.
            }
        }
        auto nativeTrace = []()
        {
            std::ifstream log("/pve-runtime/logs/Playerbots.log");
            return std::string((std::istreambuf_iterator<char>(log)), std::istreambuf_iterator<char>());
        };
        auto restReceipt = "PvE owned rest completed actor=" + std::to_string(*nativeReceivers.begin()) + " resources=";
        std::optional<std::chrono::steady_clock::time_point> nativeDeficitAt, nativeRestCompletedAt;
        std::size_t beforeRest = 0;
        std::uint32_t minimumNativeManaPercent = 100;
        unsigned damageEpisodes = 0;
        std::ofstream recoverySamples("/pve-runtime/owned-preparation-recovery.tsv");
        ASSERT_TRUE(recoverySamples);
        recoverySamples
            << "milliseconds\tepisode\tactor\thealth\tmaximum_health\tmana\tmaximum_mana\tcast\tfood\tx\ty\tz\n";
        auto recoveryStarted = std::chrono::steady_clock::now();
        std::uint64_t nextRecoverySample = 0;
        auto observeNativeRecovery = [&]
        {
            auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                          std::chrono::steady_clock::now() - recoveryStarted)
                                                          .count());
            if (elapsed >= nextRecoverySample)
            {
                nextRecoverySample = elapsed + 1000;
                for (auto guid : _characters)
                    if (auto* patient = ObjectAccessor::FindConnectedPlayer(guid))
                    {
                        auto* cast = patient->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                        recoverySamples << elapsed << '\t' << damageEpisodes << '\t' << guid.GetRawValue() << '\t'
                                        << patient->GetHealth() << '\t' << patient->GetMaxHealth() << '\t'
                                        << patient->GetPower(POWER_MANA) << '\t' << patient->GetMaxPower(POWER_MANA)
                                        << '\t' << (cast ? cast->m_spellInfo->Id : 0) << '\t'
                                        << patient->HasAuraType(SPELL_AURA_MOD_REGEN) << '\t' << patient->GetPositionX()
                                        << '\t' << patient->GetPositionY() << '\t' << patient->GetPositionZ() << '\n';
                    }
            }
            auto* current = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
            if (!current || !current->IsAlive() || current->IsInCombat() || !current->GetMaxPower(POWER_MANA))
                return false;
            auto mana = std::uint64_t(current->GetPower(POWER_MANA)) * 100;
            auto maximum = std::uint64_t(current->GetMaxPower(POWER_MANA));
            minimumNativeManaPercent = std::min(minimumNativeManaPercent, static_cast<std::uint32_t>(mana / maximum));
            if (!nativeDeficitAt && mana < maximum * 65)
            {
                nativeDeficitAt = std::chrono::steady_clock::now();
                beforeRest = nativeTrace().size();  // A prior completed rest cannot satisfy this new deficit.
            }
            if (nativeDeficitAt && !nativeRestCompletedAt)
            {
                auto trace = nativeTrace();
                if (trace.size() >= beforeRest && trace.find(restReceipt, beforeRest) != std::string::npos)
                    nativeRestCompletedAt = std::chrono::steady_clock::now();
            }
            return true;
        };
        auto* healer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
        auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
        ASSERT_TRUE(healer && tank && healer->GetMaxPower(POWER_MANA) && tank->GetMaxHealth() > 2);
        std::vector<ObjectGuid> patients;
        for (auto guid : _characters)
            if (guid.GetRawValue() != *nativeReceivers.begin())
                patients.push_back(guid);
        ASSERT_EQ(patients.size(), 4u);
        // Controlled nonlethal party-wide environment input only. Healing, mana expenditure
        // and item use remain native AI decisions; no spell or resource change is supplied.
        while (damageEpisodes < 8)
        {
            healer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
            tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
            ASSERT_TRUE(healer && tank && healer->GetMaxPower(POWER_MANA));
            ASSERT_TRUE(observeNativeRecovery());
            if (damageEpisodes && nativeDeficitAt)
                break;
            ASSERT_TRUE(updateOwner());
            ASSERT_TRUE(tank->IsAlive() && healer->IsAlive() && !tank->IsInCombat() && !healer->IsInCombat());
            for (auto patientGuid : patients)
            {
                auto* patient = ObjectAccessor::FindConnectedPlayer(patientGuid);
                ASSERT_TRUE(patient && patient->IsAlive() && !patient->IsInCombat() && patient->GetHealth() > 1);
                auto damage = std::min(patient->GetHealth() - 1,
                                       static_cast<std::uint32_t>(std::uint64_t(patient->GetMaxHealth()) * 7 / 10));
                ASSERT_GT(damage, 0u);
                patient->EnvironmentalDamage(DAMAGE_FALL, damage);
            }
            ++damageEpisodes;
            ASSERT_TRUE(WaitUntil(
                [&]
                {
                    if (!updateOwner())
                        return false;
                    if (!observeNativeRecovery())
                        return false;
                    auto* currentTank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                    auto* currentHealer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
                    return currentTank && currentHealer && currentTank->IsAlive() && currentHealer->IsAlive() &&
                           std::all_of(patients.begin(), patients.end(),
                                       [&](auto patientGuid)
                                       {
                                           auto* patient = ObjectAccessor::FindConnectedPlayer(patientGuid);
                                           return patient && patient->IsAlive() &&
                                                  patient->GetHealth() == patient->GetMaxHealth();
                                       });
                },
                std::chrono::seconds(45)))
                << "The real healer AI must restore actual controlled party damage; " << DescribeNativeParty();
        }
        healer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(*nativeReceivers.begin()));
        ASSERT_TRUE(healer);
        RecordProperty("native_recovery_controlled_damage_episodes", damageEpisodes);
        RecordProperty("native_recovery_controlled_damage_patients", static_cast<int>(patients.size()));
        RecordProperty("native_recovery_supplied_heals", 0);
        RecordProperty("native_recovery_supplied_mana_changes", 0);
        ASSERT_GT(damageEpisodes, 0u);
        ASSERT_TRUE(nativeDeficitAt)
            << "Native healing must actually spend mana below65%, even if it recovers before patients finish";
        RecordProperty("native_recovery_minimum_observed_mana_percent", minimumNativeManaPercent);
        auto recoveryDeadline = *nativeDeficitAt + std::chrono::seconds(30);
        while (!nativeRestCompletedAt && std::chrono::steady_clock::now() < recoveryDeadline)
        {
            ASSERT_TRUE(updateOwner());
            Tick();
            ASSERT_TRUE(observeNativeRecovery());
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        ASSERT_TRUE(nativeRestCompletedAt) << "The actual priest must finish its own native rest after the observed "
                                              "deficit, without a supplied delay reset";
        ASSERT_LE(*nativeRestCompletedAt - *nativeDeficitAt, std::chrono::seconds(30));
        RecordProperty(
            "native_recovery_rest_milliseconds_after_deficit",
            std::chrono::duration_cast<std::chrono::milliseconds>(*nativeRestCompletedAt - *nativeDeficitAt).count());
        RecordProperty("native_owned_rest_wake_observed", 1);
    }

    void CheckNativeOwnedPartyCombat(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        struct Source
        {
            ObjectGuid Guid;
            std::uint32_t Spawn = 0;
            std::uint32_t Entry = 0;
        } source;
        std::uint32_t instance = 0;
        std::ofstream selection("/pve-runtime/owned-party-defense-selection.tsv");
        ASSERT_TRUE(selection);
        selection << "milliseconds\ttank_x\ttank_y\ttank_z\tspawn\tentry\tdistance\thealth\tnpc_z\tlos\tpath_"
                     "type\tpath_length\tpath\n";
        auto selectionStarted = std::chrono::steady_clock::now();
        std::uint64_t nextSelectionSample = 0;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!updateOwner())
                    return false;
                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                auto* map = tank ? tank->FindMap() : nullptr;
                if (!tank || !map || map->GetId() != 574 || !map->GetInstanceId() || !tank->IsAlive())
                    return false;
                instance = map->GetInstanceId();
                auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                              std::chrono::steady_clock::now() - selectionStarted)
                                                              .count());
                bool sampleSelection = elapsed >= nextSelectionSample;
                if (sampleSelection)
                    nextSelectionSample = elapsed + 1000;
                // Native quiet staging varies within one6m living-route step. This supplied
                // enemy-engagement scene uses the40m nearby envelope plus that step; the exact
                // original enemy still needs LOS and a complete native chase corridor <=60m.
                // No player movement or initial-pull authority is supplied.
                float nearest = 46.0f;
                std::size_t visited = 0;
                Source candidate;
                for (auto const& [spawn, creature] : map->GetCreatureBySpawnIdStore())
                {
                    if (++visited > 4096)
                        return false;
                    auto const* data = creature ? creature->GetCreatureData() : nullptr;
                    if (!creature || !data || !data->dbData || data->mapid != 574 || !spawn ||
                        creature->GetSpawnId() != spawn || sObjectMgr->GetCreatureData(spawn) != data ||
                        creature->FindMap() != map || !creature->IsInWorld() || !creature->IsAlive() ||
                        creature->IsControlledByPlayer() || !creature->AI() ||
                        creature->GetReactState() == REACT_PASSIVE || !creature->InSamePhase(tank) ||
                        !creature->isTargetableForAttack() || !creature->IsHostileTo(tank) ||
                        !tank->IsValidAttackTarget(creature) || !creature->AI()->CanAIAttack(tank))
                        continue;
                    float distance = tank->GetExactDist(creature);
                    bool los = tank->IsWithinLOSInMap(creature);
                    // This scene supplies the enemy's engagement, so validate the original enemy's
                    // native chase corridor. A player route is not issued or authorized by this fixture.
                    bool reachable = false;
                    std::uint32_t pathType = 0;
                    float pathLength = 0;
                    if (distance < nearest && creature->GetHealth() >= 5000 && los &&
                        (!creature->IsInCombat() || creature->IsEngagedBy(tank)))
                    {
                        PathGenerator path(creature);
                        path.SetPathLengthLimit(60.0f);
                        bool calculated =
                            path.CalculatePath(tank->GetPositionX(), tank->GetPositionY(), tank->GetPositionZ(), false);
                        pathType = path.GetPathType();
                        auto const& points = path.GetPath();
                        if (calculated && pathType == PATHFIND_NORMAL && points.size() >= 2 && points.size() <= 32)
                        {
                            auto previous = std::array{creature->GetPositionX(), creature->GetPositionY(),
                                                       creature->GetPositionZ()};
                            bool valid = true;
                            for (auto const& point : points)
                            {
                                valid = valid && Acore::IsValidMapCoord(point.x, point.y, point.z);
                                pathLength +=
                                    std::hypot(point.x - previous[0], point.y - previous[1], point.z - previous[2]);
                                previous = {point.x, point.y, point.z};
                            }
                            auto const& end = path.GetActualEndPosition();
                            reachable = valid && std::isfinite(pathLength) && pathLength <= 60.0f &&
                                        tank->GetExactDist(end.x, end.y, end.z) <= 1.0f;
                        }
                    }
                    if (sampleSelection && distance <= 120.0f)
                        selection << elapsed << '\t' << tank->GetPositionX() << '\t' << tank->GetPositionY() << '\t'
                                  << tank->GetPositionZ() << '\t' << spawn << '\t' << creature->GetEntry() << '\t'
                                  << distance << '\t' << creature->GetHealth() << '\t' << creature->GetPositionZ()
                                  << '\t' << los << '\t' << pathType << '\t' << pathLength << '\t' << reachable << '\n';
                    if (reachable && distance < nearest)
                    {
                        nearest = distance;
                        candidate = {creature->GetGUID(), creature->GetSpawnId(), creature->GetEntry()};
                    }
                }
                if (!candidate.Guid)
                    return false;
                source = candidate;
                return true;
            },
            std::chrono::seconds(60)))
            << "The ordinary quiet route must expose an actual nearby original hostile; no far pull or placement; "
            << DescribeNativeParty();
        auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
        auto* observer = ObjectAccessor::FindConnectedPlayer(_characters[2]);
        auto* map = sMapMgr->FindMap(574, instance);
        auto* enemy = map ? map->GetCreature(source.Guid) : nullptr;
        ASSERT_TRUE(tank && observer && enemy && enemy->AI());
        ASSERT_EQ(enemy->GetSpawnId(), source.Spawn);
        ASSERT_EQ(enemy->GetEntry(), source.Entry);
        ASSERT_TRUE(enemy->IsAlive() && tank->IsAlive() && observer->IsAlive());
        RecordProperty("native_owned_party_defense_selection_radius", 46);
        RecordProperty("native_owned_party_defense_supplied_engagement_distance",
                       std::to_string(tank->GetExactDist(enemy)));
        auto startingHealth = enemy->GetHealth();
        auto started = std::chrono::steady_clock::now();
        ASSERT_TRUE(_combatCapture);
        ASSERT_TRUE(
            _combatCapture->Begin("/pve-runtime/owned-party-defense-packets.tsv", _characters.front(), started));
        enemy->AI()->AttackStart(tank);  // Explicit original nearby enemy engagement; not autonomous pull success.
        ASSERT_TRUE(enemy->IsEngagedBy(tank));
        observer->CombatStop();  // Explicit threat-loss input; normal AI must recover its own combat participation.
        ASSERT_FALSE(observer->IsInCombat());
        bool damaged = false, dead = false, failed = false, rejoined = false;
        bool wholeEpisode = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE_NATIVE_GEAR");
        std::map<ObjectGuid, Source> engagedSources{{source.Guid, source}};
        std::set<ObjectGuid> nativeDeaths;
        bool episodeQuiet = false;
        std::ofstream sourceSamples("/pve-runtime/owned-party-defense-sources.tsv");
        ASSERT_TRUE(sourceSamples);
        sourceSamples << "milliseconds\tguid\tspawn\tentry\thealth\talive\tdeath_observed\n";
        std::ofstream samples("/pve-runtime/owned-party-defense-combat.tsv");
        ASSERT_TRUE(samples);
        samples << "milliseconds\tenemy_health\tactor\thealth\tmana\tcombat\tvictim\tselected\n";
        std::uint64_t nextSample = 0;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!updateOwner())
                {
                    failed = true;
                    return true;
                }
                auto* currentMap = sMapMgr->FindMap(574, instance);
                auto* current = currentMap ? currentMap->GetCreature(source.Guid) : nullptr;
                if (!current || current->GetSpawnId() != source.Spawn || current->GetEntry() != source.Entry)
                {
                    failed = true;
                    return true;
                }
                damaged = damaged || current->GetHealth() < startingHealth;
                dead = !current->IsAlive();
                auto elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                episodeQuiet = true;
                for (auto guid : _characters)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                    if (!player || !player->IsAlive() || player->GetMapId() != 574 ||
                        player->GetInstanceId() != instance)
                    {
                        failed = true;
                        return true;
                    }
                    auto const& threatened = player->GetThreatMgr().GetThreatenedByMeList();
                    episodeQuiet = episodeQuiet && !player->IsInCombat() && threatened.empty();
                    if (wholeEpisode)
                    {
                        if (threatened.size() > 32)
                        {
                            failed = true;
                            return true;
                        }
                        for (auto const& [enemyGuid, reference] : threatened)
                        {
                            auto* unit = reference ? reference->GetOwner() : nullptr;
                            auto* creature = unit ? unit->ToCreature() : nullptr;
                            auto const* data = creature ? creature->GetCreatureData() : nullptr;
                            if (!creature || creature->IsControlledByPlayer() || !data || !data->dbData ||
                                data->mapid != 574 || creature->FindMap() != currentMap ||
                                !creature->IsEngagedBy(player))
                                continue;
                            if (creature->GetGUID() != enemyGuid || !creature->GetSpawnId() ||
                                sObjectMgr->GetCreatureData(creature->GetSpawnId()) != data)
                            {
                                failed = true;
                                return true;
                            }
                            auto [found, inserted] = engagedSources.emplace(
                                enemyGuid, Source{enemyGuid, creature->GetSpawnId(), creature->GetEntry()});
                            if (engagedSources.size() > 16 || found->second.Spawn != creature->GetSpawnId() ||
                                found->second.Entry != creature->GetEntry())
                            {
                                failed = true;
                                return true;
                            }
                        }
                    }
                    if (guid == _characters[2] && player->IsInCombat() &&
                        (player->GetVictim() == current || player->GetTarget() == source.Guid))
                        rejoined = true;
                    if (elapsed >= nextSample)
                        samples << elapsed << '\t' << current->GetHealth() << '\t' << guid.GetRawValue() << '\t'
                                << player->GetHealth() << '\t' << player->GetPower(POWER_MANA) << '\t'
                                << player->IsInCombat() << '\t'
                                << (player->GetVictim() ? player->GetVictim()->GetGUID().GetRawValue() : 0) << '\t'
                                << player->GetTarget().GetRawValue() << '\n';
                }
                if (wholeEpisode)
                    for (auto const& [guid, observed] : engagedSources)
                    {
                        auto* creature = currentMap->GetCreature(guid);
                        if (!creature)
                        {
                            if (!nativeDeaths.contains(guid))
                            {
                                failed = true;
                                return true;
                            }
                            continue;  // A previously observed native corpse may despawn normally.
                        }
                        if (creature->GetSpawnId() != observed.Spawn || creature->GetEntry() != observed.Entry)
                        {
                            failed = true;
                            return true;
                        }
                        if (creature->IsAlive())
                            nativeDeaths.erase(guid);
                        else
                            nativeDeaths.insert(guid);
                        if (elapsed >= nextSample)
                            sourceSamples << elapsed << '\t' << guid.GetRawValue() << '\t' << observed.Spawn << '\t'
                                          << observed.Entry << '\t' << creature->GetHealth() << '\t'
                                          << creature->IsAlive() << '\t' << nativeDeaths.contains(guid) << '\n';
                    }
                if (elapsed >= nextSample)
                    nextSample = elapsed + 200;
                return dead && (!wholeEpisode || (episodeQuiet && nativeDeaths.size() == engagedSources.size()));
            },
            std::chrono::seconds(90)))
            << DescribeNativeParty();
        ASSERT_FALSE(failed) << DescribeNativeParty();
        ASSERT_TRUE(dead && damaged && rejoined) << DescribeNativeParty();
        if (wholeEpisode)
        {
            ASSERT_GE(engagedSources.size(), 2u);
            ASSERT_EQ(nativeDeaths.size(), engagedSources.size());
            ASSERT_TRUE(episodeQuiet);
            RecordProperty("native_owned_party_defense_original_sources", static_cast<int>(engagedSources.size()));
            RecordProperty("native_owned_party_defense_original_native_deaths", static_cast<int>(nativeDeaths.size()));
            RecordProperty("native_owned_party_defense_all_combat_ended", 1);
            ASSERT_NO_FATAL_FAILURE(CheckNativeOwnedPartyResources(updateOwner, instance, true));
        }
        _combatCapture->End();
        RecordProperty("native_owned_party_defense_completed", 1);
        RecordProperty("native_owned_party_defense_target_guid", std::to_string(source.Guid.GetRawValue()));
        RecordProperty("native_owned_party_defense_target_spawn", source.Spawn);
        RecordProperty("native_owned_party_defense_observer_guid", std::to_string(_characters[2].GetRawValue()));
        for (std::size_t index = 0; index < _characters.size(); ++index)
            RecordProperty("native_owned_party_defense_actor_guid_" + std::to_string(index),
                           std::to_string(_characters[index].GetRawValue()));
        for (std::size_t index = 2; index < _characters.size(); ++index)
            RecordProperty("native_owned_party_defense_dps_guid_" + std::to_string(index - 2),
                           std::to_string(_characters[index].GetRawValue()));
        RecordProperty("native_owned_party_defense_observer_rejoined", rejoined ? 1 : 0);
        RecordProperty("native_owned_party_defense_target_native_death", dead ? 1 : 0);
        bool factoryEquipment = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_PARTY_DEFENSE_NATIVE_GEAR");
        RecordProperty("native_owned_party_defense_supplied_initial_native_equipment",
                       factoryEquipment || _basicShieldSupplied || _basicMainHandSupplied ? 1 : 0);
        RecordProperty("native_owned_party_defense_supplied_native_factory_equipment", factoryEquipment ? 1 : 0);
        RecordProperty("native_owned_party_defense_supplied_basic_shield", _basicShieldSupplied ? 1 : 0);
        RecordProperty("native_owned_party_defense_supplied_basic_mainhand", _basicMainHandSupplied ? 1 : 0);
        RecordProperty("native_owned_party_defense_supplied_enemy_engagement", 1);
        RecordProperty("native_owned_party_defense_supplied_observer_combat_stop", 1);
        RecordProperty("native_owned_party_defense_supplied_observer_attacks", 0);
        RecordProperty("native_owned_party_defense_supplied_casts", 0);
        RecordProperty("native_owned_party_defense_supplied_damage", 0);
        RecordProperty("native_owned_party_defense_supplied_heals", 0);
        RecordProperty("native_owned_party_defense_supplied_resource_changes", 0);
    }

    void CheckNativeOwnedPartyResources(std::function<bool()> const& updateOwner, std::uint32_t instance,
                                        bool afterCombat)
    {
        std::string prefix =
            afterCombat ? "native_owned_party_defense_postcombat_" : "native_owned_party_defense_initial_";
        std::ofstream samples(afterCombat ? "/pve-runtime/owned-party-defense-aftermath.tsv"
                                          : "/pve-runtime/owned-party-defense-initial-resources.tsv");
        ASSERT_TRUE(samples);
        samples << "milliseconds\tactor\thealth\tmaximum_health\tmana\tmaximum_mana\tcombat\n";
        auto started = std::chrono::steady_clock::now();
        std::uint64_t nextSample = 0;
        bool invalid = false;
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                if (!updateOwner())
                {
                    invalid = true;
                    return true;
                }
                bool ready = true;
                auto elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count());
                for (std::size_t index = 0; index < _characters.size(); ++index)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                    if (!player || !player->IsAlive() || player->GetMapId() != 574 ||
                        player->GetInstanceId() != instance || player->IsBeingTeleported() || player->IsInCombat())
                    {
                        invalid = true;
                        return true;
                    }
                    auto health = std::uint64_t(player->GetHealth()) * 100;
                    auto healthMaximum = std::uint64_t(player->GetMaxHealth());
                    auto mana = std::uint64_t(player->GetPower(POWER_MANA)) * 100;
                    auto manaMaximum = std::uint64_t(player->GetMaxPower(POWER_MANA));
                    auto healthTarget = afterCombat ? (index < 2 ? 90u : 80u) : 100u;
                    ready = ready && healthMaximum && health >= healthMaximum * healthTarget &&
                            (!index || (manaMaximum && mana >= manaMaximum * (index == 1 ? 70u : 40u)));
                    if (elapsed >= nextSample)
                        samples << elapsed << '\t' << player->GetGUID().GetRawValue() << '\t' << player->GetHealth()
                                << '\t' << player->GetMaxHealth() << '\t' << player->GetPower(POWER_MANA) << '\t'
                                << player->GetMaxPower(POWER_MANA) << '\t' << player->IsInCombat() << '\n';
                }
                if (elapsed >= nextSample)
                    nextSample = elapsed + 200;
                return ready;
            },
            std::chrono::seconds(90)))
            << DescribeNativeParty();
        ASSERT_FALSE(invalid) << DescribeNativeParty();
        RecordProperty(prefix + "resources_observed", 1);
        RecordProperty(prefix + "full_health_target", afterCombat ? 0 : 1);
        RecordProperty(prefix + "milliseconds", static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                     std::chrono::steady_clock::now() - started)
                                                                     .count()));
        RecordProperty(prefix + "supplied_heals", 0);
        RecordProperty(prefix + "supplied_resource_changes", 0);
        // Resource thresholds only; profile capacity and pull authorization remain unestablished.
    }

    void CheckNativeRouteApproach(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        ASSERT_TRUE(sPlayerbotAIConfig.AutonomousPveEnabled);
        std::set<std::uint64_t> moved;
        std::set<std::uint64_t> nativeSplines;
        float maximumAdvanceWhileWaiting = 0;
        auto started = std::chrono::steady_clock::now();
        auto deadline = started + std::chrono::seconds(60);
        std::uint32_t originalInstance = 0;
        std::array<float, 3> entry{};
        do
        {
            ASSERT_TRUE(updateOwner()) << DescribeNativeParty();
            Tick();
            auto* leader = ObjectAccessor::FindConnectedPlayer(_characters.front());
            ASSERT_TRUE(leader && leader->GetGroup() && leader->GetMapId() == 574);
            if (!originalInstance)
            {
                originalInstance = leader->GetInstanceId();
                auto frame =
                    PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, originalInstance, MonotonicNow());
                ASSERT_TRUE(frame && frame->Entrance);
                auto const& position = frame->Entrance->Position;
                entry = {position[0], position[1], position[2]};
            }
            float leadingDistance = 0;
            for (auto guid : _characters)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                ASSERT_TRUE(player && player->IsAlive() && !player->IsInCombat() && !player->IsGameMaster());
                ASSERT_EQ(player->GetMapId(), 574u);
                ASSERT_EQ(player->GetInstanceId(), originalInstance);
                ASSERT_EQ(player->GetGroup()->GetGUID(), _group);
                ASSERT_TRUE(IsPveActorClaimed(guid.GetRawValue()));
                auto distance = player->GetExactDist(entry[0], entry[1], entry[2]);
                leadingDistance = std::max(leadingDistance, distance);
                if (distance > 4.5f)
                    moved.insert(guid.GetRawValue());
                if (player->movespline && !player->movespline->Finalized())
                    nativeSplines.insert(guid.GetRawValue());
            }
            if (moved.size() != 5)
            {
                maximumAdvanceWhileWaiting = std::max(maximumAdvanceWhileWaiting, leadingDistance);
                ASSERT_LE(leadingDistance, 13.0f)
                    << "The initial native6-unit cohort step must survive pending-task expiry and rest waits";
            }
        } while ((moved.size() != 5 || nativeSplines.size() != 5) && std::chrono::steady_clock::now() < deadline);
        std::ostringstream diagnostics;
        auto frame = PveRunMapStore::Instance().Read(_group.GetRawValue(), 574, originalInstance, MonotonicNow());
        diagnostics << "frame=" << bool(frame);
        if (frame)
        {
            auto* leader = ObjectAccessor::FindConnectedPlayer(_characters.front());
            auto* map = leader ? leader->FindMap() : nullptr;
            if (map)
            {
                auto muster = ObservePveEntranceMuster(*map, *frame);
                PveRouteApproachDiagnostic issue;
                auto route = ObservePveRouteApproach(*map, *frame, std::nullopt, &issue);
                auto report = ObservePveRunMapReadiness(*map, *frame, MonotonicNow());
                diagnostics << ";muster=" << bool(muster) << ";muster_demands=" << (muster ? muster->Members.size() : 0)
                            << ";route=" << bool(route) << ";route_reason=" << issue.Reason
                            << ";route_actor=" << issue.Actor << ";blocker=" << issue.Blocker
                            << ";report=" << bool(report);
                if (auto* creature = issue.Blocker ? map->GetCreature(ObjectGuid(issue.Blocker)) : nullptr)
                    diagnostics << ";blocker_entry=" << creature->GetEntry() << ",spawn=" << creature->GetSpawnId()
                                << ",xyz=" << creature->GetPositionX() << "," << creature->GetPositionY() << ","
                                << creature->GetPositionZ() << ",react=" << int(creature->GetReactState())
                                << ",immune_pc=" << creature->IsImmuneToPC() << ",civilian=" << creature->IsCivilian()
                                << ",aggro=" << creature->GetAggroRange(leader)
                                << ",attack_distance=" << creature->GetAttackDistance(leader)
                                << ",speed=" << creature->GetSpeed(MOVE_RUN);
                if (report)
                {
                    RecordProperty("native_route_approach_pull_ready", report->State == Readiness::Ready ? 1 : 0);
                    EXPECT_NE(report->State, Readiness::Ready);  // Movement never supplies missing pull capacity.
                    int openingActions = 0;
                    for (auto guid : _characters)
                    {
                        auto* member = ObjectAccessor::FindConnectedPlayer(guid);
                        auto* ai = member ? sPlayerbotsMgr.GetLifecycleAI(member) : nullptr;
                        ASSERT_TRUE(ai);
                        auto* action = ai->GetAiObjectContext()->GetAction("pve opening pull");
                        ASSERT_TRUE(dynamic_cast<PveOpeningPullAction*>(action));
                        EXPECT_FALSE(action->isUseful());
                        EXPECT_FALSE(action->isPossible());
                        EXPECT_FALSE(action->Execute(Event()));
                        ++openingActions;
                    }
                    RecordProperty("native_route_approach_opening_actions_rejected", openingActions);
                    EXPECT_EQ(report->OpeningPack.State, PveObjectiveState::Pending);
                    EXPECT_EQ(report->OpeningPack.Goal, PveUkEntryGuardGoal);
                    EXPECT_FALSE(report->OpeningPack.InProgress);
                    ASSERT_TRUE(report->OpeningPackSource);
                    EXPECT_EQ(report->OpeningPackSource->Anchors.size(), 2u);
                    EXPECT_TRUE(report->OpeningPackSource->Engaged.empty());
                    RecordProperty("native_route_approach_opening_goal", report->OpeningPack.Goal);
                    RecordProperty("native_route_approach_opening_guards",
                                   static_cast<int>(report->OpeningPackSource->Anchors.size()));
                    diagnostics << ";cohesion=" << int(report->Cohesion) << ";packs=" << int(report->OrderedPacks.State)
                                << ":" << report->OrderedPacks.Goal << ";anchors=" << report->OrderedPackAnchors.size()
                                << ";respawns=" << report->OrderedPackRespawns.size();
                }
            }
        }
        for (auto guid : _characters)
            if (auto* player = ObjectAccessor::FindConnectedPlayer(guid))
                diagnostics << ";actor=" << guid.GetRawValue() << ",xyz=" << player->GetPositionX() << ","
                            << player->GetPositionY() << "," << player->GetPositionZ()
                            << ",entry_dist=" << player->GetExactDist(entry[0], entry[1], entry[2])
                            << ",hp=" << player->GetHealth() << "/" << player->GetMaxHealth()
                            << ",mp=" << player->GetPower(POWER_MANA) << "/" << player->GetMaxPower(POWER_MANA)
                            << ",entry_clearance=" << int(ObservePveMusterClearance(*player, entry));
        RecordProperty("native_route_approach_diagnostics", diagnostics.str());
        RecordProperty("native_route_approach_moved_actors", static_cast<int>(moved.size()));
        RecordProperty("native_route_approach_max_advance_while_waiting", std::to_string(maximumAdvanceWhileWaiting));
        RecordProperty("native_route_approach_native_spline_actors", static_cast<int>(nativeSplines.size()));
        RecordProperty("native_route_approach_original_instance", originalInstance);
        RecordProperty("native_route_approach_supplied_movement", 0);
        RecordProperty("native_route_approach_supplied_post_arrival_placement", 0);
        RecordProperty("native_route_approach_supplied_support_pause", 0);
        RecordProperty("native_route_approach_supplied_ai_delay", 0);
        RecordProperty("native_route_approach_new_pulls", 0);
        ASSERT_EQ(moved.size(), 5u) << diagnostics.str() << DescribeNativeParty();
        ASSERT_EQ(nativeSplines.size(), 5u) << DescribeNativeParty();
        EXPECT_TRUE(updateOwner());
    }

    void CheckNativeOwnedPartyWipe(std::function<bool()> const& updateOwner)
    {
        using namespace PlayerbotPve;
        ASSERT_TRUE(updateOwner && updateOwner());
        ASSERT_EQ(_characters.size(), 5u);
        uint32 instance = 0;
        std::set<std::uint64_t> deaths;
        struct RestoreRandomActivities
        {
            float Value = sPlayerbotAIConfig.RandomChangeMultiplier;
            ~RestoreRandomActivities() { sPlayerbotAIConfig.RandomChangeMultiplier = Value; }
        } restore;
        sPlayerbotAIConfig.RandomChangeMultiplier = 0;
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
            ASSERT_TRUE(player && ai && player->IsInWorld() && player->IsAlive());
            ASSERT_EQ(player->GetMapId(), 574u);
            ASSERT_TRUE(player->GetGroup());
            ASSERT_EQ(player->GetGroup()->GetGUID(), _group);
            ASSERT_FALSE(player->IsInCombat());
            ASSERT_FALSE(ai->GetSupportState().IsPaused());
            ASSERT_TRUE(IsPveActorClaimed(guid.GetRawValue()));
            if (!instance)
                instance = player->GetInstanceId();
            ASSERT_EQ(player->GetInstanceId(), instance);
        }
        ASSERT_NE(instance, 0u);
        bool const stall = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_TRANSFER_STALL") ||
                           std::getenv("PLAYERBOTS_NATIVE_CORPSE_TRANSFER_STALL");
        ASSERT_TRUE(_corpseWorldportDelay);
        struct DisarmTransferDelay
        {
            std::shared_ptr<NativeCorpseWorldportDelay> Delay;
            ~DisarmTransferDelay() { Delay->Actor.store(0, std::memory_order_release); }
        } disarm{_corpseWorldportDelay};
        ASSERT_EQ(_corpseWorldportDelay->Milliseconds.load(), 0u);
        if (stall)
            _corpseWorldportDelay->Actor.store(_characters[2].GetRawValue(), std::memory_order_release);
        auto const started = std::chrono::steady_clock::now();
        // Controlled damage input only. All five ordinary AIs, native death transitions,
        // release decisions and corpse-return issuers remain active without scheduling delays.
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            player->EnvironmentalDamage(DAMAGE_FALL, player->GetHealth());
            ASSERT_FALSE(player->IsAlive());
            auto origin = ReadPveDeathOrigin(*sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(origin && origin->Instance == instance && origin->Map == 574);
            ASSERT_TRUE(deaths.insert(origin->NativeDeathEpoch).second);
        }
        std::array<bool, 5> ghost{}, moved{}, returned{};
        std::array<Position, 5> grave{};
        std::size_t maximumGhosts = 0, partialHealthArrivals = 0;
        auto const completed = WaitUntil(
            [&]
            {
                if (!updateOwner())
                    return false;
                std::size_t ghosts = 0;
                for (std::size_t index = 0; index < _characters.size(); ++index)
                {
                    auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                    if (!player || !player->IsInWorld() || player->IsBeingTeleported())
                        continue;
                    if (!player->IsAlive() && player->HasPlayerFlag(PLAYER_FLAGS_GHOST) && player->GetMapId() == 571)
                    {
                        ++ghosts;
                        if (!ghost[index])
                            grave[index] = player->GetPosition();
                        ghost[index] = true;
                        moved[index] = moved[index] || player->GetExactDist(grave[index]) > 10.0f;
                    }
                    if (!returned[index] && ghost[index] && player->IsAlive() && player->GetMapId() == 574 &&
                        player->GetInstanceId() == instance && !player->HasCorpse())
                    {
                        returned[index] = true;
                        partialHealthArrivals += player->GetHealth() < player->GetMaxHealth();
                    }
                }
                maximumGhosts = std::max(maximumGhosts, ghosts);
                return std::all_of(returned.begin(), returned.end(), [](bool value) { return value; });
            },
            std::chrono::seconds(150));
        auto const stallMilliseconds = _corpseWorldportDelay->Milliseconds.load(std::memory_order_acquire);
        RecordProperty("native_corpse_return_transfer_stall_ms", stallMilliseconds);
        if (stall)
            EXPECT_GE(stallMilliseconds, 11000u);
        ASSERT_TRUE(completed) << DescribeNativeParty();
        EXPECT_EQ(deaths.size(), 5u);
        EXPECT_GE(maximumGhosts, 2u);
        EXPECT_GE(partialHealthArrivals, 1u);  // Ordinary party healing after arrival is allowed.
        EXPECT_TRUE(std::all_of(ghost.begin(), ghost.end(), [](bool value) { return value; }));
        EXPECT_TRUE(std::all_of(moved.begin(), moved.end(), [](bool value) { return value; }));
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = player ? sPlayerbotsMgr.GetLifecycleAI(player) : nullptr;
            ASSERT_TRUE(player && ai && player->IsAlive() && player->IsInWorld());
            EXPECT_EQ(player->GetMapId(), 574u);
            EXPECT_EQ(player->GetInstanceId(), instance);
            ASSERT_TRUE(player->GetGroup());
            EXPECT_EQ(player->GetGroup()->GetGUID(), _group);
            EXPECT_FALSE(player->HasCorpse());
            EXPECT_GT(player->GetHealth(), 0u);
            EXPECT_FALSE(ai->GetSupportState().IsPaused());
            EXPECT_TRUE(IsPveActorClaimed(guid.GetRawValue()));
            EXPECT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Unmanaged);
        }
        RecordProperty("native_party_wipe_automatic", 1);
        RecordProperty("native_party_wipe_returned", 5);
        RecordProperty("native_party_wipe_ground_moved", 5);
        RecordProperty("native_party_wipe_maximum_exterior_ghosts", maximumGhosts);
        RecordProperty("native_party_wipe_partial_health_arrivals", partialHealthArrivals);
        RecordProperty("native_party_wipe_original_instance", instance);
        RecordProperty("native_party_wipe_action_delays_supplied", 0);
        RecordProperty("native_party_wipe_support_pauses_supplied", 0);
        RecordProperty("native_party_wipe_issuer_supplied", 0);
        RecordProperty("native_party_wipe_release_supplied", 0);
        RecordProperty("native_party_wipe_portal_placement_supplied", 0);
        RecordProperty(
            "native_party_wipe_milliseconds",
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
    }

    void CheckNativeCorpsePortal(bool walk, bool automatic = false, bool autoRelease = false,
                                 std::function<bool()> updateOwner = {})
    {
        using namespace PlayerbotPve;
        bool const owned = static_cast<bool>(updateOwner);
        auto wait = [&](auto ready, std::chrono::seconds timeout)
        { return WaitUntil([&] { return (!updateOwner || updateOwner()) && ready(); }, timeout); };
        auto const* mode = std::getenv("PLAYERBOTS_NATIVE_NEXUS_CORPSE");
        bool const nexus = mode != nullptr;
        bool const heroic = nexus && std::string(mode) == "heroic";
        ASSERT_TRUE(!nexus || heroic || std::string(mode) == "normal");
        auto const difficulty = heroic ? DUNGEON_DIFFICULTY_HEROIC : DUNGEON_DIFFICULTY_NORMAL;
        ASSERT_FALSE(nexus && (!automatic || owned || walk));
        if (nexus)
        {
            auto* group = sGroupMgr->GetGroupByGUID(_group.GetCounter());
            ASSERT_TRUE(group);
            group->SetDungeonDifficulty(difficulty);
        }
        auto const corpseMap = nexus ? 576u : 574u;
        auto const trigger = nexus ? 4983u : 4745u;
        auto const* entrance = sObjectMgr->GetAreaTriggerTeleport(trigger);
        ASSERT_TRUE(entrance && entrance->target_mapId == corpseMap);
        struct RestorePauses
        {
            std::vector<std::pair<ObjectGuid, bool>> Actors;
            std::vector<ObjectGuid> Delayed;
            float RandomActivities = sPlayerbotAIConfig.RandomChangeMultiplier;
            void RefreshDelays()
            {
                for (auto guid : Delayed)
                    if (auto* player = ObjectAccessor::FindConnectedPlayer(guid))
                        if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                            ai->SetNextCheckDelay(1000);  // Explicit fixture scheduling, not a product pause command.
            }
            ~RestorePauses()
            {
                sPlayerbotAIConfig.RandomChangeMultiplier = RandomActivities;
                for (auto const& [guid, paused] : Actors)
                    if (auto* player = ObjectAccessor::FindConnectedPlayer(guid))
                        if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                            ai->GetSupportState().SetPaused(paused);
                for (auto guid : Delayed)
                    if (auto* player = ObjectAccessor::FindConnectedPlayer(guid))
                        if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
                            ai->ResetActionDuration();
            }
        } pauses;
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
            ASSERT_TRUE(player && ai);
            if (nexus)
                player->SetDungeonDifficulty(difficulty);
            pauses.Actors.emplace_back(guid, ai->GetSupportState().IsPaused());
            if (!owned)
                ai->GetSupportState().SetPaused(true);  // Support coordinator only; ordinary class AI remains active.
        }
        uint32 instance = 0;
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            if (!owned)
                ASSERT_TRUE(player->TeleportTo(corpseMap, entrance->target_X, entrance->target_Y, entrance->target_Z,
                                               entrance->target_Orientation));
            else
            {
                ASSERT_TRUE(player->IsInWorld() && !player->IsBeingTeleported());
                ASSERT_EQ(player->GetMapId(), corpseMap);
                ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(player)->GetSupportState().IsPaused());
            }
            ASSERT_TRUE(wait(
                [&]
                {
                    auto* current = ObjectAccessor::FindConnectedPlayer(guid);
                    return current && current->IsInWorld() && !current->IsBeingTeleported() &&
                           current->GetMapId() == corpseMap && current->GetInstanceId();
                },
                std::chrono::seconds(30)));
            player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_EQ(player->GetMap()->GetDifficulty(), difficulty);
            if (!instance)
                instance = player->GetInstanceId();
            ASSERT_EQ(player->GetInstanceId(), instance);
        }
        auto const victimGuid = _characters[2];
        auto* victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(victim);
        ASSERT_TRUE(victim && ai && victim->IsAlive());
        if (autoRelease)
            sPlayerbotAIConfig.RandomChangeMultiplier = 0;  // Fixture proves independence from optional random AI.
        auto const diedAt = std::chrono::steady_clock::now();
        victim->EnvironmentalDamage(DAMAGE_FALL, victim->GetHealth());  // Actual native PvE death/cost input.
        ASSERT_FALSE(victim->IsAlive());
        if (!autoRelease)
            ai->ChangeEngine(BOT_STATE_DEAD);
        auto original = ReadPveDeathOrigin(*ai);
        ASSERT_TRUE(original);
        ASSERT_EQ(original->Instance, instance);
        if (autoRelease)
        {
            bool nativeResurrectionKnown = false;
            auto* healer = ObjectAccessor::FindConnectedPlayer(_characters[1]);
            ASSERT_TRUE(healer && healer->IsAlive() && healer->GetMap() == victim->GetMap());
            for (uint32 spell = 2006, rank = 0; spell && rank < 16; ++rank)
            {
                nativeResurrectionKnown = nativeResurrectionKnown || healer->HasActiveSpell(spell);
                spell = sSpellMgr->GetNextSpellInChain(spell);
            }
            ASSERT_TRUE(nativeResurrectionKnown);  // Actual native opportunity, without a promised response.
            for (auto guid : _characters)
                if (auto* member = ObjectAccessor::FindConnectedPlayer(guid); member && member->IsAlive())
                    ASSERT_FALSE(member->IsInCombat()) << DescribeNativeParty();
            for (auto guid : _characters)
                if (guid != victimGuid)
                    pauses.Delayed.push_back(guid);
            pauses.RefreshDelays();
            ai->GetSupportState().SetPaused(false);
        }
        else
        {
            ReleaseSpiritAction release(ai);
            ASSERT_TRUE(release.Execute(Event()));
        }
        ASSERT_TRUE(wait(
            [&]
            {
                pauses.RefreshDelays();
                auto* current = ObjectAccessor::FindConnectedPlayer(victimGuid);
                return current && current->IsInWorld() && !current->IsBeingTeleported() && current->GetMapId() == 571 &&
                       current->HasPlayerFlag(PLAYER_FLAGS_GHOST);
            },
            std::chrono::seconds(autoRelease ? 180 : 30)))
            << DescribeNativeParty();
        if (autoRelease)
        {
            auto const waited =
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - diedAt)
                    .count();
            ASSERT_GE(waited, 120000);
            ASSERT_EQ(sPlayerbotAIConfig.RandomChangeMultiplier, 0.0f);
            RecordProperty("native_corpse_return_automatic_release", 1);
            RecordProperty("native_corpse_return_random_activities_disabled", 1);
            RecordProperty("native_corpse_return_party_wait_ms", waited);
        }
        victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
        ai = sPlayerbotsMgr.GetLifecycleAI(victim);
        ASSERT_TRUE(victim && ai);
        auto portal = ObservePveCorpseEntrance(*victim);
        ASSERT_TRUE(portal);
        ASSERT_EQ(portal->Trigger, trigger);
        ASSERT_EQ(portal->CorpseMap, corpseMap);
        if (!walk && !automatic)
        {
            // Supplied portal placement isolates actual portal/worldport behavior, not a corpse route.
            ASSERT_TRUE(victim->TeleportTo(571, portal->Ground[0], portal->Ground[1], portal->Ground[2], 0));
            ASSERT_TRUE(wait(
                [&]
                {
                    auto* current = ObjectAccessor::FindConnectedPlayer(victimGuid);
                    return current && current->IsInWorld() && !current->IsBeingTeleported();
                },
                std::chrono::seconds(30)));
        }
        victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
        ai = sPlayerbotsMgr.GetLifecycleAI(victim);
        ASSERT_TRUE(victim && ai && !victim->IsAlive());
        ai->GetSupportState().SetPaused(false);
        if (automatic)
        {
            ASSERT_TRUE(IsPveSelfCorpseReturnCandidate(*ai));
            ASSERT_EQ(IsPveActorClaimed(victimGuid.GetRawValue()), owned);
            if (owned)
                ASSERT_TRUE(IsPveOwnedCorpseReturnCandidate(*ai));
            bool const stall = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_TRANSFER_STALL") ||
                               std::getenv("PLAYERBOTS_NATIVE_CORPSE_TRANSFER_STALL");
            ASSERT_TRUE(_corpseWorldportDelay);
            struct DisarmTransferDelay
            {
                std::shared_ptr<NativeCorpseWorldportDelay> Delay;
                ~DisarmTransferDelay() { Delay->Actor.store(0, std::memory_order_release); }
            } disarm{_corpseWorldportDelay};
            ASSERT_EQ(_corpseWorldportDelay->Milliseconds.load(), 0u);
            if (stall)
                _corpseWorldportDelay->Actor.store(victimGuid.GetRawValue(), std::memory_order_release);
            auto const gravePosition = victim->GetPosition();
            bool groundMoved = false;
            uint32 observedMap = 0, observedInstance = 0;
            bool observedAlive = false, observedWorldport = false;
            std::array<float, 3> observedPosition{};
            auto const returned = wait(
                [&]
                {
                    pauses.RefreshDelays();
                    auto* current = ObjectAccessor::FindConnectedPlayer(victimGuid);
                    if (!current)
                        return false;
                    observedMap = current->GetMapId();
                    observedInstance = current->GetInstanceId();
                    observedAlive = current->IsAlive();
                    observedWorldport = current->IsBeingTeleported();
                    observedPosition = {current->GetPositionX(), current->GetPositionY(), current->GetPositionZ()};
                    if (current->IsInWorld() && current->GetMapId() == 571 &&
                        current->GetExactDist(gravePosition) > 10.0f)
                        groundMoved = true;
                    return current->IsInWorld() && !current->IsBeingTeleported() && current->IsAlive();
                },
                std::chrono::seconds(150));
            auto const stallMilliseconds = _corpseWorldportDelay->Milliseconds.load(std::memory_order_acquire);
            RecordProperty("native_corpse_return_transfer_stall_ms", stallMilliseconds);
            if (stall)
                EXPECT_GE(stallMilliseconds, 11000u);
            ASSERT_TRUE(returned) << "Automatic dead-AI return did not complete;map=" << observedMap
                                  << ";instance=" << observedInstance << ";alive=" << observedAlive
                                  << ";worldport=" << observedWorldport << ";position=" << observedPosition[0] << ','
                                  << observedPosition[1] << ',' << observedPosition[2]
                                  << ";groundMoved=" << groundMoved;
            victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
            ai = sPlayerbotsMgr.GetLifecycleAI(victim);
            ASSERT_TRUE(victim && ai && groundMoved);
            EXPECT_EQ(victim->GetMapId(), corpseMap);
            EXPECT_EQ(victim->GetInstanceId(), instance);
            EXPECT_EQ(victim->GetGroup()->GetGUID(), _group);
            EXPECT_FALSE(victim->HasCorpse());
            EXPECT_GT(victim->GetHealth(), 0u);
            EXPECT_LT(victim->GetHealth(), victim->GetMaxHealth());
            EXPECT_EQ(IsPveActorClaimed(victimGuid.GetRawValue()), owned);
            EXPECT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Unmanaged);
            ASSERT_EQ(victim->GetMap()->GetDifficulty(), difficulty);
            RecordProperty("native_corpse_return_heroic", victim->GetMap()->IsHeroic() ? 1 : 0);
            RecordProperty("native_corpse_return_map", victim->GetMapId());
            RecordProperty("native_corpse_return_trigger", portal->Trigger);
            RecordProperty("native_corpse_return_automatic", 1);
            RecordProperty("native_corpse_return_ground_moved", 1);
            RecordProperty("native_corpse_return_original_instance", instance);
            RecordProperty("native_corpse_return_supplied_release", autoRelease ? 0 : 1);
            RecordProperty("native_corpse_return_other_party_support_paused", owned ? 0 : 1);
            RecordProperty("native_corpse_return_owned_controller", owned ? 1 : 0);
            RecordProperty("native_corpse_return_other_party_action_delayed", autoRelease ? 1 : 0);
            RecordProperty("native_corpse_return_supplied_portal_placement", 0);
            RecordProperty("native_corpse_return_supplied_issuer", 0);
            RecordProperty("native_corpse_return_controlled_ram_hold", 0);
            return;
        }
        PveAuthoritySource permission;
        auto issue = [&]
        {
            SupportExecutionPolicy::Refresh(*ai);
            auto& state = ai->GetSupportState();
            PveGroundMovementSource source;
            source.Actor = CapturePveActor(victim, ai);
            source.ControlEpoch = state.ControlEpoch();
            source.SpatialEpoch = state.SpatialEpoch();
            source.ControlAuthority = state.CaptureControlAuthority();
            source.SpatialAuthority = state.CapturePveAuthority();
            source.Authorization = permission.Capture();
            source.MapIncarnation = PveGroundMovementMapIncarnation(*victim->GetMap());
            source.TaskId = NextPveGroundMovementTaskId(*victim->GetMap());
            source.Map = victim->GetMapId();
            source.Instance = victim->GetInstanceId();
            source.Phase = victim->GetPhaseMask();
            source.Deadline = MonotonicNow() + 10000;
            source.Purpose = PveGroundMovementPurpose::CorpseReturn;
            source.NativeDeathEpoch = original->NativeDeathEpoch;
            source.GroupGuid = victim->GetGroup()->GetGUID().GetRawValue();
            source.CorpseMap = victim->GetCorpseLocation().GetMapId();
            source.CorpsePosition = {victim->GetCorpseLocation().GetPositionX(),
                                     victim->GetCorpseLocation().GetPositionY(),
                                     victim->GetCorpseLocation().GetPositionZ()};
            source.DeathOrigin = ReadPveDeathOrigin(*ai);
            return source;
        };
        struct ReleaseClaim
        {
            std::optional<PveControlFence> Owner;
            ~ReleaseClaim()
            {
                if (Owner)
                    SharedPveActorClaims()->Release(*Owner);
            }
        } hold;
        uint32 steps = 0;
        if (walk)
        {
            auto first = issue();
            hold.Owner = PveControlFence{42, GeneratePveId(), GeneratePveId(), 1, 1};
            PveClaimedControl control{first.Actor.Guid, first.Actor.SessionEpoch, first.Actor.AiEpoch,
                                      first.ControlEpoch, first.ControlAuthority};
            ASSERT_TRUE(
                SharedPveActorClaims()->Acquire(*hold.Owner, {control.Guid}, std::vector<PveClaimedControl>{control}));
            ASSERT_TRUE(IsPveRunWaiting(*ai));  // Supplied RAM hold isolates the explicit route grants.
            while (!IsAtPveCorpseEntrance(*victim, *portal) && steps < 32)
            {
                auto path = ObservePveCorpseEntranceRouteStep(*victim, *portal);
                ASSERT_TRUE(path) << "ghost=" << victim->GetPositionX() << ',' << victim->GetPositionY() << ','
                                  << victim->GetPositionZ() << ";entry=" << portal->Ground[0] << ','
                                  << portal->Ground[1] << ',' << portal->Ground[2]
                                  << ";speed=" << victim->GetSpeed(MOVE_RUN) << ";swimming=" << victim->isSwimming()
                                  << ";flying=" << victim->IsFlying()
                                  << ";entryCurrent=" << IsPveCorpseEntranceCurrent(*victim, *portal) << ";floor="
                                  << victim->GetMap()->GetHeight(victim->GetPhaseMask(), victim->GetPositionX(),
                                                                 victim->GetPositionY(), victim->GetPositionZ() + 1,
                                                                 true, 3)
                                  << ";steps=" << steps;
                auto task = std::make_shared<PveGroundMovementTask>();
                task->Source = issue();
                ASSERT_TRUE(StartPveGroundMovement(*ai, path->Destination, task));
                ASSERT_TRUE(
                    wait([&] { return task->Status != PveGroundMovementStatus::Moving; }, std::chrono::seconds(12)));
                ASSERT_EQ(task->Status, PveGroundMovementStatus::Arrived);
                victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
                ai = sPlayerbotsMgr.GetLifecycleAI(victim);
                ASSERT_TRUE(victim && ai && !victim->IsAlive() && IsPveRunWaiting(*ai));
                ASSERT_TRUE(ReadPveDeathOrigin(*ai) == original);
                ++steps;
            }
            ASSERT_GT(steps, 0u);
            ASSERT_TRUE(IsAtPveCorpseEntrance(*victim, *portal));
            RecordProperty("native_corpse_route_walked", 1);
            RecordProperty("native_corpse_route_steps", steps);
            RecordProperty("native_corpse_route_controlled_ram_hold", 1);
        }
        auto source = issue();
        ASSERT_EQ(source.DeathOrigin, original);
        ASSERT_TRUE(IsPveCorpseDestinationCurrent(*ai, *original));
        ASSERT_TRUE(DispatchPveCorpseEntrance(*ai, *portal, source));
        ASSERT_TRUE(victim->IsBeingTeleportedFar());
        ASSERT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Ready);
        auto* leader = ObjectAccessor::FindConnectedPlayer(_characters.front());
        auto* originalSave = sInstanceSaveMgr->GetInstanceSave(instance);
        ASSERT_TRUE(leader && originalSave);
        auto* replacement = sInstanceSaveMgr->AddInstanceSave(574, sMapMgr->GenerateInstanceId(), REGULAR_DIFFICULTY);
        ASSERT_TRUE(replacement);
        ASSERT_TRUE(sInstanceSaveMgr->PlayerBindToInstance(leader->GetGUID(), replacement, false, leader));
        ASSERT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Blocked);
        ai->HandleTeleportAck();
        EXPECT_TRUE(victim->IsBeingTeleportedFar());
        EXPECT_FALSE(victim->IsAlive());
        ASSERT_TRUE(sInstanceSaveMgr->PlayerBindToInstance(leader->GetGUID(), originalSave, false, leader));
        ASSERT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Ready);
        ai->HandleTeleportAck();
        ASSERT_TRUE(victim->IsInWorld() && !victim->IsBeingTeleported() && victim->IsAlive());
        EXPECT_EQ(victim->GetMapId(), 574u);
        EXPECT_EQ(victim->GetInstanceId(), instance);
        EXPECT_EQ(victim->GetGroup()->GetGUID(), _group);
        EXPECT_FALSE(victim->HasCorpse());
        EXPECT_GT(victim->GetHealth(), 0u);
        EXPECT_LT(victim->GetHealth(), victim->GetMaxHealth());
        EXPECT_EQ(CheckPveCorpseWorldport(*ai), PveCorpseWorldportStatus::Unmanaged);
        EXPECT_FALSE(DispatchPveCorpseEntrance(*ai, *portal, source));
        RecordProperty("native_controlled_corpse_portal_worldport", 1);
        RecordProperty("native_corpse_portal_wrong_binding_ack_blocked", 1);
        RecordProperty("native_corpse_portal_original_instance", instance);
        RecordProperty("native_corpse_route_supplied_placement", walk ? 0 : 1);
    }

    void CheckNativeUkCombat(bool heroic, uint32 encounter)
    {
        struct NativeEncounter
        {
            uint32 Spawn;
            uint32 Entry;
            uint32 CompanionSpawn;
            uint32 CompanionEntry;
            char const* Name;
        };
        std::array<NativeEncounter, 3> const encounters{{{126025, 23953, 0, 0, "keleseth"},
                                                         {126023, 24200, 126024, 24201, "skarvald_dalronn"},
                                                         {126026, 23954, 0, 0, "ingvar"}}};
        ASSERT_LT(encounter, encounters.size());
        auto const& objective = encounters[encounter];
        // Controlled placement and one tank pull are fixture inputs. All subsequent combat uses
        // original boss scripts and the normal World/Player/AI update path, costs and regeneration.
        auto const* spawn = sObjectMgr->GetCreatureData(objective.Spawn);
        ASSERT_TRUE(spawn);
        ASSERT_EQ(spawn->mapid, 574u);
        ASSERT_EQ(spawn->id, objective.Entry);
        std::string const prefix = "native_" + std::string(objective.Name) + (heroic ? "_heroic_" : "_normal_");
        if (encounter)
        {
            // Accepted initial resource policy, observed through actual native updates. No refill,
            // supplied heal/drink or readiness/pull authority is created by this probe.
            auto recovery = std::chrono::steady_clock::now();
            std::ofstream preparation("/pve-runtime/" + std::string(objective.Name) + "-preparation.tsv");
            ASSERT_TRUE(preparation);
            preparation
                << "milliseconds\tactor\tclass\thealth\tmaximum_health\tmana\tmaximum_mana\tcombat\tmap\tinstance"
                   "\talive\tteleporting\tai_state\thealer\tfood_entry\tfood_count\tfood_level"
                   "\twater_entry\twater_count\twater_level\tfood_aura\twater_aura\n";
            std::uint64_t nextPreparationSample = 0;
            ASSERT_TRUE(WaitUntil(
                [&]
                {
                    auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                  std::chrono::steady_clock::now() - recovery)
                                                                  .count());
                    bool const sample = elapsed >= nextPreparationSample;
                    if (sample)
                        nextPreparationSample = elapsed + 1000;
                    bool ready = true;
                    for (std::size_t index = 0; index < _characters.size(); ++index)
                    {
                        auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                        if (!player)
                        {
                            ready = false;
                            continue;
                        }
                        if (sample)
                        {
                            auto food = PlayerbotPve::ObservePveRecoveryItem(*player,
                                                                             PlayerbotPve::PveRecoverySupplyKind::Food);
                            auto water = PlayerbotPve::ObservePveRecoveryItem(
                                *player, PlayerbotPve::PveRecoverySupplyKind::Water);
                            auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
                            preparation << elapsed << '\t' << player->GetGUID().GetRawValue() << '\t'
                                        << unsigned(player->getClass()) << '\t' << player->GetHealth() << '\t'
                                        << player->GetMaxHealth() << '\t' << player->GetPower(POWER_MANA) << '\t'
                                        << player->GetMaxPower(POWER_MANA) << '\t' << player->IsInCombat() << '\t'
                                        << player->GetMapId() << '\t' << player->GetInstanceId() << '\t'
                                        << player->IsAlive() << '\t' << player->IsBeingTeleported() << '\t'
                                        << (ai ? unsigned(ai->GetState()) : 255u) << '\t' << PlayerbotAI::IsHeal(player)
                                        << '\t' << (food ? food->Entry : 0) << '\t' << (food ? food->Count : 0) << '\t'
                                        << (food ? food->RequiredLevel : 0) << '\t' << (water ? water->Entry : 0)
                                        << '\t' << (water ? water->Count : 0) << '\t'
                                        << (water ? water->RequiredLevel : 0) << '\t'
                                        << player->HasAuraType(SPELL_AURA_OBS_MOD_HEALTH) << '\t'
                                        << player->HasAuraType(SPELL_AURA_OBS_MOD_POWER) << '\n';
                        }
                        ready = ready && player->IsAlive() && !player->IsInCombat() && !player->IsBeingTeleported() &&
                                player->GetMapId() == 574 && player->GetInstanceId() == _ukProbeInstance &&
                                player->GetHealthPct() >= (index <= 1 ? 90.0f : 80.0f) &&
                                (player->getPowerType() != POWER_MANA ||
                                 player->GetPowerPct(POWER_MANA) >= (index == 1 ? 70.0f : 40.0f));
                    }
                    if (sample)
                        preparation.flush();
                    return ready;
                },
                std::chrono::seconds(120)))
                << "Native party must recover between original encounters " << DescribeNativeParty();
            RecordProperty(prefix + "preparation_milliseconds",
                           std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                              std::chrono::steady_clock::now() - recovery)
                                              .count()));
        }
        auto* nativeGroup = sGroupMgr->GetGroupByGUID(_group.GetCounter());
        ASSERT_TRUE(nativeGroup);
        Difficulty const difficulty = heroic ? DUNGEON_DIFFICULTY_HEROIC : DUNGEON_DIFFICULTY_NORMAL;
        nativeGroup->SetDungeonDifficulty(difficulty);
        auto* terrain = sMapMgr->CreateBaseMap(574);
        ASSERT_TRUE(terrain);
        // The parent MapInstanced owns terrain, not instance objects/scripts. Load geometry only;
        // native worldport creates the real InstanceMap and loads its creatures/gameobjects.
        terrain->EnsureGridCreated(Acore::ComputeGridCoord(spawn->posX, spawn->posY));
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            player->SetDungeonDifficulty(difficulty);
            auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
            ASSERT_TRUE(ai);
            // Isolate outdoor RPG travel; preserve native class combat/buff/pet strategies.
            ai->ChangeStrategy("-new rpg,-rpg,-grind,-gather,-quest,-lfg,-bg,-pvp,+stay", BOT_STATE_NON_COMBAT);
        }
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                return std::all_of(_characters.begin(), _characters.end(),
                                   [](auto guid)
                                   {
                                       auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                                       return player && player->IsInWorld() && !player->IsBeingTeleported();
                                   });
            },
            std::chrono::seconds(30)));
        std::array<std::array<float, 3>, 5> scene{};
        bool placementFound = false;
        for (uint32 direction = 0; direction < 16 && !placementFound; ++direction)
        {
            float const angle = -float(M_PI) / 2.0f + float(direction) * float(M_PI) / 8.0f;
            placementFound = true;
            for (std::size_t index = 0; index < _characters.size(); ++index)
            {
                float const offset = static_cast<float>(index) * 2.0f - 4.0f;
                float const x = spawn->posX + 18.0f * std::cos(angle) - offset * std::sin(angle);
                float const y = spawn->posY + 18.0f * std::sin(angle) + offset * std::cos(angle);
                terrain->EnsureGridCreated(Acore::ComputeGridCoord(x, y));
                float const z = terrain->GetHeight(PHASEMASK_NORMAL, x, y, spawn->posZ + 5.0f, true);
                if (!std::isfinite(z) || z <= INVALID_HEIGHT || std::abs(z - spawn->posZ) > 4.0f ||
                    !terrain->isInLineOfSight(x, y, z + 1.0f, spawn->posX, spawn->posY, spawn->posZ + 1.0f,
                                              PHASEMASK_NORMAL, LINEOFSIGHT_ALL_CHECKS,
                                              VMAP::ModelIgnoreFlags::Nothing))
                {
                    placementFound = false;
                    break;
                }
                scene[index] = {x, y, z};
            }
        }
        ASSERT_TRUE(placementFound) << "No same-floor native LOS placement around original spawn";
        for (std::size_t index = 0; index < _characters.size(); ++index)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
            auto const& point = scene[index];
            ASSERT_TRUE(player->TeleportTo(574, point[0], point[1], point[2], spawn->orientation));
        }
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
                if (!tank || tank->GetMapId() != 574 || !tank->GetInstanceId())
                    return false;
                return std::all_of(_characters.begin(), _characters.end(),
                                   [tank](auto guid)
                                   {
                                       auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                                       return player && player->IsInWorld() && !player->IsBeingTeleported() &&
                                              player->GetMap() == tank->GetMap();
                                   });
            },
            std::chrono::seconds(60)));
        auto* tank = ObjectAccessor::FindConnectedPlayer(_characters.front());
        ASSERT_TRUE(tank);
        auto* map = tank->GetMap()->ToInstanceMap();
        ASSERT_TRUE(map);
        ASSERT_EQ(map->GetSpawnMode(), difficulty);
        ASSERT_EQ(map->GetScriptName(), "instance_utgarde_keep");
        ASSERT_TRUE(map->GetInstanceScript());
        if (_ukProbeInstance)
            ASSERT_EQ(map->GetInstanceId(), _ukProbeInstance);
        _ukProbeInstance = map->GetInstanceId();
        if (encounter)
            ASSERT_EQ(NativeUkEncounterState(*map->GetInstanceScript(), encounter - 1), DONE);
        auto [first, last] = map->GetCreatureBySpawnIdStore().equal_range(objective.Spawn);
        ASSERT_EQ(std::distance(first, last), 1);
        auto* boss = first->second;
        ASSERT_TRUE(boss && boss->IsAlive() && boss->AI());
        ASSERT_EQ(boss->GetEntry(), objective.Entry);
        ASSERT_EQ(boss->GetCreatureData(), spawn);
        ObjectGuid const bossGuid = boss->GetGUID();
        ObjectGuid companionGuid;
        if (objective.CompanionSpawn)
        {
            auto [companion, end] = map->GetCreatureBySpawnIdStore().equal_range(objective.CompanionSpawn);
            ASSERT_EQ(std::distance(companion, end), 1);
            ASSERT_TRUE(companion->second->IsAlive() && companion->second->AI());
            ASSERT_EQ(companion->second->GetEntry(), objective.CompanionEntry);
            ASSERT_EQ(companion->second->GetCreatureData(), sObjectMgr->GetCreatureData(objective.CompanionSpawn));
            companionGuid = companion->second->GetGUID();
        }
        uint32 const instance = map->GetInstanceId();
        std::ofstream samples("/pve-runtime/" + std::string(objective.Name) + "-combat.tsv");
        ASSERT_TRUE(samples);
        samples << "milliseconds\tboss_health\tboss_state\tactor\thealth\tpower\tmap\tinstance"
                   "\tcombat\tai_state\ttarget\tdistance\tboss_spell\tactor_spell\tfrost_tomb\tcompanion_health"
                   "\tactor_x\tactor_y\tactor_z\tboss_x\tboss_y\tboss_z\tactor_boss_engagement"
                   "\tselected_guid\tselected_entry\tchannel_spell\tcast_target\tchannel_target"
                   "\ttomb_guid\ttomb_health\tboss_victim"
                   "\tactor_guid\talive\tghost\tphase\tboss_orientation\tactor_orientation\twoe_aura\twoe_caster\n";
        auto started = std::chrono::steady_clock::now();
        ASSERT_TRUE(_combatCapture);
        ASSERT_TRUE(_combatCapture->Begin("/pve-runtime/" + std::string(objective.Name) + "-packets.tsv",
                                          _characters.front(), started));
        uint32 nextSample = 0;
        bool cleared = false;
        bool frostTombObserved = false;
        auto observe = [&]
        {
            auto* foundMap = sMapMgr->FindMap(574, instance);
            auto* currentMap = foundMap ? foundMap->ToInstanceMap() : nullptr;
            auto* currentBoss = currentMap ? currentMap->GetCreature(bossGuid) : nullptr;
            if (!currentBoss || !currentMap->GetInstanceScript())
                return false;
            auto* companion = companionGuid ? currentMap->GetCreature(companionGuid) : nullptr;
            if (companionGuid && !companion)
                return false;
            // Keleseth uses native BossAI state; the paired original scripts use GetData.
            uint32 const nativeState = NativeUkEncounterState(*currentMap->GetInstanceScript(), encounter);
            auto milliseconds =
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                    .count();
            bool const nativeDone =
                !currentBoss->IsAlive() && (!companion || !companion->IsAlive()) && nativeState == DONE;
            bool const sampleNow = milliseconds >= nextSample || (nativeDone && !cleared);
            cleared = nativeDone;
            uint32 living = 0;
            auto* bossSpell = currentBoss->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            for (std::size_t index = 0; index < _characters.size(); ++index)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                auto* ai = player ? sPlayerbotsMgr.GetPlayerbotAI(player) : nullptr;
                if (player && player->IsAlive())
                    ++living;
                frostTombObserved = frostTombObserved || (player && player->HasAura(48400));
                if (player && sampleNow)
                {
                    auto* actorSpell = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                    auto* channel = player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
                    auto* selected = ObjectAccessor::GetUnit(*player, player->GetTarget());
                    auto* prison = player->GetAura(48400);
                    auto* woe = player->GetAura(59735);
                    if (!woe)
                        woe = player->GetAura(42730);
                    auto* tomb = prison ? currentMap->GetCreature(prison->GetCasterGUID()) : nullptr;
                    samples << milliseconds << '\t' << currentBoss->GetHealth() << '\t' << nativeState << '\t' << index
                            << '\t' << player->GetHealth() << '\t' << player->GetPower(player->getPowerType()) << '\t'
                            << player->GetMapId() << '\t' << player->GetInstanceId() << '\t' << player->IsInCombat()
                            << '\t' << (ai ? int(ai->GetState()) : -1) << '\t' << player->GetTarget().GetCounter()
                            << '\t' << (player->GetMap() == currentMap ? player->GetDistance(currentBoss) : -1.0f)
                            << '\t' << (bossSpell ? bossSpell->GetSpellInfo()->Id : 0) << '\t'
                            << (actorSpell ? actorSpell->GetSpellInfo()->Id : 0) << '\t' << player->HasAura(48400)
                            << '\t' << (companion ? companion->GetHealth() : 0) << '\t' << player->GetPositionX()
                            << '\t' << player->GetPositionY() << '\t' << player->GetPositionZ() << '\t'
                            << currentBoss->GetPositionX() << '\t' << currentBoss->GetPositionY() << '\t'
                            << currentBoss->GetPositionZ() << '\t' << currentBoss->IsEngagedBy(player) << '\t'
                            << player->GetTarget().GetRawValue() << '\t' << (selected ? selected->GetEntry() : 0)
                            << '\t' << (channel ? channel->GetSpellInfo()->Id : 0) << '\t'
                            << (actorSpell ? actorSpell->m_targets.GetUnitTargetGUID().GetRawValue() : 0) << '\t'
                            << (channel ? channel->m_targets.GetUnitTargetGUID().GetRawValue() : 0) << '\t'
                            << (tomb ? tomb->GetGUID().GetRawValue() : 0) << '\t' << (tomb ? tomb->GetHealth() : 0)
                            << '\t'
                            << (currentBoss->GetVictim() ? currentBoss->GetVictim()->GetGUID().GetRawValue() : 0)
                            << '\t' << player->GetGUID().GetRawValue() << '\t' << player->IsAlive() << '\t'
                            << player->HasPlayerFlag(PLAYER_FLAGS_GHOST) << '\t' << player->GetPhaseMask() << '\t'
                            << currentBoss->GetOrientation() << '\t' << player->GetOrientation() << '\t'
                            << (woe ? woe->GetId() : 0) << '\t' << (woe ? woe->GetCasterGUID().GetRawValue() : 0)
                            << '\n';
                }
            }
            if (sampleNow)
            {
                nextSample = static_cast<uint32>(milliseconds) + 1000;
                samples.flush();
            }
            return cleared || living == 0;
        };
        observe();
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            // Explicit native maintenance invocation; MaxRandomBots=0 otherwise skips the pool loop.
            ASSERT_TRUE(PlayerbotAdmin::Ready());
            ASSERT_FALSE(PlayerbotAdmin::IsBlocked(player->GetGUID()));
            auto* originalGroup = player->GetGroup();
            ASSERT_TRUE(originalGroup);
            auto* originalMap = player->GetMap();
            auto originalPosition = player->GetPosition();
            auto health = player->GetHealth();
            auto power = player->GetPower(player->getPowerType());
            std::array<ObjectGuid, EQUIPMENT_SLOT_END> equipment{};
            for (uint8 slot = 0; slot < EQUIPMENT_SLOT_END; ++slot)
                if (auto* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                    equipment[slot] = item->GetGUID();
            EXPECT_FALSE(sRandomPlayerbotMgr.ProcessBot(player));
            auto homebind = std::tuple{player->m_homebindMapId, player->m_homebindAreaId, player->m_homebindX,
                                       player->m_homebindY, player->m_homebindZ};
            sRandomPlayerbotMgr.RandomTeleportForLevel(player);
            sRandomPlayerbotMgr.RandomTeleportGrindForLevel(player);
            sRandomPlayerbotMgr.RandomTeleportForRpg(player);
            EXPECT_EQ((std::tuple{player->m_homebindMapId, player->m_homebindAreaId, player->m_homebindX,
                                  player->m_homebindY, player->m_homebindZ}),
                      homebind);
            EXPECT_EQ(player->GetGroup(), originalGroup);
            EXPECT_EQ(player->GetMap(), originalMap);
            EXPECT_EQ(player->GetHealth(), health);
            EXPECT_EQ(player->GetPower(player->getPowerType()), power);
            EXPECT_FALSE(player->IsBeingTeleported());
            EXPECT_FLOAT_EQ(player->GetPositionX(), originalPosition.GetPositionX());
            EXPECT_FLOAT_EQ(player->GetPositionY(), originalPosition.GetPositionY());
            EXPECT_FLOAT_EQ(player->GetPositionZ(), originalPosition.GetPositionZ());
            for (uint8 slot = 0; slot < EQUIPMENT_SLOT_END; ++slot)
            {
                auto* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                EXPECT_EQ(item ? item->GetGUID() : ObjectGuid::Empty, equipment[slot]);
            }
            ASSERT_LE(player->GetDistance(boss), 24.0f) << "Native placement arrival must be near this boss";
            ASSERT_LE(std::abs(player->GetPositionZ() - boss->GetPositionZ()), 5.0f);
            ASSERT_TRUE(player->IsWithinLOSInMap(boss));
        }
        RecordProperty("native_instance_random_teleport_entry_controls", 15);
        auto* tankAi = sPlayerbotsMgr.GetPlayerbotAI(tank);
        ASSERT_TRUE(tankAi);
        tankAi->GetAiObjectContext()->GetValue<Unit*>("current target")->Set(boss);
        tank->SetSelection(bossGuid);
        ASSERT_TRUE(tankAi->DoSpecificAction("attack"));
        bool const completed = WaitUntil(observe, std::chrono::seconds(180));
        samples.flush();
        RecordProperty(prefix + "frost_tomb_observed", frostTombObserved ? 1 : 0);
        RecordProperty(prefix + "wall_milliseconds",
                       std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now() - started)
                                          .count()));
        ASSERT_TRUE(completed && cleared) << "See " << objective.Name << "-combat.tsv for actual native combat samples";
        // A prisoner-owned Tomb can survive the boss, and other original attackers can remain.
        // Keep the native party/roles intact until it actually finishes those obligations.
        auto aftermath = std::chrono::steady_clock::now();
        ASSERT_TRUE(WaitUntil(
            [&]
            {
                observe();
                return std::all_of(_characters.begin(), _characters.end(),
                                   [instance](auto guid)
                                   {
                                       auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                                       return player && player->IsAlive() && player->GetMapId() == 574 &&
                                              player->GetInstanceId() == instance && !player->HasAura(48400) &&
                                              !player->IsInCombat();
                                   });
            },
            std::chrono::seconds(30)))
            << "Native party must resolve Tombs/attackers after boss death";
        RecordProperty(prefix + "aftermath_milliseconds",
                       std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now() - aftermath)
                                          .count()));
        RecordProperty(prefix + "native_aftermath_resolved", 1);
        for (auto guid : _characters)
        {
            auto* player = ObjectAccessor::FindConnectedPlayer(guid);
            ASSERT_TRUE(player);
            EXPECT_TRUE(player->IsAlive());
        }
        RecordProperty(prefix + "original_ai_clear", 1);
        if (encounter == DATA_KELESETH && std::getenv("PLAYERBOTS_NATIVE_PARTY_CORPSE_RECOVERY"))
        {
            // Explicit controlled injury AFTER the original fight/aftermath, not a production action.
            auto victimGuid = _characters.back();
            auto* victim = ObjectAccessor::FindConnectedPlayer(victimGuid);
            ASSERT_TRUE(victim && victim->IsAlive());
            RecordProperty("native_controlled_recovery_victim", std::to_string(victimGuid.GetRawValue()));
            auto recoveryStarted = std::chrono::steady_clock::now();
            RecordProperty(
                "native_controlled_recovery_begin_ms",
                std::to_string(
                    std::chrono::duration_cast<std::chrono::milliseconds>(recoveryStarted - started).count()));
            Unit::DealDamage(victim, victim, victim->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL,
                             nullptr, false);
            ASSERT_FALSE(victim->IsAlive());
            bool leftPartySource = false;
            bool observedDead = false;
            ASSERT_TRUE(WaitUntil(
                [&]
                {
                    auto* current = ObjectAccessor::FindConnectedPlayer(victimGuid);
                    if (!current)
                        return false;
                    observedDead = observedDead || !current->IsAlive();
                    leftPartySource = current->HasPlayerFlag(PLAYER_FLAGS_GHOST) || current->GetMapId() != 574 ||
                                      current->GetInstanceId() != instance || !current->GetGroup() ||
                                      current->GetGroup()->GetGUID() != _group;
                    return leftPartySource || current->IsAlive();
                },
                std::chrono::seconds(60)));
            ASSERT_TRUE(observedDead);
            ASSERT_FALSE(leftPartySource) << "Native dead bot released or left before actual party resurrection";
            auto* recovered = ObjectAccessor::FindConnectedPlayer(victimGuid);
            ASSERT_TRUE(recovered && recovered->IsAlive());
            RecordProperty("native_controlled_recovery_end_ms",
                           std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                              std::chrono::steady_clock::now() - started)
                                              .count()));
            RecordProperty("native_controlled_party_resurrection", 1);
        }
    }

    std::vector<ObjectGuid> _characters;
    PlayerbotPve::PveActorIdentity _entryReserve{};
    ObjectGuid _group;
    uint32 _ukProbeInstance = 0;
    std::shared_ptr<NativeCombatPacketCapture> _priestCapture;
    NativeForgeThrowProbe* _forgeThrow = nullptr;  // Owned by ScriptMgr.
    NativeMixedProposalProbe* _mixedProbe = nullptr;  // Owned by ScriptMgr.
    std::shared_ptr<NativeCombatPacketCapture> _combatCapture;
    std::shared_ptr<NativeCorpseWorldportDelay> _corpseWorldportDelay;
    std::shared_ptr<NativeWaterCreations> _waterCreations;
    bool _basicMainHandSupplied = false;
    bool _basicShieldSupplied = false;
    bool _scripts = false;
    bool _mysql = false;
    bool _databases = false;
    bool _moduleDatabase = false;
    bool _world = false;
    bool _started = false;
    uint32 _lastTick = 0;
};

TEST_F(PveNativeWorldGameplayTest, FiveHeadlessCharactersUseNativeCreationIdentityAndLogin)
{
    std::string accountName = "PVEN" + std::to_string(getMSTime());
    ASSERT_EQ(sAccountMgr->CreateAccount(accountName, "NativeFixture1"), AOR_OK);
    // CreateAccount queues native Auth writes. Its AOR_OK is not a commit acknowledgement.
    // Do not start the world loop before OnStartup below; only the native DB worker runs here.
    uint32 account = 0;
    auto accountDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    do
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        account = sAccountMgr->GetId(accountName);
    } while (!account && std::chrono::steady_clock::now() < accountDeadline);
    ASSERT_NE(account, 0u);
    // Preserve native name checks. Ordinary base26 can produce Pveward+dd/Pvemend+dd,
    // which the original login loader correctly rejects as three consecutive letters.
    EXPECT_EQ(ObjectMgr::CheckPlayerName("Pvewarddd"), CHAR_NAME_THREE_CONSECUTIVE);
    EXPECT_EQ(ObjectMgr::CheckPlayerName("Pvemenddd"), CHAR_NAME_THREE_CONSECUTIVE);
    std::string suffix;
    std::uint32_t previous = 26;
    for (uint32 remaining = account; remaining; remaining /= 25)
    {
        auto letter = remaining % 25;
        if (letter >= previous)
            ++letter;
        suffix += static_cast<char>('a' + letter);
        previous = letter;
    }
    ASSERT_FALSE(suffix.empty());
    ASSERT_LE(suffix.size(), 4u);
    for (auto const& [name, playerClass] :
         std::initializer_list<std::pair<char const*, uint8>>{{"Pveward", CLASS_WARRIOR},
                                                              {"Pvemend", CLASS_PRIEST},
                                                              {"Pvearc", CLASS_MAGE},
                                                              {"Pvefire", CLASS_MAGE},
                                                              {"Pvefrost", CLASS_MAGE}})
        ASSERT_NO_FATAL_FAILURE(CreateCharacter(account, name + suffix, playerClass));
    bool const entryPool = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_ENTRY");
    if (entryPool)
    {
        ASSERT_TRUE(std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP"));
        ASSERT_NO_FATAL_FAILURE(CreateCharacter(account, "Pvecold" + suffix, CLASS_MAGE));
    }
    ASSERT_EQ(_characters.size(), entryPool ? 6u : 5u);
    ASSERT_EQ(sAccountMgr->GetCharactersCount(account), _characters.size());
    // Fixture input: this fresh owned account is a random-bot account. Admission and identity
    // bootstrap below are the production async path, with no supplied admission/identity result.
    auto* assignment = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ACCOUNT_TYPE);
    assignment->SetData(0, account);
    assignment->SetData(1, uint8(1));
    PlayerbotsDatabase.DirectExecute(assignment);
    sPlayerbotAIConfig.RandomBotAccounts.push_back(account);
    sScriptMgr->OnStartup();
    _started = true;
    _lastTick = getMSTime();
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return PlayerbotAdmin::Ready() && std::all_of(_characters.begin(), _characters.end(),
                                                          [](auto guid) { return PlayerbotAdmin::LoginAllowed(guid); });
        },
        std::chrono::seconds(60)));
    for (auto guid : _characters)
        ASSERT_TRUE(sRandomPlayerbotMgr.AddPlayerBot(guid, 0, true));
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return std::all_of(_characters.begin(), _characters.end(),
                               [](auto guid)
                               {
                                   auto* player = ObjectAccessor::FindConnectedPlayer(guid);
                                   return player && player->IsInWorld() && sPlayerbotsMgr.GetPlayerbotAI(player);
                               });
        },
        std::chrono::seconds(60)))
        << DescribeNativeParty();
    for (auto guid : _characters)
    {
        auto* player = ObjectAccessor::FindConnectedPlayer(guid);
        ASSERT_TRUE(player);
        EXPECT_EQ(player->GetSession()->GetSessionOrigin(), SessionOrigin::Headless);
        EXPECT_TRUE(PlayerbotHolder::GetOwnedSession(guid));
        EXPECT_TRUE(PlayerbotAdmin::ValidateLoadedIdentity(player));
        EXPECT_FALSE(PlayerbotAdmin::GetCharacterIdentity(player).empty());
        EXPECT_TRUE(player->GetSocial());
        EXPECT_TRUE(player->GetMap());
    }
    bool const ownedOpening = std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_OWNED_OPENING");
    std::array<uint32, 6> const specs =
        (ownedOpening || entryPool) ? std::array<uint32, 6>{2, 0, 2, 2, 2, 2}
                                    : std::array<uint32, 6>{2, 0, 0, 1, 2, 2};
    for (std::size_t index = 0; index < _characters.size(); ++index)
        ASSERT_NO_FATAL_FAILURE(
            ConfigureNativeBot(ObjectAccessor::FindConnectedPlayer(_characters[index]), specs[index],
                               std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_CYCLE") ? 68 : 80));
    if (std::getenv("PLAYERBOTS_NATIVE_MIXED_HEROIC_PARTY"))
    {
        ASSERT_FALSE(std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP"));
        ASSERT_FALSE(std::getenv("PLAYERBOTS_NATIVE_MIXED_HEROIC"));
        ASSERT_NO_FATAL_FAILURE(CheckMixedHeroicParty());
        auto* healer = ObjectAccessor::FindConnectedPlayer(_characters[1]);
        ASSERT_TRUE(healer && healer->GetSession() && sPlayerbotsMgr.GetLifecycleAI(healer));
        ASSERT_EQ(healer->GetSession()->GetSessionOrigin(), SessionOrigin::Headless);
        ASSERT_TRUE(sRandomPlayerbotMgr.GetPlayers().empty());
        ASSERT_TRUE(sRandomPlayerbotMgr.LfgDungeons[healer->GetTeamId()].empty());
        ASSERT_EQ(sRandomPlayerbotMgr.GetPlayerBot(healer->GetGUID()), healer);
        ASSERT_TRUE(sRandomPlayerbotMgr.IsRandomBot(healer));
        RecordProperty("native_mixed_party_registry_restored", 1);
        auto* nativeGroup = sGroupMgr->GetGroupByGUID(_group.GetCounter());
        ASSERT_TRUE(nativeGroup);
        PlayerbotPve::PveStoredRun oldGroup;
        oldGroup.Run.GroupGuid = nativeGroup->GetGUID().GetRawValue();
        for (auto guid : _characters)
        {
            PlayerbotPve::PveStoredMember member;
            member.Member.Guid = guid.GetRawValue();
            oldGroup.Members.push_back(member);
        }
        PlayerbotPve::PveAuthoritySource cleanupPolicy;
        auto cleanupWitness = cleanupPolicy.Capture();
        EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
                  PlayerbotPve::PveRecoveryNativeState::Present);
        nativeGroup->Disband();
        _group.Clear();
        EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
                  PlayerbotPve::PveRecoveryNativeState::Cleared);
        cleanupPolicy.Revoke();
        EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
                  PlayerbotPve::PveRecoveryNativeState::Unknown);
        oldGroup.Run.GroupGuid = 0;
        EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupPolicy.Capture()).State,
                  PlayerbotPve::PveRecoveryNativeState::Unknown);
        RecordProperty("native_recovery_known_group_absence", 1);
        ASSERT_NO_FATAL_FAILURE(LogoutNativeParty());
        return;
    }
    if (std::getenv("PLAYERBOTS_NATIVE_MIXED_HEROIC"))
    {
        ASSERT_FALSE(std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP"));
        ASSERT_NO_FATAL_FAILURE(CheckMixedHeroicDemand());
        ASSERT_EQ(ObjectAccessor::FindConnectedPlayer(_characters[1])->GetSession()->GetSessionOrigin(),
                  SessionOrigin::Headless);
    }
    if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP"))
        ASSERT_NO_FATAL_FAILURE(CheckNativeControllerGroup());
    if (!std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CANCEL_BEFORE_CREATE") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CURRENT_CLEANUP") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETE_CLEANUP"))
    {
        // After actual cleanup/cancellation, create a separate fixture party for the remaining role checks.
        auto group = std::make_unique<Group>();
        ASSERT_TRUE(group->Create(ObjectAccessor::FindConnectedPlayer(_characters.front())));
        _group = group->GetGUID();
        sGroupMgr->AddGroup(group.release());
    }
    auto* nativeGroup = sGroupMgr->GetGroupByGUID(_group.GetCounter());
    ASSERT_TRUE(nativeGroup);
    if (!std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_GROUP") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CANCEL_BEFORE_CREATE") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_CURRENT_CLEANUP") ||
        std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_COMPLETE_CLEANUP"))
        for (std::size_t index = 1; index < _characters.size(); ++index)
            ASSERT_TRUE(
                nativeGroup->AddMember(ObjectAccessor::FindConnectedPlayer(_characters[index]), index == 1 ? 4 : 8));
    ASSERT_EQ(nativeGroup->GetMembersCount(), 5u);
    // No supplied strategy reset/master after group creation: the normal native Player.Update/AI path
    // must restore the healer role from the solo random-bot DPS mode on its own.
    std::optional<std::chrono::steady_clock::time_point> rolesSettledAt;
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            for (std::size_t index = 0; index < _characters.size(); ++index)
            {
                auto* player = ObjectAccessor::FindConnectedPlayer(_characters[index]);
                auto* ai = sPlayerbotsMgr.GetPlayerbotAI(player);
                if (!player || player->GetGroup() != nativeGroup || !ai ||
                    ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT) != (index == 0) ||
                    ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT) != (index == 1) ||
                    (index >= 2 && !ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT)) ||
                    ai->HasStrategy("avoid aoe", BOT_STATE_COMBAT) != sPlayerbotAIConfig.AutoAvoidAoe)
                {
                    rolesSettledAt.reset();
                    return false;
                }
            }
            // A replacement party may initially expose the previous party's correct roles before
            // ordinary AI observes its new membership. Require the same stable native window as
            // controller formation before testing preservation of a later manual strategy choice.
            if (!rolesSettledAt)
                rolesSettledAt = std::chrono::steady_clock::now();
            return std::chrono::steady_clock::now() - *rolesSettledAt >=
                   std::chrono::milliseconds(PlayerbotPve::PveReadinessStore::SampleInterval);
        },
        std::chrono::seconds(15)));
    RecordProperty("native_bot_only_group_role_transition", 1);
    auto* healerAi = sPlayerbotsMgr.GetPlayerbotAI(ObjectAccessor::FindConnectedPlayer(_characters[1]));
    ASSERT_TRUE(healerAi);
    healerAi->ChangeStrategy("+stay", BOT_STATE_NON_COMBAT);
    ASSERT_TRUE(healerAi->HasStrategy("stay", BOT_STATE_NON_COMBAT));
    for (uint32 tick = 0; tick < 32; ++tick)
        Tick();
    EXPECT_TRUE(healerAi->HasStrategy("stay", BOT_STATE_NON_COMBAT));
    for (auto guid : _characters)
        EXPECT_EQ(sPlayerbotsMgr.GetPlayerbotAI(ObjectAccessor::FindConnectedPlayer(guid))->GetMaster(), nullptr);
    RecordProperty("native_created_and_logged_in_bots", 5);
    if (std::getenv("PLAYERBOTS_NATIVE_CONTROLLER_RDF_CORPSE_CYCLE") && !ownedOpening)
        RecordProperty("native_trained_level68_bots", 5);
    else
        RecordProperty("native_trained_and_equipped_level80_bots", 5);
    RecordProperty("client_connections", 0);
    bool const normalCombat = std::getenv("PLAYERBOTS_NATIVE_KELESETH_NORMAL");
    bool const heroicCombat = std::getenv("PLAYERBOTS_NATIVE_KELESETH_HEROIC");
    bool const ukNormal = std::getenv("PLAYERBOTS_NATIVE_UK_BOSSES_NORMAL");
    bool const ukHeroic = std::getenv("PLAYERBOTS_NATIVE_UK_BOSSES_HEROIC");
    if (std::getenv("PLAYERBOTS_NATIVE_CORPSE_PORTAL"))
        ASSERT_NO_FATAL_FAILURE(CheckNativeCorpsePortal(std::getenv("PLAYERBOTS_NATIVE_CORPSE_ROUTE") != nullptr,
                                                        std::getenv("PLAYERBOTS_NATIVE_CORPSE_AUTO_RETURN") != nullptr,
                                                        std::getenv("PLAYERBOTS_NATIVE_CORPSE_AUTO_CYCLE") != nullptr));
    ASSERT_LE(int(normalCombat) + int(heroicCombat) + int(ukNormal) + int(ukHeroic), 1);
    if (normalCombat || heroicCombat)
        ASSERT_NO_FATAL_FAILURE(CheckNativeUkCombat(heroicCombat, DATA_KELESETH));
    if (ukNormal || ukHeroic)
        for (uint32 encounter = DATA_KELESETH; encounter <= DATA_INGVAR; ++encounter)
            ASSERT_NO_FATAL_FAILURE(CheckNativeUkCombat(ukHeroic, encounter));
    PlayerbotPve::PveStoredRun oldGroup;
    oldGroup.Run.GroupGuid = nativeGroup->GetGUID().GetRawValue();
    for (auto guid : _characters)
    {
        PlayerbotPve::PveStoredMember member;
        member.Member.Guid = guid.GetRawValue();
        oldGroup.Members.push_back(member);
    }
    PlayerbotPve::PveAuthoritySource cleanupPolicy;
    auto cleanupWitness = cleanupPolicy.Capture();
    EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
              PlayerbotPve::PveRecoveryNativeState::Present);
    // Supplied ongoing action delay makes the group transition independent of whether the
    // preceding native fight happened to leave a drink/rest duration active.
    healerAi->PlayerbotAIBase::SetActionDuration(30000);
    RecordProperty("native_post_disband_strategy_supplied_action_delay_ms", 30000);
    nativeGroup->Disband();
    _group.Clear();
    EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
              PlayerbotPve::PveRecoveryNativeState::Cleared);
    cleanupPolicy.Revoke();
    EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupWitness).State,
              PlayerbotPve::PveRecoveryNativeState::Unknown);
    oldGroup.Run.GroupGuid = 0;
    EXPECT_EQ(PlayerbotPve::CapturePveNativeRecoveryProof(oldGroup, cleanupPolicy.Capture()).State,
              PlayerbotPve::PveRecoveryNativeState::Unknown);
    RecordProperty("native_recovery_known_group_absence", 1);
    ASSERT_TRUE(WaitUntil(
        [&]
        {
            return healerAi->HasStrategy("holy dps", BOT_STATE_COMBAT) &&
                   !healerAi->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT) &&
                   !healerAi->HasStrategy("avoid aoe", BOT_STATE_COMBAT);
        },
        std::chrono::seconds(15)));
    EXPECT_TRUE(healerAi->IsActionDurationActive());
    RecordProperty("native_post_disband_strategy_preserves_action_delay", 1);
    RecordProperty("native_random_healer_returns_to_solo_defaults", 1);
    ASSERT_NO_FATAL_FAILURE(LogoutNativeParty());
}
}  // namespace

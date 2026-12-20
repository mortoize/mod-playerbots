/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotAdminMgr.h"
#include "AsyncCallbackProcessor.h"
#include "CharacterAdmissionMgr.h"
#include "CharacterCache.h"
#include "Chat.h"
#include "CommandReply.h"
#include "DatabaseEnv.h"
#include "FeatureAccessMgr.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAccess.h"
#include "PlayerbotAdminModel.h"
#include "PlayerbotMgr.h"
#include "PlayerbotRepository.h"
#include "PlayerbotsDatabase.h"
#include "QueryCallback.h"
#include "Random.h"
#include "RandomPlayerbotMgr.h"
#include "Realm.h"
#include "Transaction.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include <atomic>
#include <charconv>
#include <chrono>
#include <iomanip>
#include <map>
#include <mutex>
#include <numeric>
#include <set>
#include <sstream>
#include <thread>
#include <tuple>
#include <unordered_map>

namespace PlayerbotAdmin
{
namespace
{
constexpr char IdentitySource[] = "mod-playerbots-admin";
std::string Json(std::string const& value) { return FeatureAccessMgr::Escape(value); }
std::string NewId()
{
    std::ostringstream out;
    for (uint8 i = 0; i < 4; ++i)
        out << std::hex << std::setw(8) << std::setfill('0') << urand(0, UINT32_MAX);
    return out.str();
}
std::string Identity(std::string const& data)
{
    std::istringstream input(data);
    uint32 version = 0;
    std::array<uint32, 4> words{};
    if (!(input >> version) || version != 1)
        return {};
    std::ostringstream out;
    for (uint32& word : words)
    {
        if (!(input >> word))
            return {};
        out << std::hex << std::setw(8) << std::setfill('0') << word;
    }
    std::string trailing;
    return input >> trailing ? "" : out.str();
}
std::string IdentityData(std::string const& id)
{
    std::ostringstream out;
    out << 1;
    for (uint8 i = 0; i < 4; ++i)
        out << ' ' << std::stoul(id.substr(i * 8, 8), nullptr, 16);
    return out.str();
}
struct Registry
{
    uint32 Account = 0;
    std::string Kind;
    uint64 Revision = 1;
};
struct Logout
{
    ObjectGuid Guid;
    std::shared_ptr<WorldSession> Session;
    CharacterDatabaseTransaction CharacterBatch;
    PlayerbotsDatabaseTransaction AiBatch;
    std::string Token;
    std::string Incarnation;
    uint32 Account = 0;
    bool Cancelled = false;
    std::weak_ptr<WorldSession> SourceSession;

    bool CharacterAck = false;
    bool AiAck = false;
    bool CharacterPending = false;
    bool AiPending = false;
    bool CharacterRetryAllowed = true;
    bool AiRetryAllowed = true;
    uint32 Attempts = 0;
    uint64 Retry = 0;
    std::vector<std::function<void(bool)>> Callbacks;
};
struct Operation;
struct HistorySnapshot
{
    Snapshot Cursor;
    std::vector<std::string> Items;
};
struct State
{
    std::mutex Gate;
    std::atomic<bool> Ready{false};
    std::atomic<bool> Stopping{false};
    std::atomic<bool> Loading{false};
    uint32 Bootstrap = 0;
    bool BootstrapFailed = false;
    bool JournalRecovered = false;
    uint64 CatalogGeneration = 0;
    uint32 Batches = 0;
    uint64 Now = 0;
    uint64 Refresh = 0;
    uint64 StartWindow = 0;
    uint32 WindowStarts = 0;
    std::unordered_map<uint32, std::string> AllowedIdentities;
    std::set<uint32> Blocked;
    std::set<uint32> HeldGuids;
    std::set<uint32> StaleFences;
    std::set<uint32> RevokedControls;
    std::map<uint32, uint64> RevokedSince;
    std::set<uint32> PendingControls;
    std::set<uint32> UncertainControls;
    uint64 ControlGeneration = 0;
    uint64 ControlRetry = 0;
    bool ControlQueryPending = false;
    std::set<uint32> LiveSaveFences;
    std::map<uint32, uint8> Roles;
    std::map<uint32, std::string> AccountNames;
    std::map<std::pair<uint32, std::string>, Registry> RegistryRows;
    std::set<std::pair<uint32, std::string>> Holds;
    std::unordered_map<uint32, Bot> Catalog;
    std::map<std::string, Snapshot> Snapshots;
    std::map<std::string, HistorySnapshot> HistorySnapshots;
    std::map<uint32, std::shared_ptr<Logout>> Logouts;
    std::map<uint32, uint64> SystemRetry;
    std::vector<std::shared_ptr<Operation>> Operations;
    std::vector<std::tuple<ObjectGuid, std::function<void(bool)>, std::string>> LogoutRequests;
    AsyncCallbackProcessor<QueryCallback> Queries;
    AsyncCallbackProcessor<TransactionCallback> Transactions;
    std::unique_ptr<DatabaseWorkerPool<CharacterDatabaseConnection>> CharacterReads;
};
State Store;
QueryCallback ReadCharacter(CharacterDatabasePreparedStatement* statement)
{
    // Keep catalog/identity/receipt reads off the bulk respawn and character-write queue.
    // During final shutdown a late callback can safely use the still-open core pool.
    return Store.CharacterReads ? Store.CharacterReads->AsyncQuery(statement) : CharacterDatabase.AsyncQuery(statement);
}
void RefreshCatalog();
void PublishGate()
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    // Keep the last complete identity view while batches for a new view are still in flight.
    if (!Store.Loading)
    {
        Store.AllowedIdentities.clear();
        for (auto const& [guid, bot] : Store.Catalog)
            if (bot.IdentityReady && bot.Kind != "candidate" && bot.Kind != "legacy")
                Store.AllowedIdentities[guid] = bot.Incarnation;
    }
    Store.Blocked.clear();
    Store.HeldGuids.clear();
    for (auto const& [guid, incarnation] : Store.AllowedIdentities)
    {
        if (Store.Holds.count({guid, incarnation}))
        {
            Store.HeldGuids.insert(guid);
            Store.Blocked.insert(guid);
        }
    }
    for (auto const& entry : Store.Logouts)
        Store.Blocked.insert(entry.first);
}

void FinishBatch(uint64 generation)
{
    if (generation != Store.CatalogGeneration)
        return;
    if (--Store.Batches)
        return;
    Store.Loading = false;
    Store.Ready = true;
    Store.Refresh = Store.Now + 30000;
    PublishGate();
}
void ReadCharacters(std::vector<uint32> accounts, uint64 generation)
{
    auto stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_MANAGED_CHARACTER_BATCH);
    for (uint8 i = 0; i < 128; ++i)
        stmt->SetData(i, i < accounts.size() ? accounts[i] : uint32(0));
    stmt->SetData(128, IdentitySource);
    Store.Queries.AddCallback(ReadCharacter(stmt))
        .WithPreparedCallback(
            [accounts, generation](PreparedQueryResult result)
            {
                if (generation != Store.CatalogGeneration)
                    return;
                if (!result)
                {
                    ++Store.CatalogGeneration;
                    Store.Loading = false;
                    Store.Ready = false;
                    Store.Refresh = Store.Now + 5000;
                    return;
                }
                auto identities = CharacterDatabase.BeginTransaction();
                auto bindings = PlayerbotsDatabase.BeginTransaction();
                std::vector<Bot> rebound;
                do
                {
                    Field* f = result->Fetch();
                    if (f[0].IsNull())
                        continue;
                    Bot bot;
                    bot.Guid = f[0].Get<uint32>();
                    bot.Account = f[1].Get<uint32>();
                    bot.Name = f[2].Get<std::string>();
                    bot.Race = f[3].Get<uint8>();
                    bot.Class = f[4].Get<uint8>();
                    bot.Level = f[5].Get<uint8>();
                    bot.Map = f[7].Get<uint16>();
                    bot.Zone = f[8].Get<uint16>();
                    bot.X = f[9].Get<float>();
                    bot.Y = f[10].Get<float>();
                    bot.Z = f[11].Get<float>();
                    bot.Orientation = f[12].Get<float>();
                    bot.Faction =
                        (bot.Race == 1 || bot.Race == 3 || bot.Race == 4 || bot.Race == 7 || bot.Race == 11) ? 0 : 1;
                    bot.Incarnation = f[13].IsNull() ? "" : Identity(f[13].Get<std::string>());
                    auto role = Store.Roles.find(bot.Account);
                    bot.Kind = role == Store.Roles.end() ? "candidate"
                               : role->second == 1       ? "random"
                               : role->second == 2       ? "addclass"
                                                         : "unassigned";
                    auto known = Store.RegistryRows.find({bot.Guid, bot.Incarnation});
                    if (known != Store.RegistryRows.end())
                    {
                        bot.Kind = known->second.Account == bot.Account ? known->second.Kind
                                   : role == Store.Roles.end()          ? "alt"
                                                                        : bot.Kind;
                        bot.Revision = known->second.Revision + (known->second.Account != bot.Account);
                    }
                    if (role == Store.Roles.end() && known == Store.RegistryRows.end() && !bot.Incarnation.empty())
                        bot.Kind = "legacy";
                    bot.Held = Store.Holds.count({bot.Guid, bot.Incarnation});
                    bot.IdentityReady = !bot.Incarnation.empty();
                    bot.AccountName = Store.AccountNames[bot.Account];
                    auto old = Store.Catalog.find(bot.Guid);
                    if (old != Store.Catalog.end())
                        bot.AccountName = old->second.AccountName;
                    if (known != Store.RegistryRows.end() && known->second.Account != bot.Account)
                    {
                        bot.IdentityReady = false;
                        auto update = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPS_ADMIN_REGISTRY);
                        update->SetData(0, realm.Id.Realm);
                        update->SetData(1, bot.Guid);
                        update->SetData(2, bot.Account);
                        update->SetData(3, bot.Incarnation);
                        update->SetData(4, bot.Kind);
                        bindings->Append(update);
                        rebound.push_back(bot);
                    }
                    Store.Catalog[bot.Guid] = bot;
                    if (role != Store.Roles.end() && f[13].IsNull())
                    {
                        auto insert = CharacterDatabase.GetPreparedStatement(CHAR_INS_MANAGED_CHARACTER_IDENTITY);
                        insert->SetData(0, bot.Guid);
                        insert->SetData(1, IdentitySource);
                        insert->SetData(2, IdentityData(NewId()));
                        identities->Append(insert);
                    }
                } while (result->NextRow());
                if (bindings->GetSize())
                {
                    ++Store.Batches;
                    Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(bindings))
                        .AfterComplete(
                            [generation, rebound](bool ok)
                            {
                                if (generation != Store.CatalogGeneration)
                                    return;
                                if (!ok)
                                {
                                    ++Store.CatalogGeneration;
                                    Store.Loading = false;
                                    Store.Ready = false;
                                    Store.Refresh = Store.Now + 5000;
                                    return;
                                }
                                for (auto const& bot : rebound)
                                {
                                    Store.RegistryRows[{bot.Guid, bot.Incarnation}] = {bot.Account, bot.Kind,
                                                                                       bot.Revision};
                                    auto current = Store.Catalog.find(bot.Guid);
                                    if (current != Store.Catalog.end() &&
                                        current->second.Incarnation == bot.Incarnation &&
                                        current->second.Account == bot.Account)
                                        current->second.IdentityReady = true;
                                }
                                FinishBatch(generation);
                            });
                }
                if (identities->GetSize())
                {
                    Store.Transactions.AddCallback(CharacterDatabase.AsyncCommitTransaction(identities))
                        .AfterComplete(
                            [accounts, generation](bool ok)
                            {
                                if (generation != Store.CatalogGeneration)
                                    return;
                                if (ok)
                                    ReadCharacters(accounts, generation);
                                else
                                {
                                    ++Store.CatalogGeneration;
                                    Store.Loading = false;
                                    Store.Ready = false;
                                    Store.Refresh = Store.Now + 5000;
                                }
                            });
                }
                else
                    FinishBatch(generation);
            });
}
void LoadCatalogCharacters()
{
    if (Store.Stopping)
        return;
    Store.Loading = true;
    uint64 const generation = ++Store.CatalogGeneration;
    std::set<uint32> ids;
    for (auto const& row : Store.Roles)
        ids.insert(row.first);
    for (auto const& row : Store.RegistryRows)
    {
        ids.insert(row.second.Account);
        uint32 current =
            sCharacterCache->GetCharacterAccountIdByGuid(ObjectGuid::Create<HighGuid::Player>(row.first.first));
        if (current)
            ids.insert(current);
    }
    for (auto const& row : sWorldSessionMgr->GetAllSessions())
        ids.insert(row.first);
    std::vector<uint32> all(ids.begin(), ids.end());
    Store.Batches = (all.size() + 127) / 128;
    if (!Store.Batches)
    {
        Store.Batches = 1;
        FinishBatch(generation);
        return;
    }
    // Remove deleted characters when rebuilding; immutable command snapshots retain their own DTOs.
    Store.Catalog.clear();
    for (size_t offset = 0; offset < all.size(); offset += 128)
    {
        std::vector<uint32> batch(all.begin() + offset, all.begin() + std::min(all.size(), offset + 128));
        ReadCharacters(batch, generation);
        auto stmt = LoginDatabase.GetPreparedStatement(LOGIN_SEL_MANAGED_ACCOUNT_BATCH);
        stmt->SetData(0, realm.Id.Realm);
        for (uint8 i = 0; i < 128; ++i)
            stmt->SetData(i + 1, i < batch.size() ? batch[i] : uint32(0));
        Store.Queries.AddCallback(LoginDatabase.AsyncQuery(stmt))
            .WithPreparedCallback(
                [](PreparedQueryResult result)
                {
                    if (!result)
                        return;
                    do
                    {
                        Field* f = result->Fetch();
                        Store.AccountNames[f[0].Get<uint32>()] = f[1].Get<std::string>();
                        for (auto& row : Store.Catalog)
                            if (row.second.Account == f[0].Get<uint32>())
                                row.second.AccountName = f[1].Get<std::string>();
                    } while (result->NextRow());
                });
    }
}
void RefreshCatalog()
{
    if (Store.Loading || Store.Stopping)
        return;
    Store.Loading = true;
    auto roles = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_ACCOUNTS);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(roles))
        .WithPreparedCallback(
            [](PreparedQueryResult result)
            {
                if (!result)
                {
                    Store.Loading = false;
                    Store.Refresh = Store.Now + 5000;
                    return;
                }
                Store.Roles.clear();
                do
                {
                    Field* f = result->Fetch();
                    if (!f[0].IsNull())
                        Store.Roles[f[0].Get<uint32>()] = f[1].Get<uint8>();
                } while (result->NextRow());
                LoadCatalogCharacters();
            });
}

void BootstrapDone(bool ok)
{
    Store.BootstrapFailed = Store.BootstrapFailed || !ok;
    if (--Store.Bootstrap)
        return;
    if (Store.BootstrapFailed)
    {
        Store.Ready = false;
        Store.Refresh = Store.Now + 5000;
    }
    else
        RefreshCatalog();
}

void Runtime(Bot& bot)
{
    uint32 currentAccount =
        sCharacterCache->GetCharacterAccountIdByGuid(ObjectGuid::Create<HighGuid::Player>(bot.Guid));
    if (!currentAccount)
    {
        bot.State = "deleted";
        bot.IdentityReady = false;
        return;
    }
    if (currentAccount != bot.Account)
    {
        bot.Account = currentAccount;
        ++bot.Revision;
        bot.IdentityReady = false;
        bot.AccountName = Store.AccountNames[currentAccount];
        auto role = Store.Roles.find(currentAccount);
        bot.Kind = role == Store.Roles.end() ? "alt"
                   : role->second == 1       ? "random"
                   : role->second == 2       ? "addclass"
                                             : "unassigned";
    }

    auto parked = Store.Logouts.find(bot.Guid);
    if (parked != Store.Logouts.end() && parked->second->Session)
    {
        bot.State = "logging_out";
        bot.Busy = true;
        return;
    }
    Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(bot.Guid));
    if (!player)
    {
        bot.State = Store.Logouts.count(bot.Guid)                                                      ? "logging_out"
                    : PlayerbotHolder::HasPendingLogin(ObjectGuid::Create<HighGuid::Player>(bot.Guid)) ? "loading"
                                                                                                       : "offline";
        return;
    }
    WorldSession* session = player->GetSession();
    if (!session)
        return;
    PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    bot.HumanClient = session->GetSessionOrigin() == SessionOrigin::HumanClient;
    bot.HasAi = ai;
    bot.AiEpoch = ai ? ai->GetInstanceEpoch() : 0;
    bot.State = bot.HumanClient ? "human_online" : player->IsInWorld() && ai ? "online" : "loading";
    if (session->GetSessionOrigin() == SessionOrigin::Unknown)
        bot.State = "unknown_session";
    bot.SessionEpoch = session->GetSessionEpoch();
    bot.Map = player->GetMapId();
    bot.Zone = player->GetZoneId();
    bot.Instance = player->GetInstanceId();
    bot.Level = player->GetLevel();
    bot.X = player->GetPositionX();
    bot.Y = player->GetPositionY();
    bot.Z = player->GetPositionZ();
    bot.Orientation = player->GetOrientation();
    bot.Master = ai && ai->GetMaster() ? ai->GetMaster()->GetGUID().GetCounter() : 0;
    bot.Control = bot.Master ? "assigned" : "autonomous";
    bot.AiState = ai ? std::to_string(ai->GetState()) : "none";
    bot.Busy = player->IsInCombat() || player->IsBeingTeleported() || player->InBattleground() ||
               player->InBattlegroundQueue() || player->IsInFlight() || player->GetTransport() ||
               player->GetTradeData() || player->GetLootGUID() ||
               (player->GetGroup() && player->GetGroup()->isLFGGroup()) || session->IsLoggingOut() ||
               Store.Logouts.count(bot.Guid);
    if (bot.HumanClient && ai)
        bot.Kind = "self";
}
std::vector<Bot> Catalog()
{
    std::vector<Bot> result;
    result.reserve(Store.Catalog.size());
    for (auto const& row : Store.Catalog)
    {
        Bot bot = row.second;
        Runtime(bot);
        result.push_back(std::move(bot));
    }
    return result;
}
std::string BotJson(Bot const& bot)
{
    return "{\"guid\":" + Json(std::to_string(bot.Guid)) + ",\"name\":" + Json(bot.Name) +
           ",\"accountId\":" + Json(std::to_string(bot.Account)) + ",\"accountName\":" + Json(bot.AccountName) +
           ",\"kind\":" + Json(bot.Kind) + ",\"state\":" + Json(bot.State) + ",\"control\":" + Json(bot.Control) +
           ",\"masterGuid\":" + Json(std::to_string(bot.Master)) + ",\"incarnation\":" + Json(bot.Incarnation) +
           ",\"revision\":" + Json(std::to_string(bot.Revision)) +
           ",\"sessionEpoch\":" + Json(std::to_string(bot.SessionEpoch)) +
           ",\"aiEpoch\":" + Json(std::to_string(bot.AiEpoch)) + ",\"level\":" + std::to_string(bot.Level) +
           ",\"class\":" + std::to_string(bot.Class) + ",\"race\":" + std::to_string(bot.Race) +
           ",\"faction\":" + std::to_string(bot.Faction) + ",\"map\":" + Json(std::to_string(bot.Map)) +
           ",\"zone\":" + Json(std::to_string(bot.Zone)) + ",\"instance\":" + Json(std::to_string(bot.Instance)) +
           ",\"aiState\":" + Json(bot.AiState) + ",\"position\":{\"x\":" + std::to_string(bot.X) +
           ",\"y\":" + std::to_string(bot.Y) + ",\"z\":" + std::to_string(bot.Z) +
           ",\"orientation\":" + std::to_string(bot.Orientation) + "}" +
           ",\"humanClient\":" + (bot.HumanClient ? "true" : "false") +
           ",\"identityReady\":" + (bot.IdentityReady ? "true" : "false") +
           ",\"held\":" + (bot.Held ? "true" : "false") + "}";
}
std::string AiDetail(Bot const& bot)
{
    Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(bot.Guid));
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    if (!player || !ai)
        return "null";
    std::string data = "{\"health\":" + std::to_string(player->GetHealth()) +
                       ",\"maxHealth\":" + std::to_string(player->GetMaxHealth()) +
                       ",\"groupGuid\":" + Json(player->GetGroup() ? player->GetGroup()->GetGUID().ToString() : "0") +
                       ",\"strategies\":[";
    for (uint8 state = 0; state < BOT_STATE_MAX; ++state)
    {
        if (state)
            data += ",";
        data += "[";
        bool first = true;
        for (auto const& strategy : ai->GetStrategies(static_cast<BotState>(state)))
        {
            if (!first)
                data += ",";
            first = false;
            data += Json(strategy);
        }
        data += "]";
    }
    return data + "]}";
}

}  // namespace

bool Ready()
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    return Store.Ready && !Store.Stopping && !Store.Loading;
}
bool IsHeld(ObjectGuid guid)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    uint32 id = guid.GetCounter();
    return Store.HeldGuids.count(id) || Store.PendingControls.count(id) || Store.UncertainControls.count(id);
}
bool IsBlocked(ObjectGuid guid)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    uint32 id = guid.GetCounter();
    return Store.RevokedControls.count(id) || Store.StaleFences.count(id) || Store.Blocked.count(id) ||
           Store.LiveSaveFences.count(id) || Store.PendingControls.count(id) || Store.UncertainControls.count(id);
}
bool IsSystemAccount(uint32 account)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    return Store.Roles.contains(account);
}
bool IsManagedCharacter(ObjectGuid guid)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    return std::any_of(Store.RegistryRows.begin(), Store.RegistryRows.end(),
                       [guid](auto const& row) { return row.first.first == guid.GetCounter(); });
}
bool IsSaving(ObjectGuid guid)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    return Store.LiveSaveFences.count(guid.GetCounter()) || PlayerbotRepository::instance().IsPending(guid);
}
bool LoginAllowed(ObjectGuid guid)
{
    if (!CharacterAdmissionMgr::Instance().CanLoad(guid.GetCounter()))
        return false;

    std::lock_guard<std::mutex> lock(Store.Gate);
    return Store.Ready && !Store.Stopping && Store.AllowedIdentities.count(guid.GetCounter()) &&
           !Store.Blocked.count(guid.GetCounter()) && !Store.PendingControls.count(guid.GetCounter()) &&
           !Store.UncertainControls.count(guid.GetCounter());
}
std::string GetCharacterIdentity(Player* player)
{
    if (!player)
        return {};
    std::string data;
    for (uint32 i = 0; i < 5; ++i)
        data += (i ? " " : "") + std::to_string(player->GetPlayerSetting(IdentitySource, i).value);
    return Identity(data);
}
bool ValidateLoadedIdentity(Player* bot)
{
    if (!sPlayerbotAIConfig.Enabled || !bot || !LoginAllowed(bot->GetGUID()))
        return false;
    auto found = Store.Catalog.find(bot->GetGUID().GetCounter());
    if (found == Store.Catalog.end() || found->second.Account != bot->GetSession()->GetAccountId())
        return false;
    std::string data;
    for (uint32 i = 0; i < 5; ++i)
        data += (i ? " " : "") + std::to_string(bot->GetPlayerSetting(IdentitySource, i).value);
    return Identity(data) == found->second.Incarnation;
}

void Initialize()
{
    CharacterAdmissionMgr::Instance().RegisterCheck(
        "controlled-character-persistence",
        [](uint32 guid)
        {
            ObjectGuid const character = ObjectGuid::Create<HighGuid::Player>(guid);
            if (!Ready())
                return Acore::AdmissionFailure::Busy;

            if (IsSaving(character))
                return Acore::AdmissionFailure::Saving;

            return IsBlocked(character) || IsHeld(character) ? Acore::AdmissionFailure::Busy
                                                             : Acore::AdmissionFailure::None;
        });
    if (!Store.CharacterReads)
    {
        auto reads = std::make_unique<DatabaseWorkerPool<CharacterDatabaseConnection>>();
        auto const* info = CharacterDatabase.GetConnectionInfo();
        std::string connection = info->host + ";" + info->port_or_socket + ";" + info->user + ";" + info->password +
                                 ";" + info->database + ";" + info->ssl;
        reads->SetConnectionInfo(connection, 1, 0);
        if (reads->Open() || !reads->PrepareStatements())
        {
            reads->Close();
            Store.Ready = false;
            Store.Refresh = Store.Now + 5000;
            LOG_ERROR("playerbots", "Playerbot admin character read pool is unavailable; admission remains closed");
            return;
        }
        Store.CharacterReads = std::move(reads);
    }
    PlayerSettingsStore::RegisterPersistentSource(IdentitySource);
    Store.BootstrapFailed = false;
    Store.Bootstrap = Store.JournalRecovered ? 3 : 4;
    if (!Store.JournalRecovered)
    {
        auto recovery = PlayerbotsDatabase.BeginTransaction();
        auto interrupted = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPD_ADMIN_RECOVERY);
        interrupted->SetData(0, realm.Id.Realm);
        recovery->Append(interrupted);
        Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(recovery))
            .AfterComplete(
                [](bool ok)
                {
                    Store.JournalRecovered = ok;
                    BootstrapDone(ok);
                });
    }
    auto roles = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_ACCOUNTS);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(roles))
        .WithPreparedCallback(
            [](PreparedQueryResult result)
            {
                if (result)
                    do
                    {
                        Field* f = result->Fetch();
                        if (!f[0].IsNull())
                            Store.Roles[f[0].Get<uint32>()] = f[1].Get<uint8>();
                    } while (result->NextRow());
                BootstrapDone(bool(result));
            });
    auto registry = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_REGISTRY);
    registry->SetData(0, realm.Id.Realm);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(registry))
        .WithPreparedCallback(
            [](PreparedQueryResult result)
            {
                if (result)
                    do
                    {
                        Field* f = result->Fetch();
                        if (!f[0].IsNull())
                            Store.RegistryRows[{f[0].Get<uint32>(), f[2].Get<std::string>()}] = {
                                f[1].Get<uint32>(), f[3].Get<std::string>(), f[4].Get<uint64>()};
                    } while (result->NextRow());
                BootstrapDone(bool(result));
            });
    auto control = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_CONTROL);
    control->SetData(0, realm.Id.Realm);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(control))
        .WithPreparedCallback(
            [](PreparedQueryResult result)
            {
                if (result)
                    do
                    {
                        Field* f = result->Fetch();
                        if (!f[0].IsNull() && f[2].Get<bool>())
                            Store.Holds.insert({f[0].Get<uint32>(), f[1].Get<std::string>()});
                    } while (result->NextRow());
                BootstrapDone(bool(result));
            });
}

void Observe(Player* player)
{
    if (!player || !sPlayerbotsMgr.GetLifecycleAI(player))
        return;
    uint32 guid = player->GetGUID().GetCounter();
    auto found = Store.Catalog.find(guid);
    if (found == Store.Catalog.end())
    {
        Bot bot;
        bot.Guid = guid;
        bot.Account = player->GetSession()->GetAccountId();
        bot.Name = player->GetName();
        bot.Kind = player->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient ? "self" : "alt";
        Store.Catalog[guid] = bot;
        found = Store.Catalog.find(guid);
    }
    Bot& bot = found->second;
    if (sCharacterCache->GetCharacterAccountIdByGuid(player->GetGUID()) != player->GetSession()->GetAccountId())
        return;
    if (bot.Account != player->GetSession()->GetAccountId())
    {
        bot.Account = player->GetSession()->GetAccountId();
        ++bot.Revision;
    }

    if (!bot.IdentityReady)
    {
        PlayerSetting version = player->GetPlayerSetting(IdentitySource, 0);
        std::string data;
        if (version.value == 1)
        {
            data = "1";
            for (uint32 i = 1; i < 5; ++i)
                data += " " + std::to_string(player->GetPlayerSetting(IdentitySource, i).value);
        }
        else
        {
            data = IdentityData(NewId());
            std::istringstream input(data);
            uint32 word = 0;
            for (uint32 i = 0; i < 5 && input >> word; ++i)
                player->UpdatePlayerSetting(IdentitySource, i, word);
        }
        auto stmt = CharacterDatabase.GetPreparedStatement(CHAR_INS_MANAGED_CHARACTER_IDENTITY);
        stmt->SetData(0, guid);
        stmt->SetData(1, IdentitySource);
        stmt->SetData(2, data);
        auto tx = CharacterDatabase.BeginTransaction();
        tx->Append(stmt);
        uint32 const account = player->GetSession()->GetAccountId();
        uint64 const epoch = player->GetSession()->GetSessionEpoch();
        Store.Transactions.AddCallback(CharacterDatabase.AsyncCommitTransaction(tx))
            .AfterComplete(
                [guid, account, epoch](bool ok)
                {
                    if (!ok)
                        return;
                    auto read = CharacterDatabase.GetPreparedStatement(CHAR_SEL_MANAGED_CHARACTER_IDENTITY);
                    read->SetData(0, guid);
                    read->SetData(1, IdentitySource);
                    Store.Queries.AddCallback(ReadCharacter(read))
                        .WithPreparedCallback(
                            [guid, account, epoch](PreparedQueryResult result)
                            {
                                auto it = Store.Catalog.find(guid);
                                if (!result || it == Store.Catalog.end())
                                    return;
                                Field* f = result->Fetch();
                                if (f[0].IsNull() || f[1].Get<uint32>() != account || f[2].IsNull())
                                    return;
                                std::string const data = f[2].Get<std::string>();
                                std::string const incarnation = Identity(data);
                                if (incarnation.empty())
                                    return;
                                it->second.Incarnation = incarnation;
                                it->second.IdentityReady = true;
                                Player* current =
                                    ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid));
                                if (current && current->GetSession()->GetSessionEpoch() == epoch)
                                {
                                    std::istringstream input(data);
                                    uint32 word = 0;
                                    for (uint32 i = 0; i < 5 && input >> word; ++i)
                                        current->UpdatePlayerSetting(IdentitySource, i, word);
                                    Observe(current);
                                }
                                PublishGate();
                            });
                });
        return;
    }
    if (player->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
        bot.Kind = "self";
    else if (!Store.Roles.count(bot.Account))
        bot.Kind = "alt";
    auto existing = Store.RegistryRows.find({guid, bot.Incarnation});
    if (existing != Store.RegistryRows.end() && existing->second.Account == bot.Account &&
        existing->second.Kind == bot.Kind)
        return;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPS_ADMIN_REGISTRY);
    stmt->SetData(0, realm.Id.Realm);
    stmt->SetData(1, guid);
    stmt->SetData(2, bot.Account);
    stmt->SetData(3, bot.Incarnation);
    stmt->SetData(4, bot.Kind);
    auto tx = PlayerbotsDatabase.BeginTransaction();
    tx->Append(stmt);
    Bot const captured = bot;
    Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
        .AfterComplete(
            [captured](bool ok)
            {
                if (ok)
                    Store.RegistryRows[{captured.Guid, captured.Incarnation}] = {captured.Account, captured.Kind,
                                                                                 captured.Revision};
            });
}

bool Transfer(Player* bot, Player* master, std::string& error)
{
    PlayerbotAI* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
    if (!bot || !ai || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
    {
        error = "REAL_PLAYER";
        return false;
    }
    if (bot->IsInCombat() || bot->IsBeingTeleported() || bot->GetInstanceId() || bot->InBattleground() ||
        bot->IsInFlight())
    {
        error = "BUSY";
        return false;
    }
    Player* previous = ai->GetMaster();
    if (master)
    {
        if (master->GetSession()->GetSessionOrigin() != SessionOrigin::HumanClient || !PlayerbotAccess::CanUse(master))
        {
            error = "MASTER_NOT_ELIGIBLE";
            return false;
        }
        if (previous && previous != master)
        {
            error = "ALREADY_ASSIGNED";
            return false;
        }
        if (master->GetInstanceId() || master->InBattleground() || master->IsBeingTeleported())
        {
            error = "MASTER_BUSY";
            return false;
        }
        auto manager = sPlayerbotsMgr.GetLifecycleMgr(master);
        if (!manager ||
            (previous != master && manager->GetPlayerbotsCount() >= uint32(sPlayerbotAIConfig.MaxAddedBots)))
        {
            error = "MASTER_LIMIT";
            return false;
        }
        Group* group = master->GetGroup();
        if (group && (group->isLFGGroup() || group->isBGGroup() || group->isBFGroup() || group->IsFull()))
        {
            error = "GROUP_FULL_OR_RESTRICTED";
            return false;
        }
        if (!group)
        {
            group = new Group;
            if (!group->Create(master))
            {
                delete group;
                error = "GROUP_CREATE_FAILED";
                return false;
            }
            sGroupMgr->AddGroup(group);
        }
        if (bot->GetGroup() != group)
        {
            if (bot->GetGroup())
                bot->RemoveFromGroup();
            if (!group->AddMember(bot))
            {
                error = "GROUP_ADD_FAILED";
                return false;
            }
        }
    }
    else if (bot->GetGroup())
        bot->RemoveFromGroup();
    if (previous)
        if (auto* manager = sPlayerbotsMgr.GetLifecycleMgr(previous))
            manager->RemoveFromPlayerbotsMap(bot->GetGUID());
    sRandomPlayerbotMgr.RemoveFromPlayerbotsMap(bot->GetGUID());
    ai->SetMaster(master);
    if (master)
        sPlayerbotsMgr.GetLifecycleMgr(master)->AdoptPlayerBot(bot);
    else
        sRandomPlayerbotMgr.AdoptPlayerBot(bot);
    return true;
}

namespace
{
void AppendIdentityGuard(std::shared_ptr<Logout> const& save, Player* bot)
{
    save->Account = bot->GetSession()->GetAccountId();
    save->Incarnation = GetCharacterIdentity(bot);
    save->SourceSession = PlayerbotHolder::GetOwnedSession(bot->GetGUID());
    auto guard = CharacterDatabase.GetPreparedStatement(CHAR_GUARD_MANAGED_CHARACTER);
    guard->SetData(0, IdentitySource);
    guard->SetData(1, bot->GetGUID().GetCounter());
    guard->SetData(2, save->Account);
    guard->SetData(3, save->Incarnation.empty() ? "invalid" : IdentityData(save->Incarnation));
    save->CharacterBatch->AppendGuard(guard);
}
void CommitSave(std::shared_ptr<Logout> const& save)
{
    auto characterReceipt = [save]()
    {
        save->CharacterPending = true;
        auto stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_MANAGED_SAVE_RECEIPT);
        stmt->SetData(0, save->Token);
        Store.Queries.AddCallback(ReadCharacter(stmt))
            .WithPreparedCallback(
                [save](PreparedQueryResult result)
                {
                    // A successful sentinel query proves either presence or absence. An error proves neither.
                    if (result)
                    {
                        save->CharacterAck = !result->Fetch()[0].IsNull();
                        if (!save->CharacterAck)
                        {
                            auto identity = CharacterDatabase.GetPreparedStatement(CHAR_SEL_MANAGED_CHARACTER_IDENTITY);
                            identity->SetData(0, save->Guid.GetCounter());
                            identity->SetData(1, IdentitySource);
                            Store.Queries.AddCallback(ReadCharacter(identity))
                                .WithPreparedCallback(
                                    [save](PreparedQueryResult current)
                                    {
                                        if (!current)
                                            return;
                                        Field* f = current->Fetch();
                                        save->Cancelled = save->Incarnation.empty() || f[0].IsNull() ||
                                                          f[1].Get<uint32>() != save->Account || f[2].IsNull() ||
                                                          Identity(f[2].Get<std::string>()) != save->Incarnation;
                                        save->CharacterRetryAllowed = !save->Cancelled;
                                    });
                        }
                    }
                    save->CharacterPending = false;
                });
    };
    auto aiReceipt = [save]()
    {
        save->AiPending = true;
        auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_SAVE_RECEIPT);
        stmt->SetData(0, save->Token);
        Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
            .WithPreparedCallback(
                [save](PreparedQueryResult result)
                {
                    if (result)
                    {
                        save->AiAck = !result->Fetch()[0].IsNull();
                        save->AiRetryAllowed = !save->AiAck;
                    }
                    save->AiPending = false;
                });
    };
    if (!save->CharacterAck && !save->CharacterPending)
    {
        if (!save->CharacterRetryAllowed)
            characterReceipt();
        else
        {
            save->CharacterPending = true;
            save->CharacterRetryAllowed = false;
            Store.Transactions.AddCallback(CharacterDatabase.AsyncCommitTransaction(save->CharacterBatch->Clone()))
                .AfterComplete(
                    [save, characterReceipt](bool ok)
                    {
                        save->CharacterPending = false;
                        if (ok)
                            save->CharacterAck = true;
                        else
                            characterReceipt();
                    });
        }
    }
    if (!save->AiAck && !save->AiPending)
    {
        if (!save->AiRetryAllowed)
            aiReceipt();
        else
        {
            save->AiPending = true;
            save->AiRetryAllowed = false;
            PlayerbotRepository::instance().Commit(save->Guid, save->AiBatch->Clone(),
                                                   [save, aiReceipt](bool ok)
                                                   {
                                                       save->AiPending = false;
                                                       if (ok)
                                                           save->AiAck = true;
                                                       else
                                                           aiReceipt();
                                                   });
        }
    }
    constexpr std::array<uint32, 4> backoff{1000, 5000, 15000, 60000};
    save->Retry = Store.Now + backoff[std::min<size_t>(save->Attempts++, backoff.size() - 1)];
}

void StartLogout(ObjectGuid guid, std::function<void(bool)> callback, std::string operationId)
{
    auto existing = Store.Logouts.find(guid.GetCounter());
    if (existing != Store.Logouts.end())
    {
        if (existing->second->Session)
        {
            if (callback)
                existing->second->Callbacks.push_back(std::move(callback));
        }
        else
        {
            // A live save is not a logout. Wait for its immutable batch, then prepare a real logout.
            RequestLogout(guid, std::move(callback), std::move(operationId));
        }
        return;
    }
    Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
    if (!bot || bot->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
    {
        if (!bot)
        {
            auto owner = PlayerbotHolder::GetOwnedSession(guid);
            if (owner && !owner->GetPlayer())
                PlayerbotHolder::ReleaseOwnedSession(guid);
        }
        if (callback)
            callback(false);
        return;
    }
    if (!FeatureAccessMgr::Instance().PrepareCompanionExit(bot))
    {
        RequestLogout(guid, std::move(callback), std::move(operationId));
        return;
    }
    auto sessionOwner = PlayerbotHolder::GetOwnedSession(guid);
    if (!sessionOwner || sessionOwner.get() != bot->GetSession())
    {
        if (callback)
            callback(false);
        return;
    }
    auto save = std::make_shared<Logout>();
    save->Guid = guid;
    save->Token = operationId.empty() ? NewId() : operationId;
    save->CharacterBatch = CharacterDatabase.BeginTransaction();
    AppendIdentityGuard(save, bot);
    save->AiBatch = PlayerbotsDatabase.BeginTransaction();
    if (callback)
        save->Callbacks.push_back(std::move(callback));
    if (ai)
        PlayerbotRepository::instance().Save(ai, save->AiBatch);
    auto marker = Store.Catalog.find(guid.GetCounter());
    std::string incarnation = marker == Store.Catalog.end() ? "" : marker->second.Incarnation;
    auto aiReceipt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ADMIN_SAVE_RECEIPT);
    aiReceipt->SetData(0, save->Token);
    aiReceipt->SetData(1, save->Token);
    aiReceipt->SetData(2, guid.GetCounter());
    aiReceipt->SetData(3, incarnation);
    save->AiBatch->Append(aiReceipt);
    auto characterReceipt = CharacterDatabase.GetPreparedStatement(CHAR_INS_MANAGED_SAVE_RECEIPT);
    characterReceipt->SetData(0, save->Token);
    characterReceipt->SetData(1, guid.GetCounter());
    save->CharacterBatch->Append(characterReceipt);
    Player* master = ai ? ai->GetMaster() : nullptr;
    if (master)
        if (auto* manager = sPlayerbotsMgr.GetLifecycleMgr(master))
            manager->RemoveFromPlayerbotsMap(guid);
    sRandomPlayerbotMgr.RemoveFromPlayerbotsMap(guid);
    if (bot->GetGroup())
        bot->RemoveFromGroup();
    if (ai)
        ai->SetMaster(nullptr);
    WorldSession* session = bot->GetSession();
    if (!session->PrepareTrackedLogout(save->CharacterBatch))
    {
        for (auto const& done : save->Callbacks)
            done(false);
        return;
    }
    save->Session = std::move(sessionOwner);
    PlayerbotHolder::ReleaseOwnedSession(guid);
    Store.Logouts[guid.GetCounter()] = save;
    PublishGate();
    CommitSave(save);
}
}  // namespace
void RequestLogout(ObjectGuid guid, std::function<void(bool)> complete, std::string operationId)
{
    std::lock_guard<std::mutex> lock(Store.Gate);
    for (auto& pending : Store.LogoutRequests)
    {
        if (std::get<0>(pending) != guid)
            continue;
        if (complete)
        {
            auto old = std::move(std::get<1>(pending));
            std::get<1>(pending) = [old = std::move(old), next = std::move(complete)](bool ok)
            {
                if (old)
                    old(ok);
                next(ok);
            };
        }
        if (std::get<2>(pending).empty())
            std::get<2>(pending) = std::move(operationId);
        return;
    }
    Store.LogoutRequests.emplace_back(guid, std::move(complete), std::move(operationId));
}

namespace
{
struct Operation
{
    CommandExecutionContext Context;
    std::shared_ptr<CommandReply> Reply;
    std::string Action, Selector, Id, Request, Payload, Error, Phase = "authorize", MasterSelector, DestinationSelector,
                                                               Reason;
    std::map<std::string, std::string> Options;
    Bot Target;
    Bot Master;
    uint64 ActorGeneration = 0;
    uint64 Created = 0;
    uint64 Started = 0;
    bool JsonOutput = true;
    bool Pending = false;
    bool Done = false;
    bool Issued = false;
    bool EffectDone = false;
    bool HoldCommitted = false;
    bool Accepted = false;
    bool TimedOut = false;
    std::string Status = "pending";
    std::vector<std::pair<std::shared_ptr<CommandReply>, bool>> Followers;

    bool System = false;
    std::string ReportedPhase;
    std::weak_ptr<WorldSession> LoginSession;
    uint64 ProgressRetry = 0;
    bool ProgressPending = false;
    uint64 PersistRetry = 0;
};
bool Number(std::string const& text, uint32& value)
{
    if (text.empty())
        return false;
    auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}
std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}
std::string SourceName(uint8 source)
{
    static constexpr std::array<char const*, 5> names{"unknown", "ingame", "console", "soap", "remote_access"};
    return source < names.size() ? names[source] : names[0];
}
void Reply(std::shared_ptr<Operation> const& op, bool ok, std::string const& data, std::string const& code = {})
{
    std::string const json = FeatureAccessMgr::Envelope(ok, data, code);
    std::string const text = ok ? (!op->Request.empty() && !op->Id.empty()
                                       ? "operation=" + op->Id + " status=" + op->Status + " phase=" + op->Phase
                                       : data)
                                : code + ": " + data;
    if (op->Reply)
    {
        op->Reply->Complete(op->JsonOutput ? json : text);
        op->Reply.reset();
    }
    for (auto const& [reply, jsonOutput] : op->Followers)
        reply->Complete(jsonOutput ? json : text);
    op->Followers.clear();
}

void Error(std::shared_ptr<Operation> const& op, std::string const& code)
{
    Reply(op, false, code, code);
    op->Done = true;
}
std::string OperationJson(std::shared_ptr<Operation> const& op, std::string const& status)
{
    return "{\"operationId\":" + Json(op->Id) + ",\"status\":" + Json(status) + ",\"action\":" + Json(op->Action) +
           ",\"requestId\":" + Json(op->Request) + ",\"source\":" + Json(SourceName(uint8(op->Context.Source))) +
           ",\"phase\":" + Json(op->Phase) + ",\"guid\":" + Json(std::to_string(op->Target.Guid)) +
           ",\"incarnation\":" + Json(op->Target.Incarnation) +
           ",\"sessionEpoch\":" + Json(std::to_string(op->Target.SessionEpoch)) +
           ",\"aiEpoch\":" + Json(std::to_string(op->Target.AiEpoch)) +
           ",\"bindingRevision\":" + Json(std::to_string(op->Target.Revision)) +
           ",\"masterGuid\":" + Json(std::to_string(op->Master.Guid)) +
           ",\"masterEpoch\":" + Json(std::to_string(op->Master.SessionEpoch)) +
           ",\"actorGeneration\":" + Json(std::to_string(op->ActorGeneration)) +
           ",\"accountId\":" + Json(std::to_string(op->Target.Account)) + ",\"reason\":" + Json(op->Reason) +
           ",\"system\":" + (op->System ? "true" : "false") + ",\"saveToken\":" + Json(op->Id) +
           ",\"saveAcknowledged\":" +
           (op->Phase == "save_acknowledged" || op->Phase == "drain_acknowledged" || op->Phase == "ai_save_acknowledged"
                ? "true"
                : "false") +
           "}";
}

std::string Timestamp(std::string value)
{
    std::replace(value.begin(), value.end(), ' ', 'T');
    return value.empty() ? "" : value + "Z";
}
std::string StoredOperationJson(Field* fields)
{
    return "{\"operationId\":" + Json(fields[0].Get<std::string>()) +
           ",\"status\":" + Json(fields[2].Get<std::string>()) + ",\"action\":" + Json(fields[12].Get<std::string>()) +
           ",\"requestId\":" + Json(fields[11].Get<std::string>()) +
           ",\"source\":" + Json(SourceName(fields[10].Get<uint8>())) +
           ",\"payload\":" + Json(fields[1].Get<std::string>()) + ",\"identity\":" + fields[6].Get<std::string>() +
           ",\"result\":" + (fields[3].Get<std::string>().empty() ? "null" : fields[3].Get<std::string>()) +
           ",\"createdAt\":" + Json(Timestamp(fields[7].Get<std::string>())) +
           ",\"updatedAt\":" + Json(Timestamp(fields[8].Get<std::string>())) +
           ",\"actor\":" + Json(fields[9].Get<std::string>()) + "}";
}
void Persist(std::shared_ptr<Operation> const& op, std::string state, std::string error = {})
{
    op->Pending = true;
    auto tx = PlayerbotsDatabase.BeginTransaction();
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPD_ADMIN_OPERATION);
    stmt->SetData(0, state);
    stmt->SetData(1, error.empty() ? OperationJson(op, state) : FeatureAccessMgr::Envelope(false, error, error));
    stmt->SetData(2, op->Id);
    tx->Append(stmt);
    Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
        .AfterComplete(
            [op, state, error](bool ok)
            {
                op->Pending = false;
                if (!ok)
                {
                    op->PersistRetry = Store.Now + 5000;
                    op->Phase = "persist:" + state;
                    op->Error = error;
                    return;
                }
                op->Status = state;
                if (state == "interrupted" && op->EffectDone)
                {
                    Persist(op, "completed");
                    return;
                }
                if (state == "running")
                    op->Phase = "apply";
                else
                {
                    op->Done = true;
                    op->Error = error;
                }
            });
}
void RecordProgress(std::shared_ptr<Operation> const& op)
{
    if (!op->Issued || op->Pending || op->ProgressPending || op->ReportedPhase == op->Phase ||
        Store.Now < op->ProgressRetry)
        return;
    op->ReportedPhase = op->Phase;
    op->ProgressPending = true;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPD_ADMIN_PROGRESS);
    stmt->SetData(0, OperationJson(op, "running"));
    stmt->SetData(1, op->Id);
    auto tx = PlayerbotsDatabase.BeginTransaction();
    tx->Append(stmt);
    Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
        .AfterComplete(
            [op](bool ok)
            {
                op->ProgressPending = false;
                if (!ok)
                {
                    op->ReportedPhase.clear();
                    op->ProgressRetry = Store.Now + 5000;
                }
            });
}
Bot Resolve(std::string const& selector)
{
    uint32 guid = 0;
    if (selector.rfind("guid:", 0) == 0)
    {
        if (!Number(selector.substr(5), guid))
            return {};
    }
    else if (selector.rfind("name:", 0) == 0)
    {
        for (auto const& row : Store.Catalog)
            if (Lower(row.second.Name) == Lower(selector.substr(5)))
            {
                guid = row.first;
                break;
            }
    }
    auto found = Store.Catalog.find(guid);
    if (found != Store.Catalog.end())
    {
        Bot bot = found->second;
        Runtime(bot);
        return bot;
    }
    // Online human destinations/masters are valid selectors, but never become bot candidates here.
    if (guid)
    {
        if (Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid)))
        {
            Bot human;
            human.Guid = guid;
            human.Account = player->GetSession()->GetAccountId();
            human.Name = player->GetName();
            Runtime(human);
            return human;
        }
    }
    return {};
}
bool FreshActor(std::shared_ptr<Operation> const& op)
{
    if (op->System || op->Context.IsLocalConsole())
        return true;
    auto actor = FeatureAccessMgr::Instance().Get(op->Context.AccountId);
    if (!actor)
        return false;
    if (!actor->Exists || actor->Security < SEC_GAMEMASTER)
    {
        if (op->Id.empty())
            Error(op, "NOT_AUTHORIZED");
        else
            Persist(op, "cancelled", "NOT_AUTHORIZED");
        return false;
    }
    op->Context.Security = actor->Security;
    if (!op->ActorGeneration)
        op->ActorGeneration = actor->Generation;
    else if (op->ActorGeneration != actor->Generation && !op->Issued)
    {
        if (op->Id.empty())
            Error(op, "AUTHORIZATION_CHANGED");
        else
            Persist(op, "cancelled", "AUTHORIZATION_CHANGED");
        return false;
    }
    return true;
}
bool SnapshotCapacity(std::shared_ptr<Operation> const& op)
{
    uint32 actor = 0;
    for (auto const& row : Store.Snapshots)
        actor += row.second.Actor == op->Context.Principal();
    for (auto const& row : Store.HistorySnapshots)
        actor += row.second.Cursor.Actor == op->Context.Principal();
    return actor < 16 && Store.Snapshots.size() + Store.HistorySnapshots.size() < 64;
}
void HistoryPage(std::shared_ptr<Operation> const& op, HistorySnapshot const& snapshot, uint32 offset)
{
    op->Pending = false;
    uint32 size = op->JsonOutput ? 50 : 20;
    if (op->Options.count("page-size") && (!Number(op->Options.at("page-size"), size) || !size || size > 100))
    {
        Error(op, "INVALID_PAGE_SIZE");
        return;
    }
    if (offset > snapshot.Items.size())
    {
        Error(op, "INVALID_CURSOR");
        return;
    }
    uint32 end = std::min<size_t>(snapshot.Items.size(), size_t(offset) + size);
    std::string items, text;
    for (uint32 i = offset; i < end; ++i)
    {
        if (!items.empty())
            items += ",";
        items += snapshot.Items[i];
        text += snapshot.Items[i] + "\n";
    }
    std::string cursor = end < snapshot.Items.size() ? snapshot.Cursor.Id + ":" + std::to_string(end) : "";
    Reply(op, true,
          op->JsonOutput
              ? "{\"snapshotId\":" + Json(snapshot.Cursor.Id) + ",\"total\":" + std::to_string(snapshot.Items.size()) +
                    ",\"items\":[" + items + "],\"nextCursor\":" + (cursor.empty() ? "null" : Json(cursor)) + "}"
              : text + (cursor.empty() ? "" : "next=" + cursor));
    op->Done = true;
}
void ReadSaveReceipts(std::shared_ptr<Operation> const& op, std::string data)
{
    op->Pending = true;
    auto character = CharacterDatabase.GetPreparedStatement(CHAR_SEL_MANAGED_SAVE_RECEIPT);
    character->SetData(0, op->Selector);
    Store.Queries.AddCallback(ReadCharacter(character))
        .WithPreparedCallback(
            [op, data](PreparedQueryResult characterResult)
            {
                if (op->Done)
                {
                    op->Pending = false;
                    return;
                }
                std::string const characterAck =
                    characterResult ? (characterResult->Fetch()[0].IsNull() ? "false" : "true") : "null";
                auto ai = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_SAVE_RECEIPT);
                ai->SetData(0, op->Selector);
                Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(ai))
                    .WithPreparedCallback(
                        [op, data, characterAck](PreparedQueryResult aiResult) mutable
                        {
                            op->Pending = false;
                            if (op->Done || !FreshActor(op))
                                return;
                            std::string const aiAck =
                                aiResult ? (aiResult->Fetch()[0].IsNull() ? "false" : "true") : "null";
                            data.pop_back();
                            data += ",\"saveReceipts\":{\"character\":" + characterAck + ",\"ai\":" + aiAck + "}}";
                            Reply(op, true, data);
                            op->Done = true;
                        });
            });
}
void ReadEvents(std::shared_ptr<Operation> const& op, std::string data)
{
    op->Pending = true;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_EVENTS);
    stmt->SetData(0, op->Selector);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
        .WithPreparedCallback(
            [op, data](PreparedQueryResult result) mutable
            {
                op->Pending = false;
                if (op->Done)
                    return;
                if (!result)
                {
                    Error(op, "DB_UNAVAILABLE");
                    return;
                }
                if (!FreshActor(op) || op->Done)
                    return;
                std::string events;
                uint32 count = 0;
                bool truncated = false;
                do
                {
                    Field* f = result->Fetch();
                    if (f[0].IsNull())
                        continue;
                    if (count++ >= 100)
                    {
                        truncated = true;
                        break;
                    }
                    std::string event = "{\"eventId\":" + Json(std::to_string(f[0].Get<uint64>())) +
                                        ",\"status\":" + Json(f[1].Get<std::string>()) + ",\"data\":" +
                                        (f[2].Get<std::string>().empty() ? "null" : f[2].Get<std::string>()) +
                                        ",\"createdAt\":" + Json(Timestamp(f[3].Get<std::string>())) + "}";
                    if (data.size() + events.size() + event.size() > 120000)
                    {
                        truncated = true;
                        break;
                    }
                    if (!events.empty())
                        events += ",";
                    events += event;
                } while (result->NextRow());
                data.pop_back();
                data += ",\"events\":[" + events + "],\"eventsTruncated\":" + (truncated ? "true" : "false") + "}";
                ReadSaveReceipts(op, std::move(data));
            });
}
void CompleteRead(std::shared_ptr<Operation> const& op)
{
    auto const& options = op->Options;
    if (op->Action == "show")
    {
        Bot bot = Resolve(op->Selector);
        if (!bot.Guid)
        {
            Error(op, "NOT_FOUND");
            return;
        }
        std::string data = BotJson(bot);
        if (options.count("detail") && options.at("detail") == "ai")
        {
            data.pop_back();
            data += ",\"ai\":" + AiDetail(bot) + "}";
        }
        Reply(op, true,
              op->JsonOutput ? data
                             : std::to_string(bot.Guid) + " " + bot.Name + " account=" + bot.AccountName +
                                   " type=" + bot.Kind + " state=" + bot.State + " held=" + (bot.Held ? "yes" : "no") +
                                   (options.count("detail") ? "\nAI=" + AiDetail(bot) : ""));
        op->Done = true;
        return;
    }
    if (op->Action == "operation" || op->Action == "history")
    {
        op->Pending = true;
        if (op->Action == "operation")
        {
            auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_OPERATION_ID);
            stmt->SetData(0, realm.Id.Realm);
            stmt->SetData(1, op->Selector);
            Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
                .WithPreparedCallback(
                    [op](PreparedQueryResult result)
                    {
                        op->Pending = false;
                        if (!result)
                        {
                            Error(op, "DB_UNAVAILABLE");
                            return;
                        }
                        if (!FreshActor(op) || op->Done)
                            return;
                        Field* f = result->Fetch();
                        if (f[0].IsNull())
                        {
                            Error(op, "NOT_FOUND");
                            return;
                        }
                        ReadEvents(op, StoredOperationJson(f));
                    });
        }
        else
        {
            if (options.count("cursor"))
            {
                auto cursor = options.at("cursor");
                auto split = cursor.find(':');
                uint32 offset = 0;
                auto found = Store.HistorySnapshots.find(cursor.substr(0, split));
                if (split == std::string::npos || !Number(cursor.substr(split + 1), offset) ||
                    found == Store.HistorySnapshots.end() ||
                    !found->second.Cursor.CanRead(op->Context.Principal(), realm.Id.Realm, Store.Now))
                {
                    Error(op, "SNAPSHOT_EXPIRED");
                    return;
                }
                if (options.count("bot"))
                {
                    Error(op, "CURSOR_FILTER_CONFLICT");
                    return;
                }
                HistoryPage(op, found->second, offset);
                return;
            }
            if (!SnapshotCapacity(op))
            {
                Error(op, "SNAPSHOT_LIMIT");
                return;
            }
            uint32 guid = 0;
            if (options.count("bot"))
            {
                std::string selector = options.at("bot");
                if (selector.rfind("guid:", 0) == 0)
                {
                    if (!Number(selector.substr(5), guid) || !guid)
                    {
                        Error(op, "INVALID_BOT");
                        return;
                    }
                }
                else
                {
                    Bot bot = Resolve(selector);
                    if (!bot.Guid)
                    {
                        Error(op, "NOT_FOUND");
                        return;
                    }
                    guid = bot.Guid;
                }
            }
            auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_HISTORY);
            stmt->SetData(0, realm.Id.Realm);
            stmt->SetData(1, guid);
            stmt->SetData(2, guid);
            stmt->SetData(3, "");
            Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
                .WithPreparedCallback(
                    [op](PreparedQueryResult result)
                    {
                        op->Pending = false;
                        if (!result)
                        {
                            Error(op, "DB_UNAVAILABLE");
                            return;
                        }
                        if (!FreshActor(op) || op->Done)
                            return;
                        HistorySnapshot snapshot;
                        snapshot.Cursor = {NewId(), op->Context.Principal(), realm.Id.Realm, Store.Now, {}};
                        do
                        {
                            Field* f = result->Fetch();
                            if (f[0].IsNull())
                                continue;
                            if (snapshot.Items.size() >= 10000)
                            {
                                Error(op, "SNAPSHOT_TOO_LARGE");
                                return;
                            }
                            std::string created = f[6].Get<std::string>(), updated = f[7].Get<std::string>();
                            std::replace(created.begin(), created.end(), ' ', 'T');
                            std::replace(updated.begin(), updated.end(), ' ', 'T');
                            snapshot.Items.push_back("{\"operationId\":" + Json(f[0].Get<std::string>()) +
                                                     ",\"action\":" + Json(f[1].Get<std::string>()) +
                                                     ",\"guid\":" + Json(std::to_string(f[2].Get<uint32>())) +
                                                     ",\"incarnation\":" + Json(f[3].Get<std::string>()) +
                                                     ",\"status\":" + Json(f[4].Get<std::string>()) +
                                                     ",\"createdAt\":" + Json(created + "Z") +
                                                     ",\"updatedAt\":" + Json(updated + "Z") +
                                                     ",\"actor\":" + Json(f[8].Get<std::string>()) +
                                                     ",\"requestId\":" + Json(f[9].Get<std::string>()) +
                                                     ",\"source\":" + Json(SourceName(f[10].Get<uint8>())) + "}");
                        } while (result->NextRow());
                        if (!SnapshotCapacity(op))
                        {
                            Error(op, "SNAPSHOT_LIMIT");
                            return;
                        }
                        std::string id = snapshot.Cursor.Id;
                        auto inserted = Store.HistorySnapshots.emplace(id, std::move(snapshot));
                        HistoryPage(op, inserted.first->second, 0);
                    });
        }
        return;
    }
    Filter filter;
    filter.PageSize = op->JsonOutput ? 50 : 20;
    for (auto const& [key, value] : options)
    {
        uint32 number = 0;
        if (key == "type")
            filter.Kind = value;
        else if (key == "state")
            filter.State = value;
        else if (key == "name")
            filter.Name = value;
        else if (key == "sort")
            filter.Sort = value;
        else if (key == "include-candidates")
            filter.IncludeCandidates = true;
        else if (key == "held")
        {
            if (value != "true" && value != "false")
            {
                Error(op, "INVALID_FILTER");
                return;
            }
            filter.Held = value == "true";
        }
        else if (key == "account")
        {
            if (Number(value, number))
                filter.Account = number;
            else
                for (auto const& bot : Catalog())
                    if (Lower(bot.AccountName) == Lower(value))
                    {
                        filter.Account = bot.Account;
                        break;
                    }
            if (!filter.Account)
            {
                Error(op, "ACCOUNT_NOT_FOUND");
                return;
            }
        }
        else if (key == "master")
        {
            Bot master = Resolve(value);
            if (!master.Guid)
            {
                Error(op, "MASTER_NOT_FOUND");
                return;
            }
            filter.Master = master.Guid;
        }
        else if (key == "map" || key == "zone" || key == "class" || key == "faction" || key == "level-min" ||
                 key == "level-max" || key == "page-size")
        {
            if (!Number(value, number))
            {
                Error(op, "INVALID_FILTER");
                return;
            }
            if (key == "map")
                filter.Map = number;
            if (key == "zone")
                filter.Zone = number;
            if (key == "class")
            {
                if (number > 11)
                {
                    Error(op, "INVALID_FILTER");
                    return;
                }
                filter.Class = number;
            }
            if (key == "faction")
            {
                if (number > 1)
                {
                    Error(op, "INVALID_FILTER");
                    return;
                }
                filter.Faction = number;
            }
            if (key == "level-min")
                filter.MinimumLevel = number;
            if (key == "level-max")
                filter.MaximumLevel = number;
            if (key == "page-size")
                filter.PageSize = number;
        }
    }
    if (auto error = filter.Validate(); !error.empty())
    {
        Error(op, error);
        return;
    }
    if (op->Action == "summary")
    {
        auto bots = Select(Catalog(), filter);
        std::map<std::string, uint32> counts;
        for (auto const& bot : bots)
            ++counts[bot.Kind + ":" + bot.State];
        std::string data = "{\"total\":" + std::to_string(bots.size()) + ",\"counts\":{";
        for (auto const& row : counts)
        {
            if (data.back() != '{')
                data += ",";
            data += Json(row.first) + ":" + std::to_string(row.second);
        }
        Reply(op, true, data + "}}");
        op->Done = true;
        return;
    }
    Snapshot* snapshot = nullptr;
    uint32 offset = 0;
    if (options.count("cursor"))
    {
        auto cursor = options.at("cursor");
        auto separator = cursor.find(':');
        auto found = Store.Snapshots.find(cursor.substr(0, separator));
        if (separator == std::string::npos || !Number(cursor.substr(separator + 1), offset) ||
            found == Store.Snapshots.end() ||
            !found->second.CanRead(op->Context.Principal(), realm.Id.Realm, Store.Now))
        {
            Error(op, "SNAPSHOT_EXPIRED");
            return;
        }
        snapshot = &found->second;
    }
    else
    {
        if (!SnapshotCapacity(op))
        {
            Error(op, "SNAPSHOT_LIMIT");
            return;
        }
        Snapshot created{NewId(), op->Context.Principal(), realm.Id.Realm, Store.Now, Select(Catalog(), filter)};
        snapshot = &Store.Snapshots.emplace(created.Id, std::move(created)).first->second;
    }
    if (offset > snapshot->Bots.size())
    {
        Error(op, "INVALID_CURSOR");
        return;
    }
    std::string items, text;
    uint32 end = std::min<size_t>(snapshot->Bots.size(), size_t(offset) + filter.PageSize);
    uint32 next = offset;
    for (; next < end; ++next)
    {
        Bot const& bot = snapshot->Bots[next];
        std::string row = BotJson(bot);
        if (items.size() + row.size() > 120000)
            break;
        if (!items.empty())
            items += ",";
        items += row;
        text += std::to_string(bot.Guid) + " " + bot.Name + " account=" + bot.AccountName + "(" +
                std::to_string(bot.Account) + ") " + bot.Kind + " " + bot.State + " lvl=" + std::to_string(bot.Level) +
                " held=" + (bot.Held ? "yes" : "no") + "\n";
    }
    std::string cursor = next < snapshot->Bots.size() ? snapshot->Id + ":" + std::to_string(next) : "";
    Reply(op, true,
          op->JsonOutput
              ? "{\"snapshotId\":" + Json(snapshot->Id) + ",\"total\":" + std::to_string(snapshot->Bots.size()) +
                    ",\"items\":[" + items + "],\"nextCursor\":" + (cursor.empty() ? "null" : Json(cursor)) + "}"
              : text + "total=" + std::to_string(snapshot->Bots.size()) + (cursor.empty() ? "" : " next=" + cursor));
    op->Done = true;
}
}  // namespace

namespace
{
bool Deduplicate(std::shared_ptr<Operation> const& op)
{
    for (auto const& original : Store.Operations)
    {
        if (original == op)
            break;
        if (original->Request != op->Request || original->Context.Principal() != op->Context.Principal())
            continue;
        if (original->Payload != op->Payload)
        {
            Error(op, "REQUEST_ID_CONFLICT");
            return true;
        }
        if (original->Accepted)
        {
            op->Id = original->Id;
            op->Target = original->Target;
            op->Phase = original->Phase;
            op->Status = original->Status;
            Reply(op, true, OperationJson(original, original->Status));
            op->Done = true;
        }
        else if (original->TimedOut)
            Error(op, "REQUEST_RECONCILING");
        else
        {
            original->Followers.emplace_back(op->Reply, op->JsonOutput);
            op->Reply.reset();
            op->Done = true;
        }
        return true;
    }
    return false;
}
void LookupRequest(std::shared_ptr<Operation> const& op)
{
    op->Pending = true;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_OPERATION_REQUEST);
    stmt->SetData(0, realm.Id.Realm);
    stmt->SetData(1, op->Context.Principal());
    stmt->SetData(2, op->Request);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
        .WithPreparedCallback(
            [op](PreparedQueryResult result)
            {
                op->Pending = false;
                if (!result)
                {
                    Error(op, "DB_UNAVAILABLE");
                    return;
                }
                Field* f = result->Fetch();
                if (!f[0].IsNull())
                {
                    if (f[1].Get<std::string>() != op->Payload)
                    {
                        Error(op, "REQUEST_ID_CONFLICT");
                        return;
                    }
                    op->Id = f[0].Get<std::string>();
                    op->Status = f[2].Get<std::string>();
                    op->Accepted = true;
                    Reply(op, true, StoredOperationJson(f));
                    op->Done = true;
                    return;
                }
                op->Phase = "resolve";
            });
}
void Accept(std::shared_ptr<Operation> const& op)
{
    Bot bot = Resolve(op->Selector);
    if (!bot.Guid)
    {
        Error(op, "NOT_FOUND");
        return;
    }
    if (Store.PendingControls.count(bot.Guid) || Store.UncertainControls.count(bot.Guid))
    {
        Error(op, "RECONCILING");
        return;
    }
    if (Store.Logouts.count(bot.Guid))
    {
        Error(op, "BOT_BUSY");
        return;
    }
    auto target = FeatureAccessMgr::Instance().Get(bot.Account);
    if (!target)
        return;
    if (!target->Exists || !op->Context.CanModify(target->ProtectionSecurity()))
    {
        Error(op, "TARGET_SECURITY");
        return;
    }
    if (std::string failure = MutationFailure(bot, op->Action); !failure.empty())
    {
        Error(op, failure);
        return;
    }
    if (!CharacterAdmissionMgr::Instance().CanLoad(bot.Guid, bot.Account))
    {
        Error(op, "CHARACTER_ADMISSION_BUSY");
        return;
    }
    if (bot.Kind == "candidate" || bot.Kind == "legacy" || bot.Kind == "unassigned")
    {
        Error(op, "UNVERIFIED_BOT");
        return;
    }
    for (auto const& other : Store.Operations)
        if (other != op && !other->Done && !other->Id.empty() && other->Target.Guid == bot.Guid)
        {
            Error(op, "BOT_BUSY");
            return;
        }
    op->Target = bot;
    if (!op->MasterSelector.empty() || !op->DestinationSelector.empty())
    {
        Bot master = Resolve(op->MasterSelector.empty() ? op->DestinationSelector : op->MasterSelector);
        if (!master.Guid || !master.HumanClient || master.State != "human_online")
        {
            Error(op, "MASTER_NOT_FOUND");
            return;
        }
        auto access = FeatureAccessMgr::Instance().Get(master.Account);
        if (!access)
            return;
        if (!access->Exists || !op->Context.CanModify(access->ProtectionSecurity()))
        {
            Error(op, "MASTER_SECURITY");
            return;
        }
        if (!op->MasterSelector.empty() && !access->HasAccess(PlayerbotAccess::Permission))
        {
            Error(op, "MASTER_NOT_ELIGIBLE");
            return;
        }
        op->Master = master;
    }
    if ((op->Action == "assign" || (op->Action == "login" && bot.Kind != "random")) && !op->Master.Guid)
    {
        Error(op, "MASTER_REQUIRED");
        return;
    }
    if (op->Action == "summon" && !op->Master.Guid)
    {
        Error(op, "DESTINATION_REQUIRED");
        return;
    }
    op->Id = NewId();
    op->Phase = "intent";
    op->Pending = true;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ADMIN_OPERATION);
    stmt->SetData(0, op->Id);
    stmt->SetData(1, realm.Id.Realm);
    stmt->SetData(2, op->Context.Principal());
    stmt->SetData(3, uint8(op->Context.Source));
    stmt->SetData(4, op->Request);
    stmt->SetData(5, op->Action);
    stmt->SetData(6, bot.Guid);
    stmt->SetData(7, bot.Incarnation);
    stmt->SetData(8, op->Payload);
    stmt->SetData(9, OperationJson(op, "queued"));
    auto tx = PlayerbotsDatabase.BeginTransaction();
    tx->Append(stmt);
    Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
        .AfterComplete(
            [op](bool ok)
            {
                op->Pending = false;
                if (!ok)
                {
                    Reply(op, false, "Intent commit could not be acknowledged.", "INTENT_UNACKNOWLEDGED");
                    Persist(op, "interrupted", "INTENT_UNACKNOWLEDGED");
                    return;
                }
                // Read the unique request key before acknowledging; a concurrent retry may own it.
                auto check = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_OPERATION_REQUEST);
                check->SetData(0, realm.Id.Realm);
                check->SetData(1, op->Context.Principal());
                check->SetData(2, op->Request);
                op->Pending = true;
                Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(check))
                    .WithPreparedCallback(
                        [op](PreparedQueryResult result)
                        {
                            op->Pending = false;
                            if (!result || result->Fetch()[0].IsNull())
                            {
                                Error(op, "INTENT_UNCONFIRMED");
                                return;
                            }
                            Field* f = result->Fetch();
                            if (f[0].Get<std::string>() != op->Id)
                            {
                                if (f[1].Get<std::string>() != op->Payload)
                                {
                                    Error(op, "REQUEST_ID_CONFLICT");
                                    return;
                                }
                                op->Id = f[0].Get<std::string>();
                                op->Accepted = true;
                                op->Status = f[2].Get<std::string>();
                                Reply(op, true, StoredOperationJson(f));
                                op->Done = true;
                                return;
                            }
                            if (Store.Now - op->Created >= 30000 || Store.Stopping)
                            {
                                op->Phase = "cancelled_before_apply";
                                Persist(op, "interrupted", "QUEUE_TIMEOUT");
                                return;
                            }
                            op->Accepted = true;
                            op->Status = "queued";
                            Reply(op, true, OperationJson(op, "queued"));
                            op->Phase = "accepted";
                        });
            });
}
void SaveLive(std::shared_ptr<Operation> const& op, Player* bot)
{
    auto save = std::make_shared<Logout>();
    save->Guid = bot->GetGUID();
    save->Token = op->Id;
    save->CharacterBatch = CharacterDatabase.BeginTransaction();
    AppendIdentityGuard(save, bot);
    save->AiBatch = PlayerbotsDatabase.BeginTransaction();
    bot->SaveToDB(save->CharacterBatch, false, false, true);
    PlayerbotRepository::instance().Save(sPlayerbotsMgr.GetLifecycleAI(bot), save->AiBatch);
    auto characterReceipt = CharacterDatabase.GetPreparedStatement(CHAR_INS_MANAGED_SAVE_RECEIPT);
    characterReceipt->SetData(0, save->Token);
    characterReceipt->SetData(1, op->Target.Guid);
    save->CharacterBatch->Append(characterReceipt);
    auto aiReceipt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ADMIN_SAVE_RECEIPT);
    aiReceipt->SetData(0, save->Token);
    aiReceipt->SetData(1, op->Id);
    aiReceipt->SetData(2, op->Target.Guid);
    aiReceipt->SetData(3, op->Target.Incarnation);
    save->AiBatch->Append(aiReceipt);
    save->Callbacks.push_back(
        [op](bool ok)
        {
            if (ok)
            {
                op->EffectDone = true;
                op->Phase = "save_acknowledged";
                if (op->Done)
                    Persist(op, "completed");
            }
            else if (op->Error.empty())
                op->Error = "SAVE_FAILED";
        });
    Store.Logouts[op->Target.Guid] = save;
    {
        std::lock_guard<std::mutex> lock(Store.Gate);
        Store.LiveSaveFences.insert(op->Target.Guid);
    }
    op->Phase = "saving";
    CommitSave(save);
}
void SaveSelf(std::shared_ptr<Operation> const& op, Player* human)
{
    auto save = std::make_shared<Logout>();
    save->Guid = human->GetGUID();
    save->Token = op->Id;
    save->CharacterAck = true;
    save->AiBatch = PlayerbotsDatabase.BeginTransaction();
    PlayerbotRepository::instance().Save(sPlayerbotsMgr.GetLifecycleAI(human), save->AiBatch);
    auto receipt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ADMIN_SAVE_RECEIPT);
    receipt->SetData(0, op->Id);
    receipt->SetData(1, op->Id);
    receipt->SetData(2, op->Target.Guid);
    receipt->SetData(3, op->Target.Incarnation);
    save->AiBatch->Append(receipt);
    save->Callbacks.push_back(
        [op](bool ok)
        {
            if (!ok)
            {
                op->Error = "SAVE_FAILED";
                return;
            }
            Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(op->Target.Guid));
            if (!player || player->GetSession()->GetSessionEpoch() != op->Target.SessionEpoch)
            {
                Persist(op, "interrupted", "SESSION_CHANGED");
                return;
            }
            if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(player))
            {
                if (ai->GetInstanceEpoch() != op->Target.AiEpoch)
                {
                    Persist(op, "interrupted", "AI_REPLACED");
                    return;
                }
                if (auto* manager = sPlayerbotsMgr.GetLifecycleMgr(player))
                    manager->RemoveFromPlayerbotsMap(player->GetGUID());
                sPlayerbotsMgr.RemovePlayerBotData(player->GetGUID(), true);
                delete ai;
            }
            op->EffectDone = true;
            op->Phase = "ai_save_acknowledged";
            if (op->Done)
                Persist(op, "completed");
        });
    Store.Logouts[op->Target.Guid] = save;
    {
        std::lock_guard<std::mutex> lock(Store.Gate);
        Store.LiveSaveFences.insert(op->Target.Guid);
    }
    op->Phase = "saving_self_ai";
    CommitSave(save);
}
void SystemDrain(std::shared_ptr<Operation> const& op);
void Apply(std::shared_ptr<Operation> const& op)
{
    if (op->System)
    {
        SystemDrain(op);
        return;
    }
    if (PlayerbotRepository::instance().IsPending(ObjectGuid::Create<HighGuid::Player>(op->Target.Guid)))
        return;

    if (!sPlayerbotAIConfig.Enabled && (op->Action == "login" || op->Action == "assign" || op->Action == "summon" ||
                                        op->Action == "revive" || op->Action == "resetai"))
    {
        Persist(op, "failed", "MODULE_DISABLED");
        return;
    }
    Bot current = Resolve("guid:" + std::to_string(op->Target.Guid));
    if (!IdentityMatches(op->Target, current))
    {
        Persist(op, "cancelled", "STALE_IDENTITY");
        return;
    }
    auto access = FeatureAccessMgr::Instance().Get(current.Account);
    if (!access)
        return;
    if (!op->Context.CanModify(access->ProtectionSecurity()))
    {
        Persist(op, "cancelled", "TARGET_SECURITY");
        return;
    }
    Player* bot = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(current.Guid));
    Player* master = op->Master.Guid
                         ? ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(op->Master.Guid))
                         : nullptr;
    if (op->Master.Guid && (!master || master->GetSession()->GetSessionEpoch() != op->Master.SessionEpoch))
    {
        Persist(op, "cancelled", "MASTER_SESSION_CHANGED");
        return;
    }
    if (master)
    {
        auto masterAccess = FeatureAccessMgr::Instance().Get(master->GetSession()->GetAccountId());
        if (!masterAccess)
            return;
        if (!op->Context.CanModify(masterAccess->ProtectionSecurity()))
        {
            Persist(op, "cancelled", "MASTER_SECURITY");
            return;
        }
    }
    std::string error = MutationFailure(current, op->Action);
    if (!error.empty())
    {
        Persist(op, "failed", error);
        return;
    }
    if (!CharacterAdmissionMgr::Instance().CanLoad(current.Guid, current.Account))
    {
        Persist(op, "failed", "CHARACTER_ADMISSION_BUSY");
        return;
    }
    if (op->Action == "hold" || op->Action == "unhold")
    {
        bool held = op->Action == "hold";
        {
            std::lock_guard<std::mutex> lock(Store.Gate);
            Store.PendingControls.insert(current.Guid);
            ++Store.ControlGeneration;
        }
        op->Issued = true;
        op->Phase = "control_commit_pending";
        op->Pending = true;
        auto tx = PlayerbotsDatabase.BeginTransaction();
        auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPS_ADMIN_CONTROL);
        stmt->SetData(0, realm.Id.Realm);
        stmt->SetData(1, current.Guid);
        stmt->SetData(2, current.Incarnation);
        stmt->SetData(3, uint8(held));
        stmt->SetData(4, op->Reason);
        stmt->SetData(5, op->Context.Principal());
        tx->Append(stmt);
        auto progress = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_UPD_ADMIN_PROGRESS);
        std::string const pendingPhase = op->Phase;
        op->Phase = "control_persisted";
        progress->SetData(0, OperationJson(op, "running"));
        progress->SetData(1, op->Id);
        tx->Append(progress);
        op->Phase = pendingPhase;

        Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
            .AfterComplete(
                [op, held](bool ok)
                {
                    op->Pending = false;
                    if (!ok)
                    {
                        {
                            std::lock_guard<std::mutex> lock(Store.Gate);
                            Store.PendingControls.erase(op->Target.Guid);
                            Store.UncertainControls.insert(op->Target.Guid);
                            ++Store.ControlGeneration;
                        }
                        Persist(op, "interrupted", "CONTROL_COMMIT_UNACKNOWLEDGED");
                        return;
                    }
                    {
                        std::lock_guard<std::mutex> lock(Store.Gate);
                        Store.PendingControls.erase(op->Target.Guid);
                        ++Store.ControlGeneration;
                    }
                    auto key = std::make_pair(op->Target.Guid, op->Target.Incarnation);
                    if (held)
                        Store.Holds.insert(key);
                    else
                        Store.Holds.erase(key);
                    auto found = Store.Catalog.find(op->Target.Guid);
                    if (found != Store.Catalog.end())
                        found->second.Held = held;
                    PublishGate();
                    op->HoldCommitted = held;
                    op->Issued = true;
                    op->Phase = held ? "draining" : "applied";
                    if (!held)
                        op->EffectDone = true;
                });
        return;
    }
    op->Issued = true;
    if (op->Action == "login")
    {
        if (!sRandomPlayerbotMgr.AddPlayerBot(ObjectGuid::Create<HighGuid::Player>(current.Guid),
                                              master ? master->GetSession()->GetAccountId() : 0, true))
        {
            op->Issued = false;
            op->Phase = "admission_rejected";
            Persist(op, "failed", "NATIVE_LOGIN_REJECTED");
            return;
        }
        op->LoginSession = PlayerbotHolder::GetOwnedSession(ObjectGuid::Create<HighGuid::Player>(current.Guid));
        op->Phase = "logging_in";
    }
    else if (op->Action == "logout" ||
             (op->Action == "release" && (current.Kind != "random" || !sPlayerbotAIConfig.Enabled)))
    {
        op->Phase = "logging_out";
        RequestLogout(
            bot->GetGUID(),
            [op](bool ok)
            {
                if (ok)
                {
                    op->EffectDone = true;
                    op->Phase = "save_acknowledged";
                    if (op->Done)
                        Persist(op, "completed");
                }
                else
                    op->Error = "LOGOUT_FAILED";
            },
            op->Id);
    }
    else if (op->Action == "assign" || op->Action == "release")
    {
        if (!Transfer(bot, op->Action == "assign" ? master : nullptr, error))
        {
            Persist(op, "failed", error);
            return;
        }
        op->EffectDone = true;
        op->Phase = "applied";
    }
    else if (op->Action == "summon")
    {
        if (current.Busy || current.Instance || !master || master->GetInstanceId() || master->IsInCombat() ||
            master->IsBeingTeleported() || master->IsInFlight())
        {
            Persist(op, "failed", "BUSY");
            return;
        }
        if (!bot->TeleportTo(master->GetMapId(), master->GetPositionX(), master->GetPositionY(), master->GetPositionZ(),
                             master->GetOrientation()))
        {
            Persist(op, "failed", "TELEPORT_REJECTED");
            return;
        }
        op->Master.Map = master->GetMapId();
        op->Master.X = master->GetPositionX();
        op->Master.Y = master->GetPositionY();
        op->Master.Z = master->GetPositionZ();
        op->Phase = "teleporting";
    }
    else if (op->Action == "revive" || op->Action == "resetai")
    {
        if (current.Busy)
        {
            Persist(op, "failed", "BUSY");
            return;
        }
        auto ai = sPlayerbotsMgr.GetLifecycleAI(bot);
        if (op->Action == "revive")
        {
            if (bot->IsAlive())
            {
                Persist(op, "failed", "ALREADY_ALIVE");
                return;
            }
            bot->ResurrectPlayer(0.5f);
            bot->SpawnCorpseBones();
        }
        ai->Reset(true);
        SaveLive(op, bot);
    }
    else if (op->Action == "selfoff")
    {
        if (current.Busy)
        {
            Persist(op, "failed", "BUSY");
            return;
        }
        SaveSelf(op, bot);
    }
}
}  // namespace

bool HasLoginAdmission(ObjectGuid guid, uint32 masterAccount)
{
    return std::any_of(Store.Operations.begin(), Store.Operations.end(),
                       [guid, masterAccount](auto const& op)
                       {
                           return op->Action == "login" && op->Accepted && op->Issued && !op->Done && !op->TimedOut &&
                                  op->Phase == "apply" && op->Status == "running" &&
                                  op->Target.Guid == guid.GetCounter() && op->Master.Account == masterAccount &&
                                  op->Context.CanUse(SEC_GAMEMASTER);
                       });
}
bool HandleCommand(ChatHandler* handler, char const* args)
{
    auto op = std::make_shared<Operation>();
    op->Context = handler->GetExecutionContext();
    op->Created = Store.Now;
    op->JsonOutput = op->Context.Source != CommandSource::Ingame;
    op->Reply = handler->DeferReply();
    if (!op->Context.CanUse(SEC_GAMEMASTER))
    {
        Error(op, "NOT_AUTHORIZED");
        return true;
    }
    std::string arguments = args ? args : "";
    if (arguments.size() > 4096)
    {
        Error(op, "ARGUMENT_TOO_LONG");
        return true;
    }
    std::istringstream input(arguments);
    input >> op->Action;
    std::string token;
    bool invalid = false;
    while (input >> std::quoted(token))
    {
        if (token.rfind("--", 0) != 0)
        {
            if (!op->Selector.empty())
            {
                invalid = true;
                break;
            }
            op->Selector = token;
            continue;
        }
        auto separator = token.find('=');
        std::string key = token.substr(2, separator == std::string::npos ? std::string::npos : separator - 2);
        std::string value;
        if (separator != std::string::npos)
            value = token.substr(separator + 1);
        else if (key == "include-candidates")
            value = "true";
        else if (!(input >> std::quoted(value)) || value.rfind("--", 0) == 0)
        {
            invalid = true;
            break;
        }
        if (!op->Options.emplace(key, value).second)
        {
            invalid = true;
            break;
        }
    }
    if (!input.eof())
        invalid = true;
    std::set<std::string> reads{"list", "summary", "show", "operation", "history"};
    std::set<std::string> writes{"login",  "logout", "assign", "release", "hold",
                                 "unhold", "summon", "revive", "resetai", "selfoff"};
    if (!reads.count(op->Action) && !writes.count(op->Action))
    {
        Error(op, "INVALID_ACTION");
        return true;
    }
    std::set<std::string> allowed{"format"};
    if (op->Action == "list" || op->Action == "summary")
        allowed.insert({"type", "state", "account", "master", "name", "class", "faction", "level-min", "level-max",
                        "map", "zone", "held", "sort", "page-size", "include-candidates", "cursor"});
    if (op->Action == "show")
        allowed.insert("detail");
    if (op->Action == "history")
        allowed.insert({"bot", "cursor", "page-size"});
    if (writes.count(op->Action))
        allowed.insert("request-id");
    if (op->Action == "login" || op->Action == "assign")
        allowed.insert("master");
    if (op->Action == "summon")
        allowed.insert("to");
    if (op->Action == "hold")
        allowed.insert("reason");
    for (auto const& row : op->Options)
        if (!allowed.count(row.first))
            invalid = true;
    if (op->Options.count("format"))
    {
        std::string format = op->Options.at("format");
        if (format != "json" && format != "text")
            invalid = true;
        op->JsonOutput = format == "json";
    }
    if (op->Options.count("detail") && op->Options.at("detail") != "basic" && op->Options.at("detail") != "ai")
        invalid = true;
    if (invalid)
    {
        Error(op, "INVALID_ARGUMENT");
        return true;
    }
    if ((writes.count(op->Action) || op->Action == "show" || op->Action == "operation") && op->Selector.empty())
    {
        Error(op, "TARGET_REQUIRED");
        return true;
    }
    if (writes.count(op->Action))
    {
        op->Request = op->Options.count("request-id") ? op->Options.at("request-id") : "";
        if (op->Request.empty() &&
            (op->Context.Source == CommandSource::Soap || op->Context.Source == CommandSource::RemoteAccess))
        {
            Error(op, "REQUEST_ID_REQUIRED");
            return true;
        }
        if (op->Request.empty())
            op->Request = NewId();
        if (op->Request.size() > 64 ||
            op->Request.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._:-") !=
                std::string::npos)
        {
            Error(op, "INVALID_REQUEST_ID");
            return true;
        }
        op->MasterSelector = op->Options.count("master") ? op->Options.at("master") : "";
        op->DestinationSelector = op->Options.count("to") ? op->Options.at("to") : "";
        op->Reason = op->Options.count("reason") ? op->Options.at("reason") : "";
        if (op->Action == "hold" && (op->Reason.empty() || op->Reason.size() > 255))
        {
            Error(op, "REASON_REQUIRED");
            return true;
        }
        op->Payload = "{\"action\":" + Json(op->Action) + ",\"target\":" + Json(Lower(op->Selector)) + ",\"options\":{";
        bool first = true;
        for (auto const& [key, value] : op->Options)
        {
            if (key == "format" || key == "request-id")
                continue;
            if (!first)
                op->Payload += ",";
            first = false;
            op->Payload += Json(key) + ":" + Json(key == "reason" ? value : Lower(value));
        }
        op->Payload += "}}";
    }
    size_t count = 0;
    for (auto const& pending : Store.Operations)
        if (!pending->Done && pending->Context.Principal() == op->Context.Principal())
            count += 1 + pending->Followers.size();
    if (std::accumulate(Store.Operations.begin(), Store.Operations.end(), size_t(0),
                        [](size_t total, auto const& item) { return total + 1 + item->Followers.size(); }) >= 256 ||
        count >= 16)
    {
        Error(op, "QUEUE_FULL");
        return true;
    }
    Store.Operations.push_back(std::move(op));
    return true;
}

namespace
{
void SystemDrain(std::shared_ptr<Operation> const& op)
{
    auto guid = ObjectGuid::Create<HighGuid::Player>(op->Target.Guid);
    Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
    if (!bot)
    {
        if (!Store.Logouts.count(op->Target.Guid))
        {
            op->EffectDone = true;
            op->Phase = "already_offline";
        }
        else
            op->Phase = "system_wait";
        return;
    }
    if (bot->GetSession()->GetSessionEpoch() != op->Target.SessionEpoch ||
        bot->GetSession()->GetAccountId() != op->Target.Account)
    {
        Persist(op, "cancelled", "STALE_SESSION");
        return;
    }
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
    if (!ai)
    {
        op->EffectDone = true;
        op->Phase = "ai_already_off";
        return;
    }
    op->Issued = true;
    if (bot->IsInCombat() && Store.Now - op->Created < 30000)
    {
        op->Phase = "system_wait";
        return;
    }
    if (bot->IsInCombat())
        bot->CombatStop(true);
    if (!FeatureAccessMgr::Instance().PrepareCompanionExit(bot))
    {
        op->Phase = "system_wait";
        return;
    }
    if (bot->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
    {
        SaveSelf(op, bot);
        return;
    }
    auto found = Store.Catalog.find(op->Target.Guid);
    bool held = found != Store.Catalog.end() && found->second.Held;
    if (!held && sPlayerbotAIConfig.Enabled && op->Target.Kind == "random")
    {
        std::string error;
        if (!Transfer(bot, nullptr, error))
        {
            op->Phase = "system_wait";
            return;
        }
        op->EffectDone = true;
        op->Phase = "autonomous";
        return;
    }
    op->Phase = "logging_out";
    RequestLogout(
        guid,
        [op](bool ok)
        {
            if (ok)
            {
                op->EffectDone = true;
                op->Phase = "drain_acknowledged";
                if (op->Done)
                    Persist(op, "completed");
            }
            else
                op->Error = "DRAIN_FAILED";
        },
        op->Id);
}
void ReconcileControls()
{
    if (Store.UncertainControls.empty() || Store.ControlQueryPending || Store.Now < Store.ControlRetry)
        return;
    Store.ControlQueryPending = true;
    uint64 const generation = Store.ControlGeneration;
    auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_ADMIN_CONTROL);
    stmt->SetData(0, realm.Id.Realm);
    Store.Queries.AddCallback(PlayerbotsDatabase.AsyncQuery(stmt))
        .WithPreparedCallback(
            [generation](PreparedQueryResult result)
            {
                Store.ControlQueryPending = false;
                Store.ControlRetry = Store.Now + 5000;
                if (!result || generation != Store.ControlGeneration)
                    return;
                std::set<std::pair<uint32, std::string>> confirmed;
                do
                {
                    Field* f = result->Fetch();
                    if (!f[0].IsNull() && f[2].Get<bool>())
                        confirmed.insert({f[0].Get<uint32>(), f[1].Get<std::string>()});
                } while (result->NextRow());
                // Never publish an older read over a control transaction that is still in flight.
                for (auto const& held : Store.Holds)
                    if (Store.PendingControls.count(held.first))
                        confirmed.insert(held);
                Store.Holds = std::move(confirmed);
                for (auto& row : Store.Catalog)
                    row.second.Held = Store.Holds.count({row.first, row.second.Incarnation});
                {
                    std::lock_guard<std::mutex> lock(Store.Gate);
                    Store.UncertainControls.clear();
                }
                PublishGate();
            });
}
void DrainRevocations()
{
    auto const guids = sPlayerbotsMgr.GetLifecycleGuids();
    for (auto it = Store.RevokedSince.begin(); it != Store.RevokedSince.end();)
    {
        if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(it->first)))
        {
            std::lock_guard<std::mutex> lock(Store.Gate);
            Store.RevokedControls.erase(it->first);
            it = Store.RevokedSince.erase(it);
        }
        else
            ++it;
    }
    for (auto guid : guids)
    {
        Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
        auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot);
        if (!bot || !ai || !bot->GetSession() || Store.Logouts.count(guid.GetCounter()))
            continue;
        bool self = bot->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient;
        Player* master = self ? bot : ai->GetMaster();
        auto found = Store.Catalog.find(guid.GetCounter());
        bool held = found != Store.Catalog.end() && found->second.Held;
        auto access = master ? PlayerbotAccess::GetState(master) : PlayerbotAccess::State::Allowed;
        if (!held && sPlayerbotAIConfig.Enabled && access != PlayerbotAccess::State::Denied)
        {
            if (access == PlayerbotAccess::State::Allowed)
            {
                Store.RevokedSince.erase(guid.GetCounter());
                std::lock_guard<std::mutex> lock(Store.Gate);
                Store.RevokedControls.erase(guid.GetCounter());
            }
            continue;
        }
        auto [revoked, first] = Store.RevokedSince.emplace(guid.GetCounter(), Store.Now);
        {
            std::lock_guard<std::mutex> lock(Store.Gate);
            Store.RevokedControls.insert(guid.GetCounter());
        }
        // Stop activity at the grace boundary even if the audit database is unavailable.
        // Saving/detaching still follows the durable intent and receipt protocol.
        if (Store.Now - revoked->second >= 30000)
        {
            bot->InterruptNonMeleeSpells(true);
            bot->CombatStop(true);
            bot->StopMoving();
        }
        if (Store.Now < Store.SystemRetry[guid.GetCounter()])
            continue;
        bool busy = std::any_of(Store.Operations.begin(), Store.Operations.end(),
                                [guid](auto const& op) { return !op->Done && op->Target.Guid == guid.GetCounter(); });
        if (busy || Store.Operations.size() >= 256)
            continue;
        auto op = std::make_shared<Operation>();
        op->System = true;
        op->Action = "drain";
        op->Id = NewId();
        op->Request = op->Id;
        op->Created = Store.Now;
        op->Target = found == Store.Catalog.end() ? Bot{} : found->second;
        op->Target.Guid = guid.GetCounter();
        op->Target.Account = bot->GetSession()->GetAccountId();
        Runtime(op->Target);
        op->Reason = held                          ? "held"
                     : !sPlayerbotAIConfig.Enabled ? "module_disabled"
                                                   : "access_revoked_or_controller_disconnected";
        op->Payload = "{\"reason\":" + Json(op->Reason) + ",\"guid\":" + Json(std::to_string(op->Target.Guid)) +
                      ",\"sessionEpoch\":" + Json(std::to_string(op->Target.SessionEpoch)) + "}";
        auto stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_ADMIN_OPERATION);
        stmt->SetData(0, op->Id);
        stmt->SetData(1, realm.Id.Realm);
        stmt->SetData(2, "system:playerbots");
        stmt->SetData(3, uint8(CommandSource::Unknown));
        stmt->SetData(4, op->Request);
        stmt->SetData(5, op->Action);
        stmt->SetData(6, op->Target.Guid);
        stmt->SetData(7, op->Target.Incarnation);
        stmt->SetData(8, op->Payload);
        stmt->SetData(9, OperationJson(op, "queued"));
        auto tx = PlayerbotsDatabase.BeginTransaction();
        tx->Append(stmt);
        op->Pending = true;
        op->Phase = "intent";
        Store.Operations.push_back(op);
        Store.Transactions.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(tx))
            .AfterComplete(
                [op](bool ok)
                {
                    op->Pending = false;
                    if (ok)
                    {
                        op->Accepted = true;
                        op->Status = "queued";
                        op->Phase = "accepted";
                    }
                    else
                    {
                        Store.SystemRetry[op->Target.Guid] = Store.Now + 5000;
                        op->Done = true;
                        LOG_ERROR("playerbots", "Could not persist system drain intent for {}", op->Target.Guid);
                    }
                });
    }
}
}  // namespace
void Update(uint32 diff)
{
    Store.Now += diff;
    PlayerbotRepository::instance().Update();
    Store.Queries.ProcessReadyCallbacks();
    Store.Transactions.ProcessReadyCallbacks();
    ReconcileControls();
    if (!Store.Bootstrap && !Store.Loading && Store.Now >= Store.Refresh && !Store.Stopping)
    {
        if (Store.Ready)
            RefreshCatalog();
        else
            Initialize();
    }
    std::vector<std::tuple<ObjectGuid, std::function<void(bool)>, std::string>> requests;
    {
        std::lock_guard<std::mutex> lock(Store.Gate);
        requests.swap(Store.LogoutRequests);
    }
    for (auto& request : requests)
        StartLogout(std::get<0>(request), std::move(std::get<1>(request)), std::move(std::get<2>(request)));
    std::vector<uint32> saved;
    for (auto const& [guid, save] : Store.Logouts)
    {
        if (save->Cancelled && !save->CharacterPending && !save->AiPending)
        {
            for (auto const& op : Store.Operations)
                if (op->Id == save->Token)
                    op->Error = "STALE_IDENTITY";
            if (save->Session)
                save->Session->FinalizeTrackedLogout();
            else if (auto owner = save->SourceSession.lock())
            {
                Player* current = ObjectAccessor::FindConnectedPlayer(save->Guid);
                if (current && current->GetSession() == owner.get() &&
                    current->GetSession()->GetSessionOrigin() == SessionOrigin::Headless)
                {
                    {
                        std::lock_guard<std::mutex> lock(Store.Gate);
                        Store.StaleFences.insert(guid);
                    }
                    RequestLogout(save->Guid);
                }
            }
            for (auto const& callback : save->Callbacks)
                callback(false);
            if (save->Session)
            {
                std::lock_guard<std::mutex> lock(Store.Gate);
                Store.StaleFences.erase(guid);
            }
            saved.push_back(guid);
        }
        else if (save->CharacterAck && save->AiAck)
        {
            if (save->Session)
            {
                save->Session->FinalizeTrackedLogout();
                std::lock_guard<std::mutex> lock(Store.Gate);
                Store.StaleFences.erase(guid);
            }
            for (auto const& callback : save->Callbacks)
                callback(true);
            saved.push_back(guid);
        }
        else if (Store.Now >= save->Retry)
            CommitSave(save);
    }
    for (uint32 guid : saved)
    {
        Store.Logouts.erase(guid);
        std::lock_guard<std::mutex> lock(Store.Gate);
        Store.LiveSaveFences.erase(guid);
    }
    if (!saved.empty())
        PublishGate();
    if (Store.Ready && !Store.Loading)
        DrainRevocations();
    if (Store.Now - Store.StartWindow >= 50)
    {
        Store.StartWindow = Store.Now;
        Store.WindowStarts = 0;
    }
    auto const workStarted = std::chrono::steady_clock::now();
    for (auto const& op : Store.Operations)
    {
        if (std::chrono::steady_clock::now() - workStarted >= std::chrono::milliseconds(50))
            break;
        if (op->Done)
            continue;
        bool accepted = op->Accepted;
        uint64 deadline = accepted && (op->Action == "login" || op->Action == "logout" || op->Action == "release" ||
                                       op->Action == "hold" || op->Action == "drain")
                              ? 120000
                              : 30000;
        if (!op->TimedOut && Store.Now - op->Created >= deadline)
        {
            op->TimedOut = true;
            Reply(op, false, "Request deadline exceeded; issued effects require reconciliation.", "OPERATION_TIMEOUT");
            if (op->Action == "login" && op->Issued)
            {
                auto guid = ObjectGuid::Create<HighGuid::Player>(op->Target.Guid);
                if (auto issued = op->LoginSession.lock())
                {
                    if (PlayerbotHolder::GetOwnedSession(guid) == issued)
                        PlayerbotHolder::CancelPendingLogin(guid);
                    Player* loaded = ObjectAccessor::FindConnectedPlayer(guid);
                    if (loaded && loaded->GetSession() == issued.get())
                        RequestLogout(guid);
                }
            }
        }
        if (op->TimedOut)
        {
            if (op->Id.empty())
                op->Done = true;
            else if (!op->Pending && Store.Now >= op->PersistRetry)
            {
                op->Phase = "deadline";
                Persist(op, "interrupted", "NEEDS_ATTENTION");
            }
            continue;
        }
        if (op->Pending)
            continue;
        if (Store.Stopping && !op->Issued)
        {
            if (op->Id.empty())
                Error(op, "SHUTDOWN");
            else
            {
                op->Phase = "shutdown";
                Persist(op, "interrupted", "SHUTDOWN");
            }
            continue;
        }
        if (op->Phase.rfind("persist:", 0) == 0)
        {
            if (Store.Now >= op->PersistRetry)
                Persist(op, op->Phase.substr(8), op->Error);
            continue;
        }
        if (op->EffectDone)
        {
            Persist(op, "completed");
            continue;
        }
        if (!op->Error.empty())
        {
            Persist(op, "failed", op->Error);
            continue;
        }
        RecordProgress(op);
        if (!op->Issued && !FreshActor(op))
            continue;
        if (op->Done || !Store.Ready || Store.Loading)
            continue;
        if (op->Phase == "authorize")
        {
            if (op->Request.empty())
                CompleteRead(op);
            else if (!Deduplicate(op))
                LookupRequest(op);
        }
        else if (op->Phase == "resolve")
            Accept(op);
        else if (op->Phase == "accepted")
        {
            if (Store.WindowStarts >= 8)
                continue;
            ++Store.WindowStarts;
            op->Started = Store.Now;
            Persist(op, "running");
        }
        else if (op->Phase == "apply")
            Apply(op);
        else if (op->Phase == "system_wait")
            SystemDrain(op);
        else if (op->Phase == "logging_in")
        {
            auto issued = op->LoginSession.lock();
            Player* bot = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(op->Target.Guid));
            if (!issued)
            {
                Persist(op, "interrupted", "LOGIN_SESSION_ENDED");
                continue;
            }
            if (bot && bot->GetSession() == issued.get() && bot->IsInWorld() && sPlayerbotsMgr.GetLifecycleAI(bot))
            {
                if (bot->GetSession()->GetAccountId() != op->Target.Account || !ValidateLoadedIdentity(bot))
                {
                    RequestLogout(bot->GetGUID());
                    Persist(op, "interrupted", "STALE_IDENTITY");
                }
                else
                {
                    op->Target.SessionEpoch = bot->GetSession()->GetSessionEpoch();
                    op->EffectDone = true;
                    op->Phase = "login_acknowledged";
                }
            }
        }
        else if (op->Phase == "draining")
        {
            Player* bot = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(op->Target.Guid));
            if (!bot && !Store.Logouts.count(op->Target.Guid))
            {
                op->EffectDone = true;
                op->Phase = "drain_acknowledged";
            }
            else if (!Store.Logouts.count(op->Target.Guid) && bot &&
                     (!bot->IsInCombat() || Store.Now - op->Started >= 30000))
            {
                if (bot->IsInCombat())
                    bot->CombatStop(true);
                op->Phase = "logging_out";
                RequestLogout(
                    bot->GetGUID(),
                    [op](bool ok)
                    {
                        if (ok)
                        {
                            op->EffectDone = true;
                            op->Phase = "drain_acknowledged";
                            if (op->Done)
                                Persist(op, "completed");
                        }
                        else if (op->Error.empty())
                            op->Error = "DRAIN_FAILED";
                    },
                    op->Id);
            }
        }
        else if (op->Phase == "teleporting")
        {
            Player* bot = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(op->Target.Guid));
            if (bot && !bot->IsBeingTeleported() && bot->GetMapId() == op->Master.Map &&
                bot->GetDistance(op->Master.X, op->Master.Y, op->Master.Z) < 10)
                SaveLive(op, bot);
        }
    }
    Store.Operations.erase(std::remove_if(Store.Operations.begin(), Store.Operations.end(),
                                          [](auto const& op) { return op->Done && !op->Pending; }),
                           Store.Operations.end());
    for (auto it = Store.Snapshots.begin(); it != Store.Snapshots.end();)
        if (Store.Now - it->second.Created >= 60000)
            it = Store.Snapshots.erase(it);
        else
            ++it;
    for (auto it = Store.HistorySnapshots.begin(); it != Store.HistorySnapshots.end();)
        if (Store.Now - it->second.Cursor.Created >= 60000)
            it = Store.HistorySnapshots.erase(it);
        else
            ++it;
}
void Shutdown()
{
    Store.Stopping = true;
    for (auto guid : PlayerbotHolder::GetOwnedSessionGuids())
        RequestLogout(guid);
    // Allow the 100-bot save wave to drain within the configured two-minute container stop grace.
    // Failed batches remain unresolved and never receive a successful save acknowledgement.
    constexpr uint32 ShutdownDrainMilliseconds = 60000;
    for (uint32 elapsed = 0; elapsed < ShutdownDrainMilliseconds; elapsed += 10)
    {
        for (auto guid : sPlayerbotsMgr.GetLifecycleGuids())
        {
            Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
            if (bot && bot->IsBeingTeleported())
                if (auto* ai = sPlayerbotsMgr.GetLifecycleAI(bot))
                    ai->HandleTeleportAck();
        }
        Update(10);
        bool commands =
            std::any_of(Store.Operations.begin(), Store.Operations.end(), [](auto const& op) { return !op->Done; });
        if (Store.Logouts.empty() && !commands && Store.LogoutRequests.empty() &&
            !PlayerbotRepository::instance().HasPending())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (auto const& [guid, save] : Store.Logouts)
    {
        LOG_ERROR("playerbots",
                  "Tracked save {} for character {} is unresolved at shutdown; last durable data retained", save->Token,
                  guid);
        for (auto const& callback : save->Callbacks)
            callback(false);
        if (save->Session)
            save->Session->FinalizeTrackedLogout();
        save->Session.reset();
    }
    Store.Logouts.clear();
    Store.LiveSaveFences.clear();
    if (PlayerbotRepository::instance().HasPending())
        LOG_ERROR("playerbots", "AI settings batches remain unresolved at shutdown; no durable save was acknowledged");
    ++Store.CatalogGeneration;
    if (Store.CharacterReads)
    {
        Store.CharacterReads->Close();
        Store.CharacterReads.reset();
    }
}
}  // namespace PlayerbotAdmin

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotRepository.h"

#include <mutex>
#include <unordered_map>

#include "AiObjectContext.h"
#include "AsyncCallbackProcessor.h"
#include "Log.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotSaveQueue.h"
#include "PlayerbotsDatabase.h"
#include "Transaction.h"

namespace
{
using Rows = std::vector<std::pair<std::string, std::string>>;
PlayerbotSaveQueue<PlayerbotsDatabaseTransaction> SaveQueue;
AsyncCallbackProcessor<TransactionCallback> SaveCallbacks;
std::mutex SnapshotMutex;
std::unordered_map<uint32, Rows> Snapshots;
}  // namespace

void PlayerbotRepository::Load(PlayerbotAI* botAI)
{
    ObjectGuid::LowType guid = botAI->GetBot()->GetGUID().GetCounter();

    Rows rows;
    bool cached = false;
    {
        std::lock_guard<std::mutex> lock(SnapshotMutex);
        auto found = Snapshots.find(guid);
        if (found != Snapshots.end() && SaveQueue.Pending(guid))
        {
            rows = found->second;
            cached = true;
        }
    }
    if (!cached)
    {
        auto* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_DB_STORE);
        stmt->SetData(0, guid);
        PreparedQueryResult result = PlayerbotsDatabase.Query(stmt);
        if (!result)
            return;

        do
        {
            Field* fields = result->Fetch();
            rows.emplace_back(fields[0].Get<std::string>(), fields[1].Get<std::string>());
        } while (result->NextRow());
    }
    for (auto const& [key, value] : rows)
        if (key == "admin_identity" && !value.empty() && value != PlayerbotAdmin::GetCharacterIdentity(botAI->GetBot()))
            return;

    std::vector<std::string> values;
    for (auto const& row : rows)
    {
        std::string const& key = row.first;
        std::string const& value = row.second;

        if (key == "value")
            values.push_back(value);
        else if (key == "co")
        {
            botAI->ClearStrategies(BOT_STATE_COMBAT);
            botAI->ChangeStrategy("+chat", BOT_STATE_COMBAT);
            botAI->ChangeStrategy(value, BOT_STATE_COMBAT);
        }
        else if (key == "nc")
        {
            botAI->ClearStrategies(BOT_STATE_NON_COMBAT);
            botAI->ChangeStrategy("+chat", BOT_STATE_NON_COMBAT);
            botAI->ChangeStrategy(value, BOT_STATE_NON_COMBAT);
        }
        else if (key == "dead")
            botAI->ChangeStrategy(value, BOT_STATE_DEAD);
    }

    botAI->GetAiObjectContext()->GetUntypedValue("outfit list");

    botAI->GetAiObjectContext()->Load(values);
}

void PlayerbotRepository::Save(PlayerbotAI* botAI)
{
    PlayerbotsDatabaseTransaction trans = PlayerbotsDatabase.BeginTransaction();
    Save(botAI, trans);
    ObjectGuid const guid = botAI->GetBot()->GetGUID();
    Commit(guid, std::move(trans),
           [guid](bool ok)
           {
               if (!ok)
                   LOG_ERROR("playerbots", "AI settings save failed for {}; no durable save was acknowledged",
                             guid.ToString());
           });
}

void PlayerbotRepository::Save(PlayerbotAI* botAI, PlayerbotsDatabaseTransaction trans)
{
    ObjectGuid::LowType guid = botAI->GetBot()->GetGUID().GetCounter();

    PlayerbotsDatabasePreparedStatement* deleteStatement =
        PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_DEL_DB_STORE);
    deleteStatement->SetData(0, guid);
    trans->Append(deleteStatement);

    Rows rows{{"admin_identity", PlayerbotAdmin::GetCharacterIdentity(botAI->GetBot())}};
    std::vector<std::string> data = botAI->GetAiObjectContext()->Save();
    for (std::vector<std::string>::iterator i = data.begin(); i != data.end(); ++i)
    {
        rows.emplace_back("value", *i);
    }

    rows.emplace_back("co", FormatStrategies("co", botAI->GetStrategies(BOT_STATE_COMBAT)));
    rows.emplace_back("nc", FormatStrategies("nc", botAI->GetStrategies(BOT_STATE_NON_COMBAT)));
    rows.emplace_back("dead", FormatStrategies("dead", botAI->GetStrategies(BOT_STATE_DEAD)));
    for (auto const& [key, value] : rows)
        SaveValue(trans, guid, key, value);

    std::lock_guard<std::mutex> lock(SnapshotMutex);
    Snapshots[guid] = std::move(rows);
}

std::string const PlayerbotRepository::FormatStrategies(std::string const /*type*/, std::vector<std::string> strategies)
{
    std::ostringstream out;
    for (std::vector<std::string>::iterator i = strategies.begin(); i != strategies.end(); ++i)
        out << "+" << (*i).c_str() << ",";

    std::string const res = out.str();
    return res.empty() ? res : res.substr(0, res.size() - 1);
}

void PlayerbotRepository::Reset(PlayerbotAI* botAI)
{
    ObjectGuid::LowType guid = botAI->GetBot()->GetGUID().GetCounter();

    PlayerbotsDatabaseTransaction trans = PlayerbotsDatabase.BeginTransaction();

    PlayerbotsDatabasePreparedStatement* deleteStatement =
        PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_DEL_DB_STORE);
    deleteStatement->SetData(0, guid);
    trans->Append(deleteStatement);

    Rows rows{{"admin_identity", PlayerbotAdmin::GetCharacterIdentity(botAI->GetBot())}};
    // Only the outfit command changes outfits, so a reset keeps them.
    if (UntypedValue* outfits = botAI->GetAiObjectContext()->GetUntypedValue("outfit list"))
    {
        std::string const data = outfits->Save();
        if (!data.empty())
            rows.emplace_back("value", "outfit list>" + data);
    }

    for (auto const& [key, value] : rows)
        SaveValue(trans, guid, key, value);

    {
        std::lock_guard<std::mutex> lock(SnapshotMutex);
        Snapshots[guid] = std::move(rows);
    }
    ObjectGuid const botGuid = botAI->GetBot()->GetGUID();
    Commit(botGuid, std::move(trans),
           [botGuid](bool ok)
           {
               if (!ok)
                   LOG_ERROR("playerbots", "AI reset save failed for {}; no durable save was acknowledged",
                             botGuid.ToString());
           });
}

void PlayerbotRepository::Commit(ObjectGuid guid, PlayerbotsDatabaseTransaction transaction,
                                 std::function<void(bool)> complete)
{
    SaveQueue.Push(guid.GetCounter(), std::move(transaction), std::move(complete));
}

void PlayerbotRepository::Update()
{
    SaveCallbacks.ProcessReadyCallbacks();
    SaveQueue.Update(
        [](PlayerbotsDatabaseTransaction transaction, std::function<void(bool)> complete)
        {
            SaveCallbacks.AddCallback(PlayerbotsDatabase.AsyncCommitTransaction(std::move(transaction)))
                .AfterComplete(std::move(complete));
        });
    std::lock_guard<std::mutex> lock(SnapshotMutex);
    for (auto it = Snapshots.begin(); it != Snapshots.end();)
        if (!SaveQueue.Pending(it->first))
            it = Snapshots.erase(it);
        else
            ++it;
}

bool PlayerbotRepository::IsPending(ObjectGuid guid) const { return SaveQueue.Pending(guid.GetCounter()); }
bool PlayerbotRepository::HasPending() const { return !SaveQueue.Empty(); }

void PlayerbotRepository::SaveValue(PlayerbotsDatabaseTransaction trans, uint32 guid, std::string const key,
                                    std::string const value)
{
    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_INS_DB_STORE);
    stmt->SetData(0, guid);
    stmt->SetData(1, key);
    stmt->SetData(2, value);
    trans->Append(stmt);
}

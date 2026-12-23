/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOTS_DATABASE_H
#define _PLAYERBOTS_DATABASE_H

#include "DatabaseEnvFwd.h"
#include "ModuleDatabasePool.h"
#include "MySQLConnection.h"
#include "PreparedStatement.h"
#include "Transaction.h"
#include <memory>

enum PlayerbotsDatabaseStatements : uint32
{
    /*  Naming standard for defines:
        {DB}_{SEL/INS/UPD/DEL/REP}_{Summary of data changed}
        When updating more than one field, consider looking at the calling function
        name for a suiting suffix.
    */

    PLAYERBOTS_SEL_CUSTOM_STRATEGY_BY_OWNER,
    PLAYERBOTS_SEL_CUSTOM_STRATEGY_BY_OWNER_AND_NAME,
    PLAYERBOTS_SEL_CUSTOM_STRATEGY_BY_OWNER_AND_NAME_AND_IDX,
    PLAYERBOTS_DEL_CUSTOM_STRATEGY,
    PLAYERBOTS_UPD_CUSTOM_STRATEGY,
    PLAYERBOTS_INS_CUSTOM_STRATEGY,

    PLAYERBOTS_SEL_DB_STORE,
    PLAYERBOTS_DEL_DB_STORE,
    PLAYERBOTS_INS_DB_STORE,

    PLAYERBOTS_SEL_ENCHANTS,

    PLAYERBOTS_SEL_EQUIP_CACHE,
    PLAYERBOTS_INS_EQUIP_CACHE,

    PLAYERBOTS_SEL_GUILD_TASKS_BY_VALUE,
    PLAYERBOTS_SEL_GUILD_TASKS_BY_OWNER,
    PLAYERBOTS_SEL_GUILD_TASKS_BY_OWNER_AND_TYPE,
    PLAYERBOTS_SEL_GUILD_TASKS_BY_OWNER_DISTINCT,
    PLAYERBOTS_SEL_GUILD_TASKS_BY_OWNER_ORDERED,
    PLAYERBOTS_DEL_GUILD_TASKS,
    PLAYERBOTS_INS_GUILD_TASKS,

    PLAYERBOTS_SEL_RANDOM_BOTS_VALUE,
    PLAYERBOTS_SEL_RANDOM_BOTS_BOT,
    PLAYERBOTS_SEL_RANDOM_BOTS_BY_OWNER_AND_EVENT,
    PLAYERBOTS_SEL_RANDOM_BOTS_BY_OWNER_AND_BOT,
    PLAYERBOTS_SEL_RANDOM_BOTS_BY_EVENT_AND_VALUE,
    PLAYERBOTS_INS_RANDOM_BOTS,
    PLAYERBOTS_DEL_RANDOM_BOTS,
    PLAYERBOTS_DEL_RANDOM_BOTS_BY_OWNER,
    PLAYERBOTS_DEL_RANDOM_BOTS_BY_OWNER_AND_EVENT,
    PLAYERBOTS_UPD_RANDOM_BOTS,

    PLAYERBOTS_SEL_RARITY_CACHE,
    PLAYERBOTS_INS_RARITY_CACHE,

    PLAYERBOTS_SEL_RNDITEM_CACHE,
    PLAYERBOTS_INS_RNDITEM_CACHE,

    PLAYERBOTS_SEL_TELE_CACHE,
    PLAYERBOTS_INS_TELE_CACHE,

    PLAYERBOTS_SEL_DUNGEON_SUGGESTION,

    PLAYERBOTS_SEL_TRAVELNODE,
    PLAYERBOTS_INS_TRAVELNODE,
    PLAYERBOTS_DEL_TRAVELNODE,

    PLAYERBOTS_SEL_TRAVELNODE_LINK,
    PLAYERBOTS_INS_TRAVELNODE_LINK,
    PLAYERBOTS_DEL_TRAVELNODE_LINK,

    PLAYERBOTS_SEL_TRAVELNODE_PATH,
    PLAYERBOTS_INS_TRAVELNODE_PATH,
    PLAYERBOTS_DEL_TRAVELNODE_PATH,

    PLAYERBOTS_SEL_WEIGHTSCALES,
    PLAYERBOTS_SEL_WEIGHTSCALE_DATA,

    PLAYERBOTS_INS_EQUIP_CACHE_NEW,
    PLAYERBOTS_DEL_EQUIP_CACHE_NEW,

    PLAYERBOTS_SEL_ACCOUNT_KEY,
    PLAYERBOTS_REP_ACCOUNT_KEY,

    PLAYERBOTS_SEL_ACCOUNT_LINK,
    PLAYERBOTS_SEL_ACCOUNT_LINKS_BY_ACCOUNT,
    PLAYERBOTS_INS_ACCOUNT_LINK,
    PLAYERBOTS_DEL_ACCOUNT_LINK,

    PLAYERBOTS_SEL_ACCOUNT_TYPE,
    PLAYERBOTS_SEL_ACCOUNT_TYPE_BY_ACCOUNT_AND_TYPE,
    PLAYERBOTS_SEL_ACCOUNT_TYPE_COUNT_BY_TYPE,
    PLAYERBOTS_SEL_ACCOUNT_TYPE_COUNT_BY_TYPES,
    PLAYERBOTS_INS_ACCOUNT_TYPE,
    PLAYERBOTS_UPD_ACCOUNT_TYPE,
    PLAYERBOTS_UPD_ACCOUNT_TYPE_UNASSIGN,
    PLAYERBOTS_DEL_ACCOUNT_TYPE,

    PLAYERBOTS_SEL_BIS_GEAR,

    PLAYERBOTS_DEL_GUILD_TASKS_ALL,

    PLAYERBOTS_SEL_PREFERRED_MOUNTS,

    PLAYERBOTS_DEL_RANDOM_BOTS_BY_EVENT,

    PLAYERBOTS_SEL_TEXT_CHANCE,

    PLAYERBOTS_UPD_ADMIN_RECOVERY,
    PLAYERBOTS_SEL_ADMIN_ACCOUNTS,
    PLAYERBOTS_SEL_ADMIN_REGISTRY,
    PLAYERBOTS_SEL_ADMIN_CONTROL,
    PLAYERBOTS_UPS_ADMIN_REGISTRY,
    PLAYERBOTS_UPS_ADMIN_CONTROL,
    PLAYERBOTS_SEL_ADMIN_OPERATION_REQUEST,
    PLAYERBOTS_SEL_ADMIN_OPERATION_ID,
    PLAYERBOTS_SEL_ADMIN_HISTORY,
    PLAYERBOTS_SEL_ADMIN_EVENTS,
    PLAYERBOTS_INS_ADMIN_OPERATION,
    PLAYERBOTS_UPD_ADMIN_OPERATION,
    PLAYERBOTS_UPD_ADMIN_PROGRESS,
    PLAYERBOTS_INS_ADMIN_SAVE_RECEIPT,
    PLAYERBOTS_SEL_ADMIN_SAVE_RECEIPT,

    PLAYERBOTS_SEL_PVE_LEASE_CANDIDATES,
    PLAYERBOTS_INS_PVE_LEASE_ROW,
    PLAYERBOTS_GUARD_PVE_AVAILABLE_LEASE,
    PLAYERBOTS_GUARD_PVE_OWNED_LEASE,
    PLAYERBOTS_GUARD_PVE_RUN,
    PLAYERBOTS_GUARD_PVE_GROUP_BINDING,
    PLAYERBOTS_INS_PVE_RUN,
    PLAYERBOTS_INS_PVE_MEMBER,
    PLAYERBOTS_UPD_PVE_RESERVE_LEASE,
    PLAYERBOTS_UPD_PVE_RENEW_LEASE,
    PLAYERBOTS_UPD_PVE_RELEASE_LEASE,
    PLAYERBOTS_UPD_PVE_MEMBER_LEFT,
    PLAYERBOTS_UPD_PVE_MEMBERS_LEFT,
    PLAYERBOTS_UPD_PVE_RUN_TRANSITION,
    PLAYERBOTS_UPD_PVE_RUN_ACK,
    PLAYERBOTS_UPD_PVE_RUN_RELEASE,
    PLAYERBOTS_INS_PVE_EVENT,
    PLAYERBOTS_SEL_PVE_RUN,
    PLAYERBOTS_SEL_PVE_MEMBERS,
    PLAYERBOTS_SEL_PVE_RUN_LEASES,
    PLAYERBOTS_SEL_PVE_OPERATION,
    PLAYERBOTS_SEL_PVE_RECOVERABLE_RUNS,
    PLAYERBOTS_DEL_PVE_OLD_EVENTS,
    PLAYERBOTS_DEL_PVE_OLD_MEMBERS,
    PLAYERBOTS_DEL_PVE_OLD_RUNS,

    PLAYERBOTS_GUARD_PVE_INTENT,
    PLAYERBOTS_SEL_PVE_SNAPSHOT,
    PLAYERBOTS_UPD_PVE_ADOPT_RUN,
    PLAYERBOTS_GUARD_PVE_MEMBER,
    PLAYERBOTS_UPD_PVE_ADOPT_MEMBER,

    MAX_PLAYERBOTS_STATEMENTS
};

class PlayerbotsDatabaseConnection : public MySQLConnection
{
public:
    typedef PlayerbotsDatabaseStatements Statements;

    PlayerbotsDatabaseConnection(MySQLConnectionInfo& connInfo);
    PlayerbotsDatabaseConnection(ProducerConsumerQueue<SQLOperation*>* queue, MySQLConnectionInfo& connInfo);
    ~PlayerbotsDatabaseConnection() override;

    //! Loads database type specific prepared statements
    void DoPrepareStatements() override;

    int ExecuteTransaction(std::shared_ptr<TransactionBase> transaction,
                           TransactionExecutionResult* result = nullptr) override;

protected:
    virtual int ExecutePveAttempt(std::shared_ptr<TransactionBase> const& transaction,
                                  TransactionExecutionResult& result);
};

using PlayerbotsDatabasePreparedStatement = PreparedStatement<PlayerbotsDatabaseConnection>;
using PlayerbotsDatabaseTransaction = std::shared_ptr<Transaction<PlayerbotsDatabaseConnection>>;

// Module-owned pool (see core ModuleDatabasePool): typed sugar so call sites read
// exactly like the core DatabaseWorkerPool API.
class PlayerbotsDatabasePool : public ModuleDatabasePool
{
public:
    void SetConnectionInfo(std::string_view info, uint8 asyncThreads, uint8 synchThreads)
    {
        _asyncConfigured = asyncThreads != 0;
        ModuleDatabasePool::SetConnectionInfo(info, asyncThreads, synchThreads);
    }

    void SetConnectionInfo(std::string_view info, uint8 synchThreads) { SetConnectionInfo(info, 0, synchThreads); }
    bool HasAsyncConfiguration() const { return _asyncConfigured; }

    PlayerbotsDatabasePreparedStatement* GetPreparedStatement(PlayerbotsDatabaseStatements index)
    {
        return new PlayerbotsDatabasePreparedStatement(index, GetPreparedStatementParamCount(index));
    }

    using ModuleDatabasePool::DirectExecute;
    using ModuleDatabasePool::Execute;
    using ModuleDatabasePool::Query;

    PlayerbotsDatabaseTransaction BeginTransaction()
    {
        return std::make_shared<Transaction<PlayerbotsDatabaseConnection>>();
    }

    void CommitTransaction(PlayerbotsDatabaseTransaction transaction)
    {
        ModuleDatabasePool::CommitTransaction(transaction);
    }

    void DirectCommitTransaction(PlayerbotsDatabaseTransaction transaction)
    {
        ModuleDatabasePool::DirectCommitTransaction(transaction);
    }

protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& connInfo) override
    {
        return new PlayerbotsDatabaseConnection(connInfo);
    }

    MySQLConnection* CreateAsyncConnection(ProducerConsumerQueue<SQLOperation*>* queue,
        MySQLConnectionInfo& connInfo) override
    {
        return new PlayerbotsDatabaseConnection(queue, connInfo);
    }

private:
    bool _asyncConfigured = false;
};

extern PlayerbotsDatabasePool PlayerbotsDatabase;

#endif

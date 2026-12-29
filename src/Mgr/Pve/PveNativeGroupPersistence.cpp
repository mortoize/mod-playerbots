/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveNativeGroupPersistence.h"

#include <algorithm>
#include <limits>
#include <list>

#include "Field.h"
#include "ModuleDatabasePool.h"
#include "MySQLConnection.h"
#include "MySQLPreparedStatement.h"
#include "PreparedStatement.h"
#include "QueryCallback.h"
#include "QueryResult.h"

namespace PlayerbotPve
{
namespace
{
enum PveNativeGroupStatement : std::uint32_t
{
    SelectGroupPersistence,
    MaximumGroupStatements
};

class NativeGroupConnection : public MySQLConnection
{
public:
    explicit NativeGroupConnection(MySQLConnectionInfo& info) : MySQLConnection(info) {}
    NativeGroupConnection(ProducerConsumerQueue<SQLOperation*>* queue, MySQLConnectionInfo& info)
        : MySQLConnection(queue, info)
    {
    }

protected:
    void DoPrepareStatements() override
    {
        if (!m_reconnecting)
            m_stmts.resize(MaximumGroupStatements);
        PrepareStatement(
            SelectGroupPersistence,
            "SELECT CAST(g.guid IS NOT NULL AS UNSIGNED),CAST(COALESCE(g.leaderGuid,0) AS UNSIGNED),"
            "CAST(l.guid IS NOT NULL AS UNSIGNED),CAST(COALESCE(l.dungeon,0) AS UNSIGNED),"
            "CAST(COALESCE(l.state,0) AS UNSIGNED),CAST(m.memberGuid AS UNSIGNED) "
            "FROM (SELECT ? AS guid) requested LEFT JOIN `groups` g ON g.guid=requested.guid "
            "LEFT JOIN lfg_data l ON l.guid=requested.guid LEFT JOIN group_member m ON m.guid=requested.guid "
            "ORDER BY m.memberGuid LIMIT 26",
            CONNECTION_ASYNC);
    }
};

class NativeGroupPool : public ModuleDatabasePool
{
public:
    PreparedStatement<NativeGroupConnection>* Select(std::uint32_t group)
    {
        auto* statement = new PreparedStatement<NativeGroupConnection>(
            SelectGroupPersistence, GetPreparedStatementParamCount(SelectGroupPersistence));
        statement->SetData(0, group);
        return statement;
    }

protected:
    MySQLConnection* CreateConnection(MySQLConnectionInfo& info) override { return new NativeGroupConnection(info); }
    MySQLConnection* CreateAsyncConnection(ProducerConsumerQueue<SQLOperation*>* queue,
                                           MySQLConnectionInfo& info) override
    {
        return new NativeGroupConnection(queue, info);
    }
};

std::optional<PveNativeGroupPersistenceSnapshot> Decode(std::uint32_t group, Milliseconds requested,
                                                        PreparedQueryResult const& result)
{
    if (!result || result->GetFieldCount() != 6 || !result->GetRowCount() ||
        result->GetRowCount() > PveNativeGroupPersistence::MaximumMembers)
        return std::nullopt;
    PveNativeGroupPersistenceSnapshot snapshot;
    snapshot.Group = group;
    snapshot.RequestedAt = requested;
    snapshot.ReceivedAt = MonotonicNow();
    bool first = true;
    do
    {
        auto* row = result->Fetch();
        auto groupPresent = row[0].Get<std::uint64_t>();
        auto leader = row[1].Get<std::uint64_t>();
        auto lfgPresent = row[2].Get<std::uint64_t>();
        auto dungeon = row[3].Get<std::uint64_t>();
        auto state = row[4].Get<std::uint64_t>();
        if (groupPresent > 1 || lfgPresent > 1 || dungeon > std::numeric_limits<std::uint32_t>::max() ||
            state > std::numeric_limits<std::uint8_t>::max())
            return std::nullopt;
        if (first)
        {
            snapshot.GroupPresent = groupPresent != 0;
            snapshot.Leader = leader;
            snapshot.LfgPresent = lfgPresent != 0;
            snapshot.Dungeon = static_cast<std::uint32_t>(dungeon);
            snapshot.LfgState = static_cast<std::uint8_t>(state);
            first = false;
        }
        else if (snapshot.GroupPresent != (groupPresent != 0) || snapshot.Leader != leader ||
                 snapshot.LfgPresent != (lfgPresent != 0) || snapshot.Dungeon != dungeon || snapshot.LfgState != state)
            return std::nullopt;
        if (!row[5].IsNull())
            snapshot.Members.push_back(row[5].Get<std::uint64_t>());
        else if (result->GetRowCount() != 1)
            return std::nullopt;
    } while (result->NextRow());
    return snapshot.IsConsistent() ? std::optional(std::move(snapshot)) : std::nullopt;
}
}  // namespace

struct PveNativeGroupPersistence::State
{
    explicit State(std::string const& connection) : Configured(!connection.empty())
    {
        if (Configured)
            Pool.SetConnectionInfo(connection, 1, 1);
    }
    NativeGroupPool Pool;
    std::list<QueryCallback> Callbacks;
    bool Configured = false;
    bool Opened = false;
    bool Stopped = false;
    bool Updating = false;

    void Close()
    {
        Callbacks.clear();
        Pool.Close();
        Opened = false;
    }
};

bool PveNativeGroupPersistenceSnapshot::IsConsistent() const
{
    return Group && RequestedAt && ReceivedAt >= RequestedAt &&
           (!GroupPresent ? !Leader : Leader && Leader <= std::numeric_limits<std::uint32_t>::max()) &&
           (LfgPresent || (!Dungeon && !LfgState)) && Members.size() <= PveNativeGroupPersistence::MaximumMembers &&
           std::is_sorted(Members.begin(), Members.end()) &&
           std::adjacent_find(Members.begin(), Members.end()) == Members.end() &&
           std::all_of(Members.begin(), Members.end(),
                       [](auto value) { return value && value <= std::numeric_limits<std::uint32_t>::max(); });
}

bool PveNativeGroupPersistenceSnapshot::IsCurrent(Milliseconds now) const
{
    return IsConsistent() && now >= ReceivedAt && now - RequestedAt <= PveReadinessStore::MaximumAge;
}

bool PveNativeGroupPersistenceSnapshot::IsAbsent() const
{
    return IsConsistent() && !GroupPresent && !LfgPresent && Members.empty();
}

std::string PveNativeGroupPersistenceSnapshot::Describe() const
{
    std::string text = "native-db-v1;group=" + std::to_string(Group) +
                       ";group-present=" + std::to_string(GroupPresent) + ";lfg-present=" + std::to_string(LfgPresent) +
                       ";leader=" + std::to_string(Leader) + ";dungeon=" + std::to_string(Dungeon) +
                       ";state=" + std::to_string(LfgState) + ";requested=" + std::to_string(RequestedAt) +
                       ";received=" + std::to_string(ReceivedAt);
    for (auto member : Members)
        text += ";member=" + std::to_string(member);
    return text;
}

PveNativeGroupPersistence::PveNativeGroupPersistence(std::string connection)
    : _state(std::make_shared<State>(connection))
{
}

PveNativeGroupPersistence::~PveNativeGroupPersistence() { Stop(); }

bool PveNativeGroupPersistence::Open()
{
    auto state = _state;
    if (state->Stopped || !state->Configured)
        return false;
    if (state->Opened)
        return true;
    if (state->Pool.Open() || !state->Pool.PrepareStatements())
    {
        state->Pool.Close();
        return false;
    }
    state->Opened = true;
    return true;
}

bool PveNativeGroupPersistence::Read(std::uint32_t group, Completion completion)
{
    auto state = _state;
    if (!group || !completion || state->Stopped || !state->Opened || state->Callbacks.size() >= MaximumPending)
        return false;
    auto requested = MonotonicNow();
    std::weak_ptr<State> weak = state;
    state->Callbacks.emplace_back(
        state->Pool.AsyncQuery(state->Pool.Select(group))
            .WithPreparedCallback(
                [weak, group, requested, completion = std::move(completion)](PreparedQueryResult result)
                {
                    if (auto current = weak.lock(); current && !current->Stopped)
                        completion(Decode(group, requested, result));
                }));
    return true;
}

void PveNativeGroupPersistence::Update()
{
    auto state = _state;
    if (state->Stopped || state->Updating)
        return;
    state->Updating = true;
    auto count = state->Callbacks.size();
    auto current = state->Callbacks.begin();
    while (count-- && current != state->Callbacks.end() && !state->Stopped)
    {
        if (current->InvokeIfReady())
            current = state->Callbacks.erase(current);
        else
            ++current;
    }
    state->Updating = false;
    if (state->Stopped)
        state->Close();
}

void PveNativeGroupPersistence::Stop()
{
    auto state = _state;
    state->Stopped = true;
    if (!state->Updating)
        state->Close();
}

std::size_t PveNativeGroupPersistence::Pending() const { return _state->Callbacks.size(); }
}  // namespace PlayerbotPve

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <cstdlib>
#include <thread>

#include "DatabaseEnv.h"
#include "Group.h"
#include "GroupMgr.h"
#include "MySQLThreading.h"
#include "ObjectAccessor.h"
#include "PveNativeRunBridge.h"
#include "PveRunControllerFixture.h"
#include "WorldSession.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class PveNativeGroupDatabaseTest : public PlayerbotOwnedFixture
{
public:
    static void SetUpTestSuite()
    {
        auto* connection = std::getenv("PLAYERBOTS_NATIVE_GROUP_TEST_DB");
        if (!connection)
            return;
        ASSERT_EQ(std::string_view(connection), ".;/pve-db/mysql.sock;root;;playerbots_native_characters_test");
        ASSERT_FALSE(CharacterDatabase.GetConnectionInfo());
        MySQL::Library_Init();
        CharacterDatabase.SetConnectionInfo(connection, 1, 1);
        ASSERT_EQ(CharacterDatabase.Open(), 0u);
        _opened = true;
        ASSERT_TRUE(CharacterDatabase.PrepareStatements());
        sGroupMgr->InitGroupIds();
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        if (_opened)
            CharacterDatabase.Close();
        _opened = _ready = false;
    }

protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!_ready)
            GTEST_SKIP() << "Requires the isolated native CharacterDatabase fixture";
    }

    void TearDown() override
    {
        if (_group)
        {
            _group->Disband(true);
            _group = nullptr;
        }
        PlayerbotOwnedFixture::TearDown();
    }

    void Assemble(std::size_t count, bool raid, std::uint8_t difficulty)
    {
        PveReserveRequest request;
        request.Run.Control = {42, Testing::Id(1), Testing::Id(99), 1, 1};
        request.Run.Profile = raid ? "native-raid-assembly-fixture" : "native-party-assembly-fixture";
        request.Run.ProfileVersion = 1;
        request.Run.Map = raid ? 631 : 574;
        request.Run.Difficulty = difficulty;
        request.Event.Operation = Testing::Id(2);
        request.Event.Step = "reserve";
        for (std::size_t index = 0; index < count; ++index)
        {
            auto* player =
                CreateTestPlayer(static_cast<std::uint32_t>(950000 + index), "NativeGroup" + std::to_string(index));
            player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
            player->SetLevel(80);
            player->SetDungeonDifficulty(DUNGEON_DIFFICULTY_HEROIC);
            player->SetRaidDifficulty(static_cast<Difficulty>(difficulty));
            ObjectAccessor::AddObject<Player>(player);
            PveLeaseParticipant member;
            member.Guid = player->GetGUID().GetRawValue();
            member.SessionEpoch = player->GetSession()->GetSessionEpoch();
            // This fixture exercises group effects and persistence, not AI readiness/admission or leases.
            member.AiEpoch = member.ControlEpoch = 1;
            member.Role = index < (raid ? 2u : 1u)   ? PveMemberRole::Tank
                          : index < (raid ? 5u : 2u) ? PveMemberRole::Healer
                                                     : PveMemberRole::Damage;
            member.Subgroup = raid ? static_cast<std::uint8_t>(index / 5) : 0;
            request.Participants.push_back(member);
        }
        auto proposal = Testing::Proposal(std::move(request));
        proposal.Raid = raid;
        PveNativeRunBridge native([](Player*) { return true; });
        auto result = native.CreateGroup(proposal);
        ASSERT_TRUE(result);
        ASSERT_NE(*result, 0u);
        _group = sGroupMgr->GetGroupByGUID(ObjectGuid(*result).GetCounter());
        ASSERT_TRUE(_group);
        EXPECT_TRUE(native.ObserveGroup(proposal, *result));
        auto operations = PlanPveGroupAssembly(proposal);
        for (auto const& operation : operations)
        {
            ASSERT_EQ(native.ApplyGroupOperation(proposal, operation, *result), result);
            ASSERT_TRUE(native.ObserveGroupOperation(proposal, operation, *result));
            std::array<std::size_t, 8> groups{};
            for (auto const& slot : _group->GetMemberSlots())
            {
                ASSERT_LT(slot.group, groups.size());
                ASSERT_LE(++groups[slot.group], 5u);
            }
        }
        ASSERT_EQ(_group->GetMemberSlots().size(), count);
        EXPECT_EQ(_group->isRaidGroup(), raid);
        EXPECT_EQ(raid ? _group->GetRaidDifficulty() : _group->GetDungeonDifficulty(), difficulty);
        for (auto const& operation : operations)
            EXPECT_TRUE(native.ObserveGroupOperation(proposal, operation, *result));

        // One native worker preserves enqueue order. This read fences every preceding native group write.
        bool settled = false;
        auto barrier = CharacterDatabase.AsyncQuery("SELECT 1");
        barrier.WithCallback([&](QueryResult value)
                             { settled = value && value->Fetch()[0].Get<std::uint32_t>() == 1; });
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            barrier.InvokeIfReady();
            if (settled)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } while (std::chrono::steady_clock::now() < deadline);
        ASSERT_TRUE(settled);
        auto rows =
            CharacterDatabase.Query("SELECT COUNT(*) FROM group_member WHERE guid={}", _group->GetGUID().GetCounter());
        ASSERT_TRUE(rows);
        ASSERT_EQ(rows->Fetch()[0].Get<std::uint64_t>(), count);
        for (auto const& slot : _group->GetMemberSlots())
        {
            auto savedMember = CharacterDatabase.Query(
                "SELECT memberFlags,subgroup,roles FROM group_member WHERE guid={} AND memberGuid={}",
                _group->GetGUID().GetCounter(), slot.guid.GetCounter());
            ASSERT_TRUE(savedMember);
            EXPECT_EQ(savedMember->Fetch()[0].Get<std::uint8_t>(), slot.flags);
            EXPECT_EQ(savedMember->Fetch()[1].Get<std::uint8_t>(), slot.group);
            // Native SetLfgRoles changes RAM only. Create inserts leader role0; the module lease stores its role.
            EXPECT_EQ(savedMember->Fetch()[2].Get<std::uint8_t>(),
                      slot.guid == _group->GetLeaderGUID() ? 0u : slot.roles);
        }
        auto saved = CharacterDatabase.Query("SELECT groupType,difficulty,raidDifficulty FROM `groups` WHERE guid={}",
                                             _group->GetGUID().GetCounter());
        ASSERT_TRUE(saved);
        EXPECT_EQ(bool(saved->Fetch()[0].Get<std::uint8_t>() & GROUPTYPE_RAID), raid);
        EXPECT_EQ(saved->Fetch()[raid ? 2 : 1].Get<std::uint8_t>(), difficulty);
    }

    static inline bool _opened = false;
    static inline bool _ready = false;
    Group* _group = nullptr;  // Borrowed from GroupMgr; native Disband owns destruction.
};

TEST_F(PveNativeGroupDatabaseTest, NativePartyAssemblyPersistsFiveMembersAndTheirActualRoles)
{
    Assemble(5, false, DUNGEON_DIFFICULTY_HEROIC);
}

TEST_F(PveNativeGroupDatabaseTest, NativeTenPlayerRaidAssemblyUsesRealConversionAndSubgroups)
{
    Assemble(10, true, RAID_DIFFICULTY_10MAN_NORMAL);
}

TEST_F(PveNativeGroupDatabaseTest, NativeTwentyFivePlayerRaidAssemblyNeverOverfillsAnIntermediateSubgroup)
{
    Assemble(25, true, RAID_DIFFICULTY_25MAN_NORMAL);
}
}  // namespace

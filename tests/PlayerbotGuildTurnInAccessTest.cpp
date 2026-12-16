/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ObjectAccessor.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotOperations.h"
// Game headers precede the fixture to avoid testing::Field ambiguity.
#include <gtest/gtest.h>

#include "IntegrationTestFixture.h"

namespace
{
class EnabledGuard
{
public:
    EnabledGuard() : _previous(sPlayerbotAIConfig.Enabled) { sPlayerbotAIConfig.Enabled = true; }

    ~EnabledGuard() { sPlayerbotAIConfig.Enabled = _previous; }

private:
    bool _previous;
};
}  // namespace

class PlayerbotGuildTurnInAccess : public IntegrationTestFixture
{
};

TEST_F(PlayerbotGuildTurnInAccess, DisconnectedActorCannotAuthorizeQueuedTurnIn)
{
    EnabledGuard guard;
    ObjectGuid const botGuid = ObjectGuid::Create<HighGuid::Player>(0xFFFFFFFE);
    ASSERT_EQ(ObjectAccessor::FindConnectedPlayer(botGuid), nullptr);
    GuildTurnInOperation operation(botGuid, ObjectGuid::Empty, EmblemInfo());
    operation.CaptureAccess();

    EXPECT_FALSE(operation.CheckAccess());
}

TEST_F(PlayerbotGuildTurnInAccess, ConnectedHeadlessActorRetainsQueuedAuthorization)
{
    EnabledGuard guard;
    auto* player = CreateTestPlayer(940101, "GuildTurnInTester");
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ObjectAccessor::AddObject<Player>(player);

    GuildTurnInOperation operation(player->GetGUID(), ObjectGuid::Empty, EmblemInfo());
    operation.CaptureAccess();

    EXPECT_EQ(operation.GetBotGuid(), player->GetGUID());
    EXPECT_TRUE(operation.CheckAccess());

    ObjectAccessor::RemoveObject<Player>(player);
}

TEST_F(PlayerbotGuildTurnInAccess, JoiningAGuildBeforeExecutionCannotModifyThatGuild)
{
    EnabledGuard guard;
    auto* player = CreateTestPlayer(940102, "GuildJoinedTester");
    player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ObjectAccessor::AddObject<Player>(player);
    GuildTurnInOperation operation(player->GetGUID(), ObjectGuid::Empty, EmblemInfo());
    operation.CaptureAccess();
    player->SetInGuild(12345);

    EXPECT_TRUE(operation.CheckAccess());
    EXPECT_FALSE(operation.Execute());
    EXPECT_EQ(player->GetGuildId(), 12345u);
    ObjectAccessor::RemoveObject<Player>(player);
}

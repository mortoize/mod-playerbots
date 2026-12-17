/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <list>
#include <memory>

#include "AiObjectContext.h"
#include "ChatShortcutActions.h"
#include "Engine.h"
#include "LastMovementValue.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PositionValue.h"
#include "ReactionEngine.h"

// The fixture imports testing::Action and testing::Optional. Include it after the module types.
#include "IntegrationTestFixture.h"

namespace
{
class FollowTestAI : public PlayerbotAI
{
public:
    FollowTestAI(Player* player, Player* owner)
    {
        bot = player;
        master = owner;
        AiObjectContext::BuildAllSharedContexts();
        aiObjectContext = new AiObjectContext(this);
        for (uint8 state = 0; state < BOT_STATE_REACTION; ++state)
            engines[state] = new Engine(this, aiObjectContext);
        engines[BOT_STATE_REACTION] = reactionEngine = new ReactionEngine(this, aiObjectContext);
        currentEngine = engines[BOT_STATE_NON_COMBAT];
    }
};

class PlayerbotFollowCommandTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        owner = CreateTestPlayer(910001, "FollowOwner");
        owner->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        ObjectAccessor::AddObject(owner);
        bot = CreateTestPlayer(910002, "FollowBot");
        ai = std::make_unique<FollowTestAI>(bot, owner);
    }

    void TearDown() override
    {
        ai.reset();
        ObjectAccessor::RemoveObject(owner);
        IntegrationTestFixture::TearDown();
    }

    void LoadAutonomousProfile()
    {
        ai->ChangeStrategy("+chat,+follow,+new rpg,+grind,+rpg,+travel,+explore,+move random,+bg,+lfg,+loot,+mount",
                           BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+chat,+dps assist,+avoid aoe,+formation", BOT_STATE_COMBAT);
        ai->ChangeStrategy("+chat,+react", BOT_STATE_REACTION);
        ai->rpgInfo.ChangeToWanderRandom();
        auto* context = ai->GetAiObjectContext();
        context->GetValue<LastMovement&>("last movement")->Get().Set(owner);
        auto& positions = context->GetValue<PositionMap&>("position")->Get();
        positions["stay"].Set(10.0f, 20.0f, 30.0f, 0);
        positions["return"].Set(40.0f, 50.0f, 60.0f, 0);
    }

    Player* owner = nullptr;
    Player* bot = nullptr;
    std::unique_ptr<FollowTestAI> ai;
};

TEST_F(PlayerbotFollowCommandTest, QueuedWhisperPartyAndRaidKeepTheCapturedSession)
{
    for (uint32 type : {uint32(CHAT_MSG_WHISPER), uint32(CHAT_MSG_PARTY), uint32(CHAT_MSG_RAID)})
    {
        for (std::string const command : {"follow", "summon"})
        {
            std::list<ChatCommandHolder> queue;
            queue.push_back(ChatCommandHolder(command, owner->GetGUID(), PLAYERBOT_SECURITY_ALLOW_ALL, type, 37));
            auto& queued = queue.front();
            EXPECT_EQ(queued.GetCommand(), command);
            EXPECT_EQ(queued.GetType(), type);
            EXPECT_EQ(queued.GetTime(), 37);
            EXPECT_EQ(queued.GetOwnerGuid(), owner->GetGUID());
            EXPECT_EQ(queued.GetRequiredLevel(), PLAYERBOT_SECURITY_ALLOW_ALL);
            EXPECT_NE(queued.GetAccessIdentity().SessionEpoch, 0u);
            EXPECT_TRUE(PlayerbotAccess::IsCurrent(owner, queued.GetAccessIdentity()));
        }
    }
}

TEST_F(PlayerbotFollowCommandTest, QueueCopiesCannotAdoptAReplacementSessionOrNewAuthorization)
{
    ChatCommandHolder original("follow", owner->GetGUID(), PLAYERBOT_SECURITY_ALLOW_ALL);
    Player* replacement = CreateTestPlayer(910003, "ReplacementOwner");
    replacement->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ObjectAccessor::RemoveObject(owner);
    ObjectAccessor::AddObject(replacement);
    ChatCommandHolder copy(original);
    EXPECT_EQ(copy.GetAccessIdentity().SessionEpoch, original.GetAccessIdentity().SessionEpoch);
    EXPECT_FALSE(PlayerbotAccess::IsCurrent(replacement, copy.GetAccessIdentity()));
    auto changed = copy.GetAccessIdentity();
    changed.Internal = false;
    changed.Generation = 12;
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches(copy.GetAccessIdentity(), changed));
    ObjectAccessor::RemoveObject(replacement);
    ObjectAccessor::AddObject(owner);
}

TEST_F(PlayerbotFollowCommandTest, FollowStopsAutonomousMovementAndKeepsCombatAndSupportStrategies)
{
    LoadAutonomousProfile();
    auto combat = ai->GetStrategies(BOT_STATE_COMBAT);
    auto reactions = ai->GetStrategies(BOT_STATE_REACTION);
    bot->SetLevel(80);
    bot->SetMoney(12345);
    FollowChatShortcutAction follow(ai.get());
    follow.ConfigureFollow();

    EXPECT_TRUE(ai->HasStrategy("follow", BOT_STATE_NON_COMBAT));
    for (std::string const strategy : {"new rpg", "grind", "rpg", "travel", "explore", "move random", "bg", "lfg"})
        EXPECT_FALSE(ai->HasStrategy(strategy, BOT_STATE_NON_COMBAT)) << strategy;
    EXPECT_TRUE(ai->HasStrategy("loot", BOT_STATE_NON_COMBAT));
    EXPECT_TRUE(ai->HasStrategy("mount", BOT_STATE_NON_COMBAT));
    EXPECT_EQ(ai->GetStrategies(BOT_STATE_COMBAT), combat);
    EXPECT_EQ(ai->GetStrategies(BOT_STATE_REACTION), reactions);
    EXPECT_EQ(ai->rpgInfo.GetStatus(), RPG_IDLE);
    auto* context = ai->GetAiObjectContext();
    EXPECT_EQ(context->GetValue<TravelTarget*>("travel target")->Get()->getStatus(), TRAVEL_STATUS_EXPIRED);
    EXPECT_EQ(context->GetValue<LastMovement&>("last movement")->Get().lastFollow, nullptr);
    auto& positions = context->GetValue<PositionMap&>("position")->Get();
    EXPECT_FALSE(positions["stay"].isSet());
    EXPECT_FALSE(positions["return"].isSet());
    EXPECT_EQ(ai->GetMaster(), owner);
    EXPECT_EQ(bot->GetLevel(), 80u);
    EXPECT_EQ(bot->GetMoney(), 12345u);
}

TEST_F(PlayerbotFollowCommandTest, FollowPreservesActiveCombatAndTaxiMovement)
{
    for (bool taxi : {false, true})
    {
        LoadAutonomousProfile();
        if (taxi)
            bot->AddUnitState(UNIT_STATE_IN_FLIGHT);
        else
            bot->SetUnitFlag(UNIT_FLAG_IN_COMBAT);
        FollowChatShortcutAction follow(ai.get());
        follow.ConfigureFollow();
        EXPECT_EQ(ai->GetAiObjectContext()->GetValue<LastMovement&>("last movement")->Get().lastFollow, owner);
        EXPECT_TRUE(ai->HasStrategy("follow", BOT_STATE_NON_COMBAT));
        bot->ClearUnitState(UNIT_STATE_IN_FLIGHT);
        bot->RemoveUnitFlag(UNIT_FLAG_IN_COMBAT);
    }
}

TEST_F(PlayerbotFollowCommandTest, ExplicitAutonomousModeCanResumeAfterFollow)
{
    LoadAutonomousProfile();
    FollowChatShortcutAction follow(ai.get());
    follow.ConfigureFollow();
    ai->ChangeStrategy("-follow,+new rpg,+grind", BOT_STATE_NON_COMBAT);
    EXPECT_FALSE(ai->HasStrategy("follow", BOT_STATE_NON_COMBAT));
    EXPECT_TRUE(ai->HasStrategy("new rpg", BOT_STATE_NON_COMBAT));
    EXPECT_TRUE(ai->HasStrategy("grind", BOT_STATE_NON_COMBAT));
}

TEST_F(PlayerbotFollowCommandTest, MissingMasterLeavesTheProfileAndMovementUnchanged)
{
    LoadAutonomousProfile();
    auto strategies = ai->GetStrategies(BOT_STATE_NON_COMBAT);
    ai->SetMaster(nullptr);
    FollowChatShortcutAction follow(ai.get());
    follow.ConfigureFollow();
    EXPECT_EQ(ai->GetStrategies(BOT_STATE_NON_COMBAT), strategies);
    EXPECT_EQ(ai->GetAiObjectContext()->GetValue<LastMovement&>("last movement")->Get().lastFollow, owner);
}
}  // namespace

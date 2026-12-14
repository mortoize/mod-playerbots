/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PlayerbotAccess.h"
#include "PlayerbotAdminModel.h"
#include "PlayerbotOperations.h"

#include <gtest/gtest.h>

using namespace PlayerbotAdmin;

TEST(PlayerbotGuildTurnInAccess, DisconnectedActorCannotAuthorizeQueuedTurnIn)
{
    struct EnabledGuard
    {
        bool Previous = sPlayerbotAIConfig.Enabled;
        ~EnabledGuard() { sPlayerbotAIConfig.Enabled = Previous; }
    } guard;
    sPlayerbotAIConfig.Enabled = true;

    ObjectGuid const botGuid = ObjectGuid::Create<HighGuid::Player>(0xFFFFFFFE);
    ASSERT_EQ(ObjectAccessor::FindConnectedPlayer(botGuid), nullptr);
    GuildTurnInOperation operation(botGuid, ObjectGuid::Empty, EmblemInfo());
    operation.CaptureAccess();

    EXPECT_FALSE(operation.CheckAccess());
}

TEST(PlayerbotAdminCatalog, CombinesFiltersAndKeepsStableGuidTieBreaker)
{
    Bot first;
    first.Guid = 9;
    first.Name = "Mage";
    first.Kind = "random";
    first.Level = 80;
    first.Account = 7;
    first.Held = true;
    Bot second = first;
    second.Guid = 3;
    Bot other = first;
    other.Guid = 5;
    other.Level = 70;
    Filter filter;
    filter.Kind = "random";
    filter.Account = 7;
    filter.MinimumLevel = 80;
    filter.Held = true;
    filter.Sort = "name";
    auto rows = Select({first, other, second}, filter);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].Guid, 3u);
    EXPECT_EQ(rows[1].Guid, 9u);
}

TEST(PlayerbotAdminCatalog, CandidatesRequireExplicitOptInAndDoNotReplaceKnownBots)
{
    Bot known;
    known.Guid = 1;
    known.Level = 40;
    known.Kind = "alt";
    Bot candidate = known;
    candidate.Guid = 2;
    candidate.Kind = "candidate";
    Filter filter;
    auto hidden = Select({known, candidate}, filter);
    ASSERT_EQ(1u, hidden.size());
    EXPECT_EQ(1u, hidden.front().Guid);
    filter.IncludeCandidates = true;
    auto included = Select({known, candidate}, filter);
    ASSERT_EQ(2u, included.size());
    EXPECT_EQ(1u, included[0].Guid);
    EXPECT_EQ(2u, included[1].Guid);
}

TEST(PlayerbotAdminCatalog, RejectsInvalidRangesAndSorting)
{
    Filter filter;
    filter.PageSize = 1;
    EXPECT_TRUE(filter.Validate().empty());
    filter.PageSize = 100;
    EXPECT_TRUE(filter.Validate().empty());
    filter.PageSize = 101;
    EXPECT_EQ(filter.Validate(), "INVALID_RANGE");
    filter.PageSize = 0;
    EXPECT_EQ(filter.Validate(), "INVALID_RANGE");
    filter.PageSize = 20;
    filter.MinimumLevel = 81;
    EXPECT_EQ(filter.Validate(), "INVALID_RANGE");
    filter.MinimumLevel = 0;
    filter.Sort = "account;DROP";
    EXPECT_EQ(filter.Validate(), "INVALID_FILTER");
}

TEST(PlayerbotAdminCatalog, SnapshotBindsActorRealmAndExactExpiry)
{
    Snapshot snapshot;
    snapshot.Actor = "account:7";
    snapshot.Realm = 1;
    snapshot.Created = 1000;
    EXPECT_TRUE(snapshot.CanRead("account:7", 1, 60999));
    EXPECT_FALSE(snapshot.CanRead("account:7", 1, 61000));
    EXPECT_FALSE(snapshot.CanRead("account:7", 1, 61001));
    EXPECT_FALSE(snapshot.CanRead("account:7", 2, 2000));
    EXPECT_FALSE(snapshot.CanRead("account:8", 1, 2000));
    EXPECT_FALSE(snapshot.CanRead("account:7", 1, 999));
}

TEST(PlayerbotAdminControl, ProtectsHumansAndOnlyAllowsExplicitSelfOff)
{
    Bot human;
    human.HumanClient = true;
    human.State = "human_online";
    EXPECT_EQ(MutationFailure(human, "logout"), "REAL_PLAYER");
    EXPECT_EQ(MutationFailure(human, "hold"), "REAL_PLAYER");
    human.Kind = "self";
    human.HasAi = true;
    EXPECT_TRUE(MutationFailure(human, "selfoff").empty());
    EXPECT_EQ(MutationFailure(human, "summon"), "REAL_PLAYER");
}

TEST(PlayerbotAdminControl, HoldAndIdentityGuardLoginWithoutBlockingUnhold)
{
    Bot bot;
    bot.IdentityReady = false;
    EXPECT_EQ(MutationFailure(bot, "login"), "IDENTITY_NOT_READY");
    bot.IdentityReady = true;
    bot.Held = true;
    EXPECT_EQ(MutationFailure(bot, "login"), "HELD");
    EXPECT_TRUE(MutationFailure(bot, "unhold").empty());
    bot.Held = false;
    EXPECT_TRUE(MutationFailure(bot, "login").empty());
}

namespace
{
Bot KnownBot()
{
    Bot bot;
    bot.Guid = 42;
    bot.Account = 7;
    bot.Incarnation = "old-character-identity";
    bot.Revision = 3;
    bot.SessionEpoch = 20;
    return bot;
}
}  // namespace
TEST(PlayerbotAdminIdentity, RejectsAccountTransferAndBindingRevisionChange)
{
    auto expected = KnownBot();
    auto current = expected;
    current.Account = 8;
    EXPECT_FALSE(IdentityMatches(expected, current));
    current.Account = expected.Account;
    ++current.Revision;
    EXPECT_FALSE(IdentityMatches(expected, current));
}
TEST(PlayerbotAdminIdentity, RejectsReusedGuidAndCharacterRelog)
{
    auto expected = KnownBot();
    auto current = expected;
    current.Incarnation = "new-character-with-the-same-guid";
    EXPECT_FALSE(IdentityMatches(expected, current));
    current.Incarnation = expected.Incarnation;
    ++current.SessionEpoch;
    EXPECT_FALSE(IdentityMatches(expected, current));
}
TEST(PlayerbotAdminIdentity, OfflineLoginAllowsANewSessionButKeepsCharacterBinding)
{
    auto expected = KnownBot();
    expected.SessionEpoch = 0;
    auto current = expected;
    current.SessionEpoch = 99;
    EXPECT_TRUE(IdentityMatches(expected, current));
    current.Incarnation.clear();
    EXPECT_FALSE(IdentityMatches(expected, current));
}
TEST(PlayerbotAdminIdentity, UnregisteredSelfBotStillNeedsItsOriginalHumanSession)
{
    auto expected = KnownBot();
    expected.HumanClient = true;
    expected.Kind = "self";
    expected.HasAi = true;
    expected.Incarnation.clear();
    auto current = expected;
    EXPECT_TRUE(IdentityMatches(expected, current));
    ++current.SessionEpoch;
    EXPECT_FALSE(IdentityMatches(expected, current));
    expected.HumanClient = false;
    current = expected;
    EXPECT_FALSE(IdentityMatches(expected, current));
}
TEST(PlayerbotAdminControl, BusyLoadingAndInstanceStatesDoNotReachGenericMutations)
{
    auto bot = KnownBot();
    bot.IdentityReady = true;
    bot.HasAi = true;
    bot.State = "loading";
    EXPECT_EQ("BUSY", MutationFailure(bot, "resetai"));
    bot.State = "online";
    bot.Busy = true;
    EXPECT_EQ("BUSY", MutationFailure(bot, "summon"));
    bot.Busy = false;
    bot.Instance = 22;
    EXPECT_EQ("IN_INSTANCE", MutationFailure(bot, "assign"));
    EXPECT_TRUE(MutationFailure(bot, "logout").empty());
}

TEST(PlayerbotControllerIdentity, RejectsAuthorizationGenerationChangeAndCharacterRelog)
{
    EXPECT_TRUE(PlayerbotAccess::IdentityMatches({3, 10}, {3, 10}));
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches({3, 10}, {4, 10}));
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches({3, 10}, {3, 11}));
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches({0, 0}, {0, 0}));
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches({0, 10}, {0, 10}));
    EXPECT_TRUE(PlayerbotAccess::IdentityMatches({0, 10, true}, {0, 10, true}));
    EXPECT_FALSE(PlayerbotAccess::IdentityMatches({0, 10, true}, {3, 10, false}));
}

TEST(PlayerbotAdminControl, UnknownSessionProvenanceBlocksEveryMutation)
{
    auto bot = KnownBot();
    bot.IdentityReady = true;
    bot.HasAi = true;
    bot.State = "unknown_session";
    for (auto const& action :
         {"login", "logout", "hold", "unhold", "assign", "release", "summon", "revive", "resetai", "selfoff"})
        EXPECT_EQ("UNKNOWN_SESSION", MutationFailure(bot, action)) << action;
}
TEST(PlayerbotAdminCatalog, ClassAndFactionDiscriminatorsRejectInvalidValues)
{
    Filter filter;
    filter.Class = 10;
    EXPECT_EQ("INVALID_FILTER", filter.Validate());
    filter.Class = 0;
    EXPECT_EQ("INVALID_FILTER", filter.Validate());
    filter.Class = 11;
    filter.Faction = 2;
    EXPECT_EQ("INVALID_FILTER", filter.Validate());
    filter.Faction = 1;
    EXPECT_TRUE(filter.Validate().empty());
}

TEST(PlayerbotAdminIdentity, RejectsReplacementAiInsideTheSameHumanSession)
{
    auto expected = KnownBot();
    expected.HumanClient = true;
    expected.Kind = "self";
    expected.HasAi = true;
    expected.AiEpoch = 5;
    auto current = expected;
    current.AiEpoch = 6;
    EXPECT_FALSE(IdentityMatches(expected, current));
    current.AiEpoch = 5;
    EXPECT_TRUE(IdentityMatches(expected, current));
}

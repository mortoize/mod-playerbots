/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveReadinessStore.h"

using namespace PlayerbotPve;

namespace
{
PveActorIdentity const Bot{0x100000001ull, 2, 3, false};
PveReadinessQuery const Query{574, 1, {605, 1766}, {17030}};

PveReadinessSnapshot Sample(PveReadinessTicket ticket)
{
    PveReadinessSnapshot snapshot;
    snapshot.Ticket = std::move(ticket);
    snapshot.Health = snapshot.MaximumHealth = 100;
    return snapshot;
}
}  // namespace

TEST(PveReadinessStoreTest, NoUnrequestedActorOrInvalidQueryCreatesWork)
{
    PveReadinessStore store;
    EXPECT_FALSE(store.HasRequests());
    EXPECT_FALSE(store.Begin(Bot, 100));
    auto invalid = Query;
    invalid.Spells = {605, 605};
    EXPECT_EQ(store.Request(Bot, invalid, 100), 0u);
    invalid.Spells = {1766, 605};
    EXPECT_EQ(store.Request(Bot, invalid, 100), 0u);
    invalid = Query;
    invalid.Items = {0};
    EXPECT_EQ(store.Request(Bot, invalid, 100), 0u);
    EXPECT_EQ(store.Request({Bot.Guid, 2, 0, false}, Query, 100), 0u);
    EXPECT_EQ(store.Request({Bot.Guid, 2, 3, true}, Query, 100), 0u);
    EXPECT_FALSE(store.HasRequests());
}

TEST(PveReadinessStoreTest, StableRequestsAreSampledOncePerIntervalAndExpireWithoutRenewal)
{
    PveReadinessStore store;
    auto generation = store.Request(Bot, Query, 100);
    ASSERT_NE(generation, 0u);
    EXPECT_EQ(store.Request(Bot, Query, 200), generation);
    ASSERT_TRUE(store.MaySample(Bot.Guid, 200));
    auto ticket = store.Begin(Bot, 200);
    ASSERT_TRUE(ticket);
    EXPECT_TRUE(store.Publish(Sample(*ticket), 200));
    EXPECT_FALSE(store.MaySample(Bot.Guid, 1199));
    EXPECT_FALSE(store.Begin(Bot, 1199));
    EXPECT_TRUE(store.Read(Bot, generation, 1700));
    EXPECT_FALSE(store.Read(Bot, generation, 1701));
    EXPECT_FALSE(store.Read(Bot, generation, 199));
    EXPECT_TRUE(store.Begin(Bot, 1200));
    EXPECT_FALSE(store.Begin(Bot, 30200));
    store.Prune(30200);
    EXPECT_FALSE(store.HasRequests());
}

TEST(PveReadinessStoreTest, DirtyNativeStateRejectsBothTheOldSnapshotAndInflightPublication)
{
    PveReadinessStore store;
    auto oldGeneration = store.Request(Bot, Query, 100);
    auto ticket = store.Begin(Bot, 100);
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(store.Publish(Sample(*ticket), 100));
    store.MarkDirty(Bot.Guid);
    EXPECT_FALSE(store.Read(Bot, oldGeneration, 101));
    EXPECT_FALSE(store.Publish(Sample(*ticket), 101));
    auto generation = store.Request(Bot, Query, 101);
    ASSERT_GT(generation, oldGeneration);
    auto replacement = store.Begin(Bot, 101);
    ASSERT_TRUE(replacement);
    EXPECT_TRUE(store.Publish(Sample(*replacement), 101));
    EXPECT_TRUE(store.Read(Bot, generation, 101));
}

TEST(PveReadinessStoreTest, ActorRevocationRejectsCachedAndInflightSamplesBeforeTheNextOwnerUpdate)
{
    PveReadinessStore store;
    auto generation = store.Request(Bot, Query, 100);
    auto ticket = store.Begin(Bot, 100);
    ASSERT_TRUE(ticket);
    PveAuthoritySource source;
    auto snapshot = Sample(*ticket);
    snapshot.Authority = source.Capture();
    ASSERT_TRUE(store.Publish(snapshot, 100));
    ASSERT_TRUE(store.Read(Bot, generation, 100));
    source.Revoke();
    EXPECT_FALSE(store.Read(Bot, generation, 100));
    EXPECT_FALSE(store.Publish(snapshot, 100));
}

TEST(PveReadinessStoreTest, ReplacedSessionsAndAiIncarnationsCannotPublishOrRemoveNewWork)
{
    PveReadinessStore store;
    ASSERT_NE(store.Request(Bot, Query, 100), 0u);
    auto old = store.Begin(Bot, 100);
    ASSERT_TRUE(old);
    auto replacement = Bot;
    ++replacement.SessionEpoch;
    ++replacement.AiEpoch;
    auto generation = store.Request(replacement, Query, 101);
    EXPECT_FALSE(store.Publish(Sample(*old), 101));
    EXPECT_FALSE(store.Begin(Bot, 101));
    store.Remove(Bot);
    auto ticket = store.Begin(replacement, 101);
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(store.Publish(Sample(*ticket), 101));
    EXPECT_TRUE(store.Read(replacement, generation, 101));
}

TEST(PveReadinessStoreTest, ProfileChangesAndRequestExpiryNeverReuseAnOldGeneration)
{
    PveReadinessStore store;
    auto generation = store.Request(Bot, Query, 100);
    auto old = store.Begin(Bot, 100);
    ASSERT_TRUE(old);
    auto query = Query;
    ++query.ProfileVersion;
    auto replacement = store.Request(Bot, query, 101);
    EXPECT_GT(replacement, generation);
    EXPECT_FALSE(store.Publish(Sample(*old), 101));
    EXPECT_GT(store.Request(Bot, query, 30101), replacement);
    store.Clear();
    EXPECT_GT(store.Request(Bot, query, 30102), replacement);
}

TEST(PveReadinessStoreTest, OutOfOrderDuplicateFutureAndSlowSamplesAreRejected)
{
    PveReadinessStore store;
    auto generation = store.Request(Bot, Query, 100);
    auto first = store.Begin(Bot, 100);
    auto second = store.Begin(Bot, 1100);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_FALSE(store.Publish(Sample(*first), 1100));
    EXPECT_FALSE(store.Publish(Sample(*second), 1099));
    EXPECT_FALSE(store.Publish(Sample(*second), 2601));
    EXPECT_FALSE(store.Read(Bot, generation, 2601));
    EXPECT_TRUE(store.Publish(Sample(*second), 1100));
    EXPECT_FALSE(store.Publish(Sample(*second), 1100));
}

TEST(PveReadinessStoreTest, HumansHaveSessionIdentityWithoutBotAiOrImplicitReadyConfirmation)
{
    PveReadinessStore store;
    PveActorIdentity human{Bot.Guid, 2, 0, true};
    auto generation = store.Request(human, Query, 100);
    ASSERT_NE(generation, 0u);
    auto ticket = store.Begin(human, 100);
    ASSERT_TRUE(ticket);
    EXPECT_TRUE(store.Publish(Sample(*ticket), 100));
    auto snapshot = store.Read(human, generation, 100);
    ASSERT_TRUE(snapshot);
    EXPECT_TRUE(snapshot->Ticket.Actor.Human);
    EXPECT_EQ(snapshot->AiRoleMask, 0u);
    EXPECT_EQ(snapshot->TalentData, Readiness::Unknown);
}

TEST(PveReadinessStoreTest, ActorLimitIsBoundedAndExpiredWorkCanBeReplaced)
{
    PveReadinessStore store;
    for (std::size_t index = 1; index <= PveReadinessStore::MaximumActors; ++index)
        ASSERT_NE(store.Request({index, 2, 3, false}, Query, 100), 0u);
    PveActorIdentity extra{PveReadinessStore::MaximumActors + 1, 2, 3, false};
    EXPECT_EQ(store.Request(extra, Query, 100), 0u);
    EXPECT_NE(store.Request(extra, Query, 30100), 0u);
    EXPECT_FALSE(store.MaySample(1, 30100));
    EXPECT_TRUE(store.MaySample(extra.Guid, 30100));
}

TEST(PveReadinessStoreTest, RotatingDiscoveryExpiresEvenIfPolledDirtyOrPublishingLate)
{
    PveReadinessStore store;
    auto first = store.RequestDiscovery(Bot, Query, 100, 10100);
    ASSERT_NE(first, 0u);
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 9100, 10100), first);
    store.MarkDirty(Bot.Guid);
    auto pending = store.Begin(Bot, 10099);
    ASSERT_TRUE(pending);
    auto other = Query;
    other.ProfileId = 575;
    EXPECT_EQ(store.RequestDiscovery(Bot, other, 10099, 20100), 0u);
    auto second = store.RequestDiscovery(Bot, other, 10100, 20100);
    ASSERT_NE(second, 0u);
    EXPECT_NE(pending->Generation, second);
    EXPECT_FALSE(store.Publish(Sample(*pending), 10100));
    auto next = store.Begin(Bot, 10100);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->Query, other);
    EXPECT_EQ(next->Generation, second);
    EXPECT_TRUE(store.Publish(Sample(*next), 10100));
}

TEST(PveReadinessStoreTest, OwnerAdoptsDiscoveryTicketAndKeepsItsOwnExpiry)
{
    PveReadinessStore store;
    auto first = store.RequestDiscovery(Bot, Query, 100, 10100);
    auto ticket = store.Begin(Bot, 10000);
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(store.Publish(Sample(*ticket), 10000));
    ASSERT_EQ(store.Request(Bot, Query, 10001), first);
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 10002, 10100), first);
    store.Prune(10100);
    EXPECT_TRUE(store.Read(Bot, first, 10100));
    auto alternate = Query;
    alternate.ProfileId = 575;
    EXPECT_EQ(store.RequestDiscovery(Bot, alternate, 10100, 20100), 0u);
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 40000, 50000), first);
    EXPECT_EQ(store.RequestDiscovery(Bot, alternate, 40000, 50000), 0u);
    EXPECT_NE(store.RequestDiscovery(Bot, alternate, 40001, 50000), 0u);
}

TEST(PveReadinessStoreTest, BadDiscoveryDeadlineCannotCreateOrCancelWork)
{
    PveReadinessStore store;
    for (auto end : {0u, 99u, 100u, 30101u})
        EXPECT_EQ(store.RequestDiscovery(Bot, Query, 100, end), 0u);
    EXPECT_FALSE(store.HasRequests());
    auto owner = store.Request(Bot, Query, 100);
    ASSERT_NE(owner, 0u);
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 101, 100), 0u);
    auto ticket = store.Begin(Bot, 200);
    ASSERT_TRUE(ticket);
    EXPECT_EQ(ticket->Generation, owner);
}

TEST(PveReadinessStoreTest, DiscoveryCannotReplaceOrInvalidateAnotherLiveProfileRequest)
{
    PveReadinessStore store;
    auto owner = store.Request(Bot, Query, 100);
    auto ticket = store.Begin(Bot, 100);
    ASSERT_TRUE(ticket);
    auto other = Query;
    other.ProfileId = 575;
    EXPECT_EQ(store.RequestDiscovery(Bot, other, 101), 0u);
    ASSERT_TRUE(store.Publish(Sample(*ticket), 101));
    EXPECT_TRUE(store.Read(Bot, owner, 101));
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 102), owner);
    EXPECT_TRUE(store.Read(Bot, owner, 102));
}

TEST(PveReadinessStoreTest, DiscoveryCannotExtendAConflictingRequestOrReplaceItsActorIncarnation)
{
    PveReadinessStore store;
    ASSERT_NE(store.Request(Bot, Query, 100), 0u);
    auto replacement = Bot;
    ++replacement.SessionEpoch;
    EXPECT_EQ(store.RequestDiscovery(replacement, Query, 200), 0u);
    auto other = Query;
    other.ProfileVersion = 2;
    EXPECT_EQ(store.RequestDiscovery(Bot, other, 30099), 0u);
    EXPECT_NE(store.RequestDiscovery(replacement, other, 30100), 0u);
    EXPECT_FALSE(store.Begin(Bot, 30100));
    EXPECT_TRUE(store.Begin(replacement, 30100));
}

TEST(PveReadinessStoreTest, OwnerRequestsCanReplaceDiscoveryAndDirtyPublicationCannotBeReused)
{
    PveReadinessStore store;
    auto discovery = store.RequestDiscovery(Bot, Query, 100);
    ASSERT_NE(discovery, 0u);
    auto ticket = store.Begin(Bot, 100);
    ASSERT_TRUE(ticket);
    store.MarkDirty(Bot.Guid);
    EXPECT_FALSE(store.Publish(Sample(*ticket), 101));
    EXPECT_NE(store.RequestDiscovery(Bot, Query, 101), discovery);
    auto ownerQuery = Query;
    ownerQuery.Items.clear();
    auto owner = store.Request(Bot, ownerQuery, 102);
    EXPECT_NE(owner, discovery);
    EXPECT_NE(owner, 0u);
    EXPECT_EQ(store.RequestDiscovery(Bot, Query, 103), 0u);
}

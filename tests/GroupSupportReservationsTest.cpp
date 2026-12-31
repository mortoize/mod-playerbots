/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "ChannelCoveragePolicy.h"
#include "HeroismCoveragePolicy.h"
#include "SupportReservations.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey TestContext() { return {100, 631, 42, 1, 1, 1, 1, 1}; }

SupportTask MakeTask(std::uint64_t id = 1, std::uint64_t caster = 10, Milliseconds begin = 10000,
                     Milliseconds ready = 130000)
{
    SupportTask task;
    task.Token = {TestContext(), {caster, 2, caster}, id, 1, 1};
    task.TargetGuid = 20;
    task.CastWindow = {begin, begin + 1000};
    task.EffectWindow = {begin, begin + 6000};
    task.Claims = {{{caster, ResourceKind::SpellCooldown, 64205, 0}, {begin, ready}}};
    task.RequiredEvidence = EVIDENCE_AURA;
    return task;
}

ExecutionIntent Assigned(SupportTask const& task)
{
    ExecutionIntent intent;
    intent.Origin = ExecutionOrigin::AssignedTask;
    intent.Token = task.Token;
    intent.Actor = task.Token.Actor;
    intent.ActorControlEpoch = task.Token.ActorControlEpoch;
    return intent;
}
}  // namespace

namespace
{
SupportTask SharedOrder(AbilityFamily family, unsigned subgroup, std::uint64_t caster, Milliseconds begin = 10000)
{
    auto task = MakeTask(caster, caster, begin, begin + 300000);
    task.Family = family;
    task.TargetGuid = caster;
    task.EffectWindow.End = begin + 15000;
    task.Claims.front().Resource.Value = FindSupportAbility(family)->CanonicalSpell;
    task.Claims.push_back(*ChannelOrder(TestContext().GroupGuid, family, subgroup, task.CastWindow, 8000));
    return task;
}
}  // namespace

TEST(GroupSupportReservationsTest, AutomaticGroupHealingCountsOnlyReachableRecipientsInScope)
{
    using namespace PlayerbotPve;
    EXPECT_TRUE(ChannelReach(AbilityFamily::Tranquility, 3, 3, 30));
    EXPECT_FALSE(ChannelReach(AbilityFamily::Tranquility, 3, 2, 1));
    EXPECT_FALSE(ChannelReach(AbilityFamily::Tranquility, 3, 3, 30.01f));
    EXPECT_TRUE(ChannelReach(AbilityFamily::DivineHymn, 3, 2, 40));
    EXPECT_FALSE(ChannelReach(AbilityFamily::DivineHymn, 3, 2, 40.01f));
    EXPECT_FALSE(ChannelReach(AbilityFamily::DivineHymn, 3, 8, 1));
    ChannelDemand need;
    need.Wounded = 1;
    EXPECT_FALSE(need.Allows(AbilityFamily::Tranquility, true));
    need.Wounded = 2;
    EXPECT_TRUE(need.Allows(AbilityFamily::Tranquility, true));
    EXPECT_TRUE(need.Allows(AbilityFamily::DivineHymn, true));
}

TEST(GroupSupportReservationsTest, AutomaticManaChannelLeavesUrgentHealingAvailable)
{
    using namespace PlayerbotPve;
    ChannelDemand need;
    need.Low = 1;
    EXPECT_TRUE(need.Allows(AbilityFamily::HymnOfHope, true));
    need.Critical = 1;
    EXPECT_FALSE(need.Allows(AbilityFamily::HymnOfHope, true));
    EXPECT_TRUE(need.Allows(AbilityFamily::HymnOfHope, false));
    need.Critical = 0;
    need.Low = 2;
    EXPECT_FALSE(need.Allows(AbilityFamily::HymnOfHope, true));
}

TEST(GroupSupportReservationsTest, HealingChannelsRespectSubgroupsAndHopeUsesIndependentManaCoverage)
{
    auto const group = TestContext().GroupGuid;
    for (auto id : TranquilitySpellIds)
        EXPECT_EQ(SupportChannelFamily(id), AbilityFamily::Tranquility);
    for (auto id : {64844u, 64904u, 44203u, 48445u, 16190u})
        EXPECT_EQ(SupportChannelFamily(id), AbilityFamily::Unknown);

    EXPECT_FALSE(ChannelOrder(group, AbilityFamily::Tranquility, 8, {1, 2}, 8000));
    EXPECT_FALSE(ChannelOrder(group, AbilityFamily::Heroism, 1, {1, 2}, 8000));
    EXPECT_FALSE(ChannelOrder(group, AbilityFamily::HymnOfHope, 1, {1, 2}, 0));
    EXPECT_FALSE(
        ChannelOrder(group, AbilityFamily::DivineHymn, 1, {10000, std::numeric_limits<Milliseconds>::max()}, 8000));
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = SharedOrder(AbilityFamily::Tranquility, 0, 10);
    auto second = SharedOrder(AbilityFamily::Tranquility, 7, 11);
    auto hymn = SharedOrder(AbilityFamily::DivineHymn, 2, 12);
    auto hope = SharedOrder(AbilityFamily::HymnOfHope, 0, 13);
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(second, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(hope, 9000).Allowed);
    EXPECT_EQ(ledger.Reserve(hymn, 9000).Reason, SupportReason::ResourceReserved);
    EXPECT_FALSE(ledger.HasResource(hymn.Claims.front().Resource));
    EXPECT_FALSE(ledger.Reserve(SharedOrder(AbilityFamily::HymnOfHope, 3, 14), 9000).Allowed);
    EXPECT_FALSE(ledger.Reserve(SharedOrder(AbilityFamily::Tranquility, 0, 15), 9000).Allowed);
    EXPECT_TRUE(
        ledger.CheckUsage(second.Claims.back().Resource, {10000, 18000}, Assigned(second), second.Token.Actor, 1, 10000)
            .Allowed);
    EXPECT_FALSE(
        ledger.CheckUsage(hymn.Claims.back().Resource, {10000, 18000}, {}, hymn.Token.Actor, 1, 10000).Allowed);
    EXPECT_FALSE(SameChannelCoverage(first.Claims.back().Resource, {10, ResourceKind::Channel, 1, 0}));
    EXPECT_FALSE(SameChannelCoverage(first.Claims.back().Resource, ChannelCoverageKey(group + 1, hymn.Family, 2)));
}

TEST(GroupSupportReservationsTest, LatestLegalChannelStartProtectsTailButLeavesLaterRotationFree)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto hymn = SharedOrder(AbilityFamily::DivineHymn, 6, 10);
    ASSERT_TRUE(ledger.Reserve(hymn, 9000).Allowed);
    auto end = hymn.Claims.back().Window.End;
    ASSERT_EQ(end, 18999u);
    EXPECT_FALSE(ledger.Reserve(SharedOrder(AbilityFamily::Tranquility, 0, 11, end - 1), 9000).Allowed);
    EXPECT_TRUE(ledger.Reserve(SharedOrder(AbilityFamily::Tranquility, 0, 11, end), 9000).Allowed);
    auto key = ChannelCoverageKey(TestContext().GroupGuid, AbilityFamily::Tranquility, 7);
    EXPECT_TRUE(ledger.CheckUsage(key, {9000, 10000}, {}, hymn.Token.Actor, 1, 9000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(key, {9000, 10001}, {}, hymn.Token.Actor, 1, 9000).Allowed);
    ledger.Expire(hymn.CastWindow.End);
    EXPECT_FALSE(ledger.HasResource(hymn.Claims.front().Resource));
    EXPECT_TRUE(ledger.HasResource(ChannelCoverageKey(TestContext().GroupGuid, AbilityFamily::Tranquility, 0)));
}

TEST(GroupSupportReservationsTest, LateHumanChannelReleasesOnlyUnspentOverlappingOrders)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = SharedOrder(AbilityFamily::Tranquility, 0, 10);
    auto second = SharedOrder(AbilityFamily::Tranquility, 1, 11);
    auto prepared = SharedOrder(AbilityFamily::Tranquility, 2, 12);
    auto casting = SharedOrder(AbilityFamily::Tranquility, 3, 13);
    auto later = SharedOrder(AbilityFamily::DivineHymn, 2, 14, 22000);
    auto hope = SharedOrder(AbilityFamily::HymnOfHope, 0, 15);
    for (auto const& task : {first, second, prepared, casting, later, hope})
        ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(prepared.Token, 7, 10000));
    ASSERT_TRUE(ledger.RecordCast(casting.Token, 8, 10000));
    auto active = ChannelOrder(TestContext().GroupGuid, AbilityFamily::Tranquility, 0, {10100, 10101}, 6700);
    ASSERT_TRUE(active);
    std::array affected{first.Token.Actor,   second.Token.Actor, prepared.Token.Actor,
                        casting.Token.Actor, later.Token.Actor,  hope.Token.Actor};
    auto stale = first.Token.Actor;
    ++stale.SessionEpoch;
    EXPECT_EQ(ledger.YieldUnstartedChannels(*active, {&stale, 1}), 0u);
    EXPECT_EQ(ledger.YieldUnstartedChannels(*active, affected), 1u);
    EXPECT_EQ(ledger.YieldUnstartedChannels(*active, affected), 0u);
    ASSERT_TRUE(ledger.Find(first.Token));
    EXPECT_EQ(ledger.Find(first.Token)->State, TaskState::Cancelled);
    EXPECT_FALSE(ledger.Due(first.Token.Actor, 1, 10100));
    EXPECT_FALSE(ledger.HasResource(first.Claims.front().Resource));
    EXPECT_TRUE(ledger.Due(second.Token.Actor, 1, 10100));
    active->Resource = ChannelCoverageKey(TestContext().GroupGuid, AbilityFamily::DivineHymn, 4);
    EXPECT_EQ(ledger.YieldUnstartedChannels(*active, affected), 1u);
    EXPECT_FALSE(ledger.Due(second.Token.Actor, 1, 10100));
    EXPECT_TRUE(ledger.Due(hope.Token.Actor, 1, 10100));
    EXPECT_TRUE(ledger.Due(later.Token.Actor, 1, 22000));
    EXPECT_TRUE(ledger.HasResource(prepared.Claims.front().Resource));
    EXPECT_TRUE(ledger.HasResource(casting.Claims.front().Resource));
    ASSERT_TRUE(ledger.CancelPreparation(prepared.Token, 7));
    EXPECT_EQ(ledger.YieldUnstartedChannels(*active, affected), 1u);
    EXPECT_FALSE(ledger.HasResource(prepared.Claims.front().Resource));
    EXPECT_EQ(ledger.Find(casting.Token)->CastIncarnation, 8u);
}

TEST(GroupSupportReservationsTest, BloodlustAndHeroismProtectOneGroupOrderAcrossShamansUntilItsDeadline)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    ASSERT_TRUE(IsHeroismSpell(32182));
    ASSERT_TRUE(IsHeroismSpell(2825));
    EXPECT_FALSE(IsHeroismSpell(16190));
    EXPECT_EQ(SupportResourceForSpell(2825), SupportResourceForSpell(32182));
    auto shaman = [](std::uint64_t caster, Milliseconds begin)
    {
        auto task = MakeTask(caster, caster, begin, begin + 300000);
        task.Family = AbilityFamily::Heroism;
        task.TargetGuid = caster;
        task.Claims.front().Resource.Value = SupportResourceForSpell(caster == 10 ? 32182 : 2825);
        task.Claims.push_back(HeroismOrder(TestContext().GroupGuid, task.CastWindow, 9000));
        return task;
    };
    auto order = shaman(10, 30000);
    auto earlier = shaman(11, 10000);
    auto later = shaman(12, 40000);
    ASSERT_TRUE(ledger.Reserve(order, 9000).Allowed);
    EXPECT_EQ(ledger.Reserve(earlier, 9000).Reason, SupportReason::ResourceReserved);
    EXPECT_EQ(ledger.Reserve(later, 9000).Reason, SupportReason::ResourceReserved);
    EXPECT_FALSE(ledger.HasResource(earlier.Claims.front().Resource));
    auto key = HeroismGroupKey(TestContext().GroupGuid);
    EXPECT_FALSE(ledger.CheckResource(key, {}, earlier.Token.Actor, 1, 10000).Allowed);
    EXPECT_TRUE(ledger.CheckResource(HeroismGroupKey(101), {}, earlier.Token.Actor, 1, 10000).Allowed);
    EXPECT_TRUE(ledger.CheckResource(key, Assigned(order), order.Token.Actor, 1, 30000).Allowed);

    // A competing human action causes the unspent order to age out. No
    // artificial 5 minute spell spend or 10 minute group debuff persists.
    ledger.Expire(order.CastWindow.End);
    EXPECT_FALSE(ledger.HasResource(key));
    EXPECT_FALSE(ledger.HasResource(order.Claims.front().Resource));
    later.Claims.back() = HeroismOrder(TestContext().GroupGuid, later.CastWindow, 31000);
    ASSERT_TRUE(ledger.Reserve(later, 31000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(later.Token, 77, 40000));
    ledger.Expire(later.CastWindow.End);
    EXPECT_FALSE(ledger.HasResource(key));
    EXPECT_TRUE(ledger.HasResource(later.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, HumanHasteBetweenAssignmentAndCastCancelsCoverageEvenIfTheShamanMissedIt)
{
    auto decision = [](HeroismStatus caster, HeroismStatus human, bool requested)
    {
        HeroismCoverage coverage;
        coverage.Observe(caster, true, false);
        coverage.Observe(HeroismStatus::Available, false, false);
        coverage.Observe(human, false, requested);
        return coverage.Allows(requested ? 1 : 0);
    };
    EXPECT_TRUE(decision(HeroismStatus::Available, HeroismStatus::Available, true));
    EXPECT_FALSE(decision(HeroismStatus::Available, HeroismStatus::Active, true));
    EXPECT_FALSE(decision(HeroismStatus::Available, HeroismStatus::Active, false));
    EXPECT_FALSE(decision(HeroismStatus::Locked, HeroismStatus::Available, true));
    EXPECT_FALSE(decision(HeroismStatus::Available, HeroismStatus::Locked, true));
    EXPECT_TRUE(decision(HeroismStatus::Available, HeroismStatus::Locked, false));
    HeroismCoverage split;
    split.Observe(HeroismStatus::Available, true, false);
    EXPECT_FALSE(split.Allows(0));
    split.Observe(HeroismStatus::Available, false, true);
    split.Observe(HeroismStatus::Locked, false, false);
    split.Observe(HeroismStatus::Locked, false, false);
    EXPECT_FALSE(split.Allows(0));
    EXPECT_TRUE(split.Allows(1));
    EXPECT_FALSE(split.Allows(2));  // Required member absent or repeated.
}

TEST(GroupSupportReservationsTest, IncomingProtectionWaitsForActualSourceExecutionAndCoversItsObservedTime)
{
    PveAuthoritySource source;
    auto actual = std::make_shared<std::atomic<std::uint64_t>>(0);
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture(), actual};
    task.CoverageWindow = {11000, 11001};
    task.RecipientEvidence = EVIDENCE_AURA;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 77, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 77, EVIDENCE_AURA, 20, 10001));
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 77, 20, {10000, 11500}, 11500));
    EXPECT_FALSE(ledger.Finish(task.Token, 11500));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
    actual->store(12000, std::memory_order_release);
    EXPECT_FALSE(ledger.Finish(task.Token, 12001));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 77, 20, {11500, 12001}, 12001));
    EXPECT_TRUE(ledger.Finish(task.Token, 12001));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, SourceExecutionOutsideTheEffectWindowOrBeforeTheActorsCastCannotCountAsCoverage)
{
    PveAuthoritySource source;
    auto actual = std::make_shared<std::atomic<std::uint64_t>>(0);
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture(), actual};
    task.CastAt = 10000;
    task.CoverageWindow = {11000, 11001};
    task.RecipientEvidence = EVIDENCE_AURA;
    task.Effects.push_back({20, EVIDENCE_AURA, {{10000, 16000}}, {}});
    EXPECT_FALSE(task.HasExactCoverage(16000));
    for (auto timestamp : {std::uint64_t(9999), std::uint64_t(16000), std::numeric_limits<std::uint64_t>::max()})
    {
        actual->store(timestamp, std::memory_order_release);
        EXPECT_FALSE(task.HasExactCoverage(16000));
    }
    actual->store(12000, std::memory_order_release);
    EXPECT_TRUE(task.HasExactCoverage(12001));
}

TEST(GroupSupportReservationsTest, AnExecutedIncomingCastStopsQueuedAndPreparedDefensesWithoutRefundingUncertainSpend)
{
    for (bool prepared : {false, true})
    {
        PveAuthoritySource source;
        auto actual = std::make_shared<std::atomic<std::uint64_t>>(0);
        auto task = MakeTask();
        task.Trigger = {900, 1, source.Capture(), actual};
        SupportReservations ledger;
        ledger.SetContext(TestContext());
        ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
        if (prepared)
            ASSERT_TRUE(ledger.RecordPreparation(task.Token, 77, 10000));
        actual->store(10001, std::memory_order_release);
        EXPECT_TRUE(task.Trigger.IsCurrent());
        EXPECT_FALSE(task.Trigger.CanStart());
        EXPECT_FALSE(ledger.Due(task.Token.Actor, 1, 10001));
        EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10001).Allowed);
        EXPECT_FALSE(ledger.CheckPreparation(task.Token, 77, task.Token.Actor, 1, 10001).Allowed);
        ledger.Expire(10001);
        EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Cancelled);
        EXPECT_EQ(ledger.HasResource(task.Claims.front().Resource), prepared);
        if (prepared)
        {
            EXPECT_FALSE(ledger.CancelPreparation(task.Token, 78));
            ASSERT_TRUE(ledger.CancelPreparation(task.Token, 77));
            EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
        }
    }
}

TEST(GroupSupportReservationsTest, ASourceThatAlreadyExecutedOrAnUnownedExecutionStampCannotReserveNewCapacity)
{
    PveAuthoritySource source;
    auto actual = std::make_shared<std::atomic<std::uint64_t>>(10000);
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture(), actual};
    EXPECT_TRUE(task.Trigger.IsCurrent());
    EXPECT_FALSE(ledger.Reserve(task, 9000).Allowed);
    task.Trigger = {0, 0, {}, actual};
    EXPECT_FALSE(task.Trigger.IsCurrent());
    EXPECT_FALSE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_EQ(ledger.Size(), 0u);
    EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, IncompleteOrRevokedTriggerCannotReserveHalfOfItsResources)
{
    PveAuthoritySource source;
    auto active = source.Capture();
    for (auto trigger : {SupportTrigger{900, 0, active}, SupportTrigger{0, 1, active}, SupportTrigger{900, 1, {}}})
    {
        SupportReservations ledger;
        ledger.SetContext(TestContext());
        auto task = MakeTask();
        task.Trigger = trigger;
        EXPECT_FALSE(ledger.Reserve(task, 9000).Allowed);
        EXPECT_EQ(ledger.Size(), 0u);
        EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
    }
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, active};
    source.Revoke();
    EXPECT_FALSE(ledger.Reserve(task, 9000).Allowed);
}

TEST(GroupSupportReservationsTest, RevokedQueuedTriggerStopsAdmissionAndReleasesOnlyUnspentCapacity)
{
    PveAuthoritySource source;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture()};
    auto other = MakeTask(2, 11);
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(other, 9000).Allowed);
    ASSERT_TRUE(ledger.Due(task.Token.Actor, 1, 10000));
    source.Revoke();
    EXPECT_FALSE(ledger.Due(task.Token.Actor, 1, 10000));
    EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10000).Allowed);
    EXPECT_FALSE(ledger.RecordPreparation(task.Token, 77, 10000));
    ledger.Expire(10000);
    ASSERT_TRUE(ledger.Find(task.Token));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Cancelled);
    EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
    EXPECT_TRUE(ledger.HasResource(other.Claims.front().Resource));
    EXPECT_EQ(ledger.Find(other.Token)->State, TaskState::Reserved);
}

TEST(GroupSupportReservationsTest, RevokedPreparedTriggerKeepsCapacityUntilExactNativeCancellation)
{
    PveAuthoritySource source;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture()};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 77, 10000));
    source.Revoke();
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 77, task.Token.Actor, 1, 10000).Allowed);
    ledger.Expire(10000);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
    EXPECT_FALSE(ledger.CancelPreparation(task.Token, 78));
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
    ASSERT_TRUE(ledger.CancelPreparation(task.Token, 77));
    EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Cancelled);
    EXPECT_EQ(ledger.Find(task.Token)->PreparedIncarnation, 0u);
}

TEST(GroupSupportReservationsTest, CancelledIncomingEventDoesNotRefundANativeCastOrPreventItsOwnedCleanup)
{
    PveAuthoritySource source;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture()};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 77, 10000));
    source.Revoke();
    EXPECT_FALSE(ledger.Observe(task.Token, 77, EVIDENCE_AURA, task.TargetGuid, 10001));
    ASSERT_TRUE(ledger.Finish(task.Token, 10001));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Cancelled);
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Failed);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
    auto cleanup = Assigned(task);
    cleanup.Origin = ExecutionOrigin::OwnedCleanup;
    EXPECT_TRUE(ledger.CheckIntent(cleanup, task.Token.Actor, 1, 10001).Allowed);
    auto replacement = MakeTask(2, 10, 10002);
    EXPECT_FALSE(ledger.Reserve(replacement, 10001).Allowed);
}

TEST(GroupSupportReservationsTest, NativeSpendObservationIsSeparateFromRevokedTriggerAuthorization)
{
    PveAuthoritySource source;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Trigger = {900, 1, source.Capture()};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 77, 10000));
    source.Revoke();
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 77, task.Token.Actor, 1, 10000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 77, 10000));
    EXPECT_EQ(ledger.Find(task.Token)->CastIncarnation, 77u);
    ledger.Expire(10001);
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Cancelled);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, ANewSourceWitnessNeverRevivesAnOldOccurrenceToken)
{
    PveAuthoritySource source;
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto old = MakeTask();
    old.Trigger = {900, 1, source.Capture()};
    ASSERT_TRUE(ledger.Reserve(old, 9000).Allowed);
    source.Revoke();
    ledger.Expire(10000);
    auto current = MakeTask(2);
    current.Trigger = {900, 1, source.Capture()};
    ASSERT_TRUE(ledger.Reserve(current, 10000).Allowed);
    EXPECT_FALSE(old.Trigger.IsCurrent());
    EXPECT_TRUE(current.Trigger.IsCurrent());
    EXPECT_FALSE(ledger.CheckIntent(Assigned(old), old.Token.Actor, 1, 10000).Allowed);
    EXPECT_TRUE(ledger.CheckIntent(Assigned(current), current.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, DivineGuardianAndSacrificeUseOneCooldownResource)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto dg = MakeTask();
    dg.Family = AbilityFamily::DivineGuardian;
    auto dsac = MakeTask(2, 10, 20000, 140000);
    dsac.Family = AbilityFamily::DivineSacrifice;
    ASSERT_TRUE(ledger.Reserve(dg, 9000).Allowed);
    EXPECT_EQ(ledger.Reserve(dsac, 9000).Reason, SupportReason::ResourceReserved);
    EXPECT_EQ(ledger.Size(), 1u);
}

TEST(GroupSupportReservationsTest, ASpellThatRecoversBeforeAFutureSlotIsNotFrozenForTheWholeHorizon)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask(1, 10, 90000, 210000);
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    auto resource = task.Claims[0].Resource;
    EXPECT_TRUE(ledger.CheckUsage(resource, {1000, 31000}, {}, task.Token.Actor, 1, 1000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(resource, {1000, 91000}, {}, task.Token.Actor, 1, 1000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(resource, {999, 31000}, {}, task.Token.Actor, 1, 1000).Allowed);
}

TEST(GroupSupportReservationsTest, AWaterTotemCannotReplaceTideDuringItsReservedCoverage)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ResourceKey slot{10, ResourceKind::TotemSlot, 3, 0};
    task.Claims.push_back({slot, {10000, 22000}});
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckUsage(slot, {9000, 9001}, {}, task.Token.Actor, 1, 9000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(slot, {12000, 12001}, {}, task.Token.Actor, 1, 12000).Allowed);
    EXPECT_TRUE(ledger.CheckUsage(slot, {22000, 22001}, {}, task.Token.Actor, 1, 22000).Allowed);
}

TEST(GroupSupportReservationsTest, RoutineCastsMustNotOverlapAnAssignedChannelButCanRunBeforeIt)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ResourceKey channel{10, ResourceKind::Channel, 1, 0};
    task.Claims.push_back({channel, {10000, 18000}});
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckUsage(channel, {9000, 9900}, {}, task.Token.Actor, 1, 9000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(channel, {9000, 10500}, {}, task.Token.Actor, 1, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckUsage(channel, {10000, 18000}, Assigned(task), task.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, ReleasingOneActorDoesNotReleaseAnotherActorsReservation)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask(1, 10);
    auto other = MakeTask(2, 11);
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(other, 9000).Allowed);
    EXPECT_EQ(ledger.CancelActor(first.Token.Actor, SupportReason::Cancelled), 1u);
    EXPECT_EQ(ledger.CancelActor(first.Token.Actor, SupportReason::Cancelled), 0u);
    EXPECT_FALSE(ledger.CheckIntent(Assigned(first), first.Token.Actor, 1, 10000).Allowed);
    EXPECT_TRUE(ledger.CheckIntent(Assigned(other), other.Token.Actor, 1, 10000).Allowed);
    EXPECT_TRUE(ledger.CheckResource(first.Claims[0].Resource, {}, first.Token.Actor, 1, 10000).Allowed);
    EXPECT_FALSE(ledger.CheckResource(other.Claims[0].Resource, {}, other.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, ActorCancellationKeepsPreparedTargetAuraCapacityAcrossDifferentCasters)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask(1, 10);
    ResourceKey target{0, ResourceKind::TargetAura, 29166, 20};
    first.Claims.push_back({target, first.EffectWindow});
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(first.Token, 123, 10000));
    EXPECT_EQ(ledger.CancelActor(first.Token.Actor, SupportReason::Cancelled), 1u);
    EXPECT_TRUE(ledger.HasResource(target));
    auto other = MakeTask(2, 11, 10100);
    other.Claims.push_back({target, other.EffectWindow});
    EXPECT_FALSE(ledger.Reserve(other, 10100).Allowed);
    EXPECT_EQ(ledger.Find(first.Token)->Reason, SupportReason::Cancelled);
    ledger.Expire(130000);
    other = MakeTask(2, 11, 130001, 250001);
    other.Claims.push_back({target, other.EffectWindow});
    EXPECT_TRUE(ledger.Reserve(other, 130000).Allowed);
}

TEST(GroupSupportReservationsTest, ActorCancellationKeepsExecutedCapacityButRevokesFurtherActuation)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask();
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(first.Token, 123, 10000));
    EXPECT_EQ(ledger.CancelActor(first.Token.Actor, SupportReason::Cancelled), 1u);
    EXPECT_FALSE(ledger.CheckIntent(Assigned(first), first.Token.Actor, 1, 10001).Allowed);
    EXPECT_TRUE(ledger.HasResource(first.Claims.front().Resource));
    EXPECT_FALSE(ledger.Reserve(MakeTask(2, 10, 10100), 10100).Allowed);
}

TEST(GroupSupportReservationsTest, AnObservedCooldownResetReleasesOnlyTheCompletedCastsCapacity)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    ASSERT_TRUE(ledger.ReconcileCooldown(task.Token, 123, task.Claims[0].Resource, 90000, 20000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
    auto later = MakeTask(2, 10, 100000, 220000);
    EXPECT_TRUE(ledger.Reserve(later, 20000).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(later.Claims[0].Resource, {90000, 130000}, {}, task.Token.Actor, 1, 90000).Allowed);
}

TEST(GroupSupportReservationsTest, ALongerNativeCooldownInvalidatesOnlyTheConflictingFutureTask)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    auto later = MakeTask(2, 10, 140000, 260000);
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    ASSERT_TRUE(ledger.Reserve(later, 20000).Allowed);
    ASSERT_TRUE(ledger.ReconcileCooldown(task.Token, 123, task.Claims[0].Resource, 160000, 20000));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Executing);
    EXPECT_EQ(ledger.Find(later.Token)->State, TaskState::Blocked);
    EXPECT_EQ(ledger.Find(later.Token)->Outcome, TaskOutcome::Pending);
}

TEST(GroupSupportReservationsTest, AnOldCooldownReceiptCannotReleaseANewerCastOrAnotherResource)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 124, 10000));
    EXPECT_FALSE(ledger.ReconcileCooldown(task.Token, 123, task.Claims[0].Resource, 20000, 20000));
    EXPECT_FALSE(ledger.ReconcileCooldown(task.Token, 124, {10, ResourceKind::Channel, 1, 0}, 20000, 20000));
    EXPECT_FALSE(ledger.CheckUsage(task.Claims[0].Resource, {20000, 20001}, {}, task.Token.Actor, 1, 20000).Allowed);
}

TEST(GroupSupportReservationsTest, ChangedCastTimingCannotOverrunItsOwnReservedCapacity)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ResourceKey channel{10, ResourceKind::Channel, 1, 0};
    task.Claims.push_back({channel, {10000, 18000}});
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckUsage(channel, {10500, 18000}, Assigned(task), task.Token.Actor, 1, 10500).Allowed);
    EXPECT_FALSE(ledger.CheckUsage(channel, {10500, 18001}, Assigned(task), task.Token.Actor, 1, 10500).Allowed);
}

TEST(GroupSupportReservationsTest, ARealShortCooldownSpendPreservesAnAssignmentAfterRecovery)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask(1, 10, 90000, 210000);
    ASSERT_TRUE(ledger.Reserve(task, 1000).Allowed);
    ledger.InvalidateUsage(task.Claims[0].Resource, {1000, 31000}, SupportReason::NativeUnavailable);
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Reserved);
    ledger.InvalidateUsage(task.Claims[0].Resource, {1000, 91000}, SupportReason::NativeUnavailable);
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Blocked);
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
}

TEST(GroupSupportReservationsTest, AcceptedAssignedUsageDoesNotInvalidateItsOwnTaskOrOtherCasters)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask(1, 10);
    auto other = MakeTask(2, 11);
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(other, 9000).Allowed);
    ledger.InvalidateUsage(first.Claims[0].Resource, {10000, 130000}, SupportReason::NativeUnavailable, first.Token.Id);
    EXPECT_EQ(ledger.Find(first.Token)->State, TaskState::Reserved);
    EXPECT_EQ(ledger.Find(other.Token)->State, TaskState::Reserved);
    ledger.InvalidateUsage(first.Claims[0].Resource, {10000, 130000}, SupportReason::NativeUnavailable);
    EXPECT_EQ(ledger.Find(first.Token)->State, TaskState::Blocked);
    EXPECT_EQ(ledger.Find(other.Token)->State, TaskState::Reserved);
}

TEST(GroupSupportReservationsTest, OneManaTidePulseDoesNotProveTheOtherThreePulses)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.MinimumPulses = 4;
    task.RequiredEvidence = EVIDENCE_RECIPIENTS;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {30, 1, 1}, 11000));
    // Duplicate hooks for one pulse do not create extra capacity.
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {30, 1, 1}, 11001));
    EXPECT_FALSE(ledger.Finish(task.Token, 11001));
    for (std::uint32_t tick = 2; tick <= 4; ++tick)
        ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {30, 1, tick}, 11000 + tick * 1000));
    EXPECT_TRUE(ledger.Finish(task.Token, 15000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, AChannelStartAndOneRecipientPulseDoNotProveItsCompletion)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.RequiredEvidence = EVIDENCE_CAST_EXECUTED | EVIDENCE_CHANNEL | EVIDENCE_CHANNEL_FINISHED |
                            EVIDENCE_RECIPIENTS | EVIDENCE_NATIVE_EFFECT;
    task.RecipientEvidence = EVIDENCE_RECIPIENTS | EVIDENCE_NATIVE_EFFECT;
    task.MinimumPulses = 1;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_CAST_EXECUTED | EVIDENCE_CHANNEL, 0, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_NATIVE_EFFECT, 20, 11000));
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {10, 1, 1}, 11000));
    EXPECT_FALSE(ledger.Finish(task.Token, 11000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_CHANNEL_FINISHED, 0, 15000));
    EXPECT_TRUE(ledger.Finish(task.Token, 15000));
}

TEST(GroupSupportReservationsTest, AResurrectionOfferAloneDoesNotProveAPlayerIsAlive)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.RequiredEvidence = task.RecipientEvidence = EVIDENCE_REZ_OFFER | EVIDENCE_ALIVE;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_REZ_OFFER, 20, 11000));
    EXPECT_FALSE(ledger.Finish(task.Token, 11000));
    // A different player becoming alive cannot fulfill this corpse's task.
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_ALIVE, 21, 12000));
    EXPECT_FALSE(ledger.Finish(task.Token, 12000));
    ASSERT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Partial);
}

TEST(GroupSupportReservationsTest, ASpellStartedInItsSlotMayFinishItsNativeCastBarAfterTheSlot)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 123, 10500));
    ledger.Expire(12000);
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Armed);
    EXPECT_EQ(ledger.Due(task.Token.Actor, 1, 12000), nullptr);
    EXPECT_TRUE(ledger.CheckPreparation(task.Token, 123, task.Token.Actor, 1, 12000).Allowed);
    EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10500).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 12000));
    EXPECT_FALSE(ledger.RecordCast(task.Token, 123, 12000));
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 123, task.Token.Actor, 1, 12000).Allowed);
}

TEST(GroupSupportReservationsTest, APreparedCastDoesNotSurviveChangedControlOrAnEffectDeadline)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 123, 10500));
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 123, task.Token.Actor, 2, 12000).Allowed);
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 123, {10, 3, 10}, 1, 12000).Allowed);
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 123, task.Token.Actor, 1, 16000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 16000));
    EXPECT_FALSE(ledger.Observe(task.Token, 123, EVIDENCE_AURA, 20, 16000));
    ASSERT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_EQ(ledger.FindObservation(task.Token)->Outcome, TaskOutcome::Unknown);
}

TEST(GroupSupportReservationsTest, CancellingAnOldPreparationDoesNotReleaseANewerCast)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 123, 10000));
    ASSERT_TRUE(ledger.CancelPreparation(task.Token, 123));
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 124, 10100));
    EXPECT_FALSE(ledger.CancelPreparation(task.Token, 123));
    EXPECT_TRUE(ledger.CheckPreparation(task.Token, 124, task.Token.Actor, 1, 12000).Allowed);
    EXPECT_FALSE(ledger.RecordCast(task.Token, 123, 12000));
    EXPECT_TRUE(ledger.RecordCast(task.Token, 124, 12000));
}

TEST(GroupSupportReservationsTest, AShortOrInterruptedGuardianAuraCannotCoverTheWholeWindow)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.CoverageWindow = {10000, 15000};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 1, 20, {10000, 12000}, 12000));
    EXPECT_FALSE(ledger.Finish(task.Token, 12000));
    // An aura that was absent for a second leaves a real gap.
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 1, 20, {13000, 15000}, 15000));
    EXPECT_FALSE(ledger.Finish(task.Token, 15000));
    ASSERT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Partial);
}

TEST(GroupSupportReservationsTest, FutureAuraDurationIsNotObservedCoverage)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.CoverageWindow = {10000, 15000};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    EXPECT_FALSE(ledger.ObserveCoverage(task.Token, 1, 20, {10000, 15000}, 10000));
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 1, 20, {10000, 12000}, 12000));
    ASSERT_TRUE(ledger.ObserveCoverage(task.Token, 1, 20, {12000, 15000}, 15000));
    ASSERT_TRUE(ledger.Finish(task.Token, 15000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, EachAssignedRecipientNeedsTheirOwnPulseAndAuraEvidence)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Recipients = {20, 21};
    task.RequiredEvidence = EVIDENCE_AURA | EVIDENCE_RECIPIENTS;
    task.RecipientEvidence = EVIDENCE_AURA | EVIDENCE_RECIPIENTS;
    task.MinimumPulses = 1;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_AURA, 20, 11000));
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 21, {30, 1, 1}, 11000));
    EXPECT_FALSE(ledger.Finish(task.Token, 11000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_AURA, 21, 11000));
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {30, 1, 1}, 11000));
    EXPECT_TRUE(ledger.Finish(task.Token, 11000));
}

TEST(GroupSupportReservationsTest, CastMetadataIsNotRecipientEvidence)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.RequiredEvidence = EVIDENCE_CAST_EXECUTED | EVIDENCE_AURA;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_CAST_EXECUTED, 20, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_AURA, 21, 10000));
    EXPECT_FALSE(ledger.Finish(task.Token, 11000));
}

TEST(GroupSupportReservationsTest, AChannelCasterIsNotNecessarilyAManaRecipient)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.TargetGuid = 10;
    task.TargetNeedsEffect = false;
    task.Recipients = {20};
    task.RequiredEvidence = EVIDENCE_CHANNEL | EVIDENCE_RECIPIENTS;
    task.RecipientEvidence = EVIDENCE_RECIPIENTS;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 1, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 1, EVIDENCE_CHANNEL, 0, 10000));
    ASSERT_TRUE(ledger.ObservePulse(task.Token, 1, 20, {10, 1, 1}, 11000));
    EXPECT_TRUE(ledger.Finish(task.Token, 11000));
}

TEST(GroupSupportReservationsTest, TwoPaladinsCannotCoverEveryRapidInfest)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    ASSERT_TRUE(ledger.Reserve(MakeTask(1, 10, 10000, 130000), 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(MakeTask(2, 11, 32500, 152500), 9000).Allowed);
    EXPECT_FALSE(ledger.Reserve(MakeTask(3, 10, 55000, 175000), 9000).Allowed);
    EXPECT_FALSE(ledger.Reserve(MakeTask(4, 11, 77500, 197500), 9000).Allowed);
}

TEST(GroupSupportReservationsTest, AssignedEarlierSlotCanRunWithANonOverlappingFutureSlot)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask(1, 10, 10000, 70000);
    auto next = MakeTask(2, 10, 70000, 130000);
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(next, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckResource(first.Claims[0].Resource, Assigned(first), first.Token.Actor, 1, 10000).Allowed);
    EXPECT_FALSE(ledger.CheckResource(first.Claims[0].Resource, {}, first.Token.Actor, 1, 9000).Allowed);
}

TEST(GroupSupportReservationsTest, OldPullAndRosterTokensCannotExecute)
{
    for (bool changeRoster : {false, true})
    {
        SupportReservations ledger;
        auto context = TestContext();
        ledger.SetContext(context);
        auto task = MakeTask();
        ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
        if (changeRoster)
            ++context.RosterRevision;
        else
            ++context.PullEpoch;
        ledger.SetContext(context);
        EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10000).Allowed);
        EXPECT_FALSE(ledger.RecordCast(task.Token, 1, 10000));
        ASSERT_TRUE(ledger.FindObservation(task.Token));
        EXPECT_EQ(ledger.FindObservation(task.Token)->Outcome, TaskOutcome::Failed);
        EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
    }
}

TEST(GroupSupportReservationsTest, ANewControllerOrSessionRejectsAnOldTask)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_EQ(ledger.CheckIntent(Assigned(task), task.Token.Actor, 2, 10000).Reason, SupportReason::StaleControl);
    auto relogged = task.Token.Actor;
    ++relogged.SessionEpoch;
    EXPECT_EQ(ledger.CheckIntent(Assigned(task), relogged, 1, 10000).Reason, SupportReason::InvalidIdentity);
}

TEST(GroupSupportReservationsTest, ATargetDoesNotSilentlyFollowTheTankSwap)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckTarget(Assigned(task), 20).Allowed);
    EXPECT_EQ(ledger.CheckTarget(Assigned(task), 21).Reason, SupportReason::WrongTarget);
}

TEST(GroupSupportReservationsTest, ATaskCannotSpendAnUnclaimedResource)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ResourceKey const other{10, ResourceKind::SpellCooldown, 48788, 0};
    EXPECT_FALSE(ledger.CheckResource(other, Assigned(task), task.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, NoHalfReservationRemainsAfterAMultipleResourceConflict)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask();
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    auto next = MakeTask(2);
    ResourceKey const channel{10, ResourceKind::Channel, 1, 0};
    next.Claims.insert(next.Claims.begin(), {channel, {10000, 16000}});
    EXPECT_FALSE(ledger.Reserve(next, 9000).Allowed);
    EXPECT_TRUE(ledger.CheckResource(channel, {}, first.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, ATaskCannotReserveAnotherCastersCooldown)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Claims[0].Resource.ActorGuid = 11;
    EXPECT_FALSE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_EQ(ledger.Size(), 0u);
}

TEST(GroupSupportReservationsTest, AManualOverrideNeedsAnIdentityAndIsNotEffectSuccess)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ExecutionIntent manual;
    manual.Origin = ExecutionOrigin::AuthorizedManual;
    manual.Actor = task.Token.Actor;
    manual.ActorControlEpoch = 1;
    EXPECT_FALSE(ledger.CheckResource(task.Claims[0].Resource, manual, task.Token.Actor, 1, 10000).Allowed);
    manual.IssuerGuid = 50;
    manual.IssuerSessionEpoch = 70;
    EXPECT_TRUE(ledger.CheckResource(task.Claims[0].Resource, manual, task.Token.Actor, 1, 10000).Allowed);
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
}

TEST(GroupSupportReservationsTest, EmergencyOverrideRequiresAnExplicitSurvivalReason)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    auto intent = Assigned(task);
    intent.Origin = ExecutionOrigin::Emergency;
    EXPECT_FALSE(ledger.CheckResource(task.Claims[0].Resource, intent, task.Token.Actor, 1, 10000).Allowed);
    intent.Reason = SupportReason::ImmediateSelfSurvival;
    EXPECT_TRUE(ledger.CheckResource(task.Claims[0].Resource, intent, task.Token.Actor, 1, 10000).Allowed);
}

TEST(GroupSupportReservationsTest, AStartedCastBlocksDuplicateExecutionButIsNotAnEffect)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    EXPECT_EQ(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 9999).Reason, SupportReason::NotDue);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 100, 10000));
    EXPECT_EQ(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10001).Reason, SupportReason::AlreadyConsumed);
    EXPECT_FALSE(ledger.Finish(task.Token, 10001));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Pending);
    EXPECT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Unknown);
}

TEST(GroupSupportReservationsTest, WrongCastIncarnationCannotAcknowledgeTheTask)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 100, 10000));
    EXPECT_FALSE(ledger.Observe(task.Token, 99, EVIDENCE_AURA, 20, 10001));
    ASSERT_TRUE(ledger.Observe(task.Token, 100, EVIDENCE_AURA, 20, 10001));
    EXPECT_TRUE(ledger.Finish(task.Token, 10001));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, CastOnlyEvidenceCannotProduceEffectSuccess)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.RequiredEvidence = EVIDENCE_CAST_EXECUTED;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 100, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 100, EVIDENCE_CAST_EXECUTED, 20, 10001));
    EXPECT_FALSE(ledger.Finish(task.Token, 10001));
    EXPECT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_NE(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, IncompleteRecipientsRemainPartial)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    task.Recipients = {20, 21, 22};
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 100, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 100, EVIDENCE_AURA, 20, 10001));
    EXPECT_FALSE(ledger.Finish(task.Token, 10001));
    EXPECT_TRUE(ledger.Finish(task.Token, 16000));
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Partial);
}

TEST(GroupSupportReservationsTest, CleanupIsBoundToTheOriginalCastAndContext)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    auto cleanup = Assigned(task);
    cleanup.Origin = ExecutionOrigin::OwnedCleanup;
    EXPECT_FALSE(ledger.CheckIntent(cleanup, task.Token.Actor, 1, 10000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 100, 10000));
    EXPECT_TRUE(ledger.CheckIntent(cleanup, task.Token.Actor, 1, 16000).Allowed);
    auto next = TestContext();
    ++next.PlanRevision;
    ledger.SetContext(next);
    EXPECT_FALSE(ledger.CheckIntent(cleanup, task.Token.Actor, 1, 16000).Allowed);
}

TEST(GroupSupportReservationsTest, ExpiryReleasesCapacityWithoutReusingOldTokens)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ledger.Expire(130000);
    EXPECT_EQ(ledger.Size(), 0u);
    EXPECT_FALSE(ledger.RecordCast(task.Token, 100, 10000));
    EXPECT_TRUE(ledger.CheckResource(task.Claims[0].Resource, {}, task.Token.Actor, 1, 130000).Allowed);
}

TEST(GroupSupportReservationsTest, RosterReplacementRetainsNativeSpendWithoutRevivingTheAssignment)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    auto next = TestContext();
    ++next.RosterRevision;
    ++next.PlanRevision;
    ++next.WorldRosterRevision;
    ledger.SetContext(next);
    EXPECT_FALSE(ledger.Find(task.Token));
    ASSERT_TRUE(ledger.FindObservation(task.Token));
    EXPECT_TRUE(ledger.FindObservation(task.Token)->AssignmentRevoked);
    EXPECT_FALSE(ledger.Due(task.Token.Actor, 1, 10001));
    EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10001).Allowed);
    EXPECT_FALSE(ledger.RecordPreparation(task.Token, 124, 10001));
    auto duplicate = MakeTask(2, 10, 10100);
    duplicate.Token.Context = next;
    EXPECT_FALSE(ledger.Reserve(duplicate, 10001).Allowed);
    EXPECT_TRUE(ledger.Observe(task.Token, 123, EVIDENCE_AURA, 20, 10001));
    EXPECT_TRUE(ledger.Finish(task.Token, 10001));
    EXPECT_EQ(ledger.FindObservation(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, DetachedPreparationCanOnlyRecordItsExactActualNativeSpend)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(task.Token, 123, 10000));
    ledger.SetContext({});
    EXPECT_FALSE(ledger.CheckPreparation(task.Token, 123, task.Token.Actor, 1, 10001).Allowed);
    EXPECT_FALSE(ledger.RecordCast(task.Token, 124, 10001));
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10001));
    EXPECT_FALSE(ledger.RecordCast(task.Token, 123, 10002));
    EXPECT_TRUE(ledger.ReconcileCooldown(task.Token, 123, task.Claims.front().Resource, 200000, 10002));
    EXPECT_EQ(ledger.FindObservation(task.Token)->CastIncarnation, 123u);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, ExactDetachedCancellationReleasesOnlyUnspentCapacity)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto first = MakeTask();
    auto other = MakeTask(2, 11);
    ASSERT_TRUE(ledger.Reserve(first, 9000).Allowed);
    ASSERT_TRUE(ledger.Reserve(other, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordPreparation(first.Token, 123, 10000));
    ASSERT_TRUE(ledger.RecordCast(other.Token, 124, 10000));
    auto next = TestContext();
    ++next.ControlEpoch;
    ledger.SetContext(next);
    EXPECT_FALSE(ledger.CancelPreparation(first.Token, 124));
    EXPECT_TRUE(ledger.HasResource(first.Claims.front().Resource));
    ASSERT_TRUE(ledger.CancelPreparation(first.Token, 123));
    EXPECT_FALSE(ledger.HasResource(first.Claims.front().Resource));
    EXPECT_TRUE(ledger.HasResource(other.Claims.front().Resource));
    EXPECT_EQ(ledger.FindObservation(first.Token)->Outcome, TaskOutcome::Failed);
    EXPECT_FALSE(ledger.RecordCast(first.Token, 123, 10001));
    auto replacement = MakeTask(3, 10, 10100);
    replacement.Token.Context = next;
    ASSERT_TRUE(ledger.Reserve(replacement, 10001).Allowed);
    EXPECT_FALSE(ledger.CancelPreparation(first.Token, 123));
    EXPECT_TRUE(ledger.HasResource(replacement.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, CancelledAuthorityDoesNotEraseAnAlreadyExecutedNativeEffect)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    EXPECT_EQ(ledger.CancelActor(task.Token.Actor, SupportReason::StaleControl), 1u);
    EXPECT_EQ(ledger.CancelActor(task.Token.Actor, SupportReason::StaleControl), 0u);
    EXPECT_FALSE(ledger.CheckIntent(Assigned(task), task.Token.Actor, 1, 10001).Allowed);
    ASSERT_TRUE(ledger.Observe(task.Token, 123, EVIDENCE_AURA, 20, 10001));
    ASSERT_TRUE(ledger.Finish(task.Token, 10001));
    EXPECT_EQ(ledger.FindObservation(task.Token)->Outcome, TaskOutcome::Success);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, NativeSourceEndRequiresTheExactTaskGenerationAndPreviouslyObservedSummon)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    EXPECT_FALSE(ledger.ObserveNativeSourceEnd(task.Token, 123, 900, 11000));
    EXPECT_FALSE(ledger.ObserveNativeSource(task.Token, 124, 900));
    ASSERT_TRUE(ledger.ObserveNativeSource(task.Token, 123, 900));
    EXPECT_FALSE(ledger.ObserveNativeSource(task.Token, 123, 901));
    auto next = TestContext();
    ++next.PullEpoch;
    ledger.SetContext(next);
    EXPECT_FALSE(ledger.ObserveNativeSourceEnd(task.Token, 124, 900, 11000));
    EXPECT_FALSE(ledger.ObserveNativeSourceEnd(task.Token, 123, 901, 11000));
    EXPECT_FALSE(ledger.ObserveNativeSourceEnd(task.Token, 123, 900, 9999));
    ASSERT_TRUE(ledger.ObserveNativeSourceEnd(task.Token, 123, 900, 11000));
    EXPECT_FALSE(ledger.ObserveNativeSourceEnd(task.Token, 123, 900, 11001));
    EXPECT_EQ(ledger.FindObservation(task.Token)->NativeSourceEndedAt, 11000u);
    EXPECT_EQ(ledger.FindObservation(task.Token)->Outcome, TaskOutcome::Pending);
    EXPECT_TRUE(ledger.HasResource(task.Claims.front().Resource));
}

TEST(GroupSupportReservationsTest, OldNativeReceiptCannotAcknowledgeAReplacementTaskOrIdentity)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 123, 10000));
    ASSERT_TRUE(ledger.ObserveNativeSource(task.Token, 123, 900));
    auto replaced = task.Token;
    for (auto* epoch : {&replaced.Actor.SessionEpoch, &replaced.Actor.AiEpoch, &replaced.ActorControlEpoch,
                        &replaced.ActorSpatialEpoch, &replaced.Context.MapIncarnation, &replaced.Revision})
    {
        ++*epoch;
        EXPECT_FALSE(ledger.FindObservation(replaced));
        EXPECT_FALSE(ledger.ObserveNativeSourceEnd(replaced, 123, 900, 11000));
        --*epoch;
    }
    EXPECT_EQ(ledger.FindObservation(task.Token)->NativeSourceEndedAt, 0u);
}

TEST(GroupSupportReservationsTest, ContextRevocationReleasesUnsentWorkAndKeepsItsNegativeReceipt)
{
    SupportReservations ledger;
    ledger.SetContext(TestContext());
    auto task = MakeTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ledger.SetContext({});
    EXPECT_FALSE(ledger.Find(task.Token));
    auto const* receipt = ledger.FindObservation(task.Token);
    ASSERT_TRUE(receipt);
    EXPECT_EQ(receipt->State, TaskState::Cancelled);
    EXPECT_EQ(receipt->Outcome, TaskOutcome::Failed);
    EXPECT_FALSE(receipt->PreparedIncarnation);
    EXPECT_FALSE(receipt->CastIncarnation);
    EXPECT_FALSE(ledger.HasResource(task.Claims.front().Resource));
    EXPECT_FALSE(ledger.RecordCast(task.Token, 123, 10000));
    ledger.Expire(16000);
    EXPECT_FALSE(ledger.FindObservation(task.Token));
}

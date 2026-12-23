/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "EncounterCastSignals.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
EncounterSignalContext SignalContext() { return {631, 42, 1}; }
NativeEnemyCastKey NativeKey() { return {1, 900, 70541, 1, 123}; }

EncounterCastSignal ObservedSignal(Milliseconds start = 1000)
{
    EncounterCastSignal value;
    value.Context = SignalContext();
    value.SourceEntry = 36597;
    value.CanonicalSpell = value.NativeSpell = 70541;
    value.PhaseMask = 1;
    value.PreparedAt = start;
    value.ImpactAt = start + 2000;
    value.ExpiresAt = start + 5000;
    return value;
}
}  // namespace

TEST(EncounterCastSignalsTest, ActualExecutionTimeIsSharedWithOldSnapshotsAndCannotBeOverwrittenByALateCallback)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto observed = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(observed);
    ASSERT_TRUE(observed->Trigger.SourceExecutedAt);
    EXPECT_TRUE(observed->Trigger.CanStart());
    EXPECT_EQ(observed->Trigger.SourceExecutedAt->load(), 0u);
    EXPECT_FALSE(store.Executed(NativeKey(), 0));
    EXPECT_FALSE(store.Executed(NativeKey(), 999));
    ASSERT_TRUE(store.Executed(NativeKey(), 3200));
    EXPECT_EQ(observed->Trigger.SourceExecutedAt->load(), 3200u);
    EXPECT_TRUE(observed->Trigger.IsCurrent());
    EXPECT_FALSE(observed->Trigger.CanStart());
    EXPECT_FALSE(store.Executed(NativeKey(), 3300));
    EXPECT_EQ(observed->Trigger.SourceExecutedAt->load(), 3200u);
}

TEST(EncounterCastSignalsTest, ReentrantReplacementDoesNotInheritAnOldCastsExecutionTime)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto old = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(old);
    auto replacement = NativeKey();
    ++replacement.Cookie;
    auto current = store.Prepare(replacement, ObservedSignal(1100));
    ASSERT_TRUE(current);
    EXPECT_FALSE(store.Executed(NativeKey(), 3100));
    EXPECT_FALSE(old->Trigger.IsCurrent());
    EXPECT_EQ(current->Trigger.SourceExecutedAt->load(), 0u);
    EXPECT_TRUE(current->Trigger.CanStart());
    ASSERT_TRUE(store.Executed(replacement, 3200));
    EXPECT_EQ(current->Trigger.SourceExecutedAt->load(), 3200u);
    EXPECT_FALSE(current->Trigger.CanStart());
}

TEST(EncounterCastSignalsTest, IncompleteForeignAndUnboundedObservationsNeverCreateASignal)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto key = NativeKey();
    key.Cookie = 0;
    EXPECT_FALSE(store.Prepare(key, ObservedSignal()));
    key = NativeKey();
    ++key.MapIncarnation;
    EXPECT_FALSE(store.Prepare(key, ObservedSignal()));
    auto observed = ObservedSignal();
    ++observed.Context.InstanceId;
    EXPECT_FALSE(store.Prepare(NativeKey(), observed));
    observed = ObservedSignal();
    observed.ImpactAt = observed.PreparedAt;
    EXPECT_FALSE(store.Prepare(NativeKey(), observed));
    observed = ObservedSignal();
    observed.ExpiresAt = observed.PreparedAt + EncounterCastSignals::MaximumLifetime + 1;
    EXPECT_FALSE(store.Prepare(NativeKey(), observed));
    EXPECT_TRUE(store.Snapshot(1000).empty());
    auto valid = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->Trigger.Occurrence, 1u);
}

TEST(EncounterCastSignalsTest, DuplicatePreparationOfTheSameLiveNativeCastKeepsOneOccurrence)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto first = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(first);
    auto repeated = store.Prepare(NativeKey(), ObservedSignal(1001));
    ASSERT_TRUE(repeated);
    EXPECT_EQ(repeated->Trigger.Occurrence, first->Trigger.Occurrence);
    EXPECT_EQ(repeated->Trigger.Authority, first->Trigger.Authority);
    EXPECT_EQ(store.Snapshot(1001).size(), 1u);
}

TEST(EncounterCastSignalsTest, LateOldCastCallbacksCannotFinishOrCancelAReentrantReplacement)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto first = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(first);
    auto replacement = NativeKey();
    ++replacement.Cookie;
    auto next = store.Prepare(replacement, ObservedSignal(1100));
    ASSERT_TRUE(next);
    EXPECT_FALSE(first->Trigger.IsCurrent());
    EXPECT_NE(next->Trigger.Occurrence, first->Trigger.Occurrence);
    EXPECT_FALSE(store.Executed(NativeKey(), 1200));
    EXPECT_FALSE(store.Cancelled(NativeKey()));
    EXPECT_TRUE(next->Trigger.IsCurrent());
    EXPECT_EQ(store.Snapshot(1100).size(), 1u);
    EXPECT_TRUE(store.Cancelled(replacement));
    EXPECT_FALSE(next->Trigger.IsCurrent());
}

TEST(EncounterCastSignalsTest, ExecutedCastKeepsItsEffectWindowWhileAnotherNativeCastUsesTheLane)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto first = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(first);
    ASSERT_TRUE(store.Executed(NativeKey(), 3000));
    auto nextKey = NativeKey();
    ++nextKey.Cookie;
    auto next = store.Prepare(nextKey, ObservedSignal(3200));
    ASSERT_TRUE(next);
    auto active = store.Snapshot(3200);
    ASSERT_EQ(active.size(), 2u);
    EXPECT_TRUE(active.front().Executed);
    EXPECT_FALSE(active.back().Executed);
    EXPECT_FALSE(store.Cancelled(NativeKey()));
    store.Expire(6000);
    EXPECT_FALSE(first->Trigger.IsCurrent());
    EXPECT_TRUE(next->Trigger.IsCurrent());
    EXPECT_TRUE(store.Cancelled(nextKey));
}

TEST(EncounterCastSignalsTest, SourceDeathRevokesOnlyThatSourcesSignals)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto first = store.Prepare(NativeKey(), ObservedSignal());
    auto otherKey = NativeKey();
    ++otherKey.SourceGuid;
    auto other = store.Prepare(otherKey, ObservedSignal());
    ASSERT_TRUE(first);
    ASSERT_TRUE(other);
    store.RevokeSource(NativeKey().SourceGuid);
    EXPECT_FALSE(first->Trigger.IsCurrent());
    EXPECT_TRUE(other->Trigger.IsCurrent());
    EXPECT_EQ(store.Snapshot(1000).size(), 1u);
}

TEST(EncounterCastSignalsTest, MapIncarnationChangeRevokesOldWitnessesAndRejectsLateNativeCallbacks)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    auto old = store.Prepare(NativeKey(), ObservedSignal());
    ASSERT_TRUE(old);
    auto context = SignalContext();
    ++context.Incarnation;
    store.SetContext(context);
    auto key = NativeKey();
    key.MapIncarnation = context.Incarnation;
    auto observed = ObservedSignal();
    observed.Context = context;
    auto current = store.Prepare(key, observed);
    ASSERT_TRUE(current);
    EXPECT_FALSE(old->Trigger.IsCurrent());
    EXPECT_NE(old->Trigger.Occurrence, current->Trigger.Occurrence);
    EXPECT_FALSE(store.Cancelled(NativeKey()));
    EXPECT_FALSE(store.Executed(NativeKey(), 1200));
    EXPECT_TRUE(current->Trigger.IsCurrent());
}

TEST(EncounterCastSignalsTest, ExpiryAndOwnerDestructionRevokeOutstandingSourceWitnesses)
{
    SupportTrigger retained;
    {
        EncounterCastSignals store;
        store.SetContext(SignalContext());
        auto value = store.Prepare(NativeKey(), ObservedSignal());
        ASSERT_TRUE(value);
        EXPECT_TRUE(store.Snapshot(999).empty());
        store.Expire(6000);
        EXPECT_FALSE(value->Trigger.IsCurrent());
        auto next = store.Prepare(NativeKey(), ObservedSignal(7000));
        ASSERT_TRUE(next);
        retained = next->Trigger;
        EXPECT_TRUE(retained.IsCurrent());
    }
    EXPECT_FALSE(retained.IsCurrent());
}

TEST(EncounterCastSignalsTest, CapacityLimitRejectsOverflowWithoutEvictingAnExistingLiveCast)
{
    EncounterCastSignals store;
    store.SetContext(SignalContext());
    SupportTrigger first;
    for (std::size_t index = 0; index < EncounterCastSignals::MaximumSignals; ++index)
    {
        auto key = NativeKey();
        key.SourceGuid += index;
        auto value = store.Prepare(key, ObservedSignal());
        ASSERT_TRUE(value);
        if (!index)
            first = value->Trigger;
    }
    auto extra = NativeKey();
    extra.SourceGuid += EncounterCastSignals::MaximumSignals;
    EXPECT_FALSE(store.Prepare(extra, ObservedSignal()));
    EXPECT_TRUE(first.IsCurrent());
    EXPECT_EQ(store.Snapshot(1000).size(), EncounterCastSignals::MaximumSignals);
}

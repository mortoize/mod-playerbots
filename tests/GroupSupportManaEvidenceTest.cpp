/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "SupportReservations.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey ManaContext() { return {100, 631, 42, 1, 1, 1, 1, 1}; }

SupportTask ManaTask()
{
    SupportTask task;
    task.Token = {ManaContext(), {10, 2, 10}, 1, 1, 1};
    task.Family = AbilityFamily::ManaTide;
    task.TargetGuid = 20;
    task.TargetSessionEpoch = 7;
    task.CastWindow = {10000, 11000};
    task.EffectWindow = {10000, 16000};
    task.Claims = {{{10, ResourceKind::SpellCooldown, 16190, 0}, {10000, 130000}}};
    task.RequiredEvidence = EVIDENCE_NATIVE_EFFECT;
    task.RecipientEvidence = EVIDENCE_NATIVE_EFFECT;
    return task;
}

ManaSample BeforeMana() { return {20, 7, 1, 10000, 10, 100}; }
ManaSample AfterMana() { return {20, 7, 2, 10050, 70, 100}; }
}  // namespace

TEST(GroupSupportReservationsTest, ObservedManaGainDoesNotInventAttributionOrAbilitySuccess)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), AfterMana()));
    auto const* stored = ledger.Find(task.Token);
    ASSERT_EQ(stored->ManaObservations.size(), 1u);
    EXPECT_EQ(stored->ManaObservations[0].ObservedResourceChange(), 60);
    EXPECT_FALSE(stored->ManaObservations[0].AttributedGain.has_value());
    EXPECT_EQ(stored->ObservedEvidence, 0u);
    EXPECT_TRUE(stored->Effects.empty());
    EXPECT_TRUE(stored->ObservedRecipients.empty());
    EXPECT_FALSE(ledger.Finish(task.Token, 10050));
    EXPECT_EQ(stored->Outcome, TaskOutcome::Pending);
}

TEST(GroupSupportReservationsTest, ManaSamplingRejectsInvalidPowerAndDifferentSessions)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    auto sample = AfterMana();
    sample.Current = 101;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    sample = AfterMana();
    sample.Maximum = 0;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    sample = AfterMana();
    sample.SessionEpoch = 8;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    auto before = BeforeMana();
    before.SessionEpoch = 8;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, before, sample));
    EXPECT_TRUE(ledger.Find(task.Token)->ManaObservations.empty());
}

TEST(GroupSupportReservationsTest, ManaSamplingRejectsOldCastAndOutOfWindowSamples)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 4, BeforeMana(), AfterMana()));
    auto sample = AfterMana();
    sample.SampledAt = 16000;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    sample = AfterMana();
    sample.Sequence = 1;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    sample = AfterMana();
    sample.SampledAt = 9999;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    EXPECT_TRUE(ledger.Find(task.Token)->ManaObservations.empty());
}

TEST(GroupSupportReservationsTest, ManaSamplesKeepTheOriginalBaselineAndMonotonicSequence)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), AfterMana()));
    auto sample = AfterMana();
    sample.Current = 90;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    sample.Sequence = 3;
    sample.SampledAt = 11000;
    auto changed = BeforeMana();
    changed.Current = 20;
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, changed, sample));
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    EXPECT_EQ(ledger.Find(task.Token)->ManaObservations[0].ObservedResourceChange(), 80);
}

TEST(GroupSupportReservationsTest, ManaSamplingReportsSpendsAndMaximumChangesWithoutInventingGain)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    auto sample = AfterMana();
    sample.Current = 0;
    sample.Maximum = 200;
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), sample));
    auto const& observation = ledger.Find(task.Token)->ManaObservations[0];
    EXPECT_EQ(observation.ObservedResourceChange(), -10);
    EXPECT_EQ(observation.Latest.Maximum, 200u);
    EXPECT_FALSE(observation.AttributedGain.has_value());
}

TEST(GroupSupportReservationsTest, AppliedAuraCanKeepManaObservationsWithoutRevivingItsTask)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    task.RequiredEvidence = task.RecipientEvidence = EVIDENCE_AURA;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 3, EVIDENCE_AURA, 20, 10001));
    ASSERT_TRUE(ledger.Finish(task.Token, 10001));
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), AfterMana()));
    EXPECT_EQ(ledger.Find(task.Token)->State, TaskState::Completed);
    EXPECT_EQ(ledger.Find(task.Token)->Outcome, TaskOutcome::Success);
}

TEST(GroupSupportReservationsTest, DetachedNativeManaReceiptCannotRestoreAssignmentAuthorityOrInventAttribution)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    auto context = ManaContext();
    ++context.ControlEpoch;
    ledger.SetContext(context);
    EXPECT_FALSE(ledger.Find(task.Token));
    ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, BeforeMana(), AfterMana()));
    auto const* receipt = ledger.FindObservation(task.Token);
    ASSERT_TRUE(receipt);
    EXPECT_TRUE(receipt->AssignmentRevoked);
    ASSERT_EQ(receipt->ManaObservations.size(), 1u);
    EXPECT_EQ(receipt->ManaObservations.front().ObservedResourceChange(), 60);
    EXPECT_FALSE(receipt->ManaObservations.front().AttributedGain);
    EXPECT_EQ(receipt->Outcome, TaskOutcome::Pending);
}

TEST(GroupSupportReservationsTest, ManaObservationCapacityDoesNotGrantRecipientEvidence)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    for (std::uint64_t guid = 100; guid < 125; ++guid)
    {
        auto before = BeforeMana();
        auto latest = AfterMana();
        before.Guid = latest.Guid = guid;
        ASSERT_TRUE(ledger.ObserveMana(task.Token, 3, before, latest));
    }
    EXPECT_FALSE(ledger.ObserveMana(task.Token, 3, BeforeMana(), AfterMana()));
    EXPECT_EQ(ledger.Find(task.Token)->ManaObservations.size(), 25u);
    EXPECT_TRUE(ledger.Find(task.Token)->ObservedRecipients.empty());
    EXPECT_EQ(ledger.Find(task.Token)->ObservedEvidence, 0u);
}

TEST(GroupSupportReservationsTest, RejectedRecipientCannotSetGlobalEffectEvidence)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    task.TargetNeedsEffect = false;
    task.RecipientEvidence = 0;
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    for (std::uint64_t guid = 100; guid < 125; ++guid)
        ASSERT_TRUE(ledger.Observe(task.Token, 3, EVIDENCE_RECIPIENTS, guid, 10001));
    EXPECT_FALSE(ledger.Observe(task.Token, 3, EVIDENCE_NATIVE_EFFECT, 125, 10001));
    EXPECT_FALSE(ledger.Find(task.Token)->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_FALSE(ledger.Finish(task.Token, 10001));
}

TEST(GroupSupportReservationsTest, EligibleCoverageIsDifferentFromAnAttributedNativeEffect)
{
    SupportReservations ledger;
    ledger.SetContext(ManaContext());
    auto task = ManaTask();
    ASSERT_TRUE(ledger.Reserve(task, 9000).Allowed);
    ASSERT_TRUE(ledger.RecordCast(task.Token, 3, 10000));
    ASSERT_TRUE(ledger.Observe(task.Token, 3, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS, 20, 10001));
    EXPECT_FALSE(ledger.Find(task.Token)->ObservedEvidence & EVIDENCE_NATIVE_EFFECT);
    EXPECT_FALSE(ledger.Finish(task.Token, 10001));
}

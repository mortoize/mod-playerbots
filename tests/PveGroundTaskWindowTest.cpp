/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include <limits>

#include "PveGroundTaskWindow.h"
#include "PveRaidEntrance.h"
#include "PveRaidMotion.h"

using namespace PlayerbotPve;

TEST(PveGroundTaskWindowTest, RepeatedCohortsDoNotExhaustAnActorLifetimeRegistry)
{
    PveGroundTaskWindow window;
    EXPECT_FALSE(window.Consume(0));
    for (std::uint64_t id = 1; id <= 40000; ++id)
    {
        ASSERT_TRUE(window.Consume(id)) << id;
        ASSERT_FALSE(window.Consume(id)) << id;
    }
    // Reusing an evicted slot must not make any old task valid, even with a refreshed deadline.
    EXPECT_FALSE(window.CanUse(1));
    EXPECT_FALSE(window.CanUse(39999));
}

TEST(PveGroundTaskWindowTest, IndependentlyScheduledActorsCanStartOutOfIssueOrder)
{
    PveGroundTaskWindow window;
    ASSERT_TRUE(window.Consume(10));
    EXPECT_TRUE(window.Consume(8));
    EXPECT_TRUE(window.Consume(9));
    EXPECT_FALSE(window.Consume(8));
    EXPECT_TRUE(window.Consume(11));
}

TEST(PveGroundTaskWindowTest, VeryLateUnusedTasksExpireWithoutReopeningOldSerials)
{
    PveGroundTaskWindow window;
    ASSERT_TRUE(window.Consume(1));
    ASSERT_TRUE(window.Consume(PveGroundTaskWindow::Capacity + 2));
    EXPECT_FALSE(window.Consume(1));
    EXPECT_FALSE(window.Consume(2));  // Never started, but now outside the bounded scheduling window.
    EXPECT_TRUE(window.Consume(3));
    EXPECT_FALSE(window.Consume(PveGroundTaskWindow::Capacity + 2));
}

TEST(PveGroundTaskWindowTest, TerminalSerialDoesNotWrapIntoAnOldPermission)
{
    PveGroundTaskWindow window;
    auto const last = std::numeric_limits<std::uint64_t>::max();
    ASSERT_TRUE(window.Consume(last));
    EXPECT_FALSE(window.Consume(last));
    EXPECT_FALSE(window.Consume(1));
    EXPECT_TRUE(window.Consume(last - 1));
}

namespace
{
std::vector<PveReadinessSnapshot> RaidTravelSamples(PveRaidApproachStore& store, std::uint8_t difficulty,
                                                    bool splitPortal = false, bool splitPhase = false,
                                                    bool invalidStep = false, bool allArrived = false)
{
    std::vector<PveReadinessSnapshot> actors(difficulty % 2 ? 25 : 10);
    for (std::size_t index = 0; index < actors.size(); ++index)
    {
        auto& actor = actors[index];
        actor.Ticket = {{index + 1, 2, 3, false}, {631, 1, {}, {}}, 4, 5, 1000};
        actor.MapId = 571;
        actor.GroupGuid = 99;
        actor.PhaseMask = splitPhase && index == 0 ? 2 : 1;
        actor.Authority = std::make_shared<std::atomic<bool>>(true);
        actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        PveRaidApproach sample;
        sample.Entrance.Trigger = splitPortal && index == 0 ? 55 : 56;
        sample.Entrance.Map = actor.MapId;
        sample.Entrance.Destination = 631;
        sample.Entrance.Difficulty = difficulty;
        sample.Entrance.Volume[3] = 4;
        sample.Ticket = actor.Ticket;
        sample.Group = actor.GroupGuid;
        sample.Phase = actor.PhaseMask;
        sample.Authority = actor.Authority;
        sample.Control = actor.ControlAuthority;
        sample.AtTrigger = allArrived || index != 0;
        if (!sample.AtTrigger)
        {
            PveGroundPathObservation step;
            step.Actor = actor.Ticket.Actor.Guid;
            step.Map = actor.MapId;
            step.Phase = actor.PhaseMask;
            step.SampledAt = 1001;
            step.Length = invalidStep ? 7.0f : 5.0f;
            step.Destination = {step.Length, 0, 0};
            step.Points = {step.Start, step.Destination};
            sample.Step = step;
            sample.RemainingYards = 315.0f;
        }
        store.Publish(std::move(sample), 1001);
    }
    return actors;
}
}  // namespace

TEST(PveGroundTaskWindowTest, SoloRaidSurveyRequiresCarriedStoneAndExactCurrentTicket)
{
    PveRaidApproachStore store;
    auto cohort = RaidTravelSamples(store, 0);
    auto actor = cohort.front();
    actor.GroupGuid = 0;
    actor.FormationAvailability = Readiness::Ready;
    actor.Ticket.Query.Items = {PveRaidHearthstone};
    actor.Items = {{PveRaidHearthstone, 1}};
    PveRaidApproach survey;
    survey.Ticket = actor.Ticket;
    survey.Entrance.Trigger = 56;
    survey.Entrance.Map = actor.MapId;
    survey.Entrance.Destination = 631;
    survey.Phase = actor.PhaseMask;
    survey.Authority = actor.Authority;
    survey.Control = actor.ControlAuthority;
    survey.AtTrigger = true;
    store.Publish(survey, 1001);
    ASSERT_TRUE(store.ReadSolo(actor, 0, 1002));
    EXPECT_FALSE(store.ReadSolo(actor, 1, 1002));
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1001 + PveReadinessStore::MaximumAge));
    EXPECT_TRUE(store.Read(cohort, 99, 631, 1, 0, 1002));
    EXPECT_FALSE(store.Read(cohort, 0, 631, 1, 0, 1002));
    actor.Items.front().second = 0;
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1002));
    actor.Items = {{123, 1}};
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1002));
    actor.Items = {{PveRaidHearthstone, 1}};
    actor.GroupGuid = 99;
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1002));
    actor.GroupGuid = 0;
    actor.PhaseMask = 2;
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1002));
    actor.PhaseMask = 1;
    ++actor.Ticket.Sequence;
    EXPECT_FALSE(store.ReadSolo(actor, 0, 1002));
}

TEST(PveGroundTaskWindowTest, RaidLongSurveyStaysOnTheSameContinentAndUsesOnlyCompleteBoundedRoutes)
{
    EXPECT_TRUE(IsPveRaidSurveyRange(1, 1, 0));
    EXPECT_TRUE(IsPveRaidSurveyRange(1, 1, 315));
    EXPECT_TRUE(IsPveRaidSurveyRange(571, 571, 1200));
    EXPECT_FALSE(IsPveRaidSurveyRange(571, 1, 10));
    EXPECT_FALSE(IsPveRaidSurveyRange(1, 1, 1200.1f));
    EXPECT_FALSE(IsPveRaidSurveyRange(1, 1, -1));
    EXPECT_FALSE(IsPveRaidSurveyRange(1, 1, std::numeric_limits<float>::quiet_NaN()));
    PveRaidApproachStore reports;
    auto actors = RaidTravelSamples(reports, 0);
    auto observed = reports.Read(actors, 99, 631, 1, 0, 1002);
    ASSERT_TRUE(observed);
    auto sample = observed->front();
    ASSERT_TRUE(sample.Step);
    EXPECT_EQ(sample.Step->Length, 5.0f);
    EXPECT_EQ(sample.RemainingYards, 315.0f);
    for (auto distance : {0.0f, -1.0f, 1201.0f, std::numeric_limits<float>::infinity()})
    {
        ++sample.Ticket.SampledAt;
        ++sample.Ticket.Sequence;
        sample.Step->SampledAt = sample.Ticket.SampledAt;
        sample.RemainingYards = distance;
        actors.front().Ticket = sample.Ticket;
        reports.Publish(sample, sample.Ticket.SampledAt);
        EXPECT_FALSE(reports.Read(actors, 99, 631, 1, 0, sample.Ticket.SampledAt));
    }
}

TEST(PveGroundTaskWindowTest, RaidRouteResumesAfterAStopWithoutChangingPortalGroupOrSession)
{
    for (std::uint8_t mode = 0; mode < 2; ++mode)
    {
        PveRaidApproachStore reports;
        auto actors = RaidTravelSamples(reports, mode);
        auto observations = reports.Read(actors, 99, 631, 1, mode, 1002);
        ASSERT_TRUE(observations);
        PveRaidApproachBudget budget;
        ASSERT_TRUE(budget.Observe(*observations, 1002));
        EXPECT_FALSE(budget.Observe({}, 1100));
        auto& mover = observations->front();
        ASSERT_TRUE(mover.Step);
        auto next = 1000 + PveRaidApproachBudget::StallLimit - 1;
        for (auto& sample : *observations)
        {
            sample.Ticket.SampledAt = next;
            ++sample.Ticket.Sequence;
        }
        mover.Step->SampledAt = next;
        mover.Step->Start[0] += 5;
        mover.Step->Destination[0] += 5;
        mover.Step->Points = {mover.Step->Start, mover.Step->Destination};
        mover.RemainingYards -= 5;
        ++mover.Ticket.Actor.SessionEpoch;
        EXPECT_FALSE(budget.Observe(*observations, next));
        --mover.Ticket.Actor.SessionEpoch;
        for (auto& sample : *observations)
            ++sample.Entrance.Trigger;
        EXPECT_FALSE(budget.Observe(*observations, next));
        for (auto& sample : *observations)
        {
            --sample.Entrance.Trigger;
            ++sample.Group;
        }
        EXPECT_FALSE(budget.Observe(*observations, next));
        for (auto& sample : *observations)
            --sample.Group;
        ASSERT_TRUE(budget.Observe(*observations, next));
        EXPECT_TRUE(budget.InTime(next + 1000));
        EXPECT_FALSE(budget.InTime(next + PveRaidApproachBudget::StallLimit));
    }
}

TEST(PveGroundTaskWindowTest, RaidStallDeadlineCannotBeExtendedByOneStationaryActorWithNewTickets)
{
    PveRaidApproachStore reports;
    auto actors = RaidTravelSamples(reports, 1);
    auto observations = reports.Read(actors, 99, 631, 1, 1, 1002);
    ASSERT_TRUE(observations);
    PveRaidApproachBudget budget;
    ASSERT_TRUE(budget.Observe(*observations, 1002));
    for (auto& report : *observations)
    {
        report.Ticket.SampledAt = 90000;
        ++report.Ticket.Sequence;
    }
    observations->front().RemainingYards -= 5;  // Mesh report alone, no physical displacement.
    ASSERT_TRUE(budget.Observe(*observations, 90000));
    EXPECT_FALSE(budget.InTime(1000 + PveRaidApproachBudget::StallLimit));
    PveRaidApproachBudget missing;
    EXPECT_TRUE(missing.InTime(5000));
    EXPECT_FALSE(missing.InTime(5000 + PveRaidApproachBudget::StallLimit));
}

TEST(PveGroundTaskWindowTest, RaidApproachNeedsFreshExactTenOrTwentyFivePlayerCohort)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        PveRaidApproachStore store;
        auto actors = RaidTravelSamples(store, mode);
        auto result = store.Read(actors, 99, 631, 1, mode, 1002);
        ASSERT_TRUE(result);
        EXPECT_TRUE(result->front().Step);
        EXPECT_FALSE(result->front().AtTrigger);
        EXPECT_TRUE(result->back().AtTrigger);
        EXPECT_FALSE(store.Read(actors, 98, 631, 1, mode, 1002));
        EXPECT_FALSE(store.Read(actors, 99, 631, 2, mode, 1002));
        EXPECT_FALSE(store.Read(actors, 99, 631, 1, mode ^ 2, 1002));
        EXPECT_FALSE(store.Read(actors, 99, 631, 1, mode, 2501));
        actors.pop_back();
        EXPECT_FALSE(store.Read(actors, 99, 631, 1, mode, 1002));
    }
}

TEST(PveGroundTaskWindowTest, RaidApproachRejectsSplitEntrancesPhasesAndUnboundedSteps)
{
    for (unsigned fault = 0; fault < 3; ++fault)
    {
        PveRaidApproachStore store;
        auto actors = RaidTravelSamples(store, 0, fault == 0, fault == 1, fault == 2);
        EXPECT_FALSE(store.Read(actors, 99, 631, 1, 0, 1002));
    }
}

TEST(PveGroundTaskWindowTest, RaidApproachCannotTransferAcrossSamplesOrControl)
{
    PveRaidApproachStore store;
    auto actors = RaidTravelSamples(store, 1);
    auto read = [&]() { return store.Read(actors, 99, 631, 1, 1, 1002); };
    ASSERT_TRUE(read());
    ++actors[1].Ticket.Sequence;
    EXPECT_FALSE(read());
    --actors[1].Ticket.Sequence;
    actors[2].ControlAuthority = actors[3].ControlAuthority;
    EXPECT_FALSE(read());
    actors[2] = actors[3];
    EXPECT_FALSE(read());
}

namespace
{
PveControlFence RaidMotionOwner()
{
    PveControlFence owner;
    owner.Realm = 1;
    owner.Run.Bytes[0] = 2;
    owner.Boot.Bytes[0] = 3;
    owner.AuthorityEpoch = 4;
    owner.ParticipantRevision = 5;
    return owner;
}
}  // namespace

TEST(PveGroundTaskWindowTest, RaidApproachIssuesOnlyOneStepPerActorSampleAndStopsAtLeaseDeadline)
{
    PveRaidApproachStore reports;
    PveRaidMotionStore store;
    auto actors = RaidTravelSamples(reports, 0);
    PveAuthoritySource run;
    auto permit = PveWritePermit::ForWitnesses({run.Capture()});
    auto issue = [&](PlayerbotPve::Milliseconds now, PlayerbotPve::Milliseconds lease)
    { return store.Offer(reports, actors, RaidMotionOwner(), 99, 631, 1, 0, run.Capture(), permit, lease, now); };
    EXPECT_EQ(issue(1002, 1002), PveRaidMotionState::Unavailable);
    EXPECT_EQ(issue(1002, 1700), PveRaidMotionState::Approaching);
    auto actor = actors[0].Ticket.Actor;
    auto other = actor;
    ++other.SessionEpoch;
    EXPECT_FALSE(store.Get(other, 1003, true));
    EXPECT_FALSE(store.Get(actors[1].Ticket.Actor, 1003, true));
    EXPECT_TRUE(store.Get(actor, 1003, false));
    auto task = store.Get(actor, 1004, true);
    ASSERT_TRUE(task);
    EXPECT_TRUE(task->Current(1699));
    EXPECT_FALSE(task->Current(1700));
    EXPECT_FALSE(store.Get(actor, 1005, true));
    EXPECT_EQ(issue(1701, 4000), PveRaidMotionState::Approaching);
    EXPECT_FALSE(store.Get(actor, 1702, true));
}

TEST(PveGroundTaskWindowTest, RaidApproachCancelsOnAnyParticipantOrGroupRevocation)
{
    for (unsigned fault = 0; fault < 3; ++fault)
    {
        PveRaidApproachStore reports;
        PveRaidMotionStore store;
        auto actors = RaidTravelSamples(reports, 3);
        PveAuthoritySource run, peer;
        actors[24].Authority = peer.Capture();
        PveRaidApproach replacement;
        replacement.Entrance.Trigger = 56;
        replacement.Entrance.Map = 571;
        replacement.Entrance.Destination = 631;
        replacement.Entrance.Difficulty = 3;
        replacement.Entrance.Volume[3] = 4;
        actors[24].Ticket.SampledAt = 1002;
        ++actors[24].Ticket.Sequence;
        replacement.Ticket = actors[24].Ticket;
        replacement.Group = 99;
        replacement.Phase = 1;
        replacement.AtTrigger = true;
        replacement.Authority = actors[24].Authority;
        replacement.Control = actors[24].ControlAuthority;
        reports.Publish(replacement, 1002);
        auto permit = PveWritePermit::ForWitnesses({run.Capture()});
        ASSERT_EQ(store.Offer(reports, actors, RaidMotionOwner(), 99, 631, 1, 3, run.Capture(), permit, 5000, 1003),
                  PveRaidMotionState::Approaching);
        auto granted = store.Get(actors[0].Ticket.Actor, 1004, true);
        ASSERT_TRUE(granted);
        EXPECT_TRUE(granted->Current(1004));
        if (fault == 0)
            peer.Revoke();
        else if (fault == 1)
            permit->Revoke();
        else
            run.Revoke();
        EXPECT_FALSE(granted->Current(1005));
    }
}

TEST(PveGroundTaskWindowTest, RaidEntranceAckNeedsEveryFreshPhysicalTriggerObservation)
{
    PveRaidApproachStore reports;
    PveRaidMotionStore store;
    auto actors = RaidTravelSamples(reports, 2, false, false, false, true);
    PveAuthoritySource run;
    auto permit = PveWritePermit::ForWitnesses({run.Capture()});
    auto issue = [&]()
    { return store.Offer(reports, actors, RaidMotionOwner(), 99, 631, 1, 2, run.Capture(), permit, 5000, 1002); };
    EXPECT_EQ(issue(), PveRaidMotionState::AtEntrance);
    EXPECT_FALSE(store.Get(actors[0].Ticket.Actor, 1003, true));
    ++actors.back().Ticket.Sequence;
    EXPECT_EQ(issue(), PveRaidMotionState::Unavailable);
}

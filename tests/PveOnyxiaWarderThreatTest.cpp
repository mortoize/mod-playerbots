/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "PveOnyxiaWarderDecision.h"

namespace
{
using namespace PlayerbotPve::OnyxiaWarder;

TEST(PveOnyxiaWarderThreatTest, SpellLevelInitialThreatUsesDifferentNativePaths)
{
    auto cast = Project(11, 99, 116, 200, 0, 100, 0, 1000, 1500, 500, 1000);
    Coefficients coeff;
    coeff.Initial = 80;
    coeff.School = 0.5f;
    coeff.Modifier = 0.5f;
    auto bolt = ProjectThreat(cast, coeff, false, false);
    ASSERT_TRUE(bolt);
    EXPECT_TRUE(bolt->Initial == 80 && bolt->First == 330 && bolt->Total == 660);
    cast.Spell = 2061;
    auto heal = ProjectThreat(cast, coeff, true, false);
    ASSERT_TRUE(heal);
    EXPECT_TRUE(heal->Initial == 20 && heal->First == 145 && heal->Total == 290);
    cast.Spell = 635;
    auto light = ProjectThreat(cast, coeff, true, true);
    ASSERT_TRUE(light);
    EXPECT_TRUE(light->Initial == 20 && light->First == 82.5f && light->Total == 165);
}

TEST(PveOnyxiaWarderThreatTest, EarliestImpactAndLargestCompetitorAreDifferent)
{
    Demand target;
    target.Tank = 1;
    target.Enemy = 99;
    target.ThreatPerThrowDamage = 1.5f;
    target.Include({2, 2061, 1500, 50, 550, 1100});
    target.Include({3, 116, 2500, 80, 2080, 4160});
    target.Include({4, 116, 2500, 80, 1080, 2160});
    EXPECT_TRUE(target.Earliest.Actor == 2 && target.Peak.Actor == 3);
    EXPECT_TRUE(target.RequiredThrowDamage() == 2522);
}

TEST(PveOnyxiaWarderThreatTest, UnsupportedThreatAndIncompleteCadenceRemainUnknown)
{
    auto cast = Project(11, 99, 116, 200, 0, 100, 0, 1000, 1500, 500, 1000);
    Coefficients coeff;
    coeff.School = 0;
    EXPECT_FALSE(ProjectThreat(cast, coeff, false, false));
    coeff.School = 1;
    cast.CadenceMs = 12000;
    EXPECT_FALSE(ProjectThreat(cast, coeff, false, false));
    Demand demand;
    EXPECT_FALSE(demand.RequiredThrowDamage());
}

TEST(PveOnyxiaWarderThreatTest, ExistingReservationsOutrankThreatReview)
{
    Decision decision;
    decision.Reason = Hold::ThreatReview;
    Review review;
    ApplyReview(decision, review);
    EXPECT_TRUE(decision.Reason == Hold::ScheduleUnknown);
    review.Cooldowns = Schedule::Busy;
    review.ReservedActor = 17;
    review.ReservedFamily = 15;
    review.Situation = Threat::Redirect;
    decision.Reason = Hold::ThreatReview;
    ApplyReview(decision, review);
    EXPECT_TRUE(decision.Reason == Hold::Reserved && decision.Actor == 17 && decision.Safety.ReservedFamily == 15);
    decision.Reason = Hold::Lethal;
    ApplyReview(decision, review);
    EXPECT_TRUE(decision.Reason == Hold::Lethal);
}

TEST(PveOnyxiaWarderThreatTest, EmptyLedgerDoesNotAuthorizeUnknownOrContestedTank)
{
    Review review;
    review.Cooldowns = Schedule::Idle;
    auto observe = [&](Threat state)
    {
        Decision decision;
        decision.Reason = Hold::ThreatReview;
        decision.Actor = 1;
        decision.Target = 99;
        review.Situation = state;
        ApplyReview(decision, review);
        return decision.Reason;
    };
    EXPECT_TRUE(observe(Threat::Unknown) == Hold::ThreatUnknown);
    EXPECT_TRUE(observe(Threat::Stance) == Hold::Stance);
    EXPECT_TRUE(observe(Threat::Occupied) == Hold::ThreatConflict);
    EXPECT_TRUE(observe(Threat::Redirect) == Hold::Redirect);
    EXPECT_TRUE(observe(Threat::MeasuredDemand) == Hold::ThreatUnknown);
    auto& target = review.Targets[0];
    target.Tank = 1;
    target.Enemy = 99;
    target.ThreatPerThrowDamage = 1.5f;
    target.Include({2, 2061, 1500, 50, 550, 1100});
    EXPECT_TRUE(observe(Threat::MeasuredDemand) == Hold::AwaitTankThreat);
    review.Targets[1].Tank = 5;
    EXPECT_TRUE(observe(Threat::MeasuredDemand) == Hold::ThreatUnknown);
}
TEST(PveOnyxiaWarderThreatTest, OnlyOneObservedWarderCanReceiveTheOpeningCast)
{
    Decision d;
    d.Actor = 1;
    d.Target = 99;
    d.Tanks[0].MinimumHealth = 10;
    d.Reason = Hold::ThreatReview;
    Review review;
    review.Cooldowns = Schedule::Idle;
    review.Situation = Threat::MeasuredDemand;
    review.Targets[0].Tank = 1;
    review.Targets[0].Enemy = 99;
    review.Targets[0].ThreatPerThrowDamage = 1.5f;
    review.Targets[0].Include({2, 2061, 1500, 50, 550, 1100});
    ApplyReview(d, review);
    EXPECT_TRUE(SingleOpening(d, 1, 99, false, true));
    EXPECT_FALSE(SingleOpening(d, 2, 99, false, true));
    EXPECT_FALSE(SingleOpening(d, 1, 98, false, true));
    EXPECT_FALSE(SingleOpening(d, 1, 99, true, true));
    EXPECT_FALSE(SingleOpening(d, 1, 99, false, false));
    d.Safety.Targets[1].Tank = 8;
    EXPECT_FALSE(SingleOpening(d, 1, 99, false, true));
    d.Safety.Targets[1] = {};
    d.Safety.Cooldowns = Schedule::Busy;
    EXPECT_FALSE(SingleOpening(d, 1, 99, false, true));
}

TEST(PveOnyxiaWarderThreatTest, LaunchMissVictimSwapAndThreatLossDoNotReleaseDamage)
{
    EXPECT_TRUE(TankEstablished(true, true, 42, 41));
    EXPECT_FALSE(TankEstablished(false, true, 42, 0));
    EXPECT_FALSE(TankEstablished(true, false, 42, 0));
    EXPECT_FALSE(TankEstablished(true, true, 0, 0));
    EXPECT_FALSE(TankEstablished(true, true, 42, 42));
    EXPECT_FALSE(TankEstablished(true, true, NAN, 0));
    EXPECT_FALSE(TankEstablished(true, true, 42, NAN));
}

TEST(PveOnyxiaWarderThreatTest, SuccessfulThrowAloneDoesNotCoverTheNextBolt)
{
    Coefficients coeff{1, 1, 1, 80};
    EXPECT_FALSE(BoltBudget(271.5f, 0, coeff, 900));
    EXPECT_FALSE(BoltBudget(1960, 0, coeff, 900));
    EXPECT_TRUE(BoltBudget(1961, 0, coeff, 900));
    EXPECT_FALSE(BoltBudget(1961, 1, coeff, 900));
    EXPECT_FALSE(BoltBudget(1961, 0, coeff, 0));
    coeff.Modifier = 0.5f;
    EXPECT_TRUE(BoltBudget(1061, 0, coeff, 900));
    coeff.School = NAN;
    EXPECT_FALSE(BoltBudget(5000, 0, coeff, 900));
}
}  // namespace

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

Plan WarderParty(unsigned mode)
{
    Plan plan;
    plan.Cohesive = true;
    for (unsigned i = 1; i <= (mode ? 25u : 10u); ++i)
        plan.Party.push_back({i, 20000, 3000});
    auto& load = plan.Loads[0];
    load.Tank = 1;
    load.Warder = 100;
    load.TargetHealth = 30000;
    load.MaximumHealth = load.Health = 20000;
    load.InRange = load.ThrowAvailable = load.Facing = true;
    load.SwingMs = 2000;
    load.Swing = 1000;
    load.Lash = 4500;
    load.Novas = 3000;
    load.Pressure = Pressure(load);
    unsigned actor = 3;
    for (unsigned i = 0; i < (mode ? 6u : 3u); ++i)
    {
        auto cast = Project(actor++, 1, 2061, 600, 0, 100, 0, 2000, 1500, 0, 2000);
        plan.Healing.Assignments.push_back(cast);
        plan.Healing.Potential[0] += cast.Potential;
    }
    for (unsigned i = 0; i < (mode ? 17u : 5u); ++i)
    {
        auto cast = Project(actor++, 100, 116, 600, 0, 100, 0, 1500, 1500, 500, 1000);
        plan.PrimaryDamage.push_back(cast);
        plan.PrimaryPotential += cast.Potential;
    }
    return plan;
}

TEST(PveOnyxiaWarderDecisionTest, OnlyActiveCombatStrategyDirectActionsCount)
{
    std::vector<std::string> names{"disc"};
    EXPECT_TRUE(Uses(names, 2061));
    EXPECT_FALSE(Uses(names, 2060));
    names = {"holy heal"};
    EXPECT_TRUE(Uses(names, 2060));
    names = {"resto"};
    EXPECT_TRUE(Uses(names, 331) && Uses(names, 8004) && Uses(names, 5185));
    names = {"holy"};
    EXPECT_TRUE(Uses(names, 635) && Uses(names, 19750));
    names = {"prot"};
    EXPECT_TRUE(Uses(names, 57755));
    names = {"arcane"};
    EXPECT_FALSE(Uses(names, 116));
    names = {"frost", "passive"};
    EXPECT_FALSE(Uses(names, 116));
}

TEST(PveOnyxiaWarderDecisionTest, CohortAndStationaryThrowGatesPrecedeDamage)
{
    auto plan = WarderParty(0);
    EXPECT_TRUE(Decide(plan, 1).Reason == Hold::MissingEvidence);
    plan.Loads[0].Facing = false;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::Facing);
    plan.Loads[0].InRange = false;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::Range);
    plan.ReportVeto = {9};
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::Party);
    plan.UnassignedRisk = true;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::Adds);
}

TEST(PveOnyxiaWarderDecisionTest, SameTickHealCannotUndoLethalNova)
{
    auto plan = WarderParty(0);
    plan.Party.front().Health = plan.Loads[0].Health = 4000;
    for (auto& cast : plan.Healing.Assignments)
        cast.FirstImpactMs = 1000;
    auto decision = Decide(plan, 0);
    EXPECT_TRUE(decision.Reason == Hold::Lethal && decision.Actor == 1 && decision.AtMs == 1000);
    plan.Party.back().Health = 3000;
    decision = Decide(plan, 0);
    EXPECT_TRUE(decision.Reason == Hold::Nova && decision.Actor == 10);
}

TEST(PveOnyxiaWarderDecisionTest, NoBankedOverhealingOrAutomaticGrant)
{
    for (unsigned mode : {0u, 1u})
    {
        auto plan = WarderParty(mode);
        auto decision = Decide(plan, mode);
        ASSERT_TRUE(decision.Reason == Hold::ThreatReview);
        EXPECT_TRUE(decision.Tanks[0].EffectiveHealing == *plan.Loads[0].Pressure);
        EXPECT_TRUE(decision.Tanks[0].EffectiveHealing < plan.Healing.Potential[0]);
        EXPECT_TRUE(decision.Tanks[0].MinimumHealth == 14500);
        plan.Loads[0].TargetHealth = 200000;
        decision = Decide(plan, mode);
        EXPECT_TRUE(decision.Reason == Hold::DamageGap);
        EXPECT_TRUE(decision.PrimaryRemaining == 200000 - plan.PrimaryPotential);
    }
}

TEST(PveOnyxiaWarderDecisionTest, RejectDuplicateCasterWrongTargetAndLateImpact)
{
    auto plan = WarderParty(0);
    auto& cast = plan.PrimaryDamage.front();
    auto original = cast;
    cast.Actor = plan.Healing.Assignments.front().Actor;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::MissingEvidence);
    cast = original;
    cast.Target = 101;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::MissingEvidence);
    cast = original;
    cast.FirstImpactMs = 5000;
    EXPECT_TRUE(Decide(plan, 0).Reason == Hold::MissingEvidence);
}

TEST(PveOnyxiaWarderDecisionTest, AssignedSecondaryNeedsIndependentHealingAndControl)
{
    auto plan = WarderParty(1);
    auto& second = plan.Loads[1];
    second = plan.Loads[0];
    second.Warder = 101;
    second.Tank = 2;
    auto decision = Decide(plan, 1);
    EXPECT_TRUE(decision.Reason == Hold::NoHealing && decision.Actor == 2);
    auto& heal = plan.Healing.Assignments.back();
    heal.Target = 2;
    plan.Healing.Potential[0] -= heal.Potential;
    plan.Healing.Potential[1] += heal.Potential;
    EXPECT_TRUE(Decide(plan, 1).Reason == Hold::ThreatReview);
    second.ThrowAvailable = false;
    decision = Decide(plan, 1);
    EXPECT_TRUE(decision.Reason == Hold::Cooldown && decision.Actor == 2 && decision.Target == 101);
}
}  // namespace

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <chrono>
#include <thread>

#include "AiObjectContext.h"
#include "AutomaticHealingChannel.h"
#include "AutomaticManaSupport.h"
#include "AutomaticRebirth.h"
#include "AutomaticThreatSupport.h"
#include "DBCStores.h"
#include "Event.h"
#include "GameTime.h"
#include "Group.h"
#include "GroupRosterRuntime.h"
#include "GroupRosterStore.h"
#include "GroupSupportAi.h"
#include "GroupSupportMgr.h"
#include "LFG.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "PveInterruptAssignments.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportExecutionPolicy.h"
#include "ThreatManager.h"
#include "WorldSession.h"

// The core fixture imports testing::Action and testing::Optional. Keep it after the module declarations.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
GroupContextKey OpenerContext() { return {1, 631, 7, 9, 1, 1, 1, 1, 1}; }

TaskToken OpenerToken(GroupContextKey context = OpenerContext(), std::uint64_t id = 1)
{
    return {context, {10, 1, 1}, id, 1, 1, 1};
}

TEST(PveInterruptAssignmentsTest, OnlyOnePrimaryAndOneDistinctBackupForTheLiveCast)
{
    PveInterruptAssignments plan;
    InterruptSource source{9, 123, 1234, 1};
    InterruptVolunteer rogue{1, 1, 1, 1, 1766};
    InterruptVolunteer mage{2, 1, 1, 1, 2139};
    InterruptVolunteer shaman{3, 1, 1, 1, 57994};
    EXPECT_TRUE(plan.Offer(source, rogue, 4, 1, 100, false, false));
    EXPECT_FALSE(plan.Offer(source, mage, 4, 1, 101, false, false));
    EXPECT_FALSE(plan.Offer(source, shaman, 4, 1, 102, true, false));
    EXPECT_TRUE(plan.Offer(source, rogue, 4, 1, 103, false, true));
    EXPECT_FALSE(plan.Offer(source, rogue, 4, 1, 104, false, true));
    EXPECT_FALSE(plan.Offer(source, mage, 4, 1, 105, false, true));
    plan.Failed(source, rogue);
    EXPECT_TRUE(plan.Offer(source, mage, 4, 1, 106, false, true));
    EXPECT_FALSE(plan.Offer(source, mage, 4, 1, 107, true, true));
}

TEST(PveInterruptAssignmentsTest, LateBackupRequiresTheSameNativeCastAndControlEpoch)
{
    PveInterruptAssignments plan;
    InterruptSource source{9, 123, 1234, 1};
    InterruptVolunteer first{1, 1, 1, 1, 1766};
    InterruptVolunteer second{2, 1, 1, 1, 2139};
    ASSERT_TRUE(plan.Offer(source, first, 4, 1, 100, false, false));
    EXPECT_FALSE(plan.Offer(source, second, 4, 1, 101, false, false));
    auto other = source;
    ++other.Cookie;
    EXPECT_FALSE(plan.Offer(other, second, 4, 1, 102, true, true));
    auto changed = second;
    ++changed.Control;
    EXPECT_FALSE(plan.Offer(source, changed, 4, 1, 103, true, true));
    EXPECT_FALSE(plan.Offer(source, second, 4, 2, 104, true, true));
    EXPECT_TRUE(plan.Offer(source, second, 4, 1, 105, true, true));
    EXPECT_FALSE(plan.Offer(source, first, 4, 1, 106, true, true));
    plan.Retire(source.Guid, source.Slot);
    EXPECT_FALSE(plan.Offer(source, first, 4, 1, 107, true, true));
    EXPECT_TRUE(plan.Offer(source, first, 4, 1, 108, false, false));
    plan.Expire(130000);
    EXPECT_FALSE(plan.Offer(source, first, 4, 1, 130001, true, true));
}

TEST(PveInterruptAssignmentsTest, NativeVictimFlagsDistinguishGenericAndChannelInterrupts)
{
    std::unique_ptr<SpellInfo> enemy(SpellInfoBuilder()
                                         .WithId(940090)
                                         .WithSchoolMask(SPELL_SCHOOL_MASK_FROST)
                                         .WithEffect(0, SPELL_EFFECT_DUMMY)
                                         .Build());
    enemy->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    enemy->InterruptFlags = SPELL_INTERRUPT_FLAG_INTERRUPT;
    enemy->ChannelInterruptFlags = 0;
    EXPECT_TRUE(InterruptibleCreatureSpell(*enemy, false));
    EXPECT_FALSE(InterruptibleCreatureSpell(*enemy, true));
    enemy->InterruptFlags = 0;
    enemy->ChannelInterruptFlags = CHANNEL_INTERRUPT_FLAG_INTERRUPT;
    EXPECT_FALSE(InterruptibleCreatureSpell(*enemy, false));
    EXPECT_TRUE(InterruptibleCreatureSpell(*enemy, true));
    enemy->PreventionType = SPELL_PREVENTION_TYPE_NONE;
    EXPECT_FALSE(InterruptibleCreatureSpell(*enemy, true));
    EXPECT_FALSE(IsInterruptClassSpell("hammer of justice"));
    EXPECT_FALSE(IsInterruptClassSpell("strangulate"));
    EXPECT_TRUE(IsInterruptClassSpell("wind shear"));
}

TEST(AutomaticThreatSupportTest, OnyxiaRearmsEachThreatFamilyOnlyOnceForTheSameBossAfterFlight)
{
    using namespace OnyxiaHelpers;
    ThreatOpenerAssignments assignments;
    auto context = OpenerContext();
    context.MapId = 249;
    ASSERT_TRUE(assignments.Begin(context, true, 1000, {101, Stage::Opening}));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken(context)));
    ASSERT_FALSE(assignments.Begin(context, true, 6100, {101, Stage::Resumed}));
    EXPECT_FALSE(assignments.Begin(context, true, 8000, {101, Stage::Flight}));
    EXPECT_FALSE(assignments.Begin(context, true, 9000));
    EXPECT_FALSE(assignments.Begin(context, true, 17000, {101, Stage::Landing}));
    ASSERT_TRUE(assignments.Begin(context, true, 19000, {101, Stage::Resumed}));
    EXPECT_EQ(assignments.LandingBoss(), 101u);
    EXPECT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken(context, 2)));
    EXPECT_TRUE(assignments.Record(AbilityFamily::TricksOfTheTrade, 20, OpenerToken(context, 3)));
    ++context.PlanRevision;
    ASSERT_TRUE(assignments.Begin(context, true, 20000, {101, Stage::Resumed}));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::TricksOfTheTrade, 20));
    EXPECT_FALSE(assignments.Begin(context, true, 24000, {101, Stage::Flight}));
    EXPECT_FALSE(assignments.Begin(context, true, 25000, {101, Stage::Resumed}));
    ++context.PullEpoch;
    ASSERT_TRUE(assignments.Begin(context, true, 26000, {101, Stage::Opening}));
    EXPECT_EQ(assignments.LandingBoss(), 0u);
}

TEST(AutomaticThreatSupportTest, OnyxiaRejectsForeignInstanceBossAndStaleClock)
{
    using namespace OnyxiaHelpers;
    for (auto map : {249u, 631u})
    {
        ThreatOpenerAssignments assignments;
        auto context = OpenerContext();
        context.MapId = map;
        ASSERT_TRUE(assignments.Begin(context, true, 1000, {111, Stage::Flight}));
        EXPECT_FALSE(assignments.Begin(context, true, 900, {111, Stage::Resumed}));
        EXPECT_FALSE(assignments.Begin(context, true, 9000, {map == 249 ? 112u : 111u, Stage::Resumed}));
        EXPECT_FALSE(assignments.Begin(context, true, 10000, {111, Stage::Resumed}));
        EXPECT_EQ(assignments.LandingBoss(), 0u);
    }
}

TEST(AutomaticThreatSupportTest, OnyxiaDeepBreathRechecksTheCastBeforeInterrupting)
{
    using OnyxiaHelpers::BreathDestination;
    ASSERT_TRUE(BreathDestination(17086, true, -40, -214));
    EXPECT_FALSE(BreathDestination(17086, false, -40, -214));
    for (auto replacement : {0u, 18392u, 68926u, 68800u, 18431u})
        EXPECT_FALSE(BreathDestination(replacement, true, -40, -214));
}

TEST(AutomaticThreatSupportTest, OnyxiaDeepBreathPrefersTheNearerSideAndStopsWithinFiveYards)
{
    using OnyxiaHelpers::BreathDestination;
    auto check = [](unsigned spell, float x, float y)
    {
        auto destination = BreathDestination(spell, true, x + 6, y);
        ASSERT_TRUE(destination);
        EXPECT_FLOAT_EQ(destination->X, x);
        EXPECT_FLOAT_EQ(destination->Y, y);
        EXPECT_FALSE(BreathDestination(spell, true, x + 3, y + 4));
        EXPECT_FALSE(BreathDestination(spell, true, x, y));
    };
    for (auto spell : {17086u, 18351u})
    {
        check(spell, -10, -180);
        check(spell, -20, -250);
    }
    for (auto spell : {18576u, 18609u})
    {
        check(spell, 20, -210);
        check(spell, -75, -210);
    }
    for (auto spell : {18584u, 18617u})
    {
        check(spell, -60, -195);
        check(spell, 10, -240);
    }
    for (auto spell : {18596u, 18564u})
    {
        check(spell, 7, -185);
        check(spell, -60, -240);
    }
}

TEST(AutomaticThreatSupportTest, OnyxiaFireballAnchorsHumanTargetsAndTanksInEitherRaidSize)
{
    using namespace OnyxiaHelpers;
    for (unsigned mode : {0u, 1u})
    {
        auto const spell = mode ? 68926u : 18392u;
        EXPECT_TRUE(LiveFireball(spell, mode, true));
        EXPECT_FALSE(LiveFireball(spell, mode, false));
        EXPECT_FALSE(LiveFireball(spell, 1 - mode, true));
    }
    EXPECT_FALSE(LiveFireball(68926, 3, true));
    EXPECT_FALSE(LiveFireball(17086, 0, true));
    EXPECT_FALSE(CanSpread(Assignment::MainTank, true, false));
    EXPECT_FALSE(CanSpread(Assignment::OffTank, true, false));
    EXPECT_FALSE(CanSpread(Assignment::Healer, true, true));
    EXPECT_TRUE(CanSpread(Assignment::Healer, true, false));
    EXPECT_FALSE(CanSpread(Assignment::Ranged, false, false));
    EXPECT_TRUE(CanSpread(Assignment::Melee, true, false));
    EXPECT_EQ(SpreadDuty(false, true, false), Spread::LeaveTarget);
    EXPECT_EQ(SpreadDuty(false, false, false), Spread::Stay);
    EXPECT_EQ(SpreadDuty(true, false, false), Spread::Stay);
}

TEST(AutomaticThreatSupportTest, OnyxiaMobileTargetSeparatesWithoutASecondRaidMovement)
{
    using namespace OnyxiaHelpers;
    EXPECT_EQ(SpreadDuty(true, true, true), Spread::Isolate);
    EXPECT_EQ(SpreadDuty(false, true, true), Spread::Stay);
    EXPECT_EQ(SpreadDuty(true, false, true), Spread::Stay);
    EXPECT_TRUE(InSplash(8.0f));
    EXPECT_FALSE(InSplash(8.01f));
    EXPECT_FALSE(InSplash(-1.0f));
}

TEST(AutomaticThreatSupportTest, OnyxiaFireballPathsLeaveSplashAndRespectTheOriginalChamber)
{
    using namespace OnyxiaHelpers;
    EXPECT_TRUE(SpreadEndpoint(-10.0f, -219.0f, -19.0f, -219.0f, 9.0f));
    EXPECT_FALSE(SpreadEndpoint(-10.0f, -219.0f, -18.0f, -219.0f, 8.0f));
    EXPECT_FALSE(SpreadEndpoint(-124.0f, -219.0f, -115.0f, -219.0f, 9.0f));
    EXPECT_FALSE(SpreadEndpoint(-10.0f, -219.0f, -19.0f, -219.0f, 12.0f));
    EXPECT_FALSE(AvoidEgg(0, 0, 9, 0, 4.5f, 3));
    EXPECT_FALSE(AvoidEgg(0, 0, 9, 0, 9, 5));
    EXPECT_TRUE(AvoidEgg(0, 0, 9, 0, 4.5f, 6));
    EXPECT_TRUE(AvoidEgg(0, 0, 9, 0, 15, 0));
}

TEST(AutomaticThreatSupportTest, OnyxiaGuardPickupIsReservedForFirstOffTankAtBothSizes)
{
    using namespace OnyxiaHelpers;
    for (unsigned difficulty : {0u, 1u})
    {
        GuardPickup x{Stage::Flight, difficulty, difficulty ? 25u : 10u, 0, true, false, false, true, false, true};
        EXPECT_TRUE(GuardMayTaunt(x));
        x.Assistant = -1;
        EXPECT_FALSE(GuardMayTaunt(x));
        x.Assistant = 1;
        EXPECT_FALSE(GuardMayTaunt(x));
        x.Assistant = 0;
        x.HasMain = false;
        EXPECT_FALSE(GuardMayTaunt(x));
        x.HasMain = true;
        ++x.Members;
        EXPECT_FALSE(GuardMayTaunt(x));
    }
}

TEST(AutomaticThreatSupportTest, OnyxiaGuardPickupExcludesEntranceAndLegacyAndProtectsBossHolder)
{
    using namespace OnyxiaHelpers;
    GuardPickup x{Stage::Opening, 0, 10, 0, true, false, false, true, false, true};
    EXPECT_FALSE(GuardMayTaunt(x));
    x.Phase = Stage::Unknown;
    EXPECT_FALSE(GuardMayTaunt(x));
    for (auto stage : {Stage::Landing, Stage::Resumed})
    {
        x.Phase = stage;
        EXPECT_TRUE(GuardMayTaunt(x));
        x.MainIsOccupiedByActor = true;
        EXPECT_FALSE(GuardMayTaunt(x));
        x.MainIsOccupiedByActor = false;
    }
    x.Difficulty = 2;
    EXPECT_FALSE(GuardMayTaunt(x));
    x.Difficulty = 1;
    x.Members = 40;
    EXPECT_FALSE(GuardMayTaunt(x));
}

TEST(AutomaticThreatSupportTest, OnyxiaGuardPickupRequiresLooseVictimMatchedThreatAndNativeReadiness)
{
    using namespace OnyxiaHelpers;
    GuardPickup x{Stage::Flight, 1, 25, 0, true, false, false, true, false, true};
    EXPECT_TRUE(GuardMayTaunt(x));
    x.TankVictim = true;
    EXPECT_FALSE(GuardMayTaunt(x));
    x.TankVictim = false;
    x.MatchedThreat = false;
    EXPECT_FALSE(GuardMayTaunt(x));
    x.MatchedThreat = true;
    x.Reserved = true;
    EXPECT_FALSE(GuardMayTaunt(x));
    x.Reserved = false;
    x.Available = false;
    EXPECT_FALSE(GuardMayTaunt(x));
}

TEST(AutomaticThreatSupportTest, OnyxiaGuardPickupYieldsToDirectAndFriendlyDefenseCasts)
{
    using OnyxiaHelpers::GuardClaimedByCast;
    EXPECT_TRUE(GuardClaimedByCast(true, true, true, false, false));
    EXPECT_TRUE(GuardClaimedByCast(true, false, false, true, true));
    EXPECT_FALSE(GuardClaimedByCast(false, true, true, false, false));
    EXPECT_FALSE(GuardClaimedByCast(true, true, false, false, true));
    EXPECT_FALSE(GuardClaimedByCast(true, false, true, true, false));
    EXPECT_FALSE(GuardClaimedByCast(true, false, false, false, true));
}

TEST(AutomaticThreatSupportTest, OnyxiaSplitsAddsAndReturnsMainTankAtTouchdownInBothRaidSizes)
{
    using namespace OnyxiaHelpers;
    auto flying = ClassifyStage(true, true, false, 39.5f);
    auto landing = ClassifyStage(false, true, false, 39.5f);
    auto resumed = ClassifyStage(false, false, true, 38.0f);
    ASSERT_EQ(flying, Stage::Flight);
    ASSERT_EQ(landing, Stage::Landing);
    ASSERT_EQ(resumed, Stage::Resumed);
    EXPECT_EQ(ClassifyStage(false, true, false, 60), Stage::Unknown);
    EXPECT_EQ(ChooseObjective(flying, Assignment::MainTank, AddState::Loose, AddState::Loose), Objective::Whelp);
    EXPECT_EQ(ChooseObjective(flying, Assignment::OffTank, AddState::Loose, AddState::Loose), Objective::Guard);
    EXPECT_EQ(ChooseObjective(flying, Assignment::Melee, AddState::Absent, AddState::Tanked), Objective::Whelp);
    EXPECT_EQ(ChooseObjective(flying, Assignment::Ranged, AddState::Tanked, AddState::Tanked), Objective::None);
    EXPECT_EQ(ChooseObjective(flying, Assignment::Ranged, AddState::Loose, AddState::Absent), Objective::Guard);
    EXPECT_EQ(ChooseObjective(landing, Assignment::MainTank, AddState::Loose, AddState::Loose), Objective::Boss);
    EXPECT_EQ(ChooseObjective(resumed, Assignment::MainTank, AddState::Absent, AddState::Absent), Objective::Boss);
    EXPECT_EQ(ChooseObjective(resumed, Assignment::Healer, AddState::Loose, AddState::Loose), Objective::None);
    for (auto role : {Assignment::Ranged, Assignment::Melee})
    {
        EXPECT_EQ(ChooseObjective(flying, role, AddState::Tanked, AddState::Loose), Objective::Whelp);
        EXPECT_EQ(ChooseObjective(flying, role, AddState::Loose, AddState::Tanked), Objective::Guard);
        EXPECT_EQ(ChooseObjective(resumed, role, AddState::Loose, AddState::Loose), Objective::Guard);
    }
    EXPECT_EQ(ChooseObjective(flying, Assignment::OffTank, AddState::Tanked, AddState::Loose), Objective::Guard);
    EXPECT_EQ(ChooseObjective(landing, Assignment::OffTank, AddState::Tanked, AddState::Loose), Objective::Whelp);
    EXPECT_EQ(ChooseObjective(resumed, Assignment::MainTank, AddState::Tanked, AddState::Loose), Objective::Boss);
    EXPECT_TRUE(Fireball(18392, 0));
    EXPECT_TRUE(Fireball(68926, 1));
    EXPECT_FALSE(Fireball(18392, 1));
    EXPECT_TRUE(IgniteWeapon(68959, 0));
    EXPECT_TRUE(IgniteWeapon(68964, 1));
    EXPECT_FALSE(IgniteWeapon(68964, 0));
}

TEST(AutomaticThreatSupportTest, OnePrimaryPerFamilyAndTankDoesNotConsumeAnotherTanksAssignment)
{
    ThreatOpenerAssignments assignments;
    ASSERT_TRUE(assignments.Begin(OpenerContext(), true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken(OpenerContext(), 2)));
    EXPECT_TRUE(assignments.MayAssign(AbilityFamily::TricksOfTheTrade, 20));
    EXPECT_TRUE(assignments.MayAssign(AbilityFamily::Misdirection, 21));
}

TEST(AutomaticThreatSupportTest, RosterControlAndPlanChangesDoNotReplayAnUncertainCastInTheSamePull)
{
    ThreatOpenerAssignments assignments;
    auto context = OpenerContext();
    ASSERT_TRUE(assignments.Begin(context, true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    ++context.RosterRevision;
    ++context.WorldRosterRevision;
    ++context.ControlEpoch;
    ++context.PlanRevision;
    ASSERT_TRUE(assignments.Begin(context, true, 1100));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.Record(AbilityFamily::TricksOfTheTrade, 20, OpenerToken()));
}

TEST(AutomaticThreatSupportTest, CombatEndAndANewPullRetireOnlyTheOldOccurrence)
{
    ThreatOpenerAssignments assignments;
    auto context = OpenerContext();
    ASSERT_TRUE(assignments.Begin(context, true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    EXPECT_FALSE(assignments.Begin(context, false, 1100));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    ++context.PullEpoch;
    ASSERT_TRUE(assignments.Begin(context, true, 1200));
    EXPECT_TRUE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    EXPECT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken(context)));
}

TEST(AutomaticThreatSupportTest, MapIncarnationAndGroupIdentityDoNotReuseOldOccurrenceTokens)
{
    ThreatOpenerAssignments assignments;
    auto context = OpenerContext();
    ASSERT_TRUE(assignments.Begin(context, true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    ++context.MapIncarnation;
    ASSERT_TRUE(assignments.Begin(context, true, 1100));
    EXPECT_TRUE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken(context)));
    ++context.GroupGuid;
    ASSERT_TRUE(assignments.Begin(context, true, 1200));
    EXPECT_TRUE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
}

TEST(AutomaticThreatSupportTest, ExpiredOpenerWindowAndBackwardClockCannotOpenAnotherAssignment)
{
    ThreatOpenerAssignments assignments;
    ASSERT_TRUE(assignments.Begin(OpenerContext(), true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    EXPECT_FALSE(assignments.Begin(OpenerContext(), true, 999));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 20));
    EXPECT_FALSE(assignments.Begin(OpenerContext(), true, 6000));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::TricksOfTheTrade, 20));
}

TEST(AutomaticThreatSupportTest, UnknownHumanActorAndForeignFamilyCannotBecomeAnAutomaticAssignment)
{
    ThreatOpenerAssignments assignments;
    EXPECT_FALSE(assignments.Begin({}, true, 1000));
    ASSERT_TRUE(assignments.Begin(OpenerContext(), true, 1000));
    auto human = OpenerToken();
    human.Actor.AiEpoch = 0;
    EXPECT_FALSE(assignments.Record(AbilityFamily::Misdirection, 20, human));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::ManaTide, 20));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 0));
}

TEST(AutomaticThreatSupportTest, BoundedAssignmentCapacityDoesNotEvictAnExistingPrimary)
{
    ThreatOpenerAssignments assignments;
    ASSERT_TRUE(assignments.Begin(OpenerContext(), true, 1000));
    for (std::uint64_t target = 1; target <= ThreatOpenerAssignments::MaximumAssignments; ++target)
        ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, target, OpenerToken(OpenerContext(), target)));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::TricksOfTheTrade, 100));
    EXPECT_FALSE(assignments.Record(AbilityFamily::TricksOfTheTrade, 100, OpenerToken(OpenerContext(), 100)));
    EXPECT_FALSE(assignments.MayAssign(AbilityFamily::Misdirection, 1));
}

TEST(AutomaticThreatSupportTest, PullsRotateByFamilyButAnotherMapStartsFresh)
{
    ThreatOpenerAssignments assignments;
    auto context = OpenerContext();
    ASSERT_TRUE(assignments.Begin(context, true, 1000));
    ASSERT_TRUE(assignments.Record(AbilityFamily::Misdirection, 20, OpenerToken()));
    ASSERT_FALSE(assignments.Begin(context, false, 1100));
    ++context.PullEpoch;
    ASSERT_TRUE(assignments.Begin(context, true, 1200));
    EXPECT_TRUE(assignments.Rotation(AbilityFamily::Misdirection).Before(11, 10));
    EXPECT_TRUE(assignments.Rotation(AbilityFamily::TricksOfTheTrade).Before(10, 11));
    ++context.MapIncarnation;
    ASSERT_TRUE(assignments.Begin(context, true, 1300));
    EXPECT_TRUE(assignments.Rotation(AbilityFamily::Misdirection).Before(10, 11));
}

TEST(AutomaticThreatSupportTest, OnlyExactUntouchedExpiredAutomaticOpenersCanYieldToAnotherCaster)
{
    auto const family = AbilityFamily::TricksOfTheTrade;
    ThreatOpenerAssignments assignments;
    ASSERT_TRUE(assignments.Begin(OpenerContext(), true, 1000));
    ASSERT_TRUE(assignments.Record(family, 20, OpenerToken()));
    SupportTask task;
    task.Family = family;
    task.TargetGuid = 20;
    task.Token = OpenerToken();
    task.State = TaskState::Expired;
    task.Outcome = TaskOutcome::Failed;
    auto reconcile = [&]() { assignments.Reconcile(std::span<SupportTask const>(&task, 1)); };
    reconcile();
    EXPECT_FALSE(assignments.MayAssign(family, 20));
    task.OpenerEnemyGuid = 1234;
    task.PreparedIncarnation = 1;
    reconcile();
    EXPECT_FALSE(assignments.MayAssign(family, 20));
    task.PreparedIncarnation = 0;
    task.CastIncarnation = 1;
    reconcile();
    EXPECT_FALSE(assignments.MayAssign(family, 20));
    task.CastIncarnation = 0;
    task.Token = OpenerToken(OpenerContext(), 2);
    reconcile();
    EXPECT_FALSE(assignments.MayAssign(family, 20));
    task.Token = OpenerToken();
    reconcile();
    EXPECT_TRUE(assignments.MayAssign(family, 20));
    EXPECT_TRUE(assignments.Rotation(family).Before(11, 10));
}

TEST(AutomaticThreatSupportTest, CancelledOpenerRequiresVerifiedHumanTakeoverInTheSamePull)
{
    SupportTask task;
    task.Family = AbilityFamily::Misdirection;
    task.TargetGuid = 20;
    task.TargetSessionEpoch = 2;
    task.OpenerEnemyGuid = 1234;
    task.Token = OpenerToken();
    task.State = TaskState::Cancelled;
    task.Outcome = TaskOutcome::Failed;
    task.AssignmentRevoked = true;
    task.Reason = SupportReason::StaleContext;
    auto context = OpenerContext();
    std::uint64_t const humans[] = {10, 20};
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
    ++context.WorldRosterRevision;
    EXPECT_FALSE(ReleasableThreatOpener(task, context, {}));
    EXPECT_TRUE(ReleasableThreatOpener(task, context, humans));
    ++context.ControlEpoch;
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
    --context.ControlEpoch;
    ++context.PullEpoch;
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
    --context.PullEpoch;
    task.PreparedIncarnation = 1;
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
    task.PreparedIncarnation = 0;
    task.ObservedRecipients.push_back(20);
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
    task.ObservedRecipients.clear();
    task.AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_FALSE(ReleasableThreatOpener(task, context, humans));
}

class OpenerGroup : public Group
{
public:
    explicit OpenerGroup(std::span<Player* const> players)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(940080);
        m_leaderGuid = players.back()->GetGUID();
        for (auto* player : players)
        {
            MemberSlot slot;
            slot.guid = player->GetGUID();
            slot.group = slot.flags = 0;
            slot.roles = player == players.back() ? lfg::PLAYER_ROLE_TANK : lfg::PLAYER_ROLE_DAMAGE;
            m_memberSlots.push_back(slot);
        }
    }

    void AddSecondTank(Player& tank)
    {
        m_groupType = GROUPTYPE_RAID;
        MemberSlot slot;
        slot.guid = tank.GetGUID();
        slot.group = slot.flags = 0;
        slot.roles = lfg::PLAYER_ROLE_TANK;
        m_memberSlots.push_back(slot);
    }
};

class AutomaticThreatSupportNativeTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        _enabled = sPlayerbotAIConfig.Enabled;
        _support = sPlayerbotAIConfig.GroupSupportEnabled;
        sPlayerbotAIConfig.Enabled = sPlayerbotAIConfig.GroupSupportEnabled = true;
        AiObjectContext::BuildAllSharedContexts();
        ASSERT_FALSE(sCreatureModelDataStore.LookupEntry(Display));
        ASSERT_FALSE(sCreatureDisplayInfoStore.LookupEntry(Display));
        auto model = std::make_unique<CreatureModelDataEntry>();
        model->Id = Display;
        model->Scale = model->CollisionWidth = model->CollisionHeight = 1.0f;
        sCreatureModelDataStore.SetEntry(Display, model.release());
        auto display = std::make_unique<CreatureDisplayInfoEntry>();
        display->Displayid = display->ModelId = Display;
        display->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(Display, display.release());
        _display = true;
        for (std::uint32_t index = 0; index < 3; ++index)
        {
            auto* player = CreateTestPlayer(940080 + index);
            player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
            player->SetLevel(80);
            player->SetMaxHealth(1000);
            player->SetHealth(1000);
            player->SetMaxPower(POWER_MANA, 100);
            player->SetPower(POWER_MANA, 100);
            player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
            ObjectAccessor::AddObject<Player>(player);
            player->GetMapRef().link(GetTestMap(), player);
            _players.push_back(player);
            if (index < 2)
            {
                player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
                sPlayerbotsMgr.AddPlayerbotData(player, true);
                _ais.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
                ASSERT_TRUE(_ais.back());
            }
            else
                player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        }
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(34477));
        auto* info = SpellInfoBuilder()
                         .WithId(34477)
                         .WithEffect(0, SPELL_EFFECT_DUMMY)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        _range.RangeMax[0] = _range.RangeMax[1] = 100.0f;
        info->RangeEntry = &_range;
        info->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        info->RecoveryTime = 30000;
        sSpellMgr->SetSpellInfoForTest(34477, info);
        _spell = true;
        for (std::size_t index = 0; index < 2; ++index)
            ASSERT_TRUE(_players[index]->addSpell(34477, SPEC_MASK_ALL, true));
        _group = std::make_unique<OpenerGroup>(_players);
        for (auto* player : _players)
            player->SetGroup(_group.get(), 0);
        auto now = MonotonicNow();
        auto revision = GroupRosterStore::Instance().Ensure(_group->GetGUID().GetRawValue());
        GroupRosterSnapshot roster;
        roster.GroupGuid = _group->GetGUID().GetRawValue();
        roster.LeaderGuid = _players.back()->GetGUID().GetRawValue();
        for (std::size_t index = 0; index < _players.size(); ++index)
            roster.Members.push_back(
                {_players[index]->GetGUID().GetRawValue(), _players[index]->GetSession()->GetSessionEpoch(), 0, 0,
                 index < 2 ? RosterMemberKind::Bot : RosterMemberKind::Human,
                 static_cast<std::uint8_t>(index < 2 ? lfg::PLAYER_ROLE_DAMAGE : lfg::PLAYER_ROLE_TANK)});
        ASSERT_TRUE(GroupRosterStore::Instance().Publish(std::move(roster), revision, now));
        _enemy = CreateTestCreature(940083, 940083, TEST_FACTION_HOSTILE_TO_ALL);
        _enemy->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
        _enemy->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
        GetTestMap()->GetObjectsStore().Insert<Creature>(_enemy->GetGUID(), _enemy);
        ASSERT_TRUE(_enemy->Attack(_players.back(), true));
        for (std::size_t index = 0; index < 2; ++index)
        {
            ASSERT_TRUE(_players[index]->Attack(_enemy, true));
            ASSERT_TRUE(_players[index]->GetCombatManager().SetInCombatWith(_enemy));
        }
    }

    void TearDown() override
    {
        GroupSupportMgr::Instance().DestroyMap(GetTestMap());
        for (auto* player : _players)
        {
            player->AttackStop();
            player->GetCombatManager().EndAllCombat();
            player->SetGroup(nullptr);
        }
        if (_enemy)
            _enemy->AttackStop();
        _ais.clear();
        _group.reset();
        GroupRosterStore::Instance().Clear();
        if (_spell)
            sSpellMgr->SetSpellInfoForTest(34477, nullptr);
        sPlayerbotAIConfig.Enabled = _enabled;
        sPlayerbotAIConfig.GroupSupportEnabled = _support;
        PlayerbotOwnedFixture::TearDown();
        if (_display)
        {
            sCreatureDisplayInfoStore.SetEntry(Display, nullptr);
            sCreatureModelDataStore.SetEntry(Display, nullptr);
        }
    }

    std::vector<SupportTask> UpdateAndTasks()
    {
        GroupSupportMgr::Instance().UpdateMap(GetTestMap());
        auto ledger = _ais.front()->GetSupportState().Reservations();
        return ledger ? ledger->Snapshot() : std::vector<SupportTask>{};
    }

    static constexpr std::uint32_t Display = 940080;
    bool _enabled = false;
    bool _support = false;
    bool _display = false;
    bool _spell = false;
    SpellRangeEntry _range{};
    std::vector<Player*> _players;
    std::vector<std::unique_ptr<PlayerbotAI>> _ais;
    std::unique_ptr<OpenerGroup> _group;
    TestCreature* _enemy = nullptr;
};

TEST_F(AutomaticThreatSupportNativeTest, MapUpdateAssignsOneBotToTheActualHumanTankWithoutAHumanCast)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Family, AbilityFamily::Misdirection);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().TargetGuid, _players.back()->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().CastIncarnation, 0u);
    EXPECT_EQ(tasks.front().Outcome, TaskOutcome::Pending);
    EXPECT_TRUE(_ais.front()->GetSupportState().DueIntent());
    EXPECT_FALSE(_ais.back()->GetSupportState().DueIntent());
    EXPECT_EQ(UpdateAndTasks().size(), 1u);
}

TEST_F(AutomaticThreatSupportNativeTest, OrdinaryHunterStopsOnClientAttachmentEvenWithNoPendingOrder)
{
    _players.front()->AttackStop();
    _players[1]->AttackStop();
    ASSERT_TRUE(UpdateAndTasks().empty());
    auto& ai = *_ais.front();
    auto* tank = _players.back();
    ASSERT_TRUE(ai.GetSupportState().Reservations());
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 34477, tank));
    ASSERT_TRUE(ai.GetBot()->Attack(_enemy, true));
    ASSERT_TRUE(ai.GetBot()->GetCombatManager().HasPvECombat());
    auto ledger = ai.GetSupportState().Reservations();
    ai.GetSupportState().Unbind();
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 34477, tank));
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(ai, 34477));
    ASSERT_TRUE(ai.GetSupportState().Bind(ledger));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 34477, tank));
    ai.GetBot()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 34477, tank));
    EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(34477)), 0u);
}

TEST_F(AutomaticThreatSupportNativeTest, OrdinaryHunterYieldsToTheAssignedOpenerWithoutSpending)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& backup = *_ais[1];
    ASSERT_NE(tasks.front().Token.Actor.Guid, backup.GetBot()->GetGUID().GetRawValue());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, _players.back()));
    EXPECT_EQ(backup.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(34477)), 0u);
}

TEST_F(AutomaticThreatSupportNativeTest, ASecondHunterCannotPullTheSameEnemyBackToTheFormerTank)
{
    auto* former = _players.back();
    auto* current = CreateTestPlayer(940084);
    current->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    current->SetLevel(80);
    current->SetMaxHealth(1000);
    current->SetHealth(1000);
    current->SetUInt32Value(UNIT_FIELD_DISPLAYID, Display);
    current->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, Display);
    current->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ObjectAccessor::AddObject<Player>(current);
    current->GetMapRef().link(GetTestMap(), current);
    _players.push_back(current);
    _group->AddSecondTank(*current);
    current->SetGroup(_group.get(), 0);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    ASSERT_TRUE(_enemy->Attack(current, true));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    ASSERT_EQ(tasks.front().TargetGuid, current->GetGUID().GetRawValue());
    auto& backup = *_ais.back();
    ASSERT_NE(tasks.front().Token.Actor.Guid, backup.GetBot()->GetGUID().GetRawValue());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, current));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, former));
    current->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    ASSERT_EQ(_enemy->GetVictim(), current);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, former));
    current->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_TRUE(_enemy->Attack(former, true));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(backup, 34477, former));
    ASSERT_TRUE(_enemy->Attack(_players.front(), true));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(backup, 34477, former));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, _players.front()));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 34477, backup.GetBot()));
    EXPECT_EQ(backup.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(34477)), 0u);
}

TEST_F(AutomaticThreatSupportNativeTest, ARecipientOriginChangeInvalidatesTheQueuedCastBeforeRosterPublication)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& ai = *_ais.front();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    ASSERT_TRUE(cast.isUseful());
    _players.back()->GetSession()->SetSessionOrigin(SessionOrigin::Unknown);
    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(34477)), 0u);
    auto const* stored = ai.GetSupportState().Reservations()->Find(tasks.front().Token);
    ASSERT_TRUE(stored);
    EXPECT_EQ(stored->CastIncarnation, 0u);
}

TEST_F(AutomaticThreatSupportNativeTest, AssignedActionRefusesVictimChangeAndAnExistingRedirectWithoutSpending)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    ASSERT_EQ(tasks.front().OpenerEnemyGuid, _enemy->GetGUID().GetRawValue());
    auto& ai = *_ais.front();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    ASSERT_TRUE(cast.isUseful());
    ASSERT_TRUE(_enemy->Attack(_players[1], true));
    EXPECT_FALSE(cast.Execute(Event{}));
    ASSERT_TRUE(_enemy->Attack(_players.back(), true));
    ASSERT_TRUE(cast.isUseful());
    auto* bot = ai.GetBot();
    bot->GetThreatMgr().RegisterRedirectThreat(34477, _players[1]->GetGUID(), 100);
    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_TRUE(bot->GetThreatMgr().HasRedirects());
    bot->GetThreatMgr().UnregisterRedirectThreat(34477);
    EXPECT_TRUE(cast.isUseful());
    EXPECT_EQ(bot->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(34477)), 0u);
    EXPECT_EQ(ai.GetSupportState().Reservations()->Find(tasks.front().Token)->CastIncarnation, 0u);
}

TEST_F(AutomaticThreatSupportNativeTest, HumanTakingOverQueuedHunterLeavesOnlyTheBackupAssigned)
{
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& primary = tasks.front();
    ASSERT_EQ(primary.Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    GroupSupportMgr::Instance().UpdateMap(GetTestMap());
    auto ledger = _ais[1]->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    EXPECT_FALSE(ledger->Find(primary.Token));
    auto const* old = ledger->FindObservation(primary.Token);
    ASSERT_TRUE(old);
    EXPECT_EQ(old->State, TaskState::Cancelled);
    EXPECT_EQ(old->CastIncarnation, 0u);
    EXPECT_FALSE(_ais.front()->GetSupportState().DueIntent());
    auto retried = ledger->Snapshot();
    ASSERT_EQ(retried.size(), 2u);
    auto next = std::find_if(retried.begin(), retried.end(),
                             [](auto const& task) { return task.Outcome == TaskOutcome::Pending; });
    ASSERT_NE(next, retried.end());
    EXPECT_EQ(next->Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(next->TargetGuid, primary.TargetGuid);
    EXPECT_EQ(next->TargetSessionEpoch, primary.TargetSessionEpoch);
    EXPECT_EQ(next->OpenerEnemyGuid, primary.OpenerEnemyGuid);
    EXPECT_TRUE(_ais[1]->GetSupportState().DueIntent());
}

TEST_F(AutomaticThreatSupportNativeTest, ExpiredUnspentOpenerMovesToTheNextEligibleBot)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto ledger = _ais.front()->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    ledger->Expire(tasks.front().CastWindow.End);
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    auto retried = UpdateAndTasks();
    ASSERT_EQ(retried.size(), 2u);
    auto next = std::find_if(retried.begin(), retried.end(),
                             [](auto const& task) { return task.Outcome == TaskOutcome::Pending; });
    ASSERT_NE(next, retried.end());
    EXPECT_EQ(next->Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(next->TargetGuid, tasks.front().TargetGuid);
    EXPECT_EQ(next->OpenerEnemyGuid, tasks.front().OpenerEnemyGuid);
}

TEST_F(AutomaticThreatSupportNativeTest, PausedPrimaryUsesAnotherEligibleBotWithoutChangingTheHumanTank)
{
    ASSERT_TRUE(_ais.front()->GetSupportState().SetPaused(true));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().TargetGuid, _players.back()->GetGUID().GetRawValue());
    EXPECT_FALSE(_ais.front()->GetSupportState().DueIntent());
    EXPECT_TRUE(_ais.back()->GetSupportState().DueIntent());
}

TEST_F(AutomaticThreatSupportNativeTest, AnUnknownSessionCannotReceiveAutomaticThreatEvenWithATankRole)
{
    _players.back()->GetSession()->SetSessionOrigin(SessionOrigin::Unknown);
    auto now = MonotonicNow();
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), now));
    auto roster = GroupRosterStore::Instance().Snapshot(_group->GetGUID().GetRawValue(), now);
    ASSERT_TRUE(roster);
    ASSERT_EQ(roster->Members.back().Kind, RosterMemberKind::Unknown);
    ASSERT_EQ(roster->Members.back().Roles, lfg::PLAYER_ROLE_TANK);
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticThreatSupportNativeTest, AClientSessionWithAnAiIsNeverSelectedAsTheAutomaticCaster)
{
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto now = MonotonicNow();
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), now));
    auto roster = GroupRosterStore::Instance().Snapshot(_group->GetGUID().GetRawValue(), now);
    ASSERT_TRUE(roster);
    ASSERT_EQ(roster->Members.front().Kind, RosterMemberKind::Human);
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_FALSE(_ais.front()->GetSupportState().DueIntent());
}

TEST_F(AutomaticThreatSupportNativeTest, TheCurrentVictimIsNotGuessedToBeATankWithoutAnAssignedRole)
{
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    for (auto& member : roster->Members)
        if (member.Kind == RosterMemberKind::Human)
            member.Roles = lfg::PLAYER_ROLE_HEALER;
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticThreatSupportNativeTest, AQueuedAssignmentCannotCastAfterClientAttachmentBeforeRosterPublication)
{
    ASSERT_EQ(UpdateAndTasks().size(), 1u);
    auto& ai = *_ais.front();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    EXPECT_FALSE(SupportExecutionPolicy::CheckScope(ai).Allowed);
    SupportRequest request{AbilityFamily::Misdirection,
                           _players.back()->GetGUID().GetRawValue(),
                           {},
                           {MonotonicNow(), MonotonicNow() + 1500},
                           {MonotonicNow(), MonotonicNow() + 20000},
                           {}};
    EXPECT_FALSE(GroupSupportMgr::Instance().Schedule(ai, request).Decision.Allowed);
}

TEST_F(AutomaticThreatSupportNativeTest, AnUnregisteredBossTriggerCannotScheduleOrReserveAnotherCooldown)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& ai = *_ais.back();
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto before = ledger->Snapshot();
    PveAuthoritySource authority;
    auto now = MonotonicNow();
    SupportRequest request{AbilityFamily::Misdirection,
                           _players.back()->GetGUID().GetRawValue(),
                           {},
                           {now, now + 1500},
                           {now, now + 10000},
                           {}};
    request.Trigger = {_enemy->GetGUID().GetRawValue(), 1, authority.Capture()};
    auto result = GroupSupportMgr::Instance().Schedule(ai, request);
    EXPECT_FALSE(result.Decision.Allowed);
    EXPECT_EQ(result.Decision.Reason, SupportReason::StaleContext);
    EXPECT_EQ(ledger->Snapshot().size(), before.size());
}

TEST_F(AutomaticThreatSupportNativeTest, PreparedNativeAdmissionRechecksTheRegisteredSourceNotOnlyItsAtomicWitness)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& ai = *_ais.front();
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto task = tasks.front();
    auto intent = std::make_shared<ExecutionIntent>(*ai.GetSupportState().DueIntent());
    PveAuthoritySource authority;
    task.Trigger = {_enemy->GetGUID().GetRawValue(), 1, authority.Capture()};
    // Replace unsent work with a fresh task and a foreign source witness; preserve the cancelled task's receipt.
    ledger->SetContext({});
    ledger->SetContext(task.Token.Context);
    ++task.Token.Id;
    intent->Token = task.Token;
    ASSERT_TRUE(ledger->Reserve(task, MonotonicNow()).Allowed);
    ASSERT_TRUE(
        ledger
            ->CheckIntent(*intent, ai.GetSupportState().Identity(), ai.GetSupportState().ControlEpoch(), MonotonicNow())
            .Allowed);
    SupportExecutionScope scope(ai.GetSupportState(), intent);
    EXPECT_FALSE(SupportExecutionPolicy::CheckScope(ai).Allowed);
}

TEST_F(AutomaticThreatSupportNativeTest, MultipleSelectedLfgRolesDoNotAssignThreatTransferToAnUnknownHumanRole)
{
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    roster->Members.back().Roles = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_DAMAGE;
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticThreatSupportNativeTest, AnExplicitMainTankAssignmentResolvesMultipleSelectedLfgRoles)
{
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    roster->Members.back().Roles = lfg::PLAYER_ROLE_TANK | lfg::PLAYER_ROLE_DAMAGE;
    roster->Members.back().Flags |= MEMBER_FLAG_MAINTANK;
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().TargetGuid, _players.back()->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().Family, AbilityFamily::Misdirection);
}

class AutomaticTricksSupportNativeTest : public AutomaticThreatSupportNativeTest
{
protected:
    void SetUp() override
    {
        AutomaticThreatSupportNativeTest::SetUp();
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(57934));
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(57933));
        auto* root = SpellInfoBuilder()
                         .WithId(57934)
                         .WithEffect(0, SPELL_EFFECT_DUMMY)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                         .Build();
        root->RangeEntry = &_range;
        root->ExplicitTargetMask = TARGET_FLAG_UNIT_ALLY;
        root->RecoveryTime = 30000;
        auto* buff = SpellInfoBuilder().WithId(57933).WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY).Build();
        _duration.Duration[0] = _duration.Duration[2] = 6000;
        buff->DurationEntry = &_duration;
        sSpellMgr->SetSpellInfoForTest(57934, root);
        sSpellMgr->SetSpellInfoForTest(57933, buff);
        _registered = true;
        for (auto const& ai : _ais)
        {
            ai->GetBot()->removeSpell(34477, SPEC_MASK_ALL, false);
            ASSERT_TRUE(ai->GetBot()->addSpell(57934, SPEC_MASK_ALL, true));
        }
        _players[1]->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    }

    void TearDown() override
    {
        if (_registered)
            _players.back()->RemoveAurasDueToSpell(57933);

        AutomaticThreatSupportNativeTest::TearDown();
        if (_registered)
        {
            sSpellMgr->SetSpellInfoForTest(57934, nullptr);
            sSpellMgr->SetSpellInfoForTest(57933, nullptr);
        }
    }

    SpellDurationEntry _duration{};
    bool _registered = false;
};

TEST_F(AutomaticTricksSupportNativeTest, LoneRogueCanReassignUnusedTricksAfterHumanTankSwap)
{
    _group->SetLfgRoles(_players[1]->GetGUID(), lfg::PLAYER_ROLE_TANK);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& first = tasks.front();
    ASSERT_EQ(first.Family, AbilityFamily::TricksOfTheTrade);
    ASSERT_EQ(first.TargetGuid, _players.back()->GetGUID().GetRawValue());
    auto ledger = _ais.front()->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    ResourceKey const cooldown{first.Token.Actor.Guid, ResourceKind::SpellCooldown, 57934, 0};
    ASSERT_TRUE(ledger->HasResource(cooldown));
    ASSERT_TRUE(_enemy->Attack(_players[1], true));
    ledger->Expire(first.CastWindow.End);
    EXPECT_FALSE(ledger->HasResource(cooldown));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    auto retried = UpdateAndTasks();
    ASSERT_EQ(retried.size(), 2u);
    auto next = std::find_if(retried.begin(), retried.end(),
                             [](auto const& task) { return task.Outcome == TaskOutcome::Pending; });
    ASSERT_NE(next, retried.end());
    EXPECT_EQ(next->Token.Actor.Guid, first.Token.Actor.Guid);
    EXPECT_EQ(next->TargetGuid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(next->TargetSessionEpoch, _players[1]->GetSession()->GetSessionEpoch());
    EXPECT_EQ(next->OpenerEnemyGuid, first.OpenerEnemyGuid);
    EXPECT_TRUE(ledger->HasResource(cooldown));
    EXPECT_EQ(_players.front()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(57934)), 0u);
}

TEST_F(AutomaticTricksSupportNativeTest, OrdinaryTricksHonorsHumanSwapOnlyUnderGroupSupport)
{
    auto* former = _players.back();
    auto* current = _players[1];
    _group->SetLfgRoles(current->GetGUID(), lfg::PLAYER_ROLE_TANK);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    auto& ai = *_ais.front();
    ai.GetBot()->AttackStop();
    ASSERT_TRUE(UpdateAndTasks().empty());
    ASSERT_TRUE(ai.GetBot()->Attack(_enemy, true));
    ASSERT_TRUE(_enemy->Attack(current, true));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 57934, former));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 57934, current));
    current->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 57934, current));
    ASSERT_EQ(_enemy->GetVictim(), current);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 57934, former));
    current->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 57934, current));
    sPlayerbotAIConfig.GroupSupportEnabled = false;
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 57934, former));
    EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(57934)), 0u);
}

TEST_F(AutomaticTricksSupportNativeTest, OrdinaryRogueStopsOnClientAttachmentEvenWithNoPendingOrder)
{
    _players.front()->AttackStop();
    ASSERT_TRUE(UpdateAndTasks().empty());
    auto& ai = *_ais.front();
    auto* tank = _players.back();
    ASSERT_TRUE(ai.GetSupportState().Reservations());
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 57934, tank));
    ASSERT_TRUE(ai.GetBot()->Attack(_enemy, true));
    ASSERT_TRUE(ai.GetBot()->GetCombatManager().HasPvECombat());
    auto ledger = ai.GetSupportState().Reservations();
    ai.GetSupportState().Unbind();
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 57934, tank));
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(ai, 57934));
    ASSERT_TRUE(ai.GetSupportState().Bind(ledger));
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 57934, tank));
    ai.GetBot()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 57934, tank));
    EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(57934)), 0u);
}

TEST_F(AutomaticTricksSupportNativeTest, HumanRecipientBuffSuppressesOnlyTricksBeforeAndAfterQueueing)
{
    auto* tank = _players.back();
    auto* human = _players[1];
    ASSERT_TRUE(human->AddAura(57933, tank));
    EXPECT_TRUE(UpdateAndTasks().empty());
    EXPECT_TRUE(ThreatOpenerAvailable(*_players.front(), *tank, AbilityFamily::Misdirection));
    tank->RemoveAurasDueToSpell(57933);
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    ASSERT_EQ(tasks.front().Family, AbilityFamily::TricksOfTheTrade);
    ASSERT_EQ(tasks.front().Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    auto& ai = *_ais.front();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    ASSERT_TRUE(cast.isUseful());
    ASSERT_TRUE(human->AddAura(57933, tank));
    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_TRUE(tank->HasAura(57933, human->GetGUID()));
    EXPECT_FALSE(_ais[1]->GetSupportState().DueIntent());
    EXPECT_EQ(ai.GetSupportState().Reservations()->Find(tasks.front().Token)->CastIncarnation, 0u);
}

class AutomaticRebirthNativeTest : public AutomaticThreatSupportNativeTest
{
protected:
    void SetUp() override
    {
        AutomaticThreatSupportNativeTest::SetUp();
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(20484));
        _rebirth = SpellInfoBuilder()
                       .WithId(20484)
                       .WithEffect(0, SPELL_EFFECT_RESURRECT_NEW)
                       .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ALLY)
                       .Build();
        _rebirth->RecoveryTime = 600000;
        _rebirth->RangeEntry = &_range;
        _timing.CastTime = 2000;
        _rebirth->CastTimeEntry = &_timing;
        sSpellMgr->SetSpellInfoForTest(20484, _rebirth);
        for (auto const& ai : _ais)
            ASSERT_TRUE(ai->GetBot()->addSpell(20484, SPEC_MASK_ALL, true));

        _players.back()->Unit::setDeathState(DeathState::Corpse);
        ASSERT_TRUE(IsRebirthCorpse(*_players.back()));
    }

    void TearDown() override
    {
        AutomaticThreatSupportNativeTest::TearDown();
        if (_rebirth)
            sSpellMgr->SetSpellInfoForTest(20484, nullptr);
    }

    SpellCastTimesEntry _timing{};
    SpellInfo* _rebirth = nullptr;
};

TEST_F(AutomaticRebirthNativeTest, OneHumanCorpseIsReservedAcrossBothDruidsAndReleaseVetoesThePreparedCast)
{
    auto* target = _players.back();
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& task = tasks.front();
    ASSERT_EQ(task.Family, AbilityFamily::Rebirth);
    ASSERT_EQ(task.TargetGuid, target->GetGUID().GetRawValue());
    ASSERT_EQ(task.Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    auto& ai = *_ais.front();
    auto ledger = ai.GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    EXPECT_TRUE(ledger->HasResource({0, ResourceKind::TargetAura, 48477, task.TargetGuid}));
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ais.back(), 20484, target));
    SupportRequest duplicate;
    duplicate.Family = task.Family;
    duplicate.TargetGuid = task.TargetGuid;
    duplicate.CastWindow = task.CastWindow;
    duplicate.EffectWindow = task.EffectWindow;
    EXPECT_FALSE(GroupSupportMgr::Instance().Schedule(*_ais.back(), duplicate).Decision.Allowed);
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 20484, target));
    ASSERT_TRUE(ledger->RecordPreparation(task.Token, 123, MonotonicNow()));
    auto roster = GroupRosterStore::Instance().Snapshot(task.Token.Context.GroupGuid, MonotonicNow());
    ASSERT_TRUE(roster);
    auto const* prepared = ledger->Find(task.Token);
    ASSERT_TRUE(prepared);
    ASSERT_TRUE(IsCurrentRebirth(ai, *prepared, *roster));
    target->SetPlayerFlag(PLAYER_FLAGS_GHOST);
    EXPECT_FALSE(IsCurrentRebirth(ai, *prepared, *roster));
    target->RemovePlayerFlag(PLAYER_FLAGS_GHOST);
    target->setResurrectRequestData(_players[1]->GetGUID(), target->GetMapId(), 0, 0, 0, 100, 25);
    EXPECT_FALSE(IsCurrentRebirth(ai, *prepared, *roster));
    EXPECT_TRUE(target->isResurrectRequestedBy(_players[1]->GetGUID()));
    EXPECT_EQ(ledger->Find(task.Token)->CastIncarnation, 0u);
    EXPECT_FALSE(target->IsAlive());
    target->clearResurrectRequestData();
}

TEST_F(AutomaticRebirthNativeTest, MissingSeedAndCooldownUseTheRealInventoryAndAnotherEligibleCaster)
{
    _rebirth->Reagent[0] = 17034;
    _rebirth->ReagentCount[0] = 1;
    ASSERT_TRUE(UpdateAndTasks().empty());
    _rebirth->ReagentCount[0] = 0;
    _players.front()->GetSpellHistory()->AddCooldown(20484, 0, std::chrono::seconds(60));
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    _rebirth->ReagentCount[0] = 1;
    auto& ai = *_ais.back();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 20484, _players.back()));
}

TEST_F(AutomaticRebirthNativeTest, ADeclinedHumanOfferDoesNotTriggerAnotherAutomaticOfferForTheSameDeath)
{
    auto* target = _players.back();
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    target->setResurrectRequestData(_players.front()->GetGUID(), target->GetMapId(), 0, 0, 0, 100, 25);
    EXPECT_TRUE(UpdateAndTasks().empty());
    EXPECT_TRUE(target->isResurrectRequestedBy(_players.front()->GetGUID()));
    target->clearResurrectRequestData();
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    EXPECT_TRUE(UpdateAndTasks().empty());
    EXPECT_FALSE(target->IsAlive());
}

TEST_F(AutomaticRebirthNativeTest, WhenOnlyOneCasterRemainsTheTankPrecedesADamageDealer)
{
    _players[1]->Unit::setDeathState(DeathState::Corpse);
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().TargetGuid, _players.back()->GetGUID().GetRawValue());
}

TEST(AutomaticThreatSupportTest, HopeRanksByFractionAndCannotPromoteAFourthHealer)
{
    std::vector<HopeCandidate> members{{10, 40, 100, true, false},
                                       {20, 50, 200, false, false},
                                       {30, 30, 100, false, false},
                                       {40, 10, 100, false, false}};
    EXPECT_TRUE(HopeRecipients(members, 50).empty());
    members[1].Healer = true;
    EXPECT_EQ(HopeRecipients(members, 50), (std::vector<std::uint64_t>{20, 30, 40}));
    members[2].Covered = true;
    EXPECT_TRUE(HopeRecipients(members, 50).empty());
}

TEST(AutomaticThreatSupportTest, HopeDoesNotGuessGridOrderAtTheThirdPlaceTie)
{
    std::vector<HopeCandidate> members{{10, 20, 100, true, false},
                                       {20, 50, 100, false, false},
                                       {30, 10, 100, false, false},
                                       {40, 100, 200, true, false}};
    EXPECT_EQ(HopeRecipients(members, 50), (std::vector<std::uint64_t>{10, 30}));
    members[0].Mana = 50;
    EXPECT_TRUE(HopeRecipients(members, 50).empty());
    members[0].Maximum = 0;
    EXPECT_TRUE(HopeRecipients(members, 50).empty());
}

class AutomaticHealingChannelNativeTest : public AutomaticThreatSupportNativeTest
{
protected:
    void SetUp() override
    {
        AutomaticThreatSupportNativeTest::SetUp();
        _critical = sPlayerbotAIConfig.CriticalHealth;
        _medium = sPlayerbotAIConfig.MediumHealth;
        sPlayerbotAIConfig.CriticalHealth = 25;
        sPlayerbotAIConfig.MediumHealth = 65;
        _duration.Duration[0] = _duration.Duration[1] = _duration.Duration[2] = 8000;
        for (auto* p : _players)
        {
            p->SetUnitFlag(UNIT_FLAG_PLAYER_CONTROLLED);
            p->SetPhaseMask(1, false);
            p->Relocate(0.0f, 0.0f, 0.0f);
            p->setPowerType(POWER_MANA);
            p->SetPower(POWER_MANA, 100);
            ASSERT_TRUE(p->GetCombatManager().SetInCombatWith(_enemy));
        }
        for (auto const& ai : _ais)
        {
            ai->GetBot()->removeSpell(34477, SPEC_MASK_ALL, false);
            _group->SetLfgRoles(ai->GetBot()->GetGUID(), lfg::PLAYER_ROLE_HEALER);
        }
        ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
        _players[1]->SetHealth(550);
        _players.back()->SetHealth(450);
    }

    void Teach(uint32 rootId, uint32 pulseId)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(rootId));
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(pulseId));
        auto* root = SpellInfoBuilder()
                         .WithId(rootId)
                         .WithAttributesEx(SPELL_ATTR1_IS_CHANNELED)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_PERIODIC_TRIGGER_SPELL)
                         .WithEffectTriggerSpell(0, pulseId)
                         .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                         .Build();
        root->DurationEntry = &_duration;
        root->Effects[0].Amplitude = 2000;
        root->RecoveryTime = 480000;
        auto* pulse = SpellInfoBuilder().WithId(pulseId).WithEffect(0, SPELL_EFFECT_HEAL).Build();
        _radius.RadiusMin = _radius.RadiusMax = rootId == 64843 ? 40.0f : 30.0f;
        pulse->Effects[0].RadiusEntry = &_radius;
        sSpellMgr->SetSpellInfoForTest(rootId, root);
        sSpellMgr->SetSpellInfoForTest(pulseId, pulse);
        _root = rootId;
        _pulse = pulseId;
        for (auto const& ai : _ais)
            ASSERT_TRUE(ai->GetBot()->addSpell(rootId, SPEC_MASK_ALL, true));
    }

    void TearDown() override
    {
        sPlayerbotAIConfig.CriticalHealth = _critical;
        sPlayerbotAIConfig.MediumHealth = _medium;
        AutomaticThreatSupportNativeTest::TearDown();
        if (_root)
        {
            sSpellMgr->SetSpellInfoForTest(_root, nullptr);
            sSpellMgr->SetSpellInfoForTest(_pulse, nullptr);
        }
    }

    SpellDurationEntry _duration{};
    SpellRadiusEntry _radius{};
    uint32 _critical = 0;
    uint32 _medium = 0;
    uint32 _root = 0;
    uint32 _pulse = 0;
};

class AutomaticHopeNativeTest : public AutomaticHealingChannelNativeTest
{
protected:
    void SetUp() override
    {
        _mana = sPlayerbotAIConfig.MediumMana;
        ASSERT_NO_FATAL_FAILURE(AutomaticHealingChannelNativeTest::SetUp());
        sPlayerbotAIConfig.MediumMana = 45;
        for (auto* p : _players)
            p->SetFullHealth();
        _players.front()->SetPower(POWER_MANA, 30);
        _players.back()->SetPower(POWER_MANA, 20);
        ASSERT_NO_FATAL_FAILURE(Teach(64901, 64904));
        auto* pulse = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(64904));
        pulse->Effects[0].Effect = SPELL_EFFECT_ENERGIZE_PCT;
        pulse->Effects[0].MiscValue = POWER_MANA;
        pulse->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_SRC_CASTER);
        pulse->Effects[0].TargetB = SpellImplicitTargetInfo(TARGET_UNIT_SRC_AREA_ALLY);
        _radius.RadiusMin = _radius.RadiusMax = 40.0f;
    }

    void TearDown() override
    {
        sPlayerbotAIConfig.MediumMana = _mana;
        if (_innervate)
            _players.front()->RemoveAurasDueToSpell(29166);
        AutomaticHealingChannelNativeTest::TearDown();
        if (_innervate)
            sSpellMgr->SetSpellInfoForTest(29166, nullptr);
    }

    void RefusesStaleOrder()
    {
        auto& ai = *_ais.front();
        auto due = ai.GetSupportState().DueIntent();
        ASSERT_TRUE(due);
        SupportExecutionScope scope(ai.GetSupportState(), due);
        AssignedSupportCastAction cast(&ai);
        EXPECT_FALSE(cast.Execute(Event{}));
        EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(64901)), 0u);
        EXPECT_EQ(ai.GetBot()->GetCurrentSpell(CURRENT_CHANNELED_SPELL), nullptr);
    }

    bool _innervate = false;
    uint32 _mana = 0;
};

TEST_F(AutomaticHopeNativeTest, OnePriestNamesTheHealerAndHumanAndRechecksRecovery)
{
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& task = tasks.front();
    EXPECT_EQ(task.Family, AbilityFamily::HymnOfHope);
    EXPECT_EQ(task.Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    EXPECT_EQ(task.MinimumRecipients, 2u);
    EXPECT_EQ(task.MinimumPulses, 1u);
    EXPECT_EQ(task.RecipientEvidence, EVIDENCE_ELIGIBLE_COVERAGE | EVIDENCE_RECIPIENTS);
    EXPECT_EQ(task.Recipients, (std::vector<std::uint64_t>{_players.front()->GetGUID().GetRawValue(),
                                                           _players.back()->GetGUID().GetRawValue()}));
    EXPECT_FALSE(_ais.back()->GetSupportState().DueIntent());
    ASSERT_TRUE(_ais.front()->GetSupportState().DueIntent());
    {
        auto& ai = *_ais.front();
        SupportExecutionScope scope(ai.GetSupportState(), ai.GetSupportState().DueIntent());
        EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 64901, ai.GetBot()));
    }
    _players.back()->SetPower(POWER_MANA, 100);
    RefusesStaleOrder();
}

TEST_F(AutomaticHopeNativeTest, AHumanInnervateAfterPlanningSupersedesThePendingChannel)
{
    ASSERT_EQ(UpdateAndTasks().size(), 1u);
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(29166));
    auto* buff = SpellInfoBuilder().WithId(29166).WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY).Build();
    buff->DurationEntry = &_duration;
    sSpellMgr->SetSpellInfoForTest(29166, buff);
    _innervate = true;
    ASSERT_TRUE(_players.back()->AddAura(29166, _players.front()));
    RefusesStaleOrder();
}

TEST_F(AutomaticHopeNativeTest, ASecondPriestCanChannelForTheHumanHealer)
{
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    _group->SetLfgRoles(_players.back()->GetGUID(), lfg::PLAYER_ROLE_HEALER);
    _players.back()->SetPower(POWER_MANA, 100);
    _players[1]->SetPower(POWER_MANA, 20);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    GroupSupportMgr::Instance().UpdateMap(GetTestMap());
    auto ledger = _ais[1]->GetSupportState().Reservations();
    ASSERT_TRUE(ledger);
    auto tasks = ledger->Snapshot();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().Family, AbilityFamily::HymnOfHope);
    EXPECT_FALSE(_ais.front()->GetSupportState().DueIntent());
}

TEST_F(AutomaticHopeNativeTest, CriticalHealthOverridesQueuedManaPressure)
{
    ASSERT_EQ(UpdateAndTasks().size(), 1u);
    _players[1]->SetHealth(250);
    RefusesStaleOrder();
}

TEST_F(AutomaticHopeNativeTest, CannotLeaveTheGroupWithoutAnotherAvailableHealer)
{
    _players[1]->SetPower(POWER_MANA, 45);
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticHopeNativeTest, NonRaidPulseCannotAuthorizeTheChannel)
{
    auto* pulse = const_cast<SpellInfo*>(sSpellMgr->GetSpellInfo(64904));
    pulse->Effects[0].TargetB = SpellImplicitTargetInfo(TARGET_UNIT_TARGET_ALLY);
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticHopeNativeTest, AHumanChangingPowerTypeInvalidatesTheOrder)
{
    ASSERT_EQ(UpdateAndTasks().size(), 1u);
    _players.back()->setPowerType(POWER_ENERGY);
    RefusesStaleOrder();
}

TEST_F(AutomaticHopeNativeTest, PublicScheduleIsStillAnExplicitSingleRecipientRequest)
{
    _players.back()->SetPower(POWER_MANA, 100);
    ASSERT_TRUE(UpdateAndTasks().empty());
    SupportRequest request;
    auto now = MonotonicNow();
    request.Family = AbilityFamily::HymnOfHope;
    request.TargetGuid = _players.front()->GetGUID().GetRawValue();
    request.Recipients = {request.TargetGuid};
    request.CastWindow = {now, now + 1500};
    request.EffectWindow = {now, now + 13000};
    auto result = GroupSupportMgr::Instance().Schedule(*_ais.front(), request);
    ASSERT_TRUE(result.Decision.Allowed);
    auto const* stored = _ais.front()->GetSupportState().Reservations()->Find(result.Token);
    ASSERT_TRUE(stored);
    EXPECT_EQ(stored->MinimumRecipients, 1u);
}

TEST_F(AutomaticHealingChannelNativeTest, NamesTheHumanAndBotOnceAndRechecksRecoveryBeforeCast)
{
    ASSERT_NO_FATAL_FAILURE(Teach(64843, 64844));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& task = tasks.front();
    EXPECT_EQ(task.Family, AbilityFamily::DivineHymn);
    EXPECT_EQ(task.Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    EXPECT_EQ(task.TargetGuid, task.Token.Actor.Guid);
    EXPECT_EQ(task.MinimumRecipients, 2u);
    ASSERT_EQ(task.Recipients.size(), 2u);
    EXPECT_EQ(task.Recipients[0], _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(task.Recipients[1], _players.back()->GetGUID().GetRawValue());
    EXPECT_FALSE(_ais.back()->GetSupportState().DueIntent());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(*_ais.back(), 64843, _players[1]));
    auto& ai = *_ais.front();
    auto due = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(due);
    SupportExecutionScope scope(ai.GetSupportState(), due);
    AssignedSupportCastAction cast(&ai);
    ASSERT_TRUE(cast.isUseful());
    _players.back()->SetHealth(1000);
    EXPECT_FALSE(cast.Execute(Event{}));
    EXPECT_EQ(ai.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(64843)), 0u);
}

TEST_F(AutomaticHealingChannelNativeTest, OnlyTheHealerInTheWoundedPartyGetsTranquility)
{
    ASSERT_NO_FATAL_FAILURE(Teach(48447, 48445));
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    roster->Raid = true;
    roster->Members.front().Subgroup = 1;
    _players.front()->GetGroupRef().setSubGroup(1);
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    auto tasks = UpdateAndTasks();
    _players.front()->GetGroupRef().setSubGroup(0);
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().Family, AbilityFamily::Tranquility);
    EXPECT_EQ(tasks.front().Recipients.size(), 2u);
}

TEST_F(AutomaticHealingChannelNativeTest, AClientTakingOverTheFirstHealerLeavesOnlyTheBotEligible)
{
    ASSERT_NO_FATAL_FAILURE(Teach(64843, 64844));
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    ASSERT_TRUE(PublishWorldGroupRoster(_group.get(), MonotonicNow()));
    auto tasks = UpdateAndTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_FALSE(_ais.front()->GetSupportState().DueIntent());
}

TEST_F(AutomaticHealingChannelNativeTest, CriticalHealthLeavesHealersFreeForRescue)
{
    ASSERT_NO_FATAL_FAILURE(Teach(64843, 64844));
    _players.front()->SetHealth(250);
    EXPECT_TRUE(UpdateAndTasks().empty());
}

TEST_F(AutomaticHealingChannelNativeTest, PublicScheduleRetainsItsOwnRecipientAndAdmissionPolicy)
{
    ASSERT_NO_FATAL_FAILURE(Teach(64843, 64844));
    _players.back()->SetHealth(1000);
    ASSERT_TRUE(UpdateAndTasks().empty());
    SupportRequest request;
    auto now = MonotonicNow();
    request.Family = AbilityFamily::DivineHymn;
    request.TargetGuid = _players.front()->GetGUID().GetRawValue();
    request.Recipients = {_players[1]->GetGUID().GetRawValue()};
    request.CastWindow = {now, now + 1500};
    request.EffectWindow = {now, now + 12000};
    auto result = GroupSupportMgr::Instance().Schedule(*_ais.front(), request);
    ASSERT_TRUE(result.Decision.Allowed);
    auto const* stored = _ais.front()->GetSupportState().Reservations()->Find(result.Token);
    ASSERT_TRUE(stored);
    EXPECT_EQ(stored->MinimumRecipients, 1u);
}

class AutomaticManaSupportNativeTest : public AutomaticThreatSupportNativeTest
{
protected:
    void SetUp() override
    {
        AutomaticThreatSupportNativeTest::SetUp();
        _medium = sPlayerbotAIConfig.MediumMana;
        _high = sPlayerbotAIConfig.HighMana;
        sPlayerbotAIConfig.MediumMana = 40;
        sPlayerbotAIConfig.HighMana = 80;
        ASSERT_FALSE(sSummonPropertiesStore.LookupEntry(Properties));
        auto properties = std::make_unique<SummonPropertiesEntry>();
        properties->Type = SUMMON_TYPE_TOTEM;
        properties->Slot = SUMMON_SLOT_TOTEM_WATER;
        sSummonPropertiesStore.SetEntry(Properties, properties.release());
        _properties = true;
        _duration.Duration[0] = _duration.Duration[1] = _duration.Duration[2] = 13000;
        auto* root = SpellInfoBuilder()
                         .WithId(16190)
                         .WithEffect(0, SPELL_EFFECT_SUMMON)
                         .WithEffectImplicitTargets(0, TARGET_DEST_CASTER_BACK_RIGHT)
                         .Build();
        root->Effects[0].MiscValueB = Properties;
        root->DurationEntry = &_duration;
        root->RecoveryTime = 300000;
        RegisterManaSpell(root);
        _radius.RadiusMin = _radius.RadiusMax = 30.0f;
        auto* outer = SpellInfoBuilder().WithId(39610).WithEffect(0, SPELL_EFFECT_DUMMY).Build();
        outer->Effects[0].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_CASTER_AREA_PARTY);
        outer->Effects[0].RadiusEntry = &_radius;
        RegisterManaSpell(outer);
        auto* inner = SpellInfoBuilder()
                          .WithId(39609)
                          .WithEffect(0, SPELL_EFFECT_ENERGIZE)
                          .WithEffectMiscValue(0, POWER_MANA)
                          .Build();
        RegisterManaSpell(inner);
        for (auto* player : _players)
        {
            player->setPowerType(POWER_MANA);
            player->SetMaxPower(POWER_MANA, 100);
            player->SetPower(POWER_MANA, 30);
            ASSERT_TRUE(player->GetCombatManager().SetInCombatWith(_enemy));
        }
        for (auto const& ai : _ais)
            ASSERT_TRUE(ai->GetBot()->addSpell(16190, SPEC_MASK_ALL, true));
        auto& store = GroupRosterStore::Instance();
        auto guid = _group->GetGUID().GetRawValue();
        auto now = MonotonicNow();
        auto roster = store.Snapshot(guid, now);
        ASSERT_TRUE(roster);
        roster->Members.back().Roles = lfg::PLAYER_ROLE_HEALER;
        store.MarkDirty(guid);
        ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    }

    void RegisterManaSpell(SpellInfo* info)
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(info->Id));
        sSpellMgr->SetSpellInfoForTest(info->Id, info);
        _manaSpells.push_back(info->Id);
    }

    std::vector<SupportTask> ManaTasks()
    {
        auto tasks = UpdateAndTasks();
        std::erase_if(tasks, [](auto const& task) { return task.Family != AbilityFamily::ManaTide; });
        return tasks;
    }

    void TearDown() override
    {
        sPlayerbotAIConfig.MediumMana = _medium;
        sPlayerbotAIConfig.HighMana = _high;
        AutomaticThreatSupportNativeTest::TearDown();
        for (auto spell : _manaSpells)
            sSpellMgr->SetSpellInfoForTest(spell, nullptr);
        if (_properties)
            sSummonPropertiesStore.SetEntry(Properties, nullptr);
    }

    static constexpr std::uint32_t Properties = 940085;
    std::uint32_t _medium = 0;
    std::uint32_t _high = 0;
    bool _properties = false;
    SpellDurationEntry _duration{};
    SpellRadiusEntry _radius{};
    std::vector<std::uint32_t> _manaSpells;
};

TEST_F(AutomaticManaSupportNativeTest, NativeEnemyCastSelectsOnlyOneBotAndRejectsLateActionsAfterCancellation)
{
    _players.back()->SetPower(POWER_MANA, 100);
    ASSERT_TRUE(UpdateAndTasks().empty());
    ASSERT_TRUE(_ais.front()->GetSupportState().Reservations());
    auto* interrupt = SpellInfoBuilder()
                          .WithId(2139)
                          .WithEffect(0, SPELL_EFFECT_INTERRUPT_CAST)
                          .WithEffectImplicitTargets(0, TARGET_UNIT_TARGET_ENEMY)
                          .Build();
    interrupt->RangeEntry = &_range;
    interrupt->RecoveryTime = 24000;
    RegisterManaSpell(interrupt);
    for (auto const& ai : _ais)
        ASSERT_TRUE(ai->GetBot()->addSpell(2139, SPEC_MASK_ALL, true));

    auto* cast = SpellInfoBuilder()
                     .WithId(940090)
                     .WithSchoolMask(SPELL_SCHOOL_MASK_FROST)
                     .WithEffect(0, SPELL_EFFECT_DUMMY)
                     .WithEffectImplicitTargets(0, TARGET_UNIT_CASTER)
                     .Build();
    SpellCastTimesEntry timing{};
    timing.CastTime = 3000;
    cast->CastTimeEntry = &timing;
    cast->PreventionType = SPELL_PREVENTION_TYPE_SILENCE;
    cast->InterruptFlags = SPELL_INTERRUPT_FLAG_INTERRUPT;
    RegisterManaSpell(cast);
    _enemy->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    GameTime::UpdateGameTimers();
    _enemy->GetSpellHistory()->ResetSchoolLockouts();
    ASSERT_FALSE(_enemy->GetSpellHistory()->IsSchoolLocked(cast->GetSchoolMask()));
    ASSERT_FALSE(_enemy->GetSpellHistory()->HasGlobalCooldown(cast));
    ASSERT_FALSE(_enemy->GetSpellHistory()->HasCooldown(940090));
    ASSERT_EQ(static_cast<int>(_enemy->CastSpell(_enemy, 940090, false)), static_cast<int>(SPELL_CAST_OK));
    ASSERT_TRUE(_enemy->GetCurrentSpell(CURRENT_GENERIC_SPELL));
    auto check = [&](PlayerbotAI& ai, bool execute = false)
    { return CoordinatePveInterrupt(ai, _enemy, "counterspell", 2139, execute); };
    _enemy->ApplySpellImmune(940090, IMMUNITY_EFFECT, SPELL_EFFECT_INTERRUPT_CAST, true);
    EXPECT_EQ(check(*_ais.front()), std::optional<bool>(false));
    _enemy->ApplySpellImmune(940090, IMMUNITY_EFFECT, SPELL_EFFECT_INTERRUPT_CAST, false);
    EXPECT_EQ(check(*_ais.front()), std::optional<bool>(true));
    EXPECT_EQ(check(*_ais.back()), std::optional<bool>(false));
    _enemy->InterruptSpell(CURRENT_GENERIC_SPELL, false);
    EXPECT_EQ(check(*_ais.front(), true), std::optional<bool>(false));
    EXPECT_EQ(check(*_ais.back(), true), std::optional<bool>(false));
    EXPECT_FALSE(_players.front()->GetSpellHistory()->HasCooldown(2139));
    EXPECT_FALSE(_players[1]->GetSpellHistory()->HasCooldown(2139));
    _enemy->m_Events.KillAllEvents(true);
    cast->CastTimeEntry = nullptr;
}

TEST_F(AutomaticManaSupportNativeTest, MapUpdateAssignsOneShamanAndRequiresFourNativePulsesForTheHumanHealer)
{
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto const& task = tasks.front();
    EXPECT_EQ(task.Token.Actor.Guid, _players.front()->GetGUID().GetRawValue());
    EXPECT_EQ(task.TargetGuid, task.Token.Actor.Guid);
    EXPECT_EQ(task.MinimumPulses, 4u);
    EXPECT_NE(std::find(task.Recipients.begin(), task.Recipients.end(), _players.back()->GetGUID().GetRawValue()),
              task.Recipients.end());
    EXPECT_EQ(task.CastIncarnation, 0u);
    EXPECT_EQ(task.Outcome, TaskOutcome::Pending);
    EXPECT_EQ(ManaTasks().size(), 1u);
}

TEST_F(AutomaticManaSupportNativeTest, OrdinaryRestoTideYieldsToTheAssignedShamanForAHumanHealer)
{
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& backup = *_ais.back();
    ASSERT_NE(tasks.front().Token.Actor.Guid, backup.GetBot()->GetGUID().GetRawValue());
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 16190, backup.GetBot()));
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(backup, 16190));
    backup.GetSupportState().Unbind();
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(backup, 16190, backup.GetBot()));
    EXPECT_FALSE(SupportExecutionPolicy::AllowLocationSpell(backup, 16190));
    EXPECT_EQ(backup.GetBot()->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
}

TEST_F(AutomaticManaSupportNativeTest, PrefersTheShamanWhoCanReachBothTheBotAndHumanHealer)
{
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    roster->Members.front().Roles = lfg::PLAYER_ROLE_HEALER;
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    _players.front()->Relocate(0.0f, 0.0f, 0.0f);
    _players[1]->Relocate(25.0f, 0.0f, 0.0f);
    _players.back()->Relocate(50.0f, 0.0f, 0.0f);
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    EXPECT_EQ(tasks.front().Recipients.size(), 2u);
}

TEST_F(AutomaticManaSupportNativeTest, AShamanInAnotherRaidSubgroupCannotServeTheHumanHealer)
{
    auto& store = GroupRosterStore::Instance();
    auto guid = _group->GetGUID().GetRawValue();
    auto now = MonotonicNow();
    auto roster = store.Snapshot(guid, now);
    ASSERT_TRUE(roster);
    roster->Members.front().Subgroup = 1;
    _players.front()->GetGroupRef().setSubGroup(1);
    store.MarkDirty(guid);
    ASSERT_TRUE(store.Publish(std::move(*roster), store.Ensure(guid), now));
    auto tasks = ManaTasks();
    _players.front()->GetGroupRef().setSubGroup(0);
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
    ASSERT_EQ(tasks.front().Recipients.size(), 1u);
    EXPECT_EQ(tasks.front().Recipients.front(), _players.back()->GetGUID().GetRawValue());
}

TEST_F(AutomaticManaSupportNativeTest, ASecondLiveOrderConflictsOnlyInsideTheSameSubgroup)
{
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto roster = GroupRosterStore::Instance().Snapshot(_group->GetGUID().GetRawValue(), MonotonicNow());
    ASSERT_TRUE(roster);
    auto own = tasks.front().Token;
    auto now = MonotonicNow();
    EXPECT_FALSE(HasConflictingTideOrder(*_players.front(), *roster, tasks, now, &own));
    tasks.front().Token.Id += 1;
    tasks.front().Family = AbilityFamily::Innervate;
    tasks.front().AssignmentAuthority = std::make_shared<ExecutionIntent>();
    EXPECT_TRUE(HasConflictingTideOrder(*_players.front(), *roster, tasks, now, &own));
    tasks.front().Family = AbilityFamily::ManaTide;
    tasks.front().Token.Actor.Guid = _players[1]->GetGUID().GetRawValue();
    EXPECT_TRUE(HasConflictingTideOrder(*_players.front(), *roster, tasks, now, &own));
    roster->Members[1].Subgroup = 1;
    EXPECT_FALSE(HasConflictingTideOrder(*_players.front(), *roster, tasks, now, &own));
}

TEST_F(AutomaticManaSupportNativeTest, HumanClientAiNeverBecomesTheAutomaticManaCaster)
{
    _players.front()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    EXPECT_EQ(tasks.front().Token.Actor.Guid, _players[1]->GetGUID().GetRawValue());
}

TEST_F(AutomaticManaSupportNativeTest, NativeVezaxManaImmunityPreventsTheAutomaticTotem)
{
    _players.back()->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, true);
    EXPECT_TRUE(ManaTasks().empty());
    _players.back()->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, false);
}

TEST_F(AutomaticManaSupportNativeTest, AnOutOfRangeHealerDoesNotWasteTheSubgroupsManaCooldown)
{
    _players.back()->Relocate(100.0f, 0.0f, 0.0f);
    EXPECT_TRUE(ManaTasks().empty());
}

TEST_F(AutomaticManaSupportNativeTest, OrdinaryShamanStopsOnClientAttachmentEvenWithNoPendingOrder)
{
    _players.back()->SetPower(POWER_MANA, 100);
    ASSERT_TRUE(ManaTasks().empty());
    auto& ai = *_ais.front();
    ASSERT_TRUE(ai.GetSupportState().Reservations());
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, ai.GetBot()));
    ai.GetBot()->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, ai.GetBot()));
    EXPECT_TRUE(ai.GetBot()->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].IsEmpty());
}

TEST_F(AutomaticManaSupportNativeTest, AHealthyManaPoolDoesNotCreateAnAutomaticAssignment)
{
    _players.back()->SetPower(POWER_MANA, 100);
    EXPECT_TRUE(ManaTasks().empty());
}

TEST_F(AutomaticManaSupportNativeTest, TheFinalAssignedTideGuardRechecksRangePhaseAndNativeManaImmunity)
{
    auto tasks = ManaTasks();
    ASSERT_EQ(tasks.size(), 1u);
    auto& ai = *_ais.front();
    auto intent = ai.GetSupportState().DueIntent();
    ASSERT_TRUE(intent);
    SupportExecutionScope scope(ai.GetSupportState(), intent);
    auto* healer = _players.back();
    auto* caster = ai.GetBot();
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->GetGroupRef().setSubGroup(1);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->GetGroupRef().setSubGroup(0);
    _players[1]->Relocate(100.0f, 0.0f, 0.0f);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    _players[1]->Relocate(0.0f, 0.0f, 0.0f);
    healer->Relocate(100.0f, 0.0f, 0.0f);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->Relocate(0.0f, 0.0f, 0.0f);
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    auto phase = healer->GetPhaseMask();
    healer->SetPhaseMask(2, false);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->SetPhaseMask(phase, false);
    ASSERT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, true);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->ApplySpellImmune(62692, IMMUNITY_EFFECT, SPELL_EFFECT_ENERGIZE, false);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->SetPower(POWER_MANA, 100);
    EXPECT_FALSE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    healer->SetPower(POWER_MANA, 30);
    EXPECT_TRUE(SupportExecutionPolicy::AllowSpell(ai, 16190, caster));
    EXPECT_EQ(caster->GetSpellHistory()->GetRemainingCooldown(sSpellMgr->GetSpellInfo(16190)), 0u);
    EXPECT_EQ(ai.GetSupportState().Reservations()->Find(tasks.front().Token)->CastIncarnation, 0u);
}

TEST_F(AutomaticManaSupportNativeTest, MultipleSelectedLfgRolesDoNotBecomeAnAssignedHealer)
{
    auto roster = GroupRosterStore::Instance().Snapshot(_group->GetGUID().GetRawValue(), MonotonicNow());
    ASSERT_TRUE(roster);
    auto& member = roster->Members.back();
    for (auto mask : {lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_DAMAGE,
                      lfg::PLAYER_ROLE_HEALER | lfg::PLAYER_ROLE_TANK, int(lfg::PLAYER_ROLE_DAMAGE)})
    {
        member.Roles = static_cast<std::uint8_t>(mask);
        EXPECT_FALSE(IsAssignedManaHealer(*_players.back(), *roster));
    }
    member.Roles = lfg::PLAYER_ROLE_HEALER;
    EXPECT_TRUE(IsAssignedManaHealer(*_players.back(), *roster));
}
}  // namespace

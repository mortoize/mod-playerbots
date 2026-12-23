/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <gtest/gtest.h>

#include "BotSupportState.h"
#include "GroupRosterStore.h"
#include "PveCommand.h"

using namespace PlayerbotPve;

TEST(SupportExecutionScopeTest, PublishedPveAuthoritySurvivesOnlyUnchangedControlAndSpatialFacts)
{
    BotSupportState state;
    EXPECT_FALSE(state.CapturePveAuthority());
    BotIdentity actor{10, 2, 1};
    SupportSpatialContext spatial{631, 42, 1, 0, 0, 0, 0, 1};
    state.RefreshIdentity(actor, 20, 2);
    state.RefreshSpatial(spatial);
    auto witness = state.CapturePveAuthority();
    ASSERT_TRUE(witness);
    state.RefreshIdentity(actor, 20, 2);
    state.RefreshSpatial(spatial);
    EXPECT_EQ(state.CapturePveAuthority(), witness);
    EXPECT_TRUE(witness->load());
    state.RefreshIdentity(actor, 21, 2);
    EXPECT_FALSE(witness->load());
    auto next = state.CapturePveAuthority();
    ASSERT_TRUE(next);
    EXPECT_NE(next, witness);
    ++spatial.InstanceId;
    state.RefreshSpatial(spatial);
    EXPECT_FALSE(next->load());
    EXPECT_FALSE(witness->load());
}

TEST(SupportExecutionScopeTest, PauseResumeExplicitRevocationAndDestructionNeverReviveAnOldPveWitness)
{
    PveAuthorityWitness last;
    {
        BotSupportState state;
        state.RefreshIdentity({10, 2, 1}, 20, 2);
        auto first = state.CapturePveAuthority();
        ASSERT_TRUE(first);
        ASSERT_TRUE(state.SetPaused(true));
        EXPECT_FALSE(first->load());
        EXPECT_FALSE(state.CapturePveAuthority());
        ASSERT_TRUE(state.SetPaused(false));
        auto second = state.CapturePveAuthority();
        ASSERT_TRUE(second);
        EXPECT_TRUE(second->load());
        EXPECT_FALSE(first->load());
        state.Revoke(SupportReason::StaleControl);
        EXPECT_FALSE(second->load());
        last = state.CapturePveAuthority();
        ASSERT_TRUE(last);
        EXPECT_TRUE(last->load());
    }
    EXPECT_FALSE(last->load());
}

namespace
{
GroupRosterSnapshot Roster()
{
    GroupRosterSnapshot snapshot;
    snapshot.GroupGuid = 100;
    snapshot.LeaderGuid = 10;
    snapshot.LeaderSessionEpoch = 5;
    snapshot.Members = {{10, 5, 0, 0, RosterMemberKind::Human}, {11, 6, 0, 0, RosterMemberKind::Bot}};
    return snapshot;
}
}  // namespace

TEST(GroupRosterStoreTest, NativeMutationInvalidatesTheOldSnapshotBeforeTheWorldPublishes)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    ASSERT_TRUE(store.IsCurrent(100, revision, 10000));
    store.MarkDirty(100);
    EXPECT_FALSE(store.IsCurrent(100, revision, 10000));
    EXPECT_FALSE(store.Snapshot(100, 10000));
    EXPECT_FALSE(store.Publish(Roster(), revision, 10001));
    auto next = store.Ensure(100);
    ASSERT_NE(next, revision);
    ASSERT_TRUE(store.Publish(Roster(), next, 10001));
    EXPECT_TRUE(store.IsCurrent(100, next, 10001));
}

TEST(GroupRosterStoreTest, NativeMutationRevokesThePublishedWitnessWhileAnUnchangedRefreshKeepsIt)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    auto first = store.Snapshot(100, 10000);
    ASSERT_TRUE(first);
    ASSERT_TRUE(first->Authority);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10001));
    auto same = store.Snapshot(100, 10001);
    ASSERT_TRUE(same);
    EXPECT_EQ(same->Authority, first->Authority);
    store.MarkDirty(100);
    EXPECT_FALSE(first->Authority->load());
    ASSERT_TRUE(store.Publish(Roster(), store.Ensure(100), 10002));
    auto next = store.Snapshot(100, 10002);
    ASSERT_TRUE(next);
    EXPECT_NE(next->Authority, first->Authority);
    EXPECT_TRUE(next->Authority->load());
    store.Clear();
    EXPECT_FALSE(next->Authority->load());
}

TEST(GroupRosterStoreTest, ChangedLeaderFactsAndRemovedGroupsRevokeTheirWitnesses)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    auto first = store.Snapshot(100, 10000);
    ASSERT_TRUE(first);
    auto changed = Roster();
    ++changed.LeaderSessionEpoch;
    ASSERT_TRUE(store.Publish(changed, revision, 10001));
    EXPECT_FALSE(first->Authority->load());
    auto next = store.Snapshot(100, 10001);
    ASSERT_TRUE(next);
    EXPECT_TRUE(next->Authority->load());
    store.Retain({});
    EXPECT_FALSE(next->Authority->load());
}

TEST(GroupRosterStoreTest, MovingAHealerToAnotherSubgroupInvalidatesTheCapacitySnapshot)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    auto changed = Roster();
    changed.Members[1].Subgroup = 1;
    ASSERT_TRUE(store.Publish(changed, revision, 10250));
    EXPECT_FALSE(store.IsCurrent(100, revision, 10250));
    auto snapshot = store.Snapshot(100, 10250);
    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->Members[1].Subgroup, 1);
}

TEST(GroupRosterStoreTest, SameGuidAfterDisbandDoesNotReviveAnOldContext)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    store.Retain({});
    EXPECT_FALSE(store.IsCurrent(100, revision, 10000));
    auto next = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), next, 10001));
    EXPECT_NE(next, revision);
    EXPECT_FALSE(store.Publish(Roster(), revision, 10002));
}

TEST(GroupRosterStoreTest, StaleAndFutureRostersAreUnknownRatherThanReady)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
    EXPECT_FALSE(store.Snapshot(100, 9999));
    EXPECT_FALSE(store.Snapshot(100, 10000 + GroupRosterStore::MaximumAge + 1));
    EXPECT_TRUE(store.Snapshot(100, 10000 + GroupRosterStore::MaximumAge));
    EXPECT_FALSE(store.Publish(Roster(), revision, 9999));
}

TEST(GroupRosterStoreTest, LeaderSessionAndPermissionChangesInvalidateOldAssignments)
{
    for (bool access : {false, true})
    {
        GroupRosterStore store;
        auto revision = store.Ensure(100);
        ASSERT_TRUE(store.Publish(Roster(), revision, 10000));
        auto changed = Roster();
        if (access)
            ++changed.LeaderAccessGeneration;
        else
            ++changed.LeaderSessionEpoch;
        ASSERT_TRUE(store.Publish(changed, revision, 10250));
        EXPECT_FALSE(store.IsCurrent(100, revision, 10250));
    }
}

TEST(GroupRosterStoreTest, DuplicateMembersCannotCreateFakeGroupCapacity)
{
    GroupRosterStore store;
    auto revision = store.Ensure(100);
    auto duplicate = Roster();
    duplicate.Members.push_back(duplicate.Members[1]);
    EXPECT_FALSE(store.Publish(duplicate, revision, 10000));
    EXPECT_FALSE(store.Snapshot(100, 10000));
}

TEST(PveCommandTest, AssignmentsAcceptOnlyCatalogFamiliesAndBoundedRelativeDelays)
{
    auto parsed = ParsePveCommand("assign md Tankname 120");
    EXPECT_EQ(parsed.Kind, PveCommandKind::Assign);
    EXPECT_EQ(parsed.Family, AbilityFamily::Misdirection);
    EXPECT_EQ(parsed.Target, "Tankname");
    EXPECT_EQ(parsed.DelaySeconds, 120u);
    for (auto const* text : {"assign 34477 Tankname", "assign UNKNOWN Tankname", "assign MD", "assign MD Tankname -1",
                             "assign MD Tankname 121", "assign MD Tankname 12s", "assign MD Tankname 99999999999999",
                             "assign MD Tankname 0 extra", "assign MD Tankname 0;pause"})
        EXPECT_EQ(ParsePveCommand(text).Kind, PveCommandKind::Invalid) << text;
}

TEST(SupportExecutionScopeTest, PhaseVehicleCharmAndSpecChangesRevokeOnlyTheAffectedActor)
{
    for (unsigned change = 0; change < 5; ++change)
    {
        BotSupportState state;
        BotIdentity actor{10, 2, 1};
        state.RefreshIdentity(actor, 20, 2);
        SupportSpatialContext spatial{631, 42, 1, 0, 0, 0, 0, 1};
        state.RefreshSpatial(spatial);
        auto ledger = std::make_shared<SupportReservations>();
        GroupContextKey context{100, 631, 42, 1, 1, 1, 1, 1};
        ledger->SetContext(context);
        SupportTask task;
        task.Token = {context, actor, 1, 1, state.ControlEpoch(), state.SpatialEpoch()};
        task.CastWindow = {10000, 11000};
        task.EffectWindow = {10000, 16000};
        task.Claims = {{{10, ResourceKind::SpellCooldown, 64205, 0}, {10000, 130000}}};
        ASSERT_TRUE(ledger->Reserve(task, 9000).Allowed);
        auto other = task;
        other.Token.Id = 2;
        other.Token.Actor = {11, 3, 2};
        other.Claims[0].Resource.ActorGuid = 11;
        ASSERT_TRUE(ledger->Reserve(other, 9000).Allowed);
        ASSERT_TRUE(state.Bind(ledger));
        auto intent = std::make_shared<ExecutionIntent>();
        intent->Origin = ExecutionOrigin::AssignedTask;
        intent->Actor = actor;
        intent->ActorControlEpoch = state.ControlEpoch();
        intent->Token = task.Token;
        SupportExecutionScope scope(state, intent);
        ASSERT_TRUE(state.CheckScope(10000).Allowed);
        auto epoch = state.SpatialEpoch();
        state.RefreshSpatial(spatial);
        EXPECT_EQ(state.SpatialEpoch(), epoch);
        switch (change)
        {
            case 0:
                spatial.PhaseMask = 2;
                break;
            case 1:
                spatial.VehicleGuid = 77;
                break;
            case 2:
                spatial.VehicleSeat = 8;
                break;
            case 3:
                spatial.CharmGuid = 99;
                break;
            case 4:
                spatial.SpecMask = 2;
                break;
        }
        state.RefreshSpatial(spatial);
        EXPECT_GT(state.SpatialEpoch(), epoch);
        EXPECT_FALSE(state.CheckScope(10000).Allowed);
        EXPECT_EQ(ledger->Find(task.Token)->State, TaskState::Cancelled);
        EXPECT_EQ(ledger->Find(other.Token)->State, TaskState::Reserved);
        EXPECT_EQ(ledger->Context(), context);
    }
}

TEST(PveCommandTest, MutationCommandsDoNotAcceptHiddenTrailingArguments)
{
    EXPECT_EQ(ParsePveCommand("").Kind, PveCommandKind::Status);
    EXPECT_EQ(ParsePveCommand("status").Kind, PveCommandKind::Status);
    EXPECT_EQ(ParsePveCommand("pause").Kind, PveCommandKind::Pause);
    EXPECT_EQ(ParsePveCommand("resume").Kind, PveCommandKind::Resume);
    EXPECT_EQ(ParsePveCommand("release").Kind, PveCommandKind::Release);
    for (auto const* text : {"release all", "pause other", "status;release", "status release", "resume auto"})
        EXPECT_EQ(ParsePveCommand(text).Kind, PveCommandKind::Invalid) << text;
}

TEST(SupportExecutionScopeTest, PausingRevokesAnOldIntentAndResumingDoesNotReviveIt)
{
    BotSupportState state;
    state.RefreshIdentity({10, 2, 1}, 20, 2);
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Actor = state.Identity();
    intent->ActorControlEpoch = state.ControlEpoch();
    intent->Origin = ExecutionOrigin::Emergency;
    intent->Reason = SupportReason::ImmediateSelfSurvival;
    state.SetDueIntent(intent);
    SupportExecutionScope scope(state, intent);
    ASSERT_TRUE(state.CheckScope(10000).Allowed);
    ASSERT_TRUE(state.SetPaused(true));
    EXPECT_TRUE(state.IsPaused());
    EXPECT_FALSE(state.DueIntent());
    EXPECT_FALSE(state.CheckScope(10000).Allowed);
    ASSERT_TRUE(state.SetPaused(false));
    EXPECT_FALSE(state.CheckScope(10000).Allowed);
}

TEST(SupportExecutionScopeTest, NestedActionsRetainTheAssignedOriginAndRestoreTheCaller)
{
    BotSupportState state;
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::AssignedTask;
    intent->Token.Id = 7;
    {
        SupportExecutionScope outer(state, intent);
        ASSERT_TRUE(state.Intent());
        {
            SupportExecutionScope nested(state, {});
            EXPECT_EQ(state.Intent()->Token.Id, 7u);
        }
        EXPECT_EQ(state.Intent()->Token.Id, 7u);
    }
    EXPECT_FALSE(state.Intent());
}

TEST(SupportExecutionScopeTest, AResetRevokesCapturedAuthorityWithoutSilentlyResumingAPausedBot)
{
    BotSupportState state;
    state.RefreshIdentity({10, 2, 1}, 20, 2);
    ASSERT_TRUE(state.SetPaused(true));
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Actor = state.Identity();
    intent->ActorControlEpoch = state.ControlEpoch();
    intent->Origin = ExecutionOrigin::Emergency;
    intent->Reason = SupportReason::ImmediateSelfSurvival;
    state.SetDueIntent(intent);
    SupportExecutionScope scope(state, intent);
    ASSERT_TRUE(state.CheckScope(10000).Allowed);
    state.Revoke(SupportReason::Cancelled);
    EXPECT_TRUE(state.IsPaused());
    EXPECT_FALSE(state.DueIntent());
    EXPECT_FALSE(state.CheckScope(10000).Allowed);
}

TEST(SupportExecutionScopeTest, AnExplicitNestedOriginDoesNotLeakIntoTheNextAction)
{
    BotSupportState state;
    auto outer = std::make_shared<ExecutionIntent>();
    outer->Origin = ExecutionOrigin::AssignedTask;
    auto manual = std::make_shared<ExecutionIntent>();
    manual->Origin = ExecutionOrigin::AuthorizedManual;
    {
        SupportExecutionScope first(state, outer);
        {
            SupportExecutionScope second(state, manual);
            EXPECT_EQ(state.Intent()->Origin, ExecutionOrigin::AuthorizedManual);
        }
        EXPECT_EQ(state.Intent()->Origin, ExecutionOrigin::AssignedTask);
    }
    EXPECT_FALSE(state.Intent());
}

TEST(SupportExecutionScopeTest, AControllerChangeInvalidatesTheStillQueuedIntent)
{
    BotSupportState state;
    BotIdentity const identity{1, 2, 3};
    state.RefreshIdentity(identity, 10, 11);
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::AuthorizedManual;
    intent->Actor = identity;
    intent->ActorControlEpoch = state.ControlEpoch();
    SupportExecutionScope scope(state, intent);
    EXPECT_TRUE(state.CheckScope(10000).Allowed);
    state.RefreshIdentity(identity, 20, 21);
    EXPECT_EQ(state.CheckScope(10000).Reason, SupportReason::StaleControl);
}

TEST(SupportExecutionScopeTest, OldAndNewLayOnHandsRanksShareThePersonalResource)
{
    auto const* loh = FindSupportAbility(AbilityFamily::LayOnHands);
    auto const* self = FindSupportAbility(AbilityFamily::SelfLayOnHands);
    ASSERT_TRUE(loh);
    ASSERT_TRUE(self);
    EXPECT_EQ(loh->CanonicalSpell, self->CanonicalSpell);
    EXPECT_EQ(SupportResourceForSpell(633), SupportResourceForSpell(48788));
}

TEST(SupportExecutionScopeTest, PermissionGenerationChangesInvalidateAnOldIntentInTheSameSession)
{
    BotSupportState state;
    BotIdentity const identity{1, 2, 3};
    state.RefreshIdentity(identity, 10, 11, 30, false);
    auto intent = std::make_shared<ExecutionIntent>();
    intent->Origin = ExecutionOrigin::AuthorizedManual;
    intent->Actor = identity;
    intent->ActorControlEpoch = state.ControlEpoch();
    SupportExecutionScope scope(state, intent);
    ASSERT_TRUE(state.CheckScope(10000).Allowed);
    state.RefreshIdentity(identity, 10, 11, 31, false);
    EXPECT_EQ(state.CheckScope(10000).Reason, SupportReason::StaleControl);
}

TEST(SupportExecutionScopeTest, DivineGuardianAndSacrificeAreDistinctTasksWithOneNativeCast)
{
    auto const* dg = FindSupportAbility(AbilityFamily::DivineGuardian);
    auto const* dsac = FindSupportAbility(AbilityFamily::DivineSacrifice);
    ASSERT_TRUE(dg);
    ASSERT_TRUE(dsac);
    EXPECT_NE(dg->Family, dsac->Family);
    EXPECT_EQ(dg->CanonicalSpell, dsac->CanonicalSpell);
    EXPECT_NE(dg->RequiredTalent, 0u);
    EXPECT_EQ(dsac->RequiredTalent, 0u);
}

TEST(SupportExecutionScopeTest, ProcAurasAreNotAnotherSpendOfThePreparedSpell)
{
    EXPECT_EQ(SupportResourceForSpell(34477), 34477u);
    EXPECT_EQ(SupportResourceForSpell(35079), 0u);
    EXPECT_EQ(SupportResourceForSpell(57934), 57934u);
    EXPECT_EQ(SupportResourceForSpell(57933), 0u);
    EXPECT_EQ(SupportResourceForSpell(70940), 0u);
}

TEST(SupportExecutionScopeTest, ManaTideAndManaSpringKeepSeparateCooldownResources)
{
    EXPECT_NE(SupportResourceForSpell(16190), SupportResourceForSpell(58774));
    EXPECT_EQ(SupportResourceForSpell(5675), SupportResourceForSpell(58774));
}

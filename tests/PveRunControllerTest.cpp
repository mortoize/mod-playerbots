#include <limits>
/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <future>

#include "DBCEnums.h"
#include "IccTankHandoff.h"
#include "InstanceScript.h"
#include "PlayerbotAIConfig.h"
#include "PveLfgCategory.h"
#include "PveNativeGroupPersistence.h"
#include "PveObjectiveProgress.h"
#include "PveOpeningPull.h"
#include "PveRunCleanupContext.h"
#include "PveRunControllerFixture.h"
#include "PveRunMapStore.h"
#include "PveRunRuntime.h"
#include "PveUkForgeHealing.h"
#include "gtest/gtest.h"

using namespace PlayerbotPve;

namespace
{
PveStagedRunFrame StagedMapFrame(PlayerbotPve::Milliseconds now = 1000)
{
    auto proposal = Testing::Proposal();
    PveStagedRunFrame frame;
    frame.Control = proposal.Reservation.Run.Control;
    frame.DatabaseRevision = 45;
    frame.Group = 333;
    frame.ProfileId = 574;
    frame.ProfileVersion = 1;
    frame.Instance = 61;
    frame.PublishedAt = now;
    frame.LeaseDeadline = now + 35000;
    frame.RunAuthority = frame.Policy = frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
    for (std::size_t index = 0; index < proposal.Actors.size(); ++index)
    {
        auto actor = proposal.Actors[index];
        actor.Ticket.SampledAt = now;
        actor.MapId = frame.ProfileId;
        actor.InstanceId = frame.Instance;
        actor.GroupGuid = frame.Group;
        actor.PhaseMask = 1;
        auto role = index == 0 ? Role::Tank : index == 1 ? Role::Healer : Role::Damage;
        frame.Members.push_back({role, std::move(actor)});
    }
    return frame;
}

PveRunMapReadiness OpeningReadiness(PveStagedRunFrame const& frame)
{
    PveRunMapReadiness report;
    report.Control = frame.Control;
    report.Publication = frame.Publication;
    report.SampledAt = 1000;
    for (auto const& member : frame.Members)
        report.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    PveOpeningPackSnapshot source;
    source.Content = {
        frame.ProfileId, frame.ProfileVersion,
        std::vector<std::optional<std::uint32_t>>(FindPveContentProfile(frame.ProfileId)->Selectors.size(), 0)};
    source.Map = frame.ProfileId;
    source.Instance = frame.Instance;
    source.Difficulty = frame.Difficulty;
    source.Phase = 1;
    source.SampledAt = 1000;
    auto members = FindPveOpeningPackMembers(frame.ProfileId, frame.ProfileVersion);
    for (std::size_t index = 0; index < members.size(); ++index)
        source.Anchors.push_back({members[index].Source, 100 + index, 1, members[index].Home, 1000, true, true});
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    report.OpeningPackSource = std::move(source);
    return report;
}

PveRunMapReadiness ReadyOpeningReadiness(PveStagedRunFrame const& frame)
{
    auto report = OpeningReadiness(frame);
    report.State = report.Cohesion = Readiness::Ready;
    for (auto& member : report.Members)
        member.Report = {Readiness::Ready, {}};
    return report;
}

PveStagedRunFrame ReadyOpeningFrame()
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    for (auto& member : frame.Members)
    {
        member.Actor.Alive = true;
        member.Actor.Ghost = member.Actor.InCombat = member.Actor.Paused = false;
    }
    return frame;
}

PveOwnedRunFrame OwnedRunFrame(PlayerbotPve::Milliseconds now = 1000)
{
    auto staged = StagedMapFrame(now);
    PveOwnedRunFrame frame;
    frame.Control = staged.Control;
    frame.DatabaseRevision = staged.DatabaseRevision;
    frame.Group = staged.Group;
    frame.ProfileId = staged.ProfileId;
    frame.ProfileVersion = staged.ProfileVersion;
    frame.Instance = staged.Instance;
    frame.Difficulty = staged.Difficulty;
    frame.PublishedAt = now;
    frame.LeaseDeadline = staged.LeaseDeadline;
    frame.RunAuthority = staged.RunAuthority;
    frame.Policy = staged.Policy;
    frame.GroupAuthority = staged.GroupAuthority;
    for (auto const& member : staged.Members)
        frame.Members.push_back(
            {member.Actor.Ticket.Actor, member.Role, member.Actor.AiControlEpoch, member.Actor.ControlAuthority});
    return frame;
}

PveRunRecoveryFrame RecoveryFrame(PlayerbotPve::Milliseconds now = 1000)
{
    PveRunRecoveryFrame frame;
    frame.Owner = OwnedRunFrame(now);
    auto staged = StagedMapFrame(now);
    for (std::size_t index = 0; index < staged.Members.size(); ++index)
    {
        auto snapshot = staged.Members[index].Actor;
        snapshot.ControlAuthority = frame.Owner.Members[index].ControlAuthority;
        snapshot.Alive = true;
        snapshot.Ghost = snapshot.InCombat = false;
        frame.Members.push_back(std::move(snapshot));
    }
    return frame;
}

// Supplied value-only raid cohorts; native map/group observation is checked separately.
PveStagedRunFrame RaidMapFrame(std::size_t members, std::uint8_t difficulty, PlayerbotPve::Milliseconds now = 1000)
{
    auto frame = StagedMapFrame(now);
    auto source = frame.Members.back().Actor;
    frame.ProfileId = 631;
    frame.Difficulty = difficulty;
    frame.Members.clear();
    auto healers = members == 10 ? 2u : 4u;
    for (std::size_t index = 0; index < members; ++index)
    {
        auto actor = source;
        actor.Ticket.Actor.Guid = 1001 + index;
        actor.Ticket.Query.ProfileId = frame.ProfileId;
        actor.MapId = frame.ProfileId;
        actor.Difficulty = difficulty;
        actor.Subgroup = static_cast<std::uint8_t>(index / 5);
        actor.Alive = true;
        actor.Ghost = actor.InCombat = false;
        actor.Authority = std::make_shared<std::atomic<bool>>(true);
        actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        auto role = index < 2 ? Role::Tank : index < 2 + healers ? Role::Healer : Role::Damage;
        frame.Members.push_back({role, std::move(actor)});
    }
    return frame;
}

PveOwnedRunFrame OwnerForMapFrame(PveStagedRunFrame const& staged)
{
    auto frame = OwnedRunFrame(staged.PublishedAt);
    frame.ProfileId = staged.ProfileId;
    frame.ProfileVersion = staged.ProfileVersion;
    frame.Difficulty = staged.Difficulty;
    frame.Members.clear();
    for (auto const& member : staged.Members)
        frame.Members.push_back({member.Actor.Ticket.Actor, member.Role, member.Actor.AiControlEpoch,
                                 member.Actor.ControlAuthority, member.Actor.Subgroup});
    return frame;
}

TEST(PveRunControllerTest, IccTankSwapRequiresBothCurrentAssignmentsInTheSameRunningRaid)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        auto owner = OwnerForMapFrame(RaidMapFrame(mode % 2 ? 25 : 10, mode));
        auto next = owner.Members[0];
        auto holder = owner.Members[1];
        auto matches = [&]()
        { return IccMatchesTankAssignments(owner, next, holder, owner.Group, owner.Instance, mode, 1000); };
        EXPECT_FALSE(matches());
        owner.State = PveRunState::Running;
        ASSERT_TRUE(matches());
        EXPECT_FALSE(IccMatchesTankAssignments(owner, next, next, owner.Group, owner.Instance, mode, 1000));
        EXPECT_FALSE(IccMatchesTankAssignments(owner, next, holder, owner.Group, owner.Instance + 1, mode, 1000));
        EXPECT_FALSE(IccMatchesTankAssignments(owner, next, holder, owner.Group + 1, owner.Instance, mode, 1000));
        EXPECT_FALSE(IccMatchesTankAssignments(owner, next, holder, owner.Group, owner.Instance, mode, owner.LeaseDeadline));
        ++holder.ControlEpoch;
        EXPECT_FALSE(matches());
        holder = owner.Members[1];
        ++next.Actor.SessionEpoch;
        EXPECT_FALSE(matches());
        next = owner.Members.back();
        EXPECT_FALSE(matches());
        next.AssignedRole = Role::Tank;
        EXPECT_FALSE(matches());
        next = owner.Members[0];
        holder.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        EXPECT_FALSE(matches());
    }
}

PveRunRecoveryFrame RecoveryForMapFrame(PveStagedRunFrame const& staged)
{
    PveRunRecoveryFrame frame;
    frame.Owner = OwnerForMapFrame(staged);
    for (auto const& member : staged.Members)
    {
        auto actor = member.Actor;
        actor.Alive = true;
        actor.Ghost = actor.InCombat = false;
        frame.Members.push_back(std::move(actor));
    }
    return frame;
}

PveContentObservation ObjectiveObservation(std::uint32_t id)
{
    auto* profile = FindPveContentProfile(id);
    return {id, profile->Version, std::vector<std::optional<std::uint32_t>>(profile->Selectors.size(), 3)};
}

void SetObjective(PveContentObservation& observed, std::string_view symbol, std::optional<std::uint32_t> value)
{
    auto* profile = FindPveContentProfile(observed.ProfileId);
    auto found = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                              [&](auto const& selector) { return selector.Symbol == symbol; });
    ASSERT_NE(found, profile->Selectors.end());
    observed.Values[found - profile->Selectors.begin()] = value;
}

PveRunProposal BindingProposal()
{
    auto proposal = Testing::Proposal();
    PveNativeBindingSnapshot snapshot;
    snapshot.Map = proposal.Reservation.Run.Map;
    snapshot.Leader = proposal.LeaderGuid;
    for (auto const& member : proposal.Reservation.Participants)
        snapshot.Members.push_back({member.Guid, member.SessionEpoch});
    proposal.FormationBindings.push_back(std::move(snapshot));
    proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
    return proposal;
}
}  // namespace

TEST(PveRunControllerTest, BindingFingerprintCanonicalizesAllTargetsAndTwentyFiveMembersWithoutTruncation)
{
    auto baseline = BindingProposal().FormationBindings;
    auto& first = baseline.front();
    first.Members.clear();
    for (std::uint64_t guid = 1; guid <= 25; ++guid)
        first.Members.push_back({guid, guid + 100});
    for (std::uint32_t map = 575; map < 590; ++map)
    {
        auto next = baseline.front();
        next.Map = map;
        baseline.push_back(std::move(next));
    }
    auto fingerprint = PveNativeBindingFingerprint(baseline);
    ASSERT_TRUE(fingerprint);
    EXPECT_EQ(fingerprint->size(), 76u);
    std::reverse(baseline.begin(), baseline.end());
    for (auto& snapshot : baseline)
        std::reverse(snapshot.Members.begin(), snapshot.Members.end());
    EXPECT_EQ(PveNativeBindingFingerprint(baseline), fingerprint);
    EXPECT_EQ(baseline.front().Map, 589u);
    EXPECT_EQ(baseline.front().Members.front().Guid, 25u);
    baseline.back().Members.back().SessionEpoch++;
    EXPECT_FALSE(PveNativeBindingFingerprint(baseline));
}

TEST(PveRunControllerTest, BindingFingerprintIncludesEverySaveAndIdentityField)
{
    auto baseline = BindingProposal().FormationBindings;
    auto& first = baseline.front();
    first.DestinationInstance = 100;
    for (auto& member : first.Members)
    {
        member.Instance = 100;
        member.ResetAt = 2000;
        member.Permanent = true;
    }
    auto original = PveNativeBindingFingerprint(baseline);
    ASSERT_TRUE(original);
    using Mutation = std::function<void(PveNativeBindingSnapshot&)>;
    std::vector<Mutation> changes{[](auto& value) { ++value.Map; },
                                  [](auto& value) { ++value.RequestedDifficulty; },
                                  [](auto& value) { ++value.BindDifficulty; },
                                  [](auto& value) { value.Leader = 2; },
                                  [](auto& value) { ++value.Members.back().Guid; },
                                  [](auto& value) { ++value.Members.back().SessionEpoch; },
                                  [](auto& value) { ++value.Members.back().ResetAt; },
                                  [](auto& value) { value.Members.back().Permanent = false; },
                                  [](auto& value) { value.Members.back().Extended = true; },
                                  [](auto& value) { value.Members.back() = {5, 1}; },
                                  [](auto& value)
                                  {
                                      ++value.DestinationInstance;
                                      for (auto& member : value.Members)
                                          ++member.Instance;
                                  }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = baseline;
        changes[index](changed.front());
        auto fingerprint = PveNativeBindingFingerprint(changed);
        ASSERT_TRUE(fingerprint);
        EXPECT_NE(fingerprint, original);
    }
}

TEST(PveRunControllerTest, BindingFingerprintRejectsIncompleteAmbiguousAndForeignCohorts)
{
    auto original = BindingProposal().FormationBindings;
    EXPECT_FALSE(PveNativeBindingFingerprint({}));
    using Mutation = std::function<void(PveNativeBindingSnapshot&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Map = 0; },
                                  [](auto& value) { value.Leader = 99; },
                                  [](auto& value) { value.RequestedDifficulty = 4; },
                                  [](auto& value) { value.BindDifficulty = 4; },
                                  [](auto& value) { value.Members.clear(); },
                                  [](auto& value) { value.Members.back().Guid = 0; },
                                  [](auto& value) { value.Members.back().SessionEpoch = 0; },
                                  [](auto& value) { value.Members.back() = value.Members.front(); },
                                  [](auto& value) { value.Members.back().ResetAt = 1; },
                                  [](auto& value) { value.Members.back().Permanent = true; },
                                  [](auto& value) { value.Members.back().Extended = true; },
                                  [](auto& value) { value.Members.back().Instance = 100; },
                                  [](auto& value) { value.DestinationInstance = 100; },
                                  [](auto& value) { value.Members.resize(26); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = original;
        changes[index](changed.front());
        EXPECT_FALSE(PveNativeBindingFingerprint(changed));
    }
    original.push_back(original.front());
    EXPECT_FALSE(PveNativeBindingFingerprint(original));
    original.back().Map++;
    original.back().Members.back().SessionEpoch++;
    EXPECT_FALSE(PveNativeBindingFingerprint(original));
}

TEST(PveRunControllerTest, FormationBaselineBindsTheDurableReservationWithoutPrematureEntryAcknowledgement)
{
    auto proposal = BindingProposal();
    EXPECT_TRUE(ValidPveFormationBaseline(proposal));
    EXPECT_EQ(proposal.Reservation.Run.Instance, 0u);
    proposal.FormationBindings.front().Members.front().Instance = 100;
    proposal.FormationBindings.front().Members.front().ResetAt = 2000;
    proposal.FormationBindings.front().DestinationInstance = 100;
    proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
    EXPECT_TRUE(ValidPveFormationBaseline(proposal));
    EXPECT_EQ(proposal.Reservation.Run.Instance, 0u);
    auto other = proposal.FormationBindings.front();
    other.Map++;
    proposal.FormationBindings.push_back(other);
    proposal.Reservation.Event.Detail = PveNativeBindingFingerprint(proposal.FormationBindings).value();
    EXPECT_FALSE(ValidPveFormationBaseline(proposal));
}

TEST(PveRunControllerTest, FormationCannotReuseASealForAnotherMapDifficultyLeaderOrSession)
{
    auto original = BindingProposal();
    using Mutation = std::function<void(PveRunProposal&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Reservation.Event.Detail.clear(); },
                                  [](auto& value) { value.Reservation.Event.Detail.back() = '!'; },
                                  [](auto& value) { ++value.Reservation.Run.Map; },
                                  [](auto& value) { ++value.Reservation.Run.Difficulty; },
                                  [](auto& value) { value.LeaderGuid = 2; },
                                  [](auto& value) { ++value.Reservation.Participants.back().SessionEpoch; },
                                  [](auto& value) { value.Reservation.Participants.back().Guid = 99; },
                                  [](auto& value)
                                  { value.Reservation.Participants.back() = value.Reservation.Participants.front(); },
                                  [](auto& value) { value.Reservation.Participants.pop_back(); },
                                  [](auto& value) { value.FormationBindings.clear(); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(ValidPveFormationBaseline(changed));
    }
}

TEST(PveRunControllerTest, AChangedBindingBaselineCannotAcquireClaimsOrReachNativeValidation)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    auto proposal = BindingProposal();
    ++proposal.FormationBindings.front().Members.back().SessionEpoch;
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    EXPECT_EQ(native.Validations, 0u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_FALSE(controller.Holds(1));
}

TEST(PveRunControllerTest, OptionalHeroicObjectivesRequireExplicitSelectionAndNeverBlockNormalByDeclaration)
{
    for (auto [id, symbol] :
         std::array<std::pair<std::uint32_t, std::string_view>, 4>{{{576, "DATA_COMMANDER_EVENT"},
                                                                    {619, "DATA_AMANITAR"},
                                                                    {604, "DATA_ECK_THE_FEROCIOUS"},
                                                                    {595, "BOSS_INFINITE_CORRUPTOR"}}})
    {
        auto observed = ObjectiveObservation(id);
        SetObjective(observed, symbol, 0);
        EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Satisfied);
        EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Satisfied);
        std::array selected{symbol};
        EXPECT_EQ(EvaluatePveObjectives(observed, 0, selected).State, PveObjectiveState::Unknown);
        EXPECT_EQ(EvaluatePveObjectives(observed, 1, selected).State, PveObjectiveState::Pending);
        SetObjective(observed, symbol, 3);
        EXPECT_EQ(EvaluatePveObjectives(observed, 1, selected).State, PveObjectiveState::Satisfied);
    }
}

TEST(PveRunControllerTest, UtgardeRequiresNativeFinalUndeadCompletionInsteadOfDeathPhaseOrUnknownState)
{
    auto observed = ObjectiveObservation(574);
    for (std::uint32_t state : {0, 1, 2, 4})
    {
        SetObjective(observed, "DATA_INGVAR", state);
        auto result = EvaluatePveObjectives(observed, 1);
        EXPECT_EQ(result.State, PveObjectiveState::Pending);
        EXPECT_EQ(result.Pending, 1u);
    }
    SetObjective(observed, "DATA_INGVAR", std::nullopt);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Unknown);
    SetObjective(observed, "DATA_INGVAR", 5);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Unknown);
    SetObjective(observed, "DATA_INGVAR", 3);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Satisfied);
    EXPECT_FALSE(IsPveProfileReady(574, 1, false, 1));
}

TEST(PveRunControllerTest, NexusContainmentSpheresRemainRequiredAfterTheThreeWingBosses)
{
    auto observed = ObjectiveObservation(576);
    for (auto symbol : {"DATA_TELESTRA_ORB", "DATA_ANOMALUS_ORB", "DATA_ORMOROK_ORB"})
    {
        SetObjective(observed, symbol, 0);
        auto result = EvaluatePveObjectives(observed, 0);
        EXPECT_EQ(result.State, PveObjectiveState::Pending);
        EXPECT_EQ(result.Required, 7u);
        SetObjective(observed, symbol, std::nullopt);
        EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Unknown);
        SetObjective(observed, symbol, 3);
    }
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Satisfied);
}

TEST(PveRunControllerTest, VioletHoldNeedsTwoSelectedBossSlotsCyanigosaAndEventWithoutAllSixPrisoners)
{
    auto observed = ObjectiveObservation(608);
    for (auto symbol : {"BOSS_EREKEM", "BOSS_ICHORON", "BOSS_LAVANTHOR", "BOSS_MORAGG", "BOSS_XEVOZZ", "BOSS_ZURAMAT"})
        SetObjective(observed, symbol, std::nullopt);
    auto result = EvaluatePveObjectives(observed, 1);
    EXPECT_EQ(result.State, PveObjectiveState::Satisfied);
    EXPECT_EQ(result.Required, 4u);
    SetObjective(observed, "DATA_ENCOUNTER_STATUS", 1);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Pending);
    SetObjective(observed, "DATA_ENCOUNTER_STATUS", std::nullopt);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Unknown);
    SetObjective(observed, "DATA_ENCOUNTER_STATUS", 3);
    SetObjective(observed, "DATA_2ND_BOSS", 0);
    EXPECT_EQ(EvaluatePveObjectives(observed, 1).State, PveObjectiveState::Pending);
}

TEST(PveRunControllerTest, ObsidianDrakesAreOptionalIndependentPrekillsAndCannotReplaceSartharion)
{
    // boss_sartharion.cpp marks a drake DONE separately only outside the linked battle.
    // Sartharion despawns surviving drakes. Neither event guarantees a drake DONE slot.
    constexpr std::array<std::string_view, 3> drakes{"DATA_SHADRON", "DATA_TENEBRON", "DATA_VESPERON"};
    for (std::uint8_t mode : {0, 1})
    {
        auto observed = ObjectiveObservation(615);
        for (auto drake : drakes)
            SetObjective(observed, drake, std::nullopt);
        auto linked = EvaluatePveObjectives(observed, mode);
        EXPECT_EQ(linked.Required, 1u);
        EXPECT_EQ(linked.State, PveObjectiveState::Satisfied);
        EXPECT_EQ(EvaluatePveObjectives(observed, mode, drakes).State, PveObjectiveState::Unknown);
        for (auto drake : drakes)
            SetObjective(observed, drake, NOT_STARTED);
        EXPECT_EQ(EvaluatePveObjectives(observed, mode).State, PveObjectiveState::Satisfied);
        for (auto drake : drakes)
        {
            auto separate = EvaluatePveObjectives(observed, mode, drakes);
            EXPECT_EQ(separate.Required, 4u);
            EXPECT_EQ(separate.State, PveObjectiveState::Pending);
            SetObjective(observed, drake, DONE);
        }
        EXPECT_EQ(EvaluatePveObjectives(observed, mode, drakes).State, PveObjectiveState::Satisfied);
        SetObjective(observed, "DATA_SARTHARION", IN_PROGRESS);
        EXPECT_EQ(EvaluatePveObjectives(observed, mode, drakes).State, PveObjectiveState::Pending);
        SetObjective(observed, "DATA_SARTHARION", std::nullopt);
        EXPECT_EQ(EvaluatePveObjectives(observed, mode).State, PveObjectiveState::Unknown);
    }
}

TEST(PveRunControllerTest, IcecrownRouteGatesAndRubySanctumIntroSlotsKeepTheirNativeMeanings)
{
    auto icecrown = ObjectiveObservation(631);
    EXPECT_EQ(EvaluatePveObjectives(icecrown, 3).Required, 15u);
    for (auto symbol : {"DATA_BLOOD_PRINCE_TRASH", "DATA_SINDRAGOSA_GAUNTLET", "DATA_SISTER_SVALNA"})
    {
        SetObjective(icecrown, symbol, 0);
        EXPECT_EQ(EvaluatePveObjectives(icecrown, 3).State, PveObjectiveState::Pending);
        SetObjective(icecrown, symbol, 3);
    }
    auto ruby = ObjectiveObservation(724);
    for (auto symbol : {"DATA_HALION_INTRO1", "DATA_HALION_INTRO2", "DATA_HALION_INTRO_DONE"})
        SetObjective(ruby, symbol, std::nullopt);
    auto result = EvaluatePveObjectives(ruby, 3);
    EXPECT_EQ(result.Required, 4u);
    EXPECT_EQ(result.State, PveObjectiveState::Satisfied);
    SetObjective(ruby, "DATA_HALION", 1);
    EXPECT_EQ(EvaluatePveObjectives(ruby, 3).State, PveObjectiveState::Pending);
}

TEST(PveRunControllerTest, ObjectiveEvaluationRejectsForeignVersionsPartialVectorsAndInvalidDifficulties)
{
    auto observed = ObjectiveObservation(624);
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).Required, 4u);
    EXPECT_EQ(EvaluatePveObjectives(observed, 2).State, PveObjectiveState::Unknown);
    EXPECT_EQ(EvaluatePveObjectives(observed, 255).State, PveObjectiveState::Unknown);
    ++observed.ProfileVersion;
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Unknown);
    --observed.ProfileVersion;
    observed.Values.pop_back();
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Unknown);
    observed.ProfileId = 99999;
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Unknown);
}

TEST(PveRunControllerTest, OptionalSelectionRejectsDuplicatesMandatorySelectorsAndForeignEncounterSymbols)
{
    auto observed = ObjectiveObservation(603);
    SetObjective(observed, "BOSS_ALGALON", 0);
    EXPECT_EQ(EvaluatePveObjectives(observed, 0).State, PveObjectiveState::Satisfied);
    std::array selected{std::string_view{"BOSS_ALGALON"}};
    EXPECT_EQ(EvaluatePveObjectives(observed, 0, selected).State, PveObjectiveState::Pending);
    std::array repeated{selected[0], selected[0]};
    EXPECT_EQ(EvaluatePveObjectives(observed, 0, repeated).State, PveObjectiveState::Unknown);
    for (std::string_view symbol : {"BOSS_YOGGSARON", "DATA_AMANITAR", "missing"})
    {
        selected[0] = symbol;
        EXPECT_EQ(EvaluatePveObjectives(observed, 0, selected).State, PveObjectiveState::Unknown);
    }
}

TEST(PveRunControllerTest, DeclaredContentCoversTheWrathScopeWithoutGrantingAutomaticReadiness)
{
    EXPECT_EQ(PveContentProfiles.size(), 25u);
    EXPECT_EQ(
        std::count_if(PveContentProfiles.begin(), PveContentProfiles.end(), [](auto const& p) { return !p.Raid; }), 16);
    EXPECT_TRUE(IsPveContentCoreCurrent());
    EXPECT_FALSE(FindPveContentProfile(0));
    EXPECT_FALSE(FindPveContentProfile(99999));
    for (auto const& profile : PveContentProfiles)
    {
        EXPECT_EQ(profile.Status, PveContentStatus::Declared);
        for (std::uint8_t difficulty = 0; difficulty < 4; ++difficulty)
            EXPECT_FALSE(IsPveProfileReady(profile.Id, profile.Version, profile.Raid, difficulty));
    }
    ASSERT_TRUE(FindPveContentProfile(631));
    EXPECT_EQ(FindPveContentProfile(631)->DifficultyMask, 15u);
    ASSERT_TRUE(FindPveContentProfile(624));
    EXPECT_EQ(FindPveContentProfile(624)->DifficultyMask, 3u);
}

TEST(PveRunControllerTest, RandomCategoryRequiresCoverageForEveryPossibleMapAndTheSameCohort)
{
    PveRandomCategory category{262, 1, {{206, 574, 1, 1, Readiness::Ready}, {207, 576, 1, 1, Readiness::Ready}}};
    std::vector<PveRandomMapReadiness> plans{{574, 1, 1, Readiness::Ready}, {576, 1, 1, Readiness::Ready}};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Ready);
    plans[1].Cohort = Readiness::NotReady;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::NotReady);
    plans[1].Cohort = Readiness::Unknown;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    plans[1].Cohort = Readiness::Ready;
    ++plans[1].ProfileVersion;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    plans.pop_back();
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
}

TEST(PveRunControllerTest, UnsupportedRandomSlotBlocksTheWholeCategoryInsteadOfTrimmingItsDungeonSet)
{
    PveRandomCategory category{262, 1, {{206, 574, 1, 1, Readiness::Ready}, {999, 9999, 0, 1, Readiness::NotReady}}};
    std::array plans{PveRandomMapReadiness{574, 1, 1, Readiness::Ready}};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::NotReady);
    category.Slots[1] = {207, 576, 1, 1, Readiness::NotReady};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::NotReady);
    EXPECT_EQ(category.Slots.size(), 2u);
    EXPECT_EQ(category.Slots.back().DungeonId, 207u);
    category.Slots[1].Content = Readiness::Unknown;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
}

TEST(PveRunControllerTest, RandomCategoryRejectsDuplicateSlotsAndAmbiguousCohortPlans)
{
    PveRandomCategory category{262, 1, {{206, 574, 1, 1, Readiness::Ready}, {207, 574, 1, 1, Readiness::Ready}}};
    std::vector<PveRandomMapReadiness> plans{{574, 1, 1, Readiness::Ready}};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Ready);
    category.Slots[1].DungeonId = 206;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    category.Slots[1].DungeonId = 207;
    plans.push_back(plans.front());
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
}

TEST(PveRunControllerTest, RandomNormalAndHeroicCoverageCannotReuseADifferentNativeDifficulty)
{
    PveRandomCategory category{261, 0, {{136, 574, 1, 0, Readiness::Ready}}};
    std::array plans{PveRandomMapReadiness{574, 1, 0, Readiness::Ready}};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Ready);
    category.CategoryId = 262;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    category.Difficulty = 1;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    category.Slots[0].Difficulty = 1;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    plans[0].Difficulty = 1;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Ready);
}

TEST(PveRunControllerTest, EmptyMalformedAndOversizedRandomCategoriesNeverGrantPartialCoverage)
{
    std::array plans{PveRandomMapReadiness{574, 1, 1, Readiness::Ready}};
    PveRandomCategory category{262, 1, {}};
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    category.Slots.push_back({206, 574, 1, 1, Readiness::Ready});
    category.CategoryId = 0;
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    category.CategoryId = 262;
    for (auto id : {0u, 0x01000000u})
    {
        category.Slots[0].DungeonId = id;
        EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    }
    category.Slots.clear();
    for (std::uint32_t id = 1; id <= 65; ++id)
        category.Slots.push_back({id, 574, 1, 1, Readiness::Ready});
    EXPECT_EQ(EvaluatePveRandomCoverage(category, plans), Readiness::Unknown);
    EXPECT_EQ(category.Slots.size(), 65u);
}

TEST(PveRunControllerTest, InvalidNativeRandomCategoryDoesNotConsultFinderOrBecomeAConcreteFallback)
{
    EXPECT_FALSE(CapturePveRandomCategory(0));
    EXPECT_FALSE(CapturePveRandomCategory(99999));
}

TEST(PveRunControllerTest, VaultEncounterSelectorsUseTheNativeSaveInsteadOfAnUnimplementedGetData)
{
    auto* profile = FindPveContentProfile(624);
    ASSERT_TRUE(profile);
    std::size_t saved = 0;
    for (auto const& selector : profile->Selectors)
    {
        if (selector.RequiredState)
        {
            EXPECT_EQ(selector.Kind, PveNativeSelectorKind::SaveState);
            EXPECT_LT(selector.Value, 4u);
            ++saved;
        }
        if (selector.Symbol == "DATA_STONED")
            EXPECT_EQ(selector.Kind, PveNativeSelectorKind::Data);
    }
    EXPECT_EQ(saved, 4u);
}

TEST(PveRunControllerTest, VaultSaveKeepsTheNativeFourSlotOrderAndExactEncounterStates)
{
    auto states = ParsePveVaultSave("V A 3 0 2 4");
    ASSERT_TRUE(states);
    std::array<std::uint32_t, 4> expected{3, 0, 2, 4};
    EXPECT_EQ(*states, expected);
    EXPECT_EQ(ParsePveVaultSave(" \tV A 3 0 2 4\r\n"), states);
    EXPECT_EQ(ParsePveVaultSave("V A 0 0 0 0"), (std::array<std::uint32_t, 4>{0, 0, 0, 0}));
}

TEST(PveRunControllerTest, VaultSaveRejectsForeignMissingAmbiguousAndOutOfRangeFields)
{
    for (auto saved : {"", "VA 3 3 3 3", "V B 3 3 3 3", "V A 3 3 3", "V A 3 3 3 3 0", "V A -1 0 0 0",
                       "V A 4294967296 0 0 0", "V A 3x 0 0 0", "V A +3 0 0 0", "V A 5 0 0 0"})
        EXPECT_FALSE(ParsePveVaultSave(saved)) << saved;
    EXPECT_FALSE(ParsePveVaultSave(std::string(129, ' ')));
}

TEST(PveRunControllerTest, SharedClaimsRejectInvalidAndOverlappingCohortsWithoutPartialOwnership)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    EXPECT_FALSE(claims.Acquire({}, {1}));
    EXPECT_FALSE(claims.Acquire(owner, {}));
    EXPECT_FALSE(claims.Acquire(owner, {0, 1}));
    EXPECT_FALSE(claims.Acquire(owner, {1, 1}));
    ASSERT_TRUE(claims.Acquire(owner, {1, 2}));
    auto other = owner;
    other.Run = Testing::Id(88);
    EXPECT_FALSE(claims.Acquire(other, {2, 3}));
    EXPECT_FALSE(claims.Contains(3));
    EXPECT_EQ(claims.Size(), 2u);
    EXPECT_FALSE(claims.BeginAutomatic(1));
    EXPECT_EQ(claims.Release(owner), 2u);
    EXPECT_TRUE(claims.BeginAutomatic(1));
}

TEST(PveRunControllerTest, OnlyTheExactRunBootAuthorityAndParticipantRevisionCanReleaseClaims)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    ASSERT_TRUE(claims.Acquire(owner, {1, 2}));
    auto changed = owner;
    ++changed.Realm;
    EXPECT_EQ(claims.Release(changed), 0u);
    changed = owner;
    changed.Run = Testing::Id(88);
    EXPECT_EQ(claims.Release(changed), 0u);
    changed = owner;
    changed.Boot = Testing::Id(98);
    EXPECT_EQ(claims.Release(changed), 0u);
    changed = owner;
    ++changed.AuthorityEpoch;
    EXPECT_EQ(claims.Release(changed), 0u);
    changed = owner;
    ++changed.ParticipantRevision;
    EXPECT_EQ(claims.Release(changed), 0u);
    EXPECT_EQ(claims.Size(), 2u);
    ASSERT_EQ(claims.Release(owner), 2u);
    ASSERT_TRUE(claims.Acquire(changed, {1, 2}));
    EXPECT_EQ(claims.Release(owner), 0u);
    EXPECT_TRUE(claims.Contains(1));
}

TEST(PveRunControllerTest, NestedAutomaticWorkAndMovedScopesExcludeNewRunClaimsUntilTheLastScopeEnds)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    {
        auto outer = claims.BeginAutomatic(1);
        ASSERT_TRUE(outer);
        {
            auto nested = claims.BeginAutomatic(1);
            ASSERT_TRUE(nested);
            auto moved = std::move(nested);
            EXPECT_FALSE(nested);
            EXPECT_TRUE(moved);
            EXPECT_FALSE(claims.Acquire(owner, {1, 2}));
            EXPECT_FALSE(claims.Contains(2));
        }
        EXPECT_FALSE(claims.Acquire(owner, {1}));
    }
    EXPECT_TRUE(claims.Acquire(owner, {1, 2}));
}

TEST(PveRunControllerTest, AutomaticWorkForTheSameActorCannotStartOnAnotherThread)
{
    PveActorClaims claims;
    auto use = claims.BeginAutomatic(1);
    ASSERT_TRUE(use);
    std::promise<bool> attempt;
    auto result = attempt.get_future();
    std::thread worker([&] { attempt.set_value(bool(claims.BeginAutomatic(1))); });
    worker.join();
    EXPECT_FALSE(result.get());
}

TEST(PveRunControllerTest, AnAutomaticScopeKeepsItsRegistryStateAliveWithoutKeepingNativeActors)
{
    auto claims = std::make_shared<PveActorClaims>();
    auto use = claims->BeginAutomatic(1);
    ASSERT_TRUE(use);
    claims.reset();
    EXPECT_TRUE(use);
}

TEST(PveRunControllerTest, AnotherOrganizersSharedClaimRejectsAdmissionBeforeAnyRepositoryRead)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    auto other = Testing::Proposal().Reservation.Run.Control;
    other.Run = Testing::Id(88);
    ASSERT_TRUE(claims->Acquire(other, {1}));
    PveRunController controller(repository, native, 42, Testing::Id(99), {}, claims);
    EXPECT_FALSE(controller.Submit(Testing::Proposal(), 20, 1000));
    EXPECT_EQ(repository.Pending(), 0u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(claims->Size(), 1u);
    EXPECT_EQ(claims->Release(other), 1u);
}

TEST(PveRunControllerTest, ADefinitelyUnsubmittedRepositoryReadReleasesOnlyItsNewSharedClaims)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    auto claims = std::make_shared<PveActorClaims>();
    auto other = Testing::Proposal().Reservation.Run.Control;
    other.Run = Testing::Id(88);
    ASSERT_TRUE(claims->Acquire(other, {100}));
    PveRunController controller(repository, native, 42, Testing::Id(99), {}, claims);
    EXPECT_FALSE(controller.Submit(Testing::Proposal(), 20, 1000));
    EXPECT_FALSE(controller.Holds(1));
    EXPECT_FALSE(claims->Contains(1));
    EXPECT_TRUE(claims->Contains(100));
    EXPECT_EQ(claims->Size(), 1u);
}

TEST(PveRunControllerTest, NativeDifficultyCodesMustMatchThePartyOrRaidSize)
{
    EXPECT_TRUE(ValidPveRunDifficulty(false, 5, DUNGEON_DIFFICULTY_NORMAL));
    EXPECT_TRUE(ValidPveRunDifficulty(false, 5, DUNGEON_DIFFICULTY_HEROIC));
    EXPECT_FALSE(ValidPveRunDifficulty(false, 5, DUNGEON_DIFFICULTY_EPIC));
    EXPECT_FALSE(ValidPveRunDifficulty(false, 10, DUNGEON_DIFFICULTY_NORMAL));
    for (auto difficulty : {RAID_DIFFICULTY_10MAN_NORMAL, RAID_DIFFICULTY_10MAN_HEROIC})
    {
        EXPECT_TRUE(ValidPveRunDifficulty(true, 10, difficulty));
        EXPECT_FALSE(ValidPveRunDifficulty(true, 25, difficulty));
    }
    for (auto difficulty : {RAID_DIFFICULTY_25MAN_NORMAL, RAID_DIFFICULTY_25MAN_HEROIC})
    {
        EXPECT_TRUE(ValidPveRunDifficulty(true, 25, difficulty));
        EXPECT_FALSE(ValidPveRunDifficulty(true, 10, difficulty));
    }
    EXPECT_FALSE(ValidPveRunDifficulty(true, 25, 255));
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    auto proposal = Testing::Proposal();
    proposal.Reservation.Run.Difficulty = DUNGEON_DIFFICULTY_EPIC;
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    EXPECT_EQ(native.Validations, 0u);
}

TEST(PveRunControllerTest, InvalidCompositionAndDuplicateActorProofsCannotReachTheNativeBoundary)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    auto proposal = Testing::Proposal();
    proposal.Composition.State = Readiness::Unknown;
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    proposal = Testing::Proposal();
    proposal.Actors.back() = proposal.Actors.front();
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    proposal = Testing::Proposal();
    proposal.Reservation.Participants.front().Role = PveMemberRole::Damage;
    proposal.Roles.front().AssignedRole = Role::Damage;
    proposal.Composition.Assignments.front().AssignedRole = Role::Damage;
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    EXPECT_EQ(native.Validations, 0u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_EQ(controller.Runs(), 0u);
}

TEST(PveRunControllerTest, AnUnpreparedRepositoryCannotLeaveRamClaimsOrCreateAGroup)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    EXPECT_FALSE(controller.Submit(Testing::Proposal(), 20, 1000));
    EXPECT_EQ(native.Validations, 1u);
    EXPECT_EQ(native.Creations, 0u);
    EXPECT_FALSE(controller.Holds(1));
    EXPECT_EQ(controller.Runs(), 0u);
    EXPECT_EQ(repository.Pending(), 0u);
}

TEST(PveRunControllerTest, WrongBootPolicyAndPoolBudgetsRejectAdmissionWithoutNativeEffects)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    auto proposal = Testing::Proposal();
    proposal.Reservation.Run.Control.Boot = Testing::Id(98);
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    proposal = Testing::Proposal();
    EXPECT_FALSE(controller.Submit(proposal, 19, 1000));
    PveAuthoritySource source;
    proposal.Policy = source.Capture();
    source.Revoke();
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    controller.Stop();
    EXPECT_FALSE(controller.Submit(Testing::Proposal(), 20, 1000));
    EXPECT_EQ(native.Validations, 0u);
}

TEST(PveRunControllerTest, EstablishedUuidGeneratorProducesTheRequiredSixteenByteNativeIdentity)
{
    auto first = GeneratePveId();
    auto second = GeneratePveId();
    EXPECT_TRUE(first.IsValid());
    EXPECT_TRUE(second.IsValid());
    EXPECT_NE(first, second);
    EXPECT_EQ(first.Bytes[6] & 0xf0, 0x40);
    EXPECT_EQ(first.Bytes[8] & 0xc0, 0x80);
}

TEST(PveRunControllerTest, DisabledRuntimeRejectsProposalsWithoutInitializingNativeRunWork)
{
    auto previous = sPlayerbotAIConfig.AutonomousPveEnabled;
    sPlayerbotAIConfig.AutonomousPveEnabled = false;
    EXPECT_FALSE(ProposeAutonomousPveRun(Testing::Proposal()));
    UpdateAutonomousPveRuns();
    sPlayerbotAIConfig.AutonomousPveEnabled = previous;
}

TEST(PveRunControllerTest, AssemblyTemplateConfiguresEachMemberBeforeTheNextJoinCanFillItsSubgroup)
{
    auto proposal = Testing::Proposal();
    std::reverse(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end());
    auto operations = PlanPveGroupAssembly(proposal);
    ASSERT_EQ(operations.size(), 9u);
    EXPECT_EQ(operations.front().Kind, PveGroupOperationKind::ConfigureMember);
    EXPECT_EQ(operations.front().Actor, proposal.LeaderGuid);
    for (std::size_t index = 1; index < 9; index += 2)
    {
        EXPECT_EQ(operations[index].Kind, PveGroupOperationKind::JoinMember);
        EXPECT_EQ(operations[index].Actor, (index + 3) / 2);
        EXPECT_FALSE(operations[index].Id.IsValid());
        EXPECT_EQ(operations[index + 1].Kind, PveGroupOperationKind::ConfigureMember);
        EXPECT_EQ(operations[index + 1].Actor, operations[index].Actor);
    }
}

TEST(PveRunControllerTest, ReusedOperationIdsAndAnIncompleteAssemblyCannotReachNativeAdmission)
{
    PlayerbotsDatabasePool pool;
    PveRunRepository repository(pool);
    Testing::PveRunNativeProbe native;
    PveRunController controller(repository, native, 42, Testing::Id(99));
    auto proposal = Testing::Proposal();
    proposal.GroupOperations = PlanPveGroupAssembly(proposal);
    for (auto& operation : proposal.GroupOperations)
        operation.Id = Testing::Id(100);
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    proposal.GroupOperations.pop_back();
    EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
    EXPECT_EQ(native.Validations, 0u);
}

TEST(PveRunControllerTest, InterleavedTwentyFiveMemberAssignmentsNeverOverfillAnIntermediateSubgroup)
{
    auto proposal = Testing::Proposal();
    proposal.Raid = true;
    proposal.LeaderGuid = 18;
    proposal.Reservation.Participants.clear();
    for (std::uint64_t guid = 25; guid != 0; --guid)
    {
        PveLeaseParticipant member;
        member.Guid = guid;
        member.Subgroup = static_cast<std::uint8_t>((guid - 1) % 5);
        proposal.Reservation.Participants.push_back(member);
    }
    std::array<std::size_t, 5> counts{1, 0, 0, 0, 0};
    std::map<std::uint64_t, std::size_t> current{{proposal.LeaderGuid, 0}};
    for (auto const& operation : PlanPveGroupAssembly(proposal))
    {
        if (operation.Kind == PveGroupOperationKind::JoinMember)
        {
            auto free = std::find_if(counts.begin(), counts.end(), [](auto count) { return count < 5; });
            ASSERT_NE(free, counts.end());
            ASSERT_TRUE(current.emplace(operation.Actor, std::distance(counts.begin(), free)).second);
            ++*free;
        }
        else if (operation.Kind == PveGroupOperationKind::ConfigureMember)
        {
            auto member =
                std::find_if(proposal.Reservation.Participants.begin(), proposal.Reservation.Participants.end(),
                             [&](auto const& value) { return value.Guid == operation.Actor; });
            ASSERT_NE(member, proposal.Reservation.Participants.end());
            auto found = current.find(operation.Actor);
            ASSERT_NE(found, current.end());
            if (found->second != member->Subgroup)
            {
                ASSERT_LT(counts[member->Subgroup], 5u);
                --counts[found->second];
                ++counts[member->Subgroup];
                found->second = member->Subgroup;
            }
        }
    }
    ASSERT_EQ(current.size(), 25u);
    for (auto count : counts)
        EXPECT_EQ(count, 5u);
    for (auto const& member : proposal.Reservation.Participants)
        EXPECT_EQ(current.at(member.Guid), member.Subgroup);
}

TEST(PveRunControllerTest, RandomFormationSealsAllPossibleMapsWithoutChoosingADestination)
{
    auto proposal = Testing::RandomProposal(Testing::Proposal().Reservation);
    EXPECT_TRUE(ValidPveFormationBaseline(proposal));
    EXPECT_EQ(proposal.Reservation.Run.Map, 0u);
    EXPECT_EQ(proposal.Reservation.Run.Instance, 0u);
    EXPECT_EQ(proposal.FormationBindings.size(), 2u);
    std::reverse(proposal.FormationBindings.begin(), proposal.FormationBindings.end());
    EXPECT_TRUE(ValidPveFormationBaseline(proposal));
}

TEST(PveRunControllerTest, RandomFormationRejectsPartialCoverageForeignBindingsAndPrematureDestinations)
{
    auto original = Testing::RandomProposal(Testing::Proposal().Reservation);
    using Mutation = std::function<void(PveRunProposal&)>;
    std::vector<Mutation> changes{[](auto& p) { p.FormationBindings.pop_back(); },
                                  [](auto& p) { p.Random->Coverage.pop_back(); },
                                  [](auto& p) { p.Random->Coverage.back().Cohort = Readiness::Unknown; },
                                  [](auto& p) { p.Random->Category.Slots.back().Content = Readiness::NotReady; },
                                  [](auto& p) { p.Reservation.Run.Map = 574; },
                                  [](auto& p) { p.Reservation.Run.Instance = 42; },
                                  [](auto& p) { p.Raid = true; },
                                  [](auto& p) { ++p.ProfileId; },
                                  [](auto& p) { ++p.FormationBindings.back().Members.back().SessionEpoch; },
                                  [](auto& p) { ++p.FormationBindings.back().Map; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto proposal = original;
        changes[index](proposal);
        EXPECT_FALSE(ValidPveFormationBaseline(proposal));
    }
}

TEST(PveRunControllerTest, AnOwnedClaimCannotBeUsedByAnotherRunOrAuthorityGeneration)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    EXPECT_FALSE(claims.Owns(owner, 1));
    ASSERT_TRUE(claims.Acquire(owner, {1, 2}));
    EXPECT_TRUE(claims.Owns(owner, 1));
    auto other = owner;
    ++other.AuthorityEpoch;
    EXPECT_FALSE(claims.Owns(other, 1));
    other = owner;
    other.Run = Testing::Id(2);
    EXPECT_FALSE(claims.Owns(other, 1));
    EXPECT_FALSE(claims.Owns(owner, 3));
    EXPECT_EQ(claims.Release(owner), 2u);
    EXPECT_FALSE(claims.Owns(owner, 1));
}

TEST(PveRunControllerTest, RandomFormationCannotReserveOrQueueOverACompatibleExistingSave)
{
    auto original = Testing::RandomProposal(Testing::Proposal().Reservation);
    ASSERT_TRUE(ValidPveFormationBaseline(original));
    for (std::size_t map = 0; map < original.FormationBindings.size(); ++map)
        for (bool permanent : {false, true})
        {
            SCOPED_TRACE(map);
            SCOPED_TRACE(permanent);
            auto proposal = original;
            auto& binding = proposal.FormationBindings[map];
            binding.DestinationInstance = 100;
            for (auto& member : binding.Members)
            {
                member.Instance = 100;
                member.ResetAt = 2000;
                member.Permanent = permanent;
            }
            auto fingerprint = PveNativeBindingFingerprint(proposal.FormationBindings);
            ASSERT_TRUE(fingerprint);  // Compatible shared progress; no malformed fingerprint shortcut.
            proposal.Reservation.Event.Detail = *fingerprint;
            EXPECT_FALSE(ValidPveFormationBaseline(proposal));
            PlayerbotsDatabasePool pool;
            PveRunRepository repository(pool);
            Testing::PveRunNativeProbe native;
            PveRunController controller(repository, native, 42, Testing::Id(99));
            EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
            EXPECT_EQ(native.Validations, 0u);
            EXPECT_EQ(native.Creations, 0u);
            EXPECT_EQ(controller.Runs(), 0u);
            EXPECT_FALSE(controller.Holds(proposal.LeaderGuid));
        }
}

TEST(PveRunControllerTest, ControlledClaimsRequireTheExactSessionAiControlAndSourceWitness)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    PveAuthoritySource source;
    PveClaimedControl current{1, 2, 3, 4, source.Capture()};
    ASSERT_TRUE(claims.Acquire(owner, {1}, std::vector<PveClaimedControl>{current}));
    EXPECT_TRUE(claims.HoldsControl(current));
    for (std::size_t changed = 0; changed < 5; ++changed)
    {
        auto other = current;
        if (changed == 0)
            ++other.Guid;
        if (changed == 1)
            ++other.SessionEpoch;
        if (changed == 2)
            ++other.AiEpoch;
        if (changed == 3)
            ++other.ControlEpoch;
        if (changed == 4)
            other.Authority = std::make_shared<std::atomic<bool>>(true);
        EXPECT_FALSE(claims.HoldsControl(other)) << changed;
    }
    auto foreign = owner;
    ++foreign.AuthorityEpoch;
    EXPECT_EQ(claims.Release(foreign), 0u);
    EXPECT_TRUE(claims.HoldsControl(current));
    EXPECT_EQ(claims.Release(owner), 1u);
    EXPECT_FALSE(claims.HoldsControl(current));
}

TEST(PveRunControllerTest, RevokedActorControlCannotRestrictANewOwnerButKeepsItsUncertainOrganizerClaim)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    PveAuthoritySource source;
    PveClaimedControl current{1, 2, 3, 4, source.Capture()};
    ASSERT_TRUE(claims.Acquire(owner, {1}, std::vector<PveClaimedControl>{current}));
    source.Revoke();
    EXPECT_FALSE(claims.HoldsControl(current));
    current.Authority = source.Capture();
    EXPECT_FALSE(claims.HoldsControl(current));
    EXPECT_TRUE(claims.Owns(owner, 1));
    EXPECT_FALSE(claims.BeginAutomatic(1));
    EXPECT_EQ(claims.Release(owner), 1u);
    ASSERT_TRUE(claims.Acquire(owner, {1}));  // An organizer-only claim grants no action restriction/authority.
    EXPECT_FALSE(claims.HoldsControl(current));
}

TEST(PveRunControllerTest, InvalidControlledCohortsCannotPartiallyAcquireOrReplaceAnyActor)
{
    PveActorClaims claims;
    auto owner = Testing::Proposal().Reservation.Run.Control;
    PveAuthoritySource source;
    std::vector<PveClaimedControl> original{{1, 2, 3, 4, source.Capture()}, {2, 2, 3, 4, source.Capture()}};
    using Mutation = std::function<void(std::vector<PveClaimedControl>&)>;
    std::vector<Mutation> changes{[](auto& values) { values.pop_back(); },
                                  [](auto& values) { values[1].Guid = 1; },
                                  [](auto& values) { values[1].Guid = 3; },
                                  [](auto& values) { values[1].SessionEpoch = 0; },
                                  [](auto& values) { values[1].AiEpoch = 0; },
                                  [](auto& values) { values[1].ControlEpoch = 0; },
                                  [](auto& values) { values[1].Authority.reset(); },
                                  [](auto& values)
                                  { values[1].Authority = std::make_shared<std::atomic<bool>>(false); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto values = original;
        changes[index](values);
        EXPECT_FALSE(claims.Acquire(owner, {1, 2}, values)) << index;
        EXPECT_EQ(claims.Size(), 0u);
    }
}

TEST(PveRunControllerTest, AdmissionNeedsEveryOriginalLogicalControlBeforeAnyNativeOrDatabaseWork)
{
    for (std::size_t index = 0; index < 5; ++index)
    {
        PlayerbotsDatabasePool pool;
        PveRunRepository repository(pool);
        Testing::PveRunNativeProbe native;
        PveRunController controller(repository, native, 42, Testing::Id(99));
        auto proposal = Testing::Proposal();
        proposal.Actors[index].ControlAuthority.reset();
        EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
        proposal.Actors[index].ControlAuthority = std::make_shared<std::atomic<bool>>(false);
        EXPECT_FALSE(controller.Submit(proposal, 20, 1000));
        EXPECT_EQ(native.Validations, 0u);
        EXPECT_EQ(native.Creations, 0u);
        EXPECT_EQ(repository.Pending(), 0u);
        EXPECT_EQ(controller.Runs(), 0u);
    }
}

TEST(PveRunControllerTest, StagedMapObservationsAreExactBoundedAndNeverAnActionPermit)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto observed = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Control, frame.Control);
    EXPECT_EQ(observed->DatabaseRevision, 45u);
    EXPECT_EQ(observed->Members.size(), 5u);
    EXPECT_NE(observed->Publication, 0u);
    EXPECT_FALSE(store.Read(frame.Group + 1, frame.ProfileId, frame.Instance, 1000));
    EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId + 1, frame.Instance, 1000));
    EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId, frame.Instance + 1, 1000));
    EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId, frame.Instance, 999));
    EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId, frame.Instance, 2501));
    EXPECT_FALSE(store.Publish(*observed, 1000));  // Only the store allocates publication identities.
    frame.PublishedAt = 1001;
    ++frame.DatabaseRevision;
    ASSERT_TRUE(store.Publish(frame, 1001));
    auto next = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    ASSERT_TRUE(next);
    EXPECT_GT(next->Publication, observed->Publication);
}

TEST(PveRunControllerTest, StagedMapFramesLoseValidityImmediatelyWithAnyOriginalOwnerWitness)
{
    for (std::size_t changed = 0; changed < 5; ++changed)
    {
        PveRunMapStore store;
        auto frame = StagedMapFrame();
        auto source = std::make_shared<std::atomic<bool>>(true);
        if (changed == 0)
            frame.RunAuthority = source;
        if (changed == 1)
            frame.Policy = source;
        if (changed == 2)
            frame.GroupAuthority = source;
        if (changed == 3)
            frame.Members[0].Actor.Authority = source;
        if (changed == 4)
            frame.Members[0].Actor.ControlAuthority = source;
        ASSERT_TRUE(store.Publish(frame, 1000));
        source->store(false);
        EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000)) << changed;
        store.Prune(1000);
        EXPECT_EQ(store.Size(), 0u);
    }
}

TEST(PveRunControllerTest, AStagedFrameCannotBeRetargetedOrRefreshAnotherSourceUnderTheSameFence)
{
    PveRunMapStore store;
    auto original = StagedMapFrame();
    ASSERT_TRUE(store.Publish(original, 1000));
    using Mutation = std::function<void(PveStagedRunFrame&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.Control.AuthorityEpoch; },
                                  [](auto& f) { --f.DatabaseRevision; },
                                  [](auto& f) { f.RunAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.Policy = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.GroupAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { ++f.Members[0].Actor.Ticket.Actor.SessionEpoch; },
                                  [](auto& f) { ++f.Members[0].Actor.Ticket.Actor.AiEpoch; },
                                  [](auto& f) { ++f.Members[0].Actor.AiControlEpoch; },
                                  [](auto& f)
                                  { f.Members[0].Actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(store.Publish(changed, 1000)) << index;
    }
    auto foreign = original.Control;
    ++foreign.AuthorityEpoch;
    EXPECT_FALSE(store.Remove(foreign));
    EXPECT_EQ(store.Size(), 1u);
    EXPECT_TRUE(store.Remove(original.Control));
    EXPECT_EQ(store.Size(), 0u);
}

TEST(PveRunControllerTest, StagedMapShapeCannotSubstituteHumansDuplicateActorsWrongProfilesOrPartialRoles)
{
    using Mutation = std::function<void(PveStagedRunFrame&)>;
    std::vector<Mutation> changes{[](auto& f) { f.Members.pop_back(); },
                                  [](auto& f) { f.Members[1].Actor.Ticket.Actor = f.Members[0].Actor.Ticket.Actor; },
                                  [](auto& f) { f.Members[0].Actor.Ticket.Actor.Human = true; },
                                  [](auto& f) { f.Members[0].Actor.ControllerGuid = 99; },
                                  [](auto& f) { ++f.Members[0].Actor.Ticket.Query.ProfileVersion; },
                                  [](auto& f) { ++f.Members[0].Actor.GroupGuid; },
                                  [](auto& f) { ++f.Members[0].Actor.InstanceId; },
                                  [](auto& f) { f.Members[0].Actor.PhaseMask = 0; },
                                  [](auto& f) { f.Members[0].Role = Role::Damage; },
                                  [](auto& f) { f.LeaseDeadline = 1000; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        PveRunMapStore store;
        auto frame = StagedMapFrame();
        changes[index](frame);
        EXPECT_FALSE(store.Publish(frame, 1000)) << index;
        EXPECT_EQ(store.Size(), 0u);
    }
}

TEST(PveRunControllerTest, MapObservationsCannotOutliveTheConservativeRenewDeadlineOrTheNativeSnapshotAge)
{
    PveLeaseWindow lease;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(lease.Acknowledge(frame.Control, 1000, 1005));
    EXPECT_EQ(lease.DispatchDeadline(frame.Control, 1005), 41005u);
    EXPECT_EQ(lease.DispatchDeadline(frame.Control, 41005), 0u);
    frame.LeaseDeadline = lease.DispatchDeadline(frame.Control, 1005);
    frame.PublishedAt = 1005;
    PveRunMapStore store;
    ASSERT_TRUE(store.Publish(frame, 1005));
    EXPECT_TRUE(store.Read(frame.Group, frame.ProfileId, frame.Instance, 2500));
    EXPECT_FALSE(store.Read(frame.Group, frame.ProfileId, frame.Instance, 2501));
    lease.Quarantine();
    EXPECT_EQ(lease.DispatchDeadline(frame.Control, 1006), 0u);
}

TEST(PveRunControllerTest, MapReadinessSurvivesOnlySourceStableRefreshAndNeverOutlivesItsLeaseOrNativeSource)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness report;
    report.Control = current->Control;
    report.Publication = current->Publication;
    report.SampledAt = 1000;
    report.State = Readiness::Unknown;
    report.Cohesion = Readiness::Ready;
    for (auto const& member : current->Members)
        report.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1500));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 999));
    auto foreign = frame.Control;
    ++foreign.AuthorityEpoch;
    EXPECT_FALSE(store.ReadReadiness(foreign, 1000));
    frame.PublishedAt = 1001;
    ASSERT_TRUE(store.Publish(frame, 1001));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1001));
    EXPECT_FALSE(store.PublishReadiness(report, 1001));  // An old publisher still cannot write to a new frame.
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    ASSERT_TRUE(current);
    report.Publication = current->Publication;
    report.SampledAt = 1001;
    ASSERT_TRUE(store.PublishReadiness(report, 1001));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1002);
    ASSERT_TRUE(current);
    report.Publication = current->Publication;
    report.SampledAt = 1002;
    ASSERT_TRUE(store.PublishReadiness(report, 1002));
    auto witness = std::const_pointer_cast<std::atomic<bool>>(current->Members[0].Actor.Authority);
    witness->store(false);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
    store.Prune(1002);
    EXPECT_EQ(store.Size(), 0u);
}

TEST(PveRunControllerTest, MapReadinessRequiresEveryOriginalActorRoleAndHonestAggregateState)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    EXPECT_EQ(store.ReadMap(frame.ProfileId, frame.Instance, 1000).size(), 1u);
    EXPECT_TRUE(store.ReadMap(frame.ProfileId, frame.Instance + 1, 1000).empty());
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness original;
    original.Control = current->Control;
    original.Publication = current->Publication;
    original.SampledAt = 1000;
    original.State = Readiness::NotReady;
    for (auto const& member : current->Members)
        original.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::NotReady, {}}});
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { r.Members.pop_back(); },
                                  [](auto& r) { r.Members[1].Actor = r.Members[0].Actor; },
                                  [](auto& r) { ++r.Members[0].Actor.SessionEpoch; },
                                  [](auto& r) { r.Members[0].AssignedRole = Role::Damage; },
                                  [](auto& r) { r.State = Readiness::Ready; },
                                  [](auto& r) { r.SampledAt = 999; },
                                  [](auto& r) { r.SampledAt = 1001; },
                                  [](auto& r) { ++r.Publication; },
                                  [](auto& r) { r.Members[0].Report.Issues.resize(257); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(store.PublishReadiness(report, 1000)) << index;
        EXPECT_FALSE(store.ReadReadiness(frame.Control, 1000));
    }
    ASSERT_TRUE(store.PublishReadiness(original, 1000));
    ASSERT_TRUE(store.Remove(frame.Control));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1000));
}

TEST(PveRunControllerTest, MapGoalAnchorsRejectForeignNativeIdentitiesPartialPairsPhaseAndExpiredSamples)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness original;
    original.Control = current->Control;
    original.Publication = current->Publication;
    original.SampledAt = 1000;
    original.Encounter = {PveObjectiveState::Pending, 1, false};
    original.Anchors.push_back({{23953, 126025}, 123, 1, {}, 1000, true, true});
    for (auto const& member : current->Members)
        original.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    ASSERT_TRUE(store.PublishReadiness(original, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { ++r.Anchors[0].Source.Spawn; },
                                  [](auto& r) { ++r.Anchors[0].Source.Entry; },
                                  [](auto& r) { r.Anchors[0].Guid = 0; },
                                  [](auto& r) { r.Anchors[0].Phase = 2; },
                                  [](auto& r) { r.Anchors[0].SampledAt = 1001; },
                                  [](auto& r) { r.Anchors[0].SampledAt = 499; },
                                  [](auto& r) { r.Anchors[0].Position[0] = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& r) { r.Encounter.Goal = 2; },
                                  [](auto& r) { r.Encounter.Goal = 99; },
                                  [](auto& r) { r.Encounter.State = PveObjectiveState::Unknown; },
                                  [](auto& r) { r.Encounter.State = PveObjectiveState::Satisfied; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(store.PublishReadiness(report, 1000)) << index;
    }
}

TEST(PveRunControllerTest, ARealPendingGoalCanLackLoadedAnchorsAndThePairedBossRequiresDistinctCompleteSources)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness report;
    report.Control = current->Control;
    report.Publication = current->Publication;
    report.SampledAt = 1000;
    report.Encounter = {PveObjectiveState::Pending, 2, false};
    for (auto const& member : current->Members)
        report.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto missing = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(missing);
    EXPECT_TRUE(missing->Anchors.empty());  // No fabricated source or gameplay authority from the goal alone.
    report.Anchors = {{{24200, 126023}, 123, 1, {}, 1000, true, true}, {{24201, 126024}, 124, 1, {}, 1000, true, true}};
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    report.Anchors[1].Guid = 123;
    EXPECT_FALSE(store.PublishReadiness(report, 1000));
    report.Anchors.pop_back();
    EXPECT_FALSE(store.PublishReadiness(report, 1000));
}

TEST(PveRunControllerTest, OrderedPackReadinessRetainsExactCompleteFreshSourcesWithoutGrantingBossCompletion)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness original;
    original.Control = current->Control;
    original.Publication = current->Publication;
    original.SampledAt = 1000;
    original.OrderedPacks = {PveObjectiveState::Pending, 4, false};
    original.OrderedPackAnchors = {{{24079, 125904}, 1, 1, {}, 1000, true, true},
                                   {{24079, 125905}, 2, 1, {}, 1000, true, true},
                                   {{24079, 125903}, 3, 1, {}, 1000, true, true}};
    for (auto const& member : current->Members)
        original.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    ASSERT_TRUE(store.PublishReadiness(original, 1000));
    auto observed = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Encounter.State, PveObjectiveState::Unknown);
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { r.OrderedPackAnchors.pop_back(); },
                                  [](auto& r) { std::swap(r.OrderedPackAnchors[0], r.OrderedPackAnchors[1]); },
                                  [](auto& r) { r.OrderedPackAnchors[0].Source.Spawn = 1; },
                                  [](auto& r) { r.OrderedPackAnchors[1].Guid = r.OrderedPackAnchors[0].Guid; },
                                  [](auto& r) { r.OrderedPackAnchors[0].Phase = 2; },
                                  [](auto& r) { r.OrderedPackAnchors[0].SampledAt = 499; },
                                  [](auto& r) { r.OrderedPacks.Goal = 99; },
                                  [](auto& r) { r.OrderedPacks = {PveObjectiveState::Satisfied, 0, false}; },
                                  [](auto& r) { r.OrderedPacks = {}; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(store.PublishReadiness(report, 1000)) << index;
    }
    original.OrderedPacks = {PveObjectiveState::Satisfied, 0, false};
    for (auto& anchor : original.OrderedPackAnchors)
        anchor.Alive = false;
    EXPECT_TRUE(store.PublishReadiness(original, 1000));
    auto source = original.OrderedPackAnchors.back().Source;
    original.OrderedPackAnchors.pop_back();
    original.OrderedPackRespawns.push_back({source, 1, 1000, 100000, 100100});
    EXPECT_TRUE(store.PublishReadiness(original, 1000));
    original.OrderedPackRespawns.back().RespawnAtSeconds = 100000;
    EXPECT_FALSE(store.PublishReadiness(original, 1000));
    original.OrderedPackRespawns.back().RespawnAtSeconds = 100100;
    original.OrderedPackRespawns.back().Source.Spawn = 1;
    EXPECT_FALSE(store.PublishReadiness(original, 1000));
}

TEST(PveRunControllerTest, OpeningPackReportRetainsActualEngagementCorpsesAndRespawnsWithoutGrantingPullReady)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = OpeningReadiness(*current);
    ASSERT_EQ(report.OpeningPack.State, PveObjectiveState::Pending);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained);
    ASSERT_TRUE(retained->OpeningPackSource);
    EXPECT_EQ(retained->OpeningPackSource->Anchors.size(), 2u);
    EXPECT_EQ(retained->State, Readiness::Unknown);
    EXPECT_EQ(retained->Encounter.State, PveObjectiveState::Unknown);
    auto& source = *report.OpeningPackSource;
    source.Engaged.push_back(source.Anchors.front().Guid);
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    ASSERT_TRUE(report.OpeningPack.InProgress);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    source.Engaged.clear();
    for (auto& anchor : source.Anchors)
        anchor.Alive = anchor.Targetable = false;
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    ASSERT_EQ(report.OpeningPack.State, PveObjectiveState::Satisfied);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto removed = source.Anchors.back().Source;
    source.Anchors.pop_back();
    source.Respawns.push_back({removed, 1, 1000, 100000, 100100});
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    source.Respawns.back().RespawnAtSeconds = 100000;
    EXPECT_FALSE(store.PublishReadiness(report, 1000));
}

TEST(PveRunControllerTest, OpeningPackPublisherRejectsForeignIncompleteDuplicateAndStaleNativeSources)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto original = OpeningReadiness(*current);
    using Mutation = std::function<void(PveOpeningPackSnapshot&)>;
    std::vector<Mutation> changes{[](auto& s) { ++s.Map; },
                                  [](auto& s) { ++s.Instance; },
                                  [](auto& s) { ++s.Difficulty; },
                                  [](auto& s) { ++s.Content.ProfileId; },
                                  [](auto& s) { ++s.Content.ProfileVersion; },
                                  [](auto& s) { s.Content.Values.clear(); },
                                  [](auto& s) { s.Phase = 2; },
                                  [](auto& s) { s.Anchors.pop_back(); },
                                  [](auto& s) { s.Anchors[1] = s.Anchors[0]; },
                                  [](auto& s) { s.Anchors[1].Guid = s.Anchors[0].Guid; },
                                  [](auto& s) { ++s.Anchors[0].Source.Spawn; },
                                  [](auto& s) { ++s.Anchors[0].Source.Entry; },
                                  [](auto& s) { s.Anchors[0].Guid = 0; },
                                  [](auto& s) { s.Anchors[0].Phase = 2; },
                                  [](auto& s) { s.Anchors[0].SampledAt = 499; },
                                  [](auto& s) { s.SampledAt = 499; },
                                  [](auto& s) { s.SampledAt = 1001; },
                                  [](auto& s) { s.Anchors[0].SampledAt = 1001; },
                                  [](auto& s) { s.Anchors[0].Position[0] = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& s) { s.Engaged = {999}; },
                                  [](auto& s) { s.Engaged = {s.Anchors[0].Guid, s.Anchors[0].Guid}; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](*report.OpeningPackSource);
        EXPECT_FALSE(store.PublishReadiness(report, 1000)) << index;
        EXPECT_FALSE(store.ReadReadiness(frame.Control, 1000)) << index;
    }
    ASSERT_TRUE(store.PublishReadiness(original, 1000));
}

TEST(PveRunControllerTest, OpeningPackDecisionMustMatchTheCompleteNativeSourceAndUnknownHasNoFacts)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto original = OpeningReadiness(*current);
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { r.OpeningPackSource.reset(); },
        [](auto& r) { ++r.OpeningPack.Goal; },
        [](auto& r) { r.OpeningPack.InProgress = true; },
        [](auto& r) { r.OpeningPack = {PveObjectiveState::Satisfied, 0, false}; },
        [](auto& r) { r.OpeningPack = {}; },
        [](auto& r) { r.OpeningPackSource->Engaged.push_back(r.OpeningPackSource->Anchors.front().Guid); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(store.PublishReadiness(report, 1000)) << index;
    }
    original.OpeningPack = {};
    original.OpeningPackSource.reset();
    ASSERT_TRUE(store.PublishReadiness(original, 1000));
    original.OpeningPack.Goal = PveUkEntryGuardGoal;
    EXPECT_FALSE(store.PublishReadiness(original, 1000));
    original.OpeningPack = {PveObjectiveState::Unknown, 0, true};
    EXPECT_FALSE(store.PublishReadiness(original, 1000));
}

TEST(PveRunControllerTest, OpeningPackReadReceiptExpiresWithItsEarliestNativeAnchorOrRespawnFact)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = OpeningReadiness(*current);
    report.OpeningPackSource->Anchors.front().SampledAt = 999;
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1499));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1500));
    report = OpeningReadiness(*current);
    auto& source = *report.OpeningPackSource;
    for (auto& anchor : source.Anchors)
        anchor.Alive = anchor.Targetable = false;
    auto removed = source.Anchors.back().Source;
    source.Anchors.pop_back();
    source.Respawns.push_back({removed, 1, 999, 100000, 100100});
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    ASSERT_EQ(report.OpeningPack.State, PveObjectiveState::Satisfied);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1499));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1500));
}

TEST(PveRunControllerTest, OpeningPullSelectsOnlyTheAssignedTankAndExactOriginalGuardWithoutChangingAnyReadiness)
{
    auto frame = ReadyOpeningFrame();
    auto report = ReadyOpeningReadiness(frame);  // Supplied complete assessment; not a production capacity provider.
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    auto candidate = SelectPveOpeningPullCandidate(frame, report, actor, 1000);
    ASSERT_TRUE(candidate);
    EXPECT_EQ(candidate->Tank, actor);
    EXPECT_EQ(candidate->Goal, PveUkEntryGuardGoal);
    EXPECT_EQ(candidate->Source.Entry, 23961u);
    EXPECT_EQ(candidate->Source.Spawn, 126047u);
    EXPECT_EQ(candidate->Target, 100u);
    EXPECT_EQ(report.State, Readiness::Ready);
    EXPECT_EQ(report.OpeningPack.State, PveObjectiveState::Pending);
    EXPECT_FALSE(report.OpeningPack.InProgress);
    for (std::size_t index = 1; index < frame.Members.size(); ++index)
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, frame.Members[index].Actor.Ticket.Actor, 1000));
    ++actor.SessionEpoch;
    EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
}

TEST(PveRunControllerTest, OpeningPullRetainsEveryUnknownOrBlockedReadinessAndRequiresCompleteHonestMemberReports)
{
    auto frame = ReadyOpeningFrame();
    auto original = ReadyOpeningReadiness(frame);
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { r.State = Readiness::Unknown; },
        [](auto& r) { r.State = Readiness::NotReady; },
        [](auto& r) { r.Cohesion = Readiness::Unknown; },
        [](auto& r) { r.Cohesion = Readiness::NotReady; },
        [](auto& r) { r.Members.pop_back(); },
        [](auto& r) { r.Members[1] = r.Members[0]; },
        [](auto& r) { ++r.Members[0].Actor.AiEpoch; },
        [](auto& r) { r.Members[0].AssignedRole = Role::Damage; },
        [](auto& r) { r.Members[0].Report.State = Readiness::Unknown; },
        [](auto& r) { r.Members[0].Report.State = Readiness::NotReady; },
        [](auto& r)
        { r.Members[0].Report.Issues.push_back({PveReadinessReason::PerformanceBudget, Readiness::Unknown, 0}); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
    }
}

TEST(PveRunControllerTest, OpeningPullCannotUseAnotherControlPublicationOldReportOrNativeFact)
{
    auto frame = ReadyOpeningFrame();
    auto original = ReadyOpeningReadiness(frame);
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { ++r.Control.AuthorityEpoch; },
                                  [](auto& r) { ++r.Publication; },
                                  [](auto& r) { r.SampledAt = 999; },
                                  [](auto& r) { r.SampledAt = 1001; },
                                  [](auto& r) { ++r.OpeningPackSource->Instance; },
                                  [](auto& r) { r.OpeningPackSource->Phase = 2; },
                                  [](auto& r) { r.OpeningPackSource->Anchors[0].SampledAt = 499; },
                                  [](auto& r) { r.OpeningPackSource->Anchors.pop_back(); },
                                  [](auto& r) { r.OpeningPackSource->Anchors[0].Source.Spawn = 1; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto report = original;
        changes[index](report);
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
    }
    EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, original, actor, 1501));
}

TEST(PveRunControllerTest, OpeningPullCannotStartForDeadGhostPausedFightingOrForeignMembers)
{
    auto original = ReadyOpeningFrame();
    auto report = ReadyOpeningReadiness(original);
    auto actor = original.Members.front().Actor.Ticket.Actor;
    using Mutation = std::function<void(PveStagedRunFrame&)>;
    std::vector<Mutation> changes{[](auto& f) { f.Members[4].Actor.Alive = false; },
                                  [](auto& f) { f.Members[4].Actor.Ghost = true; },
                                  [](auto& f) { f.Members[4].Actor.InCombat = true; },
                                  [](auto& f) { f.Members[4].Actor.Paused = true; },
                                  [](auto& f) { f.Members[4].Actor.Ticket.Actor.Human = true; },
                                  [](auto& f) { f.Members[4].Actor.Ticket.Actor = f.Members[0].Actor.Ticket.Actor; },
                                  [](auto& f) { f.Members[0].Role = Role::Damage; },
                                  [](auto& f) { f.Members[4].Role = Role::Tank; },
                                  [](auto& f) { ++f.ProfileVersion; },
                                  [](auto& f) { f.ProfileId = 631; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto frame = original;
        changes[index](frame);
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
    }
}

TEST(PveRunControllerTest, OpeningPullCannotStartFromNativeEngagementProgressedOrUnknownInstanceContent)
{
    auto frame = ReadyOpeningFrame();
    auto report = ReadyOpeningReadiness(frame);
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    auto& source = *report.OpeningPackSource;
    source.Engaged.push_back(source.Anchors[0].Guid);
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    ASSERT_TRUE(report.OpeningPack.InProgress);
    EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
    source.Engaged.clear();
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    for (std::size_t index = 0; index < source.Content.Values.size(); ++index)
    {
        source.Content.Values[index] = 1;
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
        source.Content.Values[index] = std::nullopt;
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
        source.Content.Values[index] = 0;
    }
}

TEST(PveRunControllerTest, OpeningPullTargetOrderUsesOriginalSpawnPriorityAndNeverUnattackableOrClearedGuards)
{
    auto frame = ReadyOpeningFrame();
    auto report = ReadyOpeningReadiness(frame);
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    auto& source = *report.OpeningPackSource;
    std::reverse(source.Anchors.begin(), source.Anchors.end());
    auto candidate = SelectPveOpeningPullCandidate(frame, report, actor, 1000);
    ASSERT_TRUE(candidate);
    EXPECT_EQ(candidate->Source.Spawn, 126047u);
    auto& first = source.Anchors.back();
    first.Targetable = false;
    EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
    first.Alive = false;
    candidate = SelectPveOpeningPullCandidate(frame, report, actor, 1000);
    ASSERT_TRUE(candidate);
    EXPECT_EQ(candidate->Source.Spawn, 126048u);
    source.Anchors.front().Alive = source.Anchors.front().Targetable = false;
    report.OpeningPack = SelectPveOpeningPackGoal(source, 1000);
    EXPECT_EQ(report.OpeningPack.State, PveObjectiveState::Satisfied);
    EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
}

TEST(PveRunControllerTest, OpeningPullCannotOutliveAnyOriginalRunGroupPolicyOrActorAuthority)
{
    for (int index = 0; index < 5; ++index)
    {
        auto frame = ReadyOpeningFrame();
        frame.RunAuthority = std::make_shared<std::atomic<bool>>(true);
        frame.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
        frame.Policy = std::make_shared<std::atomic<bool>>(true);
        frame.Members[0].Actor.Authority = std::make_shared<std::atomic<bool>>(true);
        frame.Members[0].Actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true);
        auto report = ReadyOpeningReadiness(frame);
        auto actor = frame.Members.front().Actor.Ticket.Actor;
        ASSERT_TRUE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
        auto witness = index == 0   ? frame.RunAuthority
                       : index == 1 ? frame.GroupAuthority
                       : index == 2 ? frame.Policy
                       : index == 3 ? frame.Members[0].Actor.Authority
                                    : frame.Members[0].Actor.ControlAuthority;
        std::const_pointer_cast<std::atomic<bool>>(witness)->store(false);
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000)) << index;
    }
}

TEST(PveRunControllerTest, OpeningPullCandidateUsesTheSameGateForNormalAndHeroicWithoutEnablingContent)
{
    auto frame = ReadyOpeningFrame();
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    for (std::uint8_t difficulty : {0, 1})
    {
        frame.Difficulty = difficulty;
        for (auto& member : frame.Members)
            member.Actor.Difficulty = difficulty;
        auto report = ReadyOpeningReadiness(frame);
        ASSERT_TRUE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
        report.State = Readiness::Unknown;  // Actual production capacity remains absent in both modes.
        EXPECT_FALSE(SelectPveOpeningPullCandidate(frame, report, actor, 1000));
    }
}

TEST(PveRunControllerTest, OpeningPullCandidateSurvivesOnlySourceStablePublicationRefreshWithoutRefreshingNativeFacts)
{
    PveRunMapStore store;
    auto frame = ReadyOpeningFrame();
    frame.Publication = 0;
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = ReadyOpeningReadiness(*current);  // Supplied value-only full readiness, no capacity inference.
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto actor = frame.Members.front().Actor.Ticket.Actor;
    ASSERT_TRUE(SelectPveOpeningPullCandidate(*current, report, actor, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    auto retained = store.ReadReadiness(frame.Control, 1001);
    ASSERT_TRUE(current && retained);
    EXPECT_EQ(retained->Publication, current->Publication);
    EXPECT_EQ(retained->SampledAt, 1000u);
    ASSERT_TRUE(retained->OpeningPackSource);
    EXPECT_EQ(retained->OpeningPackSource->SampledAt, 1000u);
    EXPECT_EQ(retained->OpeningPackSource->Anchors.front().SampledAt, 1000u);
    EXPECT_TRUE(SelectPveOpeningPullCandidate(*current, *retained, actor, 1001));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, StagedEntranceMetadataRequiresExactNativeDestinationAndFiniteNonemptyCoordinates)
{
    auto frame = StagedMapFrame();
    frame.Entrance = PveNativeEntrance{136, frame.ProfileId, frame.Difficulty, {10.0f, 20.0f, 30.0f, 0.0f}};
    ASSERT_TRUE(frame.IsCurrent(1000));
    using Mutation = std::function<void(PveNativeEntrance&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Dungeon = 0; },
                                  [](auto& value) { ++value.Map; },
                                  [](auto& value) { value.Difficulty = 2; },
                                  [](auto& value) { value.Position[0] = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& value) { value.Position[3] = std::numeric_limits<float>::infinity(); },
                                  [](auto& value) { value.Position = {}; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        PveRunMapStore store;
        auto invalid = frame;
        changes[index](*invalid.Entrance);
        EXPECT_FALSE(store.Publish(invalid, 1000)) << index;
    }
    frame.Entrance.reset();
    EXPECT_TRUE(frame.IsCurrent(1000));  // Absent geometry metadata does not fabricate movement permission.
}

TEST(PveRunControllerTest, NativeEntranceRefreshCannotRetainReadinessForAnOldSpatialPlan)
{
    auto frame = StagedMapFrame();
    frame.Entrance = PveNativeEntrance{136, frame.ProfileId, frame.Difficulty, {10.0f, 20.0f, 30.0f, 0.0f}};
    PveRunMapStore store;
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    PveRunMapReadiness report;
    report.Control = current->Control;
    report.Publication = current->Publication;
    report.SampledAt = 1000;
    report.State = Readiness::Unknown;
    report.Cohesion = Readiness::Ready;
    for (auto const& member : current->Members)
        report.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    ASSERT_TRUE(store.Publish(frame, 1001));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1001));
    frame.PublishedAt = 1002;
    frame.Entrance->Position[0] += 1.0f;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
    EXPECT_FALSE(store.PublishReadiness(report, 1002));
}

TEST(PveRunControllerTest, StagedSourceComparisonPreservesOnlyPublicationAndObservationRefreshes)
{
    auto original = StagedMapFrame();
    original.Entrance = PveNativeEntrance{136, 574, 0, {10.0f, 20.0f, 30.0f, 0.0f}};
    auto current = original;
    ++current.Publication;
    ++current.DatabaseRevision;
    ++current.PublishedAt;
    ++current.LeaseDeadline;
    for (auto& member : current.Members)
    {
        ++member.Actor.Ticket.Sequence;
        ++member.Actor.Ticket.SampledAt;
    }
    std::reverse(current.Members.begin(), current.Members.end());
    EXPECT_TRUE(HasSamePveStagedRunSource(original, current));
}

TEST(PveRunControllerTest, AStagedTaskCannotReuseAnotherActorPhaseQueryOrAuthoritySource)
{
    auto original = StagedMapFrame();
    original.Entrance = PveNativeEntrance{136, 574, 0, {10.0f, 20.0f, 30.0f, 0.0f}};
    using Mutation = std::function<void(PveStagedRunFrame&)>;
    std::vector<Mutation> changes{
        [](auto& value) { ++value.Control.AuthorityEpoch; },
        [](auto& value) { ++value.Group; },
        [](auto& value) { ++value.ProfileId; },
        [](auto& value) { ++value.ProfileVersion; },
        [](auto& value) { ++value.Instance; },
        [](auto& value) { ++value.Difficulty; },
        [](auto& value) { value.Entrance->Position[0] += 1.0f; },
        [](auto& value) { value.Entrance.reset(); },
        [](auto& value) { value.RunAuthority = std::make_shared<std::atomic<bool>>(true); },
        [](auto& value) { value.Policy = std::make_shared<std::atomic<bool>>(true); },
        [](auto& value) { value.GroupAuthority = std::make_shared<std::atomic<bool>>(true); },
        [](auto& value) { ++value.Members.front().Actor.Ticket.Actor.SessionEpoch; },
        [](auto& value) { ++value.Members.front().Actor.AiControlEpoch; },
        [](auto& value) { ++value.Members.front().Actor.AiSpatialEpoch; },
        [](auto& value) { ++value.Members.front().Actor.PhaseMask; },
        [](auto& value) { ++value.Members.front().Actor.Ticket.Generation; },
        [](auto& value) { value.Members.front().Actor.Ticket.Query.Spells.push_back(116); },
        [](auto& value) { value.Members.front().Actor.Authority = std::make_shared<std::atomic<bool>>(true); },
        [](auto& value) { value.Members.front().Actor.ControlAuthority = std::make_shared<std::atomic<bool>>(true); },
        [](auto& value) { value.Members.front().Role = Role::Unknown; },
        [](auto& value) { value.Members.pop_back(); },
    };
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        SCOPED_TRACE(index);
        auto current = original;
        changes[index](current);
        EXPECT_FALSE(HasSamePveStagedRunSource(original, current));
    }
    EXPECT_FALSE(HasSamePveStagedRunSource({}, {}));
}

TEST(PveRunControllerTest, OwnedInstanceFactsDoNotRequireLivingReadinessOrACommonCurrentMap)
{
    PveRunOwnershipStore store;
    auto frame = OwnedRunFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    for (auto const& member : frame.Members)
    {
        auto observed = store.Read(frame.Group, member.Actor, 1000);
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Control, frame.Control);
        EXPECT_EQ(observed->Instance, frame.Instance);
    }
    auto wrongActor = frame.Members.front().Actor;
    ++wrongActor.SessionEpoch;
    EXPECT_FALSE(store.Read(frame.Group, wrongActor, 1000));
    wrongActor = frame.Members.front().Actor;
    ++wrongActor.AiEpoch;
    EXPECT_FALSE(store.Read(frame.Group, wrongActor, 1000));
    EXPECT_FALSE(store.Read(frame.Group + 1, frame.Members.front().Actor, 1000));
    EXPECT_FALSE(store.Read(frame.Group, frame.Members.front().Actor, 999));
    EXPECT_TRUE(store.Read(frame.Group, frame.Members.front().Actor, 2500));
    EXPECT_FALSE(store.Read(frame.Group, frame.Members.front().Actor, 2501));
}

TEST(PveRunControllerTest, OwnedInstanceFactsExpireAtTheLeaseAndCannotOutliveAnyOriginalWitness)
{
    for (std::size_t changed = 0; changed < 4; ++changed)
    {
        auto frame = OwnedRunFrame();
        auto source = std::make_shared<std::atomic<bool>>(true);
        if (changed == 0)
            frame.RunAuthority = source;
        if (changed == 1)
            frame.Policy = source;
        if (changed == 2)
            frame.GroupAuthority = source;
        if (changed == 3)
            frame.Members[2].ControlAuthority = source;
        PveRunOwnershipStore store;
        ASSERT_TRUE(store.Publish(frame, 1000));
        source->store(false);
        EXPECT_FALSE(store.Read(frame.Group, frame.Members.front().Actor, 1000));
        store.Prune(1000);
        EXPECT_EQ(store.Size(), 0u);
    }
    auto frame = OwnedRunFrame(2000);
    frame.LeaseDeadline = 2100;
    PveRunOwnershipStore store;
    ASSERT_TRUE(store.Publish(frame, 2000));
    EXPECT_TRUE(store.Read(frame.Group, frame.Members.front().Actor, 2099));
    EXPECT_FALSE(store.Read(frame.Group, frame.Members.front().Actor, 2100));
}

TEST(PveRunControllerTest, OwnedInstanceRefreshCannotAdoptAnotherRunCohortOrAuthority)
{
    auto original = OwnedRunFrame();
    using Mutation = std::function<void(PveOwnedRunFrame&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.Control.AuthorityEpoch; },
                                  [](auto& f) { ++f.Control.ParticipantRevision; },
                                  [](auto& f) { ++f.Group; },
                                  [](auto& f) { ++f.ProfileId; },
                                  [](auto& f) { ++f.ProfileVersion; },
                                  [](auto& f) { ++f.Instance; },
                                  [](auto& f) { f.Difficulty = 1; },
                                  [](auto& f) { f.RunAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.Policy = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { f.GroupAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { ++f.Members[0].Actor.SessionEpoch; },
                                  [](auto& f) { ++f.Members[0].Actor.AiEpoch; },
                                  [](auto& f) { ++f.Members[0].ControlEpoch; },
                                  [](auto& f)
                                  { f.Members[0].ControlAuthority = std::make_shared<std::atomic<bool>>(true); },
                                  [](auto& f) { std::swap(f.Members[0].AssignedRole, f.Members[1].AssignedRole); }};
    for (auto const& change : changes)
    {
        PveRunOwnershipStore store;
        ASSERT_TRUE(store.Publish(original, 1000));
        auto changed = original;
        changed.PublishedAt = 1001;
        change(changed);
        EXPECT_FALSE(store.Publish(changed, 1001));
        ASSERT_TRUE(store.Read(original.Group, original.Members.front().Actor, 1001));
    }
}

TEST(PveRunControllerTest, OwnedInstanceShapeRejectsHumansDuplicatesMissingRolesAndUncommittedFacts)
{
    using Mutation = std::function<void(PveOwnedRunFrame&)>;
    for (auto const& change :
         std::vector<Mutation>{
             [](auto& f) { f.DatabaseRevision = 0; }, [](auto& f) { f.Instance = 0; },
             [](auto& f) { f.Members[0].Actor.Human = true; }, [](auto& f) { f.Members[1].Actor = f.Members[0].Actor; },
             [](auto& f) { f.Members[0].ControlEpoch = 0; }, [](auto& f) { f.Members[0].AssignedRole = Role::Damage; },
             [](auto& f) { f.Members[1].AssignedRole = Role::Unknown; }, [](auto& f) { f.Members.pop_back(); },
             [](auto& f) { f.Difficulty = 2; }})
    {
        PveRunOwnershipStore store;
        auto frame = OwnedRunFrame();
        change(frame);
        EXPECT_FALSE(store.Publish(frame, 1000));
        EXPECT_EQ(store.Size(), 0u);
    }
}

TEST(PveRunControllerTest, OwnedInstanceRefreshAcceptsOnlyForwardRevisionAndTimeWithoutRetargeting)
{
    PveRunOwnershipStore store;
    auto frame = OwnedRunFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto changed = frame;
    --changed.DatabaseRevision;
    changed.PublishedAt = 1001;
    EXPECT_FALSE(store.Publish(changed, 1001));
    changed = frame;
    changed.PublishedAt = 999;
    EXPECT_FALSE(store.Publish(changed, 999));
    changed = frame;
    ++changed.DatabaseRevision;
    changed.PublishedAt = 1001;
    std::reverse(changed.Members.begin(), changed.Members.end());
    ASSERT_TRUE(store.Publish(changed, 1001));
    EXPECT_EQ(store.Read(frame.Group, frame.Members.front().Actor, 1001)->DatabaseRevision, changed.DatabaseRevision);
    auto foreign = frame.Control;
    ++foreign.AuthorityEpoch;
    EXPECT_FALSE(store.Remove(foreign));
    EXPECT_TRUE(store.Remove(frame.Control));
    EXPECT_EQ(store.Size(), 0u);
}

TEST(PveRunControllerTest, OwnedInstanceFactsNeverAllowTwoRunsToPublishTheSameGroupOrActor)
{
    PveRunOwnershipStore store;
    auto frame = OwnedRunFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto other = frame;
    ++other.Control.Run.Bytes[0];
    EXPECT_FALSE(store.Publish(other, 1000));
    ++other.Group;
    EXPECT_FALSE(store.Publish(other, 1000));
    for (auto& member : other.Members)
        member.Actor.Guid += 100;
    ASSERT_TRUE(store.Publish(other, 1000));
    EXPECT_EQ(store.Size(), 2u);
}

TEST(PveRunControllerTest, OwnedInstanceObservationStorageIsBoundedAndPrunesExpiredFacts)
{
    PveRunOwnershipStore store;
    auto frame = OwnedRunFrame();
    for (std::size_t index = 0; index < PveRunOwnershipStore::MaximumFrames; ++index)
    {
        frame.Control.Run.Bytes[0] = static_cast<std::uint8_t>(index + 1);
        ++frame.Group;
        for (auto& member : frame.Members)
            member.Actor.Guid += 100;
        ASSERT_TRUE(store.Publish(frame, 1000));
    }
    EXPECT_EQ(store.Size(), PveRunOwnershipStore::MaximumFrames);
    ++frame.Control.Run.Bytes[0];
    ++frame.Group;
    for (auto& member : frame.Members)
        member.Actor.Guid += 100;
    EXPECT_FALSE(store.Publish(frame, 1000));
    store.Prune(2501);
    EXPECT_EQ(store.Size(), 0u);
    frame.PublishedAt = 2501;
    EXPECT_TRUE(store.Publish(frame, 2501));
}

TEST(PveRunControllerTest, RecoveryFactsRetainTheExactCohortAcrossOriginalInstanceAndSupportedExteriorGhosts)
{
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    frame.Members[0].Alive = false;
    frame.Members[0].Ghost = true;
    frame.Members[0].MapId = 571;
    frame.Members[0].InstanceId = 0;
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    auto report = store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000);
    ASSERT_TRUE(report);
    EXPECT_TRUE(report->Members[0].Ghost);
    EXPECT_EQ(report->Members[0].MapId, 571u);
    EXPECT_EQ(report->Members[1].InstanceId, frame.Owner.Instance);
    frame.Members[1].InCombat = true;  // Factual combat observations never themselves grant release.
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    EXPECT_TRUE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000)->Members[1].InCombat);
}

TEST(PveRunControllerTest, NexusRecoveryRequiresExteriorGhostAndExactInsideGroupInBothModes)
{
    for (auto difficulty : {0u, 1u})
    {
        PveRunOwnershipStore store;
        auto frame = RecoveryFrame();
        frame.Owner.ProfileId = 576;
        frame.Owner.Difficulty = difficulty;
        for (auto& actor : frame.Members)
        {
            actor.Ticket.Query.ProfileId = 576;
            actor.MapId = 576;
            actor.Difficulty = difficulty;
        }
        auto& ghost = frame.Members.front();
        ghost.MapId = 571;
        ghost.InstanceId = 0;
        ghost.Difficulty = 0;
        ghost.Alive = false;
        ghost.Ghost = true;
        ASSERT_TRUE(store.Publish(frame.Owner, 1000));
        ASSERT_TRUE(store.PublishRecovery(frame, 1000));
        ghost.Ghost = false;
        EXPECT_FALSE(frame.IsCurrent(1000));
        ghost.Ghost = true;
        ghost.InstanceId = frame.Owner.Instance;
        EXPECT_FALSE(frame.IsCurrent(1000));
        ghost.InstanceId = 0;
        frame.Members.back().Difficulty = 1u - difficulty;
        EXPECT_FALSE(frame.IsCurrent(1000));
    }
}

TEST(PveRunControllerTest, RecoveryFactsRejectMissingStaleForeignOrRevokedNativeActorSources)
{
    using Mutation = std::function<void(PveRunRecoveryFrame&)>;
    for (auto const& change :
         std::vector<Mutation>{
             [](auto& f) { f.Members.pop_back(); }, [](auto& f) { f.Members[1] = f.Members[0]; },
             [](auto& f) { ++f.Members[0].Ticket.Actor.SessionEpoch; }, [](auto& f) { ++f.Members[0].AiControlEpoch; },
             [](auto& f) { ++f.Members[0].GroupGuid; }, [](auto& f) { f.Members[0].ControllerGuid = 99; },
             [](auto& f) { f.Members[0].Paused = true; }, [](auto& f) { f.Members[0].Ghost = true; }, [](auto& f)
             { f.Members[0].Ticket.SampledAt = 0; }, [](auto& f) { ++f.Members[0].Ticket.Query.ProfileVersion; },
             [](auto& f) { f.Members[0].ControlAuthority = std::make_shared<std::atomic<bool>>(true); },
             [](auto& f) { f.Members[0].Authority = std::make_shared<std::atomic<bool>>(false); },
             [](auto& f) { ++f.Members[0].InstanceId; }, [](auto& f) { f.Members[0].Difficulty = 1; },
             [](auto& f)
             {
                 f.Members[0].MapId = 571;
                 f.Members[0].InstanceId = 0;
             },
             [](auto& f)
             {
                 f.Members[0].MapId = 575;
                 f.Members[0].Ghost = true;
                 f.Members[0].Alive = false;
             }})
    {
        PveRunOwnershipStore store;
        auto frame = RecoveryFrame();
        ASSERT_TRUE(store.Publish(frame.Owner, 1000));
        change(frame);
        EXPECT_FALSE(store.PublishRecovery(frame, 1000));
        EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000));
    }
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    auto source = std::make_shared<std::atomic<bool>>(true);
    frame.Members[3].Authority = source;
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    source->store(false);
    EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000));
    EXPECT_TRUE(store.Read(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000));
}

TEST(PveRunControllerTest, RecoveryFactsCannotCreateOwnershipOrReplaceTheCurrentRunInstanceOrDatabaseRevision)
{
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    EXPECT_FALSE(store.PublishRecovery(frame, 1000));
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    using Mutation = std::function<void(PveRunRecoveryFrame&)>;
    for (auto const& change :
         std::vector<Mutation>{[](auto& f) { ++f.Owner.Control.AuthorityEpoch; },
                               [](auto& f) { ++f.Owner.DatabaseRevision; },
                               [](auto& f)
                               {
                                   ++f.Owner.Group;
                                   for (auto& m : f.Members)
                                       ++m.GroupGuid;
                               },
                               [](auto& f)
                               {
                                   ++f.Owner.Instance;
                                   for (auto& m : f.Members)
                                       ++m.InstanceId;
                               },
                               [](auto& f) { f.Owner.RunAuthority = std::make_shared<std::atomic<bool>>(true); }})
    {
        auto wrong = frame;
        change(wrong);
        EXPECT_FALSE(store.PublishRecovery(wrong, 1000));
    }
    EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group + 1, frame.Owner.Members.front().Actor, 1000));
}

TEST(PveRunControllerTest, RecoveryFactsCannotRefreshPastSamplesOrOutliveTheirNativeSourcesAndLease)
{
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    auto refreshed = frame;
    refreshed.Owner.PublishedAt = 1500;
    for (auto& snapshot : refreshed.Members)
        snapshot.Ticket.SampledAt = 1500;
    ASSERT_TRUE(store.Publish(refreshed.Owner, 1500));
    ASSERT_TRUE(store.PublishRecovery(refreshed, 1500));
    EXPECT_FALSE(store.PublishRecovery(frame, 1500));
    EXPECT_TRUE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 3000));
    EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 3001));
    auto foreign = frame.Owner.Control;
    ++foreign.AuthorityEpoch;
    EXPECT_FALSE(store.RemoveRecovery(foreign));
    EXPECT_TRUE(store.RemoveRecovery(frame.Owner.Control));
    EXPECT_TRUE(store.Read(frame.Owner.Group, frame.Owner.Members.front().Actor, 1500));
}

TEST(PveRunControllerTest, RemovingOrPruningOwnershipAlsoRetiresAllRecoveryObservations)
{
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    ASSERT_TRUE(store.Remove(frame.Owner.Control));
    EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 1000));
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    store.Prune(2501);
    EXPECT_EQ(store.Size(), 0u);
    EXPECT_FALSE(store.ReadRecovery(frame.Owner.Group, frame.Owner.Members.front().Actor, 2501));
}

TEST(PveRunControllerTest, NativeRaidRosterFramesAcceptTheMatchingTenAndTwentyFiveMemberModes)
{
    for (auto mode : {RAID_DIFFICULTY_10MAN_NORMAL, RAID_DIFFICULTY_25MAN_NORMAL, RAID_DIFFICULTY_10MAN_HEROIC,
                      RAID_DIFFICULTY_25MAN_HEROIC})
    {
        SCOPED_TRACE(static_cast<unsigned>(mode));
        auto members = mode == RAID_DIFFICULTY_10MAN_NORMAL || mode == RAID_DIFFICULTY_10MAN_HEROIC ? 10u : 25u;
        auto staged = RaidMapFrame(members, mode);
        EXPECT_TRUE(staged.IsCurrent(1000));
        EXPECT_TRUE(OwnerForMapFrame(staged).IsCurrent(1000));
        EXPECT_TRUE(RecoveryForMapFrame(staged).IsCurrent(1000));
        auto reordered = staged;
        std::reverse(reordered.Members.begin(), reordered.Members.end());
        EXPECT_TRUE(HasSamePveStagedRunSource(staged, reordered));
    }
}

TEST(PveRunControllerTest, RosterFramesCannotTreatADeclaredRaidAsAnOrdinaryFiveMemberDungeonOrUnknownProfile)
{
    ASSERT_TRUE(StagedMapFrame().IsCurrent(1000));
    for (auto profile : {631u, 999999u})
    {
        auto staged = StagedMapFrame();
        staged.ProfileId = profile;
        for (auto& member : staged.Members)
        {
            member.Actor.MapId = profile;
            member.Actor.Ticket.Query.ProfileId = profile;
        }
        EXPECT_FALSE(staged.IsCurrent(1000)) << profile;
        EXPECT_FALSE(OwnerForMapFrame(staged).IsCurrent(1000)) << profile;
    }
    auto staleVersion = StagedMapFrame();
    staleVersion.ProfileVersion = 99;
    for (auto& member : staleVersion.Members)
        member.Actor.Ticket.Query.ProfileVersion = 99;
    EXPECT_FALSE(staleVersion.IsCurrent(1000));
    EXPECT_FALSE(OwnerForMapFrame(staleVersion).IsCurrent(1000));
    auto unsupported = RaidMapFrame(10, RAID_DIFFICULTY_10MAN_HEROIC);
    unsupported.ProfileId = 533;  // Native Naxxramas has no heroic mode.
    for (auto& member : unsupported.Members)
    {
        member.Actor.MapId = unsupported.ProfileId;
        member.Actor.Ticket.Query.ProfileId = unsupported.ProfileId;
    }
    EXPECT_FALSE(unsupported.IsCurrent(1000));
    EXPECT_FALSE(OwnerForMapFrame(unsupported).IsCurrent(1000));
}

TEST(PveRunControllerTest, RaidMapReadinessRequiresEveryOriginalActorAndRetainsUnknownCapacity)
{
    for (auto members : {10u, 25u})
    {
        auto frame = RaidMapFrame(members, members == 10 ? RAID_DIFFICULTY_10MAN_NORMAL : RAID_DIFFICULTY_25MAN_NORMAL);
        PveRunMapStore store;
        ASSERT_TRUE(store.Publish(frame, 1000));
        auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
        ASSERT_TRUE(current);
        PveRunMapReadiness report;
        report.Control = current->Control;
        report.Publication = current->Publication;
        report.SampledAt = 1000;
        report.State = Readiness::Unknown;
        report.Cohesion = Readiness::Ready;
        for (auto const& member : current->Members)
            report.Members.push_back({member.Actor.Ticket.Actor, member.Role, {Readiness::Unknown, {}}});
        ASSERT_TRUE(store.PublishReadiness(report, 1000));
        auto observed = store.ReadReadiness(frame.Control, 1000);
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Members.size(), members);
        EXPECT_EQ(observed->State, Readiness::Unknown);
        auto missing = report;
        missing.Members.pop_back();
        EXPECT_FALSE(store.PublishReadiness(missing, 1000));
        report.Members.back() = report.Members.front();
        EXPECT_FALSE(store.PublishReadiness(report, 1000));
    }
}

TEST(PveRunControllerTest, RaidRecoverySurvivesOnlySourceStableOwnerRefreshAndNeverRevivedAuthority)
{
    for (auto members : {10u, 25u})
    {
        auto staged =
            RaidMapFrame(members, members == 10 ? RAID_DIFFICULTY_10MAN_NORMAL : RAID_DIFFICULTY_25MAN_NORMAL);
        auto recovery = RecoveryForMapFrame(staged);
        PveRunOwnershipStore store;
        ASSERT_TRUE(store.Publish(recovery.Owner, 1000));
        ASSERT_TRUE(store.PublishRecovery(recovery, 1000));
        auto actor = recovery.Owner.Members.back().Actor;
        ASSERT_TRUE(store.ReadRecovery(recovery.Owner.Group, actor, 1000));
        auto refreshed = recovery.Owner;
        ++refreshed.DatabaseRevision;
        refreshed.PublishedAt = 1001;
        ASSERT_TRUE(store.Publish(refreshed, 1001));
        EXPECT_TRUE(store.ReadRecovery(refreshed.Group, actor, 1001));
        auto control = std::const_pointer_cast<std::atomic<bool>>(refreshed.Members.back().ControlAuthority);
        control->store(false);
        EXPECT_FALSE(store.ReadRecovery(refreshed.Group, actor, 1001));
    }
}

TEST(PveRunControllerTest, RaidSubgroupsAndMinimumRolesRemainBoundedWithoutInventingCapacity)
{
    auto original = RaidMapFrame(25, RAID_DIFFICULTY_25MAN_NORMAL);
    ASSERT_TRUE(original.IsCurrent(1000));
    ASSERT_TRUE(OwnerForMapFrame(original).IsCurrent(1000));
    for (unsigned kind = 0; kind < 5; ++kind)
    {
        auto invalid = original;
        if (kind == 0)
            invalid.Members.front().Actor.Subgroup = 5;
        if (kind == 1)
            invalid.Members[5].Actor.Subgroup = 0;  // A sixth actor in subgroup0.
        if (kind == 2)
            invalid.Members.front().Role = Role::Damage;  // Only one remaining tank.
        if (kind == 3)
            invalid.Members[2].Role = Role::Damage;  // Only three remaining healers.
        if (kind == 4)
            invalid.Members.pop_back();
        EXPECT_FALSE(invalid.IsCurrent(1000)) << kind;
        EXPECT_FALSE(OwnerForMapFrame(invalid).IsCurrent(1000)) << kind;
    }
    auto changed = original;
    std::swap(changed.Members[0].Actor.Subgroup, changed.Members[5].Actor.Subgroup);
    ASSERT_TRUE(changed.IsCurrent(1000));
    EXPECT_FALSE(HasSamePveStagedRunSource(original, changed));
}

TEST(PveRunControllerTest, RaidRecoveryCannotReuseFactsAcrossAnOwnerSubgroupChange)
{
    auto staged = RaidMapFrame(25, RAID_DIFFICULTY_25MAN_NORMAL);
    auto recovery = RecoveryForMapFrame(staged);
    ASSERT_TRUE(recovery.IsCurrent(1000));
    auto invalid = recovery;
    invalid.Members.front().Subgroup = 1;
    EXPECT_FALSE(invalid.IsCurrent(1000));
    PveRunOwnershipStore store;
    ASSERT_TRUE(store.Publish(recovery.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(recovery, 1000));
    auto actor = recovery.Owner.Members.front().Actor;
    ASSERT_TRUE(store.ReadRecovery(recovery.Owner.Group, actor, 1000));
    auto owner = recovery.Owner;
    std::swap(owner.Members[0].Subgroup, owner.Members[5].Subgroup);
    ++owner.DatabaseRevision;
    owner.PublishedAt = 1001;
    ASSERT_TRUE(owner.IsCurrent(1001));
    // Ownership is immutable within its fence. A real group change revokes its source;
    // the changed subgroup must not overwrite the old owner under the same fence.
    EXPECT_FALSE(store.Publish(owner, 1001));
    auto group = std::const_pointer_cast<std::atomic<bool>>(recovery.Owner.GroupAuthority);
    group->store(false);
    EXPECT_FALSE(store.ReadRecovery(owner.Group, actor, 1001));
    EXPECT_FALSE(store.PublishRecovery(recovery, 1001));
}

namespace
{
PveRunMapReadiness HealingTargetReadiness(PveStagedRunFrame const& frame)
{
    auto report = OpeningReadiness(frame);
    PveHealingTargetFact fact;
    fact.Source = {frame.Members[1].Actor.Ticket.Actor, frame.Members[0].Actor.Ticket.Actor, 2060, 48063, 0};
    fact.CanonicalRoot = 2060;
    fact.Group = frame.Group;
    fact.MapId = frame.ProfileId;
    fact.InstanceId = frame.Instance;
    fact.Difficulty = frame.Difficulty;
    fact.CasterPhaseMask = fact.RecipientPhaseMask = 1;
    fact.CasterHealth = fact.CasterMaximumHealth = 1000;
    fact.RecipientHealth = 5000;
    fact.RecipientMaximumHealth = 10000;
    fact.SampledAt = report.SampledAt;
    fact.Done = {100, 200};
    fact.Taken = {50, 100};
    fact.IfCritical = SupportDirectHealStageRange{75, 150};
    fact.IfTakenUnchanged =
        PreviewSupportHealHealthStage(fact.Taken, 25, fact.RecipientHealth, fact.RecipientMaximumHealth);
    fact.IfCriticalUnchanged =
        PreviewSupportHealHealthStage(*fact.IfCritical, 25, fact.RecipientHealth, fact.RecipientMaximumHealth);
    report.HealingTargets = std::vector{fact};
    return report;
}
}  // namespace

TEST(PveRunControllerTest, HealingTargetReportsRequireExactFrameRolesIdentityAndDomain)
{
    auto frame = StagedMapFrame();
    auto authority = std::make_shared<std::atomic<bool>>(true);
    frame.RunAuthority = authority;
    frame.Publication = 1;
    auto original = HealingTargetReadiness(frame);
    ASSERT_TRUE(IsPveHealingTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { r.HealingTargets->front().IfTakenUnchanged->AfterAbsorb.Minimum += 1; },
        [](auto& r) { r.HealingTargets->front().IfCriticalUnchanged->RecipientHealth += 1; },
        [](auto& r) { r.HealingTargets->front().IfCritical.reset(); },
        [](auto& r) { ++r.Publication; },
        [](auto& r) { ++r.Control.AuthorityEpoch; },
        [](auto& r) { ++r.HealingTargets->front().Source.Caster.SessionEpoch; },
        [](auto& r) { ++r.HealingTargets->front().Source.Recipient.AiEpoch; },
        [](auto& r) { r.HealingTargets->front().Source.Caster = r.HealingTargets->front().Source.Recipient; },
        [](auto& r) { ++r.HealingTargets->front().Group; },
        [](auto& r) { ++r.HealingTargets->front().MapId; },
        [](auto& r) { ++r.HealingTargets->front().InstanceId; },
        [](auto& r) { ++r.HealingTargets->front().Difficulty; },
        [](auto& r) { r.HealingTargets->front().CanonicalRoot = 99999; },
        [](auto& r) { r.HealingTargets->front().RecipientPhaseMask = 2; },
        [](auto& r) { r.HealingTargets->front().IfCritical = SupportDirectHealStageRange{200, 100}; },
        [](auto& r) { r.HealingTargets->front().IfCritical = SupportDirectHealStageRange{0, 2147483648u}; }};
    for (auto const& change : changes)
    {
        auto changed = original;
        change(changed);
        EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    }
    EXPECT_TRUE(IsPveHealingTargetsReportCurrent(original, frame, 1500));
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(original, frame, 1501));
    authority->store(false);
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(original, frame, 1000));
}

TEST(PveRunControllerTest, HealingTargetReportsRejectDuplicatesOversizeMissingAndFutureSamples)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = HealingTargetReadiness(frame);
    auto changed = original;
    changed.HealingTargets.reset();
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.HealingTargets->clear();
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.HealingTargets->push_back(changed.HealingTargets->front());
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.HealingTargets->back().Source.LearnedSpell = 48062;
    changed.HealingTargets->push_back(original.HealingTargets->front());
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));  // Same root cannot double count ranks.
    changed = original;
    changed.HealingTargets->resize(PveHealingTargetFact::MaximumFacts + 1, changed.HealingTargets->front());
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.HealingTargets->front().SampledAt = 1001;
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1001));
    changed = original;
    changed.HealingTargets->front().SampledAt = 999;
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.HealingTargets->front().RecipientHealth = 10001;
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(changed, frame, 1000));
}

TEST(PveRunControllerTest, HealingTargetReportsPublishOnlyAsCurrentFactsWithoutGrantingReadiness)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto published = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(published);
    auto report = HealingTargetReadiness(*published);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto read = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(read && read->HealingTargets);
    EXPECT_EQ(read->State, Readiness::Unknown);
    EXPECT_EQ(read->HealingTargets->size(), 1u);
    auto wrong = report;
    wrong.HealingTargets->front().Source.Recipient = published->Members.back().Actor.Ticket.Actor;
    EXPECT_FALSE(store.PublishReadiness(wrong, 1000));
    wrong = report;
    wrong.HealingTargets->front().Group = 0;
    EXPECT_FALSE(store.PublishReadiness(wrong, 1000));
    report.HealingTargets.reset();  // Optional data remains unavailable for unsupported/no-heal parties.
    EXPECT_TRUE(store.PublishReadiness(report, 1000));
}

TEST(PveRunControllerTest, HealingTargetReportsRequireASharedActualPhaseBit)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    for (auto& member : frame.Members)
        member.Actor.PhaseMask = 7;
    ASSERT_TRUE(frame.IsCurrent(1000));
    auto report = HealingTargetReadiness(frame);
    auto& fact = report.HealingTargets->front();
    for (std::uint32_t caster = 1; caster < 8; ++caster)
        for (std::uint32_t recipient = 1; recipient < 8; ++recipient)
            for (std::uint32_t common = 1; common < 8; ++common)
            {
                fact.CasterPhaseMask = caster;
                fact.RecipientPhaseMask = recipient;
                auto expected = (caster & recipient & common) != 0;
                EXPECT_EQ(
                    fact.IsCurrent(fact.Source, fact.Group, fact.MapId, fact.InstanceId, fact.Difficulty, common, 1000),
                    expected)
                    << caster << '/' << recipient << '/' << common;
            }
    fact.CasterPhaseMask = 2;
    fact.RecipientPhaseMask = 4;
    EXPECT_FALSE(IsPveHealingTargetsReportCurrent(report, frame, 1000));
    fact.CasterPhaseMask = 6;
    EXPECT_TRUE(IsPveHealingTargetsReportCurrent(report, frame, 1000));
    RecordProperty("native_healing_target_phase_intersections", 343);
    RecordProperty("native_healing_target_phase_capacity_granted", 0);
}

namespace
{
PveRunMapReadiness NpcMeleeDoneReadiness(PveStagedRunFrame const& frame)
{
    auto report = OpeningReadiness(frame);
    auto& opening = *report.OpeningPackSource;
    report.NpcMeleeDoneTargets.emplace();
    for (auto const& anchor : opening.Anchors)
    {
        PveOpeningNpcCombatFact npc;
        npc.Guid = anchor.Guid;
        npc.SampledAt = anchor.SampledAt;
        npc.Level = 80;
        npc.Health = npc.MaximumHealth = 1000;
        npc.SchoolMask = 1;
        npc.MaximumDamage = {200.0f, 0.0f};
        npc.ArmorBaseline = true;
        PveNpcScheduledCast cast;
        cast.Input.Spell = 57846;
        cast.Input.SchoolMask = 1;
        cast.Input.DamageClass = 2;
        cast.Input.Effects[0] = SupportEffectBaseRange{31, 0, 0, 0, 0, 110, 110, 0};
        cast.Input.WeaponPercentStage = PveNpcWeaponPercentStage{110, 220};
        npc.ScheduledCasts = std::vector{cast};
        opening.Combat.push_back(npc);
        PveNpcMeleeDoneTargetFact fact;
        fact.CasterGuid = npc.Guid;
        fact.Spell = cast.Input.Spell;
        fact.Recipient = frame.Members[0].Actor.Ticket.Actor;
        fact.RecipientPhaseMask = 1;
        fact.RecipientHealth = 5000;
        fact.RecipientMaximumHealth = 10000;
        fact.SampledAt = report.SampledAt;
        fact.Weapon = *cast.Input.WeaponPercentStage;
        fact.Done = PreviewPveNpcMeleeDoneStage(fact.Weapon, 10, 1.25f);
        fact.Taken = PreviewPveNpcMeleeTakenStage(*fact.Done, 5, 0.6f);
        report.NpcMeleeDoneTargets->push_back(fact);
    }
    return report;
}
PveRunMapReadiness NpcBasicMeleeReadiness(PveStagedRunFrame const& frame)
{
    auto report = NpcMeleeDoneReadiness(frame);
    report.NpcMeleeDoneTargets.reset();
    report.NpcBasicMeleeTargets.emplace();
    for (auto& npc : report.OpeningPackSource->Combat)
    {
        npc.MinimumDamage = {100.0f, 0.0f};
        PveNpcBasicMeleeTargetFact fact;
        fact.CasterGuid = npc.Guid;
        fact.Recipient = frame.Members[0].Actor.Ticket.Actor;
        fact.RecipientPhaseMask = 1;
        fact.RecipientHealth = 5000;
        fact.RecipientMaximumHealth = 10000;
        fact.SampledAt = report.SampledAt;
        auto raw = PreviewPveNpcBasicMeleeWeaponRange(npc.MinimumDamage[0], npc.MaximumDamage[0]);
        EXPECT_TRUE(raw);
        if (raw)
            if (auto done = PreviewPveNpcMeleeDoneStage(*raw, 10, 1.25f))
                fact.Stage = PreviewPveNpcMeleeTakenStage(*done, 5, 0.6f);
        report.NpcBasicMeleeTargets->push_back(fact);
    }
    return report;
}
PveRunMapReadiness NpcDirectSpellReadiness(PveStagedRunFrame const& frame)
{
    auto report = NpcMeleeDoneReadiness(frame);
    report.NpcMeleeDoneTargets.reset();
    report.NpcDirectSpellTargets.emplace();
    for (auto& npc : report.OpeningPackSource->Combat)
    {
        PveNpcScheduledCast cast;
        cast.Input.Spell = 42780;
        cast.Input.SchoolMask = 1;
        cast.Input.DamageClass = 2;
        cast.Input.Effects[0] = SupportEffectBaseRange{2, 0, 0, 0, 0, 950, 1050, 0};
        npc.ScheduledCasts->push_back(cast);
        PveNpcDirectSpellTargetFact fact;
        fact.CasterGuid = npc.Guid;
        fact.Spell = cast.Input.Spell;
        fact.Recipient = frame.Members[0].Actor.Ticket.Actor;
        fact.RecipientPhaseMask = 1;
        fact.RecipientHealth = 5000;
        fact.RecipientMaximumHealth = 10000;
        fact.SampledAt = report.SampledAt;
        fact.Base = *cast.Input.Effects[0];
        fact.Stage = PveNpcDirectSpellDamageStage{fact.Spell, 0, fact.Base, {950, 1050}, {950, 1050}};
        report.NpcDirectSpellTargets->push_back(fact);
    }
    return report;
}
void SupplyMagePercentSpell(PveStagedRunFrame& frame)
{
    auto& caster = frame.Members[2].Actor;
    caster.Class = 8;  // Native Mage class.
    caster.Level = 80;
    caster.Ticket.Query.Spells = {116};
    PveSpellFact spell;
    spell.RequestedSpell = 116;
    spell.LearnedSpell = 42842;
    spell.Knowledge = Readiness::Ready;
    spell.Scaling.emplace();
    spell.Scaling->Spell = spell.LearnedSpell;
    spell.Scaling->CasterLevel = 80;
    spell.Scaling->SchoolMask = 16;
    spell.Scaling->DamageClass = 1;          // Native magic.
    spell.Scaling->SpellFamily = 3;          // Native Mage.
    spell.Scaling->EffectTypes = {6, 2, 6};  // Original Frostbolt: slow aura / SCHOOL_DAMAGE / aura.
    caster.Spells.push_back(spell);
}

PveRunMapReadiness MagePercentReadiness(PveStagedRunFrame const& frame)
{
    auto report = NpcMeleeDoneReadiness(frame);
    report.MageDamagePercentTargets.emplace();
    auto const& caster = frame.Members[2].Actor;
    for (auto const& npc : report.OpeningPackSource->Combat)
    {
        PveMageDamagePercentTargetFact fact;
        fact.Caster = caster.Ticket.Actor;
        fact.RequestedSpell = 116;
        fact.LearnedSpell = 42842;
        fact.CasterPhaseMask = caster.PhaseMask;
        fact.CasterLevel = caster.Level;
        fact.CasterHealth = 5000;
        fact.CasterMaximumHealth = 10000;
        fact.RecipientGuid = npc.Guid;
        fact.RecipientPhaseMask = 1;
        fact.RecipientLevel = npc.Level;
        fact.RecipientHealth = npc.Health;
        fact.RecipientMaximumHealth = npc.MaximumHealth;
        fact.SampledAt = report.SampledAt;
        fact.Percent = 1.12f;
        report.MageDamagePercentTargets->push_back(fact);
    }
    return report;
}
}  // namespace

TEST(PveRunControllerTest, MageDamagePercentReportsClassifyActualRankMetadataIndependentlyFromAmountAndOutput)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    auto spell = frame.Members[2].Actor.Spells.back();
    ASSERT_TRUE(IsPveMageDirectSpellFact(spell));
    EXPECT_FALSE(spell.Effects[0]);
    spell.Scaling->OutputSpellModifiers.reset();
    EXPECT_TRUE(IsPveMageDirectSpellFact(spell));
    using Mutation = std::function<void(PveSpellFact&)>;
    std::vector<Mutation> changes{[](auto& s) { s.Knowledge = Readiness::Unknown; },
                                  [](auto& s) { s.LearnedSpell = 0; },
                                  [](auto& s) { s.RequestedSpell = 0; },
                                  [](auto& s) { s.Scaling.reset(); },
                                  [](auto& s) { ++s.Scaling->Spell; },
                                  [](auto& s) { s.Scaling->SpellFamily = 5; },
                                  [](auto& s) { s.Scaling->DamageClass = 2; },
                                  [](auto& s) { s.Scaling->EffectTypes = {6, 0, 0}; },
                                  [](auto& s) { s.Scaling->SchoolMask = 128; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = spell;
        changes[index](changed);
        EXPECT_FALSE(IsPveMageDirectSpellFact(changed)) << index;
    }
}

TEST(PveRunControllerTest, MageDamagePercentReportsRequireExactCasterSpellNpcAndCurrentSource)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto authority = std::make_shared<std::atomic<bool>>(true);
    frame.RunAuthority = authority;
    auto original = MagePercentReadiness(frame);
    ASSERT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { ++r.Control.AuthorityEpoch; },
        [](auto& r) { ++r.Publication; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().Caster.SessionEpoch; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().Caster.AiEpoch; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().RequestedSpell; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().LearnedSpell; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().CasterLevel; },
        [](auto& r) { r.MageDamagePercentTargets->front().CasterPhaseMask = 2; },
        [](auto& r) { r.MageDamagePercentTargets->front().CasterHealth = 0; },
        [](auto& r) { r.MageDamagePercentTargets->front().CasterHealth = 10001; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().RecipientGuid; },
        [](auto& r) { r.MageDamagePercentTargets->front().RecipientPhaseMask = 2; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().RecipientLevel; },
        [](auto& r) { --r.MageDamagePercentTargets->front().RecipientHealth; },
        [](auto& r) { ++r.MageDamagePercentTargets->front().RecipientMaximumHealth; },
        [](auto& r) { r.MageDamagePercentTargets->front().SampledAt = 999; },
        [](auto& r) { r.MageDamagePercentTargets->front().SampledAt = 1001; },
        [](auto& r) { r.MageDamagePercentTargets->front().Percent = std::numeric_limits<float>::quiet_NaN(); },
        [](auto& r) { ++r.OpeningPackSource->Instance; },
        [](auto& r) { r.OpeningPackSource->Combat.front().SampledAt = 999; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000)) << index;
    }
    auto changedFrame = frame;
    changedFrame.Members[2].Role = Role::Healer;
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(original, changedFrame, 1000));
    changedFrame = frame;
    changedFrame.Members[2].Actor.Class = 5;
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(original, changedFrame, 1000));
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1500));
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1501));
    authority->store(false);
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1000));
}

TEST(PveRunControllerTest, MageDamagePercentReportsDeduplicateLearnedAliasesAndRetainUnknownSignedValues)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto original = MagePercentReadiness(frame);
    auto unknown = original;
    unknown.MageDamagePercentTargets->front().Percent.reset();
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(unknown, frame, 1000));
    unknown.MageDamagePercentTargets->front().Percent = -1.0f;
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(unknown, frame, 1000));
    auto duplicate = original;
    duplicate.MageDamagePercentTargets->push_back(duplicate.MageDamagePercentTargets->front());
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(duplicate, frame, 1000));
    auto missing = original;
    missing.MageDamagePercentTargets->pop_back();
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(missing, frame, 1000));
    auto oversize = original;
    oversize.MageDamagePercentTargets->resize(257);
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(oversize, frame, 1000));
    auto alias = frame.Members[2].Actor.Spells.back();
    alias.RequestedSpell = alias.LearnedSpell;
    frame.Members[2].Actor.Spells.push_back(alias);
    frame.Members[2].Actor.Ticket.Query.Spells.push_back(alias.RequestedSpell);
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1000));
    auto observedAlias = original;
    observedAlias.MageDamagePercentTargets->front().RequestedSpell = alias.RequestedSpell;
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(observedAlias, frame, 1000));
}

TEST(PveRunControllerTest, MageDamagePercentReportsPublishWithoutReadyAndRetainSampleAgeAcrossSourceRefresh)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = MagePercentReadiness(*current);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto read = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(read && read->MageDamagePercentTargets);
    EXPECT_EQ(read->State, Readiness::Unknown);
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    auto retained = store.ReadReadiness(frame.Control, 1001);
    ASSERT_TRUE(current && retained && retained->MageDamagePercentTargets);
    EXPECT_EQ(retained->Publication, current->Publication);
    EXPECT_EQ(retained->SampledAt, 1000u);
    EXPECT_EQ(retained->MageDamagePercentTargets->front().SampledAt, 1000u);
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(*retained, *current, 1001));
    EXPECT_FALSE(store.PublishReadiness(*retained, 1001));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1500));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    frame.PublishedAt = 1002;
    ++frame.Members[2].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
    RecordProperty("native_mage_percent_production_capacity_granted", 0);
}

TEST(PveRunControllerTest, MageDamagePercentReportsKeepPartialPowerAndDoneKnowledgeIndependent)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto report = MagePercentReadiness(frame);
    auto& fact = report.MageDamagePercentTargets->front();
    fact.NativePower = -200;
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    fact.Done[1] = SupportMageDamageDoneStageRange{0, 3000000000u};
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    fact.NativePower.reset();  // Native IGNORE_CASTER_MODIFIERS can retain Done without raw power.
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    fact.Done[1].reset();
    fact.Percent.reset();
    fact.NativePower = 1111;
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, MageDamagePercentReportsRejectInconsistentDoneEffectAndMissingPercent)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto original = MagePercentReadiness(frame);
    original.MageDamagePercentTargets->front().Done[1] = SupportMageDamageDoneStageRange{100, 200};
    ASSERT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1000));
    auto changed = original;
    changed.MageDamagePercentTargets->front().Done[1]->Minimum = 201;
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.MageDamagePercentTargets->front().Done[0] = SupportMageDamageDoneStageRange{100, 200};
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.MageDamagePercentTargets->front().Done[2] = SupportMageDamageDoneStageRange{100, 200};
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.MageDamagePercentTargets->front().Percent.reset();
    EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000));
}

TEST(PveRunControllerTest, MageDamagePercentReportsCopyDoneValuesAndNeverRefreshTheirAge)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = MagePercentReadiness(*current);
    auto& fact = report.MageDamagePercentTargets->front();
    fact.NativePower = 1111;
    fact.Done[1] = SupportMageDamageDoneStageRange{1000, 1200};
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    fact.NativePower = 5;
    fact.Done[1]->Maximum = 9999;
    auto read = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(read && read->MageDamagePercentTargets);
    EXPECT_EQ(read->MageDamagePercentTargets->front().NativePower, 1111);
    EXPECT_EQ(read->MageDamagePercentTargets->front().Done[1]->Maximum, 1200u);
    EXPECT_EQ(read->State, Readiness::Unknown);
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    read = store.ReadReadiness(frame.Control, 1001);
    ASSERT_TRUE(read && read->MageDamagePercentTargets);
    EXPECT_EQ(read->MageDamagePercentTargets->front().SampledAt, 1000u);
    EXPECT_EQ(read->MageDamagePercentTargets->front().Done[1]->Maximum, 1200u);
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1500));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    RecordProperty("native_mage_done_production_capacity_granted", 0);
}

TEST(PveRunControllerTest, MageDamageTakenReportsRetainDoneWhenTakenIsUnknownWithoutGrantingReady)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto report = MagePercentReadiness(frame);
    auto& fact = report.MageDamagePercentTargets->front();
    fact.Done[1] = SupportMageDamageDoneStageRange{100, 200};
    fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 20, 0.8f);
    ASSERT_TRUE(fact.Taken[1]);
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    fact.Taken[1].reset();
    EXPECT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    EXPECT_EQ(fact.Done[1]->Maximum, 200u);
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, MageDamageTakenReportsRejectChangedDoneEffectAndMalformedDerivedStages)
{
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    frame.Publication = 1;
    auto original = MagePercentReadiness(frame);
    auto& fact = original.MageDamagePercentTargets->front();
    fact.Done[1] = SupportMageDamageDoneStageRange{100, 200};
    fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 20, 0.8f);
    ASSERT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveMageDamagePercentTargetFact&)>;
    std::vector<Mutation> changes{[](auto& value) { value.Done[1].reset(); },
                                  [](auto& value) { ++value.Done[1]->Maximum; },
                                  [](auto& value) { ++value.Taken[1]->Input.Maximum; },
                                  [](auto& value) { ++value.Taken[1]->Minimum; },
                                  [](auto& value)
                                  { value.Taken[1]->Multiplier = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& value) { value.Taken[0] = value.Taken[1]; },
                                  [](auto& value) { value.Taken[2] = value.Taken[1]; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed.MageDamagePercentTargets->front());
        EXPECT_FALSE(IsPveMageDamagePercentTargetsReportCurrent(changed, frame, 1000)) << index;
    }
}

TEST(PveRunControllerTest, MageDamageTakenReportsCopyValuesAndPreserveNativeSampleAge)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    SupplyMagePercentSpell(frame);
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = MagePercentReadiness(*current);
    auto& fact = report.MageDamagePercentTargets->front();
    fact.Done[1] = SupportMageDamageDoneStageRange{100, 200};
    fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 20, 0.8f);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    fact.Taken[1]->Maximum = 9999;
    auto copied = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(copied && copied->MageDamagePercentTargets);
    EXPECT_EQ(copied->MageDamagePercentTargets->front().Taken[1]->Maximum, 176u);
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    copied = store.ReadReadiness(frame.Control, 1001);
    ASSERT_TRUE(copied && copied->MageDamagePercentTargets);
    EXPECT_EQ(copied->MageDamagePercentTargets->front().SampledAt, 1000u);
    EXPECT_EQ(copied->MageDamagePercentTargets->front().Taken[1]->Maximum, 176u);
    EXPECT_EQ(copied->State, Readiness::Unknown);
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1500));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    RecordProperty("native_mage_taken_production_capacity_granted", 0);
}

TEST(PveRunControllerTest, NpcMeleeDoneReportsRequireExactCurrentSourcesRolesRecipientsAndDerivedStages)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto authority = std::make_shared<std::atomic<bool>>(true);
    frame.RunAuthority = authority;
    auto original = NpcMeleeDoneReadiness(frame);
    ASSERT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { ++r.Control.AuthorityEpoch; },
                                  [](auto& r) { ++r.Publication; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().CasterGuid; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Spell; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Recipient.SessionEpoch; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Recipient.AiEpoch; },
                                  [](auto& r) { r.NpcMeleeDoneTargets->front().RecipientPhaseMask = 2; },
                                  [](auto& r) { r.NpcMeleeDoneTargets->front().RecipientHealth = 0; },
                                  [](auto& r) { r.NpcMeleeDoneTargets->front().RecipientHealth = 10001; },
                                  [](auto& r) { r.NpcMeleeDoneTargets->front().SampledAt = 999; },
                                  [](auto& r) { r.NpcMeleeDoneTargets->front().SampledAt = 1001; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Weapon.Maximum; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Done->Input.Maximum; },
                                  [](auto& r) { ++r.NpcMeleeDoneTargets->front().Done->Minimum; },
                                  [](auto& r) { ++r.OpeningPackSource->Instance; },
                                  [](auto& r) { r.OpeningPackSource->Phase = 2; },
                                  [](auto& r) { r.OpeningPackSource->Combat.front().SampledAt = 999; },
                                  [](auto& r) { r.OpeningPackSource->Combat.front().Level = 0; },
                                  [](auto& r) { r.OpeningPackSource->Combat.front().Health = 1001; },
                                  [](auto& r)
                                  {
                                      r.OpeningPackSource->Combat.front().Guid = 999;
                                      r.NpcMeleeDoneTargets->front().CasterGuid = 999;
                                  }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000)) << index;
    }
    EXPECT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1500));
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1501));
    authority->store(false);
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1000));
}

TEST(PveRunControllerTest, NpcMeleeDoneReportsRejectDuplicatesMissingAndOversizeButRetainUnknownDoneStages)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcMeleeDoneReadiness(frame);
    ASSERT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1000));
    auto changed = original;
    changed.NpcMeleeDoneTargets.reset();
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.NpcMeleeDoneTargets->clear();
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.NpcMeleeDoneTargets->pop_back();
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.NpcMeleeDoneTargets->back() = changed.NpcMeleeDoneTargets->front();
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.NpcMeleeDoneTargets->resize(PveNpcMeleeDoneTargetFact::MaximumFacts + 1,
                                        changed.NpcMeleeDoneTargets->front());
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.OpeningPackSource->Combat.front().ScheduledCasts->push_back(
        changed.OpeningPackSource->Combat.front().ScheduledCasts->front());
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    changed.OpeningPackSource->Combat.pop_back();
    changed.NpcMeleeDoneTargets->pop_back();
    EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    changed = original;
    for (auto& fact : *changed.NpcMeleeDoneTargets)
    {
        fact.Done.reset();
        fact.Taken.reset();
    }
    EXPECT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000));
    EXPECT_EQ(changed.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, NpcMeleeDoneReportsPublishOnlyAsCurrentFactsWithoutGrantingReadiness)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcMeleeDoneReadiness(*current);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto read = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(read && read->NpcMeleeDoneTargets);
    EXPECT_EQ(read->State, Readiness::Unknown);
    EXPECT_EQ(read->NpcMeleeDoneTargets->size(), 2u);
    auto wrong = report;
    wrong.NpcMeleeDoneTargets->front().Recipient = current->Members.back().Actor.Ticket.Actor;
    EXPECT_FALSE(store.PublishReadiness(wrong, 1000));
    wrong = report;
    ++wrong.NpcMeleeDoneTargets->front().Done->Maximum;
    EXPECT_FALSE(store.PublishReadiness(wrong, 1000));
    report.NpcMeleeDoneTargets.reset();
    EXPECT_TRUE(store.PublishReadiness(report, 1000));
    RecordProperty("native_npc_melee_done_report_production_capacity_granted", 0);
}

TEST(PveRunControllerTest, NpcMeleeDoneReportsRetainSourceTimesAcrossEquivalentFrameRefreshOnly)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcMeleeDoneReadiness(*current);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    auto retained = store.ReadReadiness(frame.Control, 1001);
    ASSERT_TRUE(current && retained && retained->NpcMeleeDoneTargets);
    EXPECT_EQ(retained->Publication, current->Publication);
    EXPECT_EQ(retained->SampledAt, 1000u);
    EXPECT_EQ(retained->NpcMeleeDoneTargets->front().SampledAt, 1000u);
    EXPECT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(*retained, *current, 1001));
    EXPECT_TRUE(store.ReadReadiness(frame.Control, 1500));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    EXPECT_FALSE(store.PublishReadiness(*retained, 1001));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, NpcMeleeTakenReportsRequireExactDoneStageAndSelfConsistentDerivedValues)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcMeleeDoneReadiness(frame);
    ASSERT_TRUE(IsPveNpcMeleeDoneTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveNpcMeleeDoneTargetFact&)>;
    std::vector<Mutation> changes{[](auto& fact) { fact.Done.reset(); },
                                  [](auto& fact) { ++fact.Taken->Input.Maximum; },
                                  [](auto& fact) { ++fact.Taken->Maximum; },
                                  [](auto& fact) { fact.Taken->Multiplier = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& fact) { fact.Taken->Multiplier = std::numeric_limits<float>::infinity(); },
                                  [](auto& fact) { ++fact.Taken->Input.Input.Maximum; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed.NpcMeleeDoneTargets->front());
        EXPECT_FALSE(IsPveNpcMeleeDoneTargetsReportCurrent(changed, frame, 1000)) << index;
    }
}

TEST(PveRunControllerTest, NpcMeleeTakenReportsKeepUnknownTakenIndependentFromDoneAndReadiness)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcMeleeDoneReadiness(*current);
    for (auto& fact : *report.NpcMeleeDoneTargets)
        fact.Taken.reset();
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained && retained->NpcMeleeDoneTargets);
    for (auto const& fact : *retained->NpcMeleeDoneTargets)
    {
        EXPECT_TRUE(fact.Done);
        EXPECT_FALSE(fact.Taken);
    }
    EXPECT_EQ(retained->State, Readiness::Unknown);
    RecordProperty("native_npc_melee_taken_report_production_capacity_granted", 0);
}

TEST(PveRunControllerTest, NpcMeleeTakenReportsRetainOriginalSampleTimesOnlyForEquivalentSources)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcMeleeDoneReadiness(*current);
    auto taken = report.NpcMeleeDoneTargets->front().Taken;
    ASSERT_TRUE(taken);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(retained && retained->NpcMeleeDoneTargets);
    EXPECT_EQ(retained->NpcMeleeDoneTargets->front().Taken, taken);
    EXPECT_EQ(retained->NpcMeleeDoneTargets->front().SampledAt, 1000u);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, RdfReturnPointsKeepMapZeroAndLosslessNativeCoordinates)
{
    PveRdfReturnPoint point;
    point.Map = 0;
    point.Position = {0.0f, -0.0f, 19.125f, 0.0f};
    EXPECT_TRUE(point.IsValid());
    point.Kind = PveRdfReturnPointKind::NativeHomebind;
    EXPECT_TRUE(point.IsValid());
    point.Map = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(point.IsValid());
    point.Map = 571;
    for (std::size_t index = 0; index < point.Position.size(); ++index)
    {
        auto invalid = point;
        invalid.Position[index] = std::numeric_limits<float>::quiet_NaN();
        EXPECT_FALSE(invalid.IsValid());
        invalid.Position[index] = std::numeric_limits<float>::infinity();
        EXPECT_FALSE(invalid.IsValid());
    }
    point.Kind = static_cast<PveRdfReturnPointKind>(0);
    EXPECT_FALSE(point.IsValid());
}

TEST(PveRunControllerTest, RdfReturnIntentIncludesExactActorIncarnationAndNativePointKind)
{
    auto owner = OwnedRunFrame();
    auto const& actor = owner.Members.front();
    PveRdfReturnOperation operation;
    operation.Id = Testing::Id(150);
    operation.Control = owner.Control;
    operation.DatabaseRevision = owner.DatabaseRevision;
    operation.Actor = actor.Actor;
    operation.Group = owner.Group;
    operation.SourceMap = owner.ProfileId;
    operation.SourceInstance = owner.Instance;
    operation.ControlEpoch = actor.ControlEpoch;
    operation.SpatialEpoch = 5;
    operation.PlannedAt = 1000;
    operation.Point.Map = 0;
    operation.Point.Position = {1.0f, -0.0f, -2.0f, 0.0f};
    operation.RunAuthority = owner.RunAuthority;
    operation.Policy = owner.Policy;
    operation.GroupAuthority = owner.GroupAuthority;
    operation.ControlAuthority = actor.ControlAuthority;
    ASSERT_TRUE(operation.IsValid());
    auto text = operation.Describe();
    EXPECT_LT(text.size(), 1024u);
    EXPECT_NE(text.find(";map=0;"), std::string::npos);
    EXPECT_NE(text.find(";kind=1;"), std::string::npos);
    EXPECT_NE(text.find(";f32=1065353216;f32=2147483648;f32=3221225472;f32=0"), std::string::npos);
    operation.Point.Kind = PveRdfReturnPointKind::NativeHomebind;
    EXPECT_TRUE(operation.IsValid());
    EXPECT_NE(operation.Describe().find(";kind=2;"), std::string::npos);
    operation.Point.Map = operation.SourceMap;
    EXPECT_FALSE(operation.IsValid());
    operation.Point.Map = 0;
    operation.Actor.Human = true;
    EXPECT_FALSE(operation.IsValid());
}

TEST(PveRunControllerTest, ReturningOwnershipAdvancesOnlyAfterDurableRevisionsAndNeverLosesCommittedActors)
{
    PveRunOwnershipStore store;
    auto owner = OwnedRunFrame();
    ASSERT_TRUE(store.Publish(owner, 1000));
    owner.State = PveRunState::Completed;
    EXPECT_FALSE(store.Publish(owner, 1000));
    ++owner.DatabaseRevision;
    ASSERT_TRUE(store.Publish(owner, 1000));
    owner.State = PveRunState::Returning;
    EXPECT_FALSE(store.Publish(owner, 1000));
    ++owner.DatabaseRevision;
    ASSERT_TRUE(store.Publish(owner, 1000));
    owner.ReturnedActors.push_back(owner.Members.front().Actor);
    EXPECT_FALSE(store.Publish(owner, 1000));
    ++owner.DatabaseRevision;
    ASSERT_TRUE(store.Publish(owner, 1000));
    auto lost = owner;
    ++lost.DatabaseRevision;
    lost.ReturnedActors.clear();
    EXPECT_FALSE(store.Publish(lost, 1000));
    auto rollback = owner;
    ++rollback.DatabaseRevision;
    rollback.State = PveRunState::Staging;
    rollback.ReturnedActors.clear();
    EXPECT_FALSE(store.Publish(rollback, 1000));
    EXPECT_EQ(store.Read(owner.Group, owner.Members.front().Actor, 1000)->ReturnedActors, owner.ReturnedActors);
}

TEST(PveRunControllerTest, RecoveryAcceptsOnlyCommittedReturnedActorsOutsideIncludingMapZero)
{
    PveRunOwnershipStore store;
    auto frame = RecoveryFrame();
    frame.Owner.State = PveRunState::Returning;
    auto actor = frame.Owner.Members.front().Actor;
    frame.Members.front().MapId = 0;
    frame.Members.front().InstanceId = 0;
    frame.Members.front().Difficulty = 0;
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    EXPECT_FALSE(store.PublishRecovery(frame, 1000));
    frame.Owner.ReturnedActors.push_back(actor);
    ++frame.Owner.DatabaseRevision;
    EXPECT_FALSE(store.PublishRecovery(frame, 1000));
    ASSERT_TRUE(store.Publish(frame.Owner, 1000));
    ASSERT_TRUE(store.PublishRecovery(frame, 1000));
    EXPECT_TRUE(store.ReadRecovery(frame.Owner.Group, actor, 1000));
    frame.Members.front().Alive = false;
    EXPECT_TRUE(store.PublishRecovery(frame, 1000));
    frame.Members.front().Ghost = true;
    EXPECT_TRUE(store.PublishRecovery(frame, 1000));
    frame.Members[1].MapId = 0;
    frame.Members[1].InstanceId = 0;
    EXPECT_FALSE(store.PublishRecovery(frame, 1000));
}

TEST(PveRunControllerTest, ReturningOwnershipRejectsForeignDuplicateOrUncommittedActorIdentities)
{
    using Mutation = std::function<void(PveOwnedRunFrame&)>;
    for (auto const& mutate :
         std::vector<Mutation>{[](auto& value) { value.State = PveRunState::Staging; },
                               [](auto& value) { value.ReturnedActors.push_back(value.ReturnedActors.front()); },
                               [](auto& value) { ++value.ReturnedActors.front().SessionEpoch; },
                               [](auto& value) { ++value.ReturnedActors.front().AiEpoch; },
                               [](auto& value) { value.ReturnedActors.front().Human = true; },
                               [](auto& value) { value.State = PveRunState::Released; }})
    {
        auto owner = OwnedRunFrame();
        owner.State = PveRunState::Returning;
        owner.ReturnedActors.push_back(owner.Members.front().Actor);
        ASSERT_TRUE(owner.IsCurrent(1000));
        mutate(owner);
        EXPECT_FALSE(owner.IsCurrent(1000));
    }
}

TEST(PveRunControllerTest, CompletedRdfCleanupContextNeedsExactlyFiveMembersAndCommittedKnownGroup)
{
    auto proposal = Testing::Proposal();
    PveRunCleanupContext context;
    context.Control = proposal.Reservation.Run.Control;
    context.ReservationOperation = proposal.Reservation.Event.Operation;
    context.ReservationStep = proposal.Reservation.Event.Step;
    context.ReservationAcknowledged = true;
    context.NativeGroup = 555;
    context.Native = PveCleanupNativeDisposition::KnownGroup;
    context.Participants = proposal.Reservation.Participants;
    context.Authority = std::make_shared<std::atomic<bool>>(true);
    context.CompletedRdfReturn = true;
    context.ExpectedRevision = 58;
    context.NativeCleanupOperation = Testing::Id(151);
    context.NativeCleanupBefore =
        PveNativeGroupPersistenceSnapshot{555, true, 1, true, 202, 6, {1, 2, 3, 4, 5}, 1000, 1000};
    ASSERT_TRUE(context.IsCurrent());
    auto noPersistence = context;
    noPersistence.NativeCleanupBefore.reset();
    EXPECT_FALSE(noPersistence.IsCurrent());
    noPersistence = context;
    noPersistence.NativeCleanupOperation = {};
    EXPECT_FALSE(noPersistence.IsCurrent());
    noPersistence = context;
    ++noPersistence.NativeCleanupBefore->Group;
    EXPECT_FALSE(noPersistence.IsCurrent());
    auto missing = context;
    missing.Participants.pop_back();
    EXPECT_FALSE(missing.IsCurrent());
    missing = context;
    missing.ExpectedRevision = 0;
    EXPECT_FALSE(missing.IsCurrent());
    missing = context;
    missing.Native = PveCleanupNativeDisposition::NeverDispatched;
    missing.NativeGroup = 0;
    EXPECT_FALSE(missing.IsCurrent());
    missing = context;
    missing.ReservationAcknowledged = false;
    EXPECT_FALSE(missing.IsCurrent());
    auto authority = std::make_shared<std::atomic<bool>>(true);
    context.Authority = authority;
    EXPECT_TRUE(context.IsCurrent());
    authority->store(false);
    EXPECT_FALSE(context.IsCurrent());
}

TEST(PveRunControllerTest, NativeGroupPersistenceDistinguishesAbsenceFromPartialNativeRows)
{
    PveNativeGroupPersistenceSnapshot value;
    value.Group = 5;
    value.RequestedAt = value.ReceivedAt = 1000;
    ASSERT_TRUE(value.IsConsistent());
    EXPECT_TRUE(value.IsAbsent());
    value.Members = {10};
    EXPECT_TRUE(value.IsConsistent());
    EXPECT_FALSE(value.IsAbsent());
    value.Members.clear();
    value.LfgPresent = true;
    value.Dungeon = 202;
    value.LfgState = 6;
    EXPECT_TRUE(value.IsConsistent());
    EXPECT_FALSE(value.IsAbsent());
    value.LfgPresent = false;
    EXPECT_FALSE(value.IsConsistent());
    value.Dungeon = value.LfgState = 0;
    value.GroupPresent = true;
    EXPECT_FALSE(value.IsConsistent());
    value.Leader = 10;
    EXPECT_TRUE(value.IsConsistent());
    EXPECT_FALSE(value.IsAbsent());
}

TEST(PveRunControllerTest, NativeGroupPersistenceRejectsInvalidIdsTimesDuplicateAndOversizedNativeRows)
{
    PveNativeGroupPersistenceSnapshot value;
    value.Group = 5;
    value.RequestedAt = value.ReceivedAt = 1000;
    value.Members = {1, 2, 3};
    ASSERT_TRUE(value.IsConsistent());
    EXPECT_TRUE(value.IsCurrent(2500));
    EXPECT_FALSE(value.IsCurrent(2501));
    value.ReceivedAt = 2500;  // A slow query cannot extend its original request's currentness.
    EXPECT_FALSE(value.IsCurrent(2501));
    EXPECT_FALSE(value.IsCurrent(2499));
    value.ReceivedAt = 1000;
    auto invalid = value;
    invalid.ReceivedAt = 999;
    EXPECT_FALSE(invalid.IsConsistent());
    invalid = value;
    invalid.Group = 0;
    EXPECT_FALSE(invalid.IsConsistent());
    invalid = value;
    invalid.Members = {1, 1};
    EXPECT_FALSE(invalid.IsConsistent());
    invalid.Members = {2, 1};
    EXPECT_FALSE(invalid.IsConsistent());
    invalid.Members = {0};
    EXPECT_FALSE(invalid.IsConsistent());
    invalid.Members = {std::uint64_t{1} << 32};
    EXPECT_FALSE(invalid.IsConsistent());
    invalid = value;
    invalid.Members.clear();
    for (std::uint64_t id = 1; id <= 25; ++id)
        invalid.Members.push_back(id);
    EXPECT_TRUE(invalid.IsConsistent());
    invalid.Members.push_back(26);
    EXPECT_FALSE(invalid.IsConsistent());
}

TEST(PveRunControllerTest, NativeGroupPersistenceRequiresAnOpenedOwnerAndStopPreventsNewRequests)
{
    PveNativeGroupPersistence reader("");
    EXPECT_FALSE(reader.Open());
    EXPECT_FALSE(reader.Read(5, [](auto) { FAIL() << "Unconfigured reader cannot deliver a row"; }));
    EXPECT_EQ(reader.Pending(), 0u);
    reader.Update();
    reader.Stop();
    EXPECT_FALSE(reader.Open());
    EXPECT_FALSE(reader.Read(5, [](auto) { FAIL() << "Stopped reader cannot deliver a row"; }));
}

TEST(PveRunControllerTest, NativeGroupPersistenceJournalPreimageIsVersionedExactAndBounded)
{
    PveNativeGroupPersistenceSnapshot value;
    value.Group = std::numeric_limits<std::uint32_t>::max();
    value.GroupPresent = value.LfgPresent = true;
    value.Leader = value.Dungeon = std::numeric_limits<std::uint32_t>::max();
    value.LfgState = std::numeric_limits<std::uint8_t>::max();
    value.RequestedAt = value.ReceivedAt = std::numeric_limits<std::uint64_t>::max();
    for (std::uint64_t index = 0; index < 25; ++index)
        value.Members.push_back(std::numeric_limits<std::uint32_t>::max() - 24u + index);
    ASSERT_EQ(value.Members.size(), 25u);
    ASSERT_TRUE(value.IsConsistent());
    auto original = value;
    auto detail = value.Describe();
    EXPECT_LT(detail.size(), 1024u);
    EXPECT_EQ(detail.find("native-db-v1;group=4294967295;"), 0u);
    EXPECT_NE(detail.find(";group-present=1;lfg-present=1;"), std::string::npos);
    EXPECT_NE(detail.find(";member=4294967295"), std::string::npos);
    EXPECT_EQ(value, original);
}

TEST(PveRunControllerTest, NpcDirectSpellReportsRequireExactCurrentCasterActorRoleSpellEffectAndNativeShape)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcDirectSpellReadiness(frame);
    ASSERT_TRUE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { ++r.Control.AuthorityEpoch; },
                                  [](auto& r) { ++r.Publication; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().CasterGuid; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Spell; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Effect; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Recipient.SessionEpoch; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Recipient.AiEpoch; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().RecipientPhaseMask = 2; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().RecipientHealth = 0; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().RecipientHealth = 10001; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().SampledAt = 999; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().SampledAt = 1001; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Base.Minimum; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Stage->Base.Maximum; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Stage->Spell; },
                                  [](auto& r) { ++r.NpcDirectSpellTargets->front().Stage->Effect; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().Stage->Done = {1051, 1050}; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().Stage->Taken = {1051, 1050}; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().Stage->Done[1] = UINT32_MAX; },
                                  [](auto& r) { r.NpcDirectSpellTargets->front().Stage->Done = {0, 0}; }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(IsPveNpcDirectSpellTargetsReportCurrent(changed, frame, 1000)) << index;
    }
    auto changedFrame = frame;
    std::swap(changedFrame.Members[0].Role, changedFrame.Members[2].Role);
    EXPECT_FALSE(IsPveNpcDirectSpellTargetsReportCurrent(original, changedFrame, 1000));
    EXPECT_TRUE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1500));
    EXPECT_FALSE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1501));
}

TEST(PveRunControllerTest, NpcDirectSpellReportsRejectMissingDuplicateOrOversizeButRetainUnknownStages)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcDirectSpellReadiness(frame);
    ASSERT_TRUE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1000));
    for (unsigned kind = 0; kind < 5; ++kind)
    {
        auto changed = original;
        if (!kind)
            changed.NpcDirectSpellTargets.reset();
        else if (kind == 1)
            changed.NpcDirectSpellTargets->clear();
        else if (kind == 2)
            changed.NpcDirectSpellTargets->pop_back();
        else if (kind == 3)
            changed.NpcDirectSpellTargets->push_back(changed.NpcDirectSpellTargets->front());
        else
            changed.NpcDirectSpellTargets->resize(PveNpcDirectSpellTargetFact::MaximumFacts + 1);
        EXPECT_FALSE(IsPveNpcDirectSpellTargetsReportCurrent(changed, frame, 1000)) << kind;
    }
    for (auto& fact : *original.NpcDirectSpellTargets)
        fact.Stage.reset();
    EXPECT_TRUE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1000));
    original.OpeningPackSource->Combat.pop_back();
    EXPECT_FALSE(IsPveNpcDirectSpellTargetsReportCurrent(original, frame, 1000));
}

TEST(PveRunControllerTest, NpcDirectSpellUnknownNativeStagesNeverBecomeZeroDamageOrReady)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcDirectSpellReadiness(*current);
    for (auto& fact : *report.NpcDirectSpellTargets)
        fact.Stage.reset();
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained && retained->NpcDirectSpellTargets);
    for (auto const& fact : *retained->NpcDirectSpellTargets)
    {
        EXPECT_EQ(fact.Base.Minimum, 950);
        EXPECT_FALSE(fact.Stage);
    }
    EXPECT_EQ(retained->State, Readiness::Unknown);
}

TEST(PveRunControllerTest, NpcDirectSpellReportsKeepOriginalAgesOnlyForEquivalentCurrentSources)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcDirectSpellReadiness(*current);
    auto stage = report.NpcDirectSpellTargets->front().Stage;
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(current && retained && retained->NpcDirectSpellTargets);
    EXPECT_EQ(retained->Publication, current->Publication);
    EXPECT_EQ(retained->NpcDirectSpellTargets->front().Stage, stage);
    EXPECT_EQ(retained->NpcDirectSpellTargets->front().SampledAt, 1000u);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    EXPECT_FALSE(store.PublishReadiness(*retained, 1001));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, NpcBasicMeleeReportsRequireExactCurrentCasterActorRoleWeaponAndConsistentStage)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcBasicMeleeReadiness(frame);
    ASSERT_TRUE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { ++r.Control.AuthorityEpoch; },
        [](auto& r) { ++r.Publication; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().CasterGuid; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Recipient.SessionEpoch; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Recipient.AiEpoch; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().RecipientPhaseMask = 2; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().RecipientHealth = 0; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().RecipientHealth = 10001; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().SampledAt = 999; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().SampledAt = 1001; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Stage->Input.Input.Minimum; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Stage->Input.Input.Maximum; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Stage->Input.Minimum; },
        [](auto& r) { ++r.NpcBasicMeleeTargets->front().Stage->Maximum; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().Stage->Multiplier = std::numeric_limits<float>::infinity(); },
        [](auto& r) { r.OpeningPackSource->Combat.front().MinimumDamage[0] = 101.0f; },
        [](auto& r) { r.OpeningPackSource->Combat.front().MaximumDamage[0] = 201.0f; },
        [](auto& r) { r.OpeningPackSource->Combat.front().SchoolMask = 2; },
        [](auto& r) { r.OpeningPackSource->Combat.front().MinimumDamage[0] = std::numeric_limits<float>::quiet_NaN(); },
        [](auto& r) { r.OpeningPackSource->Combat.front().MaximumDamage[0] = std::numeric_limits<float>::infinity(); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(IsPveNpcBasicMeleeTargetsReportCurrent(changed, frame, 1000)) << index;
    }
    auto changedFrame = frame;
    std::swap(changedFrame.Members[0].Role, changedFrame.Members[2].Role);
    EXPECT_FALSE(IsPveNpcBasicMeleeTargetsReportCurrent(original, changedFrame, 1000));
    EXPECT_TRUE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1500));
    EXPECT_FALSE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1501));
}

TEST(PveRunControllerTest, NpcBasicMeleeReportsRejectMissingDuplicateOrOversizeButRetainUnknownStages)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = NpcBasicMeleeReadiness(frame);
    ASSERT_TRUE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1000));
    for (unsigned kind = 0; kind < 5; ++kind)
    {
        auto changed = original;
        if (!kind)
            changed.NpcBasicMeleeTargets.reset();
        else if (kind == 1)
            changed.NpcBasicMeleeTargets->clear();
        else if (kind == 2)
            changed.NpcBasicMeleeTargets->pop_back();
        else if (kind == 3)
            changed.NpcBasicMeleeTargets->push_back(changed.NpcBasicMeleeTargets->front());
        else
            changed.NpcBasicMeleeTargets->resize(PveNpcBasicMeleeTargetFact::MaximumFacts + 1);
        EXPECT_FALSE(IsPveNpcBasicMeleeTargetsReportCurrent(changed, frame, 1000)) << kind;
    }
    for (auto& fact : *original.NpcBasicMeleeTargets)
        fact.Stage.reset();
    original.OpeningPackSource->Combat.front().SchoolMask = 2;
    EXPECT_TRUE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1000));
    original.OpeningPackSource->Combat.pop_back();
    EXPECT_FALSE(IsPveNpcBasicMeleeTargetsReportCurrent(original, frame, 1000));
}

TEST(PveRunControllerTest, NpcBasicMeleeUnknownNativeStagesNeverBecomeZeroDamageOrReady)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcBasicMeleeReadiness(*current);
    for (auto& fact : *report.NpcBasicMeleeTargets)
        fact.Stage.reset();
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained && retained->NpcBasicMeleeTargets);
    EXPECT_EQ(retained->OpeningPackSource->Combat.front().MinimumDamage[0], 100.0f);
    EXPECT_EQ(retained->OpeningPackSource->Combat.front().MaximumDamage[0], 200.0f);
    for (auto const& fact : *retained->NpcBasicMeleeTargets)
        EXPECT_FALSE(fact.Stage);
    EXPECT_EQ(retained->State, Readiness::Unknown);
}

TEST(PveRunControllerTest, NpcBasicMeleeReportsKeepOriginalAgesOnlyForEquivalentCurrentSources)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = NpcBasicMeleeReadiness(*current);
    auto stage = report.NpcBasicMeleeTargets->front().Stage;
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(current && retained && retained->NpcBasicMeleeTargets);
    EXPECT_EQ(retained->Publication, current->Publication);
    EXPECT_EQ(retained->NpcBasicMeleeTargets->front().Stage, stage);
    EXPECT_EQ(retained->NpcBasicMeleeTargets->front().SampledAt, 1000u);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    EXPECT_FALSE(store.PublishReadiness(*retained, 1001));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

namespace
{
PveNpcPhysicalTargetStages SuppliedNpcPhysicalStages(std::uint32_t level, PveNpcWeaponPercentStage taken,
                                                     PveNpcPhysicalCriticalPath path, bool applies = true)
{
    PveNpcPhysicalTargetStages result;
    result.RecipientArmor = 20000;
    result.Armor = PreviewPveNpcArmorDamageStage(taken, level, result.RecipientArmor, applies);
    if (result.Armor)
        result.Critical =
            PreviewPveNpcPhysicalCriticalStage(path, {result.Armor->Minimum, result.Armor->Maximum}, 0.0f);
    return result;
}

PveRunMapReadiness PhysicalNpcReadiness(PveStagedRunFrame const& frame, unsigned kind)
{
    auto report = kind == 0   ? NpcBasicMeleeReadiness(frame)
                  : kind == 1 ? NpcMeleeDoneReadiness(frame)
                              : NpcDirectSpellReadiness(frame);
    for (std::size_t index = 0; index < report.OpeningPackSource->Combat.size(); ++index)
    {
        auto& npc = report.OpeningPackSource->Combat[index];
        for (auto& cast : *npc.ScheduledCasts)
            cast.Input.ArmorApplies = true;
        if (kind == 0)
        {
            auto& fact = (*report.NpcBasicMeleeTargets)[index];
            fact.Physical = SuppliedNpcPhysicalStages(npc.Level, {fact.Stage->Minimum, fact.Stage->Maximum},
                                                      PveNpcPhysicalCriticalPath::BasicMelee);
        }
        else if (kind == 1)
        {
            auto& fact = (*report.NpcMeleeDoneTargets)[index];
            fact.Physical = SuppliedNpcPhysicalStages(npc.Level, {fact.Taken->Minimum, fact.Taken->Maximum},
                                                      PveNpcPhysicalCriticalPath::MeleeSpell);
        }
        else
        {
            auto& fact = (*report.NpcDirectSpellTargets)[index];
            fact.Physical = SuppliedNpcPhysicalStages(npc.Level, {fact.Stage->Taken[0], fact.Stage->Taken[1]},
                                                      PveNpcPhysicalCriticalPath::MeleeSpell);
        }
    }
    return report;
}

PveNpcPhysicalTargetStages& FirstNpcPhysicalStages(PveRunMapReadiness& report, unsigned kind)
{
    return kind == 0   ? report.NpcBasicMeleeTargets->front().Physical
           : kind == 1 ? report.NpcMeleeDoneTargets->front().Physical
                       : report.NpcDirectSpellTargets->front().Physical;
}

bool CurrentNpcPhysicalReport(PveRunMapReadiness const& report, PveStagedRunFrame const& frame, unsigned kind,
                              PlayerbotPve::Milliseconds now)
{
    return kind == 0   ? IsPveNpcBasicMeleeTargetsReportCurrent(report, frame, now)
           : kind == 1 ? IsPveNpcMeleeDoneTargetsReportCurrent(report, frame, now)
                       : IsPveNpcDirectSpellTargetsReportCurrent(report, frame, now);
}
}  // namespace

TEST(PveRunControllerTest, NpcPhysicalTargetReportsRejectBrokenArmorAndCriticalSourceChains)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    using Mutation = std::function<void(PveNpcPhysicalTargetStages&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.RecipientArmor; },
                                  [](auto& f) { ++f.Armor->Input.Minimum; },
                                  [](auto& f) { ++f.Armor->AttackerLevel; },
                                  [](auto& f) { ++f.Armor->Armor; },
                                  [](auto& f) { f.Armor->ArmorApplied = false; },
                                  [](auto& f) { ++f.Armor->Minimum; },
                                  [](auto& f) { ++f.Armor->Maximum; },
                                  [](auto& f) { f.Armor.reset(); },
                                  [](auto& f) { ++f.Critical->Input.Minimum; },
                                  [](auto& f) { ++f.Critical->Minimum; },
                                  [](auto& f) { ++f.Critical->Maximum; },
                                  [](auto& f)
                                  { f.Critical->ModifierPercent = std::numeric_limits<float>::quiet_NaN(); },
                                  [](auto& f) { f.Critical->Path = static_cast<PveNpcPhysicalCriticalPath>(255); }};
    for (unsigned kind = 0; kind < 3; ++kind)
    {
        auto original = PhysicalNpcReadiness(frame, kind);
        ASSERT_TRUE(CurrentNpcPhysicalReport(original, frame, kind, 1000)) << kind;
        for (std::size_t index = 0; index < changes.size(); ++index)
        {
            auto changed = original;
            changes[index](FirstNpcPhysicalStages(changed, kind));
            EXPECT_FALSE(CurrentNpcPhysicalReport(changed, frame, kind, 1000)) << kind << ":" << index;
        }
    }
}

TEST(PveRunControllerTest, NpcPhysicalTargetReportsKeepUnsupportedArmorAndCriticalUnknown)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    for (unsigned kind = 0; kind < 3; ++kind)
    {
        auto report = PhysicalNpcReadiness(frame, kind);
        auto& fact = FirstNpcPhysicalStages(report, kind);
        auto critical = fact.Critical;
        fact.Armor.reset();
        fact.Critical.reset();
        EXPECT_TRUE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
        fact.Critical = critical;
        EXPECT_FALSE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
        fact.Critical.reset();
        if (kind == 0)
            report.NpcBasicMeleeTargets->front().Stage.reset();
        else if (kind == 1)
            report.NpcMeleeDoneTargets->front().Taken.reset();
        else
            report.NpcDirectSpellTargets->front().Stage.reset();
        EXPECT_TRUE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
        EXPECT_EQ(report.State, Readiness::Unknown);
    }
}

TEST(PveRunControllerTest, NpcPhysicalTargetReportsSeparateKnownSpellArmorBypassFromUnknownEligibility)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    for (unsigned kind : {1u, 2u})
    {
        auto report = PhysicalNpcReadiness(frame, kind);
        for (std::size_t index = 0; index < report.OpeningPackSource->Combat.size(); ++index)
        {
            auto& npc = report.OpeningPackSource->Combat[index];
            npc.ArmorBaseline = false;
            for (auto& cast : *npc.ScheduledCasts)
                cast.Input.ArmorApplies = false;
            auto& physical = kind == 1 ? (*report.NpcMeleeDoneTargets)[index].Physical
                                       : (*report.NpcDirectSpellTargets)[index].Physical;
            physical = SuppliedNpcPhysicalStages(npc.Level, physical.Armor->Input,
                                                 PveNpcPhysicalCriticalPath::MeleeSpell, false);
        }
        EXPECT_TRUE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
        auto& physical = FirstNpcPhysicalStages(report, kind);
        EXPECT_FALSE(physical.Armor->ArmorApplied);
        EXPECT_EQ(physical.Armor->Minimum, physical.Armor->Input.Minimum);
        for (auto& cast : *report.OpeningPackSource->Combat.front().ScheduledCasts)
            cast.Input.ArmorApplies.reset();
        EXPECT_FALSE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
        physical.Armor.reset();
        physical.Critical.reset();
        EXPECT_TRUE(CurrentNpcPhysicalReport(report, frame, kind, 1000)) << kind;
    }
}

TEST(PveRunControllerTest, NpcPhysicalTargetReportsRetainOriginalAgeAndRevokeChangedActorSources)
{
    for (unsigned kind = 0; kind < 3; ++kind)
    {
        PveRunMapStore store;
        auto frame = StagedMapFrame();
        ASSERT_TRUE(store.Publish(frame, 1000));
        auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
        ASSERT_TRUE(current);
        auto report = PhysicalNpcReadiness(*current, kind);
        auto armor = FirstNpcPhysicalStages(report, kind).Armor;
        auto critical = FirstNpcPhysicalStages(report, kind).Critical;
        ASSERT_TRUE(store.PublishReadiness(report, 1000)) << kind;
        frame.PublishedAt = 1001;
        for (auto& member : frame.Members)
        {
            ++member.Actor.Ticket.Sequence;
            member.Actor.Ticket.SampledAt = 1001;
        }
        ASSERT_TRUE(store.Publish(frame, 1001));
        auto retained = store.ReadReadiness(frame.Control, 1500);
        ASSERT_TRUE(retained);
        EXPECT_EQ(FirstNpcPhysicalStages(*retained, kind).Armor, armor);
        EXPECT_EQ(FirstNpcPhysicalStages(*retained, kind).Critical, critical);
        EXPECT_EQ(retained->SampledAt, 1000u);
        EXPECT_EQ(retained->State, Readiness::Unknown);
        EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
        frame.PublishedAt = 1002;
        ++frame.Members[0].Actor.AiSpatialEpoch;
        ASSERT_TRUE(store.Publish(frame, 1002));
        EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
    }
    RecordProperty("native_npc_physical_map_production_capacity_granted", 0);
}

namespace
{
PveRunMapReadiness UkDamageWindowReadiness(PveStagedRunFrame const& frame)
{
    auto basic = PhysicalNpcReadiness(frame, 0);
    auto melee = PhysicalNpcReadiness(frame, 1);
    auto report = PhysicalNpcReadiness(frame, 2);
    report.NpcBasicMeleeTargets = std::move(basic.NpcBasicMeleeTargets);
    report.NpcMeleeDoneTargets = std::move(melee.NpcMeleeDoneTargets);
    for (std::size_t index = 0; index < report.OpeningPackSource->Combat.size(); ++index)
    {
        auto& npc = report.OpeningPackSource->Combat[index];
        npc.MinimumDamage = basic.OpeningPackSource->Combat[index].MinimumDamage;
        npc.NativeResetIntervalMs[0] = 2000;
        npc.NativeBaseIntervalMs[0] = 2000;
        npc.ParryHasteEnabled = false;
        for (auto& cast : *npc.ScheduledCasts)
        {
            cast.ChancePercent = 100;
            cast.CastFlags = 1;  // Original guard rows interrupt previous casting.
            if (cast.Input.Spell == 57846)
            {
                cast.InitialMinimumMs = cast.InitialMaximumMs = cast.RemainingMs = 2000;
                cast.RepeatMinimumMs = cast.RepeatMaximumMs = 7000;
            }
            else
            {
                cast.InitialMinimumMs = cast.RemainingMs = 4500;
                cast.InitialMaximumMs = 5000;
                cast.RepeatMinimumMs = 8500;
                cast.RepeatMaximumMs = 10000;
            }
        }
    }
    return report;
}
}  // namespace

TEST(PveRunControllerTest, UkDamageWindowEnumeratesReplacementOutcomesWithoutAddingFullStrikeAndWhiteDamage)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkDamageWindowReadiness(frame);
    auto forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    ASSERT_EQ(forecast->Sources.size(), 2u);
    std::uint64_t total = 0;
    for (auto const& row : forecast->Sources)
    {
        EXPECT_EQ(row.MainhandSlots, 3u);
        EXPECT_EQ(row.ReplacementSlots, 1u);
        EXPECT_EQ(row.DirectOpportunities, 1u);
        std::uint64_t maximum = 0;
        for (std::uint32_t replaced = 0; replaced <= row.ReplacementSlots; ++replaced)
        {
            std::uint64_t observed = 0;
            for (std::uint32_t swing = 0; swing < row.MainhandSlots; ++swing)
                observed += swing < replaced ? row.ReplacementStageAmount : row.MainhandStageAmount;
            for (std::uint32_t direct = 0; direct < row.DirectOpportunities; ++direct)
                observed += row.DirectStageAmount;
            maximum = std::max(maximum, observed);
        }
        EXPECT_EQ(row.ConditionalStageDamage, maximum);
        auto additive = static_cast<std::uint64_t>(row.MainhandSlots) * row.MainhandStageAmount +
                        static_cast<std::uint64_t>(row.ReplacementSlots) * row.ReplacementStageAmount +
                        static_cast<std::uint64_t>(row.DirectOpportunities) * row.DirectStageAmount;
        EXPECT_LT(row.ConditionalStageDamage, additive);
        total += maximum;
    }
    EXPECT_EQ(forecast->ConditionalStageDamage, total);
    EXPECT_EQ(forecast->RecipientArmor, 20000u);
    EXPECT_EQ(forecast->SampledAt, 1000u);
}

TEST(PveRunControllerTest, UkDamageWindowRetainsNativeInclusiveInitialAndRepeatOpportunityEdges)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkDamageWindowReadiness(frame);
    for (auto horizon : {0u, 1999u, 2000u, 4499u, 4500u, 5000u, 9000u, 20000u, 120000u})
    {
        auto forecast = ForecastPveUkOpeningDamage(report, frame, 1000, horizon);
        ASSERT_TRUE(forecast) << horizon;
        auto const& row = forecast->Sources.front();
        EXPECT_EQ(row.MainhandSlots, 1u + horizon / 2000u);
        EXPECT_EQ(row.ReplacementSlots, horizon < 2000 ? 0u : 1u + (horizon - 2000u) / 7000u);
        EXPECT_EQ(row.DirectOpportunities, horizon < 4500 ? 0u : 1u + (horizon - 4500u) / 8500u);
    }
    EXPECT_FALSE(ForecastPveUkOpeningDamage(report, frame, 1000, 120001));
}

TEST(PveRunControllerTest, UkDamageWindowUsesNativeParryFloorWithoutSlowingAnAlreadyFasterReset)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkDamageWindowReadiness(frame);
    for (auto& npc : report.OpeningPackSource->Combat)
        npc.ParryHasteEnabled = true;
    auto forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->Sources.front().MinimumMainhandIntervalMs, 400u);
    EXPECT_EQ(forecast->Sources.front().MainhandSlots, 13u);
    for (auto& npc : report.OpeningPackSource->Combat)
        npc.NativeResetIntervalMs[0] = 200;
    forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->Sources.front().MinimumMainhandIntervalMs, 200u);
    EXPECT_EQ(forecast->Sources.front().MainhandSlots, 26u);
    report.OpeningPackSource->Combat.front().NativeBaseIntervalMs[0] = 1;
    EXPECT_FALSE(ForecastPveUkOpeningDamage(report, frame, 1000));
    report.OpeningPackSource->Combat.front().ParryHasteEnabled = false;
    report.OpeningPackSource->Combat.front().NativeBaseIntervalMs[0].reset();
    EXPECT_TRUE(ForecastPveUkOpeningDamage(report, frame, 1000));
}

TEST(PveRunControllerTest, UkDamageWindowRejectsUnsupportedTimingStagesAndMixedCurrentRecipientSources)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = UkDamageWindowReadiness(frame);
    ASSERT_TRUE(ForecastPveUkOpeningDamage(original, frame, 1000));
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { r.OpeningPackSource->Combat.front().ParryHasteEnabled.reset(); },
        [](auto& r) { r.OpeningPackSource->Combat.front().NativeResetIntervalMs[0].reset(); },
        [](auto& r) { r.OpeningPackSource->Combat.front().NativeResetIntervalMs[0] = 0; },
        [](auto& r) { r.OpeningPackSource->Combat.front().NativeResetIntervalMs[0] = UINT32_MAX; },
        [](auto& r) { r.OpeningPackSource->Combat.front().Offhand = true; },
        [](auto& r) { r.OpeningPackSource->Combat.front().ScheduledCasts->front().RepeatMinimumMs = 6000; },
        [](auto& r) { r.OpeningPackSource->Combat.front().ScheduledCasts->front().ChancePercent = 99; },
        [](auto& r) { r.OpeningPackSource->Combat.front().ScheduledCasts->front().CastFlags = 0; },
        [](auto& r) { r.NpcBasicMeleeTargets->front().Physical.Critical.reset(); },
        [](auto& r) { r.NpcMeleeDoneTargets->front().Physical.Armor.reset(); },
        [](auto& r) { r.NpcDirectSpellTargets->front().Stage.reset(); },
        [](auto& r) { ++r.NpcDirectSpellTargets->front().RecipientHealth; },
        [](auto& r)
        {
            ++r.NpcBasicMeleeTargets->front().RecipientHealth;
            ++r.NpcMeleeDoneTargets->front().RecipientHealth;
            ++r.NpcDirectSpellTargets->front().RecipientHealth;
        },
        [](auto& r) { r.OpeningPackSource->Engaged.push_back(r.OpeningPackSource->Combat.front().Guid); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = original;
        changes[index](changed);
        EXPECT_FALSE(ForecastPveUkOpeningDamage(changed, frame, 1000)) << index;
    }
}

TEST(PveRunControllerTest, UkDamageWindowPublicationRejectsAlteredDerivedWorkAndKeepsUnknownWithoutReadiness)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = UkDamageWindowReadiness(*current);
    report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, *current, 1000);
    ASSERT_TRUE(report.OpeningDamageForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    using Mutation = std::function<void(PveUkOpeningDamageForecast&)>;
    std::vector<Mutation> changes{[](auto& f) { ++f.ConditionalStageDamage; },
                                  [](auto& f) { ++f.SampledAt; },
                                  [](auto& f) { ++f.Recipient.AiEpoch; },
                                  [](auto& f) { ++f.RecipientHealth; },
                                  [](auto& f) { ++f.RecipientArmor; },
                                  [](auto& f) { f.HorizonMs = 120001; },
                                  [](auto& f) { ++f.Sources.front().CasterGuid; },
                                  [](auto& f) { ++f.Sources.front().MinimumMainhandIntervalMs; },
                                  [](auto& f) { ++f.Sources.front().MainhandSlots; },
                                  [](auto& f) { ++f.Sources.front().ReplacementSlots; },
                                  [](auto& f) { ++f.Sources.front().DirectOpportunities; },
                                  [](auto& f) { ++f.Sources.front().MainhandStageAmount; },
                                  [](auto& f) { ++f.Sources.front().ConditionalStageDamage; },
                                  [](auto& f) { f.Sources.pop_back(); }};
    for (std::size_t index = 0; index < changes.size(); ++index)
    {
        auto changed = report;
        changes[index](*changed.OpeningDamageForecast);
        EXPECT_FALSE(store.PublishReadiness(changed, 1000)) << index;
    }
    report.NpcBasicMeleeTargets->front().Physical.Critical.reset();
    report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, *current, 1000);
    EXPECT_FALSE(report.OpeningDamageForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->State, Readiness::Unknown);
    RecordProperty("native_uk_opening_damage_forecast_capacity_granted", 0);
}

TEST(PveRunControllerTest, UkDamageWindowEquivalentPublicationPreservesWindowOriginAndOldReceiptAge)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = UkDamageWindowReadiness(*current);
    report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, *current, 1000);
    ASSERT_TRUE(report.OpeningDamageForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(retained && retained->OpeningDamageForecast);
    EXPECT_EQ(retained->OpeningDamageForecast, report.OpeningDamageForecast);
    EXPECT_EQ(retained->OpeningDamageForecast->SampledAt, 1000u);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    frame.PublishedAt = 1002;
    ++frame.Members[0].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

namespace
{
PveRunMapReadiness UkCriticalWeightedReadiness(PveStagedRunFrame const& frame)
{
    auto report = UkDamageWindowReadiness(frame);
    for (auto& npc : report.OpeningPackSource->Combat)
        npc.ParryHasteEnabled = true;
    for (auto& fact : *report.NpcBasicMeleeTargets)
        fact.Physical.CriticalChance =
            PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::BasicMelee, 5.0f, false, false, false);
    for (auto& fact : *report.NpcMeleeDoneTargets)
        fact.Physical.CriticalChance =
            PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::MeleeSpell, -100.0f, false, false, false);
    for (auto& fact : *report.NpcDirectSpellTargets)
        fact.Physical.CriticalChance =
            PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::MeleeSpell, -100.0f, false, false, false);
    return report;
}
}  // namespace

TEST(PveRunControllerTest, UkDamageWindowWeightsNativeCriticalInputsWithoutUsingParryEnvelopeAsNominalRate)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkCriticalWeightedReadiness(frame);
    auto forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast && forecast->NominalCriticalWeightedStageWork);
    double total = 0;
    for (std::size_t index = 0; index < forecast->Sources.size(); ++index)
    {
        auto const& row = forecast->Sources[index];
        auto const& basic = (*report.NpcBasicMeleeTargets)[index].Physical;
        auto const& strike = (*report.NpcMeleeDoneTargets)[index].Physical;
        auto const& direct = (*report.NpcDirectSpellTargets)[index].Physical;
        EXPECT_EQ(row.MainhandSlots, 13u);
        EXPECT_EQ(row.NominalMainhandSlots, 3u);
        std::uint64_t whiteSamples = 0;
        for (unsigned roll = 0; roll < 100; ++roll)
            whiteSamples += roll < 5 ? basic.Critical->Maximum : basic.Armor->Maximum;
        double whiteMean = static_cast<double>(whiteSamples) / 100.0;
        double maximum = 0;
        for (unsigned replacements = 0; replacements <= row.ReplacementSlots; ++replacements)
        {
            double work = row.DirectOpportunities * static_cast<double>(direct.Armor->Maximum);
            for (unsigned swing = 0; swing < row.NominalMainhandSlots; ++swing)
                work += swing < replacements ? strike.Armor->Maximum : whiteMean;
            maximum = std::max(maximum, work);
        }
        ASSERT_TRUE(row.NominalCriticalWeightedStageWork);
        EXPECT_NEAR(*row.NominalCriticalWeightedStageWork, maximum, 1e-9);
        EXPECT_LT(*row.NominalCriticalWeightedStageWork, row.ConditionalStageDamage);
        total += maximum;
    }
    EXPECT_NEAR(*forecast->NominalCriticalWeightedStageWork, total, 1e-9);
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, UkDamageWindowKeepsUnknownChanceAndUnmodelledCrushingOutOfNominalWork)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = UkCriticalWeightedReadiness(frame);
    auto report = original;
    report.NpcBasicMeleeTargets->front().Physical.CriticalChance.reset();
    auto forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_FALSE(forecast->NominalCriticalWeightedStageWork);
    EXPECT_GT(forecast->ConditionalStageDamage, 0u);
    report = original;
    report.NpcBasicMeleeTargets->front().Physical.CriticalChance =
        PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::BasicMelee, 5.0f, false, false, true);
    forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_FALSE(forecast->NominalCriticalWeightedStageWork);
    report = original;
    report.NpcBasicMeleeTargets->front().Physical.CriticalChance =
        PreviewPveNpcPhysicalCriticalChance(PveNpcPhysicalCriticalPath::BasicMelee, 5.0f, true, false, false);
    forecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_FALSE(forecast->NominalCriticalWeightedStageWork);
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, UkDamageWindowRejectsChancePathAndDerivedNominalTamperingAtPublication)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = UkCriticalWeightedReadiness(*current);
    report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, *current, 1000);
    ASSERT_TRUE(report.OpeningDamageForecast && report.OpeningDamageForecast->NominalCriticalWeightedStageWork);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto changed = report;
    ++changed.NpcBasicMeleeTargets->front().Physical.CriticalChance->UpperPercent;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    changed = report;
    changed.NpcBasicMeleeTargets->front().Physical.CriticalChance->Path = PveNpcPhysicalCriticalPath::MeleeSpell;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    changed = report;
    ++*changed.OpeningDamageForecast->NominalCriticalWeightedStageWork;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    changed = report;
    ++changed.OpeningDamageForecast->Sources.front().NominalMainhandSlots;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    changed = report;
    changed.OpeningDamageForecast->Sources.front().NominalCriticalWeightedStageWork.reset();
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->State, Readiness::Unknown);
    RecordProperty("native_npc_critical_weighted_work_capacity_granted", 0);
}

namespace
{
PveRunMapReadiness UkSupportWindowReadiness(PveStagedRunFrame const& frame)
{
    auto report = UkCriticalWeightedReadiness(frame);
    report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, frame, 1000);
    auto healing = HealingTargetReadiness(frame);
    auto& fact = healing.HealingTargets->front();
    fact.RecipientHealth = report.OpeningDamageForecast->RecipientHealth;
    fact.RecipientMaximumHealth = report.OpeningDamageForecast->RecipientMaximumHealth;
    fact.Done = fact.Taken = {2000, 3000};
    fact.IfCritical.reset();
    fact.IfCriticalUnchanged.reset();
    fact.IfTakenUnchanged =
        PreviewSupportHealHealthStage(fact.Taken, 0, fact.RecipientHealth, fact.RecipientMaximumHealth);
    fact.CastInput = PveCastWorkInput{
        frame.Members[1].Actor.Ticket.Generation, 1000, 5000, 10000, Readiness::Ready, 500, 2500, 1500, 0, 0};
    report.HealingTargets = std::move(healing.HealingTargets);
    return report;
}
}  // namespace

TEST(PveRunControllerTest, UkSupportWindowCombinesFreshHealingTimingManaAndCurrentIncomingWork)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkSupportWindowReadiness(frame);
    auto forecast = ForecastPveUkOpeningSupport(report, frame, 1000);
    ASSERT_TRUE(forecast);
    ASSERT_EQ(forecast->Alternatives.size(), 1u);
    auto const& row = forecast->Alternatives.front();
    EXPECT_EQ(row.FirstHealAtMs, 2500u);
    EXPECT_EQ(row.IntervalMs, 2500u);
    EXPECT_EQ(row.TimedCasts, 2u);
    EXPECT_EQ(row.AffordableCasts, 2u);
    EXPECT_EQ(row.ReservedMana, 2000u);
    EXPECT_EQ(row.ManaSpent, 1000u);
    EXPECT_EQ(row.PotentialHealingMinimum, 4000u);
    EXPECT_EQ(row.PotentialHealingMaximum, 6000u);
    ASSERT_TRUE(row.NominalHealthMarginBeforeFirstHeal);
    auto before = ForecastPveUkOpeningDamage(report, frame, 1000, 2499);
    EXPECT_DOUBLE_EQ(*row.NominalHealthMarginBeforeFirstHeal,
                     before->RecipientHealth - *before->NominalCriticalWeightedStageWork);
    EXPECT_DOUBLE_EQ(*row.NominalHealthMarginAtEnd,
                     report.OpeningDamageForecast->RecipientHealth + 4000.0 -
                         *report.OpeningDamageForecast->NominalCriticalWeightedStageWork);
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, UkSupportWindowRetainsManaReserveAndExactCompletionBoundaries)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkSupportWindowReadiness(frame);
    for (auto [horizon, count] :
         std::vector<std::pair<std::uint32_t, std::uint32_t>>{{0, 0}, {2499, 0}, {2500, 1}, {4999, 1}, {5000, 2}})
    {
        report.OpeningDamageForecast = ForecastPveUkOpeningDamage(report, frame, 1000, horizon);
        auto forecast = ForecastPveUkOpeningSupport(report, frame, 1000);
        ASSERT_TRUE(forecast);
        EXPECT_EQ(forecast->Alternatives.front().TimedCasts, count) << horizon;
    }
    auto& input = *report.HealingTargets->front().CastInput;
    for (auto [mana, count] :
         std::vector<std::pair<std::uint32_t, std::uint32_t>>{{1999, 0}, {2000, 0}, {2499, 0}, {2500, 1}, {3000, 2}})
    {
        input.Mana = mana;
        auto forecast = ForecastPveUkOpeningSupport(report, frame, 1000);
        ASSERT_TRUE(forecast);
        EXPECT_EQ(forecast->Alternatives.front().AffordableCasts, count) << mana;
    }
    input.Mana = 5000;
    input.GlobalCooldownMs = 4000;
    EXPECT_EQ(ForecastPveUkOpeningSupport(report, frame, 1000)->Alternatives.front().TimedCasts, 1u);
    input.GlobalCooldownMs = 1500;
    input.SingleCastMana = 0;
    EXPECT_EQ(ForecastPveUkOpeningSupport(report, frame, 1000)->Alternatives.front().AffordableCasts, 2u);
    EXPECT_EQ(ForecastPveUkOpeningSupport(report, frame, 1000, 100)->Alternatives.front().AffordableCasts, 0u);
    EXPECT_FALSE(ForecastPveUkOpeningSupport(report, frame, 1000, 101));
}

TEST(PveRunControllerTest, UkSupportWindowDoesNotInferZeroCapacityFromCurrentFullHealthOrBorrowUnknownInputs)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto original = UkSupportWindowReadiness(frame);
    for (auto& fact : *original.NpcBasicMeleeTargets)
        fact.RecipientHealth = fact.RecipientMaximumHealth;
    for (auto& fact : *original.NpcMeleeDoneTargets)
        fact.RecipientHealth = fact.RecipientMaximumHealth;
    for (auto& fact : *original.NpcDirectSpellTargets)
        fact.RecipientHealth = fact.RecipientMaximumHealth;
    original.OpeningDamageForecast = ForecastPveUkOpeningDamage(original, frame, 1000);
    ASSERT_TRUE(original.OpeningDamageForecast);
    auto& fact = original.HealingTargets->front();
    fact.RecipientHealth = fact.RecipientMaximumHealth;
    fact.IfTakenUnchanged =
        PreviewSupportHealHealthStage(fact.Taken, 500, fact.RecipientHealth, fact.RecipientMaximumHealth);
    ASSERT_EQ(fact.IfTakenUnchanged->HealthGainIfUnchanged.Maximum, 0u);
    auto forecast = ForecastPveUkOpeningSupport(original, frame, 1000);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(forecast->Alternatives.front().PotentialHealingMinimum, 3000u);
    using Mutation = std::function<void(PveHealingTargetFact&)>;
    for (auto mutate :
         std::vector<Mutation>{
             [](auto& f) { f.CastInput.reset(); }, [](auto& f) { f.CastInput->SingleCastMana.reset(); },
             [](auto& f) { f.CastInput->CastOccupancyMs.reset(); }, [](auto& f) { f.CastInput->CastOccupancyMs = 0; },
             [](auto& f) { f.CastInput->Availability = Readiness::NotReady; },
             [](auto& f) { f.CastInput->Availability = Readiness::Unknown; },
             [](auto& f) { ++f.CastInput->Generation; }, [](auto& f) { f.CastInput->SampledAt = 1001; },
             [](auto& f) { f.CastInput->SampledAt = 999; }, [](auto& f) { f.IfTakenUnchanged.reset(); }})
    {
        auto changed = original;
        mutate(changed.HealingTargets->front());
        EXPECT_FALSE(ForecastPveUkOpeningSupport(changed, frame, 1000));
    }
}

TEST(PveRunControllerTest, UkSupportWindowPublicationRecomputesValuesAndDoesNotRefreshSampleAge)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = UkSupportWindowReadiness(*current);
    report.OpeningSupportForecast = ForecastPveUkOpeningSupport(report, *current, 1000);
    ASSERT_TRUE(report.OpeningSupportForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    using Mutation = std::function<void(PveUkOpeningSupportForecast&)>;
    for (auto mutate : std::vector<Mutation>{[](auto& f) { ++f.Alternatives.front().AffordableCasts; },
                                             [](auto& f) { ++f.Alternatives.front().PotentialHealingMinimum; },
                                             [](auto& f) { ++f.Alternatives.front().ManaSpent; },
                                             [](auto& f) { ++*f.Alternatives.front().NominalHealthMarginAtEnd; },
                                             [](auto& f) { ++f.Selected; }, [](auto& f) { ++f.SampledAt; }})
    {
        auto changed = report;
        mutate(*changed.OpeningSupportForecast);
        EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    }
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(retained && retained->OpeningSupportForecast);
    EXPECT_EQ(retained->OpeningSupportForecast, report.OpeningSupportForecast);
    EXPECT_EQ(retained->State, Readiness::Unknown);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    RecordProperty("native_uk_opening_support_full_capacity_granted", 0);
}

TEST(PveRunControllerTest, UkSupportWindowSourceOriginIsOwnedByStoreAndCannotRepublishOldFactsAsNew)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    frame.SourcePublishedAt = 1;  // An external publisher cannot backdate the store-owned source.
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->SourcePublishedAt, 1000u);
    auto report = UkSupportWindowReadiness(*current);
    report.OpeningSupportForecast = ForecastPveUkOpeningSupport(report, *current, 1000);
    ASSERT_TRUE(report.OpeningSupportForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    frame.SourcePublishedAt = 999999;
    for (auto& member : frame.Members)
        member.Actor.Ticket.SampledAt = 1001;
    ASSERT_TRUE(store.Publish(frame, 1001));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1001);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->SourcePublishedAt, 1000u);
    auto replay = report;
    replay.Publication = current->Publication;
    replay.SampledAt = 1001;
    EXPECT_FALSE(store.PublishReadiness(replay, 1001));
    frame.PublishedAt = 1002;
    for (auto& member : frame.Members)
        member.Actor.Ticket.SampledAt = 1002;
    ++frame.Members.front().Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1002);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->SourcePublishedAt, 1002u);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, UkSupportWindowCountsOnlyCompletionsAfterActualStartDelay)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkSupportWindowReadiness(frame);
    for (auto [delay, casts] : std::vector<std::pair<std::uint32_t, std::uint32_t>>{
             {0, 2}, {1, 1}, {1499, 1}, {2500, 1}, {2501, 0}, {120000, 0}})
    {
        report.HealingTargets->front().CastInput->StartDelayMs = std::uint32_t{delay};
        auto forecast = ForecastPveUkOpeningSupport(report, frame, 1000);
        ASSERT_TRUE(forecast);
        auto const& row = forecast->Alternatives.front();
        EXPECT_EQ(row.StartDelayMs, delay);
        EXPECT_EQ(row.FirstHealAtMs, delay + 2500);
        EXPECT_EQ(row.TimedCasts, casts) << delay;
        EXPECT_EQ(row.AffordableCasts, casts) << delay;
        EXPECT_EQ(row.ManaSpent, 500u * casts);
        EXPECT_EQ(row.PotentialHealingMinimum, 2000u * casts);
        if (casts)
        {
            auto before = ForecastPveUkOpeningDamage(report, frame, 1000, row.FirstHealAtMs - 1);
            ASSERT_TRUE(before && before->NominalCriticalWeightedStageWork);
            EXPECT_DOUBLE_EQ(*row.NominalHealthMarginBeforeFirstHeal,
                             before->RecipientHealth - *before->NominalCriticalWeightedStageWork);
        }
        else
            EXPECT_FALSE(row.NominalHealthMarginBeforeFirstHeal);
    }
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, UkSupportWindowCannotAssumeAFreeSlotOrPublishForgedStartDelay)
{
    PveRunMapStore store;
    auto frame = StagedMapFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = UkSupportWindowReadiness(*current);
    report.HealingTargets->front().CastInput->StartDelayMs.reset();
    EXPECT_FALSE(ForecastPveUkOpeningSupport(report, *current, 1000));
    report.HealingTargets->front().CastInput->StartDelayMs = 120001;
    EXPECT_FALSE(ForecastPveUkOpeningSupport(report, *current, 1000));
    EXPECT_FALSE(store.PublishReadiness(report, 1000));
    report.HealingTargets->front().CastInput->StartDelayMs = 1500;
    report.OpeningSupportForecast = ForecastPveUkOpeningSupport(report, *current, 1000);
    ASSERT_TRUE(report.OpeningSupportForecast);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    auto changed = report;
    --changed.OpeningSupportForecast->Alternatives.front().StartDelayMs;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    changed = report;
    --changed.OpeningSupportForecast->Alternatives.front().FirstHealAtMs;
    EXPECT_FALSE(store.PublishReadiness(changed, 1000));
}

TEST(PveRunControllerTest, UkSupportWindowReservesCurrentUnpaidManaBeforePromisingNewCasts)
{
    auto frame = StagedMapFrame();
    frame.Publication = 1;
    auto report = UkSupportWindowReadiness(frame);
    auto& input = *report.HealingTargets->front().CastInput;
    input.Mana = 3000;
    for (auto [pending, count] : std::vector<std::pair<std::uint32_t, std::uint32_t>>{
             {0, 2}, {1, 1}, {500, 1}, {501, 0}, {1000, 0}, {1001, 0}, {2147483647u, 0}})
    {
        input.PendingMana = std::uint32_t{pending};
        auto forecast = ForecastPveUkOpeningSupport(report, frame, 1000);
        ASSERT_TRUE(forecast);
        auto const& row = forecast->Alternatives.front();
        EXPECT_EQ(row.PendingMana, pending);
        EXPECT_EQ(row.ReservedMana, 2000u);
        EXPECT_EQ(row.TimedCasts, 2u);
        EXPECT_EQ(row.AffordableCasts, count) << pending;
        EXPECT_EQ(row.ManaSpent, 500u * count);
        EXPECT_EQ(row.PotentialHealingMinimum, 2000u * count);
    }
    input.PendingMana.reset();
    EXPECT_FALSE(ForecastPveUkOpeningSupport(report, frame, 1000));
    input.PendingMana = 2147483648u;
    EXPECT_FALSE(ForecastPveUkOpeningSupport(report, frame, 1000));
    input.PendingMana = 3000;
    input.SingleCastMana = 0;
    EXPECT_EQ(ForecastPveUkOpeningSupport(report, frame, 1000)->Alternatives.front().AffordableCasts, 0u);
}

namespace
{
PveStagedRunFrame InitialFrostPartyFrame()
{
    auto frame = StagedMapFrame();
    frame.Members[0].Actor.Class = 1;
    frame.Members[1].Actor.Class = 5;
    SupplyMagePercentSpell(frame);
    auto spell = frame.Members[2].Actor.Spells.back();
    for (std::size_t index = 2; index < frame.Members.size(); ++index)
    {
        auto& actor = frame.Members[index].Actor;
        actor.Class = 8;
        actor.Level = 80;
        actor.CombatStrategies = {"frost"};
        actor.CombatStrategyData = Readiness::Ready;
        actor.Spells = {spell};
        actor.Ticket.Query.Spells = {116};
    }
    return frame;
}

PveRunMapReadiness InitialFrostPartyReadiness(PveStagedRunFrame const& frame)
{
    auto report = UkSupportWindowReadiness(frame);
    auto source = MagePercentReadiness(frame);
    report.MageDamagePercentTargets.emplace();
    std::uint32_t health = 0;
    for (auto const& npc : report.OpeningPackSource->Combat)
        health += npc.Health;
    for (std::size_t index = 2; index < frame.Members.size(); ++index)
        for (auto fact : *source.MageDamagePercentTargets)
        {
            auto const& actor = frame.Members[index].Actor;
            fact.Caster = actor.Ticket.Actor;
            fact.CasterLevel = actor.Level;
            fact.CastInput = PveCastWorkInput{
                actor.Ticket.Generation, 1000, 100000, 100000, Readiness::Ready, 500, 2500, 1500, 0, 0};
            fact.InitialFrostboltTarget = Readiness::Ready;
            fact.Done[1] = SupportMageDamageDoneStageRange{health, health};
            fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 0, 1.0f);
            report.MageDamagePercentTargets->push_back(fact);
        }
    report.PartyAuraLifetimeMs = std::numeric_limits<std::uint32_t>::max();
    report.OpeningActorControl = Readiness::Ready;
    for (auto& npc : report.OpeningPackSource->Combat)
        npc.SecondWind = PreviewPveUkSecondWindStage(npc.MaximumHealth, false);
    return report;
}
PveRunMapReadiness SecondWindThresholdReadiness(PveStagedRunFrame const& frame, bool present, bool oneHealth = false)
{
    auto report = InitialFrostPartyReadiness(frame);
    std::uint64_t total = 0;
    for (auto& npc : report.OpeningPackSource->Combat)
    {
        npc.Health = oneHealth ? 1u : npc.MaximumHealth;
        npc.SecondWind = PreviewPveUkSecondWindStage(npc.MaximumHealth, present);
        total += npc.Health;
    }
    auto amount = oneHealth ? 1u : static_cast<std::uint32_t>((total * 5 + 11) / 12);
    for (auto& fact : *report.MageDamagePercentTargets)
    {
        auto npc = std::find_if(report.OpeningPackSource->Combat.begin(), report.OpeningPackSource->Combat.end(),
                                [&](auto const& value) { return value.Guid == fact.RecipientGuid; });
        fact.RecipientHealth = npc->Health;
        fact.RecipientMaximumHealth = npc->MaximumHealth;
        fact.Done[1] = SupportMageDamageDoneStageRange{amount, amount};
        fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 0, 1.0f);
    }
    return report;
}

}  // namespace

TEST(PveRunControllerTest, InitialUkPartyEstimateSecondWindStageUsesNativeSafeRounding)
{
    EXPECT_FALSE(PreviewPveUkSecondWindStage(0, false));
    EXPECT_FALSE(PreviewPveUkSecondWindStage(0, true));
    for (auto maximum : {1u, 99u, 100u, 101u, 10000u, std::numeric_limits<std::uint32_t>::max()})
    {
        auto absent = PreviewPveUkSecondWindStage(maximum, false);
        auto present = PreviewPveUkSecondWindStage(maximum, true);
        ASSERT_TRUE(absent && present);
        EXPECT_TRUE(absent->IsConsistent(maximum));
        EXPECT_TRUE(present->IsConsistent(maximum));
        EXPECT_EQ(absent->MaximumHealPerTick, 0u);
        EXPECT_EQ(absent->MinimumPeriodMs, 0u);
        EXPECT_EQ(present->MinimumPeriodMs, 1000u);
        auto expected = (std::uint64_t{maximum} + 99) / 100;
        EXPECT_EQ(present->MaximumHealPerTick, expected);
        EXPECT_GE(std::uint64_t{present->MaximumHealPerTick} * 100, maximum);
        auto changed = *present;
        ++changed.MaximumHealPerTick;
        EXPECT_FALSE(changed.IsConsistent(maximum));
    }
}

TEST(PveRunControllerTest, InitialUkPartyEstimateSecondWindExtendsTheKillWindowAndCastReservations)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto absentReport = SecondWindThresholdReadiness(frame, false);
    auto presentReport = SecondWindThresholdReadiness(frame, true);
    auto absent = EstimatePveUkOpeningParty(absentReport, frame, 1000);
    auto present = EstimatePveUkOpeningParty(presentReport, frame, 1000);
    ASSERT_TRUE(absent && present);
    EXPECT_EQ(absent->HorizonMs, 5500u);
    EXPECT_EQ(absent->PotentialEnemyHealing, 0u);
    EXPECT_EQ(absent->RequiredDamage, absent->EnemyHealth);
    EXPECT_EQ(present->HorizonMs, 8000u);
    std::uint64_t tick = 0;
    for (auto const& npc : presentReport.OpeningPackSource->Combat)
        tick += npc.SecondWind->MaximumHealPerTick;
    EXPECT_EQ(present->PotentialEnemyHealing, 9u * tick);
    EXPECT_EQ(present->RequiredDamage, present->EnemyHealth + present->PotentialEnemyHealing);
    for (std::size_t index = 0; index < present->Damage.size(); ++index)
    {
        EXPECT_EQ(absent->Damage[index].PlannedCasts, 2u);
        EXPECT_EQ(present->Damage[index].PlannedCasts, 3u);
        EXPECT_EQ(present->Damage[index].PlannedMana, 1500u);
    }
    EXPECT_EQ(presentReport.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, InitialUkPartyEstimateSecondWindRejectsUnknownOrMalformedRecovery)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto report = InitialFrostPartyReadiness(frame);
    ASSERT_TRUE(EstimatePveUkOpeningParty(report, frame, 1000));
    auto& recovery = report.OpeningPackSource->Combat.front().SecondWind;
    recovery.reset();
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
    recovery = PreviewPveUkSecondWindStage(report.OpeningPackSource->Combat.front().MaximumHealth, true);
    ++recovery->MinimumPeriodMs;
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
    recovery->MinimumPeriodMs = 1000;
    ++recovery->MaximumHealPerTick;
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
    recovery = PveNpcSecondWindStage{false, 1000, 1};
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
}

TEST(PveRunControllerTest, InitialUkPartyEstimateSecondWindRetainsAuraAndManaMargins)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto report = SecondWindThresholdReadiness(frame, true);
    auto estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    ASSERT_EQ(estimate->HorizonMs, 8000u);
    report.PartyAuraLifetimeMs = 12000;
    estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->State, Readiness::Unknown);
    EXPECT_FALSE(estimate->AuraWindowStable);
    report.PartyAuraLifetimeMs = std::numeric_limits<std::uint32_t>::max();
    for (auto& fact : *report.MageDamagePercentTargets)
        fact.CastInput->Mana = 21000;
    estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->State, Readiness::NotReady);
    EXPECT_TRUE(std::none_of(estimate->Damage.begin(), estimate->Damage.end(),
                             [](auto const& value) { return value.ManaFits; }));
}

TEST(PveRunControllerTest, InitialUkPartyEstimateSecondWindCannotCreditDamageBelowEnemyRecovery)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto absent = EstimatePveUkOpeningParty(SecondWindThresholdReadiness(frame, false, true), frame, 1000);
    auto report = SecondWindThresholdReadiness(frame, true, true);
    auto present = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(absent && present);
    EXPECT_EQ(absent->HorizonMs, 5500u);
    EXPECT_EQ(present->State, Readiness::NotReady);
    EXPECT_EQ(present->HorizonMs, 120000u);
    std::uint64_t tick = 0;
    for (auto const& npc : report.OpeningPackSource->Combat)
        tick += npc.SecondWind->MaximumHealPerTick;
    EXPECT_EQ(present->PotentialEnemyHealing, 121u * tick);
    EXPECT_EQ(present->RequiredDamage, present->EnemyHealth + present->PotentialEnemyHealing);
}

TEST(PveRunControllerTest, InitialUkPartyEstimateCombinesExactFrostDamageKillWindowHealingAndMana)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto report = InitialFrostPartyReadiness(frame);
    ASSERT_TRUE(IsPveMageDamagePercentTargetsReportCurrent(report, frame, 1000));
    auto estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->HorizonMs, 5500u);
    EXPECT_EQ(estimate->HealingCaster, frame.Members[1].Actor.Ticket.Actor);
    EXPECT_EQ(estimate->HealingSpell, report.HealingTargets->front().Source.LearnedSpell);
    EXPECT_EQ(estimate->Damage.size(), 3u);
    EXPECT_EQ(estimate->State, Readiness::Ready);
    EXPECT_TRUE(estimate->AuraWindowStable);
    EXPECT_GT(estimate->HealthMarginBeforeFirstHeal, 0);
    EXPECT_GE(estimate->HealthMarginAtEnd, 0);
    for (auto const& row : estimate->Damage)
    {
        EXPECT_EQ(row.PlannedCasts, 2u);
        EXPECT_EQ(row.PlannedMana, 1000u);
        EXPECT_TRUE(row.ManaFits);
        EXPECT_EQ(row.FirstDamageAtMs, 5500u);
    }
    // A positive contribution estimate is not the independent overall native pull report.
    EXPECT_EQ(report.State, Readiness::Unknown);
}

TEST(PveRunControllerTest, InitialUkPartyEstimateKeepsUnsupportedStrategiesActorsAndMissingTargetInputsUnknown)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto original = InitialFrostPartyReadiness(frame);
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    for (auto mutate :
         std::vector<Mutation>{[](auto& r) { r.PartyAuraLifetimeMs.reset(); },
                               [](auto& r) { r.OpeningActorControl = Readiness::NotReady; },
                               [](auto& r) { r.OpeningActorControl = Readiness::Unknown; }, [](auto& r)
                               { r.MageDamagePercentTargets->front().InitialFrostboltTarget = Readiness::Unknown; },
                               [](auto& r)
                               { r.MageDamagePercentTargets->front().InitialFrostboltTarget = Readiness::NotReady; },
                               [](auto& r) { r.MageDamagePercentTargets->front().CastInput.reset(); },
                               [](auto& r) { r.MageDamagePercentTargets->front().CastInput->SingleCastMana.reset(); },
                               [](auto& r) { r.MageDamagePercentTargets->front().CastInput->PendingMana.reset(); },
                               [](auto& r) { r.MageDamagePercentTargets->front().Taken[1].reset(); }})
    {
        auto changed = original;
        mutate(changed);
        EXPECT_FALSE(EstimatePveUkOpeningParty(changed, frame, 1000));
    }
    frame.Members[2].Actor.CombatStrategies = {"arcane"};
    EXPECT_FALSE(EstimatePveUkOpeningParty(original, frame, 1000));
    frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    frame.Members[0].Actor.Class = 2;
    EXPECT_FALSE(EstimatePveUkOpeningParty(original, frame, 1000));
}

TEST(PveRunControllerTest, InitialUkPartyEstimateRejectsInsufficientDpsManaAndUnboundedKillTime)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto original = InitialFrostPartyReadiness(frame);
    auto report = original;
    for (auto& fact : *report.MageDamagePercentTargets)
        fact.CastInput->Mana = 20999;
    auto estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->State, Readiness::NotReady);
    EXPECT_TRUE(
        std::none_of(estimate->Damage.begin(), estimate->Damage.end(), [](auto const& row) { return row.ManaFits; }));
    report = original;
    for (auto& fact : *report.MageDamagePercentTargets)
    {
        fact.CastInput->Mana = 21000;
        fact.CastInput->PendingMana = 1;
    }
    estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->State, Readiness::NotReady);
    report = original;
    for (auto& fact : *report.MageDamagePercentTargets)
    {
        fact.Done[1] = SupportMageDamageDoneStageRange{1, 1};
        fact.Taken[1] = PreviewSupportMageDamageTakenStage(*fact.Done[1], 0, 1.0f);
    }
    estimate = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(estimate);
    EXPECT_EQ(estimate->HorizonMs, 120000u);
    EXPECT_EQ(estimate->State, Readiness::NotReady);
}

TEST(PveRunControllerTest, InitialUkPartyEstimateExpiresChangingModifiersAndCannotMixCasterSamples)
{
    auto frame = InitialFrostPartyFrame();
    frame.Publication = 1;
    auto original = InitialFrostPartyReadiness(frame);
    auto estimate = EstimatePveUkOpeningParty(original, frame, 1000);
    ASSERT_TRUE(estimate);
    auto report = original;
    report.PartyAuraLifetimeMs = estimate->HorizonMs + estimate->ApproachAllowanceMs;
    auto exact = EstimatePveUkOpeningParty(report, frame, 1000);
    ASSERT_TRUE(exact);
    EXPECT_TRUE(exact->AuraWindowStable);
    EXPECT_EQ(exact->State, Readiness::Ready);
    auto aged = EstimatePveUkOpeningParty(report, frame, 1001);
    ASSERT_TRUE(aged);
    EXPECT_FALSE(aged->AuraWindowStable);
    EXPECT_EQ(aged->State, Readiness::Unknown);
    report = original;
    ++*(*report.MageDamagePercentTargets)[1].CastInput->SingleCastMana;
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
    report = original;
    ++report.MageDamagePercentTargets->front().CastInput->Generation;
    EXPECT_FALSE(EstimatePveUkOpeningParty(report, frame, 1000));
    EXPECT_FALSE(EstimatePveUkOpeningParty(original, frame, 1501));
}

TEST(PveRunControllerTest, InitialUkPartyEstimatePublicationRecomputesAmountsMarginsAndSelectedSources)
{
    PveRunMapStore store;
    auto frame = InitialFrostPartyFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = InitialFrostPartyReadiness(*current);
    report.OpeningPartyEstimate = EstimatePveUkOpeningParty(report, *current, 1000);
    ASSERT_TRUE(report.OpeningPartyEstimate);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    using Mutation = std::function<void(PveUkOpeningPartyEstimate&)>;
    for (auto mutate :
         std::vector<Mutation>{[](auto& e) { ++e.HorizonMs; }, [](auto& e) { ++e.EnemyHealth; }, [](auto& e)
                               { ++e.Damage.front().PlannedCasts; }, [](auto& e) { ++e.Damage.front().PlannedMana; },
                               [](auto& e) { e.Damage.front().ManaFits = false; },
                               [](auto& e) { e.DamageLandingFraction = 1.0; },
                               [](auto& e) { ++e.HealthMarginBeforeFirstHeal; }, [](auto& e) { ++e.HealthMarginAtEnd; },
                               [](auto& e) { ++e.HealingAlternative; }, [](auto& e) { ++e.HealingCaster.Guid; },
                               [](auto& e) { ++e.HealingSpell; }, [](auto& e) { e.AuraWindowStable = false; }})
    {
        auto changed = report;
        mutate(*changed.OpeningPartyEstimate);
        EXPECT_FALSE(store.PublishReadiness(changed, 1000));
    }
    auto retained = store.ReadReadiness(frame.Control, 1000);
    ASSERT_TRUE(retained && retained->OpeningPartyEstimate);
    EXPECT_EQ(retained->State, Readiness::Unknown);
}

TEST(PveRunControllerTest, InitialUkPartyEstimateRetainsSourceOriginAcrossEquivalentPublicationOnly)
{
    PveRunMapStore store;
    auto frame = InitialFrostPartyFrame();
    ASSERT_TRUE(store.Publish(frame, 1000));
    auto current = store.Read(frame.Group, frame.ProfileId, frame.Instance, 1000);
    ASSERT_TRUE(current);
    auto report = InitialFrostPartyReadiness(*current);
    report.OpeningPartyEstimate = EstimatePveUkOpeningParty(report, *current, 1000);
    ASSERT_TRUE(report.OpeningPartyEstimate);
    ASSERT_TRUE(store.PublishReadiness(report, 1000));
    frame.PublishedAt = 1001;
    for (auto& member : frame.Members)
    {
        ++member.Actor.Ticket.Sequence;
        member.Actor.Ticket.SampledAt = 1001;
    }
    ASSERT_TRUE(store.Publish(frame, 1001));
    auto retained = store.ReadReadiness(frame.Control, 1500);
    ASSERT_TRUE(retained && retained->OpeningPartyEstimate);
    EXPECT_EQ(retained->OpeningPartyEstimate, report.OpeningPartyEstimate);
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1501));
    frame.PublishedAt = 1002;
    ++frame.Members[2].Actor.AiSpatialEpoch;
    ASSERT_TRUE(store.Publish(frame, 1002));
    EXPECT_FALSE(store.ReadReadiness(frame.Control, 1002));
}

TEST(PveRunControllerTest, UkOpeningEncounterGateUsesOnlyTheExactUntouchedCurrentStageWithoutPromotingContent)
{
    auto frame = ReadyOpeningFrame();
    auto report = OpeningReadiness(frame);
    report.Encounter = SelectPveDungeonEncounterGoal(report.OpeningPackSource->Content, frame.Difficulty);
    ASSERT_EQ(report.Encounter.State, PveObjectiveState::Pending);
    EXPECT_EQ(EvaluatePveUkOpeningEncounterGate(report, frame, 1000), Readiness::Ready);
    EXPECT_EQ(report.State, Readiness::Unknown);
    EXPECT_EQ(FindPveContentProfile(574)->Status, PveContentStatus::Declared);
    frame.Difficulty = report.OpeningPackSource->Difficulty = 1;
    for (auto& member : frame.Members)
        member.Actor.Difficulty = 1;
    EXPECT_EQ(EvaluatePveUkOpeningEncounterGate(report, frame, 1000), Readiness::Ready);
    EXPECT_EQ(EvaluatePveUkOpeningEncounterGate(report, frame, 1501), Readiness::Unknown);
}

TEST(PveRunControllerTest, UkOpeningEncounterGateRejectsMissingForeignStaleOrContradictoryStageFacts)
{
    auto frame = ReadyOpeningFrame();
    auto original = OpeningReadiness(frame);
    original.Encounter = SelectPveDungeonEncounterGoal(original.OpeningPackSource->Content, frame.Difficulty);
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{[](auto& r) { ++r.Control.AuthorityEpoch; },
                                  [](auto& r) { ++r.Publication; },
                                  [](auto& r) { r.SampledAt = 0; },
                                  [](auto& r) { r.OpeningPackSource.reset(); },
                                  [](auto& r) { r.OpeningPackSource->Anchors.front().SampledAt = 499; },
                                  [](auto& r) { ++r.OpeningPackSource->Anchors.front().Source.Spawn; },
                                  [](auto& r) { r.OpeningPackSource->Content.Values.front().reset(); },
                                  [](auto& r) { ++r.Encounter.Goal; },
                                  [](auto& r) { r.Encounter.InProgress = true; }};
    for (auto const& change : changes)
    {
        auto report = original;
        change(report);
        EXPECT_NE(EvaluatePveUkOpeningEncounterGate(report, frame, 1000), Readiness::Ready);
    }
    frame.ProfileVersion = 2;
    EXPECT_EQ(EvaluatePveUkOpeningEncounterGate(original, frame, 1000), Readiness::Unknown);
}

TEST(PveRunControllerTest, UkOpeningEncounterGateDoesNotReuseEntryRulesForEngagedPartialOrProgressedRuns)
{
    auto frame = ReadyOpeningFrame();
    auto original = OpeningReadiness(frame);
    original.Encounter = SelectPveDungeonEncounterGoal(original.OpeningPackSource->Content, frame.Difficulty);
    using Mutation = std::function<void(PveRunMapReadiness&)>;
    std::vector<Mutation> changes{
        [](auto& r) { r.OpeningPackSource->Engaged.push_back(r.OpeningPackSource->Anchors.front().Guid); },
        [](auto& r) { r.OpeningPackSource->Anchors.front().Targetable = false; },
        [](auto& r) { r.OpeningPackSource->Anchors.front().Alive = false; }};
    for (auto const& change : changes)
    {
        auto report = original;
        change(report);
        report.OpeningPack = SelectPveOpeningPackGoal(*report.OpeningPackSource, 1000);
        EXPECT_NE(EvaluatePveUkOpeningEncounterGate(report, frame, 1000), Readiness::Ready);
    }
    for (std::size_t index = 0; index < original.OpeningPackSource->Content.Values.size(); ++index)
    {
        auto report = original;
        report.OpeningPackSource->Content.Values[index] = 1;
        report.OpeningPack = SelectPveOpeningPackGoal(*report.OpeningPackSource, 1000);
        report.Encounter = SelectPveDungeonEncounterGoal(report.OpeningPackSource->Content, frame.Difficulty);
        EXPECT_NE(EvaluatePveUkOpeningEncounterGate(report, frame, 1000), Readiness::Ready);
    }
}

namespace
{
PveRaidTransit TransitFixture(std::uint8_t mode)
{
    PveRaidTransit transit;
    transit.Owner = {42, Testing::Id(1), Testing::Id(2), 1, 1};
    transit.Group = 555;
    transit.Portal.Trigger = 77;
    transit.Portal.Map = 571;
    transit.Portal.Destination = 631;
    transit.Portal.Difficulty = mode;
    transit.Deadline = 180000;
    for (unsigned index = 0; index < (mode % 2 ? 25u : 10u); ++index)
        transit.Order.push_back(index + 1);
    return transit;
}

PveNativeBindingSnapshot RaidTransitBaseline(PveRaidTransit const& transit)
{
    PveNativeBindingSnapshot baseline;
    baseline.Map = transit.Portal.Destination;
    baseline.Leader = transit.Order.front();
    baseline.RequestedDifficulty = transit.Portal.Difficulty;
    baseline.BindDifficulty = baseline.RequestedDifficulty % 2;
    for (auto guid : transit.Order)
        baseline.Members.push_back({guid, 1});
    return baseline;
}
}  // namespace

TEST(PveRunControllerTest, RaidEntryConsumesEachLeaderFirstIntentOnceAndConfirmsOneInstance)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        auto transit = TransitFixture(mode);
        auto baseline = RaidTransitBaseline(transit);
        auto current = baseline;
        for (auto& member : current.Members)
        {
            ASSERT_TRUE(transit.Accepts(baseline, current));
            EXPECT_EQ(transit.Next(), member.Guid);
            EXPECT_FALSE(transit.Consume(1000));
            ASSERT_TRUE(transit.Arm(Testing::Id(static_cast<std::uint8_t>(member.Guid)), 1000));
            EXPECT_FALSE(transit.Acknowledge(90));
            ASSERT_TRUE(transit.Consume(1001));
            EXPECT_FALSE(transit.Consume(1002));
            current.DestinationInstance = member.Instance = 90;
            member.ResetAt = 99999;
            EXPECT_TRUE(transit.Accepts(baseline, current));
            if (transit.Confirmed)
                EXPECT_FALSE(transit.Acknowledge(91));
            ASSERT_TRUE(transit.Acknowledge(90));
            EXPECT_FALSE(transit.Acknowledge(90));
        }
        EXPECT_TRUE(transit.Accepts(baseline, current));
        EXPECT_FALSE(transit.Next());
        EXPECT_FALSE(transit.Arm(Testing::Id(99), 2000));
    }
}

TEST(PveRunControllerTest, RaidEntryRefusesUnexpectedOrMissingSavesAndChangedIdentity)
{
    auto transit = TransitFixture(3);
    auto baseline = RaidTransitBaseline(transit);
    auto current = baseline;
    current.Members[0].Instance = current.DestinationInstance = 90;
    current.Members[0].ResetAt = 99999;
    EXPECT_FALSE(transit.Accepts(baseline, current));
    ASSERT_TRUE(transit.Arm(Testing::Id(20), 1000));
    ASSERT_TRUE(transit.Consume(1001));
    ASSERT_TRUE(transit.Accepts(baseline, current));
    current.Members[1].Instance = 90;
    current.Members[1].ResetAt = 99999;
    EXPECT_FALSE(transit.Accepts(baseline, current));
    current.Members[1] = baseline.Members[1];
    ++current.Members.back().SessionEpoch;
    EXPECT_FALSE(transit.Accepts(baseline, current));
    current.Members.back() = baseline.Members.back();
    current.Members[0].Permanent = true;
    EXPECT_FALSE(transit.Accepts(baseline, current));
    current.Members[0].Permanent = false;
    ASSERT_TRUE(transit.Acknowledge(90));
    EXPECT_FALSE(transit.Accepts(baseline, baseline));
    EXPECT_TRUE(transit.Accepts(baseline, current));
}

TEST(PveRunControllerTest, RaidEntryRetainsOriginalPermanentSaveAndSharedDifficulty)
{
    auto transit = TransitFixture(2);
    auto baseline = RaidTransitBaseline(transit);
    baseline.Members[0] = {1, 1, 90, 99999, true, true};
    baseline.DestinationInstance = 90;
    ASSERT_TRUE(transit.Accepts(baseline, baseline));
    auto changed = baseline;
    changed.Members[0].Extended = false;
    EXPECT_FALSE(transit.Accepts(baseline, changed));
    changed = baseline;
    changed.BindDifficulty = 2;
    EXPECT_FALSE(transit.Accepts(baseline, changed));
    changed = baseline;
    changed.Members[0].Instance = changed.DestinationInstance = 91;
    EXPECT_FALSE(transit.Accepts(baseline, changed));
}

TEST(PveRunControllerTest, RaidEntryNeverRetriesAmbiguousDispatchAfterDeadline)
{
    auto transit = TransitFixture(0);
    ASSERT_TRUE(transit.Arm(Testing::Id(1), 1000));
    EXPECT_TRUE(transit.InTime(15999));
    EXPECT_FALSE(transit.Consume(16000));
    EXPECT_FALSE(transit.Arm(Testing::Id(2), 16001));
    transit = TransitFixture(0);
    ASSERT_TRUE(transit.Arm(Testing::Id(1), 179000));
    ASSERT_TRUE(transit.Consume(179001));
    EXPECT_FALSE(transit.InTime(180000));
    EXPECT_FALSE(transit.Consume(180001));
    EXPECT_FALSE(transit.Arm(Testing::Id(2), 180001));
}

TEST(PveRunControllerTest, CommittedRaidStageConsumesTransitOnceAndKeepsOwnershipAfterPortalDeadline)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        std::optional<PveRaidTransit> transit = TransitFixture(mode);
        transit->Confirmed = transit->Order.size();
        transit->Instance = 67;
        auto arrival = RaidTransitBaseline(*transit);
        arrival.DestinationInstance = 67;
        for (auto& member : arrival.Members)
        {
            member.Instance = 67;
            member.ResetAt = 99999;
        }
        PveAuthoritySource roster;
        PveRaidStage stage{transit->Owner, transit->Group, 1, roster.Capture(), arrival};
        PveRunRecord run;
        run.Control = transit->Owner;
        run.GroupGuid = transit->Group;
        run.Map = 631;
        run.ProfileVersion = 1;
        run.Instance = 67;
        run.LeaseCount = static_cast<std::uint8_t>(transit->Confirmed);
        run.Revision = 42;
        run.Difficulty = mode;
        run.State = PveRunState::Entering;
        EXPECT_FALSE(stage.Enter(transit, run));
        ASSERT_TRUE(transit);
        run.State = PveRunState::Staging;
        auto incomplete = transit;
        --incomplete->Confirmed;
        EXPECT_FALSE(stage.Enter(incomplete, run));
        ASSERT_TRUE(stage.Enter(transit, run));
        EXPECT_FALSE(transit);
        run.State = PveRunState::Running;
        for (unsigned tick = 0; tick < 100; ++tick)
        {
            EXPECT_TRUE(stage.Matches(run));
            EXPECT_FALSE(stage.Enter(transit, run));
        }
        roster.Revoke();
        EXPECT_FALSE(stage.Matches(run));
    }
}

TEST(PveRunControllerTest, RaidStageAllowsSameInstancePermanentProgressOnly)
{
    auto transit = TransitFixture(3);
    auto arrival = RaidTransitBaseline(transit);
    arrival.DestinationInstance = 77;
    for (auto& member : arrival.Members)
    {
        member.Instance = 77;
        member.ResetAt = 99999;
    }
    PveAuthoritySource roster;
    PveRaidStage stage{transit.Owner, transit.Group, 1, roster.Capture(), arrival};
    auto progress = arrival;
    progress.Members.back().Permanent = true;
    EXPECT_TRUE(stage.Accepts(progress));
    ASSERT_TRUE(stage.ObserveProgress(progress));
    EXPECT_FALSE(stage.Accepts(arrival));
    ++progress.Members.front().SessionEpoch;
    EXPECT_FALSE(stage.Accepts(progress));
    progress = stage.Arrival;
    ++progress.Members.front().ResetAt;
    EXPECT_FALSE(stage.Accepts(progress));
    progress = stage.Arrival;
    ++progress.DestinationInstance;
    EXPECT_FALSE(stage.Accepts(progress));
}

namespace
{
struct RaidCompletionFixture
{
    explicit RaidCompletionFixture(std::uint8_t mode) : Frame(RaidMapFrame(mode % 2 ? 25 : 10, mode))
    {
        Run.Control = Frame.Control;
        Run.Profile = "ICC";
        Run.Map = Frame.ProfileId;
        Run.ProfileVersion = Frame.ProfileVersion;
        Run.State = PveRunState::Staging;
        Run.Revision = Frame.DatabaseRevision;
        Run.GroupGuid = Frame.Group;
        Run.Instance = Frame.Instance;
        Run.Difficulty = mode;
        Run.LeaseCount = static_cast<std::uint8_t>(Frame.Members.size());
        Stage.Owner = Frame.Control;
        Stage.Group = Frame.Group;
        Stage.GroupAuthority = Frame.GroupAuthority;
        Stage.ProfileVersion = Frame.ProfileVersion;
        Stage.Arrival = {Frame.ProfileId, mode, mode, Frame.Members.front().Actor.Ticket.Actor.Guid,
                         Frame.Instance,  {}};
        for (auto& member : Frame.Members)
        {
            member.Actor.CandidateRole = member.Role;
            auto const& actor = member.Actor.Ticket.Actor;
            Stage.Arrival.Members.push_back({actor.Guid, actor.SessionEpoch, Frame.Instance, 99999, false, false});
        }
        Owner = OwnerForMapFrame(Frame);
        Owner.RunAuthority = Frame.RunAuthority;
        Owner.GroupAuthority = Frame.GroupAuthority;
        Owner.Policy = Frame.Policy;
        Sample(1000, NOT_STARTED);
    }

    void Sample(PlayerbotPve::Milliseconds now, std::uint32_t status)
    {
        ++Frame.Publication;
        Frame.PublishedAt = Owner.PublishedAt = now;
        for (auto& member : Frame.Members)
        {
            member.Actor.Ticket.SampledAt = now;
            ++member.Actor.Ticket.Sequence;
            member.Actor.Content =
                PveContentObservation{Frame.ProfileId, Frame.ProfileVersion,
                                      std::vector<std::optional<std::uint32_t>>(
                                          FindPveContentProfile(Frame.ProfileId)->Selectors.size(), status)};
        }
    }

    auto Observe() { return Tracker.Observe(Stage, Run, Owner, Frame, Frame.PublishedAt); }

    PveStagedRunFrame Frame;
    PveOwnedRunFrame Owner;
    PveRaidStage Stage;
    PveRunRecord Run;
    PveRaidCompletionTracker Tracker;
};
}  // namespace

TEST(PveRunControllerTest, EveryMandatoryRaidObjectiveCanBeSelectedInEverySupportedMode)
{
    unsigned modes = 0;
    for (auto const& profile : PveContentProfiles)
    {
        if (!profile.Raid)
            continue;
        for (std::uint8_t mode = 0; mode < 4; ++mode)
        {
            if (!(profile.DifficultyMask & (1u << mode)))
                continue;
            ++modes;
            auto observation = ObjectiveObservation(profile.Id);
            for (auto const& rule : FindPveObjectiveSet(profile.Id)->Rules)
            {
                if (rule.Optional || !(rule.DifficultyMask & (1u << mode)))
                    continue;
                auto& slot = observation.Values[rule.Selector];
                slot = FAIL;
                auto goal = SelectPveRaidGoal(observation, mode);
                EXPECT_EQ(goal.State, PveObjectiveState::Pending);
                EXPECT_EQ(goal.Symbol, profile.Selectors[rule.Selector].Symbol);
                EXPECT_EQ(goal.Kind, rule.Kind);
                EXPECT_FALSE(goal.InProgress);
                slot.reset();
                EXPECT_EQ(SelectPveRaidGoal(observation, mode).State, PveObjectiveState::Unknown);
                slot = DONE;
            }
            EXPECT_EQ(SelectPveRaidGoal(observation, mode).State, PveObjectiveState::Satisfied);
        }
    }
    EXPECT_EQ(modes, 24u);
    EXPECT_EQ(SelectPveRaidGoal(ObjectiveObservation(574), 0).State, PveObjectiveState::Unknown);
    EXPECT_EQ(SelectPveRaidGoal(ObjectiveObservation(249), 2).State, PveObjectiveState::Unknown);
}

TEST(PveRunControllerTest, RaidWingPreferenceYieldsToActiveFightAndRejectsConflictingSignals)
{
    auto obs = ObjectiveObservation(631);
    SetObjective(obs, "DATA_BLOOD_PRINCE_TRASH", NOT_STARTED);
    SetObjective(obs, "DATA_BLOOD_PRINCE_COUNCIL", NOT_STARTED);
    SetObjective(obs, "DATA_FESTERGUT", FAIL);
    EXPECT_EQ(SelectPveRaidGoal(obs, 3).Symbol, "DATA_FESTERGUT");
    SetObjective(obs, "DATA_FESTERGUT", DONE);
    EXPECT_EQ(SelectPveRaidGoal(obs, 3).Symbol, "DATA_BLOOD_PRINCE_TRASH");
    SetObjective(obs, "DATA_ROTFACE", IN_PROGRESS);
    EXPECT_EQ(SelectPveRaidGoal(obs, 3).Symbol, "DATA_ROTFACE");
    EXPECT_TRUE(SelectPveRaidGoal(obs, 3).InProgress);
    SetObjective(obs, "DATA_FESTERGUT", IN_PROGRESS);
    EXPECT_EQ(SelectPveRaidGoal(obs, 3).State, PveObjectiveState::Unknown);
}

TEST(PveRunControllerTest, UntouchedRaidSlotsArePendingWithoutProvingANewKill)
{
    RaidCompletionFixture fixture(0);
    fixture.Sample(1000, TO_BE_DECIDED);
    auto& first = *fixture.Frame.Members.front().Actor.Content;
    auto goal = SelectPveRaidGoal(first, 0);
    EXPECT_EQ(goal.State, PveObjectiveState::Pending);
    EXPECT_EQ(goal.Symbol, "DATA_LORD_MARROWGAR");
    EXPECT_FALSE(fixture.Observe());
    EXPECT_EQ(fixture.Tracker.PendingAt(), 0u);
    SetObjective(first, "DATA_THE_LICH_KING", TO_BE_DECIDED + 1);
    EXPECT_EQ(SelectPveRaidGoal(first, 0).State, PveObjectiveState::Unknown);
    auto vault = ObjectiveObservation(624);
    SetObjective(vault, "EVENT_TORAVON", TO_BE_DECIDED);
    EXPECT_EQ(SelectPveRaidGoal(vault, 0).State, PveObjectiveState::Unknown);
}

TEST(PveRunControllerTest, RaidBaselineRequiresAgreementBeyondFirstPendingBoss)
{
    RaidCompletionFixture fixture(1);
    auto& last = *fixture.Frame.Members.back().Actor.Content;
    for (auto value : {DONE, IN_PROGRESS, FAIL})
    {
        SetObjective(last, "DATA_THE_LICH_KING", value);
        EXPECT_FALSE(fixture.Observe());
        EXPECT_EQ(fixture.Tracker.PendingAt(), 0u);
    }
    fixture.Sample(1100, NOT_STARTED);
    for (auto& member : fixture.Frame.Members)
        SetObjective(*member.Actor.Content, "DATA_ROTFACE", IN_PROGRESS);
    EXPECT_FALSE(fixture.Observe());
    EXPECT_EQ(fixture.Tracker.PendingAt(), 0u);
    fixture.Sample(1200, FAIL);
    EXPECT_FALSE(fixture.Observe());
    EXPECT_EQ(fixture.Tracker.PendingAt(), 1200u);
}

TEST(PveRunControllerTest, RaidClearNeedsNewKillAndPermanentBindsOnEveryDifficulty)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        RaidCompletionFixture fixture(mode);
        fixture.Sample(1000, DONE);
        EXPECT_FALSE(fixture.Observe());
        EXPECT_EQ(fixture.Tracker.PendingAt(), 0u);
        fixture.Sample(1100, NOT_STARTED);
        EXPECT_FALSE(fixture.Observe());
        ASSERT_EQ(fixture.Tracker.PendingAt(), 1100u);
        fixture.Sample(1200, DONE);
        EXPECT_FALSE(fixture.Observe());
        for (auto& bind : fixture.Stage.Arrival.Members)
            bind.Permanent = true;
        PveAuthoritySource spatial;
        fixture.Frame.Members.back().Actor.Authority = spatial.Capture();
        auto proof = fixture.Observe();
        ASSERT_TRUE(proof);
        EXPECT_TRUE(proof->IsValid());
        fixture.Run.State = PveRunState::Completed;
        EXPECT_TRUE(fixture.Stage.Matches(fixture.Run));
        EXPECT_FALSE(fixture.Observe());
        spatial.Revoke();
        EXPECT_FALSE(proof->IsValid());
    }
}

TEST(PveRunControllerTest, RaidClearRejectsAnyMissingGateWrongProfileOrStaleCohortMember)
{
    RaidCompletionFixture fixture(3);
    EXPECT_FALSE(fixture.Observe());
    fixture.Sample(1200, DONE);
    for (auto& bind : fixture.Stage.Arrival.Members)
        bind.Permanent = true;
    ASSERT_TRUE(fixture.Observe());
    auto& last = fixture.Frame.Members.back().Actor;
    for (auto const& rule : FindPveObjectiveSet(631)->Rules)
    {
        if (rule.Optional || !(rule.DifficultyMask & 8))
            continue;
        auto& value = last.Content->Values[rule.Selector];
        value.reset();
        EXPECT_FALSE(fixture.Observe());
        value = NOT_STARTED;
        EXPECT_FALSE(fixture.Observe());
        value = DONE;
    }
    last.Ticket.SampledAt = 1000;
    EXPECT_FALSE(fixture.Observe());
    last.Ticket.SampledAt = 1200;
    last.InCombat = true;
    EXPECT_FALSE(fixture.Observe());
    last.InCombat = false;
    ++last.Content->ProfileVersion;
    EXPECT_FALSE(fixture.Observe());
    --last.Content->ProfileVersion;
    ++fixture.Stage.Arrival.Members.back().SessionEpoch;
    EXPECT_FALSE(fixture.Observe());
    --fixture.Stage.Arrival.Members.back().SessionEpoch;
    ++fixture.Stage.Arrival.Members.back().Instance;
    EXPECT_FALSE(fixture.Observe());
    --fixture.Stage.Arrival.Members.back().Instance;
    ASSERT_TRUE(fixture.Observe());
    fixture.Run.Profile = "NAXX";
    EXPECT_FALSE(fixture.Observe());
}

TEST(PveRunControllerTest, RaidReturnPinsLeaderLastPermanentCohortAndConsumesEachIntentOnce)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        RaidCompletionFixture fixture(mode);
        fixture.Run.State = PveRunState::Returning;
        ASSERT_TRUE(fixture.Stage.Matches(fixture.Run));
        PveRaidReturn plan;
        plan.Deadline = 100000;
        for (auto const& member : fixture.Frame.Members)
        {
            auto actor = member.Actor.Ticket.Actor;
            plan.Order.push_back({actor, actor.Guid + 100, 0, {1, 2, 3}});
        }
        for (auto& saved : fixture.Stage.Arrival.Members)
            saved.Permanent = true;
        EXPECT_FALSE(plan.Matches(fixture.Stage, 1000));
        std::reverse(plan.Order.begin(), plan.Order.end());
        ASSERT_TRUE(plan.Matches(fixture.Stage, 1000));
        EXPECT_FALSE(plan.Matches(fixture.Stage, plan.Deadline));
        fixture.Stage.Arrival.Members.back().Permanent = false;
        EXPECT_FALSE(plan.Matches(fixture.Stage, 1000));
        fixture.Stage.Arrival.Members.back().Permanent = true;
        auto stale = plan;
        ++stale.Order.front().Actor.SessionEpoch;
        EXPECT_FALSE(stale.Matches(fixture.Stage, 1000));
        stale = plan;
        stale.Order.front().Item = stale.Order.back().Item;
        EXPECT_FALSE(stale.Matches(fixture.Stage, 1000));
        stale = plan;
        stale.Order.front().Map = fixture.Run.Map;
        EXPECT_FALSE(stale.Matches(fixture.Stage, 1000));
        for (std::size_t i = 0; i < plan.Order.size(); ++i)
        {
            EXPECT_FALSE(plan.Consume(1000));
            PveId id;
            id.Bytes[0] = static_cast<std::uint8_t>(i + 1);
            plan.Operation = id;
            plan.ActorDeadline = 2000;
            EXPECT_FALSE(plan.Consume(2000));
            EXPECT_FALSE(plan.Acknowledge(id));
            ASSERT_TRUE(plan.Consume(1000));
            EXPECT_FALSE(plan.Consume(1001));
            EXPECT_FALSE(plan.Acknowledge({}));
            ASSERT_TRUE(plan.Acknowledge(id));
            EXPECT_FALSE(plan.Acknowledge(id));
            ASSERT_TRUE(plan.Matches(fixture.Stage, 1002));
            EXPECT_EQ(plan.Confirmed, i + 1);
        }
        EXPECT_FALSE(plan.Consume(1003));
    }
}

TEST(PveRunControllerTest, RaidReturnCleanupRequiresNonLfgGroupAndFullPersistenceProof)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        RaidCompletionFixture fixture(mode);
        PveRunCleanupContext context;
        context.Control = fixture.Run.Control;
        context.Native = PveCleanupNativeDisposition::KnownGroup;
        context.NativeGroup = fixture.Run.GroupGuid;
        context.ReservationAcknowledged = true;
        context.ReservationStep = "group-created";
        context.ReservationOperation.Bytes[0] = 1;
        context.Authority = fixture.Frame.RunAuthority;
        context.CompletedRaidReturn = true;
        context.ExpectedRevision = 42;
        context.NativeCleanupOperation.Bytes[0] = 2;
        auto& snapshot = context.NativeCleanupBefore.emplace();
        snapshot.Group = static_cast<std::uint32_t>(context.NativeGroup);
        snapshot.GroupPresent = true;
        snapshot.Leader = fixture.Stage.Arrival.Leader;
        snapshot.RequestedAt = snapshot.ReceivedAt = 1000;
        for (auto const& saved : fixture.Stage.Arrival.Members)
        {
            context.Participants.emplace_back().Guid = saved.Guid;
            snapshot.Members.push_back(saved.Guid);
        }
        ASSERT_TRUE(context.IsCurrent());
        context.CompletedRdfReturn = true;
        EXPECT_FALSE(context.IsCurrent());
        context.CompletedRdfReturn = false;
        snapshot.LfgPresent = true;
        EXPECT_FALSE(context.IsCurrent());
        snapshot.LfgPresent = false;
        context.ExpectedRevision = 0;
        EXPECT_FALSE(context.IsCurrent());
        context.ExpectedRevision = 42;
        context.NativeCleanupOperation = {};
        EXPECT_FALSE(context.IsCurrent());
        context.NativeCleanupOperation.Bytes[0] = 2;
        snapshot.Members.pop_back();
        EXPECT_FALSE(context.IsCurrent());
    }
}

namespace
{
PveRunMapReadiness OnyxiaTargetFixture(PveStagedRunFrame& frame)
{
    frame.Publication = 1;
    frame.ProfileId = 249;
    for (auto& member : frame.Members)
    {
        auto& actor = member.Actor;
        actor.Ticket.Query.ProfileId = actor.MapId = 249;
        actor.Ticket.Query.Spells = {116, 2060};
        actor.CandidateRole = member.Role;
        actor.Class = member.Role == Role::Damage ? 8 : member.Role == Role::Healer ? 5 : 1;
        actor.Spells.clear();
        auto& spell = actor.Spells.emplace_back();
        spell.Knowledge = Readiness::Ready;
        spell.RequestedSpell = member.Role == Role::Damage ? 116 : 2060;
        spell.LearnedSpell = member.Role == Role::Damage ? 42842 : 48063;
    }
    PveRunMapReadiness report;
    report.Control = frame.Control;
    report.Publication = frame.Publication;
    report.SampledAt = 1000;
    auto& sample = report.OnyxiaTargets.emplace();
    sample.Owner = OwnerForMapFrame(frame);
    sample.Owner.RunAuthority = frame.RunAuthority;
    sample.Owner.Policy = frame.Policy;
    sample.Owner.GroupAuthority = frame.GroupAuthority;
    sample.Boss = 123456;
    sample.Spawn = 47572;
    sample.Template = frame.Difficulty ? 36538 : 10184;
    sample.Health = sample.MaximumHealth = 1000000;
    sample.Phase = 1;
    sample.SampledAt = 1000;
    auto const& mage = frame.Members.back().Actor;
    PveCastWorkInput input{mage.Ticket.Generation, 1000, 5000, 10000, Readiness::Ready, 500, 2500, 1500, 0, 500};
    sample.Bolts.push_back({mage.Ticket.Actor, 42842, sample.Boss, input,
                            *PreviewSupportMageDamageTakenStage({1000, 1200}, 0, 1.0f), 1000});
    auto const& healer = frame.Members[2].Actor;
    input.Generation = healer.Ticket.Generation;
    report.HealingTargets.emplace();
    for (auto index : {0, 1})
    {
        PveHealingTargetFact heal;
        heal.Source = {healer.Ticket.Actor, frame.Members[index].Actor.Ticket.Actor, 2060, 48063, 0};
        heal.CanonicalRoot = 2060;
        heal.Group = frame.Group;
        heal.MapId = 249;
        heal.InstanceId = frame.Instance;
        heal.Difficulty = frame.Difficulty;
        heal.CasterPhaseMask = heal.RecipientPhaseMask = 1;
        heal.CasterHealth = heal.CasterMaximumHealth = 1000;
        heal.RecipientMaximumHealth = 40000;
        heal.RecipientHealth = index ? 40000 : 39500;
        heal.SampledAt = 1000;
        heal.Done = heal.Taken = {2000, 3000};
        heal.IfTakenUnchanged = PreviewSupportHealHealthStage(heal.Taken, 200, heal.RecipientHealth, 40000);
        heal.CastInput = input;
        report.HealingTargets->push_back(heal);
    }
    return report;
}
}  // namespace

TEST(PveRunControllerTest, OnyxiaTargetWindowsRespectManaAbsorbOverhealAndSeparateRecipients)
{
    for (std::uint8_t mode = 0; mode < 2; ++mode)
    {
        auto frame = RaidMapFrame(mode ? 25 : 10, mode);
        auto report = OnyxiaTargetFixture(frame);
        auto result = MeasurePveOnyxiaTargets(report, frame, 1000);
        ASSERT_TRUE(result);
        ASSERT_EQ(result->Frostbolts.size(), 1u);
        EXPECT_EQ(result->Frostbolts.front().Casts, 9u);
        EXPECT_EQ(result->ConditionalFrostboltMinimum, 9000u);
        EXPECT_EQ(result->Frostbolts.front().ManaSpent, 4500u);
        ASSERT_EQ(result->Healing.size(), 2u);
        EXPECT_EQ(result->Healing.front().Caster, result->Healing.back().Caster);
        EXPECT_NE(result->Healing.front().Recipient, result->Healing.back().Recipient);
        EXPECT_EQ(result->Healing.front().PotentialMinimum, 7200u);
        EXPECT_EQ(result->Healing.front().FirstHealthGainIfUnchanged, 500u);
        EXPECT_EQ(result->Healing.back().FirstHealthGainIfUnchanged, 0u);
        report.OnyxiaTargets->Bolts.front().Input.PendingMana.reset();
        report.HealingTargets->front().CastInput->StartDelayMs.reset();
        result = MeasurePveOnyxiaTargets(report, frame, 1000);
        ASSERT_TRUE(result);
        EXPECT_TRUE(result->Frostbolts.empty());
        EXPECT_EQ(result->Healing.size(), 1u);
    }
}

TEST(PveRunControllerTest, OnyxiaTargetMetricsRejectWrongSpawnCasterSaveAuthorityAndStaleCasts)
{
    auto frame = RaidMapFrame(10, 0);
    auto report = OnyxiaTargetFixture(frame);
    ASSERT_TRUE(MeasurePveOnyxiaTargets(report, frame, 1000));
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1501));
    auto& sample = *report.OnyxiaTargets;
    ++sample.Spawn;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    --sample.Spawn;
    sample.Template = 36538;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    sample.Template = 10184;
    ++sample.Owner.Instance;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    --sample.Owner.Instance;
    sample.Bolts.push_back(sample.Bolts.front());
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    sample.Bolts.pop_back();
    ++sample.Bolts.front().Target;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    --sample.Bolts.front().Target;
    ++sample.Bolts.front().Input.Generation;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    --sample.Bolts.front().Input.Generation;
    ++report.HealingTargets->back().Source.Recipient.SessionEpoch;
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
    --report.HealingTargets->back().Source.Recipient.SessionEpoch;
    ASSERT_TRUE(MeasurePveOnyxiaTargets(report, frame, 1000));
    sample.Owner.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
    EXPECT_FALSE(MeasurePveOnyxiaTargets(report, frame, 1000));
}

TEST(PveRunControllerTest, ExactRaidMapOwnerRequiresSameAuthorityRolesSubgroupsAndPhase)
{
    for (std::uint8_t mode = 0; mode < 4; ++mode)
    {
        auto frame = RaidMapFrame(mode % 2 ? 25 : 10, mode);
        for (auto& member : frame.Members)
            member.Actor.CandidateRole = member.Role;
        auto owner = OwnerForMapFrame(frame);
        owner.RunAuthority = frame.RunAuthority;
        owner.GroupAuthority = frame.GroupAuthority;
        owner.Policy = frame.Policy;
        EXPECT_TRUE(MatchesPveRaidMapOwner(owner, frame, 1000));
        auto other = frame;
        std::reverse(other.Members.begin(), other.Members.end());
        EXPECT_TRUE(MatchesPveRaidMapOwner(owner, other, 1000));
        other = frame;
        std::swap(other.Members.front().Actor.Subgroup, other.Members.back().Actor.Subgroup);
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, other, 1000));
        other = frame;
        other.Members[1].Actor.PhaseMask = 2;
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, other, 1000));
        other = frame;
        other.Members.front().Actor.Alive = false;
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, other, 1000));
        other = frame;
        other.Members.front().Actor.CandidateRole = Role::Damage;
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, other, 1000));
        other = frame;
        other.GroupAuthority = std::make_shared<std::atomic<bool>>(true);
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, other, 1000));
        ++owner.DatabaseRevision;
        EXPECT_FALSE(MatchesPveRaidMapOwner(owner, frame, 1000));
    }
}

TEST(PveRunControllerTest, ForgeHealersUseTheirOwnObservedDirectHealAndRespectPendingMana)
{
    for (auto [cls, root] : std::array<std::pair<std::uint8_t, std::uint32_t>, 4>{
             {{CLASS_PRIEST, 2061}, {CLASS_PALADIN, 19750}, {CLASS_SHAMAN, 8004}, {CLASS_DRUID, 5185}}})
    {
        auto frame = InitialFrostPartyFrame();
        frame.Publication = 1;
        frame.Members[1].Actor.Class = cls;
        auto report = InitialFrostPartyReadiness(frame);
        auto& heal = report.HealingTargets->front();
        ASSERT_FALSE(ForecastPveUkForgeHealing(report, frame, 1000, 12000));
        heal.Source.RequestedSpell = heal.Source.LearnedSpell = heal.CanonicalRoot = root;
        auto forecast = ForecastPveUkForgeHealing(report, frame, 1000, 12000);
        ASSERT_TRUE(forecast) << int(cls);
        EXPECT_EQ(forecast->Spell, root);
        EXPECT_GT(forecast->Casts, 0u);
        EXPECT_EQ(forecast->Recipient, frame.Members[0].Actor.Ticket.Actor);
        heal.CastInput->PendingMana = heal.CastInput->Mana;
        auto spent = ForecastPveUkForgeHealing(report, frame, 1000, 12000);
        ASSERT_TRUE(spent);
        EXPECT_EQ(spent->Casts, 0u);
        EXPECT_EQ(spent->PotentialHealingMinimum, 0u);
    }
}

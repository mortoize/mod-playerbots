/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "AutomaticManaSupport.h"
#include "GameTime.h"
#include "HeroismCoveragePolicy.h"
#include "MovementGenerator.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectBaseRange.h"
#include "SupportSpellModifierEligibility.h"
#include "SupportSpellScalingInput.h"

// The core fixture imports testing::Optional; parse native headers first.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

namespace
{
class PlayerbotSupportCapabilityTest : public PlayerbotOwnedFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();
    }
};

TEST_F(PlayerbotSupportCapabilityTest, NativeHasteAuraLookupHonorsBothRecipientLockoutsAndRemoval)
{
    auto* player = CreateTestPlayer();
    // Supply aura IDs only. Native Unit::HasAura and aura removal are exercised here;
    // the paired AfterHit scripts and their targeting are not simulated as casts.
    struct Scene
    {
        Player* Recipient;
        std::vector<std::uint32_t> Ids;
        ~Scene()
        {
            for (auto id : Ids)
                Recipient->RemoveAurasDueToSpell(id);
            for (auto id : Ids)
                sSpellMgr->SetSpellInfoForTest(id, nullptr);
        }
    } scene{player, {}};
    for (auto id : {2825u, 32182u, 57723u, 57724u})
    {
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(id));
        auto* info = SpellInfoBuilder().WithId(id).WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY).Build();
        info->_spellSpecific = info->LoadSpellSpecific();
        info->_auraState = info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, info);
        scene.Ids.push_back(id);
    }
    for (auto [haste, lockout] : {std::pair{32182u, 57723u}, std::pair{2825u, 57724u}})
    {
        ASSERT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Available);
        ASSERT_TRUE(player->AddAura(haste, player));
        EXPECT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Active);
        ASSERT_TRUE(player->AddAura(lockout, player));
        EXPECT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Active);
        player->RemoveAurasDueToSpell(haste);
        EXPECT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Locked);
        player->RemoveAurasDueToSpell(lockout);
        EXPECT_EQ(ObserveHeroismStatus(*player), HeroismStatus::Available);
    }
}

TEST_F(PlayerbotSupportCapabilityTest, ManaEligibilityRequiresALivingActiveManaRecipientAndTheExactEffect)
{
    auto* player = CreateTestPlayer();
    player->setPowerType(POWER_MANA);
    player->SetMaxPower(POWER_MANA, 100);
    player->SetPower(POWER_MANA, 100);
    auto info = SpellInfoBuilder()
                    .WithId(920041)
                    .WithEffect(0, SPELL_EFFECT_ENERGIZE)
                    .WithEffectMiscValue(0, POWER_MANA)
                    .BuildUnique();
    Spell spell(player, info.get(), TRIGGERED_NONE);
    EXPECT_TRUE(IsManaRecipientEligible(spell, *player, 1));
    EXPECT_EQ(player->GetPower(POWER_MANA), 100u);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 2));
    info->Effects[0].MiscValue = POWER_RAGE;
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    info->Effects[0].MiscValue = POWER_MANA;
    player->setPowerType(POWER_ENERGY);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    player->setPowerType(POWER_MANA);
    player->SetMaxPower(POWER_MANA, 0);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    player->SetMaxPower(POWER_MANA, 100);
    player->Unit::setDeathState(DeathState::JustDied);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
}

TEST_F(PlayerbotSupportCapabilityTest, NativePotionInactivePowerExceptionDoesNotApplyToPercentageEnergize)
{
    auto* player = CreateTestPlayer();
    player->setPowerType(POWER_ENERGY);
    player->SetMaxPower(POWER_MANA, 100);
    auto info = SpellInfoBuilder()
                    .WithId(920042)
                    .WithSpellFamilyName(SPELLFAMILY_POTION)
                    .WithEffect(0, SPELL_EFFECT_ENERGIZE)
                    .WithEffectMiscValue(0, POWER_MANA)
                    .BuildUnique();
    Spell spell(player, info.get(), TRIGGERED_NONE);
    EXPECT_TRUE(IsManaRecipientEligible(spell, *player, 1));
    info->Effects[0].Effect = SPELL_EFFECT_ENERGIZE_PCT;
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    info->AttributesEx7 |= SPELL_ATTR7_ONLY_IN_SPELLBOOK_UNTIL_LEARNED;
    EXPECT_TRUE(IsManaRecipientEligible(spell, *player, 1));
}

TEST_F(PlayerbotSupportCapabilityTest, ManaEligibilityKeepsTheTwoNativeEnergizeImmunityRulesDistinct)
{
    auto* player = CreateTestPlayer();
    player->setPowerType(POWER_MANA);
    player->SetMaxPower(POWER_MANA, 100);
    auto info = SpellInfoBuilder()
                    .WithId(920043)
                    .WithSchoolMask(SPELL_SCHOOL_MASK_ARCANE)
                    .WithEffect(0, SPELL_EFFECT_ENERGIZE)
                    .WithEffectMiscValue(0, POWER_MANA)
                    .BuildUnique();
    Spell spell(player, info.get(), TRIGGERED_NONE);
    player->ApplySpellImmune(920044, IMMUNITY_SCHOOL, SPELL_SCHOOL_MASK_ARCANE, true);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    info->Effects[0].Effect = SPELL_EFFECT_ENERGIZE_PCT;
    EXPECT_TRUE(IsManaRecipientEligible(spell, *player, 1));
    player->AddUnitState(UNIT_STATE_ISOLATED);
    EXPECT_FALSE(IsManaRecipientEligible(spell, *player, 1));
    player->ClearUnitState(UNIT_STATE_ISOLATED);
    player->ApplySpellImmune(920044, IMMUNITY_SCHOOL, SPELL_SCHOOL_MASK_ARCANE, false);
    EXPECT_TRUE(IsManaRecipientEligible(spell, *player, 1));
}

TEST_F(PlayerbotSupportCapabilityTest, AChannelReservesItsHastedLifetimeBeyondTheGlobalCooldown)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 0.8f);
    auto spell = SpellInfoBuilder().WithId(64901).WithAttributesEx(SPELL_ATTR1_IS_CHANNELED).BuildUnique();
    SpellDurationEntry duration{};
    duration.Duration[0] = duration.Duration[2] = 8000;
    spell->DurationEntry = &duration;
    spell->StartRecoveryTime = 1500;
    spell->StartRecoveryCategory = 133;
    spell->AttributesEx5 |= SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC;
    auto budget = ForecastSupportBudget(*player, *spell);
    ASSERT_TRUE(budget);
    EXPECT_EQ(budget->ChannelDuration, 6400u);
    EXPECT_EQ(budget->CastOccupancy, 6400u);
    EXPECT_EQ(player->GetFloatValue(UNIT_MOD_CAST_SPEED), 0.8f);
}

TEST_F(PlayerbotSupportCapabilityTest, AGlobalCooldownCannotBeShortenedBelowItsNativeMinimum)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 0.25f);
    auto spell = SpellInfoBuilder().WithId(900001).WithDmgClass(SPELL_DAMAGE_CLASS_MAGIC).BuildUnique();
    SpellCastTimesEntry casting{};
    casting.CastTime = 2000;
    spell->CastTimeEntry = &casting;
    spell->StartRecoveryTime = 1500;
    spell->StartRecoveryCategory = 133;
    auto budget = ForecastSupportBudget(*player, *spell);
    ASSERT_TRUE(budget);
    EXPECT_EQ(spell->CalcCastTime(player), 500u);
    EXPECT_EQ(budget->CastOccupancy, 500u);
    EXPECT_EQ(budget->GlobalCooldown, 1000u);
}

TEST_F(PlayerbotSupportCapabilityTest, NativeOffGlobalCooldownDefensesCanRemainUsableDuringAChannel)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto spell = SpellInfoBuilder().WithId(900002).BuildUnique();
    auto normal = ForecastSupportBudget(*player, *spell);
    ASSERT_TRUE(normal);
    EXPECT_EQ(normal->CastOccupancy, 1u);
    spell->AttributesEx4 |= SPELL_ATTR4_ALLOW_CAST_WHILE_CASTING;
    auto defense = ForecastSupportBudget(*player, *spell);
    ASSERT_TRUE(defense);
    EXPECT_EQ(defense->CastOccupancy, 0u);
}

TEST_F(PlayerbotSupportCapabilityTest, TotemSlotsComeFromNativeSummonPropertiesAndAreNotDoubleCounted)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto spell = SpellInfoBuilder()
                     .WithId(900003)
                     .WithEffect(0, SPELL_EFFECT_SUMMON)
                     .WithEffect(1, SPELL_EFFECT_SUMMON)
                     .BuildUnique();
    constexpr std::uint32_t propertiesId = 920003;
    ASSERT_FALSE(sSummonPropertiesStore.LookupEntry(propertiesId));
    auto* properties = new SummonPropertiesEntry{};
    properties->Type = SUMMON_TYPE_TOTEM;
    properties->Slot = SUMMON_SLOT_TOTEM_WATER;
    sSummonPropertiesStore.SetEntry(propertiesId, properties);
    spell->Effects[0].MiscValueB = spell->Effects[1].MiscValueB = propertiesId;
    auto budget = ForecastSupportBudget(*player, *spell);
    sSummonPropertiesStore.SetEntry(propertiesId, nullptr);
    ASSERT_TRUE(budget);
    ASSERT_EQ(budget->TotemSlotCount, 1u);
    EXPECT_EQ(budget->TotemSlots[0], static_cast<std::uint32_t>(SUMMON_SLOT_TOTEM_WATER));
}

TEST_F(PlayerbotSupportCapabilityTest, TotemicRecallTouchesEveryNativeTotemSlot)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto spell = SpellInfoBuilder().WithId(36936).WithEffect(0, SPELL_EFFECT_DESTROY_ALL_TOTEMS).BuildUnique();
    auto budget = ForecastSupportBudget(*player, *spell);
    ASSERT_TRUE(budget);
    EXPECT_EQ(budget->TotemSlotCount, 4u);
    EXPECT_EQ(budget->TotemSlots, (std::array<std::uint32_t, 4>{1, 2, 3, 4}));
}

TEST_F(PlayerbotSupportCapabilityTest, UnknownTimingDoesNotTurnIntoFreeCapacity)
{
    auto* player = CreateTestPlayer();
    auto spell = SpellInfoBuilder().WithId(900004).BuildUnique();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, std::numeric_limits<float>::quiet_NaN());
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    SpellDurationEntry duration{};
    duration.Duration[0] = duration.Duration[2] = -1;
    spell->DurationEntry = &duration;
    spell->AttributesEx |= SPELL_ATTR1_IS_CHANNELED;
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
}
TEST_F(PlayerbotSupportCapabilityTest, CooldownObservationTracksNativeResetsWithoutChangingTheHistory)
{
    auto* player = CreateTestPlayer();
    auto spell = SpellInfoBuilder().WithId(900005).BuildUnique();
    auto* history = player->GetSpellHistory();
    history->AddCooldown(spell->Id, 0, std::chrono::milliseconds(30000));
    auto count = history->GetSpellCooldowns().size();
    auto remaining = ObserveSupportCooldown(*player, *spell);
    ASSERT_TRUE(remaining);
    EXPECT_EQ(*remaining, 30000u);
    EXPECT_EQ(history->GetSpellCooldowns().size(), count);
    history->ResetCooldown(spell->Id, false);
    remaining = ObserveSupportCooldown(*player, *spell);
    ASSERT_TRUE(remaining);
    EXPECT_EQ(*remaining, 0u);
}

TEST_F(PlayerbotSupportCapabilityTest, AHeldNativeCooldownIsUnknownRatherThanReady)
{
    auto* player = CreateTestPlayer();
    auto spell = SpellInfoBuilder().WithId(34477).BuildUnique();
    auto const now = GameTime::GetSystemTime();
    player->GetSpellHistory()->AddCooldown(spell->Id, 0, now + std::chrono::seconds(30), 0, now, true);
    EXPECT_FALSE(ObserveSupportCooldown(*player, *spell));
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().begin()->second.OnHold);
}

TEST_F(PlayerbotSupportCapabilityTest, DivineGuardianRequiresTheActiveNativeTalentNotAPassiveSpellbookEntry)
{
    constexpr std::uint32_t sacrifice = 64205;
    constexpr std::uint32_t guardian = 53530;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(sacrifice));
    sSpellMgr->SetSpellInfoForTest(sacrifice, SpellInfoBuilder().WithId(sacrifice).Build());
    auto* player = CreateTestPlayer();
    ASSERT_TRUE(player->addSpell(sacrifice, SPEC_MASK_ALL, true));
    EXPECT_EQ(KnownSupportSpell(*player, AbilityFamily::DivineSacrifice), sacrifice);
    EXPECT_EQ(KnownSupportSpell(*player, AbilityFamily::DivineGuardian), 0u);
    auto& talents = const_cast<PlayerTalentMap&>(player->GetTalentMap());
    ASSERT_FALSE(talents.count(guardian));
    auto* talent = new PlayerTalent{PLAYERSPELL_NEW, player->GetActiveSpecMask(), 0, false};
    talents[guardian] = talent;
    EXPECT_FALSE(player->HasSpell(guardian));
    EXPECT_EQ(KnownSupportSpell(*player, AbilityFamily::DivineGuardian), sacrifice);
    talent->specMask = static_cast<std::uint8_t>(2 >> player->GetActiveSpec());
    EXPECT_EQ(KnownSupportSpell(*player, AbilityFamily::DivineGuardian), 0u);
    talent->specMask = player->GetActiveSpecMask();
    talent->State = PLAYERSPELL_REMOVED;
    EXPECT_EQ(KnownSupportSpell(*player, AbilityFamily::DivineGuardian), 0u);
    talents.erase(guardian);
    delete talent;
    sSpellMgr->SetSpellInfoForTest(sacrifice, nullptr);
}

TEST_F(PlayerbotSupportCapabilityTest, TimingRejectsFiniteHasteProductsBeyondItsNativeObservationWindow)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, std::numeric_limits<float>::max());
    auto spell = SpellInfoBuilder().WithId(900430).WithDmgClass(SPELL_DAMAGE_CLASS_MAGIC).BuildUnique();
    SpellCastTimesEntry casting{};
    casting.CastTime = 2000;
    spell->CastTimeEntry = &casting;
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
    EXPECT_FALSE(PreviewSupportCastTime(*player, *spell));
    casting.CastTime = 0;
    SpellDurationEntry duration{};
    duration.Duration[0] = duration.Duration[2] = 8000;
    spell->DurationEntry = &duration;
    spell->AttributesEx |= SPELL_ATTR1_IS_CHANNELED;
    spell->AttributesEx5 |= SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC;
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
}

TEST_F(PlayerbotSupportCapabilityTest, TimingRejectsNativeUnsignedGcdAndRangedCastOverflowInsteadOfReportingZero)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto spell = SpellInfoBuilder().WithId(900431).BuildUnique();
    spell->StartRecoveryTime = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
    spell->StartRecoveryTime = 1500;
    SpellCastTimesEntry casting{};
    casting.CastTime = std::numeric_limits<std::int32_t>::max();
    spell->CastTimeEntry = &casting;
    spell->Attributes |= SPELL_ATTR0_USES_RANGED_SLOT;
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
    EXPECT_FALSE(PreviewSupportCastTime(*player, *spell));
}

TEST_F(PlayerbotSupportCapabilityTest, TimingDoesNotWrapAnUnaffordableFlatModifierIntoAnInstantCast)
{
    auto* player = CreateTestPlayer();
    player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    auto spell =
        SpellInfoBuilder().WithId(900432).WithSpellFamilyName(SPELLFAMILY_MAGE).WithSpellFamilyFlags(1).BuildUnique();
    SpellCastTimesEntry casting{};
    casting.CastTime = 2000;
    spell->CastTimeEntry = &casting;
    constexpr std::uint32_t modifierSpell = 900433;
    ASSERT_FALSE(sSpellMgr->GetSpellInfo(modifierSpell));
    sSpellMgr->SetSpellInfoForTest(
        modifierSpell, SpellInfoBuilder().WithId(modifierSpell).WithSpellFamilyName(SPELLFAMILY_MAGE).Build());
    struct ReleaseSpell
    {
        ~ReleaseSpell() { sSpellMgr->SetSpellInfoForTest(modifierSpell, nullptr); }
    } source;
    auto modifier = std::make_unique<SpellModifier>();
    modifier->op = SPELLMOD_CASTING_TIME;
    modifier->type = SPELLMOD_FLAT;
    modifier->value = std::numeric_limits<std::int32_t>::max();
    modifier->mask = flag96(1, 0, 0);
    modifier->spellId = modifierSpell;
    auto* native = modifier.get();
    player->AddSpellMod(modifier.release(), true);
    struct ReleaseModifier
    {
        Player& Owner;
        SpellModifier* Modifier;
        ~ReleaseModifier() { Owner.AddSpellMod(Modifier, false); }
    } cleanup{*player, native};
    EXPECT_FALSE(ForecastSupportBudget(*player, *spell));
    EXPECT_FALSE(PreviewSupportCastTime(*player, *spell));
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_CASTING_TIME).size(), 1u);
    EXPECT_EQ(native->value, std::numeric_limits<std::int32_t>::max());
}

struct NativeRadiusScene
{
    Player& Owner;
    SpellInfo* Info = nullptr;
    SpellRadiusEntry Radius{};
    std::vector<std::uint32_t> Spells;
    std::vector<SpellModifier*> Manual;
    std::vector<SpellModOp> ManualOperations;
    Spell* Taking = nullptr;

    NativeRadiusScene(Player& owner, std::uint32_t id) : Owner(owner)
    {
        Owner.SetByteValue(UNIT_FIELD_BYTES_0, 1, CLASS_MAGE);
        Owner.SetLevel(80);
        if (sSpellMgr->GetSpellInfo(id))
            return;
        Info = SpellInfoBuilder()
                   .WithId(id)
                   .WithSpellFamilyName(SPELLFAMILY_MAGE)
                   .WithSpellFamilyFlags(1)
                   .WithEffect(0, SPELL_EFFECT_SCHOOL_DAMAGE)
                   .Build();
        Radius.RadiusMin = Radius.RadiusMax = 10.0f;
        Info->Effects[0].RadiusEntry = &Radius;
        // The native constructor leaves these caches to SpellMgr's startup finalizer.
        // Match that step before registration/auras; the raw test builder only calls the constructor.
        Info->_spellSpecific = Info->LoadSpellSpecific();
        Info->_auraState = Info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, Info);
        Spells.push_back(id);
    }
    Aura* AddModifierAura(std::uint32_t id, AuraType type, std::int32_t value, std::uint8_t charges = 0,
                          SpellModOp operation = SPELLMOD_RADIUS)
    {
        if (sSpellMgr->GetSpellInfo(id))
            return nullptr;
        auto* info = SpellInfoBuilder()
                         .WithId(id)
                         .WithSpellFamilyName(SPELLFAMILY_MAGE)
                         .WithProcCharges(charges)
                         .WithEffect(0, SPELL_EFFECT_APPLY_AURA, type)
                         .WithEffectMiscValue(0, operation)
                         .WithEffectBasePoints(0, value)
                         .Build();
        info->Effects[0].SpellClassMask = flag96(1, 0, 0);
        info->_spellSpecific = info->LoadSpellSpecific();
        info->_auraState = info->LoadAuraState();
        sSpellMgr->SetSpellInfoForTest(id, info);
        Spells.push_back(id);
        return Owner.AddAura(id, &Owner);
    }
    void AddManual(SpellModOp operation = SPELLMOD_RADIUS)
    {
        auto mod = std::make_unique<SpellModifier>();
        mod->op = operation;
        mod->type = SPELLMOD_FLAT;
        mod->mask = flag96(1, 0, 0);
        mod->spellId = Info->Id;
        mod->value = 0;
        Manual.push_back(mod.get());
        ManualOperations.push_back(operation);
        Owner.AddSpellMod(mod.release(), true);
    }
    void ClearManual()
    {
        for (std::size_t index = 0; index < Manual.size(); ++index)
        {
            auto* mod = Manual[index];
            mod->op = ManualOperations[index];
            mod->type = SPELLMOD_FLAT;
            mod->value = 0;
        }
        for (auto* mod : Manual)
            Owner.AddSpellMod(mod, false);
        Manual.clear();
        ManualOperations.clear();
    }
    void StopTaking()
    {
        if (Taking)
            Owner.SetSpellModTakingSpell(Taking, false);
        Taking = nullptr;
    }
    ~NativeRadiusScene()
    {
        StopTaking();
        ClearManual();
        for (auto id : Spells)
            Owner.RemoveAurasDueToSpell(id);
        for (auto id : Spells)
            sSpellMgr->SetSpellInfoForTest(id, nullptr);
    }
};

TEST_F(PlayerbotSupportCapabilityTest, RadiusObservationMatchesNativeLevelScalingAndClamp)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920150);
    ASSERT_TRUE(scene.Info);
    player->SetLevel(20);
    scene.Radius.RadiusMin = 5.0f;
    scene.Radius.RadiusPerLevel = 0.5f;
    scene.Radius.RadiusMax = 12.0f;
    auto observed = ObserveSupportSpellRadius(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, 12.0f);
    EXPECT_FLOAT_EQ(*observed, scene.Info->Effects[0].CalcRadius(player));
    player->SetLevel(1);
    observed = ObserveSupportSpellRadius(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(*observed, 5.5f);
    player->SetLevel(0);
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
}

TEST_F(PlayerbotSupportCapabilityTest, RadiusObservationKeepsNativeModifierOrderWithoutRegisteringOnTakingSpell)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920151);
    ASSERT_TRUE(scene.Info);
    scene.Radius.RadiusMin = scene.Radius.RadiusMax = 12.0f;
    ASSERT_TRUE(scene.AddModifierAura(920152, SPELL_AURA_ADD_PCT_MODIFIER, 50));
    ASSERT_TRUE(scene.AddModifierAura(920153, SPELL_AURA_ADD_FLAT_MODIFIER, 3));
    ASSERT_EQ(player->GetSpellModList(SPELLMOD_RADIUS).size(), 2u);
    // Native reference is evaluated without an executing spell or taking-spell context.
    float expected = scene.Info->Effects[0].CalcRadius(player);
    EXPECT_FLOAT_EQ(expected, 21.0f);
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    auto observed = ObserveSupportSpellRadius(*player, *scene.Info, 0);
    EXPECT_TRUE(observed);
    if (observed)
        EXPECT_FLOAT_EQ(*observed, expected);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_RADIUS).size(), 2u);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, RadiusObservationLeavesChargedNativeModifierAndCurrentCastUntouched)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920154);
    ASSERT_TRUE(scene.Info);
    auto* aura = scene.AddModifierAura(920155, SPELL_AURA_ADD_FLAT_MODIFIER, 5, 1);
    ASSERT_TRUE(aura);
    ASSERT_TRUE(aura->IsUsingCharges());
    ASSERT_EQ(aura->GetCharges(), 1u);
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_RADIUS).size(), 1u);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, RadiusObservationBoundsMalformedMetadataModifiersAndTraversal)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920156);
    ASSERT_TRUE(scene.Info);
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, MAX_SPELL_EFFECTS));
    scene.Info->Effects[0].RadiusEntry = nullptr;
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    scene.Info->Effects[0].RadiusEntry = &scene.Radius;
    scene.Radius.RadiusMin = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    scene.Radius.RadiusMin = 10.0f;
    scene.Radius.RadiusMax = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    scene.Radius.RadiusMax = 10.0f;
    scene.AddManual();
    scene.AddManual();
    for (auto* mod : scene.Manual)
        mod->value = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    scene.ClearManual();
    scene.AddManual();
    scene.Manual.front()->op = SPELLMOD_COST;
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    scene.ClearManual();
    for (unsigned i = 0; i < 256; ++i)
        scene.AddManual();
    auto boundary = ObserveSupportSpellRadius(*player, *scene.Info, 0);
    ASSERT_TRUE(boundary);
    EXPECT_FLOAT_EQ(*boundary, 10.0f);
    scene.AddManual();
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_RADIUS).size(), 257u);
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
}

}  // namespace

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationMatchesAllNativeDiceConventionsWithoutRolling)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920160);
    ASSERT_TRUE(scene.Info);
    auto& effect = scene.Info->Effects[0];
    effect.BasePoints = 100;
    for (std::int32_t dice : {0, 1, 7, -4})
    {
        SCOPED_TRACE(dice);
        effect.DieSides = dice;
        auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Minimum, 100 + (dice ? std::min(1, dice) : 0));
        EXPECT_EQ(observed->Maximum, 100 + (dice ? std::max(1, dice) : 0));
        EXPECT_EQ(observed->Effect, SPELL_EFFECT_SCHOOL_DAMAGE);
        for (unsigned sample = 0; sample < 32; ++sample)
        {
            auto native = effect.CalcValue(player);
            EXPECT_GE(native, observed->Minimum);
            EXPECT_LE(native, observed->Maximum);
        }
    }
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationPreservesNativeLevelCapsAndSignedTruncation)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920161);
    ASSERT_TRUE(scene.Info);
    auto& effect = scene.Info->Effects[0];
    effect.BasePoints = 100;
    effect.DieSides = 1;
    effect.RealPointsPerLevel = 2.5f;
    scene.Info->BaseLevel = 20;
    scene.Info->SpellLevel = 60;
    scene.Info->MaxLevel = 70;
    for (auto level : {80u, 10u, 61u})
    {
        player->SetLevel(level);
        auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
        ASSERT_TRUE(observed);
        EXPECT_EQ(observed->Minimum, effect.CalcValue(player));
        EXPECT_EQ(observed->Minimum, observed->Maximum);
    }
    // Native uses else-if: the maximum branch is not subsequently clamped to BaseLevel.
    scene.Info->MaxLevel = 10;
    player->SetLevel(80);
    auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, -24);
    EXPECT_EQ(observed->Minimum, effect.CalcValue(player));
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationKeepsSequentialAllAndSpecificModifierOrder)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920162);
    ASSERT_TRUE(scene.Info);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 0;
    ASSERT_TRUE(scene.AddModifierAura(920163, SPELL_AURA_ADD_FLAT_MODIFIER, 3, 0, SPELLMOD_ALL_EFFECTS));
    ASSERT_TRUE(scene.AddModifierAura(920164, SPELL_AURA_ADD_PCT_MODIFIER, 50, 0, SPELLMOD_ALL_EFFECTS));
    ASSERT_TRUE(scene.AddModifierAura(920165, SPELL_AURA_ADD_FLAT_MODIFIER, 5, 0, SPELLMOD_EFFECT1));
    ASSERT_TRUE(scene.AddModifierAura(920166, SPELL_AURA_ADD_PCT_MODIFIER, -50, 0, SPELLMOD_EFFECT1));
    auto native = scene.Info->Effects[0].CalcValue(player);
    EXPECT_EQ(native, 81);
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, native);
    EXPECT_EQ(observed->Maximum, native);
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_ALL_EFFECTS).size(), 2u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_EFFECT1).size(), 2u);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationReordersNegativeMultiplierBounds)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920167);
    ASSERT_TRUE(scene.Info);
    scene.Info->Effects[0].BasePoints = 100;
    scene.Info->Effects[0].DieSides = 7;
    ASSERT_TRUE(scene.AddModifierAura(920168, SPELL_AURA_ADD_PCT_MODIFIER, -200, 0, SPELLMOD_ALL_EFFECTS));
    auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, -107);
    EXPECT_EQ(observed->Maximum, -101);
    for (unsigned sample = 0; sample < 32; ++sample)
    {
        auto native = scene.Info->Effects[0].CalcValue(player);
        EXPECT_GE(native, observed->Minimum);
        EXPECT_LE(native, observed->Maximum);
    }
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationDoesNotBorrowChargedModifierReservations)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920169);
    ASSERT_TRUE(scene.Info);
    auto* aura = scene.AddModifierAura(920170, SPELL_AURA_ADD_FLAT_MODIFIER, 5, 1, SPELLMOD_EFFECT1);
    ASSERT_TRUE(aura);
    ASSERT_TRUE(aura->IsUsingCharges());
    ASSERT_EQ(aura->GetCharges(), 1u);
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_EFFECT1).size(), 1u);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationRejectsAbsentMalformedAndOverflowingNativeInputs)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920171);
    ASSERT_TRUE(scene.Info);
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 3));
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 1));
    auto& effect = scene.Info->Effects[0];
    effect.RealPointsPerLevel = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    effect.RealPointsPerLevel = 0;
    effect.PointsPerComboPoint = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    effect.PointsPerComboPoint = 0;
    effect.BasePoints = std::numeric_limits<std::int32_t>::max();
    effect.DieSides = 1;
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    effect.BasePoints = std::numeric_limits<std::int32_t>::min();
    effect.DieSides = -1;
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    effect.BasePoints = 1;
    effect.DieSides = 0;
    scene.Info->SpellLevel = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationCopiesCurrentComboPointsAndEffectMetadata)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920172);
    ASSERT_TRUE(scene.Info);
    auto& effect = scene.Info->Effects[0];
    effect.BasePoints = 20;
    effect.DieSides = 0;
    effect.PointsPerComboPoint = 2.5f;
    effect.Amplitude = 3000;
    effect.TriggerSpell = 116;
    effect.MiscValue = -2;
    auto* target = CreateTestPlayer(2, "ComboTarget");
    player->AddComboPoints(target, 3);
    ASSERT_EQ(player->GetComboPoints(), 3u);
    auto observed = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Minimum, 27);
    EXPECT_EQ(observed->Maximum, 27);
    EXPECT_EQ(observed->Minimum, effect.CalcValue(player));
    EXPECT_EQ(observed->ComboPoints, 3u);
    EXPECT_EQ(observed->BasePeriod, 3000u);
    EXPECT_EQ(observed->TriggerSpell, 116u);
    EXPECT_EQ(observed->MiscValue, -2);
    player->ClearComboPoints();
    EXPECT_EQ(observed->ComboPoints, 3u);
    EXPECT_EQ(observed->Minimum, 27);
    auto current = ObserveSupportEffectBaseRange(*player, *scene.Info, 0);
    ASSERT_TRUE(current);
    EXPECT_EQ(current->Minimum, 20);
}

TEST_F(PlayerbotSupportCapabilityTest, EffectBaseObservationBoundsModifierTraversalAndFlatAccumulation)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920173);
    ASSERT_TRUE(scene.Info);
    struct Modifiers
    {
        Player& Owner;
        std::vector<SpellModifier*> Values;
        ~Modifiers()
        {
            for (auto* modifier : Values)
                modifier->value = 0;
            for (auto* modifier : Values)
                Owner.AddSpellMod(modifier, false);
        }
        void Add(std::uint32_t spell)
        {
            auto modifier = std::make_unique<SpellModifier>();
            modifier->op = SPELLMOD_ALL_EFFECTS;
            modifier->type = SPELLMOD_FLAT;
            modifier->mask = flag96(1, 0, 0);
            modifier->spellId = spell;
            modifier->value = 0;
            Values.push_back(modifier.get());
            Owner.AddSpellMod(modifier.release(), true);
        }
    } modifiers{*player, {}};
    for (unsigned index = 0; index < 256; ++index)
        modifiers.Add(scene.Info->Id);
    ASSERT_EQ(player->GetSpellModList(SPELLMOD_ALL_EFFECTS).size(), 256u);
    EXPECT_TRUE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    modifiers.Values[0]->value = std::numeric_limits<std::int32_t>::max();
    modifiers.Values[1]->value = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    modifiers.Values[0]->value = modifiers.Values[1]->value = 0;
    modifiers.Add(scene.Info->Id);
    ASSERT_EQ(player->GetSpellModList(SPELLMOD_ALL_EFFECTS).size(), 257u);
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
}

namespace
{
struct NativeOutputModifierList
{
    Player& Owner;
    std::vector<std::pair<SpellModOp, SpellModifier*>> Values;
    SpellModifier* Add(std::uint32_t spell, SpellModOp operation, std::int32_t value, bool percent = false)
    {
        auto mod = std::make_unique<SpellModifier>();
        mod->op = operation;
        mod->type = percent ? SPELLMOD_PCT : SPELLMOD_FLAT;
        mod->mask = flag96(1, 0, 0);
        mod->spellId = spell;
        mod->value = value;
        auto* native = mod.get();
        Values.emplace_back(operation, native);
        Owner.AddSpellMod(mod.release(), true);
        return native;
    }
    ~NativeOutputModifierList()
    {
        for (auto [operation, mod] : Values)
        {
            // Restore malformed test fields before native removal from the original operation set.
            mod->op = operation;
            mod->type = SPELLMOD_FLAT;
            mod->value = 0;
        }
        for (auto [operation, mod] : Values)
        {
            (void)operation;
            Owner.AddSpellMod(mod, false);
        }
    }
};
}  // namespace

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersKeepNativeAdditiveAndMultiplicativePercentRules)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920201);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    for (auto operation : {SPELLMOD_BONUS_MULTIPLIER, SPELLMOD_DAMAGE, SPELLMOD_DOT})
    {
        modifiers.Add(scene.Info->Id, operation, 50, true);
        modifiers.Add(scene.Info->Id, operation, 20, true);
        modifiers.Add(scene.Info->Id, operation, 13);
    }
    auto observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_EQ(observed->Spell, scene.Info->Id);
    EXPECT_FLOAT_EQ(observed->BonusCoefficient.Multiplier, 1.7f);
    EXPECT_FLOAT_EQ(observed->Direct.Multiplier, 1.8f);
    EXPECT_FLOAT_EQ(observed->Periodic.Multiplier, 1.8f);
    for (auto [operation, transform] :
         {std::pair{SPELLMOD_BONUS_MULTIPLIER, observed->BonusCoefficient},
          std::pair{SPELLMOD_DAMAGE, observed->Direct}, std::pair{SPELLMOD_DOT, observed->Periodic}})
        for (float base : {0.0f, 0.857f, 86.5f, 1000.0f, -7.0f})
        {
            auto preview = transform.Preview(base);
            ASSERT_TRUE(preview);
            float native = base;
            player->ApplySpellMod(scene.Info->Id, operation, native);
            EXPECT_FLOAT_EQ(*preview, native);
        }
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersApplyFlatAfterNativePercentAndPreserveNegativeResults)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920202);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    modifiers.Add(scene.Info->Id, SPELLMOD_DAMAGE, -50, true);
    modifiers.Add(scene.Info->Id, SPELLMOD_DAMAGE, 10);
    auto observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    auto preview = observed->Direct.Preview(100.0f);
    ASSERT_TRUE(preview);
    EXPECT_FLOAT_EQ(*preview, 60.0f);
    float native = 100.0f;
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_DAMAGE, native);
    EXPECT_FLOAT_EQ(*preview, native);
    auto* percentage = modifiers.Values.front().second;
    percentage->value = -200;
    observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    preview = observed->Direct.Preview(100.0f);
    ASSERT_TRUE(preview);
    EXPECT_FLOAT_EQ(*preview, -90.0f);  // Unit output clamps later; the modifier itself does not.
    native = 100.0f;
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_DAMAGE, native);
    EXPECT_FLOAT_EQ(*preview, native);
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersHonorZeroMultiplierInActualNativeContainerOrder)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920203);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    for (auto operation : {SPELLMOD_BONUS_MULTIPLIER, SPELLMOD_DAMAGE, SPELLMOD_DOT})
    {
        modifiers.Add(scene.Info->Id, operation, 0, true);
        modifiers.Add(scene.Info->Id, operation, 0, true);
        modifiers.Add(scene.Info->Id, operation, 7);
        bool first = true;
        for (auto* mod : player->GetSpellModList(operation))
            if (mod->type == SPELLMOD_PCT)
            {
                mod->value = first ? -100 : 50;
                first = false;
            }
    }
    auto observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    for (auto [operation, transform] :
         {std::pair{SPELLMOD_BONUS_MULTIPLIER, observed->BonusCoefficient},
          std::pair{SPELLMOD_DAMAGE, observed->Direct}, std::pair{SPELLMOD_DOT, observed->Periodic}})
    {
        EXPECT_FLOAT_EQ(transform.Multiplier, 0.0f);
        float native = 100.0f;
        player->ApplySpellMod(scene.Info->Id, operation, native);
        auto preview = transform.Preview(100.0f);
        ASSERT_TRUE(preview);
        EXPECT_FLOAT_EQ(*preview, native);
        EXPECT_FLOAT_EQ(*preview, 7.0f);
    }
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersPreserveNativeCoefficientTimesHundredFloatOrder)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920204);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    modifiers.Add(scene.Info->Id, SPELLMOD_BONUS_MULTIPLIER, 50, true);
    modifiers.Add(scene.Info->Id, SPELLMOD_BONUS_MULTIPLIER, 3);
    auto observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    for (float coefficient : {0.172f, 0.857f, 1.611f, 1.66f})
    {
        float native = coefficient * 100.0f;
        player->ApplySpellMod(scene.Info->Id, SPELLMOD_BONUS_MULTIPLIER, native);
        native /= 100.0f;
        auto preview = observed->BonusCoefficient.Preview(coefficient * 100.0f);
        ASSERT_TRUE(preview);
        EXPECT_FLOAT_EQ(*preview / 100.0f, native);
    }
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersDoNotBorrowChargedReservationsAndKeepRawScaling)
{
    std::uint32_t id = 920205;
    for (auto operation : {SPELLMOD_BONUS_MULTIPLIER, SPELLMOD_DAMAGE, SPELLMOD_DOT})
    {
        auto* player = CreateTestPlayer();
        player->SetLevel(80);
        NativeRadiusScene scene(*player, id++);
        ASSERT_TRUE(scene.Info);
        scene.Info->SchoolMask = SPELL_SCHOOL_MASK_FIRE;
        auto* aura = scene.AddModifierAura(id++, SPELL_AURA_ADD_PCT_MODIFIER, 50, 1, operation);
        ASSERT_TRUE(aura && aura->IsUsingCharges());
        ASSERT_EQ(aura->GetCharges(), 1u);
        Spell current(player, scene.Info, TRIGGERED_NONE);
        scene.Taking = &current;
        player->SetSpellModTakingSpell(&current, true);
        EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
        auto raw = ObserveSupportSpellScalingInput(*player, *scene.Info);
        ASSERT_TRUE(raw);
        EXPECT_FALSE(raw->OutputSpellModifiers);
        EXPECT_TRUE(current.m_appliedMods.empty());
        EXPECT_EQ(aura->GetCharges(), 1u);
        scene.StopTaking();
    }
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersIgnoreUnrelatedAndNativeIgnoredCasterModifiers)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920211);
    ASSERT_TRUE(scene.Info);
    ASSERT_TRUE(scene.AddModifierAura(920212, SPELL_AURA_ADD_PCT_MODIFIER, 50, 1, SPELLMOD_DAMAGE));
    scene.Info->SpellFamilyFlags = flag96(2, 0, 0);
    auto observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(observed->Direct.Multiplier, 1.0f);
    scene.Info->SpellFamilyFlags = flag96(1, 0, 0);
    scene.Info->AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    observed = ObserveSupportOutputSpellModifiers(*player, *scene.Info);
    ASSERT_TRUE(observed);
    EXPECT_FLOAT_EQ(observed->Direct.Multiplier, 1.0f);
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersRejectNoncanonicalIdentityAndNonfinitePreviews)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920213);
    ASSERT_TRUE(scene.Info);
    auto clone = SpellInfoBuilder().WithId(scene.Info->Id).BuildUnique();
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *clone));
    scene.Info->Id = 0;
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    scene.Info->Id = 920213;
    SupportOutputModifier transform{2.0f, 10};
    EXPECT_FALSE(transform.Preview(std::numeric_limits<float>::max()));
    EXPECT_FALSE(transform.Preview(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FALSE(transform.Preview(std::numeric_limits<float>::infinity()));
    transform.Multiplier = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(transform.Preview(0));
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersBoundNativeListsAndRejectFlatOverflowOrWrongOperation)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920214);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    for (unsigned index = 0; index < 256; ++index)
        modifiers.Add(scene.Info->Id, SPELLMOD_DAMAGE, 0);
    EXPECT_TRUE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    modifiers.Values[0].second->value = std::numeric_limits<std::int32_t>::max();
    modifiers.Values[1].second->value = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    modifiers.Values[0].second->value = modifiers.Values[1].second->value = 0;
    modifiers.Values[0].second->op = SPELLMOD_DOT;
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    modifiers.Values[0].second->op = SPELLMOD_DAMAGE;
    modifiers.Values[0].second->type = static_cast<decltype(modifiers.Values[0].second->type)>(0);
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    modifiers.Values[0].second->type = SPELLMOD_FLAT;
    modifiers.Add(scene.Info->Id, SPELLMOD_DAMAGE, 0);
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
}

TEST_F(PlayerbotSupportCapabilityTest, OutputSpellModifiersRejectNonfiniteNativeMultiplierAccumulation)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920215);
    ASSERT_TRUE(scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    for (unsigned index = 0; index < 32; ++index)
        modifiers.Add(scene.Info->Id, SPELLMOD_DOT, 0, true);
    for (auto [operation, mod] : modifiers.Values)
    {
        (void)operation;
        mod->value = std::numeric_limits<std::int32_t>::max();
    }
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
}

namespace
{
struct PreviewHookSentinel
{
    ScriptRegistry<GlobalScript>::EnabledHooksVector Original = ScriptRegistry<GlobalScript>::EnabledHooks;
    PreviewHookSentinel()
    {
        auto& hooks = ScriptRegistry<GlobalScript>::EnabledHooks;
        hooks.resize(GLOBALHOOK_END);
        hooks[GLOBALHOOK_ON_IS_AFFECTED_BY_SPELL_MOD_CHECK].push_back(nullptr);
    }
    ~PreviewHookSentinel() { ScriptRegistry<GlobalScript>::EnabledHooks = std::move(Original); }
};

void PreparePreviewSpell(Player& player, SpellInfo& info)
{
    player.GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
    player.SetMaxHealth(1000);
    player.SetHealth(1000);
    player.setPowerType(POWER_MANA);
    player.SetMaxPower(POWER_MANA, 1000);
    player.SetPower(POWER_MANA, 500);
    player.SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
    info.PowerType = POWER_MANA;
    info.ManaCost = 100;
    info.DmgClass = SPELL_DAMAGE_CLASS_MAGIC;
    info.SchoolMask = SPELL_SCHOOL_MASK_ARCANE;
    info.RecoveryTime = 1001;
    info.Effects[0].BasePoints = 100;
    info.Effects[0].DieSides = 0;
}
}  // namespace

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityMatchesNativeFamilyMaskAndEarlyExitBranches)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene target(*player, 920900);
    NativeRadiusScene source(*player, 920901);
    ASSERT_TRUE(target.Info && source.Info);
    SpellModifier modifier{};
    modifier.spellId = source.Info->Id;
    unsigned samples = 0;
    for (auto family : {SPELLFAMILY_GENERIC, SPELLFAMILY_MAGE, SPELLFAMILY_PRIEST})
        for (auto mask : {flag96(), flag96(1, 0, 0), flag96(2, 0, 0)})
            for (bool ignored : {false, true})
                for (auto operation : {SPELLMOD_DAMAGE, SPELLMOD_DURATION})
                {
                    source.Info->SpellFamilyName = family;
                    modifier.mask = mask;
                    modifier.op = operation;
                    target.Info->AttributesEx3 = ignored ? SPELL_ATTR3_IGNORE_CASTER_MODIFIERS : 0;
                    auto observed = ObserveSupportSpellModifierEligibility(*target.Info, modifier);
                    ASSERT_TRUE(observed);
                    EXPECT_EQ(*observed, target.Info->IsAffectedBySpellMod(&modifier));
                    ++samples;
                }
    EXPECT_EQ(samples, 36u);
    modifier.spellId = 0;
    auto absent = ObserveSupportSpellModifierEligibility(*target.Info, modifier);
    ASSERT_TRUE(absent);
    EXPECT_FALSE(*absent);
    RecordProperty("native_modifier_eligibility_reference_samples", 36);
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityRefusesActiveHookButKeepsNativeEarlyFalseWithoutDispatch)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920902);
    ASSERT_TRUE(scene.Info);
    SpellModifier modifier{};
    modifier.spellId = scene.Info->Id;
    modifier.mask = flag96(1, 0, 0);
    modifier.op = SPELLMOD_DAMAGE;
    PreviewHookSentinel sentinel;
    EXPECT_FALSE(ObserveSupportSpellModifierEligibility(*scene.Info, modifier));
    scene.Info->AttributesEx3 |= SPELL_ATTR3_IGNORE_CASTER_MODIFIERS;
    auto ignored = ObserveSupportSpellModifierEligibility(*scene.Info, modifier);
    ASSERT_TRUE(ignored);
    EXPECT_FALSE(*ignored);
    modifier.op = SPELLMOD_DURATION;
    EXPECT_FALSE(ObserveSupportSpellModifierEligibility(*scene.Info, modifier));
    modifier.spellId = 0;
    auto absent = ObserveSupportSpellModifierEligibility(*scene.Info, modifier);
    ASSERT_TRUE(absent);
    EXPECT_FALSE(*absent);
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityHookIsUnknownAcrossEveryNativePreviewConsumer)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920903);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    for (auto operation : {SPELLMOD_RADIUS, SPELLMOD_CASTING_TIME, SPELLMOD_ALL_EFFECTS, SPELLMOD_DAMAGE, SPELLMOD_COST,
                           SPELLMOD_COOLDOWN})
        modifiers.Add(scene.Info->Id, operation, 0);
    SpellCastTimesEntry casting{};
    casting.CastTime = 2000;
    scene.Info->CastTimeEntry = &casting;
    ASSERT_TRUE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    ASSERT_TRUE(ForecastSupportBudget(*player, *scene.Info));
    ASSERT_TRUE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    ASSERT_TRUE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    ASSERT_TRUE(ForecastSupportPower(*player, *scene.Info));
    ASSERT_TRUE(ForecastSupportCooldown(*player, scene.Info->Id));
    PreviewHookSentinel sentinel;
    EXPECT_FALSE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    EXPECT_FALSE(ForecastSupportBudget(*player, *scene.Info));
    EXPECT_FALSE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    EXPECT_FALSE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    EXPECT_FALSE(ForecastSupportPower(*player, *scene.Info));
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    RecordProperty("native_modifier_eligibility_preview_consumers", 6);
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityHookDoesNotBlanketDisableNoModifierObservations)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920904);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    PreviewHookSentinel sentinel;
    EXPECT_TRUE(ObserveSupportSpellRadius(*player, *scene.Info, 0));
    EXPECT_TRUE(ForecastSupportBudget(*player, *scene.Info));
    EXPECT_TRUE(ObserveSupportEffectBaseRange(*player, *scene.Info, 0));
    EXPECT_TRUE(ObserveSupportOutputSpellModifiers(*player, *scene.Info));
    EXPECT_TRUE(ForecastSupportPower(*player, *scene.Info));
    EXPECT_TRUE(ForecastSupportCooldown(*player, scene.Info->Id));
}

TEST_F(PlayerbotSupportCapabilityTest,
       ModifierEligibilityCooldownPreservesNativeFloatPercentThenFlatAndSingleTruncation)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920905);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    auto* percent = modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 25, true);
    auto* flat = modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 10);
    auto observed = ForecastSupportCooldown(*player, scene.Info->Id);
    ASSERT_TRUE(observed);
    std::int32_t native = scene.Info->RecoveryTime;
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_COOLDOWN, native);
    EXPECT_EQ(*observed, static_cast<std::uint32_t>(native));
    EXPECT_EQ(*observed, 1261u);
    scene.Info->RecoveryTime = 16777215;
    percent->value = 0;
    flat->value = 2;
    observed = ForecastSupportCooldown(*player, scene.Info->Id);
    ASSERT_TRUE(observed);
    native = scene.Info->RecoveryTime;
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_COOLDOWN, native);
    EXPECT_EQ(*observed, static_cast<std::uint32_t>(native));
    EXPECT_EQ(*observed, 16777216u);  // Single float addition/conversion, not int(base)+flat16777217.
    bool first = true;
    for (auto* modifier : player->GetSpellModList(SPELLMOD_COOLDOWN))
    {
        modifier->type = SPELLMOD_PCT;
        modifier->value = first ? -100 : 25;
        first = false;
    }
    observed = ForecastSupportCooldown(*player, scene.Info->Id);
    ASSERT_TRUE(observed);
    native = scene.Info->RecoveryTime;
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_COOLDOWN, native);
    EXPECT_EQ(*observed, static_cast<std::uint32_t>(native));
    EXPECT_EQ(*observed, 0u);  // Native current container order reaches zero before its next percent.
    EXPECT_TRUE(player->GetSpellHistory()->GetSpellCooldowns().empty());
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityCooldownRejectsMalformedBoundsWithoutNativeOverflow)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920906);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    scene.Info->RecoveryTime = 2147483648u;
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    scene.Info->RecoveryTime = 1001;
    scene.Info->CategoryRecoveryTime = 2147483648u;
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    scene.Info->CategoryRecoveryTime = 0;
    NativeOutputModifierList modifiers{*player, {}};
    for (unsigned index = 0; index < 256; ++index)
        modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 0);
    ASSERT_TRUE(ForecastSupportCooldown(*player, scene.Info->Id));
    modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 0);
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    // NativeOutputModifierList restores every malformed value before native removal.
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityCooldownChecksFlatAndFloatConversionsBeforeCasting)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920907);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    NativeOutputModifierList modifiers{*player, {}};
    auto* first = modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 0);
    auto* second = modifiers.Add(scene.Info->Id, SPELLMOD_COOLDOWN, 0);
    first->value = second->value = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    first->value = second->value = 0;
    first->type = SPELLMOD_PCT;
    first->value = std::numeric_limits<std::int32_t>::max();
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    first->value = 0;
    first->type = SPELLMOD_FLAT;
    second->op = SPELLMOD_DAMAGE;
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityTimingRejectsNativeDurationAbsoluteValueOverflow)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920908);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    SpellDurationEntry duration{};
    duration.Duration[0] = std::numeric_limits<std::int32_t>::min();
    scene.Info->DurationEntry = &duration;
    EXPECT_FALSE(ForecastSupportBudget(*player, *scene.Info));
    // Never call native GetDuration on this malformed metadata.
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityCooldownKeepsChargedReservationAndCurrentCastUntouched)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920909);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    auto* aura = scene.AddModifierAura(920910, SPELL_AURA_ADD_PCT_MODIFIER, -50, 1, SPELLMOD_COOLDOWN);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetHealth(), 1000u);
    EXPECT_EQ(player->GetPower(POWER_MANA), 500u);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, ModifierEligibilityCooldownChecksKnownSpellAuraSumAndSecondsConversion)
{
    auto* player = CreateTestPlayer();
    NativeRadiusScene scene(*player, 920911);
    ASSERT_TRUE(scene.Info);
    PreparePreviewSpell(*player, *scene.Info);
    ASSERT_TRUE(player->addSpell(scene.Info->Id, SPEC_MASK_ALL, true));
    auto* first = scene.AddModifierAura(920912, SPELL_AURA_MOD_COOLDOWN, 0);
    auto* second = scene.AddModifierAura(920913, SPELL_AURA_MOD_COOLDOWN, 0);
    ASSERT_TRUE(first && second);
    struct Restore
    {
        AuraEffect* First;
        AuraEffect* Second;
        std::int32_t FirstAmount;
        std::int32_t SecondAmount;
        ~Restore()
        {
            if (First)
                First->SetAmount(FirstAmount);
            if (Second)
                Second->SetAmount(SecondAmount);
        }
    } restore{first->GetEffect(EFFECT_0), second->GetEffect(EFFECT_0),
              first->GetEffect(EFFECT_0) ? first->GetEffect(EFFECT_0)->GetAmount() : 0,
              second->GetEffect(EFFECT_0) ? second->GetEffect(EFFECT_0)->GetAmount() : 0};
    ASSERT_TRUE(restore.First && restore.Second);
    restore.First->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    restore.Second->SetAmount(std::numeric_limits<std::int32_t>::max());
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    restore.First->SetAmount(0);
    restore.Second->SetAmount(std::numeric_limits<std::int32_t>::min());
    EXPECT_FALSE(ForecastSupportCooldown(*player, scene.Info->Id));
    restore.First->SetAmount(-3000000);
    restore.Second->SetAmount(0);
    scene.Info->RecoveryTime = 2000000000;
    EXPECT_FALSE(
        ForecastSupportCooldown(*player, scene.Info->Id));  // Native seconds*1000 overflows before cancellation.
    // Restore both amounts before any native aura cleanup. No unsafe full native reference.
}

TEST_F(PlayerbotSupportCapabilityTest, TideCoverageObservationNeverRegistersAChargedRadiusOnAnotherCast)
{
    auto* player = CreateTestPlayer();
    player->SetLevel(80);
    // HasExistingManaTide uses the original outer pulse ID; this fixture supplies only
    // its radius/matching family and no totem. The query must remain observational.
    NativeRadiusScene scene(*player, 39610);
    ASSERT_TRUE(scene.Info);
    scene.Info->Effects[0].Effect = SPELL_EFFECT_DUMMY;
    auto* aura = scene.AddModifierAura(920913, SPELL_AURA_ADD_PCT_MODIFIER, 50, 1, SPELLMOD_RADIUS);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    EXPECT_FALSE(HasExistingManaTide(*player, *player));
    EXPECT_TRUE(current.m_appliedMods.empty());
    EXPECT_EQ(aura->GetCharges(), 1u);
    EXPECT_EQ(player->GetSpellModList(SPELLMOD_RADIUS).size(), 1u);
    RecordProperty("native_tide_coverage_observation_charged_radius_untouched", current.m_appliedMods.empty() ? 1 : 0);
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, TideCoverageDistinguishesAnAbsentTotemFromAnUnresolvedSource)
{
    auto* player = CreateTestPlayer();
    auto absent = ObserveExistingManaTideCoverage(*player, *player);
    ASSERT_TRUE(absent.has_value());
    EXPECT_FALSE(*absent);
    NativeRadiusScene scene(*player, 39610);
    ASSERT_TRUE(scene.Info);
    scene.Info->Effects[0].Effect = SPELL_EFFECT_DUMMY;
    player->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER] = ObjectGuid::Create<HighGuid::Player>(991234);
    EXPECT_FALSE(ObserveExistingManaTideCoverage(*player, *player).has_value());
    EXPECT_FALSE(HasExistingManaTide(*player, *player));  // Compatibility wrapper is positive evidence only.
    player->m_SummonSlot[SUMMON_SLOT_TOTEM_WATER].Clear();
    auto current = ObserveExistingManaTideCoverage(*player, *player);
    ASSERT_TRUE(current.has_value());
    EXPECT_FALSE(*current);
    RecordProperty("native_tide_coverage_absent_and_unknown_are_distinct", 1);
}

TEST_F(PlayerbotSupportCapabilityTest, RangeObservationMatchesNativeModifiersWithoutRegisteringOnTakingSpell)
{
    auto* player = CreateTestPlayer();
    SpellRangeEntry range{};
    range.ID = 920180;
    range.RangeMax[0] = range.RangeMax[1] = 30.0f;
    NativeRadiusScene scene(*player, 920181);
    ASSERT_TRUE(scene.Info);
    scene.Info->RangeEntry = &range;
    ASSERT_TRUE(scene.AddModifierAura(920182, SPELL_AURA_ADD_PCT_MODIFIER, 20, 0, SPELLMOD_RANGE));
    ASSERT_TRUE(scene.AddModifierAura(920183, SPELL_AURA_ADD_FLAT_MODIFIER, 2, 0, SPELLMOD_RANGE));
    float expected = player->GetSpellMaxRangeForTarget(player, scene.Info);
    player->ApplySpellMod(scene.Info->Id, SPELLMOD_RANGE, expected);
    EXPECT_FLOAT_EQ(expected, 38.0f);
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        auto observed = ObserveSupportSpellMaximumRange(*player, *player, *scene.Info);
        ASSERT_TRUE(observed);
        EXPECT_FLOAT_EQ(*observed, expected);
        EXPECT_TRUE(current.m_appliedMods.empty());
        EXPECT_EQ(player->GetSpellModList(SPELLMOD_RANGE).size(), 2u);
    }
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, RangeObservationKeepsChargedModifiersAndNativeCastUntouched)
{
    auto* player = CreateTestPlayer();
    SpellRangeEntry range{};
    range.ID = 920184;
    range.RangeMax[0] = range.RangeMax[1] = 30.0f;
    NativeRadiusScene scene(*player, 920185);
    ASSERT_TRUE(scene.Info);
    scene.Info->RangeEntry = &range;
    auto* aura = scene.AddModifierAura(920186, SPELL_AURA_ADD_FLAT_MODIFIER, 5, 1, SPELLMOD_RANGE);
    ASSERT_TRUE(aura && aura->IsUsingCharges());
    Spell current(player, scene.Info, TRIGGERED_NONE);
    scene.Taking = &current;
    player->SetSpellModTakingSpell(&current, true);
    for (unsigned sample = 0; sample < 100; ++sample)
    {
        EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
        EXPECT_TRUE(current.m_appliedMods.empty());
        EXPECT_EQ(aura->GetCharges(), 1u);
    }
    scene.StopTaking();
}

TEST_F(PlayerbotSupportCapabilityTest, RangeObservationBoundsMetadataUnknownModifiersAndTraversal)
{
    auto* player = CreateTestPlayer();
    SpellRangeEntry range{};
    range.ID = 920187;
    range.RangeMax[0] = range.RangeMax[1] = 30.0f;
    NativeRadiusScene scene(*player, 920188);
    ASSERT_TRUE(scene.Info);
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    scene.Info->RangeEntry = &range;
    EXPECT_EQ(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info), 30.0f);
    range.RangeMax[1] = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    range.RangeMax[1] = 30.0f;
    range.RangeMin[0] = 1.0f;
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    range.RangeMin[0] = 0;
    range.Flags = SPELL_RANGE_MELEE;
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    range.Flags = 0;
    for (unsigned index = 0; index < 256; ++index)
        scene.AddManual(SPELLMOD_RANGE);
    EXPECT_EQ(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info), 30.0f);
    scene.AddManual(SPELLMOD_RANGE);
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    scene.ClearManual();
    scene.AddManual(SPELLMOD_RANGE);
    scene.Manual.front()->op = SPELLMOD_COST;
    EXPECT_FALSE(ObserveSupportSpellMaximumRange(*player, *player, *scene.Info));
    scene.ClearManual();
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "GameTime.h"
#include "MovementGenerator.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "SupportEffectBaseRange.h"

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
        sSpellMgr->SetSpellInfoForTest(id, info);
        Spells.push_back(id);
        return Owner.AddAura(id, &Owner);
    }
    void AddManual()
    {
        auto mod = std::make_unique<SpellModifier>();
        mod->op = SPELLMOD_RADIUS;
        mod->type = SPELLMOD_FLAT;
        mod->mask = flag96(1, 0, 0);
        mod->spellId = Info->Id;
        mod->value = 0;
        Manual.push_back(mod.get());
        Owner.AddSpellMod(mod.release(), true);
    }
    void ClearManual()
    {
        for (auto* mod : Manual)
        {
            mod->op = SPELLMOD_RADIUS;
            mod->type = SPELLMOD_FLAT;
            mod->value = 0;
        }
        for (auto* mod : Manual)
            Owner.AddSpellMod(mod, false);
        Manual.clear();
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

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <limits>

#include "GameTime.h"
#include "MovementGenerator.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportCapability.h"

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
}  // namespace

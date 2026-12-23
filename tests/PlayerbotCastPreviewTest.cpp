/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Spell.h"
#include "SpellAuras.h"
#include "SpellInfoTestHelper.h"
#include "SpellMgr.h"
#include "SupportCapability.h"

// The core fixture imports testing::Optional. Keep it after the native declarations.
#include "IntegrationTestFixture.h"

using namespace PlayerbotPve;

namespace
{
class PlayerbotCastPreviewTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        _player = CreateTestPlayer(920020, "CastPreview");
        _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 1.0f);
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(SpellId));
        ASSERT_FALSE(sSpellMgr->GetSpellInfo(ModifierId));
        _spell = SpellInfoBuilder()
                     .WithId(SpellId)
                     .WithSpellFamilyName(SPELLFAMILY_MAGE)
                     .WithSpellFamilyFlags(1)
                     .WithDmgClass(SPELL_DAMAGE_CLASS_MAGIC)
                     .Build();
        _castTime = {SpellId, 6000};
        _spell->CastTimeEntry = &_castTime;
        sSpellMgr->SetSpellInfoForTest(SpellId, _spell);
        _registeredSpell = true;
        auto* modifier = SpellInfoBuilder()
                             .WithId(ModifierId)
                             .WithSpellFamilyName(SPELLFAMILY_MAGE)
                             .WithProcCharges(1)
                             .WithEffect(0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_ADD_PCT_MODIFIER)
                             .WithEffectMiscValue(0, SPELLMOD_CASTING_TIME)
                             .WithEffectBasePoints(0, -100)
                             .Build();
        modifier->Effects[0].SpellClassMask = flag96(1, 0, 0);
        sSpellMgr->SetSpellInfoForTest(ModifierId, modifier);
        _registeredModifier = true;
        _aura = _player->AddAura(ModifierId, _player);
        ASSERT_TRUE(_aura);
        ASSERT_TRUE(_aura->IsUsingCharges());
        ASSERT_EQ(_aura->GetCharges(), 1u);
        ASSERT_EQ(_player->GetSpellModList(SPELLMOD_CASTING_TIME).size(), 1u);
    }

    void TearDown() override
    {
        if (_player)
            _player->RemoveAurasDueToSpell(ModifierId);
        if (_registeredSpell)
            sSpellMgr->SetSpellInfoForTest(SpellId, nullptr);
        if (_registeredModifier)
            sSpellMgr->SetSpellInfoForTest(ModifierId, nullptr);
        IntegrationTestFixture::TearDown();
    }

    static constexpr uint32 SpellId = 900020;
    static constexpr uint32 ModifierId = 900021;
    Player* _player = nullptr;
    SpellInfo* _spell = nullptr;
    Aura* _aura = nullptr;
    SpellCastTimesEntry _castTime{};
    bool _registeredSpell = false;
    bool _registeredModifier = false;
};
}  // namespace

TEST_F(PlayerbotCastPreviewTest, ACurrentChargedInstantProcIsNotPromisedForTheFuture)
{
    Spell current(_player, _spell, TRIGGERED_NONE);
    _player->SetSpellModTakingSpell(&current, true);
    auto preview = PreviewSupportCastTime(*_player, *_spell);
    auto forecast = ForecastSupportBudget(*_player, *_spell);
    auto appliedByPreview = current.m_appliedMods.size();
    auto chargesAfterPreview = _aura->GetCharges();
    auto native = _spell->CalcCastTime(_player);
    _player->SetSpellModTakingSpell(&current, false);
    ASSERT_TRUE(preview);
    ASSERT_TRUE(forecast);
    EXPECT_EQ(*preview, 0u);
    EXPECT_EQ(forecast->CastOccupancy, 6000u);
    EXPECT_EQ(appliedByPreview, 0u);
    EXPECT_EQ(chargesAfterPreview, 1u);
    EXPECT_EQ(native, *preview);
    EXPECT_EQ(current.m_appliedMods.size(), 1u);
}

TEST_F(PlayerbotCastPreviewTest, AnExhaustedChargeDoesNotGrantAnotherInstantCast)
{
    EXPECT_TRUE(_aura->DropCharge(AURA_REMOVE_BY_EXPIRE));
    auto preview = PreviewSupportCastTime(*_player, *_spell);
    Spell proposed(_player, _spell, TRIGGERED_NONE);
    auto native = _spell->CalcCastTime(_player, &proposed);
    ASSERT_TRUE(preview);
    EXPECT_EQ(*preview, 6000u);
    EXPECT_EQ(native, *preview);
    EXPECT_TRUE(proposed.m_appliedMods.empty());
}

TEST_F(PlayerbotCastPreviewTest, AnUnchargedPreviewMatchesTheNativeHasteCalculation)
{
    _player->RemoveAurasDueToSpell(ModifierId);
    _player->SetFloatValue(UNIT_MOD_CAST_SPEED, 0.5f);
    auto preview = PreviewSupportCastTime(*_player, *_spell);
    ASSERT_TRUE(preview);
    EXPECT_EQ(*preview, 3000u);
    EXPECT_EQ(_spell->CalcCastTime(_player), *preview);
}

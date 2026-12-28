/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PartyMemberToHeal.h"

#include <algorithm>

#include "BattlegroundEY.h"
#include "BattlegroundWS.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "Playerbots.h"
#include "ServerFacade.h"

namespace
{
// Instance healing observes the current owner map, including human-controlled members.
// A missing/overflowed local observation is Unknown; never fall back to world group references.
std::optional<std::vector<Player*>> HealingParty(Player* observer)
{
    auto* group = observer ? observer->GetGroup() : nullptr;
    if (!group)
        return std::nullopt;
    auto* map = observer->FindMap();
    if (map && map->IsDungeon())
        return EncounterHelpers::ObserveCurrentMapParty(observer, 40);
    // Preserve outdoor/BG group traversal without scanning an unbounded busy world map.
    std::vector<Player*> party;
    std::size_t visited = 0;
    for (auto* reference = group->GetFirstMember(); reference; reference = reference->next())
    {
        if (++visited > 40)
            return std::nullopt;
        party.push_back(reference->GetSource());
    }
    return party;
}

bool PresentHealingMember(Player* observer, Player* member)
{
    return member && member->IsInMap(observer) && member->InSamePhase(observer) &&
           member->GetGroup() == observer->GetGroup() && !member->IsDuringRemoveFromWorld() &&
           !member->IsBeingTeleported();
}

bool CannotBeHealed(Unit* unit)
{
    return unit && unit->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT) <= -100;
}
}  // namespace

class IsTargetOfHealingSpell : public SpellEntryPredicate
{
public:
    bool Check(SpellInfo const* spellInfo) override
    {
        for (uint8 i = 0; i < 3; ++i)
        {
            if (spellInfo->Effects[i].Effect == SPELL_EFFECT_HEAL ||
                spellInfo->Effects[i].Effect == SPELL_EFFECT_HEAL_MAX_HEALTH ||
                spellInfo->Effects[i].Effect == SPELL_EFFECT_HEAL_MECHANICAL)
                return true;
        }

        return false;
    }
};

Unit* PartyMemberToHeal::Calculate()
{
    IsTargetOfHealingSpell predicate;

    Group* group = bot->GetGroup();
    Battleground* bg = bot->GetBattleground();
    bool isWarsong = bg && bg->GetBgTypeID(true) == BATTLEGROUND_WS;
    ObjectGuid carrierGuid;
    if (isWarsong && bg->GetStatus() == STATUS_IN_PROGRESS && PlayerbotAI::IsHeal(bot))
        carrierGuid = static_cast<BattlegroundWS*>(bg)->GetFlagPickerGUID(bg->GetOtherTeamId(bot->GetTeamId()));
    if (!group)
        return bot;

    auto party = HealingParty(bot);
    if (!party)
        return nullptr;

    bool isRaid = group->isRaidGroup();
    MinValueCalculator calc(100);
    // When there is no qualified target to heal, then heal the unhealable target anyway. This allows application of
    // shields. To prevent actual heals on the target, use a multiplier in the raid strategy.
    MinValueCalculator lastResort(100);
    auto const probe = [&](float probeValue, Unit* unit)
    {
        if (probeValue >= calc.minValue || !unit->IsInMap(bot))
            return;

        bool const isLastResort = IsLastResort(unit);
        if (isLastResort && (calc.param || probeValue >= lastResort.minValue))
            return;

        if (Check(unit))
            (isLastResort ? lastResort : calc).probe(probeValue, unit);
    };

    // If focus heal targets strategy is active, only heal those targets
    if (botAI->HasStrategy("focus heal targets", BOT_STATE_COMBAT))
    {
        std::list<ObjectGuid> const focusHealTargets =
            AI_VALUE(std::list<ObjectGuid>, "focus heal targets");

        std::size_t visited = 0;
        for (ObjectGuid const& focusHealTarget : focusHealTargets)
        {
            if (++visited > 40)
                return nullptr;
            auto found = std::find_if(party->begin(), party->end(),
                                      [&](Player* member) { return member && member->GetGUID() == focusHealTarget; });
            auto* player = found == party->end() ? nullptr : *found;
            if (!PresentHealingMember(bot, player) || !player->IsAlive() || player->IsGameMaster())
                continue;

            float health = player->GetHealthPct();
            if (isRaid || health < sPlayerbotAIConfig.MediumHealth ||
                !IsTargetOfSpellCast(player, predicate))
            {
                float probeValue = 100.0f;
                if (player->GetDistance2d(bot) > sPlayerbotAIConfig.HealDistance)
                    probeValue = health + 30.0f;
                else
                    probeValue = health + player->GetDistance2d(bot) / 10.0f;

                probe(probeValue, player);
            }
        }

        return static_cast<Unit*>(calc.param ? calc.param : lastResort.param);
    }

    for (auto* player : *party)
    {
        if (!PresentHealingMember(bot, player) || player->IsGameMaster())
            continue;
        if (player && player->IsAlive())
        {
            float health = player->GetHealthPct();
            if (isRaid || health < sPlayerbotAIConfig.MediumHealth || !IsTargetOfSpellCast(player, predicate))
            {
                float probeValue = 100.0f;
                if (player->GetDistance2d(bot) > sPlayerbotAIConfig.HealDistance)
                {
                    probeValue = health + 30.0f;
                }
                else
                {
                    probeValue = health + player->GetDistance2d(bot) / 10.0f;
                }
                constexpr float carrierPriority = 15.0f;
                if (!carrierGuid.IsEmpty() && player->GetGUID() == carrierGuid &&
                    player->GetHealthPct() < sPlayerbotAIConfig.MediumHealth &&
                    player->GetDistance2d(bot) <= sPlayerbotAIConfig.HealDistance && player->IsInWorld() &&
                    player->GetMap() == bot->GetMap())
                    probeValue -= carrierPriority;
                probe(probeValue, player);
            }
        }

        Pet* pet = player->GetPet();
        if (pet && pet->IsInMap(bot) && pet->InSamePhase(bot) && !pet->IsDuringRemoveFromWorld() && pet->IsAlive())
        {
            float health = ((Unit*)pet)->GetHealthPct();
            float probeValue = 100.0f;
            if (isRaid || health < sPlayerbotAIConfig.MediumHealth)
                probeValue = health + 30.0f;
            probe(probeValue, pet);
        }
    }
    return static_cast<Unit*>(calc.param ? calc.param : lastResort.param);
}

bool PartyMemberToHeal::IsLastResort(Unit* unit) { return CannotBeHealed(unit); }

bool PartyMemberToHeal::Check(Unit* player)
{
    // return player && player != bot && player->GetMapId() == bot->GetMapId() && player->IsInWorld() &&
    //     ServerFacade::instance().GetDistance2d(bot, player) < (player->IsPlayer() && PlayerbotAI::IsTank((Player*)player) ? 50.0f
    //     : 40.0f);
    return player && player->IsInMap(bot) && player->InSamePhase(bot) && !player->IsDuringRemoveFromWorld() &&
           !player->IsCharmed() && bot->GetDistance2d(player) < sPlayerbotAIConfig.HealDistance * 2 &&
           bot->IsWithinLOSInMap(player);
}

bool PartyMemberToShield::Check(Unit* player)
{
    return PartyMemberToHeal::Check(player) &&
           !botAI->HasAnyAuraOf(player, "weakened soul", "power word: shield", nullptr);
}

bool PartyMemberToShield::IsLastResort(Unit* /*unit*/) { return false; }

Unit* HealerLowMana::Calculate()
{
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    auto party = HealingParty(bot);
    if (!party)
        return nullptr;
    MinValueCalculator calc(100);

    for (auto* player : *party)
    {
        if (!PresentHealingMember(bot, player) || player == bot)
            continue;
        if (player->IsGameMaster() || !player->IsAlive())
            continue;
        if (!PlayerbotAI::IsHeal(player))
            continue;

        float mana = player->GetPowerPct(POWER_MANA);
        if (mana < calc.minValue)
            calc.probe(mana, player);
    }

    return (Unit*)calc.param;
}

Unit* PartyMemberToProtect::Calculate()
{
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    auto party = HealingParty(bot);
    if (!party)
        return nullptr;
    constexpr float protectHealthPct = 30.0f;
    MinValueCalculator calc(protectHealthPct);

    for (auto* player : *party)
    {
        if (!PresentHealingMember(bot, player) || player == bot)
            continue;
        if (player->IsGameMaster() || !player->IsAlive())
            continue;
        if (player->HasAura(BG_WS_SPELL_WARSONG_FLAG) || player->HasAura(BG_WS_SPELL_SILVERWING_FLAG) ||
            player->HasAura(BG_EY_NETHERSTORM_FLAG_SPELL))
            continue;

        float health = player->GetHealthPct();
        if (health < calc.minValue && player->IsInMap(bot) && !player->getAttackers().empty() &&
            !PlayerbotAI::IsTank(player) && Check(player))
            calc.probe(health, player);
    }

    return static_cast<Unit*>(calc.param);
}

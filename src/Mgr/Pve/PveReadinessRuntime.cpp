/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveReadinessRuntime.h"

#include <set>

#include "DBCStores.h"
#include "Group.h"
#include "InstanceScript.h"
#include "Item.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "PveCombatStrategyConstraints.h"
#include "PveRaidEntrance.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Strategy.h"
#include "SupportAttackInterval.h"
#include "SupportCapability.h"
#include "SupportCriticalHealStage.h"
#include "SupportDirectHealStage.h"
#include "SupportDirectHealTakenStage.h"
#include "SupportExecutionPolicy.h"
#include "SupportHealingPercent.h"
#include "SupportNativeAttackPower.h"
#include "SupportNativeDamagePower.h"
#include "SupportNativeHealingPower.h"
#include "World.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
std::optional<PveTalentFact> CaptureTalentFact(std::uint32_t spellId, std::uint32_t talentId)
{
    auto const* entry = sTalentStore.LookupEntry(talentId);
    if (!entry)
        return std::nullopt;
    auto found = std::find(std::begin(entry->RankID), std::end(entry->RankID), spellId);
    if (found == std::end(entry->RankID))
        return std::nullopt;
    auto points = static_cast<std::uint8_t>(std::distance(std::begin(entry->RankID), found) + 1);
    return PveTalentFact{talentId, spellId, entry->TalentTab, points};
}

Role NativeCandidateRole(Player& player)
{
    return SelectPveCombatRole(PlayerbotAI::IsTank(&player, true), PlayerbotAI::IsHeal(&player, true),
                               PlayerbotAI::IsDps(&player, true));
}

std::optional<std::array<PveWeaponDamagePart, 2>> CaptureWeaponDamageParts(Player& player, WeaponAttackType attack)
{
    static_assert(MAX_ITEM_PROTO_DAMAGES == 2);
    // CalculateMinMaxDamage reads GetAPMultiplier -> GetAttackTime, which converts float to uint.
    // Validate that native path before calling it, without resetting or advancing a timer.
    if (!ObserveSupportAttackInterval(player, static_cast<std::uint8_t>(attack)))
        return std::nullopt;
    constexpr std::array slots{EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_OFFHAND, EQUIPMENT_SLOT_RANGED};
    auto const* equipped = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slots[attack]);
    if (equipped && !equipped->GetTemplate())
        return std::nullopt;
    auto const* weapon = player.GetWeaponForAttack(attack, true);
    auto const* item = weapon ? weapon->GetTemplate() : nullptr;
    std::array<PveWeaponDamagePart, 2> result;
    for (std::uint8_t index = 0; index < result.size(); ++index)
    {
        // The native school getter shifts by item DamageType. Never pass malformed item data to it.
        if (item && item->Damage[index].DamageType >= MAX_SPELL_SCHOOL)
            return std::nullopt;
        auto& part = result[index];
        part.SchoolMask = player.GetMeleeDamageSchoolMask(attack, index);
        player.CalculateMinMaxDamage(attack, false, (part.SchoolMask & SPELL_SCHOOL_MASK_NORMAL) != 0,
                                     part.MinimumDamage, part.MaximumDamage, index);
        if (!std::isfinite(part.MinimumDamage) || !std::isfinite(part.MaximumDamage) || part.MinimumDamage < 0 ||
            part.MaximumDamage < part.MinimumDamage || part.MaximumDamage > 1000000000.0f)
            return std::nullopt;
        part.MinimumRoll = static_cast<std::uint32_t>(part.MinimumDamage);
        part.MaximumRoll = static_cast<std::uint32_t>(part.MaximumDamage);
        if (!part.IsConsistent())
            return std::nullopt;
    }
    return result;
}

std::optional<std::uint32_t> ObserveNativeShieldBlockValue(Player const& player)
{
    float flat = player.GetBaseModValue(SHIELD_BLOCK_VALUE, FLAT_MOD);
    float multiplier = player.GetBaseModValue(SHIELD_BLOCK_VALUE, PCT_MOD);
    float strength = player.GetStat(STAT_STRENGTH);
    if (!std::isfinite(flat) || !std::isfinite(multiplier) || !std::isfinite(strength))
        return std::nullopt;
    float value = (flat + strength * 0.5f - 10) * multiplier;
    if (!std::isfinite(value))
        return std::nullopt;
    value = value < 0 ? 0 : value;
    if (static_cast<double>(value) > std::numeric_limits<std::uint32_t>::max())
        return std::nullopt;
    return player.GetShieldBlockValue();
}

PveCombatStatistics CaptureCombatStatistics(Player& player)
{
    PveCombatStatistics stats;
    static_assert(MAX_SPELL_SCHOOL == std::tuple_size_v<decltype(stats.SpellDamageBonus)>);
    static_assert(MAX_ATTACK == std::tuple_size_v<decltype(stats.Weapons)>);
    std::array minimum{UNIT_FIELD_MINDAMAGE, UNIT_FIELD_MINOFFHANDDAMAGE, UNIT_FIELD_MINRANGEDDAMAGE};
    std::array maximum{UNIT_FIELD_MAXDAMAGE, UNIT_FIELD_MAXOFFHANDDAMAGE, UNIT_FIELD_MAXRANGEDDAMAGE};
    std::array critical{PLAYER_CRIT_PERCENTAGE, PLAYER_OFFHAND_CRIT_PERCENTAGE, PLAYER_RANGED_CRIT_PERCENTAGE};
    std::array hit{player.m_modMeleeHitChance, player.m_modMeleeHitChance, player.m_modRangedHitChance};
    for (std::size_t index = 0; index < stats.Weapons.size(); ++index)
    {
        auto attack = static_cast<WeaponAttackType>(index);
        auto& weapon = stats.Weapons[index];
        auto attackPower = ObserveSupportNativeAttackPower(player, static_cast<std::uint8_t>(attack));
        if (!attackPower)
            return {};
        weapon.AttackPower = *attackPower;
        weapon.MinimumDamage = player.GetFloatValue(minimum[index]);
        weapon.MaximumDamage = player.GetFloatValue(maximum[index]);
        weapon.EffectiveIntervalMs = player.GetFloatValue(static_cast<uint16>(UNIT_FIELD_BASEATTACKTIME) + index);
        weapon.SpeedMultiplier = player.m_modAttackSpeedPct[index];
        weapon.CriticalChance = player.GetFloatValue(critical[index]);
        weapon.HitChance = hit[index];
        weapon.ExpertiseReduction = attack == RANGED_ATTACK ? 0.0f : player.GetExpertiseDodgeOrParryReduction(attack);
        // Native GetAttackTime reconstructs the base interval; the update field is the hasted period.
        // Check before its float-to-uint conversion so malformed native values cannot enter that cast.
        if (!weapon.IsFinite())
            return {};
        float base = weapon.EffectiveIntervalMs / weapon.SpeedMultiplier;
        if (!std::isfinite(base) || base < 0 || static_cast<double>(base) > std::numeric_limits<std::uint32_t>::max())
            return {};
        weapon.BaseIntervalMs = player.GetAttackTime(attack);
        if (auto interval = ObserveSupportAttackInterval(player, static_cast<std::uint8_t>(index)))
            weapon.NativeResetIntervalMs = interval->ResetIntervalMs;
        weapon.NativeDamageParts = CaptureWeaponDamageParts(player, attack);
    }
    static_assert(MAX_STATS == std::tuple_size_v<decltype(stats.Attributes)>);
    for (std::size_t stat = 0; stat < stats.Attributes.size(); ++stat)
        stats.Attributes[stat] = player.GetStat(static_cast<Stats>(stat));
    stats.ManaRegenPerSecond =
        player.GetFloatValue(UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + AsUnderlyingType(POWER_MANA));
    stats.ManaRegenInterruptedPerSecond =
        player.GetFloatValue(UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + AsUnderlyingType(POWER_MANA));
    stats.ManaRegenWorldMultiplier = sWorld->getRate(RATE_POWER_MANA);
    if (sWorld->getBoolConfig(CONFIG_LOW_LEVEL_REGEN_BOOST) && player.GetLevel() < 15)
        stats.ManaRegenWorldMultiplier *= 2.066f - player.GetLevel() * 0.066f;
    stats.RecentManaUse = player.IsUnderLastManaUseEffect();
    stats.ManaRegenPrevented = player.HasAuraTypeWithMiscvalue(SPELL_AURA_PREVENT_REGENERATE_POWER, POWER_MANA + 1);
    stats.SpellHitChance = player.m_modSpellHitChance;
    stats.CastTimeMultiplier = player.GetFloatValue(UNIT_MOD_CAST_SPEED);
    stats.DodgeChance = player.GetFloatValue(PLAYER_DODGE_PERCENTAGE);
    stats.ParryChance = player.GetFloatValue(PLAYER_PARRY_PERCENTAGE);
    stats.BlockChance = player.GetFloatValue(PLAYER_BLOCK_PERCENTAGE);
    for (std::size_t school = 0; school < stats.SpellCriticalChance.size(); ++school)
        stats.SpellCriticalChance[school] =
            player.GetFloatValue(static_cast<uint16>(PLAYER_SPELL_CRIT_PERCENTAGE1) + school);
    if (!stats.IsFinite())
        return {};
    auto block = ObserveNativeShieldBlockValue(player);
    if (!block)
        return {};
    stats.ShieldBlockValue = *block;
    for (std::size_t school = 0; school < stats.SpellDamageBonus.size(); ++school)
    {
        auto mask = static_cast<SpellSchoolMask>(1u << school);
        auto damage = ObserveSupportNativeDamagePower(player, static_cast<std::uint32_t>(mask));
        auto healing = ObserveSupportNativeHealingPower(player, static_cast<std::uint32_t>(mask));
        if (!damage || !healing)
            return {};
        stats.SpellDamageBonus[school] = *damage;
        stats.SpellHealingBonus[school] = *healing;
        stats.Resistances[school] = player.GetResistance(static_cast<SpellSchools>(school));
    }
    stats.Data = Readiness::Ready;
    return stats;
}

bool HasCombatResourceEffect(SpellInfo const& info)
{
    if (info.IsPassive())
        return false;
    return std::any_of(std::begin(info.Effects), std::end(info.Effects),
                       [](auto const& effect)
                       {
                           switch (effect.Effect)
                           {
                               case SPELL_EFFECT_SCHOOL_DAMAGE:
                               case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
                               case SPELL_EFFECT_WEAPON_DAMAGE:
                               case SPELL_EFFECT_WEAPON_PERCENT_DAMAGE:
                               case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                               case SPELL_EFFECT_HEAL:
                               case SPELL_EFFECT_HEAL_PCT:
                               case SPELL_EFFECT_HEAL_MAX_HEALTH:
                               case SPELL_EFFECT_ENERGIZE:
                               case SPELL_EFFECT_ENERGIZE_PCT:
                               case SPELL_EFFECT_HEALTH_LEECH:
                               case SPELL_EFFECT_POWER_DRAIN:
                               case SPELL_EFFECT_POWER_BURN:
                                   return true;
                               default:
                                   break;
                           }
                           switch (effect.ApplyAuraName)
                           {
                               case SPELL_AURA_PERIODIC_DAMAGE:
                               case SPELL_AURA_PERIODIC_DAMAGE_PERCENT:
                               case SPELL_AURA_PERIODIC_HEAL:
                               case SPELL_AURA_PERIODIC_ENERGIZE:
                               case SPELL_AURA_OBS_MOD_POWER:
                               case SPELL_AURA_OBS_MOD_HEALTH:
                               case SPELL_AURA_PERIODIC_LEECH:
                               case SPELL_AURA_PERIODIC_MANA_LEECH:
                               case SPELL_AURA_SCHOOL_ABSORB:
                               case SPELL_AURA_MANA_SHIELD:
                                   return effect.IsAura();
                               default:
                                   return false;
                           }
                       });
}

std::set<std::uint32_t> ObserveCombatSpellRoots(Player const& player, std::span<std::uint32_t const> requested)
{
    constexpr std::size_t MaximumGenericSpells = 64;
    constexpr std::size_t MaximumSpellbookEntries = 4096;
    if (requested.size() >= MaximumGenericSpells || player.GetSpellMap().size() > MaximumSpellbookEntries)
        return {};
    auto budget = MaximumGenericSpells - requested.size();
    std::set<std::uint32_t> roots;
    for (auto const& [id, state] : player.GetSpellMap())
    {
        auto const* info = state && player.HasActiveSpell(id) ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (!info || !HasCombatResourceEffect(*info))
            continue;
        auto const* root = info->GetFirstRankSpell();
        if (!root || SupportResourceForSpell(root->Id) ||
            std::find(requested.begin(), requested.end(), root->Id) != requested.end())
            continue;
        roots.insert(root->Id);
        if (roots.size() > budget)
            roots.erase(std::prev(roots.end()));
    }
    return roots;  // A bounded observation subset, not a complete repertoire or role-capacity proof.
}

std::uint32_t KnownRank(Player const& player, std::uint32_t requested)
{
    auto const* info = sSpellMgr->GetSpellInfo(requested);
    SpellInfo const* result = nullptr;
    for (info = info ? info->GetFirstRankSpell() : nullptr; info; info = info->GetNextRankSpell())
        if (player.HasActiveSpell(info->Id) && (!result || info->GetRank() > result->GetRank()))
            result = info;
    return result ? result->Id : 0;
}

PveSpellFact CaptureSpell(Player& player, AbilityFamily family, std::uint32_t requested, std::uint32_t learned)
{
    PveSpellFact fact;
    fact.Family = family;
    fact.RequestedSpell = requested;
    fact.LearnedSpell = learned;
    if (!sSpellMgr->GetSpellInfo(requested))
        return fact;
    fact.Knowledge = learned ? Readiness::Ready : Readiness::NotReady;
    if (auto const* info = sSpellMgr->GetSpellInfo(learned))
    {
        fact.CooldownRemaining = ObserveSupportCooldown(player, *info);
        auto school = ObserveSupportSchoolAvailability(player, *info);
        fact.SchoolAvailability = !school ? Readiness::Unknown : *school ? Readiness::Ready : Readiness::NotReady;
        fact.CastTime = PreviewSupportCastTime(player, *info);
        auto items = ObserveSupportItems(player, *info);
        fact.Reagents = items.Reagents ? Readiness::Ready : Readiness::NotReady;
        fact.Equipment = !items.Equipment   ? Readiness::Unknown
                         : *items.Equipment ? Readiness::Ready
                                            : Readiness::NotReady;
        fact.Tools = items.Totems && items.TotemCategories ? Readiness::Ready : Readiness::NotReady;
        fact.Power = ForecastSupportPower(player, *info);
        fact.PowerWithoutDiscounts = ForecastSupportPowerWithoutDiscounts(player, *info);
        fact.Timing = ForecastSupportBudget(player, *info);
        fact.CastStartDelay = ObserveSupportCastStartDelay(player, *info);
        fact.AuraPowerRate = ObserveSupportAuraPowerRate(player, *info);
        fact.Scaling = ObserveSupportSpellScalingInput(player, *info);
        fact.SelfDirectHealingPercentDone = ObserveSupportHealingPercentDone(player, player, *info);
        fact.SelfPeriodicHealingPercentDone = ObserveSupportHealingPercentDone(player, player, *info, true);
        for (std::uint8_t index = 0; index < fact.Effects.size(); ++index)
        {
            fact.Effects[index] = ObserveSupportEffectBaseRange(player, *info, index);
            fact.SelfDirectHealStage[index] = ObserveSupportDirectHealStage(player, player, *info, index);
            if (fact.SelfDirectHealStage[index])
                fact.SelfDirectHealTakenStage[index] =
                    ObserveSupportDirectHealTakenStage(player, player, *info, *fact.SelfDirectHealStage[index]);
            if (fact.SelfDirectHealTakenStage[index])
                fact.SelfIfCriticalHealStage[index] =
                    ObserveSupportCriticalHealStage(player, *info, *fact.SelfDirectHealTakenStage[index]);
        }
        auto form = ObserveSupportForm(player, *info);
        fact.Form = !form ? Readiness::Unknown : *form ? Readiness::Ready : Readiness::NotReady;
    }
    return fact;
}
}  // namespace

PveActorIdentity CapturePveActor(Player const* player, PlayerbotAI* ai)
{
    if (!player || !player->GetSession() || (ai && ai->GetBot() != player))
        return {};
    auto origin = player->GetSession()->GetSessionOrigin();
    if (origin != SessionOrigin::HumanClient && origin != SessionOrigin::Headless)
        return {};
    bool human = origin == SessionOrigin::HumanClient;
    return {player->GetGUID().GetRawValue(), player->GetSession()->GetSessionEpoch(),
            human || !ai ? 0 : ai->GetInstanceEpoch(), human};
}

Role CapturePveCandidateRole(Player& player)
{
    bool active = false;
    for (auto const& [spellId, talent] : player.GetTalentMap())
    {
        if (!talent || talent->State == PLAYERSPELL_REMOVED || !(talent->specMask & player.GetActiveSpecMask()))
            continue;
        if (!CaptureTalentFact(spellId, talent->talentID))
            return Role::Unknown;
        active = true;
    }
    return active ? NativeCandidateRole(player) : Role::Unknown;
}

// Unit::MeleeSpellMissChance increases the PvE penalty above ten missing
// skill points. Compare with the actor's own level before target modifiers.
// Equipment proficiency alone does not establish a trained weapon.
bool HasPveWarriorTankSkill(Player& player)
{
    auto* weapon = player.GetWeaponForAttack(BASE_ATTACK, true);
    if (!weapon || player.getClass() != CLASS_WARRIOR)
        return false;
    auto skill = weapon->GetSkill();
    return skill && player.HasSkill(skill) && player.GetSkillValue(skill) + 10u >= player.GetMaxSkillValueForLevel();
}

Readiness CapturePveFormationAvailability(Player& player, PlayerbotAI* ai)
{
    auto actor = CapturePveActor(&player, ai);
    if (!actor.IsValid() || actor.Human || !ai || ai->GetBot() != &player || !player.IsInWorld() ||
        player.IsDuringRemoveFromWorld() || player.IsBeingTeleported() || player.GetSession()->IsLoggingOut() ||
        !player.IsAlive() || player.HasPlayerFlag(PLAYER_FLAGS_GHOST) || player.IsInCombat() || player.IsInFlight() ||
        player.GetTransport() || player.GetVehicleBase() || player.GetCharmerGUID() || player.GetCharmGUID() ||
        player.GetGroup() || player.GetGroupInvite() || player.GetTradeData() || player.InBattleground() ||
        player.InBattlegroundQueue() || player.isResurrectRequested() || ai->GetMaster() ||
        ai->GetSupportState().IsPaused() || PlayerbotAdmin::IsBlocked(player.GetGUID()) ||
        PlayerbotAdmin::IsHeld(player.GetGUID()) || PlayerbotAdmin::IsSaving(player.GetGUID()))
        return Readiness::NotReady;
    auto* map = player.FindMap();
    if (!map || !map->GetEntry())
        return Readiness::Unknown;
    return map->IsDungeon() || map->IsBattlegroundOrArena() || map->GetInstanceId() ? Readiness::NotReady
                                                                                    : Readiness::Ready;
}

PveReadinessSnapshot CapturePveReadiness(Player& player, PlayerbotAI* ai, PveReadinessTicket ticket)
{
    PveReadinessSnapshot snapshot;
    if (!ticket.Actor.IsValid() || ticket.Actor != CapturePveActor(&player, ai) || !ticket.Query.IsValid())
        return snapshot;
    snapshot.Ticket = std::move(ticket);
    snapshot.MapId = player.GetMapId();
    snapshot.InstanceId = player.GetInstanceId();
    snapshot.Difficulty = player.GetMap() ? player.GetMap()->GetDifficulty() : 0;
    snapshot.PhaseMask = player.GetPhaseMask();
    if (auto* map = player.GetMap() ? player.GetMap()->ToInstanceMap() : nullptr)
        if (auto* instance = map->GetInstanceScript())
            snapshot.Content = CapturePveContent(*instance);
    snapshot.Level = player.GetLevel();
    snapshot.Class = player.getClass();
    snapshot.Race = player.getRace();
    snapshot.ActiveSpec = player.GetActiveSpec();
    snapshot.SpecCount = player.GetSpecsCount();
    snapshot.Form = player.GetShapeshiftForm();
    snapshot.PetGuid = player.GetPetGUID().GetRawValue();
    snapshot.CharmerGuid = player.GetCharmerGUID().GetRawValue();
    if (auto* vehicle = player.GetVehicleBase())
        snapshot.VehicleGuid = vehicle->GetGUID().GetRawValue();
    snapshot.Alive = player.IsAlive();
    snapshot.Ghost = player.HasPlayerFlag(PLAYER_FLAGS_GHOST);
    snapshot.InCombat = player.IsInCombat();
    snapshot.OnTaxi = player.IsInFlight();
    snapshot.FormationAvailability = CapturePveFormationAvailability(player, ai);
    snapshot.NativeBlocked = PlayerbotAdmin::IsBlocked(player.GetGUID()) || PlayerbotAdmin::IsSaving(player.GetGUID());
    snapshot.Health = player.GetHealth();
    snapshot.MaximumHealth = player.GetMaxHealth();
    snapshot.Mana = player.GetPower(POWER_MANA);
    snapshot.MaximumMana = player.GetMaxPower(POWER_MANA);
    snapshot.PendingCastMana = ObserveSupportPendingCastMana(player);
    snapshot.Armor = player.GetArmor();
    snapshot.DefenseSkill = player.GetDefenseSkillValue();
    snapshot.Combat = CaptureCombatStatistics(player);
    snapshot.FreeTalentPoints = player.GetFreeTalentPoints();
    if (auto* group = player.GetGroup())
    {
        snapshot.GroupGuid = group->GetGUID().GetRawValue();
        snapshot.Subgroup = player.GetSubGroup();
    }
    if (ai && !snapshot.Ticket.Actor.Human)
    {
        snapshot.Authority = ai->GetSupportState().CapturePveAuthority();
        snapshot.ControlAuthority = ai->GetSupportState().CaptureControlAuthority();
        auto const& state = ai->GetSupportState();
        snapshot.AiControlEpoch = state.ControlEpoch();
        snapshot.AiSpatialEpoch = state.SpatialEpoch();
        snapshot.ControllerGuid = state.ControllerGuid();
        snapshot.ControllerSessionEpoch = state.ControllerSessionEpoch();
        snapshot.Paused = state.IsPaused();
        auto strategies = ai->GetStrategies(BOT_STATE_COMBAT);
        if (ValidPveCombatStrategyNameData(strategies))
        {
            std::sort(strategies.begin(), strategies.end());
            if (ValidPveCombatStrategyNames(strategies))
            {
                snapshot.CombatStrategies = std::move(strategies);
                snapshot.CombatStrategyData = Readiness::Ready;
            }
        }
        for (auto mask :
             {STRATEGY_TYPE_TANK, STRATEGY_TYPE_HEAL, STRATEGY_TYPE_DPS, STRATEGY_TYPE_RANGED, STRATEGY_TYPE_MELEE})
            if (ai->ContainsStrategy(mask, BOT_STATE_COMBAT))
                snapshot.AiRoleMask |= mask;
    }
    snapshot.TalentData = Readiness::Ready;
    std::map<std::uint32_t, PveTalentFact> talents;
    for (auto const& [spellId, talent] : player.GetTalentMap())
    {
        if (!talent || talent->State == PLAYERSPELL_REMOVED || !(talent->specMask & player.GetActiveSpecMask()))
            continue;
        auto observed = CaptureTalentFact(spellId, talent->talentID);
        if (!observed)
        {
            snapshot.TalentData = Readiness::Unknown;
            continue;
        }
        auto& fact = talents[talent->talentID];
        if (observed->Points > fact.Points)
            fact = *observed;
    }
    for (auto const& [id, fact] : talents)
    {
        snapshot.Talents.push_back(fact);
        snapshot.ActiveTalentPoints += fact.Points;
    }
    // Read native talents/form on the actor's map thread, never from the world-side organizer.
    // Requiring actual talent points avoids the classifier's level/no-talents default build.
    if (snapshot.TalentData == Readiness::Ready && snapshot.ActiveTalentPoints)
        snapshot.CandidateRole = NativeCandidateRole(player);
    if (snapshot.FormationAvailability == Readiness::Ready && snapshot.CandidateRole == Role::Tank &&
        player.getClass() == CLASS_WARRIOR && !HasPveWarriorTankSkill(player))
        snapshot.FormationAvailability = Readiness::NotReady;
    static_assert(std::tuple_size_v<decltype(snapshot.Glyphs)> == MAX_GLYPH_SLOT_INDEX);
    for (std::uint8_t slot = 0; slot < MAX_GLYPH_SLOT_INDEX; ++slot)
        snapshot.Glyphs[slot] = player.GetGlyph(slot);
    static_assert(std::tuple_size_v<decltype(snapshot.Equipment)> == EQUIPMENT_SLOT_END);
    for (std::uint8_t slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
    {
        auto* item = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!item)
            continue;
        auto& fact = snapshot.Equipment[slot];
        fact.Guid = item->GetGUID().GetRawValue();
        fact.Entry = item->GetEntry();
        fact.Durability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        fact.MaximumDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        static_assert(std::tuple_size_v<decltype(fact.Enchantments)> == MAX_ENCHANTMENT_SLOT);
        for (std::uint8_t enchantment = 0; enchantment < MAX_ENCHANTMENT_SLOT; ++enchantment)
            fact.Enchantments[enchantment] = item->GetEnchantmentId(static_cast<EnchantmentSlot>(enchantment));
        if (auto const* itemTemplate = item->GetTemplate())
        {
            fact.TemplateKnown = true;
            fact.ItemLevel = itemTemplate->ItemLevel;
            fact.InventoryType = itemTemplate->InventoryType;
            fact.Class = itemTemplate->Class;
            fact.Subclass = itemTemplate->SubClass;
            if (item->GetOwnerGUID() == player.GetGUID() && item->IsEquipped() && item->GetSlot() == slot &&
                item->GetBagSlot() == INVENTORY_SLOT_BAG_0)
                fact.NativeUseError = static_cast<std::uint32_t>(player.CanUseItem(item));
        }
    }
    for (auto const& definition : SupportAbilityDefinitions)
        snapshot.Spells.push_back(CaptureSpell(player, definition.Family, definition.CanonicalSpell,
                                               KnownSupportSpell(player, definition.Family)));
    for (auto spellId : snapshot.Ticket.Query.Spells)
        snapshot.Spells.push_back(CaptureSpell(player, AbilityFamily::Unknown, spellId, KnownRank(player, spellId)));
    for (auto root : ObserveCombatSpellRoots(player, snapshot.Ticket.Query.Spells))
        snapshot.Spells.push_back(CaptureSpell(player, AbilityFamily::Unknown, root, KnownRank(player, root)));
    for (auto itemId : snapshot.Ticket.Query.Items)
        snapshot.Items.emplace_back(itemId, player.GetItemCount(itemId, false));
    return snapshot;
}

void PublishRequestedPveReadiness(Player* player)
{
    auto& store = PveReadinessStore::Instance();
    if (!store.HasRequests() || !sPlayerbotAIConfig.Enabled || !sPlayerbotAIConfig.GroupSupportEnabled || !player ||
        !player->GetSession() || !player->IsInWorld() || player->IsBeingTeleported() ||
        player->IsDuringRemoveFromWorld() || player->GetSession()->IsLoggingOut())
        return;
    auto now = MonotonicNow();
    if (!store.MayObserve(player->GetGUID().GetRawValue(), now))
        return;
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    auto actor = CapturePveActor(player, ai);
    if (store.VitalStateChanged(actor, player->IsAlive(), player->HasPlayerFlag(PLAYER_FLAGS_GHOST),
                                player->IsInCombat()))
    {
        if (ai)
            ai->GetSupportState().RevokePveAuthority();
        store.MarkDirty(player->GetGUID().GetRawValue());
    }
    if (!store.MaySample(player->GetGUID().GetRawValue(), now))
        return;
    if (ai)
        SupportExecutionPolicy::Refresh(*ai);
    if (auto ticket = store.Begin(actor, now))
    {
        auto snapshot = CapturePveReadiness(*player, ai, std::move(*ticket));
        // Geometry is map-owned. Publish the exact same ticket only if the readiness store accepted it.
        auto approach = ObservePveRaidApproach(*player, snapshot);
        if (store.Publish(std::move(snapshot), MonotonicNow()) && approach)
            PveRaidApproachStore::Instance().Publish(std::move(*approach), MonotonicNow());
    }
}
}  // namespace PlayerbotPve

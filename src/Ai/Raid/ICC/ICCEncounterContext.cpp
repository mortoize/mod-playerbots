/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ICCEncounterContext.h"

#include <algorithm>
#include <list>

#include "AiObjectContext.h"
#include "Creature.h"
#include "EncounterTank.h"
#include "GameTime.h"
#include "Group.h"
#include "ICCActions.h"
#include "ICCScripts.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccLichKingPolicy.h"
#include "IccReaperWindow.h"
#include "IccValithriaPolicy.h"
#include "IccValithriaRuntime.h"
#include "InstanceScript.h"
#include "Item.h"
#include "Log.h"
#include "Map.h"
#include "NativeMapParty.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "PveRunActionGuard.h"
#include "SpellAuras.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SupportCapability.h"
#include "Timer.h"
#include "Transport.h"
#include "WorldSession.h"

char const* IccBombSpell(Player const& player)
{
    char const* spell = nullptr;
    switch (player.getClass())
    {
        case CLASS_HUNTER:
            spell = "auto shot";
            break;
        case CLASS_MAGE:
            spell = "frostbolt";
            break;
        case CLASS_WARLOCK:
            spell = "shadow bolt";
            break;
        case CLASS_DRUID:
            spell = "wrath";
            break;
        case CLASS_SHAMAN:
            spell = "lightning bolt";
            break;
        case CLASS_PRIEST:
            spell = "smite";
            break;
        default:
            return nullptr;
    }

    return spell;
}

namespace
{
constexpr uint32 bpcCacheMs = 200;
constexpr float bpcFloorZ = 361.18222f;
constexpr float vortexSpacing = 13.0f;

bool IsMemberHere(Player* member, Player* bot)
{
    return member && member->IsInWorld() && member->IsAlive() && member->GetMap() == bot->GetMap();
}

bool FreePrinceTank(Player* player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(player);
    return ai && EncounterHelpers::IsFreeEncounterTank(player) && !player->GetSession()->IsLoggingOut() &&
           !PlayerbotPve::HasPveAutomaticRunHold(*ai);
}

IccBpcPolicy::PrinceTanks ObservePrinceTanks(Player* bot, Creature& keleseth, Creature& taldaram,
                                             IccBpcPolicy::PrinceTanks previous)
{
    auto roster = EncounterHelpers::CurrentNativeTankSource(bot);
    if (!roster || roster->Main.IsEmpty())
        return {};
    std::set<std::uint64_t> free;
    std::uint64_t kelesethHolder = 0, taldaramHolder = 0;
    for (auto const& slot : roster->Members)
    {
        auto* member = slot.Actor;
        if (!member->IsAlive() || member->GetSession()->IsLoggingOut() || !member->InSamePhase(&keleseth) ||
            !member->InSamePhase(&taldaram))
            continue;
        auto const guid = member->GetGUID().GetRawValue();
        bool const tank = PlayerbotAI::IsTank(member);
        if (tank && FreePrinceTank(member))
            free.insert(guid);
        // Preserve the existing ranged human Keleseth tank exception.
        if (member == keleseth.GetVictim() &&
            (tank || member->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient))
            kelesethHolder = guid;
        if (tank && member == taldaram.GetVictim())
            taldaramHolder = guid;
    }
    return IccBpcPolicy::AssignPrinces(roster->Main.GetRawValue(), std::move(free), kelesethHolder, taldaramHolder,
                                       previous);
}

std::shared_ptr<IccBpcGroupState const> GetGroupState(Player* bot, Group* group)
{
    auto& cache = IcecrownHelpers::IccState(bot->GetInstanceId()).bpcGroups;
    uint32 const now = getMSTime();
    auto const cached = cache.find(group->GetGUID());
    if (cached != cache.end() && getMSTimeDiff(cached->second->EvaluatedMs, now) < bpcCacheMs)
        return cached->second;

    auto state = std::make_shared<IccBpcGroupState>();
    state->EvaluatedMs = now;
    auto const previous = cached != cache.end() ? cached->second : nullptr;
    Creature* keleseth = IccGetPrince(bot, ICC_GUID_KELESETH);
    Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    Creature* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
    if (!keleseth || !taldaram || !valanar)
        return nullptr;

    state->Keleseth = keleseth->GetGUID();
    state->Taldaram = taldaram->GetGUID();
    state->Valanar = valanar->GetGUID();
    state->Raid = group->GetGUID();
    auto const owners =
        ObservePrinceTanks(bot, *keleseth, *taldaram, previous ? previous->Tanks() : IccBpcPolicy::PrinceTanks{});
    state->MainTank = ObjectGuid(owners.Main);
    state->KelesethTank = ObjectGuid(owners.Keleseth);
    state->TaldaramTank = ObjectGuid(owners.Taldaram);
    state->EmpoweredVortex = valanar->HasUnitState(UNIT_STATE_CASTING) &&
                             (valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX1) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX2) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX3) ||
                              valanar->FindCurrentSpellBySpellId(SPELL_EMPOWERED_SHOCK_VORTEX4));

    std::vector<IccBpcPolicy::Ranged> ranged;
    std::vector<Player*> rangedMembers;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!IsMemberHere(member, bot) || member->GetGUID() == state->MainTank ||
            member->GetGUID() == state->KelesethTank || member->GetGUID() == state->TaldaramTank)
            continue;

        auto* shooter = GET_PLAYERBOT_AI(member);
        if (!shooter || !PlayerbotAI::IsRangedDps(member) || member->IsFalling() || member->IsCrowdControlled() ||
            member->HasUnitFlag(UNIT_FLAG_SILENCED) || !member->InSamePhase(valanar) ||
            shooter->GetSupportState().IsPaused())
            continue;
        auto const* name = IccBombSpell(*member);
        auto* value = name ? shooter->GetAiObjectContext()->GetValue<uint32>("spell id", name) : nullptr;
        auto const* info = value ? sSpellMgr->GetSpellInfo(value->Get()) : nullptr;
        if (!info || !member->HasActiveSpell(info->Id))
            continue;

        Aura* prison = GET_PLAYERBOT_AI(member)->GetAura("Shadow Prison", member, false, true);
        if (prison && prison->GetStackAmount() > 18)
            continue;

        unsigned const priority = member->getClass() == CLASS_HUNTER ? 0 : member->getClass() == CLASS_DRUID ? 1 : 2;
        ranged.push_back({member->GetGUID().GetRawValue(), member->GetPositionX(), member->GetPositionY(),
                          member->GetPositionZ(), priority, info->GetMinRange(false), info->GetMaxRange(false)});
        rangedMembers.push_back(member);
    }

    std::list<Creature*> creatures;
    valanar->GetCreatureListWithEntryInGrid(
        creatures,
        std::vector<uint32>{NPC_DARK_NUCLEUS, NPC_SHOCK_VORTEX, NPC_BALL_OF_FLAME, NPC_BALL_OF_INFERNO_FLAME,
                            NPC_KINETIC_BOMB1, NPC_KINETIC_BOMB2, NPC_KINETIC_BOMB3, NPC_KINETIC_BOMB4},
        120.0f);
    std::vector<IccBpcPolicy::Bomb> bombs;
    IccBpcPolicy::BlockedLines blocked;
    for (Creature* creature : creatures)
    {
        if (!creature->IsAlive() || !creature->IsInWorld())
            continue;

        switch (creature->GetEntry())
        {
            case NPC_DARK_NUCLEUS:
                state->Nuclei.push_back(creature->GetGUID());
                break;
            case NPC_SHOCK_VORTEX:
                state->Vortices.push_back(creature->GetGUID());
                break;
            case NPC_BALL_OF_FLAME:
                state->Flames.push_back(creature->GetGUID());
                break;
            case NPC_BALL_OF_INFERNO_FLAME:
                state->Infernos.push_back(creature->GetGUID());
                break;
            default:
                state->AllBombs.push_back(creature->GetGUID());
                if (!creature->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
                {
                    bombs.push_back({creature->GetGUID().GetRawValue(), creature->GetPositionX(),
                                     creature->GetPositionY(), creature->GetPositionZ()});
                    for (Player* member : rangedMembers)
                        if (member->GetExactDist(creature) <= 80.0f && !member->IsWithinLOSInMap(creature))
                            blocked.emplace(creature->GetGUID().GetRawValue(), member->GetGUID().GetRawValue());
                }
                break;
        }
    }

    state->Bombs =
        IccBpcPolicy::AssignBombs(bombs, ranged, previous ? previous->Bombs : IccBpcPolicy::Assignments{}, blocked);
    if (!previous || previous->Tanks() != state->Tanks() || previous->Bombs != state->Bombs)
    {
        LOG_DEBUG("playerbots",
                  "[ICC BPC] unix={} tms={} map={} instance={} difficulty={} group={} MT={} Keleseth={} Taldaram={} "
                  "bombAssignments={}",
                  GameTime::GetGameTime().count(), now, ICC_MAP_ID, bot->GetInstanceId(),
                  uint32(bot->GetMap()->GetDifficulty()), group->GetGUID().ToString(), state->MainTank.ToString(),
                  state->KelesethTank.ToString(), state->TaldaramTank.ToString(), state->Bombs.size());
        for (auto const& [bomb, owner] : state->Bombs)
            LOG_DEBUG("playerbots", "[ICC BPC] unix={} tms={} instance={} bomb={} owner={}",
                      GameTime::GetGameTime().count(), now, bot->GetInstanceId(), bomb, owner);
    }
    std::erase_if(
        cache, [now](auto const& entry) { return getMSTimeDiff(entry.second->EvaluatedMs, now) > ICC_RESET_GRACE_MS; });
    cache[group->GetGUID()] = state;
    return state;
}
}  // namespace

Creature* IccGetPrince(Player* bot, uint32 data)
{
    if (!bot || bot->GetMapId() != ICC_MAP_ID)
        return nullptr;

    InstanceScript* instance = bot->GetInstanceScript();
    return instance ? instance->GetCreature(data) : nullptr;
}

bool IccBpcCanTank(Player* bot, IccBpcGroupState const& state)
{
    if (!bot || !bot->IsInWorld() || !bot->GetGroup() || bot->GetGroup()->GetGUID() != state.Raid ||
        !bot->GetInstanceScript() || bot->GetInstanceScript()->GetBossState(ICC_BOSS_BLOOD_PRINCES) != IN_PROGRESS ||
        !FreePrinceTank(bot))
        return false;
    auto* keleseth = IccGetPrince(bot, ICC_GUID_KELESETH);
    auto* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    auto* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
    if (!keleseth || !taldaram || !valanar || !keleseth->IsAlive() || !taldaram->IsAlive() || !valanar->IsAlive() ||
        keleseth->GetGUID() != state.Keleseth || taldaram->GetGUID() != state.Taldaram ||
        valanar->GetGUID() != state.Valanar || !bot->InSamePhase(valanar))
        return false;
    auto const guid = bot->GetGUID();
    return (guid == state.MainTank || guid == state.KelesethTank || guid == state.TaldaramTank) &&
           ObservePrinceTanks(bot, *keleseth, *taldaram, state.Tanks()) == state.Tanks();
}

IccBpcBotState IccCalculateBpcState(PlayerbotAI* botAI)
{
    IccBpcBotState state;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID || !bot->GetGroup())
        return state;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(ICC_BOSS_BLOOD_PRINCES) != IN_PROGRESS)
        return state;

    state.Group = GetGroupState(bot, bot->GetGroup());
    if (!state.Group)
        return state;

    state.MainTank = state.Group->MainTank == bot->GetGUID();
    state.KelesethTank = state.Group->KelesethTank == bot->GetGUID();
    state.TaldaramTank = state.Group->TaldaramTank == bot->GetGUID();
    if (state.MainTank)
    {
        Creature* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
        Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
        for (ObjectGuid const& guid : state.Group->Nuclei)
            if (Unit* nucleus = botAI->GetUnit(guid))
                if (bot->GetExactDist2d(nucleus) < 30.0f || (valanar && valanar->GetExactDist2d(nucleus) < 30.0f) ||
                    (taldaram && taldaram->GetExactDist2d(nucleus) < 30.0f))
                    state.NucleusNearMainTank = true;
    }
    for (auto const& [bombGuid, ownerGuid] : state.Group->Bombs)
        if (ownerGuid == bot->GetGUID().GetRawValue())
            if (Unit* bomb = botAI->GetUnit(ObjectGuid(bombGuid)))
                if (bomb->IsAlive() && bomb->GetPositionZ() - bpcFloorZ <= 35.0f)
                    state.Bomb = bomb->GetGUID();

    for (ObjectGuid const& guid : state.Group->Vortices)
        if (Unit* vortex = botAI->GetUnit(guid))
            if (vortex->IsAlive() && bot->GetExactDist2d(vortex) < vortexSpacing)
                state.AvoidVortex = true;

    if (state.Group->EmpoweredVortex && !state.TankDuty())
        for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (IsMemberHere(member, bot) && member != bot && bot->GetExactDist2d(member) < vortexSpacing)
                state.Spread = true;
        }

    for (ObjectGuid const& guid : state.Group->Flames)
        if (Unit* flame = botAI->GetUnit(guid))
            if (flame->GetVictim() == bot)
                state.FlameTarget = true;

    Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    for (ObjectGuid const& guid : state.Group->Infernos)
        if (Unit* flame = botAI->GetUnit(guid))
        {
            if (flame->GetVictim() == bot)
                state.FlameTarget = true;
            else if (!state.TankDuty() && state.Bomb.IsEmpty() && bot->getClass() != CLASS_HUNTER && taldaram &&
                     flame->GetExactDist2d(taldaram) > 2.0f && flame->GetExactDist2d(taldaram) <= 10.0f)
                state.FlameSoak = true;
        }

    return state;
}

IccGunshipState IccCalculateGunshipState(PlayerbotAI* botAI)
{
    IccGunshipState state;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID)
        return state;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance)
        return state;

    EncounterState const encounter = instance->GetBossState(ICC_BOSS_GUNSHIP);
    if (encounter == DONE)
        return state;

    state.InProgress = encounter == IN_PROGRESS;
    Item* pack = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BODY);
    state.Equipped = pack && pack->GetEntry() == ITEM_GOBLIN_ROCKET_PACK;
    Unit* vehicle = bot->GetVehicleBase();
    state.InCannon =
        state.InProgress && vehicle && (vehicle->GetEntry() == NPC_CANNONA || vehicle->GetEntry() == NPC_CANNONH);
    if (!bot->GetTransport())
        return state;

    std::list<Creature*> candidates;
    bot->GetCreatureListWithEntryInGrid(candidates, std::vector<uint32>{NPC_ZAFOD_BOOMBOX, NPC_CANNONA, NPC_CANNONH},
                                        150.0f);
    Creature* nearest = nullptr;
    for (Creature* candidate : candidates)
    {
        if (!candidate->IsAlive() || candidate->GetTransport() != bot->GetTransport() || !candidate->IsFriendlyTo(bot))
            continue;

        if (candidate->GetEntry() == NPC_ZAFOD_BOOMBOX)
        {
            if (!nearest || bot->GetExactDist(candidate) < bot->GetExactDist(nearest))
                nearest = candidate;
        }
        else if (state.Equipped && !vehicle && PlayerbotAI::IsDps(bot) && !candidate->HasAura(SPELL_BELOW_ZERO))
            state.CannonReady = true;
    }

    if (nearest && !state.Equipped && !bot->IsInCombat())
    {
        state.Zafod = nearest->GetGUID();
        state.Prepare = true;
    }

    return state;
}

namespace
{
// Same roots as ICCActionContext's direct Valithria heals. Never count an
// inexpensive lower rank when the action resolves a higher learned rank.
uint32 ValithriaDirectHeal(Player& member)
{
    uint32 id = 0;
    switch (member.getClass())
    {
        case CLASS_DRUID:
            id = member.HasActiveSpell(50464) ? 50464 : 5185;
            break;
        case CLASS_SHAMAN:
            id = 331;
            break;
        case CLASS_PRIEST:
            id = 2060;
            break;
        case CLASS_PALADIN:
            id = 635;
            break;
        default:
            return 0;
    }
    uint32 known = 0;
    for (; id; id = sSpellMgr->GetNextSpellInChain(id))
        if (member.HasActiveSpell(id))
            known = id;
    return known;
}

bool KitingValithriaZombie(Player& healer)
{
    // Unit::Attack / AttackStop update getAttackers together with GetVictim.
    // IccValithriaDreamCloudMultiplier permits only kiting and instant self-casts here.
    for (auto* attacker : healer.getAttackers())
        if (attacker && attacker->IsCreature() && attacker->GetEntry() == NPC_BLISTERING_ZOMBIE &&
            attacker->IsAlive() && attacker->GetVictim() == &healer && healer.IsWithinDistInMap(attacker, 100.0f))
            return true;
    return false;
}

struct ValithriaTanks
{
    std::vector<Player*> Members;

    std::uint32_t Required() const
    {
        // ObserveCurrentMapParty below enforces at most 25 local group members.
        return (std::uint32_t{1} << Members.size()) - 1;
    }

    std::uint32_t Reach(Player& healer) const
    {
        using namespace PlayerbotPve;
        auto id = ValithriaDirectHeal(healer);
        auto const* info = id ? sSpellMgr->GetSpellInfo(id) : nullptr;
        if (!info || Members.empty() || !info->HasEffect(SPELL_EFFECT_HEAL) || !info->IsPositive() ||
            healer.GetSpellHistory()->HasCooldown(id) || !ObserveSupportItems(healer, *info).IsReady() ||
            !ObserveSupportForm(healer, *info).value_or(false) ||
            !ObserveSupportSchoolAvailability(healer, *info).value_or(false))
            return 0;

        // Coverage is for the next ordinary heal after current cast/GCD, not an instant cast guarantee.
        auto power = ForecastSupportPowerWithoutDiscounts(healer, *info);
        if (!power || power->Type != POWER_MANA || !power->IsAffordable() ||
            !IccValithriaPolicy::CanFundNextHeal(power->Current, ObserveSupportPendingCastMana(healer),
                                                 power->CostUpperBound))
            return 0;

        std::uint32_t mask = 0;
        for (std::size_t index = 0; index < Members.size(); ++index)
        {
            auto* tank = Members[index];
            auto range = ObserveSupportSpellMaximumRange(healer, *tank, *info);
            if (range && healer.GetExactDist(tank) <= *range && healer.IsFriendlyTo(tank) &&
                !tank->IsImmunedToSpell(info, &healer) && healer.IsWithinLOSInMap(tank))
                mask |= std::uint32_t{1} << index;
        }
        return mask;
    }
};

ValithriaTanks ObserveValithriaTanks(Player& observer, Creature& dragon)
{
    ValithriaTanks result;
    if (auto party = EncounterHelpers::ObserveCurrentMapParty(&observer, 25))
        for (auto* member : *party)
            if (member->IsAlive() && member->InSamePhase(&dragon) && !member->HasAura(SPELL_DREAM_STATE) &&
                member->GetExactDist(&dragon) < 100.0f && PlayerbotAI::IsTank(member))
                result.Members.push_back(member);
    return result;
}

bool ValithriaHealerReady(Player& member, Creature& dragon)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&member);
    auto guid = member.GetGUID();
    return member.GetSession() && member.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && ai &&
           !ai->GetSupportState().IsPaused() && !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() &&
           !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid) &&
           !member.IsDuringRemoveFromWorld() && !member.IsBeingTeleported() && member.IsAlive() &&
           !member.GetVehicle() && !member.GetCharmerGUID() && !member.HasAura(SPELL_DREAM_STATE) &&
           member.InSamePhase(&dragon) && member.IsFriendlyTo(&dragon) && member.GetExactDist(&dragon) < 70.0f &&
           !member.HasUnitState(UNIT_STATE_LOST_CONTROL) && !member.HasAuraType(SPELL_AURA_MOD_SILENCE) &&
           !member.HealthBelowPct(50) && member.GetPower(POWER_MANA) > member.GetMaxPower(POWER_MANA) / 20 &&
           PlayerbotAI::IsHeal(&member) && !member.GetSession()->IsLoggingOut() && !KitingValithriaZombie(member) &&
           ValithriaDirectHeal(member) != 0;
}

IccValithriaPolicy::RaidPressure ObserveValithriaRaid(Group& group, Creature& dragon)
{
    IccValithriaPolicy::RaidPressure pressure;
    for (GroupReference* ref = group.GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (member && member->IsAlive() && member->IsInWorld() && member->GetMap() == dragon.GetMap() &&
            !member->IsBeingTeleported() && !member->HasAura(SPELL_DREAM_STATE) && member->InSamePhase(&dragon) &&
            member->GetExactDist(&dragon) < 100.0f)
            pressure.Observe(PlayerbotAI::IsTank(member), member->GetHealthPct());
    }
    return pressure;
}

bool ValithriaHumanClaim(Creature& portal)
{
    for (auto const& ref : portal.GetMap()->GetPlayers())
    {
        auto* player = ref.GetSource();
        if (!player || !player->GetSession() ||
            player->GetSession()->GetSessionOrigin() != SessionOrigin::HumanClient || !player->IsAlive() ||
            !player->IsInWorld() || player->IsBeingTeleported() || !player->InSamePhase(&portal) ||
            player->HasAura(SPELL_DREAM_STATE))
            continue;

        bool selected = player->GetTarget() == portal.GetGUID();
        auto* preview = player->GetTarget().IsCreature() ? portal.GetMap()->GetCreature(player->GetTarget()) : nullptr;
        if (preview &&
            (preview->GetEntry() == NPC_DREAM_PORTAL_PRE_EFFECT ||
             preview->GetEntry() == NPC_NIGHTMARE_PORTAL_PRE_EFFECT) &&
            preview->GetExactDist(&portal) < 3.0f)
            selected = true;

        if (IccValithriaPolicy::HumanClaim(selected, PlayerbotAI::IsHeal(player), player->GetExactDist(&portal)))
            return true;
    }
    return false;
}
}  // namespace

bool IccValithriaPortalAvailable(Creature& portal)
{
    if (!portal.IsInWorld() || !portal.IsAlive() || !portal.IsAIEnabled || !portal.AI() ||
        !portal.GetInstanceScript() || portal.GetInstanceScript()->GetBossState(ICC_BOSS_VALITHRIA) != IN_PROGRESS)
        return false;

    return IccValithriaPolicy::PortalUsable(portal.GetMap()->IsHeroic(), portal.GetEntry(),
                                            portal.HasNpcFlag(UNIT_NPC_FLAG_SPELLCLICK),
                                            portal.AI()->GetData(2) == 1) &&
           !ValithriaHumanClaim(portal);
}

Creature* IccLiveValithriaHealTarget(Player& healer, IccValithriaBotState const& state)
{
    if (!state.Group || !healer.IsInWorld() || !healer.GetGroup() || !state.Group->Healers.count(healer.GetGUID()))
        return nullptr;

    auto* instance = healer.GetInstanceScript();
    auto* dragon = instance ? instance->GetCreature(ICC_BOSS_VALITHRIA) : nullptr;
    if (!dragon || instance->GetBossState(ICC_BOSS_VALITHRIA) != IN_PROGRESS ||
        dragon->GetGUID() != state.Group->Dragon || dragon->GetEntry() != NPC_VALITHRIA_DREAMWALKER ||
        !dragon->IsAlive() || !dragon->IsInWorld() || dragon->GetHealth() >= dragon->GetMaxHealth() ||
        !ValithriaHealerReady(healer, *dragon) || healer.GetPower(POWER_MANA) <= healer.GetMaxPower(POWER_MANA) / 5)
        return nullptr;

    auto* portal = state.Portal.IsEmpty() ? nullptr : healer.GetMap()->GetCreature(state.Portal);
    bool moving = portal && portal->IsAlive() && healer.GetExactDist(portal) > 3.0f;
    auto pressure = ObserveValithriaRaid(*healer.GetGroup(), *dragon);
    bool covered = false;
    if (pressure.Injured && !state.Outside && !pressure.NeedsAllHealers())
    {
        auto tanks = ObserveValithriaTanks(healer, *dragon);
        std::uint32_t mask = 0;
        std::size_t available = 0;
        for (auto guid : state.Group->Outside)
        {
            auto* member = ObjectAccessor::GetPlayer(healer, guid);
            if (!member || member->GetGroup() != healer.GetGroup() || !ValithriaHealerReady(*member, *dragon))
                continue;
            auto reach = tanks.Reach(*member);
            if (reach)
            {
                mask |= reach;
                ++available;
            }
        }
        covered =
            IccValithriaPolicy::CanLeaveOutside(available, healer.GetMap()->Is25ManRaid(), tanks.Required(), mask);
    }
    return IccValithriaPolicy::HealDragon(pressure, state.Outside, covered, moving) ? dragon : nullptr;
}

static IccValithriaBotState CalculateValithria(PlayerbotAI* botAI, bool refresh)
{
    IccValithriaBotState result;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID || !bot->GetGroup())
        return result;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(ICC_BOSS_VALITHRIA) != IN_PROGRESS)
        return result;

    Group* group = bot->GetGroup();
    auto& runtime = IcecrownHelpers::IccState(bot->GetInstanceId());
    auto& cached = runtime.vtGroups[group->GetGUID()];
    uint32 const now = getMSTime();
    if (refresh || !cached || getMSTimeDiff(cached->EvaluatedMs, now) >= bpcCacheMs)
    {
        auto state = std::make_shared<IccValithriaGroupState>();
        state->EvaluatedMs = now;
        Creature* dragon = instance->GetCreature(ICC_BOSS_VALITHRIA);
        // The shared cache describes the outside phase. A dream healer cannot
        // invalidate the active team's tank visibility or its portal claims.
        if (!dragon || !dragon->IsAlive() || !bot->InSamePhase(dragon) || bot->HasAura(SPELL_DREAM_STATE))
            return result;

        state->Dragon = dragon->GetGUID();
        auto const tanks = ObserveValithriaTanks(*bot, *dragon);
        std::vector<IccValithriaPolicy::Healer> healers;
        std::set<uint64> previousOutside;
        if (cached)
            for (ObjectGuid guid : cached->Outside)
                previousOutside.insert(guid.GetRawValue());

        std::vector<Player*> outside;
        state->RaidEmergency = ObserveValithriaRaid(*group, *dragon).Injured;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!IsMemberHere(member, bot) || !ValithriaHealerReady(*member, *dragon))
                continue;

            unsigned const priority = member->getClass() == CLASS_DRUID    ? 0
                                      : member->getClass() == CLASS_PRIEST ? 1
                                      : member->getClass() == CLASS_SHAMAN ? 2
                                                                           : 3;
            auto reach = tanks.Reach(*member);
            healers.push_back({member->GetGUID().GetRawValue(), priority, reach != 0, reach});
            state->Healers.insert(member->GetGUID());
            outside.push_back(member);
        }
        bool const raid25 = bot->GetMap()->Is25ManRaid();
        auto const assigned = IccValithriaPolicy::AssignOutside(healers, raid25, previousOutside, tanks.Required());
        for (Player* healer : outside)
            if (assigned.count(healer->GetGUID().GetRawValue()))
                state->Outside.insert(healer->GetGUID());

        auto portals = IccGetCreaturesByEntries(
            dragon,
            {NPC_DREAM_PORTAL, NPC_NIGHTMARE_PORTAL, NPC_DREAM_PORTAL_PRE_EFFECT, NPC_NIGHTMARE_PORTAL_PRE_EFFECT},
            150.0f);
        auto isReal = [](Creature* portal)
        { return portal->GetEntry() == NPC_DREAM_PORTAL || portal->GetEntry() == NPC_NIGHTMARE_PORTAL; };
        auto const allPortals = portals;
        std::erase_if(portals,
                      [&](Creature* portal)
                      {
                          if (!portal->IsAlive() || !portal->IsInWorld() || !portal->InSamePhase(dragon))
                              return true;
                          if (isReal(portal))
                              return !IccValithriaPortalAvailable(*portal);

                          return ValithriaHumanClaim(*portal) ||
                                 portal->GetEntry() != (dragon->GetMap()->IsHeroic() ? NPC_NIGHTMARE_PORTAL_PRE_EFFECT
                                                                                     : NPC_DREAM_PORTAL_PRE_EFFECT) ||
                                 (!isReal(portal) &&
                                  std::any_of(allPortals.begin(), allPortals.end(), [&](Creature* other)
                                              { return isReal(other) && other->GetExactDist2d(portal) < 3.0f; }));
                      });
        std::sort(outside.begin(), outside.end(),
                  [](Player* left, Player* right) { return left->GetGUID() < right->GetGUID(); });
        for (Creature* portal : portals)
            state->PortalPositions[portal->GetGUID()] = portal->GetPosition();
        std::set<ObjectGuid> used;
        for (auto const& [claimantGuid, portalGuid] : runtime.vtPortalClaim)
        {
            Player* claimant = ObjectAccessor::FindConnectedPlayer(claimantGuid);
            if (IsMemberHere(claimant, bot) && !claimant->HasAura(SPELL_DREAM_STATE) && claimant->GetGroup() &&
                claimant->GetGroup() != group)
            {
                used.insert(portalGuid);
                auto other = runtime.vtGroups.find(claimant->GetGroup()->GetGUID());
                if (other == runtime.vtGroups.end() || !other->second)
                    continue;
                auto position = other->second->PortalPositions.find(portalGuid);
                if (position == other->second->PortalPositions.end())
                    continue;
                for (Creature* portal : portals)
                    if (isReal(portal) &&
                        portal->GetExactDist2d(position->second.GetPositionX(), position->second.GetPositionY()) < 3.0f)
                        used.insert(portal->GetGUID());
            }
        }
        auto canEnter = [&](Player* healer)
        {
            return tanks.Required() && state->Outside.size() == IccValithriaPolicy::OutsideQuota(raid25) &&
                   IccValithriaPolicy::MayEnterPortal(outside.size(), state->Outside.size(),
                                                      state->Outside.count(healer->GetGUID()) != 0,
                                                      state->RaidEmergency) &&
                   !healer->HasUnitState(UNIT_STATE_ROOT) && !healer->IsNonMeleeSpellCast(false) &&
                   (!healer->HasAura(71941) || healer->GetAura(71941)->GetStackAmount() < 25);
        };
        for (Player* healer : outside)
        {
            if (!canEnter(healer) || !cached)
                continue;

            auto const old = cached->Portals.find(healer->GetGUID());
            if (old == cached->Portals.end())
                continue;

            for (Creature* portal : portals)
            {
                auto const position = cached->PortalPositions.find(old->second);
                bool const sameSlot =
                    position != cached->PortalPositions.end() && isReal(portal) &&
                    portal->GetExactDist2d(position->second.GetPositionX(), position->second.GetPositionY()) < 3.0f;
                if ((portal->GetGUID() == old->second || sameSlot) && used.insert(portal->GetGUID()).second)
                {
                    state->Portals[healer->GetGUID()] = portal->GetGUID();
                    break;
                }
            }
        }
        for (Player* healer : outside)
        {
            if (!canEnter(healer) || state->Portals.count(healer->GetGUID()))
                continue;

            Creature* nearest = nullptr;
            for (Creature* portal : portals)
                if (!used.count(portal->GetGUID()) &&
                    (!nearest || healer->GetExactDist2d(portal) < healer->GetExactDist2d(nearest)))
                    nearest = portal;

            if (nearest)
            {
                state->Portals[healer->GetGUID()] = nearest->GetGUID();
                used.insert(nearest->GetGUID());
            }
        }
        for (auto it = runtime.vtPortalClaim.begin(); it != runtime.vtPortalClaim.end();)
        {
            Player* claimant = ObjectAccessor::FindConnectedPlayer(it->first);
            if (!IsMemberHere(claimant, bot) || claimant->GetGroup() == group)
                it = runtime.vtPortalClaim.erase(it);
            else
                ++it;
        }
        runtime.vtPortalClaim.insert(state->Portals.begin(), state->Portals.end());
        cached = state;
    }
    result.Group = cached;
    result.Outside = cached->Outside.count(bot->GetGUID()) != 0;
    auto const portal = cached->Portals.find(bot->GetGUID());
    if (portal != cached->Portals.end())
        result.Portal = portal->second;

    result.HealDragon = IccLiveValithriaHealTarget(*bot, result) != nullptr;
    return result;
}

IccValithriaBotState IccCalculateValithriaState(PlayerbotAI* botAI) { return CalculateValithria(botAI, false); }

IccValithriaBotState IccRefreshValithriaPortal(PlayerbotAI* ai) { return CalculateValithria(ai, true); }

IccLichKingBotState IccCalculateLichKingState(PlayerbotAI* botAI)
{
    IccLichKingBotState result;
    Player* bot = botAI->GetBot();
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != ICC_MAP_ID || !bot->GetGroup())
        return result;

    InstanceScript* instance = bot->GetInstanceScript();
    Creature* boss = instance ? instance->GetCreature(ICC_BOSS_LICH_KING) : nullptr;
    if (!boss || instance->GetBossState(ICC_BOSS_LICH_KING) != IN_PROGRESS)
        return result;

    Group* group = bot->GetGroup();
    auto& cached = IcecrownHelpers::IccState(bot->GetInstanceId()).lkGroups[group->GetGUID()];
    uint32 const now = getMSTime();
    if (!cached || getMSTimeDiff(cached->EvaluatedMs, now) >= bpcCacheMs)
    {
        auto state = std::make_shared<IccLichKingGroupState>();
        state->EvaluatedMs = now;
        state->Boss = boss->GetGUID();
        state->Phase = boss->AI()->GetData(IccLichKingPolicy::PhaseData);
        state->BossVictim = boss->GetVictim() ? boss->GetVictim()->GetGUID() : ObjectGuid::Empty;
        std::vector<Player*> members;
        std::vector<Player*> tanks;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!IsMemberHere(member, bot) || std::abs(member->GetPositionZ() - boss->GetPositionZ()) > 30.0f ||
                member->GetExactDist2d(boss) > 160.0f)
                continue;

            members.push_back(member);
            if (PlayerbotAI::IsTank(member))
                tanks.push_back(member);
        }
        auto byGuid = [](Player* left, Player* right) { return left->GetGUID() < right->GetGUID(); };
        std::sort(tanks.begin(), tanks.end(), byGuid);
        std::sort(members.begin(), members.end(), byGuid);
        ObjectGuid const nominated = PlayerbotAI::GetMainTankGuid(group, bot);
        state->NominatedTank = nominated;
        auto present = [&](ObjectGuid guid)
        {
            return std::any_of(members.begin(), members.end(),
                               [guid](Player* member) { return member->GetGUID() == guid; });
        };
        bool const tankPhase = state->Phase == IccLichKingPolicy::Two || state->Phase == IccLichKingPolicy::Three;
        if (tankPhase &&
            std::any_of(tanks.begin(), tanks.end(), [&](Player* tank) { return tank->GetGUID() == state->BossVictim; }))
            state->MainTank = state->BossVictim;
        else if (cached && cached->NominatedTank == nominated && present(cached->MainTank))
            state->MainTank = cached->MainTank;
        else if (present(nominated))
            state->MainTank = nominated;
        else if (std::any_of(tanks.begin(), tanks.end(),
                             [&](Player* tank) { return tank->GetGUID() == state->BossVictim; }))
            state->MainTank = state->BossVictim;
        else if (!tanks.empty())
            state->MainTank = tanks.front()->GetGUID();

        if (cached && cached->AddTank != state->MainTank &&
            std::any_of(tanks.begin(), tanks.end(), [&](Player* tank) { return tank->GetGUID() == cached->AddTank; }))
            state->AddTank = cached->AddTank;
        else
            for (Player* tank : tanks)
                if (tank->GetGUID() != state->MainTank)
                {
                    state->AddTank = tank->GetGUID();
                    break;
                }
        std::list<Creature*> adds;
        boss->GetCreatureListWithEntryInGrid(
            adds,
            std::vector<uint32>{NPC_SHAMBLING_HORROR1, NPC_SHAMBLING_HORROR2, NPC_SHAMBLING_HORROR3,
                                NPC_SHAMBLING_HORROR4, NPC_DRUDGE_GHOUL1, NPC_DRUDGE_GHOUL2, NPC_DRUDGE_GHOUL3,
                                NPC_DRUDGE_GHOUL4, NPC_RAGING_SPIRIT1, NPC_RAGING_SPIRIT2, NPC_RAGING_SPIRIT3,
                                NPC_RAGING_SPIRIT4},
            160.0f);
        std::erase_if(adds, [](Creature* add) { return !add->IsAlive(); });
        // Preserve one owner per add. A tank already holding an add is authoritative;
        // a returning nominated MT does not trigger an automatic transfer.
        std::map<ObjectGuid, unsigned> load;
        for (Creature* add : adds)
        {
            ObjectGuid owner;
            Unit* victim = add->GetVictim();
            if (victim && victim->IsPlayer() && present(victim->GetGUID()) &&
                (PlayerbotAI::IsTank(victim->ToPlayer()) || victim->GetGUID() == nominated))
                owner = victim->GetGUID();
            else if (cached)
            {
                auto previous = cached->AddOwners.find(add->GetGUID());
                if (previous != cached->AddOwners.end() && present(previous->second))
                    owner = previous->second;
            }
            if (owner.IsEmpty())
            {
                bool const spirit = add->GetEntry() == NPC_RAGING_SPIRIT1 || add->GetEntry() == NPC_RAGING_SPIRIT2 ||
                                    add->GetEntry() == NPC_RAGING_SPIRIT3 || add->GetEntry() == NPC_RAGING_SPIRIT4;
                for (Player* tank : tanks)
                {
                    // A human's actual victim is authoritative, but a loose add must
                    // be assigned to an actor the coordinator can ask to pick it up.
                    if (!GET_PLAYERBOT_AI(tank) || IsSelfBot(tank))
                        continue;
                    if (!spirit && tank->GetGUID() == state->MainTank && tanks.size() > 1)
                        continue;
                    if (spirit && state->Phase != IccLichKingPolicy::Transition && tank->GetGUID() == state->MainTank &&
                        tanks.size() > 1)
                        continue;
                    if (owner.IsEmpty() || load[tank->GetGUID()] < load[owner])
                        owner = tank->GetGUID();
                }
                if (owner.IsEmpty())
                    owner = state->MainTank;
            }
            state->AddOwners[add->GetGUID()] = owner;
            ++load[owner];
        }
        auto spheres = IccGetCreaturesByEntries(
            boss, {NPC_ICE_SPHERE1, NPC_ICE_SPHERE2, NPC_ICE_SPHERE3, NPC_ICE_SPHERE4}, 160.0f);
        std::map<ObjectGuid, unsigned> sphereLoad;
        for (Creature* sphere : spheres)
        {
            if (!sphere->IsAlive())
                continue;
            Player* owner = nullptr;
            for (Player* member : members)
            {
                PlayerbotAI* ai = GET_PLAYERBOT_AI(member);
                if (!ai || IsSelfBot(member) || !PlayerbotAI::IsRangedDps(member) ||
                    member->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING) ||
                    botAI->HasAura("Necrotic Plague", member) || member->GetExactDist(sphere) > 40.0f ||
                    !member->IsWithinLOSInMap(sphere))
                    continue;
                bool ready = member->GetVictim() == sphere && member->IsNonMeleeSpellCast(false);
                for (auto const* spell :
                     {"auto shot", "shoot", "frostbolt", "shadow bolt", "lightning bolt", "wrath", "smite"})
                    ready = ready || ai->CanCastSpell(spell, sphere);
                if (!ready)
                    continue;
                if (!owner || sphereLoad[member->GetGUID()] < sphereLoad[owner->GetGUID()])
                    owner = member;
            }
            if (owner)
            {
                state->SphereOwners[sphere->GetGUID()] = owner->GetGUID();
                ++sphereLoad[owner->GetGUID()];
            }
        }
        for (Player* member : members)
        {
            if (IccLichKingPolicy::NeedsInfestHeal(PlayerbotPve::HasIccInfest(*member), member->GetHealthPct()))
                state->InfestTargets.push_back(member->GetGUID());
            Aura* plague = botAI->GetAura("Necrotic Plague", member);
            if (!plague)
                continue;

            IccLichKingPlague task;
            task.NextTickMs = IccLichKingPlagueDeadline(botAI, member);

            Creature* nearest = nullptr;
            for (Creature* add : adds)
            {
                uint32 const entry = add->GetEntry();
                if (entry == NPC_RAGING_SPIRIT1 || entry == NPC_RAGING_SPIRIT2 || entry == NPC_RAGING_SPIRIT3 ||
                    entry == NPC_RAGING_SPIRIT4)
                    continue;
                if (!nearest || member->GetExactDist(add) < member->GetExactDist(nearest))
                    nearest = add;
            }
            if (nearest)
                task.Add = nearest->GetGUID();
            task.Ready = IccLichKingMayDispelPlague(botAI, member, task.Add);
            Player* dispeller = nullptr;
            for (Player* candidate : members)
            {
                PlayerbotAI* ai = GET_PLAYERBOT_AI(candidate);
                if (!ai || IsSelfBot(candidate) ||
                    (candidate->getClass() != CLASS_PALADIN && candidate->getClass() != CLASS_PRIEST &&
                     candidate->getClass() != CLASS_SHAMAN))
                    continue;

                if (!ai->CanCastSpell("cleanse", member) && !ai->CanCastSpell("purify", member) &&
                    !ai->CanCastSpell("cure disease", member) && !ai->CanCastSpell("cure toxins", member) &&
                    !ai->CanCastSpell("cleanse spirit", member))
                    continue;

                if (!dispeller || candidate->GetExactDist(member) < dispeller->GetExactDist(member))
                    dispeller = candidate;
            }
            if (dispeller)
                task.Dispeller = dispeller->GetGUID();

            state->Plagues[member->GetGUID()] = task;
        }
        for (Creature* add : adds)
        {
            if (!botAI->HasAura("Enrage", add))
                continue;

            for (Player* member : members)
            {
                PlayerbotAI* ai = GET_PLAYERBOT_AI(member);
                if (member->getClass() == CLASS_HUNTER && ai && !IsSelfBot(member) &&
                    ai->CanCastSpell("tranquilizing shot", add))
                {
                    state->Enrage = add->GetGUID();
                    state->Hunter = member->GetGUID();
                    break;
                }
            }
            if (!state->Enrage.IsEmpty())
                break;
        }
        auto wave = IccGetCreaturesByEntries(
            boss, {NPC_VILE_SPIRIT1, NPC_VILE_SPIRIT2, NPC_VILE_SPIRIT3, NPC_VILE_SPIRIT4, DEFILE_NPC_ID}, 160.0f);
        Position const slots[] = {ICC_LK_VILE_SPIRIT1_POSITION, ICC_LK_VILE_SPIRIT2_POSITION,
                                  ICC_LK_VILE_SPIRIT3_POSITION};
        std::array<bool, 3> safeSlots = {true, true, true};
        for (Creature* creature : wave)
        {
            if (!creature->IsAlive())
                continue;
            bool const defile = creature->GetEntry() == DEFILE_NPC_ID;
            (defile ? state->Defiles : state->VileSpirits).push_back(creature->GetGUID());
            for (unsigned slot = 0; slot < 3; ++slot)
                safeSlots[slot] =
                    safeSlots[slot] &&
                    creature->GetExactDist2d(slots[slot]) >=
                        (defile ? IccLichKingPolicy::DefileRadius(creature->GetObjectScale()) + 2.0f : 15.0f);
        }
        if (!state->VileSpirits.empty())
            state->VileSlot = IccLichKingPolicy::VileSlot(cached ? cached->VileSlot : -1, safeSlots);
        std::sort(state->InfestTargets.begin(), state->InfestTargets.end(), [&](ObjectGuid left, ObjectGuid right)
                  { return botAI->GetUnit(left)->GetHealthPct() < botAI->GetUnit(right)->GetHealthPct(); });
        cached = state;
    }
    result.Group = cached;
    int32 soonest = 30000;
    for (auto const& [target, plague] : cached->Plagues)
        if (plague.Ready && plague.Dispeller == bot->GetGUID() && plague.NextTickMs < soonest)
        {
            soonest = plague.NextTickMs;
            result.Dispel = target;
        }
    if (Creature* terenas = bot->FindNearestCreature(NPC_TERENAS_MENETHIL, 80.0f))
    {
        result.Terenas = terenas->GetGUID();
        if (Creature* warden = bot->FindNearestCreature(NPC_SPIRIT_WARDEN, 100.0f))
            result.Warden = warden->GetGUID();
    }
    if (Creature* terenas = bot->FindNearestCreature(NPC_TERENAS_MENETHIL_HC, 55.0f))
        result.HeroicTerenas = terenas->GetGUID();
    if (result.Terenas.IsEmpty() && result.HeroicTerenas.IsEmpty() && cached->Phase != IccLichKingPolicy::Outro &&
        bot->IsAlive())
    {
        auto const& cast = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
        result.DefileDanger = cast.targetGuid == bot->GetGUID() && getMSTimeDiff(cast.castTime, now) <= 3000;
        for (ObjectGuid guid : cached->Defiles)
            if (Unit* defile = botAI->GetUnit(guid);
                defile && defile->IsAlive() &&
                bot->GetExactDist2d(defile) < IccLichKingPolicy::DefileRadius(defile->GetObjectScale()) + 2.0f)
                result.DefileDanger = true;
    }
    return result;
}

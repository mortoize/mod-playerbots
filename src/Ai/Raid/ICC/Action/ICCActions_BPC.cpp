/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCEncounterContext.h"
#include "ICCTriggers.h"
#include "Multiplier.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "Pet.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Vehicle.h"

bool IccBpcKelesethTankAction::isUseful() { return AI_VALUE(IccBpcBotState, "icc bpc state").KelesethTank; }

bool IccBpcKelesethTankAction::Execute(Event /*event*/)
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    Creature* boss = IccGetPrince(bot, ICC_GUID_KELESETH);
    if (!state.KelesethTank || !boss || !boss->IsAlive())
        return false;

    if (Spell* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
        if (Unit* target = botAI->GetUnit(repeat->m_targets.GetUnitTargetGUID());
            target && target->GetEntry() == NPC_DARK_NUCLEUS && target->GetVictim() == bot)
        {
            bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
            return true;
        }

    if (std::abs(bot->GetPositionZ() - ICC_BPC_CENTER_POSITION.GetPositionZ()) > 6.0f)
        return bot->TeleportTo(bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(),
                               ICC_BPC_CENTER_POSITION.GetPositionZ(), bot->GetOrientation());

    if (boss->GetVictim() != bot)
    {
        if (IccCastClassTaunt(bot, botAI, boss))
            return true;

        return Attack(boss);
    }

    Unit* nearest = nullptr;
    for (ObjectGuid const& guid : state.Group->Nuclei)
    {
        Unit* nucleus = botAI->GetUnit(guid);
        if (!nucleus || !nucleus->IsAlive() || nucleus->GetVictim() == bot)
            continue;

        if (!nearest || bot->GetExactDist(nucleus) < bot->GetExactDist(nearest) ||
            (bot->GetExactDist(nucleus) == bot->GetExactDist(nearest) && nucleus->GetGUID() < nearest->GetGUID()))
            nearest = nucleus;
    }

    if (nearest)
    {
        if (CollectNucleus(nearest))
            return true;

        if (bot->GetVictim() == nearest)
            return false;
    }

    return Attack(boss);
}

bool IccBpcKelesethTankAction::CollectNucleus(Unit* nucleus)
{
    // PetAI assists an owner's first attack when idle. Establish its boss target before tagging an orb.
    if (Pet* pet = bot->GetPet(); pet && !pet->HasReactState(REACT_PASSIVE) && pet->IsAIEnabled)
        if (Creature* boss = IccGetPrince(bot, ICC_GUID_KELESETH);
            boss && pet->GetVictim() != boss && pet->CanCreatureAttack(boss))
        {
            if (CharmInfo* charm = pet->GetCharmInfo())
                charm->SetIsCommandAttack(true);
            pet->AI()->AttackStart(boss);
            return pet->GetVictim() == boss;
        }

    enum TagSpells : uint32
    {
        SPELL_ICY_TOUCH_RANK_ONE = 45477,
        SPELL_HAND_OF_RECKONING = 62124,
        SPELL_MOONFIRE_RANK_ONE = 8921,
        SPELL_FAERIE_FIRE_FERAL = 16857
    };

    uint32 spellId = 0;
    switch (bot->getClass())
    {
        case CLASS_DEATH_KNIGHT:
            spellId = SPELL_ICY_TOUCH_RANK_ONE;
            break;
        case CLASS_PALADIN:
            spellId = SPELL_HAND_OF_RECKONING;
            break;
        case CLASS_DRUID:
            spellId = bot->GetShapeshiftForm() == FORM_BEAR || bot->GetShapeshiftForm() == FORM_DIREBEAR
                          ? SPELL_FAERIE_FIRE_FERAL
                          : SPELL_MOONFIRE_RANK_ONE;
            break;
        case CLASS_WARRIOR:
            spellId = AI_VALUE2(uint32, "spell id", "shoot");
            if (!spellId)
                spellId = AI_VALUE2(uint32, "spell id", "throw");
            break;
        default:
            break;
    }

    SpellInfo const* info = spellId && bot->HasSpell(spellId) ? sSpellMgr->GetSpellInfo(spellId) : nullptr;
    float const range = info ? info->GetMaxRange(false, bot) : bot->GetMeleeRange(nucleus);
    if (bot->GetDistance(nucleus) > range || !bot->IsWithinLOSInMap(nucleus))
    {
        if (Aura* prison = botAI->GetAura("Shadow Prison", bot, false, true))
            if (prison->GetStackAmount() > 18)
                return false;

        return MoveNear(nucleus, std::max(1.0f, range - 2.0f), MovementPriority::MOVEMENT_COMBAT);
    }

    if (info)
    {
        if (info->IsAutoRepeatRangedSpell())
            if (Spell* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            {
                if (repeat->GetSpellInfo()->Id == spellId &&
                    repeat->m_targets.GetUnitTargetGUID() == nucleus->GetGUID())
                    return false;
                bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
                return true;
            }

        if (bot->HasUnitState(UNIT_STATE_CASTING) || bot->GetSpellHistory()->HasCooldown(info) ||
            bot->GetSpellHistory()->HasGlobalCooldown(info))
            return false;

        if (bot->isMoving() && (info->CalcCastTime(bot) || info->IsAutoRepeatRangedSpell()))
        {
            bot->StopMoving();
            return true;
        }

        bot->SetFacingToObject(nucleus);
        if (botAI->CanCastSpell(spellId, nucleus))
            return botAI->CastSpell(spellId, nucleus);

        // A known ranged spell can still fail its precheck, for example without a usable weapon/ammunition.
        // Do not mistake that permanent rejection for a cooldown and leave the orb untouched.
        if (!bot->IsWithinMeleeRange(nucleus))
        {
            if (Aura* prison = botAI->GetAura("Shadow Prison", bot, false, true))
                if (prison->GetStackAmount() > 18)
                    return false;
            return MoveNear(nucleus, std::max(1.0f, bot->GetMeleeRange(nucleus) - 0.5f),
                            MovementPriority::MOVEMENT_COMBAT);
        }
    }

    // Keep the spell target on Keleseth; stop the tag attack after the nucleus follows.
    return bot->GetVictim() != nucleus && bot->Attack(nucleus, true);
}

bool IccBpcMainTankAction::isUseful()
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    return state.MainTank || state.KelesethTank;
}

bool IccBpcMainTankAction::Execute(Event /*event*/)
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    if (!state.Group)
        return false;

    bool const marked = MarkEmpoweredPrince();
    if (!state.MainTank)
        return marked;

    Creature* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
    Creature* taldaram = IccGetPrince(bot, ICC_GUID_TALDARAM);
    if (!valanar || !taldaram)
        return marked;

    Creature* missing = valanar->GetVictim() != bot ? valanar : taldaram->GetVictim() != bot ? taldaram : nullptr;
    if (missing)
    {
        if (IccCastClassTaunt(bot, botAI, missing))
            return true;

        return Attack(missing) || marked;
    }

    if (bot->GetExactDist2d(ICC_BPC_MT_POSITION) > 15.0f)
    {
        float x;
        float y;
        if (IccStepToward(bot, ICC_BPC_MT_POSITION, 3.0f, x, y))
            if (MoveTo(bot->GetMapId(), x, y, bot->GetPositionZ(), false, false, false, false,
                       MovementPriority::MOVEMENT_COMBAT))
                return true;
    }

    Unit* current = AI_VALUE(Unit*, "current target");
    Creature* target = botAI->HasAura("Invocation of Blood", valanar)    ? valanar
                       : botAI->HasAura("Invocation of Blood", taldaram) ? taldaram
                       : current == taldaram                             ? taldaram
                                                                         : valanar;
    return Attack(target) || marked;
}

bool IccBpcMainTankAction::MarkEmpoweredPrince()
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (uint32 data : {ICC_GUID_VALANAR, ICC_GUID_TALDARAM, ICC_GUID_KELESETH})
    {
        Creature* prince = IccGetPrince(bot, data);
        if (!prince || !prince->IsAlive() || !botAI->HasAura("Invocation of Blood", prince))
            continue;

        if (group->GetTargetIcon(RtiTargetValue::skullIndex) == prince->GetGUID())
            return false;

        group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), prince->GetGUID());
        return true;
    }

    return false;
}

bool IccBpcEmpoweredVortexAction::isUseful()
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    return state.AvoidVortex || state.Spread;
}

bool IccBpcEmpoweredVortexAction::Execute(Event /*event*/)
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    if (!state.Group)
        return false;

    if (state.AvoidVortex)
        for (ObjectGuid const& guid : state.Group->Vortices)
            if (Unit* vortex = botAI->GetUnit(guid))
                if (vortex->IsAlive() && bot->GetExactDist2d(vortex) < 13.0f)
                    if (FleePosition(vortex->GetPosition(), 13.0f))
                        return true;

    return state.Spread && HandleEmpoweredVortexSpread();
}

bool IccBpcEmpoweredVortexAction::HandleEmpoweredVortexSpread()
{
    auto& spreadLockTimers = IcecrownHelpers::IccState(bot->GetInstanceId()).bpcSpreadLockTimers;
    static uint32 const SPREAD_LOCK_DURATION_MS = 250;
    static float const MOVE_INCREMENT = 4.0f;
    static float const SLOT_TOLERANCE = 2.0f;
    static float const MIN_SPACING = 13.0f;

    Unit* valanar = IccGetPrince(bot, ICC_GUID_VALANAR);
    if (!valanar)
        return false;

    // If locked in position, don't move — allow combat/healing
    uint32 now = getMSTime();

    // Prune expired entries to prevent unbounded growth
    for (auto it = spreadLockTimers.begin(); it != spreadLockTimers.end(); )
    {
        if (getMSTimeDiff(it->second, now) >= SPREAD_LOCK_DURATION_MS)
            it = spreadLockTimers.erase(it);
        else
            ++it;
    }

    auto it = spreadLockTimers.find(bot->GetGUID());
    if (it != spreadLockTimers.end())
        return false;

    // Collect ALL non-tank bots for spreading (melee must scatter too)
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    std::vector<Player*> spreadBots;
    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!member || !member->IsAlive())
            continue;
        if (PlayerbotAI::IsTank(member))
            continue;
        spreadBots.push_back(member);
    }

    if (spreadBots.empty())
        return false;

    std::sort(spreadBots.begin(), spreadBots.end(),
              [](Player* a, Player* b) { return a->GetGUID() < b->GetGUID(); });

    int slotIndex = -1;
    for (size_t i = 0; i < spreadBots.size(); ++i)
    {
        if (spreadBots[i] == bot)
        {
            slotIndex = static_cast<int>(i);
            break;
        }
    }

    if (slotIndex < 0)
        return false;

    // Calculate radius so angular spacing >= MIN_SPACING
    // Arc length between slots = 2*pi*R / N, need >= MIN_SPACING
    float const botCount = static_cast<float>(spreadBots.size());
    float idealRadius = (botCount * MIN_SPACING) / (2.0f * static_cast<float>(M_PI));
    // Clamp radius to room bounds (room ~40y radius from center)
    if (idealRadius < 15.0f)
        idealRadius = 15.0f;
    if (idealRadius > 38.0f)
        idealRadius = 38.0f;

    float angleStep = 2.0f * static_cast<float>(M_PI) / botCount;
    float targetAngle = angleStep * static_cast<float>(slotIndex);

    // Collect shock vortex positions to avoid
    static float const VORTEX_AVOID_DIST = 13.0f;
    std::list<Creature*> vortexList;
    bot->GetCreatureListWithEntryInGrid(vortexList, NPC_SHOCK_VORTEX, 100.0f);

    // Find safe angle — try assigned slot first, then nudge away from vortices
    static float const ANGLE_NUDGE = static_cast<float>(M_PI) / 18.0f;
    static int const MAX_NUDGE_STEPS = 18;
    float bestAngle = targetAngle;

    auto isAngleSafe = [&](float angle) -> bool
    {
        float testX = valanar->GetPositionX() + idealRadius * std::cos(angle);
        float testY = valanar->GetPositionY() + idealRadius * std::sin(angle);
        for (Creature* vortex : vortexList)
        {
            if (!vortex || !vortex->IsAlive())
                continue;
            float vdx = testX - vortex->GetPositionX();
            float vdy = testY - vortex->GetPositionY();
            if (std::sqrt(vdx * vdx + vdy * vdy) < VORTEX_AVOID_DIST)
                return false;
        }
        return true;
    };

    if (!isAngleSafe(bestAngle))
    {
        for (int i = 1; i <= MAX_NUDGE_STEPS; ++i)
        {
            float plusAngle = targetAngle + ANGLE_NUDGE * static_cast<float>(i);
            if (isAngleSafe(plusAngle))
            {
                bestAngle = plusAngle;
                break;
            }
            float minusAngle = targetAngle - ANGLE_NUDGE * static_cast<float>(i);
            if (isAngleSafe(minusAngle))
            {
                bestAngle = minusAngle;
                break;
            }
        }
    }

    float targetX = valanar->GetPositionX() + idealRadius * std::cos(bestAngle);
    float targetY = valanar->GetPositionY() + idealRadius * std::sin(bestAngle);
    float targetZ = bot->GetPositionZ();

    float distToSlot = bot->GetExactDist2d(targetX, targetY);

    // Close enough to slot — lock position
    if (distToSlot <= SLOT_TOLERANCE)
    {
        spreadLockTimers[bot->GetGUID()] = now;
        return false;
    }

    // Move toward assigned slot
    float dx = targetX - bot->GetPositionX();
    float dy = targetY - bot->GetPositionY();
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f)
        return false;

    dx /= len;
    dy /= len;
    float step = std::min(MOVE_INCREMENT, distToSlot);
    float moveX = bot->GetPositionX() + dx * step;
    float moveY = bot->GetPositionY() + dy * step;

    if (bot->IsWithinLOS(moveX, moveY, targetZ))
    {
        return MoveTo(bot->GetMapId(), moveX, moveY, targetZ, false, false, false, true,
                      MovementPriority::MOVEMENT_COMBAT);
    }

    return false;
}

bool IccBpcKineticBombAction::isUseful() { return !AI_VALUE(IccBpcBotState, "icc bpc state").Bomb.IsEmpty(); }

bool IccBpcKineticBombAction::Execute(Event /*event*/)
{
    Unit* bomb = FindNearestBomb();
    if (!bomb || !bomb->IsAlive())
        return false;

    static float const safeHeightZ = 371.16473f;
    static float const teleportDownZ = 367.16473f;
    if (bot->GetPositionZ() > safeHeightZ)
        return bot->TeleportTo(bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), teleportDownZ,
                               bot->GetOrientation());

    if (Attack(bomb))
        return true;

    char const* spell = nullptr;
    switch (bot->getClass())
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
            return false;
    }

    uint32 const spellId = AI_VALUE2(uint32, "spell id", spell);
    SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info)
        return false;

    if (Spell* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
    {
        if (repeat->GetSpellInfo()->Id == spellId && repeat->m_targets.GetUnitTargetGUID() == bomb->GetGUID())
            return false;
        bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
        return true;
    }

    float const minimumRange = info->GetMinRange(false);
    if (bot->GetDistance(bomb) < minimumRange)
        return FleePosition(Position(bomb->GetPositionX(), bomb->GetPositionY(), bot->GetPositionZ()),
                            minimumRange + 1.0f);

    if (!bot->IsWithinLOSInMap(bomb) || bot->GetDistance(bomb) > info->GetMaxRange(false))
    {
        float const vertical = bomb->GetPositionZ() - bot->GetPositionZ();
        float const range = info->GetMaxRange(false);
        float const horizontal = std::sqrt(std::max(1.0f, range * range - vertical * vertical));
        return MoveNear(bot->GetMapId(), bomb->GetPositionX(), bomb->GetPositionY(), bot->GetPositionZ(),
                        std::max(1.0f, horizontal - 2.0f), MovementPriority::MOVEMENT_COMBAT);
    }

    if (bot->isMoving() && (info->CalcCastTime(bot) || info->IsAutoRepeatRangedSpell()))
    {
        bot->StopMoving();
        return true;
    }

    return botAI->CanCastSpell(spellId, bomb) && botAI->CastSpell(spellId, bomb);
}

Unit* IccBpcKineticBombAction::FindNearestBomb()
{
    return botAI->GetUnit(AI_VALUE(IccBpcBotState, "icc bpc state").Bomb);
}

bool IccBpcBallOfFlameAction::isUseful()
{
    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    return state.FlameTarget || state.FlameSoak;
}

bool IccBpcBallOfFlameAction::Execute(Event /*event*/)
{
    Unit* boss = IccGetPrince(bot, ICC_GUID_TALDARAM);
    if (!boss)
        return false;

    IccBpcBotState const state = AI_VALUE(IccBpcBotState, "icc bpc state");
    if (!state.Group)
        return false;

    auto selectFlame = [&](std::vector<ObjectGuid> const& guids) -> Unit*
    {
        Unit* nearest = nullptr;
        for (ObjectGuid const& guid : guids)
            if (Unit* flame = botAI->GetUnit(guid))
            {
                if (!flame->IsAlive())
                    continue;

                if (flame->GetVictim() == bot)
                    return flame;

                if (!nearest || bot->GetExactDist(flame) < bot->GetExactDist(nearest))
                    nearest = flame;
            }

        return nearest;
    };
    Unit* ballOfFlameUnit = selectFlame(state.Group->Flames);
    Unit* infernoFlameUnit = selectFlame(state.Group->Infernos);

    bool const hasBallOfFlame = ballOfFlameUnit && (ballOfFlameUnit->GetVictim() == bot);
    bool const hasInfernoFlame = infernoFlameUnit && (infernoFlameUnit->GetVictim() == bot);

    float infernoDist = infernoFlameUnit ? infernoFlameUnit->GetDistance2d(boss) : 0.0f;
    // Hunters excluded — they can DPS from range without needing to soak
    if (state.FlameSoak && !state.FlameTarget && infernoFlameUnit && infernoDist > 2.0f && infernoDist <= 10.0f &&
        !hasInfernoFlame && bot->getClass() != CLASS_HUNTER)
    {
        if (!PlayerbotAI::IsTank(bot) && infernoFlameUnit->GetVictim() != bot)
        {
            float flameX = infernoFlameUnit->GetPositionX();
            float flameY = infernoFlameUnit->GetPositionY();
            float botX = bot->GetPositionX();
            float botY = bot->GetPositionY();

            // Calculate direction vector
            float dx = flameX - botX;
            float dy = flameY - botY;
            float distance = std::sqrt(dx * dx + dy * dy);

            // Normalize and scale to 5 units (or remaining distance if less than 5)
            float step = std::min(5.0f, distance);
            if (distance > 0.001f)
            {
                dx = dx / distance * step;
                dy = dy / distance * step;
            }

            // Calculate intermediate position
            float newX = botX + dx;
            float newY = botY + dy;

            return MoveTo(infernoFlameUnit->GetMapId(), newX, newY, bot->GetPositionZ(), false, false, false, true,
                          MovementPriority::MOVEMENT_COMBAT);
        }
    }

    // If victim of ball of flame, keep at least 15f from other party members
    if (hasBallOfFlame || hasInfernoFlame)
    {
        static float const SAFE_DIST = 15.0f;
        GuidVector members = AI_VALUE(GuidVector, "group members");
        for (auto const& memberGuid : members)
        {
            Unit* member = botAI->GetUnit(memberGuid);
            if (!member || !member->IsAlive() || member == bot)
                continue;
            float dist = bot->GetExactDist2d(member);
            if (dist < SAFE_DIST)
            {
                // Move away from this member
                float dx = bot->GetPositionX() - member->GetPositionX();
                float dy = bot->GetPositionY() - member->GetPositionY();
                float len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.001f)
                    continue;
                dx /= len;
                dy /= len;
                float moveX = bot->GetPositionX() + dx * (SAFE_DIST - dist + 1.0f);
                float moveY = bot->GetPositionY() + dy * (SAFE_DIST - dist + 1.0f);
                float moveZ = bot->GetPositionZ();
                if (bot->IsWithinLOS(moveX, moveY, moveZ))
                {
                    if (MoveTo(bot->GetMapId(), moveX, moveY, moveZ, false, false, false, true,
                               MovementPriority::MOVEMENT_FORCED))
                        return true;
                }
            }
        }
    }

    return false;
}

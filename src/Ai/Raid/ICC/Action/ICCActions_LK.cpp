/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GenericSpellActions.h"
#include "ICCActions.h"
#include "ICCEncounterContext.h"
#include "ICCScripts.h"
#include "ICCShared.h"
#include "ICCTriggers.h"
#include "IccLichKingNativePolicy.h"
#include "IccLichKingPolicy.h"
#include "IccReaperWindow.h"
#include "Multiplier.h"
#include "NearestNpcsValue.h"
#include "ObjectAccessor.h"
#include "PathGenerator.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotAdminMgr.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RtiValue.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SupportExecutionPolicy.h"
#include "Vehicle.h"
#include "WorldSession.h"

static bool IsLkShambling(uint32 entry)
{
    return entry == NPC_SHAMBLING_HORROR1 || entry == NPC_SHAMBLING_HORROR2 ||
           entry == NPC_SHAMBLING_HORROR3 || entry == NPC_SHAMBLING_HORROR4;
}

static bool IsLkRagingSpirit(uint32 entry)
{
    return entry == NPC_RAGING_SPIRIT1 || entry == NPC_RAGING_SPIRIT2 ||
           entry == NPC_RAGING_SPIRIT3 || entry == NPC_RAGING_SPIRIT4;
}

static bool IsLkValkyr(Unit* unit)
{
    if (!unit)
        return false;

    uint32 const entry = unit->GetEntry();
    return entry == NPC_VALKYR_SHADOWGUARD1 || entry == NPC_VALKYR_SHADOWGUARD2 ||
           entry == NPC_VALKYR_SHADOWGUARD3 || entry == NPC_VALKYR_SHADOWGUARD4;
}

static bool IsLkVileSpirit(Unit* unit)
{
    if (!unit)
        return false;

    uint32 const entry = unit->GetEntry();
    return entry == NPC_VILE_SPIRIT1 || entry == NPC_VILE_SPIRIT2 ||
           entry == NPC_VILE_SPIRIT3 || entry == NPC_VILE_SPIRIT4;
}

static bool IsLkWickedSpirit(uint32 entry)
{
    return entry == NPC_WICKED_SPIRIT1 || entry == NPC_WICKED_SPIRIT2 ||
           entry == NPC_WICKED_SPIRIT3 || entry == NPC_WICKED_SPIRIT4;
}

static bool IsIceSphere(uint32 entry)
{
    return entry == NPC_ICE_SPHERE1 || entry == NPC_ICE_SPHERE2 ||
           entry == NPC_ICE_SPHERE3 || entry == NPC_ICE_SPHERE4;
}

static bool IsLkCollectibleAdd(Unit* unit)
{
    if (!unit || !unit->IsAlive())
        return false;

    uint32 const entry = unit->GetEntry();
    return IsLkShambling(entry) || IsLkRagingSpirit(entry) ||
           entry == NPC_DRUDGE_GHOUL1 || entry == NPC_DRUDGE_GHOUL2 ||
           entry == NPC_DRUDGE_GHOUL3 || entry == NPC_DRUDGE_GHOUL4;
}

static bool IsHeroicLk(Difficulty diff)
{
    return diff == RAID_DIFFICULTY_10MAN_HEROIC || diff == RAID_DIFFICULTY_25MAN_HEROIC;
}

static float GetDefileEffectiveRadius(Unit const* defile, Difficulty /*diff*/)
{
    return IccLichKingPolicy::DefileRadius(defile->GetObjectScale());
}

static uint32 LichKingPhase(Unit* boss)
{
    Creature* creature = boss ? boss->ToCreature() : nullptr;
    return creature && creature->IsAIEnabled ? creature->AI()->GetData(IccLichKingPolicy::PhaseData)
                                             : IccLichKingPolicy::None;
}

static bool TryLichKingReaperTaunt(PlayerbotAI* ai, Unit* boss)
{
    auto* bot = ai->GetBot();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !boss || boss->GetVictim() == bot || bot->GetVictim() != boss ||
        !PlayerbotAI::IsTank(bot))
        return false;

    auto phase = LichKingPhase(boss);
    auto* current = boss->GetVictim() ? boss->GetVictim()->ToPlayer() : nullptr;
    if (!current || (phase != IccLichKingPolicy::Two && phase != IccLichKingPolicy::Three) ||
        !PlayerbotAI::IsTank(current) || !bot->IsWithinMeleeRange(boss) || !current->IsWithinMeleeRange(boss) ||
        bot->HealthBelowPct(90) || boss->IsNonMeleeSpellCast(false) || bot->IsNonMeleeSpellCast(false) ||
        boss->HasAuraType(SPELL_AURA_MOD_TAUNT) || boss->HasAura(69410))
        return false;

    auto mark = PlayerbotPve::ObserveIccReaper(*current);
    if (!mark || mark->Boss != boss->GetGUID().GetRawValue() || mark->Remaining < 750 ||
        PlayerbotPve::ObserveIccReaper(*bot) || !PlayerbotPve::AutonomousIccReaperPair(*bot, *current))
        return false;

    auto state = ai->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    if (!state.Group || state.Group->Boss != boss->GetGUID() || state.Group->Phase != phase ||
        state.Group->AddTank != bot->GetGUID() || state.Group->MainTank != current->GetGUID() ||
        !state.Group->AddOwners.empty() || !state.Group->Plagues.empty() || state.DefileDanger ||
        !state.Terenas.IsEmpty() || !state.HeroicTerenas.IsEmpty() || !bot->getAttackers().empty())
        return false;

    // Normal single-target taunt. Only the next observed boss victim changes the encounter roles.
    uint32 id = 0;
    switch (bot->getClass())
    {
        case CLASS_WARRIOR:
            id = 355;
            break;
        case CLASS_DEATH_KNIGHT:
            id = 56222;
            break;
        case CLASS_PALADIN:
            id = 62124;
            break;
        case CLASS_DRUID:
            id = 6795;
            break;
        default:
            return false;
    }
    return bot->HasSpell(id) && PlayerbotPve::SupportExecutionPolicy::AllowSpell(*ai, id, boss) &&
           ai->CanCastSpell(id, boss) && ai->CastSpell(id, boss);
}

static bool LichKingMainTank(PlayerbotAI* botAI)
{
    auto const state = botAI->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    return state.Group && state.Group->MainTank == botAI->GetBot()->GetGUID();
}

static bool LichKingAddTank(PlayerbotAI* botAI)
{
    auto const state = botAI->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    return state.Group && state.Group->AddTank == botAI->GetBot()->GetGUID();
}

static bool LichKingOwnsAdd(PlayerbotAI* botAI, Unit* add)
{
    auto const state = botAI->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    if (!add || !state.Group)
        return false;
    auto owner = state.Group->AddOwners.find(add->GetGUID());
    return owner != state.Group->AddOwners.end() && owner->second == botAI->GetBot()->GetGUID();
}

static bool LichKingOwnsSphere(PlayerbotAI* botAI, Unit* sphere)
{
    auto const state = botAI->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    if (!sphere || !state.Group)
        return false;
    auto owner = state.Group->SphereOwners.find(sphere->GetGUID());
    return owner != state.Group->SphereOwners.end() && owner->second == botAI->GetBot()->GetGUID();
}

static Unit* LichKingMainTankTarget(PlayerbotAI* botAI)
{
    auto const state = botAI->GetAiObjectContext()->GetValue<IccLichKingBotState>("icc lich king state")->Get();
    return state.Group ? botAI->GetUnit(state.Group->MainTank) : nullptr;
}

// Compute the centroid of alive group members for a stable reference point.
// Unlike a single reference player, the centroid barely shifts when one
// player dies, preventing the raid from oscillating between positions.
static Position ComputeGroupCentroid(Player* bot)
{
    Group* group = bot->GetGroup();
    if (!group)
        return Position(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());

    float sumX = 0.0f;
    float sumY = 0.0f;
    int count = 0;

    for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!member || !member->IsAlive() || !member->IsInWorld())
            continue;

        sumX += member->GetPositionX();
        sumY += member->GetPositionY();
        ++count;
    }

    if (count == 0)
        return Position(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());

    return Position(sumX / count, sumY / count, bot->GetPositionZ());
}

static Position const& SelectClosestOf3(Position const& ref, Position const& p1, Position const& p2, Position const& p3)
{
    float const dx1 = ref.GetPositionX() - p1.GetPositionX();
    float const dy1 = ref.GetPositionY() - p1.GetPositionY();
    float const d1 = dx1 * dx1 + dy1 * dy1;

    float const dx2 = ref.GetPositionX() - p2.GetPositionX();
    float const dy2 = ref.GetPositionY() - p2.GetPositionY();
    float const d2 = dx2 * dx2 + dy2 * dy2;

    float const dx3 = ref.GetPositionX() - p3.GetPositionX();
    float const dy3 = ref.GetPositionY() - p3.GetPositionY();
    float const d3 = dx3 * dx3 + dy3 * dy3;

    if (d2 < d1 && d2 < d3)
        return p2;
    if (d3 < d1 && d3 < d2)
        return p3;
    return p1;
}

namespace
{
using IccLichKingNativePolicy::Point;

bool LkMayMark(Player& bot)
{
    Group* group = bot.GetGroup();
    if (!group)
        return false;

    for (auto const& slot : group->GetMemberSlots())
    {
        Player* player = ObjectAccessor::GetPlayer(bot, slot.guid);
        if (!player || !player->GetSession() || player->GetSession()->GetSessionOrigin() != SessionOrigin::Headless)
            return false;
    }
    return true;
}

bool LkCanChooseTarget(Player& player)
{
    auto* ai = sPlayerbotsMgr.GetLifecycleAI(&player);
    auto guid = player.GetGUID();
    return player.GetSession() && player.GetSession()->GetSessionOrigin() == SessionOrigin::Headless && ai &&
           !ai->GetSupportState().IsPaused() && !ai->GetSupportState().Intent() && !ai->GetSupportState().DueIntent() &&
           !PlayerbotAdmin::IsBlocked(guid) && !PlayerbotAdmin::IsHeld(guid) && !PlayerbotAdmin::IsSaving(guid) &&
           !player.HasUnitState(UNIT_STATE_LOST_CONTROL) && !player.GetVehicle() && !player.IsFalling() &&
           !player.IsBeingTeleported() && !player.GetCharmerGUID();
}

std::vector<Point> LkTraps(Player& bot, float range)
{
    std::list<Creature*> entries;
    bot.GetCreatureListWithEntryInGrid(entries, NPC_SHADOW_TRAP, range);
    std::vector<Point> traps;
    for (auto* unit : entries)
        if (unit && unit->IsInWorld() && unit->IsAlive() && unit->InSamePhase(&bot) &&
            std::abs(unit->GetPositionZ() - bot.GetPositionZ()) < 5.0f && unit->HasAnyAuras(73530, 73525))
            traps.push_back({unit->GetPositionX(), unit->GetPositionY()});
    return traps;
}

bool LkSafeRegroup(Player& bot, Point to)
{
    Point from{bot.GetPositionX(), bot.GetPositionY()};
    Point center{ICC_LICH_KING_CENTER_POSITION.GetPositionX(), ICC_LICH_KING_CENTER_POSITION.GetPositionY()};
    return IccLichKingNativePolicy::SafeEscape(from, to, center, LkTraps(bot, 110.0f));
}
}  // namespace

bool IccLichKingNativePolicy::LiveCarrier(Player& bot, Unit* unit)
{
    if (!IsLkValkyr(unit) || !unit->IsAlive() || !unit->IsInWorld() || unit->GetMap() != bot.GetMap() ||
        !unit->InSamePhase(&bot) || !bot.GetGroup() || !unit->GetVehicleKit())
        return false;

    // 74445 makes the passenger cast 68985 on the vehicle, not on the passenger.
    auto* vehicle = unit->GetVehicleKit();
    for (auto const& seat : vehicle->Seats)
    {
        Unit* occupant = vehicle->GetPassenger(seat.first);
        auto* passenger = occupant ? occupant->ToPlayer() : nullptr;
        if (!passenger || !passenger->IsAlive() || !passenger->IsInWorld() || passenger->GetGroup() != bot.GetGroup() ||
            !passenger->InSamePhase(&bot))
            continue;

        if (Carrying(IsLkValkyr(unit), passenger->GetVehicleBase() == unit,
                     unit->HasAura(SPELL_HARVEST_SOUL_VALKYR, passenger->GetGUID()),
                     IsHeroicLk(bot.GetRaidDifficulty()), unit->HealthBelowPct(50)))
            return true;
    }
    return false;
}

bool IccLichKingNativePolicy::TrapDanger(Player& bot, Unit* boss)
{
    if (!boss || !boss->IsInCombat() || LichKingPhase(boss) != IccLichKingPolicy::One ||
        !IsHeroicLk(bot.GetRaidDifficulty()) || bot.GetVehicle() || bot.IsFalling() ||
        std::abs(bot.GetPositionZ() - ICC_LICH_KING_CENTER_POSITION.GetPositionZ()) > 4.0f)
        return false;

    for (Point trap : LkTraps(bot, 14.0f))
        if (Distance({bot.GetPositionX(), bot.GetPositionY()}, trap) < 12.0f)
            return true;

    return false;
}

bool IccLichKingShadowTrapAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    if (botAI->HasAura("Necrotic Plague", bot) || !IccLichKingNativePolicy::TrapDanger(*bot, boss))
        return false;

    auto traps = LkTraps(*bot, 35.0f);
    Point from{bot->GetPositionX(), bot->GetPositionY()};
    Point center{ICC_LICH_KING_CENTER_POSITION.GetPositionX(), ICC_LICH_KING_CENTER_POSITION.GetPositionY()};
    for (float step : {4.0f, 8.0f, 12.5f, 16.0f, 20.0f})
    {
        for (int i = 0; i < 24; ++i)
        {
            float angle = std::atan2(center.Y - from.Y, center.X - from.X) + float(i * M_PI / 12.0);
            Point to{from.X + step * std::cos(angle), from.Y + step * std::sin(angle)};
            if (!IccLichKingNativePolicy::SafeEscape(from, to, center, traps))
                continue;

            float z = bot->GetPositionZ();
            bot->UpdateAllowedPositionZ(to.X, to.Y, z);
            if (std::abs(z - bot->GetPositionZ()) > 2.5f || !bot->IsWithinLOS(to.X, to.Y, z))
                continue;

            if (MoveTo(bot->GetMapId(), to.X, to.Y, z, false, false, false, true, MovementPriority::MOVEMENT_FORCED,
                       true, false))
                return true;
        }
    }
    return false;
}

bool IccLichKingNecroticPlagueAction::Execute(Event /*event*/)
{
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (!state.Group)
        return false;

    auto const task = state.Group->Plagues.find(bot->GetGUID());
    if (task == state.Group->Plagues.end())
        return false;

    if (IccLichKingMayDispelPlague(botAI, bot, task->second.Add))
    {
        bot->StopMoving();
        return false;
    }
    Creature* add = bot->GetMap()->GetCreature(task->second.Add);
    bool const delivering = add && add->IsAlive();
    auto nearestPlayer = [&](float x, float y, float z)
    {
        float distance = 200.0f;
        for (auto const& ref : bot->GetMap()->GetPlayers())
        {
            Player* member = ref.GetSource();
            if (member && member != bot && member->IsAlive() && !member->IsGameMaster() && member->InSamePhase(bot))
                distance = std::min(distance, member->GetExactDist(x, y, z));
        }
        return distance;
    };
    struct Destination
    {
        float X, Y, Z, Cost;
    };
    std::vector<Destination> candidates;
    Unit* victim = delivering ? add->GetVictim() : nullptr;
    float const baseAngle = victim ? victim->GetAngle(add) : bot->GetOrientation();
    for (unsigned index = 0; index < 16; ++index)
    {
        float const angle = baseAngle + float(index) * float(M_PI) / 8.0f;
        float const radius = delivering ? 2.5f : 16.0f;
        float const x = (delivering ? add->GetPositionX() : bot->GetPositionX()) + std::cos(angle) * radius;
        float const y = (delivering ? add->GetPositionY() : bot->GetPositionY()) + std::sin(angle) * radius;
        float const z = delivering ? add->GetPositionZ() : bot->GetPositionZ();
        if (std::hypot(x - ICC_LICH_KING_CENTER_POSITION.GetPositionX(),
                       y - ICC_LICH_KING_CENTER_POSITION.GetPositionY()) > 44.0f ||
            !bot->IsWithinLOS(x, y, z))
            continue;
        // Stay on the rear/flank, away from the Horror's tank and frontal.
        if (victim && std::cos(angle - baseAngle) < -0.1f)
            continue;
        float const separation = nearestPlayer(x, y, z);
        if (separation <= (delivering ? 3.0f : 10.0f))
            continue;
        candidates.push_back({x, y, z, bot->GetExactDist(x, y, z)});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](Destination const& left, Destination const& right) { return left.Cost < right.Cost; });
    unsigned attempts = 0;
    for (auto const& destination : candidates)
    {
        if (++attempts > 4)
            break;
        PathGenerator path(bot);
        if (!path.CalculatePath(destination.X, destination.Y, destination.Z) || path.GetPathType() != PATHFIND_NORMAL)
            continue;
        bool safe = true;
        float const initialSeparation = nearestPlayer(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
        for (auto const& point : path.GetPath())
        {
            if (nearestPlayer(point.x, point.y, point.z) + 0.1f < std::min(initialSeparation, 1.5f))
                safe = false;
            for (ObjectGuid guid : state.Group->Defiles)
                if (Unit* defile = botAI->GetUnit(guid))
                    if (defile->GetExactDist2d(point.x, point.y) <
                        GetDefileEffectiveRadius(defile, bot->GetRaidDifficulty()) + 3.0f)
                        safe = false;
        }
        if (!safe)
            continue;
        bot->AttackStop();
        return MoveTo(bot->GetMapId(), destination.X, destination.Y, destination.Z, false, false, false, true,
                      MovementPriority::MOVEMENT_FORCED, true, false);
    }
    return false;
}

bool IccLichKingWinterAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    if (!boss)
        return false;

    if (bot->GetVehicle() || bot->IsFalling() || std::abs(bot->GetPositionZ() - PLATFORM_Z) > 5.0f)
        return false;

    // Skull marking during Remorseless Winter.
    // Priority: Shambling Horror > Raging Spirit (both on MT within 10 yd).
    // Only re-mark when the current skull target is dead/gone.
    if (Group* group = bot->GetGroup(); group && LkMayMark(*bot))
    {
        static constexpr float MARK_RANGE = 10.0f;

        Unit* currentSkull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
        bool const currentValid = currentSkull && currentSkull->IsAlive() && (IsLkShambling(currentSkull->GetEntry()) || IsLkRagingSpirit(currentSkull->GetEntry()));

        if (!currentValid)
        {
            GuidVector const& winterNpcs = AI_VALUE(GuidVector, "nearest hostile npcs");

            Unit* bestShambling = nullptr;
            Unit* bestSpirit    = nullptr;

            for (ObjectGuid const& guid : winterNpcs)
            {
                Unit* unit = botAI->GetUnit(guid);
                if (!unit || !unit->IsAlive())
                    continue;

                Player* actualTank = unit->GetVictim() ? unit->GetVictim()->ToPlayer() : nullptr;
                if (!actualTank || actualTank->GetGroup() != group ||
                    (!PlayerbotAI::IsTank(actualTank) && !PlayerbotAI::IsMainTank(actualTank)))
                    continue;

                if (actualTank->GetDistance(unit) > MARK_RANGE)
                    continue;

                uint32 const entry = unit->GetEntry();
                if (!bestShambling && IsLkShambling(entry))
                    bestShambling = unit;
                else if (!bestSpirit && IsLkRagingSpirit(entry))
                    bestSpirit = unit;

                if (bestShambling)
                    break;
            }

            Unit* markTarget = bestShambling ? bestShambling : bestSpirit;

            if (markTarget)
                group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), markTarget->GetGUID());
            else if (!group->GetTargetIcon(RtiTargetValue::skullIndex).IsEmpty())
                group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), ObjectGuid::Empty);
        }
    }

    // Staging during Remorseless Winter cast: non-tanks converge on ONE shared
    // safe vile spirit anchor and hold for 4s before falling through to the
    // final-spot logic. The chosen anchor is locked-in on first detection of
    // the cast so all bots agree even if defile state shifts mid-cast.
    // Among safe slots VILE_SPIRIT1 and VILE_SPIRIT3, picks
    // the one closest to the group centroid; VILE_SPIRIT2 is fallback only.
    auto& s_winterStage = IcecrownHelpers::IccState(boss->GetInstanceId()).winterStage;
    ObjectGuid const winterKey = boss->GetGUID();

    bool const bossCastingWinter = IccBossCastingRemorselessWinter(boss);

    static constexpr uint32 STAGE_DURATION_MS = 4000;

    // Enter staging block if boss is casting Winter OR a staging entry exists
    // that hasn't yet expired. The cast ends before the aura applies, so we
    // can't rely on bossCastingWinter staying true for the full window.
    uint32 const now = getMSTime();
    auto winterIt = s_winterStage.find(winterKey);
    bool const stageActive = winterIt != s_winterStage.end() &&
                             getMSTimeDiff(winterIt->second.startMs, now) < STAGE_DURATION_MS;

    if (!PlayerbotAI::IsTank(bot) && (bossCastingWinter || stageActive))
    {
        if (winterIt == s_winterStage.end())
        {
            Position const* candidates[2] = {&ICC_LK_VILE_SPIRIT1_POSITION,
                                             &ICC_LK_VILE_SPIRIT3_POSITION};
            Position const centroid = ComputeGroupCentroid(bot);

            Position const* chosen = nullptr;
            float bestDist = std::numeric_limits<float>::max();
            for (Position const* slot : candidates)
            {
                if (!IsPositionSafeFromDefile(slot->GetPositionX(), slot->GetPositionY(),
                                              PLATFORM_Z, 3.0f))
                    continue;

                if (!IsPositionSafeFromShadowTraps(slot->GetPositionX(), slot->GetPositionY()))
                    continue;

                float const d = std::hypot(centroid.GetPositionX() - slot->GetPositionX(),
                                           centroid.GetPositionY() - slot->GetPositionY());
                if (d < bestDist)
                {
                    bestDist = d;
                    chosen = slot;
                }
            }

            if (!chosen &&
                IsPositionSafeFromDefile(ICC_LK_VILE_SPIRIT2_POSITION.GetPositionX(),
                                         ICC_LK_VILE_SPIRIT2_POSITION.GetPositionY(),
                                         PLATFORM_Z, 3.0f) &&
                IsPositionSafeFromShadowTraps(ICC_LK_VILE_SPIRIT2_POSITION.GetPositionX(),
                                              ICC_LK_VILE_SPIRIT2_POSITION.GetPositionY()))
                chosen = &ICC_LK_VILE_SPIRIT2_POSITION;

            winterIt = s_winterStage.emplace(winterKey, IcecrownHelpers::WinterStageState{now, chosen}).first;
        }

        uint32 const elapsed = getMSTimeDiff(winterIt->second.startMs, now);
        Position const* stagePos = winterIt->second.pos;

        if (stagePos && elapsed < STAGE_DURATION_MS)
        {
            static constexpr float STAGE_TOLERANCE = 3.0f;
            auto& s_stageInbound = IcecrownHelpers::IccState(bot->GetInstanceId()).winterStageInbound;
            ObjectGuid const stageKey = bot->GetGUID();
            float const dist = bot->GetDistance2d(stagePos->GetPositionX(), stagePos->GetPositionY());
            if (dist > STAGE_TOLERANCE)
            {
                if (!s_stageInbound[stageKey])
                {
                    bot->AttackStop();
                    bot->CastStop();
                    bot->SetTarget(ObjectGuid::Empty);
                    context->GetValue<Unit*>("current target")->Set(nullptr);
                    botAI->Reset();
                    s_stageInbound[stageKey] = true;
                }
                return TryMoveToPosition(stagePos->GetPositionX(), stagePos->GetPositionY(), PLATFORM_Z, true);
            }
            else
            {
                s_stageInbound[stageKey] = false;
                bot->StopMoving();
            }
            return false;
        }
    }
    else if (!bossCastingWinter && !stageActive)
    {
        // Only clear when no staging window is active (timer expired AND not
        // re-casting). This keeps the staging entry alive across the brief
        // gap between cast end and aura application, and prevents tanks from
        // wiping the entry mid-staging (tanks always hit this branch).
        s_winterStage.erase(winterKey);
    }

    // Defile evacuation has absolute priority over everything else
    if (!IsPositionSafeFromDefile(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), 3.0f))
    {
        Position const& safePos = PlayerbotAI::IsTank(bot) ? *GetMainTankPosition() : *GetMainTankRangedPosition();

        return TryMoveToPosition(safePos.GetPositionX(), safePos.GetPositionY(), PLATFORM_Z, true);
    }

    // Keep an approaching sphere away from the victim while the assigned shooter handles it.
    if (!PlayerbotAI::IsTank(bot))
    {
        GuidVector const& sphereNpcs = AI_VALUE(GuidVector, "nearest hostile npcs");
        for (ObjectGuid const& guid : sphereNpcs)
        {
            Unit* sphere = botAI->GetUnit(guid);
            if (!sphere || !sphere->IsAlive() || !IsIceSphere(sphere->GetEntry()))
                continue;

            if (sphere->GetVictim() != bot)
                continue;

            if (bot->GetExactDist2d(sphere) < 18.0f)
            {
                float const away = sphere->GetAngle(bot);
                for (float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f})
                {
                    float const x = bot->GetPositionX() + std::cos(away + turn) * 10.0f;
                    float const y = bot->GetPositionY() + std::sin(away + turn) * 10.0f;
                    if (std::hypot(x - sphere->GetPositionX(), y - sphere->GetPositionY()) >
                            bot->GetExactDist2d(sphere) + 2.0f &&
                        TryMoveToPosition(x, y, PLATFORM_Z, true, sphere))
                        return true;
                }
                return false;
            }

            Position const& meleePos = *GetMainTankPosition();
            Position const& rangedPos = *GetMainTankRangedPosition();
            float const midX = (meleePos.GetPositionX() + rangedPos.GetPositionX()) * 0.5f;
            float const midY = (meleePos.GetPositionY() + rangedPos.GetPositionY()) * 0.5f;

            static constexpr float SPHERE_HOLD_TOLERANCE = 2.0f;
            if (bot->GetDistance2d(midX, midY) > SPHERE_HOLD_TOLERANCE)
                TryMoveToPosition(midX, midY, PLATFORM_Z, true);
            else
                bot->StopMoving();
            return false;
        }
    }

    ClearInvalidTarget();
    HandlePetManagement();

    if (PlayerbotAI::IsTank(bot))
        HandleTankPositioning();
    else if (!PlayerbotAI::IsRanged(bot))
    {
        // Non-tank melee:
        //   - MT at the frost anchor with an add (shambling/spirit) within
        //     5y of him: adds are in place, flank them.
        //   - Otherwise: wait at midpoint between melee and ranged anchors
        //     (the ice sphere hold spot), close enough to engage once adds
        //     settle, far enough not to eat frontals while MT drags them.
        // Never pulled to MT/melee anchor.
        Unit* mainTank = LichKingMainTankTarget(botAI);
        bool addNearTank = false;
        bool tankInPlace = false;

        if (mainTank && mainTank->IsAlive())
        {
            static constexpr float TANK_IN_PLACE_RANGE = 10.0f;
            Position const& frostPos = *GetMainTankPosition();
            tankInPlace = mainTank->GetDistance2d(frostPos.GetPositionX(),
                                                  frostPos.GetPositionY()) <= TANK_IN_PLACE_RANGE;

            GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
            for (ObjectGuid const& guid : npcs)
            {
                Unit* add = botAI->GetUnit(guid);
                if (!add || !add->IsAlive())
                    continue;
                if (!IsLkShambling(add->GetEntry()) && !IsLkRagingSpirit(add->GetEntry()))
                    continue;
                if (add->GetDistance2d(mainTank) <= 5.0f)
                {
                    addNearTank = true;
                    break;
                }
            }
        }

        if (addNearTank && tankInPlace)
            HandleMeleePositioning();
        else
        {
            Position const& meleePos  = *GetMainTankPosition();
            Position const& rangedPos = *GetMainTankRangedPosition();
            float const midX = (meleePos.GetPositionX() + rangedPos.GetPositionX()) * 0.5f;
            float const midY = (meleePos.GetPositionY() + rangedPos.GetPositionY()) * 0.5f;

            static constexpr float MID_TOLERANCE = 2.0f;
            if (bot->GetDistance2d(midX, midY) > MID_TOLERANCE)
                TryMoveToPosition(midX, midY, PLATFORM_Z, true);
            else
                bot->StopMoving();
            return false;
        }
    }
    else
        HandleRangedPositioning();

    return false;
}

bool IccLichKingWinterAction::ClearInvalidTarget()
{
    Unit* currentTarget = AI_VALUE(Unit*, "current target");
    if (!currentTarget)
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    bool doClear = false;

    // Bots must not fight the boss during Remorseless Winter
    if (boss && currentTarget == boss)
        doClear = true;

    // Tanks must not chase ice spheres
    if (PlayerbotAI::IsTank(bot) && IsIceSphere(currentTarget->GetEntry()))
        doClear = true;

    if (doClear)
    {
        context->GetValue<Unit*>("current target")->Set(nullptr);
        bot->AttackStop();
        bot->SetTarget(ObjectGuid::Empty);
        return true;
    }

    return false;
}

Position const* IccLichKingWinterAction::GetMainTankPosition()
{
    // Use group centroid so the chosen frost slot follows the majority of the
    // raid, not the tanks. Non-tanks can't survive Remorseless Winter ticks
    // while traversing the platform, so dragging them to a far slot just
    // because tanks parked there gets them killed. Tanks tolerate a few
    // ticks and will reroute to the majority slot too.
    Position ref = ComputeGroupCentroid(bot);

    return &SelectClosestOf3(ref, ICC_LK_FROST1_POSITION, ICC_LK_FROST2_POSITION, ICC_LK_FROST3_POSITION);
}

Position const* IccLichKingWinterAction::GetMainTankRangedPosition()
{
    Position const* melee = GetMainTankPosition();

    if (melee == &ICC_LK_FROST1_POSITION)
        return &ICC_LK_FROSTR1_POSITION;
    if (melee == &ICC_LK_FROST2_POSITION)
        return &ICC_LK_FROSTR2_POSITION;

    return &ICC_LK_FROSTR3_POSITION;
}

bool IccLichKingWinterAction::IsPositionSafeFromDefile(float x, float y, float /*z*/, float minSafeDistance) const
{
    static constexpr float SAFETY_MARGIN = 3.0f;

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive() || unit->GetEntry() != DEFILE_NPC_ID)
            continue;

        float const currentRadius = GetDefileEffectiveRadius(unit, bot->GetRaidDifficulty());

        float const dx = x - unit->GetPositionX();
        float const dy = y - unit->GetPositionY();

        if (std::sqrt(dx * dx + dy * dy) < currentRadius + SAFETY_MARGIN + minSafeDistance)
            return false;
    }

    return true;
}

bool IccLichKingWinterAction::IsPositionSafeFromShadowTraps(float x, float y) const
{
    for (Point trap : LkTraps(*bot, 150.0f))
        if (IccLichKingNativePolicy::Distance({x, y}, trap) < 12.0f)
            return false;

    return true;
}

bool IccLichKingWinterAction::TryMoveToPosition(float targetX, float targetY, float targetZ, bool forced,
                                                Unit const* avoid)
{
    float const px = bot->GetPositionX();
    float const py = bot->GetPositionY();
    float const length = std::hypot(targetX - px, targetY - py);
    if (length < 0.1f)
        return false;

    struct Hazard
    {
        float X;
        float Y;
        float Radius;
    };
    std::vector<Hazard> hazards;
    for (ObjectGuid guid : AI_VALUE(GuidVector, "nearest hostile npcs"))
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive())
            continue;
        if (unit->GetEntry() == DEFILE_NPC_ID)
            hazards.push_back({unit->GetPositionX(), unit->GetPositionY(),
                               GetDefileEffectiveRadius(unit, bot->GetRaidDifficulty()) + 3.0f});
    }
    for (Point trap : LkTraps(*bot, 150.0f))
        hazards.push_back({trap.X, trap.Y, 12.0f});
    auto safe = [&](float x, float y)
    {
        if (std::hypot(x - ICC_LICH_KING_CENTER_POSITION.GetPositionX(),
                       y - ICC_LICH_KING_CENTER_POSITION.GetPositionY()) > 67.0f)
            return false;
        if (avoid)
        {
            float previous = bot->GetExactDist2d(avoid);
            for (unsigned sample = 1; sample <= 12; ++sample)
            {
                float const t = float(sample) / 12.0f;
                float const separation = avoid->GetExactDist2d(px + (x - px) * t, py + (y - py) * t);
                if (separation <= previous)
                    return false;
                previous = separation;
            }
        }
        if (!bot->IsWithinLOS(x, y, targetZ))
            return false;
        for (auto const& hazard : hazards)
        {
            float const start = std::hypot(px - hazard.X, py - hazard.Y);
            float previous = start;
            for (unsigned sample = 1; sample <= 12; ++sample)
            {
                float const t = float(sample) / 12.0f;
                float const distance = std::hypot(px + (x - px) * t - hazard.X, py + (y - py) * t - hazard.Y);
                // Existing exposure may only decrease along the escape path.
                if (distance < hazard.Radius && (start >= hazard.Radius || distance <= previous))
                    return false;
                previous = distance;
            }
            if (previous < hazard.Radius)
                return false;
        }
        return true;
    };
    MovementPriority const priority = forced ? MovementPriority::MOVEMENT_FORCED : MovementPriority::MOVEMENT_COMBAT;
    if (safe(targetX, targetY))
        return MoveTo(bot->GetMapId(), targetX, targetY, targetZ, false, false, false, true, priority, true, false);

    float const angle = std::atan2(targetY - py, targetX - px);
    for (float distance : {8.0f, 16.0f, 24.0f, 32.0f})
        for (unsigned turn = 0; turn < 16; ++turn)
        {
            float const direction = angle + float(turn) * float(M_PI) / 8.0f;
            float const x = px + std::cos(direction) * distance;
            float const y = py + std::sin(direction) * distance;
            if (safe(x, y))
                return MoveTo(bot->GetMapId(), x, y, targetZ, false, false, false, true, priority, true, false);
        }
    return false;
}

bool IccLichKingWinterAction::IsValidCollectibleAdd(Unit* unit) const
{
    return IsLkCollectibleAdd(unit);
}

bool IccLichKingWinterAction::HandleTankPositioning()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    if (!boss)
        return false;

    Position frostPos = *GetMainTankPosition();
    if (!LichKingMainTank(botAI))
    {
        Position const& ranged = *GetMainTankRangedPosition();
        float const dx = frostPos.GetPositionX() - ranged.GetPositionX();
        float const dy = frostPos.GetPositionY() - ranged.GetPositionY();
        float const length = std::hypot(dx, dy);
        if (length > 0.1f)
            frostPos.Relocate(frostPos.GetPositionX() - dy / length * 10.0f,
                              frostPos.GetPositionY() + dx / length * 10.0f, frostPos.GetPositionZ());
    }
    static constexpr float FROST_AT_POS_TOLERANCE = 3.0f;

    if (LichKingMainTank(botAI))
    {
        float const dist = bot->GetDistance2d(frostPos.GetPositionX(), frostPos.GetPositionY());
        auto& s_mtInbound = IcecrownHelpers::IccState(bot->GetInstanceId()).mtAddInbound;
        ObjectGuid const mtKey = bot->GetGUID();

        // Hysteresis: converge to 3y once, then add management owns movement
        // within a 12y leash. A single threshold flip-flops: orienting steps
        // push past 3y and the walk-back (with its reset) yanks him straight
        // back every other tick.
        static constexpr float FROST_LEASH = 12.0f;

        if (dist > (s_mtInbound[mtKey] ? FROST_AT_POS_TOLERANCE : FROST_LEASH))
        {
            if (!s_mtInbound[mtKey])
            {
                bot->AttackStop();
                bot->CastStop();
                bot->SetTarget(ObjectGuid::Empty);
                context->GetValue<Unit*>("current target")->Set(nullptr);
                botAI->Reset();
                s_mtInbound[mtKey] = true;
            }
            TryMoveToPosition(frostPos.GetPositionX(), frostPos.GetPositionY(), PLATFORM_Z, true);
            return false;
        }

        s_mtInbound[mtKey] = false;
        return HandleMainTankAddManagement(boss, &frostPos);
    }

    if (PlayerbotAI::IsTank(bot))
        return HandleAssistTankAddManagement(boss, &frostPos);

    return false;
}

bool IccLichKingWinterAction::HandleMeleePositioning()
{
    // Frost engagement zone: bots within MELEE_FLANK_RADIUS of the frost anchor
    // are considered "engaged" and trusted to flank. Outside, they're inbound
    // and may need to wait at the ranged anchor for MT to gain control.
    static constexpr float MELEE_FLANK_RADIUS = 10.0f;
    Position const& tankPos = *GetMainTankPosition();
    float const distToPos = bot->GetDistance2d(tankPos.GetPositionX(), tankPos.GetPositionY());

    // Transition guard: only retreat to ranged frost position if the bot is
    // still inbound (outside the engagement zone) AND a nearby Shambling is
    // not yet under MT control. Once engaged, trust flank logic — no retreats.
    if (distToPos > MELEE_FLANK_RADIUS)
    {
        Unit* mainTank = LichKingMainTankTarget(botAI);
        if (mainTank && mainTank->IsAlive())
        {
            static constexpr float NEARBY_SHAMBLING_RANGE = 10.0f;
            GuidVector const& transNpcs = AI_VALUE(GuidVector, "nearest hostile npcs");
            bool nearbyShamblingLoose = false;

            for (ObjectGuid const& guid : transNpcs)
            {
                Unit* add = botAI->GetUnit(guid);
                if (!add || !add->IsAlive())
                    continue;

                if (!IsLkShambling(add->GetEntry()))
                    continue;

                if (bot->GetExactDist2d(add) > NEARBY_SHAMBLING_RANGE)
                    continue;

                Unit* victim = add->GetVictim();
                if (!victim || !victim->IsPlayer() || !victim->IsAlive() || victim->GetMap() != bot->GetMap() ||
                    !victim->ToPlayer()->GetGroup() || victim->ToPlayer()->GetGroup() != bot->GetGroup() ||
                    (!PlayerbotAI::IsTank(victim->ToPlayer()) && victim != mainTank))
                {
                    nearbyShamblingLoose = true;
                    break;
                }
            }

            if (nearbyShamblingLoose)
            {
                Position const& rangedPos = *GetMainTankRangedPosition();
                TryMoveToPosition(rangedPos.GetPositionX(), rangedPos.GetPositionY(), PLATFORM_Z, true);
                return false;
            }
        }
    }

    // No re-anchor to tank position: flanking owns positioning. Pulling melee
    // toward MT during winter puts bots in front of shamblings (frontal cone).

    // Only adds within MT_ADD_RANGE of the main tank are valid melee targets.
    // Adds further out are not under tank control — engaging them puts bots
    // in front of unrooted shamblings.
    static constexpr float MT_ADD_RANGE = 5.0f;
    Unit* mainTank = LichKingMainTankTarget(botAI);

    auto addNearMT = [&](Unit* add) -> bool
    {
        Unit* tank = add ? add->GetVictim() : nullptr;
        Player* player = tank ? tank->ToPlayer() : nullptr;
        return player && player->IsAlive() && player->GetMap() == bot->GetMap() &&
               player->GetGroup() == bot->GetGroup() && (PlayerbotAI::IsTank(player) || player == mainTank) &&
               add->GetDistance2d(player) <= MT_ADD_RANGE;
    };

    // Acquire a valid add target
    Unit* currentTarget = AI_VALUE(Unit*, "current target");
    if (!currentTarget || !currentTarget->IsAlive() ||
        !IsLkCollectibleAdd(currentTarget) || IsIceSphere(currentTarget->GetEntry()) ||
        !addNearMT(currentTarget))
    {
        Unit* newTarget = nullptr;

        // Priority: skull-marked target (only if near MT)
        if (Group* group = bot->GetGroup())
        {
            Unit* skull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
            if (skull && skull->IsAlive() && IsLkCollectibleAdd(skull) && addNearMT(skull))
                newTarget = skull;
        }

        // Fallback: nearest valid add within MT range
        if (!newTarget)
        {
            GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
            float closestDist = FLT_MAX;

            for (ObjectGuid const& guid : npcs)
            {
                Unit* add = botAI->GetUnit(guid);
                if (!IsLkCollectibleAdd(add))
                    continue;
                if (!addNearMT(add))
                    continue;

                float const d = bot->GetDistance(add);
                if (d < closestDist)
                {
                    closestDist = d;
                    newTarget = add;
                }
            }
        }

        if (!newTarget)
            return false;

        context->GetValue<Unit*>("current target")->Set(newTarget);
        bot->SetTarget(newTarget->GetGUID());
        currentTarget = newTarget;
    }

    // A flank slot must be out of the frontal cone of EVERY nearby shambling
    // and spirit, not just the current target: their frontals hit whoever
    // stands in them regardless of who the bot is attacking.
    GuidVector const& coneNpcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    auto inAddFrontalCone = [&](float x, float y) -> bool
    {
        static constexpr float ADD_CONE_RANGE = 15.0f;
        static constexpr float ADD_FRONTAL_ARC = 2.0f * float(M_PI) / 3.0f;
        Position const slot(x, y);

        for (ObjectGuid const& guid : coneNpcs)
        {
            Unit* add = botAI->GetUnit(guid);
            if (!add || !add->IsAlive())
                continue;

            uint32 const entry = add->GetEntry();
            if (!IsLkShambling(entry) && !IsLkRagingSpirit(entry))
                continue;

            if (add->GetExactDist2d(x, y) > ADD_CONE_RANGE)
                continue;

            if (add->HasInArc(ADD_FRONTAL_ARC, &slot))
                return true;
        }

        return false;
    };

    // Settle band: if a candidate flank slot is safe AND the bot is already
    // within FLANK_SETTLE_DIST of it, stay put and attack — no per-tick step
    // (prevents back-and-forth jitter near the slot).
    static constexpr float FLANK_SETTLE_DIST = 2.0f;

    // Position behind the current melee target using mainTank→add vector
    if (mainTank && mainTank->IsAlive())
    {
        float const vecX = currentTarget->GetPositionX() - mainTank->GetPositionX();
        float const vecY = currentTarget->GetPositionY() - mainTank->GetPositionY();
        float const vecLen = std::hypot(vecX, vecY);

        if (vecLen > 0.1f)
        {
            float const dirX = vecX / vecLen;
            float const dirY = vecY / vecLen;

            static constexpr std::array<float, 5> Arcs = {0.0f, 0.35f, -0.35f, 0.70f, -0.70f};

            for (float const arc : Arcs)
            {
                float const cosA = std::cos(arc);
                float const sinA = std::sin(arc);
                float const rotX = dirX * cosA - dirY * sinA;
                float const rotY = dirX * sinA + dirY * cosA;

                float const destX = currentTarget->GetPositionX() + rotX * BEHIND_DISTANCE;
                float const destY = currentTarget->GetPositionY() + rotY * BEHIND_DISTANCE;

                float const bDx = destX - bot->GetPositionX();
                float const bDy = destY - bot->GetPositionY();
                float const bDist = std::hypot(bDx, bDy);

                if (!IsPositionSafeFromDefile(destX, destY, bot->GetPositionZ(), 2.0f))
                    continue;
                if (!bot->IsWithinLOS(destX, destY, bot->GetPositionZ()))
                    continue;
                if (inAddFrontalCone(destX, destY))
                    continue;

                if (bDist < FLANK_SETTLE_DIST)
                {
                    bot->SetFacingToObject(currentTarget);
                    Attack(currentTarget);
                    return false;
                }

                float const step = std::min(1.25f, bDist);
                TryMoveToPosition(bot->GetPositionX() + (bDx / bDist) * step, bot->GetPositionY() + (bDy / bDist) * step, bot->GetPositionZ(), true);
                return false;
            }
        }
    }

    // Fallback: stored orientation-based angles
    static constexpr std::array<float, 6> BehindAngles =
    {
        float(M_PI),           // 180° directly behind
        float(M_PI) * 0.75f,   // 135° left-rear flank
        float(M_PI) * 1.25f,   // 225° right-rear flank
        float(M_PI) * 0.5f,    // 90°  left flank
        float(M_PI) * 1.5f,    // 270° right flank
        float(M_PI) * 0.875f,  // 157° closer left-rear
    };

    for (float const angleOffset : BehindAngles)
    {
        float const angle = currentTarget->GetOrientation() + angleOffset;
        float const destX = currentTarget->GetPositionX() + std::cos(angle) * BEHIND_DISTANCE;
        float const destY = currentTarget->GetPositionY() + std::sin(angle) * BEHIND_DISTANCE;

        float const bDx = destX - bot->GetPositionX();
        float const bDy = destY - bot->GetPositionY();
        float const bDist = std::hypot(bDx, bDy);

        if (!IsPositionSafeFromDefile(destX, destY, bot->GetPositionZ(), 2.0f))
            continue;
        if (!bot->IsWithinLOS(destX, destY, bot->GetPositionZ()))
            continue;
        if (inAddFrontalCone(destX, destY))
            continue;

        if (bDist < FLANK_SETTLE_DIST)
        {
            bot->SetFacingToObject(currentTarget);
            Attack(currentTarget);
            return false;
        }

        float const step = std::min(1.25f, bDist);
        TryMoveToPosition(bot->GetPositionX() + (bDx / bDist) * step,
                          bot->GetPositionY() + (bDy / bDist) * step,
                          bot->GetPositionZ(), true);
        return false;
    }

    bot->SetFacingToObject(currentTarget);
    Attack(currentTarget);
    return false;
}

bool IccLichKingWinterAction::HandleRangedPositioning()
{
    Position const& targetPos = *GetMainTankRangedPosition();

    // Evacuate defile first
    if (!IsPositionSafeFromDefile(bot->GetPositionX(), bot->GetPositionY(),
                                  bot->GetPositionZ(), 3.0f))
    {
        TryMoveToPosition(targetPos.GetPositionX(), targetPos.GetPositionY(), PLATFORM_Z, true);
        return false;
    }

    // Move to ranged frost position. Clear target + reset only on the FIRST
    // tick of the inbound phase — otherwise we cancel the bot's own movement
    // every tick and it ends up walking 1y per cycle.
    auto& s_rangedInbound = IcecrownHelpers::IccState(bot->GetInstanceId()).rangedInbound;
    ObjectGuid const rangedKey = bot->GetGUID();
    bool const farFromAnchor =
        bot->GetDistance2d(targetPos.GetPositionX(), targetPos.GetPositionY()) > 2.0f;

    if (farFromAnchor)
    {
        bool const wasInbound = s_rangedInbound[rangedKey];
        if (!wasInbound)
        {
            bot->AttackStop();
            bot->CastStop();
            bot->SetTarget(ObjectGuid::Empty);
            context->GetValue<Unit*>("current target")->Set(nullptr);
            botAI->Reset();
            s_rangedInbound[rangedKey] = true;
        }
        TryMoveToPosition(targetPos.GetPositionX(), targetPos.GetPositionY(), PLATFORM_Z, true);
        // Skip target acquisition while inbound — Attack() would cancel movement.
        return false;
    }

    s_rangedInbound[rangedKey] = false;

    if (!PlayerbotAI::IsRangedDps(bot))
        return false;

    static constexpr float SPHERE_RANGE = 40.0f;

    // Keep attacking current sphere if still alive and in range
    Unit* cur = bot->GetVictim();
    if (cur && cur->IsAlive() && IsIceSphere(cur->GetEntry()) && LichKingOwnsSphere(botAI, cur) &&
        bot->GetDistance(cur) <= SPHERE_RANGE)
    {
        bot->SetFacingToObject(cur);
        Attack(cur);
        return false;
    }

    // Drop stale sphere target
    if (cur && IsIceSphere(cur->GetEntry()))
    {
        bot->AttackStop();
        bot->SetTarget(ObjectGuid::Empty);
    }

    // Find the nearest sphere within range
    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    Unit* nearestSphere = nullptr;
    float nearestDist = SPHERE_RANGE;

    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive() || !IsIceSphere(unit->GetEntry()) || !LichKingOwnsSphere(botAI, unit))
            continue;

        float const d = bot->GetDistance(unit);
        if (d < nearestDist)
        {
            nearestDist = d;
            nearestSphere = unit;
        }
    }

    if (nearestSphere)
    {
        bot->SetTarget(nearestSphere->GetGUID());
        bot->SetFacingToObject(nearestSphere);
        Attack(nearestSphere);
        return true;
    }

    // No spheres — engage skull-marked add or nearest valid add
    Unit* addTarget = nullptr;
    if (Group* group = bot->GetGroup())
    {
        Unit* skull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
        if (skull && skull->IsAlive() && IsLkCollectibleAdd(skull))
            addTarget = skull;
    }

    if (!addTarget)
    {
        float closestDist = SPHERE_RANGE;
        for (ObjectGuid const& guid : npcs)
        {
            Unit* add = botAI->GetUnit(guid);
            if (!IsLkCollectibleAdd(add))
                continue;

            float const d = bot->GetDistance(add);
            if (d < closestDist)
            {
                closestDist = d;
                addTarget = add;
            }
        }
    }

    if (addTarget)
    {
        context->GetValue<Unit*>("current target")->Set(addTarget);
        bot->SetTarget(addTarget->GetGUID());
        bot->SetFacingToObject(addTarget);
        Attack(addTarget);
        return true;
    }

    return false;
}

bool IccLichKingWinterAction::HandleMainTankAddManagement(Unit*, Position const* frostPos)
{
    static constexpr float ENGAGE_RADIUS = 12.0f;
    static constexpr float TAUNT_RADIUS = 30.0f;

    bool hasAliveAssistTank = false;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
        {
            Player* member = itr->GetSource();
            if (member && member->IsAlive() && member != bot && PlayerbotAI::IsAssistTank(member))
            {
                hasAliveAssistTank = true;
                break;
            }
        }
    }

    GuidVector const& targets = AI_VALUE(GuidVector, "possible targets");

    Unit* targetAdd = nullptr;

    auto typeRank = [](Unit* u) -> int
    {
        uint32 const e = u->GetEntry();
        if (IsLkShambling(e))
            return 2;
        if (IsLkRagingSpirit(e))
            return 1;
        return 0;
    };

    auto rescueRank = [&](Unit* u) -> int
    {
        Unit* v = u->GetVictim();
        return v && v->IsPlayer() && !PlayerbotAI::IsTank(v->ToPlayer()) ? 1 : 0;
    };

    auto better = [&](Unit* cand, Unit* cur) -> bool
    {
        if (!cur)
            return true;
        int const tc = typeRank(cand);
        int const tr = typeRank(cur);
        if (tc != tr)
            return tc > tr;
        int const rc = rescueRank(cand);
        int const rr = rescueRank(cur);
        if (rc != rr)
            return rc > rr;
        return bot->GetDistance(cand) < bot->GetDistance(cur);
    };

    for (ObjectGuid const& guid : targets)
    {
        Unit* add = botAI->GetUnit(guid);
        if (!IsLkCollectibleAdd(add) || !LichKingOwnsAdd(botAI, add))
            continue;

        float const addDist = bot->GetDistance(add);
        float const maxEngage = hasAliveAssistTank ? ENGAGE_RADIUS : 25.0f;

        Unit* victim = add->GetVictim();

        if (victim != bot && addDist <= TAUNT_RADIUS)
            IccCastClassTaunt(bot, botAI, add);

        if (addDist > maxEngage)
            continue;

        if (better(add, targetAdd))
            targetAdd = add;
    }

    if (!targetAdd)
    {
        Unit* cur = bot->GetVictim();
        if (cur && !IsLkCollectibleAdd(cur))
            bot->SetTarget(ObjectGuid::Empty);
        return false;
    }

    {
        static constexpr float HOLD_REACH = 3.0f;
        static constexpr float HOLD_TOL   = 1.5f;

        Position const& rangedPos = *GetMainTankRangedPosition();

        // Only step when some add on us is deeper (farther from the ranged
        // anchor) than we are. Chasing centroid + away unconditionally is a
        // treadmill: adds follow every step, dragging the centroid along.
        float const botRadial = bot->GetDistance2d(rangedPos.GetPositionX(), rangedPos.GetPositionY());
        bool behindAll = true;

        float sumX = 0.0f;
        float sumY = 0.0f;
        int count = 0;
        for (ObjectGuid const& guid : targets)
        {
            Unit* add = botAI->GetUnit(guid);
            if (!add || !add->IsAlive())
                continue;

            uint32 const entry = add->GetEntry();
            if (!IsLkShambling(entry) && !IsLkRagingSpirit(entry))
                continue;

            if (add->GetVictim() != bot)
                continue;

            sumX += add->GetPositionX();
            sumY += add->GetPositionY();
            ++count;

            if (add->GetDistance2d(rangedPos.GetPositionX(), rangedPos.GetPositionY()) > botRadial + 1.0f)
                behindAll = false;
        }

        float cx = count > 0 ? sumX / count : targetAdd->GetPositionX();
        float cy = count > 0 ? sumY / count : targetAdd->GetPositionY();

        float awayNx = cx - rangedPos.GetPositionX();
        float awayNy = cy - rangedPos.GetPositionY();
        float const awayLen = std::hypot(awayNx, awayNy);

        if (awayLen > 0.5f)
        {
            awayNx /= awayLen;
            awayNy /= awayLen;
        }
        else
        {
            float const fdx = frostPos->GetPositionX() - rangedPos.GetPositionX();
            float const fdy = frostPos->GetPositionY() - rangedPos.GetPositionY();
            float const flen = std::hypot(fdx, fdy);
            awayNx = flen > 0.01f ? fdx / flen : 1.0f;
            awayNy = flen > 0.01f ? fdy / flen : 0.0f;
        }

        float const holdX = cx + awayNx * HOLD_REACH;
        float const holdY = cy + awayNy * HOLD_REACH;

        if (!behindAll && bot->GetDistance2d(holdX, holdY) > HOLD_TOL)
            TryMoveToPosition(holdX, holdY, PLATFORM_Z, false);
    }

    bot->SetTarget(targetAdd->GetGUID());
    bot->SetFacingToObject(targetAdd);
    Attack(targetAdd);
    return false;
}

bool IccLichKingWinterAction::HandleAssistTankAddManagement(Unit*, Position const* frostPos)
{
    static constexpr float FROST_TOL = 3.0f;
    static constexpr float MELE_RANGE = 5.0f;
    static constexpr float TAUNT_RADIUS = 30.0f;

    GuidVector const& targets = AI_VALUE(GuidVector, "possible targets");

    Unit* mainTank = LichKingMainTankTarget(botAI);

    std::vector<Unit*> addsOnUs;
    std::vector<Unit*> addsLoose;

    for (ObjectGuid const& guid : targets)
    {
        Unit* add = botAI->GetUnit(guid);
        if (!IsLkCollectibleAdd(add) || !LichKingOwnsAdd(botAI, add))
            continue;

        Unit* victim = add->GetVictim();

        // Skip adds already securely held by the main tank
        if (mainTank && victim && victim->GetGUID() == mainTank->GetGUID())
            continue;

        if (victim == bot)
            addsOnUs.push_back(add);
        else
            addsLoose.push_back(add);
    }

    // adds are on us — walk back to frost position
    if (!addsOnUs.empty())
    {
        float const distToFrost = bot->GetExactDist2d(frostPos->GetPositionX(),
                                                       frostPos->GetPositionY());
        if (distToFrost > FROST_TOL)
            TryMoveToPosition(frostPos->GetPositionX(), frostPos->GetPositionY(), PLATFORM_Z, true);

        // Maintain combat target on the way back
        Unit* currentTarget = bot->GetVictim();
        bool keepCurrent = false;

        if (currentTarget && currentTarget->IsAlive())
        {
            for (Unit* add : addsOnUs)
            {
                if (add->GetGUID() == currentTarget->GetGUID())
                {
                    keepCurrent = true;
                    break;
                }
            }
        }

        if (!keepCurrent)
        {
            currentTarget = nullptr;

            // Prefer shambling as combat target
            for (Unit* add : addsOnUs)
            {
                if (IsLkShambling(add->GetEntry()))
                {
                    currentTarget = add;
                    break;
                }
            }

            if (!currentTarget)
                currentTarget = addsOnUs.front();
        }

        if (currentTarget)
        {
            bot->SetTarget(currentTarget->GetGUID());
            bot->SetFacingToObject(currentTarget);
            Attack(currentTarget);
        }

        return false;
    }

    // return to frost position if we drifted
    float const distToFrost = bot->GetExactDist2d(frostPos->GetPositionX(),
                                                   frostPos->GetPositionY());
    if (distToFrost > FROST_TOL)
    {
        botAI->Reset();
        TryMoveToPosition(frostPos->GetPositionX(), frostPos->GetPositionY(), PLATFORM_Z, true);

        Unit* cur = bot->GetVictim();
        if (cur && !IsLkCollectibleAdd(cur))
            bot->SetTarget(ObjectGuid::Empty);
        return false;
    }

    // at frost position, collect the nearest loose add
    Unit* targetAdd = nullptr;
    float closestDist = FLT_MAX;

    // Priority 1: rescue add attacking a non-tank
    for (Unit* add : addsLoose)
    {
        Unit* victim = add->GetVictim();
        if (victim && victim->IsPlayer() && !PlayerbotAI::IsTank(victim->ToPlayer()))
        {
            float const dist = bot->GetDistance(add);
            if (dist < closestDist)
            {
                closestDist = dist;
                targetAdd = add;
            }
        }
    }

    // Priority 2: any loose add
    if (!targetAdd)
    {
        for (Unit* add : addsLoose)
        {
            float const dist = bot->GetDistance(add);
            if (dist < closestDist)
            {
                closestDist = dist;
                targetAdd = add;
            }
        }
    }

    if (!targetAdd)
    {
        Unit* cur = bot->GetVictim();
        if (cur && !IsLkCollectibleAdd(cur))
            bot->SetTarget(ObjectGuid::Empty);

        // No loose adds — idle at frost pos but allow lower-priority actions to run
        return false;
    }

    IccCastClassTaunt(bot, botAI, targetAdd);

    // Also taunt other loose adds in range
    for (Unit* add : addsLoose)
    {
        if (add == targetAdd)
            continue;
        if (bot->GetExactDist2d(add) <= TAUNT_RADIUS)
            IccCastClassTaunt(bot, botAI, add);
    }

    bot->SetTarget(targetAdd->GetGUID());

    if (closestDist > MELE_RANGE)
    {
        botAI->Reset();
        TryMoveToPosition(targetAdd->GetPositionX(), targetAdd->GetPositionY(), PLATFORM_Z, false);
    }
    else
    {
        bot->SetFacingToObject(targetAdd);
        Attack(targetAdd);
    }

    return false;
}

bool IccLichKingWinterAction::HandlePetManagement()
{
    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsAlive())
        return false;

    CharmInfo* ci = pet->GetCharmInfo();
    if (!ci)
        return false;

    if (PlayerbotAI::IsHeal(bot))
    {
        if (ci->GetCommandState() != COMMAND_FOLLOW)
        {
            pet->AttackStop();
            pet->CastStop();
            pet->GetMotionMaster()->MoveFollow(bot, PET_FOLLOW_DIST, pet->GetFollowAngle());
            ci->SetCommandState(COMMAND_FOLLOW);
            ci->SetIsCommandAttack(false);
            ci->SetIsAtStay(false);
            ci->SetIsReturning(true);
            ci->SetIsCommandFollow(true);
            ci->SetIsFollowing(false);
            ci->RemoveStayPosition();
        }
        return false;
    }

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    Unit* bestTarget = nullptr;
    int bestPriority = -1;
    float bestHpPct = 101.0f;

    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive())
            continue;

        uint32 const entry = unit->GetEntry();
        int priority = -1;

        if (IsLkShambling(entry))
            priority = 3;
        else if (IsLkRagingSpirit(entry))
            priority = 2;
        else if (IsIceSphere(entry))
            priority = 1;

        if (priority < 0)
            continue;

        float const hp = unit->GetHealthPct();
        if (priority > bestPriority || (priority == bestPriority && hp < bestHpPct))
        {
            bestPriority = priority;
            bestHpPct = hp;
            bestTarget = unit;
        }
    }

    if (!bestTarget)
        return false;

    // Skip if the pet is already attacking the right unit
    if (pet->GetVictim() == bestTarget)
        return false;

    ci->SetIsCommandAttack(true);
    ci->SetIsAtStay(false);
    ci->SetIsReturning(false);
    ci->SetIsCommandFollow(false);
    ci->SetIsFollowing(false);
    ci->SetCommandState(COMMAND_ATTACK);

    if (pet->IsAIEnabled)
    {
        pet->AI()->AttackStart(bestTarget);
        pet->GetMotionMaster()->MoveChase(bestTarget);
    }

    return true;
}

bool IccLichKingAddsAction::Execute(Event /*event*/)
{
    // Being carried by a Val'kyr — no actions possible
    if (bot->GetVehicle() || bot->IsFalling())
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    Difficulty const diff = bot->GetRaidDifficulty();
    bool const hasPlague = botAI->HasAura("Necrotic Plague", bot);
    Unit* const terenas = bot->FindNearestCreature(NPC_TERENAS_MENETHIL_HC, 55.0f);

    if (!terenas && (!boss || std::abs(bot->GetPositionZ() - ICC_LICH_KING_CENTER_POSITION.GetPositionZ()) > 5.0f))
        return false;

    // Skull marking: phase 1 marks the boss; phase 2+ prioritises Raging Spirits.
    // Val'kyr marking owns skull while any Val'kyr is actively grabbing — skip here.
    if (Group* group = bot->GetGroup(); group && LkMayMark(*bot))
    {
        bool anyValkyrGrabbing = false;
        {
            GuidVector const& nearbyNpcs = AI_VALUE(GuidVector, "nearest hostile npcs");
            for (ObjectGuid const& guid : nearbyNpcs)
            {
                Unit* unit = botAI->GetUnit(guid);
                if (IccLichKingNativePolicy::LiveCarrier(*bot, unit))
                {
                    anyValkyrGrabbing = true;
                    break;
                }
            }
        }

        if (!anyValkyrGrabbing)
        {
            // Phase 3 (boss < 40%, non-winter): skull priority is Raging Spirit > Vile Spirit > boss.
            // During Vile Spirit windows, melee can't reach the spirits — mark boss on cross
            // and route melee DPS there.
            bool phase3 = false;
            if (boss && LichKingPhase(boss) == IccLichKingPolicy::Three && !IccBossHasRemorselessWinter(boss))
            {
                phase3 = true;

                Unit* currentSkull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
                bool const ragingMarked = currentSkull && currentSkull->IsAlive() &&
                                          IsLkRagingSpirit(currentSkull->GetEntry());

                GuidVector const& p3Npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

                Unit* nearestRaging = nullptr;
                float nearestRagingDist = std::numeric_limits<float>::max();

                for (ObjectGuid const& guid : p3Npcs)
                {
                    Unit* unit = botAI->GetUnit(guid);
                    if (!unit || !unit->IsAlive())
                        continue;

                    if (!IsLkRagingSpirit(unit->GetEntry()))
                        continue;

                    float const dist = bot->GetDistance(unit);
                    if (dist < nearestRagingDist)
                    {
                        nearestRagingDist = dist;
                        nearestRaging = unit;
                    }
                }

                static constexpr uint8 CROSS_ICON = RtiTargetValue::crossIndex;

                // Priority: Raging Spirit > boss. Vile Spirits are not marked
                // (handled positionally by HandleVileSpiritMechanics + AT chase
                // + hunter frost trap).
                if (nearestRaging)
                {
                    if (!ragingMarked && group->GetTargetIcon(RtiTargetValue::skullIndex) != nearestRaging->GetGUID())
                        group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), nearestRaging->GetGUID());
                }
                else if (group->GetTargetIcon(RtiTargetValue::skullIndex) != boss->GetGUID())
                {
                    group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), boss->GetGUID());
                }

                // Cross marker is no longer used for vile windows — clear if set
                if (!group->GetTargetIcon(CROSS_ICON).IsEmpty())
                    group->SetTargetIcon(CROSS_ICON, bot->GetGUID(), ObjectGuid::Empty);

                // Per-bot RTI: melee non-tanks always target skull (boss or raging)
                if (PlayerbotAI::IsMelee(bot) && !PlayerbotAI::IsTank(bot))
                    context->GetValue<std::string>("rti")->Set("skull");
            }

            if (phase3)
            {
                // skip default skull logic
            }
            else if (boss && (LichKingPhase(boss) == IccLichKingPolicy::One))
            {
                if (group->GetTargetIcon(RtiTargetValue::skullIndex) != boss->GetGUID())
                    group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), boss->GetGUID());
            }
            else if (boss)
            {
                Unit* currentSkull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
                bool const spiritMarked = currentSkull && currentSkull->IsAlive() &&
                                          IsLkRagingSpirit(currentSkull->GetEntry());

                if (!spiritMarked)
                {
                    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
                    Unit* nearestSpirit = nullptr;
                    float nearestDist = std::numeric_limits<float>::max();

                    for (ObjectGuid const& guid : npcs)
                    {
                        Unit* unit = botAI->GetUnit(guid);
                        if (!unit || !unit->IsAlive())
                            continue;

                        if (!IsLkRagingSpirit(unit->GetEntry()))
                            continue;

                        float const dist = bot->GetDistance(unit);
                        if (dist < nearestDist)
                        {
                            nearestDist = dist;
                            nearestSpirit = unit;
                        }
                    }

                    if (nearestSpirit)
                    {
                        if (group->GetTargetIcon(RtiTargetValue::skullIndex) != nearestSpirit->GetGUID())
                            group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), nearestSpirit->GetGUID());
                    }
                    else if (group->GetTargetIcon(RtiTargetValue::skullIndex) != boss->GetGUID())
                    {
                        group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), boss->GetGUID());
                    }
                }
            }
        }
    }

    if (terenas)
    {
        HandleHeroicNonTankPositioning(diff, terenas);
        return HandleSpiritMarkingAndTargeting(diff, terenas);
    }

    // Normal encounter flow
    if (HandleQuakeMechanics(boss))
        return true;

    if (HandleDefileMechanics(boss, diff))
        return true;

    if (TryLichKingReaperTaunt(botAI, boss))
        return true;

    if (HandleAssistTankAddManagement(boss, diff))
        return true;

    if (HandleValkyrMechanics(diff))
        return true;

    if (IccLichKingNativePolicy::LiveCarrier(*bot, bot->GetVictim()))
        return false;

    if (HandleRagingSpiritFlanking(boss, hasPlague, diff))
        return true;

    if (HandleMainTankTargeting(boss, diff))
        return true;
    if (HandleMeleePositioning(boss, hasPlague, diff))
        return true;
    if (HandleNonTankHeroicPositioning(boss, diff, hasPlague))
        return true;
    if (HandleRangedPositioning(boss, hasPlague, diff))
        return true;
    if (HandleCenterStacking(boss, diff))
        return true;
    if (HandleVileSpiritMechanics())
        return true;
    if (HandleIceSphereMechanics())
        return true;

    return false;
}

bool IccLichKingSpiritBombAction::IsBombThreatActive(PlayerbotAI* botAI, Player* bot)
{
    if (!botAI || !bot || !LichKingMainTank(botAI))
        return false;

    Difficulty const diff = bot->GetMap() ? bot->GetMap()->GetDifficulty() : RAID_DIFFICULTY_10MAN_NORMAL;
    if (!IsHeroicLk(diff))
        return false;

    if (!bot->FindNearestCreature(NPC_TERENAS_MENETHIL_HC, 55.0f))
        return false;

    GuidVector const& npcs = botAI->GetAiObjectContext()->GetValue<GuidVector>("nearest hostile npcs")->Get();
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->GetEntry() == NPC_SPIRIT_BOMB && bot->GetExactDist2d(unit) < 14.0f &&
            std::abs(bot->GetPositionZ() - unit->GetPositionZ()) <= 12.0f)
            return true;
    }

    return false;
}

bool IccLichKingSpiritBombAction::Execute(Event)
{
    Difficulty const diff = bot->GetMap() ? bot->GetMap()->GetDifficulty() : RAID_DIFFICULTY_10MAN_NORMAL;
    Unit* terenas = bot->FindNearestCreature(NPC_TERENAS_MENETHIL_HC, 55.0f);

    if (!LichKingMainTank(botAI) || !terenas || !IsHeroicLk(diff))
        return false;

    if (bot->GetVehicle() || bot->IsFalling() || !terenas->InSamePhase(bot) ||
        std::abs(bot->GetPositionZ() - terenas->GetPositionZ()) > 8.0f)
        return false;

    static constexpr float SAFE_DIST = 14.0f;
    static constexpr float SAFE_HEIGHT = 12.0f;
    static constexpr float DENSITY_RADIUS = 10.0f;
    static constexpr float DENSITY_PENALTY = 10.0f;
    static constexpr float MAX_HEIGHT_DIFF = 8.0f;
    static constexpr uint32 UNSAFE_MEM_MS = 15000;

    IcecrownHelpers::IccInstanceState& st = IcecrownHelpers::IccState(bot->GetInstanceId());
    float& lastUnsafeX = st.defileLastUnsafeX;
    float& lastUnsafeY = st.defileLastUnsafeY;
    uint32& lastUnsafeTime = st.defileLastUnsafeTime;

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    std::vector<Unit*> bombs;
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->GetEntry() == NPC_SPIRIT_BOMB)
            bombs.push_back(unit);
    }

    if (bombs.empty())
        return false;

    // Check current position safety
    bool currentlySafe = true;
    for (Unit const* bomb : bombs)
    {
        float const hDist = std::hypot(bot->GetPositionX() - bomb->GetPositionX(),
                                       bot->GetPositionY() - bomb->GetPositionY());
        float const vDist = std::abs(bot->GetPositionZ() - bomb->GetPositionZ());

        if (hDist < SAFE_DIST && vDist <= SAFE_HEIGHT)
        {
            currentlySafe = false;
            break;
        }
    }

    if (currentlySafe)
        return false;

    lastUnsafeX = bot->GetPositionX();
    lastUnsafeY = bot->GetPositionY();
    lastUnsafeTime = getMSTime();

    // Search for the best nearby safe position
    static constexpr std::array<float, 5> SearchDistances = {6.0f, 10.0f, 15.0f, 20.0f, 25.0f};
    static constexpr int ANGLE_COUNT = 36;

    float bestScore = -std::numeric_limits<float>::max();
    float bestX = 0.0f;
    float bestY = 0.0f;
    float bestZ = 0.0f;
    bool found = false;

    for (float const radius : SearchDistances)
    {
        for (int i = 0; i < ANGLE_COUNT; ++i)
        {
            float const angle = i * 2.0f * float(M_PI) / ANGLE_COUNT;
            float const testX = bot->GetPositionX() + radius * std::cos(angle);
            float const testY = bot->GetPositionY() + radius * std::sin(angle);
            float testZ = bot->GetPositionZ();

            bot->UpdateAllowedPositionZ(testX, testY, testZ);

            if (std::abs(testZ - bot->GetPositionZ()) >= MAX_HEIGHT_DIFF)
                continue;
            if (!bot->IsWithinLOS(testX, testY, testZ))
                continue;

            bool posSafe = true;
            float minHDist = std::numeric_limits<float>::max();
            int nearbyCount = 0;

            for (Unit const* bomb : bombs)
            {
                float const hDist = std::hypot(testX - bomb->GetPositionX(),
                                               testY - bomb->GetPositionY());
                float const vDist = std::abs(testZ - bomb->GetPositionZ());

                minHDist = std::min(minHDist, hDist);

                if (hDist < DENSITY_RADIUS)
                    ++nearbyCount;

                if (hDist < SAFE_DIST && vDist <= SAFE_HEIGHT)
                {
                    posSafe = false;
                    break;
                }
            }

            if (!posSafe)
                continue;

            if (lastUnsafeTime != 0 && (getMSTime() - lastUnsafeTime) < UNSAFE_MEM_MS &&
                std::hypot(testX - lastUnsafeX, testY - lastUnsafeY) < SAFE_DIST)
                continue;

            float const distBonus = std::max(0.0f, 30.0f - radius);
            float const score = minHDist - nearbyCount * DENSITY_PENALTY + distBonus;

            if (score > bestScore)
            {
                bestScore = score;
                bestX = testX;
                bestY = testY;
                bestZ = testZ;
                found = true;
            }
        }

        if (found && radius <= 15.0f)
            break;
    }

    // Fallback: surrounded with no clean path. Pick direction where the
    // blocking bomb is highest on Z axis and move thru there
    if (!found)
    {
        float bestEscapeZ = std::numeric_limits<float>::max();
        for (float const radius : SearchDistances)
        {
            for (int i = 0; i < ANGLE_COUNT; ++i)
            {
                float const angle = i * 2.0f * float(M_PI) / ANGLE_COUNT;
                float const testX = bot->GetPositionX() + radius * std::cos(angle);
                float const testY = bot->GetPositionY() + radius * std::sin(angle);
                float testZ = bot->GetPositionZ();

                bot->UpdateAllowedPositionZ(testX, testY, testZ);

                if (std::abs(testZ - bot->GetPositionZ()) >= MAX_HEIGHT_DIFF)
                    continue;
                if (!bot->IsWithinLOS(testX, testY, testZ))
                    continue;

                // Highest blocking bomb on the line from bot to test pos
                float worstBombZ = -std::numeric_limits<float>::max();
                bool blocked = false;
                for (Unit const* bomb : bombs)
                {
                    float const hDist = std::hypot(testX - bomb->GetPositionX(),
                                                   testY - bomb->GetPositionY());
                    if (hDist < SAFE_DIST)
                    {
                        blocked = true;
                        worstBombZ = std::max(worstBombZ, bomb->GetPositionZ());
                    }
                }

                if (!blocked)
                    continue;

                if (worstBombZ < bestEscapeZ)
                {
                    bestEscapeZ = worstBombZ;
                    bestX = testX;
                    bestY = testY;
                    bestZ = testZ;
                    found = true;
                }
            }

            if (found)
                break;
        }
    }

    if (found && bot->IsWithinLOS(bestX, bestY, bestZ) &&
        std::abs(bestZ - bot->GetPositionZ()) <= MAX_HEIGHT_DIFF)
    {
        MoveTo(bot->GetMapId(), bestX, bestY, bestZ,
               false, false, false, true, MovementPriority::MOVEMENT_FORCED);
    }

    return true;
}

bool IccLichKingAddsAction::HandleHeroicNonTankPositioning(Difficulty diff, Unit* terenas)
{
    if (!terenas || LichKingMainTank(botAI) || !IsHeroicLk(diff))
        return false;

    Unit* mainTank = LichKingMainTankTarget(botAI);
    if (!mainTank || mainTank->GetMap() != bot->GetMap() || !mainTank->InSamePhase(bot) ||
        mainTank->GetDistance(terenas) > 55.0f || std::abs(mainTank->GetPositionZ() - bot->GetPositionZ()) > 8.0f)
        return false;

    // Stack on main tank — 3-yard threshold avoids micro-jitter
    if (bot->GetExactDist2d(mainTank) > 3.0f)
    {
        MoveTo(bot->GetMapId(), mainTank->GetPositionX(), mainTank->GetPositionY(),
               mainTank->GetPositionZ(), false, false, false, true,
               MovementPriority::MOVEMENT_FORCED);
    }

    return false;
}

bool IccLichKingAddsAction::HandleSpiritMarkingAndTargeting(Difficulty diff, Unit* terenas)
{
    if (!terenas || LichKingMainTank(botAI) || !IsHeroicLk(diff))
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    static constexpr uint8 STAR_ICON = RtiTargetValue::starIndex;
    static constexpr float MAX_Z_DIFF = 20.0f;

    auto const spiritTargetsGroup = [&](Unit* spirit) -> bool
    {
        Unit* victim = spirit->GetVictim();
        if (!victim || !victim->IsPlayer())
            return false;

        Group* g = victim->ToPlayer()->GetGroup();
        return g && g->GetGUID() == group->GetGUID();
    };

    Unit* currentMark = botAI->GetUnit(group->GetTargetIcon(STAR_ICON));
    bool const needNewMark = !currentMark || !currentMark->IsAlive() || !IsLkWickedSpirit(currentMark->GetEntry());
    Unit* chosen = needNewMark ? nullptr : currentMark;
    bool const markOnTarget = currentMark && currentMark->IsAlive() && spiritTargetsGroup(currentMark);

    if (needNewMark || !markOnTarget)
    {
        GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

        Unit* prioritySpirit = nullptr;
        Unit* nearestSpirit = nullptr;
        float priorityDist = 100.0f;
        float nearestDist = 100.0f;

        for (ObjectGuid const& guid : npcs)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (!unit || !unit->IsAlive() || !unit->isTargetableForAttack())
                continue;

            if (!IsLkWickedSpirit(unit->GetEntry()))
                continue;

            if (std::abs(unit->GetPositionZ() - bot->GetPositionZ()) > MAX_Z_DIFF)
                continue;

            float const dist = bot->GetDistance(unit);
            if (spiritTargetsGroup(unit) && dist < priorityDist)
            {
                prioritySpirit = unit;
                priorityDist = dist;
            }
            if (dist < nearestDist)
            {
                nearestSpirit = unit;
                nearestDist = dist;
            }
        }

        Unit* toMark = prioritySpirit ? prioritySpirit : nearestSpirit;
        if (toMark && (needNewMark || (prioritySpirit && !markOnTarget)))
        {
            chosen = toMark;
            if (LkMayMark(*bot))
                group->SetTargetIcon(STAR_ICON, bot->GetGUID(), toMark->GetGUID());
        }
    }

    return chosen && chosen->IsAlive() && chosen->IsInWorld() && chosen->InSamePhase(bot) &&
           chosen->GetMap() == bot->GetMap() && IsLkWickedSpirit(chosen->GetEntry()) &&
           std::abs(chosen->GetPositionZ() - bot->GetPositionZ()) <= MAX_Z_DIFF && LkCanChooseTarget(*bot) &&
           PlayerbotAI::IsRangedDps(bot) && bot->IsValidAttackTarget(chosen) && bot->GetVictim() != chosen &&
           Attack(chosen);
}

bool IccLichKingAddsAction::HandleQuakeMechanics(Unit* boss)
{
    if (!boss || !boss->HasUnitState(UNIT_STATE_CASTING) || !boss->FindCurrentSpellBySpellId(SPELL_QUAKE))
        return false;

    static constexpr float QUAKE_MIN = 35.0f;
    static constexpr float QUAKE_MAX = 45.0f;
    static constexpr float QUAKE_TARGET = 40.0f;

    float const dist = bot->GetExactDist2d(boss);
    if (dist >= QUAKE_MIN && dist <= QUAKE_MAX)
        return false;

    // Interrupt active channel before repositioning
    bot->CastStop();

    float const dx = bot->GetPositionX() - boss->GetPositionX();
    float const dy = bot->GetPositionY() - boss->GetPositionY();
    float const len = std::hypot(dx, dy);
    if (len < 0.01f)
        return false;

    float const targetX = boss->GetPositionX() + (dx / len) * QUAKE_TARGET;
    float const targetY = boss->GetPositionY() + (dy / len) * QUAKE_TARGET;

    return MoveTo(bot->GetMapId(), targetX, targetY, bot->GetPositionZ(),
                  false, false, false, false, MovementPriority::MOVEMENT_COMBAT);
}

bool IccLichKingAddsAction::HandleRagingSpiritFlanking(Unit* boss, bool hasPlague, Difficulty diff)
{
    if (!boss || PlayerbotAI::IsTank(bot) || hasPlague)
        return false;
    if (IccBossHasRemorselessWinter(boss))
        return false;
    if (bot->GetVehicle())
        return false;

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    // Designated trap hunter (lowest-GUID alive bot hunter) skips flanking when
    // vile spirits are active so HandleVileSpiritMechanics can place the hunter
    // at center for Frost Trap duty. On heroic, raging + vile coexist during P3
    // and would otherwise keep the hunter stuck in flanking.
    if (bot->getClass() == CLASS_HUNTER)
    {
        bool vileAlive = false;
        for (ObjectGuid const& guid : npcs)
        {
            Unit* unit = botAI->GetUnit(guid);
            if (unit && unit->IsAlive() && IsLkVileSpirit(unit))
            {
                vileAlive = true;
                break;
            }
        }

        if (vileAlive)
        {
            if (Group* hunterGroup = bot->GetGroup())
            {
                ObjectGuid bestGuid;
                for (GroupReference* ref = hunterGroup->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->GetSource();
                    if (!member || !member->IsAlive())
                        continue;
                    if (member->getClass() != CLASS_HUNTER)
                        continue;
                    if (!GET_PLAYERBOT_AI(member))
                        continue;

                    if (bestGuid.IsEmpty() || member->GetGUID() < bestGuid)
                        bestGuid = member->GetGUID();
                }
                if (!bestGuid.IsEmpty() && bot->GetGUID() == bestGuid)
                    return false;
            }
        }
    }

    std::vector<Unit*> spirits;
    Unit* nearestSpirit = nullptr;
    float nearestDist = std::numeric_limits<float>::max();

    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive())
            continue;
        if (!IsLkRagingSpirit(unit->GetEntry()))
            continue;

        float const dist = bot->GetExactDist2d(unit);
        if (dist > 40.0f)
            continue;

        spirits.push_back(unit);
        if (dist < nearestDist)
        {
            nearestDist = dist;
            nearestSpirit = unit;
        }
    }

    if (spirits.empty())
        return false;

    bool const isRanged = PlayerbotAI::IsRanged(bot);
    static constexpr float RANGED_SAFE_DIST = 15.0f;

    auto IsSafeFromAllSpirits = [&](float x, float y) -> bool
    {
        for (Unit* spirit : spirits)
        {
            float const dx = x - spirit->GetPositionX();
            float const dy = y - spirit->GetPositionY();
            float const d = std::hypot(dx, dy);

            if (isRanged && d < RANGED_SAFE_DIST)
                return false;

            if (d < 0.1f)
                return false;

            // Cone test: dot of spirit's facing vs vector spirit->point.
            // dot > 0 means point is in front half of spirit.
            float const dot = (std::cos(spirit->GetOrientation()) * dx +
                               std::sin(spirit->GetOrientation()) * dy) / d;
            if (dot > 0.0f)
                return false;
        }
        return true;
    };

    // Already safe from every spirit -- nothing to do
    if (IsSafeFromAllSpirits(bot->GetPositionX(), bot->GetPositionY()))
        return false;

    std::vector<Unit*> defiles;
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->GetEntry() == DEFILE_NPC_ID)
            defiles.push_back(unit);
    }

    auto IsDefileSafe = [&](float x, float y) -> bool
    {
        static constexpr float SAFETY_MARGIN = 2.0f;
        for (Unit const* defile : defiles)
        {
            float const radius = GetDefileEffectiveRadius(defile, diff);
            float const d = std::hypot(x - defile->GetPositionX(), y - defile->GetPositionY());
            if (d < radius + SAFETY_MARGIN)
                return false;
        }
        return true;
    };

    static constexpr float MELEE_STEP = 7.0f;
    static constexpr float RANGED_STEP = 5.0f;
    float const stepSize = isRanged ? RANGED_STEP : MELEE_STEP;

    auto TryDest = [&](float destX, float destY) -> bool
    {
        float destZ = nearestSpirit->GetPositionZ();
        bot->UpdateAllowedPositionZ(destX, destY, destZ);

        if (!IsSafeFromAllSpirits(destX, destY))
            return false;
        if (!IsDefileSafe(destX, destY))
            return false;
        if (!bot->IsWithinLOS(destX, destY, destZ))
            return false;

        float const bDx = destX - bot->GetPositionX();
        float const bDy = destY - bot->GetPositionY();
        float const bDist = std::hypot(bDx, bDy);
        if (bDist < 0.5f)
            return false;

        // Ranged: don't chase spirits across the room. Reject destinations that
        // require more than one short hop.
        if (isRanged && bDist > RANGED_STEP * 1.5f)
            return false;

        float const step = std::min(stepSize, bDist);
        float const stepX = bot->GetPositionX() + (bDx / bDist) * step;
        float const stepY = bot->GetPositionY() + (bDy / bDist) * step;
        float stepZ = bot->GetPositionZ();
        bot->UpdateAllowedPositionZ(stepX, stepY, stepZ);

        MoveTo(bot->GetMapId(), stepX, stepY, stepZ,
               false, false, false, true,
               MovementPriority::MOVEMENT_FORCED, true, false);
        return true;
    };

    static constexpr int ANGLE_STEPS = 24;

    if (isRanged)
    {
        // Step away from current bot position. Prefer the direction directly away
        // from the nearest spirit, then sweep outward in alternating angles.
        float const awayX = bot->GetPositionX() - nearestSpirit->GetPositionX();
        float const awayY = bot->GetPositionY() - nearestSpirit->GetPositionY();
        float const awayLen = std::hypot(awayX, awayY);
        float const baseAngle = (awayLen > 0.01f) ? std::atan2(awayY, awayX) : 0.0f;

        for (int i = 0; i < ANGLE_STEPS; ++i)
        {
            int const sign = (i % 2 == 0) ? 1 : -1;
            int const offset = (i + 1) / 2;
            float const angle = baseAngle + sign * offset * (2.0f * float(M_PI) / ANGLE_STEPS);

            float const destX = bot->GetPositionX() + std::cos(angle) * RANGED_STEP;
            float const destY = bot->GetPositionY() + std::sin(angle) * RANGED_STEP;

            if (TryDest(destX, destY))
                return true;
        }

        return false;
    }

    // Melee: search rings around the nearest spirit
    static constexpr std::array<float, 4> MeleeRings = {4.0f, 6.0f, 9.0f, 13.0f};

    for (float const radius : MeleeRings)
    {
        for (int i = 0; i < ANGLE_STEPS; ++i)
        {
            float const angle = (i * 2.0f * float(M_PI)) / ANGLE_STEPS;
            float const destX = nearestSpirit->GetPositionX() + std::cos(angle) * radius;
            float const destY = nearestSpirit->GetPositionY() + std::sin(angle) * radius;

            if (TryDest(destX, destY))
                return true;
        }
    }

    return false;
}

bool IccLichKingAddsAction::HandleAssistTankAddManagement(Unit* boss, Difficulty diff)
{
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (boss && state.Group && state.Group->MainTank == bot->GetGUID() && state.Group->AddTank.IsEmpty())
        for (auto const& [guid, owner] : state.Group->AddOwners)
        {
            Unit* add = owner == bot->GetGUID() ? botAI->GetUnit(guid) : nullptr;
            if (add && add->IsAlive() && add->GetVictim() != bot && IccCastClassTaunt(bot, botAI, add))
                return true;
        }
    if (!PlayerbotAI::IsTank(bot) || LichKingMainTank(botAI) || !boss)
        return false;

    Position const& holdPos = IsHeroicLk(diff) ? ICC_LICH_KING_ASSISTHC_POSITION : ICC_LICH_KING_ADDS_POSITION;

    // Categorise visible adds
    GuidVector const& targets = AI_VALUE(GuidVector, "possible targets");

    std::vector<Unit*> addsOnUs;
    std::vector<Unit*> addsElsewhere;

    for (ObjectGuid const& guid : targets)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!IsLkCollectibleAdd(unit) || !LichKingOwnsAdd(botAI, unit))
            continue;

        if (unit->GetVictim() == bot)
            addsOnUs.push_back(unit);
        else
            addsElsewhere.push_back(unit);
    }

    bool const isHeroic = IsHeroicLk(diff);

    // Non-winter Raging Spirit pickup: AT grabs ALL spirits before joining MT.
    if (!IccBossHasRemorselessWinter(boss))
    {
        std::vector<Unit*> looseSpirits;
        std::vector<Unit*> spiritsOnUs;

        for (Unit* add : addsOnUs)
        {
            if (IsLkRagingSpirit(add->GetEntry()))
                spiritsOnUs.push_back(add);
        }

        for (Unit* add : addsElsewhere)
        {
            if (!IsLkRagingSpirit(add->GetEntry()))
                continue;
            if (bot->GetExactDist2d(add) > 60.0f)
                continue;
            looseSpirits.push_back(add);
        }

        if (!looseSpirits.empty() || !spiritsOnUs.empty())
        {
            // Taunt every loose spirit that we can reach
            Unit* nearestLoose = nullptr;
            float nearestLooseDist = FLT_MAX;
            for (Unit* spirit : looseSpirits)
            {
                IccCastClassTaunt(bot, botAI,spirit);
                float const d = bot->GetExactDist2d(spirit);
                if (d < nearestLooseDist)
                {
                    nearestLooseDist = d;
                    nearestLoose = spirit;
                }
            }

            // If any spirit is loose, go fetch the nearest loose one (do not drag yet)
            if (nearestLoose)
            {
                bot->SetTarget(nearestLoose->GetGUID());
                bot->SetFacingToObject(nearestLoose);
                Attack(nearestLoose);

                if (nearestLooseDist > 4.0f)
                {
                    float const dx = nearestLoose->GetPositionX() - bot->GetPositionX();
                    float const dy = nearestLoose->GetPositionY() - bot->GetPositionY();
                    float const len = std::hypot(dx, dy);
                    if (len > 0.1f)
                    {
                        float const step = std::min(7.0f, len - 3.0f);
                        if (step > 0.0f)
                        {
                            float const goalX = bot->GetPositionX() + (dx / len) * step;
                            float const goalY = bot->GetPositionY() + (dy / len) * step;
                            float goalZ = bot->GetPositionZ();
                            bot->UpdateAllowedPositionZ(goalX, goalY, goalZ);
                            MoveTo(bot->GetMapId(), goalX, goalY, goalZ,
                                   false, false, false, true,
                                   MovementPriority::MOVEMENT_FORCED, true, false);
                        }
                    }
                }
                return false;
            }

            // All spirits are on us: drag the pack toward boss
            Unit* nearestOnUs = nullptr;
            float nearestOnUsDist = FLT_MAX;
            for (Unit* spirit : spiritsOnUs)
            {
                float const d = bot->GetExactDist2d(spirit);
                if (d < nearestOnUsDist)
                {
                    nearestOnUsDist = d;
                    nearestOnUs = spirit;
                }
            }

            if (nearestOnUs)
            {
                bot->SetTarget(nearestOnUs->GetGUID());
                bot->SetFacingToObject(nearestOnUs);
                Attack(nearestOnUs);

                if (bot->GetExactDist2d(boss) > 5.0f)
                {
                    float const dx = boss->GetPositionX() - bot->GetPositionX();
                    float const dy = boss->GetPositionY() - bot->GetPositionY();
                    float const len = std::hypot(dx, dy);
                    if (len > 0.1f)
                    {
                        float const step = std::min(5.0f, len - 4.0f);
                        if (step > 0.0f)
                        {
                            float const goalX = bot->GetPositionX() + (dx / len) * step;
                            float const goalY = bot->GetPositionY() + (dy / len) * step;
                            float goalZ = bot->GetPositionZ();
                            bot->UpdateAllowedPositionZ(goalX, goalY, goalZ);
                            MoveTo(bot->GetMapId(), goalX, goalY, goalZ,
                                   false, false, false, true,
                                   MovementPriority::MOVEMENT_FORCED, true, false);
                        }
                    }
                }
                return false;
            }
        }
    }

    for (Unit* add : addsElsewhere)
    {
        Player* victim = add->GetVictim() ? add->GetVictim()->ToPlayer() : nullptr;
        if (victim && PlayerbotAI::IsTank(victim))
            continue;

        if (IccCastClassTaunt(bot, botAI, add))
            return true;

        if (bot->GetExactDist2d(add) > 25.0f)
        {
            float const dx = add->GetPositionX() - bot->GetPositionX();
            float const dy = add->GetPositionY() - bot->GetPositionY();
            float const length = std::hypot(dx, dy);
            float const x = bot->GetPositionX() + dx / length * std::min(7.0f, length - 20.0f);
            float const y = bot->GetPositionY() + dy / length * std::min(7.0f, length - 20.0f);
            if (bot->IsWithinLOS(x, y, bot->GetPositionZ()))
                return MoveTo(bot->GetMapId(), x, y, bot->GetPositionZ(), false, false, false, true,
                              MovementPriority::MOVEMENT_COMBAT);
        }
    }

    // Hold position during phase 1 (boss above 70%)
    if ((LichKingPhase(boss) == IccLichKingPolicy::One))
    {
        if (!isHeroic)
        {
            if (bot->GetExactDist2d(holdPos) > 5.0f)
            {
                MoveTo(bot->GetMapId(), holdPos.GetPositionX(), holdPos.GetPositionY(),
                       holdPos.GetPositionZ(), false, false, false, true,
                       MovementPriority::MOVEMENT_FORCED, true, false);
            }
        }
        else
        {
            Unit* mainTankStep1 = LichKingMainTankTarget(botAI);
            if (mainTankStep1 && mainTankStep1->IsAlive())
            {
                float const distToMt = bot->GetExactDist2d(mainTankStep1);

                if (distToMt < 20.0f || distToMt > 30.0f)
                {
                    float const axX = holdPos.GetPositionX() - mainTankStep1->GetPositionX();
                    float const axY = holdPos.GetPositionY() - mainTankStep1->GetPositionY();
                    float const axLen = std::hypot(axX, axY);

                    if (axLen > 0.01f)
                    {
                        float const targetDist = std::max(20.0f, std::min(30.0f, distToMt));
                        float const goalX = mainTankStep1->GetPositionX() + (axX / axLen) * targetDist;
                        float const goalY = mainTankStep1->GetPositionY() + (axY / axLen) * targetDist;
                        if (!LkSafeRegroup(*bot, {goalX, goalY}))
                            return false;

                        MoveTo(bot->GetMapId(), goalX, goalY, holdPos.GetPositionZ(),
                               false, false, false, true,
                               MovementPriority::MOVEMENT_FORCED, true, false);
                    }
                }
            }
        }
    }

    // Taunt loose adds: shamblings first, then others; nearest wins within tier.
    Unit* tauntTargetShambling = nullptr;
    float tauntDistShambling = FLT_MAX;
    Unit* tauntTargetOther = nullptr;
    float tauntDistOther = FLT_MAX;

    for (Unit* add : addsElsewhere)
    {
        float const dist = bot->GetExactDist2d(add);
        if (dist > 30.0f)
            continue;

        if (IsLkShambling(add->GetEntry()))
        {
            if (dist < tauntDistShambling)
            {
                tauntDistShambling = dist;
                tauntTargetShambling = add;
            }
        }
        else if (dist < tauntDistOther)
        {
            tauntDistOther = dist;
            tauntTargetOther = add;
        }
    }

    Unit* tauntTarget = tauntTargetShambling ? tauntTargetShambling : tauntTargetOther;
    if (tauntTarget)
        IccCastClassTaunt(bot, botAI,tauntTarget);

    // No adds at all — stay at hold position
    if (addsOnUs.empty() && addsElsewhere.empty())
        return false;

    // Target priority by mob type (stable, not victim-dependent):
    //   Tier 1 — Shambling Horror
    //   Tier 0 — Ghoul / Raging Spirit / other collectible add
    // Sticky: never switch away from a same-or-higher tier target.
    auto TargetTier = [](Unit* t) -> int
    {
        if (!t || !t->IsAlive())
            return -1;
        if (!IsLkCollectibleAdd(t))
            return -1;
        return IsLkShambling(t->GetEntry()) ? 1 : 0;
    };

    Unit* currentTarget = bot->GetVictim();
    int const currentTier = TargetTier(currentTarget);

    // Current target is a valid add — keep it unless a higher-tier add exists
    if (currentTier >= 0)
    {
        if (currentTier < 1)
        {
            for (Unit* add : addsOnUs)
            {
                if (IsLkShambling(add->GetEntry()))
                {
                    bot->SetTarget(add->GetGUID());
                    bot->SetFacingToObject(add);
                    Attack(add);
                    currentTarget = add;
                    break;
                }
            }
        }

        if (currentTarget)
        {
            bot->SetFacingToObject(currentTarget);
            Attack(currentTarget);
        }
    }
    else
    {
        // Current target is dead/invalid — pick a new one.
        // Prefer adds already on us, then nearby adds within melee reach.
        Unit* bestTarget = nullptr;
        int bestTier = -1;
        float bestDist = FLT_MAX;

        for (Unit* add : addsOnUs)
        {
            int const tier = TargetTier(add);
            if (tier < 0)
                continue;
            float const dist = bot->GetExactDist2d(add);
            if (tier > bestTier || (tier == bestTier && dist < bestDist))
            {
                bestTier = tier;
                bestDist = dist;
                bestTarget = add;
            }
        }

        if (!bestTarget)
        {
            for (Unit* add : addsElsewhere)
            {
                int const tier = TargetTier(add);
                if (tier < 0)
                    continue;
                float const dist = bot->GetExactDist2d(add);
                if (dist > 8.0f)
                    continue;
                if (tier > bestTier || (tier == bestTier && dist < bestDist))
                {
                    bestTier = tier;
                    bestDist = dist;
                    bestTarget = add;
                }
            }
        }

        if (bestTarget)
        {
            bot->SetTarget(bestTarget->GetGUID());
            bot->SetFacingToObject(bestTarget);
            Attack(bestTarget);
        }
    }

    // Face the nearest high-priority add (even when not actively attacking)
    {
        Unit* faceTarget = nullptr;
        int faceTier = -1;
        float faceDist = FLT_MAX;

        auto const& faceList = addsOnUs.empty() ? addsElsewhere : addsOnUs;
        for (Unit* add : faceList)
        {
            int const tier = TargetTier(add);
            if (tier < 0)
                continue;
            float const dist = bot->GetExactDist2d(add);
            if (tier > faceTier || (tier == faceTier && dist < faceDist))
            {
                faceTier = tier;
                faceDist = dist;
                faceTarget = add;
            }
        }

        if (faceTarget)
            bot->SetFacingToObject(faceTarget);
    }

    // Heroic: rotate any Shambling that is facing the MT
    if (!addsOnUs.empty())
    {
        Unit* mainTank = LichKingMainTankTarget(botAI);
        if (mainTank && mainTank->IsAlive())
        {
            Unit* worstShambling = nullptr;
            float worstDot = -2.0f;

            for (Unit* add : addsOnUs)
            {
                if (!IsLkShambling(add->GetEntry()))
                    continue;

                float const toMtX = mainTank->GetPositionX() - add->GetPositionX();
                float const toMtY = mainTank->GetPositionY() - add->GetPositionY();
                float const toMtLen = std::hypot(toMtX, toMtY);
                if (toMtLen < 0.01f)
                    continue;

                float const dot = (std::cos(add->GetOrientation()) * toMtX +
                                   std::sin(add->GetOrientation()) * toMtY) / toMtLen;
                if (dot > worstDot)
                {
                    worstDot = dot;
                    worstShambling = add;
                }
            }

            // dot > 0.3: Shambling is facing toward MT — reposition to turn it away
            if (worstShambling && worstDot > 0.3f)
            {
                float const axisX = worstShambling->GetPositionX() - mainTank->GetPositionX();
                float const axisY = worstShambling->GetPositionY() - mainTank->GetPositionY();
                float const axisLen = std::hypot(axisX, axisY);

                if (axisLen > 0.01f)
                {
                    float const goalX = worstShambling->GetPositionX() + (axisX / axisLen) * 5.0f;
                    float const goalY = worstShambling->GetPositionY() + (axisY / axisLen) * 5.0f;

                    if (std::hypot(goalX - bot->GetPositionX(), goalY - bot->GetPositionY()) > 1.0f)
                    {
                        MoveTo(bot->GetMapId(), goalX, goalY, bot->GetPositionZ(),
                               false, false, false, true,
                               MovementPriority::MOVEMENT_COMBAT, true, false);
                    }
                }
            }
        }
    }

    return false;
}

bool IccLichKingAddsAction::HandleMeleePositioning(Unit* boss, bool hasPlague, Difficulty diff)
{
    if (!boss || !PlayerbotAI::IsMelee(bot) || LichKingAddTank(botAI) ||
        (LichKingPhase(boss) != IccLichKingPolicy::One) || hasPlague || IsHeroicLk(diff))
        return false;

    float const distToPos = bot->GetDistance(ICC_LICH_KING_MELEE_POSITION);
    if (distToPos <= 6.0f)
        return false;

    if (!LichKingMainTank(botAI))
    {
        MoveTo(bot->GetMapId(), ICC_LICH_KING_MELEE_POSITION.GetPositionX(),
               ICC_LICH_KING_MELEE_POSITION.GetPositionY(), ICC_LICH_KING_MELEE_POSITION.GetPositionZ(), false, false,
               false, true, MovementPriority::MOVEMENT_FORCED, true, false);
        return true;
    }

    // Main tank: step toward position in 3-yard increments to avoid overshooting
    if (boss->GetVictim() != bot)
        return false;

    float const dx = ICC_LICH_KING_MELEE_POSITION.GetPositionX() - bot->GetPositionX();
    float const dy = ICC_LICH_KING_MELEE_POSITION.GetPositionY() - bot->GetPositionY();
    float const len = std::hypot(dx, dy);
    if (len < 0.1f)
        return false;

    float const step = std::min(3.0f, len - 1.0f);
    if (step <= 0.0f)
    {
        MoveTo(bot->GetMapId(),
               ICC_LICH_KING_MELEE_POSITION.GetPositionX(),
               ICC_LICH_KING_MELEE_POSITION.GetPositionY(),
               bot->GetPositionZ(),
               false, false, false, true,
               MovementPriority::MOVEMENT_FORCED, true, false);
        return true;
    }

    MoveTo(bot->GetMapId(),
           bot->GetPositionX() + (dx / len) * step,
           bot->GetPositionY() + (dy / len) * step,
           bot->GetPositionZ(),
           false, false, false, true,
           MovementPriority::MOVEMENT_FORCED, true, false);

    return true;
}

bool IccLichKingAddsAction::HandleMainTankTargeting(Unit* boss, Difficulty /*diff*/)
{
    if (!LichKingMainTank(botAI) || !boss || IccBossHasRemorselessWinter(boss))
        return false;
    if (bot->GetVictim() == boss)
        return false;
    return Attack(boss);
}

bool IccLichKingAddsAction::HandleNonTankHeroicPositioning(Unit* boss, Difficulty diff, bool hasPlague)
{
    if (PlayerbotAI::IsTank(bot) || !boss || !IsHeroicLk(diff))
        return false;

    if ((LichKingPhase(boss) != IccLichKingPolicy::One) || hasPlague)
        return false;

    Unit* mainTank = LichKingMainTankTarget(botAI);
    if (!mainTank)
        return false;

    float const distToTank = bot->GetDistance2d(mainTank);

    if (bot->getClass() == CLASS_HUNTER)
    {
        // Hunters stay within 10 yd of MT but away from the assist tank position
        if (distToTank > 10.0f)
        {
            float goalX = mainTank->GetPositionX();
            float goalY = mainTank->GetPositionY();

            float const atDx = ICC_LICH_KING_ASSISTHC_POSITION.GetPositionX() - mainTank->GetPositionX();
            float const atDy = ICC_LICH_KING_ASSISTHC_POSITION.GetPositionY() - mainTank->GetPositionY();
            float const atLen = std::hypot(atDx, atDy);
            if (atLen > 0.01f)
            {
                goalX -= (atDx / atLen) * 8.0f;
                goalY -= (atDy / atLen) * 8.0f;
            }

            if (!LkSafeRegroup(*bot, {goalX, goalY}))
                return false;

            MoveTo(bot->GetMapId(), goalX, goalY, bot->GetPositionZ(),
                   false, false, false, true,
                   MovementPriority::MOVEMENT_FORCED, true, false);
            return true;
        }
    }
    else
    {
        // Everyone else stacks on main tank
        if (distToTank > 3.0f)
        {
            if (!LkSafeRegroup(*bot, {mainTank->GetPositionX(), mainTank->GetPositionY()}))
                return false;

            MoveTo(bot->GetMapId(), mainTank->GetPositionX(), mainTank->GetPositionY(),
                   bot->GetPositionZ(), false, false, false, true,
                   MovementPriority::MOVEMENT_FORCED, true, false);
            return true;
        }
    }

    return false;
}

bool IccLichKingAddsAction::HandleRangedPositioning(Unit* boss, bool hasPlague, Difficulty diff)
{
    if (!boss || !PlayerbotAI::IsRanged(bot) || (LichKingPhase(boss) != IccLichKingPolicy::One) || hasPlague ||
        IsHeroicLk(diff))
        return false;

    if (bot->GetDistance(ICC_LICH_KING_RANGED_POSITION) > 2.0f)
    {
        MoveTo(bot->GetMapId(),
               ICC_LICH_KING_RANGED_POSITION.GetPositionX(),
               ICC_LICH_KING_RANGED_POSITION.GetPositionY(),
               ICC_LICH_KING_RANGED_POSITION.GetPositionZ(),
               false, false, false, true,
               MovementPriority::MOVEMENT_FORCED, true, false);
        return true;
    }

    return false;
}

bool IccLichKingAddsAction::HandleCenterStacking(Unit* boss, Difficulty diff)
{
    if (!boss || !(LichKingPhase(boss) == IccLichKingPolicy::Two || LichKingPhase(boss) == IccLichKingPolicy::Three) ||
        IccBossHasRemorselessWinter(boss))
        return false;

    // Defile target: let HandleDefileMechanics() handle movement
    // (perpendicular run). Don't override with slot/center movement.
    auto const& defileInfo = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
    if (!defileInfo.targetGuid.IsEmpty() &&
        getMSTimeDiff(defileInfo.castTime, getMSTime()) <= 3000 &&
        defileInfo.targetGuid == bot->GetGUID())
    {
        return false;
    }

    static constexpr float HUNTER_DISTANCE = 8.0f;
    static constexpr float OTHER_DISTANCE = 5.0f;
    // Worst-case stack radius: hunters sit furthest out, plus safety margin.
    // Defile reach = dist - radius; unsafe if reach < stack + safety.
    static constexpr float STACK_SAFETY = 3.0f;
    static constexpr float STACK_DEFILE_BUFFER = HUNTER_DISTANCE + STACK_SAFETY;

    bool const lastPhase = LichKingPhase(boss) == IccLichKingPolicy::Three;
    bool const spiritPhase = LichKingPhase(boss) == IccLichKingPolicy::Transition;

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");
    std::vector<Unit*> defiles;
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive())
            continue;

        if (IsLkRagingSpirit(unit->GetEntry()) || IsLkVileSpirit(unit) ||
            IsIceSphere(unit->GetEntry()))
            return false;

        if (unit->GetEntry() == DEFILE_NPC_ID)
            defiles.push_back(unit);
    }

    Position dest;
    if (spiritPhase || lastPhase)
    {
        // Phase 3: pick the safe vile-spirit slot closest to the bot.
        Position const slots[3] = {
            ICC_LK_VILE_SPIRIT1_POSITION,
            ICC_LK_VILE_SPIRIT2_POSITION,
            ICC_LK_VILE_SPIRIT3_POSITION,
        };

        auto IsSlotSafe = [&](Position const& slot) -> bool
        {
            for (Unit const* defile : defiles)
            {
                float const radius = GetDefileEffectiveRadius(defile, diff);
                float const d = std::hypot(slot.GetPositionX() - defile->GetPositionX(),
                                           slot.GetPositionY() - defile->GetPositionY());
                if (d < radius + STACK_DEFILE_BUFFER)
                    return false;
            }
            return true;
        };

        // Among safe slots (0 and 2), pick the one closest to the group
        // centroid. Centroid is identical for every bot in the raid so all
        // bots converge on the same anchor. Cached per boss GUID for 2s to
        // dampen flicker if defile state shifts between ticks.
        auto& s_stackChoice = IcecrownHelpers::IccState(boss->GetInstanceId()).mtStackChoice;
        static constexpr uint32 STACK_CHOICE_TTL_MS = 2000;
        ObjectGuid const stackKey = boss->GetGUID();

        uint32 const now = getMSTime();
        int chosen = -1;
        auto cacheIt = s_stackChoice.find(stackKey);
        if (cacheIt != s_stackChoice.end() &&
            getMSTimeDiff(cacheIt->second.evaluatedMs, now) < STACK_CHOICE_TTL_MS)
        {
            chosen = cacheIt->second.slotIdx;
        }
        else
        {
            Position const centroid = ComputeGroupCentroid(bot);
            float bestDist = std::numeric_limits<float>::max();
            for (int const i : {0, 2})
            {
                if (!IsSlotSafe(slots[i]))
                    continue;

                float const d = std::hypot(centroid.GetPositionX() - slots[i].GetPositionX(),
                                           centroid.GetPositionY() - slots[i].GetPositionY());
                if (d < bestDist)
                {
                    bestDist = d;
                    chosen = i;
                }
            }
            s_stackChoice[stackKey] = {now, chosen};
        }

        if (chosen < 0)
            return false;

        dest = slots[chosen];
    }
    else
    {
        // Phase 2: stack on platform center if it's safe from defiles.
        for (Unit const* defile : defiles)
        {
            float const radius = GetDefileEffectiveRadius(defile, diff);
            float const d = std::hypot(
                defile->GetPositionX() - ICC_LICH_KING_CENTER_POSITION.GetPositionX(),
                defile->GetPositionY() - ICC_LICH_KING_CENTER_POSITION.GetPositionY());
            if (d < radius + STACK_DEFILE_BUFFER)
                return false;
        }
        dest = ICC_LICH_KING_CENTER_POSITION;
    }

    // Main tank only moves to the stack point if he's still the boss's victim.
    if (LichKingMainTank(botAI) && bot->GetVictim() != boss)
        return false;

    float const distToDest = bot->GetDistance2d(dest.GetPositionX(), dest.GetPositionY());
    float const threshold = (bot->getClass() == CLASS_HUNTER) ? HUNTER_DISTANCE : OTHER_DISTANCE;
    if (distToDest <= threshold)
        return false;

    auto const safeStep0 = DefileAwareStep(dest.GetPositionX(), dest.GetPositionY(), defiles, diff);
    if (!safeStep0)
        return false;

    auto const [stepX, stepY] = *safeStep0;
    float stepZ = dest.GetPositionZ();
    bot->UpdateAllowedPositionZ(stepX, stepY, stepZ);

    MoveTo(bot->GetMapId(), stepX, stepY, stepZ,
           false, false, false, true,
           MovementPriority::MOVEMENT_FORCED, true, false);
    return true;
}

bool IccLichKingAddsAction::HandleDefileMechanics(Unit* boss, Difficulty diff)
{
    if (!boss)
        return false;

    static constexpr float SAFETY_MARGIN = 3.0f;
    static constexpr float MOVE_DISTANCE = 5.0f;
    static constexpr float FIXED_Z = 840.857f;
    static constexpr float MAX_HEIGHT_DIFF = 5.0f;
    static constexpr int ANGLE_TESTS = 16;

    GuidVector const& npcs = AI_VALUE(GuidVector, "nearest hostile npcs");

    std::vector<Unit*> defiles;
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->GetEntry() == DEFILE_NPC_ID)
            defiles.push_back(unit);
    }

    if (!defiles.empty())
    {
        float const botX = bot->GetPositionX();
        float const botY = bot->GetPositionY();

        bool needToMove = false;
        for (Unit const* defile : defiles)
        {
            float const radius = GetDefileEffectiveRadius(defile, diff);
            float const dist = std::hypot(botX - defile->GetPositionX(),
                                          botY - defile->GetPositionY());
            if (dist < radius + SAFETY_MARGIN)
            {
                needToMove = true;
                break;
            }
        }

        if (needToMove)
        {
            float bestScore = 0.0f;
            float bestAngle = 0.0f;
            bool found = false;

            for (int i = 0; i < ANGLE_TESTS; ++i)
            {
                float const angle = i * float(M_PI) / 8.0f;
                float const testX = botX + MOVE_DISTANCE * std::cos(angle);
                float const testY = botY + MOVE_DISTANCE * std::sin(angle);
                float testZ = FIXED_Z;

                bot->UpdateAllowedPositionZ(testX, testY, testZ);

                if (!bot->IsWithinLOS(testX, testY, testZ) ||
                    std::abs(testZ - bot->GetPositionZ()) >= MAX_HEIGHT_DIFF)
                    continue;

                float minDefileDist = std::numeric_limits<float>::max();
                for (Unit const* defile : defiles)
                {
                    float const d = std::hypot(testX - defile->GetPositionX(),
                                               testY - defile->GetPositionY());
                    minDefileDist = std::min(minDefileDist, d);
                }

                float const bossProximity = 100.0f - std::min(100.0f, boss->GetDistance2d(testX, testY));
                float const score = minDefileDist + bossProximity * 0.5f;

                if (score > bestScore)
                {
                    bestScore = score;
                    bestAngle = angle;
                    found = true;
                }
            }

            if (found)
            {
                float moveX = botX + MOVE_DISTANCE * std::cos(bestAngle);
                float moveY = botY + MOVE_DISTANCE * std::sin(bestAngle);
                float moveZ = FIXED_Z;

                bot->CastStop();
                bot->UpdateAllowedPositionZ(moveX, moveY, moveZ);
                MoveTo(bot->GetMapId(), moveX, moveY, moveZ,
                       false, false, false, true, MovementPriority::MOVEMENT_FORCED);
                return true;
            }
        }
    }

    if (!boss->HasUnitState(UNIT_STATE_CASTING) || !boss->FindCurrentSpellBySpellId(DEFILE_CAST_ID))
        return false;

    // Boss casting Defile — only the targeted player runs out. Target is
    // stamped by IccLichKingListenerScript at OnSpellPrepare time (cast start).
    auto const& info = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
    if (info.targetGuid.IsEmpty() || getMSTimeDiff(info.castTime, getMSTime()) > 3000)
        return false;

    Player* target = ObjectAccessor::GetPlayer(*bot, info.targetGuid);
    if (!target || !target->IsAlive() || !target->InSamePhase(bot) || !bot->GetGroup() ||
        target->GetGroup() != bot->GetGroup())
        return false;

    // Main tank yells once per cast.
    uint32& lastYellMs = IcecrownHelpers::IccState(bot->GetInstanceId()).lkLastYellMs;
    if (LichKingMainTank(botAI) && info.castTime != lastYellMs)
    {
        botAI->Yell("Defile on " + target->GetName() + " - move to the edge!");
        lastYellMs = info.castTime;
    }

    // Real players run themselves; only the targeted bot moves.
    if (target != bot)
        return false;

    // During Vile Spirit phase, run perpendicular (left/right) to the line from
    // spirit centroid -> this bot, so defile drops sideways instead of into the
    // raid stack or into the spirit cluster.
    float spiritSumX = 0.0f;
    float spiritSumY = 0.0f;
    uint32 spiritCount = 0;
    for (ObjectGuid const& guid : npcs)
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive() || !IsLkVileSpirit(unit))
            continue;
        spiritSumX += unit->GetPositionX();
        spiritSumY += unit->GetPositionY();
        ++spiritCount;
    }

    float baseAngle;
    if (spiritCount > 0)
    {
        float const cx = spiritSumX / spiritCount;
        float const cy = spiritSumY / spiritCount;
        float const sx = bot->GetPositionX() - cx;
        float const sy = bot->GetPositionY() - cy;
        float const sLen = std::hypot(sx, sy);
        if (sLen < 0.01f)
            baseAngle = (bot->GetGUID().GetCounter() % 16) * (float(M_PI) / 8.0f);
        else
        {
            float const radial = std::atan2(sy, sx);
            // Pick left or right perpendicular based on bot GUID for stable choice
            float const sign = (bot->GetGUID().GetCounter() & 1) ? 1.0f : -1.0f;
            baseAngle = radial + sign * (float(M_PI) / 2.0f);
        }
    }
    else
    {
        Position centroid = ComputeGroupCentroid(bot);
        float const dx = bot->GetPositionX() - centroid.GetPositionX();
        float const dy = bot->GetPositionY() - centroid.GetPositionY();
        float const len = std::hypot(dx, dy);
        if (len < 0.01f)
            baseAngle = (bot->GetGUID().GetCounter() % 16) * (float(M_PI) / 8.0f);
        else
            baseAngle = std::atan2(dy, dx);
    }

    // Reject candidates landing inside any defile (radius from grow stacks).
    auto IsSafeFromDefiles = [&](float x, float y) -> bool
    {
        for (Unit const* defile : defiles)
        {
            float const radius = GetDefileEffectiveRadius(defile, diff);
            float const d = std::hypot(x - defile->GetPositionX(),
                                       y - defile->GetPositionY());
            if (d < radius + SAFETY_MARGIN)
                return false;
        }
        return true;
    };

    // Try base direction first, then fan out in +/- 22.5 deg increments.
    float destX = 0.0f;
    float destY = 0.0f;
    bool found = false;
    for (int offset = 0; offset <= 8 && !found; ++offset)
    {
        for (int dir : {-1, 1})
        {
            if (offset == 0 && dir > 0)
                continue;

            float const angle = baseAngle + dir * offset * float(M_PI) / 8.0f;
            float const tx = bot->GetPositionX() + 10.0f * std::cos(angle);
            float const ty = bot->GetPositionY() + 10.0f * std::sin(angle);
            if (!IsSafeFromDefiles(tx, ty))
                continue;

            destX = tx;
            destY = ty;
            found = true;
            break;
        }
    }

    if (!found)
        return false;

    float destZ = bot->GetPositionZ();
    bot->UpdateAllowedPositionZ(destX, destY, destZ);

    bot->CastStop();
    MoveTo(bot->GetMapId(), destX, destY, destZ,
           false, false, false, true, MovementPriority::MOVEMENT_FORCED);
    return true;
}

bool IccLichKingAddsAction::HandleValkyrMechanics(Difficulty diff)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "the lich king");
    Group* group = bot->GetGroup();
    if (!boss || !boss->IsInCombat() || !group || !LkCanChooseTarget(*bot) || PlayerbotAI::IsTank(bot) ||
        PlayerbotAI::IsHeal(bot))
        return false;

    auto const& defile = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
    if (defile.targetGuid == bot->GetGUID() && getMSTimeDiff(defile.castTime, getMSTime()) <= 3000)
        return false;

    if (IsLkValkyr(bot->GetVictim()) && !IccLichKingNativePolicy::LiveCarrier(*bot, bot->GetVictim()) &&
        !botAI->HasGameClientMaster())
    {
        bot->AttackStop();
        if (IsLkValkyr(AI_VALUE(Unit*, "current target")))
            context->GetValue<Unit*>("current target")->Set(nullptr);
    }

    if (LichKingPhase(boss) != IccLichKingPolicy::Two)
        return false;

    std::vector<Unit*> carriers;
    for (auto const& slot : group->GetMemberSlots())
    {
        Player* player = ObjectAccessor::GetPlayer(*bot, slot.guid);
        Unit* unit = player ? player->GetVehicleBase() : nullptr;
        if (IccLichKingNativePolicy::LiveCarrier(*bot, unit) && unit->isTargetableForAttack() &&
            std::find(carriers.begin(), carriers.end(), unit) == carriers.end())
            carriers.push_back(unit);
    }

    if (LkMayMark(*bot))
        HandleValkyrMarking(carriers, diff);

    return !carriers.empty() && HandleValkyrAssignment(carriers);
}

bool IccLichKingAddsAction::HandleValkyrMarking(std::vector<Unit*> const& grabbingValkyrs, Difficulty /*diff*/)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    std::vector<Unit*> sorted = grabbingValkyrs;
    std::sort(sorted.begin(), sorted.end(), [](Unit* a, Unit* b) { return a->GetGUID() < b->GetGUID(); });

    std::vector<uint8> icons = {RtiTargetValue::skullIndex, RtiTargetValue::crossIndex, RtiTargetValue::starIndex, 1};
    Unit* skull = botAI->GetUnit(group->GetTargetIcon(RtiTargetValue::skullIndex));
    if (skull && skull->IsAlive() && IsLkRagingSpirit(skull->GetEntry()))
        icons.erase(icons.begin());
    for (size_t i = 0; i < icons.size(); ++i)
    {
        Unit* marked = botAI->GetUnit(group->GetTargetIcon(icons[i]));
        if (i < sorted.size())
        {
            if (marked != sorted[i])
                group->SetTargetIcon(icons[i], bot->GetGUID(), sorted[i]->GetGUID());
        }
        else if (marked && IsLkValkyr(marked))
            group->SetTargetIcon(icons[i], bot->GetGUID(), ObjectGuid::Empty);
    }

    return true;
}

bool IccLichKingAddsAction::HandleValkyrAssignment(std::vector<Unit*> const& grabbingValkyrs)
{
    auto* group = bot->GetGroup();
    if (!group || grabbingValkyrs.empty())
        return false;

    auto carriers = grabbingValkyrs;
    auto edge = [](Unit* unit) { return int(unit->GetExactDist2d(&ICC_LICH_KING_CENTER_POSITION) / 5.0f); };
    std::sort(carriers.begin(), carriers.end(),
              [&](Unit* a, Unit* b) { return edge(a) != edge(b) ? edge(a) > edge(b) : a->GetGUID() < b->GetGUID(); });

    std::vector<unsigned> occupied(carriers.size());
    std::vector<ObjectGuid> available;
    auto const& defile = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
    for (auto const& slot : group->GetMemberSlots())
    {
        Player* member = ObjectAccessor::GetPlayer(*bot, slot.guid);
        if (!member || !member->IsAlive() || !member->IsInWorld() || !member->InSamePhase(bot) ||
            member->GetVehicle() || !member->GetSession() || !member->IsInCombat() ||
            member->GetExactDist2d(bot) > 140.0f || std::abs(member->GetPositionZ() - bot->GetPositionZ()) > 5.0f)
            continue;

        if (member->GetSession()->GetSessionOrigin() == SessionOrigin::HumanClient)
        {
            auto* cast = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            if (!cast)
                cast = member->GetCurrentSpell(CURRENT_CHANNELED_SPELL);

            ObjectGuid focus = cast ? cast->m_targets.GetUnitTargetGUID()
                                    : (member->GetVictim() ? member->GetVictim()->GetGUID() : ObjectGuid::Empty);
            for (std::size_t i = 0; i < carriers.size(); ++i)
                if (carriers[i]->GetGUID() == focus)
                    ++occupied[i];
            continue;
        }

        if (member->GetGUID() == defile.targetGuid && getMSTimeDiff(defile.castTime, getMSTime()) <= 3000)
            continue;

        if (!PlayerbotAI::IsTank(member) && !PlayerbotAI::IsHeal(member) && LkCanChooseTarget(*member))
            available.push_back(member->GetGUID());
    }

    std::sort(available.begin(), available.end());
    auto it = std::find(available.begin(), available.end(), bot->GetGUID());
    if (it == available.end())
        return false;

    auto index = IccLichKingNativePolicy::Assignment(occupied, it - available.begin());
    if (!index)
        return false;

    Unit* carrier = carriers[*index];
    if (!IccLichKingNativePolicy::LiveCarrier(*bot, carrier) || !bot->IsValidAttackTarget(carrier) ||
        !bot->IsWithinLOSInMap(carrier))
        return false;

    if (bot->GetVictim() != carrier)
        return Attack(carrier);

    return ApplyCCToValkyr(carrier);
}

std::optional<std::pair<float, float>> IccLichKingAddsAction::DefileAwareStep(float tx, float ty,
                                                                              std::vector<Unit*> const& defiles,
                                                                              Difficulty diff)
{
    float const px = bot->GetPositionX();
    float const py = bot->GetPositionY();
    float const ddx = tx - px;
    float const ddy = ty - py;
    float const fullLen = std::hypot(ddx, ddy);
    if (fullLen < 0.01f)
        return std::pair{tx, ty};

    static constexpr float STEP_DISTANCE = 10.0f;
    static constexpr float MARGIN = 2.0f;
    static constexpr int SAMPLES = 5;

    auto PathSafe = [&](float ex, float ey) -> bool
    {
        for (int s = 1; s <= SAMPLES; ++s)
        {
            float const t = float(s) / float(SAMPLES);
            float const sx = px + (ex - px) * t;
            float const sy = py + (ey - py) * t;
            for (Unit const* defile : defiles)
            {
                float const radius = GetDefileEffectiveRadius(defile, diff);
                float const d = std::hypot(sx - defile->GetPositionX(), sy - defile->GetPositionY());
                if (d < radius + MARGIN)
                    return false;
            }
        }
        return true;
    };

    float const stepLen = std::min(STEP_DISTANCE, fullLen);
    float const baseAngle = std::atan2(ddy, ddx);

    for (int offset = 0; offset <= 8; ++offset)
    {
        for (int dir : {-1, 1})
        {
            if (offset == 0 && dir > 0)
                continue;
            float const angle = baseAngle + dir * offset * float(M_PI) / 8.0f;
            float const ex = px + stepLen * std::cos(angle);
            float const ey = py + stepLen * std::sin(angle);
            if (PathSafe(ex, ey))
                return std::pair{ex, ey};
        }
    }

    return std::nullopt;
}

bool IccLichKingAddsAction::HandleVileSpiritMechanics()
{
    static constexpr float ARRIVE_TOLERANCE = 4.0f;

    // Defile target: let HandleDefileMechanics() handle movement
    // (perpendicular run). Don't override with spirit chase or slot
    // movement.
    auto const& defileInfo = IcecrownHelpers::IccState(bot->GetInstanceId()).defileCast;
    if (!defileInfo.targetGuid.IsEmpty() && getMSTimeDiff(defileInfo.castTime, getMSTime()) <= 3000 &&
        defileInfo.targetGuid == bot->GetGUID())
        return false;

    auto const encounter = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (!encounter.Group || encounter.Group->VileSlot < 0 || encounter.Group->VileSpirits.empty())
        return false;

    std::vector<Unit*> spirits;
    std::vector<Unit*> defiles;
    for (ObjectGuid guid : encounter.Group->VileSpirits)
        if (Unit* unit = botAI->GetUnit(guid); unit && unit->IsAlive())
            spirits.push_back(unit);
    for (ObjectGuid guid : encounter.Group->Defiles)
        if (Unit* unit = botAI->GetUnit(guid); unit && unit->IsAlive())
            defiles.push_back(unit);
    Difficulty const diff = bot->GetRaidDifficulty();
    int const sharedSlot = encounter.Group->VileSlot;
    Position const slots[] = {ICC_LK_VILE_SPIRIT1_POSITION, ICC_LK_VILE_SPIRIT2_POSITION, ICC_LK_VILE_SPIRIT3_POSITION};

    int const chosen = sharedSlot;
    Position const& slotPos = slots[chosen];

    // Intercept only under an observed cooldown. Otherwise stay with the raid.
    auto protectedTank = [&]()
    {
        for (uint32 id : {33206u, 47788u, 22812u, 498u, 871u, 48792u})
            if (auto* aura = bot->GetAura(id); aura && aura->GetDuration() >= 3000)
                return true;
        return false;
    };
    if (LichKingAddTank(botAI) && !bot->HealthBelowPct(85) && protectedTank())
    {
        static constexpr float LEASH_RADIUS = 40.0f;

        float const anchorX = slotPos.GetPositionX();
        float const anchorY = slotPos.GetPositionY();

        // Find spirit closest to the slot (not to bot) — that's the spirit
        // most likely to reach the raid stack first.
        Unit* chaseTarget = nullptr;
        float chaseTargetDist = std::numeric_limits<float>::max();
        for (Unit* spirit : spirits)
        {
            float const d = std::hypot(spirit->GetPositionX() - anchorX, spirit->GetPositionY() - anchorY);
            if (d < chaseTargetDist)
            {
                chaseTargetDist = d;
                chaseTarget = spirit;
            }
        }

        float ax = anchorX;
        float ay = anchorY;
        if (chaseTarget)
        {
            float tx = chaseTarget->GetPositionX();
            float ty = chaseTarget->GetPositionY();
            float const dxc = tx - anchorX;
            float const dyc = ty - anchorY;
            float const lenc = std::hypot(dxc, dyc);
            if (lenc > LEASH_RADIUS)
            {
                // Spirit too far from slot — clamp chase point to leash radius
                tx = anchorX + dxc * LEASH_RADIUS / lenc;
                ty = anchorY + dyc * LEASH_RADIUS / lenc;
            }
            ax = tx;
            ay = ty;
        }

        float az = slotPos.GetPositionZ();

        float const distToAnchor = std::hypot(bot->GetPositionX() - ax, bot->GetPositionY() - ay);
        if (distToAnchor <= ARRIVE_TOLERANCE)
            return false;

        auto const safeStep1 = DefileAwareStep(ax, ay, defiles, diff);
        if (!safeStep1)
            return false;

        auto const [sx, sy] = *safeStep1;
        float sz = az;
        bot->UpdateAllowedPositionZ(sx, sy, sz);

        return MoveTo(bot->GetMapId(), sx, sy, sz, false, false, false, true, MovementPriority::MOVEMENT_FORCED, true,
                      false);
    }

    // Hunter trap duty: only the lowest-GUID alive bot hunter handles it so
    // multiple hunters don't pile up at center. Real-player hunters are skipped
    // — they may not know the strategy, so a bot owns the role.
    bool isDesignatedHunter = false;
    if (bot->getClass() == CLASS_HUNTER)
    {
        Group* hunterGroup = bot->GetGroup();
        if (hunterGroup)
        {
            ObjectGuid bestGuid;
            for (GroupReference* ref = hunterGroup->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->GetSource();
                if (!member || !member->IsAlive())
                    continue;
                if (member->getClass() != CLASS_HUNTER)
                    continue;
                if (!GET_PLAYERBOT_AI(member))
                    continue;

                if (bestGuid.IsEmpty() || member->GetGUID() < bestGuid)
                    bestGuid = member->GetGUID();
            }
            isDesignatedHunter = (!bestGuid.IsEmpty() && bot->GetGUID() == bestGuid);
        }
    }

    // Skip the spirit-flee logic entirely if boss is casting Harvest Soul(s).
    // The harvested player must stay alive — flee movement breaks range for
    // healers and gets the soul victim killed, buffing LK and wiping raid.
    Unit* Boss = AI_VALUE2(Unit*, "find target", "the lich king");
    bool const bossCastingHarvest = Boss && Boss->HasUnitState(UNIT_STATE_CASTING) &&
        (Boss->FindCurrentSpellBySpellId(SPELL_HARVEST_SOUL_LK) ||
         Boss->FindCurrentSpellBySpellId(SPELL_HARVEST_SOULS_LK_25) ||
         Boss->FindCurrentSpellBySpellId(SPELL_HARVEST_SOULS_LK_H1) ||
         Boss->FindCurrentSpellBySpellId(SPELL_HARVEST_SOULS_LK_H2) ||
         Boss->FindCurrentSpellBySpellId(SPELL_HARVEST_SOULS_LK_H3));

    if (!PlayerbotAI::IsTank(bot) && !bossCastingHarvest)
    {
        // Flee to MT if a spirit is targeting this bot OR is within FLEE_RANGE.
        // Either condition is enough — proximity catches spirits that haven't
        // committed a target yet, targeting catches faraway chasers.
        static constexpr float FLEE_RANGE = 15.0f;

        Unit* chaser = nullptr;
        for (Unit* spirit : spirits)
        {
            bool const isTargetingBot = spirit->GetVictim() &&
                                        spirit->GetVictim()->GetGUID() == bot->GetGUID();
            bool const isClose = bot->GetDistance2d(spirit) < FLEE_RANGE;
            if (isTargetingBot || isClose)
            {
                chaser = spirit;
                break;
            }
        }

        if (chaser)
        {
            // Flee toward main tank in 10y increments, leash ignored
            Unit* mainTank = LichKingMainTankTarget(botAI);
            if (mainTank && mainTank->IsAlive())
            {
                auto const safeStep2 =
                    DefileAwareStep(mainTank->GetPositionX(), mainTank->GetPositionY(), defiles, diff);
                if (!safeStep2)
                    return false;

                auto const [fx, fy] = *safeStep2;
                float fz = slotPos.GetPositionZ();
                bot->UpdateAllowedPositionZ(fx, fy, fz);
                return MoveTo(bot->GetMapId(), fx, fy, fz, false, false, false, true, MovementPriority::MOVEMENT_FORCED,
                              true, false);
            }
            // No MT — fall through to leash logic
        }
    }

    // Designated hunter: anchored at platform center with 30y leash. Drops
    // Frost Trap to slow spirits. If a spirit is targeting the hunter, flee
    // toward main tank in 10y steps (leash ignored, trap not dropped).
    if (isDesignatedHunter)
    {
        static constexpr float HUNTER_CENTER_X = 503.62f;
        static constexpr float HUNTER_CENTER_Y = -2124.73f;
        static constexpr float HUNTER_LEASH = 4.0f;
        static constexpr float HUNTER_DROP_TOLERANCE = 5.0f;

        float const dxh = bot->GetPositionX() - HUNTER_CENTER_X;
        float const dyh = bot->GetPositionY() - HUNTER_CENTER_Y;
        float const distToCenter = std::hypot(dxh, dyh);

        if (distToCenter > HUNTER_LEASH)
        {
            auto const safeStep3 = DefileAwareStep(HUNTER_CENTER_X, HUNTER_CENTER_Y, defiles, diff);
            if (!safeStep3)
                return false;

            auto const [hx, hy] = *safeStep3;
            float hz = slotPos.GetPositionZ();
            bot->UpdateAllowedPositionZ(hx, hy, hz);
            return MoveTo(bot->GetMapId(), hx, hy, hz, false, false, false, true, MovementPriority::MOVEMENT_FORCED,
                          true, false);
        }

        if (distToCenter <= HUNTER_DROP_TOLERANCE && !bot->GetSpellHistory()->HasCooldown(SPELL_FROST_TRAP1))
        {
            if (botAI->CastSpell("frost trap", bot))
                return true;
        }

        return false;
    }

    // Healers may stay up to 20y from the slot so they can heal the assist tank
    float const arriveTol = PlayerbotAI::IsHeal(bot) ? 20.0f : ARRIVE_TOLERANCE;

    float const tx = slotPos.GetPositionX();
    float const ty = slotPos.GetPositionY();
    float const distToSlot = std::hypot(bot->GetPositionX() - tx, bot->GetPositionY() - ty);
    if (distToSlot <= arriveTol)
        return false;

    auto const safeStep4 = DefileAwareStep(tx, ty, defiles, diff);
    if (!safeStep4)
        return false;

    auto const [sx, sy] = *safeStep4;
    float sz = slotPos.GetPositionZ();
    bot->UpdateAllowedPositionZ(sx, sy, sz);

    return MoveTo(bot->GetMapId(), sx, sy, sz, false, false, false, true,
                  MovementPriority::MOVEMENT_FORCED, true, false);
}

bool IccLichKingAddsAction::HandleIceSphereMechanics()
{
    if (!PlayerbotAI::IsRangedDps(bot))
        return false;
    auto const state = AI_VALUE(IccLichKingBotState, "icc lich king state");
    if (!state.Group)
        return false;
    for (auto const& [guid, owner] : state.Group->SphereOwners)
    {
        Unit* sphere = owner == bot->GetGUID() ? botAI->GetUnit(guid) : nullptr;
        if (!sphere || !sphere->IsAlive())
            continue;
        if (bot->GetVictim() == sphere)
            return false;
        return Attack(sphere);
    }
    return false;
}

bool IccLichKingAddsAction::IsValkyr(Unit* unit)
{
    return IsLkValkyr(unit);
}

bool IccLichKingAddsAction::ApplyCCToValkyr(Unit* valkyr)
{
    if (!IccLichKingNativePolicy::LiveCarrier(*bot, valkyr) || valkyr->HasUnitState(UNIT_STATE_STUNNED) ||
        valkyr->HasAuraType(SPELL_AURA_MOD_ROOT) || valkyr->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED))
        return false;

    switch (bot->getClass())
    {
        case CLASS_MAGE:
            if (!botAI->HasAura("Deep Freeze", valkyr) && botAI->CanCastSpell("Deep Freeze", valkyr))
                return botAI->CastSpell("Deep Freeze", valkyr);
            if (!botAI->HasAura("Frost Nova", valkyr) && botAI->CanCastSpell("Frost Nova", valkyr))
                return botAI->CastSpell("Frost Nova", valkyr);
            if (!botAI->HasAura("Cone of Cold", valkyr) && botAI->CanCastSpell("Cone of Cold", valkyr))
                return botAI->CastSpell("Cone of Cold", valkyr);
            if (!botAI->HasAura("Frostbolt", valkyr) && botAI->CanCastSpell("Frostbolt", valkyr))
                return botAI->CastSpell("Frostbolt", valkyr);
            if (!botAI->HasAura("Slow", valkyr) && botAI->CanCastSpell("Slow", valkyr))
                return botAI->CastSpell("Slow", valkyr);
            break;
        case CLASS_DRUID:
            if (!botAI->HasAura("Bash", valkyr) && botAI->CanCastSpell("Bash", valkyr))
                return botAI->CastSpell("Bash", valkyr);
            if (!botAI->HasAura("Maim", valkyr) && botAI->CanCastSpell("Maim", valkyr))
                return botAI->CastSpell("Maim", valkyr);
            break;
        case CLASS_PALADIN:
            if (!botAI->HasAura("Hammer of Justice", valkyr) && botAI->CanCastSpell("Hammer of Justice", valkyr))
                return botAI->CastSpell("Hammer of Justice", valkyr);
            break;
        case CLASS_WARRIOR:
            if (!botAI->HasAura("Concussion Blow", valkyr) && botAI->CanCastSpell("Concussion Blow", valkyr))
                return botAI->CastSpell("Concussion Blow", valkyr);
            if (!botAI->HasAura("Shockwave", valkyr) && botAI->CanCastSpell("Shockwave", valkyr))
                return botAI->CastSpell("Shockwave", valkyr);
            if (!botAI->HasAura("Hamstring", valkyr) && botAI->CanCastSpell("Hamstring", valkyr))
                return botAI->CastSpell("Hamstring", valkyr);
            if (!botAI->HasAura("Piercing Howl", valkyr) && botAI->CanCastSpell("Piercing Howl", valkyr))
                return botAI->CastSpell("Piercing Howl", valkyr);
            break;
        case CLASS_HUNTER:
            if (!botAI->HasAura("Intimidation", valkyr) && botAI->CanCastSpell("Intimidation", valkyr))
                return botAI->CastSpell("Intimidation", valkyr);
            if (!botAI->HasAura("Concussive Shot", valkyr) && botAI->CanCastSpell("Concussive Shot", valkyr))
                return botAI->CastSpell("Concussive Shot", valkyr);
            if (!botAI->HasAura("Wing Clip", valkyr) && botAI->CanCastSpell("Wing Clip", valkyr))
                return botAI->CastSpell("Wing Clip", valkyr);
            if (!botAI->HasAura("Freezing Trap", valkyr) && botAI->CanCastSpell("Freezing Trap", valkyr))
                return botAI->CastSpell("Freezing Trap", valkyr);
            break;
        case CLASS_ROGUE:
            if (!botAI->HasAura("Kidney Shot", valkyr) && botAI->CanCastSpell("Kidney Shot", valkyr))
                return botAI->CastSpell("Kidney Shot", valkyr);
            if (!botAI->HasAura("Gouge", valkyr) && botAI->CanCastSpell("Gouge", valkyr))
                return botAI->CastSpell("Gouge", valkyr);
            if (!botAI->HasAura("Blind", valkyr) && botAI->CanCastSpell("Blind", valkyr))
                return botAI->CastSpell("Blind", valkyr);
            if (!botAI->HasAura("Deadly Throw", valkyr) && botAI->CanCastSpell("Deadly Throw", valkyr))
                return botAI->CastSpell("Deadly Throw", valkyr);
            break;
        case CLASS_SHAMAN:
            if (!botAI->HasAura("Frost Shock", valkyr) && botAI->CanCastSpell("Frost Shock", valkyr))
                return botAI->CastSpell("Frost Shock", valkyr);
            if (!botAI->HasAura("Earthbind Totem", valkyr) && botAI->CanCastSpell("Earthbind Totem", valkyr))
                return botAI->CastSpell("Earthbind Totem", valkyr);
            break;
        case CLASS_DEATH_KNIGHT:
            if (!botAI->HasAura("Hungering Cold", valkyr) && botAI->CanCastSpell("Hungering Cold", valkyr))
                return botAI->CastSpell("Hungering Cold", valkyr);
            if (!botAI->HasAura("Gnaw", valkyr) && botAI->CanCastSpell("Gnaw", valkyr))
                return botAI->CastSpell("Gnaw", valkyr);
            if (!botAI->HasAura("Chains of Ice", valkyr) && botAI->CanCastSpell("Chains of Ice", valkyr))
                return botAI->CastSpell("Chains of Ice", valkyr);
            if (!botAI->HasAura("Desecration", valkyr) && botAI->CanCastSpell("Desecration", valkyr))
                return botAI->CastSpell("Desecration", valkyr);
            break;
        case CLASS_PRIEST:
            if (!botAI->HasAura("Psychic Horror", valkyr) && botAI->CanCastSpell("Psychic Horror", valkyr))
                return botAI->CastSpell("Psychic Horror", valkyr);
            if (!botAI->HasAura("Mind Flay", valkyr) && botAI->CanCastSpell("Mind Flay", valkyr))
                return botAI->CastSpell("Mind Flay", valkyr);
            break;
        case CLASS_WARLOCK:
            if (!botAI->HasAura("Shadowfury", valkyr) && botAI->CanCastSpell("Shadowfury", valkyr))
                return botAI->CastSpell("Shadowfury", valkyr);
            if (!botAI->HasAura("Death Coil", valkyr) && botAI->CanCastSpell("Death Coil", valkyr))
                return botAI->CastSpell("Death Coil", valkyr);
            if (!botAI->HasAura("Curse of Exhaustion", valkyr) && botAI->CanCastSpell("Curse of Exhaustion", valkyr))
                return botAI->CastSpell("Curse of Exhaustion", valkyr);
            break;
        default:
            break;
    }

    return false;
}

/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveUkHallProgress.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>
#include <tuple>

#include "BotActivityStore.h"
#include "Creature.h"
#include "GameTime.h"
#include "InstanceScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PveContentCatalog.h"

namespace PlayerbotPve
{
namespace
{
// Paired core 0f6350f552cd, db_world creature.sql and creature_formations.sql.
// Includes the Keleseth room formation and both bosses (boss_skarvald_dalronn.cpp).
// waypoint_data 1258740 crosses multiple floors. Never substitute home for live position.
constexpr std::array<PveUkHallSource, 55> Hall{{
    {{28419, 125874}, {121.96300f, 76.88270f, 109.22600f}, 125874},
    {{28419, 125875}, {124.77000f, 53.49520f, 65.68880f}, 125874},
    {{28419, 125876}, {119.10200f, 55.46290f, 65.69930f}, 125874},
    {{28419, 125877}, {35.39150f, 23.59290f, 115.02900f}, 125879},
    {{28419, 125878}, {64.40990f, 28.32470f, 115.05400f}, 125879},
    {{28419, 125879}, {56.80200f, 35.58550f, 115.02900f}, 125879},
    {{28419, 125880}, {43.77210f, -1.57229f, 117.21400f}, 125882},
    {{28419, 125881}, {34.57460f, -1.30757f, 115.19400f}, 125882},
    {{28419, 125882}, {41.13100f, -1.78272f, 116.73500f}, 125882},
    {{28419, 125883}, {68.94540f, 212.74200f, 49.34530f}, 125883},
    {{28419, 125884}, {84.34550f, 208.81100f, 49.60340f}, 125883},
    {{28419, 125885}, {78.69320f, 204.62200f, 49.57070f}, 125883},
    {{24084, 125954}, {79.80620f, 259.62500f, 42.95420f}, 0},
    {{24084, 125955}, {64.85070f, 185.61300f, 49.47390f}, 0},
    {{24084, 125956}, {43.14580f, -34.58950f, 118.86100f}, 0},
    {{24084, 125957}, {66.82470f, 216.41100f, 49.47390f}, 0},
    {{24084, 125958}, {101.41700f, 214.13000f, 49.47390f}, 0},
    {{24084, 125959}, {152.66300f, 278.33900f, 42.95440f}, 0},
    {{24084, 125960}, {124.15000f, 247.50800f, 42.95380f}, 0},
    {{24084, 125961}, {88.38120f, 262.56700f, 42.95420f}, 0},
    {{24084, 125962}, {24.25870f, 22.46060f, 115.11500f}, 0},
    {{24084, 125963}, {134.18300f, 284.56400f, 42.95380f}, 0},
    {{24084, 125964}, {146.57300f, 284.09600f, 42.95440f}, 0},
    {{24084, 125965}, {112.61600f, 238.14200f, 42.95240f}, 0},
    {{24084, 125966}, {103.15400f, 206.28200f, 49.47180f}, 0},
    {{24084, 125967}, {53.11530f, -5.97298f, 118.86100f}, 0},
    {{24084, 125968}, {96.32290f, 265.18200f, 42.95430f}, 0},
    {{24084, 125969}, {103.32100f, 193.91500f, 49.47080f}, 0},
    {{24084, 125970}, {102.42600f, 186.81500f, 49.45900f}, 0},
    {{24084, 125971}, {23.87480f, 1.17052f, 115.11100f}, 0},
    {{24084, 125972}, {71.86840f, 251.33000f, 42.95200f}, 0},
    {{24084, 125973}, {126.66900f, 278.80900f, 42.95440f}, 0},
    {{24085, 125974}, {126.30700f, 273.06100f, 42.87100f}, 0},
    {{24085, 125975}, {96.20570f, 186.07200f, 49.36040f}, 0},
    {{24085, 125976}, {108.85000f, 88.22920f, 65.88630f}, 0},
    {{24085, 125977}, {85.29230f, 257.59000f, 42.86850f}, 0},
    {{29735, 125995}, {115.51600f, 43.26920f, 65.78240f}, 0},
    {{29735, 125998}, {87.20980f, 95.45520f, 86.45340f}, 126033},
    {{23956, 126027}, {131.51800f, 75.93480f, 65.79340f}, 0},
    {{23956, 126028}, {107.21400f, 38.46940f, 65.77560f}, 0},
    {{23956, 126029}, {109.54000f, 45.55030f, 109.09000f}, 0},
    {{23956, 126032}, {221.20300f, 200.62700f, 40.90150f}, 126032},
    {{23956, 126033}, {89.43690f, 98.30510f, 87.24000f}, 126033},
    {{23960, 126034}, {129.90400f, 82.88060f, 65.79960f}, 0},
    {{23960, 126035}, {101.18500f, 50.10990f, 65.78770f}, 0},
    {{23960, 126036}, {103.12500f, 46.62150f, 109.09500f}, 0},
    {{23960, 126037}, {111.59400f, 61.39580f, 109.09500f}, 0},
    {{23960, 126041}, {211.36700f, 194.88300f, 40.90150f}, 126032},
    {{23960, 126042}, {208.51200f, 231.51300f, 40.90140f}, 126032},
    {{23961, 126043}, {136.10700f, 80.18650f, 65.78360f}, 0},
    {{23961, 126044}, {112.25900f, 53.36170f, 65.78610f}, 0},
    {{23961, 126045}, {103.61500f, 59.15280f, 109.09700f}, 0},
    {{23961, 126046}, {197.26700f, 225.97300f, 40.90160f}, 126032},
    {{24200, 126023}, {109.51600f, -33.65800f, 118.86100f}, 126023},
    {{24201, 126024}, {112.02300f, -40.28650f, 118.86100f}, 126023},
}};
constexpr float LocalRadius = 64.0f;
constexpr float MaximumStep = 6.0f;
using Point = std::array<float, 3>;

bool Valid(Point const& point) { return Acore::IsValidMapCoord(point[0], point[1], point[2]); }

float Distance(Point const& a, Point const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

bool BetweenBosses(PveContentObservation const& content, std::uint8_t difficulty)
{
    auto decision = SelectPveDungeonEncounterGoal(content, difficulty);
    if (decision.State != PveObjectiveState::Pending || decision.Goal != 2 || decision.InProgress)
        return false;
    for (std::size_t i = 0; i < PveUKSelectors.size(); ++i)
        if ((PveUKSelectors[i].Symbol == "DATA_DALRONN_AND_SKARVALD" || PveUKSelectors[i].Symbol == "DATA_INGVAR") &&
            content.Values[i] != NOT_STARTED)
            return false;
    return true;
}

// Earliest entry into a native clearance sphere, including interior crossings and a start inside it.
std::optional<float> FirstContact(PveGroundPathObservation const& step, PveUkHallActor const& actor)
{
    double travelled = 0;
    auto previous = step.Start;
    for (auto const& point : step.Points)
    {
        double dot = 0, length2 = 0, offset2 = 0;
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            double delta = point[axis] - previous[axis], offset = actor.Position[axis] - previous[axis];
            dot += delta * offset;
            length2 += delta * delta;
            offset2 += offset * offset;
        }
        double outside = offset2 - static_cast<double>(actor.Margin) * actor.Margin;
        if (outside <= 0)
            return static_cast<float>(travelled);
        auto discriminant = dot * dot - length2 * outside;
        if (dot > 0 && length2 > 0 && discriminant >= 0)
        {
            auto fraction = outside / (dot + std::sqrt(discriminant));
            if (fraction <= 1.0)
                return static_cast<float>(travelled + fraction * std::sqrt(length2));
        }
        travelled += std::sqrt(length2);
        previous = point;
    }
    return std::nullopt;
}
}  // namespace

// Upper stairs, the courtyard and Ingvar's platform. Bounds are a rejection
// filter only. Every step still needs the actual loaded collision and path checks.
bool WithinPveUkUpperRoute(std::array<float, 3> const& p)
{
    if (!Valid(p) || p[0] < 30 || p[0] > 315 || p[1] < -375 || p[1] > 70 || p[2] < 110 || p[2] > 205)
        return false;
    return p[1] >= -70 || p[2] >= 165;
}

bool CanApproachPveUkIngvar(PveContentObservation const& content, std::uint8_t difficulty)
{
    if (difficulty != DUNGEON_DIFFICULTY_NORMAL)
        return false;
    auto decision = SelectPveDungeonEncounterGoal(content, difficulty);
    if (decision.State != PveObjectiveState::Pending || decision.Goal != 3 || decision.InProgress)
        return false;
    for (std::size_t i = 0; i < PveUKSelectors.size(); ++i)
        if (PveUKSelectors[i].Symbol == "DATA_INGVAR")
            return content.Values[i] == NOT_STARTED;
    return false;
}

std::optional<std::array<float, 3>> ObservePveUkIngvarDestination(Map& map, std::uint32_t commonPhase)
{
    auto* native = map.ToInstanceMap();
    auto* script = native ? native->GetInstanceScript() : nullptr;
    if (!commonPhase || !script || map.GetId() != 574 || !map.GetInstanceId() || script->IsEncounterInProgress())
        return std::nullopt;
    auto content = CapturePveContent(*script);
    if (!content || !CanApproachPveUkIngvar(*content, map.GetDifficulty()))
        return std::nullopt;
    auto const& store = map.GetCreatureBySpawnIdStore();
    // The pair is one encounter. Neither an unlooted original corpse nor
    // an unloaded earlier room is grounds for restarting it after DONE.
    for (auto const& old : std::array<PveNativeSpawnAnchor, 3>{{{23953, 126025}, {24200, 126023}, {24201, 126024}}})
    {
        auto [first, last] = store.equal_range(old.Spawn);
        if (first == last)
            continue;
        auto* unit = first->second;
        if (std::next(first) != last || !unit || unit->FindMap() != &map || unit->GetEntry() != old.Entry ||
            unit->GetSpawnId() != old.Spawn || unit->IsAlive() || unit->GetHealth())
            return std::nullopt;
    }
    constexpr Point home{242.677f, -333.595f, 180.56f};
    auto const* data = sObjectMgr->GetCreatureData(126026);
    if (!data || !data->dbData || data->mapid != 574 || data->id != 23954 || !(data->phaseMask & commonPhase) ||
        !(data->spawnMask & 1) || !Valid({data->posX, data->posY, data->posZ}) ||
        Distance(home, {data->posX, data->posY, data->posZ}) > 0.1f || map.GetCreatureRespawnTime(126026) > 0)
        return std::nullopt;
    auto [first, last] = store.equal_range(126026);
    if (first == last)
        return map.IsGridLoaded(home[0], home[1]) ? std::nullopt : std::optional{home};
    auto* boss = first->second;
    if (std::next(first) != last || !boss || boss->FindMap() != &map || boss->GetSpawnId() != 126026 ||
        boss->GetCreatureData() != data || boss->GetEntry() != 23954 || !boss->IsInWorld() ||
        boss->IsDuringRemoveFromWorld() || !(boss->GetPhaseMask() & commonPhase) ||
        boss->GetScriptName() != "boss_ingvar_the_plunderer" || !boss->IsAlive() || !boss->GetHealth() ||
        !boss->IsAIEnabled || !boss->AI() || boss->IsInCombat() || boss->IsEngaged() || boss->IsInEvadeMode() ||
        boss->GetCharmerOrOwnerGUID() || !boss->isTargetableForAttack())
        return std::nullopt;
    Point location{boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ()};
    if (!WithinPveUkUpperRoute(location) || Distance(location, home) > 15)
        return std::nullopt;
    return location;
}

// Broad floor bounds from the paired hall sources. Keep the actual native
// ground corridor, phase and hostile checks even for points inside these bounds.
bool WithinPveUkHall(std::array<float, 3> const& p)
{
    return Valid(p) && p[0] >= 0 && p[0] <= 250 && p[1] >= -65 && p[1] <= 310 && p[2] >= 35 && p[2] <= 125;
}

bool CanStagePveUkHall(PveUkHallProgress const& progress, std::uint64_t tank, std::uint32_t instance, Milliseconds now)
{
    auto const& step = progress.Step;
    return tank && step.Actor == tank && instance && step.Instance == instance && step.Map == 574 && step.Phase &&
           step.SampledAt && now >= step.SampledAt && now - step.SampledAt <= 250 && step.Length > 0 &&
           step.Length <= MaximumStep && step.Points.size() >= 2 && WithinPveUkHall(step.Start) &&
           WithinPveUkHall(step.Destination) && std::all_of(step.Points.begin(), step.Points.end(), WithinPveUkHall) &&
           progress.Blockers.empty() && progress.Linked.empty();
}

std::optional<std::array<float, 3>> PveUkHallPrefix(PveUkHallProgress const& progress)
{
    auto const& step = progress.Step;
    if (progress.Blockers.empty() || !progress.Linked.empty() || step.Map != 574 || !step.Instance || !step.Actor ||
        !step.Phase || step.Points.size() < 2 || step.Points.size() > 32 || step.Points.front() != step.Start ||
        !std::isfinite(step.Length) || step.Length > MaximumStep || !WithinPveUkHall(step.Destination) ||
        !std::all_of(step.Points.begin(), step.Points.end(), WithinPveUkHall))
        return std::nullopt;

    // creature.sql: stationary Tunneling Ghoul spawns in the first gallery.
    // Never use this probe to step into an Overseer patrol, formation or boss.
    float first = step.Length;
    for (auto const& contact : progress.Blockers)
    {
        auto spawn = contact.Source.Spawn;
        if (!contact.Guid || contact.Source.Entry != 24084 ||
            (spawn != 125959 && spawn != 125960 && spawn != 125963 && spawn != 125964 && spawn != 125965 &&
             spawn != 125973) ||
            !std::isfinite(contact.AlongStep) || contact.AlongStep < 0 || contact.AlongStep > step.Length)
            return std::nullopt;
        first = std::min(first, contact.AlongStep);
    }
    // Stop another 1.5 yards before the first full clearance sphere (including
    // motion and reaches). A sub-yard step would already count as arrival.
    float remaining = first - 1.5f;
    if (remaining <= 1.0f)
        return std::nullopt;
    auto last = step.Start;
    for (auto const& point : step.Points)
    {
        auto length = Distance(last, point);
        if (length >= remaining && length > 0)
        {
            Point candidate{};
            for (std::size_t axis = 0; axis < candidate.size(); ++axis)
                candidate[axis] = last[axis] + (point[axis] - last[axis]) * (remaining / length);
            if (WithinPveUkHall(candidate) && Distance(candidate, step.Start) > 1.0f)
                return candidate;
            return std::nullopt;
        }
        remaining -= length;
        last = point;
    }
    return std::nullopt;
}

std::span<PveUkHallSource const> PveUkHallSources() { return Hall; }

std::optional<PveUkHallProgress> AssessPveUkHallProgress(PveContentObservation const& content, std::uint8_t difficulty,
                                                         PveGroundPathObservation const& step,
                                                         std::span<PveUkHallActor const> actors, Milliseconds now)
{
    if (!BetweenBosses(content, difficulty) || actors.size() != Hall.size() || step.Map != 574 || !step.Instance ||
        !step.Actor || !step.Phase || !step.SampledAt || now < step.SampledAt || now - step.SampledAt > 250 ||
        step.Points.size() < 2 || step.Points.size() > 32 || !Valid(step.Start) || !Valid(step.Destination) ||
        step.Points.front() != step.Start || !std::isfinite(step.Length) || step.Length <= 0 ||
        step.Length > MaximumStep || Distance(step.Points.back(), step.Destination) > 1.0f)
        return std::nullopt;
    float length = 0;
    auto prior = step.Start;
    for (auto const& point : step.Points)
    {
        if (!Valid(point))
            return std::nullopt;
        length += Distance(prior, point);
        prior = point;
    }
    if (length <= 0 || length > MaximumStep || std::abs(length - step.Length) > 0.01f)
        return std::nullopt;

    PveUkHallProgress result;
    result.Step = step;
    std::set<std::uint64_t> seen, direct;
    std::set<std::uint32_t> links;
    for (std::size_t i = 0; i < Hall.size(); ++i)
    {
        auto const& actor = actors[i];
        auto const& row = Hall[i];
        if (actor.Source.Spawn != row.Source.Spawn || actor.Source.Entry != row.Source.Entry)
            return std::nullopt;
        if (!actor.Guid)
        {
            if (actor.Respawn)
            {
                auto const& dead = *actor.Respawn;
                if (row.Link == 126023 || dead.Source.Entry != row.Source.Entry ||
                    dead.Source.Spawn != row.Source.Spawn || !(dead.Phase & step.Phase) ||
                    !IsPveNativeRespawnPending(dead, now))
                    return std::nullopt;
            }
            else
            {
                if (Distance(row.Home, step.Start) <= LocalRadius)
                    return std::nullopt;
                ++result.DistantUnloaded;
            }
            continue;
        }
        if (actor.Respawn || !seen.insert(actor.Guid).second || !Valid(actor.Position) ||
            !std::isfinite(actor.Margin) || actor.Margin <= 0 || actor.Margin > LocalRadius - MaximumStep)
            return std::nullopt;
        if (auto contact = FirstContact(step, actor))
        {
            result.Blockers.push_back({actor.Source, actor.Guid, *contact});
            direct.insert(actor.Guid);
            if (row.Link)
                links.insert(row.Link);
        }
    }
    for (std::size_t i = 0; i < Hall.size(); ++i)
        if (links.contains(Hall[i].Link) && !direct.contains(actors[i].Guid) && !actors[i].Respawn)
        {
            if (!actors[i].Guid)
                return std::nullopt;
            result.Linked.push_back(actors[i]);
        }
    std::sort(result.Blockers.begin(), result.Blockers.end(), [](auto const& left, auto const& right)
              { return std::tie(left.AlongStep, left.Source.Spawn) < std::tie(right.AlongStep, right.Source.Spawn); });
    return result;
}

std::optional<PveUkHallProgress> ObservePveUkHallProgress(Player& player, PveGroundPathDiagnostic* diagnostic,
                                                          bool tryPrefix)
{
    auto* map = player.FindMap();
    auto* native = map ? map->ToInstanceMap() : nullptr;
    auto* instance = native ? native->GetInstanceScript() : nullptr;
    if (!instance || map->GetId() != 574 || !map->GetInstanceId() || !player.GetGroup() || !player.IsAlive() ||
        !player.IsInWorld() || player.IsBeingTeleported() || player.IsDuringRemoveFromWorld() || player.IsInCombat() ||
        player.GetCharmerGUID() || player.GetVehicle() || player.GetTransport())
        return std::nullopt;
    auto content = CapturePveContent(*instance);
    if (!content || !BetweenBosses(*content, map->GetDifficulty()))
        return std::nullopt;
    // A surviving original Keleseth contradicts DONE. An unloaded boss is not required after DONE.
    auto const& store = map->GetCreatureBySpawnIdStore();
    auto boss = store.equal_range(126025);
    if (boss.first != boss.second)
    {
        auto* prior = boss.first->second;
        if (std::next(boss.first) != boss.second || !prior || prior->FindMap() != map || prior->GetEntry() != 23953 ||
            prior->IsAlive() || prior->GetHealth())
            return std::nullopt;
    }
    // A DB anchor may guide geometry while the far grid is unloaded. It never authorizes a pull.
    auto destination =
        std::find_if(Hall.begin(), Hall.end(), [](auto const& row) { return row.Source.Spawn == 126023; });
    if (destination == Hall.end())
        return std::nullopt;
    auto step = ObservePveLivingRouteStep(player, destination->Home, diagnostic);
    if (!step)
        return std::nullopt;
    for (float dx : {-LocalRadius, LocalRadius})
        for (float dy : {-LocalRadius, LocalRadius})
            if (!map->IsGridLoaded(step->Start[0] + dx, step->Start[1] + dy))
                return std::nullopt;
    std::array<PveUkHallActor, Hall.size()> actors{};
    for (std::size_t i = 0; i < Hall.size(); ++i)
    {
        auto const& row = Hall[i];
        auto& actor = actors[i];
        actor.Source = row.Source;
        auto const* data = sObjectMgr->GetCreatureData(row.Source.Spawn);
        if (!data || !data->dbData || data->mapid != 574 || data->id != row.Source.Entry ||
            !(data->phaseMask & step->Phase) || !(data->spawnMask & (1u << map->GetDifficulty())) ||
            !Valid({data->posX, data->posY, data->posZ}) ||
            Distance({data->posX, data->posY, data->posZ}, row.Home) > 0.1f)
            return std::nullopt;
        auto range = store.equal_range(row.Source.Spawn);
        auto* unit = range.first == range.second ? nullptr : range.first->second;
        if (range.first != range.second &&
            (std::next(range.first) != range.second || !unit || !unit->IsInWorld() || unit->FindMap() != map ||
             unit->IsDuringRemoveFromWorld() || !unit->InSamePhase(&player) || unit->GetCreatureData() != data ||
             unit->GetSpawnId() != row.Source.Spawn || unit->GetEntry() != row.Source.Entry))
            return std::nullopt;
        if (!unit || !unit->IsAlive())
        {
            auto deadline = map->GetCreatureRespawnTime(row.Source.Spawn);
            if (unit)
            {
                auto local = unit->GetRespawnTime();
                if (unit->GetHealth() || unit->IsInCombat() || unit->GetVictim() ||
                    (unit->getDeathState() != DeathState::Corpse && unit->getDeathState() != DeathState::Dead) ||
                    local <= 0 || (deadline && local > deadline))
                    return std::nullopt;
                deadline = local;
            }
            if (deadline > 0)
            {
                auto now = GameTime::GetGameTime().count();
                if (now <= 0)
                    return std::nullopt;
                actor.Respawn =
                    PveNativeRespawnObservation{row.Source, data->phaseMask, step->SampledAt,
                                                static_cast<std::uint64_t>(now), static_cast<std::uint64_t>(deadline)};
            }
            continue;
        }
        if (!unit->GetHealth() || !unit->IsAIEnabled || !unit->AI() || unit->IsControlledByPlayer() ||
            unit->GetCharmerOrOwnerGUID() || unit->IsInCombat() || unit->IsEngaged() || unit->IsInEvadeMode() ||
            !unit->isTargetableForAttack() || !unit->IsHostileTo(&player))
            return std::nullopt;
        if (row.Link == 126023)
        {
            // utgarde_keep.h: DATA_SKARVALD=6, DATA_DALRONN=5. Ghosts use other selectors.
            bool skarvald = row.Source.Entry == 24200;
            if (instance->GetGuidData(skarvald ? 6 : 5) != unit->GetGUID() ||
                unit->GetScriptName() != (skarvald ? "boss_skarvald_the_constructor" : "boss_dalronn_the_controller"))
                return std::nullopt;
        }
        else if (unit->GetAIName() != "SmartAI")
            return std::nullopt;
        actor.Guid = unit->GetGUID().GetRawValue();
        actor.Position = {unit->GetPositionX(), unit->GetPositionY(), unit->GetPositionZ()};
        float aggro = unit->GetAggroRange(&player), attack = unit->GetAttackDistance(&player);
        float speed = unit->GetSpeed(MOVE_RUN);
        if (!std::isfinite(aggro) || !std::isfinite(attack) || !std::isfinite(speed) || aggro < 0 || attack < 0 ||
            speed < 0 || unit->GetCombatReach() < 0 || player.GetCombatReach() < 0)
            return std::nullopt;
        // Match the existing clearance margin. Current proximity does not predict the next patrol leg.
        actor.Margin = std::max(aggro, attack) + speed + unit->GetCombatReach() + player.GetCombatReach() + 2.0f;
    }
    auto progress = AssessPveUkHallProgress(*content, map->GetDifficulty(), *step, actors, MonotonicNow());
    if (!progress || !tryPrefix || map->GetDifficulty() != DUNGEON_DIFFICULTY_NORMAL || !player.IsStopped())
        return progress;
    auto hint = PveUkHallPrefix(*progress);
    if (!hint)
        return progress;
    // One bounded retry only. Never truncate a movement spline or relax its
    // clearance. Keep the original contact and timestamp on failure.
    auto& point = *hint;
    auto floor = map->GetHeight(step->Phase, point[0], point[1], point[2] + 1.0f, true, 3.0f);
    if (!std::isfinite(floor) || std::abs(point[2] - floor) > 0.5f)
        return progress;
    point[2] = floor;
    auto retry = ObservePveGroundPath(player, point);
    if (!retry || retry->Actor != step->Actor || retry->Map != step->Map || retry->Instance != step->Instance ||
        retry->Phase != step->Phase || retry->Start != step->Start || retry->Points.empty() ||
        retry->Length >= progress->Blockers.front().AlongStep || Distance(step->Start, point) <= 1.0f ||
        Distance(step->Start, retry->Points.back()) <= 1.0f)
        return progress;
    retry->SampledAt = step->SampledAt;
    auto now = MonotonicNow();
    auto shorter = AssessPveUkHallProgress(*content, map->GetDifficulty(), *retry, actors, now);
    if (shorter && CanStagePveUkHall(*shorter, step->Actor, step->Instance, now))
        return shorter;
    return progress;
}
}  // namespace PlayerbotPve

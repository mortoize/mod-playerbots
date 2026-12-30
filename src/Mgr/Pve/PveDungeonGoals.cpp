/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveDungeonGoals.h"

#include "InstanceScript.h"

namespace PlayerbotPve
{
namespace
{
// Pinned native UK header/instance script and core data/sql/base/db_world/creature.sql.
// Keleseth patrols; current native position is observed, not replaced by a fixed approach point.
constexpr std::array<PveNativeSpawnAnchor, 1> Keleseth{{{23953, 126025}}};
constexpr std::array<PveNativeSpawnAnchor, 2> SkarvaldDalronn{{{24200, 126023}, {24201, 126024}}};
constexpr std::array<PveNativeSpawnAnchor, 1> Ingvar{{{23954, 126026}}};
constexpr std::array<PveDungeonEncounterGoal, 3> UkGoals{
    {{1, "DATA_KELESETH", Keleseth}, {2, "DATA_DALRONN_AND_SKARVALD", SkarvaldDalronn}, {3, "DATA_INGVAR", Ingvar}}};

// World identities from paired db_world/creature.sql. Each selector follows its corresponding
// instance_*.cpp and boss script. Ordered objectives need not follow numeric BossState indices.
template <std::uint32_t Entry, std::uint32_t Spawn>
constexpr std::array<PveNativeSpawnAnchor, 1> BossSpawn{{{Entry, Spawn}}};

// boss_svala.cpp transforms the original 29281 to 26668 without changing the spawn.
constexpr std::array<PveDungeonEncounterGoal, 4> UpGoals{{
    {1, "DATA_SVALA_SORROWGRAVE", BossSpawn<29281, 126115>},
    {2, "DATA_GORTOK_PALEHOOF", BossSpawn<26687, 126102>},
    {3, "DATA_SKADI_THE_RUTHLESS", BossSpawn<26693, 126103>},
    {4, "DATA_KING_YMIRON", BossSpawn<26861, 126255>},
}};

// instance_nexus.cpp SetData marks each prison sphere through its own BossState. The
// faction-swapped heroic Commander is optional in PveNEXObjectives, never a normal-mode gate.
constexpr std::array<PveDungeonEncounterGoal, 7> NexusGoals{{
    {1, "DATA_MAGUS_TELESTRA_EVENT", BossSpawn<26731, 126480>},
    {2, "DATA_ANOMALUS_EVENT", BossSpawn<26763, 126599>},
    {3, "DATA_ORMOROK_EVENT", BossSpawn<26794, 126663>},
    {4, "DATA_TELESTRA_ORB", {}, PveDungeonGoalSource::Event},
    {5, "DATA_ANOMALUS_ORB", {}, PveDungeonGoalSource::Event},
    {6, "DATA_ORMOROK_ORB", {}, PveDungeonGoalSource::Event},
    {7, "DATA_KERISTRASZA_EVENT", BossSpawn<26723, 126453>},
}};

// Brann is a landmark, never a kill target. instance_halls_of_stone.cpp documents
// that post-event dialogue toggles Encounter[2]. Only GetBossState(2) is authoritative.
constexpr std::array<PveDungeonEncounterGoal, 4> StoneGoals{{
    {1, "BOSS_KRYSTALLUS", BossSpawn<27977, 126790>},
    {2, "BOSS_MAIDEN_OF_GRIEF", BossSpawn<27975, 126789>},
    {3, "BOSS_TRIBUNAL_OF_AGES", BossSpawn<28070, 126801>, PveDungeonGoalSource::Event},
    {4, "BOSS_SJONNIR", BossSpawn<27978, 126792>},
}};

constexpr std::array<PveDungeonEncounterGoal, 4> LightningGoals{{
    {1, "DATA_BJARNGRIM", BossSpawn<28586, 126981>},
    {2, "DATA_VOLKHAN", BossSpawn<28587, 126982>},
    {3, "DATA_IONAR", BossSpawn<28546, 126873>},
    {4, "DATA_LOKEN", BossSpawn<28923, 126985>},
}};

constexpr std::array<PveDungeonEncounterGoal, 2> SoulsGoals{{
    {1, "DATA_BRONJAHM", BossSpawn<36497, 201707>},
    {2, "DATA_DEVOURER", BossSpawn<36502, 201736>},
}};

// Ick's script controls the paired fight. Starters and RP actors (36794) do not prove
// Tyrannus's presence. Only DATA_TYRANNUS in the instance's GetData records his defeat.
constexpr std::array<PveDungeonEncounterGoal, 3> PitGoals{{
    {1, "DATA_GARFROST", BossSpawn<36494, 201992>},
    {2, "DATA_ICK", BossSpawn<36476, 202042>},
    {3, "DATA_TYRANNUS", {}, PveDungeonGoalSource::Tyrannus},
}};

// halls_of_reflection.cpp marks the escape DONE. Neither the introductory Lich King
// (37226), the general, a wall nor the vanishing pursuit actor is a completion signal.
constexpr std::array<PveDungeonEncounterGoal, 3> ReflectionGoals{{
    {1, "DATA_FALRIC", BossSpawn<38112, 1971983>},
    {2, "DATA_MARWYN", BossSpawn<38113, 1971984>},
    {3, "DATA_LICH_KING", BossSpawn<36954, 1972025>, PveDungeonGoalSource::Event},
}};

// instance_oculus.cpp tracks all four through GetData. DATA_CC_COUNT is only a counter.
constexpr std::array<PveDungeonEncounterGoal, 4> OculusGoals{{
    {1, "DATA_DRAKOS", BossSpawn<27654, 100172>},
    {2, "DATA_VAROS", BossSpawn<27447, 100235>},
    {3, "DATA_UROM", BossSpawn<27655, 100220>},
    {4, "DATA_EREGOS", BossSpawn<27656, 1971378>},
}};

// CullingOfStratholme scripts summon the actors. Arthas progress cannot prove a boss victory.
constexpr std::array<PveDungeonEncounterGoal, 4> CullingGoals{{
    {1, "BOSS_MEATHOOK", {}, PveDungeonGoalSource::Event},
    {2, "BOSS_SALRAMM", {}, PveDungeonGoalSource::Event},
    {3, "BOSS_EPOCH", {}, PveDungeonGoalSource::Event},
    {4, "BOSS_MAL_GANIS", {}, PveDungeonGoalSource::Event},
}};

// drak_tharon_keep.h reserves index 2 for crystals. Only DATA_NOVOS records the boss.
constexpr std::array<PveDungeonEncounterGoal, 4> DrakTharonGoals{{
    {1, "DATA_TROLLGORE", BossSpawn<26630, 127422>},
    {2, "DATA_NOVOS", BossSpawn<26631, 127424>},
    {3, "DATA_DRED", BossSpawn<27483, 127507>},
    {4, "DATA_THARON_JA", BossSpawn<26632, 200143>},
}};

// azjol_nerub.h and BossAI states. Hadronox webbing and the watchers are not completion.
constexpr std::array<PveDungeonEncounterGoal, 3> AzjolGoals{{
    {1, "DATA_KRIKTHIR", BossSpawn<28684, 127214>},
    {2, "DATA_HADRONOX", BossSpawn<28921, 127401>},
    {3, "DATA_ANUBARAK", BossSpawn<29120, 132273>},
}};

// gundrak.h and BossAI states. The elemental phase is not the Colossus death.
constexpr std::array<PveDungeonEncounterGoal, 4> GundrakGoals{{
    {1, "DATA_SLAD_RAN", BossSpawn<29304, 127042>},
    {2, "DATA_MOORABI", BossSpawn<29305, 127043>},
    {3, "DATA_DRAKKARI_COLOSSUS", BossSpawn<29307, 127046>},
    {4, "DATA_GAL_DARAH", BossSpawn<29306, 127044>},
}};

// instance_violet_hold.cpp maps waves 6 and 12 to encounter slots. Require the event end too.
constexpr std::array<PveDungeonEncounterGoal, 4> VioletGoals{{
    {1, "DATA_1ST_BOSS", {}, PveDungeonGoalSource::Event},
    {2, "DATA_2ND_BOSS", {}, PveDungeonGoalSource::Event},
    {3, "DATA_CYANIGOSA", {}, PveDungeonGoalSource::Event},
    {4, "DATA_ENCOUNTER_STATUS", {}, PveDungeonGoalSource::Event},
}};

// ahnkahet.h and BossAI states. Amanitar belongs to the optional heroic objectives.
constexpr std::array<PveDungeonEncounterGoal, 4> AhnkahetGoals{{
    {1, "DATA_ELDER_NADOX", BossSpawn<29309, 131952>},
    {2, "DATA_PRINCE_TALDARAM", BossSpawn<29308, 131951>},
    {3, "DATA_JEDOGA_SHADOWSEEKER", BossSpawn<29310, 131953>},
    {4, "DATA_HERALD_VOLAZJ", BossSpawn<29311, 132298>},
}};

// instance_trial_of_the_champion.cpp owns the team and challenge choices. No fixed boss spawn.
constexpr std::array<PveDungeonEncounterGoal, 3> ChampionGoals{{
    {1, "BOSS_GRAND_CHAMPIONS", {}, PveDungeonGoalSource::Event},
    {2, "BOSS_ARGENT_CHALLENGE", {}, PveDungeonGoalSource::Event},
    {3, "BOSS_BLACK_KNIGHT", {}, PveDungeonGoalSource::Event},
}};
}  // namespace

std::span<PveDungeonEncounterGoal const> FindPveDungeonEncounterGoals(std::uint32_t profile, std::uint32_t version)
{
    if (version != 1)
        return {};
    switch (profile)
    {
        case 574:
            return UkGoals;
        case 575:
            return UpGoals;
        case 576:
            return NexusGoals;
        case 578:
            return OculusGoals;
        case 595:
            return CullingGoals;
        case 599:
            return StoneGoals;
        case 600:
            return DrakTharonGoals;
        case 601:
            return AzjolGoals;
        case 602:
            return LightningGoals;
        case 604:
            return GundrakGoals;
        case 608:
            return VioletGoals;
        case 619:
            return AhnkahetGoals;
        case 632:
            return SoulsGoals;
        case 650:
            return ChampionGoals;
        case 658:
            return PitGoals;
        case 668:
            return ReflectionGoals;
        default:
            return {};
    }
}

PveDungeonGoalDecision SelectPveDungeonEncounterGoal(PveContentObservation const& observed, std::uint8_t difficulty)
{
    auto* profile = FindPveContentProfile(observed.ProfileId);
    auto goals = FindPveDungeonEncounterGoals(observed.ProfileId, observed.ProfileVersion);
    if (!profile || profile->Raid || profile->Version != observed.ProfileVersion || goals.empty() ||
        observed.Values.size() != profile->Selectors.size() || difficulty > 1 ||
        !(profile->DifficultyMask & (1u << difficulty)))
        return {};
    PveDungeonGoalDecision result{PveObjectiveState::Satisfied, 0, false};
    for (auto const& goal : goals)
    {
        auto selector = std::find_if(profile->Selectors.begin(), profile->Selectors.end(),
                                     [&](auto const& value) { return value.Symbol == goal.Selector; });
        if (selector == profile->Selectors.end())
            return {};
        auto value = observed.Values[std::distance(profile->Selectors.begin(), selector)];
        // Some scripts initialize an event's BossState on first interaction. A registered
        // untouched slot still blocks the route. An absent observation remains unknown.
        bool deferred = goal.Source == PveDungeonGoalSource::Event &&
                        selector->Kind == PveNativeSelectorKind::BossState && value == TO_BE_DECIDED;
        if (!value || (*value > SPECIAL && !deferred))
            return {};  // All required native states must be known, even after an earlier pending goal.
        if (*value != DONE && result.State == PveObjectiveState::Satisfied)
            result = {PveObjectiveState::Pending, goal.Id, *value == IN_PROGRESS};
    }
    return result;  // Satisfied encounters alone never establish native reward/outro/exit or run clear.
}

}  // namespace PlayerbotPve

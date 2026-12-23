/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 *
 * Native identities are checked against the paired core source listed in data/pve/instances.json.
 */

#ifndef PLAYERBOTS_PVE_CONTENT_CATALOG_H
#define PLAYERBOTS_PVE_CONTENT_CATALOG_H

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

// clang-format off
namespace PlayerbotPve
{
enum class PveNativeSelectorKind : std::uint8_t
{
    BossState,
    Data,
    SaveState
};

enum class PveContentStatus : std::uint8_t
{
    Declared,
    Ready
};

struct PveNativeSelector
{
    std::string_view Symbol;
    PveNativeSelectorKind Kind;
    std::uint32_t Value;
    bool RequiredState;
};

struct PveContentProfile
{
    std::uint32_t Id;
    std::uint32_t Version;
    std::string_view Code;
    std::string_view NativeScript;
    bool Raid;
    std::uint8_t DifficultyMask;
    PveContentStatus Status;
    std::span<PveNativeSelector const> Selectors;
};

inline constexpr std::string_view PveContentCoreCommit = "0f6350f552cd8d99d011cc7df4dc2b5d05556c29";

inline constexpr std::array<PveNativeSelector, 1> PveONYSelectors =
{{
    {"DATA_ONYXIA", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 15> PveNAXXSelectors =
{{
    {"BOSS_ANUB", PveNativeSelectorKind::BossState, 6, true},
    {"BOSS_FAERLINA", PveNativeSelectorKind::BossState, 7, true},
    {"BOSS_GLUTH", PveNativeSelectorKind::BossState, 2, true},
    {"BOSS_GOTHIK", PveNativeSelectorKind::BossState, 11, true},
    {"BOSS_GROBBULUS", PveNativeSelectorKind::BossState, 1, true},
    {"BOSS_HEIGAN", PveNativeSelectorKind::BossState, 4, true},
    {"BOSS_HORSEMAN", PveNativeSelectorKind::BossState, 12, true},
    {"BOSS_KELTHUZAD", PveNativeSelectorKind::BossState, 14, true},
    {"BOSS_LOATHEB", PveNativeSelectorKind::BossState, 5, true},
    {"BOSS_MAEXXNA", PveNativeSelectorKind::BossState, 8, true},
    {"BOSS_NOTH", PveNativeSelectorKind::BossState, 3, true},
    {"BOSS_PATCHWERK", PveNativeSelectorKind::BossState, 0, true},
    {"BOSS_RAZUVIOUS", PveNativeSelectorKind::BossState, 10, true},
    {"BOSS_SAPPHIRON", PveNativeSelectorKind::BossState, 13, true},
    {"BOSS_THADDIUS", PveNativeSelectorKind::BossState, 9, true},
}};

inline constexpr std::array<PveNativeSelector, 6> PveUKSelectors =
{{
    {"DATA_DALRONN_AND_SKARVALD", PveNativeSelectorKind::Data, 1, true},
    {"DATA_FORGE_1", PveNativeSelectorKind::Data, 100, false},
    {"DATA_FORGE_2", PveNativeSelectorKind::Data, 101, false},
    {"DATA_FORGE_3", PveNativeSelectorKind::Data, 102, false},
    {"DATA_INGVAR", PveNativeSelectorKind::Data, 2, true},
    {"DATA_KELESETH", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 4> PveUPSelectors =
{{
    {"DATA_GORTOK_PALEHOOF", PveNativeSelectorKind::Data, 1, true},
    {"DATA_KING_YMIRON", PveNativeSelectorKind::Data, 3, true},
    {"DATA_SKADI_THE_RUTHLESS", PveNativeSelectorKind::Data, 2, true},
    {"DATA_SVALA_SORROWGRAVE", PveNativeSelectorKind::Data, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 8> PveNEXSelectors =
{{
    {"DATA_ANOMALUS_EVENT", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_ANOMALUS_ORB", PveNativeSelectorKind::BossState, 6, false},
    {"DATA_COMMANDER_EVENT", PveNativeSelectorKind::BossState, 4, true},
    {"DATA_KERISTRASZA_EVENT", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_MAGUS_TELESTRA_EVENT", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_ORMOROK_EVENT", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_ORMOROK_ORB", PveNativeSelectorKind::BossState, 7, false},
    {"DATA_TELESTRA_ORB", PveNativeSelectorKind::BossState, 5, false},
}};

inline constexpr std::array<PveNativeSelector, 5> PveOCSelectors =
{{
    {"DATA_CC_COUNT", PveNativeSelectorKind::Data, 5, false},
    {"DATA_DRAKOS", PveNativeSelectorKind::Data, 0, true},
    {"DATA_EREGOS", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_UROM", PveNativeSelectorKind::Data, 2, true},
    {"DATA_VAROS", PveNativeSelectorKind::Data, 1, true},
}};

inline constexpr std::array<PveNativeSelector, 8> PveCOSSelectors =
{{
    {"BOSS_EPOCH", PveNativeSelectorKind::BossState, 2, true},
    {"BOSS_INFINITE_CORRUPTOR", PveNativeSelectorKind::BossState, 4, true},
    {"BOSS_MAL_GANIS", PveNativeSelectorKind::BossState, 3, true},
    {"BOSS_MEATHOOK", PveNativeSelectorKind::BossState, 0, true},
    {"BOSS_SALRAMM", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_ARTHAS_EVENT", PveNativeSelectorKind::Data, 0, false},
    {"DATA_GUARDIANTIME_EVENT", PveNativeSelectorKind::Data, 1, false},
    {"DATA_INTRO_EVENT_FINISHED", PveNativeSelectorKind::Data, 7, false},
}};

inline constexpr std::array<PveNativeSelector, 4> PveHOSSelectors =
{{
    {"BOSS_KRYSTALLUS", PveNativeSelectorKind::Data, 0, true},
    {"BOSS_MAIDEN_OF_GRIEF", PveNativeSelectorKind::Data, 1, true},
    {"BOSS_SJONNIR", PveNativeSelectorKind::BossState, 3, true},
    {"BOSS_TRIBUNAL_OF_AGES", PveNativeSelectorKind::BossState, 2, true},
}};

inline constexpr std::array<PveNativeSelector, 5> PveDTKSelectors =
{{
    {"DATA_DRED", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_NOVOS", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_NOVOS_CRYSTALS", PveNativeSelectorKind::BossState, 2, false},
    {"DATA_THARON_JA", PveNativeSelectorKind::BossState, 4, true},
    {"DATA_TROLLGORE", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 3> PveANSelectors =
{{
    {"DATA_ANUBARAK", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_HADRONOX", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_KRIKTHIR", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 4> PveHOLSelectors =
{{
    {"DATA_BJARNGRIM", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_IONAR", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_LOKEN", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_VOLKHAN", PveNativeSelectorKind::BossState, 3, true},
}};

inline constexpr std::array<PveNativeSelector, 20> PveULDSelectors =
{{
    {"BOSS_ALGALON", PveNativeSelectorKind::BossState, 13, true},
    {"BOSS_ASSEMBLY", PveNativeSelectorKind::BossState, 4, true},
    {"BOSS_AURIAYA", PveNativeSelectorKind::BossState, 6, true},
    {"BOSS_FREYA", PveNativeSelectorKind::BossState, 9, true},
    {"BOSS_HODIR", PveNativeSelectorKind::BossState, 7, true},
    {"BOSS_IGNIS", PveNativeSelectorKind::BossState, 1, true},
    {"BOSS_KOLOGARN", PveNativeSelectorKind::BossState, 5, true},
    {"BOSS_LEVIATHAN", PveNativeSelectorKind::BossState, 0, true},
    {"BOSS_MIMIRON", PveNativeSelectorKind::BossState, 10, true},
    {"BOSS_RAZORSCALE", PveNativeSelectorKind::BossState, 2, true},
    {"BOSS_THORIM", PveNativeSelectorKind::BossState, 8, true},
    {"BOSS_VEZAX", PveNativeSelectorKind::BossState, 11, true},
    {"BOSS_XT002", PveNativeSelectorKind::BossState, 3, true},
    {"BOSS_YOGGSARON", PveNativeSelectorKind::BossState, 12, true},
    {"DATA_CALL_TRAM", PveNativeSelectorKind::Data, 710, false},
    {"DATA_MAGE_BARRIER", PveNativeSelectorKind::Data, 800, false},
    {"EVENT_TOWER_OF_FLAMES_DESTROYED", PveNativeSelectorKind::Data, 21033, false},
    {"EVENT_TOWER_OF_FROST_DESTROYED", PveNativeSelectorKind::Data, 21032, false},
    {"EVENT_TOWER_OF_LIFE_DESTROYED", PveNativeSelectorKind::Data, 21030, false},
    {"EVENT_TOWER_OF_STORM_DESTROYED", PveNativeSelectorKind::Data, 21031, false},
}};

inline constexpr std::array<PveNativeSelector, 5> PveGDSelectors =
{{
    {"DATA_DRAKKARI_COLOSSUS", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_ECK_THE_FEROCIOUS", PveNativeSelectorKind::BossState, 4, true},
    {"DATA_GAL_DARAH", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_MOORABI", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_SLAD_RAN", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 12> PveVHSelectors =
{{
    {"BOSS_EREKEM", PveNativeSelectorKind::BossState, 4, false},
    {"BOSS_ICHORON", PveNativeSelectorKind::BossState, 5, false},
    {"BOSS_LAVANTHOR", PveNativeSelectorKind::BossState, 6, false},
    {"BOSS_MORAGG", PveNativeSelectorKind::BossState, 3, false},
    {"BOSS_XEVOZZ", PveNativeSelectorKind::BossState, 7, false},
    {"BOSS_ZURAMAT", PveNativeSelectorKind::BossState, 8, false},
    {"DATA_1ST_BOSS", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_2ND_BOSS", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_CYANIGOSA", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_ENCOUNTER_STATUS", PveNativeSelectorKind::Data, 30, false},
    {"DATA_PORTAL_LOCATION", PveNativeSelectorKind::Data, 34, false},
    {"DATA_WAVE_COUNT", PveNativeSelectorKind::Data, 33, false},
}};

inline constexpr std::array<PveNativeSelector, 4> PveOSSelectors =
{{
    {"DATA_SARTHARION", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_SHADRON", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_TENEBRON", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_VESPERON", PveNativeSelectorKind::BossState, 2, true},
}};

inline constexpr std::array<PveNativeSelector, 1> PveEOESelectors =
{{
    {"DATA_MALYGOS", PveNativeSelectorKind::BossState, 0, true},
}};

inline constexpr std::array<PveNativeSelector, 5> PveAKSelectors =
{{
    {"DATA_AMANITAR", PveNativeSelectorKind::BossState, 4, true},
    {"DATA_ELDER_NADOX", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_HERALD_VOLAZJ", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_JEDOGA_SHADOWSEEKER", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_PRINCE_TALDARAM", PveNativeSelectorKind::BossState, 1, true},
}};

inline constexpr std::array<PveNativeSelector, 5> PveVOASelectors =
{{
    {"DATA_STONED", PveNativeSelectorKind::Data, 5, false},
    {"EVENT_ARCHAVON", PveNativeSelectorKind::SaveState, 0, true},
    {"EVENT_EMALON", PveNativeSelectorKind::SaveState, 1, true},
    {"EVENT_KORALON", PveNativeSelectorKind::SaveState, 2, true},
    {"EVENT_TORAVON", PveNativeSelectorKind::SaveState, 3, true},
}};

inline constexpr std::array<PveNativeSelector, 29> PveICCSelectors =
{{
    {"DATA_BLOOD_PRINCE_COUNCIL", PveNativeSelectorKind::BossState, 7, true},
    {"DATA_BLOOD_PRINCE_TRASH", PveNativeSelectorKind::BossState, 14, true},
    {"DATA_BLOOD_QUEEN_LANA_THEL", PveNativeSelectorKind::BossState, 8, true},
    {"DATA_BLOOD_QUICKENING_STATE", PveNativeSelectorKind::Data, 28, false},
    {"DATA_BUFF_AVAILABLE", PveNativeSelectorKind::Data, 251, false},
    {"DATA_COLDFLAME_JETS", PveNativeSelectorKind::Data, 26, false},
    {"DATA_DEATHBRINGER_SAURFANG", PveNativeSelectorKind::BossState, 3, true},
    {"DATA_FESTERGUT", PveNativeSelectorKind::BossState, 4, true},
    {"DATA_HAS_LIMITED_ATTEMPTS", PveNativeSelectorKind::Data, 255, false},
    {"DATA_HEROIC_ATTEMPTS", PveNativeSelectorKind::Data, 29, false},
    {"DATA_ICECROWN_GUNSHIP_BATTLE", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_LADY_DEATHWHISPER", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_LK_HC_AVAILABLE", PveNativeSelectorKind::Data, 256, false},
    {"DATA_LORD_MARROWGAR", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_PROFESSOR_PUTRICIDE", PveNativeSelectorKind::BossState, 6, true},
    {"DATA_PUTRICIDE_TRAP_STATE", PveNativeSelectorKind::Data, 254, false},
    {"DATA_RIMEFANG", PveNativeSelectorKind::Data, 25, false},
    {"DATA_ROTFACE", PveNativeSelectorKind::BossState, 5, true},
    {"DATA_SAURFANG_OUTRO_ZEPPELIN", PveNativeSelectorKind::Data, 44, false},
    {"DATA_SINDRAGOSA", PveNativeSelectorKind::BossState, 11, true},
    {"DATA_SINDRAGOSA_FROSTWYRMS", PveNativeSelectorKind::Data, 23, false},
    {"DATA_SINDRAGOSA_GAUNTLET", PveNativeSelectorKind::BossState, 13, true},
    {"DATA_SINDRAGOSA_INTRO", PveNativeSelectorKind::Data, 257, false},
    {"DATA_SISTER_SVALNA", PveNativeSelectorKind::BossState, 9, true},
    {"DATA_SPINESTALKER", PveNativeSelectorKind::Data, 24, false},
    {"DATA_TEAMID_IN_INSTANCE", PveNativeSelectorKind::Data, 27, false},
    {"DATA_THE_LICH_KING", PveNativeSelectorKind::BossState, 12, true},
    {"DATA_VALITHRIA_DREAMWALKER", PveNativeSelectorKind::BossState, 10, true},
    {"DATA_WEEKLY_QUEST_ID", PveNativeSelectorKind::Data, 252, false},
}};

inline constexpr std::array<PveNativeSelector, 2> PveFOSSelectors =
{{
    {"DATA_BRONJAHM", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_DEVOURER", PveNativeSelectorKind::BossState, 1, true},
}};

inline constexpr std::array<PveNativeSelector, 6> PveTOCRSelectors =
{{
    {"BOSS_ANUBARAK", PveNativeSelectorKind::BossState, 4, true},
    {"BOSS_FACTION_CHAMPIONS", PveNativeSelectorKind::BossState, 2, true},
    {"BOSS_JARAXXUS", PveNativeSelectorKind::BossState, 1, true},
    {"BOSS_NORTHREND_BEASTS", PveNativeSelectorKind::BossState, 0, true},
    {"BOSS_TWIN_VALKYR", PveNativeSelectorKind::BossState, 3, true},
    {"TYPE_INSTANCE_PROGRESS", PveNativeSelectorKind::Data, 1, false},
}};

inline constexpr std::array<PveNativeSelector, 5> PveTOC5Selectors =
{{
    {"BOSS_ARGENT_CHALLENGE", PveNativeSelectorKind::BossState, 1, true},
    {"BOSS_BLACK_KNIGHT", PveNativeSelectorKind::BossState, 2, true},
    {"BOSS_GRAND_CHAMPIONS", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_INSTANCE_PROGRESS", PveNativeSelectorKind::Data, 4, false},
    {"DATA_TEAMID_IN_INSTANCE", PveNativeSelectorKind::Data, 13, false},
}};

inline constexpr std::array<PveNativeSelector, 5> PvePOSSelectors =
{{
    {"DATA_GARFROST", PveNativeSelectorKind::Data, 0, true},
    {"DATA_ICK", PveNativeSelectorKind::Data, 1, true},
    {"DATA_INSTANCE_PROGRESS", PveNativeSelectorKind::Data, 4, false},
    {"DATA_TEAMID_IN_INSTANCE", PveNativeSelectorKind::Data, 5, false},
    {"DATA_TYRANNUS", PveNativeSelectorKind::Data, 2, true},
}};

inline constexpr std::array<PveNativeSelector, 5> PveHORSelectors =
{{
    {"DATA_BATTERED_HILT", PveNativeSelectorKind::Data, 6, false},
    {"DATA_FALRIC", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_LICH_KING", PveNativeSelectorKind::BossState, 2, true},
    {"DATA_MARWYN", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_WAVE_NUMBER", PveNativeSelectorKind::Data, 8, false},
}};

inline constexpr std::array<PveNativeSelector, 7> PveRSSelectors =
{{
    {"DATA_BALTHARUS_THE_WARBORN", PveNativeSelectorKind::BossState, 0, true},
    {"DATA_GENERAL_ZARITHRIAN", PveNativeSelectorKind::BossState, 1, true},
    {"DATA_HALION", PveNativeSelectorKind::BossState, 6, true},
    {"DATA_HALION_INTRO1", PveNativeSelectorKind::BossState, 3, false},
    {"DATA_HALION_INTRO2", PveNativeSelectorKind::BossState, 4, false},
    {"DATA_HALION_INTRO_DONE", PveNativeSelectorKind::BossState, 5, false},
    {"DATA_SAVIANA_RAGEFIRE", PveNativeSelectorKind::BossState, 2, true},
}};

inline constexpr std::array<PveContentProfile, 25> PveContentProfiles =
{{
    {249, 1, "ONY", "instance_onyxias_lair", true, 3,
     PveContentStatus::Declared, PveONYSelectors},
    {533, 1, "NAXX", "instance_naxxramas", true, 3,
     PveContentStatus::Declared, PveNAXXSelectors},
    {574, 1, "UK", "instance_utgarde_keep", false, 3,
     PveContentStatus::Declared, PveUKSelectors},
    {575, 1, "UP", "instance_utgarde_pinnacle", false, 3,
     PveContentStatus::Declared, PveUPSelectors},
    {576, 1, "NEX", "instance_nexus", false, 3,
     PveContentStatus::Declared, PveNEXSelectors},
    {578, 1, "OC", "instance_oculus", false, 3,
     PveContentStatus::Declared, PveOCSelectors},
    {595, 1, "COS", "instance_culling_of_stratholme", false, 3,
     PveContentStatus::Declared, PveCOSSelectors},
    {599, 1, "HOS", "instance_halls_of_stone", false, 3,
     PveContentStatus::Declared, PveHOSSelectors},
    {600, 1, "DTK", "instance_drak_tharon_keep", false, 3,
     PveContentStatus::Declared, PveDTKSelectors},
    {601, 1, "AN", "instance_azjol_nerub", false, 3,
     PveContentStatus::Declared, PveANSelectors},
    {602, 1, "HOL", "instance_halls_of_lightning", false, 3,
     PveContentStatus::Declared, PveHOLSelectors},
    {603, 1, "ULD", "instance_ulduar", true, 3,
     PveContentStatus::Declared, PveULDSelectors},
    {604, 1, "GD", "instance_gundrak", false, 3,
     PveContentStatus::Declared, PveGDSelectors},
    {608, 1, "VH", "instance_violet_hold", false, 3,
     PveContentStatus::Declared, PveVHSelectors},
    {615, 1, "OS", "instance_obsidian_sanctum", true, 3,
     PveContentStatus::Declared, PveOSSelectors},
    {616, 1, "EOE", "instance_eye_of_eternity", true, 3,
     PveContentStatus::Declared, PveEOESelectors},
    {619, 1, "AK", "instance_ahnkahet", false, 3,
     PveContentStatus::Declared, PveAKSelectors},
    {624, 1, "VOA", "instance_vault_of_archavon", true, 3,
     PveContentStatus::Declared, PveVOASelectors},
    {631, 1, "ICC", "instance_icecrown_citadel", true, 15,
     PveContentStatus::Declared, PveICCSelectors},
    {632, 1, "FOS", "instance_forge_of_souls", false, 3,
     PveContentStatus::Declared, PveFOSSelectors},
    {649, 1, "TOCR", "instance_trial_of_the_crusader", true, 15,
     PveContentStatus::Declared, PveTOCRSelectors},
    {650, 1, "TOC5", "instance_trial_of_the_champion", false, 3,
     PveContentStatus::Declared, PveTOC5Selectors},
    {658, 1, "POS", "instance_pit_of_saron", false, 3,
     PveContentStatus::Declared, PvePOSSelectors},
    {668, 1, "HOR", "instance_halls_of_reflection", false, 3,
     PveContentStatus::Declared, PveHORSelectors},
    {724, 1, "RS", "instance_ruby_sanctum", true, 15,
     PveContentStatus::Declared, PveRSSelectors},
}};

inline constexpr PveContentProfile const* FindPveContentProfile(std::uint32_t id)
{
    for (auto const& profile : PveContentProfiles)
        if (profile.Id == id)
            return &profile;
    return nullptr;
}
}  // namespace PlayerbotPve
// clang-format on

#endif

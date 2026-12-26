/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 *
 * Spell-family data adapted from Mortoize's RaidCooldowns-WOTLK, commit 2de055fd5ff716414fc0077fc9bbc5dc804c6906.
 * The original MIT notice is in docs/credits/RaidCooldowns-MIT.txt.
 */

#ifndef PLAYERBOTS_SUPPORT_ABILITY_CATALOG_H
#define PLAYERBOTS_SUPPORT_ABILITY_CATALOG_H

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

// clang-format off
namespace PlayerbotPve
{

enum class AbilityFamily : std::uint16_t
{
    Unknown,
    HymnOfHope,
    Shadowfiend,
    DivinePlea,
    ArcaneTorrent,
    HolyWrath,
    Rebirth,
    Soulstone,
    Reincarnation,
    MarkOfBlood,
    CommandingShout,
    Hysteria,
    Misdirection,
    TricksOfTheTrade,
    ManaSpring,
    BattleShout,
    FearWard,
    Tremor,
    EarthShield,
    Innervate,
    ManaTide,
    LayOnHands,
    Dispersion,
    AuraMastery,
    DivineGuardian,
    DivineSacrifice,
    HandOfFreedom,
    HandOfProtection,
    HandOfSacrifice,
    PainSuppression,
    GuardianSpirit,
    Heroism,
    DivineHymn,
    Tranquility,
    PowerInfusion,
    Intervene,
    Vigilance,
    AntiMagicZone,
    ShieldWall,
    LastStand,
    ShieldBlock,
    EnragedRegeneration,
    DivineProtection,
    SelfLayOnHands,
    Barkskin,
    SurvivalInstincts,
    FrenziedRegeneration,
    IceboundFortitude,
    AntiMagicShell,
    VampiricBlood,
    BoneShield,
    UnbreakableArmor,
    RuneTap,
    DeathPact,
};

enum class AbilityMode : std::uint8_t
{
    Area,
    Channel,
    EnemyAura,
    FriendlyAura,
    InstantHeal,
    Item,
    Pet,
    Resurrection,
    SelfAura,
    SelfResurrection,
    ThreatTransfer,
    Totem,
};

struct SupportAbilityDefinition
{
    AbilityFamily Family;
    std::string_view Code;
    std::uint32_t CanonicalSpell;
    std::span<std::uint32_t const> SpellIds;
    std::span<std::uint32_t const> AuraIds;
    std::span<std::uint32_t const> LearnSpellIds;
    std::span<std::uint32_t const> ProcAuraIds;
    std::span<std::uint32_t const> PulseSpellIds;
    AbilityMode Mode;
    bool Mana;
    bool Personal;
    std::uint32_t RequiredTalent;
};

inline constexpr std::array<std::uint32_t, 1> HymnOfHopeSpellIds =
    {64901};

inline constexpr std::array<std::uint32_t, 1> HymnOfHopeAuraIds =
    {64904};

inline constexpr std::array<std::uint32_t, 1> HymnOfHopeLearnSpellIds =
    {64901};

inline constexpr std::array<std::uint32_t, 0> HymnOfHopeProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> HymnOfHopePulseSpellIds =
    {64904};

inline constexpr std::array<std::uint32_t, 1> ShadowfiendSpellIds =
    {34433};

inline constexpr std::array<std::uint32_t, 0> ShadowfiendAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ShadowfiendLearnSpellIds =
    {34433};

inline constexpr std::array<std::uint32_t, 0> ShadowfiendProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ShadowfiendPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivinePleaSpellIds =
    {54428};

inline constexpr std::array<std::uint32_t, 1> DivinePleaAuraIds =
    {54428};

inline constexpr std::array<std::uint32_t, 1> DivinePleaLearnSpellIds =
    {54428};

inline constexpr std::array<std::uint32_t, 0> DivinePleaProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DivinePleaPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ArcaneTorrentSpellIds =
    {28730};

inline constexpr std::array<std::uint32_t, 0> ArcaneTorrentAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ArcaneTorrentLearnSpellIds =
    {28730};

inline constexpr std::array<std::uint32_t, 0> ArcaneTorrentProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ArcaneTorrentPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 5> HolyWrathSpellIds =
    {2812, 10318, 27139, 48816, 48817};

inline constexpr std::array<std::uint32_t, 0> HolyWrathAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 5> HolyWrathLearnSpellIds =
    {2812, 10318, 27139, 48816, 48817};

inline constexpr std::array<std::uint32_t, 0> HolyWrathProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HolyWrathPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 7> RebirthSpellIds =
    {20484, 20739, 20742, 20747, 20748, 26994, 48477};

inline constexpr std::array<std::uint32_t, 0> RebirthAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 7> RebirthLearnSpellIds =
    {20484, 20739, 20742, 20747, 20748, 26994, 48477};

inline constexpr std::array<std::uint32_t, 0> RebirthProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> RebirthPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 7> SoulstoneSpellIds =
    {20707, 20762, 20763, 20764, 20765, 27239, 47883};

inline constexpr std::array<std::uint32_t, 7> SoulstoneAuraIds =
    {20707, 20762, 20763, 20764, 20765, 27239, 47883};

inline constexpr std::array<std::uint32_t, 7> SoulstoneLearnSpellIds =
    {693, 20752, 20755, 20756, 20757, 27238, 47884};

inline constexpr std::array<std::uint32_t, 0> SoulstoneProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> SoulstonePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 2> ReincarnationSpellIds =
    {20608, 21169};

inline constexpr std::array<std::uint32_t, 0> ReincarnationAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 2> ReincarnationLearnSpellIds =
    {20608, 21169};

inline constexpr std::array<std::uint32_t, 0> ReincarnationProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ReincarnationPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> MarkOfBloodSpellIds =
    {49005};

inline constexpr std::array<std::uint32_t, 1> MarkOfBloodAuraIds =
    {49005};

inline constexpr std::array<std::uint32_t, 1> MarkOfBloodLearnSpellIds =
    {49005};

inline constexpr std::array<std::uint32_t, 0> MarkOfBloodProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> MarkOfBloodPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 3> CommandingShoutSpellIds =
    {469, 47439, 47440};

inline constexpr std::array<std::uint32_t, 3> CommandingShoutAuraIds =
    {469, 47439, 47440};

inline constexpr std::array<std::uint32_t, 3> CommandingShoutLearnSpellIds =
    {469, 47439, 47440};

inline constexpr std::array<std::uint32_t, 0> CommandingShoutProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> CommandingShoutPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> HysteriaSpellIds =
    {49016};

inline constexpr std::array<std::uint32_t, 1> HysteriaAuraIds =
    {49016};

inline constexpr std::array<std::uint32_t, 1> HysteriaLearnSpellIds =
    {49016};

inline constexpr std::array<std::uint32_t, 0> HysteriaProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HysteriaPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> MisdirectionSpellIds =
    {34477};

inline constexpr std::array<std::uint32_t, 1> MisdirectionAuraIds =
    {35079};

inline constexpr std::array<std::uint32_t, 1> MisdirectionLearnSpellIds =
    {34477};

inline constexpr std::array<std::uint32_t, 1> MisdirectionProcAuraIds =
    {35079};

inline constexpr std::array<std::uint32_t, 0> MisdirectionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> TricksOfTheTradeSpellIds =
    {57934};

inline constexpr std::array<std::uint32_t, 1> TricksOfTheTradeAuraIds =
    {57933};

inline constexpr std::array<std::uint32_t, 1> TricksOfTheTradeLearnSpellIds =
    {57934};

inline constexpr std::array<std::uint32_t, 1> TricksOfTheTradeProcAuraIds =
    {59628};

inline constexpr std::array<std::uint32_t, 0> TricksOfTheTradePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 8> ManaSpringSpellIds =
    {5675, 10495, 10496, 10497, 25570, 58771, 58773, 58774};

inline constexpr std::array<std::uint32_t, 1> ManaSpringAuraIds =
    {58777};

inline constexpr std::array<std::uint32_t, 8> ManaSpringLearnSpellIds =
    {5675, 10495, 10496, 10497, 25570, 58771, 58773, 58774};

inline constexpr std::array<std::uint32_t, 0> ManaSpringProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ManaSpringPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 9> BattleShoutSpellIds =
    {6673, 5242, 6192, 11549, 11550, 11551, 25289, 2048, 47436};

inline constexpr std::array<std::uint32_t, 1> BattleShoutAuraIds =
    {47436};

inline constexpr std::array<std::uint32_t, 9> BattleShoutLearnSpellIds =
    {6673, 5242, 6192, 11549, 11550, 11551, 25289, 2048, 47436};

inline constexpr std::array<std::uint32_t, 0> BattleShoutProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> BattleShoutPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> FearWardSpellIds =
    {6346};

inline constexpr std::array<std::uint32_t, 1> FearWardAuraIds =
    {6346};

inline constexpr std::array<std::uint32_t, 1> FearWardLearnSpellIds =
    {6346};

inline constexpr std::array<std::uint32_t, 0> FearWardProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> FearWardPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> TremorSpellIds =
    {8143};

inline constexpr std::array<std::uint32_t, 0> TremorAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> TremorLearnSpellIds =
    {8143};

inline constexpr std::array<std::uint32_t, 0> TremorProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> TremorPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 5> EarthShieldSpellIds =
    {974, 32593, 32594, 49283, 49284};

inline constexpr std::array<std::uint32_t, 5> EarthShieldAuraIds =
    {974, 32593, 32594, 49283, 49284};

inline constexpr std::array<std::uint32_t, 5> EarthShieldLearnSpellIds =
    {974, 32593, 32594, 49283, 49284};

inline constexpr std::array<std::uint32_t, 0> EarthShieldProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> EarthShieldPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> InnervateSpellIds =
    {29166};

inline constexpr std::array<std::uint32_t, 1> InnervateAuraIds =
    {29166};

inline constexpr std::array<std::uint32_t, 1> InnervateLearnSpellIds =
    {29166};

inline constexpr std::array<std::uint32_t, 0> InnervateProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> InnervatePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ManaTideSpellIds =
    {16190};

inline constexpr std::array<std::uint32_t, 0> ManaTideAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ManaTideLearnSpellIds =
    {16190};

inline constexpr std::array<std::uint32_t, 0> ManaTideProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ManaTidePulseSpellIds =
    {39609};

inline constexpr std::array<std::uint32_t, 5> LayOnHandsSpellIds =
    {633, 2800, 10310, 27154, 48788};

inline constexpr std::array<std::uint32_t, 0> LayOnHandsAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 5> LayOnHandsLearnSpellIds =
    {633, 2800, 10310, 27154, 48788};

inline constexpr std::array<std::uint32_t, 0> LayOnHandsProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> LayOnHandsPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DispersionSpellIds =
    {47585};

inline constexpr std::array<std::uint32_t, 1> DispersionAuraIds =
    {47585};

inline constexpr std::array<std::uint32_t, 1> DispersionLearnSpellIds =
    {47585};

inline constexpr std::array<std::uint32_t, 0> DispersionProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DispersionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> AuraMasterySpellIds =
    {31821};

inline constexpr std::array<std::uint32_t, 1> AuraMasteryAuraIds =
    {31821};

inline constexpr std::array<std::uint32_t, 1> AuraMasteryLearnSpellIds =
    {31821};

inline constexpr std::array<std::uint32_t, 0> AuraMasteryProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> AuraMasteryPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineGuardianSpellIds =
    {64205};

inline constexpr std::array<std::uint32_t, 1> DivineGuardianAuraIds =
    {70940};

inline constexpr std::array<std::uint32_t, 1> DivineGuardianLearnSpellIds =
    {64205};

inline constexpr std::array<std::uint32_t, 0> DivineGuardianProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DivineGuardianPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineSacrificeSpellIds =
    {64205};

inline constexpr std::array<std::uint32_t, 1> DivineSacrificeAuraIds =
    {64205};

inline constexpr std::array<std::uint32_t, 1> DivineSacrificeLearnSpellIds =
    {64205};

inline constexpr std::array<std::uint32_t, 0> DivineSacrificeProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DivineSacrificePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> HandOfFreedomSpellIds =
    {1044};

inline constexpr std::array<std::uint32_t, 1> HandOfFreedomAuraIds =
    {1044};

inline constexpr std::array<std::uint32_t, 1> HandOfFreedomLearnSpellIds =
    {1044};

inline constexpr std::array<std::uint32_t, 0> HandOfFreedomProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HandOfFreedomPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 3> HandOfProtectionSpellIds =
    {1022, 5599, 10278};

inline constexpr std::array<std::uint32_t, 3> HandOfProtectionAuraIds =
    {1022, 5599, 10278};

inline constexpr std::array<std::uint32_t, 3> HandOfProtectionLearnSpellIds =
    {1022, 5599, 10278};

inline constexpr std::array<std::uint32_t, 0> HandOfProtectionProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HandOfProtectionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> HandOfSacrificeSpellIds =
    {6940};

inline constexpr std::array<std::uint32_t, 1> HandOfSacrificeAuraIds =
    {6940};

inline constexpr std::array<std::uint32_t, 1> HandOfSacrificeLearnSpellIds =
    {6940};

inline constexpr std::array<std::uint32_t, 0> HandOfSacrificeProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HandOfSacrificePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> PainSuppressionSpellIds =
    {33206};

inline constexpr std::array<std::uint32_t, 1> PainSuppressionAuraIds =
    {33206};

inline constexpr std::array<std::uint32_t, 1> PainSuppressionLearnSpellIds =
    {33206};

inline constexpr std::array<std::uint32_t, 0> PainSuppressionProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> PainSuppressionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> GuardianSpiritSpellIds =
    {47788};

inline constexpr std::array<std::uint32_t, 1> GuardianSpiritAuraIds =
    {47788};

inline constexpr std::array<std::uint32_t, 1> GuardianSpiritLearnSpellIds =
    {47788};

inline constexpr std::array<std::uint32_t, 0> GuardianSpiritProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> GuardianSpiritPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 2> HeroismSpellIds =
    {32182, 2825};

inline constexpr std::array<std::uint32_t, 2> HeroismAuraIds =
    {32182, 2825};

inline constexpr std::array<std::uint32_t, 2> HeroismLearnSpellIds =
    {32182, 2825};

inline constexpr std::array<std::uint32_t, 0> HeroismProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> HeroismPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineHymnSpellIds =
    {64843};

inline constexpr std::array<std::uint32_t, 0> DivineHymnAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineHymnLearnSpellIds =
    {64843};

inline constexpr std::array<std::uint32_t, 0> DivineHymnProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineHymnPulseSpellIds =
    {64844};

inline constexpr std::array<std::uint32_t, 7> TranquilitySpellIds =
    {740, 8918, 9862, 9863, 26983, 48446, 48447};

inline constexpr std::array<std::uint32_t, 0> TranquilityAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 7> TranquilityLearnSpellIds =
    {740, 8918, 9862, 9863, 26983, 48446, 48447};

inline constexpr std::array<std::uint32_t, 0> TranquilityProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 7> TranquilityPulseSpellIds =
    {44203, 44205, 44206, 44207, 44208, 48444, 48445};

inline constexpr std::array<std::uint32_t, 1> PowerInfusionSpellIds =
    {10060};

inline constexpr std::array<std::uint32_t, 1> PowerInfusionAuraIds =
    {10060};

inline constexpr std::array<std::uint32_t, 1> PowerInfusionLearnSpellIds =
    {10060};

inline constexpr std::array<std::uint32_t, 0> PowerInfusionProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> PowerInfusionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> InterveneSpellIds =
    {3411};

inline constexpr std::array<std::uint32_t, 1> InterveneAuraIds =
    {3411};

inline constexpr std::array<std::uint32_t, 1> InterveneLearnSpellIds =
    {3411};

inline constexpr std::array<std::uint32_t, 0> InterveneProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> IntervenePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> VigilanceSpellIds =
    {50720};

inline constexpr std::array<std::uint32_t, 1> VigilanceAuraIds =
    {50720};

inline constexpr std::array<std::uint32_t, 1> VigilanceLearnSpellIds =
    {50720};

inline constexpr std::array<std::uint32_t, 0> VigilanceProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> VigilancePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> AntiMagicZoneSpellIds =
    {51052};

inline constexpr std::array<std::uint32_t, 2> AntiMagicZoneAuraIds =
    {50461, 50462};

inline constexpr std::array<std::uint32_t, 1> AntiMagicZoneLearnSpellIds =
    {51052};

inline constexpr std::array<std::uint32_t, 0> AntiMagicZoneProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> AntiMagicZonePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ShieldWallSpellIds =
    {871};

inline constexpr std::array<std::uint32_t, 1> ShieldWallAuraIds =
    {871};

inline constexpr std::array<std::uint32_t, 1> ShieldWallLearnSpellIds =
    {871};

inline constexpr std::array<std::uint32_t, 0> ShieldWallProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ShieldWallPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> LastStandSpellIds =
    {12975};

inline constexpr std::array<std::uint32_t, 1> LastStandAuraIds =
    {12976};

inline constexpr std::array<std::uint32_t, 1> LastStandLearnSpellIds =
    {12975};

inline constexpr std::array<std::uint32_t, 0> LastStandProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> LastStandPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> ShieldBlockSpellIds =
    {2565};

inline constexpr std::array<std::uint32_t, 1> ShieldBlockAuraIds =
    {2565};

inline constexpr std::array<std::uint32_t, 1> ShieldBlockLearnSpellIds =
    {2565};

inline constexpr std::array<std::uint32_t, 0> ShieldBlockProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> ShieldBlockPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> EnragedRegenerationSpellIds =
    {55694};

inline constexpr std::array<std::uint32_t, 1> EnragedRegenerationAuraIds =
    {55694};

inline constexpr std::array<std::uint32_t, 1> EnragedRegenerationLearnSpellIds =
    {55694};

inline constexpr std::array<std::uint32_t, 0> EnragedRegenerationProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> EnragedRegenerationPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DivineProtectionSpellIds =
    {498};

inline constexpr std::array<std::uint32_t, 1> DivineProtectionAuraIds =
    {498};

inline constexpr std::array<std::uint32_t, 1> DivineProtectionLearnSpellIds =
    {498};

inline constexpr std::array<std::uint32_t, 0> DivineProtectionProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DivineProtectionPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 5> SelfLayOnHandsSpellIds =
    {633, 2800, 10310, 27154, 48788};

inline constexpr std::array<std::uint32_t, 0> SelfLayOnHandsAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 5> SelfLayOnHandsLearnSpellIds =
    {633, 2800, 10310, 27154, 48788};

inline constexpr std::array<std::uint32_t, 0> SelfLayOnHandsProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> SelfLayOnHandsPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> BarkskinSpellIds =
    {22812};

inline constexpr std::array<std::uint32_t, 1> BarkskinAuraIds =
    {22812};

inline constexpr std::array<std::uint32_t, 1> BarkskinLearnSpellIds =
    {22812};

inline constexpr std::array<std::uint32_t, 0> BarkskinProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> BarkskinPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> SurvivalInstinctsSpellIds =
    {61336};

inline constexpr std::array<std::uint32_t, 1> SurvivalInstinctsAuraIds =
    {61336};

inline constexpr std::array<std::uint32_t, 1> SurvivalInstinctsLearnSpellIds =
    {61336};

inline constexpr std::array<std::uint32_t, 0> SurvivalInstinctsProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> SurvivalInstinctsPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> FrenziedRegenerationSpellIds =
    {22842};

inline constexpr std::array<std::uint32_t, 1> FrenziedRegenerationAuraIds =
    {22842};

inline constexpr std::array<std::uint32_t, 1> FrenziedRegenerationLearnSpellIds =
    {22842};

inline constexpr std::array<std::uint32_t, 0> FrenziedRegenerationProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> FrenziedRegenerationPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> IceboundFortitudeSpellIds =
    {48792};

inline constexpr std::array<std::uint32_t, 1> IceboundFortitudeAuraIds =
    {48792};

inline constexpr std::array<std::uint32_t, 1> IceboundFortitudeLearnSpellIds =
    {48792};

inline constexpr std::array<std::uint32_t, 0> IceboundFortitudeProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> IceboundFortitudePulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> AntiMagicShellSpellIds =
    {48707};

inline constexpr std::array<std::uint32_t, 1> AntiMagicShellAuraIds =
    {48707};

inline constexpr std::array<std::uint32_t, 1> AntiMagicShellLearnSpellIds =
    {48707};

inline constexpr std::array<std::uint32_t, 0> AntiMagicShellProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> AntiMagicShellPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> VampiricBloodSpellIds =
    {55233};

inline constexpr std::array<std::uint32_t, 1> VampiricBloodAuraIds =
    {55233};

inline constexpr std::array<std::uint32_t, 1> VampiricBloodLearnSpellIds =
    {55233};

inline constexpr std::array<std::uint32_t, 0> VampiricBloodProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> VampiricBloodPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> BoneShieldSpellIds =
    {49222};

inline constexpr std::array<std::uint32_t, 1> BoneShieldAuraIds =
    {49222};

inline constexpr std::array<std::uint32_t, 1> BoneShieldLearnSpellIds =
    {49222};

inline constexpr std::array<std::uint32_t, 0> BoneShieldProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> BoneShieldPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> UnbreakableArmorSpellIds =
    {51271};

inline constexpr std::array<std::uint32_t, 1> UnbreakableArmorAuraIds =
    {51271};

inline constexpr std::array<std::uint32_t, 1> UnbreakableArmorLearnSpellIds =
    {51271};

inline constexpr std::array<std::uint32_t, 0> UnbreakableArmorProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> UnbreakableArmorPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> RuneTapSpellIds =
    {48982};

inline constexpr std::array<std::uint32_t, 0> RuneTapAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> RuneTapLearnSpellIds =
    {48982};

inline constexpr std::array<std::uint32_t, 0> RuneTapProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> RuneTapPulseSpellIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DeathPactSpellIds =
    {48743};

inline constexpr std::array<std::uint32_t, 0> DeathPactAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 1> DeathPactLearnSpellIds =
    {48743};

inline constexpr std::array<std::uint32_t, 0> DeathPactProcAuraIds =
    {};

inline constexpr std::array<std::uint32_t, 0> DeathPactPulseSpellIds =
    {};

inline constexpr std::array<SupportAbilityDefinition, 53> SupportAbilityDefinitions =
{{
    {AbilityFamily::HymnOfHope, "HOH", 64901,
     HymnOfHopeSpellIds, HymnOfHopeAuraIds, HymnOfHopeLearnSpellIds,
     HymnOfHopeProcAuraIds, HymnOfHopePulseSpellIds, AbilityMode::Channel, true, false, 0},
    {AbilityFamily::Shadowfiend, "SF", 34433,
     ShadowfiendSpellIds, ShadowfiendAuraIds, ShadowfiendLearnSpellIds,
     ShadowfiendProcAuraIds, ShadowfiendPulseSpellIds, AbilityMode::Pet, true, false, 0},
    {AbilityFamily::DivinePlea, "PLEA", 54428,
     DivinePleaSpellIds, DivinePleaAuraIds, DivinePleaLearnSpellIds,
     DivinePleaProcAuraIds, DivinePleaPulseSpellIds, AbilityMode::SelfAura, true, false, 0},
    {AbilityFamily::ArcaneTorrent, "TORRENT", 28730,
     ArcaneTorrentSpellIds, ArcaneTorrentAuraIds, ArcaneTorrentLearnSpellIds,
     ArcaneTorrentProcAuraIds, ArcaneTorrentPulseSpellIds, AbilityMode::Area, true, false, 0},
    {AbilityFamily::HolyWrath, "HW", 48817,
     HolyWrathSpellIds, HolyWrathAuraIds, HolyWrathLearnSpellIds,
     HolyWrathProcAuraIds, HolyWrathPulseSpellIds, AbilityMode::Area, false, false, 0},
    {AbilityFamily::Rebirth, "REBIRTH", 48477,
     RebirthSpellIds, RebirthAuraIds, RebirthLearnSpellIds,
     RebirthProcAuraIds, RebirthPulseSpellIds, AbilityMode::Resurrection, false, false, 0},
    {AbilityFamily::Soulstone, "SOULSTONE", 47884,
     SoulstoneSpellIds, SoulstoneAuraIds, SoulstoneLearnSpellIds,
     SoulstoneProcAuraIds, SoulstonePulseSpellIds, AbilityMode::Item, false, false, 0},
    {AbilityFamily::Reincarnation, "ANKH", 20608,
     ReincarnationSpellIds, ReincarnationAuraIds, ReincarnationLearnSpellIds,
     ReincarnationProcAuraIds, ReincarnationPulseSpellIds, AbilityMode::SelfResurrection, false, false, 0},
    {AbilityFamily::MarkOfBlood, "MOB", 49005,
     MarkOfBloodSpellIds, MarkOfBloodAuraIds, MarkOfBloodLearnSpellIds,
     MarkOfBloodProcAuraIds, MarkOfBloodPulseSpellIds, AbilityMode::EnemyAura, false, false, 0},
    {AbilityFamily::CommandingShout, "COMMANDSHOUT", 47440,
     CommandingShoutSpellIds, CommandingShoutAuraIds, CommandingShoutLearnSpellIds,
     CommandingShoutProcAuraIds, CommandingShoutPulseSpellIds, AbilityMode::Area, false, false, 0},
    {AbilityFamily::Hysteria, "HYST", 49016,
     HysteriaSpellIds, HysteriaAuraIds, HysteriaLearnSpellIds,
     HysteriaProcAuraIds, HysteriaPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Misdirection, "MD", 34477,
     MisdirectionSpellIds, MisdirectionAuraIds, MisdirectionLearnSpellIds,
     MisdirectionProcAuraIds, MisdirectionPulseSpellIds, AbilityMode::ThreatTransfer, false, false, 0},
    {AbilityFamily::TricksOfTheTrade, "TOT", 57934,
     TricksOfTheTradeSpellIds, TricksOfTheTradeAuraIds, TricksOfTheTradeLearnSpellIds,
     TricksOfTheTradeProcAuraIds, TricksOfTheTradePulseSpellIds, AbilityMode::ThreatTransfer, false, false, 0},
    {AbilityFamily::ManaSpring, "MANASPRING", 58774,
     ManaSpringSpellIds, ManaSpringAuraIds, ManaSpringLearnSpellIds,
     ManaSpringProcAuraIds, ManaSpringPulseSpellIds, AbilityMode::Totem, false, false, 0},
    {AbilityFamily::BattleShout, "BATTLESHOUT", 47436,
     BattleShoutSpellIds, BattleShoutAuraIds, BattleShoutLearnSpellIds,
     BattleShoutProcAuraIds, BattleShoutPulseSpellIds, AbilityMode::Area, false, false, 0},
    {AbilityFamily::FearWard, "FW", 6346,
     FearWardSpellIds, FearWardAuraIds, FearWardLearnSpellIds,
     FearWardProcAuraIds, FearWardPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Tremor, "TREMOR", 8143,
     TremorSpellIds, TremorAuraIds, TremorLearnSpellIds,
     TremorProcAuraIds, TremorPulseSpellIds, AbilityMode::Totem, false, false, 0},
    {AbilityFamily::EarthShield, "ES", 49284,
     EarthShieldSpellIds, EarthShieldAuraIds, EarthShieldLearnSpellIds,
     EarthShieldProcAuraIds, EarthShieldPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Innervate, "INN", 29166,
     InnervateSpellIds, InnervateAuraIds, InnervateLearnSpellIds,
     InnervateProcAuraIds, InnervatePulseSpellIds, AbilityMode::FriendlyAura, true, false, 0},
    {AbilityFamily::ManaTide, "MT", 16190,
     ManaTideSpellIds, ManaTideAuraIds, ManaTideLearnSpellIds,
     ManaTideProcAuraIds, ManaTidePulseSpellIds, AbilityMode::Totem, true, false, 0},
    {AbilityFamily::LayOnHands, "LOH", 48788,
     LayOnHandsSpellIds, LayOnHandsAuraIds, LayOnHandsLearnSpellIds,
     LayOnHandsProcAuraIds, LayOnHandsPulseSpellIds, AbilityMode::InstantHeal, false, false, 0},
    {AbilityFamily::Dispersion, "DISP", 47585,
     DispersionSpellIds, DispersionAuraIds, DispersionLearnSpellIds,
     DispersionProcAuraIds, DispersionPulseSpellIds, AbilityMode::SelfAura, false, false, 0},
    {AbilityFamily::AuraMastery, "AM", 31821,
     AuraMasterySpellIds, AuraMasteryAuraIds, AuraMasteryLearnSpellIds,
     AuraMasteryProcAuraIds, AuraMasteryPulseSpellIds, AbilityMode::SelfAura, false, false, 0},
    {AbilityFamily::DivineGuardian, "DG", 64205,
     DivineGuardianSpellIds, DivineGuardianAuraIds, DivineGuardianLearnSpellIds,
     DivineGuardianProcAuraIds, DivineGuardianPulseSpellIds, AbilityMode::SelfAura, false, false, 53530},
    {AbilityFamily::DivineSacrifice, "DSAC", 64205,
     DivineSacrificeSpellIds, DivineSacrificeAuraIds, DivineSacrificeLearnSpellIds,
     DivineSacrificeProcAuraIds, DivineSacrificePulseSpellIds, AbilityMode::SelfAura, false, false, 0},
    {AbilityFamily::HandOfFreedom, "HOF", 1044,
     HandOfFreedomSpellIds, HandOfFreedomAuraIds, HandOfFreedomLearnSpellIds,
     HandOfFreedomProcAuraIds, HandOfFreedomPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::HandOfProtection, "HOP", 10278,
     HandOfProtectionSpellIds, HandOfProtectionAuraIds, HandOfProtectionLearnSpellIds,
     HandOfProtectionProcAuraIds, HandOfProtectionPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::HandOfSacrifice, "HOSAC", 6940,
     HandOfSacrificeSpellIds, HandOfSacrificeAuraIds, HandOfSacrificeLearnSpellIds,
     HandOfSacrificeProcAuraIds, HandOfSacrificePulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::PainSuppression, "PS", 33206,
     PainSuppressionSpellIds, PainSuppressionAuraIds, PainSuppressionLearnSpellIds,
     PainSuppressionProcAuraIds, PainSuppressionPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::GuardianSpirit, "GS", 47788,
     GuardianSpiritSpellIds, GuardianSpiritAuraIds, GuardianSpiritLearnSpellIds,
     GuardianSpiritProcAuraIds, GuardianSpiritPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Heroism, "HERO", 32182,
     HeroismSpellIds, HeroismAuraIds, HeroismLearnSpellIds,
     HeroismProcAuraIds, HeroismPulseSpellIds, AbilityMode::Area, false, false, 0},
    {AbilityFamily::DivineHymn, "DIVINEHYMN", 64843,
     DivineHymnSpellIds, DivineHymnAuraIds, DivineHymnLearnSpellIds,
     DivineHymnProcAuraIds, DivineHymnPulseSpellIds, AbilityMode::Channel, false, false, 0},
    {AbilityFamily::Tranquility, "TRANQUILITY", 48447,
     TranquilitySpellIds, TranquilityAuraIds, TranquilityLearnSpellIds,
     TranquilityProcAuraIds, TranquilityPulseSpellIds, AbilityMode::Channel, false, false, 0},
    {AbilityFamily::PowerInfusion, "POWERINFUSION", 10060,
     PowerInfusionSpellIds, PowerInfusionAuraIds, PowerInfusionLearnSpellIds,
     PowerInfusionProcAuraIds, PowerInfusionPulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Intervene, "INTERVENE", 3411,
     InterveneSpellIds, InterveneAuraIds, InterveneLearnSpellIds,
     InterveneProcAuraIds, IntervenePulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::Vigilance, "VIGILANCE", 50720,
     VigilanceSpellIds, VigilanceAuraIds, VigilanceLearnSpellIds,
     VigilanceProcAuraIds, VigilancePulseSpellIds, AbilityMode::FriendlyAura, false, false, 0},
    {AbilityFamily::AntiMagicZone, "AMZ", 51052,
     AntiMagicZoneSpellIds, AntiMagicZoneAuraIds, AntiMagicZoneLearnSpellIds,
     AntiMagicZoneProcAuraIds, AntiMagicZonePulseSpellIds, AbilityMode::Area, false, false, 0},
    {AbilityFamily::ShieldWall, "SELF_SW", 871,
     ShieldWallSpellIds, ShieldWallAuraIds, ShieldWallLearnSpellIds,
     ShieldWallProcAuraIds, ShieldWallPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::LastStand, "SELF_LS", 12975,
     LastStandSpellIds, LastStandAuraIds, LastStandLearnSpellIds,
     LastStandProcAuraIds, LastStandPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::ShieldBlock, "SELF_SB", 2565,
     ShieldBlockSpellIds, ShieldBlockAuraIds, ShieldBlockLearnSpellIds,
     ShieldBlockProcAuraIds, ShieldBlockPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::EnragedRegeneration, "SELF_ER", 55694,
     EnragedRegenerationSpellIds, EnragedRegenerationAuraIds, EnragedRegenerationLearnSpellIds,
     EnragedRegenerationProcAuraIds, EnragedRegenerationPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::DivineProtection, "SELF_DP", 498,
     DivineProtectionSpellIds, DivineProtectionAuraIds, DivineProtectionLearnSpellIds,
     DivineProtectionProcAuraIds, DivineProtectionPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::SelfLayOnHands, "SELF_SELFLOH", 48788,
     SelfLayOnHandsSpellIds, SelfLayOnHandsAuraIds, SelfLayOnHandsLearnSpellIds,
     SelfLayOnHandsProcAuraIds, SelfLayOnHandsPulseSpellIds, AbilityMode::InstantHeal, false, true, 0},
    {AbilityFamily::Barkskin, "SELF_BARK", 22812,
     BarkskinSpellIds, BarkskinAuraIds, BarkskinLearnSpellIds,
     BarkskinProcAuraIds, BarkskinPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::SurvivalInstincts, "SELF_SI", 61336,
     SurvivalInstinctsSpellIds, SurvivalInstinctsAuraIds, SurvivalInstinctsLearnSpellIds,
     SurvivalInstinctsProcAuraIds, SurvivalInstinctsPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::FrenziedRegeneration, "SELF_FR", 22842,
     FrenziedRegenerationSpellIds, FrenziedRegenerationAuraIds, FrenziedRegenerationLearnSpellIds,
     FrenziedRegenerationProcAuraIds, FrenziedRegenerationPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::IceboundFortitude, "SELF_IBF", 48792,
     IceboundFortitudeSpellIds, IceboundFortitudeAuraIds, IceboundFortitudeLearnSpellIds,
     IceboundFortitudeProcAuraIds, IceboundFortitudePulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::AntiMagicShell, "SELF_AMS", 48707,
     AntiMagicShellSpellIds, AntiMagicShellAuraIds, AntiMagicShellLearnSpellIds,
     AntiMagicShellProcAuraIds, AntiMagicShellPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::VampiricBlood, "SELF_VB", 55233,
     VampiricBloodSpellIds, VampiricBloodAuraIds, VampiricBloodLearnSpellIds,
     VampiricBloodProcAuraIds, VampiricBloodPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::BoneShield, "SELF_BS", 49222,
     BoneShieldSpellIds, BoneShieldAuraIds, BoneShieldLearnSpellIds,
     BoneShieldProcAuraIds, BoneShieldPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::UnbreakableArmor, "SELF_UA", 51271,
     UnbreakableArmorSpellIds, UnbreakableArmorAuraIds, UnbreakableArmorLearnSpellIds,
     UnbreakableArmorProcAuraIds, UnbreakableArmorPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
    {AbilityFamily::RuneTap, "SELF_RT", 48982,
     RuneTapSpellIds, RuneTapAuraIds, RuneTapLearnSpellIds,
     RuneTapProcAuraIds, RuneTapPulseSpellIds, AbilityMode::InstantHeal, false, true, 0},
    {AbilityFamily::DeathPact, "SELF_PACT", 48743,
     DeathPactSpellIds, DeathPactAuraIds, DeathPactLearnSpellIds,
     DeathPactProcAuraIds, DeathPactPulseSpellIds, AbilityMode::SelfAura, false, true, 0},
}};

inline constexpr SupportAbilityDefinition const* FindSupportAbility(AbilityFamily family)
{
    auto index = static_cast<std::uint16_t>(family);
    return index && index <= SupportAbilityDefinitions.size()
               ? &SupportAbilityDefinitions[index - 1] : nullptr;
}

inline constexpr AbilityFamily FindSupportFamily(std::string_view code)
{
    for (auto const& definition : SupportAbilityDefinitions)
        if (definition.Code == code)
            return definition.Family;
    return AbilityFamily::Unknown;
}

inline constexpr std::uint32_t SupportResourceForSpell(std::uint32_t spell)
{
    switch (spell)
    {
        case 469:
        case 47439:
        case 47440:
            return 47440;
        case 498:
            return 498;
        case 633:
        case 2800:
        case 10310:
        case 27154:
        case 48788:
            return 48788;
        case 740:
        case 8918:
        case 9862:
        case 9863:
        case 26983:
        case 48446:
        case 48447:
            return 48447;
        case 871:
            return 871;
        case 974:
        case 32593:
        case 32594:
        case 49283:
        case 49284:
            return 49284;
        case 1022:
        case 5599:
        case 10278:
            return 10278;
        case 1044:
            return 1044;
        case 2048:
        case 5242:
        case 6192:
        case 6673:
        case 11549:
        case 11550:
        case 11551:
        case 25289:
        case 47436:
            return 47436;
        case 2565:
            return 2565;
        case 2812:
        case 10318:
        case 27139:
        case 48816:
        case 48817:
            return 48817;
        case 2825:
        case 32182:
            return 32182;
        case 3411:
            return 3411;
        case 5675:
        case 10495:
        case 10496:
        case 10497:
        case 25570:
        case 58771:
        case 58773:
        case 58774:
            return 58774;
        case 6346:
            return 6346;
        case 6940:
            return 6940;
        case 8143:
            return 8143;
        case 10060:
            return 10060;
        case 12975:
            return 12975;
        case 16190:
            return 16190;
        case 20484:
        case 20739:
        case 20742:
        case 20747:
        case 20748:
        case 26994:
        case 48477:
            return 48477;
        case 20608:
        case 21169:
            return 20608;
        case 20707:
        case 20762:
        case 20763:
        case 20764:
        case 20765:
        case 27239:
        case 47883:
            return 47884;
        case 22812:
            return 22812;
        case 22842:
            return 22842;
        case 28730:
            return 28730;
        case 29166:
            return 29166;
        case 31821:
            return 31821;
        case 33206:
            return 33206;
        case 34433:
            return 34433;
        case 34477:
            return 34477;
        case 47585:
            return 47585;
        case 47788:
            return 47788;
        case 48707:
            return 48707;
        case 48743:
            return 48743;
        case 48792:
            return 48792;
        case 48982:
            return 48982;
        case 49005:
            return 49005;
        case 49016:
            return 49016;
        case 49222:
            return 49222;
        case 50720:
            return 50720;
        case 51052:
            return 51052;
        case 51271:
            return 51271;
        case 54428:
            return 54428;
        case 55233:
            return 55233;
        case 55694:
            return 55694;
        case 57934:
            return 57934;
        case 61336:
            return 61336;
        case 64205:
            return 64205;
        case 64843:
            return 64843;
        case 64901:
            return 64901;
        default:
            return 0;
    }
}

inline constexpr std::uint32_t SupportResourceForAura(std::uint32_t spell)
{
    switch (spell)
    {
        case 469: return 47440;
        case 498: return 498;
        case 871: return 871;
        case 974: return 49284;
        case 1022: return 10278;
        case 1044: return 1044;
        case 2565: return 2565;
        case 2825: return 32182;
        case 3411: return 3411;
        case 5599: return 10278;
        case 6346: return 6346;
        case 6940: return 6940;
        case 10060: return 10060;
        case 10278: return 10278;
        case 12976: return 12975;
        case 20707: return 47884;
        case 20762: return 47884;
        case 20763: return 47884;
        case 20764: return 47884;
        case 20765: return 47884;
        case 22812: return 22812;
        case 22842: return 22842;
        case 27239: return 47884;
        case 29166: return 29166;
        case 31821: return 31821;
        case 32182: return 32182;
        case 32593: return 49284;
        case 32594: return 49284;
        case 33206: return 33206;
        case 35079: return 34477;
        case 47436: return 47436;
        case 47439: return 47440;
        case 47440: return 47440;
        case 47585: return 47585;
        case 47788: return 47788;
        case 47883: return 47884;
        case 48707: return 48707;
        case 48792: return 48792;
        case 49005: return 49005;
        case 49016: return 49016;
        case 49222: return 49222;
        case 49283: return 49284;
        case 49284: return 49284;
        case 50461: return 51052;
        case 50462: return 51052;
        case 50720: return 50720;
        case 51271: return 51271;
        case 54428: return 54428;
        case 55233: return 55233;
        case 55694: return 55694;
        case 57933: return 57934;
        case 58777: return 58774;
        case 59628: return 57934;
        case 61336: return 61336;
        case 64205: return 64205;
        case 64904: return 64901;
        case 70940: return 64205;
        default: return 0;
    }
}

inline constexpr std::uint32_t SupportResourceForPulse(std::uint32_t spell)
{
    switch (spell)
    {
        case 39609: return 16190;
        case 44203: return 48447;
        case 44205: return 48447;
        case 44206: return 48447;
        case 44207: return 48447;
        case 44208: return 48447;
        case 48444: return 48447;
        case 48445: return 48447;
        case 64844: return 64843;
        case 64904: return 64901;
        default: return 0;
    }
}

}
// clang-format on

#endif

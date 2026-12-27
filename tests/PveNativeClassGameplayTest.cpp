/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

#include "AiFactory.h"
#include "AiObjectContext.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Engine.h"
#include "GameGraveyard.h"
#include "GameTime.h"
#include "Group.h"
#include "Item.h"
#include "MotionMaster.h"
#include "MovementGenerator.h"
#include "MySQLThreading.h"
#include "ObjectMgr.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "PlayerbotMgr.h"
#include "PveReadinessRuntime.h"
#include "RaceMgr.h"
#include "ScriptDefines/DatabaseScript.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "Strategy.h"

// Parse native/module declarations before the core fixture imports testing::Action and testing::Optional.
#include "PlayerbotOwnedFixture.h"

using namespace PlayerbotPve;

void AddSC_priest_spell_scripts();

namespace
{
class NativeClassFixtureGroup : public Group
{
public:
    explicit NativeClassFixtureGroup(std::span<TestPlayer* const> players)
    {
        m_guid = ObjectGuid::Create<HighGuid::Group>(961100);
        m_leaderGuid = players.front()->GetGUID();
        for (auto* player : players)
        {
            MemberSlot member;
            member.guid = player->GetGUID();
            member.group = member.flags = 0;
            member.roles = player->getClass() == CLASS_WARRIOR ? 2 : player->getClass() == CLASS_PRIEST ? 4 : 8;
            m_memberSlots.push_back(member);
        }
    }
};

class PveNativeClassGameplayTest : public PlayerbotOwnedFixture
{
public:
    static void SetUpTestSuite()
    {
        auto* builds = std::getenv("PLAYERBOTS_NATIVE_CLASS_BUILDS");
        if (!builds)
            return;
        ASSERT_EQ(std::string_view(builds), "/pve-class-builds.tsv");
        auto* characters = std::getenv("PLAYERBOTS_NATIVE_GROUP_TEST_DB");
        auto* world = std::getenv("PLAYERBOTS_NATIVE_ENCOUNTER_TEST_WORLD_DB");
        ASSERT_TRUE(characters);
        ASSERT_TRUE(world);
        ASSERT_EQ(std::string_view(characters), ".;/pve-db/mysql.sock;root;;playerbots_native_characters_test");
        ASSERT_EQ(std::string_view(world), ".;/pve-db/mysql.sock;root;;playerbots_native_world_test");
        ASSERT_FALSE(CharacterDatabase.GetConnectionInfo());
        ASSERT_FALSE(WorldDatabase.GetConnectionInfo());
        MySQL::Library_Init();
        CharacterDatabase.SetConnectionInfo(characters, 1, 1);
        ASSERT_EQ(CharacterDatabase.Open(), 0u);
        _charactersOpen = true;
        ASSERT_TRUE(CharacterDatabase.PrepareStatements());
        WorldDatabase.SetConnectionInfo(world, 1, 1);
        ASSERT_EQ(WorldDatabase.Open(), 0u);
        _worldOpen = true;
        // Unlike a subset DBC.Load, the native loader also builds the talent/spell/skill caches.
        // This suite runs in its own process before the core fixture creates its first map.
        ASSERT_EQ(sMapStore.GetNumRows(), 0u);
        LoadDBCStores("/pve-client-data/");
        TestMap::EnsureDBC();
        // The core map fixture initializes map/unit/player registries, but not database hooks.
        ScriptRegistry<DatabaseScript>::InitEnabledHooksIfNeeded(DATABASEHOOK_END);
        sSpellMgr->LoadSpellInfoStore();
        // Native corrections adjust these two original graveyards; follow the production load order.
        sGraveyard->LoadGraveyardFromDB();
        ASSERT_TRUE(sGraveyard->GetGraveyard(1364));
        ASSERT_TRUE(sGraveyard->GetGraveyard(1365));
        sSpellMgr->LoadSpellInfoCorrections();
        sSpellMgr->LoadSpellRanks();
        sSpellMgr->LoadSpellSpecificAndAuraState();
        sSpellMgr->LoadSpellInfoCustomAttributes();
        sSpellMgr->LoadSpellLearnSkills();
        if (std::getenv("PLAYERBOTS_NATIVE_CLASS_HEALING"))
        {
            auto& names = sObjectMgr->GetScriptNames();
            ASSERT_TRUE(names.empty());
            names.emplace_back("");
            std::ifstream scripts("/pve-class-script-names.txt");
            ASSERT_TRUE(scripts);
            for (std::string name; scripts >> name;)
                names.push_back(name);
            std::sort(names.begin(), names.end());
            ASSERT_EQ(std::unique(names.begin(), names.end()), names.end());
            sSpellMgr->LoadSpellGroups();
            sSpellMgr->LoadSpellGroupStackRules();
            sSpellMgr->LoadSpellBonuses();
            sSpellMgr->LoadSpellThreats();
            sSpellMgr->LoadSpellProcs();
            sObjectMgr->LoadSpellScriptNames();
            AddSC_priest_spell_scripts();
            ScriptRegistry<SpellScriptLoader>::AddALScripts();
            sObjectMgr->ValidateSpellScripts();
            GameTime::UpdateGameTimers();
        }
        _ready = true;
    }

    static void TearDownTestSuite()
    {
        if (_ready)
            sSpellMgr->UnloadSpellInfoStore();
        if (_worldOpen)
            WorldDatabase.Close();
        if (_charactersOpen)
            CharacterDatabase.Close();
        _ready = _worldOpen = _charactersOpen = false;
    }

protected:
    void SetUp() override
    {
        PlayerbotOwnedFixture::SetUp();
        if (!_ready)
            GTEST_SKIP() << "Requires the isolated original class-build database/DBC process";
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_EXPANSION)).WillByDefault(::testing::Return(2));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_MAX_PLAYER_LEVEL)).WillByDefault(::testing::Return(80));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_PLAYER_LEVEL)).WillByDefault(::testing::Return(1));
        ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_START_HEROIC_PLAYER_LEVEL)).WillByDefault(::testing::Return(55));
        sRaceMgr->LoadRaces();
        sObjectMgr->LoadPlayerInfo();
    }

    void TearDown() override
    {
        for (auto* player : _equippedPlayers)
        {
            player->InterruptNonMeleeSpells(true);
            player->m_Events.KillAllEvents(true);
            player->RemoveAllAuras();
            player->GetCombatManager().EndAllCombat();
            player->SetGroup(nullptr);
        }
        _partyAis.clear();
        _partyGroup.reset();
        // Core TestPlayer::RemoveFromWorld deliberately calls only Object::RemoveFromWorld,
        // skipping Player's inventory removal. Retire our actual fixture items via their native
        // destruction path while their player/map/spell data still exist.
        for (auto* player : _equippedPlayers)
            for (std::uint8_t slot = 0; slot < EQUIPMENT_SLOT_END; ++slot)
                if (player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                    player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
        _equippedPlayers.clear();
        PlayerbotOwnedFixture::TearDown();
    }

    void CheckTrainedClassAi(TestPlayer* player, unsigned cls, unsigned spec, std::string const& name)
    {
        auto const* nativeClass = sChrClassesStore.LookupEntry(cls);
        ASSERT_TRUE(nativeClass);
        ASSERT_LT(nativeClass->powerType, MAX_POWERS);
        // ForceInitValues bypasses these normal Player::Create steps. Apply only native
        // default skills/spells and the existing module's trainer learning in this private fixture.
        player->setPowerType(static_cast<Powers>(nativeClass->powerType));
        player->LearnDefaultSkills();
        player->LearnCustomSpells();
        PlayerbotFactory factory(player, 80, ITEM_QUALITY_RARE, 200);
        factory.InitClassSpells();
        bool stable = false;
        for (std::size_t attempt = 0; attempt < 16; ++attempt)
        {
            auto previous = player->GetSpellMap().size();
            factory.InitAvailableSpells();
            if (player->GetSpellMap().size() == previous)
            {
                stable = true;
                break;
            }
        }
        ASSERT_TRUE(stable);
        if (std::getenv("PLAYERBOTS_NATIVE_CLASS_GEAR"))
            ASSERT_NO_FATAL_FAILURE(CheckOriginalEquipment(player, cls, spec));
        std::map<unsigned, std::vector<std::uint32_t>> const kits{
            {CLASS_WARRIOR, {78, 100, 355, 871, 1680}},     {CLASS_PALADIN, {498, 635, 1022, 19750, 62124}},
            {CLASS_HUNTER, {75, 883, 982, 3044, 34477}},    {CLASS_ROGUE, {1752, 1766, 5277, 31224, 57934}},
            {CLASS_PRIEST, {17, 527, 2060, 2061, 6346}},    {CLASS_DEATH_KNIGHT, {45477, 47528, 49576, 49998, 56222}},
            {CLASS_SHAMAN, {331, 1064, 8004, 8012, 57994}}, {CLASS_MAGE, {116, 133, 475, 2139, 45438}},
            {CLASS_WARLOCK, {686, 688, 5697, 6201, 29858}}, {CLASS_DRUID, {768, 5185, 9634, 20484, 29166}}};
        auto roots = kits.at(cls);
        std::sort(roots.begin(), roots.end());
        player->GetSession()->SetSessionOrigin(SessionOrigin::Headless);
        AiObjectContext::BuildAllSharedContexts();
        auto ai = std::make_unique<PlayerbotAI>(player);
        PveReadinessTicket ticket{CapturePveActor(player, ai.get()), {574, 1, roots, {}}, 1, 1, MonotonicNow()};
        auto facts = CapturePveReadiness(*player, ai.get(), ticket);
        for (auto root : roots)
        {
            auto found =
                std::find_if(facts.Spells.begin(), facts.Spells.end(), [root](auto const& spell)
                             { return spell.Family == AbilityFamily::Unknown && spell.RequestedSpell == root; });
            ASSERT_NE(found, facts.Spells.end());
            EXPECT_EQ(found->Knowledge, Readiness::Ready) << "root=" << root;
            EXPECT_NE(found->LearnedSpell, 0u) << "root=" << root;
        }
        bool tank = (cls == CLASS_WARRIOR || cls == CLASS_PALADIN) && name.starts_with("prot");
        tank = tank || (cls == CLASS_DRUID && name.starts_with("bear")) ||
               (cls == CLASS_DEATH_KNIGHT && name.find("blood") != std::string::npos);
        bool healer = (cls == CLASS_PALADIN && name.starts_with("holy")) ||
                      (cls == CLASS_PRIEST && !name.starts_with("shadow")) ||
                      ((cls == CLASS_SHAMAN || cls == CLASS_DRUID) && name.starts_with("resto"));
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_TANK, BOT_STATE_COMBAT), tank);
        EXPECT_EQ(ai->ContainsStrategy(STRATEGY_TYPE_HEAL, BOT_STATE_COMBAT), healer);
        EXPECT_EQ(facts.CandidateRole, tank ? Role::Tank : healer ? Role::Healer : Role::Damage);
        EXPECT_EQ(CapturePveCandidateRole(*player), facts.CandidateRole);
        if (!tank && !healer)
            EXPECT_TRUE(ai->ContainsStrategy(STRATEGY_TYPE_DPS, BOT_STATE_COMBAT));
    }

    void CheckOriginalEquipment(TestPlayer* player, unsigned cls, unsigned spec)
    {
        auto* file = std::getenv("PLAYERBOTS_NATIVE_CLASS_GEAR");
        ASSERT_TRUE(file);
        ASSERT_EQ(std::string_view(file), "/pve-class-gear.tsv");
        std::ifstream input(file);
        ASSERT_TRUE(input);
        std::map<std::uint8_t, std::uint32_t> slots;
        for (unsigned gearClass = 0, gearSpec = 0, slot = 0, item = 0; input >> gearClass >> gearSpec >> slot >> item;)
            if (gearClass == cls && gearSpec == spec)
            {
                ASSERT_LT(slot, EQUIPMENT_SLOT_END);
                ASSERT_TRUE(slots.emplace(slot, item).second);
            }
        if (slots.empty())
            return;  // This controlled gear cohort contains only the first1/1/3 builds.
        ++_equippedBuilds;
        _equippedPlayers.push_back(player);
        // Explicit fully trained class-skill fixture inputs at the native level cap. A level1
        // ForceInitValues player raised directly to80 has not had normal bot-factory InitSkills.
        // Keep this to the same allowed class combat skills; do not invoke its trade/inventory setup.
        auto maximumSkill = player->GetMaxSkillValueForLevel();
        std::vector<std::uint16_t> combatSkills{SKILL_DEFENSE};
        if (cls == CLASS_WARRIOR)
        {
            combatSkills.push_back(SKILL_SWORDS);
            player->SetSkill(SKILL_PLATE_MAIL, 0, 1, 1);
            player->SetSkill(SKILL_SHIELD, 0, 1, 1);
        }
        else
        {
            combatSkills.insert(combatSkills.end(), {SKILL_STAVES, SKILL_DAGGERS, SKILL_WANDS});
            combatSkills.push_back(cls == CLASS_PRIEST ? SKILL_MACES : SKILL_SWORDS);
        }
        for (auto skill : combatSkills)
            player->SetSkill(skill, player->HasSkill(skill) ? player->GetSkillStep(skill) : 1, maximumSkill,
                             maximumSkill);
        player->UpdateDefenseBonusesMod();
        PveReadinessTicket ticket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto before = CapturePveReadiness(*player, nullptr, ticket);
        for (auto const& [slot, entry] : slots)
        {
            SCOPED_TRACE("gear slot=" + std::to_string(slot) + " entry=" + std::to_string(entry));
            ASSERT_TRUE(sObjectMgr->GetItemTemplate(entry));
            ASSERT_FALSE(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
            std::uint16_t destination = 0;
            ASSERT_EQ(player->CanEquipNewItem(slot, destination, entry, false), EQUIP_ERR_OK);
            auto* item = player->EquipNewItem(destination, entry, true);
            ASSERT_TRUE(item);
            EXPECT_EQ(player->CanUseItem(item), EQUIP_ERR_OK);
        }
        ASSERT_TRUE(player->UpdateAllStats());
        auto equipped = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(equipped.Combat.Data, Readiness::Ready);
        auto prefix = "gear_" + std::to_string(cls) + "_" + std::to_string(spec) + "_";
        RecordProperty(prefix + "maximum_health", std::to_string(equipped.MaximumHealth));
        RecordProperty(prefix + "maximum_mana", std::to_string(equipped.MaximumMana));
        RecordProperty(prefix + "armor", std::to_string(equipped.Armor));
        RecordProperty(prefix + "defense_skill", std::to_string(equipped.DefenseSkill));
        RecordProperty(prefix + "shield_block", std::to_string(equipped.Combat.ShieldBlockValue));
        RecordProperty(prefix + "fire_damage_bonus",
                       std::to_string(equipped.Combat.SpellDamageBonus[SPELL_SCHOOL_FIRE]));
        RecordProperty(prefix + "holy_healing_bonus",
                       std::to_string(equipped.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY]));
        EXPECT_GT(equipped.MaximumHealth, before.MaximumHealth);
        EXPECT_GT(equipped.Armor, before.Armor);
        for (auto const& [slot, entry] : slots)
        {
            auto const& fact = equipped.Equipment[slot];
            EXPECT_EQ(fact.Entry, entry);
            EXPECT_NE(fact.Guid, 0u);
            ASSERT_TRUE(fact.NativeUseError);
            EXPECT_EQ(*fact.NativeUseError, static_cast<std::uint32_t>(EQUIP_ERR_OK));
            EXPECT_EQ(fact.Durability, fact.MaximumDurability);
            EXPECT_EQ(before.Equipment[slot].Guid, 0u);
        }
        if (cls == CLASS_WARRIOR)
        {
            EXPECT_GT(equipped.DefenseSkill, before.DefenseSkill);
            EXPECT_GT(equipped.Combat.ShieldBlockValue, before.Combat.ShieldBlockValue);
        }
        else if (cls == CLASS_PRIEST)
            EXPECT_GT(equipped.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY],
                      before.Combat.SpellHealingBonus[SPELL_SCHOOL_HOLY]);
        else
            EXPECT_GT(equipped.Combat.SpellDamageBonus[SPELL_SCHOOL_FIRE],
                      before.Combat.SpellDamageBonus[SPELL_SCHOOL_FIRE]);
    }

    void CheckActualPartyHealing()
    {
        ASSERT_EQ(_equippedPlayers.size(), 5u);
        struct ConfigRestore
        {
            bool Enabled = sPlayerbotAIConfig.Enabled;
            bool LogGroup = sPlayerbotAIConfig.LogInGroupOnly;
            float RandomMultiplier = sPlayerbotAIConfig.RandomChangeMultiplier;
            std::uint32_t Repeat = sPlayerbotAIConfig.RepeatDelay;
            std::uint32_t Iterations = sPlayerbotAIConfig.IterationsPerTick;
            float Heal = sPlayerbotAIConfig.HealDistance, Sight = sPlayerbotAIConfig.SightDistance;
            float Spell = sPlayerbotAIConfig.SpellDistance;
            std::uint32_t Critical = sPlayerbotAIConfig.CriticalHealth, Low = sPlayerbotAIConfig.LowHealth;
            std::uint32_t Medium = sPlayerbotAIConfig.MediumHealth, Almost = sPlayerbotAIConfig.AlmostFullHealth;
            ~ConfigRestore()
            {
                sPlayerbotAIConfig.Enabled = Enabled;
                sPlayerbotAIConfig.LogInGroupOnly = LogGroup;
                sPlayerbotAIConfig.RandomChangeMultiplier = RandomMultiplier;
                sPlayerbotAIConfig.RepeatDelay = Repeat;
                sPlayerbotAIConfig.IterationsPerTick = Iterations;
                sPlayerbotAIConfig.HealDistance = Heal;
                sPlayerbotAIConfig.SightDistance = Sight;
                sPlayerbotAIConfig.SpellDistance = Spell;
                sPlayerbotAIConfig.CriticalHealth = Critical;
                sPlayerbotAIConfig.LowHealth = Low;
                sPlayerbotAIConfig.MediumHealth = Medium;
                sPlayerbotAIConfig.AlmostFullHealth = Almost;
            }
        } restore;
        // The isolated fixture does not load module config. These are its original production defaults.
        sPlayerbotAIConfig.Enabled = true;
        sPlayerbotAIConfig.LogInGroupOnly = false;
        sPlayerbotAIConfig.RandomChangeMultiplier = 1.0f;
        sPlayerbotAIConfig.RepeatDelay = 2000;
        sPlayerbotAIConfig.IterationsPerTick = 10;
        sPlayerbotAIConfig.HealDistance = 38.5f;
        sPlayerbotAIConfig.SightDistance = 100.0f;
        sPlayerbotAIConfig.SpellDistance = 28.5f;
        sPlayerbotAIConfig.CriticalHealth = 25;
        sPlayerbotAIConfig.LowHealth = 45;
        sPlayerbotAIConfig.MediumHealth = 65;
        sPlayerbotAIConfig.AlmostFullHealth = 85;
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            std::make_unique<IdleMovementFactory>().release()->RegisterSelf();
        _partyGroup = std::make_unique<NativeClassFixtureGroup>(_equippedPlayers);
        for (std::size_t index = 0; index < _equippedPlayers.size(); ++index)
        {
            auto* player = _equippedPlayers[index];
            player->SetUInt32Value(UNIT_FIELD_DISPLAYID, 49);
            player->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, 49);
            player->SetObjectScale(1.0f);
            // InitStatsForLevel and actual gear/talents established the native casting factor.
            // Preserve haste instead of replacing that derived value in the gameplay scene.
            ASSERT_TRUE(std::isfinite(player->GetFloatValue(UNIT_MOD_CAST_SPEED)));
            ASSERT_GT(player->GetFloatValue(UNIT_MOD_CAST_SPEED), 0.0f);
            player->SetHealth(player->GetMaxHealth());
            player->SetPower(POWER_MANA, player->GetMaxPower(POWER_MANA));
            player->Relocate(static_cast<float>(index), 0.0f, 0.0f, 0.0f);
            player->GetMapRef().link(GetTestMap(), player);
            ObjectAccessor::AddObject<Player>(player);
            player->SetGroup(_partyGroup.get(), 0);
            // Normal native login initializes motion before Unit updates; ForceInitValues does not.
            player->GetMotionMaster()->Initialize();
            sPlayerbotsMgr.AddPlayerbotData(player, true);
            _partyAis.emplace_back(sPlayerbotsMgr.GetLifecycleAI(player));
            ASSERT_TRUE(_partyAis.back());
        }
        auto* tank = _equippedPlayers[0];
        auto* healer = _equippedPlayers[1];
        auto* ai = _partyAis[1].get();
        ASSERT_EQ(tank->getClass(), CLASS_WARRIOR);
        ASSERT_EQ(healer->getClass(), CLASS_PRIEST);
        bool const human = std::string_view(std::getenv("PLAYERBOTS_NATIVE_CLASS_HEALING")) == "human";
        if (human)
        {
            // A real client participant has no bot AI or automatic input owner.
            _partyAis[0].reset();
            tank->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
            ASSERT_FALSE(sPlayerbotsMgr.GetLifecycleAI(tank));
        }
        // A supplied initial injury, not artificial maximum health or simulated boss damage.
        tank->SetHealth(tank->GetMaxHealth() / 5);
        auto health = tank->GetHealth();
        auto mana = healer->GetPower(POWER_MANA);
        EXPECT_EQ(ai->GetAiObjectContext()->GetValue<Unit*>("party member to heal")->Get(), tank);
        ai->ChangeEngine(BOT_STATE_COMBAT);
        auto* action = ai->GetAiObjectContext()->GetAction("flash heal on party");
        ASSERT_TRUE(action);
        ASSERT_EQ(action->GetTarget(), tank);
        ASSERT_TRUE(action->isUseful());
        ASSERT_TRUE(action->isPossible());
        ASSERT_EQ(ai->GetCurrentEngine()->ExecuteAction("flash heal on party"), ACTION_RESULT_OK);
        auto* cast = healer->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        ASSERT_TRUE(cast);
        EXPECT_EQ(sSpellMgr->GetFirstSpellInChain(cast->GetSpellInfo()->Id), 2061u);
        for (std::size_t tick = 0; tick < 160; ++tick)
            for (auto* player : _equippedPlayers)
                player->Unit::Update(25);
        EXPECT_GT(tank->GetHealth(), health);
        EXPECT_LT(healer->GetPower(POWER_MANA), mana);
        RecordProperty("healing_target_human", human ? "true" : "false");
        RecordProperty("flash_heal_effective", std::to_string(tank->GetHealth() - health));
        RecordProperty("flash_heal_mana", std::to_string(mana - healer->GetPower(POWER_MANA)));
        // Supply a native hostile combat reference, so the default combat engine does not
        // correctly return to its non-combat engine. This opponent supplies no damage/AI fight.
        auto* enemy = CreateTestCreature(961101, 1, TEST_FACTION_HOSTILE_TO_ALL);
        enemy->SetEntry(1);
        enemy->Relocate(50.0f, 0.0f, 0.0f, 0.0f);
        ASSERT_TRUE(healer->GetCombatManager().SetInCombatWith(enemy));
        ASSERT_TRUE(tank->GetCombatManager().SetInCombatWith(enemy));
        ASSERT_TRUE(healer->IsInCombat());
        // Advance the actual native cooldown clock; do not erase or spoof the cast's GCD.
        std::this_thread::sleep_for(std::chrono::milliseconds(1600));
        GameTime::UpdateGameTimers();
        ai->ChangeEngine(BOT_STATE_NON_COMBAT);
        // The actual AI dispatcher must select healing combat without an enemy target.
        // The minimal pass isolates that transition; the next normal Engine pass selects the heal.
        ai->DoNextAction(true);
        ASSERT_EQ(ai->GetState(), BOT_STATE_COMBAT);
        ASSERT_FALSE(ai->GetAiObjectContext()->GetValue<Unit*>("current target")->Get());
        ASSERT_TRUE(ai->GetCurrentEngine()->DoNextAction(nullptr)) << ai->GetCurrentEngine()->GetLastAction();
        RecordProperty("autonomous_healer_action", ai->GetCurrentEngine()->GetLastAction());
        // Let the selected native spell's queued event execute before inspecting its aura.
        for (auto* player : _equippedPlayers)
            player->Unit::Update(25);
        auto shield = ai->GetAiObjectContext()->GetValue<std::uint32_t>("spell id", "power word: shield")->Get();
        ASSERT_NE(shield, 0u);
        EXPECT_TRUE(tank->HasAura(shield, healer->GetGUID()));
        EXPECT_EQ(tank->GetMaxHealth(), 23751u);
        EXPECT_EQ(healer->GetMaxPower(POWER_MANA), 17353u);
    }

    std::unique_ptr<NativeClassFixtureGroup> _partyGroup;
    std::vector<std::unique_ptr<PlayerbotAI>> _partyAis;
    std::vector<TestPlayer*> _equippedPlayers;
    std::uint32_t _equippedBuilds = 0;
    static inline bool _ready = false;
    static inline bool _worldOpen = false;
    static inline bool _charactersOpen = false;
};
}  // namespace

TEST_F(PveNativeClassGameplayTest, NativeConfiguredPveTalentsUseActualLevel80PointsAndPrerequisites)
{
    std::ifstream input("/pve-class-builds.tsv");
    ASSERT_TRUE(input);
    bool const training = std::getenv("PLAYERBOTS_NATIVE_CLASS_TRAINING") != nullptr;
    if (training)
    {
        sObjectMgr->LoadCreatureModelInfo();
        sObjectMgr->LoadCreatureClassLevelStats();
        sObjectMgr->LoadCreatureTemplates();
        sObjectMgr->LoadTrainers();
        sObjectMgr->LoadCreatureDefaultTrainers();
        if (std::getenv("PLAYERBOTS_NATIVE_CLASS_GEAR"))
            sObjectMgr->LoadItemTemplates();
    }
    std::array<std::uint8_t, MAX_CLASSES> races{};
    for (auto cls :
         {CLASS_WARRIOR, CLASS_PALADIN, CLASS_ROGUE, CLASS_PRIEST, CLASS_DEATH_KNIGHT, CLASS_MAGE, CLASS_WARLOCK})
        races[cls] = RACE_HUMAN;
    races[CLASS_HUNTER] = RACE_DWARF;
    races[CLASS_SHAMAN] = RACE_ORC;
    races[CLASS_DRUID] = RACE_NIGHTELF;
    std::size_t builds = 0;
    for (std::string line; std::getline(input, line);)
    {
        std::istringstream row(line);
        unsigned cls = 0;
        unsigned spec = 0;
        std::string name;
        std::string link;
        ASSERT_TRUE(row >> cls >> spec);
        ASSERT_TRUE(std::getline(row, name, '\t'));
        ASSERT_TRUE(std::getline(row, name, '\t'));
        ASSERT_TRUE(std::getline(row, link));
        ASSERT_LT(cls, races.size());
        ASSERT_NE(races[cls], 0u);
        SCOPED_TRACE("class=" + std::to_string(cls) + " spec=" + std::to_string(spec) + " " + name);
        auto* player = CreateTestPlayer(961000 + ++builds);
        player->GetSession()->SetSessionOrigin(SessionOrigin::HumanClient);
        player->SetRaceForTest(races[cls]);
        player->SetFactionForRace(races[cls]);
        player->SetByteValue(UNIT_FIELD_BYTES_0, 1, cls);
        player->InitRunes();
        player->SetLevel(80);
        player->SetSpecsCount(1);
        player->SetActiveSpec(0);
        if (std::getenv("PLAYERBOTS_NATIVE_CLASS_HEALING"))
        {
            auto const* nativeClass = sChrClassesStore.LookupEntry(cls);
            ASSERT_TRUE(nativeClass);
            player->setPowerType(static_cast<Powers>(nativeClass->powerType));
        }
        player->InitStatsForLevel();
        player->SetCanModifyStats(true);
        ASSERT_TRUE(player->UpdateAllStats());
        player->InitTalentForLevel();
        ASSERT_EQ(player->CalculateTalentsPoints(), 71u);
        ASSERT_EQ(player->GetFreeTalentPoints(), 71u);
        PveReadinessTicket unspentTicket{CapturePveActor(player, nullptr), {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto unspent = CapturePveReadiness(*player, nullptr, unspentTicket);
        EXPECT_EQ(unspent.ActiveTalentPoints, 0u);
        EXPECT_EQ(unspent.CandidateRole, Role::Unknown);
        EXPECT_EQ(CapturePveCandidateRole(*player), Role::Unknown);
        auto order = PlayerbotAIConfig::ParseTempTalentsOrder(cls, link);
        ASSERT_FALSE(order.empty());
        // Exercise the product allocator as well as native LearnTalent. It prepares declared
        // dependencies; unlike InitTalentsBySpecNo, this entry point has no module DB SetValue.
        PlayerbotFactory::InitTalentsByParsedSpecLink(player, order, false);
        std::uint32_t expected = 0;
        std::map<std::uint8_t, std::uint32_t> expectedTrees{{0, 0}, {1, 0}, {2, 0}};
        for (auto const& selection : order)
        {
            ASSERT_EQ(selection.size(), 4u);
            TalentEntry const* wanted = nullptr;
            for (auto const* talent : sTalentStore)
                if (auto const* tab = sTalentTabStore.LookupEntry(talent->TalentTab))
                    if ((tab->ClassMask & player->getClassMask()) && tab->tabpage == selection[0] &&
                        talent->Row == selection[1] && talent->Col == selection[2])
                    {
                        ASSERT_FALSE(wanted);
                        wanted = talent;
                    }
            ASSERT_TRUE(wanted);
            ASSERT_GE(selection[3], 1u);
            ASSERT_LE(selection[3], static_cast<std::uint32_t>(MAX_TALENT_RANK));
            auto spell = wanted->RankID[selection[3] - 1];
            ASSERT_NE(spell, 0u);
            ASSERT_TRUE(GetTalentSpellPos(spell));  // Built by the actual native full DBC loader.
            ASSERT_EQ(GetTalentSpellCost(spell), selection[3]);
            EXPECT_TRUE(player->HasTalent(spell, player->GetActiveSpec()))
                << "talent=" << wanted->TalentID << " spell=" << spell << " parent=" << wanted->DependsOn
                << " parentRankIndex=" << wanted->DependsOnRank;
            expected += selection[3];
            expectedTrees[selection[0]] += selection[3];
        }
        EXPECT_EQ(expected, 71u);
        // The existing AI map omits some empty trees. Compare the three point values,
        // not storage shape; an absent tree carries zero points for native spec selection.
        auto aiTrees = AiFactory::GetPlayerSpecTabs(player);
        for (auto const& [tree, points] : expectedTrees)
            EXPECT_EQ(aiTrees[tree], points);
        auto dominant =
            std::max_element(expectedTrees.begin(), expectedTrees.end(),
                             [](auto const& left, auto const& right) { return left.second < right.second; });
        EXPECT_EQ(AiFactory::GetPlayerSpecTab(player), dominant->first);
        EXPECT_EQ(player->GetFreeTalentPoints(), 0u);
        auto actor = CapturePveActor(player, nullptr);
        PveReadinessTicket ticket{actor, {574, 1, {}, {}}, 1, 1, MonotonicNow()};
        auto observed = CapturePveReadiness(*player, nullptr, ticket);
        EXPECT_EQ(observed.ActiveTalentPoints, 71u);
        EXPECT_EQ(observed.TalentData, Readiness::Ready);
        EXPECT_EQ(observed.Combat.Data, Readiness::Ready);
        if (training)
            ASSERT_NO_FATAL_FAILURE(CheckTrainedClassAi(player, cls, spec, name));
    }
    EXPECT_GE(builds, 30u);
    if (std::getenv("PLAYERBOTS_NATIVE_CLASS_GEAR"))
        EXPECT_EQ(_equippedBuilds, 5u);
    if (std::getenv("PLAYERBOTS_NATIVE_CLASS_HEALING"))
        ASSERT_NO_FATAL_FAILURE(CheckActualPartyHealing());
}

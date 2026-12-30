# Included by the core's modules/CMakeLists.txt after the `modules` target exists.
#
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/scripts/generate_pve_profiles.py" --check
  RESULT_VARIABLE playerbots_profile_check
  OUTPUT_VARIABLE playerbots_profile_output
  ERROR_VARIABLE playerbots_profile_error)
if(NOT playerbots_profile_check EQUAL 0)
  message(FATAL_ERROR "Playerbots profile check failed: ${playerbots_profile_output}${playerbots_profile_error}")
endif()

# The core links the MySQL client library privately into its `database` target,
# so its include directories do not reach module code. PlayerbotsDatabase.cpp
# needs the complete MySQLPreparedStatement type (which pulls in mysql.h) and
# Playerbots.cpp uses ER_BAD_DB_ERROR from mysqld_error.h. Linking the imported
# `mysql` target here propagates those include directories to the module build.
target_link_libraries(modules
  PRIVATE
    mysql)

set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveGroundTaskWindowTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveActionDelayTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccBpcPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrJaraxxusTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrAnubTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrChampionsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrTwinsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrWormsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrBeastsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/HoRWavePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TocrSnoboldTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOnyxiaWarderThreatTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TideCoveragePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOnyxiaWarderDecisionTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOnyxiaWarderPlanTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/GuardianCoveragePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOnyxiaWarderTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/ThreatRedirectWitnessTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/TankExternalEpisodeTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/UldMimironPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/RsNativePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/UldYoggPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/VoAPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/UldVaporPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccDeathwhisperPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccRotfacePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccPutricideNativePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccLichKingNativePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccSindragosaPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccTankAndSporePolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccValithriaPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccLichKingPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotAdminModelTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotFollowCommandTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSupportEngineTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/AutomaticThreatSupportTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/AutomaticDefensiveSupportTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/AutomaticManaSupportTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/AutomaticInnervateSupportTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/EncounterCastSignalsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotEmergencyCastTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotCastPreviewTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSupportQueueTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSupportCapabilityTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSupportHealEffectTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotControlledCastTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotEncounterTargetTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveRunModelTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveRunControllerTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeRunBridgeTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveLfgRewardTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeGroupDatabaseTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeLfgDatabaseTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeEncounterDatabaseTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeClassGameplayTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveNativeWorldGameplayTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveTransactionAttemptTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveRunRepositoryTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveReadinessStoreTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveReadinessRuntimeTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PvePullReadinessTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveDungeonGoalsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotGuildTurnInAccessTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSaveQueueTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSpawnCatalogTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotServiceCatalogTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/BotActivityStatsTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/GroupSupportReservationsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/GroupSupportManaEvidenceTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/SupportExecutionScopeTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveRosterCapacityTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveFormationPlannerTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOrderedPackGoalsTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PveOpeningPackGoalsTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_INCLUDES
  "${CMAKE_CURRENT_LIST_DIR}/src/Ai/Raid/ICC"
  "${CMAKE_CURRENT_LIST_DIR}/src/Admin"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr"
  "${CMAKE_CURRENT_LIST_DIR}/src/Db"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Spawn"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/GatherNode"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Travel"
  "${CMAKE_CURRENT_LIST_DIR}/src/Ai/World/Rpg")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_INCLUDES
  "${CMAKE_CURRENT_LIST_DIR}/src/Bot/Debug")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_INCLUDES
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Support")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_INCLUDES
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Pve")

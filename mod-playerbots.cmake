# Included by the core's modules/CMakeLists.txt after the `modules` target exists.
#
# The core links the MySQL client library privately into its `database` target,
# so its include directories do not reach module code. PlayerbotsDatabase.cpp
# needs the complete MySQLPreparedStatement type (which pulls in mysql.h) and
# Playerbots.cpp uses ER_BAD_DB_ERROR from mysqld_error.h. Linking the imported
# `mysql` target here propagates those include directories to the module build.
target_link_libraries(modules
  PRIVATE
    mysql)

set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_SOURCES
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccBpcPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccValithriaPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/IccLichKingPolicyTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotAdminModelTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotFollowCommandTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotGuildTurnInAccessTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSaveQueueTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotSpawnCatalogTest.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/tests/PlayerbotServiceCatalogTest.cpp")
set_property(GLOBAL APPEND PROPERTY ACORE_MODULE_TEST_INCLUDES
  "${CMAKE_CURRENT_LIST_DIR}/src/Ai/Raid/ICC"
  "${CMAKE_CURRENT_LIST_DIR}/src/Admin"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr"
  "${CMAKE_CURRENT_LIST_DIR}/src/Db"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Spawn"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/GatherNode"
  "${CMAKE_CURRENT_LIST_DIR}/src/Mgr/Travel"
  "${CMAKE_CURRENT_LIST_DIR}/src/Ai/World/Rpg")

# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit SACRED_TEST (check.h).
file(GLOB SACRED_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(sacred_test ${SACRED_TEST_SOURCES})
target_link_libraries(sacred_test PRIVATE sacred_engine sacred_setup_check sacred_launcher_logic)
# main() und Testrahmen: gemeinsamer Code (common/src/test_main.cpp), Pflichtdatei der Spieldaten PAK/texture.pak.
re_test_main(sacred_test SACRED PAK/texture.pak)
if(RE_CHECK)
  # test_launcher und test_mods suchen das Repo zwei Ordner über der Exe, wie bei .local/bin (tools/build.ps1).
  set_target_properties(sacred_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/.local/bin-${RE_CHECK})
endif()
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(sacred_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01 /LARGEADDRESSAWARE")

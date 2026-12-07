# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit SACRED_TEST (check.h).
file(GLOB SACRED_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(sacred_test ${SACRED_TEST_SOURCES})
target_link_libraries(sacred_test PRIVATE sacred_engine sacred_setup_check sacred_launcher_logic)
# main() und Testrahmen: gemeinsamer Code (common/src/test_main.cpp), Pflichtdatei der Spieldaten PAK/texture.pak.
re_test_main(sacred_test SACRED PAK/texture.pak)
# Routen des Autopiloten liest der Test aus dem Quellbaum (tests/playthrough).
target_compile_definitions(sacred_test PRIVATE SACRED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(sacred_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01 /LARGEADDRESSAWARE")

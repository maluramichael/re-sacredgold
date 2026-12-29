# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit SACRED_TEST (check.h).
file(GLOB SACRED_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
# Setup und die Fenster- und Systemprüfungen gibt es nur unter Windows.
if(NOT WIN32)
  list(FILTER SACRED_TEST_SOURCES EXCLUDE REGEX "/test_(setup|display)\\.cpp$")
endif()
if(NOT APPLE)
  list(FILTER SACRED_TEST_SOURCES EXCLUDE REGEX "/test_metal\\.cpp$")
endif()
add_executable(sacred_test ${SACRED_TEST_SOURCES})
target_link_libraries(sacred_test PRIVATE sacred_engine sacred_setup_check sacred_launcher)
# tests/test_launcher.cpp starts the built launcher. It looks beside the test: CMAKE_RUNTIME_OUTPUT_DIRECTORY.
add_dependencies(sacred_test re_sacredgold_launcher)
# main() und Testrahmen: gemeinsamer Code (anvil src/test_main.cpp), Pflichtdatei der Spieldaten PAK/texture.pak.
re_test_main(sacred_test SACRED PAK/texture.pak)
# Routen des Autopiloten liest der Test aus dem Quellbaum (tests/playthrough).
target_compile_definitions(sacred_test PRIVATE SACRED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
if(WIN32)
  # Konsolenprogramm, Subsystem-Version 5.01 für XP.
  set_target_properties(sacred_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01 /LARGEADDRESSAWARE")
endif()
re_reserve_windows_names(sacred_test)

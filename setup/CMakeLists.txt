# re-sacredgold-setup.exe: Setup für Tester ohne Build (docs/installer.md). Bringt sacred.exe als re-sacredgold.exe und
# den Launcher mit (RCDATA), keine Spieldateien. Gleiche XP-Bauweise wie die Engine (v141_xp, statische Runtime).
set(SACRED_VERSION "dev" CACHE STRING "Versionsnummer in Setup und Apps-Eintrag (tools/build.py --version)")

# Prüfung der Spielfassung und Deinstallation ohne Fenster, auch für sacred_test (tests/test_setup.cpp).
add_library(sacred_setup_check STATIC game_check.cpp game_check.h sha256.cpp sha256.h)
target_include_directories(sacred_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT WIN32)
  target_link_libraries(sacred_setup_check PRIVATE anvil::core)  # re/ci_path.h
  return()  # macOS and Linux need only the check of the game folder, for the launcher
endif()
target_sources(sacred_setup_check PRIVATE uninstall.cpp uninstall.h)
target_link_libraries(sacred_setup_check PUBLIC advapi32)

# 2000: Engine (re-sacredgold.exe), 2001: Launcher (re-sacredgold-launcher.exe, launcher/, docs/launcher.md),
# 2002 und 2003: LICENSE und NOTICE des Repos (LICENSE.txt, NOTICE.txt).
string(CONCAT SACRED_SETUP_PAYLOAD
       "2000 RCDATA \"$<TARGET_FILE:sacred>\"\n"
       "2001 RCDATA \"$<TARGET_FILE:re_sacredgold_launcher>\"\n"
       "2002 RCDATA \"${PROJECT_SOURCE_DIR}/LICENSE\"\n"
       "2003 RCDATA \"${PROJECT_SOURCE_DIR}/NOTICE\"\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc" CONTENT "${SACRED_SETUP_PAYLOAD}")
# Wie im Launcher: das Manifest kommt aus setup.rc, nicht zusätzlich von CMake.
set_source_files_properties(setup.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(re_sacredgold_setup WIN32 setup.cpp setup.rc resource.h setup.manifest
               "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
add_dependencies(re_sacredgold_setup sacred re_sacredgold_launcher)
set_target_properties(re_sacredgold_setup PROPERTIES OUTPUT_NAME re-sacredgold-setup
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO /ENTRY:wWinMainCRTStartup")
target_compile_definitions(re_sacredgold_setup PRIVATE UNICODE _UNICODE RESACRED_VERSION="${SACRED_VERSION}")
target_link_libraries(re_sacredgold_setup PRIVATE sacred_setup_check shell32 ole32 user32)

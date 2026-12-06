# re-sacredgold-launcher.exe: Launcher mit Mod-Manager, Einstellungen und Startschaltern (docs/launcher.md). Gleiche XP-Bauweise wie
# Engine und Setup (v141_xp, statische Runtime, Subsystem 5.01), kein Fremdcode.
set(SACRED_VERSION "dev" CACHE STRING "Versionsnummer in Setup und Apps-Eintrag (tools/build.ps1 -Version)")

# Logik ohne Fenster, auch für sacred_test (tests/test_launcher.cpp).
add_library(sacred_launcher_logic STATIC controls.cpp controls.h resource.h launcher_logic.cpp launcher_logic.h zip.cpp
            zip.h)
target_include_directories(sacred_launcher_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sacred_launcher_logic PUBLIC sacred_engine)

# Das Manifest bindet launcher.rc ein; ohne diese Angabe bettet CMake es unter Ninja (tools/check.ps1) ein zweites Mal ein.
set_source_files_properties(launcher.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(re_sacredgold_launcher WIN32 main.cpp launcher.rc resource.h launcher.manifest)
set_target_properties(re_sacredgold_launcher PROPERTIES OUTPUT_NAME re-sacredgold-launcher
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO /LARGEADDRESSAWARE")
target_compile_definitions(re_sacredgold_launcher PRIVATE RESACRED_VERSION="${SACRED_VERSION}")
# comctl32 (ListView, Reiter), comdlg32 (Datei wählen), shell32 (Ordner wählen und öffnen), ole32 (CoInitialize), alle auf XP SP3.
target_link_libraries(re_sacredgold_launcher PRIVATE sacred_launcher_logic sacred_setup_check comctl32 comdlg32 shell32 ole32
                      user32 gdi32)

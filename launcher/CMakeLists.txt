# re-sacredgold-launcher, on every system: the launcher of anvil with the controls of this game (docs/launcher.md). On
# Windows built like the engine and the setup (v141_xp, static runtime, subsystem 5.01), elsewhere with SDL2.
set(SACRED_VERSION "dev" CACHE STRING "Versionsnummer in Setup und Apps-Eintrag (tools/build.py --version)")

# Everything but the window program, so that sacred_test has it (tests/test_launcher.cpp).
add_library(sacred_launcher STATIC controls.cpp sacred.cpp sacred.h)
target_include_directories(sacred_launcher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(sacred_launcher PRIVATE RESACRED_VERSION="${SACRED_VERSION}")
target_link_libraries(sacred_launcher PUBLIC anvil::launcher_ui sacred_engine PRIVATE sacred_setup_check)
anvil_embed(sacred_launcher sacred_title art/title.png)
anvil_embed(sacred_launcher sacred_lettering art/lettering.png)
anvil_embed(sacred_launcher sacred_spine art/spine.png)
anvil_embed(sacred_launcher sacred_icon art/icon.png)

add_executable(re_sacredgold_launcher WIN32 main.cpp launcher.rc)
set_target_properties(re_sacredgold_launcher PROPERTIES OUTPUT_NAME re-sacredgold-launcher)
target_link_libraries(re_sacredgold_launcher PRIVATE sacred_launcher)
if(WIN32 AND NOT RE_CHECK)
  target_link_options(re_sacredgold_launcher PRIVATE /SUBSYSTEM:WINDOWS,5.01)
endif()

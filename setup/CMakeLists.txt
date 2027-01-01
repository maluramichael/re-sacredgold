add_library(sacred_setup_check STATIC game_check.cpp game_check.h)
target_include_directories(sacred_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sacred_setup_check PRIVATE anvil::core)
if(NOT WIN32)
  return()
endif()
target_link_libraries(sacred_setup_check PUBLIC advapi32)

anvil_add_setup(re_sacredgold_setup NAME re-sacredgold VERSION ${SACRED_VERSION}
  ENGINE sacred ENGINE_NAME re-sacredgold.exe
  LAUNCHER re_sacredgold_launcher LAUNCHER_NAME re-sacredgold-launcher.exe
  FILES "${PROJECT_SOURCE_DIR}/LICENSE=LICENSE.txt" "${PROJECT_SOURCE_DIR}/NOTICE=NOTICE.txt"
  ICON "${PROJECT_SOURCE_DIR}/app/sacred.ico" SOURCES setup.cpp)
target_link_libraries(re_sacredgold_setup PRIVATE sacred_setup_check)

# Keep the installer small without changing the optimization of the game.
if(MSVC AND NOT RE_CHECK)
  foreach(target IN ITEMS re_setup re_sacredgold_setup re_launcher)
    target_compile_options(${target} PRIVATE "$<$<CONFIG:Release>:/O1>")
  endforeach()
endif()

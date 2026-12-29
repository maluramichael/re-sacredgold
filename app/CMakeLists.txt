# Alle app/*.cpp per Glob: Prüfansichten der Pakete (app/preview_<modul>.cpp) registrieren sich selbst (preview.h).
file(GLOB SACRED_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
if(WIN32)
  add_executable(sacred WIN32 ${SACRED_APP_SOURCES} sacred.rc)
  set_target_properties(sacred PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /LARGEADDRESSAWARE")
else()
  add_executable(sacred ${SACRED_APP_SOURCES})
endif()
# The release number goes into the match report.
set_source_files_properties(net_play.cpp PROPERTIES COMPILE_DEFINITIONS RESACRED_VERSION="${SACRED_VERSION}")
# anvil::lobby: the sender of the anonymous match report (re/match_sender.h).
target_link_libraries(sacred PRIVATE sacred_engine anvil::lobby)
re_reserve_windows_names(sacred)

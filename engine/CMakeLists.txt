# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE SACRED_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_library(sacred_engine STATIC ${SACRED_ENGINE_SOURCES})
target_include_directories(sacred_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# re_common: gemeinsamer Code (core/background.h leitet dorthin weiter).
target_link_libraries(sacred_engine PUBLIC re_common)
# Lua-Host für Mod-Skripte (lua_host/, Bausteingerüst für common/, siehe docs/module-mods.md): Header unter re/, Lua selbst
# (third_party/lua) bleibt im Host verborgen.
target_include_directories(sacred_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/lua_host/include)
target_link_libraries(sacred_engine PRIVATE re_lua)
# gdi32/user32: Fenster und Bildausgabe per StretchDIBits (engine/platform/window.cpp), auf jedem XP vorhanden.
target_link_libraries(sacred_engine PUBLIC gdi32 user32)
# dsound/msacm32: Ton über DirectSound 8 und MP3 über den ACM-Codec von Windows (engine/audio/), beide auf jedem XP SP3 vorhanden.
target_link_libraries(sacred_engine PUBLIC dsound msacm32)
# strmiids/ole32: Filme über DirectShow (engine/video/). strmiids enthält nur GUID-Konstanten (keine DLL), ole32 (CoCreateInstance) ist auf jedem XP da; Filter und Codecs kommen zur Laufzeit per CoCreateInstance.
target_link_libraries(sacred_engine PUBLIC strmiids ole32)
# ws2_32: Winsock 2 für den Mehrspieler (engine/net/, docs/module-net.md), auf jedem XP vorhanden.
target_link_libraries(sacred_engine PUBLIC ws2_32)

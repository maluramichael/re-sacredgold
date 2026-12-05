# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE SACRED_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_library(sacred_engine STATIC ${SACRED_ENGINE_SOURCES})
target_include_directories(sacred_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# gdi32/user32: Fenster und Bildausgabe per StretchDIBits (engine/platform/window.cpp), auf jedem XP vorhanden.
target_link_libraries(sacred_engine PUBLIC gdi32 user32)

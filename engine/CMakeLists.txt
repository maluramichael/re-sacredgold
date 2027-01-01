# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE SACRED_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
# Jede Plattform hat genau eine Umsetzung der Plattformteile (docs/macos.md): *_win32 und *_dsound sowie d3d9_renderer, window
# und movie_player nur unter Windows, *_sdl und *_posix nur sonst, gl_renderer nur unter Linux.
if(WIN32)
  list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "_(sdl|posix)\\.(cpp|h)$")
else()
  list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound)\\.(cpp|h)$")
  list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "/(d3d9_renderer|window|movie_player)\\.cpp$")
  # Movies (docs/macos.md): the FFmpeg libraries of the system if their headers are there at build time, otherwise the
  # stub movie_player_posix.cpp, which skips the movies. 59.37 (FFmpeg 5.1) brought AVChannelLayout.
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SACRED_LIBAV QUIET libavformat libavcodec>=59.37 libavutil libswscale libswresample)
  endif()
  if(SACRED_LIBAV_FOUND)
    list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "/movie_player_posix\\.cpp$")
  endif()
endif()
if(NOT SACRED_LIBAV_FOUND)
  list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "/movie_player_libav\\.cpp$")
endif()
if(WIN32 OR APPLE)
  list(FILTER SACRED_ENGINE_SOURCES EXCLUDE REGEX "/gl_(renderer|shader)\\.(cpp|h)$")
endif()
if(APPLE)
  # Metal renderer (docs/macos.md), the only Objective-C++ file.
  enable_language(OBJCXX)
  list(APPEND SACRED_ENGINE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/gfx/metal_renderer.mm)
  set_source_files_properties(gfx/metal_renderer.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
endif()
add_library(sacred_engine STATIC ${SACRED_ENGINE_SOURCES})
target_include_directories(sacred_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# anvil::core: gemeinsamer Code (core/background.h leitet dorthin weiter).
target_link_libraries(sacred_engine PUBLIC anvil::core)
# The sender of the anonymous match report (engine/net/match_reporter.h, re/match_sender.h).
target_link_libraries(sacred_engine PUBLIC anvil::lobby)
# Lua-Host für Mod-Skripte (anvil, HANDBUCH.md Abschnitt 36, docs/module-mods.md): Lua selbst liegt in anvil/third_party/lua.
target_link_libraries(sacred_engine PUBLIC anvil::lua)
if(WIN32)
  # gdi32/user32: Fenster und Bildausgabe per StretchDIBits (engine/platform/window.cpp), auf jedem XP vorhanden.
  target_link_libraries(sacred_engine PUBLIC gdi32 user32)
  # dsound/msacm32: Ton über DirectSound 8 und MP3 über den ACM-Codec von Windows (engine/audio/), beide auf jedem XP SP3 vorhanden.
  target_link_libraries(sacred_engine PUBLIC dsound msacm32)
  # strmiids/ole32: Filme über DirectShow (engine/video/). strmiids enthält nur GUID-Konstanten (keine DLL), ole32 (CoCreateInstance) ist auf jedem XP da; Filter und Codecs kommen zur Laufzeit per CoCreateInstance.
  target_link_libraries(sacred_engine PUBLIC strmiids ole32)
  # ws2_32: Winsock 2 für den Mehrspieler (engine/net/, docs/module-net.md), auf jedem XP vorhanden.
  target_link_libraries(sacred_engine PUBLIC ws2_32)
else()
  # The game rasterizes its own font files and loading text with Anvil's stb header.
  target_include_directories(sacred_engine SYSTEM PRIVATE "${anvil_SOURCE_DIR}/third_party/stb")
  # SDL2 (Fenster, Ton, Tasten) über anvil::sdl, Threads für den Hintergrundlader.
  target_link_libraries(sacred_engine PUBLIC anvil::sdl)
  if(APPLE)
    target_link_libraries(sacred_engine PUBLIC "-framework Metal" "-framework QuartzCore" "-framework Foundation")
  endif()
  find_package(Threads REQUIRED)
  target_link_libraries(sacred_engine PUBLIC Threads::Threads)
  if(SACRED_LIBAV_FOUND)
    message(STATUS "Movies: FFmpeg libraries, libavcodec ${SACRED_LIBAV_libavcodec_VERSION}")
    target_include_directories(sacred_engine SYSTEM PRIVATE ${SACRED_LIBAV_INCLUDE_DIRS})
    foreach(lib IN LISTS SACRED_LIBAV_LINK_LIBRARIES)
      if(APPLE)
        # Weak: the game still starts when FFmpeg is removed or gets a new major version.
        target_link_libraries(sacred_engine PUBLIC "LINKER:-weak_library,${lib}")
      else()
        target_link_libraries(sacred_engine PUBLIC ${lib})
      endif()
    endforeach()
  else()
    message(STATUS "Movies: no FFmpeg libraries found (macOS: brew install ffmpeg pkgconf, Linux: the libav*-dev packages in README.md), movies are skipped")
  endif()
endif()

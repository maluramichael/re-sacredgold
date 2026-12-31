# Sacred-Gold-Engine für Windows XP und neuere Windows. Bauen: uv run --no-project python -I tools/build.py
# Visual Studio 2022 mit Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion), Aufbau wie re-gruntz und re-silver.
cmake_minimum_required(VERSION 3.20)
project(sacred LANGUAGES CXX)

# Windows: nur mit dem XP-Toolset (tools/build.py). RE_CHECK: Prüf-Builds von tools/check.py (Ninja, v143, ASan oder
# Debug-Heap), 32 Bit wie der echte Build. macOS (Apple Silicon) baut nativ mit clang und SDL2 (tools/build-mac.sh,
# docs/macos.md), Linux ebenso (tools/build-linux.sh, docs/building.md).
if(WIN32 AND (NOT CMAKE_SIZEOF_VOID_P EQUAL 4 OR (NOT RE_CHECK AND NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp")))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.py)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  # Statische Runtime: auf XP liegt keine passende VC-Runtime bereit.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

  # /Zc:threadSafeInit-: thread-sichere statische Initialisierung braucht TLS-Aufrufe, die XP nicht kennt.
  add_compile_options(/utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
  # /MP4: MSBuild übersetzt sonst die Dateien eines Ziels nacheinander. 4 ist die Grenze aus tools/build.py (/m:4).
  # Nur dort: im Ninja-Build von tools/check.py meldet clang-tidy den Schalter als Fehler.
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    add_compile_options(/MP4)
  endif()
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
endif()
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
# /LARGEADDRESSAWARE: auf 64-Bit-Windows 4 GB Adressraum statt 2 GB (Sacred-Daten sind 2,6 GB groß).

include(cmake/ReCheck.cmake)

# Gemeinsamer Code der Nachbauten: anvil (https://github.com/maluramichael/anvil), immer auf einem festen Tag, nie auf
# master. Tag anheben: uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/build.py"
# (das Spiel hat kein ctest). Lokal live gegen einen Checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>. Ziele: anvil::core
# (Log, Testrahmen, Skalierung), anvil::lua, anvil::lobby, auf macOS zusätzlich anvil::sdl (Fenster, Ton, Tasten).
# master_server/Dockerfile liest den Tag aus der FetchContent_Declare-Zeile.
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.47.0)
set(ANVIL_BUILD_TESTS OFF)
if(NOT WIN32)
  set(ANVIL_SDL ON)
endif()
FetchContent_MakeAvailable(anvil)

# Warnungen nur für den eigenen Code (add_compile_options gilt für alles, was danach angelegt wird); anvil setzt seine
# eigenen. Die Schalter oben (XP, Runtime, Zeichensatz) gelten auch für anvil.
if(MSVC)
  add_compile_options(/W4 /WX)
else()
  # clang auf macOS: keine FMA-Zusammenfassung, damit Gleitkommarechnung wie unter MSVC x86 bleibt (Koop-Gleichlauf).
  add_compile_options(-Wall -Wextra -Wno-unused-parameter -ffp-contract=off)
endif()

# Errors of MSVC that clang reports only on request.
set(RE_ALLOW_INT_TO_FLOAT ON)  # many old places in arithmetic, MSVC accepts them
include(cmake/ReWarnings.cmake)

set(SACRED_VERSION "dev" CACHE STRING "Release number in game, launcher and setup (tools/build.py --version)")
add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(launcher)
add_subdirectory(setup)  # outside Windows only the check of the game folder
# sacred.log names the version and the edition of the game (app/main.cpp).
target_compile_definitions(sacred PRIVATE RESACRED_VERSION="${SACRED_VERSION}")
target_link_libraries(sacred PRIVATE sacred_setup_check)
# Master-Server der Spielsuche (Meilenstein 17, docs/module-net.md), baut zusätzlich allein unter Linux.
add_subdirectory(master_server)
add_subdirectory(tests)

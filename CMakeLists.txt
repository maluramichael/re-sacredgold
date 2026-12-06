# Sacred-Gold-Engine für Windows XP und neuere Windows. Bauen: pwsh -File tools/build.ps1
# Visual Studio 2022 mit Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion), Aufbau wie re-gruntz und re-silver.
cmake_minimum_required(VERSION 3.20)
project(sacred LANGUAGES CXX)

# RE_CHECK: Prüf-Builds von tools/check.ps1 (Ninja, v143, ASan oder Debug-Heap), 32 Bit wie der echte Build.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4 OR (NOT RE_CHECK AND NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp"))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.ps1)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Statische Runtime: auf XP liegt keine passende VC-Runtime bereit.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# /Zc:threadSafeInit-: thread-sichere statische Initialisierung braucht TLS-Aufrufe, die XP nicht kennt.
add_compile_options(/W4 /WX /utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
# v143 (Prüf-Builds) meldet gethostbyname als veraltet; es läuft ab XP und bleibt.
add_compile_definitions(_WINSOCK_DEPRECATED_NO_WARNINGS)
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
# /LARGEADDRESSAWARE: auf 64-Bit-Windows 4 GB Adressraum statt 2 GB (Sacred-Daten sind 2,6 GB groß).

include(cmake/ReCheck.cmake)
if(RE_CHECK)
  # Wie nach tools/build.ps1 in .local/bin: alle Exes nebeneinander, zwei Ordner unter dem Repo. Die Tests suchen den
  # Launcher neben sich und mods-example zwei Ordner darüber.
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/.local/bin-${RE_CHECK})
endif()

# Gemeinsamer Code aller Nachbauten (tools/sync-common.ps1, nie hier ändern).
add_subdirectory(common)
add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(launcher)
add_subdirectory(setup)
# Master-Server der Spielsuche (Meilenstein 17, docs/module-net.md), baut zusätzlich allein unter Linux.
add_subdirectory(master_server)
add_subdirectory(tests)

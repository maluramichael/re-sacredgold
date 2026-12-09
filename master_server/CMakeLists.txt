# re-sacredgold-master: Master-Server der Spielsuche (docs/module-net.md "Master-Server").
# Zwei Wege:
#   - im Projekt (Windows, tools/build.ps1): add_subdirectory(master_server) aus der obersten CMakeLists.txt,
#     Toolset v141_xp, statische Runtime, läuft auf XP wie die Engine.
#   - allein (Linux oder jedes andere System mit C++17 und BSD-Sockets):
#       cmake -S master_server -B build-master -DCMAKE_BUILD_TYPE=Release && cmake --build build-master
#     braucht nur engine/net (ohne Windows-Header), keine Fremdbibliotheken.
cmake_minimum_required(VERSION 3.10)

set(SACRED_MASTER_STANDALONE OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(SACRED_MASTER_STANDALONE ON)
  project(re_sacredgold_master LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
endif()

set(SACRED_NET_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
add_executable(re-sacredgold-master
  main.cpp
  ${SACRED_NET_DIR}/net/master.cpp
  ${SACRED_NET_DIR}/net/protocol.cpp
  ${SACRED_NET_DIR}/net/udp_socket.cpp
  ${SACRED_NET_DIR}/net/wire.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../common/src/lobby_server.cpp)
target_include_directories(re-sacredgold-master PRIVATE ${SACRED_NET_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common/include)

if(WIN32)
  # ws2_32: Winsock 2, auf jedem XP vorhanden.
  target_link_libraries(re-sacredgold-master PRIVATE ws2_32)
  if(NOT SACRED_MASTER_STANDALONE)
    set_target_properties(re-sacredgold-master PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
  endif()
else()
  target_compile_options(re-sacredgold-master PRIVATE -Wall -Wextra -Werror)
endif()

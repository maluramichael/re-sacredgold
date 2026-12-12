# re-sacredgold-master: Master-Server der Spielsuche (docs/module-net.md "Master-Server"). Zwei Wege:
#   - im Projekt (Windows, tools/build.ps1): add_subdirectory(master_server) aus der obersten CMakeLists.txt,
#     Toolset v141_xp, statische Runtime, läuft auf XP wie die Engine.
#   - allein (Linux, Container): make -C master_server (Dockerfile), braucht nur g++ mit C++17 und BSD-Sockets.
# Serverrahmen aus anvil (anvil::lobby, Handbuch 40); das Protokoll des Spiels steht in engine/net.
set(SACRED_NET_DIR ${CMAKE_SOURCE_DIR}/engine)
add_executable(re-sacredgold-master
  main.cpp
  ${SACRED_NET_DIR}/net/master.cpp
  ${SACRED_NET_DIR}/net/protocol.cpp
  ${SACRED_NET_DIR}/net/udp_socket.cpp
  ${SACRED_NET_DIR}/net/wire.cpp)
target_include_directories(re-sacredgold-master PRIVATE ${SACRED_NET_DIR})
target_link_libraries(re-sacredgold-master PRIVATE anvil::lobby)
if(WIN32)
  # ws2_32: Winsock 2, auf jedem XP vorhanden.
  target_link_libraries(re-sacredgold-master PRIVATE ws2_32)
  set_target_properties(re-sacredgold-master PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()

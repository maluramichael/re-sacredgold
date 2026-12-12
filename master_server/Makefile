# re-sacredgold-master unter Linux ohne CMake: make -C master_server. Der Serverrahmen kommt aus anvil (ANVIL=<Checkout>,
# gemeinsamer Lobby-Kern, Handbuch 40). Das Dockerfile gibt CXXFLAGS="-Os ..." und LDFLAGS="-static ..." mit; ohne Angaben
# baut es normal und dynamisch.
CXX ?= g++
CXXFLAGS ?= -O2
ANVIL ?= ../.local/build/_deps/anvil-src
override CXXFLAGS += -std=c++17 -Wall -Wextra -Werror -I../engine -I$(ANVIL)/include
SRC = main.cpp ../engine/net/master.cpp ../engine/net/protocol.cpp ../engine/net/udp_socket.cpp ../engine/net/wire.cpp $(ANVIL)/src/lobby_server.cpp
HDR = ../engine/net/master.h ../engine/net/protocol.h ../engine/net/udp_socket.h ../engine/net/wire.h $(ANVIL)/include/re/lobby.h \
      $(ANVIL)/include/re/lobby_server.h

re-sacredgold-master: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) $(LDFLAGS)

clean:
	rm -f re-sacredgold-master

.PHONY: clean

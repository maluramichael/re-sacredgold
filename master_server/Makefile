# re-sacredgold-master unter Linux ohne CMake: make -C master_server (braucht g++ oder clang++ mit C++17).
CXX ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Werror -I../engine
SRC = main.cpp ../engine/net/master.cpp ../engine/net/protocol.cpp ../engine/net/udp_socket.cpp ../engine/net/wire.cpp

re-sacredgold-master: $(SRC) ../engine/net/master.h ../engine/net/protocol.h ../engine/net/udp_socket.h ../engine/net/wire.h
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

clean:
	rm -f re-sacredgold-master

.PHONY: clean

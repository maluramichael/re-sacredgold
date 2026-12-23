#pragma once
// A connection in memory for the tests of the multiplayer game: every End is an address on one Wire, nothing gets lost.
#include <cstdint>
#include <deque>
#include <map>
#include <utility>

#include "net/udp_socket.h"

namespace {

namespace net = sacred::net;

struct Wire {
    std::map<net::NetAddress, std::deque<net::Datagram>> inbox;
};

class End : public net::DatagramTransport {
public:
    End(Wire& w, uint16_t port) : w_(w) {
        addr_.ip = 0x7f000001u;
        addr_.port = port;
    }
    bool send(const net::NetAddress& to, const uint8_t* d, size_t n) override {
        net::Datagram g;
        g.addr = addr_;
        g.data.assign(d, d + n);
        w_.inbox[to].push_back(std::move(g));
        return true;
    }
    bool receive(net::Datagram* out) override {
        std::deque<net::Datagram>& q = w_.inbox[addr_];
        if (q.empty()) return false;
        *out = std::move(q.front());
        q.pop_front();
        return true;
    }
    net::NetAddress local_address() const override { return addr_; }

private:
    Wire& w_;
    net::NetAddress addr_;
};

}  // namespace

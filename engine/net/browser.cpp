#include "net/browser.h"

#include <cmath>

namespace sacred::net {
namespace {

uint32_t ms_of(double now, double start) {
    return uint32_t(int64_t(std::floor((now - start) * 1000.0)) & 0xffffffff);
}

}  // namespace

SessionBrowser::SessionBrowser(DatagramTransport& t, const NetAddress& master, uint32_t mod_hash, uint32_t seed)
    : t_(t), master_(master), mod_hash_(mod_hash), rng_(seed) {
    if (!master_.valid()) status_ = Status::NoMaster;
}

std::string SessionBrowser::status_text() const {
    switch (status_) {
        case Status::Idle:
            return "bereit";
        case Status::NoMaster:
            return "kein Master-Server festgelegt";
        case Status::Waiting:
            return "frage den Master-Server";
        case Status::Done:
            return std::to_string(entries_.size()) + (entries_.size() == 1 ? " Sitzung" : " Sitzungen");
        case Status::NoAnswer:
            return "Master-Server antwortet nicht";
    }
    return "";
}

void SessionBrowser::request_page(uint16_t page, double now) {
    t_.send(master_, encode_list(nonce_, page));
    asked_ = now;
}

void SessionBrowser::refresh(double now) {
    if (start_ < 0) start_ = now;
    if (!master_.valid()) {
        status_ = Status::NoMaster;
        return;
    }
    nonce_ = rng_.nonzero();
    pending_.clear();
    next_page_ = 0;
    pages_ = 0;
    tries_ = 1;
    status_ = Status::Waiting;
    request_page(0, now);
}

void SessionBrowser::send_pings(double now) {
    for (const BrowserEntry& e : entries_) {
        if (e.ping_ms >= 0) continue;
        PacketHeader h;
        h.type = MsgType::Ping;
        PacketWriter w;
        w.u32(ms_of(now, start_));
        t_.send(e.address, build_packet(h, w.data()));
    }
    ping_sent_ = now;
    ++ping_rounds_;
}

void SessionBrowser::update(double now) {
    if (start_ < 0) start_ = now;
    Datagram d;
    int budget = 256;
    while (budget-- > 0 && t_.receive(&d)) {
        if (d.addr == master_ && is_master_packet(d.data.data(), d.data.size())) {
            PacketReader r(d.data);
            MasterHeader h;
            if (!read_master_header(r, &h) || h.type != MasterMsg::Listing || h.nonce != nonce_) continue;
            ListingMsg m;
            if (!decode_listing(r, &m) || m.page != next_page_) continue;
            for (const ListingEntry& le : m.entries) {
                BrowserEntry e;
                e.listing = le;
                e.address.ip = le.ip;
                e.address.port = le.port;
                e.compatible = le.engine_version == kEngineNetVersion && le.mod_hash == mod_hash_;
                pending_.push_back(e);
            }
            pages_ = m.pages;
            ++next_page_;
            if (next_page_ < pages_ && next_page_ < 16) {
                tries_ = 1;
                request_page(next_page_, now);
            } else {
                entries_.swap(pending_);
                pending_.clear();
                status_ = Status::Done;
                ping_rounds_ = 0;
                send_pings(now);
            }
            continue;
        }
        if (is_game_packet(d.data.data(), d.data.size())) {
            PacketReader r(d.data);
            PacketHeader h;
            if (!read_header(r, &h) || h.type != MsgType::Pong || h.session != 0) continue;
            const uint32_t t = r.u32();
            if (!r.ok()) continue;
            for (BrowserEntry& e : entries_)
                if (e.address == d.addr && e.ping_ms < 0) e.ping_ms = double(uint32_t(ms_of(now, start_) - t));
        }
    }
    if (status_ == Status::Waiting && now - asked_ > answer_timeout / 2) {
        if (tries_ < 2) {
            ++tries_;
            request_page(next_page_, now);
        } else {
            status_ = Status::NoAnswer;
        }
    }
    if (status_ == Status::Done && ping_rounds_ < 3 && now - ping_sent_ >= 1.0) send_pings(now);
}

}  // namespace sacred::net

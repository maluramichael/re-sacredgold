#include "net/connection.h"

#include <algorithm>
#include <cmath>

namespace sacred::net {
namespace {

uint32_t ms_of(double now) {
    return uint32_t(int64_t(std::floor(now * 1000.0)) & 0xffffffff);
}

}  // namespace

Connection::Connection(uint32_t session, const ConnectionConfig& cfg) : session_(session), cfg_(cfg) {}

std::vector<uint8_t> Connection::make(MsgType type, bool reliable, uint16_t seq, const std::vector<uint8_t>& body) {
    PacketHeader h;
    h.type = type;
    h.flags = reliable ? kFlagReliable : 0;
    h.session = session_;
    h.seq = seq;
    h.ack = uint16_t(recv_next_ - 1);
    ack_due_ = false;  // jedes Paket trägt die Bestätigung
    return build_packet(h, body);
}

bool Connection::send_reliable(MsgType type, const std::vector<uint8_t>& body) {
    if (pending_.size() >= cfg_.max_pending) return false;
    Pending p;
    p.seq = next_rel_++;
    p.type = type;
    p.body = body;
    pending_.push_back(std::move(p));
    return true;
}

void Connection::send_unreliable(MsgType type, const std::vector<uint8_t>& body, double now,
                                 std::vector<std::vector<uint8_t>>* out) {
    out->push_back(make(type, false, next_unrel_++, body));
    last_send_ = now;
    ++stats_.sent;
}

double Connection::resend_after() const {
    if (rtt_ < 0) return cfg_.resend_initial;
    return (std::min)(cfg_.resend_max, (std::max)(cfg_.resend_min, rtt_ * 1.5 + 0.03));
}

void Connection::sample_rtt(double s) {
    if (s < 0 || s > 10) return;
    // Nach oben langsam (einzelne Ausreißer, etwa ein langes Bild beim Laden), nach unten schnell.
    if (rtt_ < 0)
        rtt_ = s;
    else if (s < rtt_)
        rtt_ = rtt_ * 0.5 + s * 0.5;
    else
        rtt_ = rtt_ * 0.875 + s * 0.125;
}

void Connection::count_loss(uint16_t seq) {
    const int step = stats_.expected ? seq_diff(seq, last_counted_) : 1;
    if (step == 0) return;  // a duplicate
    ++stats_.arrived;
    if (step < 0) return;  // late, already expected
    stats_.expected += uint64_t(step);
    last_counted_ = seq;
}

void Connection::deliver(MsgType type, std::vector<uint8_t> body, std::vector<Delivered>* out) {
    Delivered d;
    d.type = type;
    d.reliable = true;
    d.body = std::move(body);
    out->push_back(std::move(d));
}

void Connection::receive(const PacketHeader& h, const uint8_t* body, size_t n, double now,
                         std::vector<Delivered>* out) {
    last_recv_ = now;
    ++stats_.received;
    // Bestätigung der Gegenseite: alles bis h.ack ist angekommen.
    while (!pending_.empty() && seq_diff(pending_.front().seq, h.ack) <= 0) {
        const Pending& p = pending_.front();
        if (p.sends == 1) sample_rtt(now - p.first_send);  // nur einmal Gesendetes misst eindeutig
        pending_.pop_front();
    }
    if (h.reliable()) {
        ack_due_ = true;
        const int d = seq_diff(h.seq, recv_next_);
        if (d < 0) {
            ++stats_.duplicates;
            return;
        }
        if (d > 0) {
            if (d > 256) return;  // zu weit voraus: verwerfen, kommt wieder
            if (early_.count(h.seq)) {
                ++stats_.duplicates;
                return;
            }
            ++stats_.out_of_order;
            Delivered e;
            e.type = h.type;
            e.reliable = true;
            e.body.assign(body, body + n);
            early_[h.seq] = std::move(e);
            return;
        }
        deliver(h.type, std::vector<uint8_t>(body, body + n), out);
        ++recv_next_;
        for (auto it = early_.find(recv_next_); it != early_.end(); it = early_.find(recv_next_)) {
            deliver(it->second.type, std::move(it->second.body), out);
            early_.erase(it);
            ++recv_next_;
        }
        return;
    }
    count_loss(h.seq);
    // Unzuverlässig: nur Neueres als das Neueste.
    if (h.type == MsgType::Ack) {
        ++stats_.acks;
        return;
    }
    if (have_unrel_ && seq_diff(h.seq, last_unrel_) <= 0) {
        ++stats_.dropped_old;
        return;
    }
    have_unrel_ = true;
    last_unrel_ = h.seq;
    PacketReader r(body, n);
    if (h.type == MsgType::Ping) {
        const uint32_t t = r.u32();
        if (r.ok()) pongs_due_.push_back(t);
        return;
    }
    if (h.type == MsgType::Pong) {
        const uint32_t t = r.u32();
        if (r.ok()) sample_rtt(double(uint32_t(ms_of(now) - t)) / 1000.0);
        return;
    }
    Delivered d;
    d.type = h.type;
    d.reliable = false;
    d.body.assign(body, body + n);
    out->push_back(std::move(d));
}

void Connection::poll(double now, std::vector<std::vector<uint8_t>>* out) {
    const double wait = resend_after();
    int budget = 64;  // höchstens so viele zuverlässige Pakete je Aufruf
    for (Pending& p : pending_) {
        if (budget <= 0) break;
        if (p.sends > 0 && now - p.last_send < wait * (p.sends > 4 ? 2.0 : 1.0)) continue;
        out->push_back(make(p.type, true, p.seq, p.body));
        if (p.sends == 0)
            p.first_send = now;
        else
            ++stats_.resent;
        p.last_send = now;
        ++p.sends;
        ++stats_.sent;
        last_send_ = now;
        --budget;
    }
    for (uint32_t t : pongs_due_) {
        PacketWriter w;
        w.u32(t);
        send_unreliable(MsgType::Pong, w.data(), now, out);
    }
    pongs_due_.clear();
    // Ping jede Sekunde, auch bei sonstigem Verkehr: misst die Laufzeit für die Anzeige und die Wartezeit.
    if (now - last_ping_ >= cfg_.keepalive) {
        PacketWriter w;
        w.u32(ms_of(now));
        send_unreliable(MsgType::Ping, w.data(), now, out);
        last_ping_ = now;
    }
    if (ack_due_) {
        send_unreliable(MsgType::Ack, std::vector<uint8_t>(), now, out);
        ack_due_ = false;
    }
}

}  // namespace sacred::net

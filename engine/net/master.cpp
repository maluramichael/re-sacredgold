#include "net/master.h"

#include <algorithm>

namespace sacred::net {

bool RateLimiter::allow(uint32_t ip, double now) {
    auto it = buckets_.find(ip);
    if (it == buckets_.end()) {
        if (buckets_.size() >= max_) {
            prune(now);
            if (buckets_.size() >= max_) return false;  // Tabelle voll: neue Adressen warten
        }
        Bucket b;
        b.tokens = burst_;
        b.last = now;
        it = buckets_.emplace(ip, b).first;
    }
    Bucket& b = it->second;
    b.tokens = (std::min)(burst_, b.tokens + (now - b.last) * rate_);
    b.last = now;
    if (b.tokens < 1.0) return false;
    b.tokens -= 1.0;
    return true;
}

void RateLimiter::prune(double now) {
    for (auto it = buckets_.begin(); it != buckets_.end();) {
        if (it->second.tokens + (now - it->second.last) * rate_ >= burst_)
            it = buckets_.erase(it);
        else
            ++it;
    }
}

MasterRegistry::MasterRegistry(const MasterConfig& cfg)
    : cfg_(cfg), limiter_(cfg.rate_per_second, cfg.rate_burst, cfg.max_tracked_addresses) {}

MasterSession* MasterRegistry::find_key(uint64_t key) {
    for (MasterSession& s : sessions_)
        if (s.info.key == key) return &s;
    return nullptr;
}

void MasterRegistry::reply(const NetAddress& to, std::vector<uint8_t> data, std::vector<Datagram>* out) {
    Datagram d;
    d.addr = to;
    d.data = std::move(data);
    out->push_back(std::move(d));
}

void MasterRegistry::handle(const NetAddress& from, const uint8_t* data, size_t n, double now,
                            std::vector<Datagram>* out) {
    ++stats_.requests;
    if (!from.valid() || n > kMaxDatagram || !is_master_packet(data, n)) {
        ++stats_.malformed;
        return;
    }
    if (!limiter_.allow(from.ip, now)) {
        ++stats_.rate_limited;
        return;
    }
    PacketReader r(data, n);
    MasterHeader h;
    if (!read_master_header(r, &h)) {
        // Andere Version: kurz ablehnen (die Antwort ist kleiner als jede Anfrage).
        ++stats_.malformed;
        if (n >= kMasterHeaderSize) {
            ++stats_.refused;
            reply(from, encode_master_refused(0, MasterRefuse::Version), out);
        }
        return;
    }
    switch (h.type) {
        case MasterMsg::Register: {
            RegisterMsg m;
            if (!decode_register(r, &m)) {
                ++stats_.malformed;
                return;
            }
            MasterSession* s = find_key(m.key);
            if (s && s->host.ip != from.ip) {
                ++stats_.refused;
                reply(from, encode_master_refused(h.nonce, MasterRefuse::BadRequest), out);
                return;
            }
            if (!s) {
                size_t same = 0;
                for (const MasterSession& o : sessions_) same += o.host.ip == from.ip ? 1 : 0;
                if (same >= cfg_.max_per_address || sessions_.size() >= cfg_.max_sessions) {
                    ++stats_.refused;
                    reply(from,
                          encode_master_refused(
                              h.nonce, same >= cfg_.max_per_address ? MasterRefuse::PerAddress : MasterRefuse::Full),
                          out);
                    return;
                }
                MasterSession ns;
                ns.id = next_id_++;
                if (next_id_ == 0) next_id_ = 1;
                ns.created = now;
                sessions_.push_back(ns);
                s = &sessions_.back();
                ++stats_.registered;
            } else {
                ++stats_.refreshed;
            }
            if (m.name.empty()) m.name = "Sacred";
            s->info = m;
            s->host = from;  // Adresse, wie der Master sie sieht (hinter NAT die öffentliche)
            s->last_seen = now;
            RegisteredMsg a;
            a.id = s->id;
            a.refresh_seconds = cfg_.refresh_seconds;
            a.seen_ip = from.ip;
            a.seen_port = from.port;
            reply(from, encode_registered(h.nonce, a), out);
            return;
        }
        case MasterMsg::Unregister: {
            const uint64_t key = r.u64();
            if (!r.ok()) {
                ++stats_.malformed;
                return;
            }
            for (size_t i = 0; i < sessions_.size(); ++i)
                if (sessions_[i].info.key == key && sessions_[i].host.ip == from.ip) {
                    sessions_.erase(sessions_.begin() + std::ptrdiff_t(i));
                    ++stats_.unregistered;
                    break;
                }
            return;
        }
        case MasterMsg::List: {
            const uint16_t page = r.u16();
            if (!r.ok() || n < kListRequestBytes) {
                ++stats_.malformed;
                return;
            }
            ++stats_.lists;
            ListingMsg m;
            const size_t total = sessions_.size();
            m.total = uint16_t((std::min)(total, size_t(65535)));
            m.pages = uint16_t((total + kListPageSize - 1) / kListPageSize);
            if (m.pages == 0) m.pages = 1;
            m.page = page;
            const size_t first = size_t(page) * kListPageSize;
            for (size_t i = first; i < total && i < first + kListPageSize; ++i) {
                const MasterSession& s = sessions_[i];
                ListingEntry e;
                e.id = s.id;
                e.ip = s.host.ip;
                e.port = s.host.port;
                e.players = s.info.players;
                e.max_players = s.info.max_players;
                e.campaign = s.info.campaign;
                e.difficulty = s.info.difficulty;
                e.world_class = s.info.world_class;
                e.engine_version = s.info.engine_version;
                e.mod_hash = s.info.mod_hash;
                const double age = now - s.created;
                e.age_seconds = uint16_t(age < 0 ? 0 : (age > 65535 ? 65535 : age));
                e.name = s.info.name;
                m.entries.push_back(e);
            }
            reply(from, encode_listing(h.nonce, m), out);
            return;
        }
        case MasterMsg::Join: {
            const uint32_t id = r.u32();
            if (!r.ok()) {
                ++stats_.malformed;
                return;
            }
            ++stats_.joins;
            const MasterSession* s = nullptr;
            for (const MasterSession& o : sessions_)
                if (o.id == id) s = &o;
            if (!s) {
                reply(from, encode_address_msg(MasterMsg::JoinInfo, h.nonce, id, 0, 0), out);
                return;
            }
            reply(from, encode_address_msg(MasterMsg::JoinInfo, h.nonce, id, s->host.ip, s->host.port), out);
            // Der Host schickt dem Spieler daraufhin Punch-Pakete und öffnet so seine NAT-Zuordnung.
            reply(s->host, encode_address_msg(MasterMsg::Introduce, 0, id, from.ip, from.port), out);
            return;
        }
        default:
            ++stats_.malformed;  // Antworttypen oder Unbekanntes kommen nicht von Clients
            return;
    }
}

void MasterRegistry::expire(double now) {
    const size_t before = sessions_.size();
    sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                   [&](const MasterSession& s) { return now - s.last_seen > cfg_.expiry; }),
                    sessions_.end());
    stats_.expired += before - sessions_.size();
    limiter_.prune(now);
}

}  // namespace sacred::net

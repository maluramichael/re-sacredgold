#include "net/master.h"

#include "re/lobby_server.h"

namespace sacred::net {

re::lobby::Parsed<RegisterMsg> MasterProtocol::parse(const uint8_t* data, size_t n) {
    re::lobby::Parsed<RegisterMsg> p;
    PacketReader r(data, n);
    MasterHeader h;
    if (!read_master_header(r, &h)) {
        // Andere Version: kurz ablehnen (die Antwort ist kleiner als jede Anfrage).
        if (n >= kMasterHeaderSize) p.kind = re::lobby::Kind::WrongVersion;
        return p;
    }
    p.nonce = h.nonce;
    switch (h.type) {
        case MasterMsg::Register:
            if (!decode_register(r, &p.info)) return p;
            if (p.info.name.empty()) p.info.name = "Sacred";
            p.kind = re::lobby::Kind::Register;
            return p;
        case MasterMsg::Unregister:
            p.key = r.u64();
            if (r.ok()) p.kind = re::lobby::Kind::Unregister;
            return p;
        case MasterMsg::List:
            p.page = r.u16();
            if (r.ok() && n >= kListRequestBytes) p.kind = re::lobby::Kind::List;
            return p;
        case MasterMsg::Join:
            p.id = r.u32();
            if (r.ok()) p.kind = re::lobby::Kind::Join;
            return p;
        default:
            return p;
    }
}

std::vector<uint8_t> MasterProtocol::registered(uint32_t nonce, uint32_t id, uint16_t refresh, const Address& seen) {
    RegisteredMsg a;
    a.id = id;
    a.refresh_seconds = refresh;
    a.seen_ip = seen.ip;
    a.seen_port = seen.port;
    return encode_registered(nonce, a);
}

std::vector<uint8_t> MasterProtocol::refused(uint32_t nonce, re::lobby::Refuse why) {
    switch (why) {
        case re::lobby::Refuse::Full:
            return encode_master_refused(nonce, MasterRefuse::Full);
        case re::lobby::Refuse::PerAddress:
            return encode_master_refused(nonce, MasterRefuse::PerAddress);
        case re::lobby::Refuse::Version:
            return encode_master_refused(nonce, MasterRefuse::Version);
        case re::lobby::Refuse::BadRequest:
            break;
    }
    return encode_master_refused(nonce, MasterRefuse::BadRequest);
}

std::vector<uint8_t> MasterProtocol::listing(uint32_t nonce, uint16_t page, uint16_t pages, uint16_t total,
                                             const std::vector<re::lobby::Listed<MasterProtocol>>& entries) {
    ListingMsg m;
    m.total = total;
    m.pages = pages;
    m.page = page;
    for (const auto& l : entries) {
        const MasterSession& s = *l.session;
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
        e.age_seconds = l.age_seconds;
        e.name = s.info.name;
        m.entries.push_back(e);
    }
    return encode_listing(nonce, m);
}

bool MasterProtocol::health_reply(const uint8_t* data, size_t n, uint32_t nonce) {
    PacketReader r(data, n);
    MasterHeader h;
    return read_master_header(r, &h) && h.type == MasterMsg::Listing && h.nonce == nonce;
}

void MasterProtocol::describe(const RegisterMsg& info, std::vector<re::lobby::HostField>* fields) {
    fields->push_back(re::lobby::HostField::Text("name", info.name));
    fields->push_back(re::lobby::HostField::Text("campaign", info.campaign == 0 ? "base" : "underworld"));
    fields->push_back(re::lobby::HostField::Number("difficulty", info.difficulty));
    fields->push_back(re::lobby::HostField::Number("players", info.players));
    fields->push_back(re::lobby::HostField::Number("max_players", info.max_players));
}

}  // namespace sacred::net

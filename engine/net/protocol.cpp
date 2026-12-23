#include "net/protocol.h"

#include <cmath>
#include <cstring>

namespace sacred::net {
namespace {

const uint8_t kGameMagic[4] = {'R', 'S', 'G', 'N'};
const uint8_t kMasterMagic[4] = {'R', 'S', 'G', 'M'};
constexpr double kPi = 3.14159265358979323846;

void write_session(PacketWriter& w, const SessionSettings& s) {
    w.str(s.name, kMaxSessionNameBytes);
    w.u8(uint8_t(s.max_players));
    w.u8(s.underworld ? 1 : 0);
    w.u8(uint8_t(s.difficulty));
    w.u8(uint8_t(s.world_class));
}

bool read_session(PacketReader& r, SessionSettings* s) {
    s->name = clean_text(r.str(kMaxSessionNameBytes), kMaxSessionNameBytes);
    s->max_players = r.u8();
    s->underworld = r.u8() != 0;
    s->difficulty = r.u8();
    s->world_class = r.u8();
    return r.ok() && s->max_players >= 1 && s->max_players <= kMaxPlayersLimit;
}

}  // namespace

const char* msg_type_name(MsgType t) {
    switch (t) {
        case MsgType::Hello:
            return "Hello";
        case MsgType::Welcome:
            return "Welcome";
        case MsgType::Refuse:
            return "Refuse";
        case MsgType::Ack:
            return "Ack";
        case MsgType::Ping:
            return "Ping";
        case MsgType::Pong:
            return "Pong";
        case MsgType::Disconnect:
            return "Disconnect";
        case MsgType::Punch:
            return "Punch";
        case MsgType::PlayerJoined:
            return "PlayerJoined";
        case MsgType::PlayerLeft:
            return "PlayerLeft";
        case MsgType::PlayerStates:
            return "PlayerStates";
        case MsgType::OwnState:
            return "OwnState";
        case MsgType::Chat:
            return "Chat";
        case MsgType::HeroLook:
            return "HeroLook";
        case MsgType::App:
            return "App";
    }
    return "?";
}

const char* refuse_reason_text(RefuseReason r) {
    switch (r) {
        case RefuseReason::Full:
            return "Sitzung voll";
        case RefuseReason::Version:
            return "anderer Engine-Stand";
        case RefuseReason::Mods:
            return "andere Mods";
        case RefuseReason::Closed:
            return "Sitzung geschlossen";
        case RefuseReason::Banned:
            return "abgewiesen";
    }
    return "abgewiesen";
}

const char* leave_reason_text(LeaveReason r) {
    switch (r) {
        case LeaveReason::Quit:
            return "hat das Spiel verlassen";
        case LeaveReason::Timeout:
            return "Zeitüberschreitung";
        case LeaveReason::Kicked:
            return "entfernt";
        case LeaveReason::HostClosed:
            return "Host hat die Sitzung beendet";
    }
    return "weg";
}

void write_header(PacketWriter& w, const PacketHeader& h) {
    w.bytes(kGameMagic, 4);
    w.u16(kProtocolVersion);
    w.u8(uint8_t(h.type));
    w.u8(h.flags);
    w.u32(h.session);
    w.u16(h.seq);
    w.u16(h.ack);
}

bool read_header(PacketReader& r, PacketHeader* h) {
    uint8_t magic[4] = {};
    if (!r.bytes(magic, 4) || std::memcmp(magic, kGameMagic, 4) != 0) return false;
    if (r.u16() != kProtocolVersion) return false;
    h->type = MsgType(r.u8());
    h->flags = r.u8();
    h->session = r.u32();
    h->seq = r.u16();
    h->ack = r.u16();
    return r.ok();
}

bool is_game_packet(const uint8_t* p, size_t n) {
    return n >= kHeaderSize && std::memcmp(p, kGameMagic, 4) == 0;
}
bool is_master_packet(const uint8_t* p, size_t n) {
    return n >= kMasterHeaderSize && std::memcmp(p, kMasterMagic, 4) == 0;
}

std::vector<uint8_t> build_packet(const PacketHeader& h, const std::vector<uint8_t>& body) {
    PacketWriter w;
    write_header(w, h);
    w.bytes(body.data(), body.size());
    return std::move(w.data());
}

std::vector<uint8_t> encode_hello(const HelloMsg& m) {
    PacketWriter w;
    w.u32(m.nonce);
    w.u32(m.engine_version);
    w.u32(m.mod_hash);
    w.u32(m.rejoin_token);
    w.u8(m.hero_class);
    w.str(m.name, kMaxNameBytes);
    return std::move(w.data());
}

bool decode_hello(PacketReader& r, HelloMsg* m) {
    m->nonce = r.u32();
    m->engine_version = r.u32();
    m->mod_hash = r.u32();
    m->rejoin_token = r.u32();
    m->hero_class = r.u8();
    m->name = clean_text(r.str(kMaxNameBytes), kMaxNameBytes);
    return r.ok() && m->nonce != 0;
}

std::vector<uint8_t> encode_welcome(const WelcomeMsg& m) {
    PacketWriter w;
    w.u32(m.nonce);
    w.u8(m.player_id);
    w.u32(m.rejoin_token);
    write_session(w, m.session);
    return std::move(w.data());
}

bool decode_welcome(PacketReader& r, WelcomeMsg* m) {
    m->nonce = r.u32();
    m->player_id = r.u8();
    m->rejoin_token = r.u32();
    return read_session(r, &m->session) && m->player_id < kMaxPlayersLimit;
}

std::vector<uint8_t> encode_refuse(const RefuseMsg& m) {
    PacketWriter w;
    w.u32(m.nonce);
    w.u8(uint8_t(m.reason));
    return std::move(w.data());
}

bool decode_refuse(PacketReader& r, RefuseMsg* m) {
    m->nonce = r.u32();
    m->reason = RefuseReason(r.u8());
    return r.ok();
}

std::vector<uint8_t> encode_player_info(const PlayerInfoMsg& m) {
    PacketWriter w;
    w.u8(m.id);
    w.u8(m.hero_class);
    w.str(m.name, kMaxNameBytes);
    return std::move(w.data());
}

bool decode_player_info(PacketReader& r, PlayerInfoMsg* m) {
    m->id = r.u8();
    m->hero_class = r.u8();
    m->name = clean_text(r.str(kMaxNameBytes), kMaxNameBytes);
    return r.ok() && m->id < kMaxPlayersLimit;
}

void write_hero_state(PacketWriter& w, const HeroNetState& s) {
    w.f32(s.x);
    w.f32(s.y);
    w.i8(s.floor);
    w.u8(s.gait);
    w.u16(s.heading);
    w.u8(s.form);
    w.u8(uint8_t(s.change));
    w.u16(s.change_ms);
    w.u16(s.change_ms_len);
}

bool read_hero_state(PacketReader& r, HeroNetState* s) {
    s->x = r.f32();
    s->y = r.f32();
    s->floor = r.i8();
    s->gait = r.u8();
    s->heading = r.u16();
    s->form = r.u8();
    const uint8_t change = r.u8();
    s->change_ms = r.u16();
    s->change_ms_len = r.u16();
    if (change > uint8_t(FormChange::RanOut)) return false;
    s->change = FormChange(change);
    return r.ok();
}

bool hero_state_sane(const HeroNetState& s) {
    // Die Welt hat 6.400 Zellen je Achse zu 53,67 Einheiten (game/coords.h): rund 343.000 Einheiten.
    const float lim = 400000.0f;
    if (!std::isfinite(s.x) || !std::isfinite(s.y)) return false;
    if (s.x < -1000.0f || s.y < -1000.0f || s.x > lim || s.y > lim) return false;
    if (s.floor < 0 || s.floor > 15) return false;
    return s.gait <= 3;
}

std::vector<uint8_t> encode_player_states(uint32_t time_ms, const std::vector<PlayerStateEntry>& list) {
    PacketWriter w;
    w.u32(time_ms);
    const size_t n = list.size() > size_t(kMaxPlayersLimit) ? size_t(kMaxPlayersLimit) : list.size();
    w.u8(uint8_t(n));
    for (size_t i = 0; i < n; ++i) {
        w.u8(list[i].id);
        write_hero_state(w, list[i].state);
    }
    return std::move(w.data());
}

bool decode_player_states(PacketReader& r, uint32_t* time_ms, std::vector<PlayerStateEntry>* list) {
    *time_ms = r.u32();
    const size_t n = r.u8();
    if (!r.ok() || n > size_t(kMaxPlayersLimit)) return false;
    list->clear();
    for (size_t i = 0; i < n; ++i) {
        PlayerStateEntry e;
        e.id = r.u8();
        if (!read_hero_state(r, &e.state)) return false;
        list->push_back(e);
    }
    return r.ok();
}

std::vector<uint8_t> encode_own_state(uint32_t time_ms, const HeroNetState& s) {
    PacketWriter w;
    w.u32(time_ms);
    write_hero_state(w, s);
    return std::move(w.data());
}

bool decode_own_state(PacketReader& r, uint32_t* time_ms, HeroNetState* s) {
    *time_ms = r.u32();
    return read_hero_state(r, s);
}

std::vector<uint8_t> encode_hero_look(const HeroLookMsg& m) {
    PacketWriter w;
    w.u8(m.id);
    for (const uint32_t type : m.look.worn) w.u32(type);
    return std::move(w.data());
}

bool decode_hero_look(PacketReader& r, HeroLookMsg* m) {
    m->id = r.u8();
    for (uint32_t& type : m->look.worn) type = r.u32();
    return r.ok() && m->id < kMaxPlayersLimit;
}

std::vector<uint8_t> encode_chat(const ChatMsg& m) {
    PacketWriter w;
    w.u8(m.from);
    w.str(m.text, kMaxChatBytes);
    return std::move(w.data());
}

bool decode_chat(PacketReader& r, ChatMsg* m) {
    m->from = r.u8();
    m->text = clean_text(r.str(kMaxChatBytes), kMaxChatBytes);
    return r.ok() && !m->text.empty();
}

uint16_t heading_from_dir(double dx, double dy) {
    double a = std::atan2(dy, dx);
    if (a < 0) a += 2 * kPi;
    const long v = std::lround(a / (2 * kPi) * 65536.0);
    return uint16_t(v & 0xffff);
}

void dir_from_heading(uint16_t heading, double* dx, double* dy) {
    const double a = double(heading) / 65536.0 * 2 * kPi;
    *dx = std::cos(a);
    *dy = std::sin(a);
}

uint32_t mod_list_hash(const std::vector<std::string>& mods) {
    if (mods.empty()) return 0;
    uint32_t h = 2166136261u;
    for (const std::string& m : mods) {
        // Groß/klein egal (Windows-Ordner), Trenner zwischen den Namen.
        for (char c : m) {
            const char l = (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
            h = fnv1a(&l, 1, h);
        }
        const char sep = '\n';
        h = fnv1a(&sep, 1, h);
    }
    return h ? h : 1;
}

// --- Master ---

const char* master_msg_name(MasterMsg m) {
    switch (m) {
        case MasterMsg::Register:
            return "Register";
        case MasterMsg::Registered:
            return "Registered";
        case MasterMsg::Unregister:
            return "Unregister";
        case MasterMsg::List:
            return "List";
        case MasterMsg::Listing:
            return "Listing";
        case MasterMsg::Join:
            return "Join";
        case MasterMsg::JoinInfo:
            return "JoinInfo";
        case MasterMsg::Introduce:
            return "Introduce";
        case MasterMsg::Refused:
            return "Refused";
    }
    return "?";
}

const char* master_refuse_text(MasterRefuse r) {
    switch (r) {
        case MasterRefuse::RateLimited:
            return "zu viele Anfragen";
        case MasterRefuse::Full:
            return "Master-Server voll";
        case MasterRefuse::PerAddress:
            return "zu viele Sitzungen von dieser Adresse";
        case MasterRefuse::Version:
            return "anderer Protokollstand";
        case MasterRefuse::BadRequest:
            return "fehlerhafte Anfrage";
    }
    return "abgelehnt";
}

void write_master_header(PacketWriter& w, const MasterHeader& h) {
    w.bytes(kMasterMagic, 4);
    w.u16(kProtocolVersion);
    w.u8(uint8_t(h.type));
    w.u8(0);
    w.u32(h.nonce);
}

bool read_master_header(PacketReader& r, MasterHeader* h) {
    uint8_t magic[4] = {};
    if (!r.bytes(magic, 4) || std::memcmp(magic, kMasterMagic, 4) != 0) return false;
    if (r.u16() != kProtocolVersion) return false;
    h->type = MasterMsg(r.u8());
    r.u8();
    h->nonce = r.u32();
    return r.ok();
}

namespace {
PacketWriter master_packet(MasterMsg type, uint32_t nonce) {
    PacketWriter w;
    MasterHeader h;
    h.type = type;
    h.nonce = nonce;
    write_master_header(w, h);
    return w;
}
}  // namespace

std::vector<uint8_t> encode_register(uint32_t nonce, const RegisterMsg& m) {
    PacketWriter w = master_packet(MasterMsg::Register, nonce);
    w.u64(m.key);
    w.u8(m.players);
    w.u8(m.max_players);
    w.u8(m.campaign);
    w.u8(m.difficulty);
    w.u8(m.world_class);
    w.u8(0);
    w.u32(m.engine_version);
    w.u32(m.mod_hash);
    w.str(m.name, kMaxSessionNameBytes);
    return std::move(w.data());
}

bool decode_register(PacketReader& r, RegisterMsg* m) {
    m->key = r.u64();
    m->players = r.u8();
    m->max_players = r.u8();
    m->campaign = r.u8();
    m->difficulty = r.u8();
    m->world_class = r.u8();
    r.u8();
    m->engine_version = r.u32();
    m->mod_hash = r.u32();
    m->name = clean_text(r.str(kMaxSessionNameBytes), kMaxSessionNameBytes);
    return r.ok() && m->key != 0 && m->max_players >= 1 && m->max_players <= kMaxPlayersLimit &&
           m->players <= m->max_players && m->campaign <= 1 && m->difficulty < 8;
}

std::vector<uint8_t> encode_registered(uint32_t nonce, const RegisteredMsg& m) {
    PacketWriter w = master_packet(MasterMsg::Registered, nonce);
    w.u32(m.id);
    w.u16(m.refresh_seconds);
    w.u32(m.seen_ip);
    w.u16(m.seen_port);
    return std::move(w.data());
}

bool decode_registered(PacketReader& r, RegisteredMsg* m) {
    m->id = r.u32();
    m->refresh_seconds = r.u16();
    m->seen_ip = r.u32();
    m->seen_port = r.u16();
    return r.ok();
}

std::vector<uint8_t> encode_unregister(uint32_t nonce, uint64_t key) {
    PacketWriter w = master_packet(MasterMsg::Unregister, nonce);
    w.u64(key);
    return std::move(w.data());
}

std::vector<uint8_t> encode_list(uint32_t nonce, uint16_t page) {
    PacketWriter w = master_packet(MasterMsg::List, nonce);
    w.u16(page);
    w.pad_to(kListRequestBytes);
    return std::move(w.data());
}

std::vector<uint8_t> encode_listing(uint32_t nonce, const ListingMsg& m) {
    PacketWriter w = master_packet(MasterMsg::Listing, nonce);
    w.u16(m.page);
    w.u16(m.pages);
    w.u16(m.total);
    const size_t n = m.entries.size() > size_t(kListPageSize) ? size_t(kListPageSize) : m.entries.size();
    w.u8(uint8_t(n));
    for (size_t i = 0; i < n; ++i) {
        const ListingEntry& e = m.entries[i];
        w.u32(e.id);
        w.u32(e.ip);
        w.u16(e.port);
        w.u8(e.players);
        w.u8(e.max_players);
        w.u8(e.campaign);
        w.u8(e.difficulty);
        w.u8(e.world_class);
        w.u8(0);
        w.u32(e.engine_version);
        w.u32(e.mod_hash);
        w.u16(e.age_seconds);
        w.str(e.name, kMaxSessionNameBytes);
    }
    return std::move(w.data());
}

bool decode_listing(PacketReader& r, ListingMsg* m) {
    m->page = r.u16();
    m->pages = r.u16();
    m->total = r.u16();
    const size_t n = r.u8();
    if (!r.ok() || n > size_t(kListPageSize)) return false;
    m->entries.clear();
    for (size_t i = 0; i < n; ++i) {
        ListingEntry e;
        e.id = r.u32();
        e.ip = r.u32();
        e.port = r.u16();
        e.players = r.u8();
        e.max_players = r.u8();
        e.campaign = r.u8();
        e.difficulty = r.u8();
        e.world_class = r.u8();
        r.u8();
        e.engine_version = r.u32();
        e.mod_hash = r.u32();
        e.age_seconds = r.u16();
        e.name = clean_text(r.str(kMaxSessionNameBytes), kMaxSessionNameBytes);
        if (!r.ok()) return false;
        m->entries.push_back(e);
    }
    return r.ok();
}

std::vector<uint8_t> encode_join(uint32_t nonce, uint32_t id) {
    PacketWriter w = master_packet(MasterMsg::Join, nonce);
    w.u32(id);
    w.pad_to(32);
    return std::move(w.data());
}

std::vector<uint8_t> encode_address_msg(MasterMsg type, uint32_t nonce, uint32_t id, uint32_t ip, uint16_t port) {
    PacketWriter w = master_packet(type, nonce);
    w.u32(id);
    w.u32(ip);
    w.u16(port);
    return std::move(w.data());
}

bool decode_address_msg(PacketReader& r, uint32_t* id, uint32_t* ip, uint16_t* port) {
    *id = r.u32();
    *ip = r.u32();
    *port = r.u16();
    return r.ok();
}

std::vector<uint8_t> encode_master_refused(uint32_t nonce, MasterRefuse reason) {
    PacketWriter w = master_packet(MasterMsg::Refused, nonce);
    w.u8(uint8_t(reason));
    return std::move(w.data());
}

}  // namespace sacred::net

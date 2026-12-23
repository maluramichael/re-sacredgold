#pragma once
// Eigenes Netzprotokoll zwischen Engines von re-sacredgold (Paket net, Pakettabelle in docs/module-net.md). Nicht
// kompatibel mit dem Original (tincat2.dll, Lobby von Ascaron): das ist kein Ziel.
//
// Zwei Protokolle teilen sich einen UDP-Port, unterschieden an den ersten vier Bytes:
//   "RSGN"  Spiel zwischen Host und Spielern (Kopf 16 Byte, siehe PacketHeader),
//   "RSGM"  Master-Server (Kopf 12 Byte, siehe MasterHeader).
// Alle Zahlen little-endian, Datagramme höchstens kMaxDatagram Byte (passt ohne Zerlegung durch VPN-Tunnel).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "net/wire.h"

namespace sacred::net {

constexpr uint16_t kProtocolVersion = 1;
// Stand der Spielregeln im Netz: muss bei Host und Spieler gleich sein (Spieler mit anderem Stand werden
// abgewiesen). Erhöhen, sobald sich übertragene Werte oder die Welt-Erzeugung ändern.
constexpr uint32_t kEngineNetVersion = 5;
constexpr uint16_t kDefaultGamePort = 26180;
constexpr uint16_t kDefaultMasterPort = 26181;
constexpr size_t kMaxDatagram = 1200;
constexpr int kDefaultMaxPlayers = 4;
// Das Original kennt Spieler 1 bis 16 (OpenSacred docs/re/fight.md, Teambonus "the players 1 to 16 of that team").
constexpr int kMaxPlayersLimit = 16;
constexpr size_t kMaxNameBytes = 24;  // Spielername
constexpr size_t kMaxSessionNameBytes = 32;
constexpr size_t kMaxChatBytes = 120;

// --- Spielprotokoll "RSGN" ---

enum class MsgType : uint8_t {
    Hello = 1,    // Spieler -> Host: beitreten (wiederholt, bis Welcome oder Refuse kommt)
    Welcome = 2,  // Host -> Spieler: angenommen, Spielernummer, Sitzung
    Refuse = 3,   // Host -> Spieler: abgewiesen (Grund)
    Ack = 4,      // nur Bestätigung (leer)
    Ping = 5,     // Lebenszeichen und Laufzeit; Host beantwortet auch Pings ohne Sitzung (Spielsuche)
    Pong = 6,
    Disconnect = 7,     // Verbindung beenden (Grund), dreimal geschickt
    Punch = 8,          // öffnet NAT-Zuordnungen, wird beim Empfang verworfen
    PlayerJoined = 16,  // zuverlässig: Spieler (Nummer, Klasse, Name)
    PlayerLeft = 17,    // zuverlässig: Spieler weg (Nummer, Grund)
    PlayerStates = 18,  // Host -> Spieler, unzuverlässig: Lagen aller anderen Helden
    OwnState = 19,      // Spieler -> Host, unzuverlässig: Lage des eigenen Helden
    Chat = 20,          // zuverlässig: Chatzeile
    HeroLook = 21,      // reliable: what a hero wears, on every change and to everyone who joins
    App = 32,           // Daten der Anwendung (coop/net_world.h); die Netzschicht liest sie nicht
};
const char* msg_type_name(MsgType t);

constexpr uint8_t kFlagReliable = 1;
constexpr size_t kHeaderSize = 16;

// Kopf jedes Spielpakets:
//   +0 "RSGN", +4 u16 Version, +6 u8 Typ, +7 u8 Marken (Bit 0 zuverlässig), +8 u32 Sitzung (0 vor Welcome),
//   +12 u16 Nummer (zuverlässig: laufende Nummer der zuverlässigen Nachricht, sonst laufende Nummer der
//   unzuverlässigen), +14 u16 Bestätigung (höchste lückenlos empfangene zuverlässige Nummer der Gegenseite).
struct PacketHeader {
    MsgType type = MsgType::Ack;
    uint8_t flags = 0;
    uint32_t session = 0;
    uint16_t seq = 0;
    uint16_t ack = 0;
    bool reliable() const { return (flags & kFlagReliable) != 0; }
};
void write_header(PacketWriter& w, const PacketHeader& h);
// false bei falscher Kennung, Version oder zu kurzem Paket.
bool read_header(PacketReader& r, PacketHeader* h);
// Erste vier Bytes: Spiel- oder Master-Paket?
bool is_game_packet(const uint8_t* p, size_t n);
bool is_master_packet(const uint8_t* p, size_t n);

// Abstand zweier 16-Bit-Nummern mit Überlauf: > 0, wenn a nach b kommt.
inline int seq_diff(uint16_t a, uint16_t b) {
    return int(int16_t(uint16_t(a - b)));
}

enum class RefuseReason : uint8_t { Full = 1, Version = 2, Mods = 3, Closed = 4, Banned = 5 };
const char* refuse_reason_text(RefuseReason r);
enum class LeaveReason : uint8_t { Quit = 1, Timeout = 2, Kicked = 3, HostClosed = 4 };
const char* leave_reason_text(LeaveReason r);

// Sitzung, wie der Host sie anlegt (Sitzung erstellen) und dem Master meldet.
struct SessionSettings {
    std::string name = "Sacred";
    int max_players = kDefaultMaxPlayers;  // mit dem Host
    bool underworld = false;               // Feldzug: Ancaria oder Unterwelt
    int difficulty = 0;                    // 0 Bronze, 1 Silber, ...
    uint32_t world_class = 1;              // Klasse des Hosts: ihr Skriptbaum setzt Startpunkt und Welt
};

struct HelloMsg {
    uint32_t nonce = 0;  // zufällig je Beitritt, Welcome trägt sie zurück
    uint32_t engine_version = kEngineNetVersion;
    uint32_t mod_hash = 0;
    uint32_t rejoin_token = 0;  // 0 beim ersten Mal, sonst aus Welcome (Wiederverbinden)
    uint8_t hero_class = 1;
    std::string name;
};
struct WelcomeMsg {
    uint32_t nonce = 0;
    uint8_t player_id = 0;
    uint32_t rejoin_token = 0;
    SessionSettings session;
};
struct RefuseMsg {
    uint32_t nonce = 0;
    RefuseReason reason = RefuseReason::Full;
};
struct PlayerInfoMsg {
    uint8_t id = 0;
    uint8_t hero_class = 1;
    std::string name;
};
// Lage eines Helden: Welteinheiten, Ebene, Gangart (0 Stehen, 2 Laufen wie game::Gait), Richtung als Winkel
// (0..65535 = 0..360 Grad im Raster).
// form is the present creature type of a hero who can change it (Vampiress: 6 by day, 7 at night), 0 for the class.
// change says which change of form runs or has just happened, change_ms how long ago it began, change_ms_len how long
// its motion takes: the others show the motion and its effect from these.
enum class FormChange : uint8_t { None = 0, ToNight = 1, ToDay = 2, RanOut = 3 };
struct HeroNetState {
    float x = 0, y = 0;
    int8_t floor = 0;
    uint8_t gait = 0;
    uint16_t heading = 0;
    uint8_t form = 0;
    FormChange change = FormChange::None;
    uint16_t change_ms = 0;
    uint16_t change_ms_len = 0;
};
// Item types in the equipment slots of a hero (rules::EquipSlot), 0 empty.
constexpr size_t kLookSlots = 19;
struct HeroLook {
    std::array<uint32_t, kLookSlots> worn{};
    bool operator==(const HeroLook& o) const { return worn == o.worn; }
    bool operator!=(const HeroLook& o) const { return worn != o.worn; }
};
struct HeroLookMsg {
    uint8_t id = 0;  // set by the host when passing it on
    HeroLook look;
};
struct PlayerStateEntry {
    uint8_t id = 0;
    HeroNetState state;
};
struct ChatMsg {
    uint8_t from = 0;  // Spielernummer (der Host setzt sie beim Weiterreichen)
    std::string text;
};

std::vector<uint8_t> encode_hello(const HelloMsg& m);
bool decode_hello(PacketReader& r, HelloMsg* m);
std::vector<uint8_t> encode_welcome(const WelcomeMsg& m);
bool decode_welcome(PacketReader& r, WelcomeMsg* m);
std::vector<uint8_t> encode_refuse(const RefuseMsg& m);
bool decode_refuse(PacketReader& r, RefuseMsg* m);
std::vector<uint8_t> encode_player_info(const PlayerInfoMsg& m);
bool decode_player_info(PacketReader& r, PlayerInfoMsg* m);
void write_hero_state(PacketWriter& w, const HeroNetState& s);
bool read_hero_state(PacketReader& r, HeroNetState* s);
// time_ms: Uhr des Absenders (für die Glättung).
std::vector<uint8_t> encode_player_states(uint32_t time_ms, const std::vector<PlayerStateEntry>& list);
bool decode_player_states(PacketReader& r, uint32_t* time_ms, std::vector<PlayerStateEntry>* list);
std::vector<uint8_t> encode_own_state(uint32_t time_ms, const HeroNetState& s);
bool decode_own_state(PacketReader& r, uint32_t* time_ms, HeroNetState* s);
std::vector<uint8_t> encode_hero_look(const HeroLookMsg& m);
bool decode_hero_look(PacketReader& r, HeroLookMsg* m);
std::vector<uint8_t> encode_chat(const ChatMsg& m);
bool decode_chat(PacketReader& r, ChatMsg* m);
// Prüft eine Lage auf Unsinn (NaN, unendlich, weit außerhalb der Welt).
bool hero_state_sane(const HeroNetState& s);

// Ganzes Paket aus Kopf und Rumpf.
std::vector<uint8_t> build_packet(const PacketHeader& h, const std::vector<uint8_t>& body);

// Richtung im Raster <-> Winkel.
uint16_t heading_from_dir(double dx, double dy);
void dir_from_heading(uint16_t heading, double* dx, double* dy);

// Prüfsumme der Mod-Liste (Namen in Ladereihenfolge); 0 ohne Mods.
uint32_t mod_list_hash(const std::vector<std::string>& mods);

// --- Master-Protokoll "RSGM" ---

enum class MasterMsg : uint8_t {
    Register = 1,    // Host -> Master: Sitzung anmelden oder auffrischen (Lebenszeichen)
    Registered = 2,  // Master -> Host: Kennung, Takt, Adresse wie der Master sie sieht
    Unregister = 3,  // Host -> Master: Sitzung beendet
    List = 4,        // Spieler -> Master: Liste, Seite n (auf kListRequestBytes aufgefüllt)
    Listing = 5,     // Master -> Spieler: eine Seite der Liste
    Join = 6,        // Spieler -> Master: will Sitzung n beitreten (Vermittlung fürs Lochstanzen)
    JoinInfo = 7,    // Master -> Spieler: Adresse des Hosts
    Introduce = 8,   // Master -> Host: Adresse des Spielers, Host schickt ihm Punch
    Refused = 9,     // Master -> Absender: abgelehnt (Grund)
};
const char* master_msg_name(MasterMsg m);

constexpr size_t kMasterHeaderSize = 12;
// Liste-Anfragen sind mindestens so groß: die Antwort (bis kListPageSize Einträge) ist dann höchstens etwa viermal
// so groß wie die Anfrage, ein Angreifer mit gefälschtem Absender gewinnt wenig (docs/module-net.md "Sicherheit").
constexpr size_t kListRequestBytes = 128;
constexpr int kListPageSize = 8;

enum class MasterRefuse : uint8_t { RateLimited = 1, Full = 2, PerAddress = 3, Version = 4, BadRequest = 5 };
const char* master_refuse_text(MasterRefuse r);

// Kopf: +0 "RSGM", +4 u16 Version, +6 u8 Typ, +7 u8 0, +8 u32 Anfragenummer (zurück in der Antwort).
struct MasterHeader {
    MasterMsg type = MasterMsg::List;
    uint32_t nonce = 0;
};
void write_master_header(PacketWriter& w, const MasterHeader& h);
bool read_master_header(PacketReader& r, MasterHeader* h);

struct RegisterMsg {
    uint64_t key = 0;  // zufällig je Sitzung, nur Host und Master kennen ihn
    uint8_t players = 1, max_players = kDefaultMaxPlayers;
    uint8_t campaign = 0;  // 0 Ancaria, 1 Unterwelt
    uint8_t difficulty = 0;
    uint8_t world_class = 1;
    uint32_t engine_version = kEngineNetVersion;
    uint32_t mod_hash = 0;
    std::string name;
};
struct RegisteredMsg {
    uint32_t id = 0;
    uint16_t refresh_seconds = 10;
    uint32_t seen_ip = 0;  // Adresse des Hosts, wie der Master sie sieht
    uint16_t seen_port = 0;
};
// Eintrag der Liste.
struct ListingEntry {
    uint32_t id = 0;
    uint32_t ip = 0;
    uint16_t port = 0;
    uint8_t players = 0, max_players = 0, campaign = 0, difficulty = 0, world_class = 1;
    uint32_t engine_version = 0;
    uint32_t mod_hash = 0;
    uint16_t age_seconds = 0;
    std::string name;
};
struct ListingMsg {
    uint16_t page = 0, pages = 0;
    uint16_t total = 0;
    std::vector<ListingEntry> entries;
};

std::vector<uint8_t> encode_register(uint32_t nonce, const RegisterMsg& m);
bool decode_register(PacketReader& r, RegisterMsg* m);
std::vector<uint8_t> encode_registered(uint32_t nonce, const RegisteredMsg& m);
bool decode_registered(PacketReader& r, RegisteredMsg* m);
std::vector<uint8_t> encode_unregister(uint32_t nonce, uint64_t key);
std::vector<uint8_t> encode_list(uint32_t nonce, uint16_t page);
std::vector<uint8_t> encode_listing(uint32_t nonce, const ListingMsg& m);
bool decode_listing(PacketReader& r, ListingMsg* m);
std::vector<uint8_t> encode_join(uint32_t nonce, uint32_t id);
// JoinInfo und Introduce: Kennung und eine Adresse (ip 0: unbekannt).
std::vector<uint8_t> encode_address_msg(MasterMsg type, uint32_t nonce, uint32_t id, uint32_t ip, uint16_t port);
bool decode_address_msg(PacketReader& r, uint32_t* id, uint32_t* ip, uint16_t* port);
std::vector<uint8_t> encode_master_refused(uint32_t nonce, MasterRefuse reason);

}  // namespace sacred::net

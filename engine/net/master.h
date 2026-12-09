#pragma once
// Master-Server von re-sacredgold (Paket net, Programm master_server/): hier steht nur das Protokoll des Spiels,
// MasterProtocol. Sitzungen anmelden und auffrischen, Ablauf nach Zeit, Liste in Seiten, Vermittlung beim Beitreten
// (Lochstanzen) und der Schutz gegen Missbrauch (Eimer je Adresse, Höchstzahlen, Schlüssel- und Adressprüfung) liegen
// im gemeinsamen Lobby-Kern, common/include/re/lobby.h (HANDBUCH.md Abschnitt 40, docs/module-net.md "Sicherheit").
// MasterRegistry::handle() bekommt ein Datagramm mit Absender und gibt die Antworten zurück; so prüft
// tests/test_net.cpp alles ohne Socket. Baut ohne Windows-Header auch unter Linux.
//
// Paketgrenzen des Protokolls: Datagramme über kMaxDatagram, mit falscher Kennung, falscher Version oder kaputtem
// Inhalt werden verworfen; Liste-Anfragen müssen kListRequestBytes groß sein, eine Antwortseite hat höchstens
// kListPageSize Einträge; Namen kürzt decode_register auf 32 Byte und befreit sie von Steuerzeichen.
#include <cstdint>
#include <vector>

#include "net/protocol.h"
#include "net/udp_socket.h"
#include "re/lobby.h"

namespace re::lobby {
struct HostField;  // re/lobby_server.h, nur die Definition kennt master.cpp
}

namespace sacred::net {

struct MasterProtocol {
    using Address = NetAddress;
    using Datagram = ::sacred::net::Datagram;
    using Info = RegisterMsg;
    static constexpr size_t kMaxDatagram = ::sacred::net::kMaxDatagram;
    static constexpr size_t kPageSize = size_t(kListPageSize);
    static bool accepts(const uint8_t* data, size_t n) { return is_master_packet(data, n); }
    static re::lobby::Parsed<Info> parse(const uint8_t* data, size_t n);
    static std::vector<uint8_t> registered(uint32_t nonce, uint32_t id, uint16_t refresh, const Address& seen);
    static std::vector<uint8_t> refused(uint32_t nonce, re::lobby::Refuse why);
    static std::vector<uint8_t> listing(uint32_t nonce, uint16_t page, uint16_t pages, uint16_t total,
                                        const std::vector<re::lobby::Listed<MasterProtocol>>& entries);
    static std::vector<uint8_t> join_info(uint32_t nonce, uint32_t id, const Address* host) {
        return encode_address_msg(MasterMsg::JoinInfo, nonce, id, host ? host->ip : 0, host ? host->port : 0);
    }
    static std::vector<uint8_t> introduce(uint32_t id, const Address& player) {
        return encode_address_msg(MasterMsg::Introduce, 0, id, player.ip, player.port);
    }
    static std::vector<uint8_t> health_request(uint32_t nonce) { return encode_list(nonce, 0); }
    static bool health_reply(const uint8_t* data, size_t n, uint32_t nonce);
    // Felder eines Hosts für GET /hosts (HTTP-Port des Kerns, HANDBUCH.md Abschnitt 40): nur Öffentliches, nie
    // Adressen.
    static void describe(const Info& info, std::vector<re::lobby::HostField>* fields);
};

// Namen, unter denen Tests und Aufrufer das Protokoll bisher kennen.
using MasterConfig = re::lobby::Config;
using MasterStats = re::lobby::Stats;
using MasterSession = re::lobby::Session<MasterProtocol>;
using RateLimiter = re::lobby::RateLimiter;
using MasterRegistry = re::lobby::Registry<MasterProtocol>;

}  // namespace sacred::net

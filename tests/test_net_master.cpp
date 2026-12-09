// Master-Server: was GET /hosts des Lobby-Kerns von einem Host zeigt (net/master.h, HANDBUCH 40).
#include <string>
#include <vector>

#include "check.h"
#include "net/master.h"
#include "net/protocol.h"
#include "re/lobby_server.h"

using namespace sacred::net;
using sacred::test::check;

// GET /hosts des Lobby-Kerns (HANDBUCH 40): was ein Host öffentlich zeigt, nie eine Adresse.
SACRED_TEST(net_master_describe) {
    RegisterMsg info;
    info.name = "Ancaria";
    info.campaign = 1;
    info.difficulty = 2;
    info.players = 2;
    info.max_players = 4;
    std::vector<re::lobby::HostField> fields;
    MasterProtocol::describe(info, &fields);
    check(fields.size() == 5, "fünf Felder: Name, Kampagne, Schwierigkeit, Spieler, Höchstzahl");
    check(fields[0].name == "name" && fields[0].text == "Ancaria", "der Name des Spiels");
    check(fields[1].text == "underworld", "die Kampagne als Wort");
    check(fields[3].is_number && fields[3].number == 2 && fields[4].number == 4, "Spielerzahl und Höchstzahl");
    for (const re::lobby::HostField& f : fields)
        check(f.name.find("ip") == std::string::npos && f.name.find("port") == std::string::npos,
              "kein Feld trägt eine Adresse");
}

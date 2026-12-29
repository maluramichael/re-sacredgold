// re-sacredgold-master: Master-Server für die Spielsuche von re-sacredgold (docs/module-net.md "Master-Server").
// Hosts melden ihre Sitzungen an und frischen sie alle 10 s auf, Spieler fragen die Liste ab und lassen sich beim
// Beitreten vermitteln (Lochstanzen). Das Protokoll des Spiels steht in engine/net/master.{h,cpp} (MasterProtocol),
// Registry, Optionen, Umgebung, -health und -help im gemeinsamen Lobby-Kern (anvil, HANDBUCH.md Abschnitt 40);
// dies ist nur der Einstieg. Baut unter Windows mit dem Projekt (tools/build.py) und unter Linux allein
// (master_server/CMakeLists.txt oder master_server/Makefile), ohne Windows-Header und ohne Fremdbibliotheken.
//
// Optionen und Umgebung (Präfix SACRED_MASTER): siehe re/lobby_server.h und `re-sacredgold-master -help`. Mit
// -http <[ip:]port> (SACRED_MASTER_HTTP) antwortet der Server zusätzlich auf GET /health, /metrics und /hosts.
#include <string>

#include "net/master.h"
#include "net/protocol.h"
#include "re/lobby_server.h"

int main(int argc, char** argv) {
    // Version für /health und /metrics: die Netzversion des Protokolls (sie entscheidet, wer sich verbinden kann).
    static const std::string version = "net-" + std::to_string(sacred::net::kEngineNetVersion);
    static const re::lobby::ServerSpec spec{"re-sacredgold-master",
                                            "Master-Server für die Spielsuche von re-sacredgold",
                                            "SACRED_MASTER",
                                            sacred::net::kDefaultMasterPort,
                                            60,
                                            version.c_str(),
                                            "sacred"};
    return re::lobby::serve<sacred::net::MasterProtocol>(spec, argc, argv);
}

#pragma once
// Erfahrung in der Gruppe (Mehrspieler, docs/module-net.md "Erfahrung in der Gruppe"). OpenSacred docs/re/fight.md
// ("The kill's experience", 0x57D860): "In a party the kill is shared by Teambonus^min(n - 1, 3) and each member's
// (L + 9)^2 over their sum." Teambonus steht in Balance.bin bei 0x1118 (rules::bal::Teambonus). Hier gelesen wie
// folgt (Annahme, im Quelltext des Originals nicht nachgeprüft): der Topf der Tötung wächst mit Teambonus^min(n - 1,
// 3), dann bekommt jedes Mitglied seinen Anteil nach (L + 9)^2.
#include <cstdint>
#include <vector>

#include "rules/balance.h"

namespace sacred::rules {

// Der Topf einer Tötung bei n Mitgliedern: total * Teambonus^min(n - 1, 3), abgeschnitten. n <= 1: total.
uint32_t party_pool(const Balance& b, uint32_t total, int members);

// Anteile am Topf nach der Stufe jedes Mitglieds (in der Reihenfolge von levels), je abgeschnitten, Stufe mindestens 1,
// jeder Anteil mindestens 1 (eigene Festlegung, wie bei der Tötung allein). Ein Mitglied bekommt den ganzen Topf.
std::vector<uint32_t> party_shares(uint32_t pool, const std::vector<int>& levels);

}  // namespace sacred::rules

#include "interact/portals.h"

#include <cstdlib>

#include "game/combat.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

namespace sacred::interact {

namespace {

// Zellen aus den Sprungzielen von 0x619B0C, Textschlüssel in der Reihenfolge von 0x721EE3 und 0x72217B.
const Portal kPortals[] = {
    {0, 3357, 2459, "UI_PORTAL_SCHOENBLICK"}, {1, 2642, 3057, "UI_PORTAL_KERNLAND"},
    {2, 1343, 2239, "UI_PORTAL_NGRENZEN"},    {3, 2383, 4160, "UI_PORTAL_LINDWURM"},
    {4, 1393, 2832, "UI_PORTAL_WWALDER"},     {5, 1860, 3496, "UI_PORTAL_WKERNLAND"},
    {6, 3500, 3590, "UI_PORTAL_CAPITAL_ORC"}, {7, 2455, 2010, "UI_PORTAL_CAPITAL_KING"},
    {8, 1395, 1508, "UI_PORTAL_SERAKLOSTER"}, {9, 3132, 2220, "UI_PORTAL_OKERNLAND"},
    {10, 3291, 1397, "UI_PORTAL_OMOOR"},      {11, 4062, 2508, "UI_PORTAL_MAGIERENKLAVE"},
    {12, 4625, 2489, "UI_PORTAL_SHADDARNUR"}, {14, 1778, 1463, "UI_PORTAL_UW_01"},
    {15, 1027, 996, "UI_PORTAL_UW_02"},       {16, 578, 904, "UI_PORTAL_UW_03"},
    {17, 3188, 4537, "UI_PORTAL_UW_04"},      {18, 2098, 552, "UI_PORTAL_UW_05"},
    {19, 1234, 263, "UI_PORTAL_UW_06"},       {20, 142, 2257, "UI_PORTAL_UW_07"},
};
// So weit darf ein Tor von der Ankunftszelle seines Ziels liegen (Schönblick: je 2 Zellen).
constexpr int kGateNear = 3;

}  // namespace

const Portal* portal(int id) {
    for (const Portal& p : kPortals)
        if (p.id == id) return &p;
    return nullptr;
}

std::vector<const Portal*> portal_list(bool underworld) {
    std::vector<const Portal*> out;
    for (const Portal& p : kPortals)
        if ((p.id > 13) == underworld) out.push_back(&p);
    return out;
}

// ---- Teile von Interaction -------------------------------------------------------------------------------

bool Interaction::teleporter_record(const script::Record& r) {
    script::Interpreter& it = s_.interpreter();
    int last = -1;
    for (const script::Operand& o : r.operands) {
        if (o.tag != 0x0B) continue;
        last = it.number(o);
        if (last >= 0 && last < 32) teleporters_.insert(last);
    }
    if (last < 0) return false;
    action_ = ActionKind::None;
    s_.game().stop();
    open_portals(last > 13);
    return true;
}

void Interaction::open_portals(bool underworld) {
    const game::Hero& h = s_.game().hero();
    portals_ = PortalMenu{true, underworld, h.cell_x(), h.cell_y()};
}

void Interaction::update_portals() {
    if (!portals_.open) return;
    const game::Hero& h = s_.game().hero();
    if ((s_.has_combat() && s_.combat().hero_dead()) || h.cell_x() != portals_.cx || h.cell_y() != portals_.cy)
        portals_.open = false;
}

bool Interaction::use_portal(int id) {
    const Portal* p = portal(id);
    if (!portals_.open || !p || (id > 13) != portals_.underworld || !teleporters_.count(id)) return false;
    if (s_.has_combat()) {
        if (s_.combat().hero_dead()) return false;
        s_.combat().cancel();
    }
    portals_.open = false;
    action_ = ActionKind::None;
    s_.game().place_hero(game::CellPos{p->cx, p->cy, 0});
    return true;
}

bool Interaction::click_gate(uint32_t object_id) {
    const game::WorldObject* o = nullptr;
    for (const game::WorldObject& w : s_.population().objects())
        if (w.id == object_id && !w.gone) o = &w;
    if (!o || !is_gate_type(o->type) || window_.open) return false;
    const game::Hero& h = s_.game().hero();
    // Eigene Festlegung: steht der Held schon auf dem Tor, betritt er keine Zelle mehr; der Klick öffnet die Liste.
    if (h.cell_x() == o->cx && h.cell_y() == o->cy) {
        for (int id : teleporters_) {
            const Portal* p = portal(id);
            if (p && std::abs(p->cx - o->cx) <= kGateNear && std::abs(p->cy - o->cy) <= kGateNear) {
                open_portals(id > 13);
                return true;
            }
        }
    }
    return click_cell(game::CellPos{o->cx, o->cy, o->floor});
}

}  // namespace sacred::interact

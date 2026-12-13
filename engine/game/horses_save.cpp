// Spielstand der Pferde: Abschnitt HORS (Klasse, Marke und Eigentum je Pferd, die Ställe, das eigene und das geritte
// Pferd). Das Pferd selbst ist eine Kreatur und steht im Abschnitt der Sitzung; hier steht nur, was es zum Pferd macht.
#include <stdexcept>

#include "game/horses.h"
#include "game/session.h"

namespace sacred::game {
namespace {

constexpr uint32_t kHorseVersion = 1;

}  // namespace

SaveSection Horses::save() const {
    SaveWriter w;
    w.u32(kHorseVersion);
    w.u32(own_);
    w.u32(mount_);
    w.count(info_.size());
    for (const auto& kv : info_) {
        w.u32(kv.first);
        w.i32(kv.second.cls);
        w.i32(kv.second.stamp);
        w.boolean(kv.second.owned);
        w.u32(kv.second.trader);
    }
    w.count(stalls_.size());
    for (const Stall& s : stalls_) {
        w.u32(s.trader);
        w.i32(s.type);
        w.i32(s.cls);
        w.i32(s.level);
        w.count(s.gear.size());
        for (int32_t g : s.gear) w.i32(g);
        w.f64(s.x);
        w.f64(s.y);
        w.i32(s.floor);
        w.u32(s.horse);
    }
    SaveSection out;
    out.tag = kHorseSaveTag;
    out.data = w.take();
    return out;
}

Horses::Stage Horses::read(ByteView body) {
    Stage st;
    if (!body.data) return st;  // Stand ohne den Abschnitt: keine Pferde
    SaveReader r(body);
    if (r.u32() != kHorseVersion) throw std::runtime_error("Pferde im Spielstand: unbekannte Fassung");
    st.present = true;
    st.own = r.u32();
    st.mount = r.u32();
    const size_t n = r.count(21);
    for (size_t i = 0; i < n; ++i) {
        const uint32_t id = r.u32();
        HorseInfo h;
        h.cls = r.i32();
        h.stamp = r.i32();
        h.owned = r.boolean();
        h.trader = r.u32();
        st.info[id] = h;
    }
    st.stalls.resize(r.count(44));  // so groß ist ein Stall ohne Ausrüstung
    for (Stall& s : st.stalls) {
        s.trader = r.u32();
        s.type = r.i32();
        s.cls = r.i32();
        s.level = r.i32();
        s.gear.resize(r.count(4));
        for (int32_t& g : s.gear) g = r.i32();
        s.x = r.f64();
        s.y = r.f64();
        s.floor = r.i32();
        s.horse = r.u32();
    }
    r.expect_end();
    return st;
}

void Horses::apply(Stage st) {
    reset();
    if (!st.present) return;
    info_ = std::move(st.info);
    stalls_ = std::move(st.stalls);
    own_ = st.own;
    if (st.mount) restore_riding(st.mount);
}

}  // namespace sacred::game

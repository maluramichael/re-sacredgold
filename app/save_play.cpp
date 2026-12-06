#include "save_play.h"

#include <windows.h>

#include <cstdio>
#include <ctime>

#include "core/file.h"
#include "core/log.h"
#include "game/savegame.h"
#include "interact/interact_save.h"

namespace sacred {
namespace {

// Datum und Zeit wie die Liste der Spielstände (menus.md: UI_DATE_DATE, Datum des Rechners, " - ", UI_DATE_TIME, hh:mm).
std::string date_line(int64_t t, const std::string& date_label, const std::string& time_label) {
    const time_t tt = time_t(t);
    tm lt = {};
    localtime_s(&lt, &tt);
    SYSTEMTIME st = {};
    st.wYear = WORD(lt.tm_year + 1900);
    st.wMonth = WORD(lt.tm_mon + 1);
    st.wDay = WORD(lt.tm_mday);
    char d[64] = {};
    GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, d, int(sizeof(d)));
    char hm[16];
    std::snprintf(hm, sizeof(hm), "%02d:%02d", lt.tm_hour, lt.tm_min);
    return date_label + d + " - " + time_label + hm;
}

}  // namespace

SavePlay::SavePlay() : store_(path_join(exe_directory(), "save")) {}

std::vector<SaveInfo> SavePlay::list(const Frontend& fe) const {
    std::vector<SaveInfo> out;
    for (const SaveFileData& f : store_.list()) {
        SaveInfo s;
        s.slot = f.slot;
        s.name = f.name;
        s.file = SaveStore::file_name(f.slot);
        s.date = date_line(f.time, fe.text("UI_DATE_DATE"), fe.text("UI_DATE_TIME"));
        s.picture = f.picture;
        out.push_back(std::move(s));
    }
    return out;
}

void SavePlay::take_picture(double now, const Image& frame) {
    picture_ = SaveStore::thumbnail(frame);
    picture_time_ = now;
}

void SavePlay::save(int slot, const std::string& name, const game::GameSession* s, const interact::Interaction* in) {
    if (!s || !in || !s->loaded()) {
        log_line("Spielstand: keine laufende Sitzung");
        return;
    }
    if (slot < 0) slot = store_.free_slot();
    if (slot < 0) {
        log_line("Spielstand: kein freier Platz");
        return;
    }
    SaveFileData d;
    d.slot = slot;
    d.name = name.empty() ? "QUICKSAVE" : name;
    d.time = int64_t(std::time(nullptr));
    d.picture = picture_;
    d.state = interact::save_game(*s, *in);
    const bool ok = store_.write(d);
    log_line("Spielstand: Platz %d \"%s\" %s (%zu Byte)", slot, d.name.c_str(), ok ? "geschrieben" : "NICHT geschrieben",
             d.state.size());
}

void SavePlay::erase(int slot) {
    log_line("Spielstand: Platz %d %s", slot, store_.remove(slot) ? "gelöscht" : "nicht gelöscht");
}

bool SavePlay::begin_load(int slot, game::HeroChoice* hero) {
    SaveFileData f;
    if (!store_.read(slot, &f)) {
        log_line("Spielstand: Platz %d nicht lesbar", slot);
        return false;
    }
    // Die Prüfsumme vor dem Laden prüfen: der Aufrufer verlässt danach das laufende Spiel.
    const ByteView data(f.state.data(), f.state.size());
    const std::string damaged = game::verify_save(data);
    if (!damaged.empty()) {
        log_line("Spielstand: Platz %d: %s", slot, damaged.c_str());
        return false;
    }
    const game::SaveHeader h = game::read_save_header(data);
    hero->hero_class = h.hero_class;
    hero->world_class = h.world_class;
    hero->underworld = h.underworld;
    hero->difficulty = h.difficulty;
    hero->name = h.name;
    pending_ = std::move(f.state);
    seed_ = h.seed;
    log_line("Spielstand: Platz %d laden (Klasse %u, %s)", slot, hero->hero_class,
             hero->underworld ? "Unterwelt" : "Ancaria");
    return true;
}

bool SavePlay::apply_pending(game::GameSession& s, interact::Interaction& in) {
    std::string err;
    const bool ok = interact::load_game(s, in, ByteView(pending_.data(), pending_.size()), &err);
    pending_.clear();
    if (!ok) log_line("Spielstand: Laden fehlgeschlagen: %s", err.c_str());
    else log_line("Spielstand: geladen, Spielzeit %.1f s", s.time());
    return ok;
}

}  // namespace sacred

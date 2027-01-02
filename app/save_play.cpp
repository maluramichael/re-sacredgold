#include "save_play.h"

#include "platform/os.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>

#include "core/file.h"
#include "core/folders.h"
#include "core/log.h"
#include "flow/autosave.h"
#include "game/hero_character.h"
#include "game/original_export.h"
#include "game/original_load.h"
#include "game/savegame.h"
#include "gamedata/original_save_write.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "interact/original_world.h"

namespace sacred {
namespace {

// Datum und Zeit wie die Liste der Spielstände: "%s %s - %s %02d:%02d" mit UI_DATE_DATE, Datum des Rechners,
// UI_DATE_TIME und Uhrzeit (0x71E814, Formatzeichenkette ab 0x9E490C).
std::string date_line(const OriginalSaveDate& t, const std::string& date_label, const std::string& time_label) {
    char d[64] = {};
#ifdef _WIN32
    SYSTEMTIME st = {};
    st.wYear = WORD(t.year);
    st.wMonth = WORD(t.month);
    st.wDay = WORD(t.day);
    GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, d, int(sizeof(d)));
#else
    tm tmv = {};
    tmv.tm_year = t.year - 1900;
    tmv.tm_mon = t.month - 1;
    tmv.tm_mday = t.day;
    std::strftime(d, sizeof(d), "%x", &tmv);  // kurzes Datum des Rechners
#endif
    char hm[16];
    std::snprintf(hm, sizeof(hm), "%02d:%02d", t.hour, t.minute);
    return date_label + " " + d + " - " + time_label + " " + hm;
}

OriginalSaveDate local_date(int64_t t) {
    const time_t tt = time_t(t);
    tm lt = {};
#ifdef _WIN32
    localtime_s(&lt, &tt);
#else
    localtime_r(&tt, &lt);
#endif
    return {lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec};
}

}  // namespace

SavePlay::SavePlay() : store_(path_join(data_directory(), "save")) {}

std::vector<SaveInfo> SavePlay::list(const Frontend& fe) const {
    std::vector<SaveInfo> out;
    for (const SaveFileData& f : store_.list()) {
        SaveInfo s;
        s.slot = f.slot;
        s.name = f.name;
        s.file = SaveStore::file_name(f.slot);
        s.date = date_line(local_date(f.time), fe.text("UI_DATE_DATE"), fe.text("UI_DATE_TIME"));
        s.picture = f.picture;
        out.push_back(std::move(s));
    }
    const bool have_quick = !out.empty() && out.front().slot == 0;
    for (const int number : original_save_numbers(original_dir_)) {
        const std::string path = path_join(original_dir_, original_save_name(number));
        try {
            const std::vector<uint8_t> file = read_file(path);
            OriginalSaveInfo info = read_original_save_info(ByteView(file.data(), file.size()));
            SaveInfo s;
            s.slot = kOriginalSaveSlots + number;
            s.name = info.name;
            s.file = original_save_name(number);
            s.date = date_line(info.written, fe.text("UI_DATE_DATE"), fe.text("UI_DATE_TIME"));
            s.picture = std::move(info.picture);
            s.quick = number == 0 && !have_quick;
            s.read_only = true;
            out.push_back(std::move(s));
        } catch (const std::exception& e) {
            log_line("Spielstand: %s: %s", path.c_str(), e.what());
        }
    }
    return out;
}

hud::Toast save_failure_toast(const SaveFailure& f, bool german) {
    hud::Toast t;
    t.heading = german ? "Spielstand" : "Saved game";
    t.title = german ? "Nicht gespeichert" : "Not saved";
    switch (f.why) {
        case SaveFailure::Why::NoSession:
            t.text = german ? "Kein laufendes Spiel" : "No running game";
            break;
        case SaveFailure::Why::NoFreeSlot:
            t.text = german ? "Kein freier Platz" : "No free slot";
            break;
        case SaveFailure::Why::Write:
            if (f.error == ENOSPC)
                t.text = german ? "Der Datenträger ist voll" : "The disk is full";
            else if (f.error == EACCES || f.error == EPERM || f.error == EROFS)
                t.text = german ? "Keine Schreibrechte im Ordner save" : "No write access to the save folder";
            else if (f.error != 0)
                t.text = std::strerror(f.error);
            else
                t.text = german ? "Die Datei ließ sich nicht schreiben" : "The file could not be written";
            break;
    }
    return t;
}

int SavePlay::auto_slot(const game::GameSession& s, int count) const {
    const game::HeroChoice& c = s.config().hero;
    return flow::Autosave::pick_slot(flow::auto_save_heads(store_), count,
                                     flow::hero_key(c.hero_class, c.underworld, c.name));
}

bool SavePlay::save(int slot, const std::string& name, const game::GameSession* s, interact::Interaction* in) {
    if (!s || !in || !s->loaded()) {
        log_line("Spielstand: keine laufende Sitzung");
        failure_ = SaveFailure{SaveFailure::Why::NoSession};
        return false;
    }
    if (slot < 0 || slot >= kOriginalSaveSlots) slot = store_.free_slot();
    if (slot < 0) {
        log_line("Spielstand: kein freier Platz");
        failure_ = SaveFailure{SaveFailure::Why::NoFreeSlot};
        return false;
    }
    SaveFileData d;
    d.slot = slot;
    d.name = name;  // leer erlaubt: ein neuer Spielstand ohne getippten Namen
    d.time = int64_t(std::time(nullptr));
    d.picture = picture_.image();
    in->end_master();  // the runes in the combat master's slots back into the backpack
    in->end_smith();   // Gegenstände auf der Werkbank des Schmieds zurück in den Rucksack
    d.state = interact::save_game(*s, *in);
    int error = 0;
    const bool ok = store_.write(d, &error);
    log_line("Spielstand: Platz %d \"%s\" %s (%zu Byte)", slot, d.name.c_str(),
             ok ? "geschrieben" : "NICHT geschrieben", d.state.size());
    if (ok)
        ++writes_;
    else
        failure_ = SaveFailure{SaveFailure::Why::Write, error};
    if (ok) export_original(slot, d.name, d.time, *s);
    return ok;
}

std::string SavePlay::export_dir() const {
    return path_join(store_.dir(), "original");
}

void SavePlay::export_original(int slot, const std::string& name, int64_t time, const game::GameSession& s) {
    if (!export_ || base_.empty() || slot < 0 || slot >= kOriginalSaveCount) return;
    try {
        const ByteView base(base_.data(), base_.size());
        std::vector<std::string> notes;
        const OriginalSaveEdit edit = game::make_original_edit(s, base, name, time, picture_.image(), &notes);
        const std::vector<uint8_t> file = write_original_save(base, edit, &notes);
        re::make_dirs(store_.dir());
        re::make_dirs(export_dir());
        const std::string path = path_join(export_dir(), original_save_name(slot));
        if (!re::write_file(path, file)) throw std::runtime_error("Datei nicht schreibbar: " + path);
        log_line("Spielstand im Format des Originals: %s (%zu Byte, %zu Meldungen)", path.c_str(), file.size(),
                 notes.size());
        // Die ersten Meldungen sind meist Variablen, die nur die Engine führt; mehr als wenige helfen nicht.
        for (size_t i = 0; i < notes.size() && i < 5; ++i)
            log_line("Spielstand im Format des Originals: %s", notes[i].c_str());
    } catch (const std::exception& e) {
        log_line("Spielstand im Format des Originals nicht geschrieben: %s", e.what());
    }
}

void SavePlay::erase(int slot) {
    if (slot >= kOriginalSaveSlots) return;
    log_line("Spielstand: Platz %d %s", slot, store_.remove(slot) ? "gelöscht" : "nicht gelöscht");
}

bool SavePlay::begin_load_original(int number, game::HeroChoice* hero) {
    const std::string path = path_join(original_dir_, original_save_name(number));
    try {
        std::vector<uint8_t> file = read_file(path);
        auto save = std::make_unique<OriginalSave>(read_original_save(ByteView(file.data(), file.size())));
        if (save->info.difficulty > 4) throw std::runtime_error("unbekannte Schwierigkeit");
        hero->hero_class = save->info.hero_class;
        hero->world_class = 0;
        hero->underworld = save->info.underworld;
        hero->difficulty = save->info.difficulty;
        hero->name = save->info.summary.name;
        hero->hero_file.clear();
        pending_.clear();
        base_ = std::move(file);  // der Grundstand für Spielstände im Format des Originals (export_original)
        original_ = std::move(save);
        seed_ = 1;  // das Original speichert seinen Zufall nicht
        log_line("Spielstand: %s laden (Klasse %u, %s)", path.c_str(), hero->hero_class,
                 hero->underworld ? "Unterwelt" : "Ancaria");
        return true;
    } catch (const std::exception& e) {
        log_line("Spielstand: %s: %s", path.c_str(), e.what());
        return false;
    }
}

bool SavePlay::begin_load(int slot, game::HeroChoice* hero) {
    if (slot >= kOriginalSaveSlots) return begin_load_original(slot - kOriginalSaveSlots, hero);
    SaveFileData f;
    if (!store_.read(slot, &f)) {
        // Schnellspeicher (F8): ohne eigenen der des Originals.
        if (slot == 0 && !file_exists(path_join(store_.dir(), SaveStore::file_name(0))) &&
            file_exists(path_join(original_dir_, original_save_name(0))))
            return begin_load_original(0, hero);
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
    original_.reset();
    base_.clear();
    pending_ = std::move(f.state);
    seed_ = h.seed;
    log_line("Spielstand: Platz %d laden (Klasse %u, %s)", slot, hero->hero_class,
             hero->underworld ? "Unterwelt" : "Ancaria");
    return true;
}

bool SavePlay::apply_pending(game::GameSession& s, interact::Interaction& in) {
    std::string err;
    if (original_) {
        std::vector<std::string> notes = original_->notes;
        const bool applied = game::apply_original_save(s, *original_, notes, &err);
        if (applied) {
            interact::drop_pending(in);
            interact::apply_original_world(s, in, *original_, notes);
        }
        original_.reset();
        for (const std::string& n : notes) log_line("Spielstand: %s", n.c_str());
        if (!applied) {
            log_line("Spielstand: Laden fehlgeschlagen: %s", err.c_str());
            return false;
        }
        const game::Hero& h = s.game().hero();
        log_line("Spielstand des Originals geladen: Stufe %d, Erfahrung %u, Gold %u, Zelle (%d, %d, Ebene %d)",
                 s.character().level(), s.character().experience(), s.character().inventory().gold(), h.cell_x(),
                 h.cell_y(), h.floor);
        return true;
    }
    const bool ok = interact::load_game(s, in, ByteView(pending_.data(), pending_.size()), &err);
    pending_.clear();
    if (!ok)
        log_line("Spielstand: Laden fehlgeschlagen: %s", err.c_str());
    else
        log_line("Spielstand: geladen, Spielzeit %.1f s", s.time());
    return ok;
}

}  // namespace sacred

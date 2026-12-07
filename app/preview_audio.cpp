// Prüfansicht Ton (Meilenstein 11): "sacred.exe -preview audio [-sound <nummer>] [-music <datei>] [-profile <nummer>]".
//   Töne:    Pfeil links/rechts blättert durch die belegten Kennungen von sound.pak, auf/ab springt um 100,
//            Leertaste spielt erneut.
//   Profil:  Pfeil links/rechts wechselt das Profil, Tasten 1 bis 8 spielen eine Variante der Gruppe
//            (Platz rand() & 7 wie das Original), Leertaste spielt alle belegten Gruppen nacheinander.
//   Musik:   mp3/<datei> läuft gestreamt in Schleife, Pfeil links/rechts wechselt das Stück der Musiktabelle.
// Das Fenster zeigt Pegel links/rechts als Balken, den Pegelverlauf und im Titel, was gerade spielt.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>

#include "assets/vfs.h"
#include "audio/audio_device.h"
#include "audio/music_table.h"
#include "audio/sound_bank.h"
#include "audio/stream.h"
#include "core/image.h"
#include "core/log.h"
#include "platform/window.h"
#include "preview.h"

namespace sacred {
namespace {

void fill_rect(Image& img, int x, int y, int w, int h, uint32_t color) {
    const int x0 = (std::max)(0, x), y0 = (std::max)(0, y);
    const int x1 = (std::min)(img.width, x + w), y1 = (std::min)(img.height, y + h);
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) img.at(xx, yy) = color;
}

uint32_t level_color(float v) {
    if (v > 0.9f) return 0xffe04040u;
    if (v > 0.6f) return 0xffe0c040u;
    return 0xff40c060u;
}

// Merkt Tastendrücke (Flanke), damit gehaltene Tasten nicht jedes Bild auslösen.
struct Keys {
    bool prev[256] = {};
    bool pressed(const Window& w, int vk) {
        const bool now = w.key_down(vk);
        const bool hit = now && !prev[vk & 0xff];
        prev[vk & 0xff] = now;
        return hit;
    }
};

std::string describe_sound(SoundBank& bank, uint32_t id, const SoundClip* c) {
    const SoundKind k = bank.pak().kind(id);
    char buf[256];
    if (!c) {
        std::snprintf(buf, sizeof(buf), "Ton %u (%s, nicht abspielbar)", id, k == SoundKind::Mp3 ? "MP3" : "WAV");
    } else {
        std::snprintf(buf, sizeof(buf), "Ton %u (%s, %.2f s, %u Hz %s)", id, k == SoundKind::Mp3 ? "MP3" : "WAV",
                      c->seconds(), c->rate, c->channels == 1 ? "mono" : "stereo");
    }
    return buf;
}

int preview_audio(const Options& opt, const Vfs& vfs) {
    SoundBank bank(vfs);
    log_line("sound.pak: %zu Töne, sndProfiles.pak: %zu Profile, MP3-Codec (ACM): %s", bank.pak().ids().size(),
             bank.profiles().profiles().size(), acm_mp3_available() ? "ja" : "nein");
    const std::vector<uint32_t>& ids = bank.pak().ids();
    const auto& profiles = bank.profiles().profiles();

    enum class Mode { Sound, Profile, Music } mode = Mode::Sound;
    const char* a_sound = arg_value("-sound");
    const char* a_music = arg_value("-music");
    const char* a_profile = arg_value("-profile");
    size_t sound_idx = 0, profile_idx = 0, music_id_cur = 6560;  // MUSIC_WOOD01
    std::string music_file;
    if (a_sound) {
        const uint32_t want = uint32_t(std::strtoul(a_sound, nullptr, 10));
        sound_idx = size_t(std::lower_bound(ids.begin(), ids.end(), want) - ids.begin());
        if (sound_idx >= ids.size()) sound_idx = ids.size() - 1;
    }
    if (a_profile) {
        mode = Mode::Profile;
        const uint32_t want = uint32_t(std::strtoul(a_profile, nullptr, 10));
        for (size_t i = 0; i < profiles.size(); ++i)
            if (profiles[i].index <= want) profile_idx = i;
    }
    if (a_music) {
        mode = Mode::Music;
        music_file = a_music;
        if (const uint32_t mid = music_id(music_file)) music_id_cur = mid;
    }

    std::unique_ptr<AudioDevice> dev;
    SoundHandle current = 0, music = 0;
    std::string title;
    Keys keys;
    float level_l = 0, level_r = 0;
    std::deque<float> history;
    int lit_group = -1;
    double lit_until = 0, clock = 0;
    std::deque<int> queue;  // Profil: Gruppen, die nacheinander spielen

    auto play_sound = [&]() {
        dev->mixer().stop(current);
        const uint32_t id = ids[sound_idx];
        const auto c = bank.clip(id);
        current = dev->play(c);
        title = describe_sound(bank, id, c.get()) + "  |  Pfeile blättern, Leertaste wiederholt";
        log_line("%s", title.c_str());
    };
    auto play_group = [&](int g) {
        const SoundProfile& p = profiles[profile_idx];
        const uint16_t id = p.pick(g, uint32_t(std::rand()));
        lit_group = g;
        lit_until = clock + 0.4;
        char buf[256];
        const ProfileKind kind = profile_kind(p.index);
        if (!id) {
            std::snprintf(buf, sizeof(buf), "Profil %u \"%s\" (%s): Gruppe %d %s ist leer", p.index, p.name.c_str(),
                          profile_kind_name(kind), g + 1, profile_group_name(kind, g));
        } else if (music_name(id)) {
            dev->mixer().stop(music);
            music = dev->play_stream(bank.open_music(id), 0.8f);
            std::snprintf(buf, sizeof(buf), "Profil %u \"%s\": Gruppe %d %s -> Musik %u %s", p.index, p.name.c_str(),
                          g + 1, profile_group_name(kind, g), id, music_name(id));
        } else {
            dev->mixer().stop(current);
            const auto c = bank.clip(id);
            current = dev->play(c);
            std::snprintf(buf, sizeof(buf), "Profil %u \"%s\": Gruppe %d %s -> %s", p.index, p.name.c_str(), g + 1,
                          profile_group_name(kind, g), describe_sound(bank, id, c.get()).c_str());
        }
        title = std::string(buf) + "  |  1-8 Gruppe, Leertaste alle, Pfeile Profil";
        log_line("%s", title.c_str());
    };
    auto play_music = [&]() {
        dev->mixer().stop(music);
        std::shared_ptr<PcmStream> s =
            music_file.empty() ? bank.open_music(uint32_t(music_id_cur)) : bank.open_music(music_file);
        const std::string name = music_file.empty() ? std::string(music_name(uint32_t(music_id_cur))) : music_file;
        music = s ? dev->play_stream(s, 1.0f, true) : 0;
        char buf[256];
        std::snprintf(buf, sizeof(buf), "Musik %s%s  |  Pfeile wechseln das Stück", name.c_str(),
                      s ? (acm_mp3_available() ? " (Schleife)" : " (kein MP3-Codec, still)") : " (fehlt)");
        title = buf;
        log_line("%s", title.c_str());
    };
    auto step_music = [&](int dir) {
        music_file.clear();
        uint32_t id = uint32_t(music_id_cur);
        do {
            id = uint32_t(int(id) + dir);
            if (id > kLastMusicId) id = kFirstMusicId;
            if (id < kFirstMusicId) id = kLastMusicId;
        } while (!music_name(id));
        music_id_cur = id;
    };

    return run_image_view(opt, "Sacred Gold (re-sacredgold): Ton", [&](Image& screen, Window& window, double dt) {
        clock += dt;
        if (!dev) {
            dev = std::make_unique<AudioDevice>(window.handle());
            if (mode == Mode::Sound)
                play_sound();
            else if (mode == Mode::Music)
                play_music();
            else {
                const SoundProfile& p = profiles[profile_idx];
                for (int g = 0; g < kProfileGroups; ++g)
                    if (!p.group_empty(g)) queue.push_back(g);
            }
        }
        // Eingaben
        if (mode == Mode::Sound) {
            int step = 0;
            if (keys.pressed(window, VK_RIGHT)) step = 1;
            if (keys.pressed(window, VK_LEFT)) step = -1;
            if (keys.pressed(window, VK_UP)) step = 100;
            if (keys.pressed(window, VK_DOWN)) step = -100;
            if (step) {
                const long long n = (long long)sound_idx + step;
                sound_idx = size_t((std::max)(0LL, (std::min)((long long)ids.size() - 1, n)));
                play_sound();
            }
            if (keys.pressed(window, VK_SPACE)) play_sound();
        } else if (mode == Mode::Profile) {
            int step = 0;
            if (keys.pressed(window, VK_RIGHT)) step = 1;
            if (keys.pressed(window, VK_LEFT)) step = -1;
            if (step) {
                profile_idx = (profile_idx + profiles.size() + size_t(step)) % profiles.size();
                queue.clear();
                const SoundProfile& p = profiles[profile_idx];
                char buf[160];
                std::snprintf(buf, sizeof(buf), "Profil %u \"%s\" (%s)  |  1-8 Gruppe, Leertaste alle", p.index,
                              p.name.c_str(), profile_kind_name(profile_kind(p.index)));
                title = buf;
            }
            for (int g = 0; g < kProfileGroups; ++g)
                if (keys.pressed(window, '1' + g)) play_group(g);
            if (keys.pressed(window, VK_SPACE)) {
                queue.clear();
                const SoundProfile& p = profiles[profile_idx];
                for (int g = 0; g < kProfileGroups; ++g)
                    if (!p.group_empty(g)) queue.push_back(g);
            }
            if (!queue.empty() && !dev->mixer().playing(current) && clock >= lit_until) {
                play_group(queue.front());
                queue.pop_front();
            }
        } else {
            int step = 0;
            if (keys.pressed(window, VK_RIGHT)) step = 1;
            if (keys.pressed(window, VK_LEFT)) step = -1;
            if (step) {
                step_music(step);
                play_music();
            }
        }
        if (!title.empty()) {
            SetWindowTextA(window.handle(), title.c_str());
            title.clear();
        }

        // Pegel (fällt langsam ab, damit kurze Spitzen sichtbar bleiben)
        int pl = 0, pr = 0;
        dev->mixer().take_peaks(pl, pr);
        const float decay = float((std::max)(0.0, 1.0 - dt * 3.0));
        level_l = (std::max)(level_l * decay, pl / 32767.0f);
        level_r = (std::max)(level_r * decay, pr / 32767.0f);
        history.push_back((std::max)(pl, pr) / 32767.0f);
        const size_t hist_max = size_t((std::max)(1, screen.width - 220) / 2);
        while (history.size() > hist_max) history.pop_front();

        // Zeichnen
        std::fill(screen.pixels.begin(), screen.pixels.end(), 0xff181818u);
        const int bar_h = screen.height - 80;
        const int lh = int(level_l * bar_h), rh = int(level_r * bar_h);
        fill_rect(screen, 40, 40, 60, bar_h, 0xff303030u);
        fill_rect(screen, 110, 40, 60, bar_h, 0xff303030u);
        fill_rect(screen, 40, 40 + bar_h - lh, 60, lh, level_color(level_l));
        fill_rect(screen, 110, 40 + bar_h - rh, 60, rh, level_color(level_r));
        // Verlauf
        const int hx = 200, hy = 40, hh = bar_h / 2;
        fill_rect(screen, hx, hy, int(hist_max) * 2, hh, 0xff202830u);
        for (size_t i = 0; i < history.size(); ++i) {
            const int h = int(history[i] * hh);
            fill_rect(screen, hx + int(i) * 2, hy + (hh - h) / 2, 2, (std::max)(1, h), 0xff60a0e0u);
        }
        // Unten: Lage in der Liste bzw. Gruppen des Profils
        const int by = hy + hh + 30, bw = int(hist_max) * 2;
        if (mode == Mode::Sound) {
            fill_rect(screen, hx, by, bw, 16, 0xff303030u);
            fill_rect(screen, hx + int(double(sound_idx) / double(ids.size()) * bw), by - 4, 4, 24, 0xffe0e0e0u);
            const bool mp3 = bank.pak().kind(ids[sound_idx]) == SoundKind::Mp3;
            fill_rect(screen, hx, by + 30, 40, 16, mp3 ? 0xffc08040u : 0xff4080c0u);  // MP3 orange, WAV blau
        } else if (mode == Mode::Profile) {
            const SoundProfile& p = profiles[profile_idx];
            const int cw = (std::max)(20, bw / kProfileGroups - 8);
            for (int g = 0; g < kProfileGroups; ++g) {
                uint32_t col = p.group_empty(g) ? 0xff282828u : 0xff406080u;
                if (g == lit_group && clock < lit_until) col = 0xffe0c040u;
                fill_rect(screen, hx + g * (cw + 8), by, cw, 40, col);
                // Zahl der Varianten als Striche
                const size_t nv = p.variants(g).size();
                for (size_t v = 0; v < nv; ++v)
                    fill_rect(screen, hx + g * (cw + 8) + 4 + int(v) * 6, by + 46, 4, 10, 0xffa0a0a0u);
            }
        } else {
            const double t = std::fmod(clock, 4.0) / 4.0;
            fill_rect(screen, hx, by, bw, 16, 0xff303030u);
            fill_rect(screen, hx, by, int(t * bw), 16, music ? 0xff40c060u : 0xff803030u);
        }
        return true;
    });
}

}  // namespace

SACRED_PREVIEW(
    "audio", "Ton und Musik [-sound <nummer>] [-music <datei>] [-profile <nummer>]; Pfeile blättern, Leertaste spielt",
    preview_audio);

}  // namespace sacred

// The caches of a long session give memory back (docs/module-flow.md "Memory over a long session"): a full autopilot
// run grew without end, because motions loaded later were never counted and decoded textures never freed.
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "audio/wave.h"
#include "check.h"
#include "gamedata/gamedata.h"
#include "gamedata/sound_bank.h"
#include "gfx/soft_renderer.h"
#include "hud/item_pictures.h"
#include "model/mdl.h"
#include "model/raster.h"
#include "model/render.h"
#include "scene/actor_models.h"
#include "ui/hero_figures.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST_DATA(cache_budget_models) {
    const Vfs vfs(game_dir, "");
    const ModelPak pak(vfs.require("PAK/models.pak"));
    scene::ActorModels models(pak, 8u << 20);
    const std::vector<std::string> names{"SERAPHIM", "SOLDIER", "CITIZEN_MAL", "MEDUSA", "RABBIT"};
    double now = 0;
    size_t least = 0, most = 0;
    for (int round = 0; round < 6; ++round) {
        for (const std::string& name : names) {
            models.preload(name, now);
            const size_t before = models.stats().bytes;
            scene::ActorModel* am = models.get(name, now);
            check(am != nullptr, name + " loads");
            if (!am) return;
            for (int slot = 1; slot < 256; ++slot) models.slot_motion(*am, slot);
            models.bone_at(name, 1, "Bip01 Head", 0);
            models.begin_frame(now);
            if (round == 0 && name == "SERAPHIM")
                check(models.stats().bytes > before, "motions loaded later count towards the budget");
            most = (std::max)(most, models.stats().bytes);
            now += 6;
        }
        models.begin_frame(now);
        if (round == 0) least = models.stats().bytes;
    }
    check(models.stats().evictions > 0 && models.stats().bytes <= (8u << 20) && models.stats().bytes <= least + 1024,
          "six rounds leave no more than the first: " + std::to_string(models.stats().bytes >> 10) + " KB, at most " +
              std::to_string(most >> 10) + " KB");
}

SACRED_TEST_DATA(cache_budget_textures) {
    const Vfs vfs(game_dir, "");
    const TextureArchive archive(vfs.require("PAK/texture.pak"));
    TextureLookup lookup;
    lookup.add_archive(&archive);
    const std::shared_ptr<const Image> kept = lookup.share_by_index(100);
    check(kept != nullptr, "texture 100 decodes");
    if (!kept) return;
    const std::vector<uint32_t> pixels = kept->pixels;
    for (uint32_t i = 101; i < 200; ++i) lookup.get_by_index(i);
    const size_t before = lookup.cached_bytes();
    lookup.trim(before);
    check(lookup.evictions() == 0, "nothing goes within the budget");
    const Image* const recent = lookup.get_by_index(150);
    lookup.trim(before / 4);
    check(lookup.cached_bytes() <= before / 4 && lookup.evictions() > 0, "the budget holds");
    check(lookup.get_by_index(150) == recent, "what was used last stays");
    lookup.trim(0);
    check(lookup.cached_bytes() == 0 && kept->pixels == pixels, "a shared image outlives its place in the cache");
    const Image* const again = lookup.get_by_index(100);
    check(again && again->pixels == pixels, "and decodes to the same picture again");
}

// The figures of the hero choice point into the texture cache, which a game before may have emptied.
SACRED_TEST_DATA(cache_budget_hero_figures) {
    const Vfs vfs(game_dir, "");
    const TextureArchive archive(vfs.require("PAK/texture.pak"));
    const ModelPak pak(vfs.require("PAK/models.pak"));
    const GameData gd = GameData::load(vfs);
    TextureLookup lookup;
    lookup.add_archive(&archive);
    std::vector<FigureDef> defs = figures_gold();
    defs.resize(2);
    HeroFigures figures(pak, lookup, gd.items, defs);
    const auto draw = [&] {
        RenderTarget rt(256, 192);
        rt.clear(0);
        figures.update(0.5);
        figures.render(rt, {true, true});
        return rt.color.pixels;
    };
    const std::vector<uint32_t> first = draw();
    check(figures.warm(), "one picture fills the cache");
    lookup.trim(0);
    check(!figures.warm(), "an emptied cache is not warm: the next picture runs alone");
    check(draw() == first && figures.warm(), "and looks the same");
}

SACRED_TEST_DATA(cache_budget_item_pictures) {
    const Vfs vfs(game_dir, "");
    const TextureArchive archive(vfs.require("PAK/texture.pak"));
    const ModelPak pak(vfs.require("PAK/models.pak"));
    const GameData gd = GameData::load(vfs);
    TextureLookup lookup;
    lookup.add_archive(&archive);
    SoftRenderer renderer(64, 64);
    hud::ItemPictures pictures(pak, lookup, gd);
    const auto dagger = [&] { return pictures.get(renderer, 1712, 1, 3, 32, nullptr); };
    check(dagger() != 0, "a dagger has a picture");
    pictures.slot(renderer, 1712, 1.0f, nullptr);
    const size_t before = pictures.cached_bytes();
    pictures.trim(renderer, before);
    check(pictures.cached_bytes() == before, "nothing goes within the budget");
    dagger();
    pictures.trim(renderer, before - 1);
    check(pictures.cached() == 1 && pictures.cached_bytes() < before, "the picture used last stays");
    pictures.trim(renderer, 0);
    check(pictures.cached() == 0 && pictures.cached_bytes() == 0 && dagger() != 0, "and is made again when needed");
    pictures.clear(renderer);
}

SACRED_TEST_DATA(cache_budget_sounds) {
    const Vfs vfs(game_dir, "");
    SoundBank bank(vfs);
    uint32_t first = 0;
    std::shared_ptr<const SoundClip> playing;
    size_t decoded = 0, most = 0;
    for (uint32_t id = 1; id < bank.pak().count() && decoded < 2 * SoundBank::kBudgetBytes; ++id) {
        if (bank.pak().kind(id) == SoundKind::Empty) continue;
        const std::shared_ptr<const SoundClip> clip = bank.clip(id);
        if (!clip) continue;
        if (!playing) first = id, playing = clip;
        decoded += clip->samples.size() * sizeof(int16_t);
        most = (std::max)(most, bank.cached_bytes());
    }
    check(decoded >= 2 * SoundBank::kBudgetBytes && most <= SoundBank::kBudgetBytes,
          std::to_string(decoded >> 20) + " MB of sounds played, at most " + std::to_string(most >> 20) + " MB kept");
    const std::shared_ptr<const SoundClip> again = bank.clip(first);
    check(again && again != playing && again->samples == playing->samples, "the first one decodes to the same again");
}

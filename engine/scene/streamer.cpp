#include "scene/streamer.h"

#include <atomic>
#include <deque>
#include <exception>
#include <set>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/log.h"
#include "platform/thread.h"
#include "re/lock.h"

namespace sacred::scene {

namespace {
constexpr size_t kMaxTextureRequests = 768;
}

struct Streamer::Impl {
    std::string keyx, wldx, statics, floors, textures;
    re::Lock cs;
    Event wake;
    std::unique_ptr<Thread> thread;
    std::atomic<int> stop{0};
    std::atomic<int> opened{0};

    std::deque<std::pair<int, int>> sector_queue;
    std::set<int> sector_known;  // angefordert und noch nicht abgeholt
    std::deque<uint32_t> texture_queue;
    std::set<uint32_t> texture_known;
    std::deque<SectorResult> sector_done;
    std::deque<TextureResult> texture_done;
    uint64_t sectors_loaded = 0, textures_decoded = 0;

    void run() {
        std::unique_ptr<SectorArchive> sa;
        std::unique_ptr<StaticArchive> st;
        std::unique_ptr<FloorArchive> fl;
        std::unique_ptr<TextureArchive> tex;
        try {
            sa = std::make_unique<SectorArchive>(keyx, wldx);
            st = std::make_unique<StaticArchive>(statics);
            fl = std::make_unique<FloorArchive>(floors);
            tex = std::make_unique<TextureArchive>(textures);
        } catch (const std::exception& e) {
            log_line("Streamer: Archive nicht geöffnet: %s", e.what());
            return;
        }
        opened = 1;
        while (!stop) {
            bool have_sector = false, have_texture = false;
            std::pair<int, int> sec{0, 0};
            uint32_t ti = 0;
            {
                re::LockGuard lock(cs);
                if (!sector_queue.empty()) {
                    sec = sector_queue.front();
                    sector_queue.pop_front();
                    have_sector = true;
                } else if (!texture_queue.empty()) {
                    ti = texture_queue.front();
                    texture_queue.pop_front();
                    have_texture = true;
                }
            }
            if (!have_sector && !have_texture) {
                wake.wait(50);
                continue;
            }
            if (have_sector) {
                SectorResult r;
                r.x = sec.first;
                r.y = sec.second;
                try {
                    if (const SectorKey* key = sa->find(r.x, r.y)) r.data = game::load_sector_data(*sa, *st, *fl, *key);
                } catch (const std::exception& e) {
                    log_line("Streamer: Sektor %d,%d: %s", r.x, r.y, e.what());
                }
                re::LockGuard lock(cs);
                sector_done.push_back(std::move(r));
                ++sectors_loaded;
            } else {
                TextureResult r;
                r.index = ti;
                try {
                    if (ti < tex->count()) r.image = tex->decode(ti);
                } catch (const std::exception& e) {
                    log_line("Streamer: Textur %u: %s", ti, e.what());
                }
                re::LockGuard lock(cs);
                texture_done.push_back(std::move(r));
                ++textures_decoded;
            }
        }
    }
};

Streamer::Streamer(const Vfs& vfs) : impl_(new Impl) {
    impl_->keyx = vfs.require("World/sectors.keyx");
    impl_->wldx = vfs.require("World/sectors.wldx");
    impl_->statics = vfs.require("World/Static.PAK");
    impl_->floors = vfs.require("World/Floor.PAK");
    impl_->textures = vfs.require("PAK/texture.pak");
    Impl* impl = impl_.get();
    impl->thread = std::make_unique<Thread>([impl] { impl->run(); }, true);
}

Streamer::~Streamer() {
    impl_->stop = 1;
    impl_->wake.set();
    impl_->thread.reset();  // wartet auf das Ende des Fadens
}

void Streamer::request_sector(int sx, int sy) {
    const int id = sy * kSectorGrid + sx;
    {
        re::LockGuard lock(impl_->cs);
        if (!impl_->sector_known.insert(id).second) return;
        impl_->sector_queue.push_back({sx, sy});
    }
    impl_->wake.set();
}

void Streamer::request_texture(uint32_t index) {
    {
        re::LockGuard lock(impl_->cs);
        if (impl_->texture_queue.size() >= kMaxTextureRequests) return;
        if (!impl_->texture_known.insert(index).second) return;
        impl_->texture_queue.push_back(index);
    }
    impl_->wake.set();
}

void Streamer::drop_texture_requests() {
    re::LockGuard lock(impl_->cs);
    for (uint32_t i : impl_->texture_queue) impl_->texture_known.erase(i);
    impl_->texture_queue.clear();
}

bool Streamer::pop_sector(SectorResult& out) {
    re::LockGuard lock(impl_->cs);
    if (impl_->sector_done.empty()) return false;
    out = std::move(impl_->sector_done.front());
    impl_->sector_done.pop_front();
    impl_->sector_known.erase(out.y * kSectorGrid + out.x);
    return true;
}

bool Streamer::pop_texture(TextureResult& out) {
    re::LockGuard lock(impl_->cs);
    if (impl_->texture_done.empty()) return false;
    out = std::move(impl_->texture_done.front());
    impl_->texture_done.pop_front();
    impl_->texture_known.erase(out.index);
    return true;
}

size_t Streamer::pending_sectors() const {
    re::LockGuard lock(impl_->cs);
    return impl_->sector_queue.size();
}

size_t Streamer::pending_textures() const {
    re::LockGuard lock(impl_->cs);
    return impl_->texture_queue.size();
}

bool Streamer::ready() const {
    return impl_->opened != 0;
}

uint64_t Streamer::sectors_loaded() const {
    re::LockGuard lock(impl_->cs);
    return impl_->sectors_loaded;
}

uint64_t Streamer::textures_decoded() const {
    re::LockGuard lock(impl_->cs);
    return impl_->textures_decoded;
}

}  // namespace sacred::scene

#include "interact/trade.h"

#include <algorithm>
#include <stdexcept>

#include "core/log.h"
#include "game/save_io.h"
#include "game/trade.h"
#include "interact/interaction.h"

namespace sacred::interact {
namespace {

// Gleich je Händler auch nach dem Neuanlegen seines Sektors: Typ und Zelle seines Zuhauses.
uint64_t merchant_key(const game::Creature& c) {
    return uint64_t(uint32_t(c.type)) << 40 | uint64_t(uint32_t(game::unit_to_cell(c.home_y)) & 0xFFFFF) << 20 |
           uint64_t(uint32_t(game::unit_to_cell(c.home_x)) & 0xFFFFF);
}

}  // namespace

// ---- Ansprechen ---------------------------------------------------------------------------------------------

// Gespräch (0x52B164): eine Kreatur mit Bit 0x2000 und ohne Dialog öffnet Inventar und Händlerfenster.
bool Interaction::is_trader(const game::Creature& c) const {
    return (c.services & game::kServiceTrader) != 0 && !c.hostile && !c.dead && talk_of(c).empty();
}

bool Interaction::open_trade(uint32_t creature_id) {
    const game::Creature* c = creature(creature_id);
    if (!c || !s_.has_character()) return false;
    int level = 1;
    rules::Difficulty difficulty = rules::Difficulty::Bronze;
    if (s_.has_combat()) {
        difficulty = s_.combat().difficulty();
        if (const game::CreatureFight* f = s_.combat().ensure(creature_id)) level = f->level;
    }
    trade_.stock.visit(merchant_key(*c), level, loot(), trade_.random, game::shop_hero(s_.character(), difficulty));
    end_smith();
    end_master();
    trade_.creature = creature_id;
    trade_.creature_type = c->type;
    ++trade_.serial;
    log_line("Handel: Kreatur %u (Typ %d, Stufe %d), Ware %zu/%zu/%zu", creature_id, c->type, level,
             trade_.stock.page(0).items.size(), trade_.stock.page(1).items.size(), trade_.stock.page(2).items.size());
    return true;
}

void Interaction::check_trade() {
    if (!trade_.creature) return;
    const game::Creature* c = creature(trade_.creature);
    if (!c || c->gone || window_.open || !is_trader(*c)) end_trade();
}

// ---- Spielstand ---------------------------------------------------------------------------------------------

game::SaveSection save_trade(const game::GameSession& s, const Interaction& in) {
    const TradeState& t = in.trade();
    game::SaveWriter w;
    w.u64(t.stock.merchant());
    w.i32(t.stock.merchant_level());
    w.u32(t.random.state());
    size_t n = 0;
    for (int p = 0; p < rules::kShopPages; ++p) n += t.stock.page(p).items.size();
    w.count(n);
    for (int p = 0; p < rules::kShopPages; ++p)
        for (const rules::ShopItem& i : t.stock.page(p).items) {
            const rules::GridItem* g = t.stock.page(p).grid.find(i.id);
            w.u8(uint8_t(p));
            w.u8(uint8_t(g ? g->x : 0));
            w.u8(uint8_t(g ? g->y : 0));
            w.u32(i.id);
            w.u32(i.type);
            w.i32(i.category);
            w.u32(i.name_key);
            game::write_values(w, i.values);
            w.count(i.socketed.size());
            for (const ItemValues& v : i.socketed) game::write_values(w, v);
        }
    const auto& creatures = s.population().creatures();
    w.count(size_t(
        std::count_if(creatures.begin(), creatures.end(), [](const game::Creature& c) { return c.services != 0; })));
    for (const game::Creature& c : creatures)
        if (c.services) {
            w.u32(c.id);
            w.u32(c.services);
        }
    game::SaveSection out;
    out.tag = kTradeSaveTag;
    out.data = w.take();
    return out;
}

TradeStage read_trade(ByteView body) {
    TradeStage st;
    if (!body.data) return st;
    game::SaveReader r(body);
    st.merchant = r.u64();
    st.merchant_level = r.i32();
    st.random = r.u32();
    const size_t n = r.count(19);
    st.items.resize(n);
    for (TradeStage::Placed& p : st.items) {
        p.page = r.u8();
        p.x = r.u8();
        p.y = r.u8();
        p.item.id = r.u32();
        p.item.type = r.u32();
        p.item.category = r.i32();
        p.item.name_key = r.u32();
        p.item.values = game::read_values(r);
        p.item.socketed.resize(r.count(1));
        for (ItemValues& v : p.item.socketed) v = game::read_values(r);
        if (p.page >= rules::kShopPages || p.x >= rules::kShopWidth || p.y >= rules::kShopHeight || !p.item.id)
            throw std::runtime_error("Ungültiger Platz im Sortiment");
    }
    st.services.resize(r.count(8));
    for (auto& s : st.services) {
        s.first = r.u32();
        s.second = r.u32();
    }
    r.expect_end();
    return st;
}

void apply_trade(game::GameSession& s, Interaction& in, TradeStage st) {
    TradeState& t = in.trade();
    t.creature = 0;
    t.stock.clear();
    t.stock.restore_visit(st.merchant, st.merchant_level);
    t.random.seed(st.random);
    for (TradeStage::Placed& p : st.items) t.stock.restore_item(p.page, std::move(p.item), p.x, p.y, in.loot_tables());
    for (const auto& kv : st.services)
        for (game::Creature& c : s.population().creatures())
            if (c.id == kv.first) c.services = kv.second;
}

}  // namespace sacred::interact

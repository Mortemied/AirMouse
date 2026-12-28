#include "perenos.h"
#include <fstream>

namespace {
constexpr double STILL = .3, CALM = .06, START = .15, SOON = .3, TURN = 0.70710678118654757, PUSH = .8, LOOK = .22, TIGHT = .07, FRESH = .25, FAR_A = .25, FAR_B = .14, SHORT_ = .02;
constexpr double EASE = .12, SLOW = .55, LONG = .5, DROP = .5, ASIDE = .5, RAMP = .1, REST = .8, QUIET = .4, USER = 1.2, SPAN = 2.2, EDGE = .12;
bool pointing(const Hand& q) {                                     // поднят только указательный
    auto d = [&](int i, int j) { return dist(q.w[i], q.w[j]); };
    double size = q.palm();
    auto line = [&](int i) { return d(i, i - 3) / nz(d(i, i - 1) + d(i - 1, i - 2) + d(i - 2, i - 3), 1e-9); };
    return line(8) > .9 && d(8, 0) / size - std::max({d(12, 0), d(16, 0), d(20, 0)}) / size > .45 && std::max(line(12), line(16)) < .9 && q.gap / q.size > .3;
}
bool other(P2 a, P2 b, Grid g) {                                   // точка b в другой клетке, чем a, и не у самой границы
    auto far = [](double a, double b, int n) { int k = std::max(0, std::min(n - 1, (int)std::floor(a * n))); return b * n < k - EDGE || b * n > k + 1 + EDGE; };
    return far(a.x, b.x, g.x) || far(a.y, b.y, g.y);
}
}
void Leap::reset() { path.clear(), calm.reset(), gone.reset(), spent = true, last = -9, held.reset(), fast = 0, finger.reset(), used = false, why.clear(); }

std::optional<P2> Leap::step(Brain& b, const Track* m, double t, const std::optional<Looking>& look, const Box& box, double rest) {
    auto& P = b.pinch;
    bool busy = b.press || b.down || b.roll.on || b.doubt;
    if (!m || !P.live || busy || b.state != "move") {
        path.clear(), calm.reset(), spent = true;                  // после любого перерыва рука должна снова постоять
        if (t - seen > .15) finger.reset();
        if (busy) quiet = t;
        ease(b, t);
        return {};
    }
    P2 p = b.p;
    path.push_back({t, p.x, p.y});
    while (path.front().t < t - .5) path.pop_front();
    double v = 0; P2 way;
    if (path.size() > 1) {
        auto a = std::find_if(path.begin(), path.end(), [&](auto& q) { return q.t >= t - .1; });
        way = {p.x - a->x, p.y - a->y};
        v = a->t < t ? std::hypot(way.x, way.y) / std::max(.02, t - a->t) : 0;
    }
    ease(b, t, v, way);
    P2 c; int n = 0; double wide = 0;
    for (auto& q : path) if (q.t >= t - STILL) c.x += q.x, c.y += q.y, n++;
    c = {c.x / n, c.y / n};
    for (auto& q : path) if (q.t >= t - STILL) wide = std::max(wide, std::hypot(q.x - c.x, q.y - c.y));
    if (path.front().t <= t - STILL * .9 && wide < CALM) calm = c, gone.reset(), spent = false;      // рука стоит: можно ждать нового хода
    bool fine = look && t - look->at < FRESH && look->long_ >= LOOK && look->spread < TIGHT && -.08 < look->x && look->x < 1.08 && -.12 < look->y && look->y < 1.12;
    double err = look ? look->err : 0;
    bool sure = err <= UNSURE, clear = t - last > REST && t - quiet > QUIET && rest > USER && !b.shut && P.shut <= 0 && !b.frozen;
    std::optional<P2> at;
    if (fine && clear && sure) at = to(b, *look, box, std::max(nz(own, std::max(far, way_far())), SPAN * err));
    std::string no = at ? "" : !fine ? "eyes" : !sure ? "doubt" : !clear ? "wait" : "near";
    if (this->way == "B") return sign(*m->q, t, at);
    if (spent || !calm) return {};
    P2 d{p.x - calm->x, p.y - calm->y};
    double go = std::hypot(d.x, d.y);
    if (go < CALM * .8) { gone.reset(); return {}; }
    if (!gone) gone = t;
    if (t - *gone > SOON) { spent = true, why = "slow"; return {}; }      // ползёт медленно: это точная доводка
    if (go < START) return {};
    spent = true;                                                  // решаем один раз за ход
    if (v < PUSH) { why = "weak"; return {}; }
    if (!at) { why = no; return {}; }
    double x = at->x - b.pos.x, y = at->y - b.pos.y;
    if ((d.x * x + d.y * y) / (go * std::hypot(x, y)) < TURN) { why = "side"; return {}; }
    dir = P2{d.x / go, d.y / go};
    return jump(*at, t);
}
std::optional<P2> Leap::to(const Brain& b, const Looking& look, const Box& r, double far) const {      // туда, куда смотрит, чуть не доводя
    double x = r.x + std::max(0.0, std::min(1.0, look.x)) * (r.w - 1), y = r.y + std::max(0.0, std::min(1.0, look.y)) * (r.h - 1), d = std::hypot(x - b.pos.x, y - b.pos.y);
    if (d < far * r.w || !other({(b.pos.x - r.x) / r.w, (b.pos.y - r.y) / r.h}, {look.x, look.y}, grid)) return {};
    double k = way == "A" ? 1 - SHORT_ * r.w / d : 1;
    return P2{b.pos.x + (x - b.pos.x) * k, b.pos.y + (y - b.pos.y) * k};
}
std::optional<P2> Leap::sign(const Hand& q, double t, std::optional<P2> at) {
    if (!pointing(q)) { if (t - seen > .15) finger.reset(), used = false; return {}; }
    seen = t;
    if (!finger) finger = t;
    if (used || t - *finger < hold || !at) return {};
    used = true, dir.reset();
    return jump(*at, t);
}
P2 Leap::jump(P2 at, double t) { last = t, held = t, fast = 0, free.reset(), why = "jump", count++; return at; }
void Leap::ease(Brain& b, double t, double v, P2 w) {              // после переноса гасим остаток броска рукой
    if (!held) return;
    fast = std::max(fast, v);
    double lng = t - *held, n = std::hypot(w.x, w.y);
    bool side = dir && n > .02 && (w.x * dir->x + w.y * dir->y) / n < ASIDE;
    if (!free && (lng > LONG || (lng > .05 && (v < std::max(SLOW, fast * DROP) || side)))) free = t;
    if (!free) b.ease = EASE;
    else if (t - *free < RAMP) b.ease = EASE + (1 - EASE) * (t - *free) / RAMP;
    else held.reset(), b.ease = 1;
}
double Leap::way_far() const { return way == "A" ? FAR_A : FAR_B; }

// ---------- журнал ----------
namespace {
constexpr double AFTER = 3.0, RARE = .1, BACK = .35, OFF = .22;
P2 xy(const json& a, size_t k = 0) { return {a.at(k).get<double>(), a.at(k + 1).get<double>()}; }
std::string verdict(const json& e) {                               // похоже ли событие на ложное
    if (e["ev"] == "ban") return e.value("again", false) ? "again" : e.value("inside", false) ? "look" : "";
    P2 a = xy(e["from"]), b = xy(e["to"]);
    double lng = nz(dist(a, b), 1), near = 1e18;
    if (e["path"].empty()) return "";
    P2 end = e["click"].is_null() ? xy(e["path"].back(), 1) : xy(e["click"]);      // куда человек вёл на самом деле
    for (auto& p : e["path"]) near = std::min(near, dist(xy(p, 1), a));
    if (near < BACK * lng && dist(end, a) < dist(end, b)) return "back";
    return dist(end, b) > std::max(OFF * e["w"].get<double>(), .6 * lng) ? "aside" : "";
}
long long whole(double v) { return (long long)std::nearbyint(v); }
}
Journal::Journal(const fs::path& h, const fs::path& o) : home(h / "zhurnal"), out(o), name("zhurnal_" + stamp("%Y-%m-%d_%H-%M-%S") + ".jsonl") {}
void Journal::add(const std::string& kind, double t, double w, json more) {
    old(t);
    for (size_t i = 0; i < open.size();) {
        auto& e = open[i];
        if (kind == "ban" && e.e["ev"] == "ban") { e.e["again"] = true; return; }      // повторил ту же щепоть, и её опять не пустили: это одно событие
        if (kind == "leap" && e.e["ev"] == "leap") { e.e["path"].push_back({rnd(t - e.t, 2), more["from"][0], more["from"][1]}); shut(i); continue; }      // новый перенос: прошлый судим по тому месту, откуда прыгнули
        i++;
    }
    json e = {{"ev", kind}, {"t", t}, {"w", w}, {"click", nullptr}, {"path", json::array()}};
    e.update(more);
    open.push_back({e, t, t + AFTER});
    count[kind]++;
}
void Journal::click(double t, P2 at, const json& learned) {
    old(t);
    for (auto& e : open) if (t > e.t) { if (e.e["ev"] == "ban") e.e["again"] = true; else if (e.e["click"].is_null()) e.e["click"] = {whole(at.x), whole(at.y)}; }
    json e = {{"ev", "click"}, {"t", t}, {"at", {whole(at.x), whole(at.y)}}};
    e.update(learned);
    write(e);
}
void Journal::step(double t, P2 at, P2 hand, double ease, bool inside) {
    if (open.empty()) return;
    for (size_t i = 0; i < open.size();) {
        auto& e = open[i];
        if (t - e.t < .6 && t - e.t > .1 && inside && e.e["ev"] == "ban") e.e["inside"] = true;
        if (t - last >= RARE || t >= e.until) e.e["path"].push_back({rnd(t - e.t, 2), whole(at.x), whole(at.y), rnd(hand.x, 3), rnd(hand.y, 3), rnd(ease, 2)});
        if (t >= e.until) shut(i); else i++;
    }
    if (t - last >= RARE) last = t;
}
void Journal::old(double t) { for (size_t i = 0; i < open.size();) if (t >= open[i].until) shut(i); else i++; }      // пока руки не было видно, step никто не звал
void Journal::shut(size_t i) {
    json e = open[i].e;
    open.erase(open.begin() + i);
    std::string bad = verdict(e);
    e["bad"] = bad;
    count[e["ev"].get<std::string>() + "_bad"] += !bad.empty();
    write(e);
}
void Journal::write(json e) { e["t"] = rnd(e["t"], 2); std::lock_guard g(lock); lines.push_back(line(e)); }
void Journal::save() {                                             // рабочий стол бывает в облаке, лишний раз его не трогаем: пишем рядом с настройками
    std::vector<std::string> q;
    { std::lock_guard g(lock); q.swap(lines); }
    if (q.empty()) return;
    std::error_code e;
    fs::create_directories(home, e);
    bool fresh = !fs::exists(home / name, e);
    std::ofstream f(home / name, std::ios::app | std::ios::binary);
    if (fresh) f << line({{"v", 1}, {"app", 17}, {"made", stamp()}}) << "\n";
    for (auto& s : q) f << s << "\n";
}
void Journal::close() {
    while (!open.empty()) shut(0);
    if (count["leap"] || count["ban"]) { json e = {{"ev", "end"}, {"t", clock_()}}; e.update(state()); write(e); }
    save(), copy();
}
void Journal::copy() {                                             // копия журналов к остальным числам
    std::error_code e;
    for (auto& f : fs::directory_iterator(home, e)) {
        if (f.path().extension() != ".jsonl") continue;
        fs::path to = out / f.path().filename();
        if (fs::exists(to, e) && fs::file_size(to, e) == fs::file_size(f.path(), e)) continue;
        fs::create_directories(out, e);
        fs::copy_file(f.path(), to, fs::copy_options::overwrite_existing, e);
    }
}

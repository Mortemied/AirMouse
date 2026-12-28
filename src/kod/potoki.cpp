#include "potoki.h"

static void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }

// ---------- лицо ----------
void FaceThread::want(bool v) {
    { std::lock_guard g(m); on = v; if (v && !started) started = true, std::thread([this] { run(); }).detach(); }
    wake.notify_all();
    if (!v) use(nullptr, clock_(), nullptr);
}
void FaceThread::run() {
    constexpr double RATE = 15, SLOWEST = 6;                       // раз в секунду смотрим на лицо: обычно и на слабом компьютере
    std::unique_ptr<Finder> me; CameraP who; long n = 0; double was = 0, checked = 0, rate = RATE;
    win::name_thread_first(-1);
    while (true) {
        if (!on) {
            me.reset(), who.reset(), fps = 0;                      // в режиме «Только рука» лицо не считывается совсем
            std::unique_lock g(m);
            wake.wait(g, [&] { return on.load(); });
        }
        try {
            if (!me) {
                std::string file = get_file(model);
                if (file.empty()) throw std::runtime_error("нет файла face_landmarker.task");
                win::gently([&] { me = std::make_unique<Finder>(file); });
                n = 0, was = 0;
                std::lock_guard g(m);
                error_.clear();
            }
            auto c = cam();
            if (c != who) who = c, n = 0, me->box.reset();
            if (!c) { nap(.3); continue; }
            double rest = was + 1 / (fast ? 30 : rate) - clock_();
            if (rest > .002) nap(std::min(rest, .2));
            Frame f;
            bool got = c->wait(n, f, .3);
            if (!got || !on) { if (!got) use(nullptr, clock_(), nullptr); continue; }
            double t = clock_();
            fps = fps + ((was && t - was < 1 ? 1 / std::max(.01, t - was) : 0) - fps) * .1, was = t;
            auto r = me->look(f.f, f.at);
            if (cam() != c || !on) continue;                       // пока считали, камеру или режим сменили: этот кадр уже чужой
            ms = ms + (1000 * (clock_() - t) - ms) * .05;
            if (r) {
                auto d = std::make_shared<Face>(measure(*r));
                auto wide = [&](int a, int b) { return std::hypot(r->P[a].x - r->P[b].x, r->P[a].y - r->P[b].y); };
                d->eye = std::min(wide(33, 133), wide(362, 263)) * f.f.rows;
                auto e = eyelets(f.f, r->P);
                d->e = std::move(e.v), d->cut = e.cut;
                use(d, f.at / 1000, &*r);
            } else use(nullptr, f.at / 1000, nullptr);
            if (t - checked > 2) checked = t, rate = busy() ? std::max(SLOWEST, rate - 3) : std::min(RATE, rate + 1);      // рука не успевает: уступаем ей
        } catch (std::exception& e) {                              // лицо сломалось, а рука пусть работает
            { std::lock_guard g(m); error_ = e.what(); }
            say(std::string("Лицо: ") + e.what());
            use(nullptr, clock_(), nullptr), me.reset();
            nap(2);
        }
    }
}

// ---------- фон ----------
namespace { constexpr double EVERY = 2, AGAIN = 20; constexpr size_t VIEWS = 6; }
void Wall::start() { std::lock_guard g(m); if (!started) started = true, std::thread([this] { run(); }).detach(); }
void Wall::set(fon::MarksP b, bool fresh) { std::lock_guard g(m); base_ = b, views.clear(), at = -99, best = 0, trail.clear(); if (fresh) now.reset(), mark.reset(), mark_ = false; }
std::vector<Wall::View> Wall::last_views() { std::lock_guard g(m); return {views.end() - std::min<size_t>(3, views.size()), views.end()}; }
bool Wall::hunting() {
    std::lock_guard g(m);
    if (trail.size() < 6) return false;
    int k = 0;
    for (size_t i = 1; i < trail.size(); i++) k += std::hypot(trail[i].x - trail[i - 1].x, trail[i].y - trail[i - 1].y) + std::abs(trail[i].k - trail[i - 1].k) * .5 > .02;
    return k >= .6 * (trail.size() - 1);
}
std::pair<Wall::Moves, int> Wall::place(const fon::MarksP& b, const std::vector<View>& V, int best, const fon::MarksP& now) {      // первый вид узнали с трудом или совсем нет: сверяем и с остальными, берём тот, что похож больше
    auto q = fon::shift(b, now);
    int n = q ? q->n : 0;
    if (n > .6 * best) return {q, n};
    for (auto v = V.rbegin(); v != V.rend(); ++v) if (auto s = fon::shift(v->first, now); s && s->n > n * 1.2) q = fon::chain(v->second, s), n = s->n;
    return {q, n};
}
void Wall::run() {
    CameraP who; long n = 0;
    win::name_thread_first(-1);
    while (true) {
        { std::unique_lock g(m); wake.wait_for(g, std::chrono::duration<double>(EVERY), [&] { return poked; }); poked = false; }
        try {
            auto c = cam();
            if (!c || idle()) { who.reset(); continue; }
            Frame f = c->last();
            if (f.f.empty() || c == who && f.n == n) continue;
            who = c, n = f.n;
            double t = clock_(); fon::MarksP b, mk; std::vector<View> V; int bst;
            { std::lock_guard g(m); b = base_, mk = mark, V = views, bst = best; }
            auto p = people();
            auto seen = fon::look(f.f, p.face, p.hands);
            auto [q, same] = place(b, V, bst, seen);
            Moves since = mk ? fon::shift(mk, seen) : Moves{};
            {
                std::lock_guard g(m);                              // пока считали, камеру или фон для сравнения могли сменить: тогда это уже не нужно
                if (cam() != c || base_ != b) continue;
                now = seen;
                if (mark_ && seen) mark = seen, mark_ = false;
                if (q) {
                    trail.push_back(*q);
                    if (trail.size() > 12) trail.pop_front();
                    best = std::max(best, same);
                    if (t - at > AGAIN && same < .6 * best) {      // узнали с трудом: свет меняется, запоминаем и этот вид
                        views.push_back({seen, *q}), at = t;
                        if (views.size() > VIEWS) views.erase(views.begin());
                    }
                }
            }
            use(q, f.at / 1000, since, c.get(), b);
        } catch (std::exception& e) { say(std::string("Фон: ") + e.what()), nap(10); }      // фон не главное: сломался, и ладно
    }
}

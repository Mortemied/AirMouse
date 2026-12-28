#include "prilozhenie.h"
#include <fstream>
#include <random>

namespace {
constexpr double SETTLE = .7, NEED = .5, MOST = 5;                 // движение головы и взгляд мимо: столько секунд не снимаем; столько снимаем точку; дольше не ждём
constexpr double REACT = .15, JUMP = .09, LAND = .15, LATE = 1;    // быстрее глаза не успевают; дошли до точки, если перескочили дальше этого; столько успокаиваются; не перескочили за столько секунд: значит, уже там
constexpr double FARTHER = .2, SURELY = .45, SEEK = 2.4;           // новая точка дальше этой доли экрана: глаза должны перескочить; дальше второй: без перескока показ не засчитываем; столько секунд ждём, пока человек её найдёт
constexpr double WHILE = 600; constexpr int AGREE = 2;             // через столько секунд работы предлагаем проверить точность; столько согласных щелчков в новой позе, и взгляд снова работает
constexpr double MOVE = 3.2, OUT = .9, STUCK = 25;                 // столько снимаем движение головы и взгляд мимо экрана; рука так и не показалась
constexpr double AGO[2] = {.08, .4};                               // где человек смотрел перед щепотью: за столько секунд до неё
constexpr int STEADY = 25; constexpr size_t PAST = 4, SHORTS = 3;  // столько примет фона должны сойтись, чтобы остановить калибровку; помним столько полных калибровок и коротких проверок
bool still(const std::string& p) { return p == "main" || p == "short" || p == "test"; }
bool by_hand(const std::string& p) { return p == "area" || p == "relax" || p == "pinch"; }
bool moving(const std::string& p) { return p == "move" || p == "brow"; }
const std::vector<std::pair<const char*, Grid>> CELLS = {{"5x4", {5, 4}}, {"4x3", {4, 3}}, {"3x2", {3, 2}}};
const std::vector<std::string> PLACES = {"top", "low", "left", "right"};      // где камера: над экраном, под ним, слева, справа
template <class T> json maybe(const std::optional<T>& v) { return v ? json(*v) : json(nullptr); }
double wall_clock() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }
json pose_(const Face& d) { return rounded(d.pose(), 4); }
json move_(const fon::Move& q, int n) { return rounded(std::vector<double>{q.x, q.y, q.k, q.turn, double(q.n)}, n); }
double span(const std::vector<double>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end()); }
std::vector<double> yaws(const Shows& S) { std::vector<double> v; for (auto& s : S) if (s.pose) v.push_back((*s.pose)[3]); return v; }
double lids_(const Face& d) { return (d.b[0] + d.b[1]) / 2; }
json five(const json& r) { json d; for (auto k : {"med", "p90", "cells", "of", "word"}) d[k] = r[k]; return d; }
}

// ---------- одна калибровка ----------
void Session::point(const json& d) {
    auto num = [&](const char* k, double o) { return number(d, k) ? d[k].get<double>() : o; };
    auto whole = [&](const char* k) { return int(std::clamp(num(k, 0), -1e9, 1e9)); };
    auto text = [&](const char* k, const char* o) { return d.contains(k) && d[k].is_string() ? d[k].get<std::string>().substr(0, 12) : std::string(o); };
    t0 = clock_(), good.clear(), odd.clear(), pinches.clear(), hands = 0, sum = 0, last.reset(), came.reset(), why.clear(), done = weak = was = false;
    need = std::clamp(num("need", NEED), .3, 2.0), old = whole("old");      // old: этот показ вместо того, неудачного
    Point c{whole("id"), std::clamp(num("x", .5), -1.0, 2.0), std::clamp(num("y", .5), -1.0, 2.0), text("part", "main"), text("how", ""), whole("seat")};
    P2 go;
    if (at && still(c.part)) go = {at->x - c.x, .5 * (c.y - at->y)};      // картинка не зеркальная: вправо по экрану значит влево по ней
    double far = std::hypot(go.x, 1.2 * go.y);
    way = far > FARTHER ? std::optional(go) : std::nullopt, must = far > SURELY;
    at = still(c.part) || moving(c.part) ? std::optional(P2{c.x, c.y}) : std::nullopt;
    if (c.part == "edge") runs[c.id] = {t0, c.how, {}, {}};
    cur = c;
}
void Session::face(const FaceP& d, bool ok, double t, const Raw* raw) {
    if (!cur || done || by_hand(cur->part)) return;
    auto& c = *cur; double far = t - t0;
    why = ok ? "" : !d ? "face" : d->cover ? "hand" : d->cut ? "cut" : "blink";
    if (d && raw) {
        json p = json::array(), b = json::object(), m = json::array();
        for (int i : KEEP) for (double v : {raw->P[i].x, raw->P[i].y, raw->P[i].z}) p.push_back(std::llround(v * 1e4));
        for (int i = 0; i < 12; i++) m.push_back(rnd(raw->M[i], 4));
        for (auto& [k, v] : raw->blend) if (k.rfind("eye", 0) == 0) b[k] = rnd(v, 3);
        log.push_back(line({{"t", std::llround(t * 1000)}, {"id", c.id}, {"x", c.x}, {"y", c.y}, {"part", c.part}, {"how", c.how}, {"seat", c.seat}, {"ok", int(ok)}, {"f", rounded(d->f, 5)}, {"p", p}, {"m", m}, {"b", b}}));
    }
    if (c.part == "edge") {                                        // точка бежит: собираем всё, разберём потом
        if (d) runs[c.id].frames.push_back({t, row(*d), ok, d->pose()});
        return;
    }
    bool st = still(c.part);
    if (ok && (st || far > SETTLE)) {
        double step = last && t - *last < .2 ? t - *last : 1.0 / 30;      // редкие кадры не считаем за всё время между ними
        last = t;
        if (st) stand(d, t, step); else good.push_back({d, {}, step, t}), sum += step;
    } else if (!ok) last.reset();
    double want = moving(c.part) ? MOVE : c.part == "out" ? OUT : need; size_t few = moving(c.part) ? 14 : 5;
    if (sum >= want && good.size() >= few || far > (few == 5 ? MOST : 9)) {
        weak = weak && done || good.size() < few;
        if (!weak) keep(c);
        done = true;
    }
}
void Session::keep(const Point& c) {                               // показ удался: запоминаем его числа
    if (c.part == "out") { for (auto& g : good) {
            loose[c.how].push_back(row(*g.d));
            log.push_back(line({{"loose", c.how}, {"row", packed({c.part, c.x, c.y, c.how, 1, loose[c.how].back(), g.d->pose(), c.seat, c.id})}}));
        }
        return;
    }
    if (old) std::erase_if(shows, [&](auto& s) { return s.id == old; });
    auto add = [&](const std::vector<const Face*>& F) { Show s = show(c.part, c.x, c.y, F, c.how, c.seat); s.id = c.id, shows.push_back(s), log.push_back(line({{"show", packed(s)}, {"id", c.id}, {"old", old}})); };
    if (moving(c.part)) {
        std::vector<Shot> q;
        for (auto& g : good) q.push_back({g.t, *g.d, true});
        for (auto& F : pieces(q)) add(F);
    } else { std::vector<const Face*> F; for (auto& g : good) F.push_back(g.d.get()); add(F); }
}
P2 Session::middle() const { std::vector<double> x, y; for (size_t i = good.size() > 5 ? good.size() - 5 : 0; i < good.size(); i++) x.push_back(good[i].q.x), y.push_back(good[i].q.y); return {median(x), median(y)}; }
// Точку на экране записываем, только когда глаза на неё перескочили и встали. Живым глазам на это нужно 0,5–0,8 секунды, а бывает и больше.
// Перескочили ещё раз, поправились: считаем заново с нового места. Ушли не в ту сторону: ещё ищет точку, это время не записываем
void Session::stand(const FaceP& d, double t, double step) {
    P2 q{d->gx(), d->gy()};
    auto apart = [&](P2 a) { return std::max(std::abs(q.x - a.x), std::abs(q.y - a.y)); };
    if (t - t0 < REACT || !eye) { eye = q; return; }               // точка только появилась: глаза ещё на прежнем месте, запоминаем его
    if (!came && apart(*eye) > JUMP || came && !good.empty() && apart(middle()) > JUMP) {
        std::erase_if(odd, [&](auto& o) { return apart(o.q) > JUMP; });
        odd.push_back({d, q, step, t});
        if (odd.size() >= 2) {                                     // два кадра подряд, и оба в одном месте: это не шум
            if (!came && way && (q.x - eye->x) * way->x + (q.y - eye->y) * way->y < 0 && t - t0 < SEEK) { eye = q, odd.clear(); return; }      // посмотрел в другую сторону: ищет
            came = odd[0].t, good.clear(), odd.clear(), sum = 0;
        }
        return;
    }
    odd.clear();
    if (!came && must && t - t0 > SEEK) { done = weak = true; return; }      // точка далеко, а глаза так и не двинулись: человек задумался. Покажем её ещё раз
    if (came && t - *came > LAND || !came && t - t0 > (way ? SEEK : LATE)) good.push_back({d, q, step, t}), sum += step;
}
void Session::hand(const Track* m, double t, const Pinch& p) {     // кадр руки: удобная область, расслабленная кисть, щепоть
    if (!cur || done || !by_hand(cur->part)) return;
    double step = last ? std::min(.1, t - *last) : 0;
    last = t;
    if (p.on && !was && t - t0 > .3) pinches.push_back(rnd(t - t0, 2));
    was = p.on;
    bool seen = m && m->t == t;
    why = seen ? "" : "none";
    if (seen) {
        double x = 0, y = 0;
        for (int i : {0, 9, 13, 17}) x += m->q->l[i].x / 4, y += m->q->l[i].y / 4;
        hands++, sum += step;
        log.push_back(line({{"t", std::llround(t * 1000)}, {"part", cur->part}, {"x", rnd(x, 4)}, {"y", rnd(y, 4)}, {"s", rnd(m->q->size, 4)}, {"r", rnd(p.r, 3)}, {"r3", rnd(p.r3, 3)}, {"on", int(p.on)}}));
    }
    done = cur->part == "pinch" ? pinches.size() >= 3 : sum >= (cur->part == "area" ? 7 : 4);
}
json Session::state() {
    if (!cur) return {{"kind", kind}, {"id", -1}, {"p", 0}, {"why", ""}, {"done", false}};
    auto& part = cur->part;
    if (by_hand(part) && clock_() - t0 > STUCK) done = weak = true;      // здесь, а не в hand: камера могла совсем замолчать
    double want = moving(part) ? MOVE : part == "out" ? OUT : part == "area" ? 7 : part == "relax" ? 4 : need;
    double p = part == "pinch" ? pinches.size() / 3.0 : sum / want;
    return {{"kind", kind}, {"id", cur->id}, {"p", rnd(std::min(1.0, p), 3)}, {"why", why}, {"done", done}, {"weak", weak}, {"n", part == "pinch" || part == "relax" ? pinches.size() : 0}};
}
Shows Session::take(std::initializer_list<const char*> parts) const { Shows v; for (auto& s : shows) for (auto p : parts) if (s.part == p) v.push_back(s); return v; }

// ---------- настройки взгляда ----------
json EyeSet::dump() const { return {{"cells", cells}, {"far", far}, {"hold", hold}, {"dx", dx}, {"dy", dy}, {"dot", dot}, {"way", way}, {"aside", aside}, {"eyes", eyes}}; }
EyeSet EyeSet::good(const json& d, EyeSet o) {                     // проверенные
    auto num = [&](const char* k, double lo, double hi, double& v) { if (number(d, k)) v = rnd(std::clamp(d[k].get<double>(), lo, hi), 3); };
    num("far", 0, .6, o.far), num("hold", .05, 1, o.hold), num("dx", -.2, .2, o.dx), num("dy", -.2, .2, o.dy);
    auto yes = [&](const char* k, bool& v) { if (d.contains(k) && d[k].is_boolean()) v = d[k]; };
    yes("dot", o.dot), yes("aside", o.aside);
    auto text = [&](const char* k) { return d.contains(k) && d[k].is_string() ? d[k].get<std::string>() : std::string(); };
    std::string c = text("cells"), w = text("way"), e = text("eyes");
    if (c == "auto" || std::any_of(CELLS.begin(), CELLS.end(), [&](auto& q) { return c == q.first; })) o.cells = c;
    if (w == "A" || w == "B") o.way = w;
    if (e == "auto" || std::any_of(WHO.begin(), WHO.end(), [&](auto q) { return e == q; })) o.eyes = e;
    return o;
}

Eyes::Eyes(App& a, const fs::path& here, const fs::path& h, const fs::path& o, bool only) : journal(h, o), only(only), video(h, [&a] { return a.camera(); }, [&a] { return a.hands.slow(); }, [this, &a]() -> json {
          std::lock_guard g(a.busy);                               // для видео: какая точка калибровки сейчас на экране
          return cal && cal->cur ? json{{"id", cal->cur->id}, {"part", cal->cur->part}} : json::object();
      }),
      face(here / "face_landmarker.task", [&a] { return a.camera(); }, [&a] { return a.hands.slow(); }, [this](FaceP d, double t, const Raw* r) { seen(d, t, r); }), out(o), app(a), home(h / "vzglyad17"),
      wall([&a] { return a.camera(); }, [this] { return people(); }, [this, &a] { std::lock_guard g(a.busy); return !cal && (mode != "gaze" || a.hands.slow()); },
           [this](auto& q, double t, auto& s, const Camera* c, auto& b) { wall_seen(q, t, s, c, b); }) {
    json m = a.set.get("vz.mode");                                 // пусто: ещё не выбирал. only: запустили как «Только рука», выбранный раньше режим при этом не трогаем
    mode = only ? "hand" : m == "hand" || m == "gaze" ? m.get<std::string>() : "";
    json s = json::object();
    json usual = EyeSet().dump();
    for (auto& [k, v] : usual.items()) s[k] = a.set.get("vz." + k);
    set = EyeSet::good(s, {});
    leap.way = set.way;
    tune();
}
bool Eyes::quiet() { std::lock_guard g(app.busy); return cal && cal->kind != "hand"; }
void Eyes::change(const json& d) {
    std::lock_guard g(app.busy);
    EyeSet n = EyeSet::good(d, set);
    if (n.eyes != set.eyes) shift = std::make_shared<Shift>();     // другой глаз ошибается иначе: прежние щелчки не годятся
    else shift->move(n.dx - set.dx, n.dy - set.dy);
    json a = set.dump(), b = n.dump();
    for (auto& [k, v] : b.items()) if (v != a[k]) app.set.put("vz." + k, v);
    set = n, tune();
}
// Клетки и дальность переноса: как выбрал человек, а если «сам», то по точности. Взгляд неточный: клетки крупнее, и прыгает только далеко
void Eyes::tune() {
    double med = score.is_object() ? score.value("med", .08) : .08;
    leap.way = set.way, leap.hold = set.hold;
    leap.grid = med <= .05 ? GRID : Grid{3, 2};                    // верная клетка 9 раз из 10: средние получаются, только если взгляд очень точный
    for (auto& [k, v] : CELLS) if (set.cells == k) leap.grid = v;
    if (gaze) gaze->eyes = set.eyes;
    leap.own = set.far, leap.far = std::clamp(3 * med, 0.0, .45);
}

// ---------- режим и место камеры ----------
void Eyes::set_mode(const std::string& m) {                        // переключение на ходу: курсор остаётся на месте, зажатая кнопка живёт своей жизнью
    {
        std::lock_guard g(app.busy);
        if (cal) return;                                           // посреди калибровки режим не меняем
        if (away && !app.brain.held()) app.brain.skip();           // щепоть мимо экрана ещё решается: вместе с режимом она не проскочит
        mode = m, app.brain.ease = 1, leap.reset(), d.reset(), p.reset(), ok = away = false;
        if (!only) app.set.put("vz.mode", m);
        if (m == "gaze" && !gaze) load();
    }
    face.want(m == "gaze"), watch_wall();
    app.say(m == "gaze" ? "Рука и взгляд" : "Только рука");
}
std::string Eyes::place() {
    json p = app.set.get("vz.place", json::object()); auto c = app.camera();
    std::string k = c && p.is_object() && p.contains(c->id) && p[c->id].is_string() ? p[c->id].get<std::string>() : "";
    return std::count(PLACES.begin(), PLACES.end(), k) ? k : "top";
}
void Eyes::set_place(const std::string& k) {
    auto c = app.camera();
    if (!std::count(PLACES.begin(), PLACES.end(), k) || !c) return;
    json p = app.set.get("vz.place", json::object());
    if (!p.is_object()) p = json::object();
    p[c->id] = k, app.set.put("vz.place", p), load();
}
fs::path Eyes::file() {                                            // для каждой камеры, её места и монитора свой файл. Имя такое же, как в прежних версиях
    auto c = app.camera(); auto& m = app.monitors[0];
    std::string name = (c ? c->id : "") + "|" + place() + "|" + std::to_string((int)m.w) + "x" + std::to_string((int)m.h);
    return home / path8(word_name(name) + "-" + md5(name).substr(0, 6) + ".json");
}
double Eyes::aspect() { std::lock_guard g(app.busy); return app.monitors[0].h / app.monitors[0].w; }
void Eyes::load() {                                                // камера, её место или монитор сменились: берём свою калибровку. Перед работой нужна короткая проверка
    fs::path f; bool none;
    {
        std::lock_guard g(app.busy);
        if (cal) cal.reset(), face.fast = false;                   // камеру или экран сменили посреди калибровки: она больше ни к чему не подходит
        gaze.reset(), st = "need", score = map = nullptr, past.clear(), edges = Edges(), trial = false;
        wall.set(nullptr, true);
        shift = std::make_shared<Shift>(), off = {}, since.reset(), moved = lost = 0, wary.clear(), recent.clear();
        f = file();
        try {
            std::error_code e;
            if (!fs::exists(f, e) && !seeds()) take_old(f);             // калибровка из прежней версии: её файл не трогаем
            std::string text = get_file(f);
            if (!text.empty()) {
                json q = json::parse(text); std::vector<Past> P;
                for (auto& a : q.at("past")) { Past x{a.at("made"), a.at("kind"), {}}; for (auto& s : a.at("shows")) x.shows.push_back(unpacked(s)); P.push_back(x); }
                score = q.value("score", json()), map = q.value("map", json());
                if (!number(score, "med")) score = nullptr;
                if (P.empty()) throw std::runtime_error("в файле нет показов");
                for (auto& a : P) if (a.shows.empty()) throw std::runtime_error("в файле пустые показы");
                try { gaze = Gaze::load(q.at("gaze")); } catch (std::domain_error&) {      // калибровка снята прежней версией: точки те же, а считать взгляд научились лучше
                    auto [n, err] = [&] { auto last = P.back().shows; std::vector<Past> rest(P.begin(), P.end() - 1); return study(last, rest); }();
                    gaze = n;
                    json r = summary(P.back().shows, err); std::vector<Pose> known;
                    for (auto p = P.rbegin(); p != P.rend(); ++p) if (p->kind == "full") { for (auto& s : p->shows) if (s.pose) known.push_back(*s.pose); break; }
                    gaze->meet(known);
                    if (P.back().kind == "full") score = five(r), map = chart(misses(P.back().shows, err), aspect());
                    ::say("Взгляд: калибровка от прежней версии пересчитана по-новому");
                }
                Limits lim{}; std::vector<std::string> clear;
                json L = q.value("limits", json::object());
                for (int i = 0; i < 4; i++) { if (L.is_object() && number(L, SIDES[i])) lim[i] = L[SIDES[i]].get<double>(); }
                if (q.contains("clear") && q["clear"].is_array()) for (auto& s : q["clear"]) clear.push_back(s);
                edges = Edges(lim, clear), past = P, st = gaze->deep ? "short" : "old";      // old: снята до того, как взгляд научился смотреть на сами глаза
                wall.set(fon::load(q.value("fon", json())));
                made = q.value("made", ""), load_shift();
            }
        } catch (std::exception& e) {
            gaze.reset(), past.clear(), edges = Edges(), score = map = nullptr, st = "need";
            ::say(std::string("Калибровка взгляда не прочиталась, нужна новая: ") + e.what());
        }
        tune(), fix = Fixation(aspect()), leap.reset();
        none = !gaze && mode == "gaze";
    }
    if (none) std::thread([this, f] { win::name_thread_first(-1), revive(f); }).detach();
}
bool Eyes::take_old(const fs::path& f) {                           // калибровка прежней версии для этой же камеры
    std::error_code e;
    for (auto was : {"vzglyad9", "vzglyad8"}) if (auto old = home.parent_path() / was / f.filename(); fs::exists(old, e)) { fs::create_directories(home, e); return fs::copy_file(old, f, e); }
    return false;
}
bool Eyes::seeds() {                                               // в папке dannye есть полные калибровки с картинкой глаз
    std::error_code e;
    for (auto& f : fs::directory_iterator(out, e)) if (u8(f.path().filename()).rfind("full_", 0) == 0 && f.path().extension() == ".gz") return true;
    return false;
}
void Eyes::revive(fs::path h) {                                    // файла нет, но числа прошлых полных калибровок этой камеры лежат в папке dannye: учимся на них
    try {
        std::vector<fs::path> files; std::error_code e;
        for (auto& f : fs::directory_iterator(out, e)) if (auto n = u8(f.path().filename()); n.rfind("full_", 0) == 0 && f.path().extension() == ".gz") files.push_back(f.path());
        std::sort(files.begin(), files.end());
        if (files.size() > PAST) files.erase(files.begin(), files.end() - PAST);
        std::vector<Past> P; std::map<std::string, std::vector<Vec>> loose; auto c = app.camera(); Box m;
        { std::lock_guard g(app.busy); m = app.monitors[0]; }
        for (auto& f : files) {
            try {
                Recalled r = recall(f);
                if (c && (r.head["camera"] == c->name || r.head.value("any", false)) && r.head["place"] == place() && r.head["screen"][0].get<double>() == m.w && r.head["screen"][1].get<double>() == m.h && r.shows.size() >= 20) P.push_back({r.head["made"], "full", r.shows}), loose = r.loose;
            } catch (std::exception& e) { ::say("Не прочиталась прошлая калибровка " + u8(f.filename()) + ": " + e.what()); }
        }
        if (P.empty()) { { std::lock_guard g(app.busy); if (gaze || cal || file() != h) return; } if (take_old(h)) load(); return; }      // показы были от другой камеры
        std::vector<Past> rest(P.begin(), P.end() - 1); auto& last = P.back().shows;
        auto [n, err] = study(last, rest);
        std::vector<P2> inside; std::map<std::string, std::vector<P2>> away;
        for (size_t i = 0; i < last.size(); i++) if (still(last[i].part)) inside.push_back({last[i].x + err[i].x, last[i].y + err[i].y});
        for (auto& [k, v] : loose) away[k] = n->rows(v);
        auto [lim, clear] = Edges::learn(inside, {}, away);
        json r = summary(last, err);
        std::lock_guard g(app.busy);
        if (gaze || cal || file() != h) return;
        gaze = n, edges = Edges(lim, clear), st = n->deep ? "short" : "old", map = chart(misses(last, err), aspect()), score = five(r), past = P;
        tune(), leap.reset();
        ::say("Взгляд: взял прошлые калибровки, их " + std::to_string(P.size()));
    } catch (std::exception& e) { ::say(std::string("Прошлые калибровки не подошли: ") + e.what()); }
}
void Eyes::save() {
    std::lock_guard g(app.busy);
    if (!gaze || trial) return;
    std::error_code e;
    fs::create_directories(home, e);
    made = stamp();
    json P = json::array(), lim; auto c = app.camera();
    for (auto& q : past) { json s = json::array(); for (auto& a : q.shows) s.push_back(packed(a)); P.push_back({{"made", q.made}, {"kind", q.kind}, {"shows", s}}); }
    for (int i = 0; i < 4; i++) lim[SIDES[i]] = maybe(edges.limits[i]);
    if (!put_file(file(), line({{"v", 7}, {"made", made}, {"camera", c ? c->id : ""}, {"place", place()}, {"screen", {(int)app.monitors[0].w, (int)app.monitors[0].h}}, {"gaze", gaze->dump()}, {"limits", lim}, {"clear", edges.clear}, {"score", score}, {"map", map}, {"fon", fon::dump(wall.base())}, {"past", P}})))
        ::say("Калибровка не сохранилась");
}
void Eyes::save_shift() {                                          // щелчки, по которым взгляд подстроился, и виды фона при разном свете: маленький файл рядом с калибровкой
    std::lock_guard one(saving);
    json out; fs::path f;
    {
        std::lock_guard g(app.busy); std::error_code e;
        if (!gaze || trial || cal || !fs::exists(file(), e)) return;
        f = file().replace_extension(".sdvig");
        json known = json::array();
        for (auto& k : gaze->known) known.push_back(rounded(k, 3));
        out = {{"v", 1}, {"made", made}, {"at", wall_clock()}, {"off", {off.x, off.y, off.k, off.turn}}, {"unsure", since.has_value()}, {"q", shift->dump(clock_())}, {"known", known}, {"views", json::array()}};
    }
    for (auto& [v, q] : wall.last_views()) out["views"].push_back({fon::dump(v), move_(q, 5)});
    if (!put_file(f, line(out))) ::say("Подстройка не сохранилась");
}
void Eyes::load_shift() {                                          // подстройка с прошлого раза. Калибровка с тех пор новая: подстройка от старой не нужна
    try {
        std::string text = get_file(file().replace_extension(".sdvig"));
        if (text.empty()) return;
        json q = json::parse(text);
        if (q.at("made") != made) return;
        double ago = std::clamp(wall_clock() - q.at("at").get<double>(), 0.0, 3e6);
        shift->load(q.at("q"), clock_() - ago);
        std::vector<Six> K; bool good = true;
        for (auto& a : q.at("known")) { Six s; for (int i = 0; i < 6; i++) s[i] = a.at(i).get<double>(); good &= s.allFinite(), K.push_back(s); }
        if (!K.empty() && good) gaze->known = K;
        auto mv = [](const json& a) { return fon::Move{a.at(0), a.at(1), a.at(2), a.at(3), a.size() > 4 ? (int)a[4].get<double>() : 0}; };
        std::vector<Wall::View> V;
        for (auto& a : q.at("views")) if (!a.at(0).is_null() && a.at(1).size() == 5) V.push_back({fon::load(a[0]), mv(a[1])});
        wall.set_views(V);
        auto o = mv(q.at("off"));
        slide(-o.x, -o.y);                                         // в прошлый раз камера стояла не так, как при калибровке. Как стоит сейчас, скажет фон
        if (q.value("unsure", false) || fon::far_(o) > fon::MOVED) since = clock_();      // пока фон не показал, что камера на месте, взгляд курсор не переносит
    } catch (std::exception& e) { ::say(std::string("Подстройка с прошлого раза не прочиталась: ") + e.what()); }
}
void Eyes::slide(double dx, double dy) { if (gaze && (dx || dy)) gaze->slide(dx, dy), shift->slide(dx, dy); }      // камеру повернули: те же позы видны в другом месте кадра

// ---------- фон: сдвинулась камера или человек ----------
void Eyes::watch_wall() { bool need; { std::lock_guard g(app.busy); need = mode == "gaze" || cal; } if (need) wall.start(); }
Wall::People Eyes::people() {                                      // где человек в кадре: его из фона вырезаем
    std::lock_guard g(app.busy);
    Wall::People q;
    if (d) q.face = fon::Head{d->x(), d->y(), d->s()};
    if (clock_() - app.now_hands.first < 1) for (auto& h : app.now_hands.second) {
        std::array<double, 4> b{9, 9, -9, -9};
        for (auto& a : h->points) b = {std::min(b[0], a.x), std::min(b[1], a.y), std::max(b[2], a.x), std::max(b[3], a.y)};
        q.hands.push_back(b);
    }
    return q;
}
void Eyes::wall_seen(const Wall::Moves& q, double t, const Wall::Moves& s, const Camera* c, const fon::MarksP& base) {      // q: на сколько фон уехал с калибровки, пусто: его не узнать; s: на сколько он уехал с начала нынешней калибровки
    bool keep_ = false;
    {
        std::lock_guard g(app.busy);
        if (c != app.camera().get() || base != wall.base()) return;      // пока считали, сменили камеру или калибровку: это уже не про них
        if (cal) {
            if (cal->kind != "hand") {
                cal->log.push_back(line({{"t", std::llround(t * 1000)}, {"fon", q ? move_(*q, 4) : json()}, {"since", s ? move_(*s, 4) : json()}}));
                cal->same = std::max(cal->same, s ? s->n : 0);
                cal->slid = s && s->n >= std::max(STEADY * 1.0, cal->same / 2.0) && fon::far_(*s) > 1.5 * fon::MOVED ? cal->slid + 1 : 0;
                if (cal->slid == 1) soon();
            }
        } else if (!q) lost++;                                     // фон не узнать: темно или его закрыли. Был сдвиг, значит, верим ему, пока не увидим другое
        else {
            lost = 0;
            moved = fon::apart(*q, off) > fon::MOVED ? moved + 1 : 0;
            if (since && home_() && fon::far_(*q) <= fon::MOVED) since.reset();      // камера на месте
            if (moved == 1) soon();                                // сдвинулась? Перепроверяем сразу, а не через две секунды
            else if (moved >= 2) {
                slide(q->x - off.x, q->y - off.y);
                bool back = fon::far_(*q) <= fon::MOVED;           // вернули на место
                off = back ? fon::Move{} : *q, off.n = 0, moved = 0;
                since = back ? std::nullopt : std::optional(clock_());
                recent.clear();                                    // взгляд до сдвига и щелчок после него вместе не сравниваем
                if (st == "on" && mode == "gaze") app.say(back ? "Камера снова на месте" : "Камера сдвинулась");
            }
        }
        if (clock_() - kept > 60) kept = clock_(), keep_ = true;
    }
    if (keep_) journal.save(), save_shift();                       // заодно, подальше от руки, пишем журнал
}
void Eyes::soon() { std::thread([this] { std::this_thread::sleep_for(std::chrono::milliseconds(400)); wall.poke(); }).detach(); }

// ---------- лицо ----------
void Eyes::seen(const FaceP& got, double t_, const Raw* raw) {
    std::lock_guard g(app.busy);
    if (mode != "gaze" && !cal) return;
    double t = t_; FaceP n; ok = false;
    if (got) {
        auto f = std::make_shared<Face>(*got);
        f->cover = std::abs(t - app.now_hands.first) < .2 && covered(*f, app.now_hands.second);
        f->lids = lids_(*f);
        lids.push_back(f->lids);
        if (lids.size() > 450) lids.pop_front();
        auto [was, at] = lid;
        bool quick = 0 < t - at && t - at < .3 && std::abs(f->lids - was) / (t - at) > 2;      // веки прямо сейчас закрываются или открываются
        lid = {f->lids, t};
        f->shut = f->lids > std::min(.85, std::max(CLOSED, percentile({lids.begin(), lids.end()}, 30) + .4));      // прикрыты наполовину: это взгляд вниз, а не закрытые глаза
        if (f->shut) blink = t;
        ok = !f->shut && !f->cover && !f->cut && !quick && t - blink > .12;
        if (raw) {
            line_ = json::array();
            auto put = [&](int i) { line_.push_back(rnd(raw->P[i].x, 3)), line_.push_back(rnd(raw->P[i].y, 3)); };
            for (size_t i = 0; i < FACE_LINE.size(); i += 2) put(FACE_LINE[i]);
            put(1);
        }
        n = f;
    }
    d = n, this->t = t;
    if (cal) return cal->face(d, ok, t, d ? raw : nullptr);
    if (st != "on" || !gaze) { p.reset(); return; }
    if (!d) { away = edges.step({}, t), p.reset(); return; }
    if (!ok) { if (d->cover || d->cut) away = edges.step({}, t); return; }      // рука закрыла глаза или они вышли за край кадра: куда смотрит, не знаем, щелчкам не мешаем. Моргнул: оставляем как было
    P2 a = gaze->at(*d); Pose pose = d->pose();
    auto [fx, sd] = shift->step(pose, t);
    fixed = fx, p = P2{a.x + set.dx - fx.x, a.y + set.dy - fx.y};
    this->far = std::hypot(sd.x, sd.y * aspect());
    double alien = gaze->away(*d);
    if (alien > STRANGE / 2 && shift->agree(pose, t, aspect()) >= AGREE) gaze->meet({pose, pose, pose}), alien = 0;      // в этой позе он работает, и взгляд в ней проверен щелчками: теперь она знакомая
    bool strange = alien > STRANGE;                                // так человек ещё не сидел, и щелчков в этой позе пока мало
    fresh = strange ? std::optional(nz(fresh.value_or(0), t)) : std::nullopt;
    if (since && shift->agree(pose, t, aspect(), *since) >= AGREE) since.reset(), app.say("Взгляд подстроился");      // камеру сдвинули, но щелчки уже показали, куда он смотрит на самом деле
    bool cam = since.has_value();
    wary = cam ? "cam" : strange && t - *fresh > 2 ? "pose" : "";
    err = cam || strange ? WORST : gaze->doubt(*p, far);
    auto& b = gaze->box;                                           // голова повёрнута сильно дальше, чем в калибровке: человек отвернулся
    auto beyond = [](std::pair<double, double> r, double v) { return !(r.first - .35 < v && v < r.second + .35); };
    bool turned = beyond(b[0], d->yaw()) || beyond(b[1], d->pitch()), sure = turned && !edges.clear.empty();
    away = edges.step(sure || err < WORST ? p : std::nullopt, t, sure, far);      // не уверен: не запрещаем
    if (!turned) {
        fix.step(*p, t), recent.push_back({t, fix.point(), fix.long_(), d, fixed});
        if (recent.size() > 60) recent.pop_front();
    }
    app.rows.push_back({t, line({{"t", std::llround(t * 1000)}, {"eye", {rnd(p->x, 4), rnd(p->y, 4)}}, {"err", rnd(err, 3)}, {"f", rounded(d->f, 4)}})});
}
std::optional<Looking> Eyes::look() {
    auto c = fix.point();
    if (!ok || !c || edges.out(*c, far) || fix.fix.empty()) return {};      // глаз сейчас не видно или он смотрит за край
    return Looking{c->x, c->y, fix.long_(), fix.spread(), fix.fix.back().first, err};
}

// ---------- рука ----------
std::vector<Cmd> Eyes::after(std::vector<Cmd> ev, double t) {      // после каждого кадра руки. Может добавить перенос курсора или убрать щелчок мимо экрана
    Brain& b = app.brain;
    const Track* m = b.one.mine && b.one.mine->t == t ? b.one.mine.get() : nullptr;
    if (st != "on" || !app.on) { b.ease = 1, leap.reset(); return ev; }      // до паузы и после неё это разные движения
    Box S = app.monitors[0];
    bool main = S.x <= b.pos.x && b.pos.x < S.x + S.w && S.y <= b.pos.y && b.pos.y < S.y + S.h;      // курсор на другом мониторе: туда человек и смотрит, это не «мимо экрана»
    auto press = [](Do k) { return k == Do::click || k == Do::dbl || k == Do::down || k == Do::rdown || k == Do::mdown || k == Do::middle; };
    if (set.aside && away && main && t - this->t < .5 && std::any_of(ev.begin(), ev.end(), [&](auto& e) { return press(e.k); })) {
        std::erase_if(ev, [](auto& e) { return e.k != Do::up && e.k != Do::rup && e.k != Do::mup && e.k != Do::roll; });
        b.skip(), app.say("Смотришь мимо экрана"), leap.reset();   // в этот миг и курсор не переносим
        json more{{"at", {std::llround(b.pos.x), std::llround(b.pos.y)}}};
        more.update(about()), journal.add("ban", t, S.w, more);
    }
    for (auto& e : ev) if (e.k == Do::click || e.k == Do::rdown) learn(e, t);
    P2 was = b.pos;
    if (auto to = leap.step(b, m, t, look(), S, clock_() - app.mouse.user)) {
        ev.push_back(b.leap(to->x, to->y, t));
        flash = {clock_(), b.pos};
        auto c = look();
        leapt = Leapt{t, {rnd(c->x, 4), rnd(c->y, 4)}, d};
        json more{{"from", {std::llround(was.x), std::llround(was.y)}}, {"to", {std::llround(b.pos.x), std::llround(b.pos.y)}}, {"hand", {rnd(b.p.x, 3), rnd(b.p.y, 3)}}, {"v", rounded(brief(*d), 4)}};
        more.update(about()), journal.add("leap", t, S.w, more);
        app.rows.push_back({t, line({{"t", std::llround(t * 1000)}, {"ev", "leap"}, {"x", std::llround(b.pos.x)}, {"y", std::llround(b.pos.y)}, {"look", {rnd(c->x, 3), rnd(c->y, 3)}}})});
    }
    journal.step(t, b.pos, b.p, b.ease, ok && t - this->t < .3 && p && err < Leap::UNSURE && !edges.out(*p, far));
    return ev;
}
json Eyes::about() {                                               // что взгляд знал о себе в этот миг: для журнала
    return {{"eye", p ? json{rnd(p->x, 4), rnd(p->y, 4)} : json()}, {"err", rnd(err, 3)}, {"far", rnd(far, 3)}, {"why", wary}, {"fix", {rnd(fixed.x, 4), rnd(fixed.y, 4)}}, {"pose", d ? pose_(*d) : json()}};
}
void Eyes::learn(const Cmd& e, double t) {                         // щёлкнул: перед щепотью он почти наверняка смотрел туда
    Box S = app.monitors[0]; const Recent* o = nullptr;
    auto ago = [&](auto& q) { return AGO[0] < t - q.t && t - q.t < AGO[1]; };
    for (auto& q : recent) if (!o && ago(q) && q.long_ > .18) o = &q;
    json note{{"screen", {(int)S.x, (int)S.y, (int)S.w, (int)S.h}}};      // всё, что нужно, чтобы потом посчитать, помогла бы подстройка по этому щелчку
    note.update(about());
    if (o) note["look"] = o->p ? json{rnd(o->p->x, 4), rnd(o->p->y, 4)} : json(), note["long"] = rnd(o->long_, 2), note["v"] = rounded(brief(*o->d), 4), note["was"] = pose_(*o->d);
    if (leapt && t - leapt->t < 6) note["leap"] = {rnd(t - leapt->t, 2), {leapt->look.x, leapt->look.y}, rounded(brief(*leapt->d), 4)};
    bool game = win::full();
    if (game) note["full"] = true;                                 // игра или видео на весь экран
    journal.click(t, {e.x, e.y}, note);
    P2 at{(e.x - S.x) / S.w, (e.y - S.y) / S.h};
    if (!o || !o->p || game || at.x < 0 || at.x > 1 || at.y < 0 || at.y > 1) return;
    P2 L = *o->p;
    for (auto& q : recent) if (ago(q) && q.p && fix.far(*q.p, L) > fix.jump) return;      // пока сводил пальцы, взгляд перескочил: на что щёлкал, непонятно
    shift->click(o->d->pose(), t, {L.x + o->fixed.x - at.x, L.y + o->fixed.y - at.y}, at);
}

// ---------- калибровка ----------
json Eyes::start(const std::string& kind) {
    bool gaze_;
    {
        std::lock_guard g(app.busy);                               // выключаем руку и начинаем одним шагом: иначе учебная щепоть могла бы щёлкнуть
        app.turn(false), gaze_ = mode == "gaze";
        cal = std::make_shared<Session>(kind, file()), face.fast = kind != "hand";
    }
    if (kind != "hand") wall.mark_new(), face.want(true), watch_wall(), wall.poke();
    else if (!gaze_) face.want(false);
    return {{"ok", true}};
}
json Eyes::point(const json& d) { std::lock_guard g(app.busy); if (cal) cal->point(d); return {{"ok", bool(cal)}}; }
std::vector<std::array<double, 3>> Eyes::misses(const Shows& S, const std::vector<P2>& e) {
    std::vector<std::array<double, 3>> v;
    for (size_t i = 0; i < S.size(); i++) if (still(S[i].part)) v.push_back({S[i].x, S[i].y, std::hypot(e[i].x, e[i].y * aspect())});
    return v;
}
static double mid(const std::vector<std::array<double, 3>>& v, bool mean) { std::vector<double> m; double s = 0; for (auto& q : v) m.push_back(q[2]), s += q[2]; return mean ? s / m.size() : median(m); }
json Eyes::summary(const Shows& S, const std::vector<P2>& e) {     // итог по точкам, которых модель не видела
    std::vector<P2> P, Y;
    for (size_t i = 0; i < S.size(); i++) if (still(S[i].part)) P.push_back({S[i].x + e[i].x, S[i].y + e[i].y}), Y.push_back({S[i].x, S[i].y});
    return result(P, Y, aspect());
}
std::pair<GazeP, std::vector<P2>> Eyes::study(const Shows& S, const std::vector<Past>& P) {
    auto n = std::make_shared<Gaze>(aspect(), app.wide);
    { std::lock_guard g(app.busy); n->eyes = set.eyes; }
    std::vector<const Shows*> all;
    for (auto& q : P) all.push_back(&q.shows);
    all.push_back(&S);
    auto e = n->fit(all);
    return {n, e};
}
json Eyes::check() {                                               // точки сняты: какие показы не похожи на остальные и их надо повторить
    std::shared_ptr<Session> c; Shows S; std::vector<Past> P;
    { std::lock_guard g(app.busy); c = cal, P = past; if (c) S = c->take({"main"}); }
    if (!c) return {{"ok", false}, {"why", "gone"}};
    if (S.size() < 8) return {{"ok", false}, {"why", "few"}};
    auto miss = misses(S, study(S, P).second);
    double edge = std::max(.1, 2.7 * mid(miss, false));
    std::vector<size_t> bad;
    for (size_t i = 0; i < miss.size(); i++) if (miss[i][2] > edge) bad.push_back(i);
    std::stable_sort(bad.begin(), bad.end(), [&](size_t a, size_t b) { return miss[a][2] > miss[b][2]; });
    if (bad.size() > 6) bad.resize(6);
    json out = json::array();
    for (size_t i : bad) out.push_back({{"id", S[i].id}, {"x", S[i].x}, {"y", S[i].y}});
    std::lock_guard g(app.busy);
    c->again += (int)bad.size();
    return {{"ok", true}, {"again", out}};
}
json Eyes::fit() {                                                 // точки и движения головы сняты: первая модель. Она нужна, чтобы разобрать проход по краю
    std::shared_ptr<Session> c; Shows S; std::vector<Past> P;
    { std::lock_guard g(app.busy); c = cal, P = past; if (c) S = c->take({"main", "move"}); }
    if (!c) return {{"ok", false}, {"why", "gone"}};
    std::set<std::pair<double, double>> places;
    for (auto& s : S) places.insert({rnd(s.x, 2), rnd(s.y, 2)});
    if (places.size() < 9 || S.size() < 12) return {{"ok", false}, {"why", "few"}};
    try {
        auto [n, err] = study(S, P);
        std::lock_guard g(app.busy);
        c->fit = n;
        return {{"ok", true}, {"err", rnd(mid(misses(S, err), false), 4)}, {"turned", rnd(span(yaws(c->take({"move"}))), 3)}};
    } catch (std::exception& e) { ::say(std::string("Калибровка не посчиталась: ") + e.what()); return {{"ok", false}, {"why", "math"}}; }
}
json Eyes::track(const json& d) {                                  // проход по краю: окно присылает, где была точка в каждый миг
    std::shared_ptr<Session> c; std::map<int, Session::Run> R; GazeP n;
    {
        std::lock_guard g(app.busy);
        c = cal;
        if (!c || !c->fit) return {{"ok", false}, {"why", "gone"}};
        if (d.contains("runs") && d["runs"].is_array()) for (auto& r : d["runs"]) {
            if (!number(r, "id") || !r.contains("path") || !r["path"].is_array()) continue;
            auto q = c->runs.find(int(std::clamp(r["id"].get<double>(), -1e9, 1e9))); json path = json::array();
            for (auto& a : r["path"]) if (a.is_array() && a.size() == 3 && a[0].is_number() && a[1].is_number() && a[2].is_number()) path.push_back(a);
            if (q == c->runs.end() || path.size() <= 5 || !q->second.path.empty()) continue;
            for (auto& a : path) q->second.path.push_back({q->second.t0 + a[0].get<double>() / 1000, a[1], a[2]});
            c->log.push_back(line({{"path", path}, {"id", q->first}, {"part", "edge"}, {"how", q->second.how}, {"t", std::llround(q->second.t0 * 1000)}}));
        }
        R = c->runs, n = c->fit;
    }
    Border T(*n, aspect());
    for (auto& [_, r] : R) if (!r.path.empty()) T.add(r.path, r.frames);
    Shows S = T.solve();
    json good; for (auto& [k, v] : T.good) good[k] = v;
    std::lock_guard g(app.busy);
    std::erase_if(c->shows, [](auto& s) { return s.part == "edge"; });
    for (auto& s : S) s.id = -1, c->shows.push_back(s);
    c->about["edge"] = {{"lag", rnd(T.lag, 3)}, {"good", good}, {"n", S.size()}};
    return {{"ok", true}, {"bad", T.bad()}, {"lag", rnd(T.lag, 3)}, {"good", good}};
}
json Eyes::end() {
    std::shared_ptr<Session> c; std::optional<Session> S; std::vector<Past> P; GazeP old;
    { std::lock_guard g(app.busy); c = cal, P = past, old = gaze; if (c) S = *c; }      // считаем на копии: рука и лицо в это время живут своей жизнью
    if (!c) return {{"ok", false}, {"fail", "gone"}};
    if (c->kind == "hand") return end_hand(c);
    End r;
    try { r = c->kind == "full" || c->kind == "fast" ? end_full(*S, P) : c->kind == "more" ? end_more(*S, P) : c->kind == "short" ? end_short(*S, P, old) : end_test(*S); }
    catch (std::exception& e) { ::say(std::string("Калибровка не посчиталась: ") + e.what()); r = {{{"ok", false}, {"fail", "math"}}, {}}; }
    {
        std::lock_guard g(app.busy);
        if (cal != c || file() != c->home) {                       // пока считали, сменили камеру или экран
            cal.reset(), face.fast = false;
            return {{"ok", false}, {"fail", "gone"}};
        }
        if (r.fresh) {
            auto& n = *r.fresh;
            gaze = n.gaze, past = n.past, st = n.st;
            if (n.edges) edges = *n.edges;
            if (n.score) score = *n.score;
            if (n.map) map = *n.map;
            if (n.trial) trial = *n.trial;
            if ((c->kind == "full" || c->kind == "fast") && !trial && (set.dx || set.dy)) change({{"dx", 0.0}, {"dy", 0.0}});      // новая калибровка сама убирает сдвиг
            tune();
        } else if (c->kind == "short" && r.out.contains("err")) st = "off";      // поправка не помогла: предлагаем полную
        fix = Fixation(aspect()), recent.clear();
        if (r.fresh) shift = std::make_shared<Shift>();            // новая калибровка уже учла всё, что показывали щелчки
        leap.reset();
        r.out["st"] = st;
        if (r.fresh) {
            if (c->kind != "more") wall.learn(), off = {}, since.reset();      // камера теперь стоит так
            moved = 0, wary.clear();
        }
    }
    note(c, r.out);
    stop();
    if (r.fresh && !trial) save(), save_shift();
    return r.out;
}
Eyes::End Eyes::end_full(Session& c, const std::vector<Past>& P) { // полная: сначала честная проверка на новых точках, потом учим на всём, что сняли
    Shows base = c.take({"main", "move"}), T = c.take({"test"}), E = c.take({"edge"});
    if (!c.fit || T.size() < 6) return {{{"ok", false}, {"fail", "few"}}, {}};
    auto rows = [](const Shows& S) { std::vector<Vec> v; for (auto& s : S) v.push_back(s.v); return v; };
    auto put = [](Shows a, const Shows& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
    std::vector<P2> Y, best; for (auto& s : T) Y.push_back({s.x, s.y});
    double least = 1e9; bool use = false; json tries;
    for (bool e : {false, true}) {                                 // проход по краю берём для точности, только если с ним не хуже
        if (e && E.size() < 6) continue;
        Shows S = e ? put(base, E) : base;
        auto [n, err] = study(S, P);
        auto R = n->rows(rows(T));
        double m = mid(misses(S, err), true), far = 0;             // каждую точку предсказывает модель, которая её не видела. Проверочные точки в выборе не участвуют: по ним потом честно говорим точность
        if (n->apart) m = (m + mid(misses(S, *n->apart), true)) / 2;      // второй экзамен: модель не видела всю позу целиком. Так честнее: потом человек сядет ещё как-нибудь
        for (size_t i = 0; i < T.size(); i++) far += std::hypot(R[i].x - T[i].x, (R[i].y - T[i].y) * aspect()) / T.size();
        tries[e ? "edge" : "точки"] = {rnd(m, 4), rnd(far, 4)};
        if (m < least) least = m, use = e, best = R;
    }
    json r = result(best, Y, aspect());
    std::vector<Six> known; std::vector<double> work;
    for (auto& s : base) if (s.pose) known.push_back(spot(*s.pose));
    for (auto& s : T) if (s.how == "moved" && s.pose && !known.empty()) work.push_back(near3(known, spot(*s.pose)));
    c.about["work"] = work.empty() ? json() : json(rnd(median(work), 3));      // рабочая поза: далеко ли она от поз калибровки
    Shows S = put(use ? put(base, E) : base, T);
    auto [n, err] = study(S, P);
    std::vector<P2> inside; std::map<std::string, std::vector<P2>> on, away;
    for (auto q : {&err, n->apart ? &*n->apart : nullptr}) if (q) for (size_t i = 0; i < S.size(); i++) if (still(S[i].part)) inside.push_back({S[i].x + (*q)[i].x, S[i].y + (*q)[i].y});      // с незнакомой позой взгляд съезжает: граница «мимо экрана» это учитывает
    if (use) { for (size_t i = 0; i < S.size(); i++) if (S[i].part == "edge") on[S[i].how].push_back({S[i].x + err[i].x, S[i].y + err[i].y}); }
    else if (!E.empty()) { auto Q = n->rows(rows(E)); for (size_t i = 0; i < E.size(); i++) on[E[i].how].push_back(Q[i]); }
    for (auto& [k, v] : c.loose) away[k] = n->rows(v);
    auto [lim, clear] = Edges::learn(inside, on, away);
    bool weak = r["word"] == "bad";
    New f{n, P, weak ? "weak" : "on", Edges(lim, clear), five(r), chart(misses(S, err), aspect()), weak};
    if (!weak) {
        std::erase_if(f.past, [](auto& q) { return q.kind != "full"; });
        if (f.past.size() > PAST - 1) f.past.erase(f.past.begin(), f.past.end() - (PAST - 1));
        f.past.push_back({c.made, "full", S});
    }
    for (std::string how : {"same", "moved"}) {                    // отдельно: в той же позе и после того, как пересел
        std::vector<P2> a, b;
        for (size_t i = 0; i < T.size(); i++) if (T[i].how == how) a.push_back(best[i]), b.push_back(Y[i]);
        c.about[how] = halves(a, b, aspect());
    }
    json out{{"ok", true}}, trust;
    for (int i = 0; i < 3; i++) trust[WHO[i]] = n->trust[i];
    out.update(r), out["map"] = *f.map, out["sides"] = clear, out["turned"] = rnd(span(yaws(c.take({"move"}))), 3), out["tries"] = tries, out["use"] = use ? json{"edge"} : json::array(), out["trust"] = trust, out["again"] = c.again;
    out.update(c.about), out["best"] = n->info;
    { std::lock_guard g(app.busy); checked = clock_(); if (cal) cal->about = c.about; }
    return {out, f};
}
Eyes::End Eyes::end_more(Session& c, std::vector<Past> P) {        // добрали точки в слабых местах: прибавляем к последней полной калибровке
    Shows S = c.take({"main"}); int at = -1;
    for (size_t i = 0; i < P.size(); i++) if (P[i].kind == "full") at = (int)i;
    if (S.size() < 3 || at < 0) return {{{"ok", false}, {"fail", "few"}}, {}};
    P[at].shows.insert(P[at].shows.end(), S.begin(), S.end());
    std::vector<Past> rest = P;
    rest.erase(rest.begin() + at);
    auto [n, err] = study(P[at].shows, rest);
    json r = summary(P[at].shows, err), m = chart(misses(P[at].shows, err), aspect()), last = json::array();
    for (size_t i = r["points"].size() - S.size(); i < r["points"].size(); i++) last.push_back(r["points"][i]);
    r["points"] = last;
    bool weak = r["word"] == "bad";
    json out{{"ok", true}};
    out.update(r), out["map"] = m, out["sides"] = edges.clear, out["turned"] = 9, out["more"] = true;
    return {out, New{n, P, weak ? "weak" : "on", {}, five(r), m, weak}};
}
Eyes::End Eyes::end_short(Session& c, const std::vector<Past>& P, GazeP old) {      // короткая: точки прибавляются к памяти, и модель сразу учится заново. Новая посадка и сдвинутая камера это отдельный сдвиг
    Shows S = c.take({"short"});
    if (S.size() < 6 || P.empty()) return {{{"ok", false}, {"fail", "few"}}, {}};
    auto [n, err] = study(S, P);
    n->known = old ? old->known : std::vector<Six>{};              // позы, в которых взгляд уже проверен, остаются знакомыми. Камеру сдвинули: они уже переехали вместе с фоном
    std::vector<Pose> K; std::vector<double> m;
    for (auto& s : S) if (s.pose) K.push_back(*s.pose);
    n->meet(K);
    for (auto& q : misses(S, err)) m.push_back(q[2]);
    double med = median(m), p80 = percentile(m, 80); bool good = med < .10 && p80 < .20;
    End r{{{"ok", good}, {"err", rnd(med, 4)}, {"p80", rnd(p80, 4)}}, {}};
    if (good) {
        New f{n, {}, "on", {}, {}, {}, {}}; size_t all = 0, k = 0;
        for (auto& q : P) all += q.kind == "short";
        for (auto& q : P) if (q.kind == "full" || q.kind == "short" && ++k > all - std::min(all, SHORTS - 1)) f.past.push_back(q);
        f.past.push_back({c.made, "short", S}), r.fresh = f;
    }
    return r;
}
Eyes::End Eyes::end_test(Session& c) {
    Shows T = c.take({"test"});
    std::lock_guard g(app.busy);
    if (T.size() < 6 || !gaze) return {{{"ok", false}, {"fail", "few"}}, {}};
    double t = clock_(); std::vector<P2> P, Y; std::vector<double> fx, fy, k; std::vector<Vec> V;
    for (auto& s : T) V.push_back(s.v);
    auto R = gaze->rows(V);
    for (size_t i = 0; i < T.size(); i++) {
        P2 f = shift->want(*T[i].pose, t).first;
        fx.push_back(f.x), fy.push_back(f.y), P.push_back({R[i].x - f.x + set.dx, R[i].y - f.y + set.dy}), Y.push_back({T[i].x, T[i].y});
        if (!gaze->known.empty()) k.push_back(near3(gaze->known, spot(*T[i].pose)));
    }
    json out{{"ok", true}};
    out.update(result(P, Y, aspect()));
    out["now"] = halves(P, Y, aspect()), out["ago"] = checked ? json(rnd((t - checked) / 60, 1)) : json(), checked = t;
    out["strange"] = k.empty() ? json() : json(rnd(median(k), 3)), out["wary"] = wary, out["fix"] = {rnd(median(fx), 4), rnd(median(fy), 4)}, out["taught"] = shift->q.size(), out["cam"] = {rnd(off.x, 3), rnd(off.y, 3), rnd(off.k, 3), rnd(off.turn, 3)};
    return {out, {}};
}
json Eyes::weak() {                                                // клетки, где взгляд неточный, и новые точки в них
    std::lock_guard g(app.busy);
    std::vector<json> bad;
    if (map.is_array()) for (auto& q : map) if (q["word"] == "bad") bad.push_back(q);
    std::stable_sort(bad.begin(), bad.end(), [](auto& a, auto& b) { return a["miss"].template get<double>() > b["miss"].template get<double>(); });
    if (bad.size() > 4) bad.resize(4);
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<double> u(.15, .85);
    json pts = json::array();
    for (int k = 0; k < 3; k++) for (auto& q : bad) pts.push_back({(q["i"].get<int>() + u(rng)) / GRID.x, (q["j"].get<int>() + u(rng)) / GRID.y});
    return {{"ok", !pts.empty()}, {"points", pts}, {"cells", bad.size()}};
}
json Eyes::end_hand(const std::shared_ptr<Session>& c) {           // удобная область говорит, какая нужна скорость: чтобы рука проходила весь экран, не выходя из неё
    std::map<std::string, std::vector<json>> by; json out{{"ok", false}, {"lies", 0}, {"pinch", 0}};
    {
        std::lock_guard g(app.busy);
        for (auto& l : c->log) { json d = json::parse(l); by[d["part"]].push_back(d); }
        out["now"] = app.brain.speed;
    }
    auto col = [&](const char* k) { std::vector<double> v; for (auto& d : by["area"]) v.push_back(d[k]); return v; };
    if (by["area"].size() > 30) {
        double s = median(col("s")), w = (percentile(col("x"), 95) - percentile(col("x"), 5)) / s, h = (percentile(col("y"), 95) - percentile(col("y"), 5)) / s;
        double v = 4 / std::max(1.2, std::min(w, h * 16 / 9 * 1.15)) * 1.05;
        out["ok"] = true, out["wide"] = rnd(w, 2), out["tall"] = rnd(h, 2), out["speed"] = std::nearbyint(std::clamp(v, .7, 2.0) * 20) / 20;
    }
    for (auto [k, part] : {std::pair{"lies", "relax"}, {"pinch", "pinch"}}) { int n = 0; auto& q = by[part]; for (size_t i = 1; i < q.size(); i++) n += q[i]["on"] == 1 && q[i - 1]["on"] == 0; out[k] = n; }
    json h;
    for (auto k : {"wide", "tall", "speed", "lies", "pinch"}) h[k] = out.value(k, json());
    app.set.put("vz.hand", h);
    note(c, out), stop();
    return out;
}
json Eyes::stop() {
    bool gaze_;
    { std::lock_guard g(app.busy); cal.reset(), face.fast = false, gaze_ = mode == "gaze"; }
    face.want(gaze_);
    return {{"ok", true}};
}
void Eyes::note(const std::shared_ptr<Session>& c, json r) {       // все числа калибровки в файл для разбора. Видео и картинок нет
    std::string text;
    {
        std::lock_guard g(app.busy); auto cam = app.camera(); json lim, order = json::array();
        for (int i = 0; i < 4; i++) lim[SIDES[i]] = maybe(edges.limits[i]);
        for (auto k : ORDER) order.push_back(k);
        text = json{{"v", 1}, {"kind", "vzglyad-" + c->kind}, {"made", c->made}, {"camera", cam ? cam->name : ""}, {"frame", {app.size.first, app.size.second}}, {"place", place()}, {"screen", {(int)app.monitors[0].w, (int)app.monitors[0].h}}, {"order", order}, {"keep", KEEP}, {"app", VERSION}, {"out", r},
                    {"gaze", gaze && c->kind != "hand" ? gaze->dump() : json()}, {"limits", lim}, {"clear", edges.clear}, {"face_ms", rnd(face.ms, 1)}, {"face_fps", rnd(face.fps, 1)}}.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
        for (auto& l : c->log) text += l + "\n";
    }
    std::thread([text, f = out / (c->kind + "_" + c->file + ".gz"), dir = out] {
        std::error_code e;
        fs::create_directories(dir, e);
        if (!put_file(f, gz(text))) ::say("Данные калибровки не записались");
    }).detach();
}
json Eyes::skip() { std::lock_guard g(app.busy); if (gaze) st = "on"; return {{"ok", bool(gaze)}}; }      // человек не хочет короткую калибровку: работаем со старой

// ---------- для окна ----------
json Eyes::state() {
    std::lock_guard g(app.busy);
    double t = clock_(); FaceP f = t - this->t < .6 ? d : nullptr;
    json o{{"mode", mode}, {"st", st}, {"n", leap.count}, {"away", away}, {"wary", st == "on" && f ? wary : ""}, {"log", journal.state()}, {"hunt", wall.hunting()}, {"rec", video.on.load()}, {"time", st == "on" && checked && t - checked > WHILE}};
    if (cal) o["cal"] = cal->state(), o["cal"]["slid"] = cal->slid >= 3;
    if (f) o["face"] = {{"x", rnd(f->x(), 4)}, {"y", rnd(f->y(), 4)}, {"s", rnd(f->s(), 4)}, {"eye", std::llround(f->eye)}, {"ok", ok}, {"cover", f->cover}, {"cut", f->cut}, {"yaw", rnd(f->yaw(), 2)}, {"pitch", rnd(f->pitch(), 2)}, {"roll", rnd(f->roll(), 2)}, {"o", line_}};
    if (!face.error().empty()) o["err"] = "Лицо не распознаётся. Рука работает как обычно.";
    if (auto q = fix.point(); q && st == "on" && f) o["eye"] = {rnd(std::clamp(q->x, -.2, 1.2), 3), rnd(std::clamp(q->y, -.2, 1.2), 3)};
    return o;
}

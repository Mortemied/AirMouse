#include "prilozhenie.h"
#include "telefon.h"
#include <opencv2/imgproc.hpp>

static void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }
static constexpr double SPEED = 1.2, KEEP_ = 15, OLD = .5;         // скорость курсора; столько секунд до нажатия клавиши попадает в файл ошибки; кадр старше стольких секунд: по нему уже не щёлкаем
static bool press_(Do k) { return k == Do::click || k == Do::dbl || k == Do::down || k == Do::rdown || k == Do::mdown || k == Do::middle; }

Okno Okno::good(const json& d, Okno o) {                           // настройки окошка, проверенные: файл мог испортиться
    if (!d.is_object()) return o;
    if (d.contains("show") && d["show"].is_boolean()) o.show = d["show"];
    if (d.contains("corner") && d["corner"].is_string()) for (auto k : {"br", "bl", "tr", "tl"}) if (d["corner"] == k) o.corner = k;
    if (number(d, "size")) o.size = (int)std::clamp(d["size"].get<double>(), 150.0, 480.0);
    return o;
}

// ---------- распознавание руки ----------
// Рука для записи: r правая, s уверенность, b яркость самой ладони (сзади окно, а рука чёрная), l точки, p объёмные точки
static json written(const Hand& q, const cv::Mat& f) {
    double x0 = 9, x1 = -9, y0 = 9, y1 = -9;
    for (int i : {0, 5, 9, 13, 17}) x0 = std::min(x0, q.points[i].x), x1 = std::max(x1, q.points[i].x), y0 = std::min(y0, q.points[i].y), y1 = std::max(y1, q.points[i].y);
    auto at = [](double v, int n) { return int(std::clamp(v, 0.0, 1.0) * (n - 1)); };
    int a = at(x0, f.cols), b = at(x1, f.cols), c = at(y0, f.rows), d = at(y1, f.rows);
    json l = json::array(), p = json::array();
    for (auto& v : q.points) l.push_back(std::llround(v.x * 1e4)), l.push_back(std::llround(v.y * 1e4));
    for (auto& v : q.w) p.push_back(std::llround(v.x * 1e4)), p.push_back(std::llround(v.y * 1e4)), p.push_back(std::llround(v.z * 1e4));
    return {{"r", int(q.side > 0)}, {"s", std::llround(q.sure * 100)}, {"b", std::llround(mean(f(cv::Range(c, d + 1), cv::Range(a, b + 1)), 3))}, {"l", l}, {"p", p}};
}
void HandsThread::put(const json& d) { std::string s = d.dump(-1, ' ', false, json::error_handler_t::replace); { std::lock_guard g(m); msg = std::move(s), n++; } fresh.notify_all(); }
std::pair<std::string, long> HandsThread::message(long was, double sec) { std::unique_lock g(m); fresh.wait_for(g, std::chrono::duration<double>(sec), [&] { return n != was; }); return {msg, n}; }
bool HandsThread::slow() { auto c = app.camera(); return ms > 45 || c && c->fps > 20 && 1000 / std::max(gap.load(), 1.0) < c->fps * .8; }

// Видеокарта. При запуске: что решили про неё раньше
void HandsThread::card() {
    json old = app.set.get("gpu11", json::object());
    tried = app.set.get("gpu11_try", 0).get<int>();
    if (tried > 1) {                                               // два раза подряд программа закрылась сама сразу после включения видеокарты
        app.set.put("gpu11_try", 0);
        old = {{"ok", false}, {"why", "сорвалось в прошлый раз"}, {"mp", ENGINE}};
        app.set.put("gpu11", old);
    }
    if (text_in(old, "mp") != ENGINE || yes_in(old, "again")) { film.emplace(); return; }      // ещё не проверяли: соберём кадры с рукой
    if (yes_in(old, "ok")) wide = yes_in(old, "wide"), card_on(true);
}
void HandsThread::card_on(bool v, const std::string& why) {
    if (v) app.set.put("gpu11_try", tried + 1), since_gpu = clock_();
    else app.set.put("gpu11_try", 0), app.set.put("gpu11", {{"ok", false}, {"why", why}, {"mp", ENGINE}, {"again", gpu && !since_gpu}}), since_gpu = 0;      // again: работала и вдруг пропала (сон, новый драйвер), в следующий запуск проверим ещё раз
    gpu = v;
    say(v ? "Рука считается на видеокарте" : "Рука считается на процессоре: " + why);
    if (auto c = app.camera()) c->quick(v);
}
void HandsThread::card_film(const cv::Mat& f, bool seen) {         // копим кадры подряд, где видна рука, и отдаём на проверку
    if (!seen) return film->clear();
    film->push_back(f.clone());
    if (film->size() < CARD_FRAMES) return;
    auto F = std::move(*film);
    film.reset();
    card_ask(std::move(F), [this](json r) {
        r["mp"] = ENGINE;
        say("Видеокарта, проверка: " + line(r));
        app.set.put("gpu11", r);
        put_file(app.eyes.out / "videokarta.json", line(r));
        if (r.value("ok", false)) wide = r.value("wide", false), card_on(true);
    });
}
void HandsThread::start() {
    model = get_file(app.here / "hand_landmarker.task");
    card();
    if (win::cores() >= 4) std::thread([this] { guard(1); }).detach();
    std::thread([this] { guard(0); }).detach();
}
void HandsThread::guard(int who) {
    win::name_thread_first(1);
    while (true) {                                                 // споткнулось: отпускаем кнопку и пробуем заново, а не замолкаем навсегда
        try { work(who); } catch (std::exception& e) {
            say("Распознавание " + std::to_string(who + 1) + ": " + e.what());
            { std::lock_guard g(app.busy); app.brain.stop(), app.mouse.release(); }      // сначала отпускаем кнопку, остальное потом
            if (gpu) card_on(false, std::string(e.what()).substr(0, 200));
            if (!who) try { json d = app.state(); d["err"] = std::string("Распознавание руки не запустилось: ") + e.what(); put(d); } catch (std::exception& e) { say(std::string("Состояние: ") + e.what()); }
            nap(2);
        }
    }
}
void HandsThread::work(int who) {
    CameraP cam; std::unique_ptr<Lens> one, all; std::unique_ptr<Seer> seer; bool card_ = false; double t_ = 0;
    auto drop = [&] { seer.reset(), one.reset(), all.reset(); };
    while (true) {
        auto now = app.camera();
        double fps = now ? now->fps.load() : 30;
        if (who && (gpu || ms < (seer ? 24 : 30) * (win::cores() >= 8 ? std::min(1.0, 30 / std::max(fps, 1.0)) : 1))) {      // помощник нужен не всегда
            drop(), cam.reset(), nap(.3);
            continue;
        }
        if (now != cam || now && !one || card_ != gpu && !app.mouse.held()) {      // на видеокарту переходим, когда ничего не тащим
            cam = now, card_ = gpu, drop();
            if (cam) one = std::make_unique<Lens>(model, 1, CONF, card_), all = std::make_unique<Lens>(model, 2, CONF, card_ && wide);
        }
        if (!cam) {
            if (!who) { json d = app.state(); d["err"] = "Камер не видно. Подключи камеру или выбери на странице «Камера» телефон Android по проводу."; put(d); }
            nap(.3);
            continue;
        }
        Frame f; bool got;
        {
            std::lock_guard g(turn);                               // очередь за следующим кадром
            if (from != cam) from = cam, taken = 0;
            got = cam->wait(taken, f, .3);
        }
        if (!got) {
            if (!who) { json d = app.state(); auto e = cam->error(); d["err"] = e.empty() ? "Жду картинку с камеры…" : e, d["wait"] = cam->busy.load(), d["cam"] = cam->id; put(d); }
            continue;
        }
        if (fps > 45 && ms > 20 && f.n % 2) continue;              // камера быстрая, а компьютер нет: берём каждый второй кадр
        double t0 = clock_(); int h = f.f.rows, w = f.f.cols; cv::Mat a = f.f, rgb;
        if (w > 1280) cv::resize(a, a, {1280, (int)std::nearbyint(1280.0 * h / w)}, 0, 0, cv::INTER_AREA);      // мельче не делаем: у широкоугольной камеры рука и так маленькая
        double lum = mean(a, 12);
        if (lum < 80) a = light(a, lum);
        cv::cvtColor(a, rgb, cv::COLOR_BGR2RGB);
        if (!seer) seer = std::make_unique<Seer>([&](const Part* p, const std::vector<Spot>& holes, double t) { return one->look(rgb, p, holes, t); }, [&](const Part* p, const std::vector<Spot>& holes, double t) { return all->look(rgb, p, holes, t); });
        t_ = f.at / 1000;
        Aim aim;
        { std::lock_guard g(app.busy); aim = app.brain.one.aim; }
        auto [Q, full] = seer->look(t_, &aim, double(w) / h);
        if (!who) {
            if (!quick && !gpu && !film && ms < 13 && f.n > 400) quick = true, cam->quick(true);      // и без видеокарты успеваем: просим у камеры 60 кадров
            if (film && app.on && !app.eyes.quiet()) card_film(rgb, !Q.empty());
            if (card_ && since_gpu && clock_() - since_gpu > 30) since_gpu = 0, tried = 0, app.set.put("gpu11_try", 0);      // полминуты живёт: видеокарта держится
        }
        double took = (clock_() - t0) * 1000;
        json H = json::array();
        for (auto& q : Q) H.push_back(written(*q, f.f));
        json row{{"t", std::llround(f.at)}, {"n", f.n}, {"ms", std::llround(took)}, {"lum", std::llround(lum)}, {"hands", H}, {"all", int(full)}};
        std::lock_guard g(out);                                    // отдаём готовое отдельно: иначе ждали бы, пока другой поток дождётся кадра
        ms = ms + (took - ms) * .04;
        if (app.camera() != cam || f.at <= stamp_) continue;       // другой поток уже отдал кадр свежее
        if (f.at - stamp_ < 1000) gap = gap + (f.at - stamp_ - gap) * .05;      // сколько кадров успеваем распознать на самом деле
        stamp_ = f.at;
        int me = app.use(Q, t_, row, w, h, full);
        row.update(app.state());
        row["me"] = me, row["w"] = w, row["h"] = h, row["cf"] = rnd(cam->fps, 1), row["fs"] = rnd(1000 / std::max(gap.load(), 1.0), 1), row["still"] = cam->still.load(), row["cam"] = cam->id, row["hot"] = cam->heat();
        put(row);
    }
}

// ---------- программа ----------
App::App(const fs::path& h, bool only) : here(h), data(h / "dannye"), wide(win::width()), brain(win::monitors(), SPEED, true, win::double_time()), hands(*this), eyes(*this, h, win::home(), h / "dannye", only), up(h) {
    json l = set.get("lang");                                      // язык: выбранный, а в первый раз как у Windows. Кто пришёл с прежней версии, тот читал по-русски
    words_open(here / "web" / "en.json", l.is_string() ? l.get<std::string>() : set.get("mysh.ready").is_null() && !win::russian() ? "en" : "ru");
    auto g = [&](const char* k, json o = nullptr) { return set.get(k, o); };
    auto num = [&](const char* k, double o) { json v = g(k); return v.is_number() ? v.get<double>() : o; };
    auto key_ = [&](const char* k, const char* o) { json v = g(k); return v.is_string() && win::key_code(v) ? v.get<std::string>() : std::string(o); };
    ready = g("mysh.ready") == true;                               // место камеры уже проверяли
    keys = {{"pause", key_("mysh.pause", "F8")}, {"false", key_("mysh.false", "F9")}, {"mode", ""}};
    std::vector<std::string> K{key_("vz.key", "F7"), "F7"};
    for (auto& [k, _] : win::KEYS) K.push_back(k);
    for (auto& k : K) if (keys["mode"].empty() && k != keys["pause"] && k != keys["false"]) keys["mode"] = k;
    monitors = win::monitors();
    brain.speed = std::clamp(num("mysh9.speed", num("mysh8.speed", SPEED)), .3, 3.0), brain.mirror = g("mysh.mirror") != false, brain.roll.speed = std::clamp(num("mysh.scroll", 1), .2, 3.0);
    brain.tune(tuned(g("ruka16", json::object())));
    std::string today = stamp("%Y-%m-%d"); json s = g("mysh.day", json::object());
    bool same = text_in(s, "day") == today; auto was = [&](const char* k) { return same && number(s, k) ? std::clamp(s[k].get<double>(), 0.0, 1e6) : 0.0; };
    day = {{"day", today}, {"sec", was("sec")}, {"click", (int)was("click")}, {"false", (int)was("false")}};
    okno = Okno::good(g("mysh.okno"), {});
    mouse.on_user = [this](win::Pt p) { by_hand(p); }, mouse.on_key = [this](const std::string& k) { key(k); }, mouse.watch = [this] { watch(); };
    set_keys();
}
void App::set_keys() { std::map<std::string, int> k; for (auto& [_, v] : keys) if (int c = win::key_code(v)) k[v] = c; mouse.set_keys(k); }
void App::set_admin(bool v) { set.put("admin", v), mouse.admin(v); }
void App::set_lang(const std::string& l) { if (l == "ru" || l == "en") set.put("lang", l), words_open(here / "web" / "en.json", l); }
void App::tune(const Tuning& t) { std::lock_guard g(busy); brain.tune(t), set.put("ruka16", tuned(t)); }
void App::look() { auto v = cameras(&set); std::lock_guard g(list_); list = v; }
bool App::pick(const std::string& id) {
    std::optional<Cam> c;
    { std::lock_guard g(list_); for (auto& q : list) if (q.id == id) c = q; }
    if (!c || c->id == "tel") return false;                        // «Телефон по проводу» ещё не разрешили или он не вставлен
    {
        std::lock_guard g(pick_);
        if (auto old = camera()) old->close();                     // одну камеру нельзя открыть дважды
        auto n = ::camera(*c, set, [](const std::string& i) { for (auto& q : cameras()) if (q.id == i) return q.ids; return std::map<int, int>{}; });
        n->quick(hands.gpu || hands.quick);                        // с видеокартой успеваем 60 кадров
        {
            std::lock_guard g(busy);                               // рука со старой камеры здесь ни при чём
            { std::lock_guard q(cam_); cam = n; }
            brain.stop(), brain.one.reset(), brain.pinch.reset(), brain.right.pinch.reset(), mouse.release(), place = Place();
        }
        n->start();
    }
    eyes.load();                                                   // у каждой камеры своя калибровка взгляда
    return true;
}
void App::begin() {
    look();
    json l = set.get("camera8");
    if (!l.is_string()) l = set.get("camera");
    std::string last = l.is_string() ? l.get<std::string>() : ""; std::vector<std::string> ids;
    {
        std::lock_guard g(list_);
        bool here_ = std::any_of(list.begin(), list.end(), [&](auto& c) { return c.id == last; });
        if (last.rfind("tel:", 0) == 0 && set.get("phone.ok") == true && !here_) list.push_back({last, text_in(part_in(set.get("phones", json::object()), last.substr(4)), "name", "Телефон") + " по проводу", {}, ""});      // провод ещё не вставлен: ждём его, как обычную камеру
        for (auto& c : list) if (c.id != "tel") ids.push_back(c.id);
    }
    bool known = std::count(ids.begin(), ids.end(), last);
    if (!ids.empty()) pick(known ? last : ids[0]);
    ready = ready && known;
    mouse.start(set.get("admin") == true);
    hands.start();
    std::thread([this] { eyes.journal.copy(); }).detach();         // журнал прошлого раза мог не скопироваться
    bool gaze; { std::lock_guard g(busy); gaze = eyes.mode == "gaze"; }      // окно уже открыто, и режим могли сменить
    if (gaze) eyes.face.want(true), eyes.watch_wall();
    std::thread([] { nap(20), win::lean(); }).detach();            // после запуска остаётся лишнее: веса моделей уже разложены
}
int App::use(const Hands& Q, double t, const json& row, int w, int h, bool full) {      // рука -> мышь
    std::lock_guard g(busy);
    if (closed) return -1;
    auto c = camera(); double now = clock_();
    bool user = now - mouse.user < Mouse::USER, frozen = c && (c->still || (c->stuck && brain.held())), off = !on || eyes.cal || check.on || now - t > OLD;      // frozen: камера шлёт одну и ту же картинку
    auto ev = brain.step(Q, t, off || user || frozen || t < since, full);
    now_hands = {t, Q};
    if (check.on) check.see(Q, t, full);
    if (eyes.mode == "gaze") ev = eyes.after(ev, t);               // в режиме «Только рука» команды те же, что без взгляда
    const Track* m = brain.one.mine && brain.one.mine->t == t ? brain.one.mine.get() : nullptr;
    if (eyes.cal) eyes.cal->hand(m, t, brain.pinch);
    bool steady = false;                                           // рука видна, но курсор не вела: пусть стоит, где стоит
    if (!off && !user) for (auto s : {"move", "press", "drag", "fist", "right", "aim", "shot", "mid", "midhold", "peace"}) steady |= brain.state == s;
    if (!ev.empty() || steady) mouse.act(ev, t, steady ? std::optional(brain.pos) : std::nullopt);
    rows.push_back({t, line(row)});
    auto put = [&](json d) { json r{{"t", std::llround(t * 1000)}}; r.update(d), rows.push_back({t, line(r)}); };
    bool roll = brain.roll.on && brain.roll.used;
    if (roll != rolling) rolling = roll, put({{"ev", roll ? "roll" : "rolled"}});      // в запись только начало и конец прокрутки
    for (auto& e : ev) if (e.k != Do::move && e.k != Do::roll && e.k != Do::leap) {
        put({{"ev", name(e.k)}, {"x", std::llround(e.x)}, {"y", std::llround(e.y)}});
        if (press_(e.k)) day["click"] = day["click"].get<int>() + 1, hit = clock_(), second = e.k == Do::rdown ? "R" : e.k == Do::mdown || e.k == Do::middle ? "M" : "";
    }
    while (!rows.empty() && rows.front().first < t - KEEP_ - 3) rows.pop_front();
    if (on && brain.pinch.live && fed) day["sec"] = day["sec"].get<double>() + std::min(.2, t - fed);
    fed = t, size = {w, h};
    place.see(Q, t, brain.one);                                    // только для окошка
    if (m) for (size_t i = 0; i < Q.size(); i++) if (Q[i] == m->q) return (int)i;
    return -1;
}
void App::by_hand(win::Pt p) { std::lock_guard g(busy); brain.stop(), mouse.release(), brain.at(p.x, p.y); }      // человек двинул обычную мышь. Рука могла успеть нажать в это же мгновение
void App::watch() {
    double t = clock_();
    std::lock_guard g(busy);
    if ((brain.held() || mouse.held()) && t - fed > .4) brain.stop(), mouse.release();      // камера замолчала, а кнопка зажата: отпускаем
    if (t - fronted > .5) fronted = t, blocked = on && mouse.rights != 1 && win::admin_front();
    if (t - looked > 2) {                                          // монитор могли отключить или сменить
        looked = t;
        auto n = win::monitors();
        auto same = [](const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
        if (!n.empty() && !std::equal(n.begin(), n.end(), monitors.begin(), monitors.end(), same)) {
            monitors = n, wide = win::width(), brain.stop(), mouse.release(), brain.boxes = n;      // старые точки могли остаться на отключённом мониторе
            auto p = win::where();
            if (p) brain.at(p->x, p->y); else { Cmd c = brain.leap(brain.pos.x, brain.pos.y, t); brain.at(c.x, c.y); }
            eyes.load();                                           // и калибровка взгляда у каждого монитора своя
        }
    }
}
void App::turn(bool v) {
    std::lock_guard g(busy);
    if (v && (eyes.cal || check.on)) return;                       // посреди калибровки рука курсор не трогает
    if (v && !on) { if (auto p = win::where()) brain.at(p->x, p->y); else brain.at(brain.pos.x, brain.pos.y); since = clock_(); }      // кадры, снятые до включения, не считаются
    on = v;
    if (!v) brain.stop(), mouse.release(), blocked = false;
    say(v ? "Рука включена" : "Рука выключена");
}
void App::key(const std::string& k) {
    std::string pause, wrong, mode, now;
    { std::lock_guard g(busy); pause = keys["pause"], wrong = keys["false"], mode = keys["mode"], now = eyes.mode; if ((eyes.cal || check.on) && k == pause) return; }
    if (k == pause) { if (ready || on) turn(!on); }
    else if (k == wrong) false_();
    else if (k == mode) eyes.set_mode(now == "gaze" ? "hand" : "gaze");
}
void App::say(const std::string& s) { std::lock_guard g(busy); note_ = s, note_at = clock_(); }
std::string App::note() { std::lock_guard g(busy); return clock_() - note_at < 2.5 ? note_ : ""; }
void App::false_() {                                               // это было ложное нажатие: через секунду сохраняем точки руки за последние секунды. Видео нет
    double t = clock_();
    { std::lock_guard g(busy); day["false"] = day["false"].get<int>() + 1; }
    say("Ошибка записана");
    std::thread([this, t, made = stamp(), file = stamp("%Y-%m-%d_%H-%M-%S")] {
        nap(1);
        std::string text; json click, d;
        {
            std::lock_guard g(busy);
            for (auto& [a, r] : rows) if (a <= t && r.find("\"ev\"") != r.npos) { json e = json::parse(r); for (auto k : {"click", "double", "down", "rdown", "mdown", "middle"}) if (e["ev"] == k) click = e; }
            auto c = camera();
            text = json{{"v", 1}, {"kind", "ruka-lozhnoe"}, {"app", VERSION}, {"made", made}, {"pressed", std::llround(t * 1000)}, {"click", click}, {"camera", {{"name", c ? c->name : ""}, {"w", size.first}, {"h", size.second}}}, {"speed", brain.speed}, {"mode", eyes.mode}, {"screen", {(int)monitors[0].w, (int)monitors[0].h}},
                        {"model", {{"hands", 1}, {"conf", {CONF.find, CONF.there, CONF.track}}, {"gpu", hands.gpu.load()}}}, {"ruka", set.get("ruka16")}, {"unit", {{"l", 1e-4}, {"p", 1e-4}}}}.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
            for (auto& [_, r] : rows) text += r + "\n";
            d = day;
        }
        if (put_file(here / "oshibki" / ("lozhnoe_" + file + ".gz"), gz(text))) ::say("Ошибка записана: lozhnoe_" + file + ".gz"); else say("Не получилось записать ошибку");
        set.put("mysh.day", d);
    }).detach();
}
json App::state() {
    std::lock_guard g(busy);
    bool user = clock_() - mouse.user < Mouse::USER; Box S = monitors[0]; P2 at = brain.pos;
    if (auto p = win::where()) at = {double(p->x), double(p->y)};
    json d{{"vz", eyes.state()}, {"at", {rnd((at.x - S.x) / S.w, 3), rnd((at.y - S.y) / S.h, 3)}}, {"on", on.load()}, {"st", !on ? "off" : user ? "user" : brain.state}, {"one", brain.one.state}, {"note", note()}, {"day", {std::llround(day["sec"].get<double>()), day["click"], day["false"]}}, {"adm", blocked}, {"rights", mouse.rights.load()}};
    if (check.on) d["hc"] = check.state();
    if (set.lost) d["lost"] = true;                                // настройки не пишутся: окно об этом скажет
    return d;
}
void App::close() {
    { std::lock_guard g(busy); closed = true, on = false, brain.stop(), mouse.release(), set.put("mysh.day", day), set.put("gpu11_try", 0); }      // закрылись сами, а не из-за видеокарты
    eyes.video.stop();
    bool keep; { std::lock_guard g(busy); keep = eyes.gaze && eyes.st == "on"; }
    if (keep) eyes.save(), eyes.save_shift();
    eyes.journal.close(), eyes.face.want(false);
    if (auto c = camera()) c->close();
    mouse.release();
    for (int i = 0; i < 50 && mouse.held(); i++) nap(.02), mouse.release();      // Windows не приняла отпускание: пробуем ещё секунду
    mouse.shut();
    phone::finish();
}

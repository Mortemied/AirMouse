// Окно программы: страницы из папки web, живая картинка с камеры и точки руки. Отвечаем только своему окну на этом же компьютере
#include "prilozhenie.h"
#include "set.h"
#include "telefon.h"
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace {
struct Ask { std::string method, path, body; std::map<std::string, std::string> head; };
std::string low(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
class Link {                                                       // одно соединение с браузером
public:
    explicit Link(std::shared_ptr<Net> n) : n(n) {}
    bool read(Ask& a) {
        size_t e;
        while ((e = rest.find("\r\n\r\n")) == rest.npos) { if (rest.size() > 65536 || !more()) return false; }
        std::stringstream t(rest.substr(0, e)); std::string l;
        rest.erase(0, e + 4), a = {};
        std::getline(t, l);
        std::stringstream(l) >> a.method >> a.path;
        while (std::getline(t, l)) if (auto k = l.find(':'); k != l.npos) { std::string v = l.substr(k + 1); while (!v.empty() && isspace((unsigned char)v.back())) v.pop_back(); while (!v.empty() && v[0] == ' ') v.erase(0, 1); a.head[low(l.substr(0, k))] = v; }
        size_t size = std::min<size_t>(600000, (size_t)atoll(a.head["content-length"].c_str()));
        while (rest.size() < size) if (!more()) return false;
        a.body = rest.substr(0, size), rest.erase(0, size);
        return true;
    }
    bool send(const std::string& body, const std::string& kind = "application/json; charset=utf-8", const char* code = "200 OK") {
        return n->send("HTTP/1.1 " + std::string(code) + "\r\nContent-Type: " + kind + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\nCache-Control: no-store\r\n\r\n" + body);
    }
    bool send(const json& d) { return send(d.dump(-1, ' ', false, json::error_handler_t::replace)); }
    bool stream(const std::string& kind) { return n->send("HTTP/1.1 200 OK\r\nContent-Type: " + kind + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"); }
    std::shared_ptr<Net> n;
private:
    std::string rest;
    bool more() { char b[16384]; int k = n->recv(b, sizeof b); if (k <= 0) return false; rest.append(b, k); return true; }
};

bool may_film(App& app) { std::error_code e; return fs::exists(app.data / "zapis-video.txt", e); }      // запись видео для проверки нужна только разработчику: без этого файла кнопки нет
json info(App& app) {
    json L = json::array(), keys = json::array();
    { std::lock_guard g(app.list_); for (auto& c : app.list) L.push_back({{"id", c.id}, {"name", c.name}, {"phone", is_phone(c.name)}, {"wire", c.wire.empty() ? json() : json(c.wire)}}); }
    for (auto& [k, _] : win::KEYS) keys.push_back(k);
    json rec = may_film(app) ? app.eyes.video.state() : json(), hand = app.set.get("vz.hand"), wire = app.set.get("phone.ok") == true, dark = app.set.get("phone.dark") == true, admin = app.set.get("admin") == true;
    std::lock_guard g(app.busy);
    auto& e = app.eyes; auto c = app.camera(); json past = json::array(); std::string made;
    for (auto& q : e.past) { past.push_back(q.kind); if (q.kind == "full") made = q.made; }
    return {{"list", L}, {"now", c ? c->id : ""}, {"ready", app.ready.load()}, {"speed", app.brain.speed}, {"scroll", app.brain.roll.speed}, {"mirror", app.brain.mirror}, {"pause", app.keys["pause"]}, {"false", app.keys["false"]}, {"k_mode", app.keys["mode"]}, {"mode", e.mode},
            {"vz", {{"st", e.st}, {"score", e.score}, {"place", e.place()}, {"way", e.set.way}, {"sides", e.edges.clear}, {"hand", hand}, {"map", e.map}, {"past", past}, {"made", made}, {"any", c && is_phone(c->name) && c->id.rfind("tel:", 0) != 0}, {"set", e.set.dump()}, {"usual", EyeSet().dump()}}},
            {"keys", keys}, {"okno", app.okno.dump()}, {"wire", wire}, {"adb", phone::have()}, {"dark", dark}, {"rec", rec}, {"admin", admin}, {"ruka", tuned(Tuning{app.brain.pinch.soft_, app.brain.right.soft_, app.brain.roll.soft_, app.brain.roll.hold})}, {"v", VERSION}};
}
void change(App& app, const json& d) {
    if (d.contains("place") && d["place"].is_string()) app.eyes.set_place(d["place"]);
    if (d.contains("vz") && d["vz"].is_object()) app.eyes.change(d["vz"]);
    if (d.contains("lang") && d["lang"].is_string()) app.set_lang(d["lang"]);
    if (d.contains("admin") && d["admin"].is_boolean()) app.set_admin(d["admin"]);
    std::lock_guard g(app.busy);
    if (number(d, "speed")) app.set.put("mysh9.speed", app.brain.speed = std::clamp(d["speed"].get<double>(), .3, 3.0));
    if (number(d, "scroll")) app.set.put("mysh.scroll", app.brain.roll.speed = std::clamp(d["scroll"].get<double>(), .2, 3.0));
    if (number(d, "hold")) { Tuning t = tuned(app.set.get("ruka16", json::object())); t.hold = std::clamp(d["hold"].get<double>(), .6, 3.0), app.tune(t); }
    if (d.contains("mirror") && d["mirror"].is_boolean()) app.set.put("mysh.mirror", app.brain.mirror = d["mirror"].get<bool>());
    for (std::string k : {"pause", "false", "mode"}) {
        if (!d.contains(k) || !d[k].is_string() || !win::key_code(d[k])) continue;
        std::string v = d[k];
        if (std::any_of(app.keys.begin(), app.keys.end(), [&](auto& q) { return q.first != k && q.second == v; })) continue;
        app.keys[k] = v, app.set.put(k == "mode" ? "vz.key" : "mysh." + k, v);
    }
    app.set_keys();
    if (d.contains("okno")) app.okno = Okno::good(d["okno"], app.okno), app.set.put("mysh.okno", app.okno.dump());
}
json hand(App& app, const std::string& what, const json& d) {      // калибровка руки
    std::unique_lock g(app.busy);
    auto text = [&](const char* k) { return d.contains(k) && d[k].is_string() ? d[k].get<std::string>() : std::string(); };
    Tuning now{app.brain.pinch.soft_, app.brain.right.soft_, app.brain.roll.soft_, app.brain.roll.hold};
    if (what == "start") { app.turn(false), app.check.start(app.brain.speed, app.brain.mirror, now); return {{"ok", true}}; }
    if (what == "usual") { app.tune({}); return {{"ok", true}}; }
    if (what == "set") { app.tune(tuned(d.value("set", json::object()))); return {{"ok", true}}; }
    if (!app.check.on) return {{"ok", false}};
    if (what == "part") app.check.part(text("name"));
    else if (what == "cue") app.check.cue(text("want"));
    else if (what == "stop") app.check.stop();
    else if (what == "end") {
        Check c = std::move(app.check);
        app.check = Check();
        g.unlock();                                                // считаем уже без спешки, рука в это время живёт своей жизнью
        Tuning best;
        json r = c.end(best);
        std::string head = line({{"v", 1}, {"kind", "ruka-kalibr"}, {"app", VERSION}, {"out", r}});
        put_file(app.data / ("ruka_" + stamp("%Y-%m-%d_%H-%M-%S") + ".gz"), gz(head + "\n" + c.text()));
        if (r["ok"] == true) app.tune(best), app.set.put("ruka16.itog", r);
        return r;
    }
    return {{"ok", true}};
}
bool deep(const std::string& s) { int n = 0; bool in = false; for (size_t i = 0; i < s.size(); i++) { char c = s[i]; if (c == '"') in = !in; else if (in) i += c == '\\'; else if (c == '[' || c == '{') { if (++n > 64) return true; } else if (c == ']' || c == '}') n--; } return false; }      // вложенное тысячу раз свалило бы программу: стек не бесконечный
void post(App& app, Link& l, const std::string& path, const json& d) {
    auto text = [&](const char* k) { return d.contains(k) && d[k].is_string() ? d[k].get<std::string>() : std::string(); };
    auto& e = app.eyes;
    if (path == "/cam") { app.turn(false); l.send(json{{"ok", app.pick(text("id"))}}); }
    else if (path == "/on") app.turn(d.value("on", false)), l.send(json{{"on", app.on.load()}});
    else if (path == "/phone") {                                   // человек разрешил искать телефон по проводу или передумал
        for (std::string k : {"ok", "dark"}) if (d.contains(k) && d[k].is_boolean()) app.set.put("phone." + k, d[k]);
        app.look(), l.send(info(app));
    } else if (path == "/ready") app.ready = true, app.set.put("mysh.ready", true), l.send(json{{"ok", true}});
    else if (path == "/false") app.false_(), l.send(json{{"ok", true}});
    else if (path == "/mode") { std::string m = text("mode"); if (m == "hand" || m == "gaze") e.set_mode(m); l.send(info(app)); }
    else if (path.rfind("/hand/", 0) == 0) l.send(hand(app, path.substr(6), d));
    else if (path.rfind("/cal/", 0) == 0) {
        std::string w = path.substr(5), k = text("kind"); json r{{"ok", false}};
        if (w == "start") { for (auto q : {"full", "fast", "more", "short", "test", "hand"}) if (k == q) r = e.start(k); }
        else if (w == "point") r = e.point(d); else if (w == "fit") r = e.fit(); else if (w == "end") r = e.end(); else if (w == "check") r = e.check(); else if (w == "weak") r = e.weak();
        else if (w == "track") r = e.track(d); else if (w == "stop") r = e.stop(); else if (w == "skip") r = e.skip();
        l.send(r);
    } else if (path == "/set") change(app, d), l.send(info(app));
    else if (path == "/update") { std::string w = text("do"); w == "check" ? app.up.check() : w == "get" ? app.up.get() : w == "back" ? app.up.back() : void(); l.send(app.up.state()); }      // только по кнопке
    else if (path == "/rec") { if (!may_film(app)) { l.send(json()); return; } std::string w = text("do"); auto& v = e.video; w == "start" ? v.start() : w == "stop" ? v.stop() : w == "delete" ? v.erase() : void(); l.send(v.state()); }      // видео для проверки: только по кнопке
    else if (path == "/test") {                                    // итог проверки на кнопках
        std::unique_lock g(app.busy);
        auto c = app.camera(); auto f = app.here / "oshibki" / "proverki.txt"; json r{{"made", stamp()}, {"app", VERSION}, {"camera", c ? c->name : ""}, {"speed", app.brain.speed}, {"mode", e.mode}, {"leaps", e.leap.count}};
        g.unlock();
        r.update(d);
        if (!put_file(f, get_file(f) + r.dump(-1, ' ', false, json::error_handler_t::replace) + "\n")) say("Проверка не записалась");
        l.send(json{{"ok", true}});
    } else l.send("", "text/plain", "404 Not Found");
}
void follow(App& app, Link& l) {
    struct In { App& a; explicit In(App& a) : a(a) { a.viewers++, a.had = true; } ~In() { a.viewers--; } } in(app);
    long n = 0;
    if (!l.stream("text/event-stream; charset=utf-8")) return;
    while (true) { auto [m, k] = app.hands.message(n, 1); n = k; if (!l.n->send("data: " + m + "\n\n")) return; }
}
void video(App& app, Link& l) {                                    // живая картинка для окна, никуда не сохраняется
    if (!l.stream("multipart/x-mixed-replace; boundary=kadr")) return;
    CameraP was; long n = 0; double sent = 0;
    while (true) {
        auto c = app.camera(); Frame f; bool got = false;
        if (c != was) was = c, n = 0;
        if (c) got = c->wait(n, f, .5); else nap_ms(500);
        if (!got) { if (clock_() - sent < .9) continue; f.f = cv::Mat(360, 640, CV_8UC3, cv::Scalar::all(40)); }
        bool fast = app.hands.gpu; int W = fast ? 960 : 640; cv::Mat m = f.f; std::vector<uint8_t> j;      // руку считает видеокарта: процессор свободен, картинку даём чётче и плавнее
        if (m.cols > W) cv::resize(m, m, {W, (int)std::nearbyint(double(W) * m.rows / m.cols)}, 0, 0, cv::INTER_AREA);
        cv::imencode(".jpg", m, j, {cv::IMWRITE_JPEG_QUALITY, 72});
        std::string s = "--kadr\r\nContent-Type: image/jpeg\r\nContent-Length: " + std::to_string(j.size()) + "\r\n\r\n";
        s.append((char*)j.data(), j.size()), s += "\r\n";
        if (!l.n->send(s)) return;
        double t = clock_(), wait = (fast ? .045 : .08) - (t - sent);      // без видеокарты 12 раз в секунду хватает, слабому компьютеру легче
        sent = t;
        if (wait > 0) nap_ms(int(wait * 1000));
    }
}
void file(App& app, Link& l, std::string path) {
    static const std::map<std::string, std::string> KIND = {{".html", "text/html; charset=utf-8"}, {".json", "application/json; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"}, {".css", "text/css; charset=utf-8"}, {".txt", "text/plain; charset=utf-8"}, {".svg", "image/svg+xml"}, {".webp", "image/webp"}, {".woff2", "font/woff2"}};
    if (path == "/") path = "/index.html";
    bool plain = path.find("..") == path.npos && std::all_of(path.begin(), path.end(), [](char c) { return isalnum((unsigned char)c) || strchr("/._-", c); });      // только свои файлы из папки web
    fs::path f = app.here / "web" / path8(path.substr(1)); auto k = KIND.find(u8(f.extension())); std::error_code e;
    if (!plain || k == KIND.end() || !fs::is_regular_file(f, e)) { l.send("", "text/plain", "404 Not Found"); return; }
    l.send(get_file(f), k->second);
}
void talk(App& app, std::shared_ptr<Net> n) {
    Link l(n); Ask a;
    while (l.read(a)) {
        auto site = a.head.find("sec-fetch-site"); std::string host = a.head["host"].substr(0, a.head["host"].find(':')), path = a.path.substr(0, a.path.find('?'));
        if (host != "127.0.0.1" && host != "localhost" || site != a.head.end() && site->second != "none" && site->second != "same-origin") { l.send("", "text/plain", "403 Forbidden"); return; }      // чужим сайтам в браузере не отвечаем
        if (a.method == "POST") {
            json d = a.body.empty() ? json::object() : deep(a.body) ? json() : json::parse(a.body, nullptr, false);
            if (!d.is_object()) { l.send("", "text/plain", "400 Bad Request"); return; }
            try { post(app, l, path, d); } catch (json::exception& e) { say("Окно: " + path + ": " + e.what()), l.send("", "text/plain", "400 Bad Request"); return; }
        } else if (a.method != "GET") return;
        else if (path == "/hands") return follow(app, l);
        else if (path == "/video") return video(app, l);
        else if (path == "/ping") l.send(json{{"ruka", "mysh"}, {"v", VERSION}, {"rel", RELEASE}});
        else if (path == "/yazyk") l.send(json{{"lang", words_lang()}});
        else if (path == "/update") l.send(app.up.state());
        else if (path == "/info" || path == "/info-new") {
            if (path == "/info-new") { app.look(); std::string id; { std::lock_guard g(app.list_); if (!app.camera() && !app.list.empty()) id = app.list[0].id; } if (!id.empty()) app.pick(id); }
            l.send(info(app));
        } else {
            if (path == "/") { bool cal; { std::lock_guard g(app.busy); cal = bool(app.eyes.cal), app.check.stop(); } if (cal) app.eyes.stop(); }      // окно открыли заново посреди калибровки
            file(app, l, path);
        }
    }
}
json ask(int port, const std::string& path, const std::string& body = "") {
    Net n; std::string s; char b[4096]; int k;
    if (!n.connect(port, 2)) return nullptr;
    n.send((body.empty() ? "GET " : "POST ") + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    size_t e = 0, size = 0;
    while ((k = n.recv(b, sizeof b)) > 0) {
        s.append(b, k);
        if (!e && (e = s.find("\r\n\r\n")) == s.npos) { e = 0; continue; }
        if (auto q = low(s.substr(0, e)).find("content-length:"); q != s.npos) size = (size_t)atoll(s.c_str() + q + 15);
        if (s.size() >= e + 4 + size) break;
    }
    return e ? json::parse(s.substr(e + 4), nullptr, false) : json();
}
}
int web_open(App& app, const std::vector<std::string>& args) {
    static Listener L; bool swap = std::count(args.begin(), args.end(), "--smena"); double till = clock_() + 25;
    static const int PORTS[] = {PORT, PORT + 1, PORT + 2, PORT + 3, PORT + 4, PORT + 5, 18761, 28761, 38761};      // Hyper-V, WSL и Docker забирают порты сотнями подряд: запасные стоят далеко
    for (size_t i = 0; i < std::size(PORTS); i++) {
        int port = PORTS[i];
        if (L.open(port)) {
            std::thread([&app] { while (true) if (auto n = L.accept()) std::thread([&app, n] { try { talk(app, n); } catch (std::exception& e) { say(std::string("Окно: ") + e.what()); } }).detach(); else nap_ms(50); }).detach();
            return port;
        }
        json d = ask(port, "/ping");
        if (swap && clock_() < till) { nap_ms(200), i--; continue; }      // прежняя версия как раз закрывается: окно ждёт нас на том же порту
        if (!d.is_object() || d.value("ruka", "") != "mysh") continue;
        if (d.value("v", 1) == VERSION && d.value("rel", "") == RELEASE) {                          // уже открыта: показываем её окно
            if (std::count(args.begin(), args.end(), "--ruka")) ask(port, "/mode", R"({"mode": "hand"})");
            show_window(port);
            return 0;
        }
        throw std::runtime_error("Сейчас открыта другая версия мыши. Закрой её окно и запусти эту ещё раз.");
    }
    throw std::runtime_error("Не получилось открыть окно программы. Перезагрузи компьютер и попробуй снова.");
}
void show_window(int port) {
    std::string url = "http://127.0.0.1:" + std::to_string(port) + "/"; std::error_code e;
    for (auto tail : {"Google/Chrome/Application/chrome.exe", "Microsoft/Edge/Application/msedge.exe"}) for (auto root : {"ProgramFiles", "ProgramFiles(x86)", "LocalAppData"}) {
        std::string r = win::env(root);
        if (r.empty() || !fs::exists(path8(r) / tail, e)) continue;
        if (launch_({u8((path8(r) / tail).make_preferred()), "--app=" + url, "--window-size=1240,820", "--user-data-dir=" + u8(win::home() / "okno-mysh"), "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--disable-sync", "--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows"})) return;
    }
    open_link(url);
}

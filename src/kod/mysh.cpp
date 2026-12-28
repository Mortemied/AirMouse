#include "mysh.h"
#include <condition_variable>
#include <cstring>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#undef near
#undef far
#else
#include <csignal>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
constexpr int NOTCH = 120, PART = 15;                              // один щелчок колеса и самая мелкая порция: так листает плавно
constexpr double HUNG = 2, SILENT = .6;                            // столько секунд молчит маленькая: зависла; столько нет вестей от главной: отпускаем кнопку
struct Steps { win::Button b; std::vector<bool> d; };
Steps steps(Do k) {
    switch (k) {
        case Do::down: return {win::left, {true}}; case Do::up: return {win::left, {false}};
        case Do::click: return {win::left, {true, false}}; case Do::dbl: return {win::left, {true, false, true, false}};
        case Do::rdown: return {win::right, {true}}; case Do::rup: return {win::right, {false}};
        case Do::mdown: return {win::middle, {true}}; case Do::mup: return {win::middle, {false}}; case Do::middle: return {win::middle, {true, false}};
        default: return {win::left, {}};
    }
}
bool near(win::Pt a, win::Pt b) { return std::hypot(a.x - b.x, a.y - b.y) < 3; }
win::Pt whole(P2 p) { return {(int)std::nearbyint(p.x), (int)std::nearbyint(p.y)}; }
void nap_(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }
}

Mouse::Mouse() : boxes(win::monitors()), glide(boxes[0].w) {}
void Mouse::act(const std::vector<Cmd>& events, double shot, std::optional<P2> pos) {
    std::lock_guard g(lock);
    if (!late.empty()) return;
    double t = clock_(); bool led = false;
    shot = nz(shot, t);
    for (auto& e : events) {
        if (e.k == Do::move) {
            if (!glide.at(t)) { auto w = cur ? cur : win::where(); glide.reset(w ? std::optional(P2{double(w->x), double(w->y)}) : std::nullopt); }      // первое движение после паузы: едем оттуда, где курсор стоит
            glide.goal(t, shot, {e.x, e.y}, true), led = true;
        } else if (e.k == Do::leap) glide.reset(P2{e.x, e.y}), led = true;      // взгляд переставил курсор: сразу туда, без проезда через экран
        else if (e.k == Do::roll) {
            if (e.x && !roll) direct = win::hover(), rest = 0;
            roll = e.x, rolled = shot;
        } else {
            auto s = steps(e.k);
            glide.reset(P2{e.x, e.y});
            for (bool d : s.d) q.push_back({d, {e.x, e.y}, s.b});  // между нажал и отпустил пара сотых: иначе некоторые программы не замечают щелчка
            led = true;
        }
    }
    if (pos && !led && glide.at(t)) glide.goal(t, shot, *pos, false);
}
void Mouse::release() { std::lock_guard g(lock); q.clear(), roll = 0, glide.reset(), free(); }
void Mouse::free() { for (int b : std::vector<int>(held_)) button(false, b); }
void Mouse::place(P2 p) {
    auto w = whole(p);
    cur = w;
    win::put(w.x, w.y);
    sent = w;
    trail.push_back(w);
    if (trail.size() > 16) trail.pop_front();
}
void Mouse::button(bool down, int b) {                             // Windows может не принять команду, например на экране блокировки: тогда отпускание повторяем
    if (down && std::count(held_.begin(), held_.end(), b)) return;
    bool ok = win::press((win::Button)b, down);
    std::erase(held_, b), std::erase(late, b);
    if (ok == down) held_.push_back(b);
    if (!down && !ok) late.push_back(b);
    if (!ok) q.clear(), glide.reset();                             // остаток щелчка не должен выстрелить потом, в другом окне
}
void Mouse::beat() {
    auto at = win::where();
    bool moved = false;
    {
        std::lock_guard g(lock);
        if (!late.empty()) { free(); return; }                     // Windows не дала отпустить одну: отпускаем все, что бы ни держали
        if (sent && at) {                                          // курсор не там, куда мы его ставили: его двигает человек. Windows иногда сообщает место с опозданием
            bool ours = near(*at, *sent) || std::any_of(trail.begin(), trail.end(), [&](auto p) { return near(*at, p); });
            odd = ours ? 0 : odd + 1;
            if (odd >= 2) user = clock_(), odd = 0, sent = cur = at, trail.clear(), q.clear(), glide.reset(), roll = 0, moved = true, free();
        } else if (!sent) sent = at;
        double t = clock_(), gone = now;
        now = t;
        if (roll && t - rolled < DEAF && held_.empty() && !odd) {
            rest += roll * NOTCH * std::min(.05, t - gone);
            int n = int(rest / PART) * PART;
            if (n) rest -= n, win::wheel(n, direct);
        }
        if (!moved && !odd) {
            if (!q.empty() && t >= next) { auto s = q.front(); q.pop_front(); place(s.at), button(s.down, s.b), next = clock_() + .02; }
            if (q.empty() && t >= next) if (auto p = glide.at(t)) {      // только что нажали: пусть программа под курсором это заметит
                P2 best; double far = 1e300;
                for (auto& b : boxes) { P2 k{std::max(b.x, std::min(b.x + b.w - 1, p->x)), std::max(b.y, std::min(b.y + b.h - 1, p->y))}; double d = std::hypot(k.x - p->x, k.y - p->y); if (d < far) far = d, best = k; }
                if (!cur || !(*cur == whole(best))) place(best);
            }
        }
    }
    if (moved && on_user) on_user(*at);
}
double Mouse::nap() { std::lock_guard g(lock); return !q.empty() || roll || glide.busy(clock_()) ? .002 : .008; }      // на ходу ставим курсор около 400 раз в секунду, в покое отдыхаем
void Mouse::turn() {
    beat();
    double t = clock_();
    if (t - keyed > .007) {
        keyed = t;
        std::map<std::string, int> k;
        { std::lock_guard g(lock); k = keys; }
        for (auto& [name, code] : k) { bool d = win::pressed(code); if (d && !was[name] && on_key) on_key(name); was[name] = d; }
        if (watch) watch();
    }
    if (t - looked > 2) { auto m = win::monitors(); std::lock_guard g(lock); looked = t, boxes = m, glide.wide = m[0].w; }
}

// ---------- связь двух программ: строки туда и обратно ----------
struct Hand2Mouse::Link {
    std::mutex m; std::condition_variable cv; std::deque<std::string> out; bool over = false; std::string rest;
#ifdef _WIN32
    HANDLE pipe = INVALID_HANDLE_VALUE, proc = nullptr;
    static bool io(HANDLE h, bool write, char* b, DWORD n, DWORD& got) {
        OVERLAPPED o{};
        o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        got = 0;
        bool ok = write ? WriteFile(h, b, n, nullptr, &o) : ReadFile(h, b, n, nullptr, &o);
        if (!ok && GetLastError() != ERROR_IO_PENDING) { CloseHandle(o.hEvent); return false; }
        ok = GetOverlappedResult(h, &o, &got, TRUE);
        CloseHandle(o.hEvent);
        return ok && got;
    }
    bool read(char* b, int n, int& got) { DWORD g; bool ok = io(pipe, false, b, n, g); got = g; return ok; }
    bool write(const std::string& s) { DWORD g; return io(pipe, true, (char*)s.data(), (DWORD)s.size(), g) && g == s.size(); }
    void cut() { CancelIoEx(pipe, nullptr); DisconnectNamedPipe(pipe); }
    void kill() { if (proc) TerminateProcess(proc, 1); cut(); }
    bool wait(double s) { return !proc || WaitForSingleObject(proc, DWORD(s * 1000)) == WAIT_OBJECT_0; }
    ~Link() { if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe); if (proc) CloseHandle(proc); }
#else
    int pipe = -1; pid_t proc = 0;
    bool read(char* b, int n, int& got) { got = (int)::read(pipe, b, n); return got > 0; }
    bool write(const std::string& s) { return ::send(pipe, s.data(), s.size(), MSG_NOSIGNAL) == (ssize_t)s.size(); }
    void cut() { ::shutdown(pipe, SHUT_RDWR); }
    void kill() { if (proc) ::kill(proc, SIGKILL); cut(); }
    bool wait(double s) { for (double t = clock_(); clock_() - t < s; nap_(.02)) if (!proc || waitpid(proc, nullptr, WNOHANG)) { proc = 0; return true; } return false; }
    ~Link() { if (pipe >= 0) ::close(pipe); if (proc) waitpid(proc, nullptr, WNOHANG); }
#endif
    bool line(std::string& s) {                                    // следующая строка от другой стороны
        while (true) {
            auto e = rest.find('\n');
            if (e != std::string::npos) { s = rest.substr(0, e), rest.erase(0, e + 1); return true; }
            char b[4096]; int n;
            if (!read(b, sizeof b, n)) return false;
            rest.append(b, n);
        }
    }
    void put(const json& d) { { std::lock_guard g(m); if (over || out.size() > 2000) return; out.push_back(::line(d) + "\n"); } cv.notify_one(); }
    void pump() {                                                  // пишет отдельный поток: если другая сторона зависнет, рука не будет ждать её вместе со всеми
        while (true) {
            std::string s;
            { std::unique_lock g(m); cv.wait(g, [&] { return over || !out.empty(); }); if (out.empty()) break; for (auto& q : out) s += q; out.clear(); }
            if (!write(s)) break;
        }
    }
    void end() { { std::lock_guard g(m); over = true; } cv.notify_all(); }
};

Hand2Mouse::~Hand2Mouse() { over = true; if (body.joinable()) body.join(); }
void Hand2Mouse::start(bool admin) {
    want_admin = admin;
    own.on_user = [this](win::Pt p) { user = own.user.load(); if (on_user) on_user(p); };
    own.on_key = [this](const std::string& k) { if (on_key) on_key(k); };
    body = std::thread([this] { run(); });
}
void Hand2Mouse::admin(bool on) { if (want_admin != on || rights == -1) want_admin = on, change = true; }
bool Hand2Mouse::tell(const json& d) { std::lock_guard g(lock); if (!link) return false; link->put(d); return true; }
void Hand2Mouse::set_keys(const std::map<std::string, int>& k) { { std::lock_guard g(lock); keys = k, keys_sent = false; } own.set_keys(k); }
bool Hand2Mouse::held() { std::lock_guard g(lock); return !held_.empty(); }

void Hand2Mouse::open() {
    if (over || !win::env("RUKA_ODNA").empty()) return;            // для проверок: всё в одной программе
    auto l = std::make_shared<Link>();
    bool admin = want_admin;
#ifdef _WIN32
    static int count = 0;
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    std::wstring name = L"\\\\.\\pipe\\ruka-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count) + L"-" + std::to_wstring(c.QuadPart * 1103515245 + GetTickCount64());
    l->pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_REJECT_REMOTE_CLIENTS, 1, 1 << 16, 1 << 16, 0, nullptr);
    if (l->pipe == INVALID_HANDLE_VALUE) return;
    std::wstring file = win::exe().wstring(), args = L"--vyvod " + name + L" " + std::to_wstring(GetCurrentProcessId());
    if (admin) {                                                   // Windows сама спросит человека. Права получает только эта маленькая часть
        rights = 2;
        SHELLEXECUTEINFOW s{};
        s.cbSize = sizeof s, s.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC, s.lpVerb = L"runas", s.lpFile = file.c_str(), s.lpParameters = args.c_str(), s.nShow = SW_HIDE;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (!ShellExecuteExW(&s) || !s.hProcess) { say("Прав администратора не дали, работаю как обычно"); rights = -1, admin = false; } else l->proc = s.hProcess;
    }
    if (!l->proc) {
        STARTUPINFOW si{};
        PROCESS_INFORMATION pi{};
        si.cb = sizeof si;
        std::wstring cmd = L"\"" + file + L"\" " + args;
        if (!CreateProcessW(file.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { say("Курсор ведёт главная программа"); return; }
        CloseHandle(pi.hThread);
        l->proc = pi.hProcess;
    }
    OVERLAPPED o{};
    o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    bool ok = ConnectNamedPipe(l->pipe, &o) || GetLastError() == ERROR_PIPE_CONNECTED;
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        HANDLE w[2] = {o.hEvent, l->proc};
        ok = WaitForMultipleObjects(2, w, FALSE, 10000) == WAIT_OBJECT_0;
        if (!ok) CancelIoEx(l->pipe, &o), WaitForSingleObject(o.hEvent, 1000);
    }
    CloseHandle(o.hEvent);
    ULONG who = 0;
    if (!ok || !GetNamedPipeClientProcessId(l->pipe, &who) || who != GetProcessId(l->proc)) { l->kill(); say("Программа курсора не открылась"); if (admin) rights = -1; return; }      // подключился кто-то чужой: не говорим с ним
    if (admin) rights = 1; else if (rights != -1) rights = 0;
#else
    int s[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, s)) return;
    std::string file = win::exe().string(), fd = std::to_string(s[1]);
    pid_t p = fork();
    if (!p) { ::close(s[0]); for (int i = 3; i < 200; i++) if (i != s[1]) ::close(i); execl(file.c_str(), file.c_str(), "--vyvod", fd.c_str(), "0", nullptr); _exit(1); }
    ::close(s[1]);
    l->pipe = s[0], l->proc = p, rights = admin ? 1 : 0;
#endif
    heard = clock_() + 4;                                          // первые секунды она ещё запускается
    { std::lock_guard g(lock); link = l, keys_sent = false; }
    std::thread([l] { l->pump(); }).detach();
    std::thread([this, l] { listen(l); }).detach();
}
void Hand2Mouse::listen(std::shared_ptr<Link> l) {
    std::string s;
    while (l->line(s)) {
        try {
            json d = json::parse(s);
            heard = std::max(heard.load(), clock_());
            if (d.contains("held")) { std::lock_guard g(lock); held_ = d["held"].get<std::vector<int>>(); }
            if (d.contains("user")) { user = d["user"].get<double>(); if (on_user) on_user({d["at"][0], d["at"][1]}); }
            if (d.contains("key") && on_key) on_key(d["key"]);
        } catch (std::exception& e) { say(std::string("Курсор: ") + e.what()); }      // ошибка в одном сообщении не должна оборвать связь
    }
    lost(l);
}
void Hand2Mouse::lost(std::shared_ptr<Link> l) {                   // закрылась сама: кнопку отпускаем отсюда, а новую откроет run
    std::lock_guard g(lock);
    l->end();
    if (link != l) return;
    link.reset();
    for (int b = 0; b < 3; b++) if (risk[b] || std::count(held_.begin(), held_.end(), b)) win::press((win::Button)b, false);
    held_.clear(), risk = {false, false, false};
    std::erase_if(falls, [](double t) { return clock_() - t > 60; });
    falls.push_back(clock_());
}
void Hand2Mouse::act(const std::vector<Cmd>& events, double shot, std::optional<P2> pos) {
    json d = json::array();
    for (auto& e : events) d.push_back({(int)e.k, rnd(e.x, 2), rnd(e.y, 2)});
    if (tell({{"do", d}, {"t", rnd(nz(shot, clock_()), 4)}, {"pos", pos ? json{rnd(pos->x, 2), rnd(pos->y, 2)} : json(nullptr)}})) {
        std::lock_guard g(lock);
        for (auto& e : events) { auto s = steps(e.k); if (!s.d.empty()) risk[s.b] = std::count(s.d.begin(), s.d.end(), true) > 0; }      // щелчок мог оборваться на середине, поэтому рискованным считаем всё, где кнопку нажимали
    } else own.act(events, shot, pos);
}
void Hand2Mouse::release() { { std::lock_guard g(lock); risk = {false, false, false}; } if (!tell({{"release", 1}})) own.release(); }
void Hand2Mouse::run() {
    win::name_thread_first(1);
    open();
    double told = 0, lap = clock_();
    while (!over) {
        if (double t = clock_(); std::exchange(lap, t) < t - 1) heard = std::max(heard.load(), t + HUNG);      // компьютер спал, стояли обе: это не зависание. Иначе после сна Windows снова спрашивала бы права администратора
        std::shared_ptr<Link> l;
        { std::lock_guard g(lock); l = link; }
        if (change.exchange(false) && l) {                         // сменили права: прежнюю закрываем, новую открываем
            { std::lock_guard g(lock); link.reset(), held_.clear(), risk = {false, false, false}; }
            l->put({{"release", 1}}), l->end();
            nap_(.1);
            l->cut(), l->wait(2);
            rights = 0;
            open(), lap = clock_();
            continue;
        }
        size_t n; { std::lock_guard g(lock); n = falls.size(); }
        if (!l) {
            if (n && n < 4) { say("Программа курсора закрылась, открываю ещё раз"); open(); { std::lock_guard g(lock); if (link) continue; falls.push_back(clock_()); } }
            own.turn();                                            // не открылась: работаем сами, как раньше
            { std::lock_guard g(lock); held_ = own.held(); }
            if (watch) watch();
            nap_(own.nap());
            continue;
        }
        { std::lock_guard g(lock); if (!keys_sent) { keys_sent = true; json k = json::object(); for (auto& [a, b] : keys) k[a] = b; l->put({{"keys", k}}); } }
        if (clock_() - told > .05) told = clock_(), l->put({{"here", 1}});
        if (watch) watch();
        if (clock_() - heard > HUNG) say("Программа курсора зависла"), heard = clock_() + HUNG, l->kill();      // listen отпустит кнопку, а мы откроем новую
        nap_(.03);
    }
}
void Hand2Mouse::shut() {                                          // закрываемся: маленькая программа отпустит кнопку и выйдет
    over = true;
    if (body.joinable()) body.join();
    std::shared_ptr<Link> l;
    { std::lock_guard g(lock); l = link; link.reset(); }
    if (l) { l->put({{"bye", 1}}), l->end(); if (!l->wait(3)) l->kill(); }
    own.release();
}

// ---------- маленькая программа ----------
int output_main(const std::vector<std::string>& args) {
    if (args.size() < 2) return 1;
    win::prepare(), win::first(0x80, 2);
    struct Side : Hand2Mouse { using L = Link; };
    auto l = std::make_shared<Side::L>();
#ifdef _WIN32
    std::wstring name(args[0].begin(), args[0].end());
    if (name.rfind(L"\\\\.\\pipe\\ruka-", 0)) return 1;
    l->pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    ULONG who = 0;
    if (l->pipe == INVALID_HANDLE_VALUE || !GetNamedPipeServerProcessId(l->pipe, &who) || std::to_string(who) != args[1]) return 1;      // слушаемся только той программы, что нас открыла
#else
    l->pipe = std::stoi(args[0]);
#endif
    std::thread([l] { l->pump(); }).detach();
    Mouse m;
    std::atomic<double> last{clock_()}; std::atomic<bool> gone{false}; std::vector<int> was; double told = 0;
    m.on_user = [&](win::Pt p) { l->put({{"user", m.user.load()}, {"at", {p.x, p.y}}}); };
    m.on_key = [&](const std::string& k) { l->put({{"key", k}}); };
    m.watch = [&] {
        auto h = m.held();
        if (h != was) was = h, l->put({{"held", h}});
        if (clock_() - told > .3) told = clock_(), l->put({{"here", 1}});
        if (clock_() - last > SILENT && !m.idle()) m.release();
    };
    std::thread([&] {
        std::string s;
        while (l->line(s)) {
            last = clock_();
            try {
                json d = json::parse(s);
                if (d.contains("do")) {
                    if (last - m.user < Mouse::USER) continue;     // человек только что взялся за обычную мышь: рука об этом ещё не знает
                    std::vector<Cmd> E;
                    for (auto& e : d["do"]) E.push_back({(Do)e[0].get<int>(), e[1], e[2]});
                    m.act(E, d["t"], d["pos"].is_null() ? std::nullopt : std::optional(P2{d["pos"][0], d["pos"][1]}));
                } else if (d.contains("keys")) m.set_keys(d["keys"].get<std::map<std::string, int>>());
                else if (d.contains("release")) m.release();
                else if (d.contains("bye")) break;
            } catch (std::exception& e) { fprintf(stderr, "Курсор: %s\n", e.what()); }      // одна плохая строка не должна оставить курсор без руки
        }
        gone = true;
    }).detach();
    while (!gone) m.turn(), nap_(m.nap());
    for (int i = 0; i < 100; i++) { m.release(); if (m.held().empty()) break; nap_(.05); }      // главная программа закрылась
    std::_Exit(0);
}

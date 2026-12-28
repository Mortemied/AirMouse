#include "telefon.h"
#include "raspoznavanie.h"
#include "set.h"
#include <deque>
#include <random>
#include <regex>
#include <opencv2/imgproc.hpp>
extern "C" {
#include <libavcodec/avcodec.h>
}

namespace phone {
namespace {
const char* VERSION = "5.2";
const char* JAR = "/data/local/tmp/scrcpy-server.jar";
constexpr double HOT = 45, DIM = 45; constexpr int WARM = 3;       // градусов батареи; ступень тепла Android, с которой телефон уже тормозит
struct Trouble : std::runtime_error { using std::runtime_error::runtime_error; };      // понятное человеку объяснение, что не так
void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }
fs::path dir() { return win::exe().parent_path() / "adb"; }
std::string tool() {
#ifdef _WIN32
    return u8(dir() / "adb.exe");
#else
    auto a = win::env("ADB"); return a.empty() ? "adb" : a;
#endif
}
}
bool have() { std::error_code e; return fs::exists(dir() / "adb.exe", e) || !win::env("ADB").empty(); }      // в выпуске на GitHub adb нет: его условия не дают раздавать, человек кладёт сам
namespace {
std::string trim(std::string s) { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && isspace((unsigned char)s[i])) i++; return s.substr(i); }
std::string tail(const std::string& s, size_t n) { if (s.size() <= n) return s; size_t i = s.size() - n; while (i < s.size() && (s[i] & 0xC0) == 0x80) i++; return s.substr(i); }
std::vector<std::string> split(const std::string& s) { std::vector<std::string> v; std::stringstream t(s); std::string l; while (std::getline(t, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); } return v; }
std::string adb(std::vector<std::string> args, const std::string& serial = "", double sec = 10) {
    std::vector<std::string> a{tool()};
    if (!serial.empty()) a.push_back("-s"), a.push_back(serial);
    a.insert(a.end(), args.begin(), args.end());
    Answer r;
    try { r = run_(a, sec); } catch (std::exception& e) { throw Trouble(std::string("Не запускается adb: ") + e.what()); }
    if (r.late) throw Trouble("Телефон не отвечает. Вынь и вставь провод.");
    if (r.code) throw Trouble(trim(r.out).empty() ? "adb не сработал" : tail(trim(r.out), 300));
    return r.out;
}
std::vector<std::string> server(std::vector<std::string> opts) {
    std::vector<std::string> v{"shell", std::string("CLASSPATH=") + JAR, "app_process", "/", "com.genymobile.scrcpy.Server", VERSION};
    v.insert(v.end(), opts.begin(), opts.end());
    return v;
}
std::string field(const std::string& s, const char* re, const char* other = "") { std::smatch m; return std::regex_search(s, m, std::regex(re)) ? m[1].str() : other; }
struct Seen { std::string serial, state, name; };                  // состояние: device готов, unauthorized на телефоне ждёт вопрос, offline не отвечает
std::vector<Seen> phones() {
    std::vector<Seen> out;
    static const std::regex R(R"(^(\S+)\s+(device|unauthorized|offline|authorizing|no permissions)\b(.*))");
    for (auto& l : split(adb({"devices", "-l"}))) {
        std::smatch m;
        if (!std::regex_search(l, m, R) || m[1].str().find("devices") != std::string::npos) continue;
        std::string name = field(m[3], R"(model:(\S+))");
        std::replace(name.begin(), name.end(), '_', ' ');
        out.push_back({m[1], m[2], name});
    }
    return out;
}
void push(const std::string& serial) { adb({"push", u8(dir() / "scrcpy-server"), JAR}, serial, 20); }

json best(const std::string& serial) {                             // какой камерой и как снимать: главная задняя, 16:9 около 720 строк, кадров сколько она даёт, но не больше 60
    push(serial);
    std::string text = adb(server({"list_camera_sizes=true"}), serial, 20);
    struct C { std::string id, side; std::vector<int> fps; std::vector<std::pair<int, int>> sizes; };
    std::vector<C> all; bool quick = false;
    static const std::regex HEAD(R"(--camera-id=(\S+)\s+\((\w+), (\d+)x(\d+)(.*)\))"), SIZE(R"(- (\d+)x(\d+))"), NUM(R"(\d+)");
    for (auto& l : split(text)) {
        std::smatch m;
        if (std::regex_search(l, m, HEAD)) {
            C c{m[1], m[2], {}, {}};
            std::string f = field(m[5], R"(fps=\[([\d, ]+)\])", "30");
            for (std::sregex_iterator i(f.begin(), f.end(), NUM), e; i != e; ++i) c.fps.push_back(std::stoi(i->str()));
            all.push_back(c), quick = false;
        } else if (l.find("High speed") != l.npos) quick = true;
        else if (!all.empty() && !quick && std::regex_search(l, m, SIZE)) all.back().sizes.push_back({std::stoi(m[1]), std::stoi(m[2])});
    }
    if (all.empty()) throw Trouble("Телефон не показал свои камеры. Нужен Android 12 или новее. " + tail(trim(text), 200));
    const C* c = nullptr;
    bool back = std::any_of(all.begin(), all.end(), [](auto& q) { return q.side == "back"; });
    for (auto& q : all) if ((!back || q.side == "back") && (!c || std::pair(q.id.size(), q.id) < std::pair(c->id.size(), c->id))) c = &q;
    std::pair<int, int> size{1280, 720}; int rank = 9;
    for (auto& q : c->sizes) {
        int r = q.second >= 700 && std::abs(double(q.first) / q.second - 16.0 / 9) < .02 ? 0 : q.second >= 700 ? 1 : 2;
        if (r < rank || r == rank && q.first * q.second < size.first * size.second) rank = r, size = q;
    }
    int fps = 0;
    for (int f : c->fps) if (f <= 60) fps = std::max(fps, f);
    return {{"cam", c->id}, {"size", {size.first, size.second}}, {"fps", fps ? fps : 30}};
}
std::pair<double, int> health(const std::string& serial) {         // градусы батареи и ступень тепла: 3 и больше телефон уже тормозит
    double hot = std::stoi(field(adb({"shell", "dumpsys", "battery"}, serial), R"(temperature: (-?\d+))", "0")) / 10.0;
    int state = 0;
    try { state = std::stoi(field(adb({"shell", "dumpsys", "thermalservice"}, serial), R"(Thermal Status: (\d+))", "0")); } catch (Trouble&) {}
    return {hot, state};
}
std::string scid() { char b[9]; std::random_device r; snprintf(b, 9, "%08x", r() & 0x7fffffff); return b; }
int forward(const std::string& serial, const std::string& id) { return std::stoi(field(adb({"forward", "tcp:0", "localabstract:scrcpy_" + id}, serial), R"((\d+))", "0")); }
void unforward(const std::string& serial, int port) { if (port) try { adb({"forward", "--remove", "tcp:" + std::to_string(port)}, serial, 4); } catch (Trouble&) {} }
std::unique_ptr<Program> launch(const std::string& serial, const std::vector<std::string>& opts) {
    std::vector<std::string> a{tool(), "-s", serial};
    auto s = server(opts);
    a.insert(a.end(), s.begin(), s.end());
    return std::make_unique<Program>(a);
}

struct Decoder {                                                   // H.264 -> кадр BGR
    AVCodecContext* c = nullptr; AVPacket* p = av_packet_alloc(); AVFrame* f = av_frame_alloc(); std::vector<uint8_t> data;
    Decoder() {
        auto codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        c = avcodec_alloc_context3(codec);
        c->thread_type = FF_THREAD_SLICE, c->thread_count = std::min(4, win::cores()), c->flags |= AV_CODEC_FLAG_LOW_DELAY;
        if (!codec || avcodec_open2(c, codec, nullptr)) throw Trouble("Видео с телефона не разобралось: нет декодера");
    }
    ~Decoder() { av_frame_free(&f), av_packet_free(&p), avcodec_free_context(&c); }
    bool put(const std::string& head, const std::string& body, bool want, cv::Mat& out) {      // want: нужна ли сама картинка
        data.assign(head.begin(), head.end()), data.insert(data.end(), body.begin(), body.end());
        size_t n = data.size();
        data.resize(n + AV_INPUT_BUFFER_PADDING_SIZE, 0);
        p->data = data.data(), p->size = (int)n;
        if (avcodec_send_packet(c, p) < 0) return false;           // испорченный кусок: ждём следующего
        bool any = false;
        while (avcodec_receive_frame(c, f) == 0) any = true, keep(want, out);
        return any;
    }
    void keep(bool want, cv::Mat& out) {
        if (!want) return;
        int w = f->width & ~1, h = f->height & ~1;
        cv::Mat yuv(h * 3 / 2, w, CV_8U);
        for (int y = 0; y < h; y++) memcpy(yuv.ptr(y), f->data[0] + y * f->linesize[0], w);
        uint8_t* q = yuv.ptr(h);
        for (int k : {1, 2}) for (int y = 0; y < h / 2; y++, q += w / 2) memcpy(q, f->data[k] + y * f->linesize[k], w / 2);
        cv::Mat m;
        cv::cvtColor(yuv, m, cv::COLOR_YUV2BGR_I420);
        out = m;
    }
};

class Stream {                                                     // видео с одной камеры телефона. give(кадр, когда пришёл мс, когда снят по часам телефона мкс)
public:
    std::atomic<bool> alive{true}, done{false}; std::atomic<int> got{0};
    Stream(std::string serial, std::string cam, int w, int h, int fps, std::function<void(const cv::Mat&, double, double)> give) : serial(serial), cam(cam), w(w), h(h), fps(fps), give(give) {
        body = std::thread([this] {
            try { work(); } catch (Trouble& e) { set(e.what()); } catch (std::exception& e) { set(!alive ? "" : !reason().empty() ? reason() : std::string("Связь с телефоном прервалась: ") + e.what()); }
            sock.close();
            if (proc) { if (!proc->wait(3)) proc->kill(); }
            if (reader.joinable()) reader.join();
            unforward(this->serial, port);
            done = true;
        });
    }
    ~Stream() { close(); if (body.joinable()) body.join(); }
    void close() { alive = false, sock.cut(); }
    bool over(double sec) { for (double t = clock_(); !done && clock_() - t < sec;) nap(.02); return done; }
    std::string error() { std::lock_guard g(m); return why; }
private:
    std::string serial, cam; int w, h, fps, port = 0; std::function<void(const cv::Mat&, double, double)> give;
    std::unique_ptr<Program> proc; Net sock; std::thread body, reader; std::mutex m; std::string why; std::deque<std::string> log;
    void set(const std::string& s) { std::lock_guard g(m); why = s; }
    std::string reason() {
        std::lock_guard g(m);
        std::string t, bad;
        for (auto& l : log) { t += l + "\n"; if (l.find("ERROR") != l.npos) bad = l; }
        auto has = [&](const char* s) { return t.find(s) != t.npos; };
        if (has("CAMERA_IN_USE") || has("error: 1") || has("MAX_CAMERAS") || has("disconnected")) return "Камеру на телефоне заняла другая программа. Закрой на телефоне Camo и камеру.";
        if (has("CAMERA_DISABLED") || has("error: 3")) return "Телефон не пускает к камере. Разблокируй его экран и попробуй ещё раз.";
        return bad.empty() ? "" : "Телефон ответил: " + tail(bad, 200);
    }
    std::string bytes(size_t n) { if (n > 50u << 20) throw std::runtime_error("странные данные"); std::string b(n, 0); if (!sock.all(b.data(), n)) throw std::runtime_error("телефон замолчал"); return b; }
    static uint64_t big(const std::string& b, int from, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | (uint8_t)b[from + i]; return v; }
    void work() {
        push(serial);
        std::string id = scid();
        port = forward(serial, id);
        proc = launch(serial, {"scid=" + id, "log_level=info", "audio=false", "control=false", "tunnel_forward=true", "video_source=camera", "camera_id=" + cam, "camera_size=" + std::to_string(w) + "x" + std::to_string(h),
                               "camera_fps=" + std::to_string(fps), "video_codec=h264", "video_bit_rate=8000000", "stay_awake=true", "send_device_meta=false"});
        reader = std::thread([this] { std::string part, rest; while (proc->read(part)) { rest += part; size_t e; while ((e = rest.find('\n')) != rest.npos) { std::lock_guard g(m); log.push_back(trim(rest.substr(0, e))), rest.erase(0, e + 1); if (log.size() > 60) log.pop_front(); } } });
        bool ready = false;
        for (int i = 0; i < 100 && !ready; i++) {                  // программа на телефоне запускается около секунды
            if (!alive) return;
            if (!proc->alive()) { nap(.2); std::string s = reason(), l; { std::lock_guard g(m); for (size_t k = log.size() > 3 ? log.size() - 3 : 0; k < log.size(); k++) l += log[k] + " "; } throw Trouble(!s.empty() ? s : "Программа на телефоне не запустилась: " + tail(l, 250)); }
            char b;
            if (sock.connect(port, 2) && sock.recv(&b, 1) > 0) ready = true; else nap(.1);
        }
        if (!ready) throw Trouble(!reason().empty() ? reason() : "Телефон не начал передачу");
        sock.timeout(6), sock.fast();
        if (big(bytes(4), 0, 4) < 2) throw Trouble(!reason().empty() ? reason() : "Телефон не смог снять видео в таком размере");
        Decoder dec; std::string config; int skipped = 0;
        while (alive) {
            std::string q = bytes(12);
            if (q[0] & 0x80) continue;                             // новый размер картинки
            uint64_t flags = big(q, 0, 8);
            std::string data = bytes(big(q, 8, 4)); double at = ms();
            if (flags & 1ull << 62) { config = data; continue; }   // настройки видео: приклеиваем к следующему кадру
            bool old = sock.waiting() && skipped < 2;              // не успеваем разбирать: два кадра подряд пропустим, третий всё равно покажем
            skipped = old ? skipped + 1 : 0;
            cv::Mat f;
            bool any = dec.put(config, data, !old, f);
            config.clear();
            if (any && !old && !f.empty()) got++, give(f, at, double(flags & ((1ull << 61) - 1)));
        }
    }
};

class Dark {                                                       // гасит экран телефона, пока он работает камерой: меньше греется. Когда закрываемся, включается сам
public:
    explicit Dark(std::string s) : serial(s) { body = std::thread([this] { try { work(); } catch (std::exception& e) { say(std::string("Экран телефона не погас: ") + e.what()); } }); }
    ~Dark() { alive = false; body.join(); sock.close(); if (proc && !proc->wait(1)) proc->kill(); unforward(serial, port); }
private:
    std::string serial; int port = 0; Net sock; std::unique_ptr<Program> proc; std::thread body; std::atomic<bool> alive{true};
    void work() {
        std::string id = scid();
        port = forward(serial, id);
        proc = launch(serial, {"scid=" + id, "video=false", "audio=false", "control=true", "tunnel_forward=true", "send_device_meta=false"});
        for (int i = 0; i < 60 && alive; i++) { nap(.1); char b; if (sock.connect(port, 2) && sock.recv(&b, 1) > 0) { char off[2] = {10, 0}; sock.send(off, 2); return; } }      // «выключить экран» на языке scrcpy
    }
};

class Phone : public Camera {                                      // для остальной программы это обычная камера
public:
    Phone(const Cam& c, Settings& s) : Camera(c, s, {}), serial(c.id.substr(4)) { error_ = "Включаю камеру телефона…"; }
    ~Phone() override { close(); }
    void quick(bool on) override { if (fast.exchange(on) != on) change = true; }      // просить у телефона 60 кадров: на 720p он их даёт, и картинка не темнее
private:
    std::string serial; std::atomic<bool> fast{false}, change{false}; int no60 = 0; std::deque<double> lag;      // lag: на сколько кадр опоздал по часам телефона
    json saved(const json& add = {}) {
        json all = set.get("phones", json::object()), mine = part_in(all, serial);
        if (!add.empty()) mine.update(add), all[serial] = mine, set.put("phones", all);
        return mine;
    }
    void take(const cv::Mat& f, double t, double shot) {           // по проводу кадры приходят неровно, а сняты ровно: считаем по съёмке, и курсор не дрожит
        lag.push_back(t - shot / 1000);
        if (lag.size() > 150) lag.pop_front();
        give(f, std::max(prev + 1, std::min(t, shot / 1000 + *std::min_element(lag.begin(), lag.end()))));
    }
    void heat(const std::string& s) { std::lock_guard g(lock); heat_ = s; }
    void run() override {
        double wait = 1;
        while (alive) {
            try {
                std::string state;
                for (auto& p : phones()) if (p.serial == serial) state = p.state;
                if (state != "device") {
                    tell(state == "unauthorized" ? "Посмотри на телефон: там вопрос «Разрешить отладку по USB?». Нажми «Разрешить»." : state == "offline" ? "Телефон не отвечает. Вынь и вставь провод." : "Телефон отключился. Вставь провод, и камера включится сама.", false);
                    rest(1);
                    continue;
                }
                json how = saved();
                if (!how.contains("size") || how["size"].is_null()) {
                    tell("Узнаю, что умеет камера телефона…", true);
                    json b = best(serial);
                    std::string n = name; if (auto i = n.find(" по проводу"); i != n.npos) n.erase(i);
                    b["name"] = n, how = saved(b);
                }
                int w = how["size"][0], h = how["size"][1];
                change = false;
                bool many = fast && no60 < 2 && h <= 720, slow = false, again = false; int dark_ = 0; double began = ms(), looked = 0;
                lag.clear();
                Stream S(serial, how["cam"], w, h, many ? 60 : how["fps"].get<int>(), [this](const cv::Mat& f, double t, double s) { take(f, t, s); });
                std::unique_ptr<Dark> dark;
                while (alive && !S.over(.25)) {
                    if (S.got && !error().empty()) { tell("", false), set.put("camera8", id); if (set.get("phone.dark", false) == true) dark = std::make_unique<Dark>(serial); }
                    if (change.exchange(false) && no60 < 2 && fast != many) again = true, S.close();      // уже снимаем: включаем заново с другой частотой
                    if (many && S.got && ms() - began > 6000 && !again) {
                        dark_ = mean(last().f, 24) < DIM ? dark_ + 1 : 0;
                        if (fps < 45 || dark_ > 12) slow = true, S.close();      // не успевает или темно: возвращаемся к 30
                    }
                    if (S.got && ms() - looked > 20000) {          // не перегрелся ли
                        looked = ms();
                        try { auto [hot, st] = health(serial); heat(hot >= HOT || st >= WARM ? "Телефон нагрелся до " + std::to_string(std::lround(hot)) + "°. Сними чехол или дай ему отдохнуть, иначе он сам убавит кадры." : ""); } catch (Trouble&) {}
                    }
                }
                S.close(), S.over(8), dark.reset();
                if (!alive) return;
                if (again) continue;
                if (many && (!S.got || slow)) {                    // 60 кадров не вышло: до закрытия программы больше не просим
                    no60 += slow ? 2 : 1;
                    say(std::string("Телефон: с 60 кадрами ") + (slow ? "темно или не успевает" : "не вышло"));
                    if (slow) continue;
                }
                std::string e = S.error();
                tell(e.empty() ? "Телефон замолчал, включаю камеру ещё раз…" : e, e.empty());
                wait = S.got && ms() - began > 5000 ? 1 : std::min(6.0, wait * 1.5);      // не выходит несколько раз подряд: пробуем реже
                if (!S.got && e.find("размер") != e.npos) saved({{"size", nullptr}});
            } catch (Trouble& e) { tell(e.what(), false), wait = std::min(6.0, wait * 1.5); }
            catch (std::exception& e) { say(std::string("Телефон: ") + e.what()), tell("С телефоном что-то пошло не так, пробую ещё раз…", false), wait = std::min(6.0, wait * 1.5); }
            rest(wait);
        }
    }
};
bool mine = false;                                                 // adb открыли мы: за собой закроем, а чужой не тронем
}
std::vector<Cam> listed(Settings& set) {                           // пока человек не разрешил, adb не трогаем: только одна строчка, которая объясняет, что это
    std::vector<Cam> ask{{"tel", "Телефон Android по проводу", {}, "ask"}}, out;
    if (!have() || set.get("phone.ok", false) != true) return ask;
    try {
        if (!mine) { Net n; mine = !n.connect(5037, .3); }
        for (auto& p : phones()) {
            std::string name = !p.name.empty() ? p.name : text_in(part_in(set.get("phones", json::object()), p.serial), "name", "Телефон");
            out.push_back({"tel:" + p.serial, name + " по проводу", {}, p.state});
        }
    } catch (std::exception& e) { say(std::string("Телефон: ") + e.what()); }
    return out.empty() ? ask : out;
}
CameraP camera(const Cam& c, Settings& set) { return std::make_shared<Phone>(c, set); }
void finish() { if (mine) try { adb({"kill-server"}, "", 4); } catch (std::exception&) {} }
}

#include "kamera.h"
#include "raspoznavanie.h"
#include "telefon.h"
#include <fstream>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/videoio.hpp>
#include <regex>
#ifdef _WIN32
#include <windows.h>
#include <dshow.h>
#include <mfapi.h>
#include <mfidl.h>
#undef near
#undef far
#endif

// ---------- настройки ----------
Settings::Settings() : file(win::home() / "nastroyki.json") {
    std::string text = get_file(file); std::error_code e;
    d = json::parse(text, nullptr, false);
    if (d.is_object()) return;
    d = json::object();
    if (!text.empty()) fs::copy_file(file, fs::path(file) += ".isporchen", fs::copy_options::overwrite_existing, e), say("Настройки не прочитались, начинаю с обычных. Прежний файл рядом: nastroyki.json.isporchen");
}
json Settings::get(const std::string& k, json other) { std::lock_guard g(lock); auto i = d.find(k); return i == d.end() || !other.is_null() && i->type() != other.type() && !(i->is_number() && other.is_number()) ? other : *i; }      // не того вида, что ждали: файл испорчен, берём обычное
void Settings::put(const std::string& k, const json& v) {
    std::lock_guard g(lock);
    if (d.contains(k) && d[k] == v) return;
    d[k] = v;
    lost = !put_file(file, d.dump(1, ' ', false, json::error_handler_t::replace));
    if (lost) say("Настройки не сохранились");
}

// ---------- список камер ----------
namespace {
constexpr double DIM = 45;                                         // средняя яркость кадра, ниже которой света мало
constexpr int MF = cv::CAP_MSMF, DS = cv::CAP_DSHOW;
const std::regex PHONE("camo|iriun|droidcam|epoc|ivcam|iphone|android|phone|virtual|obs|ndi|xsplit|manycam|snap", std::regex::icase), DARK("\\bIR\\b|infrared|hello|depth", std::regex::icase);      // инфракрасная камера для входа в Windows: рукой ей не помашешь
void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }
#ifdef _WIN32
std::string utf8(const wchar_t* w) { int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); std::string s(std::max(0, n - 1), 0); WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr); return s; }
std::vector<std::string> names(int api) {                          // в том же порядке, в каком их нумерует OpenCV
    std::vector<std::string> out;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (api == MF) {
        if (!win::media()) return out;
        IMFAttributes* a = nullptr; IMFActivate** d = nullptr; UINT32 n = 0;
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return out;
        if (SUCCEEDED(MFCreateAttributes(&a, 1)) && SUCCEEDED(a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) && SUCCEEDED(MFEnumDeviceSources(a, &d, &n))) {
            for (UINT32 i = 0; i < n; i++) { WCHAR* s = nullptr; UINT32 k; if (SUCCEEDED(d[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &s, &k)) && s) out.push_back(utf8(s)), CoTaskMemFree(s); else out.push_back("Камера " + std::to_string(i + 1)); d[i]->Release(); }
            CoTaskMemFree(d);
        }
        if (a) a->Release();
        MFShutdown();
    } else {
        ICreateDevEnum* c = nullptr; IEnumMoniker* e = nullptr; IMoniker* m = nullptr;
        if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_ICreateDevEnum, (void**)&c))) return out;
        if (c->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &e, 0) == S_OK) {
            while (e->Next(1, &m, nullptr) == S_OK) {
                IPropertyBag* b = nullptr; VARIANT v; VariantInit(&v);
                std::string s = "Камера " + std::to_string(out.size() + 1);
                if (SUCCEEDED(m->BindToStorage(nullptr, nullptr, IID_IPropertyBag, (void**)&b))) { if (SUCCEEDED(b->Read(L"FriendlyName", &v, nullptr)) && v.vt == VT_BSTR) s = utf8(v.bstrVal); VariantClear(&v), b->Release(); }
                out.push_back(s), m->Release();
            }
            e->Release();
        }
        c->Release();
    }
    return out;
}
#endif
}
bool is_phone(const std::string& name) { return std::regex_search(name, PHONE); }
std::vector<Cam> cameras(Settings* set) {                          // сначала обычные камеры, потом телефоны и программы, потом инфракрасные
    std::vector<Cam> out;
#ifdef _WIN32
    for (int api : {MF, DS}) {
        std::map<std::string, int> seen; int i = 0;
        for (auto& n : names(api)) {
            int nth = ++seen[n];                                   // две одинаковые камеры не должны слиться в одну
            std::string name = nth == 1 ? n : n + " (" + std::to_string(nth) + ")";
            auto c = std::find_if(out.begin(), out.end(), [&](auto& q) { return q.name == name; });
            if (c == out.end()) out.push_back({name, name, {}, ""}), c = out.end() - 1;
            c->ids[api] = i++;
        }
    }
    auto rank = [](const Cam& c) { return std::regex_search(c.name, DARK) ? 2 : is_phone(c.name) ? 1 : 0; };
    std::stable_sort(out.begin(), out.end(), [&](auto& a, auto& b) { return rank(a) < rank(b); });
#endif
    if (auto f = win::env("RUKA_PROBA"); !f.empty()) out.push_back({"proba", "Проба", {}, ""});      // для проверок: вместо камеры записанное видео
    if (set) for (auto& c : phone::listed(*set)) out.push_back(c);
    return out;
}

// ---------- камера ----------
Camera::Camera(const Cam& c, Settings& s, Find f) : id(c.id), name(c.name), set(s), ids(c.ids), find(std::move(f)) {}
Camera::~Camera() { close(); }
void Camera::start() { body = std::thread([this] { try { run(); } catch (std::exception& e) { say("Камера: " + std::string(e.what())); tell("С камерой что-то пошло не так. Выбери её ещё раз.", false); } }); }
void Camera::close() { alive = false; fresh.notify_all(); if (body.joinable() && body.get_id() != std::this_thread::get_id()) body.join(); }
bool Camera::wait(long& n, Frame& out, double sec) {
    std::unique_lock g(lock);
    if (!fresh.wait_for(g, std::chrono::duration<double>(sec), [&] { return now_.n != n || !alive; }) || now_.n == n) return false;
    out = now_, n = now_.n;
    return true;
}
Frame Camera::last() { std::lock_guard g(lock); return now_; }
std::string Camera::error() { std::lock_guard g(lock); return error_; }
std::string Camera::heat() { std::lock_guard g(lock); return heat_; }
void Camera::tell(const std::string& s, bool w) { std::lock_guard g(lock); error_ = s, busy = w; }
void Camera::rest(double sec) { for (double end = clock_() + sec; alive && clock_() < end;) nap(.1); }
void Camera::give(const cv::Mat& f, double t) {                    // t: когда кадр пришёл, если это было раньше, чем сейчас
    t = nz(t, ms());
    if (prev) fps = 1 / (.93 / std::max(fps.load(), 1.0) + .07 * std::min(1.0, (t - prev) / 1000));
    prev = t;
    if (now_.n % 3 == 0) {                                         // заставка вместо живой картинки. Живые кадры различаются с первых же точек, поэтому сравнивать часто не дорого
        bool same = !old.empty() && old.size() == f.size() && f.isContinuous() && old.isContinuous() && !memcmp(old.data, f.data, f.total() * f.elemSize());
        if (!same) since = t;
        old = f, still = t - since > 5000, stuck = t - since > 1000;
    }
    { std::lock_guard g(lock); now_ = {f, now_.n + 1, t}; }
    fresh.notify_all();
}
// Способы открыть камеру. Одни камеры отдают хорошую картинку только сжатой (MJPG), виртуальные бывают капризны по-своему. Сначала просим 60 кадров: курсор тогда опаздывает меньше
std::vector<Camera::Way> Camera::ways() {
    return {{"MF 60", MF, 1280, 720, 60, ""}, {"MF 720", MF, 1280, 720, 30, ""}, {"DS 720 MJPG", DS, 1280, 720, 30, "MJPG"}, {"DS 720", DS, 1280, 720, 30, ""}, {"MF", MF, 0, 0, 0, ""}, {"DS", DS, 0, 0, 0, ""},
            {"DS NV12", DS, 1280, 720, 30, "NV12"}, {"DS YUY2", DS, 1280, 720, 30, "YUY2"}, {"DS 480", DS, 640, 480, 30, ""}, {"DS 1080", DS, 1920, 1080, 30, ""}};
}
void Camera::run() {
    std::string known = text_in(set.get("ways8", json::object()), id);
    std::vector<int> have{-1}; std::vector<Way> W;
    bool trust = !known.empty(); std::vector<std::pair<double, Way>> tried; std::vector<std::string> bad; size_t k = 0; int after = 0; double back = 0;
    auto first = [&](const std::string& n) { std::stable_sort(W.begin(), W.end(), [&](auto& a, auto& b) { return (a.name != n) < (b.name != n); }); };
    while (alive) {
        std::vector<int> apis;
        for (auto& [a, _] : ids) apis.push_back(a);
        if (!ids.empty() && apis != have) {                        // камера вернулась, но видна другим способом
            have = apis, W.clear();
            for (auto& w : ways()) if (ids.count(w.api)) W.push_back(w);
            first(known);
            tried.clear(), k = 0, bad.clear(), after = 0, back = 0;
            trust = std::any_of(W.begin(), W.end(), [&](auto& w) { return w.name == known; });      // проверенного способа среди новых нет: подбираем заново
        }
        if (W.empty()) { again(); continue; }
        Way w = W[k++ % W.size()];
        Tried r = attempt(w, !trust && tried.size() < 3 && W.size() > 1);
        if (!alive) return;
        if (r.why == "trial") {                                    // работает, но медленно: вдруг другой способ быстрее
            double score = std::min(r.fps, 30.0) / 30 * (r.h >= 700 ? 1 : r.h >= 470 ? .85 : .6);
            tried.push_back({score, w});
            tell("Подбираю для камеры лучший режим…", true);
        } else if (r.why == "dim") {
            std::erase_if(W, [&](auto& q) { return q.name == "MF 60" && W.size() > 1; });
            dim = true, k = 0, trust = false, bad.clear();
        } else if (r.why == "lost") {                              // шла и пропала: пробуем так же ещё раз
            k--, bad.clear(), trust = true, back = ms() + 60000;
            first(w.name), k = 0;
            why("lost"), again();
            continue;
        } else if (ms() < back) { if (r.why == "black") why("black"); k = 0, again(); continue; }      // минуту ждём возвращения той же камеры тем же способом
        else trust = false, bad.push_back(r.why);
        after += !tried.empty();
        if (!tried.empty() && (after >= 3 || k >= W.size())) {
            first(std::max_element(tried.begin(), tried.end(), [](auto& a, auto& b) { return a.first < b.first; })->second.name);
            trust = true, k = 0, tried.clear(), after = 0;
            continue;
        }
        if (!bad.empty() && tried.empty()) {
            auto has = [&](const char* s) { return std::count(bad.begin(), bad.end(), s) > 0; };
            why(has("black") ? "black" : has("silent") ? "silent" : "closed", bad.size() >= std::min<size_t>(3, W.size()));
            if (bad.size() % W.size() == 0) rest(3), again();
        }
        rest(.2);
    }
}
void Camera::again() { rest(.7); if (alive && find) ids = find(id); }      // после подключения заново номер камеры бывает другим
void Camera::why(const std::string& what, bool sure) {
    if (!sure) return tell("Подключаюсь к камере…", true);
    tell(what == "lost" ? "Камера отключилась. Проверь провод или телефон, я жду."
         : is_phone(name) ? "Нет картинки с телефона. Открой программу камеры на телефоне и на компьютере или выбери другую камеру."
         : what == "black" ? "Камера показывает чёрный кадр. Открой шторку на камере, включи свет или выбери другую камеру."
         : what == "silent" ? "Камера не отдаёт картинку. Наверное, её заняла другая программа: Zoom, Discord, Teams, OBS. Закрой её или выбери другую камеру."
         : "Камера не открывается. Закрой программы, которые могут её занимать: Zoom, Discord, Teams, OBS. Ещё проверь: Параметры Windows, Конфиденциальность, Камера, доступ для классических приложений.", false);
}
Camera::Tried Camera::attempt(const Way& w, bool trial) {          // работает, пока идут живые кадры
    auto num = ids.find(w.api);
    if (num == ids.end()) return {"closed"};                       // камеру вынули
    cv::VideoCapture cap(num->second, w.api);
    if (!w.code.empty()) cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc(w.code[0], w.code[1], w.code[2], w.code[3]));
    if (w.w) cap.set(cv::CAP_PROP_FRAME_WIDTH, w.w), cap.set(cv::CAP_PROP_FRAME_HEIGHT, w.h), cap.set(cv::CAP_PROP_FPS, w.fps);
    bool opened = cap.isOpened(); long got = 0, black = 0, base = 0; double good = ms(), start = 0, begun = 0; int H = 0;
    std::string res = opened ? "silent" : "closed";
    while (alive && opened) {
        cv::Mat f;
        bool ok = cap.read(f);
        double t = ms(); int top = 0;
        if (ok && f.type() == CV_8UC3) for (int y = 0; y < f.rows && top <= 24; y += 16) for (int x = 0; x < f.cols; x += 16) for (int c = 0; c < 3; c++) top = std::max<int>(top, f.ptr(y, x)[c]);
        if (top > 24) {
            if (!begun) begun = t;
            good = t, got++, H = f.rows;
            tell("", false);
            give(f, 0);
            if (t - begun < 1000) start = t, base = got;           // разгон не считаем
            else if (trial && t - start > 2000) {
                double v = (got - base) / (t - start) * 1000;
                if (v < 24 || H < 470) { say(name + ": " + w.name + " даёт " + std::to_string(int(v)) + " кадров, " + std::to_string(f.cols) + "x" + std::to_string(H) + ", пробую другой способ"); return {"trial", v, H}; }
                trial = false;
            }
            if (w.name == "MF 60" && fps > 45 && (got == 90 || got == 91) && mean(f, 16) < DIM) { say(name + ": 60 кадров, но темно, беру 30"); return {"dim", fps, H}; }      // при 60 кадрах камера собирает вдвое меньше света
            if (got == 60 && !trial || got == 120) keep(w.name);
            continue;
        }
        black += ok;
        if (t - good > (got ? 3000 : 2500)) break;
        if (!ok) nap(.02);
    }
    if (got) res = "lost"; else if (black) res = "black";
    say(name + ": " + w.name + ", живых кадров " + std::to_string(got) + ", чёрных " + std::to_string(black) + ", итог " + res);
    return {res, 0, H};
}
void Camera::keep(const std::string& way) {
    json w = set.get("ways8", json::object());
    w[id] = dim ? "MF 60" : way;
    set.put("ways8", w), set.put("camera8", id);
}

// ---------- проба: вместо камеры записанное видео, в том же виде, в каком его пишет программа ----------
namespace {
class Film : public Camera {
public:
    using Camera::Camera;
    ~Film() override { close(); }
private:
    // человека рисует другая программа: берём из файла самый свежий кадр
    void follow(const fs::path& f) {
        fs::file_time_type was{}; double at = 0; std::error_code e;
        for (; alive; nap(.004)) {
            auto now = fs::last_write_time(f, e);
            if (e || now == was) continue;
            std::ifstream in(f, std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), {});
            cv::Mat m = b.empty() ? cv::Mat() : cv::imdecode(b, cv::IMREAD_COLOR);
            if (!m.empty()) was = now, tell("", false), at = std::max(at + 1, ms()), give(m, at);
        }
    }
    // нарисованный человек слушается файла: появилось в нём «имя номер», играем этот кусок один раз. Иначе рука просто раскрыта
    void act(std::ifstream& pics, const std::vector<json>& rows, const fs::path& play) {
        std::string last; double was = 0;
        while (alive) {
            std::string now, name = "open"; std::getline(std::ifstream(play), now);
            if (!now.empty() && now != last) last = now, name = now.substr(0, now.find(' '));
            double t0 = ms(), t = t0; int n = 0;
            for (auto& d : rows) {
                if (d.value("c", "") != name) continue;
                if (!alive) return;
                if (name == "open") { std::string w; std::getline(std::ifstream(play), w); if (w != last) break; }
                std::vector<uint8_t> b(d["n"].get<size_t>());
                pics.seekg(d["at"].get<long long>()), pics.read((char*)b.data(), b.size());
                cv::Mat m = cv::imdecode(b, cv::IMREAD_COLOR);
                for (t = t0 + 1000.0 / 30 * ++n; alive && ms() < t;) nap(.002);
                if (!m.empty()) tell("", false), was = std::max(was + 1, ms()), give(m, was);
            }
            if (!n) nap(.02);
        }
    }
    void run() override {
        fs::path f = path8(win::env("RUKA_PROBA"));
        if (f.extension() == ".jpg") return follow(f);
        std::ifstream pics(f, std::ios::binary), list(fs::path(f).replace_extension(".jsonl"));
        std::vector<json> rows; std::string s;
        while (std::getline(list, s)) if (json d = json::parse(s, nullptr, false); d.contains("n") && d.contains("at")) rows.push_back(d);
        if (auto play = win::env("RUKA_PROBA_IGRA"); !play.empty()) return act(pics, rows, path8(play));
        double t0 = 0, was = 0; bool loop = win::env("RUKA_PROBA_RAZ").empty();
        while (alive && !rows.empty()) {
            t0 = ms() - rows[0]["t"].get<double>();
            for (auto& d : rows) {
                if (!alive) return;
                std::vector<uint8_t> b(d["n"].get<size_t>());
                pics.seekg(d["at"].get<long long>()), pics.read((char*)b.data(), b.size());
                cv::Mat m = cv::imdecode(b, cv::IMREAD_COLOR);
                while (alive && ms() < t0 + d["t"].get<double>()) nap(.002);
                if (m.empty()) continue;
                tell("", false), was = std::max(was + 1, ms()), give(m, was);
            }
            if (!loop) break;
        }
        while (alive) nap(.1);
    }
};
}
CameraP camera(const Cam& c, Settings& set, Camera::Find find) {
    if (c.id == "proba") return std::make_shared<Film>(c, set, find);
    if (c.id.rfind("tel:", 0) == 0) return phone::camera(c, set);
    return std::make_shared<Camera>(c, set, find);
}

// ---------- видео для проверки ----------
namespace { constexpr double RATE = 15, SLOW = 7, LONGEST = 25 * 60; constexpr uintmax_t SPARE = 3ull << 30; }
Video::Video(const fs::path& home, std::function<CameraP()> c, std::function<bool()> s, std::function<json()> p) : dir(home / "video"), cam(c), slow(s), part(p) {}
std::vector<fs::path> Video::files() {
    std::vector<fs::path> v; std::error_code e;
    for (auto& f : fs::directory_iterator(dir, e)) if (u8(f.path().filename()).rfind("video_", 0) == 0 && (f.path().extension() == ".mjpeg" || f.path().extension() == ".jsonl")) v.push_back(f.path());
    return v;
}
json Video::state() {
    uintmax_t size = 0; int n = 0; std::error_code e;
    for (auto& f : files()) { auto s = fs::file_size(f, e); if (!e) size += s; n += f.extension() == ".mjpeg"; }
    std::lock_guard g(say);
    return {{"on", on.load()}, {"sec", on ? std::lround(clock_() - since) : 0}, {"n", n}, {"mb", std::lround(size / 1048576.0)}, {"why", why}, {"dir", u8(dir)}};
}
void Video::start() {
    std::lock_guard g(lock);
    if (on) return;
    if (body.joinable()) body.join();
    std::error_code e;
    fs::create_directories(dir, e);
    auto s = fs::space(dir, e);
    if (e) return set("Видео не записывается: папка недоступна");
    if (s.available < SPARE) return set("На диске мало места, видео не записывается");
    set(""), since = clock_(), on = true;
    body = std::thread([this] { run(); });
}
void Video::stop() { std::lock_guard g(lock); on = false; if (body.joinable()) body.join(); }
void Video::erase() {                                              // удалить все видео, и только их
    stop();
    std::lock_guard g(lock);
    int left = 0; std::error_code e;
    for (auto& f : files()) if (!fs::remove(f, e)) left++;
    set(left ? "Не удалилось файлов: " + std::to_string(left) + ". Закрой их и попробуй ещё раз" : "");
}
void Video::run() {                                                // кадры подряд в JPEG, рядом список: какой кадр когда снят и какая точка была на экране
    std::string name = "video_" + stamp("%Y-%m-%d_%H-%M-%S"); std::error_code e;
    while (fs::exists(dir / (name + ".mjpeg"), e)) name += "_";    // две записи за одну секунду: вторая не затирает первую
    std::ofstream pics(dir / (name + ".mjpeg"), std::ios::binary), list(dir / (name + ".jsonl"), std::ios::binary);
    CameraP was; long n = 0, count = 0; double sent = 0; long long at = 0;
    { auto c = cam(); list << line({{"v", 1}, {"made", stamp()}, {"camera", c ? c->name : ""}}) << "\n"; }
    while (on) {
        if (clock_() - since > LONGEST) { set("Видео остановлено само: прошло 25 минут"); break; }
        auto c = cam();
        if (!c) { nap(.3); continue; }
        if (c != was) was = c, n = 0;
        double rest = sent + 1 / (slow() ? SLOW : RATE) - clock_();
        if (rest > .002) nap(std::min(rest, .2));
        Frame f;
        if (!c->wait(n, f, .3)) continue;
        sent = clock_();
        std::vector<uint8_t> j;
        if (!cv::imencode(".jpg", f.f, j, {cv::IMWRITE_JPEG_QUALITY, 90})) continue;
        pics.write((char*)j.data(), j.size());
        json d = {{"t", std::llround(f.at)}, {"at", at}, {"n", j.size()}, {"w", f.f.cols}, {"h", f.f.rows}};
        d.update(part());
        list << line(d) << "\n";
        if (!pics || !list) { set("Видео остановилось: не записывается файл"); break; }
        at += j.size();
        if (++count % 150 == 149 && fs::space(dir, e).available < SPARE) { set("Видео остановлено: на диске мало места"); break; }
    }
    on = false;
}

#include "raspoznavanie.h"
#include "obshee.h"
#include "windows_.h"
#include <opencv2/imgproc.hpp>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

// Устройство данных библиотеки, как в её файлах *_c.py
namespace {
struct Base {
    const char* buffer; unsigned count; const char* path; int fd, delegate, environment, system; const char *version, *ca, *app, *app_version, *npu;
    int threads; bool xnnpack; const char *kernels, *models, *token; int backend; size_t runtime, accelerator; void* context;
};
struct HandOptions { Base base; int mode, hands; float find, there, track; void *callback, *user; };
struct FaceOptions { Base base; int mode, faces; float find, there, track; bool shapes, matrix; void *callback, *user; };
struct Category { int index; float score; const char *name, *shown; };
struct Categories { Category* q; uint32_t n; };
struct Point { float x, y, z; bool has_v; float v; bool has_p; float p; const char* name; };
struct Points { Point* q; uint32_t n; };
struct Matrix { uint32_t rows, cols; float* data; };
struct HandResult { Categories* side; uint32_t sides; Points* flat; uint32_t flats; Points* world; uint32_t worlds; };
struct FaceResult { Points* faces; uint32_t n; Categories* shapes; uint32_t shapes_n; Matrix* m; uint32_t m_n; };
struct {
    int (*handCreate)(HandOptions*, void**, char**); int (*handVideo)(void*, void*, void*, int64_t, HandResult*, char**); void (*handResult)(HandResult*); int (*handClose)(void*, char**);
    int (*faceCreate)(FaceOptions*, void**, char**); int (*faceVideo)(void*, void*, void*, int64_t, FaceResult*, char**); void (*faceResult)(FaceResult*); int (*faceClose)(void*, char**);
    int (*image)(int, int, int, const uint8_t*, int, void**, char**); void (*imageFree)(void*); void (*errorFree)(void*);
} mp;

void check(int status, char* why) {
    if (!status) return;
    std::string s = why ? why : "код " + std::to_string(status);
    if (why) mp.errorFree(why);
    throw std::runtime_error(s);
}
Base base(const std::string& model, bool gpu) {
    Base b{};
    b.buffer = model.data(), b.count = (unsigned)model.size(), b.fd = -1, b.delegate = gpu ? 2 : 1;
#ifdef _WIN32
    b.system = 3;
#else
    b.system = 1;
#endif
    return b;
}
struct Image {                                                     // картинка для библиотеки: строки подряд, без пропусков
    void* p = nullptr;
    explicit Image(const cv::Mat& m) { char* e = nullptr; check(mp.image(1, m.cols, m.rows, m.data, (int)(m.total() * m.elemSize()), &p, &e), e); }
    ~Image() { if (p) mp.imageFree(p); }
};
}

#ifdef _WIN32
// Библиотека распознавания большая, поэтому лежит сжатой. При первом запуске распаковываем: рядом, а если туда нельзя, к настройкам
static fs::path unpacked(const fs::path& dir) {
    const char* name = "libmediapipe.dll"; std::error_code e;
    fs::path packed = dir / "libmediapipe.dll.gz", spare = win::home() / name;
    if (fs::exists(dir / name, e)) { fs::remove(packed, e); return dir / name; }
    if (!fs::exists(packed, e)) return fs::exists(spare, e) ? spare : dir / name;
    for (fs::path to : {dir / name, spare}) {
        fs::path half = to; half += ".tmp";
        fs::create_directories(to.parent_path(), e);
        if (!ungz(packed, half)) { fs::remove(half, e); continue; }
        if (!move_file(half, to, 12)) fs::remove(half, e);
        if (!fs::exists(to, e)) continue;
        if (to != spare) fs::remove(packed, e);
        return to;
    }
    return dir / name;
}
// Внутри библиотеки распознавания есть статистика Google: сведения о работе уходят на play.googleapis.com. Нам она не нужна, поэтому отправку закрываем:
// вместо HttpSendRequestA из WININET.dll библиотека попадает сюда и слышит то же, что без интернета. Остальное не трогаем: если не дать ей даже открыть WinINet, она роняет программу
static BOOL WINAPI unsent(void*, const char*, DWORD, void*, DWORD) { SetLastError(12007); return FALSE; }
static bool hush(HMODULE lib) {
    auto base = reinterpret_cast<BYTE*>(lib); auto head = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew); bool done = false;
    auto& where = head->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!where.VirtualAddress) return false;
    for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + where.VirtualAddress); d->Name; d++) {
        if (_stricmp(reinterpret_cast<char*>(base + d->Name), "wininet.dll") || !d->OriginalFirstThunk) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk), code = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, code++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) || strncmp(reinterpret_cast<char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name), "HttpSendRequest", 15)) continue;
            DWORD old;
            if (!VirtualProtect(&code->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return false;
            code->u1.Function = reinterpret_cast<ULONG_PTR>(&unsent), done = true;
            VirtualProtect(&code->u1.Function, sizeof(void*), old, &old);
        }
    }
    return done;
}
#endif
std::string engine_open(const fs::path& dir) {
#ifdef _WIN32
    HMODULE lib = LoadLibraryExW(unpacked(dir).wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!lib) return "нет файла распознавания libmediapipe.dll или он не открылся, код " + std::to_string(GetLastError());
    if (!hush(lib)) return "библиотека распознавания не той версии";
    auto get = [&](auto& f, const char* n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(lib, n))); return f != nullptr; };
#else
    void* lib = dlopen((dir / "libmediapipe.so").c_str(), RTLD_NOW);
    if (!lib) return dlerror();
    auto get = [&](auto& f, const char* n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(dlsym(lib, n)); return f != nullptr; };
#endif
    bool ok = get(mp.handCreate, "MpHandLandmarkerCreate") && get(mp.handVideo, "MpHandLandmarkerDetectForVideo") && get(mp.handResult, "MpHandLandmarkerCloseResult") && get(mp.handClose, "MpHandLandmarkerClose")
        && get(mp.faceCreate, "MpFaceLandmarkerCreate") && get(mp.faceVideo, "MpFaceLandmarkerDetectForVideo") && get(mp.faceResult, "MpFaceLandmarkerCloseResult") && get(mp.faceClose, "MpFaceLandmarkerClose")
        && get(mp.image, "MpImageCreateFromUint8Data") && get(mp.imageFree, "MpImageFree") && get(mp.errorFree, "MpErrorFree");
    return ok ? "" : "библиотека распознавания не той версии";
}

Lens::Lens(const std::string& model, int n, Conf c, bool gpu) {
    HandOptions o{base(model, gpu), 2, n, c.find, c.there, c.track, nullptr, nullptr};
    char* e = nullptr;
    check(mp.handCreate(&o, &h, &e), e);
}
Lens::~Lens() { char* e = nullptr; if (h && mp.handClose(h, &e) && e) mp.errorFree(e); }

Hands Lens::look(const cv::Mat& f, const Part* part, const std::vector<Spot>& holes, double t) {
    int H = f.rows, W = f.cols;
    cv::Rect r(0, 0, W, H);
    if (part && part->n * H < W - 1) {
        int n = int(part->n * H);
        r.x = std::max(0, std::min(int(part->a * H), W - n)), r.y = std::max(0, std::min(int(part->b * H), H - n));
        r.width = std::min(W, r.x + n) - r.x, r.height = std::min(H, r.y + n) - r.y;
    }
    cv::Mat g = f(r);
    if (!holes.empty() || !g.isContinuous()) {
        g.copyTo(copy), g = copy;
        for (auto& q : holes) {
            auto at = [&](double v, int o, int most) { return std::min(most, std::max(0, int(v * H) - o)); };
            cv::Rect k(cv::Point(at(q.x - q.s, r.x, r.width), at(q.y - q.s, r.y, r.height)), cv::Point(at(q.x + q.s, r.x, r.width), at(q.y + q.s, r.y, r.height)));
            if (k.area() > 0) g(k).setTo(0);
        }
    }
    last = std::max(last + 1, (long long)(t * 1000));
    Image img(g);
    HandResult R{};
    char* e = nullptr;
    check(mp.handVideo(h, img.p, nullptr, last, &R, &e), e);
    double kx = double(r.width) / W, ky = double(r.height) / H, dx = double(r.x) / W, dy = double(r.y) / H;
    Hands out;
    for (uint32_t i = 0; i < std::min({R.flats, R.worlds, R.sides}); i++) {
        if (R.flat[i].n < 21 || R.world[i].n < 21 || !R.side[i].n) continue;
        std::array<P2, 21> p; std::array<P3, 21> w;
        for (int j = 0; j < 21; j++) { auto &a = R.flat[i].q[j], &b = R.world[i].q[j]; p[j] = {a.x * kx + dx, a.y * ky + dy}, w[j] = {b.x, b.y, b.z}; }
        auto& c = R.side[i].q[0];
        out.push_back(std::make_shared<Hand>(p, w, c.name && !strcmp(c.name, "Right"), c.score, double(W) / H));
    }
    mp.handResult(&R);
    return out;
}

// ---------- лицо ----------
namespace {
constexpr double WIDE = 2.3;                                       // во сколько раз вырезанный кусок больше лица
constexpr double PIECES[10][3] = {{.5, .5, 1}, {.5, .5, 9}, {.3, .5, 1}, {.7, .5, 1}, {.5, .35, .6}, {.3, .35, .6}, {.7, .35, .6}, {.5, .65, .6}, {.15, .5, .6}, {.85, .5, .6}};
int whole(double v) { return (int)std::nearbyint(v); }
}
Finder::Finder(const std::string& model) {
    FaceOptions o{base(model, false), 2, 1, .5f, .5f, .5f, true, true, nullptr, nullptr};
    char* e = nullptr;
    check(mp.faceCreate(&o, &h, &e), e);
}
Finder::~Finder() { char* e = nullptr; if (h && mp.faceClose(h, &e) && e) mp.errorFree(e); }
cv::Rect Finder::piece(int w, int h) const {
    auto [x, y, s] = PIECES[k % 10];
    if (s > 1) return {0, 0, w, h};
    int a = whole(std::min(w, h) * s);
    return {whole(std::max(0.0, std::min(double(w - a), w * x - a / 2.0))), whole(std::max(0.0, std::min(double(h - a), h * y - a / 2.0))), a, a};
}
std::optional<Raw> Finder::look(const cv::Mat& f, double ms) {
    int H = f.rows, W = f.cols;
    cv::Rect r = box.value_or(piece(W, H)) & cv::Rect(0, 0, W, H);
    cv::Mat c = f(r), rgb;
    if (std::max(r.width, r.height) > 800) {
        double q = 640.0 / std::max(r.width, r.height);
        cv::resize(c, c, {whole(r.width * q), whole(r.height * q)}, 0, 0, cv::INTER_AREA);
    }
    double lum = mean(c, 8);
    if (lum < 80) c = light(c, lum);
    cv::cvtColor(c, rgb, cv::COLOR_BGR2RGB);
    last = std::max(last + 1, (long long)ms);
    Image img(rgb);
    FaceResult R{};
    char* e = nullptr;
    check(mp.faceVideo(h, img.p, nullptr, last, &R, &e), e);
    if (!R.n || R.faces[0].n < 478) {
        mp.faceResult(&R);
        if (++miss >= 4 || !box) box.reset(), k++;                 // потеряли совсем: ищем в другой части кадра
        return {};
    }
    miss = 0;
    Raw out;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    for (uint32_t i = 0; i < R.faces[0].n; i++) {
        auto& p = R.faces[0].q[i];
        double x = r.x + double(p.x) * r.width, y = r.y + double(p.y) * r.height;
        x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        out.P.push_back({(x - W / 2.0) / H, (y - H / 2.0) / H, double(p.z) * r.width / H});
    }
    double size = std::max(x1 - x0, y1 - y0), mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    if (!box || box->width != box->height || !(.7 < size * WIDE / box->width && size * WIDE / box->width < 1.4) || std::max(std::abs(mx - box->x - box->width / 2.0), std::abs(my - box->y - box->height / 2.0)) > .14 * box->width) {
        int s = whole(std::max(80.0, std::min({double(W), double(H), size * WIDE})));      // кусок двигаем редко: иначе от него дрожали бы и точки
        box = cv::Rect(whole(std::max(0.0, std::min(double(W - s), mx - s / 2.0))), whole(std::max(0.0, std::min(double(H - s), my - s / 2.0))), s, s);
    }
    if (R.shapes_n) for (uint32_t i = 0; i < R.shapes[0].n; i++) if (R.shapes[0].q[i].name) out.blend[R.shapes[0].q[i].name] = R.shapes[0].q[i].score;
    out.M = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (R.m_n && R.m[0].rows >= 3 && R.m[0].cols == 4) for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) out.M[4 * i + j] = R.m[0].data[j * R.m[0].rows + i];
    mp.faceResult(&R);
    return out;
}

cv::Mat light(const cv::Mat& f, double lum) {
    double g = std::max(.45, std::log(110 / 255.0) / std::log(std::max(lum, 8.0) / 255));
    cv::Mat t(1, 256, CV_8U), out;
    for (int i = 0; i < 256; i++) t.data[i] = (uint8_t)(std::pow(i / 255.0, g) * 255);
    cv::LUT(f, t, out);
    return out;
}
double mean(const cv::Mat& f, int step) {
    double s = 0; long n = 0;
    for (int y = 0; y < f.rows; y += step) { auto p = f.ptr<uint8_t>(y); for (int x = 0; x < f.cols; x += step) s += p[3 * x] + p[3 * x + 1] + p[3 * x + 2], n += 3; }
    return n ? s / n : 0;
}
bool covered(const Face& f, const Hands& Q) {
    for (auto& q : Q) {
        double wide = q->points[9].x > .001 ? q->l[9].x / q->points[9].x : 16.0 / 9;
        auto at = [&](int i) { return P2{(q->points[i].x - .5) * wide, q->points[i].y - .5}; };
        for (int i = 1; i < 21; i++) {
            P2 a = at(i == 5 ? 0 : i == 9 ? 5 : i == 13 ? 9 : i == 17 ? 13 : i - 1), b = at(i);
            for (double side : {-.35, .35}) {                      // до каждого глаза
                double ex = f.x() + side * f.s(), ey = f.y(), dx = b.x - a.x, dy = b.y - a.y;
                double u = std::max(0.0, std::min(1.0, ((ex - a.x) * dx + (ey - a.y) * dy) / (dx * dx + dy * dy + 1e-9)));
                if (std::hypot(a.x + u * dx - ex, a.y + u * dy - ey) < .33 * f.s()) return true;
            }
        }
    }
    return false;
}

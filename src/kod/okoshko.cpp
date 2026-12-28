// Окошко поверх всех окон: рамка кадра, точка руки, что сейчас происходит и какой режим включён. Видео в нём нет.
// Щелчки проходят сквозь него, а когда под ним курсор, оно становится прозрачным. Рисуем сами в память, Windows только показывает готовую картинку
#include "prilozhenie.h"
#include <opencv2/imgproc.hpp>
#ifdef _WIN32
#include <windows.h>
#undef near
#undef far
#endif

namespace {
struct Ink { int r, g, b; bool operator==(const Ink&) const = default; cv::Scalar cv(double a = 255) const { return {double(b), double(g), double(r), a}; } };
constexpr Ink BACK{0x13, 0x15, 0x17}, FIELD{0x24, 0x27, 0x2b}, TEXT{0xf1, 0xf2, 0xf4}, WHITE{255, 255, 255}, EDGE{0xff, 0x8a, 0x65}, AMBER{0xff, 0xb7, 0x03}, GREY{0x8b, 0x92, 0x9d}, CALM{0x3b, 0x40, 0x46}, SOFT{0xa3, 0xaa, 0xb5}, RED{0xd3, 0x14, 0x2b};      // жёлтый рука и нажатие, белый взгляд, красноватый край кадра
constexpr double FLASH = .45, HIT = .3;                            // столько видно кольцо там, куда взгляд перекинул курсор; столько видно, что щелчок засчитан
struct Dot { double x, y; Ink color; std::string kind; bool operator==(const Dot&) const = default; };
struct View { std::string words; std::optional<Dot> spot; std::vector<std::string> sides; std::optional<std::pair<double, double>> roll; std::string mode; std::optional<Ink> eye; bool operator==(const View&) const = default; };

// Точка с гладкими краями. full: ведёт, open: видна, но не ведёт, ring: пальцы сжаты, hit: щелчок, hold: кнопка зажата, both: зажата правая и нажата левая,
// up, down: листает, up2, down2: листает быстро, mid: прокрутка стоит, peace: показан знак, wait: кулак, пауза
void dot(cv::Mat& to, cv::Point2d at, double size, Ink color, const std::string& kind) {
    const int n = 2 * (int)std::lround(size * 2.3) + 1, z = 8;
    cv::Mat a = cv::Mat::zeros(n * z, n * z, CV_8U), dark = a.clone();
    cv::Point c(n * z / 2, n * z / 2); double r = size * z;
    auto in = [&](std::initializer_list<const char*> v) { return std::any_of(v.begin(), v.end(), [&](auto q) { return kind == q; }); };
    auto R = [](double v) { return (int)std::lround(v); };
    bool big = in({"ring", "hit", "hold", "both"}), arrow = in({"up", "down", "up2", "down2", "mid", "wait"});
    if (kind == "wait") {                                          // две чёрточки, как у паузы на плеере
        for (double dx : {-.8, .8}) {
            cv::Point p(R(c.x + (dx - .45) * r), R(c.y - 1.35 * r)), q(R(c.x + (dx + .45) * r), R(c.y + 1.35 * r)), m(R(1.5 * z), R(1.5 * z));
            cv::rectangle(dark, p - m, q + m, 255, -1), cv::rectangle(a, p, q, 255, -1);
        }
    } else if (arrow) {
        double k = r * 1.5; bool down = kind.rfind("down", 0) == 0, two = kind.back() == '2';
        std::vector<cv::Point2d> one = kind == "mid" ? std::vector<cv::Point2d>{{-1, -.22}, {1, -.22}, {1, .22}, {-1, .22}} : std::vector<cv::Point2d>{{-1, .5}, {0, -.6}, {1, .5}};
        for (double dy : two ? std::vector<double>{-.62, .62} : std::vector<double>{0}) {
            std::vector<std::vector<cv::Point>> q(1);
            for (auto& p : one) q[0].push_back({R(c.x + p.x * k), R(c.y + (p.y + dy) * k * (down ? -1 : 1))});
            cv::fillPoly(a, q, 255), cv::polylines(dark, q, true, 255, 3 * z), cv::fillPoly(dark, q, 255);
        }
    } else {
        cv::circle(dark, c, R(r * (big ? 2 : 1) + 1.5 * z), 255, -1);
        auto ring = [&](double d, double w) { cv::circle(a, c, R(d), 255, std::max(1, R(w * r))); };
        if (kind == "open") ring(r * .85, .38);
        else if (in({"ring", "both"})) cv::circle(a, c, R(r * .8), 255, -1), ring(r * 1.75, .4);
        else if (kind == "hold") ring(r * 2.05, .28), cv::circle(a, c, R(r * 1.5), 255, -1);      // большой кружок с тонким светлым кольцом: видно, что держит, а не щёлкнул
        else cv::circle(a, c, R(r * (big ? 2 : 1)), 255, -1);
    }
    cv::Mat f, d;
    cv::resize(a, f, {n, n}, 0, 0, cv::INTER_AREA), cv::resize(dark, d, {n, n}, 0, 0, cv::INTER_AREA);
    cv::Point o(R(at.x) - n / 2, R(at.y) - n / 2);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        cv::Point p = o + cv::Point(x, y);
        if (p.x < 0 || p.y < 0 || p.x >= to.cols || p.y >= to.rows) continue;
        double u = f.at<uint8_t>(y, x) / 255.0, k = std::max(f.at<uint8_t>(y, x), d.at<uint8_t>(y, x)) / 255.0;
        auto& q = to.at<cv::Vec4b>(p); cv::Scalar i = color.cv(), b = BACK.cv();
        for (int j = 0; j < 3; j++) q[j] = cv::saturate_cast<uint8_t>((i[j] * u + b[j] * (1 - u)) * k + q[j] * (1 - k));
    }
}

// Что показать: слова, точка, жёлтые стороны, центр прокрутки и её зона покоя. Пусто: оставить как есть
std::optional<View> look(App& a, double clock) {
    std::lock_guard g(a.busy);
    json s = a.state(); std::string st = s["st"], note = s["note"]; auto c = a.camera(); Brain& b = a.brain; Place& p = a.place; Eyes& e = a.eyes;
    View v; bool lost = p.lost(clock), off = !a.on; Roll& R = b.roll;
    auto is = [&](std::initializer_list<const char*> l) { return std::any_of(l.begin(), l.end(), [&](auto q) { return st == q; }); };
    v.sides = p.near();
    bool sign = !off && !lost && R.on && p.x, roll = sign && is({"roll", "wait"}), peace = sign && st == "peace";
    double pace = clock - a.now_hands.first < Mouse::DEAF ? R.v : 0;      // кадры пропали: колесо уже стоит
    if (st == "wait" && !lost && !roll) return {};                 // рука мигнула на пару кадров: не дёргаемся
    bool fist = !off && st == "fist", lead = !off && is({"move", "press", "drag", "right", "aim", "shot", "mid", "midhold"}) || roll || peace;
    if (lost || !p.x) v.sides.clear();
    if (b.mirror) for (auto& k : v.sides) k = k == "left" ? "right" : k == "right" ? "left" : k;
    bool edge = !v.sides.empty();
    std::string press = b.state == "press" ? "Левая" : "", key = a.keys["pause"];
    v.words = c && !c->error().empty() ? "Нет картинки с камеры" : c && c->still ? "Картинка с камеры застыла" : a.check.on ? "Калибровка руки" : a.blocked ? "Окно администратора: рука не действует" : !note.empty() ? note : off ? "Выключена, включить: " + key : st == "user" ? "Работает обычная мышь"
        : fist ? "Кулак: пауза"                                    // и когда руку опустили: место курсора помним
        : lost ? (p.x ? "Верни руку в кадр" : "Подними руку") : !lead ? (edge ? "Рука у края" : "Раскрой ладонь к камере") : st == "drag" ? "Левая зажата" : st == "shot" ? "Левая и правая" : st == "midhold" ? "Колёсико зажато" : st == "aim" ? "Правая зажата"
        : roll ? (pace > 0 ? "Листаю вверх" : pace < 0 ? "Листаю вниз" : "Прокрутка стоит") : peace ? "Колёсико: убери или потяни" : e.mode == "gaze" && clock - e.flash.t < .7 ? "Перекинул"
        : clock - a.hit < HIT ? (a.second == "M" ? "Щелчок колёсиком" : a.second == "R" ? "Правый щелчок" : "Левый щелчок") : st == "press" ? "Левая" : st == "right" ? "Правая" : st == "mid" ? "Колёсико" : edge ? "Рука у края" : "Рука ведёт";
    if (e.mode != "gaze") v.mode = "Только рука";                  // какой режим: слова и цвет глаза
    else if (e.st != "on") v.mode = e.st == "need" || e.st == "off" || e.st == "weak" ? "Взгляд не настроен" : "Взгляд ждёт проверку", v.eye = GREY;
    else if (!e.wary.empty()) v.mode = e.wary == "cam" ? "Камера сдвинулась" : "Взгляд подстраивается", v.eye = GREY;
    else v.mode = "Рука и взгляд", v.eye = e.d && clock - e.t < .6 ? WHITE : GREY;
    v.words = tr(v.words), v.mode = tr(v.mode);
    if (!p.x) return v;
    double x = b.mirror ? 1 - *p.x : *p.x;
    if (roll || peace) {
        std::string k = peace || !pace ? "mid" : std::string(pace > 0 ? "up" : "down") + (std::abs(R.push) > .9 ? "2" : "");
        v.spot = Dot{x, std::clamp(R.y, 0.0, 1.0), edge ? EDGE : peace ? AMBER : WHITE, k}, v.roll = {{R.y0, Roll::DEAD * R.size}};
        return v;
    }
    bool hit = lead && clock - a.hit < HIT;
    std::string k = fist ? "wait" : lost ? "full" : st == "shot" ? "both" : lead && is({"drag", "aim", "midhold"}) ? "hold" : hit ? "hit" : lead && is({"press", "right", "mid"}) ? "ring" : lead ? "full" : "open";
    v.spot = Dot{x, *p.y, lost ? GREY : k == "ring" || k == "hit" || k == "hold" || k == "both" ? AMBER : edge || fist ? EDGE : WHITE, k};      // нажатие жёлтое, и край кадра его не перебивает: полоса у края всё равно видна
    return v;
}

#ifdef _WIN32
std::wstring wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
class Layer {                                                      // прозрачное окно поверх всех, щелчки проходят сквозь него и ввод оно не забирает
public:
    cv::Mat pic;                                                   // BGRA
    Layer() {
        static ATOM kind = [] { WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"RukaOkoshko"; return RegisterClassW(&c); }();
        w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, MAKEINTATOM(kind), L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        dc = CreateCompatibleDC(nullptr);
    }
    ~Layer() { DestroyWindow(w); if (bmp) SelectObject(dc, old), DeleteObject(bmp); DeleteDC(dc); }
    void size(int W, int H) {
        if (pic.cols == W && pic.rows == H) return;
        if (bmp) SelectObject(dc, old), DeleteObject(bmp);
        BITMAPINFO b{}; void* p = nullptr;
        b.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bmp = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &p, nullptr, 0), old = SelectObject(dc, bmp);
        pic = cv::Mat(H, W, CV_8UC4, p);
    }
    int text(const std::string& s, int px, bool bold, int x, int y, Ink c, bool draw, int most = 1 << 20) {      // y: середина строки. Возвращает ширину
        std::wstring q = wide(s); SIZE z{};
        for (;; px--) {
            HFONT f = font(px, bold);
            HGDIOBJ was = SelectObject(dc, f);
            GetTextExtentPoint32W(dc, q.c_str(), (int)q.size(), &z);
            if (z.cx <= most || px <= 8) { if (draw) { if (most < 1 << 20) x -= z.cx / 2; SetBkMode(dc, TRANSPARENT), SetTextColor(dc, RGB(c.r, c.g, c.b)), TextOutW(dc, x, y - z.cy / 2, q.c_str(), (int)q.size()), GdiFlush(); } SelectObject(dc, was); return z.cx; }
            SelectObject(dc, was);
        }
    }
    void show(int x, int y, double alpha) {                        // картинка готова: показать её на этом месте
        POINT to{x, y}, from{0, 0}; SIZE z{pic.cols, pic.rows}; BLENDFUNCTION b{AC_SRC_OVER, 0, BYTE(std::lround(alpha * 255)), AC_SRC_ALPHA};
        UpdateLayeredWindow(w, nullptr, &to, &z, dc, &from, 0, &b, ULW_ALPHA);
        if (!on) on = true, ShowWindow(w, SW_SHOWNOACTIVATE), top();
    }
    void move(int x, int y) { POINT to{x, y}; UpdateLayeredWindow(w, nullptr, &to, nullptr, nullptr, nullptr, 0, nullptr, 0); }
    void hide() { if (on) on = false, ShowWindow(w, SW_HIDE); }
    void top() { SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    bool on = false;
private:
    HWND w; HDC dc; HBITMAP bmp = nullptr; HGDIOBJ old = nullptr; std::map<std::pair<int, bool>, HFONT> fonts;
    HFONT font(int px, bool bold) { auto& f = fonts[{px, bold}]; if (!f) f = CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); return f; }
};
#else
class Layer {                                                      // для проверок не в Windows: картинку можно сохранить, показывать нечего
public:
    cv::Mat pic; bool on = false;
    void size(int W, int H) { pic.create(H, W, CV_8UC4); }
    int text(const std::string& s, int px, bool, int, int, Ink, bool, int = 1 << 20) { return int(s.size() * px / 4); }
    void show(int, int, double) { on = true; }
    void move(int, int) {}
    void hide() { on = false; }
    void top() {}
};
#endif
void corners(cv::Mat& p, double r) {                               // скруглить углы: непрозрачность по краю и цвет, уже умноженный на неё, как просит Windows
    for (int y = 0; y < p.rows; y++) for (int x = 0; x < p.cols; x++) {
        double dx = std::max({r - x - .5, x + .5 - (p.cols - r), 0.0}), dy = std::max({r - y - .5, y + .5 - (p.rows - r), 0.0}), a = std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0);
        auto& q = p.at<cv::Vec4b>(y, x);
        if (a < 1) for (int j = 0; j < 3; j++) q[j] = uint8_t(q[j] * a);
        q[3] = uint8_t(std::lround(a * 255));
    }
}

class Window {
public:
    explicit Window(App& a) : app(a) {
#ifdef _WIN32
        HDC s = GetDC(nullptr); zoom = std::max(1.0, GetDeviceCaps(s, LOGPIXELSX) / 96.0); ReleaseDC(nullptr, s);
#endif
        for (Layer* l : {&ring, &gaze}) {                          // кольцо там, куда взгляд перекинул курсор, и кольцо «куда я смотрю»
            int n = (int)std::lround(74 * zoom), k = std::max(3, (int)std::lround(5 * zoom)); cv::Mat big = cv::Mat::zeros(n * 4, n * 4, CV_8UC4), small;
            l->size(n, n);
            cv::circle(big, {n * 2, n * 2}, n * 2 - 4 * k, BACK.cv(), 4 * (k + 4)), cv::circle(big, {n * 2, n * 2}, n * 2 - 4 * k, AMBER.cv(), 4 * k);      // тёмная кайма: кольцо видно и на белой странице
            cv::resize(big, small, {n, n}, 0, 0, cv::INTER_AREA), small.copyTo(l->pic);
        }
        int px = (int)std::lround(13 * zoom), H = (int)std::lround(26 * zoom), W = red.text(tr("●  Идёт запись видео"), px, true, 0, 0, WHITE, false) + (int)std::lround(20 * zoom);      // красная метка, пока пишется видео
        red.size(W, H), red.pic.setTo(RED.cv()), red.text(tr("●  Идёт запись видео"), px, true, W / 2, H / 2, WHITE, true, W), corners(red.pic, 6 * zoom);
    }
    void step(bool slow) {                                         // slow: раз в секунду смотрим, не сменились ли монитор и камера и не закрыло ли нас другое окно
        double t = clock_(); Okno o; std::pair<int, int> size; bool quiet, rec; decltype(app.eyes.flash) flash; std::optional<P2> eye;
        {
            std::lock_guard g(app.busy);
            o = app.okno, size = app.size, quiet = app.eyes.quiet(), rec = app.eyes.video.on, flash = app.eyes.flash, eye = spot_of(t);      // quiet: калибровка взгляда, убираем с экрана всё своё
        }
        if (slow || !area.w) area = win::space();
        bool glow = !quiet && t - flash.t < FLASH; int half = ring.pic.cols / 2;
        if (glow && !ring.on) ring.show(int(flash.at.x) - half, int(flash.at.y) - half, 1); else if (!glow) ring.hide();
        if (eye && !quiet) { if (gaze.on) gaze.move(int(eye->x) - half, int(eye->y) - half); else gaze.show(int(eye->x) - half, int(eye->y) - half, 1); } else gaze.hide();
        if (rec && !quiet) { if (!red.on || slow) red.show(int(area.x + (area.w - red.pic.cols) / 2), int(area.y), 1), red.top(); } else red.hide();
        if (!o.show || quiet) return me.hide();
        if (slow) me.top();
        bool fresh = !(o == okno_) || size != size_ || !(area.x == area_.x && area.y == area_.y && area.w == area_.w && area.h == area_.h);
        if (fresh) okno_ = o, size_ = size, area_ = area, build(), was.reset();
        auto v = look(app, t);
        if (!v) v = was;
        if (!v) return;
        auto at = win::where();
        double a = at && at->x >= X - 6 && at->x < X + W + 6 && at->y >= Y - 6 && at->y < Y + H + 6 ? .25 : .92;
        if (was && *was == *v && a == alpha && me.on) return;
        if (!was || !(*was == *v)) draw(*v), was = v;
        alpha = a, me.show(X, Y, a);
#ifndef _WIN32
        if (auto f = win::env("RUKA_OKOSHKO"); !f.empty()) put_file(f, v->words + " | " + v->mode + " | " + (v->spot ? v->spot->kind : "") + "\n");
#endif
    }
private:
    App& app; Layer me, ring, gaze, red; double zoom = 1, alpha = 0; Box area{0, 0, 0, 0}, area_{0, 0, 0, 0}; Okno okno_{.size = 0}; std::pair<int, int> size_{0, 0}; std::optional<View> was; std::optional<P2> seen;
    int X = 0, Y = 0, W = 0, H = 0, pad = 0, wide = 0, tall = 0, left = 0, room = 0, letter = 0, row = 0, strip = 0;
    std::optional<P2> spot_of(double t) {                          // куда смотрит человек, в точках экрана. Середина остановки глаз, чуть сглаженная: иначе кольцо дрожало бы
        Eyes& e = app.eyes; Box S = app.monitors[0];
        auto p = e.set.dot && e.mode == "gaze" && e.st == "on" && e.d && t - e.t < .5 ? e.fix.point() : std::nullopt;
        if (!p) { seen.reset(); return {}; }
        P2 q{S.x + std::clamp(p->x, 0.0, 1.0) * S.w, S.y + std::clamp(p->y, 0.0, 1.0) * S.h};
        seen = !seen || std::abs(q.x - seen->x) + std::abs(q.y - seen->y) > .15 * S.w ? q : P2{seen->x + (q.x - seen->x) * .25, seen->y + (q.y - seen->y) * .25};
        return seen;
    }
    void build() {                                                 // новый размер, угол, камера или монитор
        auto R = [&](double v) { return (int)std::lround(v); };
        double shape = double(size_.first) / size_.second;
        pad = R(8 * zoom), wide = R(std::min(okno_.size * zoom, area.w * .45)), tall = R(wide / shape);
        if (tall > area.h * .5) tall = R(area.h * .5), wide = R(tall * shape);      // камера стоит боком: кадр высокий
        room = std::max(wide, R(150 * zoom));                      // слова помещаются и под узким кадром
        letter = std::max(R(12 * zoom), std::min(R(17 * zoom), R(room / 15.0))), row = R(letter * 1.45), strip = R(letter * 1.7) + row;
        W = room + 2 * pad, H = tall + pad + strip + R(2 * zoom), left = (W - wide) / 2;
        int gap = R(14 * zoom);
        X = int(area.x + (okno_.corner[1] == 'r' ? area.w - W - gap : gap)), Y = int(area.y + (okno_.corner[0] == 'b' ? area.h - H - gap : gap));
        me.size(W, H);
    }
    void draw(const View& v) {
        cv::Mat& p = me.pic; auto R = [&](double q) { return (int)std::lround(q); };
        p.setTo(BACK.cv());
        cv::rectangle(p, cv::Rect(left, pad, wide, tall), FIELD.cv(), -1);
        double half = std::max(5.0, wide * .032); int L = std::max(2, R(1.5 * zoom));
        if (v.roll && v.spot) {                                    // прокрутка: зона покоя, центр и «палка» джойстика
            auto put = [&](double q) { return pad + std::clamp(R(q * tall), 1, tall - 1); };      // центр мог оказаться у самого края кадра
            int y = put(v.roll->first), x = left + R(std::clamp(v.spot->x * wide, half * 2, wide - half * 2));
            cv::rectangle(p, {left + 1, put(v.roll->first - v.roll->second)}, {left + wide - 1, put(v.roll->first + v.roll->second)}, CALM.cv(), -1);
            for (int a = left + 1; a < left + wide - 1; a += 7 * L / 2) cv::line(p, {a, y}, {std::min(a + 2 * L, left + wide - 1), y}, WHITE.cv(), L);
            cv::line(p, {x, y}, {x, put(v.spot->y)}, WHITE.cv(), L);
        }
        int b = std::max(4, R(4 * zoom)), k = b / 2, a = left, e = pad;
        for (auto& s : v.sides) {
            cv::Rect q = s == "left" ? cv::Rect(a - k, e - k, b, tall + 2 * k) : s == "right" ? cv::Rect(a + wide - b + k, e - k, b, tall + 2 * k) : s == "top" ? cv::Rect(a - k, e - k, wide + 2 * k, b) : cv::Rect(a - k, e + tall - b + k, wide + 2 * k, b);
            cv::rectangle(p, q, EDGE.cv(), -1);
        }
        std::string kind = v.spot ? v.spot->kind : ""; bool held = kind == "hold" || kind == "both";
        if (v.spot) {
            double m = half * (kind == "full" || kind == "open" ? 1.3 : 2.3);      // точка целиком остаётся внутри рамки
            auto in = [&](double q, int n) { return std::max(m, std::min(n - m, q * n)); };
            dot(p, {a + in(v.spot->x, wide), e + in(v.spot->y, tall)}, half, v.spot->color, kind);
        }
        int top = H - strip + R(2 * zoom), low = H - row - R(zoom);      // полоса под словами: зажатая кнопка. Щелчок красит только слова
        if (held) cv::rectangle(p, cv::Rect(left, top, wide, low - top), AMBER.cv(), -1);
        me.text(v.words, letter, true, W / 2, H - row - (strip - row) / 2, held ? BACK : v.spot && (kind == "ring" || kind == "hit") ? v.spot->color : TEXT, true, room);
        int small = std::max(R(10 * zoom), R(letter * .82)), y = H - row / 2 - R(3 * zoom); double r = small * .34, off = r * (v.eye ? 6.5 : 3.6);
        double x = (W - me.text(v.mode, small, false, 0, 0, SOFT, false) - off) / 2;
        auto ball = [&](double cx, Ink c) { cv::circle(p, {R((x + cx) * 16), y * 16}, R(r * 16), c.cv(), -1, cv::LINE_AA, 4); };
        ball(r, AMBER);
        if (v.eye) ball(r * 3.9, *v.eye);
        me.text(v.mode, small, false, R(x + off), y, SOFT, true);
        corners(p, 9 * zoom);
    }
};
}
void overlay(App& app, std::function<bool()> alive) {
    std::unique_ptr<Window> w; bool told = false; double was = 0;
    try { w = std::make_unique<Window>(app); } catch (std::exception& e) { say(std::string("Окошко не показалось: ") + e.what()); }      // без окошка мышь всё равно работает
    while (true) {
        double t = clock_(); bool slow = t - was >= 1;
        if (slow) { was = t; if (!alive()) return; }
        try { if (w) w->step(slow); } catch (std::exception& e) { if (!told) told = true, say(std::string("Окошко: ") + e.what()); }
#ifdef _WIN32
        MSG m;
        for (double end = t + .033, r; (r = end - clock_()) > 0;) { MsgWaitForMultipleObjects(0, nullptr, FALSE, DWORD(r * 1000) + 1, QS_ALLINPUT); while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) return; TranslateMessage(&m), DispatchMessageW(&m); } }
#else
        nap_ms(33);
#endif
    }
}

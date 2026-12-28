// AirMouse. Рука и взгляд: курсор и щелчки одной рукой через любую камеру. По желанию взгляд перекидывает курсор в нужную часть экрана.
// Одна программа: рука, лицо, фон, видео и окно в своих потоках. Отдельно запускается только маленькая часть, которая держит курсор и кнопки
#include "prilozhenie.h"
#include "set.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#undef near
#undef far
#endif

static void tell(const std::string& s) {                           // чёрного окна больше нет, поэтому беду показываем обычным сообщением
    say(s);
#ifdef _WIN32
    MessageBoxW(nullptr, path8(tr(s)).wstring().c_str(), L"AirMouse", MB_ICONINFORMATION | MB_SETFOREGROUND);
#endif
}
static int run(const std::vector<std::string>& args) {
    auto rest = [&] { return std::vector<std::string>(args.begin() + 1, args.end()); };
    if (!args.empty() && args[0] == "--vyvod") return output_main(rest());
    if (!args.empty() && (args[0] == "--videokarta")) { engine_open(win::exe().parent_path()); return card_main(rest()); }
    win::prepare();
    win::first(win::cores() >= 6 ? 0x80 : 0x8000);                 // руку ловим в первую очередь. На слабом компьютере чуть скромнее, чтобы другие программы не встали
    fs::path here = win::exe().parent_path();
    if (auto e = win::env("RUKA_PAPKA"); !e.empty()) here = path8(e);
    { Update u(here); if (!std::count(args.begin(), args.end(), "--smena") && u.to_newer(args)) return 0; }      // обновились раньше: ярлык старый, а открываем новую
    log_to(win::home() / "airmouse.txt");
    std::error_code e; fs::current_path(here, e);                 // после обновления не держим прежнюю папку
    if (std::count(args.begin(), args.end(), "--smena")) for (double t = clock_(); clock_() - t < 20; nap_ms(100)) { Net n; if (!n.connect(PORT, .5)) break; }      // прежняя версия ещё дописывает настройки
    static App app(here, std::count(args.begin(), args.end(), "--ruka") > 0);
    try {
        int port = web_open(app, args);
        if (!port) return 0;
        for (auto f : {"web/index.html", "web/app.js", "hand_landmarker.task"}) if (!fs::is_regular_file(here / f, e)) throw std::runtime_error("Не хватает файла " + std::string(f) + ". Распакуй программу из архива ещё раз, целиком.");
        std::string bad = engine_open(here);
        if (!bad.empty()) throw std::runtime_error("Рука не распознаётся: " + bad);
        if (!win::media()) tell("В этой Windows (выпуск N) нет частей для работы с камерой. Поставь их: Параметры, Приложения, Дополнительные компоненты, Media Feature Pack, и перезагрузи компьютер.");
        app.begin();
        say("Мышь открыта");
        bool swap = std::count(args.begin(), args.end(), "--smena"); double from = clock_();      // после обновления открытое окно само подхватит новую версию
        if (!swap && win::env("RUKA_BEZ_OKNA").empty()) show_window(port), swap = false;
        int gone = 0; bool shown = false, look = win::env("RUKA_BEZ_OKNA").empty(); int blank = 0;      // blank: сколько секунд окна так и нет
        overlay(app, [&] { if (app.had && !shown) shown = true, app.up.works(); if (swap && !app.had && clock_() - from > 8) swap = false, show_window(port); if (look && !app.had && !swap) { if (++blank == 45) say("Окно не появилось, открываю в обычном браузере"), open_link("http://127.0.0.1:" + std::to_string(port) + "/"); if (blank > 240) { say("Окно так и не открылось"); return false; } }      // не остаёмся невидимкой с включённой камерой
            gone = app.had && !app.viewers ? gone + 1 : 0; return gone < 5 && !app.up.leave; });      // окно закрыли: выключаемся сами
    } catch (std::exception& e) { tell(e.what()); }
    app.close();
    say("Мышь закрыта");
    std::_Exit(0);
}
#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int n = 0; LPWSTR* v = CommandLineToArgvW(GetCommandLineW(), &n); std::vector<std::string> a;
    for (int i = 1; i < n; i++) a.push_back(u8(fs::path(v[i])));
    return run(a);
}
#else
int main(int n, char** v) { return run({v + 1, v + n}); }
#endif

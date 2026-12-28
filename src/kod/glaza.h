// Режим «Рука и взгляд»: держит вместе лицо, калибровку и перенос курсора. В режиме «Только рука» ничего из этого не работает.
// Взгляд умеет две вещи: один раз переставить курсор и не пустить щелчок, когда человек смотрит мимо экрана (это можно выключить). Нажать, отпустить или листать он не может
#pragma once
#include "perenos.h"
#include "potoki.h"

class App;
class Session {                                                    // одна калибровка или проверка. Точки показывает окно, а здесь собираются числа лица или руки
public:
    struct Point { int id; double x, y; std::string part, how; int seat; };
    struct Run { double t0; std::string how; std::vector<EdgeShot> frames; std::vector<std::array<double, 3>> path; };
    std::string kind, made = stamp(), file = stamp("%Y-%m-%d_%H-%M-%S"); fs::path home;      // home: файл калибровки этой камеры и этого монитора
    Shows shows; std::vector<std::string> log; std::optional<Point> cur; GazeP fit;
    std::map<std::string, std::vector<Vec>> loose; std::map<int, Run> runs; json about = json::object();
    int again = 0, slid = 0, same = 0;
    Session(const std::string& kind, const fs::path& home) : kind(kind), home(home) {}
    void point(const json& d);
    void face(const FaceP& d, bool ok, double t, const Raw* raw);
    void hand(const Track* m, double t, const Pinch& pinch);
    json state();
    Shows take(std::initializer_list<const char*> parts) const;
private:
    struct Good { FaceP d; P2 q; double step, t; };
    std::vector<Good> good, odd; std::vector<double> pinches; size_t hands = 0; double t0 = 0, sum = 0, need = .5; std::optional<double> last, came;
    std::string why; bool done = false, weak = false, was = false, must = false; int old = 0;
    std::optional<P2> eye, at, way;                                // куда глаза смотрели на прошлой точке; где она была; в какую сторону глаза должны перескочить
    void keep(const Point& c);
    void stand(const FaceP& d, double t, double step);
    P2 middle() const;
};

struct EyeSet { std::string cells = "auto"; double far = 0, hold = .16, dx = 0, dy = 0; bool dot = false; std::string way = "A"; bool aside = true; std::string eyes = "auto"; json dump() const; static EyeSet good(const json& d, EyeSet old); };

class Eyes {
public:
    std::string mode, st = "need", wary; EyeSet set; Leap leap; Journal journal; json score = nullptr, map = nullptr;
    struct Past { std::string made, kind; Shows shows; };
    std::vector<Past> past; Edges edges; Fixation fix; FaceP d; double t = -9; bool ok = false, only;
    struct { double t = -9; P2 at; } flash;
    GazeP gaze; std::shared_ptr<Session> cal; Video video; FaceThread face; fs::path out;
    Eyes(App& a, const fs::path& here, const fs::path& home, const fs::path& out, bool only);
    bool quiet();                                                      // идёт калибровка или проверка взгляда: на экране не должно быть ничего, кроме точки
    void change(const json& d), set_mode(const std::string& m), set_place(const std::string& k), load(), save(), save_shift(), watch_wall();
    std::string place();
    std::vector<Cmd> after(std::vector<Cmd> events, double t);
    json start(const std::string& kind), point(const json& d), check(), fit(), track(const json& d), end(), weak(), stop(), skip(), state();
private:
    App& app; fs::path home; std::shared_ptr<Shift> shift = std::make_shared<Shift>(); Wall wall;
    bool trial = false, away = false; double blink = -9; std::optional<P2> p; json line_ = nullptr; std::pair<double, double> lid{0, -9}; std::deque<double> lids;
    struct Recent { double t; std::optional<P2> p; double long_; FaceP d; P2 fixed; }; std::deque<Recent> recent;
    double err = 0, far = 0, checked = 0, kept = 0; P2 fixed; std::optional<double> fresh, since; int moved = 0, lost = 0; std::mutex saving; fon::Move off; std::string made;
    struct Leapt { double t; P2 look; FaceP d; }; std::optional<Leapt> leapt;
    bool seeds(), take_old(const fs::path& f); void tune(), revive(fs::path home), load_shift(), slide(double dx, double dy), soon(), note(const std::shared_ptr<Session>& c, json out);
    fs::path file(); double aspect(); Wall::People people(); bool home_() const { return !off.x && !off.y && off.k == 1 && !off.turn; }
    void wall_seen(const Wall::Moves& q, double t, const Wall::Moves& since, const Camera* cam, const fon::MarksP& base);
    void seen(const FaceP& d, double t, const Raw* raw);
    std::optional<Looking> look();
    json about(); void learn(const Cmd& e, double t);
    std::vector<std::array<double, 3>> misses(const Shows& S, const std::vector<P2>& err);
    json summary(const Shows& S, const std::vector<P2>& err);
    std::pair<GazeP, std::vector<P2>> study(const Shows& S, const std::vector<Past>& past);
    struct New { GazeP gaze; std::vector<Past> past; std::string st = "on"; std::optional<Edges> edges; std::optional<json> score, map; std::optional<bool> trial; };
    struct End { json out; std::optional<New> fresh; };
    End end_full(Session& c, const std::vector<Past>& past), end_more(Session& c, std::vector<Past> past), end_short(Session& c, const std::vector<Past>& past, GazeP old), end_test(Session& c);
    json end_hand(const std::shared_ptr<Session>& c);
};

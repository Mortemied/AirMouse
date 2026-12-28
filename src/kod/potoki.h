// Два неспешных потока: лицо и фон. Рука главнее: они работают с приоритетом ниже и уступают, когда компьютер не успевает
#pragma once
#include "fon.h"
#include "glaz.h"
#include "kamera.h"
#include "raspoznavanie.h"

class FaceThread {                                                 // use(числа или пусто, время, лицо как есть) зовётся на каждый просмотренный кадр
public:
    using Use = std::function<void(FaceP, double, const Raw*)>;
    std::atomic<bool> on{false}, fast{false};                      // fast: калибровка, рука пока не нужна
    std::atomic<double> ms{0}, fps{0};
    FaceThread(const fs::path& model, std::function<CameraP()> cam, std::function<bool()> busy, Use use) : model(model), cam(cam), busy(busy), use(use) {}
    void want(bool on);
    std::string error() { std::lock_guard g(m); return error_; }
private:
    fs::path model; std::function<CameraP()> cam; std::function<bool()> busy; Use use;
    std::mutex m; std::condition_variable wake; bool started = false; std::string error_;
    void run();
};

class Wall {                                                       // раз в две секунды сверяет фон с тем, что был при калибровке. Помним ещё несколько видов этого же фона при другом свете
public:
    struct People { std::optional<fon::Head> face; std::vector<std::array<double, 4>> hands; };
    using Moves = std::optional<fon::Move>;
    using Use = std::function<void(const Moves&, double, const Moves&, const Camera*, const fon::MarksP&)>;      // сдвиг, время, сдвиг с начала калибровки, к чему относится измерение
    using View = std::pair<fon::MarksP, fon::Move>;
    Wall(std::function<CameraP()> cam, std::function<People()> people, std::function<bool()> idle, Use use) : cam(cam), people(people), idle(idle), use(use) {}
    void start();
    void poke() { { std::lock_guard g(m); poked = true; } wake.notify_all(); }
    void learn() { fon::MarksP n; { std::lock_guard g(m); n = now; } set(n); }      // запомнить нынешний фон
    void set(fon::MarksP base, bool fresh = false);                // fresh: сменилась камера, прежняя картинка ни при чём
    void mark_new() { std::lock_guard g(m); mark.reset(), mark_ = true; }           // с этого мига следим, не сдвинули ли камеру посреди калибровки
    void set_views(std::vector<View> v) { std::lock_guard g(m); views = std::move(v); }
    std::vector<View> last_views();
    fon::MarksP base() { std::lock_guard g(m); return base_; }
    bool hunting();                                                // кадр всё время ездит сам: включено слежение за лицом
private:
    std::function<CameraP()> cam; std::function<People()> people; std::function<bool()> idle; Use use;
    std::mutex m; std::condition_variable wake; bool poked = false, started = false, mark_ = false;
    fon::MarksP base_, now, mark; int best = 0; std::vector<View> views; double at = -99; std::deque<fon::Move> trail;
    std::pair<Moves, int> place(const fon::MarksP& base, const std::vector<View>& views, int best, const fon::MarksP& now);
    void run();
};

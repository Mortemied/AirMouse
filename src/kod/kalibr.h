// Полная калибровка руки. Окно просит жест, программа записывает точки руки, потом много раз проигрывает запись с разными порогами
// и берёт самые строгие, с которыми узнаются все жесты, а просто движения рукой ничего не нажимают. Видео не пишется, только числа
#pragma once
#include "kursor.h"
#include <cstring>
#include <map>
#include <memory>
#include "obshee.h"

json tuned(const Tuning& t);
Tuning tuned(const json& d);                                       // проверенные настройки
class Check {
public:
    bool on = false;
    void start(double speed, bool mirror, const Tuning& now);
    void part(const std::string& name);                            // начался новый шаг: still и work ничего не нажимать, left, right, wheel щелчки, lefthold, righthold, roll
    void cue(const std::string& want);                             // просьба прямо сейчас: L R m щелчки, LH RH подержать, S листать
    void see(const Hands& Q, double t, bool full);
    json state() const;
    json end(Tuning& best);                                        // что узналось раньше и что узнаётся теперь
    std::string text() const;                                      // вся запись числами, для разбора
    void stop() { on = false, frames.clear(), parts.clear(), live.reset(); }
private:
    struct Shot { double t; Hands Q; bool full; };
    struct Cue { double t; std::string want; };
    struct Part { std::string name; double from; size_t first, last; std::vector<Cue> cues; };
    struct Count { std::map<std::string, std::pair<int, int>> got; int wrong = 0, idle = 0; double sign = 0; };      // узнано из скольких; лишние нажатия по просьбе и просто так; сколько самое долгое держали знак до прокрутки
    struct Ev { double t; char k; double v; };
    std::vector<Shot> frames; std::vector<Part> parts; double speed = 1; bool mirror = true; Tuning now;
    std::unique_ptr<Brain> live; std::vector<Ev> seen; std::string made;
    static void take(std::vector<Ev>& out, const std::vector<Cmd>& c, double t);
    static bool right_(const std::string& want, const std::vector<Ev>& e);
    Count play(const Tuning& t) const;
};

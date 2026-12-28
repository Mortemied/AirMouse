// Рука -> курсор и щелчки. Здесь только логика, без камеры и без Windows, поэтому её можно прогнать по записям. Перенос kursor.py из мыши 15.
// Курсор ведёт ладонь, а не пальцы. Рука ведёт его как обычную мышь. Пока пальцы сходятся, курсор стоит там, где был до щепоти.
#pragma once
#include "zhesty.h"

enum class Do { move, down, up, click, dbl, rdown, rup, mdown, mup, middle, roll, leap };
const char* name(Do k);
struct Cmd { Do k; double x, y; };                                // у roll в x щелчков колеса в секунду
struct Box { double x, y, w, h; };

class Filter {                                                    // стоишь: не дрожит, двигаешься быстро: не отстаёт
public:
    std::optional<P2> x;
    void step(P2 p, double dt);
private:
    P2 v;
};

class Brain {
public:
    double speed, windows, ease = 1; bool mirror;                 // windows: за сколько секунд сама Windows считает щелчок двойным
    std::vector<Box> boxes;
    P2 pos, p; Filter f;
    OneHand one; Pinch pinch; Roll roll; Fist fist; Right right;
#ifdef KAK_V_15
    Wheel wheel;
#endif
    std::string state = "none";
    bool down = false, shut = false, plus = false;
    struct Press { double t; P2 at, p; };
    std::optional<Press> press, menu;                             // menu: пока зажата правая или колёсико
    std::optional<std::pair<double, P2>> doubt;
    std::optional<double> frozen;
    char kind = 'r';                                              // какую кнопку держит menu: r правую, m среднюю (так было до мыши 16)
    bool grip = false;                                            // колёсико зажато знаком двумя пальцами

    Brain(std::vector<Box> boxes, double speed = 1, bool mirror = true, double windows = .5);
    bool held() const { return down || menu || grip; }
    void tune(const Tuning& t) { pinch.soft_ = t.left, right.soft_ = right.pinch.soft_ = t.right, right.soften(), roll.soft_ = t.wheel, roll.hold = t.hold; }
    std::vector<Cmd> stop();                                      // пауза, потеря камеры, движение обычной мышью: всё отпустить
    void at(double x, double y);                                  // обычная мышь передвинула курсор
    Cmd leap(double x, double y, double t);                       // взгляд переставил курсор
    void skip();                                                  // щепоть мимо экрана забываем
    std::vector<Cmd> step(const Hands& Q, double t, bool blocked = false, bool full = true);
private:
    using Out = std::vector<Cmd>;
    struct At { double t; P2 p; };
    double quiet = -9, dm = 0, dr = 0, since = 0, swap = -9, last = 0, clicked = -9, size = 0, v = 0, settle = -9;
    bool wary = false, vague = false, led = false;
    P2 where, leash, err;
    std::optional<double> rm, pair, late, r;
    std::optional<P2> prev;
    Dip fore{8, 12}, next{12, 8, .42, .36};
    std::deque<std::pair<double, double>> poses;
    std::deque<At> trail;
    P2 fx() const { return f.x.value_or(p); }
    P2 inside(P2 a) const;
    void restAll();
    P2 before(double t, double ago) const;
    bool both(const Look& m, double t);
    static bool visible(const Look& m) { return m.face() > .3 && m.q->up > .5; }
    bool stands(const Look* m, double t);
    Out second(const Look& m, double t, double dt, bool fore);
    void paused(const Look* m, double t, double dt, bool fist, bool held);
    void track(const Look& m, double t, double dt);
    bool watch(double t, double dt);
    Out rolling(const Look* m, double t, double dt);
    void freeze(double t, double ago) { frozen = t, pos = before(t, ago); }
    void release(double t) { press.reset(), frozen.reset(), settle = t + .12; }
    bool lead(double dt);
    Out click(P2 at, double t);
    void note(double t);
};

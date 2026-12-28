// Жесты одной руки: щепоть, правая, колёсико, прокрутка, кулак. Перенос shchepot, dvizhenie, pravaya, srednyaya, prokrutka, kulak, kray, khod.
// Всё в секундах и в долях ладони, поэтому от камеры ничего не зависит. Подробности о числах: PEREDACHA.md
#pragma once
#include "ruka.h"

// Выбранная рука глазами правил щепоти. Для правой и колёсика нужный палец стоит на месте указательного
struct Look {
    const Hand* q; int id, side_; double t;
    int side() const { return side_ ? side_ : q->side; }
    double face() const { return q->turn * side(); }
};
Hand asMiddle(const Hand& q);
Hand asRing(const Hand& q);
double farTip(const Hand& q, int i);                              // насколько кончик пальца далеко от большого, в ладонях: худшее из плоского и объёмного

// Насколько мягко узнавать жесты: 0 как у всех, больше мягче, -1 строже. Подбирает калибровка руки, каждая ступень проверена на записях
struct Tuning { int left = 0, right = 0, wheel = 0; double hold = 1.2; bool operator==(const Tuning&) const = default; };

class Pinch {                                                     // щепоть: нажать может только выбранная рука, поднятая и раскрытая к камере
public:
    static constexpr double face_ = .4, up_ = .55, face_off = -.1, face_hold = -.35, up_off = .4, ready = .25, away_ = .25, turn_ = 1.2, wf = .3, pin = .2, r3_ = .8, drop = .12, hold = .12, quick = .34,
        back = .12, rel = .4, rel_min = .12, tau = .1, speed = 5, lost = .17, forget = .35, flex = .2, flex_near = .25, look = .4, others = 1.4, tight = .1, soft = 2.5,
        long_ = .35, part = .4, floor_ = .24, stay = .06, wide = .7, rise = .04, deep = .35, edge = .24, look_on = 1.5, clear_ = .6, up_hold = .1, tilt = .5, slow_ = .14, leave = .35, seen_face = .1, pose_ = .25,
        aside = .7, drop3 = .2, near3 = .24, face_low = .12, wide3 = .42, spun = .2, settle = .12, trust = 3.5, lost_held = .5, ajar = .3, brisk = 2.5, back_off = 3, repeat = .3, blink = .055, hop_ = .2,
        flat_ = .6, side_in = -.3, side_off = -.45, side_up = .75, side_open = .3, drop_side = .2, drop_small = .09, back_turn = .2;      // уже показанная рука повернулась боком и даже чуть тыльной стороной, но поднята
    static constexpr int frames = 3;
    static constexpr double fuss = .3, fuss_look = 1;             // средний и безымянный вместе ходили на столько ладоней за столько секунд: это разминка или рука полезла за чем-то, а не щепоть
    int soft_ = 0;                                                // ступень мягкости
    bool strict = true;                                           // смотреть за остальными пальцами дольше. Правой не нужно: ложных у неё нет
    struct Mark { double t, r, r3, a, b; };
    bool loose = false, on = false, live = false, gone = false, knead = false, held = false, saw = false;      // saw: эту руку уже видели раскрытой к камере. from: с какого мига считать разминку
    std::optional<P2> A;                                          // ладонь к камере и поднята, сглажено
    double seen = -9, from = -9, r = 1, r3 = 1, shut = 0, open = .5, open3 = .5, bad = 0, spin = 0, base = 0, began = 0;
    std::vector<Mark> R;
    Pinch() { reset(); }
    void reset();
    bool step(const Look* m, double t, double dt, bool mixed);    // true, пока пальцы сжаты
    bool aside_now() const { return saw && A && A->y > side_up && A->x > side_off; }      // повёрнута боком, но поднята: верим и такой
    double patience() const { return on && held ? lost_held : lost; }
private:
    struct Line { double t, a, b, c, d; };
    std::deque<Line> H;
    int id = 0, n = 0, pics = 0;
    P2 x;
    double side_t = 0, v = 0, tall = 0, hop = 0, met = 0, good = 0, low = 1, near = 9, min_ = 1, pose = 0, blind = -9, doubt = 0, tick = 0, since = 0, wider = 0;
    bool touch = false;
    void off();
    bool letGo(double r, double r3, double t, double face);
};

class Ways {                                                      // помнит, где были кончики пальцев: какой из них шёл к большому
public:
    void step(const Look* m, double t);
    std::pair<double, double> lead(int a, int b, double since) const;      // на сколько палец a прошёл больше пальца b и сильнее согнулся
private:
    struct Row { double t; std::array<P3, 4> p; std::array<double, 4> bend; int id; };
    std::deque<Row> H;
};

class Dip {                                                       // палец i коснулся большого, пока палец keep держит другую кнопку
public:
    Dip(int i, int keep, double near = 9.0, double part = .16) : i(i), keep(keep), near(near), part(part) { reset(); }
    void reset() { H.clear(), on = false, base = 0, low = 9, since.reset(), free.reset(); }
    void force(const Hand& q) { if (!on) on = true, base = std::max(base, .7), low = farTip(q, i), free.reset(); }
    bool step(const Hand& q, double t);
private:
    int i, keep; double near, part;
    struct Row { double t, v, k; };
    std::deque<Row> H;
    bool on; double base, low; std::optional<double> since, free;
};

class Tap {                                                       // короткое нарочное касание, которое правила щепоти не разглядели
public:
    bool on = false; double low = 9; int soft_ = 0;
    Tap(int i, int other) : i(i), other(other) {}
    bool step(const Look& m, const Ways& ways, double t, double dt, bool fine);
private:
    int i, other; std::optional<double> since; std::deque<std::pair<double, double>> G; std::optional<P2> c; double v = 0;
};

class Right {                                                     // правая: большой и средний сошлись, указательный раскрыт
public:
    Pinch pinch; bool like = false; int soft_ = 0;
    bool step(const Look* m, double t, double dt, bool mixed);    // true в тот кадр, когда пальцы сошлись как правая щепоть
    bool on() const { return pinch.on || tap.on; }
    void soften() { tap.soft_ = soft_; }
    void keep(const Hand& q);
    void freed(double t) { last = t, wait = 0.0; }
    bool near() const;
    bool left() const;                                            // обычной щепоти верить можно: указательный явно ближе среднего
    bool clear() const;
private:
    struct Row { double t, lead, ring, face; };
    std::deque<Row> H;
    bool was = false, touch = false; double last = -9, began = -9, near_at = -9, lead = 0;
    std::optional<double> since, wait;
    Tap tap{12, 8}; Ways ways;
};

#ifdef KAK_V_15                                                   // только для сверки со старой версией: колёсико безымянным пальцем
class Wheel {
public:
    Pinch pinch; bool fit = false;
    bool on() const { return tap || (was && pinch.on); }
    bool step(const Look* m, double t, double dt, bool mixed);
    bool coming(double t) const;                                  // безымянный ещё едет к большому: с правой кнопкой подождём
private:
    bool was = false, tap = false; std::optional<double> since; double low = 9, far = -9, ring = 9, began = 0, apart = 0;
    std::deque<std::pair<double, double>> H;
};
#endif

class Roll {                                                      // знак двумя пальцами вверх, это всё колёсико: показал и убрал щелчок, потянул прокрутка, подержал на месте зажато. Где показал, там центр
public:
    static constexpr double DEAD = .26, LOST = .33;               // LOST: столько секунд рука может пропадать посреди знака. Меньше Pinch::forget
    double speed = 1, y0 = 0, y = 0, size = 1, push = 0, v = 0;
    double hold = 1.2, began = 0, calm = 0;                         // столько держать на месте, чтобы колёсико зажалось; когда показал знак; с какого времени рука не тянет
    int soft_ = 0;
    bool on = false, used = false; std::optional<double> since;    // used: уже листал, значит, это не щелчок
    void reset() { on = false, since.reset(), n = 0, miss = blind = 0, y0 = y = 0, size = 1, push = v = go = 0; }
    bool step(const Look* m, double y, double size, double t, double dt, double face, bool free);
private:
    int n = 0; double miss = 0, blind = 0, go = 0;
    double pace() const;
};

class Fist {                                                      // кулак ставит курсор на паузу
public:
    bool on = false;
    void reset() { on = false, since.reset(), n = 0, H.clear(); }
    bool step(const Look* m, double t, bool free);
    double ago(double t) const;
private:
    std::optional<double> since; int n = 0; std::deque<std::pair<double, double>> H;
};

class Glide {                                                     // как курсор едет между кадрами камеры: ровно, с опозданием на один промежуток
public:
    explicit Glide(double wide = 2560) : wide(wide) {}
    void reset(std::optional<P2> p = {}) { p_ = p, v = {}, k = 0, e = {}, shot = -9; }
    std::optional<P2> at(double t) const;
    void goal(double t, double shot, P2 p, bool moving);
    bool busy(double t) const { return p_ && (t - at_ < .2 || (k && t - shot < .4)); }
    double wide;
private:
    std::optional<P2> p_; P2 v, e; double k = 0, at_ = 0, shot = -9, gap = .033, late = .016;
    P2 path(double t) const;
};

class Place {                                                     // где рука в кадре и близко ли край. На курсор и щепоть не влияет
public:
    std::optional<double> x, y; double size = 0, seen = -9; bool mine = false;
    void see(const Hands& Q, double t, const OneHand& one);
    bool lost(double clock = 0) const { return t - seen > .2 || nz(clock, t) - t > .6; }
    std::vector<std::string> near() const;
private:
    int id = -1; double t = -9; std::optional<std::array<double, 4>> gap; std::array<double, 4> v{}, till{-9, -9, -9, -9};
};
constexpr int PALM[6] = {0, 0, 9, 13, 17, 17};                    // щепоть почти не сдвигает эти точки: они и ведут курсор

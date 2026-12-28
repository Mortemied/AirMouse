// Рука в кадре и выбор своей руки. Перенос ruka.py и poisk.py из мыши 15: числа и порядок действий те же.
// Держится за одну руку: где она была в прошлом кадре и какого размера. Правая или левая это только подсказка, распознавание их путает.
#pragma once
#include <array>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct P2 { double x = 0, y = 0; };
struct P3 { double x = 0, y = 0, z = 0; };
inline double dist(const P3& a, const P3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
inline double dist(P2 a, P2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
inline double len(const P3& a) { return std::hypot(a.x, a.y, a.z); }
inline double nz(double v, double e) { return v ? v : e; }              // питоновское «v or e»
inline int sgn(double x) { return (x > 0) - (x < 0); }
constexpr double PI = 3.14159265358979323846;

// Рука в одном кадре: points точки в долях кадра, l то же в долях высоты, w объёмные точки в метрах
struct Hand {
    std::array<P2, 21> points, l;
    std::array<P3, 21> w;
    P2 c;
    double size = 0, turn = 0, up = 0, gap = 0, sure = 0;
    int side = 1;
    bool crop = false;
    Hand() = default;
    Hand(const std::array<P2, 21>& pts, const std::array<P3, 21>& w, bool right, double sure, double aspect);
    double palm() const { return std::max({dist(w[0], w[5]), dist(w[0], w[9]), dist(w[0], w[17]), 1e-6}); }
};
using HandP = std::shared_ptr<const Hand>;
using Hands = std::vector<HandP>;

// Вещь, похожая на руку: место, ладонь, когда видели, была ли в кадре вместе с моей рукой
struct Thing { double x, y, s, t; bool met; };
using ThingP = std::shared_ptr<Thing>;
struct Spot { double x, y, s; };

struct Track {
    static int count;
    int id, n = 0;
    bool met = false, early = false, real = false, fixed = false;
    double vote = 0, now = 0, open = 0, turn, size = 0, t, born, apart = 0, odd = 0, seen = 0;
    P2 v, c;
    HandP q;
    ThingP place;
    struct Sure { HandP q; double t, size, turn; };
    std::optional<Sure> sure;                                      // последний раз, когда точно была собой
    std::optional<std::array<double, 9>> slow;
    std::optional<std::array<std::pair<double, double>, 9>> box;   // где успели побывать место и форма
    double down = 0; std::optional<P2> downAt;                     // сколько секунд опущена и стоит, где стоит
    Track(const HandP& q, double t);
    int side() const { return std::abs(vote) < .3 ? 0 : sgn(vote); }
    void take(const HandP& q, double t, double dt, bool calm = true);
    double moved() const;
    bool alive() const;                                            // двигается сама: предмет стоит, даже если точки на нём дрожат
    double like(const Hand& q) const;
    double cost(const Hand& q, double t) const;
    double after(const Hand& q, double t) const;
};
using TrackP = std::shared_ptr<Track>;

// Что нужно от поиска: за кем следить (id 0: ни за кем), где она, как движется, зажата ли кнопка, нужен ли весь кадр, где стоят вещи
struct Aim { int id = 0; P2 c; double size = 0; P2 v; double t = 0; bool held = false, ask = false; std::vector<Spot> things; };

class OneHand {
public:
    TrackP mine;
    std::vector<TrackP> other;
    Aim aim;
    std::string state = "none";
    double mixed = 0, usual = 0;
    int habit = 0;
    OneHand() { reset(); }
    void reset();
    TrackP step(Hands Q, double t, bool held = false, bool full = true);
private:
    double empty = 9, last = 0;
    std::optional<std::pair<double, TrackP>> knot;
    std::optional<double> gone;
    std::vector<ThingP> things;
    using Pairs = std::vector<std::pair<HandP, TrackP>>;
    std::vector<Spot> places() const;
    Hands single(const Hands& Q, double t) const;
    void swapped(double t);
    ThingP thing(P2 c, double size) const;
    TrackP choose(Hands Q, double t, bool held, bool full);
    static bool good(const Track& o, const Track& m);
    Pairs match(const Hands& Q, double t, bool full);
    Pairs untie(const Hands& Q, double t);
};

struct Part { double a, b, n; };                                   // вырезка: левый край, верх, сторона в долях высоты кадра
// Распознавание сюда передают готовым: (вырезка или нет, закрытые места, время) -> руки
using Eye = std::function<Hands(const Part*, const std::vector<Spot>&, double)>;

// Что показывать распознаванию. Выбрали руку: вырезка вокруг неё. Рука пропала надолго: весь кадр
class Seer {
public:
    Seer(Eye one, Eye all) : one(std::move(one)), all(std::move(all)) {}
    std::pair<Hands, bool> look(double t, const Aim* aim, double wide);
private:
    Eye one, all;
    struct Have { int id; double t, x, y, s; };
    struct Wrong { double t, x, y, s; };
    struct Cut { int id; double a, b, n, was; };
    std::optional<Have> have; std::optional<Wrong> wrong; std::optional<Cut> part;
    int caught = 0, who = 0;
    std::pair<Part, bool> cut(const Aim& aim, double t, double wide);
};

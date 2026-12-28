// Куда смотрит человек: числа по точкам лица, обучение на калибровках, проверка. Перенос vzglyad.py из мыши 15.
// Точка взгляда = куда повёрнута голова + куда повёрнуты глаза в голове. Поворот головы ведёт взгляд так, как велит расстояние до экрана, а глаза учатся по калибровке.
// Точность грубая, несколько сантиметров. Поэтому взгляд только перекидывает курсор в нужную часть экрана, а доводит рука.
#pragma once
#include "obshee.h"
#include "ruka.h"
#include <Eigen/Dense>
#include <map>
#include <set>

using Vec = Eigen::VectorXd;
using Mat = Eigen::MatrixXd;
using Pose = std::array<double, 6>;                                // x, y, s, yaw, pitch, roll
using Blend = std::map<std::string, double>;

extern const std::vector<int> KEEP, PTS;                           // точки лица, которые сохраняем, и те, по которым учимся
extern const std::vector<std::string> BLEND;
extern const std::array<const char*, 14> ORDER;
extern const std::array<int, 36> FACE_LINE;                        // контур лица для рисунка
extern const std::array<const char*, 3> WHO;                       // три расчёта: оба глаза с бровями, только правый, только левый
extern const std::array<const char*, 4> SIDES;
constexpr int EDGES = 756, LIGHT = 512, SIGHT = 2 * (EDGES + LIGHT);      // чисел про картинку глаз: на каждый глаз края и свет (glaz.h)
constexpr int WAYS = 4, MIXES = 2, JOLT = 1 + 2 * SIGHT;           // проб неточной вырезки; смесей из них на один показ; номер пробы и две картинки
constexpr double MOVING = .3, CLOSED = .62, STRANGE = .9, WORST = .35;
struct Grid { int x, y; };
constexpr Grid GRID{4, 3};

struct Raw { std::vector<P3> P; Blend blend; std::array<double, 12> M; };      // лицо в кадре: 478 точек в долях высоты от середины, подсказки модели, поворот головы
struct Face {
    std::array<double, 14> f{};                                    // в порядке ORDER
    Vec v, b, e;                                                   // точки глаз и бровей в «прямом» лице; подсказки модели; картинка глаз и её пробы (пусто: старая запись без неё)
    double lids = 0, eye = 0; bool cover = false, shut = false, cut = false;
    double gx() const { return f[6]; } double gy() const { return f[7]; } double yaw() const { return f[8]; } double pitch() const { return f[9]; } double roll() const { return f[10]; }
    double x() const { return f[11]; } double y() const { return f[12]; } double s() const { return f[13]; }
    Pose pose() const { return {f[11], f[12], f[13], f[8], f[9], f[10]}; }
};
using FaceP = std::shared_ptr<const Face>;
Face measure(const Raw& r);
Vec straight(const std::vector<P3>& Q, P3 mid, double S, const std::array<double, 12>& M);
Vec brief(const Face& d);                                          // только точки: для журнала
Vec row(const Face& d);                                            // точки, поза и картинка глаз

struct Show {                                                      // один показ калибровки
    std::string part; double x = 0, y = 0; std::string how; double w = 1; Vec v; std::optional<Pose> pose; int seat = 0, id = 0;
    Vec j;                                                         // что делает с картинкой неточная вырезка: поправка до средней картинки и MIXES смесей проб. Пусто: старая запись
};
Show show(const std::string& part, double x, double y, const std::vector<const Face*>& F, const std::string& how = "", int seat = 0);
using Shows = std::vector<Show>;
using Six = Eigen::Matrix<double, 6, 1>;
Six spot(const Pose& q);
double near3(const std::vector<Six>& known, const Six& p);         // середина до трёх ближайших знакомых поз

class Gaze {
public:
    double aspect; std::array<double, 3> turns;
    std::array<Mat, 3> W; Vec mean; std::array<double, 3> trust{1, 0, 0};
    std::array<Mat, 3> S; bool deep = false;                       // веса для картинки глаз. deep: взгляд считается по ней, а не по точкам
    std::string eyes = "auto"; json info = json::object();
    std::array<std::pair<double, double>, 2> box{};                // поворот головы в калибровке: в стороны и вверх-вниз
    std::vector<Six> known; std::vector<std::array<double, 3>> miss;
    std::optional<std::vector<P2>> apart;                          // промахи, если всю позу целиком убрать из обучения
    explicit Gaze(double aspect = 9.0 / 16, double wide = 60);
    std::vector<P2> fit(const std::vector<const Shows*>& sessions, bool last = true);
    std::array<double, 3> weights() const;
    void meet(const std::vector<Pose>& poses);
    void slide(double dx, double dy);
    double away(const Face& d) const;
    double doubt(P2 p, double slip) const;
    P2 one(const Vec& row) const;
    std::vector<P2> rows(const std::vector<Vec>& X) const;
    P2 at(const Face& d) const;
    bool learn(const std::vector<const Show*>& S, const std::vector<int>& ses, const std::vector<std::vector<int>>& groups, const std::vector<std::vector<int>>& poses, bool last, std::array<Mat, 3>& E, std::array<Mat, 3>& F);
    json dump() const;
    static std::shared_ptr<Gaze> load(const json& d);              // бросает: старая версия (std::domain_error) или файл испорчен
};
using GazeP = std::shared_ptr<Gaze>;

class Fixation {                                                   // глаза остановились или перескочили
public:
    double jump, aspect;
    std::vector<std::pair<double, P2>> fix;
    explicit Fixation(double aspect = 9.0 / 16, double jump = .09) : jump(jump), aspect(aspect) {}
    double far(P2 a, P2 b) const { return std::hypot(a.x - b.x, (a.y - b.y) * aspect); }
    void step(P2 p, double t);
    std::optional<P2> point() const;
    double long_() const { return fix.empty() ? 0 : fix.back().first - fix.front().first; }
    double spread() const;
private:
    std::vector<std::pair<double, P2>> odd; double last = -99;
};

struct Shot { double t; Face d; bool ok; };
std::vector<const Face*> landed(const std::vector<Shot>& q, double wait = .12, double jump = .09);
std::vector<std::vector<const Face*>> pieces(const std::vector<Shot>& q, double long_ = .6, size_t few = 4);

struct EdgeShot { double t; Vec row; bool ok; std::optional<Pose> pose; };
class Border {                                                     // точка бежит по краю экрана, глаза за ней (в Python это Track)
public:
    double lag = 0; std::map<std::string, double> good;
    Border(const Gaze& g, double aspect) : gaze(g), aspect(aspect) {}
    void add(std::vector<std::array<double, 3>> path, const std::vector<EdgeShot>& frames) { if (path.size() > 5 && frames.size() > 5) runs.push_back({std::move(path), frames}); }
    Shows solve();
    std::vector<std::string> bad() const;
private:
    const Gaze& gaze; double aspect;
    std::vector<std::pair<std::vector<std::array<double, 3>>, std::vector<EdgeShot>>> runs;
};

using Limits = std::array<std::optional<double>, 4>;
class Edges {                                                      // смотрит ли человек мимо экрана
public:
    Limits limits{}; std::vector<std::string> clear; bool away = false;
    Edges() = default;
    Edges(Limits l, const std::vector<std::string>& c);
    static std::array<double, 4> over(P2 p) { return {-p.x, p.x - 1, -p.y, p.y - 1}; }
    static std::pair<Limits, std::vector<std::string>> learn(const std::vector<P2>& inside, const std::map<std::string, std::vector<P2>>& edge, const std::map<std::string, std::vector<P2>>& outside);
    bool out(P2 p, double spare = 0) const;
    bool step(std::optional<P2> p, double t, bool sure = false, double spare = 0);
private:
    std::optional<double> since, back;
};

json halves(const std::vector<P2>& P, const std::vector<P2>& Y, double aspect);
json result(const std::vector<P2>& P, const std::vector<P2>& Y, double aspect);      // каждый показ сам по себе
json chart(const std::vector<std::array<double, 3>>& points, double aspect);

class Shift {                                                      // подстройка по щелчкам
public:
    struct Q { Six a; double t; P2 c; };
    std::vector<Q> q;
    void click(const Pose& pose, double t, P2 miss, std::optional<P2> at = {});
    std::pair<P2, P2> want(const Pose& pose, double t);            // какая поправка нужна и на сколько она может быть неверна
    std::pair<P2, P2> step(const Pose& pose, double t);
    int agree(const Pose& pose, double t, double aspect, double since = -1e300) const;
    void move(double dx, double dy);
    void slide(double dx, double dy);
    json dump(double t) const;
    void load(const json& d, double t);
private:
    P2 now; std::optional<double> t_;
    struct Fit { std::vector<Six> P; Vec T; std::array<Mat, 2> C; std::array<Vec, 2> a; };
    std::optional<Fit> fit; std::optional<std::pair<double, P2>> at_; bool stale = false;
    void solve();
};

// Прошлая калибровка из файла с числами: показы и взгляд мимо экрана
struct Recalled { json head; bool seen = false; Shows shows; std::map<std::string, std::vector<Vec>> loose; };
Recalled recall(const fs::path& f);
json packed(const Show& s);
std::string squeeze(const Vec& e);                                 // картинка глаз в строку: по байту на число
Vec unsqueeze(const std::string& s);
Show unpacked(const json& a);

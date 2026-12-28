#include "vzglyad.h"
#include <random>
#include <stdexcept>

namespace {
const std::set<int> SKIP{1, 2, 4, 5, 6, 10, 151, 152, 234, 454, 127, 356, 93, 323, 61, 291, 172, 397, 148, 377};
const std::set<int> BROW{70, 63, 105, 66, 107, 336, 296, 334, 293, 300, 9, 168, 197};
const std::set<int> RIGHT{33, 7, 163, 144, 145, 153, 154, 155, 133, 173, 157, 158, 159, 160, 161, 246, 468, 469, 470, 471, 472};
const std::set<int> LEFT{263, 249, 390, 373, 374, 380, 381, 382, 362, 398, 384, 385, 386, 387, 388, 466, 473, 474, 475, 476, 477};
std::vector<int> keep() {
    std::set<int> s{33, 7, 163, 144, 145, 153, 154, 155, 133, 173, 157, 158, 159, 160, 161, 246, 263, 249, 390, 373, 374, 380, 381, 382, 362, 398, 384, 385, 386, 387, 388, 466,
                    1, 2, 4, 5, 6, 168, 197, 9, 10, 151, 152, 234, 454, 127, 356, 93, 323, 61, 291, 70, 63, 105, 66, 107, 336, 296, 334, 293, 300, 172, 397, 148, 377};
    for (int i = 468; i < 478; i++) s.insert(i);
    return {s.begin(), s.end()};
}
std::vector<int> learnt() { std::vector<int> v; for (int i : keep()) if (!SKIP.count(i)) v.push_back(i); return v; }
std::vector<std::string> blends() {
    std::vector<std::string> v;
    for (auto a : {"Blink", "LookDown", "LookIn", "LookOut", "LookUp", "Squint", "Wide"}) for (auto b : {"Left", "Right"}) v.push_back(std::string("eye") + a + b);
    return v;
}
}
const std::vector<int> KEEP = keep(), PTS = learnt();
const std::vector<std::string> BLEND = blends();
const std::array<const char*, 14> ORDER{"hr", "hl", "vr", "vl", "lr", "ll", "gx", "gy", "yaw", "pitch", "roll", "x", "y", "s"};
const std::array<int, 36> FACE_LINE{10, 338, 297, 332, 284, 251, 389, 356, 454, 323, 361, 288, 397, 365, 379, 378, 400, 377, 152, 148, 176, 149, 150, 136, 172, 58, 132, 93, 234, 127, 162, 21, 54, 103, 67, 109};
const std::array<const char*, 3> WHO{"both", "right", "left"};
const std::array<const char*, 4> SIDES{"left", "right", "top", "bottom"};

namespace {
const int MANY = 2 * (int)PTS.size() + (int)BLEND.size(), BRIEF = 4 + MANY, LONG = BRIEF + 6 + SIGHT;      // чисел про глаза; строка из точек; строка с картинкой глаз
Vec scale() {
    Vec s(MANY);
    int k = 0;
    for (int i : PTS) { double v = BROW.count(i) ? .8 : i >= 468 ? 2.0 : 1.0; s[k++] = v, s[k++] = v; }      // бровям верим меньше: человек может просто удивиться
    while (k < MANY) s[k++] = .1;
    return s;
}
const Vec SCALE = scale();
std::array<Vec, 3> pick() {                                        // какие числа берёт каждый расчёт
    std::array<Vec, 3> out;
    out[0] = Vec::Ones(MANY);
    for (int w : {1, 2}) {
        out[w] = Vec::Zero(MANY);
        int k = 0;
        for (int i : PTS) { double on = (w == 1 ? RIGHT : LEFT).count(i); out[w][k++] = on, out[w][k++] = on; }
        for (auto& b : BLEND) out[w][k++] = b.ends_with(w == 1 ? "Right" : "Left");
    }
    return out;
}
const std::array<Vec, 3> PICK = pick();
double get(const Blend& b, const std::string& k) { auto i = b.find(k); return i == b.end() ? 0 : i->second; }

constexpr double TURNS[3] = {.12, .16, .20}, LAMS[3] = {2e-4, 6e-4, 2e-3}, FREE = 1.0, SEAT = 1.5, PLAY = .03;
constexpr int BEST = 3, KNOWN = 160;

double brow(const Show& s) {                                       // высота бровей над глазами
    double sum = 0; int n = 0;
    for (size_t k = 0; k < PTS.size(); k++) { int p = PTS[k]; if (BROW.count(p) && p != 9 && p != 168 && p != 197) sum += s.v[4 + 2 * k + 1], n++; }
    return sum / n / .8 * 5 * (*s.pose)[2];
}
template <class K> std::vector<std::vector<int>> split(const std::vector<K>& names) {
    std::vector<std::vector<int>> out; std::map<K, int> at;
    for (size_t i = 0; i < names.size(); i++) { auto [q, fresh] = at.try_emplace(names[i], (int)out.size()); if (fresh) out.emplace_back(); out[q->second].push_back((int)i); }
    return out;
}
std::string f2(double v) { char b[40]; snprintf(b, sizeof b, "%.2f", v); return !strcmp(b, "-0.00") ? "0.00" : b; }
}

Face measure(const Raw& r) {
    static const int A[2] = {33, 362}, B[2] = {133, 263}, IRIS[2] = {468, 473}, UP[2][3] = {{159, 158, 160}, {386, 385, 387}}, LOW[2][3] = {{145, 153, 144}, {374, 380, 373}};
    auto& P = r.P;
    Face d;
    double h[2], v[2], lid[2];
    for (int k : {0, 1}) {
        P2 a{P[A[k]].x, P[A[k]].y}, b{P[B[k]].x, P[B[k]].y}, i, u, l;
        for (int j = 0; j < 5; j++) i.x += P[IRIS[k] + j].x / 5, i.y += P[IRIS[k] + j].y / 5;
        for (int j = 0; j < 3; j++) u.x += P[UP[k][j]].x / 3, u.y += P[UP[k][j]].y / 3, l.x += P[LOW[k][j]].x / 3, l.y += P[LOW[k][j]].y / 3;
        P2 e{b.x - a.x, b.y - a.y}, q{i.x - (a.x + b.x) / 2, i.y - (a.y + b.y) / 2};
        double n = e.x * e.x + e.y * e.y + 1e-12;
        h[k] = (q.x * e.x + q.y * e.y) / n, v[k] = (e.x * q.y - e.y * q.x) / n, lid[k] = dist(u, l) / std::sqrt(n);
    }
    auto look = [&](const char* k, const char* n) { return get(r.blend, std::string("eyeLook") + k + n); };
    double gx = ((look("In", "Right") - look("Out", "Right")) + (look("Out", "Left") - look("In", "Left"))) / 2;      // правый глаз смотрит внутрь, левый наружу: взгляд вправо по картинке
    double gy = (look("Down", "Right") - look("Up", "Right") + look("Down", "Left") - look("Up", "Left")) / 2;
    auto& M = r.M;                                                 // три строки по четыре
    double yaw = std::atan2(M[2], M[10]), pitch = std::asin(std::max(-1.0, std::min(1.0, -M[6]))), roll = std::atan2(M[4], M[5]);
    double S = dist(P[263], P[33]) + 1e-6;                         // между наружными углами глаз в объёме: от поворота головы почти не меняется
    d.f = {h[0], h[1], v[0], v[1], lid[0], lid[1], gx, gy, yaw, pitch, roll, (P[33].x + P[263].x) / 2, (P[33].y + P[263].y) / 2, S};
    std::vector<P3> Q;
    for (int i : PTS) Q.push_back(P[i]);
    d.v = straight(Q, {(P[33].x + P[263].x) / 2, (P[33].y + P[263].y) / 2, (P[33].z + P[263].z) / 2}, S, M);
    d.b.resize(BLEND.size());
    for (size_t i = 0; i < BLEND.size(); i++) d.b[i] = get(r.blend, BLEND[i]);
    d.lids = (d.b[0] + d.b[1]) / 2;
    return d;
}
Vec straight(const std::vector<P3>& Q, P3 mid, double S, const std::array<double, 12>& M) {      // поворачиваем лицо обратно и делим на расстояние между глазами
    double R[3][3];
    for (int j = 0; j < 3; j++) {
        double n = std::sqrt(M[j] * M[j] + M[4 + j] * M[4 + j] + M[8 + j] * M[8 + j]);
        for (int i = 0; i < 3; i++) R[i][j] = M[4 * i + j] / n * (i ? -1 : 1);      // у матрицы ось вверх и к камере, у точек вниз и от камеры
    }
    Vec out(2 * Q.size());
    for (size_t k = 0; k < Q.size(); k++) {
        double q[3] = {Q[k].x - mid.x, Q[k].y - mid.y, Q[k].z - mid.z};
        for (int j : {0, 1}) out[2 * k + j] = (q[0] * R[0][j] + q[1] * R[1][j] + q[2] * R[2][j]) / S;
    }
    return out;
}
Vec brief(const Face& d) {                                         // четыре числа про голову, остальные про глаза
    double z = 1 / d.s();                                          // дальше голова: тот же поворот уводит взгляд дальше
    auto t = [](double a) { return std::tan(std::max(-1.2, std::min(1.2, a))); };
    Vec r(4 + MANY);
    r[0] = d.x() * z, r[1] = d.y() * z, r[2] = z * t(d.yaw()), r[3] = z * t(d.pitch());
    r.segment(4, d.v.size()) = d.v, r.tail(d.b.size()) = d.b;
    r.tail(MANY).array() *= SCALE.array() * z / 5;
    return r;
}
Vec row(const Face& d) {
    if (!d.e.size()) return brief(d);
    Vec r(LONG);
    r << brief(d), spot(d.pose()), d.e.head(SIGHT);
    return r;
}
static Vec middle(const std::vector<Vec>& R) {                     // точки прыгают, для них середина. Картинка глаз шумит ровно, для неё среднее
    Vec out(R[0].size());
    if (out.size() == LONG) {
        std::vector<Vec> a;
        for (auto& r : R) a.push_back(r.head(BRIEF));
        out.setZero();
        for (auto& r : R) out += r / R.size();
        out.head(BRIEF) = middle(a);
        return out;
    }
    std::vector<double> q(R.size());
    for (int k = 0; k < out.size(); k++) { for (size_t i = 0; i < R.size(); i++) q[i] = R[i][k]; out[k] = median(q); }
    return out;
}
static Pose middle(const std::vector<Pose>& R) {
    Pose out;
    std::vector<double> q(R.size());
    for (int k = 0; k < 6; k++) { for (size_t i = 0; i < R.size(); i++) q[i] = R[i][k]; out[k] = median(q); }
    return out;
}
// Как меняется картинка глаз, если вырезать её чуть мимо. Пробы одного показа складываем со случайными знаками, у каждого глаза своими: так вместо восьми картинок хватает двух
static Vec jolts(const std::vector<const Face*>& F, double x, double y) {
    Mat bend = Mat::Zero(SIGHT, WAYS), tilt = bend; int n[WAYS] = {};
    for (auto f : F) if (f->e.size() == SIGHT + JOLT) {
        int k = (int)f->e[SIGHT]; auto a = f->e.segment(SIGHT + 1, SIGHT), b = f->e.tail(SIGHT);
        bend.col(k) += a + b - 2 * f->e.head(SIGHT), tilt.col(k) += (a - b) / 2, n[k]++;
    }
    if (!*std::max_element(n, n + WAYS)) return {};
    Vec out = Vec::Zero((1 + MIXES) * SIGHT);
    std::minstd_rand dice(unsigned(1 + std::llround(1000 * std::abs(x)) * 2003 + std::llround(1000 * std::abs(y))));      // знаки зависят только от места точки: расчёт повторяется
    dice.discard(5);
    for (int k = 0; k < WAYS; k++) if (n[k]) {
        out.head(SIGHT) += bend.col(k) / n[k] / (1 + 2 * WAYS);
        for (int m = 1; m <= MIXES; m++) for (int eye : {0, 1}) {
            double s = (dice() >> 12 & 1 ? 1 : -1) / std::sqrt(double(MIXES)) / n[k];
            for (auto [at, size] : {std::pair{eye * EDGES, EDGES}, {2 * EDGES + eye * LIGHT, LIGHT}}) out.segment(m * SIGHT + at, size) += s * tilt.col(k).segment(at, size);
        }
    }
    return out;
}
Show show(const std::string& part, double x, double y, const std::vector<const Face*>& F, const std::string& how, int seat) {
    std::vector<Vec> R; std::vector<Pose> P;
    for (auto f : F) R.push_back(row(*f)), P.push_back(f->pose());
    return {part, x, y, how, part == "move" || part == "edge" || part == "brow" ? MOVING : 1, middle(R), middle(P), seat, 0, jolts(F, x, y)};
}
Six spot(const Pose& q) {                                          // единица это примерно 20 градусов или четверть расстояния
    double s = std::max(q[2], 1e-3);
    Six v; v << .5 * q[0] / s, .5 * q[1] / s, 4 * std::log(s), 3 * q[3], 3 * q[4], 2 * q[5];
    return v;
}
double near3(const std::vector<Six>& known, const Six& p) {
    std::vector<double> r;
    for (auto& k : known) r.push_back((k - p).norm());
    std::sort(r.begin(), r.end());
    double s = 0; int n = std::min<int>(3, r.size());
    for (int i = 0; i < n; i++) s += r[i];
    return n ? s / n : 0;
}

// ---------- обучение ----------
Gaze::Gaze(double aspect, double wide) : aspect(aspect) { for (int i = 0; i < 3; i++) turns[i] = rnd(TURNS[i] * 60 / std::max(25.0, std::min(130.0, wide)), 3); }
static bool moving(const std::string& p) { return p == "move" || p == "edge" || p == "brow"; }

// Последняя калибровка и есть нынешняя, её сдвиг и берём. Настройки выбираем по точкам, которых модель не видела. Возвращает промахи показов нынешней калибровки, как если бы их не было в обучении
std::vector<P2> Gaze::fit(const std::vector<const Shows*>& sessions, bool last) {
    std::vector<const Show*> S; std::vector<int> ses;
    for (size_t n = 0; n < sessions.size(); n++) for (auto& s : *sessions[n]) S.push_back(&s), ses.push_back((int)n);
    int N = (int)S.size(), top = *std::max_element(ses.begin(), ses.end());
    Mat X(N, BRIEF); Mat xy(N, 2); Vec w(N);
    for (int i = 0; i < N; i++) X.row(i) = S[i]->v.head(BRIEF), xy(i, 0) = S[i]->x, xy(i, 1) = S[i]->y, w[i] = S[i]->w;
    for (int n : std::set<int>(ses.begin(), ses.end())) {          // играл бровями, когда просили просто смотреть: такие показы почти не учитываем
        std::vector<double> h;
        for (int i = 0; i < N; i++) if (ses[i] == n && S[i]->pose) h.push_back(brow(*S[i]));
        if (h.size() > 5) { double m = median(h); for (int i = 0; i < N; i++) if (ses[i] == n && S[i]->pose && std::abs(brow(*S[i]) - m) > PLAY) w[i] *= .05; }
    }
    std::vector<std::string> spots; std::vector<std::pair<int, int>> seats; std::set<int> mySeats;
    for (int i = 0; i < N; i++) {                                  // показы в одном месте и проход одной стороны уходят в проверку вместе
        spots.push_back(S[i]->part != "edge" ? f2(S[i]->x) + " " + f2(S[i]->y) : "край " + std::to_string(ses[i]) + S[i]->how);
        seats.push_back({ses[i], S[i]->seat});
        if (ses[i] == top && S[i]->seat) mySeats.insert(S[i]->seat);
    }
    auto groups = split(spots);
    std::vector<std::vector<int>> poses;                           // второй экзамен строже: не видел всю позу. Нужен, когда поз хотя бы три
    if (mySeats.size() >= 3) poses = split(seats);
    Vec judge(N), mineV(N); std::vector<char> still(N), mine(N);
    for (int i = 0; i < N; i++) {
        still[i] = !moving(S[i]->part), mine[i] = ses[i] == top, mineV[i] = mine[i];
        judge[i] = (still[i] ? 1 : .1) * (mine[i] ? 1 : .4) * std::min(1.0, w[i] / std::max(S[i]->w, 1e-6));
    }
    mean = (X.rightCols(MANY).transpose() * w) / w.sum();
    Mat same(N, N);
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) same(i, j) = ses[i] == ses[j];
    info = json::object();
    std::array<Mat, 3> E, F;
    auto part = [](const Mat& C, const std::vector<int>& g) { Mat m(g.size(), g.size()); for (size_t i = 0; i < g.size(); i++) for (size_t j = 0; j < g.size(); j++) m(i, j) = C(g[i], g[j]); return Mat(m.inverse()); };
    for (int who = 0; who < 3; who++) {
        Mat A = (X.rightCols(MANY).rowwise() - mean.transpose()).array().rowwise() * PICK[who].transpose().array();
        Mat dot = A * A.transpose(), err = Mat::Zero(N, 2), far = Mat::Zero(N, 2);
        std::array<Mat, 3> C; std::array<std::vector<Mat>, 3> inv, inv2;
        for (int l = 0; l < 3; l++) {
            Mat K = dot + LAMS[l] * SEAT * SEAT * same;
            K.array() += FREE;
            K.diagonal() += (LAMS[l] / w.array()).matrix();
            C[l] = K.llt().solve(Mat::Identity(N, N));
            for (auto& g : groups) inv[l].push_back(part(C[l], g));
            for (auto& g : poses) inv2[l].push_back(part(C[l], g));
        }
        W[who] = Mat::Zero(2, 4 + MANY + 1);
        for (int k : {0, 1}) {
            double sign = k ? 1 : -1, unit = k ? 1 / aspect : 1;   // картинка не зеркальная: вправо по ней значит влево по экрану
            struct Try { double m, lam, turn; Vec a, e, e2; };
            std::vector<Try> tried;
            for (int l = 0; l < 3; l++) for (double turn : turns) {
                Vec a = C[l] * (xy.col(k) - sign * unit * turn * X.col(2 + k));
                auto hidden = [&](const std::vector<std::vector<int>>& G, const std::vector<Mat>& I) {      // промах по показам, которых не было в обучении. Точная формула, учить заново не нужно
                    Vec e(N);
                    for (size_t g = 0; g < G.size(); g++) {
                        Vec q(G[g].size());
                        for (size_t i = 0; i < G[g].size(); i++) q[i] = a[G[g][i]];
                        q = -(I[g] * q);
                        for (size_t i = 0; i < G[g].size(); i++) e[G[g][i]] = q[i];
                    }
                    return e;
                };
                Vec e = hidden(groups, inv[l]), e2 = poses.empty() ? e : hidden(poses, inv2[l]);
                double m = ((e.array().abs() + e2.array().abs()) * judge.array()).sum() / 2 / judge.sum();
                tried.push_back({m, LAMS[l], turn, a, e, e2});
            }
            std::stable_sort(tried.begin(), tried.end(), [](auto& p, auto& q) { return p.m < q.m; });
            Vec R = Vec::Zero(4 + MANY + 1);
            for (int i = 0; i < BEST; i++) {
                auto& q = tried[i];
                R[2 + k] += sign * unit * q.turn;
                R.segment(4, MANY) += A.transpose() * q.a;
                R[4 + MANY] += FREE * q.a.sum() + (last ? q.lam * SEAT * SEAT * q.a.dot(mineV) : 0);
                err.col(k) += q.e / BEST, far.col(k) += q.e2 / BEST;
            }
            W[who].row(k) = R / BEST;
            info[std::string(1, "xy"[k]) + WHO[who][0]] = {rnd(tried[0].m, 4), tried[0].lam, tried[0].turn};
        }
        E[who] = err, F[who] = far;
    }
    deep = learn(S, ses, groups, poses, last, E, F);
    std::vector<int> q;
    for (int i = 0; i < N; i++) if (mine[i] && still[i] && judge[i] > .5) q.push_back(i);
    if (q.size() < 5) { q.clear(); for (int i = 0; i < N; i++) if (mine[i]) q.push_back(i); }
    if (deep) for (int i = 0; i < N; i++) if (!mine[i] && still[i] && judge[i] > .2 && S[i]->v.size() == LONG) q.push_back(i);      // какой глаз точнее, видно и по прошлым калибровкам: по девяти точкам одной проверки судить рано
    std::array<double, 3> rate; double n = 0; json rates = json::object();
    double sure = deep ? -6 : -2;                                  // по картинке один глаз часто заметно точнее другого, и слабый только мешает
    for (int who = 0; who < 3; who++) {
        std::vector<double> v;
        for (int i : q) v.insert(v.end(), mine[i] ? 5 : 2, std::hypot(E[who](i, 0), E[who](i, 1) * aspect) + std::hypot(F[who](i, 0), F[who](i, 1) * aspect));
        rate[who] = std::max(.01, median(v) / 2), n += std::pow(rate[who], sure);
        rates[WHO[who]] = rnd(rate[who], 4);
    }
    for (int who = 0; who < 3; who++) trust[who] = rnd(std::pow(rate[who], sure) / n, 4);
    info["rate"] = rates, info["deep"] = deep;
    auto r = weights();
    Mat err = r[0] * E[0] + r[1] * E[1] + r[2] * E[2], far = r[0] * F[0] + r[1] * F[1] + r[2] * F[2];
    std::vector<double> yaw, pitch; std::vector<Pose> all;
    for (int i = 0; i < N; i++) if (mine[i] && S[i]->pose) all.push_back(*S[i]->pose), yaw.push_back(all.back()[3]), pitch.push_back(all.back()[4]);
    if (all.empty()) yaw = pitch = {0};
    box = {{{percentile(yaw, 2), percentile(yaw, 98)}, {percentile(pitch, 2), percentile(pitch, 98)}}};
    meet(all);
    miss.clear(), apart.reset();
    std::vector<P2> out, hard;
    for (int i = 0; i < N; i++) if (mine[i]) {
        if (still[i]) miss.push_back({rnd(xy(i, 0), 3), rnd(xy(i, 1), 3), rnd(std::hypot(err(i, 0), err(i, 1) * aspect), 4)});
        out.push_back({err(i, 0), err(i, 1)}), hard.push_back({far(i, 0), far(i, 1)});
    }
    if (!poses.empty()) apart = hard;
    return out;
}
static double range(const Vec& row) { return .16 * std::exp(-row[BRIEF + 2] / 4); }      // расстояние до экрана: около единицы, когда человек сидит как обычно
// Взгляд по картинке глаз. Каждый показ сравнивается со всеми прошлыми: похожи ли края, свет, посадка. У каждой калибровки свой общий сдвиг, поэтому память прошлых дней помогает, а новая камера не мешает.
// Учимся на картинке, размытой пробами неточной вырезки, и за каждую смесь проб требуем: взгляд от неё меняться не должен (число про неё ноль). Так ошибка в уголках глаз почти не сдвигает взгляд
bool Gaze::learn(const std::vector<const Show*>& A, const std::vector<int>& ses, const std::vector<std::vector<int>>& groups, const std::vector<std::vector<int>>& poses, bool last, std::array<Mat, 3>& E, std::array<Mat, 3>& F) {
    constexpr double LAM = .01, OWN = 1; constexpr int FEW = 7;            // уже с семи точек картинка точнее, чем точки лица
    int top = *std::max_element(ses.begin(), ses.end()), spots = 0;
    std::vector<int> I, back(A.size(), -1);
    for (size_t i = 0; i < A.size(); i++) {
        if (A[i]->v.size() == LONG) back[i] = (int)I.size(), I.push_back((int)i), spots += !moving(A[i]->part);
        else if (ses[i] == top) return false;                      // нынешняя калибровка без картинок: считаем по-старому
    }
    if (spots < FEW) return false;
    int N = (int)I.size(); Mat X(N, 10 + SIGHT), Y(N, 2); Vec w(N), mineV(N); std::vector<int> J;
    for (int i = 0; i < N; i++) { auto& s = *A[I[i]]; X.row(i) << s.v.head(4).transpose(), s.v.tail(6 + SIGHT).transpose(); if (s.j.size()) X.row(i).tail(SIGHT) += s.j.head(SIGHT).transpose(), J.push_back(i); Y(i, 0) = s.x, Y(i, 1) = s.y, w[i] = s.w, mineV[i] = ses[I[i]] == top; }
    Eigen::RowVectorXd mid = X.colwise().mean(); Eigen::RowVector2d c = (w.transpose() * Y) / w.sum();
    X.rowwise() -= mid, Y.rowwise() -= c;
    for (int i = 0; i < N; i++) X.row(i).tail(SIGHT) *= range(A[I[i]]->v);      // дальше голова: тот же поворот глаз уводит взгляд дальше
    int M = MIXES * (int)J.size(); Mat Q(M, SIGHT); Vec wq(M);     // смеси проб
    for (int i = 0; i < M; i++) { auto& s = *A[I[J[i / MIXES]]]; Q.row(i) = range(s.v) * s.j.segment((1 + i % MIXES) * SIGHT, SIGHT).transpose(), wq[i] = s.w; }
    const double light = .5 + 1.5 * J.size() / N;                  // свет точнее краёв, но без проб боится чужой камеры: старым записям верим по-старому
    struct Part { int at, n; double k; int eye; };
    const Part parts[] = {{0, 4, .15, 0}, {4, 6, .3, 0}, {10, EDGES, .7, 1}, {10 + EDGES, EDGES, .7, 2}, {10 + 2 * EDGES, LIGHT, light, 1}, {10 + 2 * EDGES + LIGHT, LIGHT, light, 2}};
    std::vector<Mat> dots, side(6), own(6); std::vector<double> size;
    for (int k = 2; k < 6 && M; k++) { auto q = Q.middleCols(parts[k].at - 10, parts[k].n); side[k] = q * X.middleCols(parts[k].at, parts[k].n).transpose(), own[k] = Mat::Zero(M, M), own[k].selfadjointView<Eigen::Lower>().rankUpdate(q); }
    for (auto& p : parts) { Mat a = X.middleCols(p.at, p.n); dots.push_back(a * a.transpose()), size.push_back(std::max(1e-12, dots.back().trace() / N)); }
    auto fold = [&](const std::vector<std::vector<int>>& G) { std::vector<std::vector<int>> out; for (auto& g : G) { std::vector<int> v; for (int i : g) if (back[i] >= 0) v.push_back(back[i]); if (!v.empty()) out.push_back(v); } return out; };
    auto G = fold(groups), P = fold(poses);
    for (int who = 0; who < 3; who++) {
        double all[6];
        for (int k = 0; k < 6; k++) {                              // оба глаза вместе весят столько же, сколько один
            int pair = k == 2 ? 3 : k == 3 ? 2 : k == 4 ? 5 : k == 5 ? 4 : -1; auto& p = parts[k];
            all[k] = !p.eye ? p.k / size[k] : who == 0 ? p.k / (size[k] + size[pair]) : who == p.eye ? p.k / size[k] : 0;
        }
        Mat K = Mat::Zero(N, N);
        for (int k = 0; k < 6; k++) if (all[k]) K += all[k] * dots[k];
        for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) if (ses[I[i]] == ses[I[j]]) K(i, j) += OWN;
        K.diagonal() += (LAM / w.array()).matrix();
        Mat U;                                                     // пробы убираем из уравнений сразу: дальше всё как без них, только сходство показов другое
        if (M) {
            Mat H = Mat::Zero(M, M), B = Mat::Zero(M, N);
            for (int k = 2; k < 6; k++) if (all[k]) H += all[k] * own[k], B += all[k] * side[k];
            H.diagonal() += (LAM / wq.array()).matrix();
            U = H.selfadjointView<Eigen::Lower>().llt().solve(B), K -= B.transpose() * U;
        }
        Mat C = K.llt().solve(Mat::Identity(N, N)), a = C * Y;
        auto hidden = [&](const std::vector<std::vector<int>>& G) {      // промах по показам, которых не было в обучении
            Mat e = Mat::Zero(N, 2);
            for (auto& g : G) {
                int n = (int)g.size(); Mat m(n, n), q(n, 2);
                for (int i = 0; i < n; i++) { q.row(i) = a.row(g[i]); for (int j = 0; j < n; j++) m(i, j) = C(g[i], g[j]); }
                q = -(m.llt().solve(q));
                for (int i = 0; i < n; i++) e.row(g[i]) = q.row(i);
            }
            return e;
        };
        Mat e = hidden(G), far = P.empty() ? e : hidden(P);
        E[who].setZero(), F[who].setZero();
        for (int i = 0; i < N; i++) E[who].row(I[i]) = e.row(i), F[who].row(I[i]) = far.row(i);
        Mat z = Mat::Zero(2, 12 + SIGHT);
        for (int k = 0; k < 6; k++) if (all[k]) z.middleCols(parts[k].at, parts[k].n) = all[k] * a.transpose() * X.middleCols(parts[k].at, parts[k].n);
        if (M) { Mat b = -(U * a); for (int k = 2; k < 6; k++) if (all[k]) z.middleCols(parts[k].at, parts[k].n) += all[k] * b.transpose() * Q.middleCols(parts[k].at - 10, parts[k].n); }
        z.col(10 + SIGHT) = c.transpose() - z.leftCols(10) * mid.head(10).transpose();
        z.col(11 + SIGHT) = -z.middleCols(10, SIGHT) * mid.tail(SIGHT).transpose();
        if (last) z.col(10 + SIGHT) += OWN * a.transpose() * mineV;
        this->S[who] = z;
    }
    return true;
}
std::array<double, 3> Gaze::weights() const {                      // каким расчётам верить: сам, по точности, или как выбрал человек
    for (int i = 0; i < 3; i++) if (eyes == WHO[i]) return {double(i == 0), double(i == 1), double(i == 2)};
    return trust;
}
void Gaze::meet(const std::vector<Pose>& poses) {
    for (auto& p : poses) known.push_back(spot(p));
    int n = (int)known.size(), m = std::min(KNOWN, n);
    if (n <= m) return;
    std::set<int> at;
    for (int i = 0; i < m; i++) at.insert((int)std::nearbyint((n - 1.0) * i / (m - 1)));
    std::vector<Six> out;
    for (int i : at) out.push_back(known[i]);
    known = out;
}
void Gaze::slide(double dx, double dy) { for (auto& k : known) { double s = std::exp(k[2] / 4); k[0] += .5 * dx / s, k[1] += .5 * dy / s; } }
double Gaze::away(const Face& d) const { return known.empty() ? 0 : near3(known, spot(d.pose())); }
double Gaze::doubt(P2 p, double slip) const {                      // на сколько взгляд может ошибиться в этом месте, в долях ширины экрана
    double base = .06;
    if (miss.size() >= 6) {
        double a = 0, b = 0;
        for (auto& [x, y, m] : miss) { double w = std::exp(-((x - p.x) * (x - p.x) + std::pow((y - p.y) * aspect, 2)) / (2 * .16 * .16)) + 1e-3; a += w * m, b += w; }
        base = std::max(.025, a / b);
    }
    return std::min(WORST, std::hypot(base, slip));
}
P2 Gaze::one(const Vec& x) const {
    auto r = weights();
    P2 p;
    if (deep && x.size() == LONG) {
        for (int who = 0; who < 3; who++) if (r[who]) {
            Eigen::Vector2d v = S[who].leftCols(4) * x.head(4) + S[who].middleCols(4, 6) * x.segment(BRIEF, 6) + S[who].col(10 + SIGHT) + range(x) * (S[who].middleCols(10, SIGHT) * x.tail(SIGHT) + S[who].col(11 + SIGHT));
            p.x += r[who] * v[0], p.y += r[who] * v[1];
        }
        return p;
    }
    for (int who = 0; who < 3; who++) if (r[who]) for (int k : {0, 1}) {
        auto w = W[who].row(k);
        double v = w.head(4).dot(x.head(4)) + w.segment(4, MANY).dot(x.segment(4, MANY) - mean) + w[4 + MANY];
        (k ? p.y : p.x) += r[who] * v;
    }
    return p;
}
std::vector<P2> Gaze::rows(const std::vector<Vec>& X) const { std::vector<P2> out; for (auto& x : X) out.push_back(one(x)); return out; }
P2 Gaze::at(const Face& d) const { P2 p = one(row(d)); return {std::max(-1.5, std::min(2.5, p.x)), std::max(-1.5, std::min(2.5, p.y))}; }
json Gaze::dump() const {
    json d = {{"v", 5}, {"aspect", aspect}};
    if (deep) for (int who = 0; who < 3; who++) for (int k : {0, 1}) d["S"][WHO[who]].push_back(rounded(Vec(S[who].row(k)), 7));
    for (int who = 0; who < 3; who++) for (int k : {0, 1}) d["W"][WHO[who]].push_back(rounded(Vec(W[who].row(k)), 6));
    d["mean"] = rounded(mean, 6);
    for (int who = 0; who < 3; who++) d["trust"][WHO[who]] = trust[who];
    d["box"] = {{"yaw", {box[0].first, box[0].second}}, {"pitch", {box[1].first, box[1].second}}};
    d["info"] = info, d["known"] = json::array(), d["miss"] = json::array();
    for (auto& k : known) d["known"].push_back(rounded(k, 3));
    for (auto& m : miss) d["miss"].push_back(m);
    return d;
}
GazeP Gaze::load(const json& d) {
    if (d.value("v", 0) != 5) throw std::domain_error("калибровка от прежней версии");
    auto g = std::make_shared<Gaze>(d.at("aspect").get<double>());
    auto bad = [] { throw std::runtime_error("файл калибровки испорчен"); };
    double sum = 0;
    if ((g->deep = d.contains("S"))) for (int who = 0; who < 3; who++) {
        auto& q = d["S"].at(WHO[who]);
        g->S[who].resize(2, 12 + SIGHT);
        if (q.size() != 2) bad();
        for (int k : {0, 1}) { auto v = q[k].get<std::vector<double>>(); if ((int)v.size() != 12 + SIGHT) bad(); g->S[who].row(k) = Eigen::Map<Vec>(v.data(), v.size()); }
        if (!g->S[who].allFinite()) bad();
    }
    for (int who = 0; who < 3; who++) {
        auto& q = d.at("W").at(WHO[who]);
        g->W[who].resize(2, 5 + MANY);
        if (q.size() != 2) bad();
        for (int k : {0, 1}) { auto v = q[k].get<std::vector<double>>(); if ((int)v.size() != 5 + MANY) bad(); g->W[who].row(k) = Eigen::Map<Vec>(v.data(), v.size()); }
        if (!g->W[who].allFinite()) bad();
        sum += g->trust[who] = d.at("trust").at(WHO[who]).get<double>();
    }
    auto m = d.at("mean").get<std::vector<double>>();
    if ((int)m.size() != MANY || !(.99 < sum && sum < 1.01)) bad();
    g->mean = Eigen::Map<Vec>(m.data(), m.size());
    if (!g->mean.allFinite()) bad();
    int i = 0;
    for (auto k : {"yaw", "pitch"}) { auto q = d.at("box").at(k); g->box[i++] = {q.at(0).get<double>(), q.at(1).get<double>()}; }
    g->info = d.value("info", json::object());
    for (auto& k : d.at("known")) { auto v = k.get<std::vector<double>>(); if (v.size() != 6) bad(); Six s = Eigen::Map<Six>(v.data()); if (!s.allFinite()) bad(); g->known.push_back(s); }
    for (auto& k : d.at("miss")) { auto v = k.get<std::vector<double>>(); if (v.size() != 3) bad(); g->miss.push_back({v[0], v[1], v[2]}); }
    return g;
}

// ---------- глаза стоят или прыгают ----------
void Fixation::step(P2 p, double t) {
    if (last > -99 && t - last > .4) fix.clear(), odd.clear();     // лица не было: начинаем заново
    last = t;
    auto c = point();
    if (c && far(p, *c) > jump) {
        std::erase_if(odd, [&](auto& o) { return !(t - o.first < .3); });
        odd.push_back({t, p});
        decltype(odd) near;
        for (auto& o : odd) if (far(o.second, p) < jump) near.push_back(o);
        if (near.size() >= 2) fix = near, odd.clear();             // два кадра подряд рядом друг с другом и далеко от прежнего места: взгляд ушёл
        else if (odd.size() >= 3) fix = {odd.back()}, odd.clear();
        return;
    }
    odd.clear();
    std::erase_if(fix, [&](auto& b) { return !(t - b.first < .6); });
    fix.push_back({t, p});
}
std::optional<P2> Fixation::point() const {
    if (fix.empty()) return {};
    std::vector<double> x, y;
    for (size_t i = fix.size() > 9 ? fix.size() - 9 : 0; i < fix.size(); i++) x.push_back(fix[i].second.x), y.push_back(fix[i].second.y);
    return P2{median(x), median(y)};
}
double Fixation::spread() const {
    auto c = point();
    if (!c) return 9;
    double m = 0;
    for (size_t i = fix.size() > 7 ? fix.size() - 7 : 0; i < fix.size(); i++) m = std::max(m, far(fix[i].second, *c));
    return m;
}
// Последняя остановка глаз на точке. Глаза приходят на точку через 0,5–1 секунду, а до этого смотрят на прошлую
std::vector<const Face*> landed(const std::vector<Shot>& Q, double wait, double jump) {
    std::vector<const Shot*> q;
    for (auto& r : Q) if (r.ok) q.push_back(&r);
    std::vector<double> x, y;
    for (size_t i = q.size() > 5 ? q.size() - 5 : 0; i < q.size(); i++) x.push_back(q[i]->d.gx()), y.push_back(q[i]->d.gy());
    double mx = q.empty() ? 0 : median(x), my = q.empty() ? 0 : median(y);
    size_t k = q.size();
    while (k && std::max(std::abs(q[k - 1]->d.gx() - mx), std::abs(q[k - 1]->d.gy() - my)) <= jump) k--;
    std::vector<const Face*> out;
    if (k < q.size()) for (size_t i = k; i < q.size(); i++) if (q[i]->t >= q[k]->t + (k ? wait : 0)) out.push_back(&q[i]->d);
    if (out.size() >= 4) return out;
    out.clear();
    for (size_t i = q.size() > 4 ? q.size() - 4 : 0; i < q.size(); i++) out.push_back(&q[i]->d);
    return out;
}
std::vector<std::vector<const Face*>> pieces(const std::vector<Shot>& q, double long_, size_t few) {      // движение головы: режем на короткие куски, каждый отдельный показ
    std::map<int, std::vector<const Face*>> out;
    for (auto& r : q) if (r.ok) out[int((r.t - q[0].t) / long_)].push_back(&r.d);
    std::vector<std::vector<const Face*>> v;
    for (auto& [_, p] : out) if (p.size() >= few) v.push_back(p);
    return v;
}

// ---------- проход по краю ----------
namespace {
using Path = std::vector<std::array<double, 3>>;
P2 dotAt(const Path& p, double t) {
    if (t <= p.front()[0]) return {p.front()[1], p.front()[2]};
    if (t >= p.back()[0]) return {p.back()[1], p.back()[2]};
    size_t i = std::upper_bound(p.begin(), p.end(), t, [](double a, auto& b) { return a < b[0]; }) - p.begin();
    auto &a = p[i - 1], &b = p[i];
    double k = (t - a[0]) / (b[0] - a[0]);
    return {a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k};
}
int sideOf(P2 p) { double d[4] = {p.x, 1 - p.x, p.y, 1 - p.y}; return int(std::min_element(d, d + 4) - d); }
}
Shows Border::solve() {
    struct R { const Path* path; std::vector<double> T; std::vector<P2> g; std::vector<char> ok; const std::vector<EdgeShot>* f; };
    std::vector<R> Rs;
    for (auto& [path, f] : runs) {
        R r{&path, {}, {}, {}, &f};
        int n = (int)f.size();
        for (auto& q : f) r.T.push_back(q.t), r.g.push_back(gaze.one(q.row));
        std::vector<char> j(n, 0);
        for (int i = 1; i < n; i++) j[i] = std::hypot(r.g[i].x - r.g[i - 1].x, (r.g[i].y - r.g[i - 1].y) * aspect) > .06;      // глаза перескочили: этот кадр и соседние не берём
        for (int i = 0; i < n; i++) r.ok.push_back(f[i].ok && !(j[i] || (i + 1 < n && j[i + 1]) || (i && j[i - 1])) && r.T[i] > path[0][0] + .5 && r.T[i] < path.back()[0] && !(i + 1 < n && !f[i + 1].ok));
        Rs.push_back(std::move(r));
    }
    if (Rs.empty()) return {};
    std::vector<double> E, W; std::vector<Eigen::Matrix<double, 9, 1>> D;
    for (auto& r : Rs) for (size_t n = 0; n < r.T.size(); n++) {
        double t = r.T[n];
        P2 p = dotAt(*r.path, t), a1 = dotAt(*r.path, t + .05), a0 = dotAt(*r.path, t - .05), b1 = dotAt(*r.path, t - .35), b0 = dotAt(*r.path, t - .45);
        int k = sideOf(p); bool hor = k >= 2;                      // вдоль чего бежит точка
        double v = (hor ? a1.x - a0.x : a1.y - a0.y) / .1, was = (hor ? b1.x - b0.x : b1.y - b0.y) / .1, at = hor ? p.x : p.y;
        if (r.ok[n] && std::abs(v) > .05 && std::abs(was - v) < .3 * std::abs(v)) {      // ровный ход, без разгона и углов
            Eigen::Matrix<double, 9, 1> q = Eigen::Matrix<double, 9, 1>::Zero();
            q[2 * k] = 1, q[2 * k + 1] = at - .5, q[8] = -v;
            E.push_back((hor ? r.g[n].x : r.g[n].y) - at), D.push_back(q), W.push_back(hor ? 1 : aspect);
        }
    }
    lag = .15;
    int N = (int)E.size();
    if (N > 40) {
        Mat M(N, 9); Vec e(N), w0(N);
        for (int i = 0; i < N; i++) M.row(i) = D[i], e[i] = E[i], w0[i] = W[i];
        Vec v = M.col(8), rest = v - M.leftCols(8) * M.leftCols(8).completeOrthogonalDecomposition().solve(v);      // с одним кругом отставание не отличить от сдвига модели на этой стороне
        if (rest.norm() > .4 * v.norm()) {
            Vec w = w0, b;
            for (int i = 0; i < 12; i++) {                         // выбросы весят мало
                Mat K = M.transpose() * w.asDiagonal() * M;
                K.diagonal().array() += 1e-3;
                b = K.partialPivLu().solve(M.transpose() * e.cwiseProduct(w));
                Vec q = (e - M * b).cwiseAbs().cwiseProduct(w0);
                double m = median({q.data(), q.data() + N});
                w = w0.array() / (q.array() / std::max(.01, 1.5 * m)).max(1.0);
            }
            lag = std::max(0.0, std::min(.5, b[8]));
        }
    }
    Shows out; int seen[4] = {}, took[4] = {};
    for (auto& r : Rs) {
        int n = (int)r.T.size();
        std::vector<P2> p(n), e(n); std::vector<int> k(n); std::vector<char> use(n);
        std::array<P2, 4> mid{};
        for (int i = 0; i < n; i++) p[i] = dotAt(*r.path, r.T[i] - lag), k[i] = sideOf(p[i]), e[i] = {r.g[i].x - p[i].x, r.g[i].y - p[i].y};
        for (int s = 0; s < 4; s++) {
            std::vector<double> x, y;
            for (int i = 0; i < n; i++) if (k[i] == s && r.ok[i]) x.push_back(e[i].x), y.push_back(e[i].y);
            if (!x.empty()) mid[s] = {median(x), median(y)};
        }
        for (int i = 0; i < n; i++) {                              // отвлёкся: смотрит совсем не туда или всю сторону мимо точки
            P2 m = mid[k[i]];
            use[i] = r.ok[i] && !(std::hypot(e[i].x - m.x, (e[i].y - m.y) * aspect) > .16 || std::hypot(m.x, m.y * aspect) > .15);
            if (r.T[i] > (*r.path)[0][0] + .5) seen[k[i]]++, took[k[i]] += use[i];
        }
        for (int c = 0; c < int((r.T.back() - r.T[0]) / .4) + 1; c++) {      // кусочками по 0,4 секунды
            std::vector<int> q; bool same = true;
            for (int i = 0; i < n; i++) if (r.T[i] >= r.T[0] + c * .4 && r.T[i] < r.T[0] + (c + 1) * .4 && use[i]) q.push_back(i), same = same && k[i] == k[q[0]];
            if (q.size() < 4 || !same) continue;
            Show s{"edge", 0, 0, SIDES[k[q[0]]], MOVING, {}, {}, 0, 0};
            std::vector<Vec> R; std::vector<Pose> P;
            for (int i : q) { s.x += p[i].x / q.size(), s.y += p[i].y / q.size(), R.push_back((*r.f)[i].row); if ((*r.f)[i].pose) P.push_back(*(*r.f)[i].pose); }
            s.v = middle(R);
            if (P.size() == q.size()) s.pose = middle(P);
            out.push_back(s);
        }
    }
    for (int s = 0; s < 4; s++) good[SIDES[s]] = seen[s] ? rnd(double(took[s]) / seen[s], 2) : 0;
    return out;
}
std::vector<std::string> Border::bad() const {
    std::vector<std::string> v;
    for (auto s : SIDES) { auto i = good.find(s); if ((i == good.end() ? 0 : i->second) < .45) v.push_back(s); }
    return v;
}

// ---------- мимо экрана ----------
Edges::Edges(Limits l, const std::vector<std::string>& c) : limits(l) { for (auto s : SIDES) if (std::find(c.begin(), c.end(), s) != c.end()) clear.push_back(s); }
std::pair<Limits, std::vector<std::string>> Edges::learn(const std::vector<P2>& inside, const std::map<std::string, std::vector<P2>>& edge, const std::map<std::string, std::vector<P2>>& outside) {
    Limits lim; std::vector<std::string> clear;
    for (int k = 0; k < 4; k++) {
        auto far = [&](const std::vector<P2>& Q) { std::vector<double> v; for (auto p : Q) v.push_back(over(p)[k]); return v; };
        auto pick = [&](auto& m) { auto i = m.find(SIDES[k]); return i == m.end() ? std::vector<double>{} : far(i->second); };
        auto a = far(inside), on = pick(edge), b = pick(outside);
        if (a.size() < 6) continue;
        double hi = std::max({percentile(a, 97), on.size() >= 4 ? percentile(on, 90) : 0.0, 0.0});
        std::optional<double> lo;
        if (b.size() >= 4) lo = percentile(b, 20);
        if (lo && *lo > hi + .06) lim[k] = rnd(std::max(.08, *lo - hi < .5 ? hi + .45 * (*lo - hi) : hi + .22), 3), clear.push_back(SIDES[k]);
        else lim[k] = rnd(hi + .22, 3);                            // край от «мимо» не отличить: молчим, пока не посмотрит совсем далеко
    }
    return {lim, clear};
}
bool Edges::out(P2 p, double spare) const { auto o = over(p); for (int k = 0; k < 4; k++) if (limits[k] && o[k] > *limits[k] + spare) return true; return false; }
bool Edges::step(std::optional<P2> p, double t, bool sure, double spare) {      // лица нет: рука работает как обычно
    if (!p) { since.reset(), back.reset(); return away = false; }
    if (sure || out(*p, spare)) {
        back.reset();
        if (!since) since = t;
        if (t - *since > .4) away = true;                          // дольше любого моргания
    } else {
        since.reset();
        if (!back) back = t;
        if (t - *back > .12) away = false;
    }
    return away;
}

// ---------- итоги ----------
static std::pair<int, int> cell(P2 p) { auto c = [](double v, int n) { return std::min(n - 1, std::max(0, (int)std::floor(v * n))); }; return {c(p.x, GRID.x), c(p.y, GRID.y)}; }
json halves(const std::vector<P2>& P, const std::vector<P2>& Y, double aspect) {
    if (P.size() < 3) return nullptr;
    std::vector<double> x, y, a, b; int hits = 0;
    for (size_t i = 0; i < P.size(); i++) x.push_back(P[i].x - Y[i].x), y.push_back(P[i].y - Y[i].y), hits += cell(P[i]) == cell(Y[i]);
    double mx = median(x), my = median(y);
    for (size_t i = 0; i < x.size(); i++) a.push_back(std::hypot(x[i], y[i] * aspect)), b.push_back(std::hypot(x[i] - mx, (y[i] - my) * aspect));
    return {{"med", rnd(median(a), 4)}, {"shift", {rnd(mx, 4), rnd(my, 4)}}, {"rest", rnd(median(b), 4)}, {"cells", hits}, {"of", P.size()}};
}
json result(const std::vector<P2>& P, const std::vector<P2>& Y, double aspect) {
    json out = json::array(); std::vector<double> e; int hits = 0;
    for (size_t i = 0; i < P.size(); i++) {
        P2 p = P[i], y = Y[i]; bool c = cell(p) == cell(y);
        e.push_back(rnd(std::hypot(p.x - y.x, (p.y - y.y) * aspect), 4)), hits += c;
        out.push_back({{"x", rnd(y.x, 4)}, {"y", rnd(y.y, 4)}, {"gx", rnd(p.x, 4)}, {"gy", rnd(p.y, 4)}, {"err", e.back()}, {"cell", c}});
    }
    double med = median(e), p90 = percentile(e, 90);
    return {{"points", out}, {"med", rnd(med, 4)}, {"p90", rnd(p90, 4)}, {"cells", hits}, {"of", P.size()}, {"word", med <= .06 && p90 <= .12 ? "good" : med <= .10 && p90 <= .20 ? "fair" : "bad"}};
}
json chart(const std::vector<std::array<double, 3>>& P, double aspect) {      // где на экране точно, а где нет: промах в клетке берём по ближним точкам
    json out = json::array();
    for (int j = 0; j < GRID.y; j++) for (int i = 0; i < GRID.x; i++) {
        double cx = (i + .5) / GRID.x, cy = (j + .5) / GRID.y, a = 0, b = 0;
        for (auto& [x, y, m] : P) { double w = std::exp(-((x - cx) * (x - cx) + std::pow((y - cy) * aspect, 2)) / (2 * .11 * .11)) + 1e-6; a += m * w, b += w; }
        double m = a / b;
        out.push_back({{"i", i}, {"j", j}, {"miss", rnd(m, 4)}, {"word", m <= .05 ? "good" : m <= .08 ? "fair" : "bad"}});
    }
    return out;
}

// ---------- подстройка по щелчкам ----------
namespace { constexpr double SLOW_[2] = {.02, .045}, NEAR_[2] = {.03, .08}, NOISE[2] = {.055, .085}, REACH_ = .6, LONG_ = 900, WIDE_[2] = {.2, .4}, SAME = .09, CLOSE_ = .45, HOUR = 3600; constexpr size_t MOST_ = 40;
double like(const Six& a, double ta, const Six& b, double tb, int k) {
    double d = (a - b).squaredNorm(), dt = std::abs(ta - tb);
    return SLOW_[k] * SLOW_[k] * std::exp(-dt / LONG_) + NEAR_[k] * NEAR_[k] * std::exp(-d / (2 * REACH_ * REACH_)) * std::exp(-dt / (6 * LONG_));
} }
void Shift::click(const Pose& pose, double t, P2 m, std::optional<P2> at) {      // здесь только запоминаем: считает поток лица, рука не ждёт
    if (!(std::isfinite(m.x) && std::isfinite(m.y) && std::hypot(m.x / WIDE_[0], m.y / WIDE_[1]) < 1)) return;
    auto last = at_;
    at_ = at ? std::optional(std::pair(t, *at)) : std::nullopt;
    if (last && at && t - last->first < 3 && dist(last->second, *at) < .04) return;      // щёлкнул ещё раз туда же: это одно наблюдение, а не два
    q.push_back({spot(pose), t, m});
    if (q.size() > MOST_) q.erase(q.begin());
    stale = true;
}
void Shift::solve() {
    stale = false;
    if (q.empty()) { fit.reset(); return; }
    int n = (int)q.size();
    Fit f; f.T.resize(n);
    for (int i = 0; i < n; i++) f.P.push_back(q[i].a), f.T[i] = q[i].t;
    Vec w = Vec::Ones(n);
    for (int round = 0; round < 7; round++) {
        Vec off = Vec::Zero(n);
        for (int k : {0, 1}) {
            Mat K(n, n); Vec R(n);
            for (int i = 0; i < n; i++) { R[i] = k ? q[i].c.y : q[i].c.x; for (int j = 0; j < n; j++) K(i, j) = like(q[i].a, q[i].t, q[j].a, q[j].t, k); }
            Mat C = K;
            C.diagonal() += (NOISE[k] * NOISE[k] / w.array()).matrix();
            f.C[k] = C.llt().solve(Mat::Identity(n, n)), f.a[k] = f.C[k] * R;
            off += ((R - K * f.a[k]) / NOISE[k]).cwiseAbs2();
        }
        if (round < 6) w = 5 / (3 + off.array());                  // спорит с остальными: вес падает
    }
    fit = std::move(f);
}
std::pair<P2, P2> Shift::want(const Pose& pose, double t) {
    if (stale) solve();
    if (!fit) return {{}, {std::hypot(SLOW_[0], NEAR_[0]), std::hypot(SLOW_[1], NEAR_[1])}};
    Six p = spot(pose);
    double m[2], sd[2];
    for (int k : {0, 1}) {
        Vec v(fit->T.size());
        for (int i = 0; i < v.size(); i++) v[i] = like(p, t, fit->P[i], fit->T[i], k);
        m[k] = v.dot(fit->a[k]), sd[k] = std::sqrt(std::max(1e-6, SLOW_[k] * SLOW_[k] + NEAR_[k] * NEAR_[k] - v.dot(fit->C[k] * v)));
    }
    return {{m[0], m[1]}, {sd[0], sd[1]}};
}
std::pair<P2, P2> Shift::step(const Pose& pose, double t) {        // к нужной поправке идёт плавно, примерно за секунду
    auto [m, sd] = want(pose, t);
    double k = !t_ || t - *t_ > 2 ? 1 : 1 - std::exp(-std::max(0.0, std::min(1.0, t - *t_)) / .5);
    now = {now.x + (m.x - now.x) * k, now.y + (m.y - now.y) * k}, t_ = t;
    return {now, sd};
}
int Shift::agree(const Pose& pose, double t, double aspect, double since) const {      // сколько недавних щелчков рядом с этой позой показывают один и тот же промах
    Six p = spot(pose); std::vector<P2> R; int best = 0;
    for (auto& c : q) if (c.t > std::max(since, t - HOUR) && (c.a - p).norm() < CLOSE_) R.push_back({c.c.x, c.c.y * aspect});
    for (auto a : R) { int n = 0; for (auto b : R) n += dist(a, b) < SAME; best = std::max(best, n); }
    return best;
}
void Shift::move(double dx, double dy) { if (dx || dy) { for (auto& c : q) c.c.x += dx, c.c.y += dy; stale = true; } }
void Shift::slide(double dx, double dy) {                          // камеру сдвинули: позы щелчков переезжают вместе с фоном, а верить им надо меньше
    for (auto& c : q) { double s = std::exp(c.a[2] / 4); c.a[0] += .5 * dx / s, c.a[1] += .5 * dy / s, c.t -= LONG_; }
    stale = true;
}
json Shift::dump(double t) const { json a = json::array(); for (auto& c : q) a.push_back({rounded(c.a, 3), (long long)std::nearbyint(t - c.t), {rnd(c.c.x, 4), rnd(c.c.y, 4)}}); return a; }
void Shift::load(const json& d, double t) {
    std::vector<Q> out;
    for (auto& e : d) { auto a = e.at(0).get<std::vector<double>>(); if (a.size() != 6) { out.clear(); break; } Six s = Eigen::Map<Six>(a.data()); if (!s.allFinite()) { out.clear(); break; } out.push_back({s, t - e.at(1).get<double>(), {e.at(2).at(0).get<double>(), e.at(2).at(1).get<double>()}}); }
    if (out.size() > MOST_) out.erase(out.begin(), out.end() - MOST_);
    q = out, stale = true;
}

// ---------- файлы ----------
Recalled recall(const fs::path& f) {
    std::string text = ungz(f);
    Recalled out;
    std::map<int, int> at; std::vector<std::string> order; std::vector<int> ids; std::map<int, std::vector<json>> by;
    size_t a = 0;
    while (a < text.size()) {
        size_t b = std::min(text.find('\n', a), text.size());
        if (b > a) {
            json r = json::parse(text.substr(a, b - a));
            if (out.head.is_null()) { out.head = r; int i = 0; for (auto& k : r.at("keep")) at[k.get<int>()] = i++; order = r.at("order").get<std::vector<std::string>>(); }
            else if (r.contains("show")) { Show q = unpacked(r["show"]); q.id = r["id"]; int old = r.value("old", 0); if (old) std::erase_if(out.shows, [&](auto& s) { return s.id == old; }); out.shows.push_back(q), out.seen = true; }
            else if (r.contains("loose")) out.loose[r["loose"]].push_back(unpacked(r["row"]).v);
            else if (r.contains("f") && r.contains("p")) { int id = r["id"]; if (!by.count(id)) ids.push_back(id); by[id].push_back(r); }
        }
        a = b + 1;
    }
    if (out.seen) return out;                                      // показы уже готовые, вместе с картинкой глаз
    constexpr double SETTLE = .7;
    for (int id : ids) {
        auto& q = by[id];
        std::vector<Shot> F, late;
        for (auto& r : q) {
            auto p = r["p"].get<std::vector<double>>(); auto m = r["m"].get<std::vector<double>>();
            auto pt = [&](int i) { int k = 3 * at.at(i); return P3{p.at(k) / 1e4, p.at(k + 1) / 1e4, p.at(k + 2) / 1e4}; };
            Face d;
            for (size_t i = 0; i < order.size(); i++) for (int j = 0; j < 14; j++) if (order[i] == ORDER[j]) d.f[j] = r["f"][i];
            std::vector<P3> Q;
            for (int i : PTS) Q.push_back(pt(i));
            P3 A = pt(33), B = pt(263); std::array<double, 12> M;
            std::copy_n(m.begin(), 12, M.begin());
            d.v = straight(Q, {(A.x + B.x) / 2, (A.y + B.y) / 2, (A.z + B.z) / 2}, d.s(), M);
            d.b.resize(BLEND.size());
            for (size_t i = 0; i < BLEND.size(); i++) d.b[i] = r["b"].value(BLEND[i], 0.0);
            F.push_back({r["t"].get<double>() / 1000, d, r["ok"].get<int>() != 0});
        }
        for (auto& r : F) if (r.t - F[0].t > SETTLE) late.push_back(r);
        auto& c = q[0];
        std::string part = c["part"], how = c["how"];
        std::vector<std::vector<const Face*>> cut;
        if (part == "main" || part == "short" || part == "test") cut = {landed(F)};
        else if (part == "move" || part == "brow") cut = pieces(late);
        else if (part == "out") for (auto& r : late) if ((r.d.b[0] + r.d.b[1]) / 2 < CLOSED) out.loose[how].push_back(row(r.d));
        for (auto& k : cut) if (k.size() >= 4) { out.shows.push_back(show(part, c["x"], c["y"], k, how, c.value("seat", 0))); out.shows.back().id = id; }
    }
    return out;
}
std::string squeeze(const Vec& e) {
    std::string s(SIGHT, 0);
    for (int i = 0; i < SIGHT; i++) s[i] = char((int)std::clamp(std::nearbyint(i < 2 * EDGES ? e[i] * 255 : (e[i] + 4) * 32), 0.0, 255.0));
    return b64(s);
}
Vec unsqueeze(const std::string& t) {
    std::string s = unb64(t);
    if ((int)s.size() != SIGHT) throw std::runtime_error("файл калибровки испорчен");
    Vec e(SIGHT);
    for (int i = 0; i < SIGHT; i++) { double v = (unsigned char)s[i]; e[i] = i < 2 * EDGES ? v / 255 : v / 32 - 4; }
    return e;
}
static double fine(int i) { return i % SIGHT < 2 * EDGES ? 300 : 64; }
json packed(const Show& s) {
    json a{s.part, rnd(s.x, 4), rnd(s.y, 4), s.how, s.w, rounded(Vec(s.v.head(BRIEF)), 5), s.pose ? rounded(*s.pose, 4) : json(nullptr), s.seat};
    if (s.v.size() == LONG) a.push_back({rounded(Vec(s.v.segment(BRIEF, 6)), 5), squeeze(s.v.tail(SIGHT))});
    if (s.v.size() == LONG && s.j.size()) {                        // пробы: тоже по байту на число, но мельче шаг
        std::string q(s.j.size(), 0);
        for (int i = 0; i < s.j.size(); i++) q[i] = char((int)std::clamp(std::nearbyint(128 + s.j[i] * fine(i)), 0.0, 255.0));
        a.back().push_back(b64(q));
    }
    return a;
}
Show unpacked(const json& a) {
    Show s;
    s.part = a.at(0), s.x = a.at(1), s.y = a.at(2), s.how = a.at(3), s.w = a.at(4);
    auto v = a.at(5).get<std::vector<double>>();
    s.v = Eigen::Map<Vec>(v.data(), v.size());
    if ((int)v.size() != BRIEF || !s.v.allFinite()) throw std::runtime_error("файл калибровки испорчен");
    if (a.size() > 6 && !a[6].is_null()) s.pose = a[6].get<Pose>();
    s.seat = a.size() > 7 ? a[7].get<int>() : 0;
    if (a.size() > 8) {
        auto p = a[8].at(0).get<std::vector<double>>(); Vec all(LONG);
        if (p.size() != 6) throw std::runtime_error("файл калибровки испорчен");
        all << s.v, Eigen::Map<Six>(p.data()), unsqueeze(a[8].at(1));
        s.v = all;
        if (a[8].size() > 2) {
            std::string q = unb64(a[8][2]);
            if (q.size() != (1 + MIXES) * SIGHT) throw std::runtime_error("файл калибровки испорчен");
            s.j.resize(q.size());
            for (int i = 0; i < s.j.size(); i++) s.j[i] = ((unsigned char)q[i] - 128) / fine(i);
        }
    }
    return s;
}

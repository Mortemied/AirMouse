#include "ruka.h"
#include <algorithm>

namespace {
constexpr double UNLOCK = .7, PICK = .25, PICK_NEW = .9, NEAR_ = .5, FLY = 8, FARTHEST = 2.6, MISS = 1.6, CLOSE_ = 1.4, KEEP = 2, INF = std::numeric_limits<double>::infinity();
constexpr double TWIN = .8, APART = 1.3, REAL = .1;                 // ближе стольких ладоней: одна рука, найденная дважды; дальше: видны врозь; столько секунд врозь: вторая рука настоящая
constexpr double MOVE = .35, SHAPE = .2, AGAIN = .6;                // живая: сдвинулась на столько ладоней или настолько сменила форму. Там, где уже стояла вещь, нужен сдвиг больше
constexpr double CALM = 1.0, FALLEN = .25, DROP = 1.2;              // раскрыта к камере столько секунд: тоже берём; опущена и не двигается: это предмет
constexpr double STILL = 1.2, FORGET = 60, SAME = .6, SWAP = .2, LONG_ = 2.0;

double cut(double x, double a) { return std::max(-a, std::min(a, x)); }
double apart(const Track& a, const Track& b) { return dist(a.c, b.c) / ((a.size + b.size) / 2); }
bool twins(const Hand& a, const Hand& b) { return dist(a.c, b.c) < TWIN * std::max(a.size, b.size); }
template <class V, class T> bool has(const V& v, const T& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
template <class V, class T> void drop(V& v, const T& x) { v.erase(std::remove(v.begin(), v.end(), x), v.end()); }
}

Hand::Hand(const std::array<P2, 21>& pts, const std::array<P3, 21>& w_, bool right, double sure_, double aspect) : points(pts), w(w_), sure(sure_), side(right ? 1 : -1) {
    for (int i = 0; i < 21; i++) l[i] = {pts[i].x * aspect, pts[i].y};
    auto d = [&](int i, int j) { return dist(l[i], l[j]); };
    P3 a{w[5].x - w[0].x, w[5].y - w[0].y, w[5].z - w[0].z}, b{w[17].x - w[0].x, w[17].y - w[0].y, w[17].z - w[0].z}, k{w[9].x - w[0].x, w[9].y - w[0].y, w[9].z - w[0].z};
    P3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    c = {(l[0].x + l[9].x) / 2, (l[0].y + l[9].y) / 2};
    size = std::max({d(0, 5), d(0, 9), d(0, 17), 1.6 * d(5, 17), 1e-6});
    turn = -n.z / nz(len(n), 1e-9), up = -k.y / nz(len(k), 1e-9);
    gap = d(4, 8);
    int out = 0;
    for (auto& p : pts) out += (p.x < .012 || p.x > .988) + (p.y < .012 || p.y > .988);
    crop = out > 1;
}

int Track::count = 0;
Track::Track(const HandP& q_, double t_) : id(++count), turn(q_->turn), t(t_), born(t_), c(q_->c) { take(q_, t_, 0); }

void Track::take(const HandP& h, double t_, double dt, bool calm) {
    const Hand& a = *h;
    if (dt > 0) {
        double e = std::min(1.0, dt / .08);
        v = {v.x + ((a.c.x - c.x) / dt - v.x) * e, v.y + ((a.c.y - c.y) / dt - v.y) * e};
    }
    n++;
    seen += dt;
    q = h, c = a.c, t = t_;
    std::array<double, 9> now_{a.c.x, a.c.y};
    constexpr int J[7][2] = {{0, 4}, {0, 8}, {0, 12}, {0, 16}, {0, 20}, {4, 8}, {4, 12}};
    for (int i = 0; i < 7; i++) now_[2 + i] = dist(a.l[J[i][1]], a.l[J[i][0]]) / a.size;
    double e = 1 - std::exp(-dt / .15);
    if (!slow) slow = now_;
    else for (int i = 0; i < 9; i++) (*slow)[i] += (now_[i] - (*slow)[i]) * e;
    if (!box) { box.emplace(); for (int i = 0; i < 9; i++) (*box)[i] = {(*slow)[i], (*slow)[i]}; }
    for (int i = 0; i < 9; i++) (*box)[i] = {std::min((*box)[i].first, (*slow)[i]), std::max((*box)[i].second, (*slow)[i])};
    bool same = downAt && dist(a.c, *downAt) < .3 * a.size;
    down = same && a.up < FALLEN ? down + dt : 0.0;
    if (!same) downAt = a.c;
    double b = a.side * (a.sure - .4) * 1.7;
    now += (b - now) * nz(std::min(.05, dt) / .2, .3);             // вернулась после пропажи: по одному кадру сторону не решаем
    if (calm || !size) {
        size = size ? size + (a.size - size) * .3 : a.size;
        vote = cut(vote + b * (b * vote < 0 && std::abs(vote) > .5 ? .03 : .12), 1);
        turn += (a.turn - turn) * .2;
    }
    double k = now * side();
    odd = n > 15 && k < -.5 ? odd + std::min(.05, dt) : 0.0;
    if (k > .5 || !side()) sure = Sure{h, t, size, turn};
    open = a.turn * (side() ? side() : a.side) > .4 && a.up > .55 && !a.crop && a.gap > .28 * a.size ? open + dt : 0;
}

double Track::moved() const { return box ? std::hypot((*box)[0].second - (*box)[0].first, (*box)[1].second - (*box)[1].first) / nz(size, 1) : 0; }
bool Track::alive() const {
    if (moved() > (fixed ? AGAIN : MOVE)) return true;
    double m = 0;
    if (box) for (int i = 2; i < 9; i++) m = std::max(m, (*box)[i].second - (*box)[i].first);
    return m > SHAPE && seen > .7 * (t - born);
}
double Track::like(const Hand& q) const { return std::abs(std::log(q.size / size)) * .8 + .22 * std::abs(q.turn - turn) + (side() && side() != q.side ? .55 * std::abs(vote) * q.sure : 0); }
double Track::cost(const Hand& q, double t_) const {
    double gap = t_ - t, s = (size + q.size) / 2, k = std::min(gap, .12) * .7;
    double d = std::min(std::hypot(q.c.x - c.x - v.x * k, q.c.y - c.y - v.y * k) / s, dist(q.c, c) / s + .15);
    bool alien = side() && side() != q.side && std::abs(q.turn - turn) > 1;
    return d > std::min(FARTHEST, NEAR_ + FLY * gap) || std::abs(std::log(q.size / size)) > 1 || alien ? INF : d + like(q);
}
double Track::after(const Hand& q, double t_) const {              // где бы она была, если бы двигалась так же
    double k = std::min(t_ - t, .6), s = (size + q.size) / 2;
    return std::min(2.5, std::hypot(q.c.x - c.x - v.x * k, q.c.y - c.y - v.y * k) / s) * .6 + like(q) * 1.6;
}

void OneHand::reset() {
    mine = nullptr, other.clear(), empty = 9, last = 0, state = "none", mixed = 0, knot.reset(), gone.reset();
    aim = Aim{}, aim.things = places();
}

// Какие вещи закрыть. Распознаватель видит не больше двух рук: прячем вещи по очереди, чтобы место для руки всегда было. Навсегда не прячем ни одну
std::vector<Spot> OneHand::places() const {
    std::vector<const Track*> close;
    if (mine && !mine->fixed) close.push_back(mine.get());
    for (auto& o : other) if (!o->fixed) close.push_back(o.get());
    std::vector<Spot> now;
    for (auto& a : things) {
        bool by = false;
        for (auto o : close) by = by || std::hypot(o->c.x - a->x, o->c.y - a->y) < 2.5 * std::max(o->size, a->s);
        if (last - a->t < 3 && !by) now.push_back({a->x, a->y, a->s});
    }
    if (!now.empty()) now.erase(now.begin() + (long long)last % (long long)now.size());
    return now;
}

// Находки друг на друге: оставляем одну. Две настоящие руки могли сойтись, их не трогаем
Hands OneHand::single(const Hands& Q, double t) const {
    Hands out = Q;
    const Track* m = mine.get();
    if (m) for (auto& o : other) if (o->real && t - o->t < .5 && apart(*o, *m) < 2) return out;
    auto f = [&](const Hand& q) { return m ? m->cost(q, t) : -q.size; };
    for (auto& a : Q) for (auto& b : Q)
        if (a != b && has(out, a) && has(out, b) && twins(*a, *b)) {
            double fa = f(*a), fb = f(*b);
            drop(out, fa < fb || (fa == fb && -a->size <= -b->size) ? b : a);
        }
    return out;
}

TrackP OneHand::step(Hands Q, double t, bool held, bool full) {
    auto got = choose(std::move(Q), t, held, full);
    if (mine) aim = Aim{mine->id, mine->c, mine->size, mine->v, mine->t, held, !held && !mine->alive(), places()};
    else aim = Aim{0, {}, 0, {}, t, false, false, places()};
    return got;
}

// Руки сошлись, и слежение ушло на чужую: возвращаемся туда, где моя была в последний раз, и ждём её
void OneHand::swapped(double t) {
    auto& m = *mine;
    auto o = std::make_shared<Track>(m.q, t);
    o->vote = sgn(m.now), o->now = m.now, o->met = o->real = true, o->v = m.v;
    auto s = *m.sure;
    m.q = s.q, m.t = s.t, m.size = s.size, m.turn = s.turn;
    m.c = m.q->c, m.v = {}, m.now = m.side(), m.odd = 0, m.open = 0;
    other.push_back(o);
    gone = t;
}

ThingP OneHand::thing(P2 c, double size) const {
    for (auto& a : things) if (std::hypot(c.x - a->x, c.y - a->y) < .5 * std::max(size, a->s) && std::abs(std::log(size / a->s)) < .5) return a;
    return nullptr;
}

// Моя вернулась: рядом с тем местом, где была, или живая, и ладонь такая же
bool OneHand::good(const Track& o, const Track& m) { return std::abs(std::log(o.size / m.size)) < SAME && (o.alive() || o.open > CALM || apart(o, m) < 1.2); }

TrackP OneHand::choose(Hands Q, double t, bool held, bool full) {
    double dt = std::min(.25, std::max(.001, last ? t - last : .033));
    last = t, mixed = std::max(0.0, mixed - dt);
    TrackP m = mine;
    if (Q.size() > 1) Q = single(Q, t);
    std::erase_if(other, [&](auto& o) { return !(t - o->t < (o->n > 4 ? KEEP : .25)); });
    std::erase_if(things, [&](auto& a) { return !(t - a->t < FORGET); });
    if (m && empty > UNLOCK && !held) {                            // живых рук нет в кадре: выбор снова свободен
        reset();
        last = t;
        return nullptr;
    }
    TrackP foe;
    if (m) for (auto& o : other) if (o->real && t - o->t < .35 && t - m->t < .35 && apart(*o, *m) < CLOSE_ && std::abs(std::log(o->size / m->size)) < .6) { foe = o; break; }
    if (foe) {
        mixed = .3;
        if (!knot && Q.size() == 1 && full && apart(*foe, *m) < 1.15) knot = {t, foe};      // накрыли друг друга, и видна одна: не гадаем, ждём
    }
    if (knot && (!m || !full || !has(other, knot->second) || t - knot->first > 1.5)) knot.reset();
    auto got = knot ? untie(Q, t) : match(Q, t, full);
    bool calm = !mixed;
    for (auto& [q, tr] : got) tr->take(q, t, std::min(.25, t - tr->t), calm);
    std::vector<TrackP> fresh;
    if (!knot && full) {
        for (auto& q : Q) {
            bool taken = false;
            for (auto& g : got) taken = taken || g.first == q;
            if (taken) continue;
            fresh.push_back(std::make_shared<Track>(q, t));
            if (auto a = thing(q->c, q->size)) fresh.back()->fixed = true, fresh.back()->met = a->met, fresh.back()->place = a;
        }
        other.insert(other.end(), fresh.begin(), fresh.end());
    }
    if (m && m->t == t && m->odd > SWAP && m->sure && !held) swapped(t);      // с зажатой кнопкой не меняем никогда: кисть поворачивается, и сторону тоже путает
    std::vector<TrackP> seen, live;
    for (auto& o : other) if (o->t == t) seen.push_back(o);
    for (auto& o : seen) {                                         // стоит на месте и не живая: это вещь
        auto a = thing(o->c, o->size);
        if (o->fixed && o->alive()) {                              // вещь шевельнулась: значит, это рука
            std::erase_if(things, [&](auto& b) { return b == a || b == o->place; });
            o->fixed = false;
        } else if (a && !o->alive()) {
            a->t = t, o->met = o->met || a->met;
        } else if (!o->alive() && t - o->born > STILL) {
            o->place = std::make_shared<Thing>(Thing{o->c.x, o->c.y, o->size, t, o->met});
            things.push_back(o->place);
            o->fixed = true;
        }
    }
    for (auto& o : seen) if (!o->fixed) live.push_back(o);
    if (m && m->t == t) {
        gone.reset();
        for (auto& o : live) {
            o->apart += apart(*o, *m) > APART ? dt : 0;
            if (o->apart > REAL) o->met = o->real = true;          // видел их одновременно и врозь, значит, это точно другая рука
        }
        TrackP x, y;
        for (auto& o : live) if (o->side() && m->side() && o->side() != m->side() && o->now * m->side() > .6 && m->now * m->side() < -.6) { x = o; break; }
        if (!(m->alive() || held)) for (auto& o : live) if (o->alive() && o->open >= PICK) { y = o; break; }
        if (y) {                                                   // выбранная ни разу не шевельнулась, а эта живая
            m->place = std::make_shared<Thing>(Thing{m->c.x, m->c.y, m->size, t, false});
            things.push_back(m->place);
            m->fixed = true, mine = y;
            std::replace(other.begin(), other.end(), y, m);
        } else if (x && !held) {                                   // приметы долго говорят, что руки перепутаны: возвращаемся к своей
            std::swap(x->vote, m->vote), std::swap(x->turn, m->turn);
            std::replace(other.begin(), other.end(), x, m);
            m->met = m->real = true;
            mine = x;
        }
    } else if (m && !knot && !held) {                              // моей не видно: ждём. Свою узнаём, если она вернулась в другом месте
        if (full && !gone) gone = t;
        for (auto& o : fresh)                                      // кто был в кадре, когда моя пропала, тот не моя
            if (full && t - *gone < .2 && apart(*o, *m) > APART) {
                o->early = true;
                if (m->side() && o->q->side == -m->side() && o->q->sure > .8) o->met = o->real = true;
            }
        for (auto& o : live) if (o->early && !o->alive() && t - o->born > .5) o->met = true;      // и с места не двигается: точно не моя, только что убранная
        bool near = false;
        for (auto& o : live) near = near || o->met;
        TrackP back;
        for (auto& o : live) {
            int s = m->side();
            if (o->met) continue;
            bool own = good(*o, *m) && (o->side() && o->side() == s ? o->open > (near ? .06 : .3) : near && o->open > .4);
            if (own || (t - m->t > LONG_ && o->alive() && o->open > PICK_NEW && (!o->side() || o->side() == s))) { back = o; break; }
        }
        if (back) {
            drop(other, back);
            if (!back->side() || back->side() == m->side()) back->vote = m->vote;
            mine = back;
        }
    } else if (!m) {
        TrackP c;
        for (auto& o : seen)
            if ((!o->fixed && o->alive() || !o->met && o->open > CALM) && o->open >= (habit && o->side() == -habit ? PICK_NEW : PICK) && (!c || o->open > c->open)) c = o;
        if (c) {
            mine = c;
            drop(other, c);
            for (auto& o : live) if (o != c) o->met = o->real = true;
        }
    }
    m = mine;
    if (m && m->t == t && !held && m->down > DROP) {               // следим за предметом: запоминаем его как вещь и ищем руку заново по всему кадру
        m->place = std::make_shared<Thing>(Thing{m->c.x, m->c.y, m->size, t, true}), m->fixed = m->met = true, m->box.reset();
        things.push_back(m->place);
        other.push_back(m);
        mine = m = nullptr;
    }
    empty = !live.empty() || (m && m->t == t) ? 0 : empty + dt;
    auto& now = mine;
    if (now && now->alive() && now->t == t)                        // живая рука нашлась: вещи в других местах точно вещи
        for (auto& a : things) a->met = a->met || std::hypot(now->c.x - a->x, now->c.y - a->y) > now->size;
    if (now && now->n > 20) {
        usual = usual ? usual + (now->size - usual) * .02 : now->size;
        if (now->side()) habit = now->side();                      // какой рукой работали последней: её берём сразу
    }
    state = !now ? "none" : now->t == t ? "mine" : "wait";
    if (now && now->t == t && now->side() && now->now * now->side() < 0 && !held) state = "wait";      // не поймём, моя ли это: замираем, пока не прояснится
    return state == "mine" ? now : nullptr;
}

OneHand::Pairs OneHand::match(const Hands& Q, double t, bool full) {
    std::vector<TrackP> T;
    if (mine) T.push_back(mine);
    if (full) T.insert(T.end(), other.begin(), other.end());
    if (T.size() > 4) T.resize(4);
    double best = INF;
    Pairs found, pairs;
    std::function<void(size_t, int, double)> go = [&](size_t i, int used, double total) {
        if (total >= best) return;
        if (i == T.size()) { best = total, found = pairs; return; }
        for (size_t j = 0; j < Q.size(); j++) {
            if (used & 1 << j) continue;
            double c = T[i]->cost(*Q[j], t) + (T[i] == mine ? 0 : .1);
            if (c < MISS) {
                pairs.push_back({Q[j], T[i]});
                go(i + 1, used | 1 << j, total + c);
                pairs.pop_back();
            }
        }
        go(i + 1, used, total + MISS);
    };
    go(0, 0, 0);
    return found;
}

OneHand::Pairs OneHand::untie(const Hands& Q, double t) {
    auto m = mine;
    auto [since, o] = *knot;
    if (Q.size() == 2) {
        double a = m->after(*Q[0], t) + o->after(*Q[1], t), b = m->after(*Q[1], t) + o->after(*Q[0], t);
        knot.reset();
        return a <= b ? Pairs{{Q[0], m}, {Q[1], o}} : Pairs{{Q[1], m}, {Q[0], o}};
    }
    if (Q.size() == 1) {
        double a = m->after(*Q[0], t), b = o->after(*Q[0], t);
        if (t - since > .25 && std::abs(a - b) > .7) {
            knot.reset();
            return {{Q[0], a < b ? m : o}};
        }
    }
    return {};
}

// ---------- поиск ----------
namespace {
constexpr double NEAR_S = .35, HELD = .6, LOCK = .25, ROOM = 3.2, GROW = 4.0, MOST = 4.5, SIDE = 1.7, FIT = 1.45, BLIND = .6, THING = 1.3;
P2 ahead(const Aim& a, double t) { double k = std::min(std::max(t - a.t, 0.0), .12) * .7; return {a.c.x + a.v.x * k, a.c.y + a.v.y * k}; }
bool fits(const Hand& q, const Aim& a, double t) {
    P2 p = ahead(a, t);
    double s = (q.size + a.size) / 2;
    return dist(q.c, p) < std::min(2.6, .6 + 8 * (t - a.t)) * s && std::abs(std::log(q.size / a.size)) < .7;
}
}

// Вырезка, где рука далеко от краёв. Пока это так, вырезку не двигаем: распознаватель помнит, где в ней была рука
std::pair<Part, bool> Seer::cut(const Aim& aim, double t, double wide) {
    P2 p = ahead(aim, t);
    double s = aim.size, gap = t - aim.t;
    if (part && part->id == aim.id) {
        double a = part->a, b = part->b, n = part->n;
        double near = std::min({a > 0 ? p.x - a : 9, a + n < wide ? a + n - p.x : 9, b > 0 ? p.y - b : 9, b + n < 1 ? b + n - p.y : 9});
        if (near > SIDE * s && 1 / FIT < s / part->was && s / part->was < FIT && gap < LOCK) return {{a, b, n}, false};
    }
    double n = std::min(1.0, 2 * std::min(MOST, ROOM + GROW * gap) * s);
    double a = wide > n ? std::max(0.0, std::min(wide - n, p.x - n / 2)) : 0.0, b = std::max(0.0, std::min(1 - n, p.y - n / 2));
    auto old = part;
    part = Cut{aim.id, a, b, n, s};
    return {{a, b, n}, !old || old->id != aim.id || old->a != a || old->b != b || old->n != n};
}

std::pair<Hands, bool> Seer::look(double t, const Aim* aim, double wide) {
    if (aim && aim->id && !aim->ask) {
        double gap = t - aim->t;
        if (who != aim->id) who = aim->id, wrong.reset();          // следим за другой рукой: что мешало прошлой, забываем
        if (have && aim->t < have->t - 1e-6 && have->id == aim->id) wrong = Wrong{t, have->x, have->y, have->s}, have.reset();      // что мы отдали, рукой не признали
        if (gap < (aim->held ? HELD : NEAR_S)) {
            auto [p, fresh] = cut(*aim, t, wide);
            HandP q;
            int tries = 0, most = fresh || have ? 2 : 1;           // след потерялся: сразу ищем в этом же кадре
            while (tries < most && !q) {
                tries++;
                std::vector<Spot> hole;
                if (wrong && t - wrong->t < BLIND && std::hypot(wrong->x - aim->c.x, wrong->y - aim->c.y) > wrong->s + aim->size * .5) hole = {{wrong->x, wrong->y, wrong->s}};
                Hands H = one(&p, hole, t);
                for (auto& h : H) if (fits(*h, *aim, t)) { q = h; break; }
                if (!H.empty() && !q) wrong = Wrong{t, H[0]->c.x, H[0]->c.y, 1.4 * H[0]->size}, most = 2;      // держится за чужое: закроем и посмотрим ещё раз
            }
            if (q) have = Have{aim->id, t, q->c.x, q->c.y, 1.4 * q->size}; else have.reset();
            if (q) { caught = aim->id; return {{q}, false}; }
            if (caught == aim->id) return {{}, false};             // уже следили, а сейчас не видно: ждём её рядом
        }
    } else have.reset();
    std::vector<Spot> S;
    if (aim) for (auto& a : aim->things) S.push_back({a.x, a.y, THING * a.s});
    return {all(nullptr, S, t), true};
}

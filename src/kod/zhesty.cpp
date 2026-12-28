#include "zhesty.h"
#include <algorithm>

namespace {
double flat(const Hand& q, int i) { return dist(q.l[4], q.l[i]); }
double line(const Hand& q, int i) { auto d = [&](int a, int b) { return dist(q.w[a], q.w[b]); }; return d(i, i - 3) / nz(d(i, i - 1) + d(i - 1, i - 2) + d(i - 2, i - 3), 1e-9); }
Hand swapped(const Hand& q, std::initializer_list<int> from, int tip) {
    Hand a = q;
    int k = 5;
    for (int f : from) for (int j = 0; j < 4; j++) a.w[k++] = q.w[f + j];
    a.gap = flat(q, tip);
    return a;
}
P3 sub(const P3& a, const P3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 unit(const P3& a) { double n = nz(len(a), 1e-9); return {a.x / n, a.y / n, a.z / n}; }
double middle(std::vector<double> v, size_t n) { std::sort(v.begin(), v.end()); return v[n]; }
}
Hand asMiddle(const Hand& q) { return swapped(q, {9, 5, 13, 17}, 12); }
Hand asRing(const Hand& q) { return swapped(q, {13, 9, 5, 17}, 16); }
double farTip(const Hand& q, int i) { return std::max(flat(q, i) / q.size, dist(q.w[4], q.w[i]) / q.palm() * .8); }

// Ступени мягкости: строже, как у всех, мягче, ещё мягче
constexpr double S_PIN[4] = {-.03, 0, .04, .055}, S_DEEP[4] = {-.1, 0, .1, .14}, S_TIGHT[4] = {-.02, 0, .04, .055}, S_QUICK[4] = {-.04, 0, .06, .08}, S_KNEAD[4] = {0, 0, .04, .055};

// ---------- щепоть ----------
void Pinch::reset() {
    A.reset(), H.clear(), seen = -9, id = 0, v = spin = 0, gone = false;
    r = r3 = 1, knead = saw = false, side_t = 0, tall = hop = met = 0;
    off();
}
void Pinch::off() {
    on = live = false, good = bad = shut = 0;
    low = 1, near = 9, open = open3 = .5, min_ = 1, touch = false;
    pose = 0, blind = -9, doubt = tick = 0;
    held = false, R.clear(), since = 0, n = pics = 0, began = wider = base = 0;
}

bool Pinch::step(const Look* m, double t, double dt, bool mixed) {
    if (!m) {                                                      // пропала: ждём, а нажатое отпускаем
        if (t - seen > patience()) {
            if (on) gone = true;
            on = false, shut = 0, low = 1, near = 9, touch = false;
        }
        if (t - seen > std::max(forget, patience())) off(), A.reset();
        return on;
    }
    if (t - seen < lost) dt = std::max(dt, t - seen);              // рука мигнула на кадр: считаем настоящее прошедшее время
    const Hand& q = *m->q;
    auto d3 = [&](int i, int j) { return dist(q.w[i], q.w[j]); };
    double pw = q.palm(), face = m->face(), r_ = q.gap / q.size, r3n = d3(4, 8) / pw;
    if (m->id != id || !A) {
        bool keep = id == m->id;
        off();
        A = P2{face, q.up}, open = r_, open3 = r3n, v = spin = 0, id = m->id, x = q.c;
        if (!keep) gone = saw = false;
    }
    double far = dist(q.c, x) / q.size;
    v += (far / dt - v) * (1 - std::pow(.6, std::min(1.0, dt * 30)));      // при 60 кадрах сглаживаем так же долго, как при 30
    double old = r;
    x = q.c, seen = t, r = r_, r3 = r3n;
    H.push_back({t, line(q, 12), line(q, 16), d3(12, 0) / pw, d3(16, 0) / pw});
    while (H.front().t < t - fuss_look) H.pop_front();
    double a0 = 9, a1 = -9, b0 = 9, b1 = -9, c0 = 9, c1 = -9, d0 = 9, d1 = -9;
    for (auto& h : H) {
        if (h.t >= t - look) a0 = std::min(a0, h.a), a1 = std::max(a1, h.a), b0 = std::min(b0, h.b), b1 = std::max(b1, h.b);
        if (h.t >= from) c0 = std::min(c0, h.c), c1 = std::max(c1, h.c), d0 = std::min(d0, h.d), d1 = std::max(d1, h.d);
    }
    knead = std::max(a1 - a0, b1 - b0) > flex;                     // разминает пальцы: остальные тоже сгибаются
    bool busy = knead || (strict && std::min(c1 - c0, d1 - d0) > fuss);      // при нарочной щепоти остальные пальцы почти стоят. Шевелились: верим, только если кончики правда вплотную
    double tl = std::max(d3(12, 0), d3(16, 0)) / pw;               // насколько раскрыты средний и безымянный
    tall = H.size() < 2 || H[H.size() - 2].t < t - look ? tl : tall + (tl - tall) * std::min(1.0, dt / .06);
    double e = 1 - std::exp(-dt / tau);
    P2 B = *A, N{B.x + (face - B.x) * e, B.y + (q.up - B.y) * e};
    A = N;
    double s = (wf * std::max(0.0, B.x - N.x) + 2 * std::max(0.0, B.y - N.y)) / dt;
    spin += (s - spin) * std::min(1.0, dt / .08);                  // рука падает: в эту секунду пальцы часто сходятся сами
    if (!live) {
        bool wide_ = r_ > pin + .08 || (N.x < aside && r3n > wide3);
        bool edge_ = r3n > wide3 && aside_now() && std::abs(face - N.x) < back_turn;      // боком и не поворачивается
        good = N.x > (edge_ ? side_in : r3n > wide3 ? face_low : face_) && N.y > up_ && !q.crop && wide_ ? good + dt : 0;
        if (good > ready) live = true, bad = 0, open = r_, open3 = r3n, gone = false, from = t;
    } else {
        double aw = on ? face_hold : face_off, lo = on ? up_hold : up_off;      // при щепоти и перетаскивании кисть поворачивается: нажатое из-за этого не бросаем
        if ((on && held) || loose) aw = -2, lo = up_hold;          // тащит: пусть поворачивает кисть хоть тыльной стороной
        if (aside_now()) aw = std::min(aw, side_off);
        saw = saw || N.x > face_;
        side_t = N.x < face_off ? side_t + dt : side_t > ready && N.x < face_low ? side_t : std::max(0.0, side_t - dt);
        if (!on && side_t > 0 && N.x < aside && face - N.x > back_turn) { off(), side_t = 0; return false; }      // была боком и быстро разворачивается к камере: пальцы на ходу сходятся сами, пусть сначала покажется
        auto seen_in = [&](int i) { return q.points[i].x > 0 && q.points[i].x < 1 && q.points[i].y > 0 && q.points[i].y < 1; };
        bool cut = q.crop && !(on && held && r_ < ajar && N.y > up_off && seen_in(4) && seen_in(8) && seen_in(12));      // тащит к краю экрана, и край кадра отрезал кусок кисти. Кончики видны и сжаты, рука поднята: не бросаем
        bad = N.x < aw || N.y < lo || cut ? bad + dt : std::max(0.0, bad - dt);
        if (bad > away_) { off(); return false; }
    }
    if (on) {
        min_ = std::min(min_, r_);
        if (letGo(r_, r3n, t, face)) on = false, open = r_, open3 = r3n, shut = 0, low = 1, near = 9, touch = false;
        return on;
    }
    if (gone) {                                                    // после потери сначала раскрыть пальцы
        if (r_ > pin + .08 || (N.x < aside && r3n > wide3)) gone = false; else return false;
    }
    open = std::max(r_, open - dt * .15), open3 = std::max(r3n, open3 - dt * .15);
    int S = soft_ + 1;
    bool deep = (N.x < aside || open < pin + .12) && r3n < near3 && open3 - r3n > drop3;      // рука боком: раскрытые пальцы и так рядом на картинке, поэтому смотрим, как они сошлись вглубь
    bool small = saw && N.x < aside && r3n < near3 && r_ < .5 * open && open - r_ > drop_small && open3 - r3n > drop;      // расслабленные пальцы боком и раскрыты-то едва: хватит, что просвет сжался вдвое и вглубь тоже
    bool closed = r_ < pin + S_PIN[S] && r3n < r3_ + S_DEEP[S] && (open - r_ > drop || deep || small)
        && (N.x > aside || r3n < near3 || r_ < pin * .6 || std::max(open - r_, open3 - r3n) > drop_side), calm = live && spin < turn_ && v < speed && !bad && !mixed;
    if (closed && calm) {
        hop = shut ? hop : old - r_;                               // за один кадр палец перескочил к большому на столько
        met = shut = shut + (shut ? dt : std::max(dt, 1.0 / 30));  // сошлись где-то между кадрами
        low = std::min(low, r_), near = std::min(near, r3n);
        double half = std::min(tl, tall) - others;                 // рука полусжата: кончики сходятся сами, верим, только если они правда вплотную
        bool slow = half > 0 || v < brisk;                         // полусжатой на быстром ходу не верим совсем
        touch = touch || (slow && r3n < tight + S_TIGHT[S] + soft * std::max(0.0, half));
        if (shut >= hold && touch && slow && !(busy && near > flex_near + S_KNEAD[S])) on = true, min_ = low, since = t, R = {{t, r_, r3n, N.x, N.y}}, n = pics = 0, held = false;
    } else {
        if (shut > 0 && calm && touch && near < (busy ? flex_near + S_KNEAD[S] : quick + S_QUICK[S]) && (r_ > low + back || (N.x < aside && met > blink && r_ > low + .6 * (open - low)) || (r_ > low + back / 2 && r3n > near + drop3 && near < near3))) {      // свёл и сразу развёл
            bool fake = dt < .04 && met < blink && hop > hop_;     // кончик перескочил на кадр-другой и вернулся. Живой палец так не успевает
            shut = 0, low = 1, near = 9, touch = false, open = r_, open3 = r3n;
            return !fake;
        }
        shut = std::max(0.0, shut - dt);
        if (!shut) low = 1, near = 9, touch = false;
    }
    return on;
}

// Разжал ли пальцы. Сразу после нажатия достаточно одного кадра. Держит дольше или тащит: ждём, пока пальцы явно разойдутся и не сойдутся обратно
bool Pinch::letGo(double r, double r3, double t, double face) {
    P2 a = *A;
    if (!held) {
        held = t - since > long_;
        R.push_back({t, r, r3, a.x, a.y});
        began = wider = t, base = min_, pose = a.x, blind = -9, doubt = tick = t;
        return r > std::max(min_ + rel_min, min_ + (open - min_) * rel);
    }
    if (face < std::min(seen_face, pose > pose_ ? std::max(0.0, pose - pose_) : pose - pose_) || std::abs(face - a.x) > spun) blind = t;      // кисть отвернулась: кончиков не видно, просвет выдуман
    double gap = t - tick;
    tick = t;
    if (t - blind < settle) {
        for (auto& x : R) x.t += gap;                              // что было до поворота, помним
        n = pics = 0, began = wider = t;
        if (r < pin + .05) doubt = std::min(t, doubt + (1 + back_off) * gap);      // видно, что сжаты: отсчёт отступает, а не начинается заново
        return t - doubt > trust;                                  // слишком долго похоже на раскрытые: отпускаем, чтобы не залипло
    }
    doubt = t;
    size_t k = R.size() / 4;
    auto mid = [&](double Mark::* f, size_t i) { std::vector<double> v; for (auto& x : R) v.push_back(x.*f); return middle(v, i); };
    base = std::min(pin, mid(&Mark::r, k));                        // обычный просвет сжатых пальцев
    double b = base, base3 = mid(&Mark::r3, k), way = open - b;
    double tl = tilt * std::hypot(a.x - mid(&Mark::a, 2 * k), a.y - mid(&Mark::b, 2 * k));      // кисть повернулась: просвет уже другой, сразу не верим
    bool fresh = std::abs(r - R.back().r) > .005 || std::abs(r3 - R.back().r3) > .01;      // не та же картинка ещё раз
    R.push_back({t, r, r3, a.x, a.y});
    while (R.front().t < t - look_on) R.erase(R.begin());
    double ln = std::max(std::min(floor_, b + way * clear_), b + way * part) + tl;
    bool apart = r3 > base3 + rise;
    bool depth = base3 < .3 && r > b + (std::abs(a.x) > flat_ ? .1 : .05) && r3 > base3 + (std::abs(a.x) > face_ ? deep : edge);      // рука боком: смотрим вглубь
    if (!(depth || (r > ln && (apart || r > b + way * wide)))) n = pics = 0;
    else {
        began = n ? began : t;
        n++, pics += fresh;
        bool sure = apart && r > b + way * clear_;                 // раскрыл широко: хватит двух разных кадров
        double lg = t - began;
        if ((pics > 1 && ((sure && lg >= stay / 3) || (n >= frames && lg >= stay))) || (n > 1 && lg >= (pics > 1 ? .1 : repeat))) return true;
    }
    if (r < std::min(ajar, std::max(pin, b + slow_)) + tl) wider = t;      // раскрыл чуть-чуть и так и оставил: тоже отпускаем, но не сразу
    if (t - wider > leave) { began = wider; return true; }
    return false;
}

// ---------- какой палец двигался ----------
void Ways::step(const Look* m, double t) {
    if (!m) return;
    if (!H.empty() && H.back().id != m->id) H.clear();
    const Hand& q = *m->q;
    double palm = q.palm();
    P3 x = unit(sub(q.w[5], q.w[17])), y = sub(q.w[9], q.w[0]);    // оси самой ладони: ход всей руки не мешает
    double k = dot(y, x);
    y = unit({y.x - x.x * k, y.y - x.y * k, y.z - x.z * k});
    P3 z{x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
    Row R{t, {}, {}, m->id};
    for (int i = 0; i < 4; i++) {
        int tip = 8 + 4 * i, a = tip - 3;
        P3 v = sub(q.w[tip], q.w[0]);
        R.p[i] = {dot(v, x) / palm, dot(v, y) / palm, dot(v, z) / palm};
        for (int j : {a + 1, a + 2}) {
            P3 u = sub(q.w[j - 1], q.w[j]), w = sub(q.w[j + 1], q.w[j]);
            R.bend[i] += std::acos(std::max(-1.0, std::min(1.0, dot(u, w) / nz(len(u) * len(w), 1e-9)))) * 180 / PI;
        }
    }
    H.push_back(R);
    while (H.front().t < t - .6) H.pop_front();
}
std::pair<double, double> Ways::lead(int a, int b, double since) const {
    auto old = std::find_if(H.rbegin(), H.rend(), [&](auto& h) { return h.t <= since - .17; });
    if (old == H.rend()) return {0, 0};
    auto& now = H.back();
    int i = a / 4 - 2, j = b / 4 - 2;
    return {dist(now.p[i], old->p[i]) - dist(now.p[j], old->p[j]), (old->bend[i] - now.bend[i]) - (old->bend[j] - now.bend[j])};
}

bool Dip::step(const Hand& q, double t) {
    constexpr double DROP = .075, SETTLE = 1.0, SURE = .03;
    double v = farTip(q, i), k = farTip(q, keep);
    if (on) {
        low = std::min(low, v);
        if (v > low + .5 * (base - low)) {
            if (!free || !*free) free = t;
            if (t - *free >= SURE) on = false, since.reset(), free.reset(), H.clear();
        } else free.reset();
        return on;
    }
    H.push_back({t, v, k});
    while (H.front().t < t - SETTLE) H.pop_front();
    std::vector<double> old, hold;
    double top = 0;
    for (auto& h : H) {
        if (h.t < t - .1) old.push_back(h.v);
        if (h.t > t - .22) top = std::max(top, h.v);
        hold.push_back(h.k);
    }
    if (old.size() < 4 || H.back().t - H.front().t < .2) return false;
    double b = middle(old, old.size() / 2), hk = middle(hold, hold.size() / 2), fast = top - v;      // дошёл быстро, а не сполз
    if (v < std::min(near, b - std::max(DROP, part * b)) && k < hk + .12 && (since || fast > .8 * DROP)) {      // второй палец провалился, а первый остался на месте
        if (!since) since = t;
        if (t - *since >= SURE) on = true, base = b, low = v, free.reset();
    } else since.reset();
    return on;
}

bool Tap::step(const Look& m, const Ways& ways, double t, double dt, bool fine) {
    constexpr double NEARS[4] = {.22, .25, .3, .32}, WAYS[4] = {.35, .3, .24, .22}, BENDS[4] = {12, 9, 6, 5}, WIDE = .4, WILD = 60, TIME = .045, CALM = 2.0;
    const double NEAR_ = NEARS[soft_ + 1], STEP = WAYS[soft_ + 1], LINE = BENDS[soft_ + 1];
    const Hand& q = *m.q;
    double g = flat(q, i) / q.size;
    if (c) v += (dist(q.c, *c) / q.size / std::max(dt, .005) - v) * std::min(1.0, dt / .06);
    c = q.c;
    G.push_back({t, g});
    while (G.front().first < t - .5) G.pop_front();
    if (on) { low = std::min(low, g); return on = g < low + .16; }
    if (g > NEAR_) { since.reset(); return false; }
    if (!since) since = t;
    auto [way, bend] = ways.lead(i, other, *since);
    bool was = false;
    for (auto& [a, x] : G) was = was || (a > *since - .25 && x > WIDE);
    if (was && fine && t - *since >= TIME && v < CALM && way > STEP && LINE < bend && bend < WILD) on = true, low = g;
    return on;
}

// ---------- правая ----------
namespace {
constexpr double SURE_R = .15, LEFT_ = .05, MOST_R = .06, EVEN_ = .12, CLOSE_R = .27, RETRY = .15, NEXT = .15, STAY_ = .2, FULL_ = .6;
constexpr double S_LEAD[4] = {.18, SURE_R, .11, .09}, S_RING[4] = {1.15, 1.1, 1.0, .96}, S_FACE[4] = {.45, .4, .3, .27}, S_FULL[4] = {.65, FULL_, .5, .46};
bool openHand(double ring, double face, int S) { return ring > S_RING[S] && face > (ring > S_RING[S] + .12 ? S_FACE[S] : S_FULL[S]); }      // остальная кисть раскрыта к камере, как при нарочном касании
}
bool Right::step(const Look* m, double t, double dt, bool mixed) {
    pinch.strict = false;
    const int S = soft_ + 1;
    const double LEAD = S_LEAD[S];
    Hand mid;
    Look M{&mid, 0, 0, t};
    if (m) mid = asMiddle(*m->q), M = {&mid, m->id, m->side_, m->t};
    bool on_ = pinch.step(m ? &M : nullptr, t, dt, mixed);
    ways.step(m, t);
    if (m) {
        const Hand& q = *m->q;
        double palm = q.palm(), fore = q.gap / q.size, md = pinch.r, ring = dist(q.w[16], q.w[0]) / palm, face = m->face();
        lead = fore - md + (dist(q.w[4], q.w[8]) - pinch.r3 * palm) / palm;      // на сколько средний ближе указательного, в ладонях
        if (q.up > .7 && face > (pinch.aside_now() ? Pinch::side_off : 0) && ring > 1.3 && pinch.r3 < .24 && lead > .25) face += .45;      // рука боком, но поднята, и средний коснулся по-настоящему, а указательный далеко
        like = lead > LEAD && openHand(ring, face, S);
        double nearest = std::min(fore, md);
        if (nearest < CLOSE_R + .08) {                             // когда пальцы начали сходиться
            began = t - near_at > .1 ? t : began;
            near_at = t;
            auto [a, b] = ways.lead(12, 8, began);
            touch = a > .2 && b > 6 && lead > -EVEN_;
        } else touch = false;
        if (nearest < CLOSE_R) H.push_back({t, lead, ring, face});
        bool before = tap.on;
        if (tap.step(*m, ways, t, dt, lead > -EVEN_ && face > S_FULL[S] + .05 && openHand(ring, face, S)) && !before && t - last > NEXT + .05 && !on_) {
            last = t, wait = 0.0, since.reset(), was = on_;
            return true;
        }
    } else if (t - pinch.seen > Pinch::lost) tap.on = false;
    std::erase_if(H, [&](auto& h) { return !(h.t > t - .2); });
    bool fresh = on_ && !was;
    was = on_;
    if (wait && m) {
        wait = !on_ && pinch.r > Pinch::pin + .08 ? *wait + dt : 0.0;
        if (*wait > .05) wait.reset();
    }
    if (fresh) since = t;
    if (on_ && !since && !wait && H.size() > 3 && H.back().t - H.front().t > .16) {
        bool all = true;
        for (auto& h : H) all = all && h.lead > LEAD && openHand(h.ring, h.face, S);
        if (all) { last = t, wait = 0.0; return true; }            // сначала было непонятно, а он всё держит, и теперь ясно: это средний
    }
    if (!on_ || H.empty() || !since) return false;
    if ((t - last < NEXT || wait) && t - *since < STAY_) return false;
    double gap = 9;
    for (size_t i = pinch.R.size() > 3 ? pinch.R.size() - 3 : 0; i < pinch.R.size(); i++) gap = std::min(gap, pinch.R[i].r);
    if ((!pinch.R.empty() && gap > CLOSE_R) || t - std::max(*since, last + NEXT) > std::max(STAY_, RETRY) + .05) { since.reset(); return false; }      // пальцы уже расходятся или так и не поняли, чем коснулся
    double L = 0, G = 0, F = 0;
    for (auto& h : H) L += h.lead, G += h.ring, F += h.face;
    L /= H.size(), G /= H.size(), F /= H.size();
    double two = H.size() > 1 ? (H.back().lead + H[H.size() - 2].lead) / 2 : H.back().lead;
    if ((std::min(L, two) < LEAD && !touch) || !openHand(G, F, S)) return false;      // и за всё касание, и в самый последний миг ближе был средний
    last = t, wait = 0.0, since.reset();
    return true;
}
void Right::keep(const Hand& q) { tap.on = true, tap.low = std::max(.1, flat(q, 12) / q.size), wait = 0.0; }
bool Right::near() const { return pinch.r < CLOSE_R && like; }
bool Right::left() const {
    double s = 0, top = -9;
    for (auto& h : H) s += h.lead, top = std::max(top, h.lead);
    return !touch && (H.empty() || (s / H.size() < LEFT_ && top < MOST_R));
}
bool Right::clear() const {
    double top = -9;
    for (auto& h : H) top = std::max(top, h.lead);
    return H.size() > 1 && H.back().t - H.front().t > .15 && top < -SURE_R;
}

#ifdef KAK_V_15
// ---------- колёсико ----------
bool Wheel::step(const Look* m, double t, double dt, bool mixed) {
    constexpr double NEAR_ = .48, SURE = .34, SIDE = .06, LITTLE = .2, TALL[4] = {1.42, 1.17, 1.18, 1.38}, HOLD = .045, SLOW = .08, FACE = .5, WIDE = .55, BACK = .16, KEPT = .5, AWAY = .1;
    Hand r4;
    Look M{&r4, 0, 0, t};
    if (m) r4 = asRing(*m->q), M = {&r4, m->id, m->side_, m->t};
    pinch.step(m ? &M : nullptr, t, dt, mixed);
    if (m) {
        const Hand& q = *m->q;
        double palm = q.palm();
        ring = farTip(q, 16);
        std::erase_if(H, [&](auto& h) { return !(h.first > t - .15); });
        H.push_back({t, ring});
        bool tall = true;
        for (int i = 0; i < 4; i++) tall = tall && dist(q.w[8 + 4 * i], q.w[0]) > TALL[i] * palm;
        fit = ring < (on() ? NEAR_ + .1 : NEAR_) && farTip(q, 8) > ring + SIDE && farTip(q, 20) > ring + LITTLE && tall && pinch.live && m->face() > FACE;
        if (ring > WIDE) far = t;
        if (tap) {
            double near = std::min(ring, farTip(q, 12));           // пока держит, распознавание путает безымянный со средним: отпускаем, когда отошли оба
            low = std::min(low, near);
            bool lng = t - began > .2;
            if (near < (lng ? std::max(low + BACK, KEPT) : low + BACK)) apart = t;
            tap = t - apart < (lng ? AWAY : .001);
        }
    } else if (t - pinch.seen > Pinch::lost) fit = tap = false;
    if (!fit) since.reset(); else if (!since) since = t;
    if (!on()) was = false;
    if (was || !m || !fit || t - *since < (ring < SURE ? HOLD : SLOW) || *since - far > .3) return false;
    was = tap = true;
    low = ring, began = apart = t;
    return true;
}
bool Wheel::coming(double t) const {
    if (fit) return true;
    auto old = std::find_if(H.rbegin(), H.rend(), [&](auto& h) { return h.first <= t - .06; });
    return old != H.rend() && H.back().second < .62 && old->second - H.back().second > .05;
}

#endif
// ---------- прокрутка ----------
constexpr double S_GAP[4] = {.7, .6, .45, .4}, S_UP[4] = {.88, .85, .78, .75}, S_DOWN[4] = {.87, .9, .93, .94}, S_TIME[4] = {.28, .22, .18, .17}, S_TURN[4] = {.45, .4, .3, .25}, S_KEEP[4] = {.75, .75, .68, .65}, S_BENT[4] = {.92, .92, .95, .96};
bool Roll::step(const Look* m, double y_, double size_, double t, double dt, double face, bool free) {
    double gap = -1, up = 0, down = 1; const int S = soft_ + 1;
    if (m) {                                                       // разрыв между поднятыми и согнутыми, прямота поднятых, прямота согнутых
        const Hand& q = *m->q;
        double p = q.palm(), f[4], l[4];
        for (int i = 0; i < 4; i++) f[i] = dist(q.w[8 + 4 * i], q.w[0]) / p, l[i] = line(q, 8 + 4 * i);
        gap = std::min(f[0], f[1]) - std::max(f[2], f[3]), up = std::min(l[0], l[1]), down = std::max(l[2], l[3]);
    }
    if (!on) {
        if (m && free && gap > S_GAP[S] && up > S_UP[S] && down < S_DOWN[S] && face > S_TURN[S] && !m->q->crop && m->q->gap > (.2 + .12) * m->q->size) {
            n = since ? n + 1 : 1;
            if (!since) since = t;
            if (t - *since >= S_TIME[S] && n > 2) on = true, used = false, began = calm = t, miss = 0, y0 = y = y_, size = size_, push = v = go = 0;      // два кадра через провал ещё ничего не значат
        } else since.reset();
        return on;
    }
    if (!m) {                                                      // руку на миг не видно: это не «убрал пальцы». Не листаем, но знак помним
        blind += dt;
        if (blind > .05) v = 0;
        if (blind > LOST) reset();
        return on;
    }
    blind = 0;
    if (gap > .25 && up > S_KEEP[S] && down < S_BENT[S]) {
        miss = std::max(0.0, miss - dt / 2);                       // знак мелькает через кадр: всё равно выйдем
        double old = push;
        y += (y_ - y) * (1 - std::exp(-dt / .04));                 // чуть сглаживаем, чтобы скорость не дрожала
        push = (y0 - y) / size;
        go += ((push - old) / dt - go) * (1 - std::exp(-dt / .05));
        v = pace();
        used = used || v;
        if (std::abs(push) > .5 * DEAD) calm = t;                  // уже потянул, хоть и немного: это будет прокрутка, а не удержание
    } else {
        miss += dt;
        if (miss > .05) v = 0;
        if (miss > .15) reset();
    }
    return on;
}
double Roll::pace() const {                                       // щелчков колеса в секунду, вверх больше нуля
    double p = push;
    if (go * p < 0) {                                              // рука идёт обратно к центру: считаем, что она уже там, где будет через десятую секунды
        p += go * .1;
        if (p * push <= 0) return 0;
    }
    double far = std::max(0.0, std::abs(p) - DEAD);
    return far ? std::copysign(std::min(80.0, 5.0 * far + 14.0 * std::pow(far, 2.6)) * speed, p) : 0;
}

// ---------- кулак ----------
bool Fist::step(const Look* m, double t, bool free) {
    if (!m || m->t != t) { since.reset(), n = 0; return on; }      // руку не видно: пауза остаётся, пока не увидим раскрытую ладонь
    const Hand& q = *m->q;
    double v = 0;
    for (int i : {8, 12, 16, 20}) v = std::max(v, dist(q.w[i], q.w[0]));
    v /= q.palm();
    std::erase_if(H, [&](auto& h) { return !(h.first > t - .6); });
    H.push_back({t, v});
    if (on ? v > 1.3 : v < 1.08 && free) {
        n = since ? n + 1 : 1;
        if (!since) since = t;
        bool turn = on ? n > 1 && t - *since >= (q.crop ? .16 : .025) : (n > 1 && t - *since >= .03) || t - *since >= .06;      // пальцы за краем кадра распознавание выдумывает: ждём дольше
        if (turn) on = !on, since.reset(), n = 0;
    } else since.reset(), n = 0;
    return on;
}
double Fist::ago(double t) const {                                // сколько секунд назад рука ещё не начинала сжиматься
    double top = 0, last = -1e18;
    if (H.empty()) return std::min(.45, .03);
    for (auto& h : H) top = std::max(top, h.second);
    top = H[0].second; for (auto& h : H) top = std::max(top, h.second);
    for (auto& h : H) if (h.second >= top * .92) last = std::max(last, h.first);
    return std::min(.45, t - last + .03);
}

// ---------- ровный ход курсора ----------
namespace { constexpr double AHEAD = .006, OVER = .012, MELT = .022, LOW = 1.0 / 64, FULL = 1.0 / 13, WAIT = .08, BREAK = .15; }
P2 Glide::path(double t) const {
    double x = t - shot - late - gap + AHEAD;
    if (x > 0) x = OVER * (1 - std::exp(-x / OVER)) * std::exp(-std::max(0.0, x - WAIT) / WAIT);      // кадр задержался: чуть едем сами, потом возвращаемся в последнюю точку
    else x = std::max(x, -1.5 * gap);
    return {p_->x + k * v.x * x, p_->y + k * v.y * x};
}
std::optional<P2> Glide::at(double t) const {
    if (!p_) return {};
    P2 p = k ? path(t) : *p_;
    double q = std::exp(-std::max(0.0, t - at_) / MELT);
    return P2{p.x + e.x * q, p.y + e.y * q};
}
void Glide::goal(double t, double shot_, P2 p, bool moving) {
    P2 c = at(t).value_or(p);
    double dt = shot_ - shot;
    late += .05 * (std::min(.1, std::max(0.0, t - shot_)) - late);
    bool ok = .004 < dt && dt < BREAK;
    if (ok) gap += .06 * (dt - gap);
    if (moving && p_ && ok) {
        double near = std::max(dt, .6 * gap);                      // два кадра пришли почти разом: рука от этого быстрее не стала
        v = {(p.x - p_->x) / near, (p.y - p_->y) / near};
        k = std::min(1.0, std::max(0.0, (std::hypot(v.x, v.y) / wide - LOW) / (FULL - LOW)));
    } else v = {}, k = 0;
    p_ = p, shot = shot_, at_ = t, e = {};
    P2 q = k ? path(t) : p;
    e = {c.x - q.x, c.y - q.y};
}

// ---------- край кадра ----------
void Place::see(const Hands& Q, double t_, const OneHand& one) {
    auto& m = one.mine;
    t = t_, mine = bool(m);
    const Hand* q = nullptr;
    if (m && m->t == t) q = m->q.get();
    else if (!m) for (auto& h : Q) if (!q || h->size > q->size) q = h.get();
    if (!q) return;
    int who = m ? m->id : 0;
    double dt = t - seen;
    bool fresh = who != id || dt > .3 || !gap;
    size = fresh ? q->size : size + (q->size - size) * std::min(1.0, dt / .3);
    double wide = q->points[9].x > .001 ? q->l[9].x / q->points[9].x : 16.0 / 9;
    double x0 = 9, x1 = -9, y0 = 9, y1 = -9;
    for (auto& p : q->points) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
    std::array<double, 4> g{x0 * wide / size, (1 - x1) * wide / size, y0 / size, (1 - y1) / size};
    if (fresh) v = {}, till = {-9, -9, -9, -9};
    else { double e = std::min(1.0, dt / .1); for (int i = 0; i < 4; i++) v[i] += ((g[i] - (*gap)[i]) / std::max(dt, .005) - v[i]) * e; }
    for (int i = 0; i < 4; i++) {
        double free = std::max(0.0, g[i]) + std::max(0.0, g[i ^ 1]);
        if (g[i] < std::min(.6, .3 * free) || g[i] + std::min(0.0, v[i]) * .45 < .1) till[i] = t + .25;
    }
    gap = g, seen = t, id = who;
    double sx = 0, sy = 0;
    for (int i : PALM) sx += q->points[i].x, sy += q->points[i].y;
    x = std::min(1.0, std::max(0.0, sx / 6)), y = std::min(1.0, std::max(0.0, sy / 6));
}
std::vector<std::string> Place::near() const {
    static const char* S[4] = {"left", "right", "top", "bottom"};
    std::vector<std::string> out;
    for (int i = 0; i < 4; i++) if (t <= till[i]) out.push_back(S[i]);
    return out;
}

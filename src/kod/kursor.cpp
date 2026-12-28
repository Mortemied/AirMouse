#include "kursor.h"
#include <algorithm>

#ifdef KAK_V_15
constexpr bool KAK_ROLL = true;
#else
constexpr bool KAK_ROLL = false;
#endif
namespace {
constexpr double REACH = 4.0, SLOW = .25, FAST = 1.6, FINE = .42, REST = .012;      // ладоней от края до края экрана; скорости и доля хода на медленной; мельче этого рука просто дрожит
constexpr double DRAG_TIME = .35, DRAG_MOVE = .16, DRAG_START = .5, DOUBT = .07, SILENT = .4, FORGET = .7, AGAIN = .8, QUIET = .25, AFTER = .12;

constexpr double STAND = 1.2, BOTH = .3, CLOSE = .4, EVEN = .1, TOGETHER = .1, SWAP = 1.5, RECENT = 1.5, SHUT0 = -2.5, SHUT1 = .7, SHUT2 = -.6;
double smooth(double x) { x = std::max(0.0, std::min(1.0, x)); return x * x * (3 - 2 * x); }
double alpha(double f, double dt) { return 1 / (1 + 1 / (2 * PI * f * dt)); }
template <class T> void add(std::vector<T>& a, const std::vector<T>& b) { a.insert(a.end(), b.begin(), b.end()); }
}
const char* name(Do k) { static const char* N[] = {"move", "down", "up", "click", "double", "rdown", "rup", "mdown", "mup", "middle", "roll", "leap"}; return N[(int)k]; }

void Filter::step(P2 q, double dt) {
    if (!x) { x = q; return; }
    double k = alpha(5, dt);
    v.x += k * ((q.x - x->x) / dt - v.x), v.y += k * ((q.y - x->y) / dt - v.y);
    double a = alpha(2.2 + 4.0 * std::hypot(v.x, v.y), dt);
    x->x += a * (q.x - x->x), x->y += a * (q.y - x->y);
}

Brain::Brain(std::vector<Box> b, double speed, bool mirror, double windows) : speed(speed), windows(windows), mirror(mirror), boxes(std::move(b)) {
    pos = {boxes[0].x + boxes[0].w / 2, boxes[0].y + boxes[0].h / 2};
    restAll();
}
P2 Brain::inside(P2 a) const {                                    // ближайшая точка, которая есть хотя бы на одном мониторе
    P2 best; double far = 1e300;
    for (auto& b : boxes) {
        P2 q{std::max(b.x, std::min(b.x + b.w - 1, a.x)), std::max(b.y, std::min(b.y + b.h - 1, a.y))};
        double d = (q.x - a.x) * (q.x - a.x) + (q.y - a.y) * (q.y - a.y);
        if (d < far) far = d, best = q;
    }
    return best;
}
void Brain::restAll() {                                           // руки нет или она выключена: следующее движение начнётся с того места, где стоит курсор
    size = 0, prev.reset(), p = {}, f = {}, leash = {}, v = 0;
    trail.clear(), frozen.reset(), press.reset(), settle = -9, dr = 0, r.reset(), err = {}, doubt.reset();
    menu.reset(), dm = 0, rm.reset(), led = plus = false, poses.clear();
    pair.reset(), late.reset(), fore.reset(), next.reset();
}
std::vector<Cmd> Brain::stop() {
    Out out;
    if (down) out.push_back({Do::up, pos.x, pos.y});
    if (menu) out.push_back({kind == 'r' ? Do::rup : Do::mup, pos.x, pos.y});
    if (plus) out.push_back({Do::rup, pos.x, pos.y});
    if (grip) out.push_back({Do::mup, pos.x, pos.y});
    if (roll.on) out.push_back({Do::roll, 0, 0});
    roll.reset();
    down = grip = false, shut = true;                                     // пальцы ещё сжаты: снова нажать можно, только когда разведёт
    restAll();
    return out;
}
void Brain::at(double x, double y) { pos = {x, y}, trail.clear(), err = {}, clicked = -9; }
Cmd Brain::leap(double x, double y, double t) {
    pos = inside({x, y}), trail = {{t, pos}}, err = {}, leash = fx(), clicked = -9;
    return {Do::leap, pos.x, pos.y};
}
void Brain::skip() {
    down = false, press.reset(), doubt.reset(), shut = pinch.on || right.pinch.on;
    menu.reset(), led = plus = false, frozen.reset(), clicked = -9, leash = fx();
}
P2 Brain::before(double t, double ago) const {
    for (auto a = trail.rbegin(); a != trail.rend(); ++a) if (a->t <= t - ago) return a->p;
    return trail.empty() ? pos : trail.front().p;
}
void Brain::note(double t) {
    trail.push_back({t, pos});
    while (trail.front().t < t - .6) trail.pop_front();
}

// blocked: рука выключена или человек взялся за обычную мышь. За рукой следим, но ничего не делаем. full: распознавание просмотрело весь кадр
std::vector<Cmd> Brain::step(const Hands& Q, double t, bool blocked, bool full) {
    double gap = last ? t - last : .033, dt = std::min(.2, std::max(.005, gap));
    last = t;
    if (gap > FORGET) one.reset(), pinch.reset(), right.pinch.reset(), fist.reset();
#ifdef KAK_V_15
    if (gap > FORGET) wheel.pinch.reset();
#endif
    blocked = blocked || gap > SILENT;                             // что было с рукой, пока кадров не было, мы не знаем
    TrackP mt = one.step(Q, t, held(), full);
    HandP keepq = mt ? mt->q : nullptr;
    Look M{keepq.get(), mt ? mt->id : 0, mt ? mt->side() : 0, mt ? mt->t : 0};
    const Look* m = mt ? &M : nullptr;
    Pinch& P = pinch;
    P.loose = bool(menu);                                          // правая зажата: кисть может поворачиваться, указательный остаётся в деле
    if (roll.on) P.bad = 0;                                        // листает у самого края кадра: знак виден, и этого хватает
    bool mixed = one.mixed > 0, on = P.step(m, t, dt, mixed), sec = right.step(m, t, dt, mixed), third = false, up = stands(m, t);
#ifdef KAK_V_15
    third = wheel.step(m, t, dt, mixed);
#endif
    Out out;
    if (!up && !held()) sec = third = false, shut = shut || (on && !press);      // рука опущена, с чашкой или отвёрнута: курсор ведёт, а новых кнопок не нажимает
    if (m && !mt->alive() && !held()) sec = third = false, shut = on;      // ещё ни разу не шевельнулась: вдруг это вещь
    state = one.state;
    bool was_fist = fist.on, fst = fist.step(m, t, !held() && !roll.on && P.live);
    if (one.state == "none" && !one.mine) fist.reset(), fst = false;      // обе руки убрал: пауза кончилась вместе с ними
    if (wary && t >= quiet && m && !on && !P.shut && P.r > Pinch::pin + .08) wary = false;      // после прокрутки щепоть считаем, только когда пальцы хоть раз разошлись
    shut = on && (shut || blocked || wary);                        // пальцы были сжаты ещё до включения: ждём, пока разведёт
    vague = vague && on && shut;
    if (on && !(press || held())) {
        if (!right.left()) vague = vague || !shut, shut = true;    // средний у большого так же близко: непонятно, какой это щелчок
        else if ((vague || (t - swap < SWAP && !fist.on && up)) && right.clear()) vague = shut = wary = false, swap = -9;      // держит, и стало ясно, что это указательный
    }
    if (blocked) return stop();
    if (fst || was_fist) { paused(m, t, dt, fst, was_fist); return {}; }      // кулак: курсор стоит, щепоть и прокрутка не начинаются
    if (shut) on = false;
    if (!m) {
        if (roll.on) add(out, rolling(nullptr, t, dt)); else roll.since.reset();      // рука пропала посреди прокрутки
        double wait = held() ? std::max(P.patience(), right.pinch.patience()) : P.patience();
#ifdef KAK_V_15
        if (held()) wait = std::max(wait, wheel.pinch.patience());
#endif
        if (roll.on) wait = std::max(wait, Roll::LOST);
        if (t - P.seen > wait) add(out, stop());                   // пропала: недоделанный щелчок отменяем, зажатое отпускаем
        return out;
    }
    if (menu) return second(M, t, dt, kind == 'r' && t - menu->t > BOTH && (on || (visible(M) && fore.step(*M.q, t))));
    if (!P.live) {
        add(out, stop());
        state = state == "mine" ? "low" : state;
        return out;
    }
    track(M, t, dt);
    bool opening = watch(t, dt);
#ifdef KAK_V_15
    if (sec && wheel.coming(t)) sec = false, late = t;             // похоже на правую, но безымянный ещё в пути: решим через миг
    else if (late && !third) {
        if (t - *late > .2 || !right.on() || !wheel.coming(t)) sec = !wheel.fit, late.reset();
    } else if (third) late.reset();
#endif
    if (doubt && (sec || right.near())) doubt.reset();             // указательный лишь мелькнул у большого, а сошёлся средний: левого не было
    bool idle = !(on || press || down || doubt || roll.on || wary);
    if (sec && idle) { kind = 'r', fore.reset(); return second(M, t, dt, on); }
    if (third && idle) { kind = 'm'; return second(M, t, dt, false); }
    bool was = roll.on;
    if (was || !(on || press || down || doubt)) {
        add(out, rolling(&M, t, dt));
        if (was || roll.on) {                                      // и последний кадр прокрутки щепоти не отдаём: пальцы могли уже сойтись
            shut = P.on;
            if (!grip) trail = {{t, pos}};
            state = !roll.on ? "move" : grip ? "midhold" : roll.used || KAK_ROLL ? "roll" : "peace";
            return out;
        }
    } else roll.since.reset();
    if (doubt && (P.knead || t >= doubt->first)) {
        if (!P.knead) add(out, click(doubt->second, doubt->first - DOUBT));
        doubt.reset();
    }
    if (on && !press && !down) {                                   // пальцы сошлись
        if (!frozen) freeze(t, .12);
        press = Press{t, pos, p};
    }
    if (press) {
        double t0 = press->t, moved = dist(p, press->p);
        P2 at = press->at;
        if (on && !P.on) doubt = {t + DOUBT, at}, release(t);      // свёл и тут же развёл
        else if (!on) add(out, click(at, t)), release(t);          // подержал чуть-чуть и развёл: щелчок
        else if ((both(M, t) && farTip(*M.q, 12) > farTip(*M.q, 8) - .02) || t - t0 > DRAG_TIME || moved > DRAG_START + (DRAG_MOVE - DRAG_START) * (t - t0) / DRAG_TIME) {      // держит или повёл: берём и тащим
            press.reset(), down = true, frozen.reset(), leash = fx(), since = t;
            P.held = true;                                         // уже тащит: теперь дрожь пальцев не отпускает
            clicked = -9;
            out.push_back({Do::move, at.x, at.y}), out.push_back({Do::down, at.x, at.y});
        }
    } else if (down && !on) {
        pos = before(t, std::max(.1, std::min(.5, t - P.began + .07)));      // пальцы, расходясь, чуть тянут ладонь: кладём туда, где было до этого
        out.push_back({Do::move, pos.x, pos.y}), out.push_back({Do::up, pos.x, pos.y});
        if (plus && farTip(*M.q, 12) < CLOSE) {                    // отвёл только указательный: левая отпустилась, правую держит дальше
            down = plus = false;
            release(t);
            fore.reset(), right.keep(*M.q);
            kind = 'r', menu = Press{t, pos, p}, led = true, leash = fx();
            right.pinch.held = true;
            trail.push_back({t, pos});
            state = "aim";
            return out;
        }
        if (plus) out.push_back({Do::rup, pos.x, pos.y}), plus = false, right.freed(t);      // развёл всё разом: отпускаем обе
        down = false;
        release(t);
    } else if (down && opening) {
    } else if (!frozen && t > settle && !P.bad && P.spin < Pinch::turn_) {
        if (lead(dt)) out.push_back({Do::move, pos.x, pos.y});
    } else leash = fx();                                           // стоим: пройденное за это время не копим
    bool near = down && on && both(M, t);
    if (near) next.force(*M.q);
    if (down && on && (plus || near || (t - since > BOTH && visible(M)))) {      // левая зажата, и средний тоже коснулся большого: обе кнопки сразу
        bool two = near || next.step(*M.q, t);
        if (two != plus) {
            plus = two;
            out.push_back({two ? Do::rdown : Do::rup, pos.x, pos.y});
            if (!two) right.freed(t);
        }
    } else next.reset();
    note(t);
    state = plus ? "shot" : down ? "drag" : press ? "press" : "move";
    return out;
}

bool Brain::both(const Look& m, double t) {                       // указательный и средний вместе у большого, и не на один миг
    double a = farTip(*m.q, 8), b = farTip(*m.q, 12);
    if (b < CLOSE && b < a + EVEN && a < CLOSE && visible(m)) { if (!pair) pair = t; } else pair.reset();
    return pair && t - *pair >= TOGETHER;
}
bool Brain::stands(const Look* m, double t) {                     // перед касанием рука была поднята и смотрела ладонью в камеру
    if (m) {
        double v = m->face() + m->q->up;
        if ((m->q->up > .75 && m->face() > .05 && pinch.open3 > .45) || (m->q->up > .65 && pinch.saw && pinch.live && pinch.open3 > Pinch::side_open)) v = std::max(v, STAND + .01);      // боком, но поднята, и пальцы только что были раскрыты
        poses.push_back({t, v});
    }
    while (!poses.empty() && poses.front().first < t - RECENT) poses.pop_front();
    if (poses.empty()) return true;
    double s = 0, all = 0, top = -9; int n = 0;
    for (auto& [a, v] : poses) {
        if (t - .6 < a && a < t - .15) s += v, n++;
        all += v, top = std::max(top, v);
    }
    return (n ? s / n : all / poses.size()) > STAND || top > RECENT;
}

// Правая кнопка или колёсико. Нажимаем, как только пальцы сошлись, отпускаем, когда разошлись. fr: указательный тоже у большого, это выстрел с прицелом
std::vector<Cmd> Brain::second(const Look& m, double t, double dt, bool fr) {
    bool third = kind == 'm';
#ifdef KAK_V_15
    bool hold = third ? wheel.on() : right.on();
    Pinch& R = third ? wheel.pinch : right.pinch;
#else
    bool hold = right.on();
    Pinch& R = right.pinch;
#endif
    Do dn = third ? Do::mdown : Do::rdown, upp = third ? Do::mup : Do::rup;
    Out out;
    if (third) fr = down;
    if (!menu) {
        if (!frozen) freeze(t, .12);
        menu = Press{t, pos, p}, clicked = -9, led = wary = false;
        roll.since.reset(), leash = fx(), v = 0, trail = {{t, pos}};
        state = third ? "mid" : "right";
        return {{Do::move, pos.x, pos.y}, {dn, pos.x, pos.y}};
    }
    double t0 = menu->t;
    P2 p0 = menu->p;
    track(m, t, dt);
    if (rm) dm += ((R.r - *rm) / dt - dm) * std::min(1.0, dt / .05);
    rm = R.r;
    if (!hold) {                                                   // развёл
        if (led) {
            pos = before(t, std::max(.1, std::min(.5, t - R.began + .07)));
            out.push_back({Do::move, pos.x, pos.y});
        }
        if (down && !fr) down = pinch.held = false, out.push_back({Do::up, pos.x, pos.y});      // развёл оба пальца разом: отпускаем обе кнопки в одном кадре
        menu.reset(), led = false, quiet = t + QUIET, wary = !down;
        right.freed(t);
        release(t);
        swap = t;
        shut = !down && (pinch.on || right.on());                  // пальцы ещё сжаты: новая кнопка не нажмётся, пока не разведёт
        trail.push_back({t, pos});
        state = down ? "drag" : "move";
        out.push_back({upp, pos.x, pos.y});
        return out;
    }
    if (fr != down) down = pinch.held = fr, out.push_back({fr ? Do::down : Do::up, pos.x, pos.y});
    if (!led) {
        if (t - t0 > DRAG_TIME || dist(p, p0) > DRAG_START + (DRAG_MOVE - DRAG_START) * (t - t0) / DRAG_TIME) led = R.held = true, frozen.reset(), leash = fx();      // держит или повёл: теперь дрожь пальцев не отпускает
    } else if ((R.r > R.base + .08 && dm > .8) || R.bad || t <= settle) leash = fx();      // пальцы расходятся: курсор стоит
    else if (lead(dt)) out.insert(out.begin(), {Do::move, pos.x, pos.y});
    note(t);
    state = third ? (led ? "midhold" : "mid") : down ? "shot" : led ? "aim" : "right";
    return out;
}

// Кулак. Сжался: возвращаем курсор туда, где он был до этого. Разжался: ведём с того же места
void Brain::paused(const Look* m, double t, double dt, bool fst, bool was) {
    if (fst && !was) pos = before(t, fist.ago(t));
    if (m) track(*m, t, dt);
    press.reset(), doubt.reset();                                  // начатая щепоть отменяется
    pinch.from = t + .15;                                          // кулак сжал и разжал нарочно, это не разминка
    frozen.reset(), roll.since.reset(), r.reset(), dr = 0, rm.reset(), dm = 0;
    shut = pinch.on, quiet = t + QUIET, wary = true, settle = t + AFTER;
    leash = fx(), v = 0, clicked = -9, trail = {{t, pos}};
    state = fst ? "fist" : "move";
}

void Brain::track(const Look& m, double t, double dt) {           // ход ладони в ладонях. Размер берём медленный, чтобы он сам не двигал курсор
    size = size ? size + (m.q->size - size) * (1 - std::exp(-dt / 1.0)) : m.q->size;
    P2 c;
    for (int i : PALM) c.x += m.q->l[i].x, c.y += m.q->l[i].y;
    c = {c.x / 6, c.y / 6};
    if (prev) p = {p.x + (mirror ? -1 : 1) * (c.x - prev->x) / size, p.y + (c.y - prev->y) / size};
    prev = c;
    f.step(p, dt);
}

bool Brain::watch(double t, double dt) {                          // замечает, что пальцы начали сходиться, и сразу ставит курсор туда, где он был до этого
    Pinch &P = pinch, &R = right.pinch;
    if (r) dr += ((P.r - *r) / dt - dr) * std::min(1.0, dt / .05);
    r = P.r;
    auto shuts = [](Pinch& q, double d) { return q.shut > 0 || (d < SHUT0 && q.r < SHUT1 * q.open) || (q.r < Pinch::pin + .06 && d < SHUT2); };
    bool closing = shuts(P, dr);
    if (press || down) return down && P.r > P.base + .08 && dr > .8;
    if (rm) dm += ((R.r - *rm) / dt - dm) * std::min(1.0, dt / .05);
    rm = R.r;
    double near = P.r;
    if (right.like) closing = closing || shuts(R, dm), near = std::min(P.r, R.r);
    if (closing && !frozen) freeze(t, .07);
    else if (frozen && !closing && ((near > Pinch::pin + .06 && std::min(dr, near < P.r ? dm : 9.0) > -.3) || t - *frozen > .4)) frozen.reset();
    return false;
}

std::vector<Cmd> Brain::rolling(const Look* m, double t, double dt) {      // два пальца вверх: курсор стоит, а рука листает
    bool was = roll.on;
    roll.step(m, prev ? prev->y : 0, size, t, dt, pinch.A ? pinch.A->x : 0, !pinch.shut);
    if (!was && !roll.on) return {};
    Out out;
#ifndef KAK_V_15
    if (grip) {                                                    // колёсико зажато: ведём курсор, пока знак виден
        if (roll.on) {
            if (m && lead(dt)) out.push_back({Do::move, pos.x, pos.y});
            note(t);
            return out;
        }
        grip = false, pos = before(t, .2);                         // убирая пальцы, рука дёргается: отпускаем там, где было до этого
        out = {{Do::move, pos.x, pos.y}, {Do::mup, pos.x, pos.y}};
    } else if (roll.on && !roll.used && m && t - std::max(roll.began, roll.calm) > roll.hold) {
        grip = true, frozen.reset(), leash = fx(), v = 0, clicked = -9, trail = {{t, pos}};
        return {{Do::move, pos.x, pos.y}, {Do::mdown, pos.x, pos.y}};
    } else if (!roll.on && !roll.used && m && visible(*m)) out = {{Do::move, pos.x, pos.y}, {Do::middle, pos.x, pos.y}};      // показал знак и убрал: щелчок колёсиком
#endif
    frozen.reset(), leash = fx(), v = 0, clicked = -9;
    if (!roll.on) quiet = t + QUIET, settle = t + .12, wary = true;
    out.push_back({Do::roll, roll.v, 0});
    return out;
}

bool Brain::lead(double dt) {                                     // сдвигает курсор вслед за ладонью
    P2 x = fx();
    double far = dist(x, leash);
    if (far <= REST) { v *= std::exp(-dt / .1); return false; }
    double k = 1 - REST / far, d[2] = {(x.x - leash.x) * k, (x.y - leash.y) * k}, way = std::hypot(d[0], d[1]);
    leash = {leash.x + d[0], leash.y + d[1]};
    v += (way / dt - v) * std::min(1.0, dt / .07);
    double full = boxes[0].w / REACH * speed * ease, gain = full * (FINE + (1 - FINE) * smooth((v - SLOW) / (FAST - SLOW)));      // ease: сразу после переноса взглядом рука ещё летит, гасим
    double go[2], *e[2] = {&err.x, &err.y};
    for (int i : {0, 1}) {                                         // медленные ходы короче, и рука понемногу уезжает от экрана. Возвращаем на ходу, незаметно
        *e[i] += d[i] * (full - gain);
        double back = std::max(-.25, std::min(.25, *e[i] / (full * 1.2))) * way * gain;
        *e[i] -= back;
        go[i] = d[i] * gain + back;
    }
    P2 want{pos.x + go[0], pos.y + go[1]};
    pos = inside(want);
    if (pos.x != want.x) err.x = 0;                                // упёрлись в край экрана: при возврате курсор едет сразу
    if (pos.y != want.y) err.y = 0;
    return true;
}

std::vector<Cmd> Brain::click(P2 at, double t) {
    double gap = t - clicked;
    pos = at;
    if (gap < AGAIN && dist(at, where) < boxes[0].w * .02) {       // второй раз туда же
        pos = where, clicked = -9;
        return {{Do::move, pos.x, pos.y}, {gap < windows * .96 ? Do::click : Do::dbl, pos.x, pos.y}};
    }
    clicked = t, where = at;
    return {{Do::move, at.x, at.y}, {Do::click, at.x, at.y}};
}

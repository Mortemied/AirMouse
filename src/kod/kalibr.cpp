#include "kalibr.h"

json tuned(const Tuning& t) { return {{"left", t.left}, {"right", t.right}, {"wheel", t.wheel}, {"hold", t.hold}}; }
Tuning tuned(const json& d) {
    Tuning t;
    for (auto [k, v] : {std::pair{"left", &t.left}, {"right", &t.right}, {"wheel", &t.wheel}}) if (number(d, k)) *v = (int)std::clamp(d[k].get<double>(), -1.0, 2.0);
    if (number(d, "hold")) t.hold = std::clamp(d["hold"].get<double>(), .6, 3.0);
    return t;
}
namespace { const Box SCREEN{0, 0, 2560, 1440}; const char* NAMES[][2] = {{"L", "left"}, {"R", "right"}, {"m", "wheel"}, {"LH", "lefthold"}, {"RH", "righthold"}, {"S", "roll"}}; }

void Check::start(double s, bool m, const Tuning& t) { stop(), speed = s, mirror = m, now = t, made = stamp(), on = true; live = std::make_unique<Brain>(std::vector<Box>{SCREEN}, s, m), live->tune(t); }
void Check::part(const std::string& name) { if (!on) return; if (!parts.empty()) parts.back().last = frames.size(); parts.push_back({name, clock_(), frames.size(), frames.size(), {}}), seen.clear(); }
void Check::cue(const std::string& w) { if (on && !parts.empty()) parts.back().cues.push_back({clock_(), w}), seen.clear(); }
void Check::take(std::vector<Ev>& out, const std::vector<Cmd>& c, double t) {
    for (auto& e : c) switch (e.k) {
        case Do::click: case Do::dbl: out.push_back({t, 'l', 0}); break;
        case Do::down: out.push_back({t, 'L', 0}); break;
        case Do::up: out.push_back({t, '<', 0}); break;
        case Do::rdown: out.push_back({t, 'R', 0}); break;
        case Do::rup: out.push_back({t, '>', 0}); break;
        case Do::middle: out.push_back({t, 'm', 0}); break;
        case Do::mdown: out.push_back({t, 'M', 0}); break;
        case Do::roll: if (e.x) out.push_back({t, 's', e.x}); break;
        default: break;
    }
}
void Check::see(const Hands& Q, double t, bool full) {
    if (!on || parts.empty() || frames.size() > 60000) return;
    frames.push_back({t, Q, full}), parts.back().last = frames.size();
    full = full || !live->one.mine;                                // программа уже держит руку и весь кадр осматривает редко, а этот счёт начат с нуля: пусть берёт её сразу
    take(seen, live->step(Q, t, false, full), t);
}
bool Check::right_(const std::string& w, const std::vector<Ev>& e) {      // ровно то, что просили, и ничего больше
    int l = 0, L = 0, R = 0, m = 0, M = 0, s = 0; double from = 0, till = 0;
    for (auto& q : e) {
        l += q.k == 'l', L += q.k == 'L', R += q.k == 'R', m += q.k == 'm', M += q.k == 'M', s += q.k == 's';
        if (q.k == 'L' && w == "LH" || q.k == 'R' && w == "RH") from = q.t, till = 0;
        if (q.k == '<' && w == "LH" || q.k == '>' && w == "RH") till = q.t;
    }
    bool held = from && (!till || till - from > 1);                // держал и не выпустил сам собой
    if (w == "L") return l + L == 1 && !R && !m && !M;
    if (w == "R") return R == 1 && !l && !L && !m && !M;
    if (w == "m") return m == 1 && !l && !L && !R && !M;
    if (w == "LH") return L == 1 && !l && !R && !m && !M && held;
    if (w == "RH") return R == 1 && !l && !L && !m && !M && held;
    return s > 0 && !l && !L && !R && !m && !M;
}
Check::Count Check::play(const Tuning& t) const {
    Count c;
    for (auto& [_, k] : NAMES) c.got[k] = {0, 0};
    Brain b({SCREEN}, speed, mirror);
    b.tune(t);
    for (auto& p : parts) {
        std::vector<Ev> ev; double shown = 0;
        for (size_t i = p.first; i < p.last; i++) {
            take(ev, b.step(frames[i].Q, frames[i].t, false, frames[i].full || !b.one.mine), frames[i].t);
            if (b.state == "peace") shown += i > p.first ? std::min(.1, frames[i].t - frames[i - 1].t) : 0, c.sign = std::max(c.sign, shown); else shown = 0;
        }
        auto presses = [](const std::vector<Ev>& e) { int n = 0; for (auto& q : e) n += strchr("lLRmM", q.k) != nullptr; return n; };
        if (p.cues.empty()) { c.idle += presses(ev); continue; }
        for (size_t i = 0; i < p.cues.size(); i++) {
            double from = p.cues[i].t, to = i + 1 < p.cues.size() ? p.cues[i + 1].t : 1e18;
            std::vector<Ev> mine;
            for (auto& q : ev) if (from <= q.t && q.t < to) mine.push_back(q);
            bool ok = right_(p.cues[i].want, mine);
            for (auto& [w, k] : NAMES) if (p.cues[i].want == w) c.got[k].first += ok, c.got[k].second++;
            if (!ok) c.wrong += std::max(0, presses(mine) - 1) + (p.cues[i].want == "S" && presses(mine));
        }
    }
    return c;
}
json Check::state() const {
    if (!on) return nullptr;
    json d{{"part", parts.empty() ? "" : parts.back().name}, {"n", frames.size()}};
    int press = 0; bool roll = false;
    for (auto& q : seen) press += strchr("lLRmM", q.k) != nullptr, roll |= q.k == 's';
    d["press"] = press, d["roll"] = roll, d["held"] = live->held(), d["st"] = live->state;
    bool cue = !parts.empty() && !parts.back().cues.empty();
    d["ok"] = cue && right_(parts.back().cues.back().want, seen);
    return d;
}
json Check::end(Tuning& best) {
    best = now;
    if (frames.size() < 60) return {{"ok", false}};
    auto bad = [](const Count& c) { int miss = 0; for (auto& [_, g] : c.got) miss += g.second - g.first; return 2.0 * miss + 2 * c.wrong + 3 * c.idle; };      // лишнее нажатие, когда просто двигал рукой, хуже промаха
    auto price = [](const Tuning& t) { auto k = [](int v) { return v > 1 ? 2.5 : v ? 1.0 : 0.0; }; return .6 * (k(t.left) + k(t.right) + k(t.wheel)); };      // мягче или строже обычного, только если это правда помогает
    Tuning w = now;
    w.hold = 9;                                                    // сколько держать знак, решим отдельно
    double least = 1e9; Tuning pick = w;
    for (int l = -1; l <= 2; l++) for (int r = -1; r <= 2; r++) for (int m = -1; m <= 2; m++) {
        Tuning t{l, r, m, 9};
        double s = bad(play(t)) + price(t);
        if (s < least - 1e-9) least = s, pick = t;
    }
    double sign = play(pick).sign;                                 // дольше, чем этот человек обычно держит знак перед тем, как убрать его или потянуть
    pick.hold = std::clamp(rnd(sign * 1.3, 1), 1.0, 2.2);
    Count a = play(now), b = play(pick);
    if (bad(b) >= bad(a)) pick = now, b = a;
    best = pick;
    auto show = [](const Count& c) { json d; for (auto& [k, g] : c.got) d[k] = {g.first, g.second}; d["idle"] = c.idle; return d; };
    return {{"ok", true}, {"was", show(a)}, {"now", show(b)}, {"set", tuned(best)}, {"old", tuned(now)}, {"sign", rnd(sign, 2)}, {"made", made}};
}
std::string Check::text() const {
    std::string s;
    for (auto& p : parts) {
        json c = json::array();
        for (auto& q : p.cues) c.push_back({std::llround(q.t * 1000), q.want});
        s += line({{"part", p.name}, {"cues", c}}) + "\n";
        for (size_t i = p.first; i < p.last; i++) {
            json H = json::array();
            for (auto& q : frames[i].Q) { json l = json::array(), w = json::array(); for (auto& a : q->points) l.push_back(std::llround(a.x * 1e4)), l.push_back(std::llround(a.y * 1e4)); for (auto& a : q->w) for (double v : {a.x, a.y, a.z}) w.push_back(std::llround(v * 1e4)); H.push_back({{"r", int(q->side > 0)}, {"s", std::llround(q->sure * 100)}, {"l", l}, {"p", w}}); }
            s += line({{"t", std::llround(frames[i].t * 1000)}, {"hands", H}, {"all", int(frames[i].full)}}) + "\n";
        }
    }
    return s;
}

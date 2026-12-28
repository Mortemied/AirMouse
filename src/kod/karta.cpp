// Можно ли считать руку на видеокарте этого компьютера. Проверяет отдельная программа на живых кадрах: сорвётся видеокарта, а мышь продолжит работать.
// Берёт те же кадры на процессоре и на видеокарте и сравнивает точки руки и время. Да, только если точки те же, а время заметно меньше.
// Ещё считает лишние руки, когда ищут двух: выдумывает видеокарта больше процессора, значит, весь кадр на ней не просматриваем (wide).
// Кадры идут по трубе и нигде не сохраняются
#include "prilozhenie.h"
#include "set.h"
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
constexpr double SAME = .03, PINCH = .035, SEEN = .92, FASTER = .8;      // точки в ладонях, просвет щепоти, доля найденных рук, время от процессора
struct One { bool there = false; Hand q; };
double tip(const Hand& q, int k) { return dist(q.l[4], q.l[k]) / q.size; }
json compare(const std::vector<One>& A, const std::vector<One>& B, const std::vector<double>& ta, const std::vector<double>& tb) {
    int a = 0, b = 0, lost = 0, more = 0; std::vector<double> d, r;
    for (size_t i = 0; i < A.size(); i++) {
        a += A[i].there, b += B[i].there, lost += A[i].there && !B[i].there, more += B[i].there && !A[i].there;
        if (!A[i].there || !B[i].there) continue;
        std::vector<double> v;
        for (int k = 0; k < 21; k++) v.push_back(dist(A[i].q.l[k], B[i].q.l[k]));
        d.push_back(median(v) / A[i].q.size), r.push_back(std::max(std::abs(tip(A[i].q, 8) - tip(B[i].q, 8)), std::abs(tip(A[i].q, 12) - tip(B[i].q, 12))));
    }
    json o{{"cpu", rnd(median(ta), 1)}, {"gpu", rnd(median(tb), 1)}, {"gpu95", rnd(percentile(tb, 95), 1)}, {"seen", {a, b}}, {"n", A.size()}};
    if (d.size() < 12) { o["ok"] = false, o["why"] = "рука видна в слишком малом числе кадров", o["again"] = true; return o; }
    double D = rnd(median(d), 4), D9 = rnd(percentile(d, 95), 4), P = rnd(median(r), 4), P9 = rnd(percentile(r, 95), 4);
    o["diff"] = D, o["diff95"] = D9, o["pinch"] = P, o["pinch95"] = P9, o["lost"] = lost, o["more"] = more;
    std::string why = D > SAME || D9 > SAME * 3 || P > PINCH || P9 > PINCH * 3 ? "точки руки другие" : std::max(lost, more) > std::max(2.0, (1 - SEEN) * A.size()) ? "по-другому видит руку" : median(tb) > median(ta) * FASTER ? "не быстрее процессора" : "";
    o["ok"] = why.empty(), o["why"] = why;
    return o;
}
}
int card_main(const std::vector<std::string>& a) {
    win::first(0x4000);
    json out;
    try {
#ifdef _WIN32
        _setmode(_fileno(stdin), _O_BINARY);
#endif
        int n = std::stoi(a.at(0)), h = std::stoi(a.at(1)), w = std::stoi(a.at(2));
        std::vector<cv::Mat> F;
        for (int i = 0; i < n; i++) { cv::Mat m(h, w, CV_8UC3); if (fread(m.data, 1, m.total() * 3, stdin) != m.total() * 3) break; F.push_back(m); }
        for (int i = (int)F.size() - 2; i >= 0; i--) F.push_back(F[i]);      // вперёд и назад: рука движется без скачков
        std::string model = get_file(win::exe().parent_path() / "hand_landmarker.task");
        std::vector<One> P[2]; std::vector<double> T[2]; int extra[2] = {0, 0}; double ms2[2];
        for (int hands : {1, 2}) for (int gpu : {0, 1}) {          // 1: следим за одной, как почти всегда. 2: ищем по всему кадру
            Lens L(model, hands, CONF, gpu); std::vector<double> t;
            for (size_t i = 0; i < F.size(); i++) {
                double t0 = clock_();
                Hands Q = L.look(F[i], nullptr, {}, 1 + i * .033);
                if (i > 3) t.push_back((clock_() - t0) * 1000);
                if (hands == 2) { extra[gpu] += Q.size() > 1; continue; }      // человек показывал одну: остальное выдумано
                auto q = std::max_element(Q.begin(), Q.end(), [](auto& a, auto& b) { return a->size < b->size; });
                P[gpu].push_back(q == Q.end() ? One{} : One{true, **q});
            }
            if (hands == 1) T[gpu] = t; else ms2[gpu] = rnd(median(t), 1);
        }
        out = compare(P[0], P[1], T[0], T[1]);
        out["extra"] = {extra[0], extra[1]}, out["wide"] = out["ok"] == true && extra[1] <= extra[0], out["ms2"] = {ms2[0], ms2[1]};      // кадров с лишней рукой: процессор, видеокарта
    } catch (std::exception& e) { out = {{"ok", false}, {"why", std::string(e.what()).substr(0, 200)}}; }
    std::cout << "\n" << line(out) << "\n" << std::flush;
    std::_Exit(0);
}
void card_ask(std::vector<cv::Mat> F, std::function<void(json)> done) {
    std::thread([F = std::move(F), done]() mutable {
        json out{{"ok", false}, {"why", "проверка не запустилась"}};
        try {
            Program p({u8(win::exe()), "--videokarta", std::to_string(F.size()), std::to_string(F[0].rows), std::to_string(F[0].cols)}, true);
            std::string all, s;
            std::atomic<bool> over{false};
            std::thread kill([&] { for (double t = clock_(); !over && clock_() - t < 90;) nap_ms(100); if (!over) p.kill(); });
            std::thread read([&] { while (p.read(s)) all += s; });
            for (auto& f : F) { cv::Mat m = f.isContinuous() ? f : f.clone(); if (!p.write(m.data, m.total() * 3)) break; }
            F.clear(), p.close_input();
            read.join(), over = true, kill.join();
            p.wait(5);
            out["why"] = "программа проверки закрылась сама, код " + std::to_string(p.code());
            std::stringstream t(all); std::string l;
            while (std::getline(t, l)) if (!l.empty() && l[0] == '{') if (json d = json::parse(l, nullptr, false); d.is_object()) out = d;
        } catch (std::exception& e) { out["why"] = e.what(); }
        done(out);
    }).detach();
}

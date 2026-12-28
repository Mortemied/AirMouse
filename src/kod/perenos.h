// Когда взгляд переставляет курсор и журнал этих переносов. Перенос perenos.py и zhurnal.py.
// Взгляд умеет только одно: один раз переставить. Нажимать, отпускать и листать он не может.
#pragma once
#include "kursor.h"
#include "vzglyad.h"
#include <mutex>

struct Looking { double x, y, long_, spread, at, err; };
class Leap {
public:
    std::string way = "A", why; Grid grid = GRID;
    double far = 0, own = 0, hold = .16; int count = 0;            // own: дальность, которую выбрал человек, 0: решаем сами; hold: сколько держать палец
    static constexpr double UNSURE = .16;
    void reset();
    std::optional<P2> step(Brain& b, const Track* m, double t, const std::optional<Looking>& look, const Box& box, double rest);
private:
    struct At { double t, x, y; };
    std::deque<At> path;
    std::optional<P2> calm, dir; std::optional<double> gone, held, finger, free;
    bool spent = true, used = false; double last = -9, fast = 0, quiet = -9, seen = -9;
    std::optional<P2> to(const Brain& b, const Looking& look, const Box& box, double far) const;
    std::optional<P2> sign(const Hand& q, double t, std::optional<P2> at);
    P2 jump(P2 at, double t);
    double way_far() const;
    void ease(Brain& b, double t, double v = 0, P2 way = {});
};

class Journal {                                                    // каждый перенос курсора и каждый непропущенный щелчок, и что человек сделал за три секунды после
public:
    std::map<std::string, int> count{{"leap", 0}, {"leap_bad", 0}, {"ban", 0}, {"ban_bad", 0}};
    Journal(const fs::path& home, const fs::path& out);
    void add(const std::string& kind, double t, double w, json more);
    void click(double t, P2 at, const json& learned);
    void step(double t, P2 at, P2 hand, double ease, bool inside);
    void save();
    void close();
    void copy();
    json state() const { return {{"leap", count.at("leap")}, {"leap_bad", count.at("leap_bad")}, {"ban", count.at("ban")}, {"ban_bad", count.at("ban_bad")}}; }
    std::vector<std::string> lines;
private:
    struct Event { json e; double t, until; };
    fs::path home, out; std::vector<Event> open; std::string name; double last = 0;
    std::mutex lock;
    void old(double t);
    void shut(size_t i);
    void write(json e);
};

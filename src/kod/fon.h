// Сдвинулась камера или человек. Смотрим на неподвижный фон за человеком: если уехал он, значит, двинули камеру. Перенос fon.py.
// Картинка никуда не пишется: в калибровке хранятся только приметы углов комнаты, числами
#pragma once
#include "obshee.h"
#include "ruka.h"
#include <opencv2/core.hpp>

namespace fon {
constexpr double MOVED = .03;                                      // фон уехал на такую долю высоты кадра: камеру сдвинули
struct Marks { std::vector<cv::Point2f> p; cv::Mat d; };           // места в долях высоты кадра от середины и описания
using MarksP = std::shared_ptr<const Marks>;
struct Move { double x = 0, y = 0, k = 1, turn = 0; int n = 0; };  // вправо, вниз, во сколько раз крупнее, поворот в градусах, сколько примет сошлось
struct Head { double x, y, s; };
MarksP look(const cv::Mat& f, const std::optional<Head>& face, const std::vector<std::array<double, 4>>& hands);
std::optional<Move> shift(const MarksP& a, const MarksP& b);
std::optional<Move> chain(const std::optional<Move>& a, const std::optional<Move>& b);
double apart(const Move& a, const Move& b);
double far_(const Move& q);
json dump(const MarksP& a);
MarksP load(const json& d);
}

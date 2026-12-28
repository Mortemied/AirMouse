// Распознавание MediaPipe 1.5.0: та же библиотека и те же модели, что были в программе на Python, только зовём её напрямую
#pragma once
#include "ruka.h"
#include "vzglyad.h"
#include <opencv2/core.hpp>

std::string engine_open(const fs::path& dir);                      // находит и загружает библиотеку. Пусто: получилось, иначе что не так
constexpr const char* ENGINE = "1.5.0";
struct Conf { float find = .6f, there = .5f, track = .5f; };

class Lens {                                                       // распознаватель на n рук
public:
    Lens(const std::string& model, int n, Conf conf, bool gpu);    // бросает std::runtime_error
    ~Lens();
    Lens(const Lens&) = delete;
    Hands look(const cv::Mat& rgb, const Part* part, const std::vector<Spot>& holes, double t);
private:
    void* h = nullptr; long long last = 0; cv::Mat copy;
};

class Finder {                                                     // лицо: кусок вокруг него вырезаем сами, а если потеряли, ищем по частям кадра
public:
    explicit Finder(const std::string& model);
    ~Finder();
    Finder(const Finder&) = delete;
    std::optional<Raw> look(const cv::Mat& bgr, double ms);
    std::optional<cv::Rect> box;
private:
    void* h = nullptr; long long last = 0; int miss = 0, k = 0;
    cv::Rect piece(int w, int h) const;
};
cv::Mat light(const cv::Mat& f, double lum);                       // темно: высветляем, иначе теряются пальцы
double mean(const cv::Mat& f, int step);                           // средняя яркость по редким точкам
bool covered(const Face& f, const Hands& Q);                       // закрывает ли рука глаза: распознавание тогда выдумывает зрачки

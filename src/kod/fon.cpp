#include "fon.h"
#include <opencv2/features.hpp>
#include <opencv2/geometry.hpp>
#include <opencv2/imgproc.hpp>

namespace fon {
namespace { constexpr int WIDE = 640, MANY = 14; constexpr double SHARE = .4; int whole(double v) { return (int)std::nearbyint(v); } }
MarksP look(const cv::Mat& f, const std::optional<Head>& face, const std::vector<std::array<double, 4>>& hands) {
    cv::Mat g, small;
    cv::resize(f, small, {WIDE, whole(f.rows * double(WIDE) / f.cols)}, 0, 0, cv::INTER_AREA);
    cv::cvtColor(small, g, cv::COLOR_BGR2GRAY);
    int H = g.rows, W = g.cols;
    cv::Mat mask(H, W, CV_8U, cv::Scalar(255));
    if (face) {                                                    // человека из фона вырезаем
        double x = W / 2.0 + face->x * H, y = H / 2.0 + face->y * H, s = face->s * H;
        cv::ellipse(mask, {whole(x), whole(y)}, {whole(1.9 * s), whole(2.4 * s)}, 0, 0, 360, 0, -1);
        std::vector<cv::Point> body{{whole(x - 1.5 * s), whole(y + s)}, {whole(x + 1.5 * s), whole(y + s)}, {whole(x + 4.5 * s), H}, {whole(x - 4.5 * s), H}};
        cv::fillPoly(mask, std::vector<std::vector<cv::Point>>{body}, 0);
    }
    for (auto& [a, b, c, d] : hands) cv::rectangle(mask, cv::Point(whole((a - .03) * W), whole((b - .05) * H)), cv::Point(whole((c + .03) * W), whole((d + .05) * H)), 0, -1);
    std::vector<cv::KeyPoint> p;
    auto out = std::make_shared<Marks>();
    cv::ORB::create(500, 1.2f, 8, 31, 0, 2, cv::ORB::HARRIS_SCORE, 31, 12)->detectAndCompute(g, mask, p, out->d);
    if (out->d.empty() || (int)p.size() < MANY) return nullptr;
    for (auto& q : p) out->p.push_back({float(q.pt.x / float(H) - double(W) / H / 2), float(q.pt.y / float(H) - .5)});
    return out;
}
std::optional<Move> shift(const MarksP& a, const MarksP& b) {
    if (!a || !b) return {};
    std::vector<cv::DMatch> m;
    cv::BFMatcher(cv::NORM_HAMMING, true).match(a->d, b->d, m);
    std::vector<cv::Point2f> P, Q;
    for (auto& q : m) if (q.distance < 60) P.push_back(a->p[q.queryIdx]), Q.push_back(b->p[q.trainIdx]);
    if ((int)P.size() < MANY) return {};
    cv::Mat ok, T = cv::estimateAffinePartial2D(P, Q, ok, cv::RANSAC, .008, 2000);
    int n = T.empty() ? 0 : cv::countNonZero(ok);
    if (!n || n < std::max<double>(MANY, SHARE * P.size())) return {};
    auto t = [&](int i, int j) { return T.at<double>(i, j); };
    return Move{t(0, 2), t(1, 2), std::hypot(t(0, 0), t(1, 0)), std::atan2(t(1, 0), t(0, 0)) * 180 / PI, n};
}
std::optional<Move> chain(const std::optional<Move>& a, const std::optional<Move>& b) {      // сначала фон переехал на a, потом на b: сколько всего
    if (!a || !b) return {};
    double r = b->turn * PI / 180, c = b->k * std::cos(r), s = b->k * std::sin(r);
    return Move{c * a->x - s * a->y + b->x, s * a->x + c * a->y + b->y, a->k * b->k, a->turn + b->turn, std::min(a->n, b->n)};
}
double apart(const Move& a, const Move& b) { return std::hypot(a.x - b.x, a.y - b.y) + std::abs(std::log(std::max(.2, a.k) / std::max(.2, b.k))) * .5 + std::abs((a.turn - b.turn) * PI / 180) * .3; }
double far_(const Move& q) { return apart(q, {}); }
json dump(const MarksP& a) {
    if (!a) return nullptr;
    json p = json::array();
    for (auto& q : a->p) p.push_back((long long)std::nearbyint(q.x * 1e4)), p.push_back((long long)std::nearbyint(q.y * 1e4));
    return {{"p", p}, {"d", b64(std::string((const char*)a->d.data, a->d.total() * a->d.elemSize()))}};
}
MarksP load(const json& d) {
    if (d.is_null() || d.empty()) return nullptr;
    auto out = std::make_shared<Marks>();
    auto p = d.at("p").get<std::vector<double>>();
    for (size_t i = 0; i + 1 < p.size(); i += 2) out->p.push_back({float(p[i] / 1e4), float(p[i + 1] / 1e4)});
    std::string s = unb64(d.at("d"));
    if (s.size() != out->p.size() * 32 || s.empty()) throw std::runtime_error("приметы фона испорчены");
    out->d = cv::Mat((int)out->p.size(), 32, CV_8U, s.data()).clone();
    return out;
}
}

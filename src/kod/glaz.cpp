#include "glaz.h"
#include <atomic>
#include <opencv2/imgproc.hpp>

namespace {
constexpr int W = 64, H = 32, CELL = 8, BINS = 9, BLOCK = 4 * BINS;      // клетки по 8 точек, квадраты по 2×2 клетки через одну клетку: 7×3 квадрата
struct Tables {
    float root[256], w[16][16][4]; int ax[W][2], ay[H][2];
    Tables() {
        for (int i = 0; i < 256; i++) root[i] = std::sqrt(float(i));
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {      // точка делится между четырьмя клетками квадрата, к краям квадрата её вес падает
            double g = std::exp(-((x - 8.) * (x - 8.) + (y - 8.) * (y - 8.)) / 32), cx = (x + .5) / CELL - .5, cy = (y + .5) / CELL - .5;
            for (int c = 0; c < 4; c++) { double a = std::max(0., 1 - std::abs(cx - c / 2)), b = std::max(0., 1 - std::abs(cy - c % 2)); w[y][x][c] = float(g * a * b); }
        }
        auto edge = [](int i, int n) { return i < 0 ? 1 : i >= n ? n - 2 : i; };
        for (int x = 0; x < W; x++) ax[x][0] = edge(x - 1, W), ax[x][1] = edge(x + 1, W);
        for (int y = 0; y < H; y++) ay[y][0] = edge(y - 1, H), ay[y][1] = edge(y + 1, H);
    }
};
const Tables T;
}

cv::Mat eyelet(const cv::Mat& f, P2 a, P2 b, bool& cut, Jolt j) {
    double dx = b.x - a.x, dy = b.y - a.y, k = 48 / std::max(1e-6, std::hypot(dx, dy)); P2 c{(a.x + b.x) / 2, (a.y + b.y) / 2};
    double u = dx * k * k / 48, v = dy * k * k / 48;               // поворот вместе с размером
    double C = j.size * std::cos(j.turn), D = j.size * std::sin(j.turn), p = u * C - v * D, q = u * D + v * C;
    double m[6] = {p, q, 48 + j.x - p * c.x - q * c.y, -q, p, 32 + j.y + q * c.x - p * c.y};
    cv::Mat A(2, 3, CV_64F, m), out, g;
    int out_ = 0, all = 0;                                         // сколько вырезки с запасом лежит за краем кадра
    double ux = dx * k / 48 / k, uy = dy * k / 48 / k;             // шаг в одну точку вырезки, в точках кадра
    for (int y = -28; y <= 20; y += 4) for (int x = -36; x <= 36; x += 4) { double px = c.x + x * ux - y * uy, py = c.y + x * uy + y * ux; all++, out_ += px < 0 || py < 0 || px > f.cols - 1 || py > f.rows - 1; }
    cut = out_ > .02 * all;
    cv::warpAffine(f, out, A, {96, 64}, cv::INTER_CUBIC);
    cv::cvtColor(out, g, cv::COLOR_BGR2GRAY);
    return g;
}
void describe(const cv::Mat& eye, double* edges, double* light) {
    cv::Mat s, g, q;
    cv::GaussianBlur(eye, s, {0, 0}, 1);
    s = s({16, 16, W, H});
    cv::normalize(s, g, 0, 255, cv::NORM_MINMAX);
    static thread_local float mag[H][W][2]; static thread_local int bin[H][W][2];
    for (int y = 0; y < H; y++) {
        auto r = g.ptr<uint8_t>(y), u = g.ptr<uint8_t>(T.ay[y][0]), d = g.ptr<uint8_t>(T.ay[y][1]);
        for (int x = 0; x < W; x++) {
            float gx = T.root[r[T.ax[x][1]]] - T.root[r[T.ax[x][0]]], gy = T.root[d[x]] - T.root[u[x]], m = std::hypot(gx, gy);
            double t = std::atan2(gy, gx); if (t < 0) t += 2 * CV_PI;
            t = t * BINS / CV_PI - .5;
            int i = (int)std::floor(t); float part = float(t - i);
            i = (i % BINS + BINS) % BINS;
            bin[y][x][0] = i, bin[y][x][1] = (i + 1) % BINS, mag[y][x][0] = m * (1 - part), mag[y][x][1] = m * part;
        }
    }
    int k = 0;
    for (int bx = 0; bx < 7; bx++) for (int by = 0; by < 3; by++, k += BLOCK) {
        float h[BLOCK] = {};
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
            int Y = by * CELL + y, X = bx * CELL + x;
            for (int c = 0; c < 4; c++) if (float w = T.w[y][x][c]) h[c * BINS + bin[Y][X][0]] += w * mag[Y][X][0], h[c * BINS + bin[Y][X][1]] += w * mag[Y][X][1];
        }
        float sum = 0;
        for (float v : h) sum += v * v;
        float n = 1 / (std::sqrt(sum) + BLOCK * .1f);
        sum = 0;
        for (float& v : h) v = std::min(v * n, .2f), sum += v * v;
        n = 1 / (std::sqrt(sum) + 1e-3f);
        for (int i = 0; i < BLOCK; i++) edges[k + i] = h[i] * n;
    }
    cv::Scalar m, d;
    cv::meanStdDev(s, m, d);
    s.convertTo(q, CV_32F, 1 / (d[0] + 5), -m[0] / (d[0] + 5));
    cv::Mat z;
    cv::resize(q, z, {32, 16}, 0, 0, cv::INTER_AREA);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) light[32 * y + x] = z.at<float>(y, x);
}
Eyelets eyelets(const cv::Mat& f, const std::vector<P3>& P) {
    static const int A[2] = {33, 362}, B[2] = {133, 263};
    static const Jolt J[WAYS] = {{1.5}, {0, 1.5}, {0, 0, 1.06}, {0, 0, 1, 4 * CV_PI / 180}};
    static std::atomic<unsigned> turn;
    int way = turn++ % WAYS;
    Eyelets out; out.v.resize(SIGHT + JOLT); out.v[SIGHT] = way;
    for (int k : {0, 1}) {
        auto at = [&](int i) { return P2{P[i].x * f.rows + f.cols / 2.0, P[i].y * f.rows + f.rows / 2.0}; };
        bool cut = false;
        cv::Mat e = eyelet(f, at(A[k]), at(B[k]), cut);
        auto put = [&](const cv::Mat& e, double* v) { describe(e, v + k * EDGES, v + 2 * EDGES + k * LIGHT); };
        put(e, out.v.data());
        out.cut |= cut;
        auto& j = J[way];
        put(eyelet(f, at(A[k]), at(B[k]), cut, j), out.v.data() + SIGHT + 1);
        put(eyelet(f, at(A[k]), at(B[k]), cut, {-j.x, -j.y, 2 - j.size, -j.turn}), out.v.data() + 2 * SIGHT + 1);
    }
    return out;
}

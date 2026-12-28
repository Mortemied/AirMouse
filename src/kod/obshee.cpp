#include "obshee.h"
#include <ctime>
#include <fstream>
#include <mutex>
#include <sstream>
#include <zlib.h>

double clock_() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double rnd(double v, int n) {
    if (!std::isfinite(v)) return v;
    char b[400];
    snprintf(b, sizeof b, "%.*f", n, v);
    double r = strtod(b, nullptr);
    return r ? r : 0;
}
double median(std::vector<double> v) {
    if (v.empty()) return 0;
    size_t n = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + n, v.end());
    if (v.size() % 2) return v[n];
    return (v[n] + *std::max_element(v.begin(), v.begin() + n)) / 2;
}
double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    double x = p / 100 * (v.size() - 1);
    size_t i = (size_t)x;
    return i + 1 < v.size() ? v[i] + (v[i + 1] - v[i]) * (x - i) : v.back();
}
std::string stamp(const char* form, double back) {
    time_t t = time(nullptr) - (time_t)back;
    char b[80]; tm q{};
#ifdef _WIN32
    localtime_s(&q, &t);
#else
    localtime_r(&t, &q);
#endif
    strftime(b, sizeof b, form, &q);
    return b;
}
std::string line(const json& d) { return d.dump(-1, ' ', false, json::error_handler_t::replace); }
std::string u8(const fs::path& p) { auto s = p.u8string(); return {s.begin(), s.end()}; }
fs::path path8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
static FILE* journal = nullptr;
void log_to(const fs::path& f) {                                   // прошлый журнал остаётся рядом
    std::error_code e;
    fs::create_directories(f.parent_path(), e);
    fs::path old = f; old += ".old";
    if (fs::exists(f, e)) fs::rename(f, old, e);
#ifdef _WIN32
    journal = _wfopen(f.c_str(), L"ab");                          // не переименовался: его пишет уже открытая программа, дописываем, а не стираем
#else
    journal = fopen(f.c_str(), "wb");
#endif
}
void say(const std::string& s) {
    static std::mutex m;
    std::lock_guard g(m);
    std::string t = stamp("%H:%M:%S ") + s + "\n";
    fputs(t.c_str(), stdout), fflush(stdout);
    if (journal) fputs(t.c_str(), journal), fflush(journal);
}
std::string word_name(const std::string& s) {
    std::vector<std::string> out; bool gap = false;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; unsigned cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n && i + k < s.size(); k++) cp = cp << 6 | (s[i + k] & 0x3F);
        bool word = cp < 0x80 ? isalnum(c) || c == '_' : cp >= 0xC0 ? cp != 0xD7 && cp != 0xF7 && !(cp >= 0x2000 && cp < 0x2C00) && !(cp >= 0x3000 && cp < 0x3040) : cp == 0xAA || cp == 0xB5 || cp == 0xBA || cp == 0xB2 || cp == 0xB3 || cp == 0xB9 || (cp >= 0xBC && cp <= 0xBE);
        if (word) { if (gap && !out.empty()) out.push_back("-"); gap = false, out.push_back(s.substr(i, n)); } else gap = true;
        i += n;
    }
    std::string r;
    for (size_t i = 0; i < out.size() && i < 60; i++) r += out[i];
    return r;
}
bool move_file(const fs::path& from, const fs::path& to, int tries) {
    std::error_code e;
    for (int k = 1; ; k++) { fs::rename(from, to, e); if (!e || k >= tries) return !e; nap_ms(25 * k); }
}
bool put_file(const fs::path& f, const std::string& text) {
    std::error_code e;
    fs::create_directories(f.parent_path(), e);
    fs::path tmp = f;
    tmp += ".new";
    { std::ofstream o(tmp, std::ios::binary); o << text; if (!o.flush()) return false; }
    if (move_file(tmp, f)) return true;
    fs::remove(tmp, e);
    return false;
}
std::string get_file(const fs::path& f) { std::ifstream i(f, std::ios::binary); std::stringstream s; s << i.rdbuf(); return s.str(); }
std::string gz(const std::string& text) {
    z_stream z{};
    deflateInit2(&z, 9, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY);
    std::string out(deflateBound(&z, text.size()) + 64, 0);
    z.next_in = (Bytef*)text.data(), z.avail_in = (uInt)text.size(), z.next_out = (Bytef*)out.data(), z.avail_out = (uInt)out.size();
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
}
bool ungz(const fs::path& f, const fs::path& to) {                 // большой файл: по кускам, прямо на диск. Не сошлась контрольная сумма: ложь
    std::ifstream in(f, std::ios::binary); std::ofstream out(to, std::ios::binary | std::ios::trunc);
    if (!in || !out) return false;
    std::vector<char> a(1 << 18), b(1 << 20); z_stream z{}; int r = Z_OK;
    if (inflateInit2(&z, 31) != Z_OK) return false;
    while (r == Z_OK) {
        if (!z.avail_in) { in.read(a.data(), a.size()); z.next_in = (Bytef*)a.data(), z.avail_in = (uInt)in.gcount(); if (!z.avail_in) break; }
        z.next_out = (Bytef*)b.data(), z.avail_out = (uInt)b.size(), r = inflate(&z, Z_NO_FLUSH);
        out.write(b.data(), b.size() - z.avail_out);
    }
    inflateEnd(&z), out.close();
    return r == Z_STREAM_END && out;
}
std::string ungz(const fs::path& f) {
    std::string in = get_file(f), out;
    z_stream z{};
    inflateInit2(&z, 31);
    z.next_in = (Bytef*)in.data(), z.avail_in = (uInt)in.size();
    char b[1 << 16]; int r = Z_OK;
    while (r == Z_OK) z.next_out = (Bytef*)b, z.avail_out = sizeof b, r = inflate(&z, Z_NO_FLUSH), out.append(b, sizeof b - z.avail_out);
    inflateEnd(&z);
    return out;
}
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i += 3) {
        unsigned v = 0;
        for (size_t j = 0; j < 3; j++) v = v << 8 | (i + j < s.size() ? (unsigned char)s[i + j] : 0);
        for (size_t j = 0; j < 4; j++) o += j <= std::min<size_t>(3, s.size() - i) ? B64[v >> (18 - 6 * j) & 63] : '=';
    }
    return o;
}
std::string unb64(const std::string& s) {
    std::string o; unsigned v = 0; int n = 0;
    for (char c : s) { auto p = c ? strchr(B64, c) : nullptr; if (!p) continue; v = v << 6 | unsigned(p - B64), n += 6; if (n >= 8) n -= 8, o += char(v >> n & 255); }
    return o;
}
std::string md5(const std::string& s) {
    static const int R[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    std::string m = s + '\x80';
    while (m.size() % 64 != 56) m += '\0';
    uint64_t bits = s.size() * 8;
    m.append((char*)&bits, 8);
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3];
        memcpy(w, m.data() + o, 64);
        for (int i = 0; i < 64; i++) {
            uint32_t f; int g;
            if (i < 16) f = (b & c) | (~b & d), g = i; else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) % 16; else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) % 16; else f = c ^ (b | ~d), g = 7 * i % 16;
            f += a + (uint32_t)(int64_t)std::floor(std::abs(std::sin(i + 1.0)) * 4294967296.0) + w[g];
            a = d, d = c, c = b;
            int r = R[i / 16][i % 4];
            b += f << r | f >> (32 - r);
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d;
    }
    std::string out;
    char t[3];
    for (int i = 0; i < 16; i++) snprintf(t, 3, "%02x", ((unsigned char*)h)[i]), out += t;
    return out;
}

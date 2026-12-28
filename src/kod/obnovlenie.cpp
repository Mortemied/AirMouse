#include "obnovlenie.h"
#include "prilozhenie.h"
#include "set.h"
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#undef near
#undef far
#endif

namespace {
constexpr const char *HOME = "https://raw.githubusercontent.com/Mortemied/AirMouse", *EXE = "AirMouse.exe", *NEXT = "novaya.txt", *PAST = "prezhnyaya.txt", *TRIED = "proba.txt", *WORKS = "rabotaet.txt";
constexpr long long BIG = 95ll << 20, TOTAL = 700ll << 20;
struct Fail { const char* why; };                                  // offline, none, spoiled, text, space, rights, other
std::string root() { static const std::regex R(R"(http://127\.0\.0\.1:\d{1,5})"); auto e = win::env("RUKA_OBNOVLENIE"); return std::regex_match(e, R) ? e : HOME; }      // для проверок: только этот же компьютер

class Sha {
public:
    void add(const char* p, size_t n) { size += n; while (n) { size_t k = std::min(n, 64 - have); memcpy(b + have, p, k), have += k, p += k, n -= k; if (have == 64) turn(), have = 0; } }
    std::string end() {
        uint64_t bits = size * 8; char z = char(0x80); add(&z, 1); z = 0;
        while (have != 56) add(&z, 1);
        for (int i = 7; i >= 0; i--) { z = char(bits >> 8 * i); add(&z, 1); }
        std::string s; char t[9];
        for (uint32_t v : h) snprintf(t, 9, "%08x", v), s += t;
        return s;
    }
private:
    uint32_t h[8]{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; unsigned char b[64]; size_t have = 0; uint64_t size = 0;
    void turn() {
        static const uint32_t K[64] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        auto r = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
        uint32_t w[64], a[8];
        for (int i = 0; i < 16; i++) w[i] = uint32_t(b[4 * i]) << 24 | uint32_t(b[4 * i + 1]) << 16 | uint32_t(b[4 * i + 2]) << 8 | b[4 * i + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(a, h, sizeof a);
        for (int i = 0; i < 64; i++) {
            uint32_t x = a[7] + (r(a[4], 6) ^ r(a[4], 11) ^ r(a[4], 25)) + (a[4] & a[5] ^ ~a[4] & a[6]) + K[i] + w[i], y = (r(a[0], 2) ^ r(a[0], 13) ^ r(a[0], 22)) + (a[0] & a[1] ^ a[0] & a[2] ^ a[1] & a[2]);
            memmove(a + 1, a, 28), a[4] += x, a[0] = x + y;
        }
        for (int i = 0; i < 8; i++) h[i] += a[i];
    }
};
std::string sha_file(const fs::path& f) { std::ifstream i(f, std::ios::binary); if (!i) return ""; Sha s; std::vector<char> b(1 << 18); while (i.read(b.data(), b.size()), i.gcount() > 0) s.add(b.data(), i.gcount()); return s.end(); }

// Единственное место, где программа ходит в интернет (библиотеке распознавания он закрыт, см. raspoznavanie.cpp). take получает куски и может остановить, вернув false
void download(const std::string& url, const std::function<bool(const char*, size_t)>& take) {
#ifdef _WIN32
    struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() const { return h; } };
    std::wstring u = path8(url).wstring(); URL_COMPONENTS c{}; wchar_t host[300], path[2100];
    c.dwStructSize = sizeof c, c.lpszHostName = host, c.dwHostNameLength = 300, c.lpszUrlPath = path, c.dwUrlPathLength = 2100;
    if (!WinHttpCrackUrl(u.c_str(), 0, 0, &c)) throw Fail{"other"};
    H s{WinHttpOpen(L"AirMouse", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!s) s.h = WinHttpOpen(L"AirMouse", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) throw Fail{"offline"};
    WinHttpSetTimeouts(s, 10000, 10000, 20000, 20000);
    H k{WinHttpConnect(s, host, c.nPort, 0)}; if (!k) throw Fail{"offline"};
    H r{WinHttpOpenRequest(k, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)}; if (!r) throw Fail{"offline"};
    if (!WinHttpSendRequest(r, L"Cache-Control: no-cache\r\n", -1, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r, nullptr)) throw Fail{"offline"};
    DWORD code = 0, n = sizeof code;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
    if (code != 200) throw Fail{code == 404 ? "none" : "offline"};
    std::vector<char> b(1 << 16);
    while (true) { if (!WinHttpReadData(r, b.data(), (DWORD)b.size(), &n)) throw Fail{"offline"}; if (!n) return; if (!take(b.data(), n)) throw Fail{"spoiled"}; }
#else
    Program p({"curl", "-sfL", "--max-time", "600", url}); std::string s;      // проверки на Linux
    while (p.read(s)) if (!take(s.data(), s.size())) { p.kill(); throw Fail{"spoiled"}; }
    p.wait(5);
    if (p.code()) throw Fail{p.code() == 22 ? "none" : "offline"};
#endif
}
std::string web(const std::string& p) { std::string o; char t[4]; for (unsigned char c : p) if (isalnum(c) || strchr("-_.~/", c)) o += c; else snprintf(t, 4, "%%%02X", c), o += t; return o; }
std::vector<int> numbers(const std::string& s) { std::vector<int> v; std::stringstream t(s); std::string q; while (std::getline(t, q, '.')) v.push_back(atoi(q.c_str())); while (!v.empty() && !v.back()) v.pop_back(); return v; }
std::string row(const fs::path& f, int k) { std::stringstream t(get_file(f)); std::string s; while (k-- >= 0) if (!std::getline(t, s)) return ""; return s; }
std::string plain_name(const fs::path& f) { std::string s = row(f, 0); while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); return good_path(s) && s.find('/') == s.npos ? s : ""; }
void write(const fs::path& f, const std::string& s) { if (!put_file(f, s)) throw Fail{"rights"}; }
}

std::string sha256(const std::string& s) { Sha h; h.add(s.data(), s.size()); return h.end(); }
bool newer(const std::string& a, const std::string& b) { return numbers(a) > numbers(b); }
bool good_path(const std::string& p) {
    if (p.empty() || p.size() > 200 || p[0] == '/' || p.back() == '/') return false;
    for (unsigned char c : p) if (c < 32 || strchr("\\:*?\"<>|", c)) return false;
    static const std::regex bad(R"((con|prn|aux|nul|com[0-9]|lpt[0-9])(\..*)?)", std::regex::icase);
    std::stringstream t(p); std::string q; bool first = true;
    while (std::getline(t, q, '/')) {
        if (q.empty() || q.back() == '.' || q.back() == ' ' || std::regex_match(q, bad)) return false;      // сюда попадают и «.», и «..»
        std::string low = q; for (auto& c : low) c = (char)tolower((unsigned char)c);
        if (first && (low == "dannye" || low == "oshibki" || low == NEXT || low == PAST || low == TRIED || low == WORKS)) return false;      // личное и служебное обновление не трогает
        first = false;
    }
    return true;
}

Update::Update(const fs::path& h) : here(h) {}
Update::~Update() { stop = true; if (body.joinable()) body.detach(); }
void Update::set(const std::string& s, const std::string& w) { std::lock_guard g(m); st = s, why = w; }
json Update::state() {
    std::error_code e; std::lock_guard g(m); std::string p = plain_name(here / PAST);
    return {{"rel", RELEASE}, {"st", st}, {"why", why}, {"new", found.is_object() ? found["version"] : json()}, {"date", found.is_object() ? found.value("date", json()) : json()}, {"notes", found.is_object() ? found.value("notes", json()) : json()}, {"got", got.load()}, {"all", all}, {"past", !p.empty() && fs::exists(here.parent_path() / path8(p) / EXE, e)}};
}
void Update::begin(std::function<std::string()> f) {         // f возвращает, чем кончилось
    std::lock_guard g(one);                                        // два запроса сразу: поток мог закончить раньше, чем мы его сюда положили
    if (busy.exchange(true)) return;
    if (body.joinable()) body.join();
    body = std::thread([this, f] {
        std::string s = "fail", w;
        try { s = f(); }
        catch (Fail& e) { say(std::string("Обновление: ") + e.why); w = e.why; if (w == "none") s = w; }
        catch (std::exception& e) { say(std::string("Обновление: ") + e.what()); w = "other"; }
        busy = false, set(s, w);                                   // в таком порядке: увидел итог, и кнопку уже можно жать снова
    });
}
json Update::ask() {
    std::string s;
    download(root() + "/main/latest.json", [&](const char* p, size_t n) { s.append(p, n); return s.size() < 2 << 20 && !stop; });
    json d = json::parse(s, nullptr, false); static const std::regex V(R"(\d{1,5}(\.\d{1,5}){0,3})"), R(R"([0-9A-Za-z][0-9A-Za-z._-]{0,99})"), H("[0-9a-fA-F]{64}"); long long sum = 0; std::set<std::string> seen; bool exe = false;
    auto text = [](const json& o, const char* k, const std::regex& r) { return o.is_object() && o.contains(k) && o[k].is_string() && std::regex_match(o[k].get<std::string>(), r); };
    if (!text(d, "version", V) || !text(d, "ref", R) || !d.contains("files") || !d["files"].is_array() || d["files"].empty() || d["files"].size() > 1000) throw Fail{"text"};
    for (auto& f : d["files"]) {
        if (!text(f, "sha256", H) || !f.contains("path") || !f["path"].is_string() || !f.contains("size") || !f["size"].is_number_integer()) throw Fail{"text"};
        std::string p = f["path"], low = p; long long n = f["size"]; for (auto& c : low) c = (char)tolower((unsigned char)c);
        if (!good_path(p) || n < 0 || n > BIG || (sum += n) > TOTAL || !seen.insert(low).second) throw Fail{"text"};
        exe |= p == EXE;
    }
    if (!exe) throw Fail{"text"};
    std::lock_guard g(m);
    all = sum, found = d;
    return d;
}
void Update::check() { begin([this]() -> std::string { set("check"); json d = ask(); return newer(d["version"], RELEASE) ? "found" : "latest"; }); }
void Update::get() { begin([this]() -> std::string { got = 0, set("load"); json d = ask(); if (!newer(d["version"], RELEASE)) return "latest"; load(d); return "ready"; }); }
void Update::load(const json& d) {
    std::error_code e; fs::path up = here.parent_path(); std::string name = "AirMouse-" + d["version"].get<std::string>(), wide = name;
    for (int k = 2; fs::exists(up / path8(wide), e) || fs::equivalent(up / path8(wide), here, e); k++) wide = name + "-" + std::to_string(k);      // чужую папку не трогаем
    fs::path part = up / path8(name + ".skachivaetsya"), to = up / path8(wide);
    fs::remove_all(part, e);
    for (int k = 2; fs::exists(part, e) && k < 50; k++) part = up / path8(name + "-" + std::to_string(k) + ".skachivaetsya"), fs::remove_all(part, e);      // остаток прошлой попытки держит OneDrive или антивирус: качаем в соседнюю
    if (!fs::create_directories(part, e)) throw Fail{"rights"};
    try {
        long long left = 0; for (auto& f : d["files"]) left += f["size"].get<long long>();
        if (auto s = fs::space(up, e); !e && (long long)s.available < left + (200ll << 20)) throw Fail{"space"};
        for (auto& f : d["files"]) {
            std::string p = f["path"], sum = f["sha256"]; long long size = f["size"], n = 0; fs::path out = part / path8(p), old = here / path8(p); for (auto& c : sum) c = (char)tolower((unsigned char)c);
            if (stop) throw Fail{"other"};
            fs::create_directories(out.parent_path(), e);
            if (fs::is_regular_file(old, e) && (long long)fs::file_size(old, e) == size && sha_file(old) == sum) {      // такой файл уже есть: берём свой
                if (!fs::copy_file(old, out, e)) throw Fail{"rights"};
                got += size;
            } else {
                std::ofstream o(out, std::ios::binary); if (!o) throw Fail{"rights"};
                download(root() + "/" + d["ref"].get<std::string>() + "/program/" + web(p), [&](const char* b, size_t k) { if (stop || (n += k) > size) return false; o.write(b, k), got += k; return bool(o); });
                o.close();
                if (!o || n != size) throw Fail{"spoiled"};
            }
        }
        set("prove");
        for (auto& f : d["files"]) { std::string sum = f["sha256"]; for (auto& c : sum) c = (char)tolower((unsigned char)c); fs::path out = part / path8(f["path"]); if ((long long)fs::file_size(out, e) != f["size"].get<long long>() || sha_file(out) != sum) throw Fail{"spoiled"}; }
#ifndef _WIN32
        fs::permissions(part / EXE, fs::perms::owner_exec, fs::perm_options::add, e);
#endif
        if (fs::is_directory(here / "dannye", e)) { fs::copy(here / "dannye", part / "dannye", fs::copy_options::recursive, e); if (e) throw Fail{"rights"}; }      // калибровки переезжают вместе с программой
        for (const char* n : {"adb.exe", "AdbWinApi.dll", "AdbWinUsbApi.dll"}) if (fs::path a = here / "adb" / n, b = part / "adb" / n; fs::exists(a, e) && !fs::exists(b, e)) { fs::create_directories(b.parent_path(), e); if (!fs::copy_file(a, b, e)) throw Fail{"rights"}; }      // adb в выпуске нет, человек положил его сам: без переноса телефон по проводу пропал бы
        if (fs::is_directory(here / "oshibki", e)) fs::copy(here / "oshibki", part / "oshibki", fs::copy_options::recursive, e);
        write(part / PAST, u8(here.filename()) + "\n");
        for (int k = 0; ; k++) { fs::rename(part, to, e); if (!e) break; if (k < 20) { nap_ms(250); continue; }      // антивирус мог ещё держать новый файл
            fs::copy(part, to, fs::copy_options::recursive, e);    // Windows не переименует папку, пока внутри открыт хоть один файл, а OneDrive отправляет их минутами. Прочитать их можно: копируем, остаток уберёт новая версия
            if (e) { std::error_code q; fs::remove_all(to, q); throw Fail{"rights"}; }
            break;
        }
    } catch (Fail& f) { fs::remove_all(part, e); if (std::string(f.why) == "none") throw Fail{"other"}; throw; }      // описание есть, а файла нет: выпуск ещё не выложен до конца
    catch (...) { fs::remove_all(part, e); throw; }
    write(here / NEXT, u8(to.filename()) + "\n" + d["version"].get<std::string>() + "\n");
    if (!launch_({u8(to / EXE), "--smena"})) { fs::remove(here / NEXT, e), fs::remove_all(to, e); throw Fail{"other"}; }
    put_file(to / TRIED, stamp() + "\n");
    say("Обновление: перешёл в " + u8(to.filename()));
    set("ready"), nap_ms(1200), leave = true;                      // окно успевает узнать, что ждать надо новую
}
void Update::back() {
    begin([this] {
        std::error_code e; std::string p = plain_name(here / PAST); fs::path old = here.parent_path() / path8(p);
        if (p.empty() || !fs::exists(old / EXE, e)) throw Fail{"other"};
        fs::remove(old / NEXT, e);
        if (!launch_({u8(old / EXE), "--smena"})) throw Fail{"other"};
        set("ready"), nap_ms(1200), leave = true;
        return "ready";
    });
}
bool Update::to_newer(std::vector<std::string> args) {
    std::error_code e; std::string n = plain_name(here / NEXT); fs::path to = here.parent_path() / path8(n);
    if (n.empty() || !newer(row(here / NEXT, 1), RELEASE) || !fs::exists(to / EXE, e) || fs::equivalent(to, here, e)) return false;      // номер только растёт, поэтому по кругу версии друг друга не откроют
    if (fs::exists(to / TRIED, e) && !fs::exists(to / WORKS, e)) return false;      // в прошлый раз она не запустилась, работаем сами
    put_file(to / TRIED, stamp() + "\n");
    args.insert(args.begin(), u8(to / EXE));
    return launch_(args);
}
void Update::works() {
    std::error_code e; const std::string tail = ".skachivaetsya"; std::vector<fs::path> junk;
    for (auto& f : fs::directory_iterator(here.parent_path(), e)) if (auto n = u8(f.path().filename()); n.rfind("AirMouse-", 0) == 0 && n.size() > tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0) junk.push_back(f.path());
    if (!busy) for (auto& f : junk) fs::remove_all(f, e);          // окно закрыли посреди скачивания
    if (fs::exists(here / PAST, e) && !fs::exists(here / WORKS, e)) put_file(here / WORKS, stamp() + "\n");
}

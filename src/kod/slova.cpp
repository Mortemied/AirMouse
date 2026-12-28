#include "slova.h"
#include <algorithm>
#include <map>
#include <mutex>

namespace {
struct Mask { std::vector<std::string> parts; std::string to; size_t size; };
std::mutex lock; std::string now = "ru"; std::map<std::string, std::string> book; std::vector<Mask> masks;
bool russian(const std::string& s) { return s.find('\xD0') != s.npos || s.find('\xD1') != s.npos; }
std::string find(const std::string& s) {                           // пусто: не нашли
    if (!russian(s)) return s;
    if (auto i = book.find(s); i != book.end()) return i->second;
    for (auto& m : masks) {                                        // куски надписи по порядку, между ними числа или другие надписи
        if (s.rfind(m.parts[0], 0)) continue;
        size_t at = m.parts[0].size(), put = 0; std::string out = m.to; bool ok = true;
        for (size_t k = 1; ok && k < m.parts.size(); k++) {
            auto& p = m.parts[k]; size_t e = k + 1 == m.parts.size() ? (s.size() > at + p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0 ? s.size() - p.size() : s.npos) : s.find(p, at + 1);
            if (e == s.npos) { ok = false; break; }
            std::string part = find(s.substr(at, e - at)); size_t hole = out.find("{}", put);
            if (part.empty() || hole == out.npos) { ok = false; break; }
            out.replace(hole, 2, part), put = hole + part.size(), at = e + p.size();
        }
        if (ok) return out;
    }
    return "";
}
}
void words_open(const fs::path& f, const std::string& lang) {
    std::lock_guard g(lock);
    now = lang == "en" ? "en" : "ru", book.clear(), masks.clear();
    if (now == "ru") return;
    json d = json::parse(get_file(f), nullptr, false);
    if (!d.is_object()) { say("Словарь не прочитался"); return; }
    for (auto& [a, b] : d.items()) {
        if (!b.is_string()) continue;
        if (a.find("{}") == a.npos) { book[a] = b; continue; }
        Mask m{{}, b, a.size()}; size_t from = 0, e;
        while ((e = a.find("{}", from)) != a.npos) m.parts.push_back(a.substr(from, e - from)), from = e + 2;
        m.parts.push_back(a.substr(from));
        if (std::any_of(m.parts.begin(), m.parts.end(), [](auto& p) { return !p.empty(); })) masks.push_back(m);      // «{}» без слов подошло бы ко всему и искало бы само себя без конца
    }
    std::stable_sort(masks.begin(), masks.end(), [](auto& a, auto& b) { return a.size > b.size; });
}
std::string words_lang() { std::lock_guard g(lock); return now; }
std::string tr(const std::string& s) { std::lock_guard g(lock); if (now == "ru" || !russian(s)) return s; auto r = find(s); return r.empty() ? s : r; }

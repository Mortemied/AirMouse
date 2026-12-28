// Общее для всех частей: числа, время, строки, JSON
#pragma once
#include "json.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

using json = nlohmann::ordered_json;
namespace fs = std::filesystem;

double clock_();                                                   // секунды от одной и той же точки. У всех потоков и программ одинаковые
inline void nap_ms(int n) { std::this_thread::sleep_for(std::chrono::milliseconds(n)); }
double rnd(double v, int n);                                       // округлить, как это делает Python: до знаков после запятой
double median(std::vector<double> v);
double percentile(std::vector<double> v, double p);
std::string stamp(const char* form = "%Y-%m-%dT%H:%M:%S", double back = 0);      // сегодня и сейчас
std::string line(const json& d);                                   // коротко, без пробелов
std::string u8(const fs::path& p);
fs::path path8(const std::string& s);
void say(const std::string& s);                                    // строка в журнал программы
bool move_file(const fs::path& from, const fs::path& to, int tries = 8);      // антивирус или OneDrive держат новый файл доли секунды: пробуем ещё
bool put_file(const fs::path& f, const std::string& text);         // сначала рядом, потом на место: оборвалось, и старый файл цел
std::string get_file(const fs::path& f);                           // пусто: не прочитался
std::string gz(const std::string& text);
std::string ungz(const fs::path& f);
bool ungz(const fs::path& f, const fs::path& to);
std::string b64(const std::string& s);
std::string unb64(const std::string& s);
std::string md5(const std::string& s);
std::string word_name(const std::string& s);                      // имя для файла: буквы и цифры, остальное чёрточки, не длиннее 60 букв
void log_to(const fs::path& f);                                    // строки say писать ещё и в этот файл
template <class T> json rounded(const T& v, int n) { json a = json::array(); for (double q : v) a.push_back(rnd(q, n)); return a; }
inline json part_in(const json& d, const std::string& k) { return d.is_object() && d.contains(k) && d[k].is_object() ? d[k] : json::object(); }      // файл мог испортиться: не то, что ждали, считаем пустым
inline std::string text_in(const json& d, const std::string& k, const std::string& o = "") { return d.is_object() && d.contains(k) && d[k].is_string() ? d[k].get<std::string>() : o; }
inline bool yes_in(const json& d, const std::string& k) { return d.is_object() && d.contains(k) && d[k] == true; }
inline bool number(const json& d, const char* k) { return d.is_object() && d.contains(k) && d[k].is_number() && std::isfinite(d[k].get<double>()); }

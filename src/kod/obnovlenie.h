// Обновление кнопкой: узнать новую версию на GitHub, скачать её рядом в новую папку, проверить каждый файл и перейти в неё. Старая папка остаётся целой
#pragma once
#include "obshee.h"
#include <atomic>
#include <functional>
#include <mutex>

class Update {
public:
    explicit Update(const fs::path& here);
    ~Update();
    std::atomic<bool> leave{false};                                // новая версия запущена, этой пора закрыться
    json state();
    void check(), get(), back();                                   // работают в своём потоке и сразу возвращаются
    bool to_newer(std::vector<std::string> args);                  // при запуске: рядом стоит версия новее, открываем её
    void works();                                                  // эта версия запустилась и показала окно
private:
    const fs::path here; std::mutex m, one; std::thread body; std::atomic<bool> busy{false}, stop{false}; std::atomic<long long> got{0};
    std::string st = "idle", why; json found; long long all = 0;
    void set(const std::string& s, const std::string& w = ""), begin(std::function<std::string()> f);
    json ask();
    void load(const json& d);
};
bool newer(const std::string& a, const std::string& b);            // версия a новее b. Сравниваем числами: 17.10 новее 17.9
bool good_path(const std::string& p);                              // можно ли писать такой файл: только внутрь своей папки
std::string sha256(const std::string& s);

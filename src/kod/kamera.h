// Камера: список, выбор способа, понятные сообщения. Телефон по проводу. Видео для проверки
#pragma once
#include "obshee.h"
#include "windows_.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <opencv2/core.hpp>
#include <thread>

class Settings {                                                   // %LOCALAPPDATA%\Ruka\nastroyki.json, общие с прежними версиями
public:
    Settings();
    json get(const std::string& k, json other = nullptr);
    void put(const std::string& k, const json& v);
    std::atomic<bool> lost{false};                                 // последняя запись не удалась: место кончилось или папку закрыли
private:
    fs::path file; json d = json::object(); std::mutex lock;
};

struct Cam { std::string id, name; std::map<int, int> ids; std::string wire; };      // ids: способ открыть и номер в нём; wire: состояние телефона
bool is_phone(const std::string& name);                            // телефон или программа-камера
std::vector<Cam> cameras(Settings* set = nullptr);                 // set: искать и телефоны по проводу

struct Frame { cv::Mat f; long n = 0; double at = 0; };            // at: когда снят, мс

class Camera {                                                     // держит только самый свежий кадр. Сама ищет способ, при котором камера даёт живую и быструю картинку
public:
    using Find = std::function<std::map<int, int>(const std::string&)>;
    std::string id, name;
    std::atomic<double> fps{0}; std::atomic<bool> busy{true}, still{false}, stuck{false};      // still: одна и та же картинка пять секунд, это заставка; stuck: уже секунду, с зажатой кнопкой ждать дольше нельзя
    Camera(const Cam& c, Settings& set, Find find);
    virtual ~Camera();
    void start();
    void close();                                                  // закрыть и дождаться
    bool wait(long& n, Frame& out, double sec);                    // ждёт кадр новее n
    Frame last();
    std::string error(), heat();
    virtual void quick(bool) {}                                    // рука успевает 60 кадров в секунду. Обычной камере всё равно: её режим уже выбран
protected:
    Settings& set; std::map<int, int> ids; Find find; std::atomic<bool> alive{true};
    std::mutex lock; std::condition_variable fresh; Frame now_; std::string error_ = "Подключаюсь к камере…", heat_; std::thread body;
    cv::Mat old; double since = 0, prev = 0; bool dim = false;
    virtual void run();
    void give(const cv::Mat& f, double t = 0);
    void tell(const std::string& text, bool wait);
    void rest(double sec);
private:
    struct Way { std::string name; int api, w, h, fps; std::string code; };
    struct Tried { std::string why; double fps = 0; int h = 0; };
    static std::vector<Way> ways();
    Tried attempt(const Way& w, bool trial);
    void why(const std::string& what, bool sure = true);
    void again();
    void keep(const std::string& way);
};
using CameraP = std::shared_ptr<Camera>;
CameraP camera(const Cam& c, Settings& set, Camera::Find find);
inline double ms() { return clock_() * 1000; }

class Video {                                                      // видео с камеры для проверки точности: только по кнопке, лежит в папке программы на этом компьютере
public:
    Video(const fs::path& home, std::function<CameraP()> cam, std::function<bool()> slow, std::function<json()> part);
    ~Video() { stop(); }
    json state();
    void start(), stop(), erase();
    std::atomic<bool> on{false};
private:
    fs::path dir; std::function<CameraP()> cam; std::function<bool()> slow; std::function<json()> part;
    std::mutex lock, say; std::string why; double since = 0; std::thread body;
    std::vector<fs::path> files();
    void set(const std::string& s) { std::lock_guard g(say); why = s; }
    void run();
};

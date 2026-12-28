// Вся программа вместе: руки -> мышь, камера, настройки, ложные нажатия. Окно (okno.cpp) и окошко (okoshko.cpp) только спрашивают её и просят
#pragma once
#include "glaza.h"
#include "kalibr.h"
#include "kursor.h"
#include "mysh.h"
#include "obnovlenie.h"
#include "slova.h"

constexpr int PORT = 8761, VERSION = 17;                             // VERSION различает программы на одном порту
constexpr const char* RELEASE = "17.0";                            // выпуск: по нему обновление понимает, что есть новее
constexpr Conf CONF{.6f, .5f, .5f};

class HandsThread {                                                // распознаёт руку и отдаёт её мыши. Если один поток не успевает, помогает второй: берут кадры по очереди
public:
    std::atomic<double> ms{0}, gap{33}; std::atomic<bool> gpu{false}, quick{false};      // quick: попросили у камеры 60 кадров без видеокарты
    explicit HandsThread(App& a) : app(a) {}
    void start();
    bool slow();                                                   // не успевает ли распознавание руки за камерой: тогда лицо уступает
    std::pair<std::string, long> message(long n, double sec);      // последнее сообщение для окна; ждём нового, если это уже видели
private:
    App& app; std::string model, msg = "{}"; long n = 0; std::mutex m, turn, out; std::condition_variable fresh; std::atomic<bool> wide{true}, over{false};
    CameraP from; long taken = 0; double stamp_ = 0, since_gpu = 0; int tried = 0; std::optional<std::vector<cv::Mat>> film;      // кадры для проверки, можно ли считать на видеокарте
    void put(const json& d), card(), card_on(bool on, const std::string& why = ""), card_film(const cv::Mat& f, bool seen), guard(int who), work(int who);
};

struct Okno { bool show = true; std::string corner = "br"; int size = 220; json dump() const { return {{"show", show}, {"corner", corner}, {"size", size}}; } static Okno good(const json& d, Okno old); bool operator==(const Okno&) const = default; };

class App {
public:
    Settings set; std::recursive_mutex busy; std::mutex pick_, list_; const fs::path here, data;      // here: папка программы; data: числа калибровок и ошибок
    std::vector<Cam> list; std::atomic<int> viewers{0}; std::atomic<bool> had{false}, on{false}, ready{false};
    std::map<std::string, std::string> keys;
    std::pair<double, Hands> now_hands{0, {}};                     // руки в последнем кадре: не закрывают ли они глаза
    double wide; Brain brain; Hand2Mouse mouse; std::deque<std::pair<double, std::string>> rows; std::vector<Box> monitors; std::pair<int, int> size{1280, 720};
    Place place; double hit = -9; std::string second; Okno okno; bool blocked = false;      // для окошка: где рука, когда засчитан щелчок; впереди окно администратора
    HandsThread hands; Eyes eyes; Check check; Update up;
    App(const fs::path& here, bool only);
    CameraP camera() { std::lock_guard g(cam_); return cam; }
    void look(), begin(), say(const std::string& s), turn(bool on), false_(), close(), key(const std::string& name), set_keys(), set_admin(bool on), set_lang(const std::string& l), tune(const Tuning& t);
    bool pick(const std::string& id);
    int use(const Hands& Q, double t, const json& row, int w, int h, bool full);
    std::string note();
    json state();
private:
    CameraP cam; std::mutex cam_; std::string note_; double note_at = 0, fed = 0, since = 0, looked = 0, fronted = 0; bool closed = false, rolling = false; json day;
    void by_hand(win::Pt p), watch();
};
int web_open(App& app, const std::vector<std::string>& args);      // номер порта; 0: открывать нечего, выходим
void show_window(int port);
void overlay(App& app, std::function<bool()> alive);               // окошко поверх всех окон. Возвращается, когда alive() ответил «нет»
int card_main(const std::vector<std::string>& args);               // проверка видеокарты отдельной программой
void card_ask(std::vector<cv::Mat> frames, std::function<void(json)> done);
constexpr size_t CARD_FRAMES = 36;

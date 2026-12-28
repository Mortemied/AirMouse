// Ведёт курсор между кадрами камеры, нажимает и листает, следит за клавишами и за обычной мышью. Обычная мышь главнее руки.
// Живёт в отдельной маленькой программе (тот же файл, запущенный ещё раз): что бы ни случилось с распознаванием, курсор едет ровно, а кнопка не останется зажатой.
#pragma once
#include "windows_.h"
#include "zhesty.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

class Mouse {
public:
    static constexpr double DEAF = .4, USER = .7;                  // последний кадр снят раньше: прокрутка останавливается; столько секунд после движения обычной мышью рука молчит
    std::function<void(win::Pt)> on_user; std::function<void(const std::string&)> on_key; std::function<void()> watch;
    std::atomic<double> user{-9};
    Mouse();
    void act(const std::vector<Cmd>& events, double shot, std::optional<P2> pos);      // shot: когда снят кадр; pos: где курсор, если рука видна, но в этом кадре его не вела
    void release();                                                // отпустить все кнопки, что бы ни случилось
    void set_keys(const std::map<std::string, int>& k) { std::lock_guard g(lock); keys = k; }
    std::vector<int> held() { std::lock_guard g(lock); return held_; }
    bool idle() { std::lock_guard g(lock); return held_.empty() && !roll && q.empty(); }
    void turn();                                                   // один оборот: курсор, клавиши, присмотр
    double nap();
private:
    struct Step { bool down; P2 at; win::Button b; };
    std::mutex lock; std::deque<Step> q; std::vector<Box> boxes; double looked = 0, keyed = 0;
    Glide glide; std::optional<win::Pt> cur, sent; std::deque<win::Pt> trail;
    std::vector<int> held_, late; int odd = 0; std::map<std::string, int> keys; std::map<std::string, bool> was;
    double next = 0, roll = 0, rolled = 0, rest = 0, now = 0; bool direct = true;
    void beat();
    void free();
    void place(P2 p);
    void button(bool down, int b);
};

class Hand2Mouse {                                                 // сторона главной программы: передаёт команды маленькой, а если та упала, отпускает кнопку за неё и открывает новую
public:
    std::function<void(win::Pt)> on_user; std::function<void(const std::string&)> on_key; std::function<void()> watch;
    std::atomic<double> user{-9};
    ~Hand2Mouse();
    void start(bool admin);
    void act(const std::vector<Cmd>& events, double shot, std::optional<P2> pos);
    void release();
    void set_keys(const std::map<std::string, int>& k);
    bool held();
    void shut();
    void admin(bool on);                                           // открыть маленькую программу заново: с правами администратора или без
    std::atomic<int> rights{0};                                    // 0 обычные, 1 администратора, 2 ждём ответа на вопрос Windows, -1 человек отказался
private:
protected:
    struct Link;
private:
    std::shared_ptr<Link> link;
    std::mutex lock; std::vector<int> held_; std::vector<bool> risk = {false, false, false}; std::vector<double> falls; std::map<std::string, int> keys; bool keys_sent = false;
    std::thread body; std::atomic<bool> over{false}, want_admin{false}, change{false}; std::atomic<double> heard{0}; Mouse own;
    bool tell(const json& d);
    void open();
    void listen(std::shared_ptr<Link> l);
    void run();
    void lost(std::shared_ptr<Link> l);
};
int output_main(const std::vector<std::string>& args);             // сама маленькая программа

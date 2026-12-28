// Другие программы и сеть: запустить и прочитать ответ, соединения внутри компьютера
#pragma once
#include "obshee.h"
#include <atomic>
#include <functional>
#include <memory>

struct Answer { int code = -1; std::string out; bool late = false; };      // late: не дождались
Answer run_(const std::vector<std::string>& args, double sec);     // без чёрного окна; ждём ответа не дольше sec

class Program {                                                    // долгая программа, читаем её строки
public:
    explicit Program(const std::vector<std::string>& args, bool input = false);      // бросает, если не запустилась
    ~Program();
    bool read(std::string& part);                                  // очередной кусок вывода. false: закончился
    bool write(const void* p, size_t n);
    void close_input();
    bool alive();
    bool wait(double sec);
    void kill();
    int code();                                                    // чем кончилось, после wait
private:
    struct In; std::unique_ptr<In> in;
};
bool launch_(const std::vector<std::string>& args);                 // запустить и забыть
void open_link(const std::string& url);                            // в обычном браузере

class Net {                                                        // одно соединение
public:
    Net() = default;
    explicit Net(long long s) : s(s) {}
    ~Net() { close(); }
    Net(const Net&) = delete;
    bool connect(int port, double sec);                            // только к этому компьютеру
    bool send(const void* p, size_t n);
    bool send(const std::string& t) { return send(t.data(), t.size()); }
    int recv(void* p, size_t n);                                   // сколько пришло; 0 закрылось, -1 не дождались
    bool all(void* p, size_t n);
    bool waiting();                                                // лежит ли в очереди ещё что-то
    void timeout(double sec), fast(), cut(), close();
    bool ok() const { return s >= 0; }
    std::atomic<long long> s{-1};
};
class Listener {
public:
    bool open(int port);                                           // 127.0.0.1
    std::shared_ptr<Net> accept();
private:
    long long s = -1;
};

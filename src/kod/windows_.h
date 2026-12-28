// Всё, что касается Windows: курсор, кнопки, клавиши, мониторы, приоритет. Не в Windows работает подставка для проверок
#pragma once
#include "kursor.h"
#include "obshee.h"
#include <functional>
#include <map>

namespace win {
struct Pt { int x, y; bool operator==(const Pt&) const = default; };
bool russian();                                                    // Windows на русском, украинском, белорусском или казахском
extern const std::vector<std::pair<const char*, int>> KEYS;        // клавиши, которые можно назначить
int key_code(const std::string& name);                             // 0: такой нет
enum Button { left, right, middle };
void prepare();                                                    // точки экрана без пересчёта, точный таймер
void first(unsigned level, int thread = 99);                       // считать раньше других и не усыплять. level: 0x80 высокий, 0x4000 ниже обычного
bool press(Button b, bool down);                                   // false: Windows не приняла
bool hover();                                                      // листает ли сама Windows то окно, над которым курсор
bool wheel(int n, bool direct);
void put(int x, int y);
std::optional<Pt> where();
bool pressed(int code);
std::vector<Box> monitors();                                       // главный монитор первый
Box space();                                                       // главный монитор без панели задач
double width();                                                    // ширина главного экрана в сантиметрах
double double_time();
bool full();                                                       // впереди окно на весь экран: игра или видео
bool media();                                                      // есть ли в Windows части для камеры: в выпусках N их нет, пока не поставят
bool admin();                                                      // эта программа работает от имени администратора
bool admin_front();                                                // впереди окно администратора, а мы обычная программа: Windows не пустит туда ни курсор, ни щелчок
int cores();
fs::path exe();
fs::path home();                                                   // папка настроек этого компьютера
std::string env(const char* k);
void name_thread_first(int level);                                 // приоритет этого потока
void gently(const std::function<void()>& make);                    // потоки, которые за это время открылись, работают с приоритетом ниже: рука их не ждёт
void lean();                                                       // отдать Windows память, которая сейчас не нужна
}

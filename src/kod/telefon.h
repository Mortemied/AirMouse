// Телефон Android как камера по проводу. Берём официальную программу scrcpy (github.com/Genymobile/scrcpy, лицензия Apache 2.0): её маленькая часть
// кладётся во временную папку телефона, снимает камерой и шлёт видео прямо сюда. Приложение на телефон не ставится.
// К телефону программа обращается, только если человек сам разрешил: выбрал «Телефон по проводу» и согласился
#pragma once
#include "kamera.h"

namespace phone {
std::vector<Cam> listed(Settings& set);
CameraP camera(const Cam& c, Settings& set);
bool have();                                                       // лежит ли рядом adb
void finish();                                                     // свой adb за собой закрываем
}

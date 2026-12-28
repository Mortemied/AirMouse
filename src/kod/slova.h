// Язык программы. Все надписи написаны по-русски; для английского переводятся по словарю web/en.json, он общий с окном (web/yazyk.js)
#pragma once
#include "obshee.h"

void words_open(const fs::path& book, const std::string& lang);    // ru или en
std::string words_lang();
std::string tr(const std::string& s);                              // нет в словаре: остаётся как было

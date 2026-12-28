#include "windows_.h"
#include <thread>
#include <fstream>
#include <mutex>

namespace win {
const std::vector<std::pair<const char*, int>> KEYS{{"F6", 0x75}, {"F7", 0x76}, {"F8", 0x77}, {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B}, {"Pause", 0x13}, {"Scroll Lock", 0x91}};
int key_code(const std::string& name) { for (auto& [k, c] : KEYS) if (name == k) return c; return 0; }
int cores() { return std::max(1u, std::thread::hardware_concurrency()); }
}

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <set>
#include <shellscalingapi.h>
namespace win {
namespace {
bool send(DWORD flags, LONG x = 0, LONG y = 0, int data = 0) {
    INPUT i{};
    i.type = INPUT_MOUSE, i.mi.dx = x, i.mi.dy = y, i.mi.mouseData = (DWORD)data, i.mi.dwFlags = flags;
    return SendInput(1, &i, sizeof i) == 1;
}
bool elevated(HANDLE process, bool other) {                        // other: не дали посмотреть чужую программу, значит, прав у неё больше
    HANDLE t;
    if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return other && GetLastError() == ERROR_ACCESS_DENIED;
    TOKEN_ELEVATION e{}; DWORD n = 0;
    bool ok = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
    CloseHandle(t);
    return ok;
}
}
void prepare() {
    if (auto lib = LoadLibraryW(L"shcore.dll")) if (auto f = (HRESULT(WINAPI*)(int))(void*)GetProcAddress(lib, "SetProcessDpiAwareness"); f && SUCCEEDED(f(2))) { timeBeginPeriod(1); return; }
    SetProcessDPIAware();                                          // иначе на экране с увеличением курсор промахивается
    timeBeginPeriod(1);
}
void first(unsigned level, int thread) {
    SetPriorityClass(GetCurrentProcess(), level);
    struct { ULONG v, control, state; } power{1, 5, 0};            // не экономить на ней энергию и не огрублять таймер
    if (auto f = (BOOL(WINAPI*)(HANDLE, int, void*, DWORD))(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation")) f(GetCurrentProcess(), 4, &power, sizeof power);
    if (thread != 99) name_thread_first(thread);
}
static std::set<DWORD> threads() {
    std::set<DWORD> v; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e{}; DWORD me = GetCurrentProcessId();
    e.dwSize = sizeof e;
    if (s == INVALID_HANDLE_VALUE) return v;
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) if (e.th32OwnerProcessID == me) v.insert(e.th32ThreadID);
    CloseHandle(s);
    return v;
}
void gently(const std::function<void()>& make) {
    auto was = threads();
    make();
    for (DWORD id : threads()) if (!was.count(id)) if (HANDLE h = OpenThread(THREAD_SET_INFORMATION, FALSE, id)) SetThreadPriority(h, THREAD_PRIORITY_LOWEST), CloseHandle(h);
}
void lean() { SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1)); }
void name_thread_first(int level) { SetThreadPriority(GetCurrentThread(), level); }
bool press(Button b, bool down) {
    static const DWORD F[3][2] = {{4, 2}, {0x10, 8}, {0x40, 0x20}}; static bool swapped[3] = {};
    if (down) swapped[b] = b != middle && GetSystemMetrics(SM_SWAPBUTTON);      // левша поменял кнопки в Windows: SendInput нажимает саму кнопку, а не её смысл, поэтому меняем обратно. Отпускаем ту же, что нажали
    return send(F[swapped[b] ? 1 - b : b][down]);
}
bool hover() { UINT n = 2; return SystemParametersInfoW(0x201C, 0, &n, 0) && n == 2; }
bool wheel(int n, bool direct) {                                   // n: 120 это один щелчок колеса, вверх больше нуля. direct: Windows сама отдаст окну под курсором
    if (direct) return send(MOUSEEVENTF_WHEEL, 0, 0, n);
    POINT p;
    HWND h = GetCursorPos(&p) ? WindowFromPoint(p) : nullptr;
    return h && PostMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0, n), MAKELPARAM(p.x, p.y));
}
void put(int x, int y) {
    int vx = GetSystemMetrics(76), vy = GetSystemMetrics(77), vw = GetSystemMetrics(78), vh = GetSystemMetrics(79);
    send(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK, LONG((x - vx + .5) * 65536 / vw), LONG((y - vy + .5) * 65536 / vh));
}
std::optional<Pt> where() { POINT p; if (!GetCursorPos(&p)) return {}; return Pt{p.x, p.y}; }
bool pressed(int code) { return GetAsyncKeyState(code) & 0x8000; }
std::vector<Box> monitors() {
    std::vector<Box> out;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT r, LPARAM p) -> BOOL { ((std::vector<Box>*)p)->push_back({double(r->left), double(r->top), double(r->right - r->left), double(r->bottom - r->top)}); return TRUE; }, (LPARAM)&out);
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return (a.x || a.y) < (b.x || b.y); });
    if (out.empty()) out.push_back({0, 0, double(GetSystemMetrics(0)), double(GetSystemMetrics(1))});
    return out;
}
Box space() {
    RECT r{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0) && r.right > r.left) return {double(r.left), double(r.top), double(r.right - r.left), double(r.bottom - r.top)};
    auto m = monitors()[0];
    return {m.x, m.y, m.w, m.h - 48};
}
double width() {                                                   // не узнали или число странное: 60
    HDC d = GetDC(nullptr);
    double w = GetDeviceCaps(d, HORZSIZE), h = GetDeviceCaps(d, VERTSIZE), x = GetDeviceCaps(d, DESKTOPHORZRES), y = GetDeviceCaps(d, DESKTOPVERTRES);
    ReleaseDC(nullptr, d);
    return w >= 200 && w <= 1500 && h && y && .85 < w / h / (x / y) && w / h / (x / y) < 1.18 ? w / 10 : 60;
}
double double_time() { return GetDoubleClickTime() / 1000.0; }
bool full() {
    HWND h = GetForegroundWindow(); RECT r; wchar_t name[64] = {};
    if (!h || !GetWindowRect(h, &r)) return false;
    GetClassNameW(h, name, 64);
    if (!wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW")) return false;
    for (auto& m : monitors()) if (r.left == m.x && r.top == m.y && r.right - r.left == m.w && r.bottom - r.top == m.h) return true;
    return false;
}
bool media() { static bool ok = [] { for (auto f : {L"mf.dll", L"mfplat.dll", L"mfreadwrite.dll"}) if (!LoadLibraryExW(f, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) return false; return true; }(); return ok; }
bool admin() { static bool a = elevated(GetCurrentProcess(), false); return a; }
bool admin_front() {
    if (admin()) return false;
    DWORD pid = 0;
    HWND h = GetForegroundWindow();
    if (!h || !GetWindowThreadProcessId(h, &pid) || !pid || pid == GetCurrentProcessId()) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    bool a = elevated(p, true);
    CloseHandle(p);
    return a;
}
bool russian() { int l = PRIMARYLANGID(GetUserDefaultUILanguage()); return l == LANG_RUSSIAN || l == LANG_UKRAINIAN || l == LANG_BELARUSIAN || l == LANG_KAZAK; }
fs::path exe() { wchar_t b[2000]; GetModuleFileNameW(nullptr, b, 2000); return b; }
fs::path home() { auto p = _wgetenv(L"LOCALAPPDATA"); return fs::path(p ? p : L".") / "Ruka"; }
std::string env(const char* k) { wchar_t n[80] = {}; for (int i = 0; k[i] && i < 79; i++) n[i] = k[i]; auto p = _wgetenv(n); return p ? u8(p) : ""; }
}
#else
#include <unistd.h>
namespace win {                                                    // для проверок без Windows: что сделали, пишем в файл, клавиши и обычную мышь берём из другого
namespace {
std::mutex lock; Pt at{1280, 720}; std::ofstream out;
void note(const std::string& s) { std::lock_guard g(lock); static bool open = [] { auto f = env("RUKA_KURSOR"); if (!f.empty()) out.open(f, std::ios::app); return true; }(); (void)open; if (out.is_open()) out << rnd(clock_(), 4) << " " << s << " " << at.x << " " << at.y << std::endl; }
}
void prepare() {}
void first(unsigned, int) {}
void name_thread_first(int) {}
void gently(const std::function<void()>& make) { make(); }
void lean() {}
bool press(Button b, bool down) { note(std::string(down ? "down " : "up ") + "LRM"[b]); return true; }
bool hover() { return true; }
bool wheel(int n, bool) { note("wheel " + std::to_string(n)); return true; }
void put(int x, int y) { at = {x, y}; if (!env("RUKA_KURSOR_VES").empty()) note("move"); }
std::optional<Pt> where() { return at; }
bool pressed(int code) { auto f = env("RUKA_KLAVISHI"); return !f.empty() && get_file(f).find("[" + std::to_string(code) + "]") != std::string::npos; }
std::vector<Box> monitors() { return {{0, 0, 2560, 1440}}; }
Box space() { return {0, 0, 2560, 1392}; }
double width() { return 60; }
double double_time() { return .5; }
bool full() { return false; }
bool media() { return true; }
bool admin() { return false; }
bool admin_front() { return !env("RUKA_ADMIN").empty() && fs::exists(env("RUKA_ADMIN")); }
fs::path exe() { return fs::read_symlink("/proc/self/exe"); }
bool russian() { return env("RUKA_YAZYK") != "en"; }
fs::path home() { auto h = env("LOCALAPPDATA"); return fs::path(h.empty() ? env("HOME") : h) / "Ruka"; }
std::string env(const char* k) { auto p = getenv(k); return p ? p : ""; }
}
#endif

#include "set.h"
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#undef near
#undef far
using socklen_t = int;
#else
#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
static void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }

#ifdef _WIN32
static std::wstring wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
static std::wstring quoted(const std::wstring& a) {                // правила кавычек Windows
    if (!a.empty() && a.find_first_of(L" \t\"") == a.npos) return a;
    std::wstring o = L"\""; size_t k = 0;
    for (wchar_t c : a) { if (c == L'\\') { k++; continue; } o.append(c == L'"' ? 2 * k + 1 : k, L'\\'), k = 0, o += c; }
    return o.append(2 * k, L'\\') + L"\"";
}
struct Program::In { HANDLE p = nullptr, r = nullptr, w = nullptr; };
Program::Program(const std::vector<std::string>& a, bool input) : in(new In) {
    std::wstring cmd;
    for (auto& s : a) cmd += (cmd.empty() ? L"" : L" ") + quoted(wide(s));
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE cw, cr;
    CreatePipe(&in->r, &cw, &sa, 0), SetHandleInformation(in->r, HANDLE_FLAG_INHERIT, 0);
    if (input) CreatePipe(&cr, &in->w, &sa, 1 << 20), SetHandleInformation(in->w, HANDLE_FLAG_INHERIT, 0);
    else cr = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdInput = cr, si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = cw;
    HANDLE only[2] = {cr, cw};                                     // отдаём только эти две трубы: иначе чужая программа держала бы и наши файлы
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    std::vector<char> list(n);
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)list.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, only, sizeof only, nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    bool ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
    int why = ok ? 0 : (int)GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList);
    CloseHandle(cw), CloseHandle(cr);
    if (!ok) { CloseHandle(in->r); if (in->w) CloseHandle(in->w); throw std::runtime_error("код " + std::to_string(why)); }
    CloseHandle(pi.hThread), in->p = pi.hProcess;
}
Program::~Program() { close_input(); if (in->r) CloseHandle(in->r); if (in->p) CloseHandle(in->p); }
bool Program::read(std::string& s) { char b[8192]; DWORD n = 0; if (!ReadFile(in->r, b, sizeof b, &n, nullptr) || !n) return false; s.assign(b, n); return true; }
bool Program::write(const void* p, size_t n) { auto q = (const char*)p; while (n) { DWORD k = 0; if (!WriteFile(in->w, q, (DWORD)std::min<size_t>(n, 1 << 20), &k, nullptr)) return false; q += k, n -= k; } return true; }
void Program::close_input() { if (in->w) CloseHandle(in->w), in->w = nullptr; }
bool Program::alive() { return WaitForSingleObject(in->p, 0) == WAIT_TIMEOUT; }
bool Program::wait(double s) { return WaitForSingleObject(in->p, DWORD(s * 1000)) == WAIT_OBJECT_0; }
void Program::kill() { TerminateProcess(in->p, 1); }
int Program::code() { DWORD c = 1; GetExitCodeProcess(in->p, &c); return (int)c; }
bool launch_(const std::vector<std::string>& a) {
    std::wstring cmd;
    for (auto& s : a) cmd += (cmd.empty() ? L"" : L" ") + quoted(wide(s));
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    return true;
}
void open_link(const std::string& url) { ShellExecuteW(nullptr, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
static bool net() { static bool ok = [] { WSADATA d; return !WSAStartup(MAKEWORD(2, 2), &d); }(); return ok; }
#else
struct Program::In { pid_t p = 0; int r = -1, w = -1, code = -1; };
Program::Program(const std::vector<std::string>& a, bool input) : in(new In) {
    int o[2], i[2] = {-1, -1};
    if (pipe2(o, O_CLOEXEC) || input && pipe2(i, O_CLOEXEC)) throw std::runtime_error("нет труб");
    std::vector<char*> v;
    for (auto& s : a) v.push_back((char*)s.c_str());
    v.push_back(nullptr);
    in->p = fork();
    if (!in->p) { dup2(input ? i[0] : open("/dev/null", O_RDONLY), 0), dup2(o[1], 1), dup2(o[1], 2); execvp(v[0], v.data()); _exit(127); }
    ::close(o[1]), in->r = o[0];
    if (input) ::close(i[0]), in->w = i[1];
}
Program::~Program() { close_input(); if (in->r >= 0) ::close(in->r); if (in->p) wait(.01); }
bool Program::read(std::string& s) { char b[8192]; auto n = ::read(in->r, b, sizeof b); if (n <= 0) return false; s.assign(b, n); return true; }
bool Program::write(const void* p, size_t n) { auto q = (const char*)p; while (n) { auto k = ::write(in->w, q, n); if (k <= 0) return false; q += k, n -= k; } return true; }
void Program::close_input() { if (in->w >= 0) ::close(in->w), in->w = -1; }
bool Program::wait(double s) { double t = clock_(); do { int c; if (!in->p) return true; if (waitpid(in->p, &c, WNOHANG)) { in->code = WIFEXITED(c) ? WEXITSTATUS(c) : -1, in->p = 0; return true; } nap(.005); } while (clock_() - t < s); return false; }
bool Program::alive() { return !wait(0); }
void Program::kill() { if (in->p) ::kill(in->p, SIGKILL); }
int Program::code() { return in->code; }
bool launch_(const std::vector<std::string>& a) { std::vector<char*> v; for (auto& s : a) v.push_back((char*)s.c_str()); v.push_back(nullptr); if (access(v[0], X_OK)) return false; if (!fork()) { setsid(); for (int i = 3; i < 1024; i++) ::close(i); execv(v[0], v.data()); _exit(127); } return true; }
void open_link(const std::string&) {}
static bool net() { static bool ok = [] { signal(SIGPIPE, SIG_IGN); return true; }(); return ok; }
#define closesocket ::close
#endif

Answer run_(const std::vector<std::string>& args, double sec) {
    Answer a;
    auto p = std::make_shared<Program>(args);
    auto text = std::make_shared<std::pair<std::mutex, std::string>>(); auto done = std::make_shared<std::atomic<bool>>(false);
    std::thread([p, text, done] { std::string s; while (p->read(s)) { std::lock_guard g(text->first); text->second += s; } *done = true; }).detach();      // программа могла оставить после себя ещё одну, та держит трубу: ждём не вечно
    a.late = !p->wait(sec);
    if (a.late) { p->kill(); return a; }
    for (double t = clock_(); !*done && clock_() - t < .5;) nap(.005);
    { std::lock_guard g(text->first); a.out = text->second; }      // adb при первом вызове оставляет свою службу с той же трубой: ответ уже весь здесь, а конца трубы не будет
    a.code = p->code();
    return a;
}

// ---------- сеть ----------
static sockaddr_in here(int port) { sockaddr_in a{}; a.sin_family = AF_INET, a.sin_port = htons((unsigned short)port), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a; }
bool Net::connect(int port, double sec) {
    net(), close();
    auto k = socket(AF_INET, SOCK_STREAM, 0);
    s = (long long)k;
    timeout(sec);
    auto a = here(port);
    if (::connect(k, (sockaddr*)&a, sizeof a)) { close(); return false; }
    return true;
}
bool Net::send(const void* p, size_t n) { auto q = (const char*)p; while (n) { auto k = ::send(s, q, (int)std::min<size_t>(n, 1 << 20), 0); if (k <= 0) return false; q += k, n -= k; } return true; }
int Net::recv(void* p, size_t n) { return (int)::recv(s, (char*)p, (int)n, 0); }
bool Net::all(void* p, size_t n) { auto q = (char*)p; while (n) { int k = recv(q, std::min<size_t>(n, 1 << 20)); if (k <= 0) return false; q += k, n -= k; } return true; }
bool Net::waiting() {
#ifdef _WIN32
    u_long n = 0; return !ioctlsocket((SOCKET)s.load(), FIONREAD, &n) && n;
#else
    int n = 0; return !ioctl((int)s, FIONREAD, &n) && n > 0;
#endif
}
void Net::timeout(double sec) {
#ifdef _WIN32
    DWORD t = DWORD(sec * 1000);
#else
    timeval t{(time_t)sec, suseconds_t((sec - (time_t)sec) * 1e6)};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&t, sizeof t), setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&t, sizeof t);
}
void Net::fast() { int one = 1, big = 1 << 20; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&one, sizeof one), setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&big, sizeof big); }
void Net::cut() { if (s >= 0) ::shutdown(s, 2); }
void Net::close() { auto k = s.exchange(-1); if (k >= 0) closesocket(k); }
bool Listener::open(int port) {
    net();
    auto k = socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
    int one = 1; setsockopt(k, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&one, sizeof one);
#else
    int one = 1; setsockopt(k, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    auto a = here(port);
    if (::bind(k, (sockaddr*)&a, sizeof a) || ::listen(k, 32)) { closesocket(k); return false; }
    s = (long long)k;
    return true;
}
std::shared_ptr<Net> Listener::accept() { auto k = ::accept(s, nullptr, nullptr); return (long long)k < 0 ? nullptr : std::make_shared<Net>((long long)k); }

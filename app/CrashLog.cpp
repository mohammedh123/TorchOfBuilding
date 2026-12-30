#include "CrashLog.h"

#include "Preferences.h"

#include <QDir>
#include <QFile>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#ifndef TOB_VERSION
#define TOB_VERSION "dev"
#endif

// The app is broken when these run: no allocation, no Qt, and each line goes to the file as it is made, so a second crash on
// the way keeps the lines before it.
namespace {

constexpr int kMostFrames = 40;
constexpr qsizetype kMostChars = 2000;   // of a report's 4,000 (the Worker's LIMITS.text)
std::atomic_flag writing = ATOMIC_FLAG_INIT;

QString recordPath() { return QDir(prefs::dataFolder()).filePath("crash.txt"); }

#ifdef _WIN32
wchar_t file[1024];
HANDLE out = INVALID_HANDLE_VALUE;
void openRecord() { out = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); }
void put(const char* text, std::size_t size) {
    DWORD done = 0;
    if (out != INVALID_HANDLE_VALUE) WriteFile(out, text, static_cast<DWORD>(size), &done, nullptr);
}
#else
char file[1024];
int out = -1;
void openRecord() { out = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600); }
void put(const char* text, std::size_t size) {
    if (out >= 0 && write(out, text, size) < 0) out = -1;
}
#endif

void line(const char* format, ...) {
    static char text[400];
    va_list args;
    va_start(args, format);
    const int size = std::vsnprintf(text, sizeof text - 1, format, args);
    va_end(args);
    if (size < 0) return;
    const std::size_t kept = std::min(static_cast<std::size_t>(size), sizeof text - 2);
    text[kept] = '\n';
    put(text, kept + 1);
}

const char* lastPart(const char* path) {
    const char* name = path;
    for (const char* c = path; *c; ++c)
        if (*c == '\\' || *c == '/') name = c + 1;
    return name;
}

// An exception's text can name a file, and a path the Windows user: such a text stays out.
void exceptionText(const char* what) {
    const bool path = std::strstr(what, ":\\") || std::strstr(what, ":/") || std::strstr(what, "/home/");
    line("message: %.200s", path ? "(names a file, left out)" : what);
}

// std::terminate's: the exception nobody caught.
void uncaught() {
    const std::exception_ptr current = std::current_exception();
    if (!current) return;
    try {
        std::rethrow_exception(current);
    } catch (const std::exception& e) {
        line("exception: %.200s", typeid(e).name());
        exceptionText(e.what());
    } catch (...) {
        line("exception: not a std::exception");
    }
}

#ifdef _WIN32

// The image's link time, which the map file has too: they belong together when it is the same.
unsigned long linkTime() {
    const auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->FileHeader.TimeDateStamp;
}

void frame(DWORD64 address) {
    static char path[MAX_PATH];
    void* base = nullptr;
    if (!RtlPcToFileHeader(reinterpret_cast<void*>(address), &base) || !base ||
        !GetModuleFileNameA(static_cast<HMODULE>(base), path, sizeof path))
        return line("?+0x%llx", static_cast<unsigned long long>(address));
    path[sizeof path - 1] = 0;
    line("%.80s+0x%llx", lastPart(path), static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(base)));
}

void frames(const CONTEXT& from) {
#ifdef _M_X64
    static CONTEXT at;
    at = from;
    for (int i = 0; i < kMostFrames && at.Rip; ++i) {
        frame(at.Rip);
        DWORD64 base = 0, establisher = 0;
        void* data = nullptr;
        if (RUNTIME_FUNCTION* function = RtlLookupFunctionEntry(at.Rip, &base, nullptr)) {
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, at.Rip, function, &at, &data, &establisher, nullptr);
        } else {   // a leaf, or a call to nowhere: the caller's address is on top of the stack
            at.Rip = *reinterpret_cast<const DWORD64*>(at.Rsp);
            at.Rsp += 8;
        }
    }
#else
    (void)from;
#endif
}

// A C++ exception on its way out (code 0xE06D7363), from the throw's own tables: its type, and std::exception's text.
void thrown(const EXCEPTION_RECORD& e) {
    if (e.NumberParameters < 4 || !e.ExceptionInformation[1] || !e.ExceptionInformation[2]) return;
    const auto base = e.ExceptionInformation[3];
    const auto* info = reinterpret_cast<const std::int32_t*>(e.ExceptionInformation[2]);
    const auto* types = reinterpret_cast<const std::int32_t*>(base + info[3]);
    for (std::int32_t i = 0; i < types[0]; ++i) {
        const auto* type = reinterpret_cast<const std::int32_t*>(base + types[1 + i]);
        const char* name = reinterpret_cast<const char*>(base + type[1]) + 2 * sizeof(void*);
        if (i == 0) line("exception: %.200s", name);
        if (std::strcmp(name, ".?AVexception@std@@") == 0)
            exceptionText(reinterpret_cast<const std::exception*>(e.ExceptionInformation[1] + type[2])->what());
    }
}

void begin(const char* what) {
    openRecord();
    line("TorchOfBuilding " TOB_VERSION " %08lx", linkTime());
    line("%s", what);
}

LONG WINAPI onException(EXCEPTION_POINTERS* e) {
    if (writing.test_and_set()) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD& record = *e->ExceptionRecord;
    static char what[120];
    const DWORD code = record.ExceptionCode;
    if (code == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
        const char* did = record.ExceptionInformation[0] == 0 ? "reading" : record.ExceptionInformation[0] == 1 ? "writing" : "running";
        std::snprintf(what, sizeof what, "access violation %s 0x%llx", did, static_cast<unsigned long long>(record.ExceptionInformation[1]));
    } else {
        const char* name = code == EXCEPTION_STACK_OVERFLOW ? "stack overflow" : code == 0xE06D7363 ? "uncaught exception"
                           : code == 0xC0000374             ? "heap corruption" : "error";
        std::snprintf(what, sizeof what, "%s 0x%08lx", name, code);
    }
    begin(what);
    if (code == 0xE06D7363) thrown(record);
    frames(*e->ContextRecord);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    return EXCEPTION_CONTINUE_SEARCH;   // Windows then ends the app as it would have
}

// Windows ends the app on a damaged heap without asking the filter above.
LONG WINAPI onHeapDamage(EXCEPTION_POINTERS* e) {
    return e->ExceptionRecord->ExceptionCode == 0xC0000374 ? onException(e) : EXCEPTION_CONTINUE_SEARCH;
}

void onAbort(int) {
    if (writing.test_and_set()) return;
    begin("aborted");
    uncaught();
    static CONTEXT here;
    RtlCaptureContext(&here);
    frames(here);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
}

#else

void onSignal(int signal) {
    std::signal(signal, SIG_DFL);
    if (!writing.test_and_set()) {
        openRecord();
        line("TorchOfBuilding " TOB_VERSION " linux");
        line("signal %d", signal);
        if (signal == SIGABRT) uncaught();
        static void* calls[kMostFrames];
        const int count = backtrace(calls, kMostFrames);
        for (int i = 0; i < count; ++i) {
            Dl_info in{};
            if (dladdr(calls[i], &in) && in.dli_fname)
                line("%.80s+0x%llx", lastPart(in.dli_fname),
                     static_cast<unsigned long long>(static_cast<const char*>(calls[i]) - static_cast<const char*>(in.dli_fbase)));
            else line("?+0x%llx", static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(calls[i])));
        }
        if (out >= 0) close(out);
    }
    raise(signal);
}

#endif

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4717)   // it recurses for ever, as asked
#endif
int deeper(int n) {
    volatile char room[4096];
    room[n % 4096] = static_cast<char>(n);
    return deeper(n + 1) + room[(n + 1) % 4096];
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif

} // namespace

void crashlog::install() {
    QDir().mkpath(prefs::dataFolder());
    const QString path = QDir::toNativeSeparators(recordPath());
#ifdef _WIN32
    if (path.size() >= static_cast<qsizetype>(std::size(file))) return;
    file[path.toWCharArray(file)] = 0;
    ULONG room = 64 * 1024;   // left to write the record in after a stack overflow
    SetThreadStackGuarantee(&room);
    SetUnhandledExceptionFilter(onException);
    AddVectoredExceptionHandler(0, onHeapDamage);
    std::signal(SIGABRT, onAbort);   // std::terminate ends here too, on every thread
#else
    const QByteArray name = QFile::encodeName(path);
    if (name.size() >= static_cast<qsizetype>(sizeof file)) return;
    std::memcpy(file, name.constData(), static_cast<std::size_t>(name.size()) + 1);
    void* first[1];
    backtrace(first, 1);   // loads what it needs now, not in the crash
    static char stack[64 * 1024];   // a stack overflow leaves no room on the usual one
    stack_t other{};
    other.ss_sp = stack;
    other.ss_size = sizeof stack;
    sigaltstack(&other, nullptr);
    struct sigaction action{};
    action.sa_handler = onSignal;
    action.sa_flags = SA_ONSTACK;
    for (const int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(signal, &action, nullptr);
#endif
}

QString crashlog::take() {
    QFile in(recordPath());
    if (!in.open(QIODevice::ReadOnly)) return {};
    QString text = QString::fromUtf8(in.read(16 * 1024)).remove('\r').trimmed();
    in.close();
    in.remove();
    if (text.size() > kMostChars) text = text.left(text.lastIndexOf('\n', kMostChars));
    return text;
}

void crashlog::crashIfAsked() {
    const QByteArray how = qgetenv("TOB_CRASH");
    if (how.isEmpty()) return;
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    if (how == "access") *reinterpret_cast<volatile int*>(std::uintptr_t{0x18}) = 1;
    if (how == "throw") throw std::out_of_range("asked to crash");
    if (how == "thread") std::thread([] { throw std::runtime_error("read C:\\Users\\someone\\build.json"); }).join();
    if (how == "overflow") std::exit(deeper(0));
    if (how == "abort") std::abort();
}

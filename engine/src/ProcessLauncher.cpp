#include "ProcessLauncher.hpp"

#include <filesystem>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace fs = std::filesystem;

namespace ProcessLauncher {

namespace {
std::vector<std::string>& SelfArgs() {
    static std::vector<std::string> args;
    return args;
}
}  // namespace

void SetSelfArguments(std::vector<std::string> args) { SelfArgs() = std::move(args); }
const std::vector<std::string>& SelfArguments() { return SelfArgs(); }

std::string LaunchSelf(const std::vector<std::string>& args, const std::string& logFile) {
    const std::string self = SelfPath();
    if (self.empty()) return "can't find this program's file";
    std::vector<std::string> all = SelfArgs();
    all.insert(all.end(), args.begin(), args.end());
    return Launch(self, all, logFile);
}

std::string QuoteArgument(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    size_t slashes = 0;
    for (const char c : arg) {
        if (c == '\\') {
            ++slashes;
            continue;
        }
        // Backslashes before a quote are doubled, and the quote escaped.
        out.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, '\\');   // before the closing quote
    out += '"';
    return out;
}

#ifdef _WIN32

namespace {
std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string LastError() {
    const DWORD code = GetLastError();
    char* text = nullptr;
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   code, 0, reinterpret_cast<char*>(&text), 0, nullptr);
    std::string message = text ? text : "error " + std::to_string(code);
    if (text) LocalFree(text);
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r' || message.back() == '.')) message.pop_back();
    return message;
}
}  // namespace

std::string SelfPath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (n == 0) return "";
        if (n < path.size()) {
            path.resize(n);
            return fs::path(path).u8string();
        }
        path.resize(path.size() * 2);
    }
}

std::string Launch(const std::string& program, const std::vector<std::string>& args, const std::string& logFile) {
    std::string line = QuoteArgument(program);
    for (const auto& arg : args) line += " " + QuoteArgument(arg);
    std::wstring command = Wide(line);

    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE log = CreateFileW(fs::u8path(logFile).wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) return "cannot write " + logFile + ": " + LastError();

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = nullptr;
    startup.hStdOutput = log;
    startup.hStdError = log;
    PROCESS_INFORMATION process{};
    // No console window of its own; the game opens its window as usual.
    const BOOL started = CreateProcessW(fs::u8path(program).wstring().c_str(), command.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &process);
    const std::string error = started ? "" : "cannot start " + program + ": " + LastError();
    CloseHandle(log);
    if (started) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    return error;
}

#else

std::string SelfPath() {
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string path(size, '\0');
    if (_NSGetExecutablePath(path.data(), &size) != 0) return "";
    std::error_code ec;
    const fs::path real = fs::canonical(path.c_str(), ec);
    return ec ? std::string(path.c_str()) : real.u8string();
#else
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    return ec ? "" : self.u8string();
#endif
}

std::string Launch(const std::string& program, const std::vector<std::string>& args, const std::string& logFile) {
    if (access(program.c_str(), X_OK) != 0) return "cannot start " + program + ": " + std::strerror(errno);
    const int log = open(logFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (log < 0) return "cannot write " + logFile + ": " + std::strerror(errno);

    // Everything the child needs is made before fork.
    std::vector<std::string> words{program};
    words.insert(words.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& word : words) argv.push_back(word.data());
    argv.push_back(nullptr);

    // Twice forked: the program is nobody's child here, so nothing has to wait for it.
    const pid_t child = fork();
    if (child < 0) {
        close(log);
        return std::string("cannot start a process: ") + std::strerror(errno);
    }
    if (child == 0) {
        setsid();
        if (fork() != 0) _exit(0);
        dup2(log, STDOUT_FILENO);
        dup2(log, STDERR_FILENO);
        const int none = open("/dev/null", O_RDONLY);
        if (none >= 0) dup2(none, STDIN_FILENO);
        execv(program.c_str(), argv.data());
        _exit(127);
    }
    close(log);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    return "";
}

#endif

}  // namespace ProcessLauncher

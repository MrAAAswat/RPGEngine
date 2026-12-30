#include "ProcessLauncher.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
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
#include <csignal>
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

// What a program wrote, from the files it wrote it to.
class FileJob : public Job {
public:
    explicit FileJob(std::string file) : m_File(std::move(file)) {}
    std::string Output() const override { return Text(m_File); }
    std::string Errors() const override { return Text(m_File + ".err"); }

private:
    static std::string Text(const std::string& file) {
        std::ifstream in(fs::u8path(file), std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    std::string m_File;
};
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

namespace {

HANDLE Inherited(const std::string& file) {
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    return CreateFileW(fs::u8path(file).wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

// The new process, or null with `error`. One file for both, if `errFile` is "".
HANDLE Create(const std::string& program, const std::vector<std::string>& args, const std::string& outFile,
              const std::string& errFile, std::string& error) {
    std::string line = QuoteArgument(program);
    for (const auto& arg : args) line += " " + QuoteArgument(arg);
    std::wstring command = Wide(line);

    const HANDLE out = Inherited(outFile);
    if (out == INVALID_HANDLE_VALUE) {
        error = "cannot write " + outFile + ": " + LastError();
        return nullptr;
    }
    const HANDLE err = errFile.empty() ? out : Inherited(errFile);
    if (err == INVALID_HANDLE_VALUE) {
        error = "cannot write " + errFile + ": " + LastError();
        CloseHandle(out);
        return nullptr;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = nullptr;
    startup.hStdOutput = out;
    startup.hStdError = err;
    PROCESS_INFORMATION process{};
    // No console window of its own; the game opens its window as usual.
    const BOOL started = CreateProcessW(fs::u8path(program).wstring().c_str(), command.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &process);
    if (!started) error = "cannot start " + program + ": " + LastError();
    CloseHandle(out);
    if (err != out) CloseHandle(err);
    if (!started) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}

class Process : public FileJob {
public:
    Process(HANDLE process, std::string file) : FileJob(std::move(file)), m_Process(process) {}
    ~Process() override { CloseHandle(m_Process); }
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    bool Done() override { return WaitForSingleObject(m_Process, 0) == WAIT_OBJECT_0; }
    int Code() const override {
        DWORD code = 0;
        return GetExitCodeProcess(m_Process, &code) ? static_cast<int>(code) : -1;
    }

private:
    HANDLE m_Process;
};

}  // namespace

std::string Launch(const std::string& program, const std::vector<std::string>& args, const std::string& logFile) {
    std::string error;
    if (const HANDLE process = Create(program, args, logFile, "", error)) CloseHandle(process);
    return error;
}

std::unique_ptr<Job> Run(const std::string& program, const std::vector<std::string>& args, const std::string& outputFile,
                         std::string& error) {
    const HANDLE process = Create(program, args, outputFile, outputFile + ".err", error);
    if (!process) return nullptr;
    return std::make_unique<Process>(process, outputFile);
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

namespace {
class Process : public FileJob {
public:
    Process(pid_t pid, std::string file) : FileJob(std::move(file)), m_Pid(pid) {}
    bool Done() override {
        if (m_Done) return true;
        int status = 0;
        const pid_t ended = waitpid(m_Pid, &status, WNOHANG);
        if (ended == 0 || (ended < 0 && errno == EINTR)) return false;
        m_Done = true;
        if (ended == m_Pid) m_Code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        return true;
    }
    int Code() const override { return m_Code; }

private:
    pid_t m_Pid;
    bool m_Done = false;
    int m_Code = -1;
};
}  // namespace

std::unique_ptr<Job> Run(const std::string& program, const std::vector<std::string>& args, const std::string& outputFile,
                         std::string& error) {
    if (access(program.c_str(), X_OK) != 0) {
        error = "cannot start " + program + ": " + std::strerror(errno);
        return nullptr;
    }
    const std::string errFile = outputFile + ".err";
    const int out = open(outputFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    const int err = out < 0 ? -1 : open(errFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (err < 0) {
        error = "cannot write " + (out < 0 ? outputFile : errFile) + ": " + std::strerror(errno);
        if (out >= 0) close(out);
        return nullptr;
    }
    std::vector<std::string> words{program};
    words.insert(words.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& word : words) argv.push_back(word.data());
    argv.push_back(nullptr);
    std::signal(SIGCHLD, SIG_DFL);   // ignored (inherited so), its exit code would be lost
    const pid_t child = fork();
    if (child == 0) {
        setsid();   // goes on when this program ends
        dup2(out, STDOUT_FILENO);
        dup2(err, STDERR_FILENO);
        const int none = open("/dev/null", O_RDONLY);
        if (none >= 0) dup2(none, STDIN_FILENO);
        execv(program.c_str(), argv.data());
        _exit(127);
    }
    if (child < 0) error = std::string("cannot start a process: ") + std::strerror(errno);
    close(out);
    close(err);
    if (child < 0) return nullptr;
    return std::make_unique<Process>(child, outputFile);
}

#endif

}  // namespace ProcessLauncher

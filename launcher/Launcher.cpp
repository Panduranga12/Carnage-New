#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <cstring>
#include <unistd.h>
#endif

namespace {

constexpr int TORCH_SEARCH_DEPTH = 6;
#ifdef _WIN32
constexpr const char* TORCH_MARKER = "torch_cpu.dll";
#else
constexpr const char* TORCH_MARKER = "libtorch_cpu.so";
#endif

bool IsTorchLibDirectory(const std::filesystem::path& directory) {
    std::error_code ec;
    return std::filesystem::is_regular_file(directory / TORCH_MARKER, ec);
}

std::optional<std::filesystem::path> FindNearbyTorchLib(const std::filesystem::path& startDir) {
    auto dir = startDir;
    for (int level = 0; level < TORCH_SEARCH_DEPTH; ++level) {
        auto candidate = dir / "torch-archive" / "torch" / "lib";
        if (IsTorchLibDirectory(candidate))
            return candidate;

        auto parent = dir.parent_path();
        if (parent == dir)
            break;
        dir = std::move(parent);
    }
    return std::nullopt;
}

#ifdef _WIN32

std::optional<std::wstring> GetEnvVar(const wchar_t* name) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) return std::nullopt;
    std::wstring val(size, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, val.data(), size);
    if (written == 0 || written >= size) return std::nullopt;
    val.resize(written);
    return val;
}

std::optional<std::filesystem::path> FindDefaultTorchLib() {
    auto localAppData = GetEnvVar(L"LOCALAPPDATA");
    if (!localAppData) return std::nullopt;
    auto candidate = std::filesystem::path(*localAppData) / "RLBot5" / "bots" / "torch-archive" / "torch" / "lib";
    return IsTorchLibDirectory(candidate) ? std::optional<std::filesystem::path>(std::move(candidate)) : std::nullopt;
}

std::optional<std::filesystem::path> GetLauncherPath() {
    std::wstring buf(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size()) return std::nullopt;
    buf.resize(len);
    return std::filesystem::path(std::move(buf));
}

bool PrependTorchToPath(const std::filesystem::path& torchLib) {
    std::wstring updated = torchLib.native();
    if (auto cur = GetEnvVar(L"PATH"); cur && !cur->empty())
        updated += L";" + *cur;
    return SetEnvironmentVariableW(L"PATH", updated.c_str()) != FALSE;
}

std::wstring QuoteArg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
        return arg;
    std::wstring out = L"\"";
    std::size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
            continue;
        }
        if (ch == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(ch);
        }
        backslashes = 0;
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring BuildChildCommandLine(const std::filesystem::path& corePath) {
    std::wstring cmd = QuoteArg(corePath.native());
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return cmd;
    for (int i = 1; i < argc; ++i) {
        cmd.push_back(L' ');
        cmd += QuoteArg(argv[i]);
    }
    LocalFree(argv);
    return cmd;
}

int LaunchCore(const std::filesystem::path& launcherPath, const std::filesystem::path& corePath) {
    std::wstring cmdLine = BuildChildCommandLine(corePath);
    const std::wstring workDir = launcherPath.parent_path().native();

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    if (!CreateProcessW(
            corePath.c_str(),
            cmdLine.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_SUSPENDED,
            nullptr,
            workDir.c_str(),
            &si,
            &pi)) {
        std::wcerr << L"CarnageNew launcher: CreateProcessW failed (" << GetLastError() << L")\n";
        return EXIT_FAILURE;
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobInfo{};
        jobInfo.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jobInfo, sizeof(jobInfo))
            || !AssignProcessToJobObject(job, pi.hProcess)) {
            CloseHandle(job);
            job = nullptr;
        }
    }

    if (ResumeThread(pi.hThread) == static_cast<DWORD>(-1)) {
        TerminateProcess(pi.hProcess, EXIT_FAILURE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (job) CloseHandle(job);
        return EXIT_FAILURE;
    }

    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exitCode = EXIT_FAILURE;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);
    return static_cast<int>(exitCode);
}

#else

std::optional<std::filesystem::path> FindDefaultTorchLib() {
    std::filesystem::path dataHome;
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
        dataHome = xdg;
    else if (const char* home = std::getenv("HOME"); home && *home)
        dataHome = std::filesystem::path(home) / ".local" / "share";
    else
        return std::nullopt;

    auto candidate = dataHome / "RLBot5" / "bots" / "torch-archive" / "torch" / "lib";
    return IsTorchLibDirectory(candidate) ? std::optional<std::filesystem::path>(std::move(candidate)) : std::nullopt;
}

std::optional<std::filesystem::path> GetLauncherPath(const char* argv0) {
    std::error_code ec;
    auto path = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) return path;
    if (!argv0) return std::nullopt;
    path = std::filesystem::absolute(argv0, ec);
    return ec ? std::nullopt : std::optional<std::filesystem::path>(std::move(path));
}

bool PrependTorchToPath(const std::filesystem::path& torchLib) {
    std::string updated = torchLib.string();
    if (const char* cur = std::getenv("LD_LIBRARY_PATH"); cur && *cur)
        updated += ":" + std::string(cur);
    return setenv("LD_LIBRARY_PATH", updated.c_str(), 1) == 0;
}

int LaunchCore(const std::filesystem::path& corePath, int argc, char** argv) {
    std::string coreArg = corePath.string();
    std::vector<char*> childArgs;
    childArgs.reserve(static_cast<std::size_t>(argc) + 1);
    childArgs.push_back(coreArg.data());
    for (int i = 1; i < argc; ++i)
        childArgs.push_back(argv[i]);
    childArgs.push_back(nullptr);

    execv(corePath.c_str(), childArgs.data());
    std::cerr << "CarnageNew launcher: execv failed: " << std::strerror(errno) << '\n';
    return EXIT_FAILURE;
}

#endif

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    auto launcherPath = GetLauncherPath();
#else
    auto launcherPath = GetLauncherPath(argc > 0 ? argv[0] : nullptr);
#endif
    if (!launcherPath) {
        std::cerr << "CarnageNew launcher: could not determine launcher path.\n";
        return EXIT_FAILURE;
    }

    const auto launcherDir = launcherPath->parent_path();
#ifdef _WIN32
    const auto corePath = launcherDir / "000-runtime" / "CarnageCore.exe";
#else
    const auto corePath = launcherDir / "000-runtime" / "CarnageCore";
#endif

    std::error_code ec;
    if (!std::filesystem::is_regular_file(corePath, ec)) {
        std::cerr << "CarnageNew launcher: core binary not found at " << corePath << '\n';
        return EXIT_FAILURE;
    }

    auto torchLib = FindNearbyTorchLib(launcherDir);
    if (!torchLib)
        torchLib = FindDefaultTorchLib();
    if (!torchLib) {
        std::cerr << "CarnageNew launcher: could not find RLBot torch-archive runtime.\n";
        return EXIT_FAILURE;
    }
    if (!PrependTorchToPath(*torchLib)) {
        std::cerr << "CarnageNew launcher: failed to configure Torch library path.\n";
        return EXIT_FAILURE;
    }

#ifdef _WIN32
    return LaunchCore(*launcherPath, corePath);
#else
    return LaunchCore(corePath, argc, argv);
#endif
}

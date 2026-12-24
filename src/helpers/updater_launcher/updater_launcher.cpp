// Clean-room C++ reimplementation of updater_launcher.exe (x64, Windows GUI)
// Supports Squirrel/Phoenix launcher flags (--processStart, --processStartAndWait,
// --process-start-args, -a, --update, --check), sets DISCORD_LAUNCHER_INVOKED_AT_MS,
// and launches Discord.exe.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;

namespace {

static fs::path ResolveTargetExe(const fs::path& base_dir, const std::wstring& exe_name) {
    fs::path direct = base_dir / exe_name;
    if (fs::exists(direct)) return direct;

    std::vector<fs::path> app_dirs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(base_dir, ec)) {
        if (entry.is_directory()) {
            auto name = entry.path().filename().wstring();
            if (name.rfind(L"app-", 0) == 0 && fs::exists(entry.path() / exe_name)) {
                app_dirs.push_back(entry.path());
            }
        }
    }
    if (!app_dirs.empty()) {
        std::sort(app_dirs.begin(), app_dirs.end());
        return app_dirs.back() / exe_name;
    }
    return {};
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();
    std::wstring invoked_at = std::to_wstring(now_ms);
    SetEnvironmentVariableW(L"DISCORD_LAUNCHER_INVOKED_AT_MS", invoked_at.c_str());

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    std::wstring target_name = L"Discord.exe";
    std::wstring extra_args;
    bool wait_for_exit = false;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if ((a == L"--processStart" || a == L"--processStartAndWait") && i + 1 < argc) {
            target_name = argv[++i];
            wait_for_exit = (a == L"--processStartAndWait");
        } else if ((a == L"--process-start-args" || a == L"-a") && i + 1 < argc) {
            extra_args = argv[++i];
        } else if (a == L"--check" || a == L"--checkForUpdate" || a == L"--updateSelf") {
            if (argv) LocalFree(argv);
            return 0;
        }
    }
    if (argv) LocalFree(argv);

    wchar_t self_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self_path, MAX_PATH);
    fs::path base_dir = fs::path(self_path).parent_path();

    fs::path exe_path = ResolveTargetExe(base_dir, target_name);
    if (exe_path.empty()) {
        return 1;
    }

    std::wstring cmd = L"\"" + exe_path.wstring() + L"\"";
    if (!extra_args.empty()) {
        cmd += L" " + extra_args;
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe_path.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        exe_path.parent_path().c_str(), &si, &pi)) {
        return 1;
    }

    DWORD exit_code = 0;
    if (wait_for_exit) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &exit_code);
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(exit_code);
}

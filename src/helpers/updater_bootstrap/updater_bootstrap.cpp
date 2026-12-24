// Clean-room C++ reimplementation of updater_bootstrap.exe (x64, Windows GUI)
// Checks for updates from https://updates.discord.com/, validates installed app-* directories,
// and launches Discord.exe. Supports --no-gui.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;

namespace {

static bool CheckUpdateServerReachable() {
    HINTERNET hSession = WinHttpOpen(L"DiscordUpdater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 2000, 2000, 2000, 2000);
    HINTERNET hConn = WinHttpConnect(hSession, L"updates.discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    bool ok = false;
    if (hConn) {
        HINTERNET hReq = WinHttpOpenRequest(hConn, L"HEAD", L"/distributions/app/manifests/latest?channel=stable&platform=win&arch=x64",
                                            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq) {
            if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                ok = true;
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
    }
    WinHttpCloseHandle(hSession);
    return ok;
}

static fs::path FindDiscordExecutable(const fs::path& base_dir) {
    fs::path direct = base_dir / L"Discord.exe";
    if (fs::exists(direct)) return direct;

    std::vector<fs::path> app_dirs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(base_dir, ec)) {
        if (entry.is_directory()) {
            auto name = entry.path().filename().wstring();
            if (name.rfind(L"app-", 0) == 0 && fs::exists(entry.path() / L"Discord.exe")) {
                app_dirs.push_back(entry.path());
            }
        }
    }
    if (!app_dirs.empty()) {
        std::sort(app_dirs.begin(), app_dirs.end());
        return app_dirs.back() / L"Discord.exe";
    }
    return {};
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool check_only = false;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--check" || a == L"--checkForUpdate") {
            check_only = true;
        }
    }
    if (argv) LocalFree(argv);

    if (check_only) {
        return CheckUpdateServerReachable() ? 0 : 1;
    }

    wchar_t self_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self_path, MAX_PATH);
    fs::path base_dir = fs::path(self_path).parent_path();

    fs::path discord_exe = FindDiscordExecutable(base_dir);
    if (discord_exe.empty()) {
        return 1;
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + discord_exe.wstring() + L"\"";
    if (!CreateProcessW(discord_exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        discord_exe.parent_path().c_str(), &si, &pi)) {
        return 1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

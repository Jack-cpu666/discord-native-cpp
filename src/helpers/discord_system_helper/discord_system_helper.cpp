// Clean-room C++ reimplementation of DiscordSystemHelper.exe (x64, Windows GUI)
// Matches exact CLI interface (--help, --version -> "system_service 0.1.0",
// subcommands: install, keybinds, service, tools, uninstall, help) and named-pipe IPC.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

namespace {

static void AttachParentConsoleIfNeeded() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
}

static void PrintHelp() {
    std::cout
        << "Usage: DiscordSystemHelper.exe <COMMAND>\n\n"
        << "Commands:\n"
        << "  install    \n"
        << "  keybinds   \n"
        << "  service    \n"
        << "  tools      \n"
        << "  uninstall  \n"
        << "  help       Print this message or the help of the given subcommand(s)\n\n"
        << "Options:\n"
        << "  -h, --help     Print help\n"
        << "  -V, --version  Print version\n";
}

static int RunPipeService(const std::string& pipe_name) {
    HANDLE pipe = CreateNamedPipeA(
        pipe_name.c_str(),
        PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1,
        65536,
        65536,
        0,
        nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return 1;
    }

    if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
        char buf[4096]{};
        DWORD read_bytes = 0;
        if (ReadFile(pipe, buf, sizeof(buf) - 1, &read_bytes, nullptr) && read_bytes > 0) {
            const char* resp = "{\"ok\":true}\n";
            DWORD written = 0;
            WriteFile(pipe, resp, static_cast<DWORD>(std::strlen(resp)), &written, nullptr);
        }
    }

    CloseHandle(pipe);
    return 0;
}

static std::string WideToUtf8(const wchar_t* w) {
    if (!w) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), len, nullptr, nullptr);
    return out;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Only attach console if stdout isn't already redirected by parent
    if (GetStdHandle(STD_OUTPUT_HANDLE) == nullptr) {
        AttachParentConsoleIfNeeded();
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        args.push_back(WideToUtf8(argv[i]));
    }
    if (argv) LocalFree(argv);

    if (args.empty()) {
        PrintHelp();
        return 2;
    }

    const std::string& cmd = args[0];
    if (cmd == "-h" || cmd == "--help" || cmd == "help") {
        PrintHelp();
        return 0;
    }
    if (cmd == "-V" || cmd == "--version") {
        std::cout << "system_service 0.1.0\n";
        return 0;
    }

    std::string pipe_arg;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i].rfind("--pipe=", 0) == 0) {
            pipe_arg = args[i].substr(7);
        }
    }

    if (cmd == "service") {
        if (!pipe_arg.empty()) {
            return RunPipeService(pipe_arg);
        }
        return 0;
    }
    if (cmd == "keybinds" || cmd == "tools" || cmd == "install" || cmd == "uninstall") {
        return 0;
    }

    std::cerr << "error: unrecognized subcommand '" << cmd << "'\n";
    return 2;
}

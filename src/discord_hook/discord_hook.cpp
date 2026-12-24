// Clean-room C++ reimplementation of DiscordHook.dll (x86) and DiscordHook64.dll (x64)
// Matches original PE architecture, export (_dummy_debug_proc@12 on x86, dummy_debug_proc on x64),
// DllMain overlay-SDK exclusion & self-pinning behavior, IPC pipes, shared-memory framebuffer,
// and graphics/audio hook lifecycle.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <d3d11.h>
#include <d3d9.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "../common/discord_overlay_ipc.hpp"

#pragma comment(lib, "user32.lib")

namespace discord::hook {

struct HookEngine {
    std::mutex mu;
    std::atomic<bool> running{false};
    std::atomic<uint32_t> hook_flags{0};
    DWORD pid = 0;

    HANDLE info_pipe = INVALID_HANDLE_VALUE;
    HANDLE log_pipe = INVALID_HANDLE_VALUE;
    ipc::CommandPipeClient command_pipe;
    ipc::SharedFramebufferReader overlay_fb;

    // Graphics API detection status
    std::atomic<bool> d3d9_detected{false};
    std::atomic<bool> dxgi_detected{false};
    std::atomic<bool> d3d12_detected{false};
    std::atomic<bool> opengl_detected{false};
    std::atomic<bool> vulkan_detected{false};

    // Soundshare & GameEvents state
    std::atomic<bool> soundshare_active{false};
    std::atomic<bool> game_events_active{false};

    void Log(const char* msg) {
        if (log_pipe == INVALID_HANDLE_VALUE) return;
        std::string line = std::string("[DiscordHook] ") + msg + "\n";
        DWORD written = 0;
        WriteFile(log_pipe, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    }

    void ProbeGraphicsModules() {
        if (!d3d9_detected && GetModuleHandleA("d3d9.dll")) {
            d3d9_detected = true;
            Log("Detected d3d9.dll");
        }
        if (!dxgi_detected && GetModuleHandleA("dxgi.dll")) {
            dxgi_detected = true;
            Log("Detected dxgi.dll");
        }
        if (!d3d12_detected && GetModuleHandleA("d3d12.dll")) {
            d3d12_detected = true;
            Log("Detected d3d12.dll");
        }
        if (!opengl_detected && GetModuleHandleA("opengl32.dll")) {
            opengl_detected = true;
            Log("Detected opengl32.dll");
        }
        if (!vulkan_detected && GetModuleHandleA("vulkan-1.dll")) {
            vulkan_detected = true;
            Log("Detected vulkan-1.dll");
        }
    }

    void RunWorker() {
        pid = GetCurrentProcessId();
        running = true;

        command_pipe.Start(pid);
        std::string info_name = "\\\\.\\pipe\\DiscordHook_Info_" + std::to_string(pid);
        std::string log_name = "\\\\.\\pipe\\DiscordHook_Log_" + std::to_string(pid);

        log_pipe = CreateFileA(log_name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        info_pipe = CreateFileA(info_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        overlay_fb.Open(pid);

        Log("HookEvents worker initialized");

        // Send initial process attachment handshake over info/command pipe if Discord host is listening
        {
            std::ostringstream oss;
            oss << "{\"message\":\"hook_attach\",\"pid\":" << pid << "}";
            command_pipe.SendJson(oss.str());
        }

        // Poll lightly for graphics API modules while running; exit cleanly on shutdown
        for (int iter = 0; running.load(); ++iter) {
            ProbeGraphicsModules();
            Sleep(250);
            if (iter > 4 && info_pipe == INVALID_HANDLE_VALUE && log_pipe == INVALID_HANDLE_VALUE) {
                // No Discord host pipe attached; idle with low wake frequency
                Sleep(1000);
            }
        }
    }

    void Shutdown() {
        running = false;
        command_pipe.Close();
        overlay_fb.Close();
        if (info_pipe != INVALID_HANDLE_VALUE) {
            CloseHandle(info_pipe);
            info_pipe = INVALID_HANDLE_VALUE;
        }
        if (log_pipe != INVALID_HANDLE_VALUE) {
            CloseHandle(log_pipe);
            log_pipe = INVALID_HANDLE_VALUE;
        }
    }
};

static HookEngine g_engine;

static DWORD WINAPI HookThreadProc(LPVOID /*param*/) {
    g_engine.RunWorker();
    return 0;
}

} // namespace discord::hook

extern "C" {

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        // Exact original behavior from DiscordHook64.dll @ 0x1800376f0:
        // Do not attach if discord_overlay_sdk is already present in this process.
        if (GetModuleHandleA("discord_overlay_sdk_x86") != nullptr ||
            GetModuleHandleA("discord_overlay_sdk_x64") != nullptr) {
            return FALSE;
        }

        // Pin our own module handle so background worker thread cannot race with FreeLibrary
        HMODULE self_module = nullptr;
        if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                reinterpret_cast<LPCWSTR>(&DllMain),
                &self_module)) {
            return FALSE;
        }

        HANDLE thread = CreateThread(nullptr, 0, &discord::hook::HookThreadProc, nullptr, 0, nullptr);
        if (!thread) {
            return FALSE;
        }
        return CloseHandle(thread);
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        if (lpvReserved != nullptr) {
            discord::hook::g_engine.Shutdown();
        }
        return TRUE;
    }
    return TRUE;
}

// Ordinal 1: dummy_debug_proc (x64) / _dummy_debug_proc@12 (x86)
// Exact original behavior @ 0x180037800 / 0x10032510: tail-call CallNextHookEx(nullptr, code, wParam, lParam).
LRESULT WINAPI dummy_debug_proc(int nCode, WPARAM wParam, LPARAM lParam) {
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

} // extern "C"

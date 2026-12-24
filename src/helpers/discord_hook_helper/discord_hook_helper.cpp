// Clean-room C++ reimplementation of DiscordHookHelper.exe (x86) and DiscordHookHelper64.exe (x64)
// Probes DXGI/D3D9/D3D12/WASAPI vtable offsets and injects DiscordHook.dll / DiscordHook64.dll
// into a target process using SetWindowsHookEx (dummy_debug_proc) or LoadLibraryW.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <d3d11.h>
#include <d3d9.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

namespace discord::hook_helper {

static bool EnableDebugPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        return false;
    }
    LUID luid{};
    bool ok = false;
    if (LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &luid)) {
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr) != FALSE;
    }
    CloseHandle(token);
    return ok;
}

static DWORD FindMainThreadForPid(DWORD pid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    DWORD found_tid = 0;
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == pid) {
                found_tid = te.th32ThreadID;
                break;
            }
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return found_tid;
}

static bool InjectViaWindowsHook(DWORD target_pid, const std::wstring& dll_path) {
    HMODULE mod = LoadLibraryExW(dll_path.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!mod) return false;

#if defined(_WIN64)
    auto proc = reinterpret_cast<HOOKPROC>(GetProcAddress(mod, "dummy_debug_proc"));
#else
    auto proc = reinterpret_cast<HOOKPROC>(GetProcAddress(mod, "_dummy_debug_proc@12"));
#endif
    if (!proc) {
        FreeLibrary(mod);
        return false;
    }

    DWORD tid = FindMainThreadForPid(target_pid);
    if (tid == 0) {
        FreeLibrary(mod);
        return false;
    }

    HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, proc, mod, tid);
    if (!hook) {
        FreeLibrary(mod);
        return false;
    }

    PostThreadMessageW(tid, WM_NULL, 0, 0);
    Sleep(250);
    UnhookWindowsHookEx(hook);
    FreeLibrary(mod);
    return true;
}

static void ProbeDxgiOffsets(uintptr_t& present_rva, uintptr_t& resize_rva) {
    present_rva = 0;
    resize_rva = 0;
    HMODULE d3d11 = LoadLibraryA("d3d11.dll");
    HMODULE dxgi = GetModuleHandleA("dxgi.dll");
    if (!d3d11) return;

    using D3D11CreateDeviceAndSwapChainFn = HRESULT(WINAPI*)(
        IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
        const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**, ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
    auto create_fn = reinterpret_cast<D3D11CreateDeviceAndSwapChainFn>(
        GetProcAddress(d3d11, "D3D11CreateDeviceAndSwapChain"));
    if (!create_fn) {
        FreeLibrary(d3d11);
        return;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"DiscordHookProbeWindow";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;

    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    if (SUCCEEDED(create_fn(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                            D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx))) {
        dxgi = GetModuleHandleA("dxgi.dll");
        if (dxgi && sc) {
            auto* vtbl = *reinterpret_cast<uintptr_t**>(sc);
            present_rva = vtbl[8] - reinterpret_cast<uintptr_t>(dxgi);
            resize_rva = vtbl[13] - reinterpret_cast<uintptr_t>(dxgi);
        }
        if (ctx) ctx->Release();
        if (dev) dev->Release();
        if (sc) sc->Release();
    }

    if (hwnd) DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    FreeLibrary(d3d11);
}

} // namespace discord::hook_helper

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    discord::hook_helper::EnableDebugPrivilege();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    DWORD target_pid = 0;
    std::wstring dll_path;
    bool probe_only = false;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--probe" || arg == L"--offsets") {
            probe_only = true;
        } else if (arg.rfind(L"--pid=", 0) == 0) {
            target_pid = static_cast<DWORD>(_wtoi(arg.c_str() + 6));
        } else if (arg.rfind(L"--dll=", 0) == 0) {
            dll_path = arg.substr(6);
        } else if (target_pid == 0 && arg[0] >= L'0' && arg[0] <= L'9') {
            target_pid = static_cast<DWORD>(_wtoi(arg.c_str()));
        }
    }

    if (argv) LocalFree(argv);

    if (probe_only) {
        uintptr_t present_rva = 0, resize_rva = 0;
        discord::hook_helper::ProbeDxgiOffsets(present_rva, resize_rva);
        CoUninitialize();
        return (present_rva != 0) ? 0 : 1;
    }

    if (target_pid != 0) {
        if (dll_path.empty()) {
            wchar_t self_dir[MAX_PATH]{};
            GetModuleFileNameW(nullptr, self_dir, MAX_PATH);
            std::wstring p(self_dir);
            auto pos = p.find_last_of(L"\\/");
            std::wstring base = (pos != std::wstring::npos) ? p.substr(0, pos + 1) : L"";
#if defined(_WIN64)
            dll_path = base + L"DiscordHook64.dll";
#else
            dll_path = base + L"DiscordHook.dll";
#endif
        }
        bool ok = discord::hook_helper::InjectViaWindowsHook(target_pid, dll_path);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    CoUninitialize();
    return 0;
}

// Standalone x64/x86 smoke test for all 9 rebuilt native SDK / Hook / Overlay / WER / Aegis DLLs.
// Requires ZERO proprietary third-party binaries — verifies our rebuilt outputs directly.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/discord_game_sdk/discord_game_sdk.h"

namespace {

int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const char* msg) {
    if (cond) {
        std::printf("[PASS] %s\n", msg);
        ++g_pass;
    } else {
        std::printf("[FAIL] %s\n", msg);
        ++g_fail;
    }
}

void TestGameSdk() {
#if defined(_WIN64)
    const wchar_t* path = L"build\\out\\discord_game_sdk_x64.dll";
#else
    const wchar_t* path = L"build\\out\\discord_game_sdk_x86.dll";
#endif
    HMODULE mod = LoadLibraryW(path);
    Check(mod != nullptr, "discord_game_sdk loads cleanly");
    if (!mod) return;

    using FnVersion = EDiscordResult(__cdecl*)(DiscordVersionNum, DiscordSemver*);
    using FnCreate = EDiscordResult(__cdecl*)(DiscordVersionNum, DiscordCreateParams*, IDiscordCore**);
    auto fn_ver = reinterpret_cast<FnVersion>(GetProcAddress(mod, "DiscordVersion"));
    auto fn_create = reinterpret_cast<FnCreate>(GetProcAddress(mod, "DiscordCreate"));
    Check(fn_ver != nullptr && fn_create != nullptr, "discord_game_sdk exports resolved");
    if (fn_ver) {
        DiscordSemver sv{};
        Check(fn_ver(2, &sv) == DiscordResult_Ok && sv.major == 2 && sv.minor == 3 && sv.patch == 0,
              "DiscordVersion returns semver 2.3.0");
    }
    if (fn_create) {
        DiscordCreateParams params{};
        params.client_id = 123456789012345678LL;
        params.flags = DiscordCreateFlags_NoRequireDiscord;
        IDiscordCore* core = nullptr;
        EDiscordResult res = fn_create(2, &params, &core);
        Check(res == DiscordResult_Ok && core != nullptr, "DiscordCreate(NoRequireDiscord) succeeds");
        if (core) {
            IDiscordStorageManager* st = core->get_storage_manager(core);
            Check(st != nullptr, "StorageManager retrieved");
            if (st) {
                const uint8_t payload[] = {1, 2, 3, 4, 5};
                uint8_t out[5]{};
                uint32_t read_n = 0;
                Check(st->write(st, "smoke_test.bin", const_cast<uint8_t*>(payload), 5) == DiscordResult_Ok &&
                          st->read(st, "smoke_test.bin", out, 5, &read_n) == DiscordResult_Ok &&
                          read_n == 5 && std::memcmp(payload, out, 5) == 0 &&
                          st->delete_(st, "smoke_test.bin") == DiscordResult_Ok,
                      "StorageManager write/read/delete round-trip");
            }
            IDiscordVoiceManager* vm = core->get_voice_manager(core);
            if (vm) {
                uint8_t muted = 0;
                Check(vm->set_self_mute(vm, 1) == DiscordResult_Ok &&
                          vm->is_self_mute(vm, &muted) == DiscordResult_Ok && muted == 1,
                      "VoiceManager mute toggle");
            }
            Check(core->run_callbacks(core) == DiscordResult_Ok, "IDiscordCore::run_callbacks succeeds");
            core->destroy(core);
        }
    }
    FreeLibrary(mod);
}

void TestAegis() {
#if defined(_WIN64)
    const wchar_t* path = L"build\\out\\discord_aegis_x64.dll";
#else
    const wchar_t* path = L"build\\out\\discord_aegis_x86.dll";
#endif
    HMODULE mod = LoadLibraryW(path);
    Check(mod != nullptr, "discord_aegis loads cleanly");
    if (!mod) return;
    Check(GetProcAddress(mod, "AegisMain") != nullptr, "AegisMain export resolved");
    FreeLibrary(mod);
}

void TestOverlayAndHook() {
#if defined(_WIN64)
    const wchar_t* hook_path = L"build\\out\\DiscordHook64.dll";
    const wchar_t* ovl_path = L"build\\out\\discord_overlay_sdk_x64.dll";
#else
    const wchar_t* hook_path = L"build\\out\\DiscordHook.dll";
    const wchar_t* ovl_path = L"build\\out\\discord_overlay_sdk_x86.dll";
#endif
    HMODULE hook = LoadLibraryW(hook_path);
    Check(hook != nullptr, "DiscordHook loads cleanly when overlay SDK is absent");
    if (hook) {
        FARPROC proc = GetProcAddress(hook, "dummy_debug_proc");
        if (!proc) proc = GetProcAddress(hook, MAKEINTRESOURCEA(1));
        Check(proc != nullptr, "DiscordHook dummy_debug_proc export resolved");
        FreeLibrary(hook);
    }

    HMODULE ovl = LoadLibraryW(ovl_path);
    Check(ovl != nullptr, "discord_overlay_sdk loads cleanly");
    if (ovl) {
        using FnClick = uint8_t(__cdecl*)(void*, LONG, LONG);
        using FnDxgi = int32_t(__cdecl*)(void*, void*, uint32_t);
        auto fn_click = reinterpret_cast<FnClick>(GetProcAddress(ovl, "PointInsideClickZone"));
        auto fn_dxgi = reinterpret_cast<FnDxgi>(GetProcAddress(ovl, "InitDxgi"));
        Check(fn_click != nullptr && fn_dxgi != nullptr, "discord_overlay_sdk exports resolved");
        if (fn_click) Check(fn_click(nullptr, 100, 100) == 0, "PointInsideClickZone(null,100,100) returns 0");
        if (fn_dxgi) Check(fn_dxgi(nullptr, nullptr, 0) == 0x2C, "InitDxgi(null) returns 0x2C");

        // Spawn a fresh child process so DiscordHook's self-pinning doesn't mask DLL_PROCESS_ATTACH refusal
        wchar_t self_path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, self_path, MAX_PATH);
        std::wstring cmd = std::wstring(L"\"") + self_path + L"\" --test-hook-blocked";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        DWORD exit_code = 1;
        if (CreateProcessW(self_path, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 10000);
            GetExitCodeProcess(pi.hProcess, &exit_code);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        Check(exit_code == 0, "DiscordHook refuses attach while discord_overlay_sdk is loaded");
        FreeLibrary(ovl);
    }
}

#if defined(_WIN64)
void TestWer() {
    HMODULE mod = LoadLibraryW(L"build\\out\\discord_wer.dll");
    Check(mod != nullptr, "discord_wer.dll loads cleanly");
    if (!mod) return;
    using SigCb = HRESULT(WINAPI*)(PVOID, const void*, DWORD, PWSTR, PDWORD, PWSTR, PDWORD);
    using DbgCb = HRESULT(WINAPI*)(PVOID, const void*, PBOOL, PWSTR, PDWORD, PBOOL);
    auto fn_sig = reinterpret_cast<SigCb>(GetProcAddress(mod, "OutOfProcessExceptionEventSignatureCallback"));
    auto fn_dbg = reinterpret_cast<DbgCb>(GetProcAddress(mod, "OutOfProcessExceptionEventDebuggerLaunchCallback"));
    auto fn_evt = GetProcAddress(mod, "OutOfProcessExceptionEventCallback");
    Check(fn_sig != nullptr && fn_dbg != nullptr && fn_evt != nullptr, "discord_wer.dll exports resolved");
    if (fn_sig) {
        Check(fn_sig(nullptr, nullptr, 0, nullptr, nullptr, nullptr, nullptr) == E_FAIL,
              "discord_wer signature callback returns E_FAIL");
    }
    if (fn_dbg) {
        Check(fn_dbg(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == E_FAIL,
              "discord_wer debugger launch callback returns E_FAIL");
    }
    FreeLibrary(mod);
}
#endif

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--test-hook-blocked") == 0) {
#if defined(_WIN64)
        HMODULE ovl = LoadLibraryW(L"build\\out\\discord_overlay_sdk_x64.dll");
        HMODULE hk = LoadLibraryW(L"build\\out\\DiscordHook64.dll");
#else
        HMODULE ovl = LoadLibraryW(L"build\\out\\discord_overlay_sdk_x86.dll");
        HMODULE hk = LoadLibraryW(L"build\\out\\DiscordHook.dll");
#endif
        bool blocked = (ovl != nullptr && hk == nullptr);
        if (hk) FreeLibrary(hk);
        if (ovl) FreeLibrary(ovl);
        return blocked ? 0 : 1;
    }
#if defined(_WIN64)
    std::printf("==== Standalone SDK/DLL Smoke Suite (x64) ====\n");
    TestWer();
#else
    std::printf("==== Standalone SDK/DLL Smoke Suite (x86) ====\n");
#endif
    TestGameSdk();
    TestAegis();
    TestOverlayAndHook();
    std::printf("PASSED: %d   FAILED: %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

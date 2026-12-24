// Clean-room C++ reimplementation of discord_aegis_x64.dll / discord_aegis_x86.dll
// Matches original PE exports (AegisMain @1), registry lookup, Game SDK v2 entitlement check,
// PE import table resolution, and error reporting semantics.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <sstream>
#include <string>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

namespace discord::aegis {

struct AegisContext {
    int64_t client_id;
    uintptr_t original_entry_rva;
    uintptr_t import_table_rva;
    size_t import_table_size;
};

// Minimal Discord Game SDK v2 C ABI needed by AegisMain
using DiscordVersion = int32_t;
using DiscordResult = int32_t;
using DiscordClientId = int64_t;
using DiscordCreateFlags = uint64_t;

struct DiscordCreateParams {
    DiscordClientId client_id;
    DiscordCreateFlags flags;
    void* events;
    void* event_data;
    void* application_events;
    DiscordVersion application_version;
    void* user_events;
    DiscordVersion user_version;
    void* image_events;
    DiscordVersion image_version;
    void* activity_events;
    DiscordVersion activity_version;
    void* relationship_events;
    DiscordVersion relationship_version;
    void* lobby_events;
    DiscordVersion lobby_version;
    void* network_events;
    DiscordVersion network_version;
    void* overlay_events;
    DiscordVersion overlay_version;
    void* storage_events;
    DiscordVersion storage_version;
    void* store_events;
    DiscordVersion store_version;
    void* voice_events;
    DiscordVersion voice_version;
    void* achievement_events;
    DiscordVersion achievement_version;
};

struct IDiscordApplicationManager {
    void(__cdecl* validate_or_exit)(IDiscordApplicationManager* manager,
                                    void* callback_data,
                                    void(__cdecl* callback)(void* callback_data, DiscordResult result));
    void(__cdecl* get_current_locale)(IDiscordApplicationManager* manager, char* locale);
    void(__cdecl* get_current_branch)(IDiscordApplicationManager* manager, char* branch);
    void(__cdecl* get_oauth2_token)(IDiscordApplicationManager* manager,
                                    void* callback_data,
                                    void(__cdecl* callback)(void* callback_data, DiscordResult result, void* token));
    void(__cdecl* get_ticket)(IDiscordApplicationManager* manager,
                              void* callback_data,
                              void(__cdecl* callback)(void* callback_data, DiscordResult result, const char* data));
};

struct IDiscordCore {
    void(__cdecl* destroy)(IDiscordCore* core);
    DiscordResult(__cdecl* run_callbacks)(IDiscordCore* core);
    void(__cdecl* set_log_hook)(IDiscordCore* core, int32_t min_level, void* hook_data,
                                void(__cdecl* hook)(void*, int32_t, const char*));
    IDiscordApplicationManager*(__cdecl* get_application_manager)(IDiscordCore* core);
};

using DiscordCreateFn = DiscordResult(__cdecl*)(DiscordVersion version,
                                                DiscordCreateParams* params,
                                                IDiscordCore** result);

static std::string FormatLastErrorMessage() {
    DWORD err = GetLastError();
    std::ostringstream oss;
    oss << err;
    char buffer[4096]{};
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM,
        nullptr,
        err,
        0,
        buffer,
        static_cast<DWORD>(sizeof(buffer)),
        nullptr);
    if (len != 0) {
        oss << ": " << buffer;
    }
    return oss.str();
}

[[noreturn]] static void FatalInternalError(int code) {
    std::ostringstream oss;
    oss << "Internal Error " << code << "\n" << FormatLastErrorMessage() << "\n";
    MessageBoxA(nullptr, oss.str().c_str(), "Fatal Error", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    ExitProcess(1);
}

static void QueryGameSdkPath(wchar_t* out_path, DWORD* out_size_bytes) {
    const std::wstring reg_subkey = L"Software\\Discord\\Modules\\discord_game_sdk\\2";
#if defined(_WIN64)
    const wchar_t* value_name = L"Path_x64";
#else
    const wchar_t* value_name = L"Path_x86";
#endif
    LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER,
        reg_subkey.c_str(),
        value_name,
        RRF_RT_REG_SZ,
        nullptr,
        out_path,
        out_size_bytes);
    if (status != ERROR_SUCCESS) {
        FatalInternalError(0x61);
    }
}

static void ResolveImageImports(uintptr_t module_base, const AegisContext* ctx) {
    if (ctx->import_table_size == 0) {
        return;
    }

    auto* desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(module_base + ctx->import_table_rva);
    const auto* end = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(
        reinterpret_cast<uintptr_t>(desc) + ctx->import_table_size);

    for (; desc < end && desc->OriginalFirstThunk != 0; ++desc) {
        const char* lib_name = reinterpret_cast<const char*>(module_base + desc->Name);
        HMODULE mod = LoadLibraryA(lib_name);
        if (!mod) {
            std::ostringstream oss;
            oss << "Failed to load \"" << lib_name << "\"\n" << FormatLastErrorMessage();
            MessageBoxA(nullptr, oss.str().c_str(), "Fatal Error", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
            ExitProcess(1);
        }

        auto* orig_thunk = reinterpret_cast<const IMAGE_THUNK_DATA*>(module_base + desc->OriginalFirstThunk);
        auto* iat_entry = reinterpret_cast<uintptr_t*>(module_base + desc->FirstThunk);

        for (; orig_thunk->u1.AddressOfData != 0; ++orig_thunk, ++iat_entry) {
            DWORD old_protect = 0;
            if (!VirtualProtect(iat_entry, sizeof(uintptr_t), PAGE_READWRITE, &old_protect)) {
                FatalInternalError(0x91);
            }

            FARPROC proc = nullptr;
            if (IMAGE_SNAP_BY_ORDINAL(orig_thunk->u1.Ordinal)) {
                proc = GetProcAddress(mod, reinterpret_cast<LPCSTR>(IMAGE_ORDINAL(orig_thunk->u1.Ordinal)));
                if (!proc) {
                    FatalInternalError(0x98);
                }
            } else {
                const auto* import_by_name =
                    reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(module_base + orig_thunk->u1.AddressOfData);
                proc = GetProcAddress(mod, reinterpret_cast<LPCSTR>(import_by_name->Name));
                if (!proc) {
                    FatalInternalError(0xA2);
                }
            }

            *iat_entry = reinterpret_cast<uintptr_t>(proc);

            DWORD unused_protect = 0;
            if (!VirtualProtect(iat_entry, sizeof(uintptr_t), old_protect, &unused_protect)) {
                FatalInternalError(0xAA);
            }
        }
    }
}

using EntryPointFn = void(*)();

struct ValidateState {
    bool completed = false;
    EntryPointFn entry_point = nullptr;
};

struct ValidateCallbackPayload {
    const AegisContext* ctx;
    ValidateState* state;
};

static void __cdecl OnValidateOrExit(void* callback_data, DiscordResult result) {
    if (result != 0) {
        ExitProcess(3);
    }

    auto* payload = static_cast<ValidateCallbackPayload*>(callback_data);
    HMODULE main_module = GetModuleHandleA(nullptr);
    if (!main_module) {
        FatalInternalError(0x69);
    }

    MODULEINFO mod_info{};
    if (!K32GetModuleInformation(GetCurrentProcess(), main_module, &mod_info, sizeof(mod_info))) {
        FatalInternalError(0x6E);
    }

    const auto base = reinterpret_cast<uintptr_t>(mod_info.lpBaseOfDll);
    ResolveImageImports(base, payload->ctx);
    payload->state->entry_point = reinterpret_cast<EntryPointFn>(base + payload->ctx->original_entry_rva);
    payload->state->completed = true;
}

} // namespace discord::aegis

extern "C" {

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD /*fdwReason*/, LPVOID /*lpvReserved*/) {
    return TRUE;
}

void AegisMain(void* /*unused1*/, discord::aegis::AegisContext* ctx, void* /*unused3*/) {
    using namespace discord::aegis;

    wchar_t sdk_path[MAX_PATH]{};
    DWORD sdk_path_bytes = static_cast<DWORD>(sizeof(sdk_path));
    QueryGameSdkPath(sdk_path, &sdk_path_bytes);

    HMODULE sdk_mod = LoadLibraryW(sdk_path);
    if (!sdk_mod) {
        FatalInternalError(0xD6);
    }

    auto create_fn = reinterpret_cast<DiscordCreateFn>(GetProcAddress(sdk_mod, "DiscordCreate"));
    if (!create_fn) {
        FatalInternalError(0xDB);
    }

    DiscordCreateParams params{};
    params.client_id = ctx->client_id;
    params.flags = 0;
    params.application_version = 1;
    params.user_version = 1;
    params.image_version = 1;
    params.activity_version = 1;
    params.relationship_version = 1;
    params.lobby_version = 1;
    params.network_version = 1;
    params.overlay_version = 1;
    params.storage_version = 1;
    params.store_version = 1;
    params.voice_version = 1;
    params.achievement_version = 1;

    IDiscordCore* core = nullptr;
    DiscordResult res = create_fn(2, &params, &core);
    if (res != 0 || !core) {
        FatalInternalError(0xE7);
    }

    IDiscordApplicationManager* app_mgr = core->get_application_manager(core);
    if (!app_mgr) {
        FatalInternalError(0xEC);
    }

    ValidateState state{};
    ValidateCallbackPayload payload{ctx, &state};
    app_mgr->validate_or_exit(app_mgr, &payload, &OnValidateOrExit);

    while (!state.completed) {
        if (core->run_callbacks(core) != 0) {
            FatalInternalError(0xF9);
        }
        Sleep(33); // 0x21 ms
    }

    core->destroy(core);
    if (state.entry_point) {
        state.entry_point();
    }
}

} // extern "C"

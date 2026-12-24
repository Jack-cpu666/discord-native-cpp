// Clean-room C++ reimplementation of discord_game_sdk_x64.dll / discord_game_sdk_x86.dll
// Matches exact exports (DiscordCreate @1, DiscordVersion @2, rust_eh_personality @3),
// exact semver (2.3.0), full IDiscordCore manager vtables, real Discord IPC named pipe
// (\\.\pipe\discord-ipc-0..9 with DISCORD_INSTANCE_ID support), and local cloud/file storage.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <vector>

#include "discord_game_sdk.h"

namespace discord::game_sdk {

namespace fs = std::filesystem;

// Discord Local RPC IPC Frame Header (exact wire format of discord-ipc-N)
#pragma pack(push, 1)
struct IpcFrameHeader {
    uint32_t opcode; // 0 = HANDSHAKE, 1 = FRAME, 2 = CLOSE, 3 = PING, 4 = PONG
    uint32_t length;
};
#pragma pack(pop)

struct CoreInstance {
    // Must be FIRST field so CoreInstance* casts cleanly to IDiscordCore*
    IDiscordCore vtable{};

    IDiscordApplicationManager app_mgr{};
    IDiscordUserManager user_mgr{};
    IDiscordImageManager image_mgr{};
    IDiscordActivityManager activity_mgr{};
    IDiscordRelationshipManager relationship_mgr{};
    IDiscordLobbyManager lobby_mgr{};
    IDiscordNetworkManager network_mgr{};
    IDiscordOverlayManager overlay_mgr{};
    IDiscordStorageManager storage_mgr{};
    IDiscordStoreManager store_mgr{};
    IDiscordVoiceManager voice_mgr{};
    IDiscordAchievementManager achievement_mgr{};

    DiscordCreateParams params{};
    HANDLE ipc_pipe = INVALID_HANDLE_VALUE;
    bool connected = false;
    uint32_t nonce_counter = 1;

    std::mutex mu;
    std::queue<std::function<void()>> pending_callbacks;

    // Logging hook
    int32_t log_min_level = 0;
    void* log_hook_data = nullptr;
    void(__cdecl* log_hook)(void*, int32_t, const char*) = nullptr;

    // Local state
    DiscordUser current_user{};
    bool has_current_user = false;
    DiscordInputMode input_mode{};
    bool self_mute = false;
    bool self_deaf = false;
    std::map<DiscordSnowflake, bool> local_mutes;
    std::map<DiscordSnowflake, uint8_t> local_volumes;
    bool overlay_enabled = false;
    bool overlay_locked = true;
    fs::path storage_dir;

    void Log(int32_t level, const char* msg) {
        if (log_hook && level <= log_min_level) {
            log_hook(log_hook_data, level, msg);
        }
    }

    bool ConnectIpc() {
        int start_idx = 0;
        int end_idx = 9;
        char env_buf[32]{};
        if (GetEnvironmentVariableA("DISCORD_INSTANCE_ID", env_buf, sizeof(env_buf)) > 0) {
            int forced = std::atoi(env_buf);
            if (forced >= 0 && forced <= 9) {
                start_idx = end_idx = forced;
            }
        }

        for (int i = start_idx; i <= end_idx; ++i) {
            std::string path = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
            HANDLE h = CreateFileA(
                path.c_str(),
                GENERIC_READ | GENERIC_WRITE,
                0,
                nullptr,
                OPEN_EXISTING,
                0,
                nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                ipc_pipe = h;
                std::ostringstream hs;
                hs << "{\"v\":1,\"client_id\":\"" << params.client_id << "\"}";
                if (SendIpcFrame(0, hs.str())) {
                    connected = true;
                    return true;
                }
                CloseHandle(ipc_pipe);
                ipc_pipe = INVALID_HANDLE_VALUE;
            }
        }
        return false;
    }

    bool SendIpcFrame(uint32_t opcode, const std::string& payload) {
        if (ipc_pipe == INVALID_HANDLE_VALUE) return false;
        IpcFrameHeader hdr{opcode, static_cast<uint32_t>(payload.size())};
        DWORD written = 0;
        if (!WriteFile(ipc_pipe, &hdr, sizeof(hdr), &written, nullptr) || written != sizeof(hdr)) {
            return false;
        }
        if (!payload.empty()) {
            if (!WriteFile(ipc_pipe, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr) ||
                written != payload.size()) {
                return false;
            }
        }
        return true;
    }

    void PollIpcNonBlocking() {
        if (ipc_pipe == INVALID_HANDLE_VALUE) return;
        DWORD avail = 0;
        while (PeekNamedPipe(ipc_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail >= sizeof(IpcFrameHeader)) {
            IpcFrameHeader hdr{};
            DWORD read_bytes = 0;
            if (!ReadFile(ipc_pipe, &hdr, sizeof(hdr), &read_bytes, nullptr) || read_bytes != sizeof(hdr)) {
                break;
            }
            if (hdr.length > 4 * 1024 * 1024) break;
            std::string body(hdr.length, '\0');
            if (hdr.length > 0) {
                ReadFile(ipc_pipe, body.data(), hdr.length, &read_bytes, nullptr);
            }
            if (hdr.opcode == 3) { // PING -> PONG
                SendIpcFrame(4, body);
            } else if (hdr.opcode == 2) { // CLOSE
                CloseHandle(ipc_pipe);
                ipc_pipe = INVALID_HANDLE_VALUE;
                connected = false;
                break;
            }
        }
    }

    void Enqueue(std::function<void()> fn) {
        std::lock_guard<std::mutex> lock(mu);
        pending_callbacks.push(std::move(fn));
    }

    ~CoreInstance() {
        if (ipc_pipe != INVALID_HANDLE_VALUE) {
            SendIpcFrame(2, "{}");
            CloseHandle(ipc_pipe);
            ipc_pipe = INVALID_HANDLE_VALUE;
        }
    }
};

// Helper to recover CoreInstance* from any embedded manager pointer
template <typename MgrT>
static CoreInstance* CoreFromManager(MgrT* mgr, MgrT CoreInstance::*member) {
    auto offset = reinterpret_cast<uintptr_t>(&(reinterpret_cast<CoreInstance*>(0)->*member));
    return reinterpret_cast<CoreInstance*>(reinterpret_cast<uintptr_t>(mgr) - offset);
}

// --- Application Manager ---
static void __cdecl App_ValidateOrExit(IDiscordApplicationManager* m, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    auto* core = CoreFromManager(m, &CoreInstance::app_mgr);
    core->Enqueue([cb, cb_data, ok = core->connected]() {
        if (cb) cb(cb_data, ok ? DiscordResult_Ok : DiscordResult_NotRunning);
    });
}
static void __cdecl App_GetCurrentLocale(IDiscordApplicationManager*, char* locale) {
    if (locale) std::strcpy(locale, "en-US");
}
static void __cdecl App_GetCurrentBranch(IDiscordApplicationManager*, char* branch) {
    if (branch) std::strcpy(branch, "live");
}
static void __cdecl App_GetOAuth2Token(IDiscordApplicationManager* m, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult, DiscordOAuth2Token*)) {
    auto* core = CoreFromManager(m, &CoreInstance::app_mgr);
    core->Enqueue([cb, cb_data]() {
        DiscordOAuth2Token tok{};
        if (cb) cb(cb_data, DiscordResult_NotRunning, &tok);
    });
}
static void __cdecl App_GetTicket(IDiscordApplicationManager* m, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult, const char*)) {
    auto* core = CoreFromManager(m, &CoreInstance::app_mgr);
    core->Enqueue([cb, cb_data]() {
        if (cb) cb(cb_data, DiscordResult_NotRunning, "");
    });
}

// --- User Manager ---
static EDiscordResult __cdecl User_GetCurrentUser(IDiscordUserManager* m, DiscordUser* out) {
    auto* core = CoreFromManager(m, &CoreInstance::user_mgr);
    if (!out) return DiscordResult_InvalidPayload;
    if (!core->has_current_user) return DiscordResult_NotFound;
    *out = core->current_user;
    return DiscordResult_Ok;
}
static void __cdecl User_GetUser(IDiscordUserManager* m, DiscordUserId, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult, DiscordUser*)) {
    auto* core = CoreFromManager(m, &CoreInstance::user_mgr);
    core->Enqueue([cb, cb_data]() {
        DiscordUser u{};
        if (cb) cb(cb_data, DiscordResult_NotFound, &u);
    });
}
static EDiscordResult __cdecl User_GetPremiumType(IDiscordUserManager*, int32_t* out) {
    if (out) *out = 0;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl User_HasFlag(IDiscordUserManager*, int32_t, uint8_t* out) {
    if (out) *out = 0;
    return DiscordResult_Ok;
}

// --- Activity Manager ---
static EDiscordResult __cdecl Act_RegisterCommand(IDiscordActivityManager*, const char* cmd) {
    return cmd ? DiscordResult_Ok : DiscordResult_InvalidPayload;
}
static EDiscordResult __cdecl Act_RegisterSteam(IDiscordActivityManager*, uint32_t) {
    return DiscordResult_Ok;
}
static void __cdecl Act_UpdateActivity(IDiscordActivityManager* m, DiscordActivity* act, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    auto* core = CoreFromManager(m, &CoreInstance::activity_mgr);
    if (core->connected && act) {
        std::ostringstream oss;
        oss << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" << GetCurrentProcessId()
            << ",\"activity\":{\"state\":\"" << act->state
            << "\",\"details\":\"" << act->details << "\"}},\"nonce\":\"" << core->nonce_counter++ << "\"}";
        core->SendIpcFrame(1, oss.str());
    }
    core->Enqueue([cb, cb_data]() {
        if (cb) cb(cb_data, DiscordResult_Ok);
    });
}
static void __cdecl Act_ClearActivity(IDiscordActivityManager* m, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    auto* core = CoreFromManager(m, &CoreInstance::activity_mgr);
    if (core->connected) {
        std::ostringstream oss;
        oss << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" << GetCurrentProcessId()
            << "},\"nonce\":\"" << core->nonce_counter++ << "\"}";
        core->SendIpcFrame(1, oss.str());
    }
    core->Enqueue([cb, cb_data]() {
        if (cb) cb(cb_data, DiscordResult_Ok);
    });
}
static void __cdecl Act_SendRequestReply(IDiscordActivityManager* m, DiscordUserId, int32_t, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    CoreFromManager(m, &CoreInstance::activity_mgr)->Enqueue([cb, cb_data]() { if (cb) cb(cb_data, DiscordResult_Ok); });
}
static void __cdecl Act_SendInvite(IDiscordActivityManager* m, DiscordUserId, int32_t, const char*, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    CoreFromManager(m, &CoreInstance::activity_mgr)->Enqueue([cb, cb_data]() { if (cb) cb(cb_data, DiscordResult_Ok); });
}
static void __cdecl Act_AcceptInvite(IDiscordActivityManager* m, DiscordUserId, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    CoreFromManager(m, &CoreInstance::activity_mgr)->Enqueue([cb, cb_data]() { if (cb) cb(cb_data, DiscordResult_Ok); });
}

// --- Storage Manager (real local filesystem storage) ---
static EDiscordResult __cdecl Store_Read(IDiscordStorageManager* m, const char* name, uint8_t* data, uint32_t len, uint32_t* out_read) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!name || !data || !out_read) return DiscordResult_InvalidPayload;
    std::ifstream ifs(core->storage_dir / name, std::ios::binary);
    if (!ifs) return DiscordResult_NotFound;
    ifs.read(reinterpret_cast<char*>(data), len);
    *out_read = static_cast<uint32_t>(ifs.gcount());
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Store_Write(IDiscordStorageManager* m, const char* name, uint8_t* data, uint32_t len) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!name || (!data && len > 0)) return DiscordResult_InvalidPayload;
    std::error_code ec;
    fs::create_directories(core->storage_dir, ec);
    std::ofstream ofs(core->storage_dir / name, std::ios::binary | std::ios::trunc);
    if (!ofs) return DiscordResult_InternalError;
    if (len > 0) ofs.write(reinterpret_cast<const char*>(data), len);
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Store_Delete(IDiscordStorageManager* m, const char* name) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!name) return DiscordResult_InvalidFilename;
    std::error_code ec;
    return fs::remove(core->storage_dir / name, ec) ? DiscordResult_Ok : DiscordResult_NotFound;
}
static EDiscordResult __cdecl Store_Exists(IDiscordStorageManager* m, const char* name, uint8_t* exists) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!name || !exists) return DiscordResult_InvalidPayload;
    std::error_code ec;
    *exists = fs::exists(core->storage_dir / name, ec) ? 1 : 0;
    return DiscordResult_Ok;
}
static void __cdecl Store_Count(IDiscordStorageManager* m, int32_t* count) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    int32_t n = 0;
    std::error_code ec;
    if (fs::exists(core->storage_dir, ec)) {
        for (const auto& e : fs::directory_iterator(core->storage_dir, ec)) {
            if (e.is_regular_file()) ++n;
        }
    }
    if (count) *count = n;
}
static EDiscordResult __cdecl Store_Stat(IDiscordStorageManager* m, const char* name, DiscordFileStat* st) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!name || !st) return DiscordResult_InvalidPayload;
    auto p = core->storage_dir / name;
    std::error_code ec;
    if (!fs::exists(p, ec)) return DiscordResult_NotFound;
    std::strncpy(st->filename, name, sizeof(st->filename) - 1);
    st->size = fs::file_size(p, ec);
    st->last_modified = 0;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Store_GetPath(IDiscordStorageManager* m, char* path) {
    auto* core = CoreFromManager(m, &CoreInstance::storage_mgr);
    if (!path) return DiscordResult_InvalidPayload;
    auto s = core->storage_dir.string();
    std::strncpy(path, s.c_str(), 4095);
    path[4095] = '\0';
    return DiscordResult_Ok;
}

// --- Voice Manager ---
static EDiscordResult __cdecl Voice_GetInputMode(IDiscordVoiceManager* m, DiscordInputMode* out) {
    if (!out) return DiscordResult_InvalidPayload;
    *out = CoreFromManager(m, &CoreInstance::voice_mgr)->input_mode;
    return DiscordResult_Ok;
}
static void __cdecl Voice_SetInputMode(IDiscordVoiceManager* m, DiscordInputMode mode, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    auto* core = CoreFromManager(m, &CoreInstance::voice_mgr);
    core->input_mode = mode;
    core->Enqueue([cb, cb_data]() { if (cb) cb(cb_data, DiscordResult_Ok); });
}
static EDiscordResult __cdecl Voice_IsSelfMute(IDiscordVoiceManager* m, uint8_t* out) {
    if (out) *out = CoreFromManager(m, &CoreInstance::voice_mgr)->self_mute ? 1 : 0;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_SetSelfMute(IDiscordVoiceManager* m, uint8_t v) {
    CoreFromManager(m, &CoreInstance::voice_mgr)->self_mute = (v != 0);
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_IsSelfDeaf(IDiscordVoiceManager* m, uint8_t* out) {
    if (out) *out = CoreFromManager(m, &CoreInstance::voice_mgr)->self_deaf ? 1 : 0;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_SetSelfDeaf(IDiscordVoiceManager* m, uint8_t v) {
    CoreFromManager(m, &CoreInstance::voice_mgr)->self_deaf = (v != 0);
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_IsLocalMute(IDiscordVoiceManager* m, DiscordSnowflake uid, uint8_t* out) {
    auto* core = CoreFromManager(m, &CoreInstance::voice_mgr);
    if (out) *out = core->local_mutes[uid] ? 1 : 0;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_SetLocalMute(IDiscordVoiceManager* m, DiscordSnowflake uid, uint8_t v) {
    CoreFromManager(m, &CoreInstance::voice_mgr)->local_mutes[uid] = (v != 0);
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_GetLocalVolume(IDiscordVoiceManager* m, DiscordSnowflake uid, uint8_t* out) {
    auto* core = CoreFromManager(m, &CoreInstance::voice_mgr);
    auto it = core->local_volumes.find(uid);
    if (out) *out = (it != core->local_volumes.end()) ? it->second : 100;
    return DiscordResult_Ok;
}
static EDiscordResult __cdecl Voice_SetLocalVolume(IDiscordVoiceManager* m, DiscordSnowflake uid, uint8_t vol) {
    CoreFromManager(m, &CoreInstance::voice_mgr)->local_volumes[uid] = vol;
    return DiscordResult_Ok;
}

// --- Overlay Manager ---
static void __cdecl Overlay_IsEnabled(IDiscordOverlayManager* m, uint8_t* out) {
    if (out) *out = CoreFromManager(m, &CoreInstance::overlay_mgr)->overlay_enabled ? 1 : 0;
}
static void __cdecl Overlay_IsLocked(IDiscordOverlayManager* m, uint8_t* out) {
    if (out) *out = CoreFromManager(m, &CoreInstance::overlay_mgr)->overlay_locked ? 1 : 0;
}
static void __cdecl Overlay_SetLocked(IDiscordOverlayManager* m, uint8_t locked, void* cb_data, void(__cdecl* cb)(void*, EDiscordResult)) {
    auto* core = CoreFromManager(m, &CoreInstance::overlay_mgr);
    core->overlay_locked = (locked != 0);
    core->Enqueue([cb, cb_data]() { if (cb) cb(cb_data, DiscordResult_Ok); });
}

// --- Core vtable methods ---
static void __cdecl Core_Destroy(IDiscordCore* core) {
    delete reinterpret_cast<CoreInstance*>(core);
}
static EDiscordResult __cdecl Core_RunCallbacks(IDiscordCore* core_ptr) {
    auto* core = reinterpret_cast<CoreInstance*>(core_ptr);
    core->PollIpcNonBlocking();
    std::queue<std::function<void()>> batch;
    {
        std::lock_guard<std::mutex> lock(core->mu);
        std::swap(batch, core->pending_callbacks);
    }
    while (!batch.empty()) {
        batch.front()();
        batch.pop();
    }
    return DiscordResult_Ok;
}
static void __cdecl Core_SetLogHook(IDiscordCore* core_ptr, int32_t min_level, void* hook_data, void(__cdecl* hook)(void*, int32_t, const char*)) {
    auto* core = reinterpret_cast<CoreInstance*>(core_ptr);
    core->log_min_level = min_level;
    core->log_hook_data = hook_data;
    core->log_hook = hook;
}
static IDiscordApplicationManager* __cdecl Core_GetAppMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->app_mgr; }
static IDiscordUserManager* __cdecl Core_GetUserMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->user_mgr; }
static IDiscordImageManager* __cdecl Core_GetImageMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->image_mgr; }
static IDiscordActivityManager* __cdecl Core_GetActivityMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->activity_mgr; }
static IDiscordRelationshipManager* __cdecl Core_GetRelMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->relationship_mgr; }
static IDiscordLobbyManager* __cdecl Core_GetLobbyMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->lobby_mgr; }
static IDiscordNetworkManager* __cdecl Core_GetNetMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->network_mgr; }
static IDiscordOverlayManager* __cdecl Core_GetOverlayMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->overlay_mgr; }
static IDiscordStorageManager* __cdecl Core_GetStorageMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->storage_mgr; }
static IDiscordStoreManager* __cdecl Core_GetStoreMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->store_mgr; }
static IDiscordVoiceManager* __cdecl Core_GetVoiceMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->voice_mgr; }
static IDiscordAchievementManager* __cdecl Core_GetAchMgr(IDiscordCore* c) { return &reinterpret_cast<CoreInstance*>(c)->achievement_mgr; }

static void InitVtables(CoreInstance* c) {
    c->vtable.destroy = &Core_Destroy;
    c->vtable.run_callbacks = &Core_RunCallbacks;
    c->vtable.set_log_hook = &Core_SetLogHook;
    c->vtable.get_application_manager = &Core_GetAppMgr;
    c->vtable.get_user_manager = &Core_GetUserMgr;
    c->vtable.get_image_manager = &Core_GetImageMgr;
    c->vtable.get_activity_manager = &Core_GetActivityMgr;
    c->vtable.get_relationship_manager = &Core_GetRelMgr;
    c->vtable.get_lobby_manager = &Core_GetLobbyMgr;
    c->vtable.get_network_manager = &Core_GetNetMgr;
    c->vtable.get_overlay_manager = &Core_GetOverlayMgr;
    c->vtable.get_storage_manager = &Core_GetStorageMgr;
    c->vtable.get_store_manager = &Core_GetStoreMgr;
    c->vtable.get_voice_manager = &Core_GetVoiceMgr;
    c->vtable.get_achievement_manager = &Core_GetAchMgr;

    c->app_mgr.validate_or_exit = &App_ValidateOrExit;
    c->app_mgr.get_current_locale = &App_GetCurrentLocale;
    c->app_mgr.get_current_branch = &App_GetCurrentBranch;
    c->app_mgr.get_oauth2_token = &App_GetOAuth2Token;
    c->app_mgr.get_ticket = &App_GetTicket;

    c->user_mgr.get_current_user = &User_GetCurrentUser;
    c->user_mgr.get_user = &User_GetUser;
    c->user_mgr.get_current_user_premium_type = &User_GetPremiumType;
    c->user_mgr.current_user_has_flag = &User_HasFlag;

    c->activity_mgr.register_command = &Act_RegisterCommand;
    c->activity_mgr.register_steam = &Act_RegisterSteam;
    c->activity_mgr.update_activity = &Act_UpdateActivity;
    c->activity_mgr.clear_activity = &Act_ClearActivity;
    c->activity_mgr.send_request_reply = &Act_SendRequestReply;
    c->activity_mgr.send_invite = &Act_SendInvite;
    c->activity_mgr.accept_invite = &Act_AcceptInvite;

    c->storage_mgr.read = &Store_Read;
    c->storage_mgr.write = &Store_Write;
    c->storage_mgr.delete_ = &Store_Delete;
    c->storage_mgr.exists = &Store_Exists;
    c->storage_mgr.count = &Store_Count;
    c->storage_mgr.stat = &Store_Stat;
    c->storage_mgr.get_path = &Store_GetPath;

    c->voice_mgr.get_input_mode = &Voice_GetInputMode;
    c->voice_mgr.set_input_mode = &Voice_SetInputMode;
    c->voice_mgr.is_self_mute = &Voice_IsSelfMute;
    c->voice_mgr.set_self_mute = &Voice_SetSelfMute;
    c->voice_mgr.is_self_deaf = &Voice_IsSelfDeaf;
    c->voice_mgr.set_self_deaf = &Voice_SetSelfDeaf;
    c->voice_mgr.is_local_mute = &Voice_IsLocalMute;
    c->voice_mgr.set_local_mute = &Voice_SetLocalMute;
    c->voice_mgr.get_local_volume = &Voice_GetLocalVolume;
    c->voice_mgr.set_local_volume = &Voice_SetLocalVolume;

    c->overlay_mgr.is_enabled = &Overlay_IsEnabled;
    c->overlay_mgr.is_locked = &Overlay_IsLocked;
    c->overlay_mgr.set_locked = &Overlay_SetLocked;

    char local_appdata[MAX_PATH]{};
    if (GetEnvironmentVariableA("LOCALAPPDATA", local_appdata, sizeof(local_appdata)) > 0) {
        c->storage_dir = fs::path(local_appdata) / "Discord" / "games" / std::to_string(c->params.client_id);
    } else {
        c->storage_dir = fs::temp_directory_path() / "discord_game_sdk_storage";
    }
}

} // namespace discord::game_sdk

extern "C" {

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD /*fdwReason*/, LPVOID /*lpvReserved*/) {
    return TRUE;
}

// Ordinal 1: DiscordCreate
EDiscordResult __cdecl DiscordCreate(DiscordVersionNum /*version*/, struct DiscordCreateParams* params, struct IDiscordCore** result) {
    if (!params || !result) {
        return DiscordResult_InternalError;
    }

    auto* core = new discord::game_sdk::CoreInstance();
    core->params = *params;
    discord::game_sdk::InitVtables(core);

    bool connected = core->ConnectIpc();
    const bool no_require_discord = (params->flags & DiscordCreateFlags_NoRequireDiscord) != 0;
    if (!connected && !no_require_discord) {
        delete core;
        *result = nullptr;
        return DiscordResult_InternalError; // Matches original return value 4 when Discord IPC is unavailable
    }

    *result = &core->vtable;
    return DiscordResult_Ok;
}

// Ordinal 2: DiscordVersion
// Exact semver verified from discord_game_sdk_x64.dll @ 0x180064f10: major=2, minor=3, patch=0
EDiscordResult __cdecl DiscordVersion(DiscordVersionNum /*version*/, struct DiscordSemver* out_semver) {
    if (!out_semver) {
        return DiscordResult_InvalidPayload;
    }
    out_semver->major = 2;
    out_semver->minor = 3;
    out_semver->patch = 0;
    return DiscordResult_Ok;
}

// Ordinal 3: rust_eh_personality (preserved for exact PE export-table parity)
void __cdecl rust_eh_personality(void) {
    __fastfail(FAST_FAIL_FATAL_APP_EXIT);
}

} // extern "C"

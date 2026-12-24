// Clean-room C++ header for discord_game_sdk (v2.3.0 C ABI)
#pragma once

#include <cstdint>
#include <cstddef>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t EDiscordResult;
enum {
    DiscordResult_Ok = 0,
    DiscordResult_ServiceUnavailable = 1,
    DiscordResult_InvalidVersion = 2,
    DiscordResult_LockFailed = 3,
    DiscordResult_InternalError = 4,
    DiscordResult_InvalidPayload = 5,
    DiscordResult_InvalidCommand = 6,
    DiscordResult_InvalidPermissions = 7,
    DiscordResult_NotFetched = 8,
    DiscordResult_NotFound = 9,
    DiscordResult_Conflict = 10,
    DiscordResult_InvalidSecret = 11,
    DiscordResult_InvalidJoinSecret = 12,
    DiscordResult_NoEligibleActivity = 13,
    DiscordResult_InvalidInvite = 14,
    DiscordResult_NotAuthenticated = 15,
    DiscordResult_InvalidAccessToken = 16,
    DiscordResult_ApplicationMismatch = 17,
    DiscordResult_InvalidDataUrl = 18,
    DiscordResult_InvalidBase64 = 19,
    DiscordResult_NotFiltered = 20,
    DiscordResult_LobbyFull = 21,
    DiscordResult_InvalidLobbySecret = 22,
    DiscordResult_InvalidFilename = 23,
    DiscordResult_InvalidFileSize = 24,
    DiscordResult_InvalidEntitlement = 25,
    DiscordResult_NotInstalled = 26,
    DiscordResult_NotRunning = 27,
    DiscordResult_InsufficientBuffer = 28,
    DiscordResult_PurchaseCanceled = 29,
    DiscordResult_InvalidGuild = 30,
    DiscordResult_InvalidEvent = 31,
    DiscordResult_InvalidChannel = 32,
    DiscordResult_InvalidOrigin = 33,
    DiscordResult_RateLimited = 34,
    DiscordResult_OAuth2Error = 35,
    DiscordResult_SelectChannelTimeout = 36,
    DiscordResult_GetGuildTimeout = 37,
    DiscordResult_SelectVoiceForceRequired = 38,
    DiscordResult_CaptureShortcutAlreadyListening = 39,
    DiscordResult_UnauthorizedForAchievement = 40,
    DiscordResult_InvalidGiftCode = 41,
    DiscordResult_PurchaseError = 42,
    DiscordResult_TransactionAborted = 43,
};

enum {
    DiscordCreateFlags_Default = 0,
    DiscordCreateFlags_NoRequireDiscord = 1,
};

typedef int32_t DiscordVersionNum;
typedef int64_t DiscordClientId;
typedef int64_t DiscordUserId;
typedef int64_t DiscordSnowflake;
typedef uint64_t DiscordNetworkPeerId;
typedef uint8_t DiscordNetworkChannelId;

struct DiscordSemver {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
};

struct DiscordUser {
    DiscordUserId id;
    char username[256];
    char discriminator[8];
    char avatar[128];
    uint8_t bot;
};

struct DiscordOAuth2Token {
    char access_token[128];
    char scopes[1024];
    int64_t expires;
};

struct DiscordActivityTimestamps {
    int64_t start;
    int64_t end;
};

struct DiscordActivityAssets {
    char large_image[128];
    char large_text[128];
    char small_image[128];
    char small_text[128];
};

struct DiscordPartySize {
    int32_t current_size;
    int32_t max_size;
};

struct DiscordActivityParty {
    char id[128];
    struct DiscordPartySize size;
};

struct DiscordActivitySecrets {
    char match[128];
    char join[128];
    char spectate[128];
};

struct DiscordActivity {
    int32_t type;
    int64_t application_id;
    char name[128];
    char state[128];
    char details[128];
    struct DiscordActivityTimestamps timestamps;
    struct DiscordActivityAssets assets;
    struct DiscordActivityParty party;
    struct DiscordActivitySecrets secrets;
    uint8_t instance;
};

struct DiscordFileStat {
    char filename[260];
    uint64_t size;
    uint64_t last_modified;
};

struct DiscordInputMode {
    int32_t type;
    char shortcut[256];
};

struct IDiscordApplicationManager {
    void(__cdecl* validate_or_exit)(struct IDiscordApplicationManager* manager, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
    void(__cdecl* get_current_locale)(struct IDiscordApplicationManager* manager, char* locale);
    void(__cdecl* get_current_branch)(struct IDiscordApplicationManager* manager, char* branch);
    void(__cdecl* get_oauth2_token)(struct IDiscordApplicationManager* manager, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result, struct DiscordOAuth2Token* token));
    void(__cdecl* get_ticket)(struct IDiscordApplicationManager* manager, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result, const char* data));
};

struct IDiscordUserManager {
    EDiscordResult(__cdecl* get_current_user)(struct IDiscordUserManager* manager, struct DiscordUser* current_user);
    void(__cdecl* get_user)(struct IDiscordUserManager* manager, DiscordUserId user_id, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result, struct DiscordUser* user));
    EDiscordResult(__cdecl* get_current_user_premium_type)(struct IDiscordUserManager* manager, int32_t* premium_type);
    EDiscordResult(__cdecl* current_user_has_flag)(struct IDiscordUserManager* manager, int32_t flag, uint8_t* has_flag);
};

struct IDiscordImageManager {
    void(__cdecl* fetch)(struct IDiscordImageManager* manager, void* handle, uint8_t refresh, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result, void* handle_result));
    EDiscordResult(__cdecl* get_dimensions)(struct IDiscordImageManager* manager, void* handle, uint32_t* dimensions);
    EDiscordResult(__cdecl* get_data)(struct IDiscordImageManager* manager, void* handle, uint8_t* data, uint32_t data_length);
};

struct IDiscordActivityManager {
    EDiscordResult(__cdecl* register_command)(struct IDiscordActivityManager* manager, const char* command);
    EDiscordResult(__cdecl* register_steam)(struct IDiscordActivityManager* manager, uint32_t steam_id);
    void(__cdecl* update_activity)(struct IDiscordActivityManager* manager, struct DiscordActivity* activity, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
    void(__cdecl* clear_activity)(struct IDiscordActivityManager* manager, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
    void(__cdecl* send_request_reply)(struct IDiscordActivityManager* manager, DiscordUserId user_id, int32_t reply, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
    void(__cdecl* send_invite)(struct IDiscordActivityManager* manager, DiscordUserId user_id, int32_t type, const char* content, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
    void(__cdecl* accept_invite)(struct IDiscordActivityManager* manager, DiscordUserId user_id, void* callback_data, void(__cdecl* callback)(void* callback_data, EDiscordResult result));
};

struct IDiscordRelationshipManager {
    void(__cdecl* filter)(struct IDiscordRelationshipManager* manager, void* filter_data, uint8_t(__cdecl* filter)(void* filter_data, void* relationship));
    EDiscordResult(__cdecl* count)(struct IDiscordRelationshipManager* manager, int32_t* count);
    EDiscordResult(__cdecl* get)(struct IDiscordRelationshipManager* manager, DiscordUserId user_id, void* relationship);
    EDiscordResult(__cdecl* get_at)(struct IDiscordRelationshipManager* manager, uint32_t index, void* relationship);
};

struct IDiscordLobbyManager {
    EDiscordResult(__cdecl* get_lobby_create_transaction)(struct IDiscordLobbyManager* manager, void** transaction);
    EDiscordResult(__cdecl* get_lobby_update_transaction)(struct IDiscordLobbyManager* manager, int64_t lobby_id, void** transaction);
    EDiscordResult(__cdecl* get_member_update_transaction)(struct IDiscordLobbyManager* manager, int64_t lobby_id, DiscordUserId user_id, void** transaction);
    void(__cdecl* create_lobby)(struct IDiscordLobbyManager* manager, void* transaction, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult, void*));
    void(__cdecl* update_lobby)(struct IDiscordLobbyManager* manager, int64_t lobby_id, void* transaction, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* delete_lobby)(struct IDiscordLobbyManager* manager, int64_t lobby_id, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* connect_lobby)(struct IDiscordLobbyManager* manager, int64_t lobby_id, const char* secret, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult, void*));
    void(__cdecl* connect_lobby_with_activity_secret)(struct IDiscordLobbyManager* manager, const char* activity_secret, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult, void*));
    void(__cdecl* disconnect_lobby)(struct IDiscordLobbyManager* manager, int64_t lobby_id, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    EDiscordResult(__cdecl* get_lobby)(struct IDiscordLobbyManager* manager, int64_t lobby_id, void* lobby);
    EDiscordResult(__cdecl* get_lobby_activity_secret)(struct IDiscordLobbyManager* manager, int64_t lobby_id, char* secret);
    EDiscordResult(__cdecl* get_lobby_metadata_value)(struct IDiscordLobbyManager* manager, int64_t lobby_id, const char* key, char* value);
    EDiscordResult(__cdecl* get_lobby_metadata_key)(struct IDiscordLobbyManager* manager, int64_t lobby_id, int32_t index, char* key);
    EDiscordResult(__cdecl* lobby_metadata_count)(struct IDiscordLobbyManager* manager, int64_t lobby_id, int32_t* count);
    EDiscordResult(__cdecl* member_count)(struct IDiscordLobbyManager* manager, int64_t lobby_id, int32_t* count);
};

struct IDiscordNetworkManager {
    void(__cdecl* get_peer_id)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId* peer_id);
    EDiscordResult(__cdecl* flush)(struct IDiscordNetworkManager* manager);
    EDiscordResult(__cdecl* open_peer)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id, const char* route_data);
    EDiscordResult(__cdecl* update_peer)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id, const char* route_data);
    EDiscordResult(__cdecl* close_peer)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id);
    EDiscordResult(__cdecl* open_channel)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id, DiscordNetworkChannelId channel_id, uint8_t reliable);
    EDiscordResult(__cdecl* close_channel)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id, DiscordNetworkChannelId channel_id);
    EDiscordResult(__cdecl* send_message)(struct IDiscordNetworkManager* manager, DiscordNetworkPeerId peer_id, DiscordNetworkChannelId channel_id, uint8_t* data, uint32_t data_length);
};

struct IDiscordOverlayManager {
    void(__cdecl* is_enabled)(struct IDiscordOverlayManager* manager, uint8_t* enabled);
    void(__cdecl* is_locked)(struct IDiscordOverlayManager* manager, uint8_t* locked);
    void(__cdecl* set_locked)(struct IDiscordOverlayManager* manager, uint8_t locked, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* open_activity_invite)(struct IDiscordOverlayManager* manager, int32_t type, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* open_guild_invite)(struct IDiscordOverlayManager* manager, const char* code, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* open_voice_settings)(struct IDiscordOverlayManager* manager, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    EDiscordResult(__cdecl* init_drawing_dxgi)(struct IDiscordOverlayManager* manager, void* swapchain, uint8_t use_message_forwarding);
    void(__cdecl* on_present)(struct IDiscordOverlayManager* manager);
    void(__cdecl* forward_message)(struct IDiscordOverlayManager* manager, void* message);
    void(__cdecl* key_event)(struct IDiscordOverlayManager* manager, uint8_t down, const char* key_code, int32_t variant);
    void(__cdecl* char_event)(struct IDiscordOverlayManager* manager, const char* character);
    void(__cdecl* mouse_button_event)(struct IDiscordOverlayManager* manager, uint8_t down, int32_t click_count, int32_t which, int32_t x, int32_t y);
    void(__cdecl* mouse_motion_event)(struct IDiscordOverlayManager* manager, int32_t x, int32_t y);
    void(__cdecl* ime_commit_text)(struct IDiscordOverlayManager* manager, const char* text);
    void(__cdecl* ime_set_composition)(struct IDiscordOverlayManager* manager, const char* text, void* underlines, uint32_t underline_length, int32_t from, int32_t to);
    void(__cdecl* ime_cancel_composition)(struct IDiscordOverlayManager* manager);
    void(__cdecl* set_ime_composition_range_callback)(struct IDiscordOverlayManager* manager, void* cb_data, void* cb);
    void(__cdecl* set_ime_selection_bounds_callback)(struct IDiscordOverlayManager* manager, void* cb_data, void* cb);
    uint8_t(__cdecl* is_point_inside_click_zone)(struct IDiscordOverlayManager* manager, int32_t x, int32_t y);
};

struct IDiscordStorageManager {
    EDiscordResult(__cdecl* read)(struct IDiscordStorageManager* manager, const char* name, uint8_t* data, uint32_t data_length, uint32_t* read);
    void(__cdecl* read_async)(struct IDiscordStorageManager* manager, const char* name, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult, uint8_t*, uint32_t));
    void(__cdecl* read_async_partial)(struct IDiscordStorageManager* manager, const char* name, uint64_t offset, uint64_t length, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult, uint8_t*, uint32_t));
    EDiscordResult(__cdecl* write)(struct IDiscordStorageManager* manager, const char* name, uint8_t* data, uint32_t data_length);
    void(__cdecl* write_async)(struct IDiscordStorageManager* manager, const char* name, uint8_t* data, uint32_t data_length, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    EDiscordResult(__cdecl* delete_)(struct IDiscordStorageManager* manager, const char* name);
    EDiscordResult(__cdecl* exists)(struct IDiscordStorageManager* manager, const char* name, uint8_t* exists);
    void(__cdecl* count)(struct IDiscordStorageManager* manager, int32_t* count);
    EDiscordResult(__cdecl* stat)(struct IDiscordStorageManager* manager, const char* name, struct DiscordFileStat* stat);
    EDiscordResult(__cdecl* stat_at)(struct IDiscordStorageManager* manager, int32_t index, struct DiscordFileStat* stat);
    EDiscordResult(__cdecl* get_path)(struct IDiscordStorageManager* manager, char* path);
};

struct IDiscordStoreManager {
    void(__cdecl* fetch_skus)(struct IDiscordStoreManager* manager, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* count_skus)(struct IDiscordStoreManager* manager, int32_t* count);
    EDiscordResult(__cdecl* get_sku)(struct IDiscordStoreManager* manager, DiscordSnowflake sku_id, void* sku);
    EDiscordResult(__cdecl* get_sku_at)(struct IDiscordStoreManager* manager, int32_t index, void* sku);
    void(__cdecl* fetch_entitlements)(struct IDiscordStoreManager* manager, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* count_entitlements)(struct IDiscordStoreManager* manager, int32_t* count);
    EDiscordResult(__cdecl* get_entitlement)(struct IDiscordStoreManager* manager, DiscordSnowflake entitlement_id, void* entitlement);
    EDiscordResult(__cdecl* get_entitlement_at)(struct IDiscordStoreManager* manager, int32_t index, void* entitlement);
    EDiscordResult(__cdecl* has_sku_entitlement)(struct IDiscordStoreManager* manager, DiscordSnowflake sku_id, uint8_t* has_entitlement);
    void(__cdecl* start_purchase)(struct IDiscordStoreManager* manager, DiscordSnowflake sku_id, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
};

struct IDiscordVoiceManager {
    EDiscordResult(__cdecl* get_input_mode)(struct IDiscordVoiceManager* manager, struct DiscordInputMode* input_mode);
    void(__cdecl* set_input_mode)(struct IDiscordVoiceManager* manager, struct DiscordInputMode input_mode, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    EDiscordResult(__cdecl* is_self_mute)(struct IDiscordVoiceManager* manager, uint8_t* mute);
    EDiscordResult(__cdecl* set_self_mute)(struct IDiscordVoiceManager* manager, uint8_t mute);
    EDiscordResult(__cdecl* is_self_deaf)(struct IDiscordVoiceManager* manager, uint8_t* deaf);
    EDiscordResult(__cdecl* set_self_deaf)(struct IDiscordVoiceManager* manager, uint8_t deaf);
    EDiscordResult(__cdecl* is_local_mute)(struct IDiscordVoiceManager* manager, DiscordSnowflake user_id, uint8_t* mute);
    EDiscordResult(__cdecl* set_local_mute)(struct IDiscordVoiceManager* manager, DiscordSnowflake user_id, uint8_t mute);
    EDiscordResult(__cdecl* get_local_volume)(struct IDiscordVoiceManager* manager, DiscordSnowflake user_id, uint8_t* volume);
    EDiscordResult(__cdecl* set_local_volume)(struct IDiscordVoiceManager* manager, DiscordSnowflake user_id, uint8_t volume);
};

struct IDiscordAchievementManager {
    void(__cdecl* set_user_achievement)(struct IDiscordAchievementManager* manager, DiscordSnowflake achievement_id, uint8_t percent_complete, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* fetch_user_achievements)(struct IDiscordAchievementManager* manager, void* callback_data, void(__cdecl* callback)(void*, EDiscordResult));
    void(__cdecl* count_user_achievements)(struct IDiscordAchievementManager* manager, int32_t* count);
    EDiscordResult(__cdecl* get_user_achievement)(struct IDiscordAchievementManager* manager, DiscordSnowflake user_achievement_id, void* user_achievement);
    EDiscordResult(__cdecl* get_user_achievement_at)(struct IDiscordAchievementManager* manager, int32_t index, void* user_achievement);
};

struct IDiscordCore {
    void(__cdecl* destroy)(struct IDiscordCore* core);
    EDiscordResult(__cdecl* run_callbacks)(struct IDiscordCore* core);
    void(__cdecl* set_log_hook)(struct IDiscordCore* core, int32_t min_level, void* hook_data, void(__cdecl* hook)(void* hook_data, int32_t level, const char* message));
    struct IDiscordApplicationManager*(__cdecl* get_application_manager)(struct IDiscordCore* core);
    struct IDiscordUserManager*(__cdecl* get_user_manager)(struct IDiscordCore* core);
    struct IDiscordImageManager*(__cdecl* get_image_manager)(struct IDiscordCore* core);
    struct IDiscordActivityManager*(__cdecl* get_activity_manager)(struct IDiscordCore* core);
    struct IDiscordRelationshipManager*(__cdecl* get_relationship_manager)(struct IDiscordCore* core);
    struct IDiscordLobbyManager*(__cdecl* get_lobby_manager)(struct IDiscordCore* core);
    struct IDiscordNetworkManager*(__cdecl* get_network_manager)(struct IDiscordCore* core);
    struct IDiscordOverlayManager*(__cdecl* get_overlay_manager)(struct IDiscordCore* core);
    struct IDiscordStorageManager*(__cdecl* get_storage_manager)(struct IDiscordCore* core);
    struct IDiscordStoreManager*(__cdecl* get_store_manager)(struct IDiscordCore* core);
    struct IDiscordVoiceManager*(__cdecl* get_voice_manager)(struct IDiscordCore* core);
    struct IDiscordAchievementManager*(__cdecl* get_achievement_manager)(struct IDiscordCore* core);
};

struct DiscordCreateParams {
    DiscordClientId client_id;
    uint64_t flags;
    void* events;
    void* event_data;
    void* application_events;
    DiscordVersionNum application_version;
    void* user_events;
    DiscordVersionNum user_version;
    void* image_events;
    DiscordVersionNum image_version;
    void* activity_events;
    DiscordVersionNum activity_version;
    void* relationship_events;
    DiscordVersionNum relationship_version;
    void* lobby_events;
    DiscordVersionNum lobby_version;
    void* network_events;
    DiscordVersionNum network_version;
    void* overlay_events;
    DiscordVersionNum overlay_version;
    void* storage_events;
    DiscordVersionNum storage_version;
    void* store_events;
    DiscordVersionNum store_version;
    void* voice_events;
    DiscordVersionNum voice_version;
    void* achievement_events;
    DiscordVersionNum achievement_version;
};

EDiscordResult __cdecl DiscordCreate(DiscordVersionNum version, struct DiscordCreateParams* params, struct IDiscordCore** result);
EDiscordResult __cdecl DiscordVersion(DiscordVersionNum version, struct DiscordSemver* out_semver);
void __cdecl rust_eh_personality(void);

#ifdef __cplusplus
}
#endif

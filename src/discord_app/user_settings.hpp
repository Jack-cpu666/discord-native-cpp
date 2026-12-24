// Dynamic, persistent 2026 Discord User Settings models + local JSON persistence.
// Populated from Discord REST APIs (/auth/sessions, /users/@me/connections, /oauth2/tokens,
// /users/@me/billing/*) and PreloadedUserSettings protobuf when live, plus persisted locally
// under %LOCALAPPDATA%\DiscordNativeCpp\settings.json.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "json.hpp"

namespace discord {

enum class SettingsTabId : int {
    Profiles = 0,
    Account = 1,
    DataPrivacy = 2,
    MessagingPermissions = 3,
    Notifications = 4,
    Connections = 5,
    AuthorizedApps = 6,
    Nitro = 7,
    ServerBoost = 8,
    Subscriptions = 9,
    GiftInventory = 10,
    Billing = 11,
    VoiceVideo = 12,
    Appearance = 13,
    Accessibility = 14,
    System = 15,
    Keybinds = 16,
    LanguageTime = 17,
    ActivityPrivacy = 18,
    RegisteredGames = 19,
    GameOverlay = 20,
    Count = 21
};

struct AuthSession {
    std::string id_hash;
    std::string os;
    std::string platform;
    std::string location;
    std::string last_used;
    bool current = false;
};

struct UserConnection {
    std::string id;
    std::string type;
    std::string name;
    bool verified = false;
    bool friend_sync = false;
    bool show_activity = true;
    int visibility = 1; // 0=hidden, 1=everyone
};

struct AuthorizedApp {
    std::string id;
    std::string app_id;
    std::string name;
    std::string description;
    std::vector<std::string> scopes;
};

struct BillingSubscription {
    std::string id;
    std::string plan_name;
    std::string status_label;
    std::string period_end;
    std::string currency;
    int status = 1;
};

struct PaymentSource {
    std::string id;
    std::string brand;
    std::string last4;
    std::string label;
    bool is_default = false;
    bool invalid = false;
};

struct BoostSlot {
    std::string id;
    std::string guild_id;
    std::string guild_name;
    bool in_use = false;
    std::string cooldown_ends_at;
};

struct KeybindEntry {
    std::string action;
    std::string shortcut;
    bool enabled = true;
};

struct UserSettings {
    // Profile (local draft / synced)
    std::string profile_pronouns;
    std::string profile_bio;
    uint32_t profile_banner_color = 0x5865F2;

    // Account & Data Privacy (synced from PreloadedUserSettings.privacy + local toggles)
    bool use_data_improve = true;
    bool use_data_personalize = true;
    bool use_data_sponsored = true;
    bool use_third_party_sponsored = false;
    bool discoverable_messages_web = false;
    int profile_privacy_scope = 0; // 0=Friends & All Servers, 1=Friends & Small Servers, 2=Friends Only

    // Messaging Permissions (formerly Content & Social)
    bool allow_server_dms = true;
    bool allow_message_requests = true;
    int dm_spam_filter = 1;        // 0=Do not filter, 1=Filter from non-friends, 2=Filter all
    int explicit_media_filter = 1; // 0=Show, 1=Blur, 2=Block
    bool friend_req_everyone = true;
    bool friend_req_fof = true;
    bool friend_req_server = true;
    bool allow_age_restricted_apps = false;

    // Notifications
    bool enable_desktop_notifications = true;
    bool show_in_app_notifications = true;
    bool enable_unread_badge = true;
    bool flash_taskbar = true;
    int push_inactive_minutes = 10;
    bool sound_message = true;
    bool sound_deafen = true;
    bool sound_mute = true;
    bool sound_voice_join = true;
    bool sound_voice_leave = true;
    bool sound_incoming_call = true;

    // Voice & Video
    float input_volume = 1.0f;      // 0..1 (displayed 0..100%)
    float output_volume = 1.0f;     // 0..2 (displayed 0..200%)
    bool mic_test_active = false;
    int input_mode = 0;             // 0=Voice Activity, 1=Push to Talk
    bool auto_input_sensitivity = true;
    float input_sensitivity_db = -50.0f; // -100..0 dB
    int noise_suppression = 2;      // 0=None, 1=Standard, 2=Krisp
    bool echo_cancellation = true;
    bool auto_gain_control = true;
    float attenuation = 0.0f;       // 0..100%
    float soundboard_volume = 0.8f; // 0..1
    bool soundboard_entrance = true;
    int video_bg_mode = 0;          // 0=None, 1=Blur, 2=Discord Studio
    bool video_hw_encode = true;

    // Appearance (2026 Discord full 7 sections!)
    // ThemeMode lives on AppState::theme (Dark=0, Ash=1, Midnight/Onyx=2, Light=3)
    bool sync_theme_with_os = false;
    bool dark_sidebar = true;
    int app_icon_idx = 0;           // 0..9
    bool preview_app_icon = false;
    bool message_compact = false;   // Cozy (false) vs Compact (true)
    int chat_font_size = 16;        // 12..24 px
    int message_group_spacing = 16; // 0, 4, 8, 16, 24 px
    int zoom_percent = 100;         // 50..200 %
    bool show_embeds = true;
    bool inline_attachment_media = true;
    bool inline_embed_media = true;
    bool convert_emoticons = true;
    bool render_reactions = true;

    // Appearance -> Chat Box
    bool chatbox_show_send_btn = false;
    bool chatbox_show_gift = true;
    bool chatbox_show_gif = true;
    bool chatbox_show_sticker = true;
    bool chatbox_show_emoji = true;
    bool chatbox_command_suggestions = true;
    bool chatbox_sticker_suggestions = true;

    // Appearance -> Typing Indicator
    int typing_emoji_style = 0;     // 0=Default Dots, 1=Sparkles, 2=Wumpus, 3=Keyboard
    int typing_anim_style = 0;      // 0=Bounce, 1=Wave, 2=Pulse, 3=Static
    int typing_text_format = 0;     // 0=Default ("is typing..."), 1=Compact, 2=Names only

    // Appearance -> Search
    bool search_all_dms = false;    // false=Selected DM, true=All DMs
    bool search_save_history = true;

    // Appearance -> Streamer Mode
    bool streamer_mode = false;
    bool streamer_auto_obs = true;
    bool streamer_hide_personal = true;
    bool streamer_hide_invites = true;
    bool streamer_disable_sounds = true;
    bool streamer_disable_notifs = true;
    bool streamer_hide_capture = false; // Real SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)!

    // Accessibility
    float saturation = 1.0f;        // 0.0..1.0 (0..100%)
    bool sync_contrast = false;
    bool always_underline_links = false;
    int role_color_mode = 0;        // 0=Show in name, 1=Show next to name, 2=Don't show
    bool reduced_motion = false;
    bool sync_reduced_motion = true;
    bool gif_auto_play = true;
    bool animate_emoji = true;
    int sticker_animation = 0;      // 0=Always, 1=Animate on interaction, 2=Never
    bool enable_tts = true;
    float tts_rate = 1.0f;          // 0.5..2.0

    // System (Windows & Advanced)
    bool open_on_startup = false;
    bool start_minimized = false;
    bool minimize_to_tray = true;
    bool hardware_acceleration = true;
    bool developer_mode = false;
    bool show_runtime_debug_hud = false;

    // Language & Time
    std::string locale = "en-US";
    int time_format = 0;            // 0=Auto, 1=12-hour, 2=24-hour
    int timezone_offset_min = 0;

    // Games & Activity
    bool show_current_game = true;
    bool share_activity_large_servers = true;
    bool allow_friends_join_game = true;
    bool allow_voice_join_game = true;
    bool overlay_enabled = true;
    std::string overlay_hotkey = "Shift + `";
    int overlay_avatar_size = 0;    // 0=Large, 1=Small
    int overlay_display_names = 1;  // 0=Always, 1=Only While Speaking, 2=Never
    int overlay_display_users = 0;  // 0=Always, 1=Only While Speaking
    int overlay_notif_corner = 0;   // 0=Top-Left, 1=Top-Right, 2=Bottom-Left, 3=Bottom-Right, 4=Disabled
    bool overlay_show_chat_notifs = true;

    // Keybinds
    bool global_keybinds_enabled = true;
    std::vector<KeybindEntry> keybinds = {
        {"Quick Switcher", "Ctrl + K", true},
        {"User Settings", "Ctrl + ,", true},
        {"Toggle Mute", "Ctrl + Shift + M", true},
        {"Toggle Deafen", "Ctrl + Shift + D", true},
        {"Push to Talk", "Unassigned", false},
        {"Send Message", "Enter", true},
        {"Insert Newline", "Shift + Enter", true},
        {"Close Modal / Cancel", "Escape", true},
    };

    static std::string GetSettingsFilePath() {
        char buf[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return {};
        std::string dir = std::string(buf) + "\\DiscordNativeCpp";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir + "\\settings.json";
    }

    bool SaveToDisk(int theme_mode_int) const {
        std::string path = GetSettingsFilePath();
        if (path.empty()) return false;
        Json j = Json::MakeObject();
        j["theme"] = theme_mode_int;
        j["sync_theme_with_os"] = sync_theme_with_os;
        j["dark_sidebar"] = dark_sidebar;
        j["app_icon_idx"] = app_icon_idx;
        j["message_compact"] = message_compact;
        j["chat_font_size"] = chat_font_size;
        j["message_group_spacing"] = message_group_spacing;
        j["zoom_percent"] = zoom_percent;
        j["show_embeds"] = show_embeds;
        j["inline_attachment_media"] = inline_attachment_media;
        j["inline_embed_media"] = inline_embed_media;
        j["convert_emoticons"] = convert_emoticons;
        j["render_reactions"] = render_reactions;
        j["chatbox_show_send_btn"] = chatbox_show_send_btn;
        j["chatbox_show_gift"] = chatbox_show_gift;
        j["chatbox_show_gif"] = chatbox_show_gif;
        j["chatbox_show_sticker"] = chatbox_show_sticker;
        j["chatbox_show_emoji"] = chatbox_show_emoji;
        j["chatbox_command_suggestions"] = chatbox_command_suggestions;
        j["chatbox_sticker_suggestions"] = chatbox_sticker_suggestions;
        j["typing_emoji_style"] = typing_emoji_style;
        j["typing_anim_style"] = typing_anim_style;
        j["typing_text_format"] = typing_text_format;
        j["search_all_dms"] = search_all_dms;
        j["search_save_history"] = search_save_history;
        j["streamer_mode"] = streamer_mode;
        j["streamer_auto_obs"] = streamer_auto_obs;
        j["streamer_hide_personal"] = streamer_hide_personal;
        j["streamer_hide_invites"] = streamer_hide_invites;
        j["streamer_disable_sounds"] = streamer_disable_sounds;
        j["streamer_disable_notifs"] = streamer_disable_notifs;
        j["streamer_hide_capture"] = streamer_hide_capture;
        j["saturation"] = static_cast<double>(saturation);
        j["always_underline_links"] = always_underline_links;
        j["role_color_mode"] = role_color_mode;
        j["reduced_motion"] = reduced_motion;
        j["gif_auto_play"] = gif_auto_play;
        j["animate_emoji"] = animate_emoji;
        j["sticker_animation"] = sticker_animation;
        j["enable_tts"] = enable_tts;
        j["open_on_startup"] = open_on_startup;
        j["start_minimized"] = start_minimized;
        j["minimize_to_tray"] = minimize_to_tray;
        j["hardware_acceleration"] = hardware_acceleration;
        j["developer_mode"] = developer_mode;
        j["show_runtime_debug_hud"] = show_runtime_debug_hud;
        j["locale"] = locale;
        j["time_format"] = time_format;
        j["input_volume"] = static_cast<double>(input_volume);
        j["output_volume"] = static_cast<double>(output_volume);
        j["input_mode"] = input_mode;
        j["auto_input_sensitivity"] = auto_input_sensitivity;
        j["input_sensitivity_db"] = static_cast<double>(input_sensitivity_db);
        j["noise_suppression"] = noise_suppression;
        j["echo_cancellation"] = echo_cancellation;
        j["auto_gain_control"] = auto_gain_control;
        j["soundboard_volume"] = static_cast<double>(soundboard_volume);
        j["soundboard_entrance"] = soundboard_entrance;
        j["video_bg_mode"] = video_bg_mode;
        j["video_hw_encode"] = video_hw_encode;
        j["allow_server_dms"] = allow_server_dms;
        j["allow_message_requests"] = allow_message_requests;
        j["dm_spam_filter"] = dm_spam_filter;
        j["explicit_media_filter"] = explicit_media_filter;
        j["use_data_improve"] = use_data_improve;
        j["use_data_personalize"] = use_data_personalize;
        j["use_data_sponsored"] = use_data_sponsored;
        j["use_third_party_sponsored"] = use_third_party_sponsored;
        j["discoverable_messages_web"] = discoverable_messages_web;
        j["profile_privacy_scope"] = profile_privacy_scope;
        j["enable_desktop_notifications"] = enable_desktop_notifications;
        j["show_in_app_notifications"] = show_in_app_notifications;
        j["enable_unread_badge"] = enable_unread_badge;
        j["flash_taskbar"] = flash_taskbar;
        j["sound_message"] = sound_message;
        j["sound_deafen"] = sound_deafen;
        j["sound_mute"] = sound_mute;
        j["sound_voice_join"] = sound_voice_join;
        j["sound_voice_leave"] = sound_voice_leave;
        j["sound_incoming_call"] = sound_incoming_call;
        j["show_current_game"] = show_current_game;
        j["share_activity_large_servers"] = share_activity_large_servers;
        j["allow_friends_join_game"] = allow_friends_join_game;
        j["allow_voice_join_game"] = allow_voice_join_game;
        j["overlay_enabled"] = overlay_enabled;
        j["overlay_avatar_size"] = overlay_avatar_size;
        j["overlay_display_names"] = overlay_display_names;
        j["overlay_display_users"] = overlay_display_users;
        j["overlay_notif_corner"] = overlay_notif_corner;
        j["overlay_show_chat_notifs"] = overlay_show_chat_notifs;
        j["global_keybinds_enabled"] = global_keybinds_enabled;

        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs << j.Dump();
        return true;
    }

    bool LoadFromDisk(int& out_theme_mode_int) {
        std::string path = GetSettingsFilePath();
        if (path.empty()) return false;
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs) return false;
        std::ostringstream ss;
        ss << ifs.rdbuf();
        Json j;
        if (!Json::Parse(ss.str(), j) || !j.IsObject()) return false;

        auto getB = [&](const char* k, bool& v) { if (j.Has(k) && j[k].IsBool()) v = j[k].AsBool(v); };
        auto getI = [&](const char* k, int& v) { if (j.Has(k) && j[k].IsNumber()) v = static_cast<int>(j[k].AsInt(v)); };
        auto getF = [&](const char* k, float& v) { if (j.Has(k) && j[k].IsNumber()) v = static_cast<float>(j[k].AsDouble(v)); };

        getI("theme", out_theme_mode_int);
        getB("sync_theme_with_os", sync_theme_with_os);
        getB("dark_sidebar", dark_sidebar);
        getI("app_icon_idx", app_icon_idx);
        getB("message_compact", message_compact);
        getI("chat_font_size", chat_font_size);
        getI("message_group_spacing", message_group_spacing);
        getI("zoom_percent", zoom_percent);
        getB("show_embeds", show_embeds);
        getB("inline_attachment_media", inline_attachment_media);
        getB("inline_embed_media", inline_embed_media);
        getB("convert_emoticons", convert_emoticons);
        getB("render_reactions", render_reactions);
        getB("chatbox_show_send_btn", chatbox_show_send_btn);
        getB("chatbox_show_gift", chatbox_show_gift);
        getB("chatbox_show_gif", chatbox_show_gif);
        getB("chatbox_show_sticker", chatbox_show_sticker);
        getB("chatbox_show_emoji", chatbox_show_emoji);
        getB("chatbox_command_suggestions", chatbox_command_suggestions);
        getB("chatbox_sticker_suggestions", chatbox_sticker_suggestions);
        getI("typing_emoji_style", typing_emoji_style);
        getI("typing_anim_style", typing_anim_style);
        getI("typing_text_format", typing_text_format);
        getB("search_all_dms", search_all_dms);
        getB("search_save_history", search_save_history);
        getB("streamer_mode", streamer_mode);
        getB("streamer_auto_obs", streamer_auto_obs);
        getB("streamer_hide_personal", streamer_hide_personal);
        getB("streamer_hide_invites", streamer_hide_invites);
        getB("streamer_disable_sounds", streamer_disable_sounds);
        getB("streamer_disable_notifs", streamer_disable_notifs);
        getB("streamer_hide_capture", streamer_hide_capture);
        getF("saturation", saturation);
        getB("always_underline_links", always_underline_links);
        getI("role_color_mode", role_color_mode);
        getB("reduced_motion", reduced_motion);
        getB("gif_auto_play", gif_auto_play);
        getB("animate_emoji", animate_emoji);
        getI("sticker_animation", sticker_animation);
        getB("enable_tts", enable_tts);
        getB("open_on_startup", open_on_startup);
        getB("start_minimized", start_minimized);
        getB("minimize_to_tray", minimize_to_tray);
        getB("hardware_acceleration", hardware_acceleration);
        getB("developer_mode", developer_mode);
        getB("show_runtime_debug_hud", show_runtime_debug_hud);
        if (j.Has("locale") && j["locale"].IsString()) locale = j["locale"].AsString();
        getI("time_format", time_format);
        getF("input_volume", input_volume);
        getF("output_volume", output_volume);
        getI("input_mode", input_mode);
        getB("auto_input_sensitivity", auto_input_sensitivity);
        getF("input_sensitivity_db", input_sensitivity_db);
        getI("noise_suppression", noise_suppression);
        getB("echo_cancellation", echo_cancellation);
        getB("auto_gain_control", auto_gain_control);
        getF("soundboard_volume", soundboard_volume);
        getB("soundboard_entrance", soundboard_entrance);
        getI("video_bg_mode", video_bg_mode);
        getB("video_hw_encode", video_hw_encode);
        getB("allow_server_dms", allow_server_dms);
        getB("allow_message_requests", allow_message_requests);
        getI("dm_spam_filter", dm_spam_filter);
        getI("explicit_media_filter", explicit_media_filter);
        getB("use_data_improve", use_data_improve);
        getB("use_data_personalize", use_data_personalize);
        getB("use_data_sponsored", use_data_sponsored);
        getB("use_third_party_sponsored", use_third_party_sponsored);
        getB("discoverable_messages_web", discoverable_messages_web);
        getI("profile_privacy_scope", profile_privacy_scope);
        getB("enable_desktop_notifications", enable_desktop_notifications);
        getB("show_in_app_notifications", show_in_app_notifications);
        getB("enable_unread_badge", enable_unread_badge);
        getB("flash_taskbar", flash_taskbar);
        getB("sound_message", sound_message);
        getB("sound_deafen", sound_deafen);
        getB("sound_mute", sound_mute);
        getB("sound_voice_join", sound_voice_join);
        getB("sound_voice_leave", sound_voice_leave);
        getB("sound_incoming_call", sound_incoming_call);
        getB("show_current_game", show_current_game);
        getB("share_activity_large_servers", share_activity_large_servers);
        getB("allow_friends_join_game", allow_friends_join_game);
        getB("allow_voice_join_game", allow_voice_join_game);
        getB("overlay_enabled", overlay_enabled);
        getI("overlay_avatar_size", overlay_avatar_size);
        getI("overlay_display_names", overlay_display_names);
        getI("overlay_display_users", overlay_display_users);
        getI("overlay_notif_corner", overlay_notif_corner);
        getB("overlay_show_chat_notifs", overlay_show_chat_notifs);
        getB("global_keybinds_enabled", global_keybinds_enabled);
        return true;
    }
};

} // namespace discord

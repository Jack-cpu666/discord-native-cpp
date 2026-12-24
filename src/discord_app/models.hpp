// Core data models and thread-safe application state for native C++ Discord client.
#pragma once

#include <atomic>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "customization.hpp"
#include "user_settings.hpp"

namespace discord {

enum class PresenceStatus {
    Online,
    Idle,
    Dnd,
    Offline
};

enum class ThemeMode {
    Dark = 0,     // Discord Dark (#1A1A1E)
    Midnight = 1, // Discord Onyx / AMOLED (#070709)
    Light = 2,    // Discord Light (#FFFFFF)
    Ash = 3       // Discord Ash (#313338)
};

enum class ChannelType : int {
    GuildText = 0,
    DM = 1,
    GuildVoice = 2,
    GroupDM = 3,
    GuildCategory = 4,
    GuildAnnouncement = 5,
    GuildStageVoice = 13,
    GuildForum = 15,
    GuildMedia = 16
};

struct PermissionOverwrite {
    std::string id;
    int type = 0; // 0=role, 1=member
    uint64_t allow = 0;
    uint64_t deny = 0;
};

struct GuildRole {
    std::string id;
    std::string name;
    uint64_t permissions = 0;
    uint32_t color = 0;
    int position = 0;
};

struct User {
    std::string id;
    std::string username;
    std::string display_name;
    std::string discriminator = "0";
    std::string custom_status;
    std::string activity_text;
    uint32_t avatar_color = 0x5865F2;
    uint32_t role_color = 0xF2F3F5;
    std::string role_name = "Online";
    PresenceStatus status = PresenceStatus::Online;
    bool bot = false;
    std::string avatar_hash;
    std::string email;
    std::string phone;
    bool mfa_enabled = false;
    bool system = false;
    int premium_type = 0; // 0=None, 1=Nitro Classic, 2=Nitro, 3=Nitro Basic
    bool verified = false;
    std::string bio;
    uint32_t banner_color = 0x5865F2;
    int activity_type = -1; // 0=Playing, 1=Streaming, 2=Listening, 3=Watching, 5=Competing
    bool is_live_user = false;
    std::string avatar_decoration_asset; // Official Discord avatar_decoration_data.asset (read-only live display)

    std::string DecorationCdnPath() const {
        if (!is_live_user || avatar_decoration_asset.empty()) return {};
        return "/avatar-decoration-presets/" + avatar_decoration_asset + ".png?size=64";
    }

    static bool IsNumericSnowflake(const std::string& s) {
        if (s.size() < 15 || s.size() > 22) return false;
        for (unsigned char c : s) {
            if (!std::isdigit(c)) return false;
        }
        return true;
    }

    static int DefaultAvatarIndex(const std::string& uid, const std::string& disc = "0") {
        if (!IsNumericSnowflake(uid)) return -1;
        try {
            if (disc.empty() || disc == "0") {
                uint64_t sf = std::stoull(uid);
                return static_cast<int>((sf >> 22) % 6ULL);
            }
            return static_cast<int>(std::stoull(disc) % 5ULL);
        } catch (...) {
            return -1;
        }
    }

    static uint32_t DefaultAvatarColor(int idx) {
        static constexpr uint32_t kDefaultColors[6] = {
            0x5865F2, // 0: Blurple
            0x747F8D, // 1: Gray
            0x23A55A, // 2: Green
            0xF0B232, // 3: Yellow
            0xF23F43, // 4: Red
            0xEB459E, // 5: Pink
        };
        if (idx < 0 || idx > 5) return 0x5865F2;
        return kDefaultColors[idx];
    }

    std::string AvatarCdnPath() const {
        if (id.empty()) return {};
        if (!avatar_hash.empty()) {
            return "/avatars/" + id + "/" + avatar_hash + ".png?size=64";
        }
        if (is_live_user) {
            int idx = DefaultAvatarIndex(id, discriminator);
            if (idx >= 0) return "/embed/avatars/" + std::to_string(idx) + ".png";
        }
        return {};
    }
};

struct Attachment {
    std::string id;
    std::string filename;
    std::string url;
    std::string proxy_url;
    std::string content_type;
    uint64_t size = 0;
    int width = 0;
    int height = 0;

    bool IsImage() const {
        if (content_type.rfind("image/", 0) == 0) return true;
        auto pos = filename.find_last_of('.');
        if (pos == std::string::npos) return false;
        std::string ext = filename.substr(pos);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".gif" || ext == ".webp" || ext == ".bmp";
    }
};

struct Reaction {
    std::string emoji;
    int count = 1;
    bool me = false;
    std::string emoji_id;
    bool animated = false;

    std::string EmojiCdnPath() const {
        if (emoji_id.empty()) return {};
        return "/emojis/" + emoji_id + ".png?size=32";
    }
};

struct MessageButton {
    std::string label;
    std::string emoji;
    std::string emoji_id;
    std::string url;
    int style = 2; // 1=Primary, 2=Secondary, 3=Success, 4=Danger, 5=Link
    bool disabled = false;

    std::string EmojiCdnPath() const {
        if (emoji_id.empty()) return {};
        return "/emojis/" + emoji_id + ".png?size=32";
    }
};

struct EmbedField {
    std::string name;
    std::string value;
};

struct Embed {
    std::string author;
    std::string provider;
    std::string title;
    std::string url;
    std::string description;
    std::string footer;
    std::string thumbnail_url;
    std::string image_url;
    uint32_t color = 0x5865F2;
    std::vector<EmbedField> fields;
    bool is_media_only = false; // gifv / pure image embeds (e.g. Tenor, Giphy, direct image links)
    bool is_gifv = false;
    int width = 0;
    int height = 0;
};

inline std::string StripMessageSentinels(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c != 0x1E && c != 0x1F) out.push_back(static_cast<char>(c));
    }
    return out;
}

struct Message {
    std::string id;
    std::string channel_id;
    std::string author_id;
    std::string author_name;
    uint32_t author_color = 0xF2F3F5;
    uint32_t avatar_color = 0x5865F2;
    bool author_bot = false;
    std::string content;
    std::string timestamp;
    bool edited = false;
    bool pinned = false;
    std::string reply_author;
    std::string reply_preview;
    std::vector<Embed> embeds;
    std::vector<Reaction> reactions;
    std::string author_avatar_hash;
    std::string author_discriminator = "0";
    bool is_live_user = false;
    int type = 0; // 0=Default, 3=Call, 19=Reply
    std::vector<Attachment> attachments;
    std::vector<MessageButton> buttons;
    std::string date_label;      // e.g. "December 9, 2026" for date dividers
    bool mention_everyone = false;
    std::string author_decoration_asset;

    std::string DecorationCdnPath() const {
        if (!is_live_user || author_decoration_asset.empty()) return {};
        return "/avatar-decoration-presets/" + author_decoration_asset + ".png?size=64";
    }

    std::string AvatarCdnPath() const {
        if (author_id.empty()) return {};
        if (!author_avatar_hash.empty()) {
            return "/avatars/" + author_id + "/" + author_avatar_hash + ".png?size=64";
        }
        if (is_live_user) {
            int idx = User::DefaultAvatarIndex(author_id, author_discriminator);
            if (idx >= 0) return "/embed/avatars/" + std::to_string(idx) + ".png";
        }
        return {};
    }
};

struct Channel {
    std::string id;
    std::string guild_id;
    std::string name;
    std::string topic;
    ChannelType type = ChannelType::GuildText;
    std::string parent_id;
    int position = 0;
    int unread_count = 0;
    bool collapsed = false;
    std::vector<std::string> voice_participants;
    std::string recipient_id;
    std::string recipient_avatar_hash;
    bool recipient_system = false;
    int member_count = 0;
    std::string last_message_id;
    std::string icon_hash;
    std::string recipient_discriminator = "0";
    PresenceStatus recipient_status = PresenceStatus::Offline;
    bool is_live_user = false;
    int mention_count = 0;
    bool has_unread = false;
    bool muted = false;
    bool can_send = true;
    std::vector<PermissionOverwrite> permission_overwrites;

    bool IsVoiceLike() const {
        return type == ChannelType::GuildVoice || type == ChannelType::GuildStageVoice;
    }

    bool IsTextLike() const {
        return type == ChannelType::GuildText || type == ChannelType::GuildAnnouncement ||
               type == ChannelType::GuildForum || type == ChannelType::GuildMedia;
    }

    std::string AvatarCdnPath() const {
        if (type == ChannelType::GroupDM && !icon_hash.empty() && !id.empty()) {
            return "/channel-icons/" + id + "/" + icon_hash + ".png?size=64";
        }
        if (!recipient_id.empty() && !recipient_avatar_hash.empty()) {
            return "/avatars/" + recipient_id + "/" + recipient_avatar_hash + ".png?size=64";
        }
        if (is_live_user && type == ChannelType::DM && !recipient_id.empty()) {
            int idx = User::DefaultAvatarIndex(recipient_id, recipient_discriminator);
            if (idx >= 0) return "/embed/avatars/" + std::to_string(idx) + ".png";
        }
        return {};
    }
};

struct GuildFolder {
    std::string id;
    std::string name;
    uint32_t color = 0x5865F2;
    bool has_color = false;
    bool is_folder = false;
    bool collapsed = true;
    std::vector<std::string> guild_ids;
};

struct Guild {
    std::string id;
    std::string name;
    std::string acronym;
    std::string icon_hash;
    std::string banner_hash;
    int premium_subscription_count = 0;
    int premium_tier = 0;
    uint32_t icon_color = 0x5865F2;
    bool unread = false;
    int mentions = 0;
    std::string owner_id;
    bool is_live_guild = false;
    std::vector<GuildRole> roles;
    std::vector<std::string> my_role_ids;
    std::vector<Channel> channels;
    std::vector<User> members;

    std::string IconCdnPath() const {
        if (id.empty() || icon_hash.empty()) return {};
        return "/icons/" + id + "/" + icon_hash + ".png?size=64";
    }

    std::string BannerCdnPath() const {
        if (id.empty() || banner_hash.empty()) return {};
        return "/banners/" + id + "/" + banner_hash + ".png?size=480";
    }
};

// Computes exact Discord channel permissions (roles + @everyone/role/member overwrites),
// filters out unreadable / "__hidden__" channels & empty categories, and sorts into exact
// Discord channel-tree order (uncategorized text/voice -> categories by position -> children by text-first & position).
inline void SortAndFilterGuildChannels(Guild& g, const std::string& my_user_id) {
    constexpr uint64_t kPermAdministrator = 1ULL << 3;
    constexpr uint64_t kPermViewChannel   = 1ULL << 10;
    constexpr uint64_t kPermSendMessages  = 1ULL << 11;

    std::map<std::string, uint64_t> role_perms;
    for (const auto& r : g.roles) role_perms[r.id] = r.permissions;

    std::map<std::string, bool> my_roles;
    for (const auto& rid : g.my_role_ids) my_roles[rid] = true;

    bool is_owner = (!g.owner_id.empty() && !my_user_id.empty() && g.owner_id == my_user_id);
    uint64_t base_perms = 0;
    bool has_role_data = !g.roles.empty();
    if (is_owner) {
        base_perms = ~0ULL;
    } else if (has_role_data) {
        auto it_ev = role_perms.find(g.id);
        if (it_ev != role_perms.end()) base_perms |= it_ev->second;
        for (const auto& rid : g.my_role_ids) {
            auto it = role_perms.find(rid);
            if (it != role_perms.end()) base_perms |= it->second;
        }
        if ((base_perms & kPermAdministrator) != 0) base_perms = ~0ULL;
    }

    auto computeChannelPerms = [&](const Channel& ch) -> uint64_t {
        if (is_owner || (has_role_data && (base_perms & kPermAdministrator) != 0)) return ~0ULL;
        uint64_t perms = has_role_data ? base_perms : (kPermViewChannel | kPermSendMessages);
        // 1. @everyone overwrite
        for (const auto& ow : ch.permission_overwrites) {
            if (ow.id == g.id) {
                perms &= ~ow.deny;
                perms |= ow.allow;
            }
        }
        // 2. Role overwrites combined
        uint64_t role_allow = 0, role_deny = 0;
        for (const auto& ow : ch.permission_overwrites) {
            if (ow.type == 0 && ow.id != g.id && my_roles.find(ow.id) != my_roles.end()) {
                role_allow |= ow.allow;
                role_deny |= ow.deny;
            }
        }
        perms &= ~role_deny;
        perms |= role_allow;
        // 3. Member-specific overwrite
        if (!my_user_id.empty()) {
            for (const auto& ow : ch.permission_overwrites) {
                if (ow.type == 1 && ow.id == my_user_id) {
                    perms &= ~ow.deny;
                    perms |= ow.allow;
                }
            }
        }
        return perms;
    };

    auto snowflakeLess = [](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return a.size() < b.size();
        return a < b;
    };
    auto chLess = [&](const Channel& a, const Channel& b) {
        if (a.position != b.position) return a.position < b.position;
        return snowflakeLess(a.id, b.id);
    };

    std::vector<Channel> categories;
    std::vector<Channel> uncat_text;
    std::vector<Channel> uncat_voice;
    std::map<std::string, std::vector<Channel>> cat_text;
    std::map<std::string, std::vector<Channel>> cat_voice;
    std::map<std::string, bool> valid_cat_ids;

    for (const auto& ch : g.channels) {
        if (ch.type == ChannelType::GuildCategory) {
            if (ch.name == "__hidden__") continue;
            valid_cat_ids[ch.id] = true;
            categories.push_back(ch);
        }
    }

    for (auto ch : g.channels) {
        if (ch.type == ChannelType::GuildCategory) continue;
        if (!ch.IsTextLike() && !ch.IsVoiceLike()) continue;
        if (ch.name == "__hidden__") continue;

        uint64_t perms = computeChannelPerms(ch);
        if ((perms & kPermViewChannel) == 0) continue;
        ch.can_send = ((perms & kPermSendMessages) != 0);

        bool has_parent = (!ch.parent_id.empty() && valid_cat_ids.count(ch.parent_id) > 0);
        if (has_parent) {
            if (ch.IsVoiceLike()) cat_voice[ch.parent_id].push_back(std::move(ch));
            else cat_text[ch.parent_id].push_back(std::move(ch));
        } else {
            if (ch.IsVoiceLike()) uncat_voice.push_back(std::move(ch));
            else uncat_text.push_back(std::move(ch));
        }
    }

    std::sort(categories.begin(), categories.end(), chLess);
    std::sort(uncat_text.begin(), uncat_text.end(), chLess);
    std::sort(uncat_voice.begin(), uncat_voice.end(), chLess);

    std::vector<Channel> ordered;
    ordered.reserve(g.channels.size());
    for (auto& c : uncat_text) ordered.push_back(std::move(c));
    for (auto& c : uncat_voice) ordered.push_back(std::move(c));

    for (auto& cat : categories) {
        auto& ct = cat_text[cat.id];
        auto& cv = cat_voice[cat.id];
        std::sort(ct.begin(), ct.end(), chLess);
        std::sort(cv.begin(), cv.end(), chLess);
        if (g.is_live_guild && ct.empty() && cv.empty()) {
            // Hide empty categories whose channels are all hidden/restricted (matches real Discord!)
            continue;
        }
        ordered.push_back(std::move(cat));
        for (auto& c : ct) ordered.push_back(std::move(c));
        for (auto& c : cv) ordered.push_back(std::move(c));
    }

    g.channels = std::move(ordered);

    // Recompute guild mentions & unread flag across VISIBLE channels only
    if (g.is_live_guild) {
        int total_mentions = 0;
        bool any_unread = false;
        for (const auto& c : g.channels) {
            if (c.type == ChannelType::GuildCategory) continue;
            total_mentions += c.mention_count;
            if (!c.muted && c.has_unread) any_unread = true;
        }
        g.mentions = total_mentions;
        g.unread = any_unread;
    }
}

inline std::string FormatCurrentTimestamp() {
    std::time_t t = std::time(nullptr);
    std::tm local_tm{};
    localtime_s(&local_tm, &t);
    char buf[64]{};
    int hour12 = local_tm.tm_hour % 12;
    if (hour12 == 0) hour12 = 12;
    const char* ampm = local_tm.tm_hour >= 12 ? "PM" : "AM";
    std::snprintf(buf, sizeof(buf), "Today at %d:%02d %s", hour12, local_tm.tm_min, ampm);
    return buf;
}

inline uint32_t ColorFromId(const std::string& id) {
    static constexpr uint32_t kPalette[] = {
        0x5865F2, 0x57F287, 0xFEE75C, 0xEB459E, 0xED4245,
        0x3BA55C, 0xFAA61A, 0x1ABC9C, 0x9B59B6, 0xE67E22
    };
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : id) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return kPalette[h % (sizeof(kPalette) / sizeof(kPalette[0]))];
}

inline std::string MakeAcronym(const std::string& name) {
    std::string out;
    bool take = true;
    for (unsigned char c : name) {
        if (c == ' ' || c == '-' || c == '_') {
            take = true;
        } else if (take && out.size() < 3) {
            out.push_back(static_cast<char>(c));
            take = false;
        }
    }
    if (out.empty() && !name.empty()) out.push_back(name[0]);
    return out;
}

struct AppState {
    std::mutex mutex;

    // Auth & connection
    std::string auth_token;
    bool live_connected = false;
    std::string connection_banner = "Local Native Mode — Click Settings / Connect to sign in with Discord";
    int gateway_ping_ms = 0;

    // Current user
    User me;

    // Navigation
    bool in_dms = false;
    std::string active_guild_id;
    std::string active_channel_id;
    std::vector<Guild> guilds;
    std::vector<GuildFolder> guild_folders;
    std::vector<Channel> dm_channels;
    std::map<std::string, std::vector<Message>> messages;

    // Typing indicators per channel
    std::map<std::string, std::string> typing_user;

    // Voice state
    std::string voice_guild_id;
    std::string voice_channel_id;
    std::string voice_channel_name;
    bool self_mute = false;
    bool self_deaf = false;
    float mic_level = 0.0f;
    bool is_speaking = false;
    std::vector<std::string> audio_input_devices;
    std::vector<std::string> audio_output_devices;
    int selected_input_idx = 0;
    int selected_output_idx = 0;

    // UI state
    ThemeMode theme = ThemeMode::Dark;
    bool show_splash = false;
    int splash_frame = 0;
    std::string splash_quote = "Upsorbing the Contents";
    float splash_progress = 0.0f;

    bool show_member_list = true;
    bool show_settings_modal = false;
    int settings_tab = static_cast<int>(SettingsTabId::Account); // SettingsTabId enum
    bool show_login_modal = false; // Full 1-to-1 Discord login screen
    int login_mode = 0;            // 0=Email & Password, 1=Token, 2=2FA TOTP
    std::string login_mfa_ticket;
    std::string login_mfa_code;
    bool login_busy = false;
    bool login_show_password = false;
    bool show_quick_switcher = false;
    bool show_pinned_panel = false;
    bool show_emoji_picker = false;
    bool show_profile_popover = false;
    bool show_status_submenu = false;
    bool show_new_message_modal = false;

    // Message context menu (••• / right-click), bookmarks & native text selection
    std::string msg_menu_id;
    float msg_menu_x = 0.0f;
    float msg_menu_y = 0.0f;
    int msg_menu_submenu = 0; // 0=none, 1=reminder, 2=apps
    std::set<std::string> bookmarked_msg_ids;
    bool msg_sel_active = false;
    bool msg_sel_dragging = false;
    std::string msg_sel_block_key;
    std::wstring msg_sel_text;
    uint32_t msg_sel_anchor = 0;
    uint32_t msg_sel_caret = 0;
    std::string toast_text;
    float toast_timer = 0.0f;
    std::string new_msg_search;
    std::string new_msg_group_name;
    int new_msg_focus = 0; // 0=search, 1=group_name
    std::vector<std::string> new_msg_selected_ids;
    int new_msg_selected_idx = 0;

    // Friends / DM Home
    bool show_friends_view = false;
    int friends_tab = 0; // 0=Online, 1=All, 2=Pending, 3=Add Friend
    std::vector<User> friends;
    struct FriendRequest {
        User user;
        bool incoming = true;
    };
    std::vector<FriendRequest> pending_friends;
    std::string friends_search;
    bool friends_search_focused = false;
    bool friends_search_select_all = false;
    float friends_scroll_offset = 0.0f;
    std::string friends_menu_user_id;
    float friends_menu_x = 0.0f;
    float friends_menu_y = 0.0f;
    std::string add_friend_username;
    std::string add_friend_note;
    int add_friend_focus = 0; // 0=username, 1=note
    bool add_friend_select_all = false;
    std::string add_friend_status;

    // Smooth 60fps animation state
    float anim_time = 0.0f;
    std::map<std::string, float> guild_hover_t;
    std::string hovered_message_id;

    // Composer & search
    std::string composer_text;
    std::map<std::string, std::string> drafts; // channel_id -> unsent draft text
    size_t composer_cursor = 0;
    size_t text_sel_anchor = 0;
    bool text_select_all = false;
    std::string reply_to_message_id;
    std::string reply_to_author;
    std::string reply_to_preview;
    std::string search_query;
    bool search_focused = false;
    std::string login_input_token;
    std::string login_email;
    std::string login_password;
    int login_field_focus = 0; // 0=token, 1=email, 2=password
    std::string login_status;
    std::string qr_url;
    int qr_size = 0;
    std::vector<uint8_t> qr_matrix;
    std::string qr_status = "Connecting to QR gateway...";
    std::string quick_switcher_query;
    int quick_switcher_selected_idx = 0;

    // Scroll offsets
    float chat_scroll_offset = 0.0f; // 0 = pinned to bottom
    float channel_scroll_offset = 0.0f;
    float guild_scroll_offset = 0.0f;
    float member_scroll_offset = 0.0f;
    float settings_scroll_offset = 0.0f;

    // Settings state (Full 2026 Discord Settings parity — dynamic API + proto + local JSON)
    bool reveal_email = false;
    bool reveal_phone = false;
    std::string settings_search;
    bool settings_search_focused = false;
    bool settings_account_highlight = false;
    std::string settings_active_anchor = "Account Info";
    float settings_nav_scroll = 0.0f;
    float settings_max_scroll = 0.0f;
    float settings_nav_max_scroll = 0.0f;
    std::string settings_subview;        // "", "devices", "mfa", "data_request"
    std::string settings_open_dropdown;  // Currently expanded dropdown ID
    std::string settings_gift_code;
    bool settings_gift_focused = false;
    std::string settings_status_toast;
    std::map<std::string, float> settings_anchor_offsets;
    std::vector<std::pair<std::string, float>> settings_ordered_anchors;

    UserSettings settings;
    CustomizationState customization;
    std::vector<AuthSession> auth_sessions;
    std::vector<UserConnection> user_connections;
    std::vector<AuthorizedApp> authorized_apps;
    std::vector<BillingSubscription> billing_subscriptions;
    std::vector<PaymentSource> payment_sources;
    std::vector<BoostSlot> boost_slots;
    bool settings_data_loaded = false;
    bool settings_data_loading = false;

    int appearance_icon_idx = 0;
    bool appearance_compact = false;
    bool appearance_search_all_dms = true;
    bool appearance_streamer_mode = false;
    int dm_nav_section = 0; // 0=Friends, 1=Message Requests, 2=Nitro, 3=Shop, 4=Family Center, 5=Quests, 6=Customization
    int msg_requests_tab = 0; // 0=Requests, 1=Spam
    struct MessageRequest {
        User user;
        std::string date;
        std::string preview;
        std::string mutual_context = "No Mutual Servers";
        bool is_spam = false;
    };
    std::vector<MessageRequest> message_requests;

    // Debug telemetry (only rendered when discord::debug::ENABLE_DEBUG == true)
    float debug_fps = 60.0f;
    float debug_frame_ms = 0.0f;
    std::string debug_hovered_action;

    // Rich presence received from local discord-ipc-0
    std::string rpc_activity_name;
    std::string rpc_activity_details;

    void SortFriendsAlphabetically() {
        auto toLower = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return s;
        };
        std::sort(friends.begin(), friends.end(), [&](const User& a, const User& b) {
            std::string ka = toLower(a.display_name.empty() ? a.username : a.display_name);
            std::string kb = toLower(b.display_name.empty() ? b.username : b.display_name);
            if (ka != kb) return ka < kb;
            return a.id < b.id;
        });
    }

    void PopulateDefaultWorkspace() {
        guild_folders.clear();
        guild_scroll_offset = 0.0f;
        customization.PopulateDefaults();
        settings_data_loaded = false;
        settings_data_loading = false;
        auth_sessions = {
            {"local_win", "Windows", "Discord Native C++", "Local Device", "Active now", true}
        };
        user_connections = {
            {"conn_gh", "github", "native-cpp-dev", true, false, true, 1},
            {"conn_st", "steam", "NativePlayer", true, true, true, 1}
        };
        authorized_apps = {
            {"app_1", "1001", "Discord Native C++ RPC", "Local Rich Presence & Overlay IPC bridge.", {"identify", "rpc"}}
        };
        billing_subscriptions.clear();
        payment_sources.clear();
        boost_slots.clear();
        me.id = "100000000000000001";
        me.email = "native_user@example.local";
        me.phone = "+15550199999";
        me.mfa_enabled = true;
        me.verified = true;
        me.premium_type = 0;
        me.bio = "Pure Win32 + Direct2D + WinHTTP + WASAPI native Discord client.";
        me.username = "native_user";
        me.display_name = "NativeUser";
        me.avatar_color = 0x5865F2;
        me.role_color = 0x5865F2;
        me.role_name = "Core Maintainers";
        me.status = PresenceStatus::Online;
        me.custom_status = "Running Discord in Pure C++";

        // DM Channels (with stable recipient_id matching friends[])
        Channel dm_alex{"dm_2", "", "Alex Chen", "Working on Direct2D shaders", ChannelType::DM, "", 1, 1, false, {}};
        dm_alex.recipient_id = "u_2";
        dm_alex.recipient_status = PresenceStatus::Online;
        Channel dm_maya{"dm_3", "", "Maya Lin", "Voice latency down to 12ms!", ChannelType::DM, "", 2, 0, false, {}};
        dm_maya.recipient_id = "u_3";
        dm_maya.recipient_status = PresenceStatus::Online;
        Channel dm_discord{"dm_1", "", "Discord", "Official Discord Message", ChannelType::DM, "", 0, 0, false, {}};
        dm_discord.recipient_id = "u_4";
        dm_discord.recipient_system = true;
        dm_discord.recipient_status = PresenceStatus::Online;
        dm_channels = {dm_alex, dm_maya, dm_discord};

        // Guild 1: Discord C++ HQ
        Guild g1;
        g1.id = "guild_1";
        g1.name = "Discord Native C++";
        g1.acronym = "DC+";
        g1.icon_color = 0x5865F2;
        g1.channels = {
            {"cat_1", "guild_1", "INFORMATION", "", ChannelType::GuildCategory, "", 0, 0, false, {}},
            {"ch_welcome", "guild_1", "welcome", "Welcome to Discord Native C++ — lightweight Win32/Direct2D client", ChannelType::GuildAnnouncement, "cat_1", 1, 0, false, {}},
            {"ch_changelog", "guild_1", "releases", "Build & binary parity reports for all 9 DLLs and 8 EXEs", ChannelType::GuildText, "cat_1", 2, 0, false, {}},
            {"cat_2", "guild_1", "TEXT CHANNELS", "", ChannelType::GuildCategory, "", 3, 0, false, {}},
            {"ch_general", "guild_1", "general", "Zero Electron. Pure Win32 + Direct2D + WinHTTP Gateway v10 + WASAPI", ChannelType::GuildText, "cat_2", 4, 0, false, {}},
            {"ch_cpp", "guild_1", "engine-dev", "Direct2D rendering, DirectWrite layout, and Gateway WebSocket protocol", ChannelType::GuildText, "cat_2", 5, 2, false, {}},
            {"ch_reverse", "guild_1", "dll-parity", "discord_wer, discord_aegis, discord_overlay_sdk, DiscordHook, discord_game_sdk", ChannelType::GuildText, "cat_2", 6, 0, false, {}},
            {"cat_3", "guild_1", "VOICE CHANNELS", "", ChannelType::GuildCategory, "", 7, 0, false, {}},
            {"vc_lounge", "guild_1", "General Voice", "WASAPI Low-Latency Voice Channel", ChannelType::GuildVoice, "cat_3", 8, 0, false, {"Alex Chen"}},
            {"vc_coding", "guild_1", "Code Review", "Pair programming voice room", ChannelType::GuildVoice, "cat_3", 9, 0, false, {}},
        };
        g1.members = {
            me,
            {"u_2", "alex_d2d", "Alex Chen", "0", "Direct2D 60fps", "Visual Studio 2022", 0x3BA55C, 0x57F287, "Core Maintainers", PresenceStatus::Online, false},
            {"u_3", "maya_audio", "Maya Lin", "0", "Tuning WASAPI capture", "", 0xEB459E, 0xEB459E, "Core Maintainers", PresenceStatus::Online, false},
            {"u_4", "clyde_bot", "Clyde", "0", "Monitoring Gateway v10", "", 0x5865F2, 0x5865F2, "Bots", PresenceStatus::Online, true},
            {"u_5", "sam_net", "Sam Rivera", "0", "Testing WinHTTP WebSocket", "", 0xFAA61A, 0xFEE75C, "Contributors", PresenceStatus::Idle, false},
            {"u_6", "jordan_re", "Jordan Park", "0", "In Ghidra", "", 0xED4245, 0xED4245, "Contributors", PresenceStatus::Dnd, false},
            {"u_7", "kai_gpu", "Kai Tanaka", "0", "", "", 0x1ABC9C, 0x949BA4, "Offline", PresenceStatus::Offline, false},
        };

        // Guild 2: Gaming Lounge
        Guild g2;
        g2.id = "guild_2";
        g2.name = "Gaming & Overlay";
        g2.acronym = "GO";
        g2.icon_color = 0x23A55A;
        g2.unread = true;
        g2.mentions = 12;
        g2.channels = {
            {"cat_g2_1", "guild_2", "LOBBY", "", ChannelType::GuildCategory, "", 0, 0, false, {}},
            {"ch_g2_chat", "guild_2", "squad-chat", "In-game overlay & Rich Presence testing", ChannelType::GuildText, "cat_g2_1", 1, 1, false, {}},
            {"vc_g2_squad", "guild_2", "Squad Voice", "", ChannelType::GuildVoice, "cat_g2_1", 2, 0, false, {}},
        };
        g2.members = { me, g1.members[1], g1.members[5] };

        // Guild 3: Systems Programming
        Guild g3;
        g3.id = "guild_3";
        g3.name = "Win32 Systems";
        g3.acronym = "W32";
        g3.icon_color = 0xE67E22;
        g3.channels = {
            {"cat_g3_1", "guild_3", "CHANNELS", "", ChannelType::GuildCategory, "", 0, 0, false, {}},
            {"ch_g3_main", "guild_3", "win32-internals", "COM, DirectX, WASAPI, WinHTTP, PE binaries", ChannelType::GuildText, "cat_g3_1", 1, 0, false, {}},
        };
        g3.members = { me, g1.members[2], g1.members[4] };

        guilds = {g1, g2, g3};
        active_guild_id = "guild_1";
        active_channel_id = "ch_general";

        // Populate friends list for DM Home Friends view
        friends = {
            g1.members[1], g1.members[2], g1.members[4], g1.members[5], g1.members[6]
        };
        pending_friends = {
            {{"u_p1", "rust_dev", "Rustacean", "0", "Incoming Friend Request", "", 0x5865F2, 0x5865F2, "", PresenceStatus::Online, false}, true},
            {{"u_p2", "shader_wiz", "ShaderWizard", "0", "Outgoing Friend Request", "", 0x1ABC9C, 0x1ABC9C, "", PresenceStatus::Idle, false}, false},
        };
        message_requests = {
            {{"u_sp1", "promo_bot", "PromoBot", "0", "", "", 0xFAA61A, 0xFAA61A, "", PresenceStatus::Offline, false}, "12/20/2026", "Limited-time server boost offer", "1 Mutual Server", true},
            {{"u_sp2", "unknown_sender", "UnknownUser", "0", "", "", 0xED4245, 0xED4245, "", PresenceStatus::Offline, false}, "12/21/2026", "Check out this link...", "No Mutual Servers", true},
        };

        // Populate rich initial messages in #general
        Embed welcome_embed;
        welcome_embed.author = "Discord Native C++ Runtime";
        welcome_embed.title = "Full Native C++ Rebuild — Ready";
        welcome_embed.description = "Rebuilt from scratch in C++20 with Direct2D + DirectWrite UI, real Discord REST v10 & Gateway v10 WebSocket networking, WASAPI voice engine, local `discord-ipc-0` RPC server, and all 9 custom DLLs + 7 helper EXEs.";
        welcome_embed.color = 0x5865F2;
        welcome_embed.fields = {
            {"Memory Footprint", "~18 MB (vs ~500 MB Electron)"},
            {"Server Connection", "Click Connect / Settings to sign in live with Discord"},
        };
        welcome_embed.footer = "Press Ctrl+K for Quick Switcher • Click any voice channel to test WASAPI audio";

        messages["ch_general"] = {
            {"m_1", "ch_general", "u_4", "Clyde", 0x5865F2, 0x5865F2, true,
             "Welcome to **Discord Native C++**! Every panel, channel list, markdown block, and real-time Gateway connection is running natively with zero Chromium/Electron overhead.",
             "Today at 5:00 PM", false, true, "", "", {welcome_embed}, {{"🔥", 4, true}, {"⚡", 3, false}}},
            {"m_2", "ch_general", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
             "All 9 custom DLLs (`discord_wer`, `discord_aegis`, `discord_overlay_sdk`, `DiscordHook`, `discord_game_sdk`) have matching exports, ordinals, and protocols.",
             "Today at 5:04 PM", false, false, "", "", {}, {{"✅", 2, false}}},
            {"m_3", "ch_general", "u_3", "Maya Lin", 0xEB459E, 0xEB459E, false,
             "You can connect to real Discord servers anytime by clicking the **Connect** button in the top bar or Settings → My Account, or keep chatting right here!",
             "Today at 5:08 PM", false, false, "Alex Chen", "All 9 custom DLLs (discord_wer, discord_aegis...) have matching exports...", {}, {}},
        };

        messages["ch_welcome"] = {
            {"mw_1", "ch_welcome", "u_4", "Clyde", 0x5865F2, 0x5865F2, true,
             "This native C++ client supports:\n- **Discord REST API v10** & **Gateway WebSocket v10** over WinHTTP TLS\n- **Dark, Midnight (AMOLED), and Light** themes\n- **WASAPI** voice device enumeration & live microphone level metering\n- **Local RPC IPC** (`discord-ipc-0`) compatible with `discord_game_sdk`",
             "Today at 4:55 PM", false, true, "", "", {}, {{"🚀", 5, true}}},
        };

        messages["ch_changelog"] = {
            {"mc_1", "ch_changelog", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
             "Built `discord_wer.dll`, `discord_aegis_{x86,x64}.dll`, `discord_overlay_sdk_{x86,x64}.dll`, `DiscordHook{,64}.dll`, `discord_game_sdk_{x86,x64}.dll`, and all 8 EXEs in pure C++.",
             "Today at 5:10 PM", false, false, "", "", {}, {}},
        };

        messages["ch_cpp"] = {
            {"md_1", "ch_cpp", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
             "Hardware-accelerated Direct2D swapchain renders the entire UI at native refresh rate with `Segoe UI` DirectWrite typography and custom vector icons.",
             "Today at 5:12 PM", false, false, "", "", {}, {}},
        };

        messages["ch_reverse"] = {
            {"mr_1", "ch_reverse", "u_6", "Jordan Park", 0xED4245, 0xED4245, false,
             "Verified exact `DiscordVersion` semver (`2.3.0`), `discord_wer` Crashpad exception filters (`0xC0000005`, `0xC000001D`, `0xC0000409`, `0xC0000602`), and overlay IPC pipes.",
             "Today at 5:14 PM", false, false, "", "", {}, {}},
        };

        messages["ch_g2_chat"] = {
            {"mg2_1", "ch_g2_chat", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
             "Overlay click zones and DXGI Present hooks are wired up and ready!",
             "Today at 5:15 PM", false, false, "", "", {}, {}},
        };

        messages["ch_g3_main"] = {
            {"mg3_1", "ch_g3_main", "u_5", "Sam Rivera", 0xFEE75C, 0xFAA61A, false,
             "WinHTTP WebSocket gives us native TLS 1.3 Gateway v10 connectivity with zero OpenSSL bloat.",
             "Today at 5:16 PM", false, false, "", "", {}, {}},
        };

        messages["dm_1"] = {
            {"mdm_1", "dm_1", "u_4", "Clyde", 0x5865F2, 0x5865F2, true,
             "Hi! I'm Clyde. Sign in with your Discord account token in Settings to load your live servers, channels, and DMs.",
             "Today at 5:00 PM", false, false, "", "", {}, {}},
        };
        Message dm_file{"mdm_2a", "dm_2", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
                        "", "12/19/2026 11:32 AM", false, false, "", "", {}, {}};
        dm_file.attachments.push_back({"att_1", "DiscordNativeCpp-Release.zip", "https://github.com", "", "application/zip", 680386, 0, 0});

        Message dm_call{"mdm_2b", "dm_2", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
                        "Alex Chen started a call that lasted 44 minutes.", "12/19/2026 11:37 AM", false, false, "", "", {}, {}};
        dm_call.type = 3;

        Embed dm_embed;
        dm_embed.provider = "Rufus";
        dm_embed.title = "Rufus - Create bootable USB drives the easy way";
        dm_embed.url = "https://rufus.ie/en/";
        dm_embed.description = "Rufus: Create bootable USB drives the easy way";
        dm_embed.color = 0x5865F2;
        Message dm_link{"mdm_2c", "dm_2", "u_2", "Alex Chen", 0x57F287, 0x3BA55C, false,
                        "https://rufus.ie/en/", "12/19/2026 11:38 AM", false, false, "", "", {dm_embed}, {}};

        Message dm_reply{"mdm_2d", "dm_2", me.id, me.display_name, 0x5865F2, 0x5865F2, false,
                         "Hey! Try switching themes in Settings -> Appearance or joining the General Voice channel.",
                         "12/19/2026 12:36 PM", false, false, "", "", {}, {}};

        messages["dm_2"] = {dm_file, dm_call, dm_link, dm_reply};
        messages["dm_3"] = {
            {"mdm_3", "dm_3", "u_3", "Maya Lin", 0xEB459E, 0xEB459E, false,
             "WASAPI microphone capture is hooked up and showing live speaking indicators.",
             "Today at 5:07 PM", false, false, "", "", {}, {}},
        };
    }

    void SwitchActiveChannel(const std::string& new_channel_id) {
        if (!active_channel_id.empty()) {
            if (composer_text.empty()) drafts.erase(active_channel_id);
            else drafts[active_channel_id] = composer_text;
        }
        active_channel_id = new_channel_id;
        auto it = drafts.find(new_channel_id);
        composer_text = (it != drafts.end()) ? it->second : "";
        composer_cursor = composer_text.size();
        text_sel_anchor = composer_cursor;
        text_select_all = false;
    }

    void CreateOrOpenNewMessage() {
        if (new_msg_selected_ids.empty()) return;
        if (new_msg_selected_ids.size() == 1) {
            const std::string& uid = new_msg_selected_ids[0];
            for (const auto& dm : dm_channels) {
                if (dm.type == ChannelType::DM && dm.recipient_id == uid) {
                    in_dms = true;
                    show_friends_view = false;
                    show_new_message_modal = false;
                    SwitchActiveChannel(dm.id);
                    return;
                }
            }
        }
        std::string names;
        for (const auto& uid : new_msg_selected_ids) {
            for (const auto& f : friends) {
                if (f.id == uid) {
                    if (!names.empty()) names += ", ";
                    names += f.display_name;
                    break;
                }
            }
        }
        std::string new_id = "dm_local_" + std::to_string(dm_channels.size() + 1);
        std::string ch_name = !new_msg_group_name.empty() ? new_msg_group_name : (names.empty() ? "Group DM" : names);
        Channel ch{new_id, "", ch_name,
                   new_msg_selected_ids.size() > 1 ? (std::to_string(new_msg_selected_ids.size() + 1) + " Members") : "",
                   new_msg_selected_ids.size() > 1 ? ChannelType::GroupDM : ChannelType::DM, "", 0, 0, false, {}};
        if (new_msg_selected_ids.size() == 1) ch.recipient_id = new_msg_selected_ids[0];
        dm_channels.insert(dm_channels.begin(), ch);
        in_dms = true;
        show_friends_view = false;
        show_new_message_modal = false;
        SwitchActiveChannel(new_id);
    }

    Guild* ActiveGuild() {
        for (auto& g : guilds) {
            if (g.id == active_guild_id) return &g;
        }
        return guilds.empty() ? nullptr : &guilds[0];
    }

    Channel* ActiveChannel() {
        if (in_dms) {
            for (auto& c : dm_channels) {
                if (c.id == active_channel_id) return &c;
            }
            return dm_channels.empty() ? nullptr : &dm_channels[0];
        }
        Guild* g = ActiveGuild();
        if (!g) return nullptr;
        for (auto& c : g->channels) {
            if (c.id == active_channel_id) return &c;
        }
        for (auto& c : g->channels) {
            if (c.type == ChannelType::GuildText || c.type == ChannelType::GuildAnnouncement) return &c;
        }
        return nullptr;
    }
};

struct QuickSwitcherItem {
    std::string label;
    std::string action;
    std::string param1;
    std::string param2;
    bool is_draft = false;
};

inline std::vector<QuickSwitcherItem> BuildQuickSwitcherResults(const AppState& state) {
    std::vector<QuickSwitcherItem> out;
    std::string q = state.quick_switcher_query;
    bool users_only = (!q.empty() && q[0] == '@');
    bool text_only = (!q.empty() && q[0] == '#');
    bool voice_only = (!q.empty() && q[0] == '!');
    bool servers_only = (!q.empty() && q[0] == '*');
    bool games_only = (!q.empty() && q[0] == '$');
    std::string filter = (users_only || text_only || voice_only || servers_only || games_only) ? q.substr(1) : q;
    std::transform(filter.begin(), filter.end(), filter.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto matches = [&](const std::string& s) {
        if (filter.empty()) return true;
        std::string l = s;
        std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return l.find(filter) != std::string::npos;
    };
    if (users_only) {
        for (const auto& f : state.friends) {
            if (!matches(f.display_name) && !matches(f.username)) continue;
            out.push_back({"@ " + f.display_name + "   —   " + f.username, "message_friend", f.id, f.display_name});
        }
    } else if (servers_only) {
        for (const auto& g : state.guilds) {
            if (!matches(g.name)) continue;
            std::string first_ch;
            for (const auto& c : g.channels) {
                if (c.type == ChannelType::GuildText || c.type == ChannelType::GuildAnnouncement) { first_ch = c.id; break; }
            }
            out.push_back({"* " + g.name, "jump_channel", g.id, first_ch});
        }
    } else if (games_only) {
        for (const auto& f : state.friends) {
            if (f.activity_text.empty()) continue;
            if (!matches(f.activity_text) && !matches(f.display_name)) continue;
            out.push_back({"$ " + f.activity_text + "   —   " + f.display_name, "message_friend", f.id, f.display_name});
        }
    } else {
        for (const auto& g : state.guilds) {
            for (const auto& c : g.channels) {
                if (c.type == ChannelType::GuildCategory) continue;
                if (text_only && c.type == ChannelType::GuildVoice) continue;
                if (voice_only && c.type != ChannelType::GuildVoice) continue;
                if (!matches(c.name) && !matches(g.name)) continue;
                std::string pfx = (c.type == ChannelType::GuildVoice) ? "! " : "# ";
                out.push_back({pfx + c.name + "   —   " + g.name, "jump_channel", g.id, c.id});
            }
        }
        if (q.empty()) {
            for (const auto& [cid, dtext] : state.drafts) {
                if (dtext.empty()) continue;
                for (const auto& dm : state.dm_channels) {
                    if (dm.id == cid) {
                        out.push_back({dm.name + "   @" + dm.name, "select_channel", dm.id, "", true});
                        break;
                    }
                }
                for (const auto& g : state.guilds) {
                    for (const auto& c : g.channels) {
                        if (c.id == cid) {
                            out.push_back({"# " + c.name + "   —   " + g.name, "jump_channel", g.id, c.id, true});
                            break;
                        }
                    }
                }
            }
        }
    }
    return out;
}

} // namespace discord

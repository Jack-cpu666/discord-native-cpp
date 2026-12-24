// Zero-dependency Base64 + Protobuf wire decoder for Discord's PreloadedUserSettings
// (user_settings_proto in Gateway READY and GET /api/v10/users/@me/settings-proto/1).
// Extracts exact server order, server folders, user status, theme, appearance, text/images,
// notifications, privacy, and localization settings directly from Discord's synced proto!
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "models.hpp"

namespace discord {

struct PreloadedSettingsData {
    struct RawGuildFolder {
        std::string id;
        bool has_id = false;
        std::string name;
        uint32_t color = 0x5865F2;
        bool has_color = false;
        std::vector<std::string> guild_ids;
    };

    std::vector<RawGuildFolder> folders;
    std::vector<std::string> legacy_guild_positions;

    // Field 11: StatusSettings
    std::string status;        // "online", "idle", "dnd", "invisible"
    std::string custom_status; // Custom status text if set
    std::optional<bool> show_current_game;

    // Field 13: AppearanceSettings
    std::optional<int> proto_theme; // 1=DARK, 2=LIGHT, 3=DARKER/ASH, 4=MIDNIGHT/ONYX
    std::optional<bool> developer_mode;

    // Field 12: LocalizationSettings
    std::string locale;
    std::optional<int> timezone_offset;

    // Field 6: TextAndImagesSettings
    std::optional<bool> message_display_compact;
    std::optional<bool> inline_attachment_media;
    std::optional<bool> inline_embed_media;
    std::optional<bool> gif_auto_play;
    std::optional<bool> render_embeds;
    std::optional<bool> render_reactions;
    std::optional<bool> animate_emoji;
    std::optional<int> animate_stickers;
    std::optional<bool> enable_tts_command;
    std::optional<bool> convert_emoticons;
    std::optional<bool> show_command_suggestions;
    std::optional<int> explicit_content_filter;

    // Field 7: NotificationSettings
    std::optional<bool> show_in_app_notifications;

    // Field 8: PrivacySettings
    std::optional<bool> allow_activity_party_friends;
    std::optional<bool> allow_activity_party_voice;
    std::optional<bool> default_guilds_restricted;
    std::optional<bool> default_message_request_restricted;
    std::optional<int> dm_spam_filter;

    bool valid = false;
};

namespace proto_detail {

inline int Base64Val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

inline std::vector<uint8_t> Base64Decode(const std::string& input) {
    std::vector<uint8_t> out;
    out.reserve((input.size() * 3) / 4 + 4);
    uint32_t acc = 0;
    int bits = 0;
    for (unsigned char c : input) {
        if (c == '=') break;
        int v = Base64Val(c);
        if (v < 0) continue;
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFF));
        }
    }
    return out;
}

inline bool ReadVarint(const uint8_t* data, size_t len, size_t& pos, uint64_t& out) {
    out = 0;
    unsigned shift = 0;
    while (pos < len && shift < 64) {
        uint8_t b = data[pos++];
        out |= static_cast<uint64_t>(b & 0x7Fu) << shift;
        if ((b & 0x80u) == 0) return true;
        shift += 7;
    }
    return false;
}

inline bool ReadFixed64(const uint8_t* data, size_t len, size_t& pos, uint64_t& out) {
    if (pos + 8 > len) return false;
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<uint64_t>(data[pos + i]) << (i * 8);
    }
    pos += 8;
    return true;
}

inline bool SkipWireField(const uint8_t* data, size_t len, size_t& pos, uint32_t wire_type) {
    if (wire_type == 0) {
        uint64_t dummy = 0;
        return ReadVarint(data, len, pos, dummy);
    }
    if (wire_type == 1) {
        if (pos + 8 > len) return false;
        pos += 8;
        return true;
    }
    if (wire_type == 2) {
        uint64_t sz = 0;
        if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
        pos += static_cast<size_t>(sz);
        return true;
    }
    if (wire_type == 5) {
        if (pos + 4 > len) return false;
        pos += 4;
        return true;
    }
    return false;
}

inline bool ParseWrapperInt64(const uint8_t* data, size_t len, int64_t& out) {
    size_t pos = 0;
    bool found = false;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            out = static_cast<int64_t>(v);
            found = true;
        } else if (field == 1 && wire == 1) {
            uint64_t v = 0;
            if (!ReadFixed64(data, len, pos, v)) return false;
            out = static_cast<int64_t>(v);
            found = true;
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return found;
}

// Handles google.protobuf.BoolValue (empty message means false!)
inline bool ParseWrapperBool(const uint8_t* data, size_t len, bool& out) {
    out = false;
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            out = (v != 0);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseWrapperString(const uint8_t* data, size_t len, std::string& out) {
    size_t pos = 0;
    bool found = false;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            out.assign(reinterpret_cast<const char*>(data + pos), static_cast<size_t>(sz));
            pos += static_cast<size_t>(sz);
            found = true;
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return found;
}

inline void ParseFixed64List(const uint8_t* data, size_t len, std::vector<std::string>& out) {
    size_t pos = 0;
    while (pos + 8 <= len) {
        uint64_t v = 0;
        if (!ReadFixed64(data, len, pos, v)) break;
        if (v != 0) out.push_back(std::to_string(v));
    }
}

inline bool ParseGuildFolderMsg(const uint8_t* data, size_t len, PreloadedSettingsData::RawGuildFolder& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1) {
            if (wire == 2) {
                uint64_t sz = 0;
                if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
                ParseFixed64List(data + pos, static_cast<size_t>(sz), out.guild_ids);
                pos += static_cast<size_t>(sz);
            } else if (wire == 1) {
                uint64_t v = 0;
                if (!ReadFixed64(data, len, pos, v)) return false;
                if (v != 0) out.guild_ids.push_back(std::to_string(v));
            } else if (wire == 0) {
                uint64_t v = 0;
                if (!ReadVarint(data, len, pos, v)) return false;
                if (v != 0) out.guild_ids.push_back(std::to_string(v));
            } else {
                if (!SkipWireField(data, len, pos, wire)) return false;
            }
        } else if (field == 2) {
            if (wire == 2) {
                uint64_t sz = 0;
                if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
                int64_t v = 0;
                if (ParseWrapperInt64(data + pos, static_cast<size_t>(sz), v)) {
                    out.id = std::to_string(v);
                    out.has_id = true;
                }
                pos += static_cast<size_t>(sz);
            } else if (wire == 0) {
                uint64_t v = 0;
                if (!ReadVarint(data, len, pos, v)) return false;
                out.id = std::to_string(static_cast<int64_t>(v));
                out.has_id = true;
            } else {
                if (!SkipWireField(data, len, pos, wire)) return false;
            }
        } else if (field == 3 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            std::string name;
            if (ParseWrapperString(data + pos, static_cast<size_t>(sz), name)) {
                out.name = std::move(name);
            }
            pos += static_cast<size_t>(sz);
        } else if (field == 4 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            int64_t col = 0;
            if (ParseWrapperInt64(data + pos, static_cast<size_t>(sz), col)) {
                out.color = static_cast<uint32_t>(col & 0xFFFFFF);
                out.has_color = true;
            }
            pos += static_cast<size_t>(sz);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseGuildFoldersContainer(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            PreloadedSettingsData::RawGuildFolder folder;
            if (ParseGuildFolderMsg(data + pos, static_cast<size_t>(sz), folder) && !folder.guild_ids.empty()) {
                out.folders.push_back(std::move(folder));
            }
            pos += static_cast<size_t>(sz);
        } else if (field == 2) {
            if (wire == 2) {
                uint64_t sz = 0;
                if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
                ParseFixed64List(data + pos, static_cast<size_t>(sz), out.legacy_guild_positions);
                pos += static_cast<size_t>(sz);
            } else if (wire == 1) {
                uint64_t v = 0;
                if (!ReadFixed64(data, len, pos, v)) return false;
                if (v != 0) out.legacy_guild_positions.push_back(std::to_string(v));
            } else {
                if (!SkipWireField(data, len, pos, wire)) return false;
            }
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseStatusSettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            std::string st;
            if (ParseWrapperString(data + pos, static_cast<size_t>(sz), st)) out.status = std::move(st);
            pos += static_cast<size_t>(sz);
        } else if (field == 2 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            std::string ct;
            if (ParseWrapperString(data + pos, static_cast<size_t>(sz), ct)) out.custom_status = std::move(ct);
            pos += static_cast<size_t>(sz);
        } else if (field == 3 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            bool b = true;
            if (ParseWrapperBool(data + pos, static_cast<size_t>(sz), b)) out.show_current_game = b;
            pos += static_cast<size_t>(sz);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseAppearanceSettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            if (v > 0) out.proto_theme = static_cast<int>(v);
        } else if (field == 2 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            out.developer_mode = (v != 0);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseLocalizationSettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            std::string loc;
            if (ParseWrapperString(data + pos, static_cast<size_t>(sz), loc)) out.locale = std::move(loc);
            pos += static_cast<size_t>(sz);
        } else if (field == 2 && wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            int64_t tz = 0;
            if (ParseWrapperInt64(data + pos, static_cast<size_t>(sz), tz)) out.timezone_offset = static_cast<int>(tz);
            pos += static_cast<size_t>(sz);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseTextAndImagesSettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            const uint8_t* sub = data + pos;
            size_t slen = static_cast<size_t>(sz);
            pos += slen;
            bool b = false;
            int64_t iv = 0;
            switch (field) {
                case 9:  if (ParseWrapperBool(sub, slen, b)) out.show_command_suggestions = b; break;
                case 10: if (ParseWrapperBool(sub, slen, b)) out.inline_attachment_media = b; break;
                case 11: if (ParseWrapperBool(sub, slen, b)) out.inline_embed_media = b; break;
                case 12: if (ParseWrapperBool(sub, slen, b)) out.gif_auto_play = b; break;
                case 13: if (ParseWrapperBool(sub, slen, b)) out.render_embeds = b; break;
                case 14: if (ParseWrapperBool(sub, slen, b)) out.render_reactions = b; break;
                case 15: if (ParseWrapperBool(sub, slen, b)) out.animate_emoji = b; break;
                case 16: if (ParseWrapperInt64(sub, slen, iv)) out.animate_stickers = static_cast<int>(iv); break;
                case 17: if (ParseWrapperBool(sub, slen, b)) out.enable_tts_command = b; break;
                case 18: if (ParseWrapperBool(sub, slen, b)) out.message_display_compact = b; break;
                case 19: if (ParseWrapperInt64(sub, slen, iv)) out.explicit_content_filter = static_cast<int>(iv); break;
                case 21: if (ParseWrapperBool(sub, slen, b)) out.convert_emoticons = b; break;
                default: break;
            }
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParseNotificationSettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (field == 1 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            out.show_in_app_notifications = (v != 0);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

inline bool ParsePrivacySettings(const uint8_t* data, size_t len, PreloadedSettingsData& out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (wire == 2) {
            uint64_t sz = 0;
            if (!ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            const uint8_t* sub = data + pos;
            size_t slen = static_cast<size_t>(sz);
            pos += slen;
            bool b = false;
            int64_t iv = 0;
            switch (field) {
                case 1:  if (ParseWrapperBool(sub, slen, b)) out.allow_activity_party_friends = b; break;
                case 2:  if (ParseWrapperBool(sub, slen, b)) out.allow_activity_party_voice = b; break;
                case 4:  if (ParseWrapperBool(sub, slen, b)) out.default_guilds_restricted = b; break;
                case 15: if (ParseWrapperBool(sub, slen, b)) out.default_message_request_restricted = b; break;
                case 19: if (ParseWrapperInt64(sub, slen, iv)) out.dm_spam_filter = static_cast<int>(iv); break;
                default: break;
            }
        } else if (field == 4 && wire == 0) {
            uint64_t v = 0;
            if (!ReadVarint(data, len, pos, v)) return false;
            out.default_guilds_restricted = (v != 0);
        } else {
            if (!SkipWireField(data, len, pos, wire)) return false;
        }
    }
    return true;
}

} // namespace proto_detail

inline PresenceStatus ParsePresenceStatusString(const std::string& s) {
    if (s == "online") return PresenceStatus::Online;
    if (s == "idle") return PresenceStatus::Idle;
    if (s == "dnd") return PresenceStatus::Dnd;
    return PresenceStatus::Offline;
}

inline bool ParsePreloadedUserSettingsBase64(const std::string& b64, PreloadedSettingsData& out) {
    out = PreloadedSettingsData{};
    if (b64.empty()) return false;
    std::vector<uint8_t> bytes = proto_detail::Base64Decode(b64);
    if (bytes.empty()) return false;

    const uint8_t* data = bytes.data();
    size_t len = bytes.size();
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (!proto_detail::ReadVarint(data, len, pos, tag)) return false;
        uint32_t field = static_cast<uint32_t>(tag >> 3);
        uint32_t wire = static_cast<uint32_t>(tag & 7);
        if (wire == 2) {
            uint64_t sz = 0;
            if (!proto_detail::ReadVarint(data, len, pos, sz) || sz > len - pos) return false;
            const uint8_t* sub = data + pos;
            size_t slen = static_cast<size_t>(sz);
            pos += slen;
            switch (field) {
                case 6:  proto_detail::ParseTextAndImagesSettings(sub, slen, out); break;
                case 7:  proto_detail::ParseNotificationSettings(sub, slen, out); break;
                case 8:  proto_detail::ParsePrivacySettings(sub, slen, out); break;
                case 11: proto_detail::ParseStatusSettings(sub, slen, out); break;
                case 12: proto_detail::ParseLocalizationSettings(sub, slen, out); break;
                case 13: proto_detail::ParseAppearanceSettings(sub, slen, out); break;
                case 14: proto_detail::ParseGuildFoldersContainer(sub, slen, out); break;
                default: break;
            }
        } else {
            if (!proto_detail::SkipWireField(data, len, pos, wire)) return false;
        }
    }
    out.valid = true;
    return true;
}

inline void ApplyPreloadedSettingsToState(AppState& state, const PreloadedSettingsData& ps) {
    if (!ps.valid) return;
    if (ps.proto_theme.has_value()) {
        switch (*ps.proto_theme) {
            case 1: state.theme = ThemeMode::Dark; break;
            case 2: state.theme = ThemeMode::Light; break;
            case 3: state.theme = ThemeMode::Ash; break;
            case 4: state.theme = ThemeMode::Midnight; break;
            default: break;
        }
    }
    if (ps.developer_mode.has_value()) state.settings.developer_mode = *ps.developer_mode;
    if (ps.show_current_game.has_value()) state.settings.show_current_game = *ps.show_current_game;
    if (!ps.locale.empty()) state.settings.locale = ps.locale;
    if (ps.timezone_offset.has_value()) state.settings.timezone_offset_min = *ps.timezone_offset;
    if (ps.message_display_compact.has_value()) state.settings.message_compact = *ps.message_display_compact;
    if (ps.inline_attachment_media.has_value()) state.settings.inline_attachment_media = *ps.inline_attachment_media;
    if (ps.inline_embed_media.has_value()) state.settings.inline_embed_media = *ps.inline_embed_media;
    if (ps.gif_auto_play.has_value()) state.settings.gif_auto_play = *ps.gif_auto_play;
    if (ps.render_embeds.has_value()) state.settings.show_embeds = *ps.render_embeds;
    if (ps.render_reactions.has_value()) state.settings.render_reactions = *ps.render_reactions;
    if (ps.animate_emoji.has_value()) state.settings.animate_emoji = *ps.animate_emoji;
    if (ps.animate_stickers.has_value()) state.settings.sticker_animation = std::clamp(*ps.animate_stickers, 0, 2);
    if (ps.enable_tts_command.has_value()) state.settings.enable_tts = *ps.enable_tts_command;
    if (ps.convert_emoticons.has_value()) state.settings.convert_emoticons = *ps.convert_emoticons;
    if (ps.show_command_suggestions.has_value()) state.settings.chatbox_command_suggestions = *ps.show_command_suggestions;
    if (ps.explicit_content_filter.has_value()) state.settings.explicit_media_filter = std::clamp(*ps.explicit_content_filter, 0, 2);
    if (ps.show_in_app_notifications.has_value()) state.settings.show_in_app_notifications = *ps.show_in_app_notifications;
    if (ps.allow_activity_party_friends.has_value()) state.settings.allow_friends_join_game = *ps.allow_activity_party_friends;
    if (ps.allow_activity_party_voice.has_value()) state.settings.allow_voice_join_game = *ps.allow_activity_party_voice;
    if (ps.default_guilds_restricted.has_value()) state.settings.allow_server_dms = !(*ps.default_guilds_restricted);
    if (ps.default_message_request_restricted.has_value()) state.settings.allow_message_requests = !(*ps.default_message_request_restricted);
    if (ps.dm_spam_filter.has_value()) state.settings.dm_spam_filter = std::clamp(*ps.dm_spam_filter, 0, 2);
}

// Reorders `guilds` and builds `out_folders` to match Discord's exact sidebar folder layout.
// Preserves any previous collapsed/expanded toggle states from `out_folders`.
inline void ApplyGuildOrderAndFolders(std::vector<Guild>& guilds,
                                      std::vector<GuildFolder>& out_folders,
                                      const PreloadedSettingsData& settings) {
    if (guilds.empty()) return;

    std::vector<PreloadedSettingsData::RawGuildFolder> raw_entries = settings.folders;
    if (raw_entries.empty() && !settings.legacy_guild_positions.empty()) {
        for (const auto& gid : settings.legacy_guild_positions) {
            PreloadedSettingsData::RawGuildFolder f;
            f.guild_ids.push_back(gid);
            raw_entries.push_back(std::move(f));
        }
    }
    if (raw_entries.empty()) return;

    std::map<std::string, bool> prev_collapsed;
    for (const auto& f : out_folders) {
        if (f.is_folder && !f.id.empty()) prev_collapsed[f.id] = f.collapsed;
    }

    std::map<std::string, size_t> guild_idx;
    for (size_t i = 0; i < guilds.size(); ++i) {
        guild_idx[guilds[i].id] = i;
    }

    std::vector<bool> placed(guilds.size(), false);
    std::vector<Guild> ordered_guilds;
    ordered_guilds.reserve(guilds.size());
    std::vector<GuildFolder> ordered_folders;

    for (const auto& rf : raw_entries) {
        std::vector<std::string> valid_ids;
        for (const auto& gid : rf.guild_ids) {
            auto it = guild_idx.find(gid);
            if (it != guild_idx.end() && !placed[it->second]) {
                placed[it->second] = true;
                valid_ids.push_back(gid);
                ordered_guilds.push_back(guilds[it->second]);
            }
        }
        if (valid_ids.empty()) continue;

        GuildFolder gf;
        gf.is_folder = rf.has_id && !rf.id.empty();
        gf.id = rf.id;
        gf.name = rf.name;
        gf.color = rf.has_color ? rf.color : 0x5865F2;
        gf.has_color = rf.has_color;
        gf.collapsed = true;
        if (gf.is_folder) {
            auto cit = prev_collapsed.find(gf.id);
            if (cit != prev_collapsed.end()) gf.collapsed = cit->second;
        }
        gf.guild_ids = std::move(valid_ids);
        ordered_folders.push_back(std::move(gf));
    }

    std::vector<Guild> unplaced_guilds;
    std::vector<GuildFolder> unplaced_folders;
    for (size_t i = 0; i < guilds.size(); ++i) {
        if (!placed[i]) {
            GuildFolder gf;
            gf.is_folder = false;
            gf.guild_ids.push_back(guilds[i].id);
            unplaced_folders.push_back(std::move(gf));
            unplaced_guilds.push_back(guilds[i]);
        }
    }

    if (!unplaced_guilds.empty()) {
        unplaced_guilds.insert(unplaced_guilds.end(),
                               std::make_move_iterator(ordered_guilds.begin()),
                               std::make_move_iterator(ordered_guilds.end()));
        ordered_guilds = std::move(unplaced_guilds);
        unplaced_folders.insert(unplaced_folders.end(),
                                std::make_move_iterator(ordered_folders.begin()),
                                std::make_move_iterator(ordered_folders.end()));
        ordered_folders = std::move(unplaced_folders);
    }

    guilds = std::move(ordered_guilds);
    out_folders = std::move(ordered_folders);
}

} // namespace discord

// Real Discord Gateway WebSocket implementation via WinHTTP WebSocket API.
// Supports Desktop IDENTIFY capabilities, READY + READY_SUPPLEMENTAL, PreloadedUserSettings
// protobuf (exact server order, folders & self-status), read_state mention counts & unreads,
// live friend/DM presences (PRESENCE_UPDATE / merged_presences), and messages.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <vector>
#include "debug.hpp"
#include "discord_api.hpp"
#include "discord_gateway.hpp"
#include "settings_proto.hpp"

#pragma comment(lib, "winhttp.lib")

namespace discord {

namespace {

static bool SnowflakeGreater(const std::string& a, const std::string& b) {
    if (a.empty()) return false;
    if (b.empty()) return true;
    if (a.size() != b.size()) return a.size() > b.size();
    return a > b;
}

static std::string JsonSnowflakeStr(const Json& v) {
    if (v.IsString()) return v.AsString();
    if (v.IsInt()) {
        int64_t x = v.AsInt(0);
        return x > 0 ? std::to_string(x) : std::string();
    }
    return {};
}

static void ParseLegacyUserSettings(const Json& us, PreloadedSettingsData& out) {
    if (!us.IsObject()) return;
    if (us.Has("status") && us["status"].IsString() && out.status.empty()) {
        out.status = us["status"].AsString();
    }
    if (out.folders.empty() && us.Has("guild_folders") && us["guild_folders"].IsArray()) {
        for (const auto& fj : us["guild_folders"].AsArray()) {
            if (!fj.IsObject() || !fj.Has("guild_ids") || !fj["guild_ids"].IsArray()) continue;
            PreloadedSettingsData::RawGuildFolder rf;
            if (fj.Has("id") && !fj["id"].IsNull()) {
                if (fj["id"].IsString()) rf.id = fj["id"].AsString();
                else if (fj["id"].IsNumber()) rf.id = std::to_string(fj["id"].AsInt(0));
                rf.has_id = !rf.id.empty();
            }
            if (fj.Has("name") && fj["name"].IsString()) rf.name = fj["name"].AsString();
            if (fj.Has("color") && fj["color"].IsNumber()) {
                rf.color = static_cast<uint32_t>(fj["color"].AsInt(0x5865F2) & 0xFFFFFF);
                rf.has_color = true;
            }
            for (const auto& gj : fj["guild_ids"].AsArray()) {
                std::string gid = gj.AsString();
                if (!gid.empty()) rf.guild_ids.push_back(std::move(gid));
            }
            if (!rf.guild_ids.empty()) out.folders.push_back(std::move(rf));
        }
    }
    if (out.legacy_guild_positions.empty() && us.Has("guild_positions") && us["guild_positions"].IsArray()) {
        for (const auto& gj : us["guild_positions"].AsArray()) {
            std::string gid = gj.AsString();
            if (!gid.empty()) out.legacy_guild_positions.push_back(std::move(gid));
        }
    }
    if (!out.folders.empty() || !out.legacy_guild_positions.empty() || !out.status.empty()) {
        out.valid = true;
    }
}

static Channel ParsePrivateChannelWithLookup(const Json& cj, const std::map<std::string, const Json*>& user_map) {
    Channel c = DiscordApiClient::ParseChannelJson(cj);
    // When DEDUPE_USER_OBJECTS capability is active, private_channels use recipient_ids instead of recipients[]
    if (c.recipient_id.empty() && cj.Has("recipient_ids") && cj["recipient_ids"].IsArray()) {
        const auto& rids = cj["recipient_ids"].AsArray();
        if (!rids.empty()) {
            c.member_count = static_cast<int>(rids.size()) + 1;
            std::string first_id = rids[0].AsString();
            c.recipient_id = first_id;
            auto it0 = user_map.find(first_id);
            if (it0 != user_map.end() && it0->second) {
                const Json& r0 = *it0->second;
                c.recipient_avatar_hash = r0["avatar"].AsString();
                c.recipient_discriminator = r0["discriminator"].AsStringOr("0");
                c.recipient_system = r0["system"].AsBool(false);
            }
            if (c.name.empty()) {
                std::string joined;
                for (size_t i = 0; i < rids.size(); ++i) {
                    if (i > 0) joined += ", ";
                    std::string rid = rids[i].AsString();
                    auto it = user_map.find(rid);
                    if (it != user_map.end() && it->second) {
                        const Json& ri = *it->second;
                        std::string gn = ri["global_name"].IsString() ? ri["global_name"].AsString() : "";
                        joined += !gn.empty() ? gn : ri["username"].AsString();
                    } else {
                        joined += rid;
                    }
                }
                c.name = joined;
            }
            if (c.type == ChannelType::GroupDM && c.topic.empty()) {
                c.topic = std::to_string(c.member_count) + " Members";
            } else if (c.recipient_system && c.topic.empty()) {
                c.topic = "Official Discord Message";
            }
        }
    }
    return c;
}

static bool ApplyPresenceEntry(AppState& state, const Json& pj) {
    if (!pj.IsObject()) return false;
    std::string uid = pj["user_id"].AsString();
    if (uid.empty() && pj.Has("user") && pj["user"].IsObject()) {
        uid = pj["user"]["id"].AsString();
    }
    if (uid.empty()) return false;

    PresenceStatus st = ParsePresenceStatusString(pj["status"].AsStringOr("offline"));
    std::string custom_status;
    std::string activity_text;
    int activity_type = -1;

    if (pj.Has("activities") && pj["activities"].IsArray()) {
        for (const auto& aj : pj["activities"].AsArray()) {
            if (!aj.IsObject()) continue;
            int t = static_cast<int>(aj["type"].AsInt(-1));
            if (t == 4) {
                // Custom status
                std::string emoji;
                if (aj.Has("emoji") && aj["emoji"].IsObject() && aj["emoji"]["id"].IsNull()) {
                    emoji = aj["emoji"]["name"].AsString();
                }
                std::string st_txt = aj["state"].AsString();
                if (!emoji.empty() && !st_txt.empty()) custom_status = emoji + " " + st_txt;
                else if (!st_txt.empty()) custom_status = st_txt;
                else if (!emoji.empty()) custom_status = emoji;
            } else if (t >= 0 && t <= 5 && activity_text.empty()) {
                std::string aname = aj["name"].AsString();
                if (!aname.empty()) {
                    activity_text = aname;
                    activity_type = t;
                }
            }
        }
    }

    bool changed = false;
    for (auto& f : state.friends) {
        if (f.id == uid) {
            f.status = st;
            f.custom_status = custom_status;
            f.activity_text = activity_text;
            f.activity_type = activity_type;
            changed = true;
            break;
        }
    }
    for (auto& dm : state.dm_channels) {
        if (dm.type == ChannelType::DM && dm.recipient_id == uid) {
            dm.recipient_status = st;
            changed = true;
        }
    }
    if (uid == state.me.id) {
        if (!custom_status.empty()) state.me.custom_status = custom_status;
        if (!activity_text.empty()) {
            state.me.activity_text = activity_text;
            state.me.activity_type = activity_type;
        }
        changed = true;
    }
    for (auto& g : state.guilds) {
        for (auto& m : g.members) {
            if (m.id == uid) {
                m.status = st;
                m.custom_status = custom_status;
                m.activity_text = activity_text;
                m.activity_type = activity_type;
                changed = true;
                break;
            }
        }
    }
    return changed;
}

} // namespace

DiscordGatewayClient::DiscordGatewayClient(AppState& state, NotifyCallback on_ui_dirty)
    : state_(state), on_ui_dirty_(std::move(on_ui_dirty)) {}

DiscordGatewayClient::~DiscordGatewayClient() {
    Stop();
}

void DiscordGatewayClient::Start(const std::string& token) {
    Stop();
    token_ = token;
    running_ = true;
    worker_thread_ = std::thread(&DiscordGatewayClient::RunLoop, this);
}

void DiscordGatewayClient::Stop() {
    running_ = false;
    connected_ = false;
    {
        std::lock_guard<std::mutex> lock(ws_send_mutex_);
        if (ws_handle_) {
            WinHttpWebSocketClose(static_cast<HINTERNET>(ws_handle_), WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
            WinHttpCloseHandle(static_cast<HINTERNET>(ws_handle_));
            ws_handle_ = nullptr;
        }
    }
    if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
    if (worker_thread_.joinable()) worker_thread_.join();
}

bool DiscordGatewayClient::SendJson(const Json& payload) {
    std::string data = payload.Dump();
    std::lock_guard<std::mutex> lock(ws_send_mutex_);
    if (!ws_handle_) return false;
    DWORD err = WinHttpWebSocketSend(
        static_cast<HINTERNET>(ws_handle_),
        WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
        const_cast<char*>(data.data()),
        static_cast<DWORD>(data.size()));
    return err == NO_ERROR;
}

void DiscordGatewayClient::SendVoiceStateUpdate(const std::string& guild_id, const std::string& channel_id,
                                                bool self_mute, bool self_deaf) {
    Json d = Json::MakeObject();
    d["guild_id"] = guild_id;
    d["channel_id"] = channel_id.empty() ? Json(nullptr) : Json(channel_id);
    d["self_mute"] = self_mute;
    d["self_deaf"] = self_deaf;
    Json pkt = Json::MakeObject();
    pkt["op"] = 4;
    pkt["d"] = std::move(d);
    SendJson(pkt);
}

void DiscordGatewayClient::SendPresenceUpdate(PresenceStatus status, const std::string& activity_name) {
    const char* status_str = "online";
    switch (status) {
        case PresenceStatus::Online: status_str = "online"; break;
        case PresenceStatus::Idle: status_str = "idle"; break;
        case PresenceStatus::Dnd: status_str = "dnd"; break;
        case PresenceStatus::Offline: status_str = "invisible"; break;
    }
    Json acts = Json::MakeArray();
    if (!activity_name.empty()) {
        Json act = Json::MakeObject();
        act["name"] = activity_name;
        act["type"] = 0;
        acts.Push(std::move(act));
    }
    Json d = Json::MakeObject();
    d["since"] = Json(nullptr);
    d["activities"] = std::move(acts);
    d["status"] = status_str;
    d["afk"] = (status == PresenceStatus::Idle);

    Json pkt = Json::MakeObject();
    pkt["op"] = 3;
    pkt["d"] = std::move(d);
    SendJson(pkt);
}

void DiscordGatewayClient::SubscribeGuildChannelMembers(const std::string& guild_id, const std::string& channel_id) {
    if (!connected_.load() || guild_id.empty() || channel_id.empty()) return;
    Json range = Json::MakeArray();
    range.Push(0);
    range.Push(99);
    Json ranges = Json::MakeArray();
    ranges.Push(std::move(range));
    Json channels = Json::MakeObject();
    channels[channel_id] = std::move(ranges);

    Json d = Json::MakeObject();
    d["guild_id"] = guild_id;
    d["typing"] = true;
    d["threads"] = false;
    d["activities"] = true;
    d["members"] = Json::MakeArray();
    d["channels"] = std::move(channels);

    Json pkt = Json::MakeObject();
    pkt["op"] = 14;
    pkt["d"] = std::move(d);
    SendJson(pkt);
}

bool DiscordGatewayClient::ApplyGuildMemberListUpdate(AppState& state, const Json& d) {
    if (!d.IsObject()) return false;
    std::string guild_id = d["guild_id"].AsString();
    if (guild_id.empty()) return false;

    Guild* target_guild = nullptr;
    for (auto& g : state.guilds) {
        if (g.id == guild_id) {
            target_guild = &g;
            break;
        }
    }
    if (!target_guild) return false;
    if (!d.Has("ops") || !d["ops"].IsArray()) return false;

    std::map<std::string, const GuildRole*> role_map;
    for (const auto& r : target_guild->roles) {
        role_map[r.id] = &r;
    }

    auto parseMember = [&](const Json& mj, const std::string& group_name) -> User {
        User u;
        if (mj.Has("user") && mj["user"].IsObject()) {
            u = DiscordApiClient::ParseUserJson(mj["user"]);
        }
        if (mj.Has("nick") && mj["nick"].IsString() && !mj["nick"].AsString().empty()) {
            u.display_name = mj["nick"].AsString();
        }
        u.role_name = group_name.empty() ? "Online" : group_name;
        u.role_color = 0xF2F3F5;

        int best_pos = -1;
        if (mj.Has("roles") && mj["roles"].IsArray()) {
            for (const auto& rj : mj["roles"].AsArray()) {
                auto it = role_map.find(rj.AsString());
                if (it != role_map.end() && it->second && it->second->color != 0) {
                    if (it->second->position > best_pos) {
                        best_pos = it->second->position;
                        u.role_color = it->second->color;
                    }
                }
            }
        }

        if (mj.Has("presence") && mj["presence"].IsObject()) {
            const auto& pj = mj["presence"];
            u.status = ParsePresenceStatusString(pj["status"].AsStringOr("offline"));
            if (pj.Has("activities") && pj["activities"].IsArray()) {
                for (const auto& aj : pj["activities"].AsArray()) {
                    if (!aj.IsObject()) continue;
                    int t = static_cast<int>(aj["type"].AsInt(-1));
                    if (t == 4) {
                        std::string emoji;
                        if (aj.Has("emoji") && aj["emoji"].IsObject() && aj["emoji"]["id"].IsNull()) {
                            emoji = aj["emoji"]["name"].AsString();
                        }
                        std::string st_txt = aj["state"].AsString();
                        if (!emoji.empty() && !st_txt.empty()) u.custom_status = emoji + " " + st_txt;
                        else if (!st_txt.empty()) u.custom_status = st_txt;
                        else if (!emoji.empty()) u.custom_status = emoji;
                    } else if (t >= 0 && t <= 5 && u.activity_text.empty()) {
                        std::string aname = aj["name"].AsString();
                        if (!aname.empty()) {
                            u.activity_text = aname;
                            u.activity_type = t;
                        }
                    }
                }
            }
        } else {
            u.status = (group_name == "Offline" || group_name == "OFFLINE") ? PresenceStatus::Offline : PresenceStatus::Online;
        }
        return u;
    };

    bool changed = false;
    for (const auto& opj : d["ops"].AsArray()) {
        if (!opj.IsObject()) continue;
        std::string op_name = opj["op"].AsString();
        if (op_name == "SYNC" && opj.Has("items") && opj["items"].IsArray()) {
            std::vector<User> synced;
            std::string current_group = "Online";
            for (const auto& item : opj["items"].AsArray()) {
                if (!item.IsObject()) continue;
                if (item.Has("group") && item["group"].IsObject()) {
                    std::string gid = item["group"]["id"].AsString();
                    if (gid == "online") {
                        current_group = "Online";
                    } else if (gid == "offline") {
                        current_group = "Offline";
                    } else {
                        auto rit = role_map.find(gid);
                        current_group = (rit != role_map.end() && rit->second && !rit->second->name.empty())
                                            ? rit->second->name
                                            : gid;
                    }
                } else if (item.Has("member") && item["member"].IsObject()) {
                    User u = parseMember(item["member"], current_group);
                    if (!u.id.empty()) synced.push_back(std::move(u));
                }
            }
            bool range_starts_zero = true;
            if (opj.Has("range") && opj["range"].IsArray() && !opj["range"].AsArray().empty()) {
                range_starts_zero = (opj["range"].AsArray()[0].AsInt(0) == 0);
            }
            if (range_starts_zero) {
                target_guild->members = std::move(synced);
            } else {
                for (auto& u : synced) {
                    bool dup = false;
                    for (auto& ex : target_guild->members) {
                        if (ex.id == u.id) { ex = u; dup = true; break; }
                    }
                    if (!dup) target_guild->members.push_back(std::move(u));
                }
            }
            changed = true;
        } else if ((op_name == "UPDATE" || op_name == "INSERT") &&
                   opj.Has("item") && opj["item"].IsObject() &&
                   opj["item"].Has("member") && opj["item"]["member"].IsObject()) {
            User u = parseMember(opj["item"]["member"], "Online");
            if (!u.id.empty()) {
                bool updated = false;
                for (auto& ex : target_guild->members) {
                    if (ex.id == u.id) {
                        std::string prev_role = ex.role_name;
                        ex = u;
                        if (ex.role_name == "Online" && !prev_role.empty() && ex.status != PresenceStatus::Offline) {
                            ex.role_name = prev_role;
                        }
                        updated = true;
                        break;
                    }
                }
                if (!updated) target_guild->members.push_back(std::move(u));
                changed = true;
            }
        }
    }
    return changed;
}

void DiscordGatewayClient::HeartbeatLoop() {
    while (running_ && connected_) {
        int interval = heartbeat_interval_ms_.load();
        if (interval < 5000) interval = 5000;
        for (int elapsed = 0; elapsed < interval && running_ && connected_; elapsed += 200) {
            Sleep(200);
        }
        if (!running_ || !connected_) break;

        Json hb = Json::MakeObject();
        hb["op"] = 1;
        int64_t seq = last_seq_.load();
        hb["d"] = (seq >= 0) ? Json(seq) : Json(nullptr);
        last_heartbeat_sent_ = std::chrono::steady_clock::now();
        if (!SendJson(hb)) {
            break;
        }
    }
}

void DiscordGatewayClient::RunLoop() {
    while (running_) {
        HINTERNET hSession = WinHttpOpen(
            L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) discord/1.0.9175 Chrome/128.0.6613.186 Electron/32.2.7 Safari/537.36",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!hSession) {
            Sleep(3000);
            continue;
        }

        HINTERNET hConnect = WinHttpConnect(hSession, L"gateway.discord.gg", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) {
            WinHttpCloseHandle(hSession);
            Sleep(3000);
            continue;
        }

        HINTERNET hRequest = WinHttpOpenRequest(
            hConnect,
            L"GET",
            L"/?encoding=json&v=9",
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);
        if (!hRequest) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            Sleep(3000);
            continue;
        }

        WinHttpSetOption(hRequest, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);

        bool upgraded = false;
        HINTERNET hWs = nullptr;
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            hWs = WinHttpWebSocketCompleteUpgrade(hRequest, 0);
            upgraded = (hWs != nullptr);
        }
        WinHttpCloseHandle(hRequest);

        if (!upgraded) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            Sleep(4000);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(ws_send_mutex_);
            ws_handle_ = hWs;
        }
        connected_ = true;

        std::string message_buf;
        message_buf.reserve(262144);
        std::vector<char> chunk(65536);

        while (running_ && connected_) {
            DWORD bytes_read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE buf_type = WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE;
            DWORD err = WinHttpWebSocketReceive(hWs, chunk.data(), static_cast<DWORD>(chunk.size()), &bytes_read, &buf_type);
            if (err != NO_ERROR) {
                break;
            }
            if (buf_type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                break;
            }
            message_buf.append(chunk.data(), bytes_read);
            if (buf_type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                buf_type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
                Json pkt;
                if (Json::Parse(message_buf, pkt)) {
                    HandlePacket(pkt);
                }
                message_buf.clear();
            }
        }

        connected_ = false;
        if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
        {
            std::lock_guard<std::mutex> lock(ws_send_mutex_);
            if (ws_handle_ == hWs) {
                WinHttpCloseHandle(hWs);
                ws_handle_ = nullptr;
            }
        }
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        if (running_) Sleep(3000);
    }
}

void DiscordGatewayClient::HandlePacket(const Json& pkt) {
    if (!pkt.IsObject()) return;
    if (pkt.Has("s") && pkt["s"].IsInt()) {
        last_seq_.store(pkt["s"].AsInt());
    }

    int op = static_cast<int>(pkt["op"].AsInt(-1));
    if (op == 10) { // HELLO
        int interval = static_cast<int>(pkt["d"]["heartbeat_interval"].AsInt(41250));
        heartbeat_interval_ms_.store(interval);
        if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
        heartbeat_thread_ = std::thread(&DiscordGatewayClient::HeartbeatLoop, this);

        if (!session_id_.empty() && last_seq_.load() >= 0) {
            // Op 6: RESUME
            Json d = Json::MakeObject();
            d["token"] = token_;
            d["session_id"] = session_id_;
            d["seq"] = last_seq_.load();
            Json resume = Json::MakeObject();
            resume["op"] = 6;
            resume["d"] = std::move(d);
            SendJson(resume);
        } else {
            // Op 2: IDENTIFY (matches real desktop Discord capabilities so READY delivers
            // user_settings_proto, read_state mentions, and READY_SUPPLEMENTAL merged_presences)
            Json props = Json::MakeObject();
            props["os"] = "Windows";
            props["browser"] = "Discord Client";
            props["release_channel"] = "stable";
            props["client_version"] = "1.0.9175";
            props["os_version"] = "10.0.19045";
            props["os_arch"] = "x64";
            props["system_locale"] = "en-US";
            props["client_build_number"] = 350000;

            Json presence = Json::MakeObject();
            presence["status"] = "unknown";
            presence["since"] = 0;
            presence["activities"] = Json::MakeArray();
            presence["afk"] = false;

            Json client_state = Json::MakeObject();
            client_state["guild_versions"] = Json::MakeObject();

            Json d = Json::MakeObject();
            d["token"] = token_;
            d["capabilities"] = 16381;
            d["properties"] = std::move(props);
            d["presence"] = std::move(presence);
            d["compress"] = false;
            d["client_state"] = std::move(client_state);

            Json id = Json::MakeObject();
            id["op"] = 2;
            id["d"] = std::move(d);
            SendJson(id);
        }
    } else if (op == 11) { // HEARTBEAT ACK
        auto rtt = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - last_heartbeat_sent_)
                       .count();
        std::lock_guard<std::mutex> lock(state_.mutex);
        state_.gateway_ping_ms = static_cast<int>(rtt);
        if (on_ui_dirty_) on_ui_dirty_();
    } else if (op == 1) { // Server requested immediate Heartbeat
        Json hb = Json::MakeObject();
        hb["op"] = 1;
        int64_t seq = last_seq_.load();
        hb["d"] = (seq >= 0) ? Json(seq) : Json(nullptr);
        SendJson(hb);
    } else if (op == 7 || op == 9) { // RECONNECT / INVALID SESSION
        if (op == 9) session_id_.clear();
        connected_ = false;
    } else if (op == 0) { // DISPATCH
        HandleDispatch(pkt["t"].AsString(), pkt["d"]);
    }
}

void DiscordGatewayClient::HandleDispatch(const std::string& event_name, const Json& d) {
    bool dirty = false;
    {
        std::lock_guard<std::mutex> lock(state_.mutex);
        if (event_name == "READY") {
            session_id_ = d["session_id"].AsString();
            state_.live_connected = true;
            state_.connection_banner = "Connected live to Discord Gateway";

            // 1. Build deduplicated user lookup (used when capabilities includes DEDUPE_USER_OBJECTS)
            std::map<std::string, const Json*> user_map;
            if (d.Has("users") && d["users"].IsArray()) {
                for (const auto& uj : d["users"].AsArray()) {
                    std::string uid = uj["id"].AsString();
                    if (!uid.empty()) user_map[uid] = &uj;
                }
            }

            // 2. Parse PreloadedUserSettings protobuf (exact server order, folders & self status)
            PreloadedSettingsData proto_settings;
            if (d.Has("user_settings_proto") && d["user_settings_proto"].IsString()) {
                ParsePreloadedUserSettingsBase64(d["user_settings_proto"].AsString(), proto_settings);
            }
            if (d.Has("user_settings") && d["user_settings"].IsObject()) {
                ParseLegacyUserSettings(d["user_settings"], proto_settings);
            }

            // 3. Parse current user & self presence status (e.g. Invisible / DND / Idle / Online)
            PresenceStatus prev_me_status = state_.me.status;
            if (d.Has("user") && d["user"].IsObject()) {
                state_.me = DiscordApiClient::ParseUserJson(d["user"]);
                state_.me.status = prev_me_status;
            }
            if (!proto_settings.status.empty()) {
                state_.me.status = ParsePresenceStatusString(proto_settings.status);
            } else if (d.Has("sessions") && d["sessions"].IsArray() && !d["sessions"].AsArray().empty()) {
                const auto& s0 = d["sessions"].AsArray()[0];
                if (s0.IsObject() && s0.Has("status") && s0["status"].IsString()) {
                    state_.me.status = ParsePresenceStatusString(s0["status"].AsString());
                }
            }
            if (!proto_settings.custom_status.empty()) {
                state_.me.custom_status = proto_settings.custom_status;
            }
            if (proto_settings.valid) {
                ApplyPreloadedSettingsToState(state_, proto_settings);
            }

            // 4. Parse muted guilds & muted channels from user_guild_settings
            std::set<std::string> muted_guilds;
            std::set<std::string> muted_channels;
            const Json* ugs_arr = nullptr;
            if (d.Has("user_guild_settings")) {
                if (d["user_guild_settings"].IsArray()) {
                    ugs_arr = &d["user_guild_settings"];
                } else if (d["user_guild_settings"].IsObject() && d["user_guild_settings"]["entries"].IsArray()) {
                    ugs_arr = &d["user_guild_settings"]["entries"];
                }
            }
            if (ugs_arr) {
                for (const auto& ej : ugs_arr->AsArray()) {
                    if (!ej.IsObject()) continue;
                    std::string gid = ej["guild_id"].AsString();
                    if (!gid.empty() && ej["muted"].AsBool(false)) muted_guilds.insert(gid);
                    if (ej.Has("channel_overrides") && ej["channel_overrides"].IsArray()) {
                        for (const auto& co : ej["channel_overrides"].AsArray()) {
                            std::string cid = co["channel_id"].AsString();
                            if (!cid.empty() && co["muted"].AsBool(false)) muted_channels.insert(cid);
                        }
                    }
                }
            }

            // 5. Parse read_state (channel mention counts & last read message IDs)
            std::map<std::string, int> ch_mentions;
            std::map<std::string, std::string> ch_last_read;
            const Json* rs_arr = nullptr;
            if (d.Has("read_state")) {
                if (d["read_state"].IsArray()) {
                    rs_arr = &d["read_state"];
                } else if (d["read_state"].IsObject() && d["read_state"]["entries"].IsArray()) {
                    rs_arr = &d["read_state"]["entries"];
                }
            }
            if (rs_arr) {
                for (const auto& rj : rs_arr->AsArray()) {
                    if (!rj.IsObject()) continue;
                    std::string cid = JsonSnowflakeStr(rj["id"]);
                    if (cid.empty()) continue;
                    int mc = static_cast<int>(rj["mention_count"].AsInt(0));
                    if (mc > 0) ch_mentions[cid] = mc;
                    std::string lm = JsonSnowflakeStr(rj["last_message_id"]);
                    if (!lm.empty()) ch_last_read[cid] = std::move(lm);
                }
            }

            // 6. Parse guilds, roles, current user's roles (merged_members), channel overwrites,
            //    filter out hidden/unreadable channels, sort exact Discord category/position order,
            //    compute real mention badges & unreads across visible channels, then apply folder order!
            if (d.Has("guilds") && d["guilds"].IsArray()) {
                auto parseBits = [](const Json& v) -> uint64_t {
                    if (v.IsString()) {
                        try { return std::stoull(v.AsString()); } catch (...) { return 0; }
                    }
                    if (v.IsInt()) return static_cast<uint64_t>(v.AsInt(0));
                    return 0;
                };
                const Json* merged_members_arr = (d.Has("merged_members") && d["merged_members"].IsArray()) ? &d["merged_members"] : nullptr;
                const auto& raw_guilds = d["guilds"].AsArray();

                state_.guilds.clear();
                for (size_t gi = 0; gi < raw_guilds.size(); ++gi) {
                    const auto& gj = raw_guilds[gi];
                    Guild g;
                    g.id = gj["id"].AsString();
                    g.is_live_guild = true;
                    const Json& gprops = (gj.Has("properties") && gj["properties"].IsObject()) ? gj["properties"] : gj;
                    g.name = gprops["name"].AsStringOr("Server");
                    g.acronym = MakeAcronym(g.name);
                    g.icon_hash = gprops["icon"].AsString();
                    g.banner_hash = gprops["banner"].AsString();
                    g.premium_subscription_count = static_cast<int>(gprops["premium_subscription_count"].AsInt(0));
                    g.premium_tier = static_cast<int>(gprops["premium_tier"].AsInt(0));
                    g.owner_id = gprops["owner_id"].AsString();
                    g.icon_color = ColorFromId(g.id);
                    bool guild_muted = muted_guilds.count(g.id) > 0;

                    // Parse guild roles (for exact VIEW_CHANNEL / SEND_MESSAGES permission calculation)
                    const Json* roles_arr = nullptr;
                    if (gj.Has("roles") && gj["roles"].IsArray()) roles_arr = &gj["roles"];
                    else if (gprops.Has("roles") && gprops["roles"].IsArray()) roles_arr = &gprops["roles"];
                    if (roles_arr) {
                        for (const auto& rj : roles_arr->AsArray()) {
                            if (!rj.IsObject()) continue;
                            GuildRole r;
                            r.id = rj["id"].AsString();
                            r.name = rj["name"].AsString();
                            r.permissions = parseBits(rj["permissions"]);
                            r.color = static_cast<uint32_t>(rj["color"].AsInt(0) & 0xFFFFFF);
                            r.position = static_cast<int>(rj["position"].AsInt(0));
                            if (!r.id.empty()) g.roles.push_back(std::move(r));
                        }
                    }

                    // Extract current user's role IDs from merged_members[gi] (prioritized READY) or gj["members"]
                    auto extractMyRoles = [&](const Json& mem_arr) {
                        for (const auto& mj : mem_arr.AsArray()) {
                            if (!mj.IsObject()) continue;
                            std::string uid = mj["user_id"].AsString();
                            if (uid.empty() && mj.Has("user") && mj["user"].IsObject()) uid = mj["user"]["id"].AsString();
                            if ((uid == state_.me.id || (uid.empty() && mem_arr.AsArray().size() == 1)) &&
                                mj.Has("roles") && mj["roles"].IsArray()) {
                                for (const auto& rid : mj["roles"].AsArray()) {
                                    std::string s = rid.AsString();
                                    if (!s.empty()) g.my_role_ids.push_back(std::move(s));
                                }
                                break;
                            }
                        }
                    };
                    if (merged_members_arr && gi < merged_members_arr->AsArray().size() &&
                        merged_members_arr->AsArray()[gi].IsArray()) {
                        extractMyRoles(merged_members_arr->AsArray()[gi]);
                    }
                    if (g.my_role_ids.empty() && gj.Has("members") && gj["members"].IsArray()) {
                        extractMyRoles(gj["members"]);
                    }

                    if (gj.Has("channels") && gj["channels"].IsArray()) {
                        for (const auto& cj : gj["channels"].AsArray()) {
                            Channel ch = DiscordApiClient::ParseChannelJson(cj, g.id);
                            ch.muted = guild_muted || (muted_channels.count(ch.id) > 0);
                            auto mit = ch_mentions.find(ch.id);
                            if (mit != ch_mentions.end() && mit->second > 0) {
                                ch.mention_count = mit->second;
                                ch.unread_count = mit->second;
                            }
                            if (!ch.muted && ch.IsTextLike() && !ch.last_message_id.empty()) {
                                auto lit = ch_last_read.find(ch.id);
                                if (lit != ch_last_read.end() && SnowflakeGreater(ch.last_message_id, lit->second)) {
                                    ch.has_unread = true;
                                    if (ch.unread_count == 0) ch.unread_count = 1;
                                }
                            }
                            g.channels.push_back(std::move(ch));
                        }
                    }

                    // Filter out __hidden__ / unreadable channels & empty categories, and sort in exact Discord order!
                    SortAndFilterGuildChannels(g, state_.me.id);
                    state_.guilds.push_back(std::move(g));
                }

                if (proto_settings.valid) {
                    ApplyGuildOrderAndFolders(state_.guilds, state_.guild_folders, proto_settings);
                }

                if (!state_.in_dms && !state_.guilds.empty()) {
                    bool found_active = false;
                    for (const auto& g : state_.guilds) {
                        if (g.id == state_.active_guild_id) { found_active = true; break; }
                    }
                    if (!found_active) {
                        state_.active_guild_id = state_.guilds[0].id;
                        for (const auto& c : state_.guilds[0].channels) {
                            if (c.IsTextLike()) {
                                state_.active_channel_id = c.id;
                                break;
                            }
                        }
                    }
                }
            }

            // 7. Parse private_channels (DM & Group DM, supporting both recipients[] and recipient_ids[])
            if (d.Has("private_channels") && d["private_channels"].IsArray()) {
                state_.dm_channels.clear();
                for (const auto& cj : d["private_channels"].AsArray()) {
                    state_.dm_channels.push_back(ParsePrivateChannelWithLookup(cj, user_map));
                }
                std::sort(state_.dm_channels.begin(), state_.dm_channels.end(), [](const Channel& a, const Channel& b) {
                    return SnowflakeGreater(a.last_message_id, b.last_message_id);
                });
            }

            // 8. Parse relationships (Friends type=1, Incoming=3, Outgoing=4), default Offline until presences arrive
            if (d.Has("relationships") && d["relationships"].IsArray()) {
                state_.friends.clear();
                state_.pending_friends.clear();
                for (const auto& rj : d["relationships"].AsArray()) {
                    if (!rj.IsObject()) continue;
                    int rtype = static_cast<int>(rj["type"].AsInt(0));
                    const Json* ujson = nullptr;
                    if (rj.Has("user") && rj["user"].IsObject()) {
                        ujson = &rj["user"];
                    } else {
                        std::string uid = rj["user_id"].AsString();
                        if (uid.empty()) uid = rj["id"].AsString();
                        auto it = user_map.find(uid);
                        if (it != user_map.end()) ujson = it->second;
                    }
                    if (!ujson) continue;
                    User u = DiscordApiClient::ParseUserJson(*ujson);
                    if (rtype == 1) {
                        state_.friends.push_back(std::move(u));
                    } else if (rtype == 3 || rtype == 4) {
                        state_.pending_friends.push_back({std::move(u), rtype == 3});
                    }
                }
                state_.SortFriendsAlphabetically();
            }

            // 9. Apply presences if included directly in READY
            if (d.Has("presences") && d["presences"].IsArray()) {
                for (const auto& pj : d["presences"].AsArray()) {
                    ApplyPresenceEntry(state_, pj);
                }
            }
            if (d.Has("merged_presences") && d["merged_presences"].IsObject() &&
                d["merged_presences"].Has("friends") && d["merged_presences"]["friends"].IsArray()) {
                for (const auto& pj : d["merged_presences"]["friends"].AsArray()) {
                    ApplyPresenceEntry(state_, pj);
                }
            }

            debug::Log("GW", "READY: guilds=" + std::to_string(state_.guilds.size()) +
                             " folders=" + std::to_string(state_.guild_folders.size()) +
                             " dms=" + std::to_string(state_.dm_channels.size()) +
                             " friends=" + std::to_string(state_.friends.size()));
            dirty = true;
        } else if (event_name == "READY_SUPPLEMENTAL") {
            int applied = 0;
            if (d.Has("merged_presences") && d["merged_presences"].IsObject()) {
                const auto& mp = d["merged_presences"];
                if (mp.Has("friends") && mp["friends"].IsArray()) {
                    for (const auto& pj : mp["friends"].AsArray()) {
                        if (ApplyPresenceEntry(state_, pj)) applied++;
                    }
                }
                if (mp.Has("guilds") && mp["guilds"].IsArray()) {
                    for (const auto& gp : mp["guilds"].AsArray()) {
                        if (!gp.IsArray()) continue;
                        for (const auto& pj : gp.AsArray()) {
                            if (ApplyPresenceEntry(state_, pj)) applied++;
                        }
                    }
                }
            }
            debug::Log("GW", "READY_SUPPLEMENTAL: applied presences=" + std::to_string(applied));
            dirty = (applied > 0);
        } else if (event_name == "PRESENCE_UPDATE") {
            if (ApplyPresenceEntry(state_, d)) dirty = true;
        } else if (event_name == "GUILD_MEMBER_LIST_UPDATE") {
            if (ApplyGuildMemberListUpdate(state_, d)) dirty = true;
        } else if (event_name == "USER_SETTINGS_PROTO_UPDATE") {
            if (d.Has("settings") && d["settings"].IsObject() &&
                d["settings"]["type"].AsInt(0) == 1 && d["settings"]["proto"].IsString()) {
                PreloadedSettingsData ps;
                if (ParsePreloadedUserSettingsBase64(d["settings"]["proto"].AsString(), ps)) {
                    ApplyGuildOrderAndFolders(state_.guilds, state_.guild_folders, ps);
                    ApplyPreloadedSettingsToState(state_, ps);
                    if (!ps.status.empty()) state_.me.status = ParsePresenceStatusString(ps.status);
                    if (!ps.custom_status.empty()) state_.me.custom_status = ps.custom_status;
                    dirty = true;
                }
            }
        } else if (event_name == "MESSAGE_ACK") {
            std::string cid = d["channel_id"].AsString();
            for (auto& g : state_.guilds) {
                for (auto& c : g.channels) {
                    if (c.id == cid) {
                        if (c.unread_count > 0) {
                            g.mentions = (std::max)(0, g.mentions - c.unread_count);
                            c.unread_count = 0;
                            dirty = true;
                        }
                        break;
                    }
                }
            }
        } else if (event_name == "MESSAGE_CREATE") {
            Message msg = DiscordApiClient::ParseMessageJson(d);
            std::string cid = msg.channel_id;
            std::string mid = msg.id;
            auto& list = state_.messages[cid];
            bool dup = false;
            for (const auto& existing : list) {
                if (existing.id == mid) { dup = true; break; }
            }
            if (!dup) {
                list.push_back(std::move(msg));
                // Update unread/mention state if message arrived in another channel
                if (cid != state_.active_channel_id) {
                    bool mentioned_me = d["mention_everyone"].AsBool(false);
                    if (!mentioned_me && d.Has("mentions") && d["mentions"].IsArray()) {
                        for (const auto& mj : d["mentions"].AsArray()) {
                            if (mj["id"].AsString() == state_.me.id) { mentioned_me = true; break; }
                        }
                    }
                    for (auto& g : state_.guilds) {
                        for (auto& c : g.channels) {
                            if (c.id == cid) {
                                c.last_message_id = mid;
                                g.unread = true;
                                if (mentioned_me) {
                                    c.unread_count++;
                                    g.mentions++;
                                }
                                break;
                            }
                        }
                    }
                }
                dirty = true;
            }
        } else if (event_name == "MESSAGE_UPDATE") {
            std::string cid = d["channel_id"].AsString();
            std::string mid = d["id"].AsString();
            for (auto& m : state_.messages[cid]) {
                if (m.id == mid && d.Has("content") && d["content"].IsString()) {
                    m.content = d["content"].AsString();
                    m.edited = true;
                    dirty = true;
                    break;
                }
            }
        } else if (event_name == "MESSAGE_DELETE") {
            std::string cid = d["channel_id"].AsString();
            std::string mid = d["id"].AsString();
            auto& list = state_.messages[cid];
            auto it = std::remove_if(list.begin(), list.end(), [&](const Message& m) { return m.id == mid; });
            if (it != list.end()) {
                list.erase(it, list.end());
                dirty = true;
            }
        } else if (event_name == "TYPING_START") {
            std::string cid = d["channel_id"].AsString();
            std::string uname = d["member"]["user"]["username"].AsStringOr("Someone");
            state_.typing_user[cid] = uname;
            dirty = true;
        }
    }
    if (dirty && on_ui_dirty_) {
        on_ui_dirty_();
    }
}

} // namespace discord

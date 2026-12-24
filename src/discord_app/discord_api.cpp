// Real Discord REST API v10 implementation using WinHTTP (native Windows TLS 1.2/1.3).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "debug.hpp"
#include "discord_api.hpp"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")

namespace discord {

namespace {

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

static bool ParseIsoToLocalTm(const std::string& iso, std::tm& out_local) {
    if (iso.size() < 16 || iso[4] != '-' || iso[7] != '-') return false;
    std::tm utc_tm{};
    utc_tm.tm_year = std::atoi(iso.substr(0, 4).c_str()) - 1900;
    utc_tm.tm_mon  = std::atoi(iso.substr(5, 2).c_str()) - 1;
    utc_tm.tm_mday = std::atoi(iso.substr(8, 2).c_str());
    utc_tm.tm_hour = std::atoi(iso.substr(11, 2).c_str());
    utc_tm.tm_min  = std::atoi(iso.substr(14, 2).c_str());
    utc_tm.tm_sec  = (iso.size() >= 19 && iso[16] == ':') ? std::atoi(iso.substr(17, 2).c_str()) : 0;
    std::time_t t = _mkgmtime(&utc_tm);
    if (t == static_cast<std::time_t>(-1)) {
        out_local = utc_tm;
        return true;
    }
    return localtime_s(&out_local, &t) == 0;
}

static std::string FormatIsoTimestamp(const std::string& iso) {
    std::tm lt{};
    if (ParseIsoToLocalTm(iso, lt)) {
        const char* ampm = lt.tm_hour >= 12 ? "PM" : "AM";
        int hr12 = lt.tm_hour % 12;
        if (hr12 == 0) hr12 = 12;
        char buf[64]{};
        std::snprintf(buf, sizeof(buf), "%d/%d/%04d %d:%02d %s",
                      lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900, hr12, lt.tm_min, ampm);
        return buf;
    }
    return iso.empty() ? FormatCurrentTimestamp() : iso;
}

static std::string FormatIsoDateLabel(const std::string& iso) {
    static const char* kMonths[12] = {
        "January", "February", "March", "April", "May", "June",
        "July", "August", "September", "October", "November", "December"
    };
    std::tm lt{};
    if (ParseIsoToLocalTm(iso, lt) && lt.tm_mon >= 0 && lt.tm_mon < 12) {
        char buf[64]{};
        std::snprintf(buf, sizeof(buf), "%s %d, %04d", kMonths[lt.tm_mon], lt.tm_mday, lt.tm_year + 1900);
        return buf;
    }
    return {};
}

} // namespace

HttpResponse DiscordApiClient::Request(const std::string& method, const std::string& path, const std::string& json_body) {
    HttpResponse resp;

    HINTERNET hSession = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) DiscordNativeCpp/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) {
        resp.error = "WinHttpOpen failed";
        return resp;
    }

    WinHttpSetTimeouts(hSession, 8000, 8000, 10000, 15000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        resp.error = "WinHttpConnect failed";
        WinHttpCloseHandle(hSession);
        return resp;
    }

    std::wstring wMethod = Utf8ToWide(method);
    std::wstring wPath = Utf8ToWide(path);
    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        wMethod.c_str(),
        wPath.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        resp.error = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return resp;
    }

    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if (!token_.empty()) {
        headers += L"Authorization: " + Utf8ToWide(token_) + L"\r\n";
    }
    WinHttpAddRequestHeaders(hRequest, headers.c_str(), static_cast<DWORD>(headers.size()),
                             WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

    BOOL sent = WinHttpSendRequest(
        hRequest,
        WINHTTP_NO_ADDITIONAL_HEADERS,
        0,
        json_body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(json_body.data()),
        static_cast<DWORD>(json_body.size()),
        static_cast<DWORD>(json_body.size()),
        0);

    if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status = 0;
        DWORD status_size = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);
        resp.status_code = static_cast<int>(status);

        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            std::string chunk(avail, '\0');
            DWORD read_bytes = 0;
            if (WinHttpReadData(hRequest, chunk.data(), avail, &read_bytes) && read_bytes > 0) {
                chunk.resize(read_bytes);
                resp.body += chunk;
            } else {
                break;
            }
        }
    } else {
        resp.error = "HTTP request failed (error " + std::to_string(GetLastError()) + ")";
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    debug::Log("REST", method + " " + path + " -> HTTP " + std::to_string(resp.status_code) + " (" + std::to_string(resp.body.size()) + "B)");
    return resp;
}

LoginResponse DiscordApiClient::LoginWithCredentials(const std::string& email, const std::string& password) {
    LoginResponse out;
    Json payload = Json::MakeObject();
    payload["login"] = email;
    payload["password"] = password;
    payload["undelete"] = false;
    payload["login_source"] = Json(nullptr);
    payload["gift_code_sku_id"] = Json(nullptr);

    auto resp = Request("POST", "/api/v9/auth/login", payload.Dump());
    Json j = Json::ParseOrNull(resp.body);
    if (resp.Ok() && j.Has("token") && j["token"].IsString() && !j["token"].AsString().empty()) {
        out.result = LoginResult::Success;
        out.token = j["token"].AsString();
        token_ = out.token;
        return out;
    }
    if (j.Has("mfa") && j["mfa"].AsBool() && j.Has("ticket") && j["ticket"].IsString()) {
        out.result = LoginResult::RequiresMfa;
        out.mfa_ticket = j["ticket"].AsString();
        out.error = "Enter your 6-digit 2FA authenticator code.";
        return out;
    }
    if (j.Has("captcha_key")) {
        out.result = LoginResult::RequiresCaptcha;
        out.error = "Discord requested CAPTCHA — switch to Token Login tab to sign in instantly.";
        return out;
    }
    out.result = LoginResult::Error;
    if (j.Has("errors") && j["errors"].IsObject()) {
        out.error = "Invalid email or password.";
    } else if (j.Has("message") && j["message"].IsString()) {
        out.error = j["message"].AsString();
    } else if (!resp.error.empty()) {
        out.error = resp.error;
    } else {
        out.error = "Login failed (HTTP " + std::to_string(resp.status_code) + ")";
    }
    return out;
}

LoginResponse DiscordApiClient::SubmitTotpCode(const std::string& ticket, const std::string& code) {
    LoginResponse out;
    Json payload = Json::MakeObject();
    payload["code"] = code;
    payload["ticket"] = ticket;
    payload["login_source"] = Json(nullptr);
    payload["gift_code_sku_id"] = Json(nullptr);

    auto resp = Request("POST", "/api/v9/auth/mfa/totp", payload.Dump());
    Json j = Json::ParseOrNull(resp.body);
    if (resp.Ok() && j.Has("token") && j["token"].IsString()) {
        out.result = LoginResult::Success;
        out.token = j["token"].AsString();
        token_ = out.token;
        return out;
    }
    out.result = LoginResult::Error;
    out.error = j.Has("message") && j["message"].IsString() ? j["message"].AsString() : "Invalid 2FA code.";
    return out;
}

static std::filesystem::path SessionFilePath() {
    char appdata[MAX_PATH]{};
    if (GetEnvironmentVariableA("APPDATA", appdata, sizeof(appdata)) > 0) {
        return std::filesystem::path(appdata) / "DiscordNativeCpp" / "session.dat";
    }
    return std::filesystem::temp_directory_path() / "discord_native_session.dat";
}

bool DiscordApiClient::SaveSessionToken(const std::string& token) {
    if (token.empty()) return false;
    DATA_BLOB in_blob{static_cast<DWORD>(token.size()), reinterpret_cast<BYTE*>(const_cast<char*>(token.data()))};
    DATA_BLOB out_blob{};
    if (!CryptProtectData(&in_blob, L"DiscordNativeCppSession", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
        return false;
    }
    auto p = SessionFilePath();
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    bool ok = false;
    if (ofs) {
        ofs.write(reinterpret_cast<const char*>(out_blob.pbData), out_blob.cbData);
        ok = true;
    }
    LocalFree(out_blob.pbData);
    return ok;
}

std::string DiscordApiClient::LoadSessionToken() {
    auto p = SessionFilePath();
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    std::vector<uint8_t> enc((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (enc.empty()) return {};
    DATA_BLOB in_blob{static_cast<DWORD>(enc.size()), enc.data()};
    DATA_BLOB out_blob{};
    if (!CryptUnprotectData(&in_blob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
        return {};
    }
    std::string tok(reinterpret_cast<const char*>(out_blob.pbData), out_blob.cbData);
    LocalFree(out_blob.pbData);
    return tok;
}

void DiscordApiClient::ClearSessionToken() {
    std::error_code ec;
    std::filesystem::remove(SessionFilePath(), ec);
}

User DiscordApiClient::ParseUserJson(const Json& j) {
    User u;
    u.id = j["id"].AsString();
    u.username = j["username"].AsString();
    u.display_name = j["global_name"].IsString() && !j["global_name"].AsString().empty()
                         ? j["global_name"].AsString()
                         : u.username;
    u.discriminator = j["discriminator"].AsStringOr("0");
    u.avatar_hash = j["avatar"].AsString();
    u.email = j["email"].AsString();
    u.phone = j["phone"].AsString();
    u.mfa_enabled = j["mfa_enabled"].AsBool(false);
    u.verified = j["verified"].AsBool(false);
    u.premium_type = static_cast<int>(j["premium_type"].AsInt(0));
    u.bio = j["bio"].AsString();
    if (j.Has("accent_color") && j["accent_color"].IsNumber()) {
        u.banner_color = static_cast<uint32_t>(j["accent_color"].AsInt(0x5865F2) & 0xFFFFFF);
    }
    u.system = j["system"].AsBool(false);
    u.bot = j["bot"].AsBool(false);
    u.is_live_user = true;
    if (j.Has("avatar_decoration_data") && j["avatar_decoration_data"].IsObject()) {
        u.avatar_decoration_asset = j["avatar_decoration_data"]["asset"].AsString();
    }
    int def_idx = User::DefaultAvatarIndex(u.id, u.discriminator);
    u.avatar_color = (u.avatar_hash.empty() && def_idx >= 0) ? User::DefaultAvatarColor(def_idx) : ColorFromId(u.id);
    u.role_color = 0xF2F3F5;
    u.status = PresenceStatus::Offline;
    return u;
}

Channel DiscordApiClient::ParseChannelJson(const Json& j, const std::string& guild_id) {
    Channel c;
    c.id = j["id"].AsString();
    c.guild_id = guild_id.empty() ? j["guild_id"].AsString() : guild_id;
    c.type = static_cast<ChannelType>(j["type"].AsInt(0));
    c.name = j["name"].AsString();
    c.last_message_id = j["last_message_id"].AsString();
    c.icon_hash = j["icon"].AsString();
    c.is_live_user = true;

    if (j.Has("recipients") && j["recipients"].IsArray() && !j["recipients"].AsArray().empty()) {
        const auto& recips = j["recipients"].AsArray();
        c.member_count = static_cast<int>(recips.size()) + 1; // + self
        const auto& r0 = recips[0];
        c.recipient_id = r0["id"].AsString();
        c.recipient_avatar_hash = r0["avatar"].AsString();
        c.recipient_discriminator = r0["discriminator"].AsStringOr("0");
        c.recipient_system = r0["system"].AsBool(false);
        if (c.name.empty()) {
            if (recips.size() == 1) {
                c.name = r0["global_name"].IsString() && !r0["global_name"].AsString().empty()
                             ? r0["global_name"].AsString()
                             : r0["username"].AsString();
            } else {
                std::string joined;
                for (size_t i = 0; i < recips.size(); ++i) {
                    if (i > 0) joined += ", ";
                    const auto& ri = recips[i];
                    joined += (ri["global_name"].IsString() && !ri["global_name"].AsString().empty())
                                  ? ri["global_name"].AsString()
                                  : ri["username"].AsString();
                }
                c.name = joined;
            }
        }
        if (c.type == ChannelType::GroupDM && c.topic.empty()) {
            c.topic = std::to_string(c.member_count) + " Members";
        } else if (c.recipient_system && c.topic.empty()) {
            c.topic = "Official Discord Message";
        }
    }
    if (c.topic.empty()) c.topic = j["topic"].AsString();
    c.parent_id = j["parent_id"].AsString();
    c.position = static_cast<int>(j["position"].AsInt(0));
    if (j.Has("permission_overwrites") && j["permission_overwrites"].IsArray()) {
        auto parseBits = [](const Json& v) -> uint64_t {
            if (v.IsString()) {
                try { return std::stoull(v.AsString()); } catch (...) { return 0; }
            }
            if (v.IsInt()) return static_cast<uint64_t>(v.AsInt(0));
            return 0;
        };
        for (const auto& owj : j["permission_overwrites"].AsArray()) {
            if (!owj.IsObject()) continue;
            PermissionOverwrite ow;
            ow.id = owj["id"].AsString();
            ow.type = static_cast<int>(owj["type"].AsInt(0));
            ow.allow = parseBits(owj["allow"]);
            ow.deny = parseBits(owj["deny"]);
            if (!ow.id.empty()) c.permission_overwrites.push_back(std::move(ow));
        }
    }
    return c;
}

Message DiscordApiClient::ParseMessageJson(const Json& j) {
    Message m;
    m.id = j["id"].AsString();
    m.channel_id = j["channel_id"].AsString();
    m.type = static_cast<int>(j["type"].AsInt(0));
    if (j.Has("author") && j["author"].IsObject()) {
        const auto& a = j["author"];
        m.author_id = a["id"].AsString();
        m.author_name = a["global_name"].IsString() && !a["global_name"].AsString().empty()
                            ? a["global_name"].AsString()
                            : a["username"].AsString();
        m.author_avatar_hash = a["avatar"].AsString();
        m.author_discriminator = a["discriminator"].AsStringOr("0");
        m.is_live_user = true;
        if (a.Has("avatar_decoration_data") && a["avatar_decoration_data"].IsObject()) {
            m.author_decoration_asset = a["avatar_decoration_data"]["asset"].AsString();
        }
        m.author_bot = a["bot"].AsBool(false) || a["system"].AsBool(false);
        int def_idx = User::DefaultAvatarIndex(m.author_id, m.author_discriminator);
        m.avatar_color = (m.author_avatar_hash.empty() && def_idx >= 0) ? User::DefaultAvatarColor(def_idx) : ColorFromId(m.author_id);
        m.author_color = m.author_bot ? 0x5865F2 : 0xF2F3F5;
    }
    m.content = j["content"].AsString();
    // Resolve Discord <@id> / <@!id> user mentions using mentions[] into exact multi-word @DisplayName pills!
    if (j.Has("mentions") && j["mentions"].IsArray() && !m.content.empty()) {
        for (const auto& mj : j["mentions"].AsArray()) {
            if (!mj.IsObject()) continue;
            std::string uid = mj["id"].AsString();
            if (uid.empty()) continue;
            std::string dname = (mj["global_name"].IsString() && !mj["global_name"].AsString().empty())
                                    ? mj["global_name"].AsString()
                                    : mj["username"].AsString();
            if (dname.empty()) continue;
            std::string repl = std::string("\x1E@") + dname + "\x1F";
            for (const std::string& pat : {std::string("<@") + uid + ">", std::string("<@!") + uid + ">"}) {
                size_t pos = 0;
                while ((pos = m.content.find(pat, pos)) != std::string::npos) {
                    m.content.replace(pos, pat.size(), repl);
                    pos += repl.size();
                }
            }
        }
    }
    std::string raw_ts = j["timestamp"].AsString();
    m.timestamp = FormatIsoTimestamp(raw_ts);
    m.date_label = FormatIsoDateLabel(raw_ts);
    m.mention_everyone = j["mention_everyone"].AsBool(false) ||
                         m.content.find("@everyone") != std::string::npos ||
                         m.content.find("@here") != std::string::npos;
    m.edited = j.Has("edited_timestamp") && !j["edited_timestamp"].IsNull();
    m.pinned = j["pinned"].AsBool(false);

    if (m.type == 3 && m.content.empty()) {
        m.content = m.author_name + " started a call.";
    } else if (m.type == 7 && m.content.empty()) {
        m.content = m.author_name + " joined the server.";
    } else if (m.type == 6 && m.content.empty()) {
        m.content = m.author_name + " pinned a message to this channel.";
    } else if (m.type == 8) {
        if (!m.content.empty() && std::all_of(m.content.begin(), m.content.end(), [](unsigned char c) { return std::isdigit(c); })) {
            m.content = m.author_name + " just boosted the server " + m.content + " times!";
        } else {
            m.content = m.author_name + " just boosted the server!";
        }
    } else if (m.type == 9) {
        m.content = m.author_name + " just boosted the server and achieved Level 1!";
    } else if (m.type == 10) {
        m.content = m.author_name + " just boosted the server and achieved Level 2!";
    } else if (m.type == 11) {
        m.content = m.author_name + " just boosted the server and achieved Level 3!";
    }

    if (j.Has("attachments") && j["attachments"].IsArray()) {
        for (const auto& aj : j["attachments"].AsArray()) {
            Attachment att;
            att.id = aj["id"].AsString();
            att.filename = aj["filename"].AsString();
            att.url = aj["url"].AsString();
            att.proxy_url = aj["proxy_url"].AsString();
            att.content_type = aj["content_type"].AsString();
            att.size = static_cast<uint64_t>(aj["size"].AsInt(0));
            att.width = static_cast<int>(aj["width"].AsInt(0));
            att.height = static_cast<int>(aj["height"].AsInt(0));
            if (!att.filename.empty() || !att.url.empty()) {
                m.attachments.push_back(std::move(att));
            }
        }
    }

    if (j.Has("referenced_message") && j["referenced_message"].IsObject()) {
        const auto& ref = j["referenced_message"];
        if (ref.Has("author") && ref["author"].IsObject()) {
            m.reply_author = ref["author"]["username"].AsString();
        }
        m.reply_preview = ref["content"].AsString();
    }

    if (j.Has("embeds") && j["embeds"].IsArray()) {
        auto trimStr = [](std::string s) {
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
            return s;
        };
        std::string trimmed_content = trimStr(m.content);
        for (const auto& ej : j["embeds"].AsArray()) {
            Embed e;
            std::string etype = ej["type"].AsString();
            e.title = ej["title"].AsString();
            e.url = ej["url"].AsString();
            e.description = ej["description"].AsString();
            if (ej.Has("color") && ej["color"].IsNumber()) {
                e.color = static_cast<uint32_t>(ej["color"].AsInt(0x5865F2));
            }
            if (ej.Has("provider") && ej["provider"].IsObject()) {
                e.provider = ej["provider"]["name"].AsString();
            }
            if (ej.Has("author") && ej["author"].IsObject()) {
                e.author = ej["author"]["name"].AsString();
            }
            if (ej.Has("thumbnail") && ej["thumbnail"].IsObject()) {
                e.thumbnail_url = ej["thumbnail"]["proxy_url"].AsStringOr(ej["thumbnail"]["url"].AsString());
                if (e.width <= 0) e.width = static_cast<int>(ej["thumbnail"]["width"].AsInt(0));
                if (e.height <= 0) e.height = static_cast<int>(ej["thumbnail"]["height"].AsInt(0));
            }
            if (ej.Has("image") && ej["image"].IsObject()) {
                e.image_url = ej["image"]["proxy_url"].AsStringOr(ej["image"]["url"].AsString());
                if (ej["image"]["width"].AsInt(0) > 0) e.width = static_cast<int>(ej["image"]["width"].AsInt(0));
                if (ej["image"]["height"].AsInt(0) > 0) e.height = static_cast<int>(ej["image"]["height"].AsInt(0));
            }
            if (ej.Has("video") && ej["video"].IsObject()) {
                if (e.width <= 0) e.width = static_cast<int>(ej["video"]["width"].AsInt(0));
                if (e.height <= 0) e.height = static_cast<int>(ej["video"]["height"].AsInt(0));
            }
            if (ej.Has("footer") && ej["footer"].IsObject()) {
                e.footer = ej["footer"]["text"].AsString();
            }
            if (ej.Has("fields") && ej["fields"].IsArray()) {
                for (const auto& fj : ej["fields"].AsArray()) {
                    e.fields.push_back({fj["name"].AsString(), fj["value"].AsString()});
                }
            }
            bool no_card_text = e.title.empty() && e.description.empty() && e.fields.empty() && e.author.empty() && e.footer.empty();
            if (etype == "gifv" || (etype == "image" && no_card_text) || (no_card_text && (!e.image_url.empty() || !e.thumbnail_url.empty()))) {
                e.is_media_only = true;
                e.is_gifv = (etype == "gifv");
                if (e.image_url.empty()) e.image_url = e.thumbnail_url;
                // Hide redundant raw GIF/image URL text when the message body is ONLY that URL (matches real Discord!)
                if (!e.url.empty() && trimmed_content == e.url) {
                    m.content.clear();
                }
            }
            if (!e.title.empty() || !e.description.empty() || !e.fields.empty() || !e.image_url.empty()) {
                m.embeds.push_back(std::move(e));
            }
        }
    }

    if (j.Has("reactions") && j["reactions"].IsArray()) {
        for (const auto& rj : j["reactions"].AsArray()) {
            Reaction r;
            if (rj.Has("emoji") && rj["emoji"].IsObject()) {
                r.emoji = rj["emoji"]["name"].AsString();
                r.emoji_id = rj["emoji"]["id"].AsString();
                r.animated = rj["emoji"]["animated"].AsBool(false);
            }
            r.count = static_cast<int>(rj["count"].AsInt(1));
            r.me = rj["me"].AsBool(false);
            if (!r.emoji.empty() || !r.emoji_id.empty()) m.reactions.push_back(std::move(r));
        }
    }

    if (j.Has("components") && j["components"].IsArray()) {
        for (const auto& row : j["components"].AsArray()) {
            if (!row.IsObject() || !row.Has("components") || !row["components"].IsArray()) continue;
            for (const auto& cj : row["components"].AsArray()) {
                if (!cj.IsObject() || cj["type"].AsInt(0) != 2) continue; // Button
                MessageButton btn;
                btn.label = cj["label"].AsString();
                btn.url = cj["url"].AsString();
                btn.style = static_cast<int>(cj["style"].AsInt(2));
                btn.disabled = cj["disabled"].AsBool(false);
                if (cj.Has("emoji") && cj["emoji"].IsObject()) {
                    btn.emoji = cj["emoji"]["name"].AsString();
                    btn.emoji_id = cj["emoji"]["id"].AsString();
                }
                if (!btn.label.empty() || !btn.emoji.empty() || !btn.emoji_id.empty()) {
                    m.buttons.push_back(std::move(btn));
                }
            }
        }
    }
    return m;
}

bool DiscordApiClient::FetchCurrentUser(User& out_user, std::string& out_error) {
    auto resp = Request("GET", "/api/v10/users/@me");
    if (!resp.Ok()) {
        out_error = resp.error.empty() ? ("HTTP " + std::to_string(resp.status_code) + " — invalid token") : resp.error;
        return false;
    }
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsObject() || !j.Has("id")) {
        out_error = "Invalid JSON response from /users/@me";
        return false;
    }
    out_user = ParseUserJson(j);
    return true;
}

bool DiscordApiClient::FetchGuilds(std::vector<Guild>& out_guilds) {
    auto resp = Request("GET", "/api/v10/users/@me/guilds");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_guilds.clear();
    for (const auto& gj : j.AsArray()) {
        Guild g;
        g.id = gj["id"].AsString();
        g.name = gj["name"].AsString();
        g.acronym = MakeAcronym(g.name);
        g.icon_hash = gj["icon"].AsString();
        g.banner_hash = gj["banner"].AsString();
        g.icon_color = ColorFromId(g.id);
        out_guilds.push_back(std::move(g));
    }
    return true;
}

bool DiscordApiClient::FetchRelationships(std::vector<User>& out_friends, std::vector<AppState::FriendRequest>* out_pending) {
    auto resp = Request("GET", "/api/v10/users/@me/relationships");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_friends.clear();
    if (out_pending) out_pending->clear();
    for (const auto& rj : j.AsArray()) {
        int rtype = static_cast<int>(rj["type"].AsInt(0));
        if (!rj.Has("user") || !rj["user"].IsObject()) continue;
        User u = ParseUserJson(rj["user"]);
        if (rtype == 1) {
            out_friends.push_back(std::move(u));
        } else if (out_pending && (rtype == 3 || rtype == 4)) {
            out_pending->push_back({std::move(u), rtype == 3});
        }
    }
    return true;
}

bool DiscordApiClient::FetchUserSettingsProto(PreloadedSettingsData& out_settings) {
    auto resp = Request("GET", "/api/v10/users/@me/settings-proto/1");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsObject() || !j.Has("settings") || !j["settings"].IsString()) return false;
    return ParsePreloadedUserSettingsBase64(j["settings"].AsString(), out_settings);
}

bool DiscordApiClient::FetchAuthSessions(std::vector<AuthSession>& out_sessions) {
    auto resp = Request("GET", "/api/v9/auth/sessions");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    const Json* arr = nullptr;
    if (j.IsObject() && j.Has("user_sessions") && j["user_sessions"].IsArray()) arr = &j["user_sessions"];
    else if (j.IsArray()) arr = &j;
    if (!arr) return false;
    out_sessions.clear();
    for (const auto& sj : arr->AsArray()) {
        if (!sj.IsObject()) continue;
        AuthSession s;
        s.id_hash = sj["id_hash"].AsStringOr(sj["id"].AsString());
        if (sj.Has("client_info") && sj["client_info"].IsObject()) {
            const auto& ci = sj["client_info"];
            s.os = ci["os"].AsStringOr("Unknown OS");
            s.platform = ci["platform"].AsStringOr(ci["client"].AsStringOr("Discord Client"));
            s.location = ci["location"].AsString();
        } else {
            s.os = "Unknown OS";
            s.platform = "Discord Client";
        }
        std::string lu = sj["approx_last_used_time"].AsStringOr(sj["approximate_last_used_time"].AsString());
        s.last_used = lu.empty() ? "Recently active" : FormatIsoTimestamp(lu);
        out_sessions.push_back(std::move(s));
    }
    return true;
}

bool DiscordApiClient::FetchConnections(std::vector<UserConnection>& out_connections) {
    auto resp = Request("GET", "/api/v9/users/@me/connections");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_connections.clear();
    for (const auto& cj : j.AsArray()) {
        if (!cj.IsObject()) continue;
        UserConnection c;
        c.id = cj["id"].AsString();
        c.type = cj["type"].AsString();
        c.name = cj["name"].AsString();
        c.verified = cj["verified"].AsBool(false);
        c.friend_sync = cj["friend_sync"].AsBool(false);
        c.show_activity = cj["show_activity"].AsBool(true);
        c.visibility = static_cast<int>(cj["visibility"].AsInt(1));
        out_connections.push_back(std::move(c));
    }
    return true;
}

bool DiscordApiClient::FetchAuthorizedApps(std::vector<AuthorizedApp>& out_apps) {
    auto resp = Request("GET", "/api/v9/oauth2/tokens");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_apps.clear();
    for (const auto& tj : j.AsArray()) {
        if (!tj.IsObject()) continue;
        AuthorizedApp a;
        a.id = tj["id"].AsString();
        if (tj.Has("application") && tj["application"].IsObject()) {
            a.app_id = tj["application"]["id"].AsString();
            a.name = tj["application"]["name"].AsStringOr("Authorized App");
            a.description = tj["application"]["description"].AsString();
        }
        if (tj.Has("scopes") && tj["scopes"].IsArray()) {
            for (const auto& sc : tj["scopes"].AsArray()) {
                if (sc.IsString()) a.scopes.push_back(sc.AsString());
            }
        }
        out_apps.push_back(std::move(a));
    }
    return true;
}

bool DiscordApiClient::FetchBillingSubscriptions(std::vector<BillingSubscription>& out_subs) {
    auto resp = Request("GET", "/api/v9/users/@me/billing/subscriptions");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_subs.clear();
    for (const auto& sj : j.AsArray()) {
        if (!sj.IsObject()) continue;
        BillingSubscription b;
        b.id = sj["id"].AsString();
        b.status = static_cast<int>(sj["status"].AsInt(1));
        b.status_label = (b.status == 1) ? "Active" : (b.status == 3 ? "Canceled" : "Inactive");
        b.currency = sj["currency"].AsStringOr("usd");
        std::string pe = sj["current_period_end"].AsString();
        b.period_end = pe.size() >= 10 ? pe.substr(0, 10) : pe;
        int tp = static_cast<int>(sj["type"].AsInt(1));
        b.plan_name = (tp == 1) ? "Discord Nitro" : (tp == 2 ? "Server Boost" : "Discord Subscription");
        out_subs.push_back(std::move(b));
    }
    return true;
}

bool DiscordApiClient::FetchPaymentSources(std::vector<PaymentSource>& out_sources) {
    auto resp = Request("GET", "/api/v9/users/@me/billing/payment-sources");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_sources.clear();
    for (const auto& pj : j.AsArray()) {
        if (!pj.IsObject()) continue;
        PaymentSource ps;
        ps.id = pj["id"].AsString();
        ps.brand = pj["brand"].AsStringOr("Payment Method");
        ps.last4 = pj["last_4"].AsString();
        ps.is_default = pj["default"].AsBool(false);
        ps.invalid = pj["invalid"].AsBool(false);
        int type = static_cast<int>(pj["type"].AsInt(1));
        if (type == 2) {
            ps.label = "PayPal";
        } else if (!ps.last4.empty()) {
            ps.label = ps.brand + " ending in " + ps.last4;
        } else {
            ps.label = ps.brand;
        }
        out_sources.push_back(std::move(ps));
    }
    return true;
}

bool DiscordApiClient::FetchBoostSlots(std::vector<BoostSlot>& out_slots) {
    auto resp = Request("GET", "/api/v9/users/@me/guilds/premium/subscription-slots");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_slots.clear();
    for (const auto& sj : j.AsArray()) {
        if (!sj.IsObject()) continue;
        BoostSlot bs;
        bs.id = sj["id"].AsString();
        bs.cooldown_ends_at = sj["cooldown_ends_at"].AsString();
        if (sj.Has("premium_guild_subscription") && sj["premium_guild_subscription"].IsObject()) {
            bs.in_use = true;
            bs.guild_id = sj["premium_guild_subscription"]["guild_id"].AsString();
        }
        out_slots.push_back(std::move(bs));
    }
    return true;
}

bool DiscordApiClient::FetchDmChannels(std::vector<Channel>& out_dms) {
    auto resp = Request("GET", "/api/v10/users/@me/channels");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_dms.clear();
    for (const auto& cj : j.AsArray()) {
        out_dms.push_back(ParseChannelJson(cj));
    }
    // Sort DMs newest-first by last_message_id snowflake (matches real Discord!)
    std::sort(out_dms.begin(), out_dms.end(), [](const Channel& a, const Channel& b) {
        if (a.last_message_id.size() != b.last_message_id.size()) {
            return a.last_message_id.size() > b.last_message_id.size();
        }
        return a.last_message_id > b.last_message_id;
    });
    return true;
}

bool DiscordApiClient::FetchGuildChannels(const std::string& guild_id, std::vector<Channel>& out_channels) {
    auto resp = Request("GET", "/api/v10/guilds/" + guild_id + "/channels");
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_channels.clear();
    for (const auto& cj : j.AsArray()) {
        out_channels.push_back(ParseChannelJson(cj, guild_id));
    }
    std::sort(out_channels.begin(), out_channels.end(), [](const Channel& a, const Channel& b) {
        if (a.type != b.type && (a.type == ChannelType::GuildCategory || b.type == ChannelType::GuildCategory)) {
            return a.position < b.position;
        }
        return a.position < b.position;
    });
    return true;
}

bool DiscordApiClient::FetchMessages(const std::string& channel_id, std::vector<Message>& out_messages, int limit) {
    auto resp = Request("GET", "/api/v10/channels/" + channel_id + "/messages?limit=" + std::to_string(limit));
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (!j.IsArray()) return false;
    out_messages.clear();
    for (const auto& mj : j.AsArray()) {
        out_messages.push_back(ParseMessageJson(mj));
    }
    std::reverse(out_messages.begin(), out_messages.end());
    return true;
}

bool DiscordApiClient::SendMessage(const std::string& channel_id, const std::string& content,
                                   const std::string& reply_msg_id, Message& out_msg) {
    Json payload = Json::MakeObject();
    payload["content"] = content;
    if (!reply_msg_id.empty()) {
        Json ref = Json::MakeObject();
        ref["message_id"] = reply_msg_id;
        payload["message_reference"] = std::move(ref);
    }
    auto resp = Request("POST", "/api/v10/channels/" + channel_id + "/messages", payload.Dump());
    if (!resp.Ok()) return false;
    Json j = Json::ParseOrNull(resp.body);
    if (j.IsObject() && j.Has("id")) {
        out_msg = ParseMessageJson(j);
        return true;
    }
    return false;
}

bool DiscordApiClient::EditMessage(const std::string& channel_id, const std::string& message_id, const std::string& content) {
    Json payload = Json::MakeObject();
    payload["content"] = content;
    return Request("PATCH", "/api/v10/channels/" + channel_id + "/messages/" + message_id, payload.Dump()).Ok();
}

bool DiscordApiClient::DeleteMessage(const std::string& channel_id, const std::string& message_id) {
    return Request("DELETE", "/api/v10/channels/" + channel_id + "/messages/" + message_id).Ok();
}

bool DiscordApiClient::TriggerTyping(const std::string& channel_id) {
    return Request("POST", "/api/v10/channels/" + channel_id + "/typing", "{}").Ok();
}

bool DiscordApiClient::AddReaction(const std::string& channel_id, const std::string& message_id, const std::string& encoded_emoji) {
    return Request("PUT", "/api/v10/channels/" + channel_id + "/messages/" + message_id + "/reactions/" + encoded_emoji + "/@me").Ok();
}

} // namespace discord

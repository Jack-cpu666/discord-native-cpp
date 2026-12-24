// Real Discord REST API v10 client over WinHTTP (TLS/HTTPS to discord.com).
#pragma once

#include <functional>
#include <string>
#include <vector>
#include "json.hpp"
#include "models.hpp"
#include "settings_proto.hpp"

namespace discord {

struct HttpResponse {
    int status_code = 0;
    std::string body;
    std::string error;
    bool Ok() const { return status_code >= 200 && status_code < 300; }
};

enum class LoginResult {
    Success,
    RequiresMfa,
    RequiresCaptcha,
    Error
};

struct LoginResponse {
    LoginResult result = LoginResult::Error;
    std::string token;
    std::string mfa_ticket;
    std::string error;
};

class DiscordApiClient {
public:
    DiscordApiClient() = default;

    void SetToken(const std::string& token) { token_ = token; }
    const std::string& Token() const { return token_; }

    HttpResponse Request(const std::string& method, const std::string& path, const std::string& json_body = "");

    // Auth (Email/Password + 2FA TOTP + DPAPI Session Storage)
    LoginResponse LoginWithCredentials(const std::string& email, const std::string& password);
    LoginResponse SubmitTotpCode(const std::string& ticket, const std::string& code);
    static bool SaveSessionToken(const std::string& token);
    static std::string LoadSessionToken();
    static void ClearSessionToken();

    // Core Discord REST endpoints
    bool FetchCurrentUser(User& out_user, std::string& out_error);
    bool FetchGuilds(std::vector<Guild>& out_guilds);
    bool FetchDmChannels(std::vector<Channel>& out_dms);
    bool FetchRelationships(std::vector<User>& out_friends, std::vector<AppState::FriendRequest>* out_pending = nullptr);
    bool FetchUserSettingsProto(PreloadedSettingsData& out_settings);
    bool FetchAuthSessions(std::vector<AuthSession>& out_sessions);
    bool FetchConnections(std::vector<UserConnection>& out_connections);
    bool FetchAuthorizedApps(std::vector<AuthorizedApp>& out_apps);
    bool FetchBillingSubscriptions(std::vector<BillingSubscription>& out_subs);
    bool FetchPaymentSources(std::vector<PaymentSource>& out_sources);
    bool FetchBoostSlots(std::vector<BoostSlot>& out_slots);
    bool FetchGuildChannels(const std::string& guild_id, std::vector<Channel>& out_channels);
    bool FetchMessages(const std::string& channel_id, std::vector<Message>& out_messages, int limit = 50);
    bool SendMessage(const std::string& channel_id, const std::string& content, const std::string& reply_msg_id, Message& out_msg);
    bool EditMessage(const std::string& channel_id, const std::string& message_id, const std::string& content);
    bool DeleteMessage(const std::string& channel_id, const std::string& message_id);
    bool TriggerTyping(const std::string& channel_id);
    bool AddReaction(const std::string& channel_id, const std::string& message_id, const std::string& encoded_emoji);

    // Parsers shared with Gateway
    static Message ParseMessageJson(const Json& j);
    static Channel ParseChannelJson(const Json& j, const std::string& guild_id = "");
    static User ParseUserJson(const Json& j);

private:
    std::string token_;
};

} // namespace discord

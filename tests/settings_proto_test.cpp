// Standalone unit test for Discord PreloadedUserSettings protobuf decoder,
// guild folder ordering, and default avatar calculation.
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "../src/discord_app/models.hpp"
#include "../src/discord_app/discord_api.hpp"
#include "../src/discord_app/discord_gateway.hpp"
#include "../src/discord_app/settings_proto.hpp"

namespace {

void WriteVarint(std::vector<uint8_t>& buf, uint64_t v) {
    while (v >= 0x80) {
        buf.push_back(static_cast<uint8_t>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    buf.push_back(static_cast<uint8_t>(v));
}

void WriteTag(std::vector<uint8_t>& buf, uint32_t field, uint32_t wire) {
    WriteVarint(buf, (static_cast<uint64_t>(field) << 3) | wire);
}

void WriteFixed64(std::vector<uint8_t>& buf, uint64_t v) {
    for (int i = 0; i < 8; ++i) buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
}

void WriteLenDelim(std::vector<uint8_t>& buf, uint32_t field, const std::vector<uint8_t>& payload) {
    WriteTag(buf, field, 2);
    WriteVarint(buf, payload.size());
    buf.insert(buf.end(), payload.begin(), payload.end());
}

std::vector<uint8_t> WrapString(const std::string& s) {
    std::vector<uint8_t> b;
    WriteTag(b, 1, 2);
    WriteVarint(b, s.size());
    b.insert(b.end(), s.begin(), s.end());
    return b;
}

std::vector<uint8_t> WrapInt64(uint64_t v) {
    std::vector<uint8_t> b;
    WriteTag(b, 1, 0);
    WriteVarint(b, v);
    return b;
}

std::string Base64Encode(const std::vector<uint8_t>& in) {
    static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    while (i + 2 < in.size()) {
        uint32_t v = (uint32_t(in[i]) << 16) | (uint32_t(in[i + 1]) << 8) | uint32_t(in[i + 2]);
        out.push_back(kB64[(v >> 18) & 63]);
        out.push_back(kB64[(v >> 12) & 63]);
        out.push_back(kB64[(v >> 6) & 63]);
        out.push_back(kB64[v & 63]);
        i += 3;
    }
    if (i < in.size()) {
        uint32_t v = uint32_t(in[i]) << 16;
        if (i + 1 < in.size()) v |= uint32_t(in[i + 1]) << 8;
        out.push_back(kB64[(v >> 18) & 63]);
        out.push_back(kB64[(v >> 12) & 63]);
        out.push_back((i + 1 < in.size()) ? kB64[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
    return out;
}

} // namespace

int main() {
    using namespace discord;

    // 1. Build synthetic PreloadedUserSettings protobuf:
    //    - Field 11 (StatusSettings): status="invisible", custom_status="focusing"
    //    - Field 14 (GuildFolders):
    //        Folder 0 (loose): guild 400000000000000004 (packed fixed64)
    //        Folder 1 (named folder id=987654321, name="Gaming", color=0x5865F2): guilds 200..02, 300..03 (packed fixed64)
    //        Folder 2 (loose, unpacked fixed64): guild 100000000000000001
    std::vector<uint8_t> root;

    // Field 11: StatusSettings (status="invisible", custom="focusing", show_current_game=false)
    {
        std::vector<uint8_t> st;
        WriteLenDelim(st, 1, WrapString("invisible"));
        WriteLenDelim(st, 2, WrapString("focusing"));
        WriteLenDelim(st, 3, {}); // BoolValue false (empty submessage)
        WriteLenDelim(root, 11, st);
    }

    // Field 12: LocalizationSettings (locale="ja")
    {
        std::vector<uint8_t> loc;
        WriteLenDelim(loc, 1, WrapString("ja"));
        WriteLenDelim(root, 12, loc);
    }

    // Field 13: AppearanceSettings (theme=3 Ash, developer_mode=true)
    {
        std::vector<uint8_t> app;
        WriteTag(app, 1, 0); WriteVarint(app, 3); // Theme=Ash
        WriteTag(app, 2, 0); WriteVarint(app, 1); // developer_mode=true
        WriteLenDelim(root, 13, app);
    }

    // Field 6: TextAndImagesSettings (message_display_compact=true, render_embeds=false)
    {
        std::vector<uint8_t> ti;
        WriteLenDelim(ti, 18, WrapInt64(1)); // message_display_compact=true
        WriteLenDelim(ti, 13, {});           // render_embeds=false
        WriteLenDelim(root, 6, ti);
    }

    // Field 8: PrivacySettings (default_guilds_restricted=true -> allow_server_dms=false)
    {
        std::vector<uint8_t> pr;
        WriteLenDelim(pr, 4, WrapInt64(1));
        WriteLenDelim(root, 8, pr);
    }

    // Field 14: GuildFolders
    {
        std::vector<uint8_t> gfc;

        // Entry 0: loose guild 400000000000000004
        {
            std::vector<uint8_t> f, packed;
            WriteFixed64(packed, 400000000000000004ULL);
            WriteLenDelim(f, 1, packed);
            WriteLenDelim(gfc, 1, f);
        }
        // Entry 1: real folder with 2 guilds
        {
            std::vector<uint8_t> f, packed;
            WriteFixed64(packed, 200000000000000002ULL);
            WriteFixed64(packed, 300000000000000003ULL);
            WriteLenDelim(f, 1, packed);
            WriteLenDelim(f, 2, WrapInt64(987654321ULL));
            WriteLenDelim(f, 3, WrapString("Gaming"));
            WriteLenDelim(f, 4, WrapInt64(0x5865F2ULL));
            WriteLenDelim(gfc, 1, f);
        }
        // Entry 2: loose guild 100000000000000001 (unpacked fixed64)
        {
            std::vector<uint8_t> f;
            WriteTag(f, 1, 1);
            WriteFixed64(f, 100000000000000001ULL);
            WriteLenDelim(gfc, 1, f);
        }

        WriteLenDelim(root, 14, gfc);
    }

    std::string b64 = Base64Encode(root);
    PreloadedSettingsData parsed;
    bool ok = ParsePreloadedUserSettingsBase64(b64, parsed);
    assert(ok && parsed.valid);
    assert(parsed.status == "invisible");
    assert(ParsePresenceStatusString(parsed.status) == PresenceStatus::Offline);
    assert(parsed.custom_status == "focusing");
    assert(parsed.show_current_game.has_value() && !(*parsed.show_current_game));
    assert(parsed.locale == "ja");
    assert(parsed.proto_theme.has_value() && *parsed.proto_theme == 3);
    assert(parsed.developer_mode.has_value() && *parsed.developer_mode);
    assert(parsed.message_display_compact.has_value() && *parsed.message_display_compact);
    assert(parsed.render_embeds.has_value() && !(*parsed.render_embeds));
    assert(parsed.default_guilds_restricted.has_value() && *parsed.default_guilds_restricted);

    AppState st_test;
    ApplyPreloadedSettingsToState(st_test, parsed);
    assert(st_test.theme == ThemeMode::Ash);
    assert(st_test.settings.developer_mode == true);
    assert(st_test.settings.locale == "ja");
    assert(st_test.settings.message_compact == true);
    assert(st_test.settings.show_embeds == false);
    assert(st_test.settings.allow_server_dms == false);
    assert(st_test.settings.show_current_game == false);
    assert(parsed.folders.size() == 3);
    assert(!parsed.folders[0].has_id && parsed.folders[0].guild_ids.size() == 1 && parsed.folders[0].guild_ids[0] == "400000000000000004");
    assert(parsed.folders[1].has_id && parsed.folders[1].id == "987654321" && parsed.folders[1].name == "Gaming" && parsed.folders[1].color == 0x5865F2);
    assert(parsed.folders[1].guild_ids.size() == 2 && parsed.folders[1].guild_ids[0] == "200000000000000002" && parsed.folders[1].guild_ids[1] == "300000000000000003");
    assert(!parsed.folders[2].has_id && parsed.folders[2].guild_ids.size() == 1 && parsed.folders[2].guild_ids[0] == "100000000000000001");

    // 2. Test ApplyGuildOrderAndFolders with raw ascending-ID guilds + 1 newly joined guild
    std::vector<Guild> guilds;
    for (const char* id : {"100000000000000001", "200000000000000002", "300000000000000003", "400000000000000004", "500000000000000005"}) {
        Guild g;
        g.id = id;
        g.name = std::string("Guild ") + id;
        guilds.push_back(g);
    }
    std::vector<GuildFolder> folders;
    ApplyGuildOrderAndFolders(guilds, folders, parsed);

    // Newly joined guild 500..05 goes first, then 400..04, then folder (200..02, 300..03), then 100..01
    assert(guilds.size() == 5);
    assert(guilds[0].id == "500000000000000005");
    assert(guilds[1].id == "400000000000000004");
    assert(guilds[2].id == "200000000000000002");
    assert(guilds[3].id == "300000000000000003");
    assert(guilds[4].id == "100000000000000001");
    assert(folders.size() == 4);
    assert(!folders[0].is_folder && folders[0].guild_ids[0] == "500000000000000005");
    assert(!folders[1].is_folder && folders[1].guild_ids[0] == "400000000000000004");
    assert(folders[2].is_folder && folders[2].collapsed && folders[2].id == "987654321" && folders[2].guild_ids.size() == 2);
    assert(!folders[3].is_folder && folders[3].guild_ids[0] == "100000000000000001");

    // Verify user-expanded folder state persists across re-sync
    folders[2].collapsed = false;
    ApplyGuildOrderAndFolders(guilds, folders, parsed);
    assert(folders[2].is_folder && !folders[2].collapsed);

    // 3. Test DefaultAvatarIndex & no CDN leak in synthetic offline fixture
    User mock_u;
    mock_u.id = "u_2";
    mock_u.is_live_user = false;
    assert(User::DefaultAvatarIndex(mock_u.id) == -1);
    assert(mock_u.AvatarCdnPath().empty());

    User offline_me;
    offline_me.id = "100000000000000001";
    offline_me.is_live_user = false;
    assert(offline_me.AvatarCdnPath().empty()); // Must stay empty in local fixture mode!

    User live_u;
    live_u.id = "100000000000000001";
    live_u.is_live_user = true;
    int idx = User::DefaultAvatarIndex(live_u.id, "0");
    assert(idx >= 0 && idx <= 5);
    assert(live_u.AvatarCdnPath() == "/embed/avatars/" + std::to_string(idx) + ".png");

    // 4. Test SortAndFilterGuildChannels: hides __hidden__, enforces VIEW_CHANNEL/SEND_MESSAGES,
    //    prunes empty staff categories, and sorts exact Discord category/position tree!
    {
        constexpr uint64_t kView = 1ULL << 10;
        constexpr uint64_t kSend = 1ULL << 11;
        Guild g;
        g.id = "900000000000000001";
        g.is_live_guild = true;
        g.roles = {
            {g.id, "@everyone", kView | kSend, 0, 0},
            {"900000000000000099", "VIP", 0, 0, 1},
        };
        g.my_role_ids = {"900000000000000099"};

        // Deliberately scrambled order mirroring raw Gateway READY!
        Channel ch_hidden;
        ch_hidden.id = "1"; ch_hidden.name = "__hidden__"; ch_hidden.type = ChannelType::GuildText; ch_hidden.position = 0; ch_hidden.mention_count = 99;

        Channel cat_logs;
        cat_logs.id = "cat_logs"; cat_logs.name = "Discord logs"; cat_logs.type = ChannelType::GuildCategory; cat_logs.position = 2;

        Channel ch_staff_only;
        ch_staff_only.id = "2"; ch_staff_only.name = "mod-logs"; ch_staff_only.type = ChannelType::GuildText; ch_staff_only.parent_id = "cat_logs"; ch_staff_only.position = 0;
        ch_staff_only.permission_overwrites = {{g.id, 0, 0, kView}}; // Denied for @everyone, no VIP override -> hidden!
        ch_staff_only.mention_count = 50;

        Channel cat_info;
        cat_info.id = "cat_info"; cat_info.name = "Information"; cat_info.type = ChannelType::GuildCategory; cat_info.position = 3;

        Channel cat_spon;
        cat_spon.id = "cat_spon"; cat_spon.name = "SponsorShips"; cat_spon.type = ChannelType::GuildCategory; cat_spon.position = 1;

        Channel ch_medal;
        ch_medal.id = "3"; ch_medal.name = "medal-tv"; ch_medal.type = ChannelType::GuildText; ch_medal.parent_id = "cat_spon"; ch_medal.position = 2;

        Channel ch_splits;
        ch_splits.id = "4"; ch_splits.name = "splitsgg"; ch_splits.type = ChannelType::GuildText; ch_splits.parent_id = "cat_spon"; ch_splits.position = 1;
        ch_splits.permission_overwrites = {{g.id, 0, 0, kSend}}; // Read-only!

        Channel ch_ann;
        ch_ann.id = "5"; ch_ann.name = "announcements"; ch_ann.type = ChannelType::GuildAnnouncement; ch_ann.parent_id = "cat_info"; ch_ann.position = 0;
        ch_ann.mention_count = 17;

        Channel ch_vip;
        ch_vip.id = "6"; ch_vip.name = "vip-lounge"; ch_vip.type = ChannelType::GuildText; ch_vip.parent_id = "cat_info"; ch_vip.position = 1;
        ch_vip.permission_overwrites = {{g.id, 0, 0, kView}, {"900000000000000099", 0, kView, 0}}; // Denied @everyone, allowed VIP!

        Channel ch_voice;
        ch_voice.id = "7"; ch_voice.name = "Lobby Voice"; ch_voice.type = ChannelType::GuildVoice; ch_voice.parent_id = "cat_info"; ch_voice.position = 0;

        g.channels = {ch_hidden, cat_logs, ch_staff_only, cat_info, cat_spon, ch_medal, ch_splits, ch_ann, ch_vip, ch_voice};
        SortAndFilterGuildChannels(g, "100000000000000001");

        // Expected exact order:
        // [0] SponsorShips (cat pos 1)
        // [1] splitsgg (pos 1, can_send=false)
        // [2] medal-tv (pos 2, can_send=true)
        // [3] Information (cat pos 3; cat_logs hidden because 0 visible children!)
        // [4] announcements (text pos 0, mentions=17)
        // [5] vip-lounge (text pos 1, visible via VIP role override)
        // [6] Lobby Voice (voice comes after text within same category!)
        assert(g.channels.size() == 7);
        assert(g.channels[0].name == "SponsorShips");
        assert(g.channels[1].name == "splitsgg" && !g.channels[1].can_send);
        assert(g.channels[2].name == "medal-tv" && g.channels[2].can_send);
        assert(g.channels[3].name == "Information");
        assert(g.channels[4].name == "announcements" && g.channels[4].mention_count == 17);
        assert(g.channels[5].name == "vip-lounge");
        assert(g.channels[6].name == "Lobby Voice");
        // Hidden channel mentions (99 + 50) must NOT pollute guild total (only 17!)
        assert(g.mentions == 17);
    }

    // 5. Test DiscordGatewayClient::ApplyGuildMemberListUpdate (Op 14 SYNC + hoisted roles + nick + presence)
    {
        AppState st;
        Guild g;
        g.id = "910000000000000001";
        g.name = "TestGuild";
        g.is_live_guild = true;
        g.roles = {
            {"910000000000000010", "Admins", 0, 0xE74C3C, 5},
            {"910000000000000011", "Members", 0, 0x3498DB, 1},
        };
        st.guilds.push_back(g);

        const std::string payload_str = R"({
            "guild_id": "910000000000000001",
            "ops": [
                {
                    "op": "SYNC",
                    "range": [0, 99],
                    "items": [
                        {"group": {"id": "910000000000000010", "count": 1}},
                        {"member": {
                            "user": {"id": "800000000000000001", "username": "alice", "global_name": "Alice", "bot": false},
                            "nick": "Admin Alice",
                            "roles": ["910000000000000011", "910000000000000010"],
                            "presence": {"status": "dnd", "activities": [{"type": 4, "state": "Reviewing PRs"}]}
                        }},
                        {"group": {"id": "online", "count": 1}},
                        {"member": {
                            "user": {"id": "800000000000000002", "username": "verifybot", "global_name": "VerifyBot", "bot": true},
                            "roles": [],
                            "presence": {"status": "online", "activities": [{"type": 0, "name": "Verification"}]}
                        }},
                        {"group": {"id": "offline", "count": 1}},
                        {"member": {
                            "user": {"id": "800000000000000003", "username": "bob", "global_name": "Bob"},
                            "roles": ["910000000000000011"]
                        }}
                    ]
                }
            ]
        })";
        Json d;
        assert(Json::Parse(payload_str, d));
        assert(DiscordGatewayClient::ApplyGuildMemberListUpdate(st, d));
        assert(st.guilds[0].members.size() == 3);
        assert(st.guilds[0].members[0].display_name == "Admin Alice");
        assert(st.guilds[0].members[0].role_name == "Admins");
        assert(st.guilds[0].members[0].role_color == 0xE74C3C);
        assert(st.guilds[0].members[0].status == PresenceStatus::Dnd);
        assert(st.guilds[0].members[0].custom_status == "Reviewing PRs");

        assert(st.guilds[0].members[1].display_name == "VerifyBot");
        assert(st.guilds[0].members[1].bot);
        assert(st.guilds[0].members[1].role_name == "Online");
        assert(st.guilds[0].members[1].activity_text == "Verification");

        assert(st.guilds[0].members[2].display_name == "Bob");
        assert(st.guilds[0].members[2].role_name == "Offline");
        assert(st.guilds[0].members[2].status == PresenceStatus::Offline);
    }

    // 6. Test Customization Studio model (defaults, create/equip/delete, live DecorationCdnPath isolation)
    {
        CustomizationState cs;
        cs.PopulateDefaults();
        assert(cs.decorations.size() == 12);
        assert(cs.effects.size() == 8);
        assert(cs.FindDecoration("dec_raccoon") != nullptr);
        assert(cs.FindEffect("fx_starfall") != nullptr);

        cs.draft_name = "Test Aura";
        cs.draft_style = static_cast<int>(DecorationStyle::OrbitalHalo);
        cs.draft_anim = static_cast<int>(DecorationAnim::Orbit);
        std::string cid = cs.CreateCustomDecoration(false);
        assert(!cid.empty());
        assert(cs.equipped_decoration_id == cid);
        assert(cs.decorations.size() == 13);
        assert(cs.decorations[0].id == cid && cs.decorations[0].name == "Test Aura" && cs.decorations[0].is_custom);

        // Built-ins cannot be deleted; custom items can be deleted cleanly
        assert(!cs.DeleteCustomDecoration("dec_raccoon", false));
        assert(cs.DeleteCustomDecoration(cid, false));
        assert(cs.decorations.size() == 12);
        assert(cs.equipped_decoration_id.empty());

        User offline_u;
        offline_u.avatar_decoration_asset = "a_test_asset";
        offline_u.is_live_user = false;
        assert(offline_u.DecorationCdnPath().empty());
        offline_u.is_live_user = true;
        assert(offline_u.DecorationCdnPath() == "/avatar-decoration-presets/a_test_asset.png?size=64");
    }

    // 7. Test ParseMessageJson: mention resolution, boost system rows, and Tenor/gifv media embeds
    {
        const std::string m_mention_json = R"({
            "id": "99001", "channel_id": "88001", "type": 0,
            "author": {"id": "7001", "username": "quackafour", "global_name": "quackafour"},
            "content": "<@7002> and <@!7003> thanks for the boosts",
            "timestamp": "2026-12-20T17:41:00.000000+00:00",
            "mentions": [
                {"id": "7002", "username": "imissu", "global_name": "i miss u"},
                {"id": "7003", "username": "arnav", "global_name": "AS | ImArnav"}
            ]
        })";
        Json mj;
        assert(Json::Parse(m_mention_json, mj));
        Message m1 = DiscordApiClient::ParseMessageJson(mj);
        assert(StripMessageSentinels(m1.content) == "@i miss u and @AS | ImArnav thanks for the boosts");
        assert(m1.content.find("\x1E@i miss u\x1F") != std::string::npos);

        const std::string m_boost_json = R"({
            "id": "99002", "channel_id": "88001", "type": 8,
            "author": {"id": "7004", "username": "booster", "global_name": "BoosterName"},
            "content": "2",
            "timestamp": "2026-12-20T17:02:00.000000+00:00"
        })";
        Json bj;
        assert(Json::Parse(m_boost_json, bj));
        Message m2 = DiscordApiClient::ParseMessageJson(bj);
        assert(m2.content == "BoosterName just boosted the server 2 times!");

        const std::string m_gif_json = R"({
            "id": "99003", "channel_id": "88001", "type": 0,
            "author": {"id": "7001", "username": "quackafour"},
            "content": "https://tenor.com/view/cat-gif-123",
            "timestamp": "2026-12-20T17:42:00.000000+00:00",
            "embeds": [{
                "type": "gifv",
                "url": "https://tenor.com/view/cat-gif-123",
                "thumbnail": {"proxy_url": "https://media.discordapp.net/cat.png", "width": 320, "height": 280}
            }]
        })";
        Json gj;
        assert(Json::Parse(m_gif_json, gj));
        Message m3 = DiscordApiClient::ParseMessageJson(gj);
        assert(m3.content.empty()); // Redundant raw GIF URL hidden!
        assert(m3.embeds.size() == 1);
        assert(m3.embeds[0].is_media_only && m3.embeds[0].is_gifv);
        assert(m3.embeds[0].image_url == "https://media.discordapp.net/cat.png");
    }

    std::cout << "PASS: settings_proto_test (protobuf, guild order, avatars, channel sort, member list, customization, messages)\n";
    return 0;
}

// Full 2026 Discord User Settings Modal renderer (all 21 real tabs, dynamic API & protobuf data,
// layout-derived anchor scroll-spy, interactive switches/sliders/radios/dropdowns, searchable sidebar).
#include "ui_renderer.hpp"

#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace discord {

namespace {

static bool PtInRectF(D2D1_RECT_F r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

static std::string InitialsOf(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::toupper(c)));
            if (out.size() == 2) break;
        }
    }
    return out.empty() ? "?" : out;
}

static std::string MaskEmail(const std::string& email) {
    if (email.empty()) return "Not linked";
    auto at = email.find('@');
    if (at == std::string::npos) return "************";
    return std::string((std::max)(size_t(8), at), '*') + email.substr(at);
}

static std::string MaskPhone(const std::string& phone) {
    if (phone.empty()) return "Not added";
    if (phone.size() <= 4) return "****";
    return std::string(phone.size() - 4, '*') + phone.substr(phone.size() - 4);
}

static std::string ToLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

static std::string GetSystemTimezoneLabel() {
    TIME_ZONE_INFORMATION tzi{};
    DWORD res = GetTimeZoneInformation(&tzi);
    int bias = static_cast<int>(tzi.Bias);
    if (res == TIME_ZONE_ID_DAYLIGHT) bias += static_cast<int>(tzi.DaylightBias);
    int utc_min = -bias;
    char sign = utc_min >= 0 ? '+' : '-';
    int abs_m = std::abs(utc_min);
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "UTC%c%02d:%02d", sign, abs_m / 60, abs_m % 60);
    return buf;
}

struct SettingsNavDef {
    const char* label;
    int tab_id;
    bool is_sub;
    bool has_new;
    bool is_section;
    int icon; // 1=person,2=shield,3=envelope,4=bell,5=nitro,6=boost,7=gift,8=mic,9=palette,10=kb,11=globe,12=gear,13=gamepad,14=link
};

static const SettingsNavDef kSettingsNavItems[] = {
    // Top group (Account & Safety)
    {"Account", static_cast<int>(SettingsTabId::Account), false, false, false, 1},
    {"Account Info", static_cast<int>(SettingsTabId::Account), true, false, false, 0},
    {"Password & Security", static_cast<int>(SettingsTabId::Account), true, false, false, 0},
    {"Account Status", static_cast<int>(SettingsTabId::Account), true, true, false, 0},
    {"Family Center", static_cast<int>(SettingsTabId::Account), true, false, false, 0},

    {"Data & Privacy", static_cast<int>(SettingsTabId::DataPrivacy), false, false, false, 2},
    {"How We Use Your Data", static_cast<int>(SettingsTabId::DataPrivacy), true, false, false, 0},
    {"Profile Privacy", static_cast<int>(SettingsTabId::DataPrivacy), true, false, false, 0},
    {"Request Data", static_cast<int>(SettingsTabId::DataPrivacy), true, false, false, 0},

    {"Messaging Permissions", static_cast<int>(SettingsTabId::MessagingPermissions), false, false, false, 3},
    {"Direct Messages", static_cast<int>(SettingsTabId::MessagingPermissions), true, false, false, 0},
    {"Message Requests", static_cast<int>(SettingsTabId::MessagingPermissions), true, false, false, 0},
    {"Spam & Content Filters", static_cast<int>(SettingsTabId::MessagingPermissions), true, false, false, 0},
    {"Friend Requests", static_cast<int>(SettingsTabId::MessagingPermissions), true, false, false, 0},

    {"Notifications", static_cast<int>(SettingsTabId::Notifications), false, false, false, 4},
    {"Desktop & Push", static_cast<int>(SettingsTabId::Notifications), true, false, false, 0},
    {"Sounds", static_cast<int>(SettingsTabId::Notifications), true, false, false, 0},
    {"Unread Badges", static_cast<int>(SettingsTabId::Notifications), true, false, false, 0},

    {"Connections", static_cast<int>(SettingsTabId::Connections), false, false, false, 14},
    {"Authorized Apps", static_cast<int>(SettingsTabId::AuthorizedApps), false, false, false, 2},

    // Billing group
    {"Billing", -1, false, false, true, 0},
    {"Nitro", static_cast<int>(SettingsTabId::Nitro), false, false, false, 5},
    {"Server Boost", static_cast<int>(SettingsTabId::ServerBoost), false, false, false, 6},
    {"Subscriptions", static_cast<int>(SettingsTabId::Subscriptions), false, false, false, 5},
    {"Gift Inventory", static_cast<int>(SettingsTabId::GiftInventory), false, false, false, 7},
    {"Billing", static_cast<int>(SettingsTabId::Billing), false, false, false, 7},

    // Experience group
    {"Experience", -1, false, false, true, 0},
    {"Voice & Video", static_cast<int>(SettingsTabId::VoiceVideo), false, false, false, 8},
    {"Voice", static_cast<int>(SettingsTabId::VoiceVideo), true, false, false, 0},
    {"Voice Processing", static_cast<int>(SettingsTabId::VoiceVideo), true, false, false, 0},
    {"Soundboard", static_cast<int>(SettingsTabId::VoiceVideo), true, false, false, 0},
    {"Video", static_cast<int>(SettingsTabId::VoiceVideo), true, false, false, 0},

    {"Appearance", static_cast<int>(SettingsTabId::Appearance), false, false, false, 9},
    {"Theme", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"App Icon", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"Messages", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"Chat Box", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"Typing Indicator", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"Search", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},
    {"Streamer Mode", static_cast<int>(SettingsTabId::Appearance), true, false, false, 0},

    {"Accessibility", static_cast<int>(SettingsTabId::Accessibility), false, false, false, 1},
    {"Appearance & Contrast", static_cast<int>(SettingsTabId::Accessibility), true, false, false, 0},
    {"Motion & Media", static_cast<int>(SettingsTabId::Accessibility), true, false, false, 0},
    {"Text-to-Speech", static_cast<int>(SettingsTabId::Accessibility), true, false, false, 0},

    {"System", static_cast<int>(SettingsTabId::System), false, false, false, 12},
    {"Windows Settings", static_cast<int>(SettingsTabId::System), true, false, false, 0},
    {"Performance & Advanced", static_cast<int>(SettingsTabId::System), true, false, false, 0},

    {"Keybinds", static_cast<int>(SettingsTabId::Keybinds), false, false, false, 10},
    {"Language & Time", static_cast<int>(SettingsTabId::LanguageTime), false, false, false, 11},

    // Games & Activity group
    {"Games & Activity", -1, false, false, true, 0},
    {"Activity Privacy", static_cast<int>(SettingsTabId::ActivityPrivacy), false, false, false, 13},
    {"Registered Games", static_cast<int>(SettingsTabId::RegisteredGames), false, false, false, 13},
    {"Game Overlay", static_cast<int>(SettingsTabId::GameOverlay), false, false, false, 13},
};

static const char* TabHeaderTitle(int tab) {
    switch (static_cast<SettingsTabId>(tab)) {
        case SettingsTabId::Profiles:             return "Profiles";
        case SettingsTabId::Account:              return "Account";
        case SettingsTabId::DataPrivacy:          return "Data & Privacy";
        case SettingsTabId::MessagingPermissions: return "Messaging Permissions";
        case SettingsTabId::Notifications:        return "Notifications";
        case SettingsTabId::Connections:          return "Connections";
        case SettingsTabId::AuthorizedApps:       return "Authorized Apps";
        case SettingsTabId::Nitro:                return "Nitro";
        case SettingsTabId::ServerBoost:          return "Server Boost";
        case SettingsTabId::Subscriptions:        return "Subscriptions";
        case SettingsTabId::GiftInventory:        return "Gift Inventory";
        case SettingsTabId::Billing:              return "Billing";
        case SettingsTabId::VoiceVideo:           return "Voice & Video";
        case SettingsTabId::Appearance:           return "Appearance";
        case SettingsTabId::Accessibility:        return "Accessibility";
        case SettingsTabId::System:               return "System";
        case SettingsTabId::Keybinds:             return "Keybinds";
        case SettingsTabId::LanguageTime:         return "Language & Time";
        case SettingsTabId::ActivityPrivacy:      return "Activity Privacy";
        case SettingsTabId::RegisteredGames:      return "Registered Games";
        case SettingsTabId::GameOverlay:          return "Game Overlay";
        default:                                  return "Settings";
    }
}

struct PendingDropdown {
    std::string id;
    D2D1_RECT_F anchor{};
    std::vector<std::string> options;
    int selected_idx = 0;
    std::string action;
};

} // namespace

void DiscordUiRenderer::RenderSettingsModal(AppState& state, const ThemePalette& p, float w, float h, float mx, float my) {
    // Dimmed modal backdrop (click-through blocker)
    brush_->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.72f));
    rt_->FillRectangle(D2D1::RectF(0, kTitleBarH, w, h), brush_.Get());
    AddHit(D2D1::RectF(0, kTitleBarH, w, h), "noop");

    float mw = (std::min)(1080.0f, w - 64.0f);
    float mh = (std::min)(720.0f, h - kTitleBarH - 40.0f);
    float mx0 = (w - mw) * 0.5f;
    float my0 = kTitleBarH + (h - kTitleBarH - mh) * 0.5f;
    float mx1 = mx0 + mw;
    float my1 = my0 + mh;

    FillRoundRect(D2D1::RectF(mx0, my0, mx1, my1), 10.0f, p.chat_bg);
    DrawRoundRect(D2D1::RectF(mx0, my0, mx1, my1), 10.0f, p.border, 1.0f);

    float nav_w = 244.0f;
    float nav_x0 = mx0;
    float nav_x1 = mx0 + nav_w;
    FillRoundRect(D2D1::RectF(nav_x0 + 1.0f, my0 + 1.0f, nav_x1, my1 - 1.0f), 10.0f, p.chrome_bg);
    brush_->SetColor(p.chrome_bg);
    rt_->FillRectangle(D2D1::RectF(nav_x1 - 12.0f, my0 + 1.0f, nav_x1, my1 - 1.0f), brush_.Get());
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(nav_x1 - 1.0f, my0, nav_x1, my1), brush_.Get());

    // =====================================================================
    // LEFT SIDEBAR HEADER: Profile + Search
    // =====================================================================
    float ny = my0 + 14.0f;
    D2D1_RECT_F prof_rc = D2D1::RectF(nav_x0 + 10.0f, ny, nav_x1 - 10.0f, ny + 44.0f);
    bool prof_active = (state.settings_tab == static_cast<int>(SettingsTabId::Profiles));
    if (prof_active || PtInRectF(prof_rc, mx, my)) {
        FillRoundRect(prof_rc, 6.0f, prof_active ? p.active_bg : p.hover_bg);
    }
    DrawAvatar(nav_x0 + 36.0f, ny + 22.0f, 18.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
               state.me.AvatarCdnPath(), false, state.me.status, prof_active ? p.active_bg : p.chrome_bg);
    DrawTextSimple(state.me.username.empty() ? state.me.display_name : state.me.username,
                   D2D1::RectF(nav_x0 + 62.0f, ny + 4.0f, nav_x1 - 14.0f, ny + 22.0f), fmt_body_nowrap_.Get(), p.text_primary);
    DrawTextSimple("Edit Profiles", D2D1::RectF(nav_x0 + 62.0f, ny + 22.0f, nav_x0 + 134.0f, ny + 38.0f), fmt_small_nowrap_.Get(), p.text_muted);
    brush_->SetColor(p.text_muted);
    rt_->DrawLine(D2D1::Point2F(nav_x0 + 137.0f, ny + 33.0f), D2D1::Point2F(nav_x0 + 143.0f, ny + 27.0f), brush_.Get(), 1.3f);
    AddHit(prof_rc, "settings_tab", std::to_string(static_cast<int>(SettingsTabId::Profiles)));
    ny += 52.0f;

    // Search box
    D2D1_RECT_F sbox = D2D1::RectF(nav_x0 + 14.0f, ny, nav_x1 - 14.0f, ny + 34.0f);
    FillRoundRect(sbox, 6.0f, p.chat_bg);
    DrawRoundRect(sbox, 6.0f, state.settings_search_focused ? p.blurple : p.border, 1.0f);
    DrawSearchIcon(sbox.left + 16.0f, (sbox.top + sbox.bottom) * 0.5f, p.text_muted);
    if (!state.settings_search.empty()) {
        D2D1_RECT_F sclr = D2D1::RectF(sbox.right - 28.0f, sbox.top + 3.0f, sbox.right - 4.0f, sbox.bottom - 3.0f);
        DrawTextSimple("X", sclr, fmt_center_bold_.Get(), PtInRectF(sclr, mx, my) ? p.text_primary : p.text_muted);
        AddHit(sclr, "clear_settings_search");
    }
    DrawTextSimple(state.settings_search.empty() ? "Search" : state.settings_search,
                   D2D1::RectF(sbox.left + 32.0f, sbox.top, sbox.right - 30.0f, sbox.bottom),
                   fmt_small_nowrap_.Get(), state.settings_search.empty() ? p.text_muted : p.text_primary);
    AddHit(D2D1::RectF(sbox.left, sbox.top, sbox.right - (state.settings_search.empty() ? 0.0f : 30.0f), sbox.bottom), "focus_settings_search");
    ny += 44.0f;

    // =====================================================================
    // LEFT SIDEBAR SCROLLABLE NAVIGATION LIST (All 21 Tabs + Sub-Anchors)
    // =====================================================================
    float nav_list_top = ny;
    float nav_list_bottom = my1 - 68.0f;
    float nav_avail_h = (std::max)(40.0f, nav_list_bottom - nav_list_top);

    std::string sq = ToLowerStr(state.settings_search);

    // Pre-check which tabs have a matching parent or sub-anchor when searching
    std::map<int, bool> tab_matched_parent;
    if (!sq.empty()) {
        for (const auto& it : kSettingsNavItems) {
            if (!it.is_section && !it.is_sub) {
                if (ToLowerStr(it.label).find(sq) != std::string::npos) {
                    tab_matched_parent[it.tab_id] = true;
                }
            }
        }
    }

    rt_->PushAxisAlignedClip(D2D1::RectF(nav_x0, nav_list_top, nav_x1 - 1.0f, nav_list_bottom), D2D1_ANTIALIAS_MODE_ALIASED);
    float y = nav_list_top + 2.0f - state.settings_nav_scroll;
    float y_start = y;
    int matched_items = 0;

    for (const auto& it : kSettingsNavItems) {
        if (it.is_section) {
            if (!sq.empty()) continue;
            y += 6.0f;
            brush_->SetColor(p.border);
            rt_->FillRectangle(D2D1::RectF(nav_x0 + 16.0f, y, nav_x1 - 16.0f, y + 1.0f), brush_.Get());
            y += 8.0f;
            if (y + 18.0f > nav_list_top && y < nav_list_bottom) {
                DrawTextSimple(it.label, D2D1::RectF(nav_x0 + 18.0f, y, nav_x1 - 16.0f, y + 18.0f), fmt_category_.Get(), p.text_muted);
            }
            y += 22.0f;
            continue;
        }

        bool show_item = false;
        if (sq.empty()) {
            show_item = (!it.is_sub) || (state.settings_tab == it.tab_id);
        } else {
            bool lbl_hit = (ToLowerStr(it.label).find(sq) != std::string::npos);
            // If searching and the parent tab is active & matched, expand its anchors too (real Discord parity!)
            bool expanded_under_matched_active = (it.is_sub && state.settings_tab == it.tab_id && tab_matched_parent[it.tab_id]);
            show_item = lbl_hit || expanded_under_matched_active;
        }
        if (!show_item) continue;
        matched_items++;

        D2D1_RECT_F tr = D2D1::RectF(nav_x0 + 10.0f, y, nav_x1 - 12.0f, y + 29.0f);
        if (tr.bottom > nav_list_top && tr.top < nav_list_bottom) {
            bool active = (!it.is_sub && state.settings_tab == it.tab_id);
            bool hover = PtInRectF(tr, mx, my) && my >= nav_list_top && my <= nav_list_bottom;
            if (active || hover) FillRoundRect(tr, 6.0f, active ? p.active_bg : p.hover_bg);

            D2D1_COLOR_F ic = active ? p.text_primary : p.text_secondary;
            if (it.is_sub) {
                bool sub_active = (state.settings_tab == it.tab_id && state.settings_active_anchor == it.label);
                brush_->SetColor(sub_active ? p.text_primary : p.border);
                rt_->FillRectangle(D2D1::RectF(nav_x0 + 25.0f, y + 3.0f, nav_x0 + 26.5f, y + 26.0f), brush_.Get());
                DrawTextSimple(it.label, D2D1::RectF(nav_x0 + 36.0f, y, nav_x1 - (it.has_new ? 58.0f : 16.0f), y + 29.0f),
                               fmt_small_nowrap_.Get(), sub_active ? p.text_primary : p.text_muted);
            } else {
                float ix = nav_x0 + 26.0f, iy = y + 14.5f;
                switch (it.icon) {
                    case 1:  DrawPersonIcon(ix, iy, ic); break;
                    case 2:  DrawShieldIcon(ix, iy, ic); break;
                    case 3:  DrawEnvelopeIcon(ix, iy, ic); break;
                    case 4:  DrawBellIcon(ix, iy, ic); break;
                    case 5:  DrawNitroIcon(ix, iy, ic); break;
                    case 6:  DrawQuestIcon(ix, iy, ic); break;
                    case 7:  DrawGiftIcon(ix, iy, ic); break;
                    case 8:  DrawMicIcon(ix, iy, false, ic, p.red); break;
                    case 9:  DrawPaletteIcon(ix, iy, ic); break;
                    case 10: DrawKeyboardIcon(ix, iy, ic); break;
                    case 11: DrawGlobeIcon(ix, iy, ic); break;
                    case 12: DrawGearIcon(ix, iy, ic); break;
                    case 13: DrawGamepadIcon(ix, iy, ic); break;
                    case 14: DrawGlobeIcon(ix, iy, ic); break;
                    default: break;
                }
                DrawTextSimple(it.label, D2D1::RectF(nav_x0 + 42.0f, y, nav_x1 - 16.0f, y + 29.0f),
                               fmt_body_nowrap_.Get(), ic);
            }
            if (it.has_new) {
                D2D1_RECT_F nb = D2D1::RectF(nav_x1 - 52.0f, y + 6.5f, nav_x1 - 18.0f, y + 22.5f);
                FillRoundRect(nb, 8.0f, p.blurple);
                DrawTextSimple("NEW", nb, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            }
            if (it.is_sub) {
                AddHit(tr, "settings_anchor", std::to_string(it.tab_id), it.label);
            } else {
                AddHit(tr, "settings_tab", std::to_string(it.tab_id));
            }
        }
        y += 30.0f;
    }

    if (!sq.empty() && matched_items == 0) {
        DrawTextSimple("No search results found", D2D1::RectF(nav_x0 + 14.0f, y + 20.0f, nav_x1 - 14.0f, y + 42.0f), fmt_center_bold_.Get(), p.text_primary);
        DrawTextSimple("We tried, but came up empty", D2D1::RectF(nav_x0 + 14.0f, y + 44.0f, nav_x1 - 14.0f, y + 66.0f), fmt_center_.Get(), p.text_muted);
    }

    float nav_content_h = (y - y_start) + 12.0f;
    state.settings_nav_max_scroll = (std::max)(0.0f, nav_content_h - nav_avail_h);
    if (state.settings_nav_scroll > state.settings_nav_max_scroll) state.settings_nav_scroll = state.settings_nav_max_scroll;
    rt_->PopAxisAlignedClip();

    // Slim scrollbar indicator on left sidebar
    if (state.settings_nav_max_scroll > 1.0f) {
        float thumb_h = (std::max)(24.0f, nav_avail_h * (nav_avail_h / nav_content_h));
        float ratio = state.settings_nav_scroll / state.settings_nav_max_scroll;
        float ty = nav_list_top + ratio * (nav_avail_h - thumb_h);
        FillRoundRect(D2D1::RectF(nav_x1 - 5.5f, ty, nav_x1 - 2.5f, ty + thumb_h), 1.5f, ColorFromHex(0x3F4147));
    }

    // Bottom Pinned Footer: Log Out + Client version
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(nav_x0 + 12.0f, my1 - 66.0f, nav_x1 - 12.0f, my1 - 65.0f), brush_.Get());
    D2D1_RECT_F lo = D2D1::RectF(nav_x0 + 10.0f, my1 - 60.0f, nav_x1 - 12.0f, my1 - 28.0f);
    if (PtInRectF(lo, mx, my)) FillRoundRect(lo, 6.0f, p.hover_bg);
    DrawTextSimple("Log Out", D2D1::RectF(lo.left + 12.0f, lo.top, lo.right - 8.0f, lo.bottom), fmt_body_nowrap_.Get(), p.red);
    AddHit(lo, "logout");
    DrawTextSimple("Native C++ 1.0 • Direct2D • x64", D2D1::RectF(nav_x0 + 22.0f, my1 - 24.0f, nav_x1 - 12.0f, my1 - 6.0f),
                   fmt_small_nowrap_.Get(), p.text_muted);

    // =====================================================================
    // RIGHT PANE TOP HEADER BAR + CLOSE (X)
    // =====================================================================
    D2D1_RECT_F rhdr = D2D1::RectF(nav_x1, my0, mx1, my0 + 48.0f);
    std::string pane_title = TabHeaderTitle(state.settings_tab);
    if (state.settings_tab == static_cast<int>(SettingsTabId::Account) && state.settings_subview == "devices") {
        pane_title = "Devices";
    }
    DrawTextSimple(pane_title, D2D1::RectF(nav_x1 + 32.0f, rhdr.top, mx1 - 80.0f, rhdr.bottom), fmt_header_.Get(), p.text_primary);
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(nav_x1, rhdr.bottom - 1.0f, mx1, rhdr.bottom), brush_.Get());

    D2D1_RECT_F xbtn = D2D1::RectF(mx1 - 46.0f, rhdr.top + 8.0f, mx1 - 14.0f, rhdr.bottom - 8.0f);
    if (PtInRectF(xbtn, mx, my)) FillRoundRect(xbtn, 6.0f, p.hover_bg);
    brush_->SetColor(p.text_secondary);
    rt_->DrawLine(D2D1::Point2F(xbtn.left + 10, xbtn.top + 10), D2D1::Point2F(xbtn.right - 10, xbtn.bottom - 10), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(xbtn.right - 10, xbtn.top + 10), D2D1::Point2F(xbtn.left + 10, xbtn.bottom - 10), brush_.Get(), 1.6f);
    AddHit(xbtn, "close_modals");

    // =====================================================================
    // RIGHT PANE SCROLLABLE CONTENT + REUSABLE 2026 WIDGET HELPERS
    // =====================================================================
    float cx = nav_x1 + 40.0f;
    float cw = (std::min)(720.0f, mx1 - cx - 40.0f);
    float content_top = rhdr.bottom + 24.0f;
    float view_h = my1 - rhdr.bottom;
    float cy = content_top - state.settings_scroll_offset;

    state.settings_anchor_offsets.clear();
    state.settings_ordered_anchors.clear();
    PendingDropdown open_dd{};
    bool has_open_dd = false;

    rt_->PushAxisAlignedClip(D2D1::RectF(nav_x1, rhdr.bottom, mx1, my1), D2D1_ANTIALIAS_MODE_ALIASED);

    auto inView = [&](float top, float bottom) {
        return bottom > rhdr.bottom - 8.0f && top < my1 + 8.0f;
    };

    auto sectionHeader = [&](const std::string& title) {
        float logical_y = (cy - content_top) + state.settings_scroll_offset;
        state.settings_anchor_offsets[title] = (std::max)(0.0f, logical_y);
        state.settings_ordered_anchors.push_back({title, (std::max)(0.0f, logical_y)});
        if (inView(cy, cy + 30.0f)) {
            DrawTextSimple(title, D2D1::RectF(cx, cy, cx + cw, cy + 28.0f), fmt_section_.Get(), p.text_primary);
        }
        cy += 38.0f;
    };

    auto divider = [&]() {
        cy += 8.0f;
        if (inView(cy, cy + 2.0f)) {
            brush_->SetColor(p.border);
            rt_->FillRectangle(D2D1::RectF(cx, cy, cx + cw, cy + 1.0f), brush_.Get());
        }
        cy += 22.0f;
    };

    auto drawButton = [&](D2D1_RECT_F br, const std::string& txt, const std::string& act, const std::string& p1 = "",
                          bool primary = false, bool danger = false) {
        if (!inView(br.top, br.bottom)) return;
        bool hvr = PtInRectF(br, mx, my) && my >= rhdr.bottom && my <= my1;
        D2D1_COLOR_F bg = danger ? (hvr ? ColorFromHex(0xC02D31) : p.red)
                        : (primary ? (hvr ? ColorFromHex(0x4752C4) : p.blurple)
                        : (hvr ? p.active_bg : p.input_bg));
        FillRoundRect(br, 6.0f, bg);
        if (!primary && !danger) DrawRoundRect(br, 6.0f, p.border, 1.0f);
        DrawTextSimple(txt, br, fmt_center_bold_.Get(), (primary || danger) ? D2D1::ColorF(D2D1::ColorF::White) : p.text_primary);
        if (!act.empty()) AddHit(br, act, p1);
    };

    auto drawToggleRow = [&](const std::string& label, const std::string& desc, bool on, const std::string& key) {
        float row_h = desc.empty() ? 38.0f : 56.0f;
        if (inView(cy, cy + row_h)) {
            DrawTextSimple(label, D2D1::RectF(cx, cy, cx + cw - 58.0f, cy + 22.0f), fmt_body_nowrap_.Get(), p.text_primary);
            if (!desc.empty()) {
                DrawTextSimple(desc, D2D1::RectF(cx, cy + 22.0f, cx + cw - 58.0f, cy + 50.0f), fmt_small_.Get(), p.text_muted);
            }
            D2D1_RECT_F sw = D2D1::RectF(cx + cw - 42.0f, cy + 3.0f, cx + cw, cy + 25.0f);
            FillRoundRect(sw, 11.0f, on ? p.green : ColorFromHex(0x72767D));
            float kx = on ? (sw.right - 11.0f) : (sw.left + 11.0f);
            float ky = (sw.top + sw.bottom) * 0.5f;
            brush_->SetColor(D2D1::ColorF(D2D1::ColorF::White));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, ky), 8.5f, 8.5f), brush_.Get());
            if (on) {
                brush_->SetColor(p.green);
                rt_->DrawLine(D2D1::Point2F(kx - 3.2f, ky + 0.2f), D2D1::Point2F(kx - 0.8f, ky + 2.8f), brush_.Get(), 1.5f);
                rt_->DrawLine(D2D1::Point2F(kx - 0.8f, ky + 2.8f), D2D1::Point2F(kx + 3.6f, ky - 2.6f), brush_.Get(), 1.5f);
            } else {
                brush_->SetColor(ColorFromHex(0x72767D));
                rt_->DrawLine(D2D1::Point2F(kx - 2.6f, ky - 2.6f), D2D1::Point2F(kx + 2.6f, ky + 2.6f), brush_.Get(), 1.4f);
                rt_->DrawLine(D2D1::Point2F(kx + 2.6f, ky - 2.6f), D2D1::Point2F(kx - 2.6f, ky + 2.6f), brush_.Get(), 1.4f);
            }
            AddHit(D2D1::RectF(cx, cy, cx + cw, cy + row_h - 4.0f), "settings_toggle", key);
        }
        cy += row_h + 6.0f;
    };

    auto drawSliderRow = [&](const std::string& label, const std::string& val_text, float t01,
                             const std::string& key, int steps = 20) {
        t01 = (std::max)(0.0f, (std::min)(1.0f, t01));
        if (inView(cy, cy + 56.0f)) {
            DrawTextSimple(label, D2D1::RectF(cx, cy, cx + cw - 90.0f, cy + 20.0f), fmt_body_nowrap_.Get(), p.text_primary);
            DrawTextSimple(val_text, D2D1::RectF(cx + cw - 90.0f, cy, cx + cw, cy + 20.0f), fmt_right_.Get(), p.text_secondary);
            float ty = cy + 34.0f;
            D2D1_RECT_F track = D2D1::RectF(cx, ty - 3.0f, cx + cw, ty + 3.0f);
            FillRoundRect(track, 3.0f, p.active_bg);
            float fill_x = cx + cw * t01;
            if (fill_x > cx + 2.0f) FillRoundRect(D2D1::RectF(cx, ty - 3.0f, fill_x, ty + 3.0f), 3.0f, p.blurple);
            brush_->SetColor(D2D1::ColorF(D2D1::ColorF::White));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fill_x, ty), 7.5f, 7.5f), brush_.Get());
            // Granular clickable segments along slider track
            float seg_w = cw / static_cast<float>(steps + 1);
            for (int s = 0; s <= steps; ++s) {
                float sx0 = cx + s * seg_w;
                float pct = static_cast<float>(s) / static_cast<float>(steps);
                AddHit(D2D1::RectF(sx0, ty - 12.0f, sx0 + seg_w, ty + 12.0f), "settings_slider", key, std::to_string(pct));
            }
        }
        cy += 58.0f;
    };

    auto drawRadioCard = [&](const std::string& title, const std::string& desc, bool selected,
                             const std::string& key, int val) {
        float rh = desc.empty() ? 42.0f : 56.0f;
        D2D1_RECT_F rc = D2D1::RectF(cx, cy, cx + cw, cy + rh);
        if (inView(rc.top, rc.bottom)) {
            bool hvr = PtInRectF(rc, mx, my) && my >= rhdr.bottom && my <= my1;
            FillRoundRect(rc, 6.0f, selected ? p.active_bg : (hvr ? p.hover_bg : p.input_bg));
            DrawRoundRect(rc, 6.0f, selected ? p.blurple : p.border, selected ? 1.5f : 1.0f);
            float rx = rc.left + 20.0f, ry = (rc.top + rc.bottom) * 0.5f;
            brush_->SetColor(selected ? p.blurple : p.text_muted);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(rx, ry), 8.0f, 8.0f), brush_.Get(), 1.6f);
            if (selected) {
                brush_->SetColor(D2D1::ColorF(D2D1::ColorF::White));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(rx, ry), 4.0f, 4.0f), brush_.Get());
            }
            if (desc.empty()) {
                DrawTextSimple(title, D2D1::RectF(rc.left + 40.0f, rc.top, rc.right - 14.0f, rc.bottom), fmt_body_nowrap_.Get(), p.text_primary);
            } else {
                DrawTextSimple(title, D2D1::RectF(rc.left + 40.0f, rc.top + 8.0f, rc.right - 14.0f, rc.top + 28.0f), fmt_body_bold_.Get(), p.text_primary);
                DrawTextSimple(desc, D2D1::RectF(rc.left + 40.0f, rc.top + 28.0f, rc.right - 14.0f, rc.bottom - 6.0f), fmt_small_nowrap_.Get(), p.text_muted);
            }
            AddHit(rc, "settings_int", key, std::to_string(val));
        }
        cy += rh + 8.0f;
    };

    auto drawDropdownRow = [&](const std::string& label, const std::string& dd_id,
                               const std::vector<std::string>& opts, int sel_idx, const std::string& action_key) {
        if (!label.empty()) {
            if (inView(cy, cy + 20.0f)) {
                DrawTextSimple(label, D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
            }
            cy += 22.0f;
        }
        D2D1_RECT_F dr = D2D1::RectF(cx, cy, cx + cw, cy + 38.0f);
        if (inView(dr.top, dr.bottom)) {
            bool is_open = (state.settings_open_dropdown == dd_id);
            FillRoundRect(dr, 6.0f, p.chrome_bg);
            DrawRoundRect(dr, 6.0f, is_open ? p.blurple : p.border, is_open ? 1.4f : 1.0f);
            std::string cur = (sel_idx >= 0 && sel_idx < static_cast<int>(opts.size())) ? opts[sel_idx] : "Default";
            DrawTextSimple(cur, D2D1::RectF(dr.left + 12.0f, dr.top, dr.right - 34.0f, dr.bottom), fmt_body_nowrap_.Get(), p.text_primary);
            brush_->SetColor(p.text_secondary);
            float ax = dr.right - 18.0f, ay = (dr.top + dr.bottom) * 0.5f;
            rt_->DrawLine(D2D1::Point2F(ax - 4.0f, ay - 2.0f), D2D1::Point2F(ax, ay + 2.5f), brush_.Get(), 1.5f);
            rt_->DrawLine(D2D1::Point2F(ax, ay + 2.5f), D2D1::Point2F(ax + 4.0f, ay - 2.0f), brush_.Get(), 1.5f);
            AddHit(dr, "settings_toggle_dd", dd_id);
            if (is_open) {
                open_dd = {dd_id, dr, opts, sel_idx, action_key};
                has_open_dd = true;
            }
        }
        cy += 48.0f;
    };

    auto drawInfoBanner = [&](const std::string& text, uint32_t bg_hex, uint32_t border_hex, uint32_t badge_hex, const char* sym) {
        float bh = (std::max)(48.0f, MeasureTextHeight(text, cw - 60.0f, fmt_small_.Get()) + 22.0f);
        D2D1_RECT_F box = D2D1::RectF(cx, cy, cx + cw, cy + bh);
        if (inView(box.top, box.bottom)) {
            FillRoundRect(box, 8.0f, ColorFromHex(bg_hex));
            DrawRoundRect(box, 8.0f, ColorFromHex(border_hex), 1.2f);
            brush_->SetColor(ColorFromHex(badge_hex));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(box.left + 22.0f, (box.top + box.bottom) * 0.5f), 9.0f, 9.0f), brush_.Get());
            DrawTextSimple(sym, D2D1::RectF(box.left + 13.0f, box.top, box.left + 31.0f, box.bottom), fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            DrawTextSimple(text, D2D1::RectF(box.left + 42.0f, box.top + 10.0f, box.right - 14.0f, box.bottom - 8.0f), fmt_small_.Get(), p.text_primary);
        }
        cy += bh + 16.0f;
    };

    // Transient status toast if any local Settings action was triggered
    if (!state.settings_status_toast.empty()) {
        drawInfoBanner(state.settings_status_toast, 0x1D2D22, 0x23A55A, 0x23A55A, "✓");
    }

    // Streamer mode active banner on Account/Privacy tabs
    if (state.settings.streamer_mode && state.settings.streamer_hide_personal &&
        (state.settings_tab == static_cast<int>(SettingsTabId::Account) ||
         state.settings_tab == static_cast<int>(SettingsTabId::DataPrivacy))) {
        drawInfoBanner("Streamer Mode is enabled — personal info, invite links, and alerts are hidden.", 0x2B1F4E, 0x5865F2, 0x5865F2, "!");
    }

    // =====================================================================
    // RENDER ACTIVE TAB CONTENT (ALL 21 TABS!)
    // =====================================================================
    const auto tab = static_cast<SettingsTabId>(state.settings_tab);

    if (tab == SettingsTabId::Profiles) {
        sectionHeader("User Profile");
        // Live Profile Preview Card
        D2D1_RECT_F card = D2D1::RectF(cx, cy, cx + 360.0f, cy + 226.0f);
        if (inView(card.top, card.bottom)) {
            FillRoundRect(card, 10.0f, p.chrome_bg);
            DrawRoundRect(card, 10.0f, p.border, 1.0f);
            FillRoundRect(D2D1::RectF(card.left + 1.0f, card.top + 1.0f, card.right - 1.0f, card.top + 72.0f), 10.0f,
                          ColorFromHex(state.settings.profile_banner_color));
            DrawAvatar(card.left + 52.0f, card.top + 72.0f, 34.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
                       state.me.AvatarCdnPath(), true, state.me.status, p.chrome_bg);
            DrawTextSimple(state.me.display_name.empty() ? state.me.username : state.me.display_name,
                           D2D1::RectF(card.left + 18.0f, card.top + 114.0f, card.right - 18.0f, card.top + 138.0f), fmt_header_.Get(), p.text_primary);
            DrawTextSimple(state.me.username + (state.settings.profile_pronouns.empty() ? "" : (" • " + state.settings.profile_pronouns)),
                           D2D1::RectF(card.left + 18.0f, card.top + 138.0f, card.right - 18.0f, card.top + 156.0f), fmt_small_nowrap_.Get(), p.text_muted);
            std::string bio_txt = !state.settings.profile_bio.empty() ? state.settings.profile_bio
                                : (!state.me.bio.empty() ? state.me.bio : "No bio set yet.");
            DrawTextSimple(bio_txt, D2D1::RectF(card.left + 18.0f, card.top + 166.0f, card.right - 18.0f, card.bottom - 12.0f),
                           fmt_small_.Get(), p.text_secondary);
        }
        cy += 244.0f;

        if (inView(cy, cy + 20.0f)) {
            DrawTextSimple("BANNER COLOR", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        }
        cy += 26.0f;
        const uint32_t banner_cols[] = {0x5865F2, 0x23A55A, 0xEB459E, 0xF0B232, 0xED4245, 0x1ABC9C, 0x9B59B6, 0x2B2D31};
        if (inView(cy, cy + 44.0f)) {
            for (int i = 0; i < 8; ++i) {
                D2D1_RECT_F sw = D2D1::RectF(cx + i * 48.0f, cy, cx + i * 48.0f + 38.0f, cy + 38.0f);
                FillRoundRect(sw, 8.0f, ColorFromHex(banner_cols[i]));
                if (state.settings.profile_banner_color == banner_cols[i]) DrawRoundRect(sw, 8.0f, p.text_primary, 2.2f);
                AddHit(sw, "settings_int", "profile_banner_color", std::to_string(banner_cols[i]));
            }
        }
        cy += 58.0f;
        divider();
        sectionHeader("Profile Identity");
        auto kvRow = [&](const char* k, const std::string& v) {
            if (inView(cy, cy + 34.0f)) {
                DrawTextSimple(k, D2D1::RectF(cx, cy, cx + 220.0f, cy + 28.0f), fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(v.empty() ? "Not set" : v, D2D1::RectF(cx + 220.0f, cy, cx + cw, cy + 28.0f), fmt_right_.Get(), p.text_secondary);
            }
            cy += 36.0f;
        };
        kvRow("Display Name", state.me.display_name);
        kvRow("Username", state.me.username);
        kvRow("User ID", state.me.id);
        kvRow("Nitro Tier", state.me.premium_type == 2 ? "Nitro" : (state.me.premium_type == 3 ? "Nitro Basic" : (state.me.premium_type == 1 ? "Nitro Classic" : "None")));

    } else if (tab == SettingsTabId::Account) {
        if (state.settings_subview == "devices") {
            drawButton(D2D1::RectF(cx, cy, cx + 150.0f, cy + 32.0f), "<- Back to Account", "settings_subview", "");
            cy += 48.0f;
            sectionHeader("Where You're Logged In");
            if (inView(cy, cy + 24.0f)) {
                DrawTextSimple("Here are all devices currently logged into your Discord account (" + std::to_string(state.auth_sessions.size()) + " active).",
                               D2D1::RectF(cx, cy, cx + cw, cy + 22.0f), fmt_small_.Get(), p.text_muted);
            }
            cy += 30.0f;
            if (state.auth_sessions.empty()) {
                drawInfoBanner(state.settings_data_loading ? "Loading logged-in devices from Discord..." : "No active device session data returned.",
                               0x1C2135, 0x2D3659, 0x5865F2, "i");
            } else {
                for (const auto& s : state.auth_sessions) {
                    D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 56.0f);
                    if (inView(row.top, row.bottom)) {
                        FillRoundRect(row, 8.0f, p.input_bg);
                        DrawRoundRect(row, 8.0f, p.border, 1.0f);
                        DrawTextSimple(s.os + " • " + s.platform + (s.current ? " (This Device)" : ""),
                                       D2D1::RectF(row.left + 14.0f, row.top + 8.0f, row.right - 14.0f, row.top + 28.0f),
                                       fmt_body_bold_.Get(), p.text_primary);
                        std::string sub = s.location.empty() ? s.last_used : (s.location + " • " + s.last_used);
                        DrawTextSimple(sub, D2D1::RectF(row.left + 14.0f, row.top + 28.0f, row.right - 14.0f, row.bottom - 8.0f),
                                       fmt_small_nowrap_.Get(), p.text_muted);
                    }
                    cy += 64.0f;
                }
            }
        } else {
            bool hide_pii = state.settings.streamer_mode && state.settings.streamer_hide_personal;
            sectionHeader("Account Info");

            // Username
            if (inView(cy, cy + 36.0f)) {
                DrawTextSimple("Username", D2D1::RectF(cx, cy, cx + 220.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(state.me.username.empty() ? state.me.display_name : state.me.username,
                               D2D1::RectF(cx + 220.0f, cy, cx + cw - 82.0f, cy + 32.0f), fmt_right_.Get(), p.text_secondary);
                drawButton(D2D1::RectF(cx + cw - 68.0f, cy, cx + cw, cy + 32.0f), "Edit", "settings_toast", "Username edits are managed securely via discord.com.");
            }
            cy += 48.0f;

            // Email
            if (inView(cy, cy + 36.0f)) {
                DrawTextSimple("Email", D2D1::RectF(cx, cy, cx + 180.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                std::string em = (!hide_pii && state.reveal_email) ? (state.me.email.empty() ? "Not linked" : state.me.email) : MaskEmail(state.me.email);
                DrawTextSimple(em, D2D1::RectF(cx + 180.0f, cy, cx + cw - 134.0f, cy + 32.0f), fmt_right_.Get(), p.text_secondary);
                if (!hide_pii) {
                    D2D1_RECT_F rev_e = D2D1::RectF(cx + cw - 130.0f, cy, cx + cw - 78.0f, cy + 32.0f);
                    DrawTextSimple(state.reveal_email ? "Hide" : "Reveal", rev_e, fmt_center_.Get(), p.link_blue);
                    AddHit(rev_e, "toggle_reveal_email");
                }
                drawButton(D2D1::RectF(cx + cw - 68.0f, cy, cx + cw, cy + 32.0f), "Edit", "settings_toast", "Email changes require password verification on discord.com.");
            }
            cy += 48.0f;

            // Phone Number
            if (inView(cy, cy + 36.0f)) {
                DrawTextSimple("Phone Number", D2D1::RectF(cx, cy, cx + 180.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                std::string ph = (!hide_pii && state.reveal_phone) ? (state.me.phone.empty() ? "Not added" : state.me.phone) : MaskPhone(state.me.phone);
                DrawTextSimple(ph, D2D1::RectF(cx + 180.0f, cy, cx + cw - 134.0f, cy + 32.0f), fmt_right_.Get(), p.text_secondary);
                if (!hide_pii) {
                    D2D1_RECT_F rev_p = D2D1::RectF(cx + cw - 130.0f, cy, cx + cw - 78.0f, cy + 32.0f);
                    DrawTextSimple(state.reveal_phone ? "Hide" : "Reveal", rev_p, fmt_center_.Get(), p.link_blue);
                    AddHit(rev_p, "toggle_reveal_phone");
                }
                drawButton(D2D1::RectF(cx + cw - 68.0f, cy, cx + cw, cy + 32.0f), "Edit", "settings_toast", "Phone changes require SMS verification on discord.com.");
            }
            cy += 50.0f;

            divider();
            sectionHeader("Password & Security");

            if (inView(cy, cy + 36.0f)) {
                DrawTextSimple("Password", D2D1::RectF(cx, cy, cx + 220.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                drawButton(D2D1::RectF(cx + cw - 68.0f, cy, cx + cw, cy + 32.0f), "Edit", "settings_toast", "Password changes require active password confirmation.");
            }
            cy += 46.0f;

            if (inView(cy, cy + 32.0f)) {
                D2D1_RECT_F mfa_row = D2D1::RectF(cx - 8.0f, cy, cx + cw + 8.0f, cy + 32.0f);
                if (PtInRectF(mfa_row, mx, my)) FillRoundRect(mfa_row, 6.0f, p.hover_bg);
                DrawTextSimple("Multi-Factor Authentication", D2D1::RectF(cx, cy, cx + 280.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(state.me.mfa_enabled ? "Enabled   >" : "Disabled   >",
                               D2D1::RectF(cx + 280.0f, cy, cx + cw, cy + 32.0f), fmt_right_.Get(), p.text_secondary);
                AddHit(mfa_row, "settings_toast", state.me.mfa_enabled ? "Authenticator app / 2FA is active on this account." : "2FA is currently disabled.");
            }
            cy += 40.0f;

            if (inView(cy, cy + 32.0f)) {
                D2D1_RECT_F dev_row = D2D1::RectF(cx - 8.0f, cy, cx + cw + 8.0f, cy + 32.0f);
                if (PtInRectF(dev_row, mx, my)) FillRoundRect(dev_row, 6.0f, p.hover_bg);
                DrawTextSimple("Logged-in Devices", D2D1::RectF(cx, cy, cx + 280.0f, cy + 32.0f), fmt_body_nowrap_.Get(), p.text_primary);
                std::string dev_lbl = state.settings_data_loading
                                          ? "Loading...   >"
                                          : (std::to_string(state.auth_sessions.size()) + (state.auth_sessions.size() == 1 ? " device   >" : " devices   >"));
                DrawTextSimple(dev_lbl, D2D1::RectF(cx + 280.0f, cy, cx + cw, cy + 32.0f), fmt_right_.Get(), p.text_secondary);
                AddHit(dev_row, "settings_subview", "devices");
            }
            cy += 46.0f;

            divider();
            sectionHeader("Account Status");

            drawInfoBanner("Age groups determine if you can access content and settings meant for adults. You're in the adult age group (18+), so nothing changes for you.",
                           state.settings_account_highlight ? 0x273056 : 0x1C2135,
                           state.settings_account_highlight ? 0x5865F2 : 0x2D3659, 0x5865F2, "i");

            if (inView(cy, cy + 48.0f)) {
                D2D1_RECT_F ag_ic = D2D1::RectF(cx, cy + 2.0f, cx + 38.0f, cy + 40.0f);
                FillRoundRect(ag_ic, 8.0f, p.input_bg);
                DrawPersonIcon(cx + 19.0f, cy + 21.0f, p.text_primary);
                DrawTextSimple("Age Group", D2D1::RectF(cx + 50.0f, cy + 2.0f, cx + 132.0f, cy + 22.0f), fmt_body_nowrap_.Get(), p.text_primary);
                D2D1_RECT_F ag_new = D2D1::RectF(cx + 134.0f, cy + 4.0f, cx + 168.0f, cy + 20.0f);
                FillRoundRect(ag_new, 8.0f, p.blurple);
                DrawTextSimple("NEW", ag_new, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                DrawTextSimple("You're in the adult age group (18+) and have access to age-restricted content, spaces, and settings.",
                               D2D1::RectF(cx + 50.0f, cy + 22.0f, cx + cw - 80.0f, cy + 44.0f), fmt_small_nowrap_.Get(), p.text_muted);
                DrawTextSimple("Adult", D2D1::RectF(cx + cw - 80.0f, cy + 8.0f, cx + cw, cy + 34.0f), fmt_right_.Get(), p.text_primary);
            }
            cy += 56.0f;

            // Standing card
            D2D1_RECT_F st_card = D2D1::RectF(cx, cy, cx + cw, cy + 62.0f);
            if (inView(st_card.top, st_card.bottom)) {
                FillRoundRect(st_card, 8.0f, p.input_bg);
                DrawRoundRect(st_card, 8.0f, p.border, 1.0f);
                DrawTextSimple("Account Standing", D2D1::RectF(st_card.left + 16.0f, st_card.top + 10.0f, st_card.right - 110.0f, st_card.top + 30.0f),
                               fmt_body_bold_.Get(), p.text_primary);
                DrawTextSimple("Your account is in good standing with no active violations.",
                               D2D1::RectF(st_card.left + 16.0f, st_card.top + 32.0f, st_card.right - 110.0f, st_card.bottom - 8.0f),
                               fmt_small_nowrap_.Get(), p.text_muted);
                D2D1_RECT_F ok_pill = D2D1::RectF(st_card.right - 92.0f, st_card.top + 18.0f, st_card.right - 14.0f, st_card.top + 44.0f);
                FillRoundRect(ok_pill, 13.0f, ColorFromHex(0x1E3A2A));
                DrawTextSimple("All good", ok_pill, fmt_center_bold_.Get(), p.green);
            }
            cy += 76.0f;

            divider();
            sectionHeader("Family Center");
            if (inView(cy, cy + 40.0f)) {
                DrawTextSimple("Connect with teens in your family to view activity summaries without reading messages.",
                               D2D1::RectF(cx, cy, cx + cw - 150.0f, cy + 36.0f), fmt_small_.Get(), p.text_muted);
                drawButton(D2D1::RectF(cx + cw - 138.0f, cy, cx + cw, cy + 34.0f), "Open Family Center", "settings_toast", "Family Center can be linked from your Friends sidebar.");
            }
            cy += 52.0f;

            divider();
            if (inView(cy, cy + 20.0f)) {
                DrawTextSimple("ACCOUNT REMOVAL", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
            }
            cy += 24.0f;
            if (inView(cy, cy + 36.0f)) {
                drawButton(D2D1::RectF(cx, cy, cx + 148.0f, cy + 34.0f), "Disable Account", "settings_toast", "Account disable is blocked in local safe mode.", false, true);
                drawButton(D2D1::RectF(cx + 160.0f, cy, cx + 308.0f, cy + 34.0f), "Delete Account", "settings_toast", "Account deletion is blocked in local safe mode.", false, false);
            }
            cy += 48.0f;
        }

    } else if (tab == SettingsTabId::DataPrivacy) {
        sectionHeader("How We Use Your Data");
        drawToggleRow("Use data to improve Discord", "Allow Discord to collect usage and performance analytics to improve features.", state.settings.use_data_improve, "use_data_improve");
        drawToggleRow("Use data to personalize my Discord experience", "Personalize recommendations, Active Now sorting, and Shop suggestions.", state.settings.use_data_personalize, "use_data_personalize");
        drawToggleRow("Use my Discord activity to personalize Sponsored Content", "Allow activity data to tailor Quests and sponsored offers.", state.settings.use_data_sponsored, "use_data_sponsored");
        drawToggleRow("Use third-party data to personalize Sponsored Content", "Allow partner data to personalize sponsored content.", state.settings.use_third_party_sponsored, "use_third_party_sponsored");
        drawToggleRow("Show my message content from Discoverable channels on web pages", "Allow messages in public Discoverable servers to be indexed on the web.", state.settings.discoverable_messages_web, "discoverable_messages_web");

        divider();
        sectionHeader("Profile Privacy");
        drawRadioCard("Friends & All Servers", "Anyone who shares a server or is your friend can view your full profile.", state.settings.profile_privacy_scope == 0, "profile_privacy_scope", 0);
        drawRadioCard("Friends & Small Servers Only", "Limit bio, pronouns, and connections to friends and smaller communities.", state.settings.profile_privacy_scope == 1, "profile_privacy_scope", 1);
        drawRadioCard("Friends Only", "Only people on your Friends list can view your full profile details.", state.settings.profile_privacy_scope == 2, "profile_privacy_scope", 2);

        divider();
        sectionHeader("Request Data");
        if (inView(cy, cy + 44.0f)) {
            DrawTextSimple("You can request an export package of all data associated with your Discord account.",
                           D2D1::RectF(cx, cy, cx + cw - 150.0f, cy + 38.0f), fmt_small_.Get(), p.text_muted);
            drawButton(D2D1::RectF(cx + cw - 140.0f, cy, cx + cw, cy + 34.0f), "Request Data", "settings_toast", "Data package requests are handled securely on discord.com.", true);
        }
        cy += 48.0f;

    } else if (tab == SettingsTabId::MessagingPermissions) {
        sectionHeader("Direct Messages");
        drawToggleRow("Allow direct messages from server members", "Applies globally to newly joined servers and can be customized per server.", state.settings.allow_server_dms, "allow_server_dms");

        divider();
        sectionHeader("Message Requests");
        drawToggleRow("Enable message requests from server members you may not know", "Messages from non-friends are held in Message Requests until accepted.", state.settings.allow_message_requests, "allow_message_requests");

        divider();
        sectionHeader("Spam & Content Filters");
        if (inView(cy, cy + 20.0f)) DrawTextSimple("DIRECT MESSAGE SPAM FILTER", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Filter direct messages from non-friends", "Automatically move suspected spam from non-friends into the Spam folder.", state.settings.dm_spam_filter == 1, "dm_spam_filter", 1);
        drawRadioCard("Filter all direct messages", "Filter all incoming direct messages for spam.", state.settings.dm_spam_filter == 2, "dm_spam_filter", 2);
        drawRadioCard("Do not filter", "Disable automated DM spam filtering.", state.settings.dm_spam_filter == 0, "dm_spam_filter", 0);

        cy += 6.0f;
        if (inView(cy, cy + 20.0f)) DrawTextSimple("SENSITIVE MEDIA FILTER (DIRECT MESSAGES)", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Blur", "Blur potentially explicit media until you choose to view it.", state.settings.explicit_media_filter == 1, "explicit_media_filter", 1);
        drawRadioCard("Block", "Block explicit media in direct messages from non-friends.", state.settings.explicit_media_filter == 2, "explicit_media_filter", 2);
        drawRadioCard("Show", "Show all media without blurring.", state.settings.explicit_media_filter == 0, "explicit_media_filter", 0);
        drawToggleRow("Allow access to age-restricted commands from apps in DMs", "Allow 18+ bot slash commands inside direct messages.", state.settings.allow_age_restricted_apps, "allow_age_restricted_apps");

        divider();
        sectionHeader("Friend Requests");
        drawToggleRow("Everyone", "Anyone who knows your username can send you a friend request.", state.settings.friend_req_everyone, "friend_req_everyone");
        drawToggleRow("Friends of Friends", "People who share mutual friends with you can send friend requests.", state.settings.friend_req_fof, "friend_req_fof");
        drawToggleRow("Server Members", "People who share a server with you can send friend requests.", state.settings.friend_req_server, "friend_req_server");

    } else if (tab == SettingsTabId::Notifications) {
        sectionHeader("Desktop & Push");
        drawToggleRow("Enable Desktop Notifications", "Show Windows desktop alerts for mentions and direct messages.", state.settings.enable_desktop_notifications, "enable_desktop_notifications");
        drawToggleRow("Show In-App Notifications", "Show subtle toast banners while Discord is active.", state.settings.show_in_app_notifications, "show_in_app_notifications");
        drawToggleRow("Enable Taskbar Flashing", "Flash the Windows taskbar icon when new notifications arrive.", state.settings.flash_taskbar, "flash_taskbar");
        drawDropdownRow("PUSH NOTIFICATION INACTIVE TIMEOUT", "push_timeout",
                        {"1 minute", "5 minutes", "10 minutes", "15 minutes", "30 minutes"},
                        state.settings.push_inactive_minutes <= 1 ? 0 : (state.settings.push_inactive_minutes <= 5 ? 1 : (state.settings.push_inactive_minutes <= 10 ? 2 : (state.settings.push_inactive_minutes <= 15 ? 3 : 4))),
                        "push_inactive_minutes");

        divider();
        sectionHeader("Sounds");
        drawToggleRow("Message", "Play notification sound when receiving messages.", state.settings.sound_message, "sound_message");
        drawToggleRow("Mute / Unmute", "Play audio cue when toggling microphone mute.", state.settings.sound_mute, "sound_mute");
        drawToggleRow("Deafen / Undeafen", "Play audio cue when toggling deafen.", state.settings.sound_deafen, "sound_deafen");
        drawToggleRow("User Join Voice", "Play audio cue when someone joins your voice channel.", state.settings.sound_voice_join, "sound_voice_join");
        drawToggleRow("User Leave Voice", "Play audio cue when someone leaves your voice channel.", state.settings.sound_voice_leave, "sound_voice_leave");
        drawToggleRow("Incoming Ring", "Play ringtone for incoming voice/video calls.", state.settings.sound_incoming_call, "sound_incoming_call");
        drawButton(D2D1::RectF(cx, cy, cx + 160.0f, cy + 32.0f), "Test Sound Cue", "settings_test_sound", "", false);
        cy += 44.0f;

        divider();
        sectionHeader("Unread Badges");
        drawToggleRow("Enable Unread Message Badge", "Display red mention count badges on servers and the taskbar icon.", state.settings.enable_unread_badge, "enable_unread_badge");

    } else if (tab == SettingsTabId::Connections) {
        sectionHeader("Add Accounts to Your Profile");
        const char* services[] = {"Steam", "Spotify", "YouTube", "Twitch", "GitHub", "PlayStation", "Xbox", "X"};
        if (inView(cy, cy + 44.0f)) {
            for (int i = 0; i < 8; ++i) {
                D2D1_RECT_F sb = D2D1::RectF(cx + i * 86.0f, cy, cx + i * 86.0f + 78.0f, cy + 34.0f);
                if (sb.right > cx + cw) break;
                drawButton(sb, services[i], "settings_toast", std::string("Link ") + services[i] + " via OAuth in your browser.");
            }
        }
        cy += 50.0f;
        divider();
        sectionHeader("Connected Accounts (" + std::to_string(state.user_connections.size()) + ")");
        if (state.user_connections.empty()) {
            drawInfoBanner(state.settings_data_loading ? "Loading connected accounts..." : "No connected accounts linked yet.",
                           0x1C2135, 0x2D3659, 0x5865F2, "i");
        } else {
            for (size_t i = 0; i < state.user_connections.size(); ++i) {
                const auto& c = state.user_connections[i];
                D2D1_RECT_F card = D2D1::RectF(cx, cy, cx + cw, cy + 72.0f);
                if (inView(card.top, card.bottom)) {
                    FillRoundRect(card, 8.0f, p.input_bg);
                    DrawRoundRect(card, 8.0f, p.border, 1.0f);
                    DrawTextSimple(c.name + "  (" + c.type + ")" + (c.verified ? "  ✓" : ""),
                                   D2D1::RectF(card.left + 14.0f, card.top + 10.0f, card.right - 14.0f, card.top + 30.0f),
                                   fmt_body_bold_.Get(), p.text_primary);
                    std::string meta = std::string(c.visibility ? "Visible on profile" : "Hidden on profile") +
                                       " • " + (c.show_activity ? "Showing activity" : "Activity hidden");
                    DrawTextSimple(meta, D2D1::RectF(card.left + 14.0f, card.top + 36.0f, card.right - 14.0f, card.bottom - 10.0f),
                                   fmt_small_nowrap_.Get(), p.text_muted);
                }
                cy += 80.0f;
            }
        }

    } else if (tab == SettingsTabId::AuthorizedApps) {
        sectionHeader("Authorized Apps (" + std::to_string(state.authorized_apps.size()) + ")");
        if (state.authorized_apps.empty()) {
            drawInfoBanner(state.settings_data_loading ? "Loading authorized applications..." : "You haven't authorized any external apps yet.",
                           0x1C2135, 0x2D3659, 0x5865F2, "i");
        } else {
            for (const auto& a : state.authorized_apps) {
                D2D1_RECT_F card = D2D1::RectF(cx, cy, cx + cw, cy + 84.0f);
                if (inView(card.top, card.bottom)) {
                    FillRoundRect(card, 8.0f, p.input_bg);
                    DrawRoundRect(card, 8.0f, p.border, 1.0f);
                    DrawTextSimple(a.name, D2D1::RectF(card.left + 14.0f, card.top + 10.0f, card.right - 120.0f, card.top + 30.0f),
                                   fmt_body_bold_.Get(), p.text_primary);
                    std::string sc_str = "Permissions: ";
                    for (size_t k = 0; k < a.scopes.size(); ++k) {
                        if (k > 0) sc_str += ", ";
                        sc_str += a.scopes[k];
                    }
                    DrawTextSimple(a.description.empty() ? sc_str : a.description,
                                   D2D1::RectF(card.left + 14.0f, card.top + 32.0f, card.right - 120.0f, card.top + 52.0f),
                                   fmt_small_nowrap_.Get(), p.text_secondary);
                    DrawTextSimple(sc_str, D2D1::RectF(card.left + 14.0f, card.top + 54.0f, card.right - 120.0f, card.bottom - 8.0f),
                                   fmt_small_nowrap_.Get(), p.text_muted);
                    drawButton(D2D1::RectF(card.right - 108.0f, card.top + 24.0f, card.right - 14.0f, card.top + 56.0f),
                               "Deauthorize", "settings_toast", "App revocation requires confirmation on discord.com.", false, true);
                }
                cy += 92.0f;
            }
        }

    } else if (tab == SettingsTabId::Nitro) {
        sectionHeader("Discord Nitro");
        std::string tier_str = (state.me.premium_type == 2) ? "Active Plan: Discord Nitro"
                             : (state.me.premium_type == 3 ? "Active Plan: Nitro Basic"
                             : (state.me.premium_type == 1 ? "Active Plan: Nitro Classic" : "Unlock more fun with Nitro"));
        drawInfoBanner(tier_str + " — Custom emoji anywhere, HD streaming, larger uploads, custom app icons, and profile themes.",
                       0x291B4B, 0x8547F6, 0xEB459E, "★");
        float half_w = (cw - 16.0f) * 0.5f;
        D2D1_RECT_F c1 = D2D1::RectF(cx, cy, cx + half_w, cy + 170.0f);
        D2D1_RECT_F c2 = D2D1::RectF(cx + half_w + 16.0f, cy, cx + cw, cy + 170.0f);
        if (inView(c1.top, c1.bottom)) {
            FillRoundRect(c1, 10.0f, ColorFromHex(0x1B2B4B));
            DrawRoundRect(c1, 10.0f, p.border, 1.0f);
            DrawTextSimple("Nitro Basic", D2D1::RectF(c1.left + 16.0f, c1.top + 14.0f, c1.right - 16.0f, c1.top + 38.0f), fmt_header_.Get(), p.text_primary);
            DrawTextSimple("• 50 MB uploads\n• Custom emoji anywhere\n• Special Nitro badge\n• Custom app icons",
                           D2D1::RectF(c1.left + 16.0f, c1.top + 46.0f, c1.right - 16.0f, c1.bottom - 14.0f), fmt_small_.Get(), p.text_secondary);

            FillRoundRect(c2, 10.0f, ColorFromHex(0x321D4E));
            DrawRoundRect(c2, 10.0f, p.blurple, 1.4f);
            DrawTextSimple("Nitro", D2D1::RectF(c2.left + 16.0f, c2.top + 14.0f, c2.right - 16.0f, c2.top + 38.0f), fmt_header_.Get(), p.text_primary);
            DrawTextSimple("• 500 MB uploads & HD streaming\n• 2 Server Boosts included\n• Custom profiles & client themes\n• Longer messages (4,000 chars)",
                           D2D1::RectF(c2.left + 16.0f, c2.top + 46.0f, c2.right - 16.0f, c2.bottom - 14.0f), fmt_small_.Get(), p.text_secondary);
        }
        cy += 186.0f;

    } else if (tab == SettingsTabId::ServerBoost) {
        sectionHeader("Server Boost (" + std::to_string(state.boost_slots.size()) + " slots)");
        if (state.boost_slots.empty()) {
            drawInfoBanner(state.settings_data_loading ? "Loading Server Boost slots..." : "You don't have any active Server Boost slots yet.",
                           0x2A1C3D, 0xEB459E, 0xEB459E, "♦");
        } else {
            for (const auto& bs : state.boost_slots) {
                std::string gname = bs.guild_id.empty() ? "Unused Boost Slot" : bs.guild_id;
                for (const auto& g : state.guilds) if (g.id == bs.guild_id) { gname = g.name; break; }
                D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 54.0f);
                if (inView(row.top, row.bottom)) {
                    FillRoundRect(row, 8.0f, p.input_bg);
                    DrawRoundRect(row, 8.0f, p.border, 1.0f);
                    DrawTextSimple(gname, D2D1::RectF(row.left + 14.0f, row.top + 8.0f, row.right - 14.0f, row.top + 28.0f), fmt_body_bold_.Get(), p.text_primary);
                    DrawTextSimple(bs.in_use ? "Active Server Boost" : "Available to apply to any server",
                                   D2D1::RectF(row.left + 14.0f, row.top + 28.0f, row.right - 14.0f, row.bottom - 8.0f), fmt_small_nowrap_.Get(), p.text_muted);
                }
                cy += 62.0f;
            }
        }

    } else if (tab == SettingsTabId::Subscriptions) {
        sectionHeader("Your Subscriptions");
        if (state.billing_subscriptions.empty()) {
            drawInfoBanner(state.settings_data_loading ? "Loading subscriptions..." : "No active subscriptions found on this account.",
                           0x1C2135, 0x2D3659, 0x5865F2, "i");
        } else {
            for (const auto& sub : state.billing_subscriptions) {
                D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 62.0f);
                if (inView(row.top, row.bottom)) {
                    FillRoundRect(row, 8.0f, p.input_bg);
                    DrawRoundRect(row, 8.0f, p.border, 1.0f);
                    DrawTextSimple(sub.plan_name, D2D1::RectF(row.left + 14.0f, row.top + 10.0f, row.right - 110.0f, row.top + 30.0f), fmt_body_bold_.Get(), p.text_primary);
                    DrawTextSimple("Renews / ends: " + (sub.period_end.empty() ? "N/A" : sub.period_end),
                                   D2D1::RectF(row.left + 14.0f, row.top + 32.0f, row.right - 110.0f, row.bottom - 8.0f), fmt_small_nowrap_.Get(), p.text_muted);
                    D2D1_RECT_F pill = D2D1::RectF(row.right - 96.0f, row.top + 18.0f, row.right - 14.0f, row.top + 44.0f);
                    FillRoundRect(pill, 12.0f, sub.status == 1 ? ColorFromHex(0x1E3A2A) : p.active_bg);
                    DrawTextSimple(sub.status_label, pill, fmt_center_bold_.Get(), sub.status == 1 ? p.green : p.text_secondary);
                }
                cy += 70.0f;
            }
        }

    } else if (tab == SettingsTabId::GiftInventory) {
        sectionHeader("Redeem Codes");
        if (inView(cy, cy + 44.0f)) {
            D2D1_RECT_F inp = D2D1::RectF(cx, cy, cx + cw - 110.0f, cy + 38.0f);
            FillRoundRect(inp, 6.0f, p.chrome_bg);
            DrawRoundRect(inp, 6.0f, state.settings_gift_focused ? p.blurple : p.border, 1.2f);
            DrawTextSimple(state.settings_gift_code.empty() ? "WUMP-USIS-REAL-2026" : state.settings_gift_code,
                           D2D1::RectF(inp.left + 12.0f, inp.top, inp.right - 12.0f, inp.bottom),
                           fmt_body_nowrap_.Get(), state.settings_gift_code.empty() ? p.text_muted : p.text_primary);
            AddHit(inp, "focus_settings_gift");
            drawButton(D2D1::RectF(cx + cw - 100.0f, cy, cx + cw, cy + 38.0f), "Redeem", "settings_redeem_gift", "", true);
        }
        cy += 56.0f;
        divider();
        sectionHeader("Your Gifts");
        drawInfoBanner("You don't have any unredeemed gifts in your inventory.", 0x1C2135, 0x2D3659, 0x5865F2, "i");

    } else if (tab == SettingsTabId::Billing) {
        sectionHeader("Payment Methods");
        if (state.payment_sources.empty()) {
            drawInfoBanner(state.settings_data_loading ? "Loading payment methods..." : "No saved payment methods.",
                           0x1C2135, 0x2D3659, 0x5865F2, "i");
        } else {
            for (const auto& ps : state.payment_sources) {
                D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 54.0f);
                if (inView(row.top, row.bottom)) {
                    FillRoundRect(row, 8.0f, p.input_bg);
                    DrawRoundRect(row, 8.0f, p.border, 1.0f);
                    DrawTextSimple(ps.label + (ps.is_default ? "  [DEFAULT]" : ""),
                                   D2D1::RectF(row.left + 14.0f, row.top, row.right - 14.0f, row.bottom),
                                   fmt_body_nowrap_.Get(), ps.invalid ? p.red : p.text_primary);
                }
                cy += 62.0f;
            }
        }
        divider();
        sectionHeader("Transaction History");
        if (inView(cy, cy + 28.0f)) {
            DrawTextSimple("Billing invoices and receipts can be viewed in your Discord account portal.",
                           D2D1::RectF(cx, cy, cx + cw, cy + 24.0f), fmt_small_.Get(), p.text_muted);
        }
        cy += 34.0f;

    } else if (tab == SettingsTabId::VoiceVideo) {
        sectionHeader("Voice");
        std::vector<std::string> in_devs = state.audio_input_devices.empty() ? std::vector<std::string>{"Default Windows Microphone"} : state.audio_input_devices;
        std::vector<std::string> out_devs = state.audio_output_devices.empty() ? std::vector<std::string>{"Default Windows Speakers"} : state.audio_output_devices;
        drawDropdownRow("INPUT DEVICE (WASAPI)", "voice_in_dev", in_devs, state.selected_input_idx, "selected_input_idx");
        drawDropdownRow("OUTPUT DEVICE (WASAPI)", "voice_out_dev", out_devs, state.selected_output_idx, "selected_output_idx");

        drawSliderRow("Input Volume", std::to_string(static_cast<int>(std::round(state.settings.input_volume * 100.0f))) + "%",
                      state.settings.input_volume, "input_volume", 20);
        drawSliderRow("Output Volume", std::to_string(static_cast<int>(std::round(state.settings.output_volume * 100.0f))) + "%",
                      state.settings.output_volume * 0.5f, "output_volume", 20);

        // Live WASAPI Mic Test bar
        if (inView(cy, cy + 56.0f)) {
            DrawTextSimple("MIC TEST", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
            drawButton(D2D1::RectF(cx, cy + 22.0f, cx + 124.0f, cy + 54.0f),
                       state.settings.mic_test_active ? "Stop Testing" : "Let's Check", "settings_toggle", "mic_test_active", true);
            float bar_x0 = cx + 138.0f, bar_w = cw - 138.0f;
            int segs = 28;
            float sw = (bar_w - (segs - 1) * 3.0f) / static_cast<float>(segs);
            float level = state.settings.mic_test_active
                              ? (std::max)(state.mic_level, 0.25f + 0.22f * std::fabs(std::sin(state.anim_time * 6.0f)))
                              : state.mic_level;
            for (int k = 0; k < segs; ++k) {
                float frac = static_cast<float>(k + 1) / static_cast<float>(segs);
                D2D1_COLOR_F col = (frac <= level) ? (frac > 0.82f ? p.red : (frac > 0.62f ? p.yellow : p.green)) : p.active_bg;
                FillRoundRect(D2D1::RectF(bar_x0 + k * (sw + 3.0f), cy + 28.0f, bar_x0 + k * (sw + 3.0f) + sw, cy + 48.0f), 2.5f, col);
            }
        }
        cy += 68.0f;

        if (inView(cy, cy + 20.0f)) DrawTextSimple("INPUT MODE", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Voice Activity", "Automatically transmit when you speak.", state.settings.input_mode == 0, "input_mode", 0);
        drawRadioCard("Push to Talk", "Transmit only while holding your Push to Talk keybind.", state.settings.input_mode == 1, "input_mode", 1);

        drawToggleRow("Automatically determine input sensitivity", "Let WASAPI adjust microphone threshold automatically.", state.settings.auto_input_sensitivity, "auto_input_sensitivity");
        if (!state.settings.auto_input_sensitivity) {
            drawSliderRow("Input Sensitivity", std::to_string(static_cast<int>(std::round(state.settings.input_sensitivity_db))) + " dB",
                          (state.settings.input_sensitivity_db + 100.0f) / 100.0f, "input_sensitivity_db", 20);
        }

        divider();
        sectionHeader("Voice Processing");
        if (inView(cy, cy + 20.0f)) DrawTextSimple("NOISE SUPPRESSION", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Krisp", "AI-powered background noise removal.", state.settings.noise_suppression == 2, "noise_suppression", 2);
        drawRadioCard("Standard", "Lightweight native noise suppression.", state.settings.noise_suppression == 1, "noise_suppression", 1);
        drawRadioCard("None", "Raw microphone capture.", state.settings.noise_suppression == 0, "noise_suppression", 0);
        drawToggleRow("Echo Cancellation", "Reduce speaker feedback picked up by your microphone.", state.settings.echo_cancellation, "echo_cancellation");
        drawToggleRow("Automatic Gain Control", "Keep your speaking volume consistent for other users.", state.settings.auto_gain_control, "auto_gain_control");
        drawSliderRow("Attenuation", std::to_string(static_cast<int>(std::round(state.settings.attenuation))) + "%",
                      state.settings.attenuation / 100.0f, "attenuation", 20);

        divider();
        sectionHeader("Soundboard");
        drawSliderRow("Soundboard Volume", std::to_string(static_cast<int>(std::round(state.settings.soundboard_volume * 100.0f))) + "%",
                      state.settings.soundboard_volume, "soundboard_volume", 20);
        drawToggleRow("Play Entrance Sound", "Automatically play your server entrance sound when joining voice.", state.settings.soundboard_entrance, "soundboard_entrance");

        divider();
        sectionHeader("Video");
        if (inView(cy, cy + 20.0f)) DrawTextSimple("VIDEO BACKGROUND", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("None", "Show your normal camera feed.", state.settings.video_bg_mode == 0, "video_bg_mode", 0);
        drawRadioCard("Blur", "Softly blur the background behind you.", state.settings.video_bg_mode == 1, "video_bg_mode", 1);
        drawRadioCard("Discord Studio", "Use a dark studio backdrop.", state.settings.video_bg_mode == 2, "video_bg_mode", 2);
        drawToggleRow("OpenH264 / Hardware Video Encoding", "Use GPU acceleration via gpu_encoder_helper for screen shares and video.", state.settings.video_hw_encode, "video_hw_encode");

    } else if (tab == SettingsTabId::Appearance) {
        sectionHeader("Theme");
        // All 4 official 2026 Discord Themes: Light, Ash, Dark, Onyx
        struct ThemeTile { const char* name; ThemeMode mode; uint32_t bg; uint32_t side; uint32_t text; };
        const ThemeTile tiles[] = {
            {"Light", ThemeMode::Light,    0xFFFFFF, 0xF2F3F5, 0x060607},
            {"Ash",   ThemeMode::Ash,      0x313338, 0x2B2D31, 0xF2F3F5},
            {"Dark",  ThemeMode::Dark,     0x1A1A1E, 0x121214, 0xF2F3F5},
            {"Onyx",  ThemeMode::Midnight, 0x070709, 0x0B0C0E, 0xF2F3F5},
        };
        if (inView(cy, cy + 92.0f)) {
            float tw = (cw - 36.0f) * 0.25f;
            for (int i = 0; i < 4; ++i) {
                D2D1_RECT_F tr = D2D1::RectF(cx + i * (tw + 12.0f), cy, cx + i * (tw + 12.0f) + tw, cy + 78.0f);
                bool sel = (state.theme == tiles[i].mode);
                FillRoundRect(tr, 8.0f, ColorFromHex(tiles[i].bg));
                // Mini sidebar swatch on left edge of tile
                FillRoundRect(D2D1::RectF(tr.left + 2.0f, tr.top + 2.0f, tr.left + 26.0f, tr.bottom - 2.0f), 6.0f, ColorFromHex(tiles[i].side));
                DrawRoundRect(tr, 8.0f, sel ? p.blurple : p.border, sel ? 2.4f : 1.0f);
                DrawTextSimple(tiles[i].name, D2D1::RectF(tr.left + 26.0f, tr.top, tr.right - 4.0f, tr.bottom),
                               fmt_center_bold_.Get(), ColorFromHex(tiles[i].text));
                if (sel) {
                    brush_->SetColor(p.blurple);
                    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tr.right - 12.0f, tr.top + 12.0f), 7.5f, 7.5f), brush_.Get());
                    DrawTextSimple("✓", D2D1::RectF(tr.right - 20.0f, tr.top + 4.0f, tr.right - 4.0f, tr.top + 20.0f),
                                   fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                }
                AddHit(tr, "set_theme", std::to_string(static_cast<int>(tiles[i].mode)));
            }
        }
        cy += 94.0f;
        drawToggleRow("Sync with computer", "Automatically switch between Light and Dark to match Windows theme.", state.settings.sync_theme_with_os, "sync_theme_with_os");
        drawToggleRow("Dark sidebar", "Keep the server rail and channel list dark even in Light mode.", state.settings.dark_sidebar, "dark_sidebar");

        divider();
        sectionHeader("App Icon");
        const uint32_t icon_cols[] = {0x5865F2, 0x7983F5, 0x1E1F22, 0x23A55A, 0xEB459E, 0xF0B232, 0xED4245, 0x1ABC9C, 0x9B59B6, 0x3BA55C};
        if (inView(cy, cy + 120.0f)) {
            for (int i = 0; i < 10; ++i) {
                int col = i % 5, row = i / 5;
                D2D1_RECT_F ir = D2D1::RectF(cx + col * 58.0f, cy + row * 56.0f, cx + col * 58.0f + 46.0f, cy + row * 56.0f + 46.0f);
                FillRoundRect(ir, 12.0f, ColorFromHex(icon_cols[i]));
                if (state.settings.app_icon_idx == i) DrawRoundRect(ir, 12.0f, p.text_primary, 2.2f);
                DrawClydeLogo(ir.left + 23.0f, ir.top + 23.0f, 0.85f, D2D1::ColorF(D2D1::ColorF::White), ColorFromHex(icon_cols[i]));
                AddHit(ir, "settings_int", "app_icon_idx", std::to_string(i));
            }
            // Right-side Preview Icon + Nitro badge box
            D2D1_RECT_F prev_card = D2D1::RectF(cx + 312.0f, cy, cx + cw, cy + 102.0f);
            FillRoundRect(prev_card, 8.0f, p.input_bg);
            DrawRoundRect(prev_card, 8.0f, p.border, 1.0f);
            uint32_t sc = icon_cols[std::clamp(state.settings.app_icon_idx, 0, 9)];
            FillRoundRect(D2D1::RectF(prev_card.left + 16.0f, prev_card.top + 22.0f, prev_card.left + 72.0f, prev_card.top + 78.0f), 14.0f, ColorFromHex(sc));
            DrawClydeLogo(prev_card.left + 44.0f, prev_card.top + 50.0f, 1.05f, D2D1::ColorF(D2D1::ColorF::White), ColorFromHex(sc));
            DrawTextSimple("Selected App Icon", D2D1::RectF(prev_card.left + 88.0f, prev_card.top + 16.0f, prev_card.right - 14.0f, prev_card.top + 36.0f),
                           fmt_body_bold_.Get(), p.text_primary);
            drawButton(D2D1::RectF(prev_card.left + 88.0f, prev_card.top + 48.0f, prev_card.left + 214.0f, prev_card.top + 80.0f),
                       state.settings.preview_app_icon ? "Stop Preview" : "Preview Icon", "settings_toggle", "preview_app_icon", true);
        }
        cy += 118.0f;

        divider();
        sectionHeader("Messages");
        // Live Cozy / Compact message preview card!
        D2D1_RECT_F mprev = D2D1::RectF(cx, cy, cx + cw, cy + (state.settings.message_compact ? 64.0f : 82.0f));
        if (inView(mprev.top, mprev.bottom)) {
            FillRoundRect(mprev, 8.0f, p.chrome_bg);
            DrawRoundRect(mprev, 8.0f, p.border, 1.0f);
            std::string uname = state.me.display_name.empty() ? state.me.username : state.me.display_name;
            std::string ts = (state.settings.time_format == 2) ? "14:25" : "2:25 PM";
            if (state.settings.message_compact) {
                DrawTextSimple(ts + "  " + uname + "  Look how clean Compact mode is in Native C++!",
                               D2D1::RectF(mprev.left + 14.0f, mprev.top + 12.0f, mprev.right - 14.0f, mprev.top + 34.0f), fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(ts + "  " + uname + "  Font: " + std::to_string(state.settings.chat_font_size) + "px • Spacing: " + std::to_string(state.settings.message_group_spacing) + "px",
                               D2D1::RectF(mprev.left + 14.0f, mprev.top + 34.0f, mprev.right - 14.0f, mprev.bottom - 8.0f), fmt_small_nowrap_.Get(), p.text_secondary);
            } else {
                DrawAvatar(mprev.left + 32.0f, mprev.top + 36.0f, 18.0f, state.me.avatar_color, InitialsOf(uname),
                           state.me.AvatarCdnPath(), false, state.me.status, p.chrome_bg);
                DrawTextSimple(uname + "   Today at " + ts, D2D1::RectF(mprev.left + 60.0f, mprev.top + 14.0f, mprev.right - 14.0f, mprev.top + 34.0f), fmt_body_bold_.Get(), p.text_primary);
                DrawTextSimple("Cozy message layout preview — Font " + std::to_string(state.settings.chat_font_size) + "px, Group spacing " + std::to_string(state.settings.message_group_spacing) + "px.",
                               D2D1::RectF(mprev.left + 60.0f, mprev.top + 38.0f, mprev.right - 14.0f, mprev.bottom - 10.0f), fmt_body_nowrap_.Get(), p.text_secondary);
            }
        }
        cy += (state.settings.message_compact ? 76.0f : 94.0f);

        drawRadioCard("Cozy", "Modern, spacious message layout with avatars.", !state.settings.message_compact, "message_compact", 0);
        drawRadioCard("Compact", "Fit more messages on screen at one time (IRC-style).", state.settings.message_compact, "message_compact", 1);

        drawSliderRow("Chat Font Scaling", std::to_string(state.settings.chat_font_size) + "px",
                      static_cast<float>(state.settings.chat_font_size - 12) / 12.0f, "chat_font_size", 12);
        drawSliderRow("Space Between Message Groups", std::to_string(state.settings.message_group_spacing) + "px",
                      static_cast<float>(state.settings.message_group_spacing) / 24.0f, "message_group_spacing", 6);
        drawSliderRow("Zoom Level", std::to_string(state.settings.zoom_percent) + "%",
                      static_cast<float>(state.settings.zoom_percent - 50) / 150.0f, "zoom_percent", 15);
        drawToggleRow("Show website embeds and link previews", "Render rich link cards under URLs in chat.", state.settings.show_embeds, "show_embeds");
        drawToggleRow("Show uploaded images & videos inline", "Display image attachments directly in chat.", state.settings.inline_attachment_media, "inline_attachment_media");
        drawToggleRow("Show emoji reactions on messages", "Render reaction pills underneath messages.", state.settings.render_reactions, "render_reactions");
        drawToggleRow("Automatically convert emoticons", "Convert :) to emoji automatically while typing.", state.settings.convert_emoticons, "convert_emoticons");

        divider();
        sectionHeader("Chat Box");
        drawToggleRow("Show Send Message button", "Display an explicit Send button on the right of the message composer.", state.settings.chatbox_show_send_btn, "chatbox_show_send_btn");
        drawToggleRow("Show Gift button", "Show the Nitro Gift icon in the chat box.", state.settings.chatbox_show_gift, "chatbox_show_gift");
        drawToggleRow("Show GIF button", "Show the GIF picker button in the chat box.", state.settings.chatbox_show_gif, "chatbox_show_gif");
        drawToggleRow("Show Sticker button", "Show the Sticker picker button in the chat box.", state.settings.chatbox_show_sticker, "chatbox_show_sticker");
        drawToggleRow("Show Emoji button", "Show the Emoji picker button in the chat box.", state.settings.chatbox_show_emoji, "chatbox_show_emoji");
        drawToggleRow("Slash Command Suggestions", "Suggest slash commands as you type / in chat.", state.settings.chatbox_command_suggestions, "chatbox_command_suggestions");

        divider();
        sectionHeader("Typing Indicator");
        // Live animated Typing Indicator preview!
        D2D1_RECT_F tprev = D2D1::RectF(cx, cy, cx + cw, cy + 46.0f);
        if (inView(tprev.top, tprev.bottom)) {
            FillRoundRect(tprev, 8.0f, p.chrome_bg);
            DrawRoundRect(tprev, 8.0f, p.border, 1.0f);
            float py = (tprev.top + tprev.bottom) * 0.5f;
            for (int k = 0; k < 3; ++k) {
                float off = 0.0f;
                if (state.settings.typing_anim_style == 0) off = std::sin(state.anim_time * 7.0f + k * 0.9f) * 2.5f;
                else if (state.settings.typing_anim_style == 1) off = std::cos(state.anim_time * 5.0f + k * 1.4f) * 2.5f;
                float r = (state.settings.typing_anim_style == 2) ? (1.8f + 0.9f * std::fabs(std::sin(state.anim_time * 5.0f + k))) : 2.3f;
                brush_->SetColor(state.settings.typing_emoji_style == 1 ? p.yellow : p.text_primary);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tprev.left + 20.0f + k * 8.0f, py + off), r, r), brush_.Get());
            }
            std::string uname = state.me.display_name.empty() ? state.me.username : state.me.display_name;
            std::string tmsg = (state.settings.typing_text_format == 2) ? uname
                             : (state.settings.typing_text_format == 1 ? (uname + " typing...") : (uname + " is typing..."));
            DrawTextSimple(tmsg, D2D1::RectF(tprev.left + 48.0f, tprev.top, tprev.right - 14.0f, tprev.bottom), fmt_small_nowrap_.Get(), p.text_secondary);
        }
        cy += 58.0f;
        drawDropdownRow("EMOJI STYLE", "typing_emoji_dd", {"Default Dots", "Sparkles", "Wumpus", "Keyboard"}, state.settings.typing_emoji_style, "typing_emoji_style");
        drawDropdownRow("ANIMATION", "typing_anim_dd", {"Bounce", "Wave", "Pulse", "Static"}, state.settings.typing_anim_style, "typing_anim_style");
        drawDropdownRow("TYPING TEXT", "typing_text_dd", {"Default (is typing...)", "Compact (typing...)", "Names Only"}, state.settings.typing_text_format, "typing_text_format");

        divider();
        sectionHeader("Search");
        drawRadioCard("Search in selected DM", "Limit direct message search to the conversation currently open.", !state.settings.search_all_dms, "search_all_dms", 0);
        drawRadioCard("Search across all DMs", "Search messages across all direct message conversations.", state.settings.search_all_dms, "search_all_dms", 1);
        drawToggleRow("Show search history", "Remember recent search queries in the search dropdown.", state.settings.search_save_history, "search_save_history");

        divider();
        sectionHeader("Streamer Mode");
        drawToggleRow("Enable Streamer Mode", "Quickly protect sensitive information when streaming or recording.", state.settings.streamer_mode, "streamer_mode");
        drawToggleRow("Automatically Enable/Disable", "Detect OBS Studio and XSplit to toggle Streamer Mode automatically.", state.settings.streamer_auto_obs, "streamer_auto_obs");
        drawToggleRow("Hide Personal Information", "Mask email addresses, phone numbers, and connected accounts.", state.settings.streamer_hide_personal, "streamer_hide_personal");
        drawToggleRow("Hide Invite Links", "Conceal server invite codes across channels and modals.", state.settings.streamer_hide_invites, "streamer_hide_invites");
        drawToggleRow("Disable Sounds", "Mute all Discord UI and notification sounds during Streamer Mode.", state.settings.streamer_disable_sounds, "streamer_disable_sounds");
        drawToggleRow("Disable Notifications", "Suppress desktop popups while Streamer Mode is active.", state.settings.streamer_disable_notifs, "streamer_disable_notifs");
        drawToggleRow("Hide Discord window from screen capture", "Uses Windows WDA_EXCLUDEFROMCAPTURE so OBS/screen-share cannot capture this window.", state.settings.streamer_hide_capture, "streamer_hide_capture");

    } else if (tab == SettingsTabId::Accessibility) {
        sectionHeader("Appearance & Contrast");
        drawSliderRow("Saturation", std::to_string(static_cast<int>(std::round(state.settings.saturation * 100.0f))) + "%",
                      state.settings.saturation, "saturation", 20);
        drawToggleRow("Sync Contrast Settings", "Match Windows high-contrast display preferences.", state.settings.sync_contrast, "sync_contrast");
        drawToggleRow("Always underline links", "Make all clickable links underlined for higher visibility.", state.settings.always_underline_links, "always_underline_links");
        if (inView(cy, cy + 20.0f)) DrawTextSimple("ROLE COLORS", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Show role colors in names", "Color usernames using their highest server role.", state.settings.role_color_mode == 0, "role_color_mode", 0);
        drawRadioCard("Show role colors next to names", "Render a colored dot beside default-colored usernames.", state.settings.role_color_mode == 1, "role_color_mode", 1);
        drawRadioCard("Don't show role colors", "Use default high-contrast text color for all usernames.", state.settings.role_color_mode == 2, "role_color_mode", 2);

        divider();
        sectionHeader("Motion & Media");
        drawToggleRow("Enable Reduced Motion", "Reduce UI transitions, hover morphing, and animated effects.", state.settings.reduced_motion, "reduced_motion");
        drawToggleRow("Sync with computer", "Follow Windows system reduced-motion setting.", state.settings.sync_reduced_motion, "sync_reduced_motion");
        drawToggleRow("Automatically play GIFs when Discord is focused", "Animate GIFs automatically without hovering.", state.settings.gif_auto_play, "gif_auto_play");
        drawToggleRow("Play animated emoji", "Animate custom Nitro emoji in chat.", state.settings.animate_emoji, "animate_emoji");
        drawDropdownRow("STICKERS", "sticker_anim_dd", {"Always animate", "Animate on interaction", "Never animate"}, state.settings.sticker_animation, "sticker_animation");

        divider();
        sectionHeader("Text-to-Speech");
        drawToggleRow("Allow playback and usage of /tts command", "Enable Windows SAPI text-to-speech playback for /tts messages.", state.settings.enable_tts, "enable_tts");
        drawSliderRow("Text-to-Speech Rate", std::to_string(static_cast<int>(std::round(state.settings.tts_rate * 100.0f))) + "%",
                      (state.settings.tts_rate - 0.5f) / 1.5f, "tts_rate", 15);

    } else if (tab == SettingsTabId::System) {
        sectionHeader("Windows Settings");
        drawToggleRow("Open Discord", "Automatically start Discord Native C++ when you sign in to Windows.", state.settings.open_on_startup, "open_on_startup");
        drawToggleRow("Start Minimized", "Start directly in the Windows notification tray.", state.settings.start_minimized, "start_minimized");
        drawToggleRow("Minimize to Tray", "Clicking the X close button hides Discord to the tray instead of exiting.", state.settings.minimize_to_tray, "minimize_to_tray");

        divider();
        sectionHeader("Performance & Advanced");
        drawToggleRow("Hardware Acceleration", "Use Direct2D GPU acceleration for silky-smooth 60fps rendering.", state.settings.hardware_acceleration, "hardware_acceleration");
        drawToggleRow("Developer Mode", "Expose Copy User ID / Channel ID / Server ID context tools.", state.settings.developer_mode, "developer_mode");
        drawToggleRow("Show Native Debug HUD", "Toggle the live FPS / Working Set RAM / Gateway RTT overlay at runtime.", state.settings.show_runtime_debug_hud, "show_runtime_debug_hud");

        // Live Native Runtime Diagnostics Card (real dynamic OS metrics!)
        PROCESS_MEMORY_COUNTERS pmc{};
        double ram_mb = 0.0;
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
            ram_mb = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
        }
        char diag[256]{};
        std::snprintf(diag, sizeof(diag),
                      "Engine: Pure Win32 + Direct2D + DirectWrite + WIC + WinHTTP + WASAPI\n"
                      "Memory: %.1f MB Working Set   |   FPS: %.0f (%.2f ms/frame)\n"
                      "Gateway: %s (%d ms RTT)   |   Cached CDN Images: %zu",
                      ram_mb, state.debug_fps, state.debug_frame_ms,
                      state.live_connected ? "Live Connected" : "Offline Fixture Mode",
                      state.gateway_ping_ms, images_ ? images_->CachedImageCount() : 0);
        D2D1_RECT_F dcard = D2D1::RectF(cx, cy, cx + cw, cy + 84.0f);
        if (inView(dcard.top, dcard.bottom)) {
            FillRoundRect(dcard, 8.0f, p.chrome_bg);
            DrawRoundRect(dcard, 8.0f, p.border, 1.0f);
            DrawTextSimple(diag, D2D1::RectF(dcard.left + 14.0f, dcard.top + 10.0f, dcard.right - 14.0f, dcard.bottom - 8.0f),
                           fmt_mono_.Get(), ColorFromHex(0x57F287));
        }
        cy += 98.0f;

    } else if (tab == SettingsTabId::Keybinds) {
        sectionHeader("Keybinds");
        drawToggleRow("Enable Global Keybinds", "Allow keyboard shortcuts while using Discord Native C++.", state.settings.global_keybinds_enabled, "global_keybinds_enabled");
        divider();
        for (size_t i = 0; i < state.settings.keybinds.size(); ++i) {
            const auto& kb = state.settings.keybinds[i];
            D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 46.0f);
            if (inView(row.top, row.bottom)) {
                FillRoundRect(row, 6.0f, p.input_bg);
                DrawRoundRect(row, 6.0f, p.border, 1.0f);
                DrawTextSimple(kb.action, D2D1::RectF(row.left + 14.0f, row.top, row.left + 260.0f, row.bottom), fmt_body_nowrap_.Get(), p.text_primary);
                D2D1_RECT_F kbadge = D2D1::RectF(row.right - 220.0f, row.top + 9.0f, row.right - 64.0f, row.bottom - 9.0f);
                FillRoundRect(kbadge, 5.0f, p.chrome_bg);
                DrawRoundRect(kbadge, 5.0f, p.border, 1.0f);
                DrawTextSimple(kb.shortcut, kbadge, fmt_mono_.Get(), kb.enabled ? p.text_primary : p.text_muted);
                D2D1_RECT_F sw = D2D1::RectF(row.right - 50.0f, row.top + 12.0f, row.right - 10.0f, row.top + 34.0f);
                FillRoundRect(sw, 11.0f, kb.enabled ? p.green : ColorFromHex(0x72767D));
                float kx = kb.enabled ? (sw.right - 10.0f) : (sw.left + 10.0f);
                brush_->SetColor(D2D1::ColorF(D2D1::ColorF::White));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, (sw.top + sw.bottom) * 0.5f), 8.0f, 8.0f), brush_.Get());
                AddHit(sw, "settings_toggle_keybind", std::to_string(i));
            }
            cy += 54.0f;
        }

    } else if (tab == SettingsTabId::LanguageTime) {
        sectionHeader("Language");
        struct LangItem { const char* code; const char* native; const char* english; };
        static const LangItem kLangs[] = {
            {"en-US", "English, US", "English, US"},
            {"en-GB", "English, UK", "English, UK"},
            {"es-ES", "Español", "Spanish"},
            {"fr",    "Français", "French"},
            {"de",    "Deutsch", "German"},
            {"pt-BR", "Português do Brasil", "Portuguese, Brazilian"},
            {"ja",    "日本語", "Japanese"},
            {"ko",    "한국어", "Korean"},
            {"zh-CN", "中文", "Chinese (Simplified)"},
            {"ru",    "Русский", "Russian"},
            {"tr",    "Türkçe", "Turkish"},
            {"ar",    "العربية", "Arabic"},
        };
        for (const auto& l : kLangs) {
            bool sel = (state.settings.locale == l.code);
            D2D1_RECT_F row = D2D1::RectF(cx, cy, cx + cw, cy + 40.0f);
            if (inView(row.top, row.bottom)) {
                bool hvr = PtInRectF(row, mx, my) && my >= rhdr.bottom && my <= my1;
                FillRoundRect(row, 6.0f, sel ? p.active_bg : (hvr ? p.hover_bg : p.input_bg));
                DrawRoundRect(row, 6.0f, sel ? p.blurple : p.border, sel ? 1.4f : 1.0f);
                DrawTextSimple(l.native, D2D1::RectF(row.left + 14.0f, row.top, row.left + 260.0f, row.bottom), fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(l.english, D2D1::RectF(row.left + 260.0f, row.top, row.right - 44.0f, row.bottom), fmt_small_nowrap_.Get(), p.text_muted);
                if (sel) {
                    DrawTextSimple("✓", D2D1::RectF(row.right - 34.0f, row.top, row.right - 8.0f, row.bottom), fmt_center_bold_.Get(), p.blurple);
                }
                AddHit(row, "settings_str", "locale", l.code);
            }
            cy += 46.0f;
        }
        divider();
        sectionHeader("Time Format");
        if (inView(cy, cy + 24.0f)) {
            DrawTextSimple("Detected Windows Timezone: " + GetSystemTimezoneLabel(),
                           D2D1::RectF(cx, cy, cx + cw, cy + 20.0f), fmt_small_nowrap_.Get(), p.text_secondary);
        }
        cy += 28.0f;
        drawRadioCard("Auto", "Match your language and Windows regional setting.", state.settings.time_format == 0, "time_format", 0);
        drawRadioCard("12-hour", "Display timestamps as 2:30 PM.", state.settings.time_format == 1, "time_format", 1);
        drawRadioCard("24-hour", "Display timestamps as 14:30.", state.settings.time_format == 2, "time_format", 2);

    } else if (tab == SettingsTabId::ActivityPrivacy) {
        sectionHeader("Activity Privacy");
        drawToggleRow("Share your detected activities with others", "Display your currently running game or application on your profile.", state.settings.show_current_game, "show_current_game");
        drawToggleRow("Share your activity status by default when joining large servers", "Allow members of newly joined large servers to see your current activity.", state.settings.share_activity_large_servers, "share_activity_large_servers");
        drawToggleRow("Allow friends to join your game", "Let friends join your active Rich Presence game session without an invite.", state.settings.allow_friends_join_game, "allow_friends_join_game");
        drawToggleRow("Allow voice channel participants to join your game", "Let people in the same voice channel join your active game session.", state.settings.allow_voice_join_game, "allow_voice_join_game");

    } else if (tab == SettingsTabId::RegisteredGames) {
        sectionHeader("Registered Games");
        if (!state.rpc_activity_name.empty()) {
            drawInfoBanner("Now Playing (via local discord-ipc-0): " + state.rpc_activity_name +
                           (state.rpc_activity_details.empty() ? "" : (" — " + state.rpc_activity_details)),
                           0x1D2D22, 0x23A55A, 0x23A55A, "▶");
        } else {
            drawInfoBanner("No game detected. Games integrating discord_game_sdk or discord-ipc-0 will appear here automatically.",
                           0x1C2135, 0x2D3659, 0x5865F2, "i");
        }
        if (inView(cy, cy + 36.0f)) {
            DrawTextSimple("Discord Native C++ listens on \\\\.\\pipe\\discord-ipc-0 for live Rich Presence and connects with discord_game_sdk_x64.dll.",
                           D2D1::RectF(cx, cy, cx + cw, cy + 36.0f), fmt_small_.Get(), p.text_muted);
        }
        cy += 44.0f;

    } else if (tab == SettingsTabId::GameOverlay) {
        sectionHeader("Game Overlay");
        drawToggleRow("Enable in-game overlay", "Render voice status and chat notifications over DXGI/OpenGL games via discord_overlay_sdk & DiscordHook.", state.settings.overlay_enabled, "overlay_enabled");
        if (inView(cy, cy + 40.0f)) {
            DrawTextSimple("Overlay Lock Hotkey", D2D1::RectF(cx, cy, cx + 260.0f, cy + 34.0f), fmt_body_nowrap_.Get(), p.text_primary);
            D2D1_RECT_F hk = D2D1::RectF(cx + cw - 150.0f, cy + 2.0f, cx + cw, cy + 34.0f);
            FillRoundRect(hk, 6.0f, p.chrome_bg);
            DrawRoundRect(hk, 6.0f, p.border, 1.0f);
            DrawTextSimple(state.settings.overlay_hotkey, hk, fmt_mono_.Get(), p.text_primary);
        }
        cy += 48.0f;

        divider();
        if (inView(cy, cy + 20.0f)) DrawTextSimple("AVATAR SIZE", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Large", "Show large speaker avatars in the overlay.", state.settings.overlay_avatar_size == 0, "overlay_avatar_size", 0);
        drawRadioCard("Small", "Show compact speaker avatars.", state.settings.overlay_avatar_size == 1, "overlay_avatar_size", 1);

        if (inView(cy, cy + 20.0f)) DrawTextSimple("DISPLAY NAMES", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
        cy += 24.0f;
        drawRadioCard("Always", "", state.settings.overlay_display_names == 0, "overlay_display_names", 0);
        drawRadioCard("Only While Speaking", "", state.settings.overlay_display_names == 1, "overlay_display_names", 1);
        drawRadioCard("Never", "", state.settings.overlay_display_names == 2, "overlay_display_names", 2);

        divider();
        drawToggleRow("Show Text Chat Notifications", "Show message popups in your chosen corner while in game.", state.settings.overlay_show_chat_notifs, "overlay_show_chat_notifs");
        if (inView(cy, cy + 110.0f)) {
            DrawTextSimple("OVERLAY NOTIFICATIONS POSITION", D2D1::RectF(cx, cy, cx + cw, cy + 18.0f), fmt_category_.Get(), p.text_muted);
            D2D1_RECT_F mon = D2D1::RectF(cx, cy + 24.0f, cx + 190.0f, cy + 104.0f);
            FillRoundRect(mon, 8.0f, p.chrome_bg);
            DrawRoundRect(mon, 8.0f, p.border, 1.2f);
            const D2D1_RECT_F corners[4] = {
                D2D1::RectF(mon.left + 8.0f, mon.top + 8.0f, mon.left + 58.0f, mon.top + 32.0f),
                D2D1::RectF(mon.right - 58.0f, mon.top + 8.0f, mon.right - 8.0f, mon.top + 32.0f),
                D2D1::RectF(mon.left + 8.0f, mon.bottom - 32.0f, mon.left + 58.0f, mon.bottom - 8.0f),
                D2D1::RectF(mon.right - 58.0f, mon.bottom - 32.0f, mon.right - 8.0f, mon.bottom - 8.0f),
            };
            for (int c = 0; c < 4; ++c) {
                bool sel = (state.settings.overlay_notif_corner == c);
                FillRoundRect(corners[c], 4.0f, sel ? p.blurple : p.active_bg);
                AddHit(corners[c], "settings_int", "overlay_notif_corner", std::to_string(c));
            }
        }
        cy += 120.0f;
    }

    // Update layout-derived scroll bounds & scroll-spy active anchor!
    float total_content_h = (cy - (content_top - state.settings_scroll_offset)) + 48.0f;
    state.settings_max_scroll = (std::max)(0.0f, total_content_h - view_h);
    if (state.settings_scroll_offset > state.settings_max_scroll) {
        state.settings_scroll_offset = state.settings_max_scroll;
    }
    if (!state.settings_ordered_anchors.empty()) {
        std::string active_anc = state.settings_ordered_anchors[0].first;
        for (const auto& kv : state.settings_ordered_anchors) {
            if (state.settings_scroll_offset + 28.0f >= kv.second) {
                active_anc = kv.first;
            }
        }
        state.settings_active_anchor = active_anc;
    }

    // Render any open dropdown menu LAST so it floats cleanly above all rows!
    if (has_open_dd && !open_dd.options.empty()) {
        float item_h = 34.0f;
        float pop_h = (std::min)(220.0f, static_cast<float>(open_dd.options.size()) * item_h + 8.0f);
        float pop_y = open_dd.anchor.bottom + 4.0f;
        if (pop_y + pop_h > my1 - 8.0f) pop_y = (std::max)(rhdr.bottom + 6.0f, open_dd.anchor.top - pop_h - 4.0f);
        D2D1_RECT_F pop = D2D1::RectF(open_dd.anchor.left, pop_y, open_dd.anchor.right, pop_y + pop_h);
        FillRoundRect(pop, 6.0f, p.chrome_bg);
        DrawRoundRect(pop, 6.0f, p.blurple, 1.2f);
        for (size_t i = 0; i < open_dd.options.size(); ++i) {
            float oy = pop.top + 4.0f + static_cast<float>(i) * item_h;
            if (oy + item_h > pop.bottom) break;
            D2D1_RECT_F orow = D2D1::RectF(pop.left + 4.0f, oy, pop.right - 4.0f, oy + item_h - 2.0f);
            bool sel = (static_cast<int>(i) == open_dd.selected_idx);
            if (sel || PtInRectF(orow, mx, my)) FillRoundRect(orow, 4.0f, sel ? p.active_bg : p.hover_bg);
            DrawTextSimple(open_dd.options[i], D2D1::RectF(orow.left + 10.0f, orow.top, orow.right - 28.0f, orow.bottom),
                           fmt_body_nowrap_.Get(), p.text_primary);
            if (sel) DrawTextSimple("✓", D2D1::RectF(orow.right - 26.0f, orow.top, orow.right - 6.0f, orow.bottom), fmt_center_bold_.Get(), p.blurple);
            AddHit(orow, "settings_dd_select", open_dd.action, std::to_string(i));
        }
    }

    rt_->PopAxisAlignedClip();

    // Right pane slim scrollbar
    if (state.settings_max_scroll > 1.0f) {
        float thumb_h = (std::max)(28.0f, view_h * (view_h / (view_h + state.settings_max_scroll)));
        float ratio = state.settings_scroll_offset / state.settings_max_scroll;
        float ty = rhdr.bottom + 4.0f + ratio * (view_h - thumb_h - 8.0f);
        FillRoundRect(D2D1::RectF(mx1 - 7.0f, ty, mx1 - 3.0f, ty + thumb_h), 2.0f, ColorFromHex(0x3F4147));
    }
}

} // namespace discord

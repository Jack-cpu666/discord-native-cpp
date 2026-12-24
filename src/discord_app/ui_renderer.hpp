// 1-to-1 Direct2D + DirectWrite 2026 Discord Desktop Visual Refresh Renderer.
// Exact obsidian palette (#121214 / #1A1A1E / #1E1F22 / #222327), exact IDWriteTextLayout height measurement,
// inline image attachments, file attachment cards, rich link embeds with thumbnails, clickable blue URLs,
// DM avatars & Group DM counts, floating bottom user card, 2026 Settings layout, and optional debug.hpp HUD.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <vector>

#include "debug.hpp"
#include "image_cache.hpp"
#include "models.hpp"

namespace discord {

struct HitRegion {
    D2D1_RECT_F rect{};
    std::string action;
    std::string param1;
    std::string param2;
};

struct ThemePalette {
    D2D1_COLOR_F chrome_bg;     // #121214 (titlebar, guild rail, channel sidebar, settings nav)
    D2D1_COLOR_F chat_bg;       // #1A1A1E (chat pane, settings right pane)
    D2D1_COLOR_F card_bg;       // #1E1F22 (floating user panel, search inputs)
    D2D1_COLOR_F input_bg;      // #222327 (composer, embeds, attachment cards)
    D2D1_COLOR_F hover_bg;      // #232429
    D2D1_COLOR_F active_bg;     // #28292F
    D2D1_COLOR_F border;        // #26272C
    D2D1_COLOR_F text_primary;  // #F2F3F5
    D2D1_COLOR_F text_secondary;// #B5BAC1
    D2D1_COLOR_F text_muted;    // #80848E
    D2D1_COLOR_F link_blue;     // #00A8FC
    D2D1_COLOR_F blurple;       // #5865F2
    D2D1_COLOR_F green;         // #23A55A
    D2D1_COLOR_F yellow;        // #F0B232
    D2D1_COLOR_F red;           // #F23F43
};

class DiscordUiRenderer {
public:
    DiscordUiRenderer() = default;
    ~DiscordUiRenderer() = default;

    bool Initialize(HWND hwnd, ImageCache* image_cache);
    void Resize(UINT width, UINT height);
    void Render(AppState& state, float mouse_x, float mouse_y, bool caret_visible);

    const HitRegion* HitTest(float x, float y) const;
    bool HitTestSelectableText(float x, float y, std::string& out_key, std::wstring& out_text, uint32_t& out_pos) const;
    bool HitTestSelectableBlock(const std::string& key, float x, float y, uint32_t& out_pos) const;
    bool IsOverSelectableText(float x, float y) const;
    std::string HitTestMessageRow(float x, float y) const;
    bool SaveWindowBmp(AppState& state, const std::wstring& path);

    static constexpr float kTitleBarH = 32.0f;
    static constexpr float kGuildRailW = 72.0f;
    static constexpr float kSidebarW = 240.0f;
    static constexpr float kMemberListW = 240.0f;
    static constexpr float kHeaderH = 48.0f;
    static constexpr float kUserCardH = 56.0f;

private:
    bool EnsureDeviceResources();
    void DiscardDeviceResources();
    static ThemePalette GetPalette(ThemeMode mode);
    static D2D1_COLOR_F ColorFromHex(uint32_t rgb, float alpha = 1.0f);
    static std::wstring Utf8ToWide(const std::string& s);

    void AddHit(D2D1_RECT_F r, std::string action, std::string p1 = "", std::string p2 = "");
    void FillRoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F col);
    void DrawRoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F col, float stroke = 1.0f);
    void DrawTextSimple(const std::string& text, D2D1_RECT_F r, IDWriteTextFormat* fmt, D2D1_COLOR_F col);
    float MeasureTextHeight(const std::string& text, float max_width, IDWriteTextFormat* fmt);
    float DrawRichMessageText(const std::string& text, float x, float y, float max_w, const ThemePalette& p,
                              std::string& out_first_url, IDWriteTextFormat* fmt_override = nullptr,
                              const D2D1_COLOR_F* col_override = nullptr,
                              const std::string& block_key = "", const AppState* sel_state = nullptr);
    void DrawAvatar(float cx, float cy, float radius, uint32_t bg_rgb, const std::string& initials,
                    const std::string& cdn_path, bool show_status, PresenceStatus status,
                    D2D1_COLOR_F cutout_bg, bool speaking_ring = false);
    void DrawClydeLogo(float cx, float cy, float scale, D2D1_COLOR_F col, D2D1_COLOR_F eye_col);
    void DrawMicIcon(float cx, float cy, bool muted, D2D1_COLOR_F col, D2D1_COLOR_F red);
    void DrawHeadsetIcon(float cx, float cy, bool deafened, D2D1_COLOR_F col, D2D1_COLOR_F red);
    void DrawGearIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawSpeakerIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawMembersIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawPinIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawSearchIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawSmileyIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawPhoneIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawVideoIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawFileIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawGiftIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawEnvelopeIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawNitroIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawShopIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawFamilyIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawQuestIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawPersonIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawShieldIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawBellIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawPaletteIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawKeyboardIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawGlobeIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawInboxIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawHelpIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawStickerIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawChatBubbleIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawGamepadIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawFolderIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawMegaphoneIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawReplyArrowIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawForwardArrowIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawMoreDotsIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawCopyIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawBookmarkIcon(float cx, float cy, bool filled, D2D1_COLOR_F col);
    void DrawClockIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawAppsIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawLinkIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawFlagIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawBoostGemIcon(float cx, float cy, D2D1_COLOR_F col);
    void DrawQrGraphic(float x0, float y0, float size, const AppState& state);
    void DrawAvatarDecoration(float cx, float cy, float radius, const AvatarDecorationItem& item, float anim_time, bool animate);
    void DrawCdnAvatarDecoration(float cx, float cy, float radius, const std::string& cdn_path);
    void DrawProfileEffect(D2D1_RECT_F card_rc, const ProfileEffectItem& fx, float anim_time, bool animate);

    void RenderIntoCurrentTarget(AppState& state, float mouse_x, float mouse_y, bool caret_visible);
    void RenderTitleBar(const AppState& state, const ThemePalette& p, float w, float mx, float my);
    void RenderSplashScreen(const AppState& state, const ThemePalette& p, float w, float h);
    void RenderFullLoginScreen(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my, bool caret_visible);
    void RenderGuildRail(const AppState& state, const ThemePalette& p, float h, float mx, float my);
    void RenderChannelSidebar(const AppState& state, const ThemePalette& p, float h, float mx, float my);
    void RenderFloatingUserCard(const AppState& state, const ThemePalette& p, float h, float mx, float my);
    void RenderFriendsView(const AppState& state, const ThemePalette& p, float x0, float w, float h, float mx, float my);
    void RenderCustomizationView(AppState& state, const ThemePalette& p, float x0, float w, float h, float mx, float my, bool caret_visible);
    void RenderChatArea(const AppState& state, const ThemePalette& p, float x0, float full_w, float body_w, float h, float mx, float my, bool caret_visible);
    void RenderMemberList(const AppState& state, const ThemePalette& p, float x0, float h, float mx, float my);
    void RenderSettingsModal(AppState& state, const ThemePalette& p, float w, float h, float mx, float my);
    void RenderQuickSwitcher(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my);
    void RenderNewMessageModal(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my);
    void RenderProfilePopover(const AppState& state, const ThemePalette& p, float h, float mx, float my);
    void RenderMessageContextMenu(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my);
    void RenderToastNotification(const AppState& state, const ThemePalette& p, float w, float h);
    void RenderEmojiPicker(const ThemePalette& p, float right_x, float bottom_y, float mx, float my);
    void RenderDebugHud(const AppState& state, float w);

    HWND hwnd_ = nullptr;
    ImageCache* images_ = nullptr;
    UINT width_ = 1280;
    UINT height_ = 800;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwnd_rt_;
    ID2D1RenderTarget* rt_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;

    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_title_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_big_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_section_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_header_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_category_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_body_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_body_bold_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_body_nowrap_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_small_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_small_nowrap_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_center_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_center_bold_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_right_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_badge_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt_mono_;

    struct SelectableTextBlock {
        std::string key;
        std::wstring clean_text;
        D2D1_RECT_F bounds{};
        float origin_x = 0.0f;
        float origin_y = 0.0f;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    };
    struct MessageRowHit {
        std::string msg_id;
        D2D1_RECT_F rect{};
    };

    std::vector<HitRegion> hits_;
    std::vector<SelectableTextBlock> text_blocks_;
    std::vector<MessageRowHit> msg_rows_;
};

} // namespace discord

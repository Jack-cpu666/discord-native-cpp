// 1-to-1 Direct2D + DirectWrite 2026 Discord Desktop Visual Refresh Renderer.
#include "ui_renderer.hpp"

#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "psapi.lib")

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

static D2D1_COLOR_F StatusColor(PresenceStatus s) {
    switch (s) {
        case PresenceStatus::Online:  return D2D1::ColorF(0x23A55A);
        case PresenceStatus::Idle:    return D2D1::ColorF(0xF0B232);
        case PresenceStatus::Dnd:     return D2D1::ColorF(0xF23F43);
        case PresenceStatus::Offline: return D2D1::ColorF(0x80848E);
    }
    return D2D1::ColorF(0x23A55A);
}

static const char* StatusLabel(PresenceStatus s) {
    switch (s) {
        case PresenceStatus::Online:  return "Online";
        case PresenceStatus::Idle:    return "Idle";
        case PresenceStatus::Dnd:     return "Do Not Disturb";
        case PresenceStatus::Offline: return "Invisible";
    }
    return "Online";
}

static const char* FriendStatusLabel(PresenceStatus s) {
    switch (s) {
        case PresenceStatus::Online:  return "Online";
        case PresenceStatus::Idle:    return "Idle";
        case PresenceStatus::Dnd:     return "Do Not Disturb";
        case PresenceStatus::Offline: return "Offline";
    }
    return "Offline";
}

static std::string FormatBytes(uint64_t bytes) {
    char buf[32]{};
    if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    }
    return buf;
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

} // namespace

D2D1_COLOR_F DiscordUiRenderer::ColorFromHex(uint32_t rgb, float alpha) {
    return D2D1::ColorF(
        ((rgb >> 16) & 0xFF) / 255.0f,
        ((rgb >> 8) & 0xFF) / 255.0f,
        (rgb & 0xFF) / 255.0f,
        alpha);
}

ThemePalette DiscordUiRenderer::GetPalette(ThemeMode mode) {
    if (mode == ThemeMode::Light) {
        return {
            ColorFromHex(0xF2F3F5), ColorFromHex(0xFFFFFF), ColorFromHex(0xEBEDEF),
            ColorFromHex(0xEBEDEF), ColorFromHex(0xE3E5E8), ColorFromHex(0xD4D7DC),
            ColorFromHex(0xDCDDDE), ColorFromHex(0x060607), ColorFromHex(0x4E5058),
            ColorFromHex(0x5C5E66), ColorFromHex(0x006CE7), ColorFromHex(0x5865F2),
            ColorFromHex(0x23A55A), ColorFromHex(0xF0B232), ColorFromHex(0xDA373C),
        };
    }
    if (mode == ThemeMode::Ash) {
        return {
            ColorFromHex(0x2B2D31), ColorFromHex(0x313338), ColorFromHex(0x232428),
            ColorFromHex(0x383A40), ColorFromHex(0x35373C), ColorFromHex(0x404249),
            ColorFromHex(0x3F4147), ColorFromHex(0xF2F3F5), ColorFromHex(0xB5BAC1),
            ColorFromHex(0x949BA4), ColorFromHex(0x00A8FC), ColorFromHex(0x5865F2),
            ColorFromHex(0x23A55A), ColorFromHex(0xF0B232), ColorFromHex(0xF23F43),
        };
    }
    if (mode == ThemeMode::Midnight) {
        return {
            ColorFromHex(0x070709), ColorFromHex(0x070709), ColorFromHex(0x111216),
            ColorFromHex(0x111216), ColorFromHex(0x18191F), ColorFromHex(0x202229),
            ColorFromHex(0x1A1B20), ColorFromHex(0xF2F3F5), ColorFromHex(0xB5BAC1),
            ColorFromHex(0x7E828C), ColorFromHex(0x00A8FC), ColorFromHex(0x5865F2),
            ColorFromHex(0x23A55A), ColorFromHex(0xF0B232), ColorFromHex(0xF23F43),
        };
    }
    // Exact 2026 Discord Desktop Visual Refresh Dark Palette (sampled 1:1 from live Discord)
    return {
        ColorFromHex(0x121214), // chrome_bg (titlebar, guild rail, sidebar, settings nav)
        ColorFromHex(0x1A1A1E), // chat_bg & settings right pane
        ColorFromHex(0x1E1F22), // card_bg (floating user panel, search inputs)
        ColorFromHex(0x222327), // input_bg (composer, embeds, attachment cards)
        ColorFromHex(0x202126), // hover_bg
        ColorFromHex(0x28292F), // active_bg
        ColorFromHex(0x26272D), // border / 1px hairlines
        ColorFromHex(0xF2F3F5), // text_primary
        ColorFromHex(0xB5BAC1), // text_secondary
        ColorFromHex(0x80848E), // text_muted
        ColorFromHex(0x00A8FC), // link_blue
        ColorFromHex(0x5865F2), // blurple
        ColorFromHex(0x23A55A), // green
        ColorFromHex(0xF0B232), // yellow
        ColorFromHex(0xF23F43), // red
    };
}

std::wstring DiscordUiRenderer::Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

bool DiscordUiRenderer::Initialize(HWND hwnd, ImageCache* image_cache) {
    hwnd_ = hwnd;
    images_ = image_cache;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_factory_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) return false;

    auto makeFmt = [&](const wchar_t* family, DWRITE_FONT_WEIGHT weight, float size,
                       DWRITE_TEXT_ALIGNMENT halign, DWRITE_PARAGRAPH_ALIGNMENT valign,
                       bool nowrap, Microsoft::WRL::ComPtr<IDWriteTextFormat>& out) {
        dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                  size, L"en-us", out.GetAddressOf());
        if (out) {
            out->SetTextAlignment(halign);
            out->SetParagraphAlignment(valign);
            out->SetWordWrapping(nowrap ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
            if (nowrap) {
                DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
                dwrite_->CreateEllipsisTrimmingSign(out.Get(), ellipsis.GetAddressOf());
                out->SetTrimming(&trim, ellipsis.Get());
            }
        }
    };

    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 13.0f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_title_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_BOLD, 24.0f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, fmt_big_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 19.0f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_section_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 15.0f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_header_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 11.5f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_category_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 14.5f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, fmt_body_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 14.5f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, fmt_body_bold_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_MEDIUM, 14.0f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_body_nowrap_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 12.5f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, fmt_small_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 12.0f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_small_nowrap_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 13.5f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, fmt_center_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 13.5f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_center_bold_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 13.5f, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_right_);
    makeFmt(L"Segoe UI", DWRITE_FONT_WEIGHT_BOLD, 10.0f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true, fmt_badge_);
    makeFmt(L"Consolas", DWRITE_FONT_WEIGHT_NORMAL, 12.5f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, fmt_mono_);

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    width_ = static_cast<UINT>((std::max)(1L, rc.right - rc.left));
    height_ = static_cast<UINT>((std::max)(1L, rc.bottom - rc.top));
    return EnsureDeviceResources();
}

bool DiscordUiRenderer::EnsureDeviceResources() {
    if (hwnd_rt_) { rt_ = hwnd_rt_.Get(); return true; }
    D2D1_SIZE_U sz = D2D1::SizeU(width_, height_);
    if (FAILED(d2d_factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
                                                    D2D1::HwndRenderTargetProperties(hwnd_, sz),
                                                    hwnd_rt_.GetAddressOf()))) return false;
    rt_ = hwnd_rt_.Get();
    rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), brush_.GetAddressOf());
    return true;
}

void DiscordUiRenderer::DiscardDeviceResources() {
    if (images_) images_->ClearBitmaps();
    brush_.Reset();
    hwnd_rt_.Reset();
    rt_ = nullptr;
}

void DiscordUiRenderer::Resize(UINT width, UINT height) {
    width_ = (std::max)(1u, width);
    height_ = (std::max)(1u, height);
    if (hwnd_rt_) hwnd_rt_->Resize(D2D1::SizeU(width_, height_));
}

void DiscordUiRenderer::AddHit(D2D1_RECT_F r, std::string action, std::string p1, std::string p2) {
    hits_.push_back({r, std::move(action), std::move(p1), std::move(p2)});
}

const HitRegion* DiscordUiRenderer::HitTest(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (PtInRectF(it->rect, x, y)) return &(*it);
    }
    return nullptr;
}

bool DiscordUiRenderer::HitTestSelectableText(float x, float y, std::string& out_key, std::wstring& out_text, uint32_t& out_pos) const {
    for (auto it = text_blocks_.rbegin(); it != text_blocks_.rend(); ++it) {
        if (!it->layout) continue;
        D2D1_RECT_F pad = D2D1::RectF(it->bounds.left - 3.0f, it->bounds.top - 2.0f, it->bounds.right + 6.0f, it->bounds.bottom + 2.0f);
        if (!PtInRectF(pad, x, y)) continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS htm{};
        if (SUCCEEDED(it->layout->HitTestPoint(x - it->origin_x, y - it->origin_y, &trailing, &inside, &htm))) {
            out_key = it->key;
            out_text = it->clean_text;
            uint32_t pos = htm.textPosition + (trailing ? 1u : 0u);
            if (pos > static_cast<uint32_t>(it->clean_text.size())) pos = static_cast<uint32_t>(it->clean_text.size());
            out_pos = pos;
            return true;
        }
    }
    return false;
}

bool DiscordUiRenderer::HitTestSelectableBlock(const std::string& key, float x, float y, uint32_t& out_pos) const {
    for (const auto& b : text_blocks_) {
        if (b.key != key || !b.layout) continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS htm{};
        if (SUCCEEDED(b.layout->HitTestPoint(x - b.origin_x, y - b.origin_y, &trailing, &inside, &htm))) {
            uint32_t pos = htm.textPosition + (trailing ? 1u : 0u);
            if (pos > static_cast<uint32_t>(b.clean_text.size())) pos = static_cast<uint32_t>(b.clean_text.size());
            out_pos = pos;
            return true;
        }
    }
    return false;
}

bool DiscordUiRenderer::IsOverSelectableText(float x, float y) const {
    for (auto it = text_blocks_.rbegin(); it != text_blocks_.rend(); ++it) {
        if (PtInRectF(it->bounds, x, y)) return true;
    }
    return false;
}

std::string DiscordUiRenderer::HitTestMessageRow(float x, float y) const {
    for (auto it = msg_rows_.rbegin(); it != msg_rows_.rend(); ++it) {
        if (PtInRectF(it->rect, x, y)) return it->msg_id;
    }
    return {};
}

void DiscordUiRenderer::FillRoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush_.Get());
}

void DiscordUiRenderer::DrawRoundRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F col, float stroke) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush_.Get(), stroke);
}

void DiscordUiRenderer::DrawTextSimple(const std::string& text, D2D1_RECT_F r, IDWriteTextFormat* fmt, D2D1_COLOR_F col) {
    if (!fmt || text.empty()) return;
    std::wstring w = Utf8ToWide(text);
    brush_->SetColor(col);
    rt_->DrawTextW(w.c_str(), static_cast<UINT32>(w.size()), fmt, r, brush_.Get(),
                   D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

float DiscordUiRenderer::MeasureTextHeight(const std::string& text, float max_width, IDWriteTextFormat* fmt) {
    if (!dwrite_ || !fmt || text.empty()) return 0.0f;
    std::wstring w = Utf8ToWide(StripMessageSentinels(text));
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(w.c_str(), static_cast<UINT32>(w.size()),
                                         fmt, (std::max)(40.0f, max_width), 4000.0f, layout.GetAddressOf())) || !layout) {
        return 20.0f;
    }
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return std::ceil(m.height);
}

float DiscordUiRenderer::DrawRichMessageText(const std::string& text, float x, float y, float max_w,
                                             const ThemePalette& p, std::string& out_first_url,
                                             IDWriteTextFormat* fmt_override, const D2D1_COLOR_F* col_override,
                                             const std::string& block_key, const AppState* sel_state) {
    IDWriteTextFormat* use_fmt = fmt_override ? fmt_override : fmt_body_.Get();
    if (!dwrite_ || !use_fmt || text.empty()) return 0.0f;

    // Parse \x1E@Mention\x1F, **bold**, `code`, <:emoji:id>, https:// URLs, and @everyone/@here mentions
    std::wstring src = Utf8ToWide(text);
    std::wstring clean;
    clean.reserve(src.size());

    struct Span { UINT32 start; UINT32 len; int kind; std::string url; }; // 1=bold, 2=code, 3=url, 4=mention
    std::vector<Span> spans;

    size_t i = 0;
    while (i < src.size()) {
        if (src[i] == L'\x1E') {
            size_t end = src.find(L'\x1F', i + 1);
            if (end != std::wstring::npos && end > i + 1) {
                UINT32 s = static_cast<UINT32>(clean.size());
                clean.append(src, i + 1, end - (i + 1));
                spans.push_back({s, static_cast<UINT32>(clean.size()) - s, 4, {}});
                i = end + 1;
                continue;
            }
            ++i;
            continue;
        }
        if (src[i] == L'\x1F') { ++i; continue; }
        if (i + 1 < src.size() && src[i] == L'*' && src[i + 1] == L'*') {
            size_t end = src.find(L"**", i + 2);
            if (end != std::wstring::npos && end > i + 2) {
                UINT32 s = static_cast<UINT32>(clean.size());
                clean.append(src, i + 2, end - (i + 2));
                spans.push_back({s, static_cast<UINT32>(clean.size()) - s, 1, {}});
                i = end + 2;
                continue;
            }
        }
        if (src[i] == L'`') {
            size_t end = src.find(L'`', i + 1);
            if (end != std::wstring::npos && end > i + 1) {
                UINT32 s = static_cast<UINT32>(clean.size());
                clean.append(src, i + 1, end - (i + 1));
                spans.push_back({s, static_cast<UINT32>(clean.size()) - s, 2, {}});
                i = end + 1;
                continue;
            }
        }
        // Clean Discord custom inline emoji markup <:name:id> or <a:name:id> into :name:
        if (src[i] == L'<' && i + 3 < src.size() && (src[i + 1] == L':' || (src[i + 1] == L'a' && src[i + 2] == L':'))) {
            size_t c1 = (src[i + 1] == L':') ? (i + 1) : (i + 2);
            size_t c2 = src.find(L':', c1 + 1);
            size_t gt = (c2 != std::wstring::npos) ? src.find(L'>', c2 + 1) : std::wstring::npos;
            if (c2 != std::wstring::npos && gt != std::wstring::npos && c2 > c1 + 1 && gt - c2 <= 24) {
                clean.push_back(L':');
                clean.append(src, c1 + 1, c2 - (c1 + 1));
                clean.push_back(L':');
                i = gt + 1;
                continue;
            }
        }
        if (src.compare(i, 9, L"@everyone") == 0 || src.compare(i, 5, L"@here") == 0) {
            size_t mlen = (src.compare(i, 9, L"@everyone") == 0) ? 9 : 5;
            UINT32 s = static_cast<UINT32>(clean.size());
            clean.append(src, i, mlen);
            spans.push_back({s, static_cast<UINT32>(mlen), 4, {}});
            i += mlen;
            continue;
        }
        if ((src.compare(i, 8, L"https://") == 0) || (src.compare(i, 7, L"http://") == 0)) {
            size_t end = i;
            while (end < src.size() && src[end] != L' ' && src[end] != L'\n' && src[end] != L'\r' && src[end] != L'\t') {
                ++end;
            }
            UINT32 s = static_cast<UINT32>(clean.size());
            clean.append(src, i, end - i);
            std::string url_utf8;
            int ulen = WideCharToMultiByte(CP_UTF8, 0, &src[i], static_cast<int>(end - i), nullptr, 0, nullptr, nullptr);
            if (ulen > 0) {
                url_utf8.resize(ulen);
                WideCharToMultiByte(CP_UTF8, 0, &src[i], static_cast<int>(end - i), url_utf8.data(), ulen, nullptr, nullptr);
            }
            spans.push_back({s, static_cast<UINT32>(clean.size()) - s, 3, url_utf8});
            if (out_first_url.empty()) out_first_url = url_utf8;
            i = end;
            continue;
        }
        clean.push_back(src[i++]);
    }

    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(clean.c_str(), static_cast<UINT32>(clean.size()),
                                         use_fmt, (std::max)(40.0f, max_w), 4000.0f, layout.GetAddressOf())) || !layout) {
        return 20.0f;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> link_brush;
    rt_->CreateSolidColorBrush(p.link_blue, link_brush.GetAddressOf());
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mention_brush;
    rt_->CreateSolidColorBrush(ColorFromHex(0xC9CDFB), mention_brush.GetAddressOf());

    for (const auto& sp : spans) {
        DWRITE_TEXT_RANGE tr{sp.start, sp.len};
        if (sp.kind == 1) {
            layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, tr);
        } else if (sp.kind == 2) {
            layout->SetFontFamilyName(L"Consolas", tr);
            layout->SetFontSize(13.0f, tr);
            UINT32 actual = 0;
            layout->HitTestTextRange(sp.start, sp.len, x, y, nullptr, 0, &actual);
            if (actual > 0 && actual <= 8) {
                std::vector<DWRITE_HIT_TEST_METRICS> m(actual);
                if (SUCCEEDED(layout->HitTestTextRange(sp.start, sp.len, x, y, m.data(), actual, &actual))) {
                    for (UINT32 k = 0; k < actual; ++k) {
                        FillRoundRect(D2D1::RectF(m[k].left - 2.0f, m[k].top + 1.0f,
                                                  m[k].left + m[k].width + 2.0f, m[k].top + m[k].height - 1.0f),
                                      3.0f, p.chrome_bg);
                    }
                }
            }
        } else if (sp.kind == 3 && link_brush) {
            layout->SetDrawingEffect(link_brush.Get(), tr);
            if (!sp.url.empty()) {
                UINT32 actual = 0;
                layout->HitTestTextRange(sp.start, sp.len, x, y, nullptr, 0, &actual);
                if (actual > 0 && actual <= 8) {
                    std::vector<DWRITE_HIT_TEST_METRICS> m(actual);
                    if (SUCCEEDED(layout->HitTestTextRange(sp.start, sp.len, x, y, m.data(), actual, &actual))) {
                        for (UINT32 k = 0; k < actual; ++k) {
                            AddHit(D2D1::RectF(m[k].left, m[k].top, m[k].left + m[k].width, m[k].top + m[k].height),
                                   "open_url", sp.url);
                        }
                    }
                }
            }
        } else if (sp.kind == 4) {
            layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, tr);
            if (mention_brush) layout->SetDrawingEffect(mention_brush.Get(), tr);
            UINT32 actual = 0;
            layout->HitTestTextRange(sp.start, sp.len, x, y, nullptr, 0, &actual);
            if (actual > 0 && actual <= 6) {
                std::vector<DWRITE_HIT_TEST_METRICS> m(actual);
                if (SUCCEEDED(layout->HitTestTextRange(sp.start, sp.len, x, y, m.data(), actual, &actual))) {
                    for (UINT32 k = 0; k < actual; ++k) {
                        FillRoundRect(D2D1::RectF(m[k].left - 2.5f, m[k].top + 0.5f,
                                                  m[k].left + m[k].width + 2.5f, m[k].top + m[k].height - 0.5f),
                                      4.0f, ColorFromHex(0x5865F2, 0.30f));
                    }
                }
            }
        }
    }

    // Draw pixel-exact multi-line text selection highlight behind text!
    if (sel_state && sel_state->msg_sel_active && !block_key.empty() && sel_state->msg_sel_block_key == block_key) {
        UINT32 clen = static_cast<UINT32>(clean.size());
        UINT32 lo = (std::min)(clen, (std::min)(sel_state->msg_sel_anchor, sel_state->msg_sel_caret));
        UINT32 hi = (std::min)(clen, (std::max)(sel_state->msg_sel_anchor, sel_state->msg_sel_caret));
        if (lo < hi) {
            UINT32 actual = 0;
            layout->HitTestTextRange(lo, hi - lo, x, y, nullptr, 0, &actual);
            if (actual > 0 && actual <= 64) {
                std::vector<DWRITE_HIT_TEST_METRICS> sm(actual);
                if (SUCCEEDED(layout->HitTestTextRange(lo, hi - lo, x, y, sm.data(), actual, &actual))) {
                    brush_->SetColor(ColorFromHex(0x3B82F6, 0.44f));
                    for (UINT32 k = 0; k < actual; ++k) {
                        rt_->FillRectangle(D2D1::RectF(sm[k].left, sm[k].top, sm[k].left + sm[k].width, sm[k].top + sm[k].height), brush_.Get());
                    }
                }
            }
        }
    }

    DWRITE_TEXT_METRICS met{};
    layout->GetMetrics(&met);
    brush_->SetColor(col_override ? *col_override : p.text_primary);
    rt_->DrawTextLayout(D2D1::Point2F(x, y), layout.Get(), brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);

    if (!block_key.empty()) {
        text_blocks_.push_back({
            block_key,
            clean,
            D2D1::RectF(x, y, x + (std::max)(24.0f, (std::min)(max_w, met.width)), y + met.height),
            x, y,
            layout
        });
    }
    return std::ceil(met.height);
}

void DiscordUiRenderer::DrawAvatar(float cx, float cy, float radius, uint32_t bg_rgb, const std::string& initials,
                                   const std::string& cdn_path, bool show_status, PresenceStatus status,
                                   D2D1_COLOR_F cutout_bg, bool speaking_ring) {
    if (speaking_ring) {
        brush_->SetColor(ColorFromHex(0x23A55A));
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius + 2.5f, radius + 2.5f), brush_.Get(), 2.5f);
    }

    ID2D1Bitmap* cdn_bmp = (images_ && !cdn_path.empty()) ? images_->GetCdnImage(rt_, cdn_path) : nullptr;
    if (cdn_bmp) {
        Microsoft::WRL::ComPtr<ID2D1EllipseGeometry> clip_geo;
        if (SUCCEEDED(d2d_factory_->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), clip_geo.GetAddressOf()))) {
            Microsoft::WRL::ComPtr<ID2D1Layer> layer;
            if (SUCCEEDED(rt_->CreateLayer(layer.GetAddressOf()))) {
                rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), clip_geo.Get()), layer.Get());
                rt_->DrawBitmap(cdn_bmp, D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius));
                rt_->PopLayer();
            }
        }
    } else {
        D2D1_COLOR_F bg_col = ColorFromHex(bg_rgb);
        brush_->SetColor(bg_col);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush_.Get());
        if (cdn_path.rfind("/embed/avatars/", 0) == 0) {
            DrawClydeLogo(cx, cy, radius / 18.0f, D2D1::ColorF(D2D1::ColorF::White), bg_col);
        } else {
            D2D1_RECT_F tr = D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius);
            DrawTextSimple(initials, tr, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
        }
    }

    if (show_status) {
        float sx = cx + radius * 0.68f;
        float sy = cy + radius * 0.68f;
        float sr = (std::max)(4.2f, radius * 0.28f);
        brush_->SetColor(cutout_bg);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), sr + 2.0f, sr + 2.0f), brush_.Get());
        brush_->SetColor(StatusColor(status));
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), sr, sr), brush_.Get());
        if (status == PresenceStatus::Dnd) {
            brush_->SetColor(cutout_bg);
            rt_->FillRectangle(D2D1::RectF(sx - sr * 0.55f, sy - 1.1f, sx + sr * 0.55f, sy + 1.1f), brush_.Get());
        } else if (status == PresenceStatus::Idle) {
            brush_->SetColor(cutout_bg);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx - sr * 0.35f, sy - sr * 0.35f), sr * 0.52f, sr * 0.52f), brush_.Get());
        } else if (status == PresenceStatus::Offline) {
            brush_->SetColor(cutout_bg);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), sr * 0.45f, sr * 0.45f), brush_.Get());
        }
    }
}

void DiscordUiRenderer::DrawClydeLogo(float cx, float cy, float s, D2D1_COLOR_F col, D2D1_COLOR_F eye_col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 12.0f * s, cy - 7.5f * s, cx + 12.0f * s, cy + 7.0f * s), 7.0f * s, 7.0f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 8.0f * s, cy - 7.0f * s), 4.0f * s, 2.6f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 8.0f * s, cy - 7.0f * s), 4.0f * s, 2.6f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 8.8f * s, cy + 6.2f * s), 4.2f * s, 3.0f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 8.8f * s, cy + 6.2f * s), 4.2f * s, 3.0f * s), brush_.Get());
    brush_->SetColor(eye_col);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + 8.2f * s), 5.0f * s, 2.6f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 4.4f * s, cy + 0.5f * s), 2.4f * s, 2.8f * s), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 4.4f * s, cy + 0.5f * s), 2.4f * s, 2.8f * s), brush_.Get());
}

void DiscordUiRenderer::DrawMicIcon(float cx, float cy, bool muted, D2D1_COLOR_F col, D2D1_COLOR_F red) {
    if (images_) {
        ID2D1Bitmap* bmp = images_->GetLocalAsset(rt_, muted ? L"icons\\mute.png" : L"icons\\mute-off.png");
        if (bmp) { rt_->DrawBitmap(bmp, D2D1::RectF(cx - 9.0f, cy - 9.0f, cx + 9.0f, cy + 9.0f)); return; }
    }
    brush_->SetColor(muted ? red : col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 3.0f, cy - 7.0f, cx + 3.0f, cy + 1.0f), 3.0f, 3.0f), brush_.Get());
}

void DiscordUiRenderer::DrawHeadsetIcon(float cx, float cy, bool deafened, D2D1_COLOR_F col, D2D1_COLOR_F red) {
    if (images_) {
        ID2D1Bitmap* bmp = images_->GetLocalAsset(rt_, deafened ? L"icons\\deafen.png" : L"icons\\deafen-off.png");
        if (bmp) { rt_->DrawBitmap(bmp, D2D1::RectF(cx - 9.0f, cy - 9.0f, cx + 9.0f, cy + 9.0f)); return; }
    }
    brush_->SetColor(deafened ? red : col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + 1.0f), 6.5f, 6.5f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawGearIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 4.6f, 4.6f), brush_.Get(), 2.2f);
    for (int i = 0; i < 6; ++i) {
        float ang = i * 3.14159265f / 3.0f;
        rt_->DrawLine(D2D1::Point2F(cx + std::cos(ang) * 5.0f, cy + std::sin(ang) * 5.0f),
                      D2D1::Point2F(cx + std::cos(ang) * 7.4f, cy + std::sin(ang) * 7.4f), brush_.Get(), 2.1f);
    }
}

void DiscordUiRenderer::DrawSpeakerIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRectangle(D2D1::RectF(cx - 6.0f, cy - 2.5f, cx - 2.0f, cy + 2.5f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx - 2.0f, cy - 2.5f), D2D1::Point2F(cx + 2.0f, cy - 5.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 2.0f, cy + 2.5f), D2D1::Point2F(cx + 2.0f, cy + 5.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx + 2.0f, cy - 5.5f), D2D1::Point2F(cx + 2.0f, cy + 5.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.0f, cy - 3.0f), D2D1::Point2F(cx + 5.0f, cy + 3.0f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawMembersIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.5f, cy - 3.5f), 3.1f, 3.1f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.8f, cy + 1.2f, cx + 2.8f, cy + 7.0f), 3.3f, 3.3f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 4.4f, cy - 2.5f), 2.4f, 2.4f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx + 2.0f, cy + 1.8f, cx + 8.2f, cy + 6.8f), 2.6f, 2.6f), brush_.Get());
}

void DiscordUiRenderer::DrawPinIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 4.2f, cy - 6.0f, cx + 4.2f, cy - 2.0f), 1.5f, 1.5f), brush_.Get());
    rt_->FillRectangle(D2D1::RectF(cx - 2.3f, cy - 2.0f, cx + 2.3f, cy + 2.0f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx - 4.8f, cy + 2.0f), D2D1::Point2F(cx + 4.8f, cy + 2.0f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx, cy + 2.0f), D2D1::Point2F(cx, cy + 7.2f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawSearchIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 1.5f, cy - 1.5f), 4.3f, 4.3f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx + 1.8f, cy + 1.8f), D2D1::Point2F(cx + 5.8f, cy + 5.8f), brush_.Get(), 1.7f);
}

void DiscordUiRenderer::DrawSmileyIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 7.6f, 7.6f), brush_.Get(), 1.5f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.6f, cy - 1.8f), 1.1f, 1.1f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.6f, cy - 1.8f), 1.1f, 1.1f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx - 3.2f, cy + 2.4f), D2D1::Point2F(cx, cy + 4.0f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx, cy + 4.0f), D2D1::Point2F(cx + 3.2f, cy + 2.4f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawPhoneIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy - 5.0f), D2D1::Point2F(cx - 2.0f, cy - 6.5f), brush_.Get(), 2.2f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy - 5.0f), D2D1::Point2F(cx - 2.0f, cy + 2.0f), brush_.Get(), 2.0f);
    rt_->DrawLine(D2D1::Point2F(cx - 2.0f, cy + 2.0f), D2D1::Point2F(cx + 5.0f, cy + 5.5f), brush_.Get(), 2.0f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.0f, cy + 5.5f), D2D1::Point2F(cx + 6.5f, cy + 2.0f), brush_.Get(), 2.2f);
}

void DiscordUiRenderer::DrawVideoIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 4.8f, cx + 2.5f, cy + 4.8f), 2.0f, 2.0f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx + 3.2f, cy - 1.2f), D2D1::Point2F(cx + 7.5f, cy - 4.2f), brush_.Get(), 1.8f);
    rt_->DrawLine(D2D1::Point2F(cx + 3.2f, cy + 1.2f), D2D1::Point2F(cx + 7.5f, cy + 4.2f), brush_.Get(), 1.8f);
    rt_->DrawLine(D2D1::Point2F(cx + 7.5f, cy - 4.2f), D2D1::Point2F(cx + 7.5f, cy + 4.2f), brush_.Get(), 1.8f);
}

void DiscordUiRenderer::DrawFileIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 10.0f, cy - 13.0f, cx + 10.0f, cy + 13.0f), 3.0f, 3.0f), brush_.Get());
    brush_->SetColor(ColorFromHex(0x222327));
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy - 4.0f), D2D1::Point2F(cx + 5.5f, cy - 4.0f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy + 1.0f), D2D1::Point2F(cx + 5.5f, cy + 1.0f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy + 6.0f), D2D1::Point2F(cx + 2.0f, cy + 6.0f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawGiftIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.0f, cy - 3.5f, cx + 7.0f, cy + 6.5f), 1.5f, 1.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx, cy - 3.5f), D2D1::Point2F(cx, cy + 6.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 7.0f, cy + 0.5f), D2D1::Point2F(cx + 7.0f, cy + 0.5f), brush_.Get(), 1.5f);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.5f, cy - 5.5f), 2.2f, 1.6f), brush_.Get(), 1.3f);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.5f, cy - 5.5f), 2.2f, 1.6f), brush_.Get(), 1.3f);
}

void DiscordUiRenderer::DrawEnvelopeIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 5.2f, cx + 7.5f, cy + 5.2f), 1.8f, 1.8f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 6.8f, cy - 4.2f), D2D1::Point2F(cx, cy + 1.0f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx + 6.8f, cy - 4.2f), D2D1::Point2F(cx, cy + 1.0f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawNitroIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 1.0f, cy), 6.2f, 6.2f), brush_.Get(), 1.6f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 1.0f, cy), 2.0f, 2.0f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx + 1.0f, cy), D2D1::Point2F(cx + 5.0f, cy - 3.2f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 8.5f, cy - 2.5f), D2D1::Point2F(cx - 5.2f, cy - 2.5f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx - 7.5f, cy + 0.5f), D2D1::Point2F(cx - 5.2f, cy + 0.5f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx - 6.5f, cy + 3.2f), D2D1::Point2F(cx - 4.5f, cy + 3.2f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawShopIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 6.5f, cy - 1.5f, cx + 6.5f, cy + 6.5f), 1.5f, 1.5f), brush_.Get(), 1.5f);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 6.0f, cx + 7.5f, cy - 1.5f), 1.5f, 1.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 2.5f, cy - 6.0f), D2D1::Point2F(cx - 2.5f, cy - 1.5f), brush_.Get(), 1.3f);
    rt_->DrawLine(D2D1::Point2F(cx + 2.5f, cy - 6.0f), D2D1::Point2F(cx + 2.5f, cy - 1.5f), brush_.Get(), 1.3f);
}

void DiscordUiRenderer::DrawFamilyIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 3.5f, cy - 3.5f), 2.3f, 2.3f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 3.5f, cy - 3.5f), 2.3f, 2.3f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy + 0.5f, cx - 0.3f, cy + 6.2f), 2.4f, 2.4f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx + 0.3f, cy + 0.5f, cx + 7.5f, cy + 6.2f), 2.4f, 2.4f), brush_.Get());
}

void DiscordUiRenderer::DrawQuestIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.8f, 6.8f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 3.2f, cy + 3.2f), D2D1::Point2F(cx + 3.2f, cy - 3.2f), brush_.Get(), 1.8f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 1.6f, 1.6f), brush_.Get());
}

void DiscordUiRenderer::DrawPersonIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy - 3.5f), 3.1f, 3.1f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.6f, cy + 1.0f, cx + 5.6f, cy + 6.8f), 3.0f, 3.0f), brush_.Get());
}

void DiscordUiRenderer::DrawShieldIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.8f, cy - 6.2f, cx + 5.8f, cy + 2.0f), 2.0f, 2.0f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy + 1.5f), D2D1::Point2F(cx, cy + 6.8f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.5f, cy + 1.5f), D2D1::Point2F(cx, cy + 6.8f), brush_.Get(), 1.6f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy - 2.0f), 1.3f, 1.3f), brush_.Get());
}

void DiscordUiRenderer::DrawBellIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.0f, cy - 5.5f, cx + 5.0f, cy + 3.2f), 4.5f, 4.5f), brush_.Get());
    rt_->DrawLine(D2D1::Point2F(cx - 6.8f, cy + 3.5f), D2D1::Point2F(cx + 6.8f, cy + 3.5f), brush_.Get(), 1.8f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + 5.8f), 1.8f, 1.5f), brush_.Get());
}

void DiscordUiRenderer::DrawPaletteIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.5f, 6.0f), brush_.Get(), 1.5f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.6f, cy - 2.0f), 1.2f, 1.2f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 0.5f, cy - 3.0f), 1.2f, 1.2f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 3.2f, cy - 0.8f), 1.2f, 1.2f), brush_.Get());
}

void DiscordUiRenderer::DrawKeyboardIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 4.8f, cx + 7.5f, cy + 4.8f), 2.0f, 2.0f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 4.5f, cy - 1.5f), D2D1::Point2F(cx + 4.5f, cy - 1.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx - 3.5f, cy + 1.8f), D2D1::Point2F(cx + 3.5f, cy + 1.8f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawGlobeIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.5f, 6.5f), brush_.Get(), 1.4f);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.0f, 6.5f), brush_.Get(), 1.2f);
    rt_->DrawLine(D2D1::Point2F(cx - 6.5f, cy), D2D1::Point2F(cx + 6.5f, cy), brush_.Get(), 1.2f);
}

void DiscordUiRenderer::DrawInboxIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 6.5f, cy - 5.5f, cx + 6.5f, cy + 5.5f), 2.0f, 2.0f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx - 6.2f, cy + 0.8f), D2D1::Point2F(cx - 2.2f, cy + 0.8f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx + 2.2f, cy + 0.8f), D2D1::Point2F(cx + 6.2f, cy + 0.8f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx - 2.2f, cy + 0.8f), D2D1::Point2F(cx, cy + 3.0f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx + 2.2f, cy + 0.8f), D2D1::Point2F(cx, cy + 3.0f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawHelpIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.8f, 6.8f), brush_.Get(), 1.4f);
    DrawTextSimple("?", D2D1::RectF(cx - 6.0f, cy - 7.5f, cx + 6.0f, cy + 7.5f), fmt_badge_.Get(), col);
}

void DiscordUiRenderer::DrawStickerIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 6.5f, cy - 6.5f, cx + 6.5f, cy + 6.5f), 2.5f, 2.5f), brush_.Get(), 1.5f);
    rt_->DrawLine(D2D1::Point2F(cx + 1.5f, cy + 6.5f), D2D1::Point2F(cx + 6.5f, cy + 1.5f), brush_.Get(), 1.5f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.2f, cy - 1.5f), 1.0f, 1.0f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.0f, cy - 1.5f), 1.0f, 1.0f), brush_.Get());
}

void DiscordUiRenderer::DrawChatBubbleIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 6.2f, cx + 7.5f, cy + 3.8f), 4.5f, 4.5f), brush_.Get());
    // Crisp speech-bubble tail on bottom-left (matches real Discord Friends Message icon!)
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> tail;
    if (SUCCEEDED(d2d_factory_->CreatePathGeometry(tail.GetAddressOf()))) {
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(tail->Open(sink.GetAddressOf()))) {
            sink->BeginFigure(D2D1::Point2F(cx - 5.2f, cy + 2.4f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx - 6.8f, cy + 7.2f));
            sink->AddLine(D2D1::Point2F(cx - 0.8f, cy + 3.4f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            rt_->FillGeometry(tail.Get(), brush_.Get());
        }
    }
}

void DiscordUiRenderer::DrawGamepadIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 6.2f, cy - 3.6f, cx + 6.2f, cy + 3.4f), 3.0f, 3.0f), brush_.Get());
    brush_->SetColor(ColorFromHex(0x1A1A1E));
    rt_->DrawLine(D2D1::Point2F(cx - 4.0f, cy), D2D1::Point2F(cx - 1.4f, cy), brush_.Get(), 1.1f);
    rt_->DrawLine(D2D1::Point2F(cx - 2.7f, cy - 1.3f), D2D1::Point2F(cx - 2.7f, cy + 1.3f), brush_.Get(), 1.1f);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.0f, cy + 0.8f), 0.9f, 0.9f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 3.8f, cy - 0.8f), 0.9f, 0.9f), brush_.Get());
}

void DiscordUiRenderer::DrawFolderIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 8.5f, cy - 6.5f, cx - 1.0f, cy - 2.0f), 2.0f, 2.0f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 8.5f, cy - 4.2f, cx + 8.5f, cy + 6.5f), 2.5f, 2.5f), brush_.Get());
}

void DiscordUiRenderer::DrawMegaphoneIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> horn;
    if (SUCCEEDED(d2d_factory_->CreatePathGeometry(horn.GetAddressOf()))) {
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(horn->Open(sink.GetAddressOf()))) {
            sink->BeginFigure(D2D1::Point2F(cx - 6.0f, cy - 2.2f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx + 4.8f, cy - 6.2f));
            sink->AddLine(D2D1::Point2F(cx + 4.8f, cy + 4.2f));
            sink->AddLine(D2D1::Point2F(cx - 6.0f, cy + 1.8f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            rt_->FillGeometry(horn.Get(), brush_.Get());
        }
    }
    // Handle under megaphone
    rt_->DrawLine(D2D1::Point2F(cx - 3.5f, cy + 2.0f), D2D1::Point2F(cx - 2.0f, cy + 6.5f), brush_.Get(), 1.8f);
    // Sound wave accent
    rt_->DrawLine(D2D1::Point2F(cx + 6.8f, cy - 2.5f), D2D1::Point2F(cx + 6.8f, cy + 0.8f), brush_.Get(), 1.3f);
}

void DiscordUiRenderer::DrawReplyArrowIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy - 1.5f), D2D1::Point2F(cx - 1.2f, cy - 5.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy - 1.5f), D2D1::Point2F(cx - 1.2f, cy + 2.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.0f, cy - 1.5f), D2D1::Point2F(cx + 3.0f, cy - 1.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx + 3.0f, cy - 1.5f), D2D1::Point2F(cx + 5.5f, cy + 1.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.5f, cy + 1.5f), D2D1::Point2F(cx + 5.5f, cy + 5.0f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawForwardArrowIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawLine(D2D1::Point2F(cx + 5.5f, cy - 1.5f), D2D1::Point2F(cx + 1.2f, cy - 5.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.5f, cy - 1.5f), D2D1::Point2F(cx + 1.2f, cy + 2.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx + 5.0f, cy - 1.5f), D2D1::Point2F(cx - 3.0f, cy - 1.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 3.0f, cy - 1.5f), D2D1::Point2F(cx - 5.5f, cy + 1.5f), brush_.Get(), 1.6f);
    rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy + 1.5f), D2D1::Point2F(cx - 5.5f, cy + 5.0f), brush_.Get(), 1.6f);
}

void DiscordUiRenderer::DrawMoreDotsIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 5.0f, cy), 1.5f, 1.5f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 1.5f, 1.5f), brush_.Get());
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 5.0f, cy), 1.5f, 1.5f), brush_.Get());
}

void DiscordUiRenderer::DrawCopyIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.5f, cy - 6.0f, cx + 2.5f, cy + 2.5f), 1.5f, 1.5f), brush_.Get(), 1.4f);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 1.5f, cy - 2.0f, cx + 6.0f, cy + 6.2f), 1.5f, 1.5f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawBookmarkIcon(float cx, float cy, bool filled, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(d2d_factory_->CreatePathGeometry(geo.GetAddressOf()))) {
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.GetAddressOf()))) {
            sink->BeginFigure(D2D1::Point2F(cx - 4.5f, cy - 6.2f), filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(cx + 4.5f, cy - 6.2f));
            sink->AddLine(D2D1::Point2F(cx + 4.5f, cy + 6.4f));
            sink->AddLine(D2D1::Point2F(cx, cy + 2.8f));
            sink->AddLine(D2D1::Point2F(cx - 4.5f, cy + 6.4f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            if (filled) rt_->FillGeometry(geo.Get(), brush_.Get());
            else rt_->DrawGeometry(geo.Get(), brush_.Get(), 1.4f);
        }
    }
}

void DiscordUiRenderer::DrawClockIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.2f, 6.2f), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx, cy - 3.6f), D2D1::Point2F(cx, cy), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(cx, cy), D2D1::Point2F(cx + 3.0f, cy + 1.8f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawAppsIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.8f, cy - 5.8f, cx - 1.0f, cy - 1.0f), 1.4f, 1.4f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx + 1.0f, cy - 5.8f, cx + 5.8f, cy - 1.0f), 1.4f, 1.4f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 5.8f, cy + 1.0f, cx - 1.0f, cy + 5.8f), 1.4f, 1.4f), brush_.Get());
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx + 1.0f, cy + 1.0f, cx + 5.8f, cy + 5.8f), 1.4f, 1.4f), brush_.Get());
}

void DiscordUiRenderer::DrawLinkIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 6.2f, cy - 2.6f, cx + 0.8f, cy + 2.6f), 2.5f, 2.5f), brush_.Get(), 1.4f);
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 0.8f, cy - 2.6f, cx + 6.2f, cy + 2.6f), 2.5f, 2.5f), brush_.Get(), 1.4f);
}

void DiscordUiRenderer::DrawFlagIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    rt_->DrawLine(D2D1::Point2F(cx - 4.5f, cy - 6.2f), D2D1::Point2F(cx - 4.5f, cy + 6.5f), brush_.Get(), 1.6f);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 4.0f, cy - 6.0f, cx + 5.5f, cy + 1.0f), 1.5f, 1.5f), brush_.Get());
}

void DiscordUiRenderer::DrawBoostGemIcon(float cx, float cy, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    if (SUCCEEDED(d2d_factory_->CreatePathGeometry(geo.GetAddressOf()))) {
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(geo->Open(sink.GetAddressOf()))) {
            sink->BeginFigure(D2D1::Point2F(cx, cy - 7.0f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(cx + 5.2f, cy - 2.0f));
            sink->AddLine(D2D1::Point2F(cx + 5.2f, cy + 2.2f));
            sink->AddLine(D2D1::Point2F(cx, cy + 7.0f));
            sink->AddLine(D2D1::Point2F(cx - 5.2f, cy + 2.2f));
            sink->AddLine(D2D1::Point2F(cx - 5.2f, cy - 2.0f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            rt_->FillGeometry(geo.Get(), brush_.Get());
        }
    }
    brush_->SetColor(ColorFromHex(0xFFFFFF, 0.55f));
    rt_->DrawLine(D2D1::Point2F(cx, cy - 4.0f), D2D1::Point2F(cx, cy + 4.0f), brush_.Get(), 1.2f);
}

void DiscordUiRenderer::DrawQrGraphic(float x0, float y0, float size, const AppState& state) {
    FillRoundRect(D2D1::RectF(x0, y0, x0 + size, y0 + size), 8.0f, D2D1::ColorF(D2D1::ColorF::White));
    const bool has_real_qr = (state.qr_size > 0 && static_cast<int>(state.qr_matrix.size()) == state.qr_size * state.qr_size);
    float cx = x0 + size * 0.5f, cy = y0 + size * 0.5f;

    if (!has_real_qr) {
        // Never draw a fake placeholder QR matrix — draw a clean animated loading ring while connecting!
        brush_->SetColor(ColorFromHex(0xE3E5E8));
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 22.0f, 22.0f), brush_.Get(), 3.0f);
        for (int k = 0; k < 6; ++k) {
            float ang = state.anim_time * 4.5f + static_cast<float>(k) * 0.45f;
            float px = cx + std::cos(ang) * 22.0f;
            float py = cy + std::sin(ang) * 22.0f;
            float a = 0.25f + 0.75f * (static_cast<float>(k) / 5.0f);
            brush_->SetColor(ColorFromHex(0x5865F2, a));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px, py), 2.8f, 2.8f), brush_.Get());
        }
        return;
    }

    const int grid = state.qr_size;
    float pad = 10.0f;
    float cell = (size - pad * 2.0f) / static_cast<float>(grid);
    brush_->SetColor(ColorFromHex(0x000000));
    for (int r = 0; r < grid; ++r) {
        for (int c = 0; c < grid; ++c) {
            if (state.qr_matrix[static_cast<size_t>(r) * grid + c] != 0) {
                float rx0 = x0 + pad + static_cast<float>(c) * cell;
                float ry0 = y0 + pad + static_cast<float>(r) * cell;
                rt_->FillRectangle(D2D1::RectF(rx0, ry0, rx0 + cell + 0.15f, ry0 + cell + 0.15f), brush_.Get());
            }
        }
    }
    // Compact black/white Clyde badge matching real Discord (within EC Level Q 25% recovery)
    brush_->SetColor(D2D1::ColorF(D2D1::ColorF::White));
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 13.0f, 13.0f), brush_.Get());
    brush_->SetColor(ColorFromHex(0x111214));
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 10.5f, 10.5f), brush_.Get());
    DrawClydeLogo(cx, cy, 0.52f, D2D1::ColorF(D2D1::ColorF::White), ColorFromHex(0x111214));
}

// =========================================================================
// 1. EXACT 2026 DISCORD TITLE BAR (centered icon + context title, clean controls)
// =========================================================================
void DiscordUiRenderer::RenderTitleBar(const AppState& state, const ThemePalette& p, float w, float mx, float my) {
    if (!state.show_login_modal) {
        brush_->SetColor(p.chrome_bg);
        rt_->FillRectangle(D2D1::RectF(0, 0, w, kTitleBarH), brush_.Get());
    }

    if (!state.show_settings_modal && !state.show_login_modal) {
        std::string center_title = "Discord";
        int title_icon_kind = 0; // 0=Clyde, 1=Friends, 2=Envelope
        if (!state.show_splash) {
            if (state.in_dms) {
                if (state.show_friends_view) {
                    static const char* kNavTitles[] = {"Friends", "Message Requests", "Nitro", "Shop", "Family Center", "Quests", "Customization"};
                    int idx = (state.dm_nav_section >= 0 && state.dm_nav_section < 7) ? state.dm_nav_section : 0;
                    center_title = kNavTitles[idx];
                    if (idx == 0) title_icon_kind = 1;
                    else if (idx == 1) title_icon_kind = 2;
                    else if (idx == 6) title_icon_kind = 3;
                } else {
                    center_title = "Direct Messages";
                }
            } else {
                for (const auto& g : state.guilds) {
                    if (g.id == state.active_guild_id) { center_title = g.name; break; }
                }
            }
            // Subtle < > back/forward nav arrows on far left (exact 2026 title bar!)
            brush_->SetColor(p.text_muted);
            rt_->DrawLine(D2D1::Point2F(18.0f, 16.0f), D2D1::Point2F(23.0f, 12.0f), brush_.Get(), 1.4f);
            rt_->DrawLine(D2D1::Point2F(18.0f, 16.0f), D2D1::Point2F(23.0f, 20.0f), brush_.Get(), 1.4f);
            rt_->DrawLine(D2D1::Point2F(42.0f, 16.0f), D2D1::Point2F(37.0f, 12.0f), brush_.Get(), 1.4f);
            rt_->DrawLine(D2D1::Point2F(42.0f, 16.0f), D2D1::Point2F(37.0f, 20.0f), brush_.Get(), 1.4f);
        }

        float cx = w * 0.5f;
        float approx_w = static_cast<float>(center_title.size()) * 7.2f;
        float ix = cx - approx_w * 0.5f - 14.0f;
        if (title_icon_kind == 1) DrawMembersIcon(ix, kTitleBarH * 0.5f, p.text_secondary);
        else if (title_icon_kind == 2) DrawEnvelopeIcon(ix, kTitleBarH * 0.5f, p.text_secondary);
        else if (title_icon_kind == 3) DrawPaletteIcon(ix, kTitleBarH * 0.5f, p.text_secondary);
        else DrawClydeLogo(ix, kTitleBarH * 0.5f, 0.62f, p.text_secondary, p.chrome_bg);
        DrawTextSimple(center_title, D2D1::RectF(cx - 160.0f, 0, cx + 160.0f, kTitleBarH), fmt_title_.Get(), p.text_primary);
    }

    // Window controls: Min, Max, Close (+ Inbox & Help in main view like Screenshot #1!)
    float bw = 42.0f;
    if (!state.show_settings_modal && !state.show_login_modal && !state.show_splash) {
        DrawHelpIcon(w - bw * 3 - 22.0f, kTitleBarH * 0.5f, p.text_secondary);
        DrawInboxIcon(w - bw * 3 - 52.0f, kTitleBarH * 0.5f, p.text_secondary);
    }
    D2D1_RECT_F r_close = D2D1::RectF(w - bw, 0, w, kTitleBarH);
    D2D1_RECT_F r_max   = D2D1::RectF(w - bw * 2, 0, w - bw, kTitleBarH);
    D2D1_RECT_F r_min   = D2D1::RectF(w - bw * 3, 0, w - bw * 2, kTitleBarH);

    if (PtInRectF(r_min, mx, my)) { brush_->SetColor(p.hover_bg); rt_->FillRectangle(r_min, brush_.Get()); }
    if (PtInRectF(r_max, mx, my)) { brush_->SetColor(p.hover_bg); rt_->FillRectangle(r_max, brush_.Get()); }
    if (PtInRectF(r_close, mx, my)) { brush_->SetColor(ColorFromHex(0xDA373C)); rt_->FillRectangle(r_close, brush_.Get()); }

    brush_->SetColor(p.text_secondary);
    rt_->DrawLine(D2D1::Point2F(r_min.left + 15, 17), D2D1::Point2F(r_min.right - 15, 17), brush_.Get(), 1.3f);
    rt_->DrawRectangle(D2D1::RectF(r_max.left + 16, 11, r_max.right - 16, 21), brush_.Get(), 1.2f);
    brush_->SetColor(PtInRectF(r_close, mx, my) ? D2D1::ColorF(D2D1::ColorF::White) : p.text_secondary);
    rt_->DrawLine(D2D1::Point2F(r_close.left + 16, 11), D2D1::Point2F(r_close.right - 16, 21), brush_.Get(), 1.4f);
    rt_->DrawLine(D2D1::Point2F(r_close.right - 16, 11), D2D1::Point2F(r_close.left + 16, 21), brush_.Get(), 1.4f);

    AddHit(r_min, "win_min");
    AddHit(r_max, "win_max");
    AddHit(r_close, "win_close");
}

// =========================================================================
// 2. ANIMATED 64-FRAME SPLASH SCREEN
// =========================================================================
void DiscordUiRenderer::RenderSplashScreen(const AppState& state, const ThemePalette& p, float w, float h) {
    brush_->SetColor(ColorFromHex(0x282B30));
    rt_->FillRectangle(D2D1::RectF(0, kTitleBarH, w, h), brush_.Get());

    float cx = w * 0.5f, cy = h * 0.45f;
    ID2D1Bitmap* sheet = images_ ? images_->GetLocalAsset(rt_, L"splash_anim.png") : nullptr;
    if (sheet) {
        int f = state.splash_frame % 64;
        float sx = static_cast<float>((f % 8) * 128);
        float sy = static_cast<float>((f / 8) * 128);
        rt_->DrawBitmap(sheet, D2D1::RectF(cx - 80.0f, cy - 80.0f, cx + 80.0f, cy + 80.0f),
                        1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1::RectF(sx, sy, sx + 128.0f, sy + 128.0f));
    } else {
        DrawClydeLogo(cx, cy, 3.0f, p.blurple, ColorFromHex(0x282B30));
    }

    DrawTextSimple("DID YOU KNOW", D2D1::RectF(cx - 200.0f, cy + 86.0f, cx + 200.0f, cy + 106.0f), fmt_center_bold_.Get(), ColorFromHex(0x8A8E94));
    DrawTextSimple(state.splash_quote, D2D1::RectF(cx - 260.0f, cy + 110.0f, cx + 260.0f, cy + 140.0f), fmt_center_.Get(), D2D1::ColorF(D2D1::ColorF::White));

    D2D1_RECT_F bar = D2D1::RectF(cx - 90.0f, cy + 152.0f, cx + 90.0f, cy + 160.0f);
    FillRoundRect(bar, 4.0f, D2D1::ColorF(1, 1, 1, 0.12f));
    float fill_w = 180.0f * (std::min)(1.0f, (std::max)(0.08f, state.splash_progress));
    FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + fill_w, bar.bottom), 4.0f, p.blurple);
}

// =========================================================================
// 3. FULL 1-TO-1 DISCORD LOGIN SCREEN
// =========================================================================
void DiscordUiRenderer::RenderFullLoginScreen(const AppState& state, const ThemePalette& /*p*/, float w, float h,
                                              float mx, float my, bool caret_visible) {
    // Full-bleed deep indigo-violet space gradient (y = 0..h, NO black top bar — matches real Discord 1-to-1!)
    {
        D2D1_GRADIENT_STOP stops[3] = {
            {0.0f, ColorFromHex(0x160C3F)},
            {0.55f, ColorFromHex(0x211A72)},
            {1.0f, ColorFromHex(0x2E34B8)},
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> sc;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> lgb;
        if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, 3, sc.GetAddressOf())) &&
            SUCCEEDED(rt_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, h * 0.85f), D2D1::Point2F(w, h * 0.15f)), sc.Get(), lgb.GetAddressOf()))) {
            rt_->FillRectangle(D2D1::RectF(0, 0, w, h), lgb.Get());
        } else {
            brush_->SetColor(ColorFromHex(0x1E165E));
            rt_->FillRectangle(D2D1::RectF(0, 0, w, h), brush_.Get());
        }

        // Soft glowing nebula clouds using RadialGradientBrush
        auto drawNebula = [&](float nx, float ny, float rx, float ry, uint32_t hex, float alpha) {
            D2D1_GRADIENT_STOP ns[2] = {{0.0f, ColorFromHex(hex, alpha)}, {1.0f, ColorFromHex(hex, 0.0f)}};
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> nsc;
            Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> rgb;
            if (SUCCEEDED(rt_->CreateGradientStopCollection(ns, 2, nsc.GetAddressOf())) &&
                SUCCEEDED(rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(nx, ny), D2D1::Point2F(0, 0), rx, ry), nsc.Get(), rgb.GetAddressOf()))) {
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(nx, ny), rx, ry), rgb.Get());
            }
        };
        drawNebula(w * 0.62f, h * 0.18f, 260.0f, 220.0f, 0x8B5CF6, 0.22f);
        drawNebula(w * 0.14f, h * 0.30f, 220.0f, 200.0f, 0x6D28D9, 0.24f);
        drawNebula(w * 0.88f, h * 0.86f, 280.0f, 240.0f, 0x4F46E5, 0.30f);

        // Twinkling starfield + 4-point sparkles
        const float stars[][3] = {
            {0.08f,0.16f,1.4f},{0.15f,0.62f,1.2f},{0.22f,0.82f,1.6f},{0.34f,0.12f,1.3f},
            {0.46f,0.22f,1.1f},{0.72f,0.14f,1.5f},{0.84f,0.28f,1.3f},{0.91f,0.52f,1.6f},
            {0.78f,0.78f,1.4f},{0.60f,0.88f,1.2f},{0.28f,0.44f,1.1f},{0.94f,0.18f,1.2f},
        };
        for (const auto& s : stars) {
            brush_->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.45f));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(w * s[0], h * s[1]), s[2], s[2]), brush_.Get());
        }
        // Crisp '+' sparkles like real Discord's login art
        auto drawSparkle = [&](float sx, float sy, float r, float a) {
            brush_->SetColor(ColorFromHex(0xA5B4FC, a));
            rt_->DrawLine(D2D1::Point2F(sx - r, sy), D2D1::Point2F(sx + r, sy), brush_.Get(), 1.8f);
            rt_->DrawLine(D2D1::Point2F(sx, sy - r), D2D1::Point2F(sx, sy + r), brush_.Get(), 1.8f);
        };
        drawSparkle(w * 0.55f, h * 0.78f, 8.0f, 0.45f);
        drawSparkle(w * 0.18f, h * 0.20f, 5.0f, 0.35f);
        drawSparkle(w * 0.92f, h * 0.75f, 6.0f, 0.40f);
    }

    // Top-left Discord logo & wordmark directly on the gradient
    DrawClydeLogo(40.0f, 38.0f, 1.05f, D2D1::ColorF(D2D1::ColorF::White), ColorFromHex(0x1B1454));
    DrawTextSimple("Discord", D2D1::RectF(62.0f, 20.0f, 190.0f, 56.0f), fmt_header_.Get(), D2D1::ColorF(D2D1::ColorF::White));

    // Centered Login Card (exact 784 x 408 proportions)
    float cw = (std::min)(784.0f, w - 40.0f), ch = 408.0f;
    float cx0 = (w - cw) * 0.5f, cy0 = (h - ch) * 0.5f;

    FillRoundRect(D2D1::RectF(cx0 - 4.0f, cy0 + 8.0f, cx0 + cw + 4.0f, cy0 + ch + 12.0f), 8.0f, D2D1::ColorF(0, 0, 0, 0.45f));
    FillRoundRect(D2D1::RectF(cx0, cy0, cx0 + cw, cy0 + ch), 6.0f, ColorFromHex(0x2B2D31));

    float lx = cx0 + 32.0f, lw = 414.0f, y = cy0 + 30.0f;
    DrawTextSimple(state.login_mode == 2 ? "Two-Factor Authentication" : "Welcome back!",
                   D2D1::RectF(lx, y, lx + lw, y + 30.0f), fmt_big_.Get(), ColorFromHex(0xF2F3F5));
    y += 34.0f;
    DrawTextSimple(state.login_mode == 2 ? "Enter your 6-digit authenticator code below." : "We're so excited to see you again!",
                   D2D1::RectF(lx, y, lx + lw, y + 22.0f), fmt_center_.Get(), ColorFromHex(0xB5BAC1));
    y += 34.0f;

    if (state.login_mode == 0) {
        // Exact label: "Email or Phone Number *" with red asterisk
        DrawTextSimple("Email or Phone Number", D2D1::RectF(lx, y, lx + 162.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xDBDEE1));
        DrawTextSimple("*", D2D1::RectF(lx + 150.0f, y, lx + 164.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xF23F43));
        y += 24.0f;
        D2D1_RECT_F ef = D2D1::RectF(lx, y, lx + lw, y + 40.0f);
        FillRoundRect(ef, 6.0f, ColorFromHex(0x1E1F22));
        DrawRoundRect(ef, 6.0f, state.login_field_focus == 1 ? ColorFromHex(0x00A8FC) : ColorFromHex(0x383A40),
                      state.login_field_focus == 1 ? 1.5f : 1.0f);
        std::string ev = state.login_email + ((state.login_field_focus == 1 && caret_visible) ? "|" : "");
        DrawTextSimple(ev, D2D1::RectF(ef.left + 12.0f, ef.top + 9.0f, ef.right - 12.0f, ef.bottom - 6.0f),
                       fmt_body_.Get(), ColorFromHex(0xF2F3F5));
        AddHit(ef, "login_focus", "1");
        y += 56.0f;

        // Exact label: "Password *" with red asterisk + eye toggle icon
        DrawTextSimple("Password", D2D1::RectF(lx, y, lx + 70.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xDBDEE1));
        DrawTextSimple("*", D2D1::RectF(lx + 62.0f, y, lx + 76.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xF23F43));
        y += 24.0f;
        D2D1_RECT_F pf = D2D1::RectF(lx, y, lx + lw, y + 40.0f);
        FillRoundRect(pf, 6.0f, ColorFromHex(0x1E1F22));
        DrawRoundRect(pf, 6.0f, state.login_field_focus == 2 ? ColorFromHex(0x00A8FC) : ColorFromHex(0x383A40),
                      state.login_field_focus == 2 ? 1.5f : 1.0f);
        std::string pv = state.login_show_password ? state.login_password : std::string(state.login_password.size(), '*');
        if (state.login_field_focus == 2 && caret_visible) pv.push_back('|');
        DrawTextSimple(pv, D2D1::RectF(pf.left + 12.0f, pf.top + 9.0f, pf.right - 40.0f, pf.bottom - 6.0f),
                       fmt_body_.Get(), ColorFromHex(0xF2F3F5));
        AddHit(D2D1::RectF(pf.left, pf.top, pf.right - 36.0f, pf.bottom), "login_focus", "2");

        // Eye visibility toggle icon on right of Password input
        D2D1_RECT_F eye_rc = D2D1::RectF(pf.right - 34.0f, pf.top + 4.0f, pf.right - 4.0f, pf.bottom - 4.0f);
        float ex = (eye_rc.left + eye_rc.right) * 0.5f, ey = (eye_rc.top + eye_rc.bottom) * 0.5f;
        brush_->SetColor(PtInRectF(eye_rc, mx, my) ? ColorFromHex(0xF2F3F5) : ColorFromHex(0x949BA4));
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(ex, ey), 7.5f, 4.5f), brush_.Get(), 1.4f);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(ex, ey), 2.2f, 2.2f), brush_.Get());
        if (state.login_show_password) {
            rt_->DrawLine(D2D1::Point2F(ex - 6.5f, ey - 5.5f), D2D1::Point2F(ex + 6.5f, ey + 5.5f), brush_.Get(), 1.5f);
        }
        AddHit(eye_rc, "toggle_login_pw_vis");
        y += 46.0f;

        DrawTextSimple("Forgot your password?", D2D1::RectF(lx, y, lx + 180.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0x7983F5));
        y += 28.0f;
    } else if (state.login_mode == 1) {
        DrawTextSimple("Discord Authorization Token", D2D1::RectF(lx, y, lx + 200.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xDBDEE1));
        DrawTextSimple("*", D2D1::RectF(lx + 188.0f, y, lx + 202.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xF23F43));
        y += 24.0f;
        D2D1_RECT_F tf = D2D1::RectF(lx, y, lx + lw, y + 40.0f);
        FillRoundRect(tf, 6.0f, ColorFromHex(0x1E1F22));
        DrawRoundRect(tf, 6.0f, ColorFromHex(0x00A8FC), 1.5f);
        std::string tv(state.login_input_token.size(), '*');
        if (caret_visible) tv.push_back('|');
        DrawTextSimple(state.login_input_token.empty() ? "Paste token (Ctrl+V)" : tv,
                       D2D1::RectF(tf.left + 12.0f, tf.top + 9.0f, tf.right - 12.0f, tf.bottom - 6.0f),
                       fmt_body_.Get(), state.login_input_token.empty() ? ColorFromHex(0x6D6F78) : ColorFromHex(0xF2F3F5));
        AddHit(tf, "login_focus", "0");
        y += 52.0f;
        D2D1_RECT_F back_btn = D2D1::RectF(lx, y, lx + 200.0f, y + 20.0f);
        DrawTextSimple("<- Back to Email & Password", back_btn, fmt_small_nowrap_.Get(), ColorFromHex(0x7983F5));
        AddHit(back_btn, "login_mode", "0");
        y += 40.0f;
    } else {
        DrawTextSimple("6-Digit Authentication Code", D2D1::RectF(lx, y, lx + 200.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xDBDEE1));
        DrawTextSimple("*", D2D1::RectF(lx + 188.0f, y, lx + 202.0f, y + 20.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xF23F43));
        y += 24.0f;
        D2D1_RECT_F mf = D2D1::RectF(lx, y, lx + lw, y + 44.0f);
        FillRoundRect(mf, 6.0f, ColorFromHex(0x1E1F22));
        DrawRoundRect(mf, 6.0f, ColorFromHex(0x00A8FC), 1.5f);
        std::string mv = state.login_mfa_code + (caret_visible ? "|" : "");
        DrawTextSimple(mv.empty() ? "123456" : mv, D2D1::RectF(mf.left + 12.0f, mf.top + 10.0f, mf.right - 12.0f, mf.bottom - 6.0f),
                       fmt_header_.Get(), mv.empty() ? ColorFromHex(0x6D6F78) : ColorFromHex(0xF2F3F5));
        y += 80.0f;
    }

    if (!state.login_status.empty()) {
        DrawTextSimple(state.login_status, D2D1::RectF(lx, cy0 + ch - 112.0f, lx + lw, cy0 + ch - 90.0f), fmt_small_nowrap_.Get(), ColorFromHex(0xFAA61A));
    }

    // Full-width Blurple Log In button
    D2D1_RECT_F login_btn = D2D1::RectF(lx, cy0 + ch - 88.0f, lx + lw, cy0 + ch - 44.0f);
    FillRoundRect(login_btn, 6.0f, PtInRectF(login_btn, mx, my) ? ColorFromHex(0x4752C4) : ColorFromHex(0x5865F2));
    DrawTextSimple(state.login_busy ? "Logging in..." : (state.login_mode == 2 ? "Verify 2FA Code" : "Log In"),
                   login_btn, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
    AddHit(login_btn, "submit_login");

    // Bottom row: "Need an account? Register" on left, subtle "Token" / "Preview" on right
    DrawTextSimple("Need an account?", D2D1::RectF(lx, cy0 + ch - 34.0f, lx + 116.0f, cy0 + ch - 14.0f), fmt_small_nowrap_.Get(), ColorFromHex(0x949BA4));
    DrawTextSimple("Register", D2D1::RectF(lx + 112.0f, cy0 + ch - 34.0f, lx + 170.0f, cy0 + ch - 14.0f), fmt_small_nowrap_.Get(), ColorFromHex(0x7983F5));

    D2D1_RECT_F tok_lnk = D2D1::RectF(lx + lw - 148.0f, cy0 + ch - 34.0f, lx + lw - 74.0f, cy0 + ch - 14.0f);
    DrawTextSimple(state.login_mode == 1 ? "Email Login" : "Token Login", tok_lnk, fmt_small_nowrap_.Get(), ColorFromHex(0x949BA4));
    AddHit(tok_lnk, "login_mode", state.login_mode == 1 ? "0" : "1");

    D2D1_RECT_F prev_btn = D2D1::RectF(lx + lw - 66.0f, cy0 + ch - 34.0f, lx + lw, cy0 + ch - 14.0f);
    DrawTextSimple("Preview", prev_btn, fmt_small_nowrap_.Get(), ColorFromHex(0x7983F5));
    AddHit(prev_btn, "close_modals");

    // Right column: QR Code + "Log in with QR Code" + "Scan with the Discord mobile app to log in instantly." + "Or sign in with a passkey"
    float rx = cx0 + cw - 272.0f;
    DrawQrGraphic(rx + 36.0f, cy0 + 44.0f, 176.0f, state);
    DrawTextSimple("Log in with QR Code", D2D1::RectF(rx, cy0 + 236.0f, rx + 248.0f, cy0 + 264.0f), fmt_big_.Get(), ColorFromHex(0xF2F3F5));

    std::string qr_sub = state.qr_status;
    if (qr_sub.empty() || qr_sub == "Scan with Discord mobile app") {
        qr_sub = "Scan with the Discord mobile\napp to log in instantly.";
    }
    DrawTextSimple(qr_sub, D2D1::RectF(rx, cy0 + 272.0f, rx + 248.0f, cy0 + 324.0f), fmt_center_.Get(), ColorFromHex(0xB5BAC1));
    DrawTextSimple("Or sign in with a passkey", D2D1::RectF(rx, cy0 + 330.0f, rx + 248.0f, cy0 + 354.0f), fmt_center_.Get(), ColorFromHex(0x7983F5));
}

// =========================================================================
// 4. EXACT 2026 SCROLLABLE GUILD RAIL (40x40 squircles, server folders, mention badges)
// =========================================================================
void DiscordUiRenderer::RenderGuildRail(const AppState& state, const ThemePalette& p, float h, float mx, float my) {
    float rail_bottom = h - kUserCardH - 12.0f;
    brush_->SetColor(p.chrome_bg);
    rt_->FillRectangle(D2D1::RectF(0, kTitleBarH, kGuildRailW, h), brush_.Get());

    rt_->PushAxisAlignedClip(D2D1::RectF(0, kTitleBarH, kGuildRailW, rail_bottom), D2D1_ANTIALIAS_MODE_ALIASED);

    float y = kTitleBarH + 4.0f - state.guild_scroll_offset;

    // Home / Direct Messages button (exact 2026 Discord 40x40 rounded squircle!)
    D2D1_RECT_F dm_rc = D2D1::RectF(16.0f, y, 56.0f, y + 40.0f);
    bool dm_hover = PtInRectF(dm_rc, mx, my) && my < rail_bottom;
    float dm_rad = (state.in_dms || dm_hover) ? 10.0f : 12.0f;
    D2D1_COLOR_F dm_bg = (state.in_dms || dm_hover) ? p.blurple : p.card_bg;
    FillRoundRect(dm_rc, dm_rad, dm_bg);
    DrawClydeLogo(36.0f, y + 20.0f, 0.90f, D2D1::ColorF(D2D1::ColorF::White), dm_bg);
    if (state.in_dms) FillRoundRect(D2D1::RectF(0, y + 2.0f, 4.0f, y + 38.0f), 2.0f, p.text_primary);
    else if (dm_hover) FillRoundRect(D2D1::RectF(0, y + 10.0f, 4.0f, y + 30.0f), 2.0f, p.text_primary);
    if (y + 40.0f > kTitleBarH && y < rail_bottom) AddHit(dm_rc, "select_dm_home");

    y += 47.0f;
    FillRoundRect(D2D1::RectF(20.0f, y, 52.0f, y + 1.5f), 1.0f, p.border);
    y += 8.5f;

    auto drawMentionBadge = [&](D2D1_RECT_F host_rc, int count) {
        if (count <= 0) return;
        std::string mstr = count > 999 ? "999+" : std::to_string(count);
        float mw = (std::max)(16.0f, static_cast<float>(mstr.size()) * 6.4f + 7.0f);
        D2D1_RECT_F cutout = D2D1::RectF(host_rc.right - mw + 3.0f, host_rc.bottom - 14.0f, host_rc.right + 5.0f, host_rc.bottom + 4.0f);
        FillRoundRect(cutout, 9.0f, p.chrome_bg);
        D2D1_RECT_F badge = D2D1::RectF(cutout.left + 2.0f, cutout.top + 2.0f, cutout.right - 2.0f, cutout.bottom - 2.0f);
        FillRoundRect(badge, 7.0f, ColorFromHex(0xF23F43));
        DrawTextSimple(mstr, badge, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
    };

    auto drawClippedBitmap = [&](ID2D1Bitmap* bmp, D2D1_RECT_F rc, float rad) {
        Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> clip_geo;
        if (SUCCEEDED(d2d_factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rc, rad, rad), clip_geo.GetAddressOf()))) {
            Microsoft::WRL::ComPtr<ID2D1Layer> layer;
            if (SUCCEEDED(rt_->CreateLayer(layer.GetAddressOf()))) {
                rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), clip_geo.Get()), layer.Get());
                rt_->DrawBitmap(bmp, rc);
                rt_->PopLayer();
            }
        }
    };

    auto drawGuildItem = [&](const Guild& g, float gy) {
        D2D1_RECT_F gr = D2D1::RectF(16.0f, gy, 56.0f, gy + 40.0f);
        if (gr.bottom > kTitleBarH && gr.top < rail_bottom) {
            bool active = !state.in_dms && state.active_guild_id == g.id;
            bool hover = PtInRectF(gr, mx, my) && my < rail_bottom;
            auto ait = state.guild_hover_t.find(g.id);
            float anim = active ? 1.0f : (ait != state.guild_hover_t.end() ? ait->second : (hover ? 1.0f : 0.0f));
            // Exact 2026 Discord desktop squircle corners (12px idle -> 10px active/hover)
            float rad = 12.0f - 2.0f * anim;

            ID2D1Bitmap* gbmp = (images_ && !g.icon_hash.empty()) ? images_->GetCdnImage(rt_, g.IconCdnPath()) : nullptr;
            if (gbmp) {
                drawClippedBitmap(gbmp, gr, rad);
            } else {
                D2D1_COLOR_F icon_bg = (active || hover) ? p.blurple : (state.live_connected ? ColorFromHex(0x232428) : ColorFromHex(g.icon_color));
                FillRoundRect(gr, rad, icon_bg);
                DrawTextSimple(g.acronym, gr, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            }

            if (active) FillRoundRect(D2D1::RectF(0, gy + 2.0f, 4.0f, gy + 38.0f), 2.0f, p.text_primary);
            else if (anim > 0.05f) {
                float ph = 8.0f + 12.0f * anim;
                FillRoundRect(D2D1::RectF(0, gy + 20.0f - ph * 0.5f, 4.0f, gy + 20.0f + ph * 0.5f), 2.0f, p.text_primary);
            } else if (g.unread) {
                FillRoundRect(D2D1::RectF(0, gy + 16.0f, 4.0f, gy + 24.0f), 2.0f, p.text_primary);
            }
            drawMentionBadge(gr, g.mentions);
            AddHit(gr, "select_guild", g.id);
        }
    };

    if (!state.guild_folders.empty()) {
        std::map<std::string, const Guild*> gmap;
        for (const auto& g : state.guilds) gmap[g.id] = &g;

        for (const auto& folder : state.guild_folders) {
            if (!folder.is_folder) {
                for (const auto& gid : folder.guild_ids) {
                    auto it = gmap.find(gid);
                    if (it != gmap.end()) {
                        drawGuildItem(*it->second, y);
                        y += 48.0f;
                    }
                }
            } else if (folder.collapsed) {
                D2D1_RECT_F fr = D2D1::RectF(16.0f, y, 56.0f, y + 40.0f);
                if (fr.bottom > kTitleBarH && fr.top < rail_bottom) {
                    bool fhover = PtInRectF(fr, mx, my) && my < rail_bottom;
                    D2D1_COLOR_F fbg = folder.has_color ? ColorFromHex(folder.color, fhover ? 0.36f : 0.24f) : ColorFromHex(fhover ? 0x2D2F36 : 0x232428);
                    FillRoundRect(fr, 12.0f, fbg);

                    int total_mentions = 0;
                    bool any_unread = false;
                    bool any_active = false;
                    int mini_idx = 0;
                    for (const auto& gid : folder.guild_ids) {
                        auto it = gmap.find(gid);
                        if (it == gmap.end()) continue;
                        const Guild& g = *it->second;
                        total_mentions += g.mentions;
                        if (g.unread) any_unread = true;
                        if (!state.in_dms && state.active_guild_id == g.id) any_active = true;
                        if (mini_idx < 4) {
                            float mx0 = fr.left + 4.0f + (mini_idx % 2) * 17.0f;
                            float my0 = fr.top + 4.0f + (mini_idx / 2) * 17.0f;
                            D2D1_RECT_F mr = D2D1::RectF(mx0, my0, mx0 + 15.0f, my0 + 15.0f);
                            ID2D1Bitmap* gbmp = (images_ && !g.icon_hash.empty()) ? images_->GetCdnImage(rt_, g.IconCdnPath()) : nullptr;
                            if (gbmp) {
                                drawClippedBitmap(gbmp, mr, 4.5f);
                            } else {
                                FillRoundRect(mr, 4.5f, ColorFromHex(0x2B2D31));
                                DrawTextSimple(g.acronym.substr(0, 1), mr, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                            }
                            mini_idx++;
                        }
                    }
                    if (any_active) FillRoundRect(D2D1::RectF(0, y + 6.0f, 4.0f, y + 34.0f), 2.0f, p.text_primary);
                    else if (any_unread) FillRoundRect(D2D1::RectF(0, y + 16.0f, 4.0f, y + 24.0f), 2.0f, p.text_primary);
                    drawMentionBadge(fr, total_mentions);
                    AddHit(fr, "toggle_guild_folder", folder.id);
                }
                y += 48.0f;
            } else {
                // Expanded folder pill wrapping folder header + member guilds
                std::vector<const Guild*> members;
                for (const auto& gid : folder.guild_ids) {
                    auto it = gmap.find(gid);
                    if (it != gmap.end()) members.push_back(it->second);
                }
                float pill_h = 36.0f + static_cast<float>(members.size()) * 48.0f;
                D2D1_RECT_F pill = D2D1::RectF(12.0f, y, 60.0f, y + pill_h);
                if (pill.bottom > kTitleBarH && pill.top < rail_bottom) {
                    FillRoundRect(pill, 14.0f, ColorFromHex(0x1C1D22));
                }
                D2D1_RECT_F fhdr = D2D1::RectF(16.0f, y + 2.0f, 56.0f, y + 32.0f);
                if (fhdr.bottom > kTitleBarH && fhdr.top < rail_bottom) {
                    D2D1_COLOR_F fcol = folder.has_color ? ColorFromHex(folder.color) : p.blurple;
                    DrawFolderIcon(36.0f, y + 17.0f, fcol);
                    AddHit(fhdr, "toggle_guild_folder", folder.id);
                }
                y += 38.0f;
                for (const Guild* g : members) {
                    drawGuildItem(*g, y);
                    y += 48.0f;
                }
                y += 6.0f;
            }
        }
    } else {
        for (const auto& g : state.guilds) {
            drawGuildItem(g, y);
            y += 48.0f;
        }
    }

    // Add Server (+) button at bottom of guild list
    D2D1_RECT_F add_rc = D2D1::RectF(16.0f, y, 56.0f, y + 40.0f);
    if (add_rc.bottom > kTitleBarH && add_rc.top < rail_bottom) {
        bool add_hover = PtInRectF(add_rc, mx, my) && my < rail_bottom;
        FillRoundRect(add_rc, add_hover ? 10.0f : 12.0f, add_hover ? p.green : p.card_bg);
        brush_->SetColor(add_hover ? D2D1::ColorF(D2D1::ColorF::White) : p.green);
        rt_->DrawLine(D2D1::Point2F(36.0f, y + 12.0f), D2D1::Point2F(36.0f, y + 28.0f), brush_.Get(), 2.2f);
        rt_->DrawLine(D2D1::Point2F(28.0f, y + 20.0f), D2D1::Point2F(44.0f, y + 20.0f), brush_.Get(), 2.2f);
        AddHit(add_rc, "open_login");
    }

    rt_->PopAxisAlignedClip();
}

// =========================================================================
// 5. EXACT 2026 DM & CHANNEL SIDEBAR (clipped above floating user card)
// =========================================================================
void DiscordUiRenderer::RenderChannelSidebar(const AppState& state, const ThemePalette& p, float h, float mx, float my) {
    float x0 = kGuildRailW;
    float x1 = x0 + kSidebarW;
    brush_->SetColor(p.chrome_bg);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x1, h), brush_.Get());

    // Subtle frame borders (left/top/right hairlines matching 2026 Discord desktop refresh)
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x0 + 1.0f, h - kUserCardH - 12.0f), brush_.Get());
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x1, kTitleBarH + 1.0f), brush_.Get());
    rt_->FillRectangle(D2D1::RectF(x1 - 1.0f, kTitleBarH, x1, h), brush_.Get());

    // Top 48px header (or 128px Server Banner header when the active server has a banner!)
    const Guild* sidebar_guild = nullptr;
    if (!state.in_dms) {
        for (const auto& g : state.guilds) if (g.id == state.active_guild_id) { sidebar_guild = &g; break; }
    }
    ID2D1Bitmap* banner_bmp = (sidebar_guild && images_ && !sidebar_guild->banner_hash.empty())
                                  ? images_->GetCdnImage(rt_, sidebar_guild->BannerCdnPath())
                                  : nullptr;
    float hdr_h = banner_bmp ? 128.0f : kHeaderH;
    D2D1_RECT_F hdr = D2D1::RectF(x0, kTitleBarH, x1 - 1.0f, kTitleBarH + hdr_h);
    if (state.in_dms) {
        D2D1_RECT_F qs = D2D1::RectF(x0 + 8.0f, kTitleBarH + 9.0f, x1 - 10.0f, kTitleBarH + 37.0f);
        FillRoundRect(qs, 5.0f, p.card_bg);
        DrawRoundRect(qs, 5.0f, p.border, 1.0f);
        DrawTextSimple("Find or start a conversation", qs, fmt_center_.Get(), p.text_secondary);
        AddHit(qs, "open_quick_switcher");
    } else {
        std::string gname = sidebar_guild ? sidebar_guild->name : "Discord";
        if (banner_bmp) {
            rt_->DrawBitmap(banner_bmp, hdr);
            // Soft dark top scrim so the white server title & chevron remain crisp over bright banners
            brush_->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.52f));
            rt_->FillRectangle(D2D1::RectF(hdr.left, hdr.top, hdr.right, hdr.top + 48.0f), brush_.Get());
        }
        D2D1_RECT_F title_hdr = D2D1::RectF(x0 + 14.0f, hdr.top, x1 - 32.0f, hdr.top + kHeaderH);
        DrawTextSimple(gname, title_hdr, fmt_header_.Get(), banner_bmp ? D2D1::ColorF(D2D1::ColorF::White) : p.text_primary);
        brush_->SetColor(banner_bmp ? D2D1::ColorF(D2D1::ColorF::White) : p.text_secondary);
        rt_->DrawLine(D2D1::Point2F(x1 - 24.0f, hdr.top + 22.0f), D2D1::Point2F(x1 - 19.0f, hdr.top + 27.0f), brush_.Get(), 1.5f);
        rt_->DrawLine(D2D1::Point2F(x1 - 19.0f, hdr.top + 27.0f), D2D1::Point2F(x1 - 14.0f, hdr.top + 22.0f), brush_.Get(), 1.5f);
    }

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, hdr.bottom - 1.0f, x1, hdr.bottom), brush_.Get());

    float voice_bar_h = state.voice_channel_id.empty() ? 0.0f : 54.0f;
    float list_bottom = h - kUserCardH - 12.0f - voice_bar_h;

    rt_->PushAxisAlignedClip(D2D1::RectF(x0, hdr.bottom, x1 - 1.0f, list_bottom), D2D1_ANTIALIAS_MODE_ALIASED);
    float y = hdr.bottom + 8.0f - state.channel_scroll_offset;

    // Server Boost Goal pill bar (matches real Discord when server has active boosts!)
    if (!state.in_dms && sidebar_guild && sidebar_guild->premium_subscription_count > 0) {
        int boosts = sidebar_guild->premium_subscription_count;
        int goal = (boosts < 2) ? 2 : ((boosts < 7) ? 7 : ((boosts < 14) ? 14 : (boosts < 33 ? 33 : boosts)));
        float frac = std::clamp(static_cast<float>(boosts) / static_cast<float>((std::max)(1, goal)), 0.08f, 1.0f);
        D2D1_RECT_F bbar = D2D1::RectF(x0 + 10.0f, y, x1 - 12.0f, y + 24.0f);
        if (bbar.bottom > hdr.bottom && bbar.top < list_bottom) {
            FillRoundRect(bbar, 12.0f, p.card_bg);
            DrawRoundRect(bbar, 12.0f, p.border, 1.0f);
            float fw = (bbar.right - bbar.left) * frac;
            FillRoundRect(D2D1::RectF(bbar.left, bbar.top, bbar.left + (std::max)(24.0f, fw), bbar.bottom), 12.0f, ColorFromHex(0xB845E0, 0.45f));
            DrawTextSimple("Boost Goal", D2D1::RectF(bbar.left + 10.0f, bbar.top, bbar.left + 96.0f, bbar.bottom), fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            std::string btxt = (boosts >= goal ? (std::to_string(boosts) + " Boosts >") : (std::to_string(boosts) + "/" + std::to_string(goal) + " Boosts >"));
            DrawTextSimple(btxt, D2D1::RectF(bbar.left + 94.0f, bbar.top, bbar.right - 8.0f, bbar.bottom), fmt_right_.Get(), p.text_secondary);
        }
        y += 32.0f;
    }

    if (state.in_dms) {
        // Exact 2026 Discord DM sidebar navigation items + Native Customization Studio
        const char* nav_labels[] = {"Friends", "Message Requests", "Nitro", "Shop", "Family Center", "Quests", "Customization"};
        for (int i = 0; i < 7; ++i) {
            D2D1_RECT_F row = D2D1::RectF(x0 + 8.0f, y, x1 - 10.0f, y + 36.0f);
            bool active = state.show_friends_view && state.dm_nav_section == i;
            if (active || (PtInRectF(row, mx, my) && my < list_bottom)) {
                FillRoundRect(row, 6.0f, active ? p.active_bg : p.hover_bg);
            }
            D2D1_COLOR_F col = active ? p.text_primary : p.text_secondary;
            if (i == 0) DrawMembersIcon(x0 + 26.0f, y + 18.0f, col);
            else if (i == 1) DrawEnvelopeIcon(x0 + 26.0f, y + 18.0f, col);
            else if (i == 2) DrawNitroIcon(x0 + 26.0f, y + 18.0f, col);
            else if (i == 3) DrawShopIcon(x0 + 26.0f, y + 18.0f, col);
            else if (i == 4) DrawFamilyIcon(x0 + 26.0f, y + 18.0f, col);
            else if (i == 5) DrawQuestIcon(x0 + 26.0f, y + 18.0f, col);
            else DrawPaletteIcon(x0 + 26.0f, y + 18.0f, active ? p.text_primary : p.blurple);
            DrawTextSimple(nav_labels[i], D2D1::RectF(x0 + 44.0f, y, x1 - 54.0f, y + 36.0f), fmt_body_nowrap_.Get(), col);
            if (i == 2) { // White "NEW" pill on Nitro (exact screenshot #1 match!)
                D2D1_RECT_F badge = D2D1::RectF(x1 - 50.0f, y + 10.0f, x1 - 16.0f, y + 26.0f);
                FillRoundRect(badge, 8.0f, D2D1::ColorF(D2D1::ColorF::White));
                DrawTextSimple("NEW", badge, fmt_badge_.Get(), ColorFromHex(0x121214));
            } else if (i == 6) { // Blurple "NEW" pill on Customization Studio
                D2D1_RECT_F badge = D2D1::RectF(x1 - 50.0f, y + 10.0f, x1 - 16.0f, y + 26.0f);
                FillRoundRect(badge, 8.0f, p.blurple);
                DrawTextSimple("NEW", badge, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            }
            if (row.bottom > hdr.bottom && row.top < list_bottom) AddHit(row, "dm_nav", std::to_string(i));
            y += 38.0f;
        }

        y += 6.0f;
        brush_->SetColor(p.border);
        rt_->FillRectangle(D2D1::RectF(x0 + 12.0f, y, x1 - 12.0f, y + 1.0f), brush_.Get());
        y += 10.0f;

        DrawTextSimple("Direct Messages", D2D1::RectF(x0 + 14.0f, y, x1 - 32.0f, y + 20.0f), fmt_category_.Get(), p.text_muted);
        D2D1_RECT_F dm_plus = D2D1::RectF(x1 - 30.0f, y - 2.0f, x1 - 10.0f, y + 20.0f);
        DrawTextSimple("+", dm_plus, fmt_header_.Get(), PtInRectF(dm_plus, mx, my) ? p.text_primary : p.text_muted);
        if (dm_plus.bottom > hdr.bottom && dm_plus.top < list_bottom) AddHit(dm_plus, "open_new_message");
        y += 26.0f;

        for (const auto& dm : state.dm_channels) {
            D2D1_RECT_F row = D2D1::RectF(x0 + 8.0f, y, x1 - 10.0f, y + 42.0f);
            if (row.bottom > hdr.bottom && row.top < list_bottom) {
                bool active = !state.show_friends_view && state.active_channel_id == dm.id;
                if (active || (PtInRectF(row, mx, my) && my < list_bottom)) {
                    FillRoundRect(row, 6.0f, active ? p.active_bg : p.hover_bg);
                }
                DrawAvatar(x0 + 28.0f, y + 21.0f, 16.0f, ColorFromId(dm.recipient_id.empty() ? dm.id : dm.recipient_id),
                           InitialsOf(dm.name), dm.AvatarCdnPath(), dm.type == ChannelType::DM && !dm.recipient_system,
                           dm.recipient_status, active ? p.active_bg : p.chrome_bg);
                bool has_sub = !dm.topic.empty();
                if (has_sub) {
                    DrawTextSimple(dm.name, D2D1::RectF(x0 + 52.0f, y + 3.0f, x1 - (dm.recipient_system ? 74.0f : 14.0f), y + 22.0f),
                                   fmt_body_nowrap_.Get(), active ? p.text_primary : p.text_secondary);
                    if (dm.recipient_system) {
                        float ox = x0 + 52.0f + (std::min)(110.0f, static_cast<float>(dm.name.size()) * 8.2f + 6.0f);
                        D2D1_RECT_F ob = D2D1::RectF(ox, y + 5.0f, ox + 54.0f, y + 20.0f);
                        FillRoundRect(ob, 4.0f, p.blurple);
                        DrawTextSimple("OFFICIAL", ob, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    }
                    DrawTextSimple(dm.topic, D2D1::RectF(x0 + 52.0f, y + 21.0f, x1 - 14.0f, y + 38.0f),
                                   fmt_small_nowrap_.Get(), p.text_muted);
                } else {
                    DrawTextSimple(dm.name, D2D1::RectF(x0 + 52.0f, y, x1 - 14.0f, y + 42.0f),
                                   fmt_body_nowrap_.Get(), active ? p.text_primary : p.text_secondary);
                }
                AddHit(row, "select_channel", dm.id);
            }
            y += 44.0f;
        }
    } else {
        const Guild* active_guild = nullptr;
        for (const auto& g : state.guilds) if (g.id == state.active_guild_id) { active_guild = &g; break; }
        if (active_guild) {
            std::map<std::string, bool> cat_collapsed;
            for (const auto& ch : active_guild->channels) if (ch.type == ChannelType::GuildCategory) cat_collapsed[ch.id] = ch.collapsed;
            for (const auto& ch : active_guild->channels) {
                if (ch.type == ChannelType::GuildCategory) {
                    y += 8.0f;
                    D2D1_RECT_F cr = D2D1::RectF(x0 + 4.0f, y, x1 - 10.0f, y + 22.0f);
                    DrawTextSimple((ch.collapsed ? "> " : "v ") + ch.name,
                                   D2D1::RectF(x0 + 12.0f, y, x1 - 12.0f, y + 22.0f), fmt_category_.Get(), p.text_muted);
                    if (cr.bottom > hdr.bottom && cr.top < list_bottom) AddHit(cr, "toggle_category", ch.id);
                    y += 24.0f;
                    continue;
                }
                if (!ch.parent_id.empty() && cat_collapsed[ch.parent_id]) continue;

                D2D1_RECT_F row = D2D1::RectF(x0 + 8.0f, y, x1 - 10.0f, y + 32.0f);
                bool active = ch.IsVoiceLike() ? (state.voice_channel_id == ch.id) : (state.active_channel_id == ch.id);
                if (row.bottom > hdr.bottom && row.top < list_bottom) {
                    if (active || (PtInRectF(row, mx, my) && my < list_bottom)) FillRoundRect(row, 6.0f, active ? p.active_bg : p.hover_bg);
                }

                if (ch.IsVoiceLike()) {
                    DrawSpeakerIcon(x0 + 24.0f, y + 16.0f, active ? p.green : p.text_muted);
                    DrawTextSimple(ch.name, D2D1::RectF(x0 + 38.0f, y, x1 - 14.0f, y + 32.0f),
                                   fmt_body_nowrap_.Get(), active ? p.text_primary : (ch.muted ? p.text_muted : p.text_secondary));
                    if (row.bottom > hdr.bottom && row.top < list_bottom) AddHit(row, "join_voice", active_guild->id, ch.id);
                    y += 34.0f;
                    for (const auto& vp : ch.voice_participants) {
                        bool is_me = (vp == state.me.display_name);
                        DrawAvatar(x0 + 44.0f, y + 13.0f, 10.5f, ColorFromId(vp), InitialsOf(vp),
                                   is_me ? state.me.AvatarCdnPath() : "", false, PresenceStatus::Online, p.chrome_bg, is_me && state.is_speaking);
                        DrawTextSimple(vp, D2D1::RectF(x0 + 62.0f, y + 3.0f, x1 - 14.0f, y + 23.0f),
                                       fmt_small_nowrap_.Get(), (is_me && state.is_speaking) ? p.text_primary : p.text_secondary);
                        y += 28.0f;
                    }
                } else {
                    bool is_unread = ch.has_unread || (!active_guild->is_live_guild && ch.unread_count > 0);
                    if ((is_unread || ch.mention_count > 0) && !active && !ch.muted) {
                        FillRoundRect(D2D1::RectF(x0, y + 12.0f, x0 + 4.0f, y + 20.0f), 2.0f, p.text_primary);
                    }
                    D2D1_COLOR_F ic_col = active ? p.text_secondary : p.text_muted;
                    if (ch.type == ChannelType::GuildAnnouncement) {
                        DrawMegaphoneIcon(x0 + 23.0f, y + 16.0f, ic_col);
                    } else {
                        DrawTextSimple("#", D2D1::RectF(x0 + 16.0f, y, x0 + 34.0f, y + 32.0f), fmt_header_.Get(), ic_col);
                    }
                    float right_pad = ch.mention_count > 0 ? 44.0f : 14.0f;
                    D2D1_COLOR_F txt_col = (active || ((is_unread || ch.mention_count > 0) && !ch.muted))
                                               ? p.text_primary
                                               : (ch.muted ? p.text_muted : p.text_secondary);
                    DrawTextSimple(ch.name, D2D1::RectF(x0 + 35.0f, y, x1 - right_pad, y + 32.0f),
                                   fmt_body_nowrap_.Get(), txt_col);
                    if (ch.mention_count > 0 && row.bottom > hdr.bottom && row.top < list_bottom) {
                        std::string mstr = ch.mention_count > 99 ? "99+" : std::to_string(ch.mention_count);
                        float mw = (std::max)(18.0f, static_cast<float>(mstr.size()) * 6.5f + 8.0f);
                        D2D1_RECT_F badge = D2D1::RectF(row.right - mw - 6.0f, y + 8.0f, row.right - 6.0f, y + 24.0f);
                        FillRoundRect(badge, 8.0f, ColorFromHex(0xF23F43));
                        DrawTextSimple(mstr, badge, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    }
                    if (row.bottom > hdr.bottom && row.top < list_bottom) AddHit(row, "select_channel", ch.id);
                    y += 34.0f;
                }
            }
        }
    }
    rt_->PopAxisAlignedClip();

    // Voice connected mini-card above floating user card
    if (!state.voice_channel_id.empty()) {
        D2D1_RECT_F vr = D2D1::RectF(8.0f, h - kUserCardH - 64.0f, x1 - 8.0f, h - kUserCardH - 14.0f);
        FillRoundRect(vr, 8.0f, p.card_bg);
        DrawRoundRect(vr, 8.0f, p.border, 1.0f);
        DrawTextSimple("Voice Connected", D2D1::RectF(vr.left + 12.0f, vr.top + 6.0f, vr.right - 42.0f, vr.top + 22.0f), fmt_category_.Get(), p.green);
        DrawTextSimple(state.voice_channel_name, D2D1::RectF(vr.left + 12.0f, vr.top + 22.0f, vr.right - 42.0f, vr.top + 38.0f), fmt_small_nowrap_.Get(), p.text_muted);
        float bar_w = (vr.right - vr.left - 60.0f) * state.mic_level;
        FillRoundRect(D2D1::RectF(vr.left + 12.0f, vr.bottom - 8.0f, vr.right - 48.0f, vr.bottom - 4.0f), 2.0f, p.hover_bg);
        if (bar_w > 1.0f) FillRoundRect(D2D1::RectF(vr.left + 12.0f, vr.bottom - 8.0f, vr.left + 12.0f + bar_w, vr.bottom - 4.0f), 2.0f, p.green);

        D2D1_RECT_F disc = D2D1::RectF(vr.right - 36.0f, vr.top + 11.0f, vr.right - 8.0f, vr.top + 39.0f);
        if (PtInRectF(disc, mx, my)) FillRoundRect(disc, 5.0f, p.hover_bg);
        ID2D1Bitmap* disc_bmp = images_ ? images_->GetLocalAsset(rt_, L"icons\\disconnect.png") : nullptr;
        if (disc_bmp) rt_->DrawBitmap(disc_bmp, D2D1::RectF(disc.left + 4.0f, disc.top + 4.0f, disc.right - 4.0f, disc.bottom - 4.0f));
        else DrawTextSimple("X", disc, fmt_center_bold_.Get(), p.red);
        AddHit(disc, "leave_voice");
    }
}

// =========================================================================
// 6. EXACT 2026 FLOATING BOTTOM USER CARD (spans Guild Rail + Sidebar!)
// =========================================================================
void DiscordUiRenderer::RenderFloatingUserCard(const AppState& state, const ThemePalette& p, float h, float mx, float my) {
    float x1 = kGuildRailW + kSidebarW - 8.0f;
    D2D1_RECT_F card = D2D1::RectF(8.0f, h - kUserCardH - 8.0f, x1, h - 8.0f);
    FillRoundRect(card, 8.0f, p.card_bg);
    DrawRoundRect(card, 8.0f, p.border, 1.0f);

    D2D1_RECT_F av_hit = D2D1::RectF(card.left + 6.0f, card.top + 6.0f, card.right - 110.0f, card.bottom - 6.0f);
    if (PtInRectF(av_hit, mx, my)) FillRoundRect(av_hit, 6.0f, p.hover_bg);

    DrawAvatar(card.left + 26.0f, (card.top + card.bottom) * 0.5f, 16.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
               state.me.AvatarCdnPath(), true, state.me.status, p.card_bg, state.is_speaking);
    if (const auto* my_dec = state.customization.FindDecoration(state.customization.equipped_decoration_id)) {
        DrawAvatarDecoration(card.left + 26.0f, (card.top + card.bottom) * 0.5f, 16.0f, *my_dec, state.anim_time, true);
    } else if (!state.me.DecorationCdnPath().empty()) {
        DrawCdnAvatarDecoration(card.left + 26.0f, (card.top + card.bottom) * 0.5f, 16.0f, state.me.DecorationCdnPath());
    }
    DrawTextSimple(state.me.username.empty() ? state.me.display_name : state.me.username,
                   D2D1::RectF(card.left + 50.0f, card.top + 9.0f, card.right - 112.0f, card.top + 28.0f),
                   fmt_body_nowrap_.Get(), p.text_primary);
    std::string sub = !state.rpc_activity_name.empty() ? ("Playing " + state.rpc_activity_name) : StatusLabel(state.me.status);
    DrawTextSimple(sub, D2D1::RectF(card.left + 50.0f, card.top + 27.0f, card.right - 112.0f, card.top + 45.0f),
                   fmt_small_nowrap_.Get(), p.text_muted);
    AddHit(av_hit, "toggle_profile_popover");

    D2D1_RECT_F b_mute = D2D1::RectF(card.right - 104.0f, card.top + 11.0f, card.right - 72.0f, card.bottom - 11.0f);
    D2D1_RECT_F b_deaf = D2D1::RectF(card.right - 70.0f, card.top + 11.0f, card.right - 38.0f, card.bottom - 11.0f);
    D2D1_RECT_F b_gear = D2D1::RectF(card.right - 36.0f, card.top + 11.0f, card.right - 6.0f, card.bottom - 11.0f);

    if (PtInRectF(b_mute, mx, my)) FillRoundRect(b_mute, 5.0f, p.hover_bg);
    if (PtInRectF(b_deaf, mx, my)) FillRoundRect(b_deaf, 5.0f, p.hover_bg);
    if (PtInRectF(b_gear, mx, my)) FillRoundRect(b_gear, 5.0f, p.hover_bg);

    DrawMicIcon((b_mute.left + b_mute.right) * 0.5f, (b_mute.top + b_mute.bottom) * 0.5f, state.self_mute, p.text_secondary, p.red);
    DrawHeadsetIcon((b_deaf.left + b_deaf.right) * 0.5f, (b_deaf.top + b_deaf.bottom) * 0.5f, state.self_deaf, p.text_secondary, p.red);
    DrawGearIcon((b_gear.left + b_gear.right) * 0.5f, (b_gear.top + b_gear.bottom) * 0.5f, p.text_secondary);

    AddHit(b_mute, "toggle_mute");
    AddHit(b_deaf, "toggle_deaf");
    AddHit(b_gear, "open_settings");
}

// =========================================================================
// 7. FRIENDS VIEW (DM HOME)
// =========================================================================
void DiscordUiRenderer::RenderFriendsView(const AppState& state, const ThemePalette& p, float x0, float w, float h, float mx, float my) {
    float x1 = x0 + w;
    brush_->SetColor(p.chat_bg);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x1, h), brush_.Get());

    if (state.dm_nav_section == 1) {
        // Message Requests view (Requests / Spam tabs with state-derived counts)
        D2D1_RECT_F hdr = D2D1::RectF(x0, kTitleBarH, x1, kTitleBarH + kHeaderH);
        DrawEnvelopeIcon(x0 + 24.0f, hdr.top + 24.0f, p.text_muted);
        DrawTextSimple("Message Requests", D2D1::RectF(x0 + 42.0f, hdr.top, x0 + 200.0f, hdr.bottom), fmt_header_.Get(), p.text_primary);

        int req_cnt = 0, spam_cnt = 0;
        for (const auto& mr : state.message_requests) {
            if (mr.is_spam) spam_cnt++; else req_cnt++;
        }
        std::string t0 = (req_cnt > 0) ? ("Requests (" + std::to_string(req_cnt) + ")") : "Requests";
        std::string t1 = (spam_cnt > 0) ? ("Spam (" + std::to_string(spam_cnt) + ")") : "Spam";
        D2D1_RECT_F r0 = D2D1::RectF(x0 + 210.0f, hdr.top + 10.0f, x0 + 318.0f, hdr.bottom - 10.0f);
        D2D1_RECT_F r1 = D2D1::RectF(x0 + 326.0f, hdr.top + 10.0f, x0 + 422.0f, hdr.bottom - 10.0f);
        if (state.msg_requests_tab == 0 || PtInRectF(r0, mx, my)) FillRoundRect(r0, 5.0f, state.msg_requests_tab == 0 ? p.active_bg : p.hover_bg);
        if (state.msg_requests_tab == 1 || PtInRectF(r1, mx, my)) FillRoundRect(r1, 5.0f, state.msg_requests_tab == 1 ? p.active_bg : p.hover_bg);
        DrawTextSimple(t0, r0, fmt_center_bold_.Get(), state.msg_requests_tab == 0 ? p.text_primary : p.text_secondary);
        DrawTextSimple(t1, r1, fmt_center_bold_.Get(), state.msg_requests_tab == 1 ? p.text_primary : p.text_secondary);
        AddHit(r0, "msg_requests_tab", "0");
        AddHit(r1, "msg_requests_tab", "1");

        brush_->SetColor(p.border);
        rt_->FillRectangle(D2D1::RectF(x0, hdr.bottom - 1.0f, x1, hdr.bottom), brush_.Get());

        float y = hdr.bottom + 24.0f;
        std::vector<const AppState::MessageRequest*> shown;
        for (const auto& mr : state.message_requests) {
            if ((state.msg_requests_tab == 1) == mr.is_spam) shown.push_back(&mr);
        }
        if (shown.empty()) {
            float cx = x0 + w * 0.5f, cy = hdr.bottom + 140.0f;
            ID2D1Bitmap* sheet = images_ ? images_->GetLocalAsset(rt_, L"splash_anim.png") : nullptr;
            if (sheet) {
                rt_->DrawBitmap(sheet, D2D1::RectF(cx - 56.0f, cy - 56.0f, cx + 56.0f, cy + 56.0f),
                                1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1::RectF(0, 0, 128.0f, 128.0f));
            } else {
                DrawClydeLogo(cx, cy, 2.2f, p.text_muted, p.chat_bg);
            }
            DrawTextSimple(state.msg_requests_tab == 0 ? "There are no pending message requests. Here's Wumpus for now." : "No spam requests.",
                           D2D1::RectF(x0 + 24.0f, cy + 68.0f, x1 - 24.0f, cy + 96.0f), fmt_center_bold_.Get(), p.text_muted);
        } else {
            DrawTextSimple("SPAM — " + std::to_string(shown.size()),
                           D2D1::RectF(x0 + 24.0f, y, x1 - 24.0f, y + 20.0f), fmt_category_.Get(), p.text_muted);
            y += 28.0f;
            for (const auto* mr : shown) {
                D2D1_RECT_F row = D2D1::RectF(x0 + 18.0f, y, x1 - 18.0f, y + 60.0f);
                brush_->SetColor(p.border);
                rt_->FillRectangle(D2D1::RectF(row.left, row.top, row.right, row.top + 1.0f), brush_.Get());
                if (PtInRectF(row, mx, my)) FillRoundRect(row, 6.0f, p.hover_bg);
                DrawAvatar(row.left + 26.0f, y + 30.0f, 18.0f, mr->user.avatar_color, InitialsOf(mr->user.display_name),
                           mr->user.AvatarCdnPath(), false, mr->user.status, PtInRectF(row, mx, my) ? p.hover_bg : p.chat_bg);
                DrawTextSimple(mr->user.display_name, D2D1::RectF(row.left + 56.0f, y + 10.0f, row.left + 170.0f, y + 30.0f), fmt_body_bold_.Get(), p.text_primary);
                DrawTextSimple("@" + mr->user.username + "  •  " + mr->date,
                               D2D1::RectF(row.left + 174.0f, y + 10.0f, row.right - 210.0f, y + 30.0f), fmt_small_nowrap_.Get(), p.text_muted);
                DrawTextSimple(mr->mutual_context, D2D1::RectF(row.left + 56.0f, y + 32.0f, row.right - 210.0f, y + 50.0f), fmt_small_nowrap_.Get(), p.text_muted);

                D2D1_RECT_F acc = D2D1::RectF(row.right - 196.0f, y + 14.0f, row.right - 106.0f, y + 46.0f);
                D2D1_RECT_F rep = D2D1::RectF(row.right - 98.0f, y + 14.0f, row.right - 12.0f, y + 46.0f);
                FillRoundRect(acc, 5.0f, p.active_bg);
                FillRoundRect(rep, 5.0f, p.red);
                DrawTextSimple("Accept DM", acc, fmt_small_nowrap_.Get(), p.text_primary);
                DrawTextSimple("Report Spam", rep, fmt_small_nowrap_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                AddHit(acc, "accept_msg_request", mr->user.id);
                AddHit(rep, "report_msg_request", mr->user.id);
                y += 62.0f;
            }
        }
        return;
    }

    D2D1_RECT_F hdr = D2D1::RectF(x0, kTitleBarH, x1, kTitleBarH + kHeaderH);
    DrawMembersIcon(x0 + 24.0f, hdr.top + 24.0f, p.text_muted);
    DrawTextSimple("Friends", D2D1::RectF(x0 + 42.0f, hdr.top, x0 + 112.0f, hdr.bottom), fmt_header_.Get(), p.text_primary);

    const char* tabs[] = {"Online", "All", "Pending"};
    float tx = x0 + 124.0f;
    for (int i = 0; i < 3; ++i) {
        D2D1_RECT_F tr = D2D1::RectF(tx, hdr.top + 10.0f, tx + 68.0f, hdr.bottom - 10.0f);
        bool active = state.friends_tab == i;
        if (active || PtInRectF(tr, mx, my)) FillRoundRect(tr, 5.0f, active ? p.active_bg : p.hover_bg);
        DrawTextSimple(tabs[i], tr, fmt_center_bold_.Get(), active ? p.text_primary : p.text_secondary);
        AddHit(tr, "friends_tab", std::to_string(i));
        tx += 76.0f;
    }

    D2D1_RECT_F add_btn = D2D1::RectF(tx + 4.0f, hdr.top + 10.0f, tx + 96.0f, hdr.bottom - 10.0f);
    bool add_active = (state.friends_tab == 3);
    FillRoundRect(add_btn, 5.0f, add_active ? p.active_bg : p.blurple);
    DrawTextSimple("Add Friend", add_btn, fmt_center_bold_.Get(), add_active ? p.green : D2D1::ColorF(D2D1::ColorF::White));
    AddHit(add_btn, "friends_tab", "3");

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, hdr.bottom - 1.0f, x1, hdr.bottom), brush_.Get());

    // Responsive Active Now sidebar (340px wide when window has room)
    bool show_active_now = (w > 780.0f);
    float active_w = show_active_now ? 340.0f : 0.0f;
    float list_x1 = x1 - active_w;

    if (state.friends_tab == 3) {
        // Add Friend page (Active Now remains visible on the right!)
        float ax = x0 + 28.0f, ay = hdr.bottom + 24.0f, aw = list_x1 - x0 - 56.0f;
        DrawTextSimple("Add Friend", D2D1::RectF(ax, ay, ax + aw, ay + 26.0f), fmt_section_.Get(), p.text_primary);
        ay += 28.0f;
        DrawTextSimple("You can add friends with their Discord username.",
                       D2D1::RectF(ax, ay, ax + aw, ay + 22.0f), fmt_small_.Get(), p.text_secondary);
        ay += 30.0f;

        // Shared rounded two-part username + optional personalized request box
        D2D1_RECT_F shared_box = D2D1::RectF(ax, ay, ax + aw, ay + 102.0f);
        FillRoundRect(shared_box, 8.0f, p.chrome_bg);
        DrawRoundRect(shared_box, 8.0f, p.blurple, 1.2f);

        D2D1_RECT_F ubox = D2D1::RectF(ax, ay, ax + aw, ay + 48.0f);
        DrawTextSimple(state.add_friend_username.empty() ? "You can add friends with their Discord username." : state.add_friend_username,
                       D2D1::RectF(ubox.left + 14.0f, ubox.top, ubox.right - 168.0f, ubox.bottom),
                       fmt_body_nowrap_.Get(), state.add_friend_username.empty() ? p.text_muted : p.text_primary);
        AddHit(D2D1::RectF(ubox.left, ubox.top, ubox.right - 162.0f, ubox.bottom), "add_friend_focus", "0");

        bool can_send = !state.add_friend_username.empty();
        D2D1_RECT_F sbtn = D2D1::RectF(ubox.right - 156.0f, ubox.top + 8.0f, ubox.right - 8.0f, ubox.bottom - 8.0f);
        FillRoundRect(sbtn, 5.0f, can_send ? p.blurple : ColorFromHex(0x3B428A));
        DrawTextSimple("Send Friend Request", sbtn, fmt_small_nowrap_.Get(),
                       can_send ? D2D1::ColorF(D2D1::ColorF::White) : p.text_muted);
        if (can_send) AddHit(sbtn, "send_friend_request");

        brush_->SetColor(p.border);
        rt_->FillRectangle(D2D1::RectF(ax + 12.0f, ay + 48.0f, ax + aw - 12.0f, ay + 49.0f), brush_.Get());

        D2D1_RECT_F nbox = D2D1::RectF(ax, ay + 49.0f, ax + aw, ay + 102.0f);
        int remaining = 120 - static_cast<int>(state.add_friend_note.size());
        DrawTextSimple(state.add_friend_note.empty() ? "Add a personalized note (optional)" : state.add_friend_note,
                       D2D1::RectF(nbox.left + 14.0f, nbox.top + 6.0f, nbox.right - 56.0f, nbox.bottom - 6.0f),
                       fmt_small_.Get(), state.add_friend_note.empty() ? p.text_muted : p.text_primary);
        DrawTextSimple(std::to_string(remaining), D2D1::RectF(nbox.right - 48.0f, nbox.bottom - 26.0f, nbox.right - 12.0f, nbox.bottom - 6.0f),
                       fmt_right_.Get(), p.text_muted);
        AddHit(nbox, "add_friend_focus", "1");
        ay += 110.0f;

        DrawTextSimple("This will send a friend request. You can also send a DM if you share a server.",
                       D2D1::RectF(ax, ay, ax + aw, ay + 20.0f), fmt_small_.Get(), p.text_muted);
        ay += 24.0f;

        if (!state.add_friend_status.empty()) {
            DrawTextSimple(state.add_friend_status, D2D1::RectF(ax, ay, ax + aw, ay + 24.0f), fmt_small_.Get(), p.green);
            ay += 28.0f;
        }

        brush_->SetColor(p.border);
        rt_->FillRectangle(D2D1::RectF(ax, ay + 6.0f, ax + aw, ay + 7.0f), brush_.Get());
        ay += 22.0f;

        DrawTextSimple("Other Places to Make Friends", D2D1::RectF(ax, ay, ax + aw, ay + 22.0f), fmt_header_.Get(), p.text_primary);
        ay += 24.0f;
        DrawTextSimple("Meet new people in public communities and servers.", D2D1::RectF(ax, ay, ax + aw, ay + 20.0f), fmt_small_.Get(), p.text_muted);
        ay += 28.0f;
        D2D1_RECT_F disc = D2D1::RectF(ax, ay, ax + 310.0f, ay + 54.0f);
        FillRoundRect(disc, 8.0f, PtInRectF(disc, mx, my) ? p.hover_bg : p.card_bg);
        DrawRoundRect(disc, 8.0f, p.border, 1.0f);
        DrawGlobeIcon(disc.left + 26.0f, (disc.top + disc.bottom) * 0.5f, p.green);
        DrawTextSimple("Explore Discoverable Servers", D2D1::RectF(disc.left + 48.0f, disc.top, disc.right - 32.0f, disc.bottom),
                       fmt_body_nowrap_.Get(), p.text_primary);
        DrawTextSimple(">", D2D1::RectF(disc.right - 28.0f, disc.top, disc.right - 10.0f, disc.bottom), fmt_center_bold_.Get(), p.text_muted);
        AddHit(disc, "open_quick_switcher");
    } else {
        // Search bar below header (exact 2026 Discord: magnifying glass on LEFT, clear X on right)
        D2D1_RECT_F sbox = D2D1::RectF(x0 + 24.0f, hdr.bottom + 14.0f, list_x1 - 24.0f, hdr.bottom + 48.0f);
        FillRoundRect(sbox, 6.0f, p.chrome_bg);
        DrawRoundRect(sbox, 6.0f, state.friends_search_focused ? p.blurple : p.border, 1.0f);
        DrawSearchIcon(sbox.left + 16.0f, (sbox.top + sbox.bottom) * 0.5f, p.text_muted);
        if (state.friends_search_select_all && !state.friends_search.empty()) {
            FillRoundRect(D2D1::RectF(sbox.left + 30.0f, sbox.top + 6.0f, sbox.right - 40.0f, sbox.bottom - 6.0f), 3.0f, ColorFromHex(0x5865F2, 0.4f));
        }
        if (!state.friends_search.empty()) {
            D2D1_RECT_F clr = D2D1::RectF(sbox.right - 34.0f, sbox.top + 4.0f, sbox.right - 6.0f, sbox.bottom - 4.0f);
            DrawTextSimple("X", clr, fmt_center_bold_.Get(), PtInRectF(clr, mx, my) ? p.text_primary : p.text_muted);
            AddHit(clr, "clear_friends_search");
        }
        DrawTextSimple(state.friends_search.empty() ? "Search" : state.friends_search,
                       D2D1::RectF(sbox.left + 32.0f, sbox.top, sbox.right - 38.0f, sbox.bottom),
                       fmt_body_nowrap_.Get(), state.friends_search.empty() ? p.text_muted : p.text_primary);
        AddHit(D2D1::RectF(sbox.left, sbox.top, sbox.right - (state.friends_search.empty() ? 0.0f : 36.0f), sbox.bottom), "focus_friends_search");

    auto matchesQuery = [&](const User& u) -> bool {
        if (state.friends_search.empty()) return true;
        std::string q = state.friends_search;
        std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        auto has = [&](const std::string& s) {
            std::string l = s;
            std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return l.find(q) != std::string::npos;
        };
        return has(u.display_name) || has(u.username) || has(u.custom_status) || has(u.activity_text);
    };

    float list_top = sbox.bottom + 14.0f;
    rt_->PushAxisAlignedClip(D2D1::RectF(x0, list_top, list_x1, h), D2D1_ANTIALIAS_MODE_ALIASED);
    float y = list_top + 4.0f - state.friends_scroll_offset;

    if (state.friends_tab == 2) {
        // Pending Friend Requests tab
        std::vector<const AppState::FriendRequest*> reqs;
        for (const auto& r : state.pending_friends) {
            if (matchesQuery(r.user)) reqs.push_back(&r);
        }
        DrawTextSimple("Pending — " + std::to_string(reqs.size()),
                       D2D1::RectF(x0 + 24.0f, y, list_x1 - 24.0f, y + 20.0f), fmt_small_nowrap_.Get(), p.text_secondary);
        y += 28.0f;

        if (reqs.empty()) {
            DrawTextSimple(state.friends_search.empty() ? "There are no pending friend requests." : "No one with that name could be found.",
                           D2D1::RectF(x0 + 24.0f, y + 24.0f, list_x1 - 24.0f, y + 54.0f), fmt_center_.Get(), p.text_muted);
        } else {
            for (const auto* r : reqs) {
                const User& u = r->user;
                D2D1_RECT_F row = D2D1::RectF(x0 + 18.0f, y, list_x1 - 18.0f, y + 58.0f);
                brush_->SetColor(p.border);
                rt_->FillRectangle(D2D1::RectF(row.left, row.top, row.right, row.top + 1.0f), brush_.Get());
                bool row_hover = PtInRectF(row, mx, my);
                if (row_hover) FillRoundRect(row, 6.0f, p.hover_bg);

                DrawAvatar(row.left + 26.0f, y + 29.0f, 18.0f, u.avatar_color, InitialsOf(u.display_name),
                           u.AvatarCdnPath(), true, u.status, row_hover ? p.hover_bg : p.chat_bg);
                DrawTextSimple(u.display_name, D2D1::RectF(row.left + 56.0f, y + 10.0f, row.right - 100.0f, y + 30.0f),
                               fmt_body_bold_.Get(), p.text_primary);
                DrawTextSimple(r->incoming ? "Incoming Friend Request" : "Outgoing Friend Request",
                               D2D1::RectF(row.left + 56.0f, y + 30.0f, row.right - 100.0f, y + 48.0f),
                               fmt_small_nowrap_.Get(), p.text_muted);

                // Accept (if incoming) + Ignore/Cancel buttons
                D2D1_RECT_F b_rej = D2D1::RectF(row.right - 44.0f, y + 11.0f, row.right - 8.0f, y + 47.0f);
                FillRoundRect(b_rej, 18.0f, PtInRectF(b_rej, mx, my) ? p.active_bg : p.card_bg);
                DrawTextSimple("X", b_rej, fmt_center_bold_.Get(), PtInRectF(b_rej, mx, my) ? p.red : p.text_secondary);
                AddHit(b_rej, "reject_friend", u.id);

                if (r->incoming) {
                    D2D1_RECT_F b_acc = D2D1::RectF(row.right - 88.0f, y + 11.0f, row.right - 52.0f, y + 47.0f);
                    FillRoundRect(b_acc, 18.0f, PtInRectF(b_acc, mx, my) ? p.active_bg : p.card_bg);
                    DrawTextSimple("✓", b_acc, fmt_center_bold_.Get(), PtInRectF(b_acc, mx, my) ? p.green : p.text_secondary);
                    AddHit(b_acc, "accept_friend", u.id);
                }
                y += 60.0f;
            }
        }
    } else {
        // Online (0) or All (1) Friends
        std::vector<const User*> shown;
        for (const auto& f : state.friends) {
            if (state.friends_tab == 0 && f.status == PresenceStatus::Offline) continue;
            if (!matchesQuery(f)) continue;
            shown.push_back(&f);
        }

        DrawTextSimple((state.friends_tab == 0 ? "Online — " : "All friends — ") + std::to_string(shown.size()),
                       D2D1::RectF(x0 + 24.0f, y, list_x1 - 24.0f, y + 20.0f), fmt_small_nowrap_.Get(), p.text_secondary);
        y += 28.0f;

        if (shown.empty()) {
            DrawTextSimple(state.friends_search.empty() ? "No friends to show." : "No one with that name could be found.",
                           D2D1::RectF(x0 + 24.0f, y + 24.0f, list_x1 - 24.0f, y + 54.0f), fmt_center_.Get(), p.text_muted);
        } else {
            for (const User* f : shown) {
                D2D1_RECT_F row = D2D1::RectF(x0 + 18.0f, y, list_x1 - 18.0f, y + 58.0f);
                brush_->SetColor(p.border);
                rt_->FillRectangle(D2D1::RectF(row.left, row.top, row.right, row.top + 1.0f), brush_.Get());
                bool row_hover = PtInRectF(row, mx, my);
                if (row_hover) FillRoundRect(row, 6.0f, p.hover_bg);

                DrawAvatar(row.left + 26.0f, y + 29.0f, 18.0f, f->avatar_color, InitialsOf(f->display_name),
                           f->AvatarCdnPath(), true, f->status, row_hover ? p.hover_bg : p.chat_bg);
                DrawTextSimple(f->display_name, D2D1::RectF(row.left + 56.0f, y + 10.0f, row.right - 104.0f, y + 30.0f),
                               fmt_body_bold_.Get(), p.text_primary);
                if (!f->activity_text.empty()) {
                    DrawGamepadIcon(row.left + 62.5f, y + 39.0f, p.green);
                    std::string act_line = f->activity_text;
                    if (!f->custom_status.empty()) act_line += " · " + f->custom_status;
                    DrawTextSimple(act_line, D2D1::RectF(row.left + 74.0f, y + 30.0f, row.right - 104.0f, y + 48.0f),
                                   fmt_small_nowrap_.Get(), p.text_secondary);
                } else {
                    std::string st = !f->custom_status.empty() ? f->custom_status : FriendStatusLabel(f->status);
                    DrawTextSimple(st, D2D1::RectF(row.left + 56.0f, y + 30.0f, row.right - 104.0f, y + 48.0f),
                                   fmt_small_nowrap_.Get(), p.text_muted);
                }

                // Message + Overflow (⋮) buttons (clean transparent idle, circular hover pill like real 2026 Discord!)
                D2D1_RECT_F b_msg = D2D1::RectF(row.right - 84.0f, y + 11.0f, row.right - 48.0f, y + 47.0f);
                D2D1_RECT_F b_more = D2D1::RectF(row.right - 42.0f, y + 11.0f, row.right - 6.0f, y + 47.0f);
                bool msg_h = PtInRectF(b_msg, mx, my);
                bool more_h = PtInRectF(b_more, mx, my);
                if (msg_h || row_hover) FillRoundRect(b_msg, 18.0f, msg_h ? p.active_bg : p.card_bg);
                if (more_h || row_hover) FillRoundRect(b_more, 18.0f, more_h ? p.active_bg : p.card_bg);

                // Crisp chat speech bubble with tail
                D2D1_COLOR_F mc = msg_h ? p.text_primary : p.text_secondary;
                DrawChatBubbleIcon((b_msg.left + b_msg.right) * 0.5f, (b_msg.top + b_msg.bottom) * 0.5f, mc);

                // 3-dot overflow glyph
                D2D1_COLOR_F oc = more_h ? p.text_primary : p.text_secondary;
                brush_->SetColor(oc);
                float ocx = (b_more.left + b_more.right) * 0.5f, ocy = (b_more.top + b_more.bottom) * 0.5f;
                for (int d = -1; d <= 1; ++d) {
                    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(ocx, ocy + d * 4.5f), 1.5f, 1.5f), brush_.Get());
                }

                AddHit(b_msg, "message_friend", f->id, f->display_name);
                AddHit(b_more, "friend_more", f->id);
                y += 60.0f;
            }
        }
    }
    rt_->PopAxisAlignedClip();
    } // end else (Online/All/Pending)

    // Row Overflow (⋮) Context Menu
    if (!state.friends_menu_user_id.empty()) {
        float mw = 170.0f, mh = 104.0f;
        float mx0 = (std::min)(state.friends_menu_x - mw + 16.0f, list_x1 - mw - 12.0f);
        float my0 = (std::min)(state.friends_menu_y + 18.0f, h - mh - 12.0f);
        D2D1_RECT_F menu = D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh);
        FillRoundRect(menu, 6.0f, p.chrome_bg);
        DrawRoundRect(menu, 6.0f, p.border, 1.0f);
        const char* opts[] = {"Start Video Call", "Start Voice Call", "Remove Friend"};
        const char* acts[] = {"close_friend_menu", "close_friend_menu", "remove_friend"};
        for (int i = 0; i < 3; ++i) {
            D2D1_RECT_F r = D2D1::RectF(mx0 + 6.0f, my0 + 6.0f + i * 31.0f, mx0 + mw - 6.0f, my0 + 35.0f + i * 31.0f);
            if (PtInRectF(r, mx, my)) FillRoundRect(r, 4.0f, i == 2 ? p.red : p.blurple);
            DrawTextSimple(opts[i], D2D1::RectF(r.left + 8.0f, r.top, r.right - 8.0f, r.bottom),
                           fmt_small_nowrap_.Get(), (i == 2 && !PtInRectF(r, mx, my)) ? p.red : p.text_primary);
            AddHit(r, acts[i], state.friends_menu_user_id);
        }
    }

    // Active Now Right Sidebar
    if (show_active_now) {
        brush_->SetColor(p.border);
        rt_->FillRectangle(D2D1::RectF(list_x1, hdr.bottom, list_x1 + 1.0f, h), brush_.Get());
        float ax = list_x1 + 18.0f;
        float ay = hdr.bottom + 18.0f;
        float aw = active_w - 36.0f;
        DrawTextSimple("Active Now", D2D1::RectF(ax, ay, ax + aw, ay + 26.0f), fmt_section_.Get(), p.text_primary);
        ay += 38.0f;

        int active_count = 0;
        for (const auto& f : state.friends) {
            if (f.status == PresenceStatus::Offline || (f.activity_text.empty() && f.custom_status.empty())) continue;
            if (ay + 82.0f > h) break;
            D2D1_RECT_F card = D2D1::RectF(ax, ay, ax + aw, ay + 74.0f);
            FillRoundRect(card, 8.0f, p.card_bg);
            DrawRoundRect(card, 8.0f, p.border, 1.0f);
            DrawAvatar(card.left + 26.0f, card.top + 37.0f, 16.0f, f.avatar_color, InitialsOf(f.display_name),
                       f.AvatarCdnPath(), true, f.status, p.card_bg);
            DrawTextSimple(f.display_name, D2D1::RectF(card.left + 50.0f, card.top + 14.0f, card.right - 12.0f, card.top + 34.0f),
                           fmt_body_bold_.Get(), p.text_primary);
            std::string act = !f.activity_text.empty() ? ("Playing " + f.activity_text) : f.custom_status;
            DrawTextSimple(act, D2D1::RectF(card.left + 50.0f, card.top + 36.0f, card.right - 12.0f, card.top + 56.0f),
                           fmt_small_nowrap_.Get(), p.text_muted);
            ay += 84.0f;
            active_count++;
        }
        if (active_count == 0) {
            D2D1_RECT_F empty_card = D2D1::RectF(ax, ay, ax + aw, ay + 96.0f);
            FillRoundRect(empty_card, 8.0f, p.card_bg);
            DrawTextSimple("It's quiet for now...", D2D1::RectF(ax + 12.0f, ay + 18.0f, ax + aw - 12.0f, ay + 40.0f),
                           fmt_center_bold_.Get(), p.text_primary);
            DrawTextSimple("When a friend starts an activity, we'll show it here!",
                           D2D1::RectF(ax + 12.0f, ay + 44.0f, ax + aw - 12.0f, ay + 84.0f),
                           fmt_center_.Get(), p.text_muted);
        }
    }
}

void DiscordUiRenderer::RenderEmojiPicker(const ThemePalette& p, float right_x, float bottom_y, float mx, float my) {
    float pw = 280.0f, ph = 180.0f;
    D2D1_RECT_F box = D2D1::RectF(right_x - pw, bottom_y - ph, right_x, bottom_y);
    FillRoundRect(box, 8.0f, p.card_bg);
    DrawRoundRect(box, 8.0f, p.border, 1.2f);
    DrawTextSimple("QUICK EMOJI", D2D1::RectF(box.left + 12.0f, box.top + 8.0f, box.right - 12.0f, box.top + 26.0f), fmt_category_.Get(), p.text_muted);

    static const char* kEmojis[] = {
        "😀","😂","🔥","⚡","❤️","👍","🎉","🚀",
        "😎","🤔","💯","✅","👀","💀","🎮","🎧",
        "✨","🙌","😭","🫡","🛠️","💻","🎶","🌟"
    };
    float sx = box.left + 12.0f, sy = box.top + 32.0f;
    for (int i = 0; i < 24; ++i) {
        int col = i % 8, row = i / 8;
        D2D1_RECT_F er = D2D1::RectF(sx + col * 32.0f, sy + row * 44.0f, sx + col * 32.0f + 30.0f, sy + row * 44.0f + 38.0f);
        if (PtInRectF(er, mx, my)) FillRoundRect(er, 4.0f, p.hover_bg);
        DrawTextSimple(kEmojis[i], er, fmt_center_.Get(), p.text_primary);
        AddHit(er, "insert_emoji", kEmojis[i]);
    }
}

// =========================================================================
// 8. EXACT 2026 CHAT AREA (inline images, file cards, call rows, link embeds, exact height)
// =========================================================================
void DiscordUiRenderer::RenderChatArea(const AppState& state, const ThemePalette& p, float x0, float full_w, float body_w, float h,
                                       float mx, float my, bool caret_visible) {
    float hdr_x1 = x0 + full_w;
    float x1 = x0 + body_w;
    float w = body_w;
    brush_->SetColor(p.chat_bg);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, hdr_x1, kTitleBarH + kHeaderH), brush_.Get());
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH + kHeaderH, x1, h), brush_.Get());

    // Resolve active channel & guild metadata
    const Channel* active_ch = nullptr;
    std::string ch_name = "general", ch_topic, ch_id = state.active_channel_id;
    std::string guild_name;
    bool is_dm = state.in_dms;
    if (is_dm) {
        for (const auto& c : state.dm_channels) if (c.id == ch_id) { active_ch = &c; ch_name = c.name; ch_topic = c.topic; break; }
    } else {
        for (const auto& g : state.guilds) {
            if (g.id == state.active_guild_id) {
                guild_name = g.name;
                for (const auto& c : g.channels) if (c.id == ch_id) { active_ch = &c; ch_name = c.name; ch_topic = c.topic; break; }
            }
        }
    }

    // Channel Header Bar (48px, ALWAYS spans full width to window right edge, matching real Discord!)
    D2D1_RECT_F hdr = D2D1::RectF(x0, kTitleBarH, hdr_x1, kTitleBarH + kHeaderH);
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, hdr_x1, kTitleBarH + 1.0f), brush_.Get());
    if (is_dm && active_ch) {
        DrawAvatar(x0 + 26.0f, hdr.top + 24.0f, 12.0f, ColorFromId(active_ch->recipient_id.empty() ? active_ch->id : active_ch->recipient_id),
                   InitialsOf(ch_name), active_ch->AvatarCdnPath(), active_ch->type == ChannelType::DM && !active_ch->recipient_system,
                   active_ch->recipient_status, p.chat_bg);
        DrawTextSimple(ch_name, D2D1::RectF(x0 + 46.0f, hdr.top, hdr_x1 - 310.0f, hdr.bottom), fmt_header_.Get(), p.text_primary);
    } else {
        if (active_ch && active_ch->type == ChannelType::GuildAnnouncement) {
            DrawMegaphoneIcon(x0 + 24.0f, hdr.top + 24.0f, p.text_muted);
        } else {
            DrawTextSimple("#", D2D1::RectF(x0 + 16.0f, hdr.top, x0 + 34.0f, hdr.bottom), fmt_header_.Get(), p.text_muted);
        }
        DrawTextSimple(ch_name, D2D1::RectF(x0 + 36.0f, hdr.top, (std::min)(hdr_x1 - 280.0f, x0 + 260.0f), hdr.bottom), fmt_header_.Get(), p.text_primary);
        if (!ch_topic.empty() && full_w > 560.0f) {
            brush_->SetColor(p.border);
            rt_->FillRectangle(D2D1::RectF(x0 + 160.0f, hdr.top + 12.0f, x0 + 161.0f, hdr.bottom - 12.0f), brush_.Get());
            DrawTextSimple(ch_topic, D2D1::RectF(x0 + 172.0f, hdr.top, hdr_x1 - 320.0f, hdr.bottom), fmt_small_nowrap_.Get(), p.text_muted);
        }
    }

    // Right header toolbar: Search box + Members + Pin + Video + Phone (anchored to window right edge hdr_x1!)
    D2D1_RECT_F search_rc = D2D1::RectF(hdr_x1 - 220.0f, hdr.top + 10.0f, hdr_x1 - 14.0f, hdr.bottom - 10.0f);
    FillRoundRect(search_rc, 5.0f, p.chrome_bg);
    DrawRoundRect(search_rc, 5.0f, p.border, 1.0f);
    std::string search_ph = "Search " + (!is_dm && !guild_name.empty() ? guild_name : ch_name);
    DrawTextSimple(state.search_query.empty() ? search_ph : state.search_query,
                   D2D1::RectF(search_rc.left + 8.0f, search_rc.top, search_rc.right - 26.0f, search_rc.bottom),
                   fmt_small_nowrap_.Get(), state.search_query.empty() ? p.text_muted : p.text_primary);
    DrawSearchIcon(search_rc.right - 14.0f, (search_rc.top + search_rc.bottom) * 0.5f, p.text_muted);
    AddHit(search_rc, "focus_search");

    float icon_x = search_rc.left - 32.0f;
    D2D1_RECT_F mem_btn = D2D1::RectF(icon_x, hdr.top + 10.0f, icon_x + 28.0f, hdr.bottom - 10.0f);
    if (PtInRectF(mem_btn, mx, my)) FillRoundRect(mem_btn, 5.0f, p.hover_bg);
    bool members_visible = (!is_dm && full_w > body_w + 1.0f);
    DrawMembersIcon((mem_btn.left + mem_btn.right) * 0.5f, (mem_btn.top + mem_btn.bottom) * 0.5f,
                    members_visible ? p.text_primary : p.text_secondary);
    AddHit(mem_btn, "toggle_members");

    icon_x -= 32.0f;
    D2D1_RECT_F pin_btn = D2D1::RectF(icon_x, hdr.top + 10.0f, icon_x + 28.0f, hdr.bottom - 10.0f);
    if (PtInRectF(pin_btn, mx, my)) FillRoundRect(pin_btn, 5.0f, p.hover_bg);
    DrawPinIcon((pin_btn.left + pin_btn.right) * 0.5f, (pin_btn.top + pin_btn.bottom) * 0.5f,
                state.show_pinned_panel ? p.text_primary : p.text_secondary);
    AddHit(pin_btn, "toggle_pinned");

    if (is_dm) {
        icon_x -= 32.0f;
        D2D1_RECT_F vid_btn = D2D1::RectF(icon_x, hdr.top + 10.0f, icon_x + 28.0f, hdr.bottom - 10.0f);
        if (PtInRectF(vid_btn, mx, my)) FillRoundRect(vid_btn, 5.0f, p.hover_bg);
        DrawVideoIcon((vid_btn.left + vid_btn.right) * 0.5f, (vid_btn.top + vid_btn.bottom) * 0.5f, p.text_secondary);

        icon_x -= 32.0f;
        D2D1_RECT_F call_btn = D2D1::RectF(icon_x, hdr.top + 10.0f, icon_x + 28.0f, hdr.bottom - 10.0f);
        if (PtInRectF(call_btn, mx, my)) FillRoundRect(call_btn, 5.0f, p.hover_bg);
        DrawPhoneIcon((call_btn.left + call_btn.right) * 0.5f, (call_btn.top + call_btn.bottom) * 0.5f, p.text_secondary);
    }

    // Only show Sign In pill when NOT connected live
    if (!state.live_connected) {
        D2D1_RECT_F conn_btn = D2D1::RectF(icon_x - 74.0f, hdr.top + 11.0f, icon_x - 8.0f, hdr.bottom - 11.0f);
        FillRoundRect(conn_btn, 5.0f, p.blurple);
        DrawTextSimple("Log In", conn_btn, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
        AddHit(conn_btn, "open_login");
    }

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, hdr.bottom - 1.0f, hdr_x1, hdr.bottom), brush_.Get());

    // Bottom composer layout
    float reply_bar_h = state.reply_to_message_id.empty() ? 0.0f : 32.0f;
    float composer_h = 44.0f;
    float composer_bottom = h - 14.0f;
    float composer_top = composer_bottom - composer_h;
    float typing_h = 18.0f;
    float feed_bottom = composer_top - reply_bar_h - typing_h;

    rt_->PushAxisAlignedClip(D2D1::RectF(x0, hdr.bottom, x1, feed_bottom), D2D1_ANTIALIAS_MODE_ALIASED);

    const std::vector<Message>* msg_list = nullptr;
    auto it = state.messages.find(ch_id);
    if (it != state.messages.end()) msg_list = &it->second;

    float content_w = (std::max)(200.0f, w - 92.0f);

    auto calcReactionWidth = [](const Reaction& r) -> float {
        std::string cnt = std::to_string(r.count);
        bool is_unicode_emoji = false;
        for (unsigned char c : r.emoji) {
            if (c >= 0x80) { is_unicode_emoji = true; break; }
        }
        if (!r.emoji_id.empty() || is_unicode_emoji) {
            return (std::max)(48.0f, 30.0f + static_cast<float>(cnt.size()) * 7.6f + 12.0f);
        }
        return (std::max)(52.0f, static_cast<float>(r.emoji.size() + cnt.size()) * 6.8f + 22.0f);
    };

    auto measureReactionsHeight = [&](const Message& m) -> float {
        if (m.reactions.empty() || !state.settings.render_reactions) return 0.0f;
        float rx = 0.0f;
        int rows = 1;
        for (const auto& r : m.reactions) {
            float rw = calcReactionWidth(r);
            if (rx > 0.0f && rx + rw > content_w) {
                rows++;
                rx = 0.0f;
            }
            rx += rw + 6.0f;
        }
        return static_cast<float>(rows) * 30.0f + 4.0f;
    };

    // Measure EXACT height of every message using IDWriteTextLayout::GetMetrics() -> ZERO blank gaps!
    auto measureMsgHeight = [&](const Message& m, bool grouped) -> float {
        if (m.type == 3 || m.type == 7 || m.type == 6) return 32.0f; // System/Call single-line event
        if (m.type >= 8 && m.type <= 11) return 46.0f; // Server Boost system row (icon + text + timestamp)
        float mh = grouped ? 4.0f : 26.0f;
        if (!m.reply_author.empty()) mh += 20.0f;
        if (!m.content.empty()) {
            mh += MeasureTextHeight(m.content, content_w, fmt_body_.Get()) + 4.0f;
        }
        for (const auto& att : m.attachments) {
            if (att.IsImage()) {
                float iw = att.width > 0 ? static_cast<float>(att.width) : 280.0f;
                float ih = att.height > 0 ? static_cast<float>(att.height) : 180.0f;
                float scale = (std::min)(1.0f, (std::min)(340.0f / iw, 240.0f / ih));
                mh += std::ceil(ih * scale) + 8.0f;
            } else {
                mh += 64.0f; // File attachment card (56px + 8px gap)
            }
        }
        if (state.settings.show_embeds) {
            for (const auto& e : m.embeds) {
                if (e.is_media_only && !e.image_url.empty()) {
                    float iw = e.width > 0 ? static_cast<float>(e.width) : 300.0f;
                    float ih = e.height > 0 ? static_cast<float>(e.height) : 220.0f;
                    float scale = (std::min)(1.0f, (std::min)(340.0f / iw, 260.0f / ih));
                    mh += std::ceil(ih * scale) + 8.0f;
                    continue;
                }
                float ew = (std::min)(content_w, 440.0f) - (e.thumbnail_url.empty() ? 28.0f : 108.0f);
                float eh = 16.0f;
                if (!e.provider.empty() || !e.author.empty()) eh += 18.0f;
                if (!e.title.empty()) eh += MeasureTextHeight(e.title, ew, fmt_body_bold_.Get()) + 4.0f;
                if (!e.description.empty()) eh += MeasureTextHeight(e.description, ew, fmt_small_.Get()) + 6.0f;
                for (const auto& f : e.fields) {
                    eh += 18.0f + MeasureTextHeight(f.value, ew, fmt_small_.Get()) + 6.0f;
                }
                if (!e.image_url.empty()) eh += 188.0f;
                if (!e.footer.empty()) eh += 20.0f;
                if (!e.thumbnail_url.empty()) eh = (std::max)(eh, 88.0f);
                mh += eh + 8.0f;
            }
        }
        if (!m.buttons.empty()) mh += 38.0f;
        mh += measureReactionsHeight(m);
        return mh + (grouped ? 4.0f : 12.0f);
    };

    const float welcome_h = 128.0f;
    float total_h = welcome_h;
    std::string prev_author;
    std::string prev_date;
    if (msg_list) {
        for (const auto& m : *msg_list) {
            if (state.show_pinned_panel && !m.pinned) continue;
            if (!state.search_query.empty() &&
                m.content.find(state.search_query) == std::string::npos &&
                m.author_name.find(state.search_query) == std::string::npos) continue;
            if (!m.date_label.empty() && m.date_label != prev_date) {
                total_h += 28.0f;
                prev_date = m.date_label;
                prev_author.clear();
            }
            bool grouped = (!prev_author.empty() && prev_author == m.author_id && m.reply_author.empty() && m.type == 0);
            total_h += measureMsgHeight(m, grouped);
            prev_author = (m.type == 0) ? m.author_id : "";
        }
    }

    // Bottom-anchor chat feed just like real Discord (short channels sit cleanly above the composer!)
    float avail_h = feed_bottom - hdr.bottom;
    float y = (total_h < avail_h)
                  ? (feed_bottom - total_h - 6.0f)
                  : (hdr.bottom + 14.0f - (total_h - avail_h) + state.chat_scroll_offset);

    // Channel/DM Welcome Banner (matches real Discord's bold Welcome heading + channel subtitle)
    if (y + welcome_h > hdr.bottom && y < feed_bottom) {
        if (is_dm && active_ch) {
            DrawAvatar(x0 + 50.0f, y + 34.0f, 34.0f, ColorFromId(active_ch->recipient_id.empty() ? active_ch->id : active_ch->recipient_id),
                       InitialsOf(ch_name), active_ch->AvatarCdnPath(), false, PresenceStatus::Online, p.chat_bg);
            DrawTextSimple(ch_name, D2D1::RectF(x0 + 18.0f, y + 72.0f, x1 - 18.0f, y + 102.0f), fmt_section_.Get(), p.text_primary);
            DrawTextSimple("This is the beginning of your direct message history with " + ch_name + ".",
                           D2D1::RectF(x0 + 18.0f, y + 100.0f, x1 - 18.0f, y + 120.0f), fmt_small_nowrap_.Get(), p.text_muted);
        } else {
            DrawAvatar(x0 + 50.0f, y + 34.0f, 34.0f, 0x28292F, "#", "", false, PresenceStatus::Online, p.chat_bg);
            DrawTextSimple("Welcome to #" + ch_name + "!", D2D1::RectF(x0 + 18.0f, y + 72.0f, x1 - 18.0f, y + 102.0f), fmt_section_.Get(), p.text_primary);
            DrawTextSimple("This is the start of the #" + ch_name + " channel.",
                           D2D1::RectF(x0 + 18.0f, y + 100.0f, x1 - 18.0f, y + 120.0f), fmt_small_nowrap_.Get(), p.text_muted);
        }
    }
    y += welcome_h;

    prev_author.clear();
    prev_date.clear();
    if (msg_list) {
        for (const auto& m : *msg_list) {
            if (state.show_pinned_panel && !m.pinned) continue;
            if (!state.search_query.empty() &&
                m.content.find(state.search_query) == std::string::npos &&
                m.author_name.find(state.search_query) == std::string::npos) continue;

            if (!m.date_label.empty() && m.date_label != prev_date) {
                prev_date = m.date_label;
                prev_author.clear();
                if (y + 28.0f >= hdr.bottom && y <= feed_bottom) {
                    float dy = y + 14.0f;
                    float mid_x = (x0 + x1) * 0.5f;
                    float lbl_w = static_cast<float>(m.date_label.size()) * 6.8f + 20.0f;
                    brush_->SetColor(p.border);
                    rt_->FillRectangle(D2D1::RectF(x0 + 18.0f, dy, mid_x - lbl_w * 0.5f, dy + 1.0f), brush_.Get());
                    rt_->FillRectangle(D2D1::RectF(mid_x + lbl_w * 0.5f, dy, x1 - 18.0f, dy + 1.0f), brush_.Get());
                    DrawTextSimple(m.date_label, D2D1::RectF(mid_x - lbl_w * 0.5f, y + 4.0f, mid_x + lbl_w * 0.5f, y + 24.0f),
                                   fmt_center_.Get(), p.text_muted);
                }
                y += 28.0f;
            }

            bool grouped = (!prev_author.empty() && prev_author == m.author_id && m.reply_author.empty() && m.type == 0);
            float mh = measureMsgHeight(m, grouped);
            prev_author = (m.type == 0) ? m.author_id : "";

            // Cull off-screen messages for silky-smooth 60fps scrolling!
            if (y + mh < hdr.bottom - 20.0f || y > feed_bottom + 20.0f) {
                y += mh;
                continue;
            }

            // Call / System / Server Boost message rows
            if (m.type == 3 || m.type == 7 || m.type == 6) {
                DrawPhoneIcon(x0 + 36.0f, y + 14.0f, p.green);
                DrawTextSimple(m.content + "   " + m.timestamp,
                               D2D1::RectF(x0 + 68.0f, y + 4.0f, x1 - 24.0f, y + 26.0f), fmt_small_nowrap_.Get(), p.text_secondary);
                msg_rows_.push_back({m.id, D2D1::RectF(x0, y, x1, y + mh)});
                y += mh;
                continue;
            }
            if (m.type >= 8 && m.type <= 11) {
                D2D1_RECT_F brow = D2D1::RectF(x0, y - 2.0f, x1, y + mh - 4.0f);
                bool bhov = (PtInRectF(brow, mx, my) && my > hdr.bottom && my < feed_bottom) || (state.msg_menu_id == m.id);
                if (bhov) {
                    brush_->SetColor(D2D1::ColorF(1, 1, 1, 0.03f));
                    rt_->FillRectangle(brow, brush_.Get());
                }
                DrawBoostGemIcon(x0 + 36.0f, y + 16.0f, ColorFromHex(0xFF73FA));
                std::string dummy_u;
                DrawRichMessageText(m.content, x0 + 68.0f, y + 4.0f, content_w, p, dummy_u, fmt_body_.Get(), &p.text_secondary, m.id + ":body", &state);
                DrawTextSimple(m.timestamp, D2D1::RectF(x0 + 68.0f, y + 24.0f, x1 - 24.0f, y + 42.0f), fmt_small_nowrap_.Get(), p.text_muted);
                msg_rows_.push_back({m.id, brow});
                y += mh;
                continue;
            }

            D2D1_RECT_F mrow = D2D1::RectF(x0, y - 2.0f, x1, y + mh - 4.0f);
            msg_rows_.push_back({m.id, mrow});
            bool hovered = (PtInRectF(mrow, mx, my) && my > hdr.bottom && my < feed_bottom) || (state.msg_menu_id == m.id);
            if (m.mention_everyone) {
                brush_->SetColor(ColorFromHex(0xF0B232, hovered ? 0.13f : 0.08f));
                rt_->FillRectangle(mrow, brush_.Get());
                brush_->SetColor(ColorFromHex(0xF0B232));
                rt_->FillRectangle(D2D1::RectF(mrow.left, mrow.top, mrow.left + 2.5f, mrow.bottom), brush_.Get());
            } else if (hovered) {
                brush_->SetColor(D2D1::ColorF(1, 1, 1, 0.03f));
                rt_->FillRectangle(mrow, brush_.Get());
            }

            float cy = y;
            float nx = x0 + 68.0f;
            if (!m.reply_author.empty()) {
                brush_->SetColor(p.text_muted);
                rt_->DrawLine(D2D1::Point2F(x0 + 36.0f, cy + 16.0f), D2D1::Point2F(x0 + 36.0f, cy + 8.0f), brush_.Get(), 1.5f);
                rt_->DrawLine(D2D1::Point2F(x0 + 36.0f, cy + 8.0f), D2D1::Point2F(x0 + 62.0f, cy + 8.0f), brush_.Get(), 1.5f);
                DrawTextSimple("@" + m.reply_author + "  " + m.reply_preview,
                               D2D1::RectF(nx, cy - 2.0f, x1 - 24.0f, cy + 16.0f), fmt_small_nowrap_.Get(), p.text_muted);
                cy += 20.0f;
            }

            if (!grouped) {
                DrawAvatar(x0 + 36.0f, cy + 20.0f, 20.0f, m.avatar_color, InitialsOf(m.author_name),
                           m.AvatarCdnPath(), false, PresenceStatus::Online, p.chat_bg);
                if (m.author_id == state.me.id) {
                    if (const auto* my_dec = state.customization.FindDecoration(state.customization.equipped_decoration_id)) {
                        DrawAvatarDecoration(x0 + 36.0f, cy + 20.0f, 20.0f, *my_dec, state.anim_time, hovered || true);
                    } else if (!m.DecorationCdnPath().empty()) {
                        DrawCdnAvatarDecoration(x0 + 36.0f, cy + 20.0f, 20.0f, m.DecorationCdnPath());
                    }
                } else if (!m.DecorationCdnPath().empty()) {
                    DrawCdnAvatarDecoration(x0 + 36.0f, cy + 20.0f, 20.0f, m.DecorationCdnPath());
                }

                DrawTextSimple(m.author_name, D2D1::RectF(nx, cy, nx + 240.0f, cy + 22.0f),
                               fmt_body_bold_.Get(), ColorFromHex(m.author_color));
                float tx = nx + static_cast<float>(m.author_name.size()) * 7.8f + 10.0f;
                if (m.author_bot) {
                    D2D1_RECT_F badge = D2D1::RectF(tx, cy + 2.0f, tx + 34.0f, cy + 18.0f);
                    FillRoundRect(badge, 3.0f, p.blurple);
                    DrawTextSimple("APP", badge, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    tx += 42.0f;
                }
                DrawTextSimple(m.timestamp + (m.edited ? " (edited)" : ""),
                               D2D1::RectF(tx, cy + 2.0f, tx + 210.0f, cy + 20.0f), fmt_small_nowrap_.Get(), p.text_muted);
                cy += 22.0f;
            } else if (hovered) {
                DrawTextSimple(m.timestamp.size() > 8 ? m.timestamp.substr(m.timestamp.size() - 8) : m.timestamp,
                               D2D1::RectF(x0 + 6.0f, cy + 2.0f, x0 + 62.0f, cy + 18.0f), fmt_small_nowrap_.Get(), p.text_muted);
            }

            if (!m.content.empty()) {
                std::string url_in_msg;
                float th = DrawRichMessageText(m.content, nx, cy, content_w, p, url_in_msg, nullptr, nullptr, m.id + ":body", &state);
                cy += th + 4.0f;
            }

            // Render Attachments (Inline Images + File Attachment Cards matching Screenshot #1!)
            for (const auto& att : m.attachments) {
                std::string target_url = !att.proxy_url.empty() ? att.proxy_url : att.url;
                if (att.IsImage()) {
                    float iw = att.width > 0 ? static_cast<float>(att.width) : 280.0f;
                    float ih = att.height > 0 ? static_cast<float>(att.height) : 180.0f;
                    float scale = (std::min)(1.0f, (std::min)(340.0f / iw, 240.0f / ih));
                    float dw = std::ceil(iw * scale), dh = std::ceil(ih * scale);
                    D2D1_RECT_F ir = D2D1::RectF(nx, cy, nx + dw, cy + dh);
                    ID2D1Bitmap* bmp = images_ ? images_->GetUrlImage(rt_, target_url) : nullptr;
                    if (bmp) {
                        Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> cg;
                        if (SUCCEEDED(d2d_factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(ir, 6.0f, 6.0f), cg.GetAddressOf()))) {
                            Microsoft::WRL::ComPtr<ID2D1Layer> layer;
                            if (SUCCEEDED(rt_->CreateLayer(layer.GetAddressOf()))) {
                                rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), cg.Get()), layer.Get());
                                rt_->DrawBitmap(bmp, ir);
                                rt_->PopLayer();
                            }
                        }
                    } else {
                        FillRoundRect(ir, 6.0f, p.input_bg);
                        DrawRoundRect(ir, 6.0f, p.border, 1.0f);
                        DrawTextSimple("Loading image: " + att.filename, ir, fmt_center_.Get(), p.text_muted);
                    }
                    if (!att.url.empty()) AddHit(ir, "open_url", att.url);
                    cy += dh + 8.0f;
                } else {
                    float cw = (std::min)(content_w, 380.0f);
                    D2D1_RECT_F fr = D2D1::RectF(nx, cy, nx + cw, cy + 56.0f);
                    FillRoundRect(fr, 8.0f, p.input_bg);
                    DrawRoundRect(fr, 8.0f, p.border, 1.0f);
                    DrawFileIcon(fr.left + 26.0f, fr.top + 28.0f, ColorFromHex(0x8EA1E1));
                    DrawTextSimple(att.filename, D2D1::RectF(fr.left + 50.0f, fr.top + 9.0f, fr.right - 14.0f, fr.top + 29.0f),
                                   fmt_body_nowrap_.Get(), p.link_blue);
                    DrawTextSimple(FormatBytes(att.size), D2D1::RectF(fr.left + 50.0f, fr.top + 30.0f, fr.right - 14.0f, fr.top + 48.0f),
                                   fmt_small_nowrap_.Get(), p.text_muted);
                    if (!att.url.empty()) AddHit(fr, "open_url", att.url);
                    cy += 64.0f;
                }
            }

            // Render Rich Embeds & Borderless Inline GIF/Image Embeds (Tenor, Giphy, direct image links!)
            if (state.settings.show_embeds) for (size_t ei = 0; ei < m.embeds.size(); ++ei) {
                const auto& e = m.embeds[ei];
                if (e.is_media_only && !e.image_url.empty()) {
                    float iw = e.width > 0 ? static_cast<float>(e.width) : 300.0f;
                    float ih = e.height > 0 ? static_cast<float>(e.height) : 220.0f;
                    float scale = (std::min)(1.0f, (std::min)(340.0f / iw, 260.0f / ih));
                    float dw = std::ceil(iw * scale), dh = std::ceil(ih * scale);
                    D2D1_RECT_F ir = D2D1::RectF(nx, cy, nx + dw, cy + dh);
                    ID2D1Bitmap* ibmp = images_ ? images_->GetUrlImage(rt_, e.image_url) : nullptr;
                    if (ibmp) {
                        Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> cg;
                        if (SUCCEEDED(d2d_factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(ir, 8.0f, 8.0f), cg.GetAddressOf()))) {
                            Microsoft::WRL::ComPtr<ID2D1Layer> layer;
                            if (SUCCEEDED(rt_->CreateLayer(layer.GetAddressOf()))) {
                                rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), cg.Get()), layer.Get());
                                rt_->DrawBitmap(ibmp, ir);
                                rt_->PopLayer();
                            }
                        }
                    } else {
                        FillRoundRect(ir, 8.0f, p.input_bg);
                        DrawRoundRect(ir, 8.0f, p.border, 1.0f);
                        DrawTextSimple(e.is_gifv ? "Loading GIF..." : "Loading image...", ir, fmt_center_.Get(), p.text_muted);
                    }
                    if (e.is_gifv) {
                        D2D1_RECT_F gb = D2D1::RectF(ir.left + 8.0f, ir.top + 8.0f, ir.left + 38.0f, ir.top + 26.0f);
                        FillRoundRect(gb, 4.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.65f));
                        DrawTextSimple("GIF", gb, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    }
                    if (!e.url.empty()) AddHit(ir, "open_url", e.url);
                    cy += dh + 8.0f;
                    continue;
                }
                float card_w = (std::min)(content_w, 440.0f);
                bool has_thumb = !e.thumbnail_url.empty();
                float text_w = card_w - (has_thumb ? 108.0f : 28.0f);

                float eh = 16.0f;
                if (!e.provider.empty() || !e.author.empty()) eh += 18.0f;
                float title_h = e.title.empty() ? 0.0f : MeasureTextHeight(e.title, text_w, fmt_body_bold_.Get());
                if (title_h > 0) eh += title_h + 4.0f;
                float desc_h = e.description.empty() ? 0.0f : MeasureTextHeight(e.description, text_w, fmt_small_.Get());
                if (desc_h > 0) eh += desc_h + 6.0f;
                for (const auto& f : e.fields) eh += 18.0f + MeasureTextHeight(f.value, text_w, fmt_small_.Get()) + 6.0f;
                if (!e.image_url.empty()) eh += 188.0f;
                if (!e.footer.empty()) eh += 20.0f;
                if (has_thumb) eh = (std::max)(eh, 88.0f);

                D2D1_RECT_F er = D2D1::RectF(nx, cy, nx + card_w, cy + eh);
                FillRoundRect(er, 4.0f, p.input_bg);
                DrawRoundRect(er, 4.0f, p.border, 1.0f);
                FillRoundRect(D2D1::RectF(er.left, er.top, er.left + 4.0f, er.bottom), 2.0f, ColorFromHex(e.color));

                float ey = er.top + 8.0f;
                std::string top_lbl = !e.provider.empty() ? e.provider : e.author;
                if (!top_lbl.empty()) {
                    DrawTextSimple(top_lbl, D2D1::RectF(er.left + 14.0f, ey, er.left + 14.0f + text_w, ey + 16.0f), fmt_small_nowrap_.Get(), p.text_muted);
                    ey += 18.0f;
                }
                if (!e.title.empty()) {
                    D2D1_RECT_F tr = D2D1::RectF(er.left + 14.0f, ey, er.left + 14.0f + text_w, ey + title_h + 2.0f);
                    DrawTextSimple(e.title, tr, fmt_body_bold_.Get(), e.url.empty() ? p.text_primary : p.link_blue);
                    if (!e.url.empty()) AddHit(tr, "open_url", e.url);
                    ey += title_h + 4.0f;
                }
                if (!e.description.empty()) {
                    std::string emb_url;
                    DrawRichMessageText(e.description, er.left + 14.0f, ey, text_w, p, emb_url, fmt_small_.Get(), &p.text_secondary,
                                        m.id + ":ed" + std::to_string(ei), &state);
                    ey += desc_h + 6.0f;
                }
                for (size_t fi = 0; fi < e.fields.size(); ++fi) {
                    const auto& f = e.fields[fi];
                    float fh = MeasureTextHeight(f.value, text_w, fmt_small_.Get());
                    DrawTextSimple(f.name, D2D1::RectF(er.left + 14.0f, ey, er.left + 14.0f + text_w, ey + 16.0f), fmt_category_.Get(), p.text_primary);
                    std::string fu;
                    DrawRichMessageText(f.value, er.left + 14.0f, ey + 18.0f, text_w, p, fu, fmt_small_.Get(), &p.text_secondary,
                                        m.id + ":ef" + std::to_string(ei) + "_" + std::to_string(fi), &state);
                    ey += 18.0f + fh + 6.0f;
                }
                if (has_thumb) {
                    D2D1_RECT_F th_rc = D2D1::RectF(er.right - 84.0f, er.top + 10.0f, er.right - 12.0f, er.top + 82.0f);
                    if (ID2D1Bitmap* tbmp = images_ ? images_->GetUrlImage(rt_, e.thumbnail_url) : nullptr) {
                        rt_->DrawBitmap(tbmp, th_rc);
                    }
                }
                if (!e.image_url.empty()) {
                    D2D1_RECT_F im_rc = D2D1::RectF(er.left + 14.0f, ey, er.right - 14.0f, ey + 180.0f);
                    if (ID2D1Bitmap* ibmp = images_ ? images_->GetUrlImage(rt_, e.image_url) : nullptr) {
                        rt_->DrawBitmap(ibmp, im_rc);
                    }
                    ey += 188.0f;
                }
                if (!e.footer.empty()) {
                    DrawTextSimple(e.footer, D2D1::RectF(er.left + 14.0f, er.bottom - 22.0f, er.right - 14.0f, er.bottom - 4.0f), fmt_small_nowrap_.Get(), p.text_muted);
                }
                cy += eh + 8.0f;
            }

            // Render Discord Message Action Buttons (e.g., [✅ Verify Now ↗])
            if (!m.buttons.empty()) {
                float bx = nx;
                for (const auto& btn : m.buttons) {
                    bool has_custom_em = !btn.emoji_id.empty();
                    std::string text_lbl = (!has_custom_em && !btn.emoji.empty() ? (btn.emoji + " ") : "") + btn.label;
                    if (btn.style == 5 || !btn.url.empty()) text_lbl += "  ↗";
                    float bw = (std::max)(88.0f, static_cast<float>(text_lbl.size()) * 7.2f + (has_custom_em ? 44.0f : 26.0f));
                    if (bx + bw > x1 - 24.0f) break;
                    D2D1_RECT_F br = D2D1::RectF(bx, cy, bx + bw, cy + 32.0f);
                    bool bh = PtInRectF(br, mx, my);
                    D2D1_COLOR_F bg = (btn.style == 1) ? p.blurple
                                    : (btn.style == 3 ? ColorFromHex(0x248046)
                                    : (btn.style == 4 ? p.red : (bh ? p.hover_bg : p.active_bg)));
                    FillRoundRect(br, 6.0f, bg);
                    DrawRoundRect(br, 6.0f, p.border, 1.0f);
                    float tx0 = br.left + 10.0f;
                    if (has_custom_em) {
                        ID2D1Bitmap* bbmp = images_ ? images_->GetCdnImage(rt_, btn.EmojiCdnPath()) : nullptr;
                        if (bbmp) rt_->DrawBitmap(bbmp, D2D1::RectF(br.left + 10.0f, br.top + 8.0f, br.left + 26.0f, br.top + 24.0f));
                        tx0 += 20.0f;
                    }
                    DrawTextSimple(text_lbl, D2D1::RectF(tx0, br.top, br.right - 8.0f, br.bottom),
                                   fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    if (!btn.url.empty() && !btn.disabled) AddHit(br, "open_url", btn.url);
                    bx += bw + 8.0f;
                }
                cy += 38.0f;
            }

            // Multi-row wrapping reactions with real Discord CDN custom emoji images + full-color Unicode emoji!
            if (!m.reactions.empty() && state.settings.render_reactions) {
                float rx = nx;
                float ry = cy;
                for (size_t ri = 0; ri < m.reactions.size(); ++ri) {
                    const auto& r = m.reactions[ri];
                    float rw = calcReactionWidth(r);
                    if (rx > nx && rx + rw > x1 - 24.0f) {
                        rx = nx;
                        ry += 30.0f;
                    }
                    D2D1_RECT_F rr = D2D1::RectF(rx, ry, rx + rw, ry + 24.0f);
                    FillRoundRect(rr, 7.0f, r.me ? ColorFromHex(0x2B3052) : p.input_bg);
                    DrawRoundRect(rr, 7.0f, r.me ? p.blurple : p.border, 1.0f);
                    ID2D1Bitmap* ebmp = (images_ && !r.emoji_id.empty()) ? images_->GetCdnImage(rt_, r.EmojiCdnPath()) : nullptr;
                    if (ebmp) {
                        rt_->DrawBitmap(ebmp, D2D1::RectF(rr.left + 6.0f, rr.top + 4.0f, rr.left + 22.0f, rr.top + 20.0f));
                        DrawTextSimple(std::to_string(r.count), D2D1::RectF(rr.left + 24.0f, rr.top, rr.right - 5.0f, rr.bottom),
                                       fmt_center_.Get(), p.text_primary);
                    } else {
                        DrawTextSimple(r.emoji + " " + std::to_string(r.count), rr, fmt_center_.Get(), p.text_primary);
                    }
                    AddHit(rr, "toggle_reaction", m.id, std::to_string(ri));
                    rx += rw + 6.0f;
                }
            }

            if (hovered) {
                bool can_reply = is_dm || !active_ch || active_ch->can_send;
                float btn_sz = 30.0f;
                int btn_cnt = can_reply ? 4 : 2; // Read-only: [Forward | •••]; Writable: [🔥 | Reply | Forward | •••]
                float bar_w = btn_cnt * btn_sz + 8.0f;
                float tb_top = (std::max)(hdr.bottom + 4.0f, mrow.top - 12.0f);
                D2D1_RECT_F tb = D2D1::RectF(x1 - bar_w - 18.0f, tb_top, x1 - 18.0f, tb_top + 32.0f);
                FillRoundRect(tb, 6.0f, p.chrome_bg);
                DrawRoundRect(tb, 6.0f, p.border, 1.0f);

                float bx = tb.left + 4.0f;
                if (can_reply) {
                    D2D1_RECT_F b_r1 = D2D1::RectF(bx, tb.top + 2.0f, bx + btn_sz, tb.bottom - 2.0f);
                    if (PtInRectF(b_r1, mx, my)) FillRoundRect(b_r1, 4.0f, p.hover_bg);
                    DrawTextSimple("🔥", b_r1, fmt_center_.Get(), p.text_primary);
                    AddHit(b_r1, "quick_react", m.id, "🔥");
                    bx += btn_sz;

                    D2D1_RECT_F b_rep = D2D1::RectF(bx, tb.top + 2.0f, bx + btn_sz, tb.bottom - 2.0f);
                    bool rh = PtInRectF(b_rep, mx, my);
                    if (rh) FillRoundRect(b_rep, 4.0f, p.hover_bg);
                    DrawReplyArrowIcon((b_rep.left + b_rep.right) * 0.5f, (b_rep.top + b_rep.bottom) * 0.5f, rh ? p.text_primary : p.text_secondary);
                    AddHit(b_rep, "start_reply", m.id, m.author_name);
                    bx += btn_sz;
                }

                D2D1_RECT_F b_fwd = D2D1::RectF(bx, tb.top + 2.0f, bx + btn_sz, tb.bottom - 2.0f);
                bool fh = PtInRectF(b_fwd, mx, my);
                if (fh) FillRoundRect(b_fwd, 4.0f, p.hover_bg);
                DrawForwardArrowIcon((b_fwd.left + b_fwd.right) * 0.5f, (b_fwd.top + b_fwd.bottom) * 0.5f, fh ? p.text_primary : p.text_secondary);
                AddHit(b_fwd, "msg_forward", m.id);
                bx += btn_sz;

                D2D1_RECT_F b_more = D2D1::RectF(bx, tb.top + 2.0f, bx + btn_sz, tb.bottom - 2.0f);
                bool mh_btn = PtInRectF(b_more, mx, my) || (state.msg_menu_id == m.id);
                if (mh_btn) FillRoundRect(b_more, 4.0f, p.hover_bg);
                DrawMoreDotsIcon((b_more.left + b_more.right) * 0.5f, (b_more.top + b_more.bottom) * 0.5f, mh_btn ? p.text_primary : p.text_secondary);
                AddHit(b_more, "open_msg_menu", m.id);
            }

            y += mh;
        }
    }
    rt_->PopAxisAlignedClip();

    // Animated typing indicator
    auto typ_it = state.typing_user.find(ch_id);
    if (typ_it != state.typing_user.end() && !typ_it->second.empty()) {
        for (int k = 0; k < 3; ++k) {
            float bob = std::sin(state.anim_time * 7.0f + k * 0.9f) * 2.3f;
            brush_->SetColor(p.text_primary);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x0 + 24.0f + k * 7.0f, composer_top - reply_bar_h - 9.0f + bob), 2.1f, 2.1f), brush_.Get());
        }
        DrawTextSimple(typ_it->second + " is typing...",
                       D2D1::RectF(x0 + 48.0f, composer_top - reply_bar_h - 17.0f, x1 - 20.0f, composer_top - reply_bar_h - 1.0f),
                       fmt_small_nowrap_.Get(), p.text_secondary);
    }

    // Reply Banner
    if (!state.reply_to_message_id.empty()) {
        D2D1_RECT_F rb = D2D1::RectF(x0 + 16.0f, composer_top - reply_bar_h, x1 - 16.0f, composer_top + 2.0f);
        FillRoundRect(rb, 6.0f, p.card_bg);
        DrawRoundRect(rb, 6.0f, p.border, 1.0f);
        DrawTextSimple("Replying to @" + state.reply_to_author, D2D1::RectF(rb.left + 12.0f, rb.top, rb.right - 40.0f, rb.bottom),
                       fmt_small_nowrap_.Get(), p.text_secondary);
        D2D1_RECT_F rcancel = D2D1::RectF(rb.right - 30.0f, rb.top + 4.0f, rb.right - 6.0f, rb.bottom - 4.0f);
        DrawTextSimple("X", rcancel, fmt_center_bold_.Get(), p.text_muted);
        AddHit(rcancel, "cancel_reply");
    }

    // Exact 2026 Discord Composer (#222327, 1px border, + on left, Gift / GIF / Emoji on right!)
    // Read-only channels show Discord's exact disabled notice instead of an active composer.
    D2D1_RECT_F comp = D2D1::RectF(x0 + 16.0f, composer_top, x1 - 16.0f, composer_bottom);
    if (!is_dm && active_ch && !active_ch->can_send) {
        FillRoundRect(comp, 8.0f, p.card_bg);
        DrawRoundRect(comp, 8.0f, p.border, 1.0f);
        DrawTextSimple("You do not have permission to send messages in this channel.",
                       D2D1::RectF(comp.left + 16.0f, comp.top + 11.0f, comp.right - 16.0f, comp.bottom - 8.0f),
                       fmt_body_nowrap_.Get(), p.text_muted);
        return;
    }
    FillRoundRect(comp, 8.0f, p.input_bg);
    DrawRoundRect(comp, 8.0f, p.border, 1.0f);

    D2D1_RECT_F plus_rc = D2D1::RectF(comp.left + 10.0f, comp.top + 10.0f, comp.left + 34.0f, comp.bottom - 10.0f);
    FillRoundRect(plus_rc, 12.0f, p.text_secondary);
    brush_->SetColor(p.input_bg);
    rt_->DrawLine(D2D1::Point2F(plus_rc.left + 12.0f, plus_rc.top + 6.0f), D2D1::Point2F(plus_rc.left + 12.0f, plus_rc.bottom - 6.0f), brush_.Get(), 2.0f);
    rt_->DrawLine(D2D1::Point2F(plus_rc.left + 6.0f, plus_rc.top + 12.0f), D2D1::Point2F(plus_rc.right - 6.0f, plus_rc.top + 12.0f), brush_.Get(), 2.0f);

    D2D1_RECT_F input_text_rc = D2D1::RectF(comp.left + 46.0f, comp.top + 11.0f, comp.right - 148.0f, comp.bottom - 8.0f);
    if (state.composer_text.empty()) {
        DrawTextSimple(std::string("Message ") + (is_dm ? "@" : "#") + ch_name, input_text_rc, fmt_body_.Get(), p.text_muted);
    } else {
        if (!state.show_new_message_modal && !state.show_quick_switcher && !state.show_settings_modal &&
            (state.text_select_all || state.text_sel_anchor != state.composer_cursor)) {
            size_t lo = (std::min)(state.composer_cursor, state.text_sel_anchor);
            size_t hi = (std::max)(state.composer_cursor, state.text_sel_anchor);
            if (state.text_select_all) { lo = 0; hi = state.composer_text.size(); }
            if (lo < hi) {
                float sx0 = input_text_rc.left + static_cast<float>(lo) * 7.4f;
                float sx1 = (std::min)(input_text_rc.right, input_text_rc.left + static_cast<float>(hi) * 7.4f + 4.0f);
                FillRoundRect(D2D1::RectF(sx0, input_text_rc.top - 2.0f, sx1, input_text_rc.bottom - 2.0f),
                              3.0f, ColorFromHex(0x5865F2, 0.38f));
            }
        }
        std::string shown = state.composer_text + (caret_visible && !state.search_focused ? "|" : "");
        DrawTextSimple(shown, input_text_rc, fmt_body_.Get(), p.text_primary);
    }
    AddHit(D2D1::RectF(comp.left + 40.0f, comp.top, comp.right - 144.0f, comp.bottom), "focus_composer");

    // Exact right-side composer icons (dynamically controlled by Appearance -> Chat Box settings!)
    float rx_btn = comp.right - 8.0f;
    if (state.settings.chatbox_show_send_btn) {
        D2D1_RECT_F snd_rc = D2D1::RectF(rx_btn - 52.0f, comp.top + 8.0f, rx_btn, comp.bottom - 8.0f);
        FillRoundRect(snd_rc, 5.0f, state.composer_text.empty() ? p.active_bg : p.blurple);
        DrawTextSimple("Send", snd_rc, fmt_center_bold_.Get(), state.composer_text.empty() ? p.text_muted : D2D1::ColorF(D2D1::ColorF::White));
        AddHit(snd_rc, "send_message");
        rx_btn -= 58.0f;
    }
    if (state.settings.chatbox_show_emoji) {
        D2D1_RECT_F emo_rc = D2D1::RectF(rx_btn - 30.0f, comp.top + 8.0f, rx_btn, comp.bottom - 8.0f);
        if (PtInRectF(emo_rc, mx, my) || state.show_emoji_picker) FillRoundRect(emo_rc, 5.0f, p.hover_bg);
        DrawSmileyIcon((emo_rc.left + emo_rc.right) * 0.5f, (emo_rc.top + emo_rc.bottom) * 0.5f,
                       state.show_emoji_picker ? p.yellow : p.text_secondary);
        AddHit(emo_rc, "toggle_emoji_picker");
        rx_btn -= 34.0f;
    }
    if (state.settings.chatbox_show_sticker) {
        D2D1_RECT_F stk_rc = D2D1::RectF(rx_btn - 30.0f, comp.top + 8.0f, rx_btn, comp.bottom - 8.0f);
        DrawStickerIcon((stk_rc.left + stk_rc.right) * 0.5f, (stk_rc.top + stk_rc.bottom) * 0.5f, p.text_secondary);
        rx_btn -= 34.0f;
    }
    if (state.settings.chatbox_show_gif) {
        D2D1_RECT_F gif_rc = D2D1::RectF(rx_btn - 28.0f, comp.top + 12.0f, rx_btn, comp.bottom - 12.0f);
        FillRoundRect(gif_rc, 4.0f, p.text_secondary);
        DrawTextSimple("GIF", gif_rc, fmt_badge_.Get(), p.input_bg);
        rx_btn -= 34.0f;
    }
    if (state.settings.chatbox_show_gift) {
        D2D1_RECT_F gift_rc = D2D1::RectF(rx_btn - 30.0f, comp.top + 8.0f, rx_btn, comp.bottom - 8.0f);
        DrawGiftIcon((gift_rc.left + gift_rc.right) * 0.5f, (gift_rc.top + gift_rc.bottom) * 0.5f, p.text_secondary);
    }

    if (state.show_emoji_picker) {
        RenderEmojiPicker(p, comp.right, comp.top - 8.0f, mx, my);
    }
}

// =========================================================================
// 9. MEMBER LIST
// =========================================================================
void DiscordUiRenderer::RenderMemberList(const AppState& state, const ThemePalette& p, float x0, float h, float mx, float my) {
    float x1 = x0 + kMemberListW;
    brush_->SetColor(p.chrome_bg);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH + kHeaderH, x1, h), brush_.Get());
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH + kHeaderH, x0 + 1.0f, h), brush_.Get());

    const Guild* active_guild = nullptr;
    for (const auto& g : state.guilds) if (g.id == state.active_guild_id) { active_guild = &g; break; }
    if (!active_guild) return;

    rt_->PushAxisAlignedClip(D2D1::RectF(x0, kTitleBarH + kHeaderH, x1, h), D2D1_ANTIALIAS_MODE_ALIASED);
    float y = kTitleBarH + kHeaderH + 16.0f - state.member_scroll_offset;

    std::vector<std::string> group_order;
    std::map<std::string, std::vector<const User*>> groups;
    for (const auto& u : active_guild->members) {
        std::string grp = (u.status == PresenceStatus::Offline) ? "Offline" : (u.role_name.empty() ? "Online" : u.role_name);
        if (groups.find(grp) == groups.end()) group_order.push_back(grp);
        groups[grp].push_back(&u);
    }

    for (const auto& gname : group_order) {
        std::string upper = gname;
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        DrawTextSimple(upper + " — " + std::to_string(groups[gname].size()),
                       D2D1::RectF(x0 + 16.0f, y, x1 - 12.0f, y + 20.0f), fmt_category_.Get(), p.text_muted);
        y += 24.0f;

        for (const User* u : groups[gname]) {
            D2D1_RECT_F row = D2D1::RectF(x0 + 8.0f, y, x1 - 8.0f, y + 42.0f);
            bool hovered = PtInRectF(row, mx, my);
            if (hovered) FillRoundRect(row, 6.0f, p.hover_bg);
            DrawAvatar(x0 + 30.0f, y + 21.0f, 16.0f, u->avatar_color, InitialsOf(u->display_name),
                       u->AvatarCdnPath(), u->status != PresenceStatus::Offline, u->status, hovered ? p.hover_bg : p.chrome_bg);
            if (u->id == state.me.id) {
                if (const auto* my_dec = state.customization.FindDecoration(state.customization.equipped_decoration_id)) {
                    DrawAvatarDecoration(x0 + 30.0f, y + 21.0f, 16.0f, *my_dec, state.anim_time, true);
                } else if (!u->DecorationCdnPath().empty()) {
                    DrawCdnAvatarDecoration(x0 + 30.0f, y + 21.0f, 16.0f, u->DecorationCdnPath());
                }
            } else if (!u->DecorationCdnPath().empty()) {
                DrawCdnAvatarDecoration(x0 + 30.0f, y + 21.0f, 16.0f, u->DecorationCdnPath());
            }
            D2D1_COLOR_F ncol = (u->status == PresenceStatus::Offline) ? p.text_muted : ColorFromHex(u->role_color);
            std::string sub_line = u->custom_status;
            if (sub_line.empty() && !u->activity_text.empty()) {
                if (u->activity_type == 1) sub_line = "Streaming " + u->activity_text;
                else if (u->activity_type == 2) sub_line = "Listening to " + u->activity_text;
                else if (u->activity_type == 3) sub_line = "Watching " + u->activity_text;
                else sub_line = "Playing " + u->activity_text;
            }
            float name_right = u->bot ? (x1 - 48.0f) : (x1 - 14.0f);
            float name_y = sub_line.empty() ? (y + 10.0f) : (y + 4.0f);
            DrawTextSimple(u->display_name, D2D1::RectF(x0 + 54.0f, name_y, name_right, name_y + 20.0f), fmt_body_nowrap_.Get(), ncol);
            if (u->bot) {
                D2D1_RECT_F bot_rc = D2D1::RectF(x1 - 44.0f, name_y + 2.0f, x1 - 14.0f, name_y + 17.0f);
                FillRoundRect(bot_rc, 3.0f, p.blurple);
                DrawTextSimple("APP", bot_rc, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            }
            if (!sub_line.empty()) {
                DrawTextSimple(sub_line, D2D1::RectF(x0 + 54.0f, y + 22.0f, x1 - 14.0f, y + 38.0f), fmt_small_nowrap_.Get(), p.text_muted);
            }
            y += 44.0f;
        }
        y += 10.0f;
    }
    rt_->PopAxisAlignedClip();
}

// =========================================================================
// 10. FULL 2026 DISCORD SETTINGS MODAL implemented in settings_renderer.cpp
// =========================================================================

void DiscordUiRenderer::RenderNewMessageModal(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my) {
    brush_->SetColor(D2D1::ColorF(0, 0, 0, 0.72f));
    rt_->FillRectangle(D2D1::RectF(0, kTitleBarH, w, h), brush_.Get());
    AddHit(D2D1::RectF(0, kTitleBarH, w, h), "noop");

    float mw = (std::min)(460.0f, w - 40.0f), mh = (std::min)(540.0f, h - kTitleBarH - 32.0f);
    float mx0 = (w - mw) * 0.5f, my0 = kTitleBarH + (h - kTitleBarH - mh) * 0.5f;
    FillRoundRect(D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh), 8.0f, p.chrome_bg);
    DrawRoundRect(D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh), 8.0f, p.border, 1.0f);

    DrawTextSimple("New Message", D2D1::RectF(mx0 + 20.0f, my0 + 14.0f, mx0 + 240.0f, my0 + 38.0f), fmt_header_.Get(), p.text_primary);
    DrawTextSimple(std::to_string(1 + state.new_msg_selected_ids.size()) + " / 10 member limit",
                   D2D1::RectF(mx0 + 20.0f, my0 + 38.0f, mx0 + 240.0f, my0 + 54.0f), fmt_small_nowrap_.Get(), p.text_muted);

    D2D1_RECT_F xbtn = D2D1::RectF(mx0 + mw - 44.0f, my0 + 12.0f, mx0 + mw - 14.0f, my0 + 42.0f);
    if (PtInRectF(xbtn, mx, my)) FillRoundRect(xbtn, 6.0f, p.hover_bg);
    DrawTextSimple("X", xbtn, fmt_center_bold_.Get(), p.text_secondary);
    AddHit(xbtn, "close_new_message");

    // Wrapping chip search box
    float chip_x = mx0 + 28.0f, chip_y = my0 + 67.0f;
    float max_chip_x = mx0 + mw - 28.0f;
    int chip_rows = 1;
    struct ChipLayout { D2D1_RECT_F r; std::string uid; std::string nm; uint32_t col; std::string av; };
    std::vector<ChipLayout> chips;
    for (const auto& uid : state.new_msg_selected_ids) {
        std::string nm = uid; uint32_t col = 0x5865F2; std::string av;
        for (const auto& f : state.friends) if (f.id == uid) { nm = f.display_name; col = f.avatar_color; av = f.AvatarCdnPath(); break; }
        float cw = (std::min)(124.0f, static_cast<float>(nm.size()) * 7.2f + 42.0f);
        if (chip_x + cw > max_chip_x && chip_x > mx0 + 28.0f) {
            chip_x = mx0 + 28.0f;
            chip_y += 28.0f;
            chip_rows++;
        }
        chips.push_back({D2D1::RectF(chip_x, chip_y, chip_x + cw, chip_y + 24.0f), uid, nm, col, av});
        chip_x += cw + 4.0f;
    }
    float sbox_h = (std::max)(34.0f, static_cast<float>(chip_rows) * 28.0f + 10.0f);
    D2D1_RECT_F sbox = D2D1::RectF(mx0 + 20.0f, my0 + 62.0f, mx0 + mw - 20.0f, my0 + 62.0f + sbox_h);
    FillRoundRect(sbox, 6.0f, p.chat_bg);
    DrawRoundRect(sbox, 6.0f, state.new_msg_focus == 0 ? p.blurple : p.border, 1.2f);
    AddHit(sbox, "new_msg_focus", "0");
    for (const auto& c : chips) {
        FillRoundRect(c.r, 4.0f, p.active_bg);
        DrawAvatar(c.r.left + 12.0f, (c.r.top + c.r.bottom) * 0.5f, 8.5f, c.col, InitialsOf(c.nm), c.av, false, PresenceStatus::Online, p.active_bg);
        DrawTextSimple(c.nm + " x", D2D1::RectF(c.r.left + 24.0f, c.r.top, c.r.right - 4.0f, c.r.bottom), fmt_small_nowrap_.Get(), p.text_primary);
        AddHit(c.r, "toggle_new_msg_member", c.uid);
    }
    if ((state.text_select_all || state.text_sel_anchor != state.composer_cursor) && state.new_msg_focus == 0 && !state.new_msg_search.empty()) {
        size_t lo = (std::min)(state.composer_cursor, state.text_sel_anchor);
        size_t hi = (std::max)(state.composer_cursor, state.text_sel_anchor);
        if (state.text_select_all) { lo = 0; hi = state.new_msg_search.size(); }
        if (lo < hi) {
            float sx0 = chip_x + 4.0f + static_cast<float>(lo) * 6.8f;
            float sx1 = (std::min)(sbox.right - 10.0f, chip_x + 4.0f + static_cast<float>(hi) * 6.8f + 4.0f);
            FillRoundRect(D2D1::RectF(sx0, chip_y + 2.0f, sx1, chip_y + 22.0f), 3.0f, ColorFromHex(0x5865F2, 0.38f));
        }
    }
    DrawTextSimple(state.new_msg_search.empty() && state.new_msg_selected_ids.empty() ? "Search" : state.new_msg_search,
                   D2D1::RectF(chip_x + 4.0f, chip_y, sbox.right - 10.0f, chip_y + 24.0f),
                   fmt_small_nowrap_.Get(), state.new_msg_search.empty() ? p.text_muted : p.text_primary);

    float sub_y = sbox.bottom + 6.0f;
    DrawTextSimple("Add friends or server members to group DMs.",
                   D2D1::RectF(mx0 + 20.0f, sub_y, mx0 + mw - 20.0f, sub_y + 18.0f), fmt_small_nowrap_.Get(), p.text_muted);

    std::string q = state.new_msg_search;
    std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::vector<const User*> shown;
    for (const auto& f : state.friends) {
        if (!q.empty()) {
            std::string dn = f.display_name, un = f.username;
            std::transform(dn.begin(), dn.end(), dn.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::transform(un.begin(), un.end(), un.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (dn.find(q) == std::string::npos && un.find(q) == std::string::npos) continue;
        }
        shown.push_back(&f);
    }

    bool is_group = (state.new_msg_selected_ids.size() >= 2);
    float group_panel_h = is_group ? 54.0f : 0.0f;
    float list_bottom = my0 + mh - 64.0f - group_panel_h;
    float y = sub_y + 24.0f;
    if (shown.empty()) {
        DrawTextSimple("No results found.", D2D1::RectF(mx0 + 20.0f, y + 40.0f, mx0 + mw - 20.0f, y + 64.0f), fmt_center_bold_.Get(), p.text_primary);
        DrawTextSimple("Search your friends or people from your servers.", D2D1::RectF(mx0 + 20.0f, y + 66.0f, mx0 + mw - 20.0f, y + 90.0f), fmt_center_.Get(), p.text_muted);
    } else {
        int n = static_cast<int>(shown.size());
        int sel_idx = (std::max)(0, (std::min)(state.new_msg_selected_idx, n - 1));
        for (int i = 0; i < n; ++i) {
            const User* f = shown[i];
            if (y + 44.0f > list_bottom) break;
            D2D1_RECT_F row = D2D1::RectF(mx0 + 16.0f, y, mx0 + mw - 16.0f, y + 42.0f);
            bool is_hl = (i == sel_idx);
            if (is_hl || PtInRectF(row, mx, my)) FillRoundRect(row, 6.0f, is_hl ? p.active_bg : p.hover_bg);
            DrawAvatar(row.left + 22.0f, y + 21.0f, 15.0f, f->avatar_color, InitialsOf(f->display_name),
                       f->AvatarCdnPath(), true, f->status, PtInRectF(row, mx, my) ? p.hover_bg : p.chrome_bg);
            DrawTextSimple(f->display_name, D2D1::RectF(row.left + 46.0f, y + 4.0f, row.right - 42.0f, y + 22.0f), fmt_body_nowrap_.Get(), p.text_primary);
            DrawTextSimple("@" + f->username, D2D1::RectF(row.left + 46.0f, y + 22.0f, row.right - 42.0f, y + 38.0f), fmt_small_nowrap_.Get(), p.text_muted);

            bool checked = std::find(state.new_msg_selected_ids.begin(), state.new_msg_selected_ids.end(), f->id) != state.new_msg_selected_ids.end();
            D2D1_RECT_F cb = D2D1::RectF(row.right - 30.0f, y + 11.0f, row.right - 10.0f, y + 31.0f);
            FillRoundRect(cb, 4.0f, checked ? p.blurple : p.chat_bg);
            DrawRoundRect(cb, 4.0f, checked ? p.blurple : p.border, 1.2f);
            if (checked) DrawTextSimple("✓", cb, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
            AddHit(row, "toggle_new_msg_member", f->id);
            y += 44.0f;
        }
    }

    if (is_group) {
        float gy = my0 + mh - 122.0f;
        DrawTextSimple("Group Name (optional)", D2D1::RectF(mx0 + 72.0f, gy - 18.0f, mx0 + mw - 20.0f, gy), fmt_small_nowrap_.Get(), p.text_secondary);
        FillRoundRect(D2D1::RectF(mx0 + 20.0f, gy - 2.0f, mx0 + 64.0f, gy + 42.0f), 22.0f, p.active_bg);
        DrawMembersIcon(mx0 + 42.0f, gy + 20.0f, p.text_secondary);
        // Upper-right circular pencil edit badge
        FillRoundRect(D2D1::RectF(mx0 + 50.0f, gy - 4.0f, mx0 + 66.0f, gy + 12.0f), 8.0f, p.chrome_bg);
        FillRoundRect(D2D1::RectF(mx0 + 52.0f, gy - 2.0f, mx0 + 64.0f, gy + 10.0f), 6.0f, p.active_bg);
        brush_->SetColor(p.text_primary);
        rt_->DrawLine(D2D1::Point2F(mx0 + 55.5f, gy + 6.5f), D2D1::Point2F(mx0 + 60.5f, gy + 1.5f), brush_.Get(), 1.3f);
        std::string part_ph;
        for (const auto& uid : state.new_msg_selected_ids) {
            for (const auto& f : state.friends) if (f.id == uid) { if (!part_ph.empty()) part_ph += ", "; part_ph += f.display_name; break; }
        }
        D2D1_RECT_F gbox = D2D1::RectF(mx0 + 66.0f, gy + 2.0f, mx0 + mw - 20.0f, gy + 38.0f);
        FillRoundRect(gbox, 6.0f, p.chat_bg);
        DrawRoundRect(gbox, 6.0f, state.new_msg_focus == 1 ? p.blurple : p.border, 1.0f);
        if ((state.text_select_all || state.text_sel_anchor != state.composer_cursor) && state.new_msg_focus == 1 && !state.new_msg_group_name.empty()) {
            size_t lo = (std::min)(state.composer_cursor, state.text_sel_anchor);
            size_t hi = (std::max)(state.composer_cursor, state.text_sel_anchor);
            if (state.text_select_all) { lo = 0; hi = state.new_msg_group_name.size(); }
            if (lo < hi) {
                float sx0 = gbox.left + 10.0f + static_cast<float>(lo) * 6.8f;
                float sx1 = (std::min)(gbox.right - 10.0f, gbox.left + 10.0f + static_cast<float>(hi) * 6.8f + 4.0f);
                FillRoundRect(D2D1::RectF(sx0, gbox.top + 6.0f, sx1, gbox.bottom - 6.0f), 3.0f, ColorFromHex(0x5865F2, 0.38f));
            }
        }
        DrawTextSimple(state.new_msg_group_name.empty() ? part_ph : state.new_msg_group_name,
                       D2D1::RectF(gbox.left + 10.0f, gbox.top, gbox.right - 10.0f, gbox.bottom),
                       fmt_small_nowrap_.Get(), state.new_msg_group_name.empty() ? p.text_muted : p.text_primary);
        AddHit(gbox, "new_msg_focus", "1");
    }

    D2D1_RECT_F cancel_btn{}, create_btn{};
    if (is_group) {
        create_btn = D2D1::RectF(mx0 + mw - 196.0f, my0 + mh - 50.0f, mx0 + mw - 20.0f, my0 + mh - 16.0f);
        cancel_btn = D2D1::RectF(create_btn.left - 96.0f, my0 + mh - 50.0f, create_btn.left - 10.0f, my0 + mh - 16.0f);
    } else {
        float half_w = (mw - 52.0f) * 0.5f;
        cancel_btn = D2D1::RectF(mx0 + 20.0f, my0 + mh - 50.0f, mx0 + 20.0f + half_w, my0 + mh - 16.0f);
        create_btn = D2D1::RectF(mx0 + mw - 20.0f - half_w, my0 + mh - 50.0f, mx0 + mw - 20.0f, my0 + mh - 16.0f);
    }
    FillRoundRect(cancel_btn, 5.0f, p.active_bg);
    DrawTextSimple("Cancel", cancel_btn, fmt_center_bold_.Get(), p.text_primary);
    AddHit(cancel_btn, "close_new_message");

    bool can_create = !state.new_msg_selected_ids.empty();
    FillRoundRect(create_btn, 5.0f, p.blurple);
    DrawTextSimple(is_group ? "Create Group Message" : "Create Message", create_btn, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
    if (can_create) AddHit(create_btn, "create_new_message");
}

void DiscordUiRenderer::RenderProfilePopover(const AppState& state, const ThemePalette& p, float h, float mx, float my) {
    float pw = 290.0f, ph = 210.0f;
    float px0 = 12.0f, py0 = h - kUserCardH - ph - 16.0f;
    D2D1_RECT_F box = D2D1::RectF(px0, py0, px0 + pw, py0 + ph);
    FillRoundRect(box, 8.0f, p.chrome_bg);
    DrawRoundRect(box, 8.0f, p.border, 1.0f);

    // Banner + Equipped Profile Effect + Avatar + Equipped Decoration
    FillRoundRect(D2D1::RectF(px0 + 1.0f, py0 + 1.0f, px0 + pw - 1.0f, py0 + 54.0f), 8.0f, ColorFromHex(state.me.banner_color));
    if (const auto* my_fx = state.customization.FindEffect(state.customization.equipped_effect_id)) {
        DrawProfileEffect(box, *my_fx, state.anim_time, true);
    }
    DrawAvatar(px0 + 42.0f, py0 + 54.0f, 24.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
               state.me.AvatarCdnPath(), true, state.me.status, p.chrome_bg);
    if (const auto* my_dec = state.customization.FindDecoration(state.customization.equipped_decoration_id)) {
        DrawAvatarDecoration(px0 + 42.0f, py0 + 54.0f, 24.0f, *my_dec, state.anim_time, true);
    } else if (!state.me.DecorationCdnPath().empty()) {
        DrawCdnAvatarDecoration(px0 + 42.0f, py0 + 54.0f, 24.0f, state.me.DecorationCdnPath());
    }

    DrawTextSimple(state.me.display_name, D2D1::RectF(px0 + 16.0f, py0 + 84.0f, px0 + pw - 16.0f, py0 + 106.0f), fmt_header_.Get(), p.text_primary);
    DrawTextSimple(state.me.username, D2D1::RectF(px0 + 16.0f, py0 + 106.0f, px0 + pw - 16.0f, py0 + 124.0f), fmt_small_nowrap_.Get(), p.text_muted);

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(px0 + 14.0f, py0 + 134.0f, px0 + pw - 14.0f, py0 + 135.0f), brush_.Get());

    D2D1_RECT_F st_row = D2D1::RectF(px0 + 10.0f, py0 + 144.0f, px0 + pw - 10.0f, py0 + 180.0f);
    if (PtInRectF(st_row, mx, my) || state.show_status_submenu) FillRoundRect(st_row, 6.0f, p.hover_bg);
    brush_->SetColor(StatusColor(state.me.status));
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(st_row.left + 16.0f, (st_row.top + st_row.bottom) * 0.5f), 5.5f, 5.5f), brush_.Get());
    DrawTextSimple(StatusLabel(state.me.status), D2D1::RectF(st_row.left + 32.0f, st_row.top, st_row.right - 24.0f, st_row.bottom), fmt_body_nowrap_.Get(), p.text_primary);
    DrawTextSimple(">", D2D1::RectF(st_row.right - 22.0f, st_row.top, st_row.right - 6.0f, st_row.bottom), fmt_center_bold_.Get(), p.text_muted);
    AddHit(st_row, "toggle_status_submenu");

    if (state.show_status_submenu) {
        float sw = 180.0f, sh = 144.0f;
        float sx0 = px0 + pw + 6.0f, sy0 = py0 + 66.0f;
        D2D1_RECT_F sbox = D2D1::RectF(sx0, sy0, sx0 + sw, sy0 + sh);
        FillRoundRect(sbox, 8.0f, p.chrome_bg);
        DrawRoundRect(sbox, 8.0f, p.border, 1.0f);
        const char* labels[] = {"Online", "Idle", "Do Not Disturb", "Invisible"};
        const PresenceStatus statuses[] = {PresenceStatus::Online, PresenceStatus::Idle, PresenceStatus::Dnd, PresenceStatus::Offline};
        for (int i = 0; i < 4; ++i) {
            D2D1_RECT_F r = D2D1::RectF(sx0 + 6.0f, sy0 + 6.0f + i * 33.0f, sx0 + sw - 6.0f, sy0 + 37.0f + i * 33.0f);
            if (PtInRectF(r, mx, my) || state.me.status == statuses[i]) FillRoundRect(r, 5.0f, PtInRectF(r, mx, my) ? p.blurple : p.active_bg);
            brush_->SetColor(StatusColor(statuses[i]));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.left + 14.0f, (r.top + r.bottom) * 0.5f), 5.0f, 5.0f), brush_.Get());
            DrawTextSimple(labels[i], D2D1::RectF(r.left + 28.0f, r.top, r.right - 8.0f, r.bottom), fmt_small_nowrap_.Get(), p.text_primary);
            AddHit(r, "set_status", std::to_string(i));
        }
    }
}

void DiscordUiRenderer::RenderQuickSwitcher(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my) {
    brush_->SetColor(D2D1::ColorF(0, 0, 0, 0.72f));
    rt_->FillRectangle(D2D1::RectF(0, kTitleBarH, w, h), brush_.Get());
    AddHit(D2D1::RectF(0, kTitleBarH, w, h), "close_modals");

    float mw = 520.0f, mh = 340.0f;
    float mx0 = (w - mw) * 0.5f, my0 = (h - mh) * 0.45f;
    FillRoundRect(D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh), 8.0f, p.card_bg);
    DrawRoundRect(D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh), 8.0f, p.border, 1.0f);
    AddHit(D2D1::RectF(mx0, my0, mx0 + mw, my0 + mh), "noop");

    D2D1_RECT_F inp = D2D1::RectF(mx0 + 18.0f, my0 + 18.0f, mx0 + mw - 18.0f, my0 + 62.0f);
    FillRoundRect(inp, 6.0f, p.chrome_bg);
    if ((state.text_select_all || state.text_sel_anchor != state.composer_cursor) && !state.quick_switcher_query.empty()) {
        size_t lo = (std::min)(state.composer_cursor, state.text_sel_anchor);
        size_t hi = (std::max)(state.composer_cursor, state.text_sel_anchor);
        if (state.text_select_all) { lo = 0; hi = state.quick_switcher_query.size(); }
        if (lo < hi) {
            float sx0 = inp.left + 12.0f + static_cast<float>(lo) * 7.8f;
            float sx1 = (std::min)(inp.right - 12.0f, inp.left + 12.0f + static_cast<float>(hi) * 7.8f + 4.0f);
            FillRoundRect(D2D1::RectF(sx0, inp.top + 8.0f, sx1, inp.bottom - 8.0f), 3.0f, ColorFromHex(0x5865F2, 0.38f));
        }
    }
    DrawTextSimple(state.quick_switcher_query.empty() ? "Where would you like to go?" : state.quick_switcher_query,
                   D2D1::RectF(inp.left + 12.0f, inp.top, inp.right - 12.0f, inp.bottom),
                   fmt_header_.Get(), state.quick_switcher_query.empty() ? p.text_muted : p.text_primary);

    float y = my0 + 74.0f;
    std::string q = state.quick_switcher_query;
    bool users_only = (!q.empty() && q[0] == '@');
    bool text_only = (!q.empty() && q[0] == '#');
    bool voice_only = (!q.empty() && q[0] == '!');
    bool servers_only = (!q.empty() && q[0] == '*');
    bool games_only = (!q.empty() && q[0] == '$');
    const char* hdr_lbl = users_only ? "Searching All Users"
                        : (voice_only ? "Searching Voice Channels"
                        : (text_only ? "Searching Text Channels"
                        : (servers_only ? "Searching Servers"
                        : (games_only ? "Searching Game Profiles" : "Previous Channels"))));
    DrawTextSimple(hdr_lbl, D2D1::RectF(mx0 + 20.0f, y, mx0 + mw - 20.0f, y + 18.0f), fmt_body_bold_.Get(), p.text_muted);
    y += 22.0f;

    auto items = BuildQuickSwitcherResults(state);
    int n = static_cast<int>(items.size());
    int sel = (n > 0) ? (std::max)(0, (std::min)(state.quick_switcher_selected_idx, n - 1)) : 0;
    const int max_vis = 6;
    int start = (sel >= max_vis) ? (sel - max_vis + 1) : 0;
    bool shown_draft_hdr = false;
    for (int i = start; i < n && (i - start) < max_vis; ++i) {
        if (items[i].is_draft && !shown_draft_hdr) {
            shown_draft_hdr = true;
            DrawTextSimple("Drafts", D2D1::RectF(mx0 + 20.0f, y, mx0 + mw - 20.0f, y + 18.0f), fmt_body_bold_.Get(), p.text_muted);
            y += 22.0f;
            if (y > my0 + mh - 36.0f) break;
        }
        D2D1_RECT_F rr = D2D1::RectF(mx0 + 18.0f, y, mx0 + mw - 18.0f, y + 32.0f);
        bool is_sel = (i == sel);
        if (is_sel || PtInRectF(rr, mx, my)) FillRoundRect(rr, 5.0f, is_sel ? p.active_bg : p.hover_bg);
        DrawTextSimple(items[i].label, D2D1::RectF(rr.left + 10.0f, rr.top, rr.right - 10.0f, rr.bottom),
                       fmt_body_nowrap_.Get(), p.text_primary);
        AddHit(rr, items[i].action, items[i].param1, items[i].param2);
        y += 34.0f;
    }
    DrawTextSimple("PROTIP: Start searches with @, #, or ! to narrow results.",
                   D2D1::RectF(mx0 + 18.0f, my0 + mh - 28.0f, mx0 + mw - 18.0f, my0 + mh - 8.0f),
                   fmt_small_nowrap_.Get(), p.text_muted);
}

void DiscordUiRenderer::RenderMessageContextMenu(const AppState& state, const ThemePalette& p, float w, float h, float mx, float my) {
    if (state.msg_menu_id.empty()) return;

    // Resolve target message for bookmark/own-message context
    const Message* target_msg = nullptr;
    auto mit = state.messages.find(state.active_channel_id);
    if (mit != state.messages.end()) {
        for (const auto& m : mit->second) {
            if (m.id == state.msg_menu_id) { target_msg = &m; break; }
        }
    }
    bool is_mine = (target_msg && target_msg->author_id == state.me.id);
    bool is_bookmarked = (state.bookmarked_msg_ids.count(state.msg_menu_id) > 0);
    bool has_text_sel = (state.msg_sel_active && state.msg_sel_anchor != state.msg_sel_caret &&
                         state.msg_sel_block_key.rfind(state.msg_menu_id + ":", 0) == 0);

    struct MenuRow {
        bool is_sep = false;
        int icon_id = 0; // 1=fwd, 2=copy, 3=bookmark, 4=clock, 5=apps, 6=unread, 7=link, 8=speak, 9=flag/del, 10=id
        std::string label;
        std::string action;
        std::string param;
        bool has_arrow = false;
        bool danger = false;
    };
    std::vector<MenuRow> rows;
    if (has_text_sel) {
        rows.push_back({false, 2, "Copy", "msg_copy_sel", state.msg_menu_id, false, false});
        rows.push_back({true});
    }
    rows.push_back({false, 1, "Forward", "msg_forward", state.msg_menu_id, false, false});
    rows.push_back({true});
    rows.push_back({false, 2, "Copy Text", "msg_copy_text", state.msg_menu_id, false, false});
    rows.push_back({false, 3, is_bookmarked ? "Remove Bookmark" : "Bookmark Message", "msg_bookmark", state.msg_menu_id, false, false});
    rows.push_back({false, 4, "Create Reminder", "msg_menu_sub", "1", true, false});
    rows.push_back({false, 5, "Apps", "msg_menu_sub", "2", true, false});
    rows.push_back({false, 6, "Mark Unread", "msg_mark_unread", state.msg_menu_id, false, false});
    rows.push_back({false, 7, "Copy Message Link", "msg_copy_link", state.msg_menu_id, false, false});
    rows.push_back({false, 8, "Speak Message", "msg_speak", state.msg_menu_id, false, false});
    rows.push_back({true});
    if (is_mine) {
        rows.push_back({false, 9, "Delete Message", "delete_message", state.msg_menu_id, false, true});
    } else {
        rows.push_back({false, 9, "Report Message", "msg_report", state.msg_menu_id, false, true});
    }
    rows.push_back({true});
    rows.push_back({false, 10, "Copy Message ID", "msg_copy_id", state.msg_menu_id, false, false});

    float menu_w = 216.0f;
    float menu_h = 12.0f;
    for (const auto& r : rows) menu_h += r.is_sep ? 9.0f : 32.0f;

    float px0 = std::clamp(state.msg_menu_x - menu_w + 18.0f, 12.0f, (std::max)(12.0f, w - menu_w - 14.0f));
    float py0 = std::clamp(state.msg_menu_y, kTitleBarH + 8.0f, (std::max)(kTitleBarH + 8.0f, h - menu_h - 14.0f));
    D2D1_RECT_F box = D2D1::RectF(px0, py0, px0 + menu_w, py0 + menu_h);

    // Full-window click-away shield behind menu
    AddHit(D2D1::RectF(0, kTitleBarH, w, h), "close_msg_menu");
    FillRoundRect(D2D1::RectF(box.left + 2.0f, box.top + 3.0f, box.right + 2.0f, box.bottom + 4.0f), 8.0f, D2D1::ColorF(0, 0, 0, 0.45f));
    FillRoundRect(box, 8.0f, p.chrome_bg);
    DrawRoundRect(box, 8.0f, p.border, 1.0f);
    AddHit(box, "noop");

    float ry = py0 + 6.0f;
    float rem_y = py0, apps_y = py0;
    for (const auto& r : rows) {
        if (r.is_sep) {
            brush_->SetColor(p.border);
            rt_->FillRectangle(D2D1::RectF(px0 + 8.0f, ry + 4.0f, px0 + menu_w - 8.0f, ry + 5.0f), brush_.Get());
            ry += 9.0f;
            continue;
        }
        D2D1_RECT_F rr = D2D1::RectF(px0 + 6.0f, ry, px0 + menu_w - 6.0f, ry + 30.0f);
        bool hov = PtInRectF(rr, mx, my);
        if (hov) {
            FillRoundRect(rr, 5.0f, r.danger ? ColorFromHex(0xF23F43, 0.20f) : p.hover_bg);
        }
        D2D1_COLOR_F ic_col = r.danger ? p.red : (hov ? p.text_primary : p.text_secondary);
        D2D1_COLOR_F tx_col = r.danger ? p.red : p.text_primary;
        float icx = rr.left + 16.0f;
        float icy = (rr.top + rr.bottom) * 0.5f;

        if (r.icon_id == 1) DrawForwardArrowIcon(icx, icy, ic_col);
        else if (r.icon_id == 2) DrawCopyIcon(icx, icy, ic_col);
        else if (r.icon_id == 3) DrawBookmarkIcon(icx, icy, is_bookmarked, ic_col);
        else if (r.icon_id == 4) { DrawClockIcon(icx, icy, ic_col); rem_y = ry; }
        else if (r.icon_id == 5) { DrawAppsIcon(icx, icy, ic_col); apps_y = ry; }
        else if (r.icon_id == 6) DrawChatBubbleIcon(icx, icy, ic_col);
        else if (r.icon_id == 7) DrawLinkIcon(icx, icy, ic_col);
        else if (r.icon_id == 8) DrawSpeakerIcon(icx, icy, ic_col);
        else if (r.icon_id == 9) DrawFlagIcon(icx, icy, ic_col);
        else if (r.icon_id == 10) {
            D2D1_RECT_F idb = D2D1::RectF(icx - 8.0f, icy - 6.5f, icx + 8.0f, icy + 6.5f);
            FillRoundRect(idb, 3.0f, ic_col);
            DrawTextSimple("ID", idb, fmt_badge_.Get(), p.chrome_bg);
        }

        DrawTextSimple(r.label, D2D1::RectF(rr.left + 32.0f, rr.top, rr.right - (r.has_arrow ? 22.0f : 8.0f), rr.bottom),
                       fmt_small_nowrap_.Get(), tx_col);
        if (r.has_arrow) {
            DrawTextSimple(">", D2D1::RectF(rr.right - 20.0f, rr.top, rr.right - 4.0f, rr.bottom), fmt_center_bold_.Get(), p.text_muted);
        }
        AddHit(rr, r.action, r.param);
        ry += 32.0f;
    }

    // Optional Submenu (Create Reminder / Apps)
    if (state.msg_menu_submenu == 1 || state.msg_menu_submenu == 2) {
        float sub_w = 172.0f;
        float sub_x = (px0 - sub_w - 6.0f >= 10.0f) ? (px0 - sub_w - 6.0f) : (px0 + menu_w + 6.0f);
        float sub_y = (state.msg_menu_submenu == 1) ? rem_y : apps_y;
        if (state.msg_menu_submenu == 1) {
            const char* opts[4] = {"In 20 minutes", "In 1 hour", "In 3 hours", "Tomorrow"};
            float sub_h = 12.0f + 4 * 30.0f;
            sub_y = std::clamp(sub_y, kTitleBarH + 8.0f, (std::max)(kTitleBarH + 8.0f, h - sub_h - 12.0f));
            D2D1_RECT_F sb = D2D1::RectF(sub_x, sub_y, sub_x + sub_w, sub_y + sub_h);
            FillRoundRect(sb, 8.0f, p.chrome_bg);
            DrawRoundRect(sb, 8.0f, p.border, 1.0f);
            AddHit(sb, "noop");
            for (int i = 0; i < 4; ++i) {
                D2D1_RECT_F sr = D2D1::RectF(sb.left + 6.0f, sb.top + 6.0f + i * 30.0f, sb.right - 6.0f, sb.top + 34.0f + i * 30.0f);
                if (PtInRectF(sr, mx, my)) FillRoundRect(sr, 5.0f, p.hover_bg);
                DrawTextSimple(opts[i], D2D1::RectF(sr.left + 10.0f, sr.top, sr.right - 8.0f, sr.bottom), fmt_small_nowrap_.Get(), p.text_primary);
                AddHit(sr, "msg_reminder_set", opts[i]);
            }
        } else {
            float sub_h = 44.0f;
            D2D1_RECT_F sb = D2D1::RectF(sub_x, sub_y, sub_x + sub_w, sub_y + sub_h);
            FillRoundRect(sb, 8.0f, p.chrome_bg);
            DrawRoundRect(sb, 8.0f, p.border, 1.0f);
            AddHit(sb, "noop");
            DrawTextSimple("No message apps installed", D2D1::RectF(sb.left + 10.0f, sb.top, sb.right - 10.0f, sb.bottom), fmt_small_nowrap_.Get(), p.text_muted);
        }
    }
}

void DiscordUiRenderer::RenderToastNotification(const AppState& state, const ThemePalette& p, float w, float h) {
    if (state.toast_timer <= 0.0f || state.toast_text.empty()) return;
    float tw = std::clamp(static_cast<float>(state.toast_text.size()) * 7.6f + 36.0f, 160.0f, 420.0f);
    float tx0 = (w - tw) * 0.5f;
    float ty0 = h - 78.0f;
    float alpha = (std::min)(1.0f, state.toast_timer * 2.5f);
    D2D1_RECT_F tr = D2D1::RectF(tx0, ty0, tx0 + tw, ty0 + 34.0f);
    FillRoundRect(tr, 8.0f, ColorFromHex(0x111216, 0.94f * alpha));
    DrawRoundRect(tr, 8.0f, ColorFromHex(0x5865F2, 0.75f * alpha), 1.2f);
    DrawTextSimple(state.toast_text, tr, fmt_center_bold_.Get(), D2D1::ColorF(0.95f, 0.96f, 0.98f, alpha));
}

void DiscordUiRenderer::RenderDebugHud(const AppState& state, float w) {
    if (!debug::ENABLE_DEBUG && !state.settings.show_runtime_debug_hud) {
        (void)w;
        return;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    double ram_mb = 0.0;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        ram_mb = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    size_t imgs = images_ ? images_->CachedImageCount() : 0;
    char buf[512]{};
    std::snprintf(buf, sizeof(buf),
                  "DEBUG HUD (debug.hpp / System Settings)\nFPS: %.0f (%.2f ms) | RAM: %.1f MB\nGW: %s (%d ms) | Imgs: %zu\nGuild: %s | Ch: %s\nHit: %s",
                  state.debug_fps, state.debug_frame_ms, ram_mb,
                  state.live_connected ? "LIVE" : "LOCAL", state.gateway_ping_ms, imgs,
                  state.active_guild_id.c_str(), state.active_channel_id.c_str(),
                  state.debug_hovered_action.c_str());
    D2D1_RECT_F box = D2D1::RectF(w - 310.0f, kTitleBarH + 54.0f, w - 12.0f, kTitleBarH + 150.0f);
    FillRoundRect(box, 6.0f, D2D1::ColorF(0.05f, 0.05f, 0.07f, 0.86f));
    DrawRoundRect(box, 6.0f, ColorFromHex(0x5865F2, 0.8f), 1.0f);
    DrawTextSimple(buf, D2D1::RectF(box.left + 8.0f, box.top + 6.0f, box.right - 8.0f, box.bottom - 6.0f),
                   fmt_mono_.Get(), ColorFromHex(0x57F287));
}

void DiscordUiRenderer::RenderIntoCurrentTarget(AppState& state, float mouse_x, float mouse_y, bool caret_visible) {
    hits_.clear();
    text_blocks_.clear();
    msg_rows_.clear();
    std::lock_guard<std::mutex> lock(state.mutex);
    ThemePalette p = GetPalette(state.theme);
    float w = static_cast<float>(width_);
    float h = static_cast<float>(height_);

    rt_->BeginDraw();
    rt_->Clear(p.chat_bg);

    if (state.show_login_modal) {
        RenderFullLoginScreen(state, p, w, h, mouse_x, mouse_y, caret_visible);
        RenderTitleBar(state, p, w, mouse_x, mouse_y);
    } else {
        RenderTitleBar(state, p, w, mouse_x, mouse_y);
        if (state.show_splash) {
            RenderSplashScreen(state, p, w, h);
        } else {
        RenderGuildRail(state, p, h, mouse_x, mouse_y);
        RenderChannelSidebar(state, p, h, mouse_x, mouse_y);
        RenderFloatingUserCard(state, p, h, mouse_x, mouse_y);

        float chat_x = kGuildRailW + kSidebarW;
        if (state.in_dms && state.show_friends_view) {
            if (state.dm_nav_section == 6) {
                RenderCustomizationView(state, p, chat_x, w - chat_x, h, mouse_x, mouse_y, caret_visible);
            } else {
                RenderFriendsView(state, p, chat_x, w - chat_x, h, mouse_x, mouse_y);
            }
        } else {
            bool has_members = false;
            if (!state.in_dms) {
                for (const auto& g : state.guilds) {
                    if (g.id == state.active_guild_id) {
                        has_members = !g.members.empty();
                        break;
                    }
                }
            }
            bool show_members = state.show_member_list && !state.in_dms && w > 900.0f && has_members;
            float full_w = w - chat_x;
            float body_w = full_w - (show_members ? kMemberListW : 0.0f);
            RenderChatArea(state, p, chat_x, full_w, body_w, h, mouse_x, mouse_y, caret_visible);
            if (show_members) {
                RenderMemberList(state, p, chat_x + body_w, h, mouse_x, mouse_y);
            }
        }

        if (state.show_profile_popover) {
            RenderProfilePopover(state, p, h, mouse_x, mouse_y);
        }
        if (!state.msg_menu_id.empty()) {
            RenderMessageContextMenu(state, p, w, h, mouse_x, mouse_y);
        }
        if (state.show_new_message_modal) {
            RenderNewMessageModal(state, p, w, h, mouse_x, mouse_y);
        }
        if (state.show_settings_modal) {
            RenderSettingsModal(state, p, w, h, mouse_x, mouse_y);
        } else if (state.show_quick_switcher) {
            RenderQuickSwitcher(state, p, w, h, mouse_x, mouse_y);
        }
        RenderToastNotification(state, p, w, h);
        }
    }

    RenderDebugHud(state, w);

    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET && rt_ == hwnd_rt_.Get()) {
        DiscardDeviceResources();
    }
}

void DiscordUiRenderer::Render(AppState& state, float mouse_x, float mouse_y, bool caret_visible) {
    if (!EnsureDeviceResources()) return;
    rt_ = hwnd_rt_.Get();
    RenderIntoCurrentTarget(state, mouse_x, mouse_y, caret_visible);
}

bool DiscordUiRenderer::SaveWindowBmp(AppState& state, const std::wstring& path) {
    int w = static_cast<int>(width_);
    int h = static_cast<int>(height_);
    if (w <= 0 || h <= 0 || !d2d_factory_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* dib_bits = nullptr;
    HDC hdc_screen = GetDC(nullptr);
    HDC hdc_mem = CreateCompatibleDC(hdc_screen);
    HBITMAP hbm = CreateDIBSection(hdc_mem, &bmi, DIB_RGB_COLORS, &dib_bits, nullptr, 0);
    ReleaseDC(nullptr, hdc_screen);
    if (!hbm || !dib_bits) { DeleteDC(hdc_mem); return false; }
    HGDIOBJ old = SelectObject(hdc_mem, hbm);

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);

    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> dc_rt;
    bool ok = false;
    if (SUCCEEDED(d2d_factory_->CreateDCRenderTarget(&props, dc_rt.GetAddressOf())) && dc_rt) {
        RECT rc{0, 0, w, h};
        if (SUCCEEDED(dc_rt->BindDC(hdc_mem, &rc))) {
            dc_rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            dc_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

            auto saved_rt = rt_;
            auto saved_brush = brush_;
            rt_ = dc_rt.Get();
            dc_rt->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), brush_.GetAddressOf());

            RenderIntoCurrentTarget(state, -1.0f, -1.0f, true);

            brush_ = saved_brush;
            rt_ = saved_rt;

            BITMAPINFOHEADER bih{};
            bih.biSize = sizeof(bih);
            bih.biWidth = w;
            bih.biHeight = h;
            bih.biPlanes = 1;
            bih.biBitCount = 24;
            bih.biCompression = BI_RGB;

            int stride = ((w * 3 + 3) & ~3);
            std::vector<uint8_t> out_pixels(static_cast<size_t>(stride) * h);
            const auto* src = static_cast<const uint8_t*>(dib_bits);
            for (int y = 0; y < h; ++y) {
                const uint8_t* srow = src + static_cast<size_t>(h - 1 - y) * w * 4;
                uint8_t* drow = out_pixels.data() + static_cast<size_t>(y) * stride;
                for (int x = 0; x < w; ++x) {
                    drow[x * 3 + 0] = srow[x * 4 + 0];
                    drow[x * 3 + 1] = srow[x * 4 + 1];
                    drow[x * 3 + 2] = srow[x * 4 + 2];
                }
            }

            BITMAPFILEHEADER bfh{};
            bfh.bfType = 0x4D42;
            bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
            bfh.bfSize = bfh.bfOffBits + static_cast<DWORD>(out_pixels.size());

            std::ofstream ofs(path, std::ios::binary);
            if (ofs) {
                ofs.write(reinterpret_cast<const char*>(&bfh), sizeof(bfh));
                ofs.write(reinterpret_cast<const char*>(&bih), sizeof(bih));
                ofs.write(reinterpret_cast<const char*>(out_pixels.data()), static_cast<std::streamsize>(out_pixels.size()));
                ok = true;
            }
        }
    }

    SelectObject(hdc_mem, old);
    DeleteObject(hbm);
    DeleteDC(hdc_mem);
    return ok;
}

} // namespace discord

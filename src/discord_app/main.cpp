// Native C++ Discord Desktop Client (Discord.exe)
// Full 1-to-1 Win32 + Direct2D + DirectWrite + WIC + WinHTTP REST/Gateway v10 + WASAPI
// + DPAPI encrypted sessions + real Discord assets, icons, 64-frame splash animation & WAV sound cues.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <sapi.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <ctime>
#include <cwctype>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include "debug.hpp"
#include "discord_api.hpp"
#include "discord_gateway.hpp"
#include "image_cache.hpp"
#include "models.hpp"
#include "remote_auth.hpp"
#include "ui_renderer.hpp"
#include "voice_engine.hpp"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace discord {

constexpr UINT WM_APP_REDRAW = WM_APP + 1;
constexpr UINT WM_APP_TRAY = WM_APP + 2;
constexpr UINT_PTR kAnimTimerId = 1;
constexpr UINT_PTR kCaretTimerId = 2;
constexpr UINT kTrayCmdOpen = 2001;
constexpr UINT kTrayCmdMute = 2002;
constexpr UINT kTrayCmdDeaf = 2003;
constexpr UINT kTrayCmdQuit = 2004;

static const char* kDiscordSplashQuotes[] = {
    "Upsorbing the Contents",
    "Additive Parsing the Load",
    "Commence Monosaturated Goodening",
    "Kick Off the Multi-Core Widening",
    "Bastening the Game Turkey",
    "Abstracting the Rummage Disc",
    "Undecerealenizing the Process",
    "Postrefragmenting the Widget Layer",
    "Satisfying the Constraints",
    "Optimizing the People",
    "Proclaigerizing the Network",
};

class DiscordApp {
public:
    DiscordApp()
        : gateway_(state_, [this]() {
              RequestRedraw();
          }),
          voice_rpc_(state_, [this]() { RequestRedraw(); }),
          remote_auth_(
              state_,
              [this]() { RequestRedraw(); },
              [this](const std::string& token) {
                  {
                      std::lock_guard<std::mutex> lock(state_.mutex);
                      state_.show_login_modal = false;
                      state_.qr_status = "Logged in via QR!";
                  }
                  StartTokenSession(token, false);
              }) {
        std::srand(static_cast<unsigned>(std::time(nullptr)));
        state_.PopulateDefaultWorkspace();
        state_.splash_quote = kDiscordSplashQuotes[std::rand() % (sizeof(kDiscordSplashQuotes) / sizeof(kDiscordSplashQuotes[0]))];
    }

    ~DiscordApp() {
        RemoveTrayIcon();
        remote_auth_.Stop();
        gateway_.Stop();
        voice_rpc_.Stop();
    }

    bool Create(HINSTANCE hInst, int nCmdShow, const std::wstring& start_screen) {
        hinst_ = hInst;

        // Locate assets folder next to Discord.exe
        wchar_t exe_path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
        std::filesystem::path assets_dir = std::filesystem::path(exe_path).parent_path() / L"assets";
        images_.Initialize([this]() { RequestRedraw(); });
        images_.SetAssetsDir(assets_dir.wstring());
        voice_rpc_.SetSoundsDir((assets_dir / L"sounds").wstring());

        HICON app_icon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
        if (!app_icon) {
            app_icon = static_cast<HICON>(LoadImageW(nullptr, (assets_dir / L"app.ico").c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
        }

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wc.lpfnWndProc = &DiscordApp::WndProc;
        wc.hInstance = hInst;
        wc.hIcon = app_icon;
        wc.hIconSm = app_icon;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"DiscordNativeCppWindow";
        RegisterClassExW(&wc);

        int w = 1280, h = 800;
        int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
        int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

        hwnd_ = CreateWindowExW(
            0,
            wc.lpszClassName,
            L"Discord",
            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
            sx, sy, w, h,
            nullptr, nullptr, hInst, this);
        if (!hwnd_) return false;

        if (!renderer_.Initialize(hwnd_, &images_)) return false;
        voice_rpc_.Start();
        AddTrayIcon(app_icon);

        // Configure initial screen
        persist_local_settings_ = start_screen.empty();
        if (persist_local_settings_) {
            int saved_theme = static_cast<int>(state_.theme);
            if (state_.settings.LoadFromDisk(saved_theme)) {
                if (saved_theme >= 0 && saved_theme <= 3) state_.theme = static_cast<ThemeMode>(saved_theme);
            }
            state_.customization.LoadFromDisk();
            ApplyWindowCaptureAffinity();
        }
        if (start_screen == L"login") {
            state_.show_login_modal = true;
            state_.login_field_focus = 1;
        } else if (start_screen == L"splash") {
            state_.show_splash = true;
            state_.splash_frame = 18;
            state_.splash_progress = 0.62f;
        } else if (start_screen == L"friends") {
            state_.in_dms = true;
            state_.show_friends_view = true;
        } else if (start_screen == L"customization") {
            state_.in_dms = true;
            state_.show_friends_view = true;
            state_.dm_nav_section = 6;
            state_.customization.sub_tab = 0;
            state_.customization.equipped_decoration_id = "dec_raccoon";
            state_.customization.equipped_effect_id = "fx_starfall";
            state_.anim_time = 1.25f;
        } else if (start_screen == L"customization-create") {
            state_.in_dms = true;
            state_.show_friends_view = true;
            state_.dm_nav_section = 6;
            state_.customization.sub_tab = 2;
            state_.customization.draft_name = "Cyber Dragon Halo";
            state_.customization.draft_style = static_cast<int>(DecorationStyle::OrbitalHalo);
            state_.customization.draft_anim = static_cast<int>(DecorationAnim::Orbit);
            state_.customization.draft_color1_idx = 1;
            state_.customization.draft_color2_idx = 6;
            state_.anim_time = 1.25f;
        } else if (start_screen == L"settings") {
            state_.show_settings_modal = true;
            state_.settings_tab = static_cast<int>(SettingsTabId::Account);
        } else if (start_screen == L"settings-appearance") {
            state_.show_settings_modal = true;
            state_.settings_tab = static_cast<int>(SettingsTabId::Appearance);
        } else if (start_screen == L"settings-voice") {
            state_.show_settings_modal = true;
            state_.settings_tab = static_cast<int>(SettingsTabId::VoiceVideo);
        } else if (start_screen == L"settings-system") {
            state_.show_settings_modal = true;
            state_.settings_tab = static_cast<int>(SettingsTabId::System);
        } else if (start_screen == L"dm") {
            state_.in_dms = true;
            state_.show_friends_view = false;
            state_.active_channel_id = "dm_2";
        } else if (start_screen == L"main") {
            state_.show_login_modal = false;
            state_.show_splash = false;
        } else if (start_screen == L"main-nomembers") {
            state_.show_login_modal = false;
            state_.show_splash = false;
            state_.theme = ThemeMode::Midnight;
            for (auto& g : state_.guilds) g.members.clear();
        } else if (start_screen == L"main-msgmenu") {
            state_.show_login_modal = false;
            state_.show_splash = false;
            state_.theme = ThemeMode::Midnight;
            if (!state_.guilds.empty()) {
                state_.guilds[0].members.clear();
                state_.guilds[0].premium_subscription_count = 18;
                state_.guilds[0].premium_tier = 2;
                for (auto& ch : state_.guilds[0].channels) {
                    if (ch.id == "ch_general") ch.can_send = false;
                }
                Message boost_m;
                boost_m.id = "m_boost_demo";
                boost_m.channel_id = "ch_general";
                boost_m.author_id = "u_2";
                boost_m.author_name = "Alex Chen";
                boost_m.type = 8;
                boost_m.content = "Alex Chen just boosted the server 2 times!";
                boost_m.timestamp = "Today at 5:10 PM";
                boost_m.date_label = "December 24, 2026";
                state_.messages["ch_general"].push_back(boost_m);

                Message mention_m;
                mention_m.id = "m_mention_demo";
                mention_m.channel_id = "ch_general";
                mention_m.author_id = "u_3";
                mention_m.author_name = "Maya Lin";
                mention_m.author_color = 0x57F287;
                mention_m.avatar_color = 0xEB459E;
                mention_m.content = "\x1E@Alex Chen\x1F and \x1E@NativeUser\x1F thanks for the boosts! Select any text here to copy.";
                mention_m.timestamp = "Today at 5:12 PM";
                state_.messages["ch_general"].push_back(mention_m);

                state_.msg_sel_active = true;
                state_.msg_sel_block_key = "m_mention_demo:body";
                state_.msg_sel_text = L"@Alex Chen and @NativeUser thanks for the boosts! Select any text here to copy.";
                state_.msg_sel_anchor = 50;
                state_.msg_sel_caret = 78;

                state_.msg_menu_id = "m_mention_demo";
                state_.msg_menu_x = 1230.0f;
                state_.msg_menu_y = 320.0f;
            }
        } else {
            // Interactive launch: check saved DPAPI session token -> splash + auto-login, else full Login screen!
            std::string saved = DiscordApiClient::LoadSessionToken();
            if (!saved.empty()) {
                state_.show_splash = true;
                state_.splash_progress = 0.25f;
                StartTokenSession(saved, true);
            } else {
                state_.show_login_modal = true;
                state_.login_field_focus = 1;
            }
        }

        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr); // ~60fps smooth UI animations
        SetTimer(hwnd_, kCaretTimerId, 530, nullptr);
        return true;
    }

    int Run(const std::wstring& screenshot_path) {
        if (!screenshot_path.empty()) {
            MSG msg{};
            for (int i = 0; i < 4; ++i) {
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                renderer_.Render(state_, -1.0f, -1.0f, true);
                Sleep(30);
            }
            bool ok = renderer_.SaveWindowBmp(state_, screenshot_path);
            DestroyWindow(hwnd_);
            return ok ? 0 : 1;
        }

        // Start real Discord Remote Auth v2 WebSocket automatically whenever interactive launch lands on Login
        {
            bool need_qr = false;
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                need_qr = state_.show_login_modal;
            }
            if (need_qr) remote_auth_.Start();
        }

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    void AddTrayIcon(HICON icon) {
        tray_.cbSize = sizeof(tray_);
        tray_.hWnd = hwnd_;
        tray_.uID = 1;
        tray_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        tray_.uCallbackMessage = WM_APP_TRAY;
        tray_.hIcon = icon ? icon : LoadIcon(nullptr, IDI_APPLICATION);
        wcscpy_s(tray_.szTip, L"Discord (Native C++)");
        Shell_NotifyIconW(NIM_ADD, &tray_);
        tray_added_ = true;
    }

    void RemoveTrayIcon() {
        if (tray_added_) {
            Shell_NotifyIconW(NIM_DELETE, &tray_);
            tray_added_ = false;
        }
    }

    void RequestRedraw() {
        if (hwnd_) PostMessageW(hwnd_, WM_APP_REDRAW, 0, 0);
    }

    void ApplyWindowCaptureAffinity() {
        if (!hwnd_) return;
        constexpr DWORD kExcludeFromCapture = 0x00000011; // WDA_EXCLUDEFROMCAPTURE
        SetWindowDisplayAffinity(hwnd_, state_.settings.streamer_hide_capture ? kExcludeFromCapture : WDA_NONE);
    }

    void PersistSettingsIfInteractive() {
        if (persist_local_settings_) {
            state_.settings.SaveToDisk(static_cast<int>(state_.theme));
        }
    }

    void LoadLiveSettingsDataAsync() {
        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            if (!state_.live_connected || state_.settings_data_loaded || state_.settings_data_loading) return;
            state_.settings_data_loading = true;
        }
        RequestRedraw();
        std::thread([this]() {
            std::vector<AuthSession> sessions;
            std::vector<UserConnection> conns;
            std::vector<AuthorizedApp> apps;
            std::vector<BillingSubscription> subs;
            std::vector<PaymentSource> pays;
            std::vector<BoostSlot> boosts;
            api_.FetchAuthSessions(sessions);
            api_.FetchConnections(conns);
            api_.FetchAuthorizedApps(apps);
            api_.FetchBillingSubscriptions(subs);
            api_.FetchPaymentSources(pays);
            api_.FetchBoostSlots(boosts);
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.auth_sessions = std::move(sessions);
                state_.user_connections = std::move(conns);
                state_.authorized_apps = std::move(apps);
                state_.billing_subscriptions = std::move(subs);
                state_.payment_sources = std::move(pays);
                state_.boost_slots = std::move(boosts);
                state_.settings_data_loaded = true;
                state_.settings_data_loading = false;
            }
            RequestRedraw();
        }).detach();
    }

    static std::string GetClipboardUtf8(HWND hwnd) {
        std::string out;
        if (!OpenClipboard(hwnd)) return out;
        HANDLE hData = GetClipboardData(CF_UNICODETEXT);
        if (hData) {
            const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(hData));
            if (w) {
                int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
                if (len > 1) {
                    out.resize(len - 1);
                    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), len, nullptr, nullptr);
                }
                GlobalUnlock(hData);
            }
        }
        CloseClipboard();
        return out;
    }

    static void SetClipboardWide(HWND hwnd, const std::wstring& w) {
        if (w.empty() || !OpenClipboard(hwnd)) return;
        EmptyClipboard();
        size_t bytes = (w.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* dst = GlobalLock(hMem);
            if (dst) {
                memcpy(dst, w.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            } else {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
    }

    static std::wstring Utf8ToWideLocal(const std::string& s) {
        if (s.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        if (len <= 0) return {};
        std::wstring out(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
        return out;
    }

    static void SetClipboardUtf8(HWND hwnd, const std::string& utf8) {
        SetClipboardWide(hwnd, Utf8ToWideLocal(utf8));
    }

    static void SpeakTextNativeAsync(const std::wstring& text) {
        if (text.empty()) return;
        std::thread([text]() {
            if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return;
            ISpVoice* voice = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&voice))) && voice) {
                voice->Speak(text.c_str(), SPF_DEFAULT, nullptr);
                voice->Release();
            }
            CoUninitialize();
        }).detach();
    }

    void ShowToastLocked(const std::string& msg) {
        state_.toast_text = msg;
        state_.toast_timer = 2.4f;
    }

    bool HandleMessageMenuActionLocked(const HitRegion& hit, std::wstring& out_speak_text) {
        auto findMsg = [&](const std::string& mid) -> const Message* {
            auto it = state_.messages.find(state_.active_channel_id);
            if (it == state_.messages.end()) return nullptr;
            for (const auto& m : it->second) if (m.id == mid) return &m;
            return nullptr;
        };
        auto extractCopyable = [](const Message& m) -> std::string {
            std::string txt = StripMessageSentinels(m.content);
            if (txt.empty() && !m.embeds.empty()) {
                const auto& e = m.embeds[0];
                if (!e.title.empty()) txt += e.title;
                if (!e.description.empty()) {
                    if (!txt.empty()) txt += "\n";
                    txt += StripMessageSentinels(e.description);
                }
            }
            return txt;
        };

        if (hit.action == "open_msg_menu") {
            if (state_.msg_menu_id == hit.param1) {
                state_.msg_menu_id.clear();
                state_.msg_menu_submenu = 0;
            } else {
                state_.msg_menu_id = hit.param1;
                state_.msg_menu_x = mouse_x_;
                state_.msg_menu_y = mouse_y_ + 8.0f;
                state_.msg_menu_submenu = 0;
            }
            return true;
        }
        if (hit.action == "close_msg_menu") {
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_menu_sub") {
            int sub = std::atoi(hit.param1.c_str());
            state_.msg_menu_submenu = (state_.msg_menu_submenu == sub) ? 0 : sub;
            return true;
        }
        if (hit.action == "msg_copy_sel") {
            if (state_.msg_sel_active && !state_.msg_sel_text.empty()) {
                uint32_t len = static_cast<uint32_t>(state_.msg_sel_text.size());
                uint32_t lo = (std::min)(len, (std::min)(state_.msg_sel_anchor, state_.msg_sel_caret));
                uint32_t hi = (std::min)(len, (std::max)(state_.msg_sel_anchor, state_.msg_sel_caret));
                if (lo < hi) {
                    SetClipboardWide(hwnd_, state_.msg_sel_text.substr(lo, hi - lo));
                    ShowToastLocked("Copied selected text");
                }
            }
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_copy_text") {
            if (const Message* m = findMsg(hit.param1)) {
                std::string txt = extractCopyable(*m);
                if (!txt.empty()) {
                    SetClipboardUtf8(hwnd_, txt);
                    ShowToastLocked("Copied text to clipboard");
                } else {
                    ShowToastLocked("Message has no text to copy");
                }
            }
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_copy_link") {
            std::string guild_part = state_.in_dms ? "@me" : (state_.active_guild_id.empty() ? "@me" : state_.active_guild_id);
            std::string link = "https://discord.com/channels/" + guild_part + "/" + state_.active_channel_id + "/" + hit.param1;
            SetClipboardUtf8(hwnd_, link);
            ShowToastLocked("Copied message link");
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_copy_id") {
            SetClipboardUtf8(hwnd_, hit.param1);
            ShowToastLocked("Copied message ID");
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_bookmark") {
            if (state_.bookmarked_msg_ids.count(hit.param1)) {
                state_.bookmarked_msg_ids.erase(hit.param1);
                ShowToastLocked("Removed message bookmark");
            } else {
                state_.bookmarked_msg_ids.insert(hit.param1);
                ShowToastLocked("Bookmarked message");
            }
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_reminder_set") {
            ShowToastLocked("Reminder set (" + hit.param1 + ")");
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_mark_unread") {
            for (auto& g : state_.guilds) {
                if (g.id == state_.active_guild_id) {
                    for (auto& c : g.channels) {
                        if (c.id == state_.active_channel_id) {
                            c.has_unread = true;
                            if (c.unread_count == 0) c.unread_count = 1;
                            g.unread = true;
                            break;
                        }
                    }
                    break;
                }
            }
            ShowToastLocked("Marked channel as unread");
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_forward") {
            if (const Message* m = findMsg(hit.param1)) {
                std::string txt = extractCopyable(*m);
                if (!txt.empty()) SetClipboardUtf8(hwnd_, txt);
                ShowToastLocked("Copied message for forwarding");
            }
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_speak") {
            if (const Message* m = findMsg(hit.param1)) {
                std::string txt = extractCopyable(*m);
                if (!txt.empty()) {
                    out_speak_text = Utf8ToWideLocal(m->author_name + " said: " + txt);
                    ShowToastLocked("Speaking message...");
                }
            }
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        if (hit.action == "msg_report") {
            ShowToastLocked("Report message stays local in safe mode");
            state_.msg_menu_id.clear();
            state_.msg_menu_submenu = 0;
            return true;
        }
        return false;
    }

    void SendCurrentMessage() {
        std::string text, channel_id, reply_id, reply_author, reply_preview;
        bool live = false;
        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            if (state_.composer_text.empty()) return;
            if (!state_.in_dms) {
                for (const auto& g : state_.guilds) {
                    if (g.id == state_.active_guild_id) {
                        for (const auto& c : g.channels) {
                            if (c.id == state_.active_channel_id && !c.can_send) return;
                        }
                        break;
                    }
                }
            }
            text = state_.composer_text;
            state_.composer_text.clear();
            channel_id = state_.active_channel_id;
            reply_id = state_.reply_to_message_id;
            reply_author = state_.reply_to_author;
            reply_preview = state_.reply_to_preview;
            state_.reply_to_message_id.clear();
            state_.reply_to_author.clear();
            state_.reply_to_preview.clear();
            state_.show_emoji_picker = false;
            live = state_.live_connected;

            if (!live) {
                Message local_msg;
                local_msg.id = "local_" + std::to_string(++local_msg_seq_);
                local_msg.channel_id = channel_id;
                local_msg.author_id = state_.me.id;
                local_msg.author_name = state_.me.display_name;
                local_msg.author_avatar_hash = state_.me.avatar_hash;
                local_msg.author_color = state_.me.role_color;
                local_msg.avatar_color = state_.me.avatar_color;
                local_msg.content = text;
                local_msg.timestamp = FormatCurrentTimestamp();
                local_msg.reply_author = reply_author;
                local_msg.reply_preview = reply_preview;
                state_.messages[channel_id].push_back(std::move(local_msg));
                state_.chat_scroll_offset = 0.0f;
            }
        }

        if (live) {
            std::thread([this, channel_id, text, reply_id]() {
                Message sent;
                if (api_.SendMessage(channel_id, text, reply_id, sent)) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    auto& list = state_.messages[channel_id];
                    bool dup = false;
                    for (const auto& m : list) if (m.id == sent.id) dup = true;
                    if (!dup) list.push_back(std::move(sent));
                    state_.chat_scroll_offset = 0.0f;
                    RequestRedraw();
                }
            }).detach();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void StartTokenSession(const std::string& token, bool from_saved) {
        if (token.empty()) {
            std::lock_guard<std::mutex> lock(state_.mutex);
            state_.login_status = "Please enter a valid Discord token.";
            state_.login_busy = false;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            state_.login_busy = true;
            state_.show_splash = true;
            state_.splash_progress = 0.30f;
        }
        InvalidateRect(hwnd_, nullptr, FALSE);

        std::thread([this, token, from_saved]() {
            api_.SetToken(token);
            User u;
            std::string err;
            if (!api_.FetchCurrentUser(u, err)) {
                if (from_saved) DiscordApiClient::ClearSessionToken();
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.show_splash = false;
                state_.show_login_modal = true;
                state_.login_busy = false;
                state_.login_status = "Sign-in failed: " + err;
                RequestRedraw();
                return;
            }

            DiscordApiClient::SaveSessionToken(token);
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.splash_progress = 0.55f;
            }
            RequestRedraw();

            std::vector<Guild> guilds;
            api_.FetchGuilds(guilds);
            PreloadedSettingsData proto_settings;
            api_.FetchUserSettingsProto(proto_settings);
            std::vector<GuildFolder> folders;
            if (proto_settings.valid) {
                ApplyGuildOrderAndFolders(guilds, folders, proto_settings);
                if (!proto_settings.status.empty()) {
                    u.status = ParsePresenceStatusString(proto_settings.status);
                }
                if (!proto_settings.custom_status.empty()) {
                    u.custom_status = proto_settings.custom_status;
                }
            }
            std::vector<Channel> dms;
            api_.FetchDmChannels(dms);
            std::vector<User> friends;
            std::vector<AppState::FriendRequest> pending;
            api_.FetchRelationships(friends, &pending);

            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.splash_progress = 0.80f;
            }
            RequestRedraw();

            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.auth_token = token;
                state_.me = u;
                if (proto_settings.valid) {
                    ApplyPreloadedSettingsToState(state_, proto_settings);
                }
                state_.settings_data_loaded = false;
                state_.settings_data_loading = false;
                state_.in_dms = true;
                state_.show_friends_view = true;
                state_.dm_nav_section = 0;
                if (!guilds.empty()) {
                    state_.guilds = std::move(guilds);
                    state_.guild_folders = std::move(folders);
                    state_.active_guild_id = state_.guilds[0].id;
                }
                if (!dms.empty()) state_.dm_channels = std::move(dms);
                if (!friends.empty()) {
                    state_.friends = std::move(friends);
                    state_.SortFriendsAlphabetically();
                }
                state_.pending_friends = std::move(pending);
                state_.live_connected = true;
                state_.show_splash = false;
                state_.show_login_modal = false;
                state_.login_busy = false;
                state_.login_status.clear();
                state_.splash_progress = 1.0f;
            }
            gateway_.Start(token);
            RequestRedraw();
        }).detach();
    }

    void SubmitLoginForm() {
        int mode = 0;
        std::string email, pass, tok, ticket, mfa_code;
        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            if (state_.login_busy) return;
            mode = state_.login_mode;
            email = state_.login_email;
            pass = state_.login_password;
            tok = state_.login_input_token;
            ticket = state_.login_mfa_ticket;
            mfa_code = state_.login_mfa_code;
        }

        if (mode == 1) {
            StartTokenSession(tok, false);
            return;
        }

        if (mode == 0) {
            if (email.empty() || pass.empty()) {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.login_status = "Please enter both email and password.";
                InvalidateRect(hwnd_, nullptr, FALSE);
                return;
            }
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.login_busy = true;
                state_.login_status = "Signing in to discord.com...";
            }
            InvalidateRect(hwnd_, nullptr, FALSE);

            std::thread([this, email, pass]() {
                auto res = api_.LoginWithCredentials(email, pass);
                if (res.result == LoginResult::Success) {
                    StartTokenSession(res.token, false);
                } else if (res.result == LoginResult::RequiresMfa) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.login_busy = false;
                    state_.login_mode = 2;
                    state_.login_mfa_ticket = res.mfa_ticket;
                    state_.login_mfa_code.clear();
                    state_.login_status = res.error;
                    RequestRedraw();
                } else {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.login_busy = false;
                    state_.login_status = res.error;
                    RequestRedraw();
                }
            }).detach();
        } else if (mode == 2) {
            if (mfa_code.empty()) return;
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.login_busy = true;
                state_.login_status = "Verifying 2FA code...";
            }
            InvalidateRect(hwnd_, nullptr, FALSE);

            std::thread([this, ticket, mfa_code]() {
                auto res = api_.SubmitTotpCode(ticket, mfa_code);
                if (res.result == LoginResult::Success) {
                    StartTokenSession(res.token, false);
                } else {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.login_busy = false;
                    state_.login_status = res.error;
                    RequestRedraw();
                }
            }).detach();
        }
    }

    bool HandleCustomizationActionLocked(const HitRegion& hit, bool& do_persist_customization) {
        if (hit.action == "cust_tab") {
            state_.customization.sub_tab = std::atoi(hit.param1.c_str());
            state_.customization.scroll_offset = 0.0f;
            state_.customization.search_focused = false;
            state_.customization.creator_focus = 0;
            state_.customization.status_banner.clear();
            return true;
        }
        if (hit.action == "cust_clear_all") {
            state_.customization.equipped_decoration_id.clear();
            state_.customization.equipped_effect_id.clear();
            state_.customization.status_banner = "Cleared equipped avatar decoration & profile effect.";
            do_persist_customization = true;
            return true;
        }
        if (hit.action == "cust_focus_search") {
            state_.customization.search_focused = true;
            state_.customization.creator_focus = 0;
            state_.friends_search_focused = false;
            state_.search_focused = false;
            state_.composer_cursor = state_.text_sel_anchor = state_.customization.search_query.size();
            return true;
        }
        if (hit.action == "cust_clear_search") {
            state_.customization.search_query.clear();
            state_.customization.scroll_offset = 0.0f;
            return true;
        }
        if (hit.action == "cust_equip_dec") {
            if (state_.customization.equipped_decoration_id == hit.param1) {
                state_.customization.equipped_decoration_id.clear();
                state_.customization.status_banner = "Unequipped avatar decoration.";
            } else {
                state_.customization.equipped_decoration_id = hit.param1;
                if (const auto* d = state_.customization.FindDecoration(hit.param1)) {
                    state_.customization.status_banner = "Equipped \"" + d->name + "\" locally across your client!";
                }
            }
            do_persist_customization = true;
            return true;
        }
        if (hit.action == "cust_delete_dec") {
            state_.customization.DeleteCustomDecoration(hit.param1, persist_local_settings_);
            return true;
        }
        if (hit.action == "cust_equip_fx") {
            if (state_.customization.equipped_effect_id == hit.param1) {
                state_.customization.equipped_effect_id.clear();
                state_.customization.status_banner = "Unequipped profile effect.";
            } else {
                state_.customization.equipped_effect_id = hit.param1;
                if (const auto* fx = state_.customization.FindEffect(hit.param1)) {
                    state_.customization.status_banner = "Equipped profile effect \"" + fx->name + "\"!";
                }
            }
            do_persist_customization = true;
            return true;
        }
        if (hit.action == "cust_creator_focus") {
            state_.customization.creator_focus = std::atoi(hit.param1.c_str());
            state_.customization.search_focused = false;
            state_.friends_search_focused = false;
            state_.search_focused = false;
            size_t len = (state_.customization.creator_focus == 2) ? state_.customization.draft_png_path.size() : state_.customization.draft_name.size();
            state_.composer_cursor = state_.text_sel_anchor = len;
            return true;
        }
        if (hit.action == "cust_draft_style") { state_.customization.draft_style = std::atoi(hit.param1.c_str()); return true; }
        if (hit.action == "cust_draft_anim")  { state_.customization.draft_anim = std::atoi(hit.param1.c_str()); return true; }
        if (hit.action == "cust_draft_c1")    { state_.customization.draft_color1_idx = std::atoi(hit.param1.c_str()); return true; }
        if (hit.action == "cust_draft_c2")    { state_.customization.draft_color2_idx = std::atoi(hit.param1.c_str()); return true; }
        if (hit.action == "cust_draft_speed") { state_.customization.draft_speed = static_cast<float>(std::atof(hit.param1.c_str())); return true; }
        if (hit.action == "cust_create_save") {
            state_.customization.CreateCustomDecoration(persist_local_settings_);
            state_.customization.sub_tab = 0;
            state_.customization.scroll_offset = 0.0f;
            state_.customization.creator_focus = 0;
            return true;
        }
        return false;
    }

    void HandleAction(const HitRegion& hit) {
        if (hit.action == "win_close") { DestroyWindow(hwnd_); return; }
        if (hit.action == "win_min") { ShowWindow(hwnd_, SW_MINIMIZE); return; }
        if (hit.action == "win_max") {
            WINDOWPLACEMENT wp{sizeof(wp)};
            GetWindowPlacement(hwnd_, &wp);
            ShowWindow(hwnd_, wp.showCmd == SW_MAXIMIZE ? SW_RESTORE : SW_MAXIMIZE);
            return;
        }
        if (hit.action == "send_message") { SendCurrentMessage(); return; }
        if (hit.action == "submit_login") { SubmitLoginForm(); return; }
        if (hit.action == "open_url") {
            debug::Log("UI", "Opening URL: " + hit.param1);
            ShellExecuteA(nullptr, "open", hit.param1.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        debug::Log("UI", "Action: " + hit.action + " p1=" + hit.param1);

        std::string fetch_guild_id, fetch_channel_id;
        std::string sub_members_guild_id, sub_members_channel_id;
        std::string join_voice_g, join_voice_c, join_voice_name;
        std::string del_channel_id, del_msg_id;
        bool do_leave_voice = false;
        bool do_logout = false;
        bool do_load_live_settings = false;
        bool do_persist_settings = false;
        bool do_persist_customization = false;
        bool do_apply_capture_affinity = false;
        std::wstring sound_to_play;
        std::wstring speak_text;

        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            if (HandleMessageMenuActionLocked(hit, speak_text)) {
                // Handled by message context menu
            } else if (HandleCustomizationActionLocked(hit, do_persist_customization)) {
                // Handled by Customization Studio
            } else if (hit.action == "select_dm_home") {
                state_.in_dms = true;
                state_.show_friends_view = true;
                state_.dm_nav_section = 0;
            } else if (hit.action == "dm_nav") {
                state_.in_dms = true;
                state_.show_friends_view = true;
                state_.dm_nav_section = std::atoi(hit.param1.c_str());
                state_.customization.search_focused = false;
                state_.customization.creator_focus = 0;
            } else if (hit.action == "msg_requests_tab") {
                state_.msg_requests_tab = std::atoi(hit.param1.c_str());
            } else if (hit.action == "accept_msg_request" || hit.action == "report_msg_request") {
                for (auto it = state_.message_requests.begin(); it != state_.message_requests.end(); ++it) {
                    if (it->user.id == hit.param1) { state_.message_requests.erase(it); break; }
                }
            } else if (hit.action == "toggle_reveal_email") {
                state_.reveal_email = !state_.reveal_email;
            } else if (hit.action == "toggle_reveal_phone") {
                state_.reveal_phone = !state_.reveal_phone;
            } else if (hit.action == "show_friends") {
                state_.in_dms = true;
                state_.show_friends_view = true;
            } else if (hit.action == "friends_tab") {
                state_.friends_tab = std::atoi(hit.param1.c_str());
                state_.friends_scroll_offset = 0.0f;
                state_.friends_search.clear();
                state_.friends_search_focused = false;
                state_.friends_search_select_all = false;
                state_.friends_menu_user_id.clear();
                state_.add_friend_status.clear();
            } else if (hit.action == "focus_friends_search") {
                state_.friends_search_focused = true;
                state_.search_focused = false;
                state_.friends_menu_user_id.clear();
            } else if (hit.action == "clear_friends_search") {
                state_.friends_search.clear();
                state_.friends_search_select_all = false;
            } else if (hit.action == "friend_more") {
                state_.friends_menu_user_id = (state_.friends_menu_user_id == hit.param1) ? "" : hit.param1;
                state_.friends_menu_x = mouse_x_;
                state_.friends_menu_y = mouse_y_;
            } else if (hit.action == "close_friend_menu") {
                state_.friends_menu_user_id.clear();
            } else if (hit.action == "remove_friend") {
                for (auto it = state_.friends.begin(); it != state_.friends.end(); ++it) {
                    if (it->id == hit.param1) { state_.friends.erase(it); break; }
                }
                state_.friends_menu_user_id.clear();
            } else if (hit.action == "add_friend_focus") {
                state_.add_friend_focus = std::atoi(hit.param1.c_str());
                state_.friends_search_focused = false;
            } else if (hit.action == "send_friend_request") {
                if (!state_.add_friend_username.empty()) {
                    User u;
                    u.id = "u_req_" + state_.add_friend_username;
                    u.username = state_.add_friend_username;
                    u.display_name = state_.add_friend_username;
                    u.avatar_color = ColorFromId(u.id);
                    u.status = PresenceStatus::Offline;
                    state_.pending_friends.push_back({u, false});
                    state_.add_friend_status = "Success! Mock friend request sent to " + state_.add_friend_username + ".";
                    state_.add_friend_username.clear();
                    state_.add_friend_note.clear();
                }
            } else if (hit.action == "accept_friend") {
                for (auto it = state_.pending_friends.begin(); it != state_.pending_friends.end(); ++it) {
                    if (it->user.id == hit.param1) {
                        state_.friends.push_back(it->user);
                        state_.pending_friends.erase(it);
                        break;
                    }
                }
            } else if (hit.action == "reject_friend") {
                for (auto it = state_.pending_friends.begin(); it != state_.pending_friends.end(); ++it) {
                    if (it->user.id == hit.param1) {
                        state_.pending_friends.erase(it);
                        break;
                    }
                }
            } else if (hit.action == "message_friend") {
                state_.in_dms = true;
                state_.show_friends_view = false;
                state_.show_quick_switcher = false;
                for (const auto& dm : state_.dm_channels) {
                    if (dm.name == hit.param2 || dm.recipient_id == hit.param1) {
                        state_.SwitchActiveChannel(dm.id);
                        break;
                    }
                }
            } else if (hit.action == "toggle_guild_folder") {
                for (auto& f : state_.guild_folders) {
                    if (f.is_folder && f.id == hit.param1) {
                        f.collapsed = !f.collapsed;
                        break;
                    }
                }
            } else if (hit.action == "select_guild") {
                state_.in_dms = false;
                state_.show_friends_view = false;
                state_.active_guild_id = hit.param1;
                state_.channel_scroll_offset = 0.0f;
                state_.member_scroll_offset = 0.0f;
                for (auto& g : state_.guilds) {
                    if (g.id == hit.param1) {
                        if (g.channels.empty() && state_.live_connected) {
                            fetch_guild_id = g.id;
                        } else {
                            for (const auto& c : g.channels) {
                                if (c.IsTextLike()) {
                                    state_.SwitchActiveChannel(c.id);
                                    if (state_.live_connected) {
                                        fetch_channel_id = c.id;
                                        sub_members_guild_id = g.id;
                                        sub_members_channel_id = c.id;
                                    }
                                    break;
                                }
                            }
                        }
                        break;
                    }
                }
            } else if (hit.action == "select_channel") {
                state_.show_friends_view = false;
                state_.show_quick_switcher = false;
                bool is_dm_ch = false;
                for (const auto& dm : state_.dm_channels) {
                    if (dm.id == hit.param1) { is_dm_ch = true; break; }
                }
                state_.in_dms = is_dm_ch;
                state_.SwitchActiveChannel(hit.param1);
                state_.chat_scroll_offset = 0.0f;
                state_.member_scroll_offset = 0.0f;
                for (auto& g : state_.guilds) {
                    bool touched = false;
                    for (auto& c : g.channels) {
                        if (c.id == hit.param1) {
                            c.unread_count = 0;
                            c.mention_count = 0;
                            c.has_unread = false;
                            touched = true;
                        }
                    }
                    if (touched) {
                        int tm = 0;
                        bool any_u = false;
                        for (const auto& c : g.channels) {
                            tm += c.mention_count;
                            if (!c.muted && c.has_unread) any_u = true;
                        }
                        g.mentions = tm;
                        g.unread = any_u;
                    }
                }
                if (state_.live_connected) {
                    fetch_channel_id = hit.param1;
                    if (!is_dm_ch && !state_.active_guild_id.empty()) {
                        sub_members_guild_id = state_.active_guild_id;
                        sub_members_channel_id = hit.param1;
                    }
                }
            } else if (hit.action == "jump_channel") {
                state_.in_dms = false;
                state_.show_friends_view = false;
                state_.active_guild_id = hit.param1;
                state_.SwitchActiveChannel(hit.param2);
                state_.member_scroll_offset = 0.0f;
                state_.show_quick_switcher = false;
                state_.quick_switcher_query.clear();
                if (state_.live_connected) {
                    fetch_channel_id = hit.param2;
                    sub_members_guild_id = hit.param1;
                    sub_members_channel_id = hit.param2;
                }
            } else if (hit.action == "toggle_category") {
                for (auto& g : state_.guilds) for (auto& c : g.channels) if (c.id == hit.param1) c.collapsed = !c.collapsed;
            } else if (hit.action == "join_voice") {
                join_voice_g = hit.param1;
                join_voice_c = hit.param2;
                for (const auto& g : state_.guilds) {
                    if (g.id == join_voice_g) for (const auto& c : g.channels) if (c.id == join_voice_c) join_voice_name = c.name;
                }
            } else if (hit.action == "leave_voice") {
                do_leave_voice = true;
            } else if (hit.action == "toggle_mute") {
                state_.self_mute = !state_.self_mute;
                sound_to_play = state_.self_mute ? L"mute" : L"unmute";
                if (state_.live_connected && !state_.voice_guild_id.empty()) {
                    gateway_.SendVoiceStateUpdate(state_.voice_guild_id, state_.voice_channel_id, state_.self_mute, state_.self_deaf);
                }
            } else if (hit.action == "toggle_deaf") {
                state_.self_deaf = !state_.self_deaf;
                if (state_.self_deaf) state_.self_mute = true;
                sound_to_play = state_.self_deaf ? L"deafen" : L"undeafen";
                if (state_.live_connected && !state_.voice_guild_id.empty()) {
                    gateway_.SendVoiceStateUpdate(state_.voice_guild_id, state_.voice_channel_id, state_.self_mute, state_.self_deaf);
                }
            } else if (hit.action == "toggle_profile_popover") {
                state_.show_profile_popover = !state_.show_profile_popover;
                if (!state_.show_profile_popover) state_.show_status_submenu = false;
            } else if (hit.action == "toggle_status_submenu") {
                state_.show_status_submenu = !state_.show_status_submenu;
            } else if (hit.action == "set_status") {
                int s = std::atoi(hit.param1.c_str());
                if (s == 0) state_.me.status = PresenceStatus::Online;
                else if (s == 1) state_.me.status = PresenceStatus::Idle;
                else if (s == 2) state_.me.status = PresenceStatus::Dnd;
                else state_.me.status = PresenceStatus::Offline;
                state_.show_status_submenu = false;
                state_.show_profile_popover = false;
            } else if (hit.action == "cycle_status") {
                state_.me.status = static_cast<PresenceStatus>((static_cast<int>(state_.me.status) + 1) % 4);
                if (state_.live_connected) gateway_.SendPresenceUpdate(state_.me.status, state_.rpc_activity_name);
            } else if (hit.action == "toggle_members") {
                state_.show_member_list = !state_.show_member_list;
                if (state_.show_member_list && !state_.in_dms && state_.live_connected &&
                    !state_.active_guild_id.empty() && !state_.active_channel_id.empty()) {
                    sub_members_guild_id = state_.active_guild_id;
                    sub_members_channel_id = state_.active_channel_id;
                }
            } else if (hit.action == "toggle_pinned") {
                state_.show_pinned_panel = !state_.show_pinned_panel;
            } else if (hit.action == "toggle_emoji_picker") {
                state_.show_emoji_picker = !state_.show_emoji_picker;
            } else if (hit.action == "insert_emoji") {
                state_.composer_text += hit.param1;
                state_.show_emoji_picker = false;
            } else if (hit.action == "open_settings") {
                state_.show_settings_modal = true;
                state_.show_login_modal = false;
                state_.show_quick_switcher = false;
                state_.settings_open_dropdown.clear();
                state_.settings_subview.clear();
                state_.settings_status_toast.clear();
                state_.settings_gift_focused = false;
                do_load_live_settings = true;
            } else if (hit.action == "focus_settings_search") {
                state_.settings_search_focused = true;
                state_.settings_gift_focused = false;
                state_.friends_search_focused = false;
                state_.search_focused = false;
            } else if (hit.action == "focus_settings_gift") {
                state_.settings_gift_focused = true;
                state_.settings_search_focused = false;
            } else if (hit.action == "settings_redeem_gift") {
                if (state_.settings_gift_code.empty()) {
                    state_.settings_status_toast = "Enter a gift code before clicking Redeem.";
                } else {
                    state_.settings_status_toast = "Gift code \"" + state_.settings_gift_code + "\" checked locally (no live redemption in safe mode).";
                    state_.settings_gift_code.clear();
                }
            } else if (hit.action == "clear_settings_search") {
                state_.settings_search.clear();
            } else if (hit.action == "settings_subview") {
                state_.settings_subview = hit.param1;
                state_.settings_scroll_offset = 0.0f;
                state_.settings_open_dropdown.clear();
                if (hit.param1 == "devices") do_load_live_settings = true;
            } else if (hit.action == "settings_toast") {
                state_.settings_status_toast = hit.param1;
            } else if (hit.action == "settings_test_sound") {
                sound_to_play = L"message";
                state_.settings_status_toast = "Played native WASAPI notification sound cue.";
            } else if (hit.action == "settings_anchor" || hit.action == "settings_anchor_status") {
                int tgt_tab = (hit.action == "settings_anchor_status") ? static_cast<int>(SettingsTabId::Account) : std::atoi(hit.param1.c_str());
                std::string anc = (hit.action == "settings_anchor_status") ? "Account Status" : hit.param2;
                bool same_tab = (state_.settings_tab == tgt_tab && state_.settings_subview.empty());
                state_.settings_tab = tgt_tab;
                state_.settings_subview.clear();
                state_.settings_open_dropdown.clear();
                state_.settings_active_anchor = anc;
                state_.settings_account_highlight = (anc == "Account Status");
                if (same_tab) {
                    auto ait = state_.settings_anchor_offsets.find(anc);
                    if (ait != state_.settings_anchor_offsets.end()) {
                        state_.settings_scroll_offset = (std::min)(state_.settings_max_scroll, ait->second);
                    }
                } else {
                    state_.settings_scroll_offset = 0.0f;
                    pending_settings_anchor_ = anc;
                }
            } else if (hit.action == "settings_tab") {
                state_.settings_tab = std::atoi(hit.param1.c_str());
                state_.settings_scroll_offset = 0.0f;
                state_.settings_subview.clear();
                state_.settings_open_dropdown.clear();
                state_.settings_status_toast.clear();
                state_.settings_gift_focused = false;
                state_.settings_account_highlight = false;
                state_.settings_active_anchor.clear();
                do_load_live_settings = true;
            } else if (hit.action == "settings_toggle_dd") {
                state_.settings_open_dropdown = (state_.settings_open_dropdown == hit.param1) ? "" : hit.param1;
            } else if (hit.action == "settings_dd_select") {
                int idx = std::atoi(hit.param2.c_str());
                if (hit.param1 == "selected_input_idx") state_.selected_input_idx = idx;
                else if (hit.param1 == "selected_output_idx") state_.selected_output_idx = idx;
                else if (hit.param1 == "push_inactive_minutes") {
                    const int mins[] = {1, 5, 10, 15, 30};
                    state_.settings.push_inactive_minutes = mins[std::clamp(idx, 0, 4)];
                } else if (hit.param1 == "typing_emoji_style") state_.settings.typing_emoji_style = idx;
                else if (hit.param1 == "typing_anim_style") state_.settings.typing_anim_style = idx;
                else if (hit.param1 == "typing_text_format") state_.settings.typing_text_format = idx;
                else if (hit.param1 == "sticker_animation") state_.settings.sticker_animation = idx;
                state_.settings_open_dropdown.clear();
                do_persist_settings = true;
            } else if (hit.action == "settings_toggle") {
                auto& s = state_.settings;
                const std::string& k = hit.param1;
                if (k == "use_data_improve") s.use_data_improve = !s.use_data_improve;
                else if (k == "use_data_personalize") s.use_data_personalize = !s.use_data_personalize;
                else if (k == "use_data_sponsored") s.use_data_sponsored = !s.use_data_sponsored;
                else if (k == "use_third_party_sponsored") s.use_third_party_sponsored = !s.use_third_party_sponsored;
                else if (k == "discoverable_messages_web") s.discoverable_messages_web = !s.discoverable_messages_web;
                else if (k == "allow_server_dms") s.allow_server_dms = !s.allow_server_dms;
                else if (k == "allow_message_requests") s.allow_message_requests = !s.allow_message_requests;
                else if (k == "allow_age_restricted_apps") s.allow_age_restricted_apps = !s.allow_age_restricted_apps;
                else if (k == "friend_req_everyone") s.friend_req_everyone = !s.friend_req_everyone;
                else if (k == "friend_req_fof") s.friend_req_fof = !s.friend_req_fof;
                else if (k == "friend_req_server") s.friend_req_server = !s.friend_req_server;
                else if (k == "enable_desktop_notifications") s.enable_desktop_notifications = !s.enable_desktop_notifications;
                else if (k == "show_in_app_notifications") s.show_in_app_notifications = !s.show_in_app_notifications;
                else if (k == "enable_unread_badge") s.enable_unread_badge = !s.enable_unread_badge;
                else if (k == "flash_taskbar") s.flash_taskbar = !s.flash_taskbar;
                else if (k == "sound_message") s.sound_message = !s.sound_message;
                else if (k == "sound_deafen") s.sound_deafen = !s.sound_deafen;
                else if (k == "sound_mute") s.sound_mute = !s.sound_mute;
                else if (k == "sound_voice_join") s.sound_voice_join = !s.sound_voice_join;
                else if (k == "sound_voice_leave") s.sound_voice_leave = !s.sound_voice_leave;
                else if (k == "sound_incoming_call") s.sound_incoming_call = !s.sound_incoming_call;
                else if (k == "mic_test_active") s.mic_test_active = !s.mic_test_active;
                else if (k == "auto_input_sensitivity") s.auto_input_sensitivity = !s.auto_input_sensitivity;
                else if (k == "echo_cancellation") s.echo_cancellation = !s.echo_cancellation;
                else if (k == "auto_gain_control") s.auto_gain_control = !s.auto_gain_control;
                else if (k == "soundboard_entrance") s.soundboard_entrance = !s.soundboard_entrance;
                else if (k == "video_hw_encode") s.video_hw_encode = !s.video_hw_encode;
                else if (k == "sync_theme_with_os") s.sync_theme_with_os = !s.sync_theme_with_os;
                else if (k == "dark_sidebar") s.dark_sidebar = !s.dark_sidebar;
                else if (k == "preview_app_icon") s.preview_app_icon = !s.preview_app_icon;
                else if (k == "show_embeds") s.show_embeds = !s.show_embeds;
                else if (k == "inline_attachment_media") s.inline_attachment_media = !s.inline_attachment_media;
                else if (k == "inline_embed_media") s.inline_embed_media = !s.inline_embed_media;
                else if (k == "convert_emoticons") s.convert_emoticons = !s.convert_emoticons;
                else if (k == "render_reactions") s.render_reactions = !s.render_reactions;
                else if (k == "chatbox_show_send_btn") s.chatbox_show_send_btn = !s.chatbox_show_send_btn;
                else if (k == "chatbox_show_gift") s.chatbox_show_gift = !s.chatbox_show_gift;
                else if (k == "chatbox_show_gif") s.chatbox_show_gif = !s.chatbox_show_gif;
                else if (k == "chatbox_show_sticker") s.chatbox_show_sticker = !s.chatbox_show_sticker;
                else if (k == "chatbox_show_emoji") s.chatbox_show_emoji = !s.chatbox_show_emoji;
                else if (k == "chatbox_command_suggestions") s.chatbox_command_suggestions = !s.chatbox_command_suggestions;
                else if (k == "chatbox_sticker_suggestions") s.chatbox_sticker_suggestions = !s.chatbox_sticker_suggestions;
                else if (k == "search_save_history") s.search_save_history = !s.search_save_history;
                else if (k == "streamer_mode") { s.streamer_mode = !s.streamer_mode; state_.appearance_streamer_mode = s.streamer_mode; }
                else if (k == "streamer_auto_obs") s.streamer_auto_obs = !s.streamer_auto_obs;
                else if (k == "streamer_hide_personal") s.streamer_hide_personal = !s.streamer_hide_personal;
                else if (k == "streamer_hide_invites") s.streamer_hide_invites = !s.streamer_hide_invites;
                else if (k == "streamer_disable_sounds") s.streamer_disable_sounds = !s.streamer_disable_sounds;
                else if (k == "streamer_disable_notifs") s.streamer_disable_notifs = !s.streamer_disable_notifs;
                else if (k == "streamer_hide_capture") { s.streamer_hide_capture = !s.streamer_hide_capture; do_apply_capture_affinity = true; }
                else if (k == "sync_contrast") s.sync_contrast = !s.sync_contrast;
                else if (k == "always_underline_links") s.always_underline_links = !s.always_underline_links;
                else if (k == "reduced_motion") s.reduced_motion = !s.reduced_motion;
                else if (k == "sync_reduced_motion") s.sync_reduced_motion = !s.sync_reduced_motion;
                else if (k == "gif_auto_play") s.gif_auto_play = !s.gif_auto_play;
                else if (k == "animate_emoji") s.animate_emoji = !s.animate_emoji;
                else if (k == "enable_tts") s.enable_tts = !s.enable_tts;
                else if (k == "open_on_startup") s.open_on_startup = !s.open_on_startup;
                else if (k == "start_minimized") s.start_minimized = !s.start_minimized;
                else if (k == "minimize_to_tray") s.minimize_to_tray = !s.minimize_to_tray;
                else if (k == "hardware_acceleration") s.hardware_acceleration = !s.hardware_acceleration;
                else if (k == "developer_mode") s.developer_mode = !s.developer_mode;
                else if (k == "show_runtime_debug_hud") s.show_runtime_debug_hud = !s.show_runtime_debug_hud;
                else if (k == "show_current_game") s.show_current_game = !s.show_current_game;
                else if (k == "share_activity_large_servers") s.share_activity_large_servers = !s.share_activity_large_servers;
                else if (k == "allow_friends_join_game") s.allow_friends_join_game = !s.allow_friends_join_game;
                else if (k == "allow_voice_join_game") s.allow_voice_join_game = !s.allow_voice_join_game;
                else if (k == "overlay_enabled") s.overlay_enabled = !s.overlay_enabled;
                else if (k == "overlay_show_chat_notifs") s.overlay_show_chat_notifs = !s.overlay_show_chat_notifs;
                else if (k == "global_keybinds_enabled") s.global_keybinds_enabled = !s.global_keybinds_enabled;
                do_persist_settings = true;
            } else if (hit.action == "settings_int") {
                auto& s = state_.settings;
                const std::string& k = hit.param1;
                int v = std::atoi(hit.param2.c_str());
                if (k == "profile_banner_color") s.profile_banner_color = static_cast<uint32_t>(std::strtoul(hit.param2.c_str(), nullptr, 10));
                else if (k == "profile_privacy_scope") s.profile_privacy_scope = v;
                else if (k == "dm_spam_filter") s.dm_spam_filter = v;
                else if (k == "explicit_media_filter") s.explicit_media_filter = v;
                else if (k == "input_mode") s.input_mode = v;
                else if (k == "noise_suppression") s.noise_suppression = v;
                else if (k == "video_bg_mode") s.video_bg_mode = v;
                else if (k == "app_icon_idx") { s.app_icon_idx = v; state_.appearance_icon_idx = v; }
                else if (k == "message_compact") { s.message_compact = (v != 0); state_.appearance_compact = s.message_compact; }
                else if (k == "search_all_dms") { s.search_all_dms = (v != 0); state_.appearance_search_all_dms = s.search_all_dms; }
                else if (k == "role_color_mode") s.role_color_mode = v;
                else if (k == "time_format") s.time_format = v;
                else if (k == "overlay_avatar_size") s.overlay_avatar_size = v;
                else if (k == "overlay_display_names") s.overlay_display_names = v;
                else if (k == "overlay_display_users") s.overlay_display_users = v;
                else if (k == "overlay_notif_corner") s.overlay_notif_corner = v;
                do_persist_settings = true;
            } else if (hit.action == "settings_slider") {
                auto& s = state_.settings;
                const std::string& k = hit.param1;
                float t = std::clamp(std::strtof(hit.param2.c_str(), nullptr), 0.0f, 1.0f);
                if (k == "input_volume") s.input_volume = t;
                else if (k == "output_volume") s.output_volume = t * 2.0f;
                else if (k == "input_sensitivity_db") s.input_sensitivity_db = -100.0f + t * 100.0f;
                else if (k == "attenuation") s.attenuation = t * 100.0f;
                else if (k == "soundboard_volume") s.soundboard_volume = t;
                else if (k == "chat_font_size") s.chat_font_size = 12 + static_cast<int>(std::round(t * 12.0f));
                else if (k == "message_group_spacing") s.message_group_spacing = static_cast<int>(std::round(t * 24.0f));
                else if (k == "zoom_percent") s.zoom_percent = 50 + static_cast<int>(std::round(t * 150.0f));
                else if (k == "saturation") s.saturation = t;
                else if (k == "tts_rate") s.tts_rate = 0.5f + t * 1.5f;
                do_persist_settings = true;
            } else if (hit.action == "settings_str") {
                if (hit.param1 == "locale") state_.settings.locale = hit.param2;
                do_persist_settings = true;
            } else if (hit.action == "settings_toggle_keybind") {
                size_t idx = static_cast<size_t>(std::atoi(hit.param1.c_str()));
                if (idx < state_.settings.keybinds.size()) {
                    state_.settings.keybinds[idx].enabled = !state_.settings.keybinds[idx].enabled;
                    do_persist_settings = true;
                }
            } else if (hit.action == "set_theme") {
                state_.theme = static_cast<ThemeMode>(std::atoi(hit.param1.c_str()));
                do_persist_settings = true;
            } else if (hit.action == "open_login") {
                state_.show_login_modal = true;
                state_.show_settings_modal = false;
                state_.show_quick_switcher = false;
                state_.login_field_focus = (state_.login_mode == 1) ? 0 : 1;
                remote_auth_.Start();
            } else if (hit.action == "login_mode") {
                state_.login_mode = std::atoi(hit.param1.c_str());
                state_.login_field_focus = (state_.login_mode == 1) ? 0 : 1;
                state_.login_status.clear();
            } else if (hit.action == "login_focus") {
                state_.login_field_focus = std::atoi(hit.param1.c_str());
            } else if (hit.action == "toggle_login_pw_vis") {
                state_.login_show_password = !state_.login_show_password;
            } else if (hit.action == "logout") {
                do_logout = true;
            } else if (hit.action == "open_new_message") {
                state_.show_new_message_modal = true;
                state_.new_msg_search.clear();
                state_.new_msg_group_name.clear();
                state_.new_msg_focus = 0;
                state_.new_msg_selected_ids.clear();
                state_.new_msg_selected_idx = 0;
            } else if (hit.action == "new_msg_focus") {
                state_.new_msg_focus = std::atoi(hit.param1.c_str());
            } else if (hit.action == "close_new_message") {
                state_.show_new_message_modal = false;
            } else if (hit.action == "toggle_new_msg_member") {
                auto& sel = state_.new_msg_selected_ids;
                auto it = std::find(sel.begin(), sel.end(), hit.param1);
                if (it != sel.end()) {
                    sel.erase(it);
                } else if (sel.size() < 9) {
                    sel.push_back(hit.param1);
                    state_.new_msg_search.clear();
                    state_.new_msg_selected_idx = 0;
                }
            } else if (hit.action == "create_new_message") {
                state_.CreateOrOpenNewMessage();
            } else if (hit.action == "open_quick_switcher") {
                state_.show_quick_switcher = true;
                state_.quick_switcher_query.clear();
                state_.quick_switcher_selected_idx = 0;
            } else if (hit.action == "close_modals") {
                state_.show_settings_modal = false;
                state_.show_login_modal = false;
                state_.show_quick_switcher = false;
                state_.show_emoji_picker = false;
                remote_auth_.Stop();
            } else if (hit.action == "focus_search") {
                state_.search_focused = true;
            } else if (hit.action == "focus_composer") {
                state_.search_focused = false;
            } else if (hit.action == "start_reply") {
                state_.reply_to_message_id = hit.param1;
                state_.reply_to_author = hit.param2;
                for (const auto& m : state_.messages[state_.active_channel_id]) {
                    if (m.id == hit.param1) { state_.reply_to_preview = m.content.substr(0, 72); break; }
                }
            } else if (hit.action == "cancel_reply") {
                state_.reply_to_message_id.clear();
                state_.reply_to_author.clear();
                state_.reply_to_preview.clear();
            } else if (hit.action == "quick_react") {
                for (auto& m : state_.messages[state_.active_channel_id]) {
                    if (m.id == hit.param1) {
                        bool found = false;
                        for (auto& r : m.reactions) {
                            if (r.emoji == hit.param2) { r.me = !r.me; r.count += r.me ? 1 : -1; found = true; break; }
                        }
                        if (!found) m.reactions.push_back({hit.param2, 1, true});
                        break;
                    }
                }
            } else if (hit.action == "toggle_reaction") {
                size_t idx = static_cast<size_t>(std::atoi(hit.param2.c_str()));
                for (auto& m : state_.messages[state_.active_channel_id]) {
                    if (m.id == hit.param1 && idx < m.reactions.size()) {
                        m.reactions[idx].me = !m.reactions[idx].me;
                        m.reactions[idx].count += m.reactions[idx].me ? 1 : -1;
                        if (m.reactions[idx].count < 1) m.reactions[idx].count = 1;
                    }
                }
            } else if (hit.action == "delete_message") {
                del_channel_id = state_.active_channel_id;
                del_msg_id = hit.param1;
                auto& list = state_.messages[del_channel_id];
                list.erase(std::remove_if(list.begin(), list.end(), [&](const Message& m) { return m.id == del_msg_id; }), list.end());
            }
        }

        if (!sound_to_play.empty()) voice_rpc_.PlaySoundCue(sound_to_play);
        if (!speak_text.empty()) SpeakTextNativeAsync(speak_text);
        if (do_apply_capture_affinity) ApplyWindowCaptureAffinity();
        if (do_persist_settings) PersistSettingsIfInteractive();
        if (do_persist_customization && persist_local_settings_) state_.customization.SaveToDisk();
        if (do_load_live_settings) LoadLiveSettingsDataAsync();
        if (do_logout) {
            gateway_.Stop();
            DiscordApiClient::ClearSessionToken();
            {
                std::lock_guard<std::mutex> lock(state_.mutex);
                state_.live_connected = false;
                state_.auth_token.clear();
                state_.show_settings_modal = false;
                state_.show_login_modal = true;
                state_.login_mode = 0;
                state_.login_status = "Signed out.";
                state_.PopulateDefaultWorkspace();
            }
            remote_auth_.Start();
        }
        if (!del_msg_id.empty() && state_.live_connected) {
            std::thread([this, del_channel_id, del_msg_id]() { api_.DeleteMessage(del_channel_id, del_msg_id); }).detach();
        }
        if (!join_voice_c.empty()) {
            voice_rpc_.JoinVoiceChannel(join_voice_g, join_voice_c, join_voice_name);
            if (state_.live_connected) gateway_.SendVoiceStateUpdate(join_voice_g, join_voice_c, state_.self_mute, state_.self_deaf);
        }
        if (do_leave_voice) {
            std::string vg = state_.voice_guild_id;
            voice_rpc_.LeaveVoiceChannel();
            if (state_.live_connected && !vg.empty()) gateway_.SendVoiceStateUpdate(vg, "", state_.self_mute, state_.self_deaf);
        }
        if (!fetch_guild_id.empty()) {
            std::thread([this, fetch_guild_id]() {
                std::vector<Channel> chs;
                if (api_.FetchGuildChannels(fetch_guild_id, chs)) {
                    std::string first_ch;
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        for (auto& g : state_.guilds) {
                            if (g.id == fetch_guild_id) {
                                g.is_live_guild = true;
                                g.channels = std::move(chs);
                                SortAndFilterGuildChannels(g, state_.me.id);
                                for (const auto& c : g.channels) {
                                    if (c.IsTextLike()) { first_ch = c.id; break; }
                                }
                                break;
                            }
                        }
                        if (!first_ch.empty()) state_.active_channel_id = first_ch;
                    }
                    RequestRedraw();
                    if (!first_ch.empty()) {
                        gateway_.SubscribeGuildChannelMembers(fetch_guild_id, first_ch);
                        std::vector<Message> msgs;
                        if (api_.FetchMessages(first_ch, msgs, 40)) {
                            std::lock_guard<std::mutex> lock(state_.mutex);
                            state_.messages[first_ch] = std::move(msgs);
                        }
                        RequestRedraw();
                    }
                }
            }).detach();
        }
        if (!sub_members_guild_id.empty() && !sub_members_channel_id.empty()) {
            gateway_.SubscribeGuildChannelMembers(sub_members_guild_id, sub_members_channel_id);
        }
        if (!fetch_channel_id.empty()) {
            std::thread([this, fetch_channel_id]() {
                std::vector<Message> msgs;
                if (api_.FetchMessages(fetch_channel_id, msgs, 40)) {
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.messages[fetch_channel_id] = std::move(msgs);
                    }
                    RequestRedraw();
                }
            }).detach();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    LRESULT OnMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_ERASEBKGND:
                return 1;

            case WM_SIZE:
                renderer_.Resize(LOWORD(lParam), HIWORD(lParam));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;

            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                if constexpr (debug::ENABLE_DEBUG) {
                    auto t0 = std::chrono::steady_clock::now();
                    renderer_.Render(state_, mouse_x_, mouse_y_, caret_visible_);
                    auto dt_us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.debug_frame_ms = static_cast<float>(dt_us) / 1000.0f;
                    state_.debug_fps = state_.debug_frame_ms > 0.1f ? (std::min)(144.0f, 1000.0f / state_.debug_frame_ms) : 144.0f;
                    const HitRegion* h = renderer_.HitTest(mouse_x_, mouse_y_);
                    state_.debug_hovered_action = h ? (h->action + " " + h->param1) : "none";
                } else {
                    renderer_.Render(state_, mouse_x_, mouse_y_, caret_visible_);
                    if (!pending_settings_anchor_.empty()) {
                        std::string anc = pending_settings_anchor_;
                        pending_settings_anchor_.clear();
                        bool snapped = false;
                        {
                            std::lock_guard<std::mutex> lock(state_.mutex);
                            auto ait = state_.settings_anchor_offsets.find(anc);
                            if (ait != state_.settings_anchor_offsets.end()) {
                                state_.settings_scroll_offset = (std::min)(state_.settings_max_scroll, ait->second);
                                state_.settings_active_anchor = anc;
                                snapped = true;
                            }
                        }
                        if (snapped) renderer_.Render(state_, mouse_x_, mouse_y_, caret_visible_);
                    }
                }
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_APP_REDRAW:
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;

            case WM_APP_TRAY:
                if (lParam == WM_LBUTTONDBLCLK) {
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                } else if (lParam == WM_RBUTTONUP) {
                    POINT pt{};
                    GetCursorPos(&pt);
                    HMENU menu = CreatePopupMenu();
                    AppendMenuW(menu, MF_STRING, kTrayCmdOpen, L"Open Discord");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING | (state_.self_mute ? MF_CHECKED : 0), kTrayCmdMute, L"Mute");
                    AppendMenuW(menu, MF_STRING | (state_.self_deaf ? MF_CHECKED : 0), kTrayCmdDeaf, L"Deafen");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, kTrayCmdQuit, L"Quit Discord");
                    SetForegroundWindow(hwnd);
                    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(menu);
                    if (cmd == kTrayCmdOpen) { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
                    else if (cmd == kTrayCmdMute) HandleAction({{}, "toggle_mute", "", ""});
                    else if (cmd == kTrayCmdDeaf) HandleAction({{}, "toggle_deaf", "", ""});
                    else if (cmd == kTrayCmdQuit) DestroyWindow(hwnd);
                }
                return 0;

            case WM_TIMER:
                if (wParam == kCaretTimerId) {
                    caret_visible_ = !caret_visible_;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (wParam == kAnimTimerId) {
                    bool dirty = false;
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.anim_time += 0.016f;
                        if (state_.show_splash) {
                            if (++splash_tick_ % 2 == 0) {
                                state_.splash_frame = (state_.splash_frame + 1) % 64;
                                dirty = true;
                            }
                        }
                        // Smooth 60fps hover lerp on guild icons (geometry-accurate across scroll & folders)
                        const HitRegion* hhit = renderer_.HitTest(mouse_x_, mouse_y_);
                        std::string hovered_gid = (hhit && hhit->action == "select_guild") ? hhit->param1 : "";
                        for (const auto& g : state_.guilds) {
                            float target = (!state_.show_login_modal && !state_.show_splash && hovered_gid == g.id) ? 1.0f : 0.0f;
                            float& cur = state_.guild_hover_t[g.id];
                            float diff = target - cur;
                            if (std::fabs(diff) > 0.01f) {
                                cur += diff * 0.24f;
                                dirty = true;
                            }
                        }
                        if (!state_.typing_user.empty()) dirty = true;
                        if (state_.show_settings_modal &&
                            (state_.settings.mic_test_active || state_.settings_tab == static_cast<int>(SettingsTabId::Appearance))) {
                            dirty = true;
                        }
                        if (state_.toast_timer > 0.0f) {
                            state_.toast_timer = (std::max)(0.0f, state_.toast_timer - 0.016f);
                            dirty = true;
                        }
                        if ((state_.in_dms && state_.show_friends_view && state_.dm_nav_section == 6) ||
                            state_.show_profile_popover ||
                            !state_.customization.equipped_decoration_id.empty()) {
                            dirty = true;
                        }
                    }
                    if (dirty) InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;

            case WM_NCHITTEST: {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &pt);
                RECT rc{};
                GetClientRect(hwnd, &rc);
                const int border = 6;
                if (pt.y < border && pt.x < border) return HTTOPLEFT;
                if (pt.y < border && pt.x > rc.right - border) return HTTOPRIGHT;
                if (pt.y > rc.bottom - border && pt.x < border) return HTBOTTOMLEFT;
                if (pt.y > rc.bottom - border && pt.x > rc.right - border) return HTBOTTOMRIGHT;
                if (pt.x < border) return HTLEFT;
                if (pt.x > rc.right - border) return HTRIGHT;
                if (pt.y < border) return HTTOP;
                if (pt.y > rc.bottom - border) return HTBOTTOM;
                if (pt.y < static_cast<LONG>(DiscordUiRenderer::kTitleBarH) && pt.x < rc.right - 130) return HTCAPTION;
                return HTCLIENT;
            }

            case WM_SETCURSOR: {
                if (LOWORD(lParam) == HTCLIENT) {
                    const HitRegion* h = renderer_.HitTest(mouse_x_, mouse_y_);
                    if (h && h->action != "noop" && h->action != "close_msg_menu") {
                        SetCursor(LoadCursor(nullptr, IDC_HAND));
                    } else if (renderer_.IsOverSelectableText(mouse_x_, mouse_y_)) {
                        SetCursor(LoadCursor(nullptr, IDC_IBEAM));
                    } else {
                        SetCursor(LoadCursor(nullptr, IDC_ARROW));
                    }
                    return TRUE;
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }

            case WM_MOUSEMOVE: {
                mouse_x_ = static_cast<float>(GET_X_LPARAM(lParam));
                mouse_y_ = static_cast<float>(GET_Y_LPARAM(lParam));
                {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.msg_sel_dragging && !state_.msg_sel_block_key.empty()) {
                        uint32_t pos = 0;
                        if (renderer_.HitTestSelectableBlock(state_.msg_sel_block_key, mouse_x_, mouse_y_, pos)) {
                            state_.msg_sel_caret = pos;
                        }
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_LBUTTONUP: {
                bool was_drag = false;
                {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.msg_sel_dragging) {
                        state_.msg_sel_dragging = false;
                        was_drag = true;
                        if (state_.msg_sel_anchor == state_.msg_sel_caret) {
                            state_.msg_sel_active = false;
                        }
                    }
                }
                if (was_drag) ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_LBUTTONDBLCLK: {
                float x = static_cast<float>(GET_X_LPARAM(lParam));
                float y = static_cast<float>(GET_Y_LPARAM(lParam));
                std::string key;
                std::wstring txt;
                uint32_t pos = 0;
                if (renderer_.HitTestSelectableText(x, y, key, txt, pos) && !txt.empty()) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    auto isWord = [](wchar_t c) { return std::iswalnum(c) || c == L'_' || c == L'-' || c == L'@'; };
                    uint32_t len = static_cast<uint32_t>(txt.size());
                    if (pos >= len) pos = len - 1;
                    uint32_t s = pos, e = pos;
                    if (isWord(txt[pos])) {
                        while (s > 0 && isWord(txt[s - 1])) --s;
                        while (e < len && isWord(txt[e])) ++e;
                    } else {
                        e = (std::min)(len, pos + 1);
                    }
                    state_.msg_sel_active = true;
                    state_.msg_sel_dragging = false;
                    state_.msg_sel_block_key = key;
                    state_.msg_sel_text = txt;
                    state_.msg_sel_anchor = s;
                    state_.msg_sel_caret = e;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_RBUTTONUP: {
                float x = static_cast<float>(GET_X_LPARAM(lParam));
                float y = static_cast<float>(GET_Y_LPARAM(lParam));
                std::string mid = renderer_.HitTestMessageRow(x, y);
                if (!mid.empty()) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (!state_.show_settings_modal && !state_.show_login_modal &&
                        !state_.show_quick_switcher && !state_.show_new_message_modal) {
                        state_.msg_menu_id = mid;
                        state_.msg_menu_x = x + 196.0f;
                        state_.msg_menu_y = y;
                        state_.msg_menu_submenu = 0;
                        state_.show_profile_popover = false;
                        state_.show_status_submenu = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
                return 0;
            }

            case WM_LBUTTONDOWN: {
                float x = static_cast<float>(GET_X_LPARAM(lParam));
                float y = static_cast<float>(GET_Y_LPARAM(lParam));
                const HitRegion* hit = renderer_.HitTest(x, y);
                if (hit) {
                    HitRegion copy = *hit;
                    if (copy.action != "friend_more" && copy.action != "close_friend_menu" && copy.action != "remove_friend") {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.friends_menu_user_id.clear();
                    }
                    if (copy.action != "toggle_profile_popover" && copy.action != "toggle_status_submenu" && copy.action != "set_status") {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.show_profile_popover = false;
                        state_.show_status_submenu = false;
                    }
                    if (copy.action.rfind("msg_", 0) != 0 && copy.action != "open_msg_menu" && copy.action != "close_msg_menu" && copy.action != "noop") {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.msg_menu_id.clear();
                        state_.msg_menu_submenu = 0;
                    }
                    HandleAction(copy);
                } else {
                    std::string sel_key;
                    std::wstring sel_text;
                    uint32_t sel_pos = 0;
                    bool hit_text = renderer_.HitTestSelectableText(x, y, sel_key, sel_text, sel_pos);
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.friends_menu_user_id.clear();
                        state_.show_profile_popover = false;
                        state_.show_status_submenu = false;
                        state_.msg_menu_id.clear();
                        state_.msg_menu_submenu = 0;
                        state_.friends_search_focused = false;
                        state_.settings_search_focused = false;
                        if (hit_text) {
                            state_.msg_sel_active = true;
                            state_.msg_sel_dragging = true;
                            state_.msg_sel_block_key = sel_key;
                            state_.msg_sel_text = sel_text;
                            state_.msg_sel_anchor = sel_pos;
                            state_.msg_sel_caret = sel_pos;
                        } else {
                            state_.msg_sel_active = false;
                            state_.msg_sel_dragging = false;
                        }
                    }
                    if (hit_text) SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_MOUSEWHEEL: {
                short delta = GET_WHEEL_DELTA_WPARAM(wParam);
                std::lock_guard<std::mutex> lock(state_.mutex);
                if (state_.show_settings_modal) {
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    float w = static_cast<float>(rc.right - rc.left);
                    float mw = (std::min)(1080.0f, w - 64.0f);
                    float mx0 = (w - mw) * 0.5f;
                    float nav_x1 = mx0 + 244.0f;
                    if (mouse_x_ >= mx0 && mouse_x_ < nav_x1) {
                        state_.settings_nav_scroll = std::clamp(state_.settings_nav_scroll - delta * 0.35f, 0.0f, state_.settings_nav_max_scroll);
                    } else {
                        state_.settings_scroll_offset = std::clamp(state_.settings_scroll_offset - delta * 0.40f, 0.0f, state_.settings_max_scroll);
                    }
                } else if (mouse_x_ < DiscordUiRenderer::kGuildRailW) {
                    state_.guild_scroll_offset = (std::max)(0.0f, state_.guild_scroll_offset - delta * 0.35f);
                } else if (mouse_x_ < DiscordUiRenderer::kGuildRailW + DiscordUiRenderer::kSidebarW) {
                    state_.channel_scroll_offset = (std::max)(0.0f, state_.channel_scroll_offset - delta * 0.30f);
                } else if (state_.in_dms && state_.show_friends_view) {
                    if (state_.dm_nav_section == 6) {
                        state_.customization.scroll_offset = std::clamp(state_.customization.scroll_offset - delta * 0.40f, 0.0f, state_.customization.max_scroll);
                    } else {
                        state_.friends_scroll_offset = (std::max)(0.0f, state_.friends_scroll_offset - delta * 0.35f);
                    }
                } else {
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    float w = static_cast<float>(rc.right - rc.left);
                    bool has_members = false;
                    if (!state_.in_dms) {
                        for (const auto& g : state_.guilds) {
                            if (g.id == state_.active_guild_id) { has_members = !g.members.empty(); break; }
                        }
                    }
                    bool over_members = state_.show_member_list && !state_.in_dms && w > 900.0f && has_members &&
                                        mouse_x_ >= w - DiscordUiRenderer::kMemberListW;
                    if (over_members) {
                        state_.member_scroll_offset = (std::max)(0.0f, state_.member_scroll_offset - delta * 0.35f);
                    } else {
                        state_.chat_scroll_offset = (std::max)(0.0f, state_.chat_scroll_offset + delta * 0.45f);
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_KEYDOWN: {
                bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (ctrl && wParam == VK_OEM_COMMA && !state_.show_login_modal) {
                    bool opened = false;
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        state_.show_settings_modal = !state_.show_settings_modal;
                        state_.settings_open_dropdown.clear();
                        state_.settings_subview.clear();
                        state_.settings_search_focused = false;
                        state_.settings_gift_focused = false;
                        opened = state_.show_settings_modal;
                    }
                    if (opened) LoadLiveSettingsDataAsync();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (wParam == VK_TAB) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.show_login_modal && state_.login_mode == 0) {
                        state_.login_field_focus = (state_.login_field_focus == 1) ? 2 : 1;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (ctrl && wParam == 'K' && !state_.show_login_modal) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.show_quick_switcher = !state_.show_quick_switcher;
                    state_.quick_switcher_query.clear();
                    state_.quick_switcher_selected_idx = 0;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_HOME || wParam == VK_END) {
                    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    std::string* tgt = nullptr;
                    if (state_.show_new_message_modal) tgt = (state_.new_msg_focus == 1) ? &state_.new_msg_group_name : &state_.new_msg_search;
                    else if (state_.show_quick_switcher) tgt = &state_.quick_switcher_query;
                    else if (!state_.show_settings_modal && !state_.show_login_modal && !state_.show_friends_view) tgt = &state_.composer_text;
                    if (tgt) {
                        size_t len = tgt->size();
                        if (state_.composer_cursor > len) state_.composer_cursor = len;
                        if (!shift) {
                            state_.text_select_all = false;
                            state_.text_sel_anchor = state_.composer_cursor;
                        }
                        if (wParam == VK_LEFT && state_.composer_cursor > 0) state_.composer_cursor--;
                        else if (wParam == VK_RIGHT && state_.composer_cursor < len) state_.composer_cursor++;
                        else if (wParam == VK_HOME) state_.composer_cursor = 0;
                        else if (wParam == VK_END) state_.composer_cursor = len;
                        if (!shift) state_.text_sel_anchor = state_.composer_cursor;
                        else state_.text_select_all = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (wParam == VK_DELETE) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    std::string* tgt = nullptr;
                    if (state_.show_new_message_modal) tgt = (state_.new_msg_focus == 1) ? &state_.new_msg_group_name : &state_.new_msg_search;
                    else if (state_.show_quick_switcher) tgt = &state_.quick_switcher_query;
                    else if (!state_.show_settings_modal && !state_.show_login_modal && !state_.show_friends_view) tgt = &state_.composer_text;
                    if (tgt && !tgt->empty()) {
                        size_t lo = (std::min)(state_.composer_cursor, state_.text_sel_anchor);
                        size_t hi = (std::max)(state_.composer_cursor, state_.text_sel_anchor);
                        if (lo < hi && hi <= tgt->size()) {
                            tgt->erase(lo, hi - lo);
                            state_.composer_cursor = state_.text_sel_anchor = lo;
                        } else if (state_.composer_cursor < tgt->size()) {
                            tgt->erase(state_.composer_cursor, 1);
                        }
                        state_.text_select_all = false;
                        if (tgt == &state_.composer_text && !state_.active_channel_id.empty()) {
                            if (tgt->empty()) state_.drafts.erase(state_.active_channel_id);
                            else state_.drafts[state_.active_channel_id] = *tgt;
                        }
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (ctrl && wParam == 'A') {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.text_select_all = true;
                    state_.text_sel_anchor = 0;
                    if (state_.show_new_message_modal) {
                        state_.composer_cursor = (state_.new_msg_focus == 1) ? state_.new_msg_group_name.size() : state_.new_msg_search.size();
                    } else if (state_.show_quick_switcher) {
                        state_.composer_cursor = state_.quick_switcher_query.size();
                    } else if (!state_.show_settings_modal && !state_.show_login_modal && !state_.show_friends_view) {
                        state_.composer_cursor = state_.composer_text.size();
                    }
                    if (state_.in_dms && state_.show_friends_view && !state_.show_settings_modal) {
                        if (state_.dm_nav_section == 6) {
                            if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 1) {
                                state_.composer_cursor = state_.customization.draft_name.size();
                            } else if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 2) {
                                state_.composer_cursor = state_.customization.draft_png_path.size();
                            } else if (state_.customization.search_focused) {
                                state_.composer_cursor = state_.customization.search_query.size();
                            }
                        } else if (state_.friends_tab == 3) state_.add_friend_select_all = true;
                        else if (state_.friends_search_focused) state_.friends_search_select_all = true;
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                } else if (ctrl && wParam == 'C') {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.msg_sel_active && !state_.msg_sel_text.empty() && state_.msg_sel_anchor != state_.msg_sel_caret) {
                        uint32_t len = static_cast<uint32_t>(state_.msg_sel_text.size());
                        uint32_t lo = (std::min)(len, (std::min)(state_.msg_sel_anchor, state_.msg_sel_caret));
                        uint32_t hi = (std::min)(len, (std::max)(state_.msg_sel_anchor, state_.msg_sel_caret));
                        if (lo < hi) {
                            SetClipboardWide(hwnd, state_.msg_sel_text.substr(lo, hi - lo));
                            ShowToastLocked("Copied to clipboard");
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                        return 0;
                    }
                    // Also allow Ctrl+C in active text inputs when text is selected
                    const std::string* src_str = nullptr;
                    if (state_.show_new_message_modal) src_str = (state_.new_msg_focus == 1) ? &state_.new_msg_group_name : &state_.new_msg_search;
                    else if (state_.show_quick_switcher) src_str = &state_.quick_switcher_query;
                    else if (!state_.show_settings_modal && !state_.show_login_modal && !state_.show_friends_view) src_str = &state_.composer_text;
                    if (src_str && !src_str->empty() && (state_.text_select_all || state_.text_sel_anchor != state_.composer_cursor)) {
                        size_t lo = state_.text_select_all ? 0 : (std::min)(state_.composer_cursor, state_.text_sel_anchor);
                        size_t hi = state_.text_select_all ? src_str->size() : (std::max)(state_.composer_cursor, state_.text_sel_anchor);
                        if (lo < hi && hi <= src_str->size()) {
                            SetClipboardUtf8(hwnd, src_str->substr(lo, hi - lo));
                        }
                    }
                    return 0;
                } else if (ctrl && wParam == 'V') {
                    std::string clip = GetClipboardUtf8(hwnd);
                    if (!clip.empty()) {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        if (state_.show_login_modal) {
                            if (state_.login_mode == 1) state_.login_input_token += clip;
                            else if (state_.login_mode == 2) state_.login_mfa_code += clip;
                            else if (state_.login_field_focus == 2) state_.login_password += clip;
                            else state_.login_email += clip;
                        } else if (state_.show_quick_switcher) state_.quick_switcher_query += clip;
                        else if (state_.in_dms && state_.show_friends_view && state_.dm_nav_section == 6 && !state_.show_settings_modal) {
                            if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 1) state_.customization.draft_name += clip;
                            else if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 2) state_.customization.draft_png_path += clip;
                            else if (state_.customization.search_focused) state_.customization.search_query += clip;
                        } else if (state_.search_focused) state_.search_query += clip;
                        else state_.composer_text += clip;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (wParam == VK_DOWN) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.show_new_message_modal) {
                        int n = static_cast<int>(state_.friends.size());
                        if (n > 0) state_.new_msg_selected_idx = (state_.new_msg_selected_idx + 1) % n;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    } else if (state_.show_quick_switcher) {
                        int n = static_cast<int>(BuildQuickSwitcherResults(state_).size());
                        if (n > 0) state_.quick_switcher_selected_idx = (state_.quick_switcher_selected_idx + 1) % n;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                } else if (wParam == VK_UP) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    if (state_.show_new_message_modal) {
                        int n = static_cast<int>(state_.friends.size());
                        if (n > 0) state_.new_msg_selected_idx = (state_.new_msg_selected_idx - 1 + n) % n;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    } else if (state_.show_quick_switcher) {
                        int n = static_cast<int>(BuildQuickSwitcherResults(state_).size());
                        if (n > 0) state_.quick_switcher_selected_idx = (state_.quick_switcher_selected_idx - 1 + n) % n;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    std::lock_guard<std::mutex> lock(state_.mutex);
                    state_.friends_menu_user_id.clear();
                    if (!state_.msg_menu_id.empty()) {
                        state_.msg_menu_id.clear();
                        state_.msg_menu_submenu = 0;
                    } else if (state_.show_new_message_modal) {
                        state_.show_new_message_modal = false;
                    } else if (state_.show_status_submenu) {
                        state_.show_status_submenu = false;
                    } else if (state_.show_profile_popover) {
                        state_.show_profile_popover = false;
                    } else if (state_.show_quick_switcher) {
                        if (!state_.quick_switcher_query.empty()) {
                            state_.quick_switcher_query.clear();
                            state_.quick_switcher_selected_idx = 0;
                        } else {
                            state_.show_quick_switcher = false;
                        }
                    } else if (state_.show_settings_modal) {
                        if (!state_.settings_open_dropdown.empty()) {
                            state_.settings_open_dropdown.clear();
                        } else if (!state_.settings_subview.empty()) {
                            state_.settings_subview.clear();
                            state_.settings_scroll_offset = 0.0f;
                        } else {
                            state_.show_settings_modal = false;
                            state_.settings_search_focused = false;
                            state_.settings_gift_focused = false;
                        }
                    } else {
                        state_.show_settings_modal = false;
                        state_.settings_search_focused = false;
                        state_.show_login_modal = false;
                        state_.show_emoji_picker = false;
                    }
                    state_.search_focused = false;
                    state_.reply_to_message_id.clear();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (wParam == VK_RETURN) {
                    bool nm_open = false;
                    HitRegion nm_hit{};
                    bool qs_open = false;
                    HitRegion qs_hit{};
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        if (state_.show_new_message_modal) {
                            nm_open = true;
                            std::string q = state_.new_msg_search;
                            std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                            std::vector<const User*> shown;
                            for (const auto& f : state_.friends) {
                                if (!q.empty()) {
                                    std::string dn = f.display_name, un = f.username;
                                    std::transform(dn.begin(), dn.end(), dn.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                                    std::transform(un.begin(), un.end(), un.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                                    if (dn.find(q) == std::string::npos && un.find(q) == std::string::npos) continue;
                                }
                                shown.push_back(&f);
                            }
                            if (!shown.empty()) {
                                int sel = (std::max)(0, (std::min)(state_.new_msg_selected_idx, static_cast<int>(shown.size()) - 1));
                                nm_hit = {{}, "toggle_new_msg_member", shown[sel]->id, ""};
                            }
                        } else if (state_.show_quick_switcher) {
                            qs_open = true;
                            auto items = BuildQuickSwitcherResults(state_);
                            int n = static_cast<int>(items.size());
                            if (n > 0) {
                                int sel = (std::max)(0, (std::min)(state_.quick_switcher_selected_idx, n - 1));
                                qs_hit = {{}, items[sel].action, items[sel].param1, items[sel].param2};
                            }
                        }
                    }
                    if (nm_open) {
                        if (!nm_hit.action.empty()) HandleAction(nm_hit);
                        return 0;
                    }
                    if (qs_open) {
                        if (!qs_hit.action.empty()) HandleAction(qs_hit);
                        return 0;
                    }
                    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    bool in_login = false;
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        in_login = state_.show_login_modal;
                        if (!in_login && !state_.show_settings_modal && !state_.show_quick_switcher && !state_.search_focused && shift) {
                            state_.composer_text.push_back('\n');
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                    }
                    if (in_login) SubmitLoginForm();
                    else if (!state_.show_settings_modal && !state_.show_quick_switcher && !state_.search_focused) SendCurrentMessage();
                    return 0;
                }
                return 0;
            }

            case WM_CHAR: {
                wchar_t ch = static_cast<wchar_t>(wParam);
                if (ch == 1 || ch == 3) return 0; // Ignore Ctrl+A / Ctrl+C control chars from TranslateMessage
                if (ch == L'\r' || ch == L'\n' || ch == L'\t' || ch == 27 || ch == 22 || ch == 11) return 0;
                std::lock_guard<std::mutex> lock(state_.mutex);
                std::string* target = &state_.composer_text;
                if (state_.show_login_modal) {
                    if (state_.login_mode == 1) target = &state_.login_input_token;
                    else if (state_.login_mode == 2) target = &state_.login_mfa_code;
                    else if (state_.login_field_focus == 2) target = &state_.login_password;
                    else target = &state_.login_email;
                } else if (state_.show_new_message_modal) {
                    target = (state_.new_msg_focus == 1) ? &state_.new_msg_group_name : &state_.new_msg_search;
                } else if (state_.show_quick_switcher) target = &state_.quick_switcher_query;
                else if (state_.show_settings_modal) {
                    if (state_.settings_search_focused) target = &state_.settings_search;
                    else if (state_.settings_gift_focused) target = &state_.settings_gift_code;
                    else return 0;
                } else if (state_.in_dms && state_.show_friends_view && state_.dm_nav_section == 6) {
                    if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 1) target = &state_.customization.draft_name;
                    else if (state_.customization.sub_tab == 2 && state_.customization.creator_focus == 2) target = &state_.customization.draft_png_path;
                    else if (state_.customization.search_focused) target = &state_.customization.search_query;
                    else return 0;
                } else if (state_.in_dms && state_.show_friends_view && state_.friends_tab == 3) {
                    target = (state_.add_friend_focus == 1) ? &state_.add_friend_note : &state_.add_friend_username;
                } else if (state_.friends_search_focused && state_.in_dms && state_.show_friends_view) target = &state_.friends_search;
                else if (state_.search_focused) target = &state_.search_query;
                else if (state_.show_splash) return 0;

                if (target == &state_.friends_search && state_.friends_search_select_all) {
                    target->clear();
                    state_.friends_search_select_all = false;
                    if (state_.text_select_all || state_.text_sel_anchor != state_.composer_cursor) {
                    state_.text_select_all = false;
                    state_.friends_search_select_all = false;
                    state_.add_friend_select_all = false;
                    if (ch == L'\b' || ch >= 32) {
                        size_t lo = (std::min)(state_.composer_cursor, state_.text_sel_anchor);
                        size_t hi = (std::max)(state_.composer_cursor, state_.text_sel_anchor);
                        if (lo < hi && hi <= target->size()) {
                            target->erase(lo, hi - lo);
                            state_.composer_cursor = state_.text_sel_anchor = lo;
                        } else {
                            target->clear();
                            state_.composer_cursor = state_.text_sel_anchor = 0;
                        }
                        if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                            if (target->empty()) state_.drafts.erase(state_.active_channel_id);
                            else state_.drafts[state_.active_channel_id] = *target;
                        }
                        if (ch == L'\b') {
                            caret_visible_ = true;
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                    }
                }
                if (target == &state_.new_msg_search) {
                    if (ch == L'\b' && state_.new_msg_search.empty() && !state_.new_msg_selected_ids.empty()) {
                        state_.new_msg_selected_ids.pop_back();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    state_.new_msg_selected_idx = 0;
                }
                if (ch == L'\b') {
                        if (target == &state_.quick_switcher_query) state_.quick_switcher_selected_idx = 0;
                if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                    if (state_.composer_text.empty()) state_.drafts.erase(state_.active_channel_id);
                    else state_.drafts[state_.active_channel_id] = state_.composer_text;
                }
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
                if ((target == &state_.add_friend_username || target == &state_.add_friend_note) && state_.add_friend_select_all) {
                    target->clear();
                    state_.add_friend_select_all = false;
                    if (state_.text_select_all || state_.text_sel_anchor != state_.composer_cursor) {
                    state_.text_select_all = false;
                    state_.friends_search_select_all = false;
                    state_.add_friend_select_all = false;
                    if (ch == L'\b' || ch >= 32) {
                        size_t lo = (std::min)(state_.composer_cursor, state_.text_sel_anchor);
                        size_t hi = (std::max)(state_.composer_cursor, state_.text_sel_anchor);
                        if (lo < hi && hi <= target->size()) {
                            target->erase(lo, hi - lo);
                            state_.composer_cursor = state_.text_sel_anchor = lo;
                        } else {
                            target->clear();
                            state_.composer_cursor = state_.text_sel_anchor = 0;
                        }
                        if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                            if (target->empty()) state_.drafts.erase(state_.active_channel_id);
                            else state_.drafts[state_.active_channel_id] = *target;
                        }
                        if (ch == L'\b') {
                            caret_visible_ = true;
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                    }
                }
                if (target == &state_.new_msg_search) {
                    if (ch == L'\b' && state_.new_msg_search.empty() && !state_.new_msg_selected_ids.empty()) {
                        state_.new_msg_selected_ids.pop_back();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    state_.new_msg_selected_idx = 0;
                }
                if (ch == L'\b') {
                        if (target == &state_.quick_switcher_query) state_.quick_switcher_selected_idx = 0;
                if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                    if (state_.composer_text.empty()) state_.drafts.erase(state_.active_channel_id);
                    else state_.drafts[state_.active_channel_id] = state_.composer_text;
                }
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
                if (state_.text_select_all || state_.text_sel_anchor != state_.composer_cursor) {
                    state_.text_select_all = false;
                    state_.friends_search_select_all = false;
                    state_.add_friend_select_all = false;
                    if (ch == L'\b' || ch >= 32) {
                        size_t lo = (std::min)(state_.composer_cursor, state_.text_sel_anchor);
                        size_t hi = (std::max)(state_.composer_cursor, state_.text_sel_anchor);
                        if (lo < hi && hi <= target->size()) {
                            target->erase(lo, hi - lo);
                            state_.composer_cursor = state_.text_sel_anchor = lo;
                        } else {
                            target->clear();
                            state_.composer_cursor = state_.text_sel_anchor = 0;
                        }
                        if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                            if (target->empty()) state_.drafts.erase(state_.active_channel_id);
                            else state_.drafts[state_.active_channel_id] = *target;
                        }
                        if (ch == L'\b') {
                            caret_visible_ = true;
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                    }
                }
                if (target == &state_.new_msg_search) {
                    if (ch == L'\b' && state_.new_msg_search.empty() && !state_.new_msg_selected_ids.empty()) {
                        state_.new_msg_selected_ids.pop_back();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    state_.new_msg_selected_idx = 0;
                }
                if (ch == L'\b') {
                    if (!target->empty()) {
                        if (state_.composer_cursor > 0 && state_.composer_cursor <= target->size()) {
                            target->erase(state_.composer_cursor - 1, 1);
                            state_.composer_cursor--;
                        } else {
                            target->pop_back();
                            state_.composer_cursor = target->size();
                        }
                        state_.text_sel_anchor = state_.composer_cursor;
                    }
                } else if (ch >= 32) {
                    if (target == &state_.add_friend_note && target->size() >= 120) return 0;
                    char utf8[8]{};
                    int n = WideCharToMultiByte(CP_UTF8, 0, &ch, 1, utf8, sizeof(utf8), nullptr, nullptr);
                    if (n > 0) {
                        size_t pos = (std::min)(state_.composer_cursor, target->size());
                        target->insert(pos, utf8, static_cast<size_t>(n));
                        state_.composer_cursor = pos + static_cast<size_t>(n);
                        state_.text_sel_anchor = state_.composer_cursor;
                    }
                }
                if (target == &state_.quick_switcher_query) state_.quick_switcher_selected_idx = 0;
                if (target == &state_.composer_text && !state_.active_channel_id.empty()) {
                    if (state_.composer_text.empty()) state_.drafts.erase(state_.active_channel_id);
                    else state_.drafts[state_.active_channel_id] = state_.composer_text;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_DESTROY:
                KillTimer(hwnd, kAnimTimerId);
                KillTimer(hwnd, kCaretTimerId);
                RemoveTrayIcon();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        DiscordApp* app = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            app = static_cast<DiscordApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        } else {
            app = reinterpret_cast<DiscordApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return app ? app->OnMessage(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HINSTANCE hinst_ = nullptr;
    HWND hwnd_ = nullptr;
    NOTIFYICONDATAW tray_{};
    bool tray_added_ = false;
    AppState state_;
    DiscordApiClient api_;
    DiscordGatewayClient gateway_;
    VoiceAndRpcEngine voice_rpc_;
    RemoteAuthClient remote_auth_;
    ImageCache images_;
    DiscordUiRenderer renderer_;
    float mouse_x_ = -1.0f;
    float mouse_y_ = -1.0f;
    bool caret_visible_ = true;
    int splash_tick_ = 0;
    uint64_t local_msg_seq_ = 0;
    bool persist_local_settings_ = false;
    std::string pending_settings_anchor_;
};

} // namespace discord

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    std::wstring screenshot_path;
    std::wstring start_screen;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--screenshot" && i + 1 < argc) screenshot_path = argv[++i];
        else if (a == L"--screen" && i + 1 < argc) start_screen = argv[++i];
        else if (a == L"--preview") start_screen = L"main";
    }
    if (argv) LocalFree(argv);

    discord::DiscordApp app;
    if (!app.Create(hInst, nCmdShow, start_screen)) {
        CoUninitialize();
        return 1;
    }

    int code = app.Run(screenshot_path);
    CoUninitialize();
    return code;
}

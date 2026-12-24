// Native C++ Customization Studio model:
// - Original 60fps procedural animated Avatar Decorations & Profile Effects
// - Hover-to-play preview + live profile/chat card preview
// - Custom Decoration Creator (styles, colors, animation type, speed, optional local PNG overlay)
// - Persists user-created & equipped selections locally in %LOCALAPPDATA%\DiscordNativeCpp\custom_decorations.json
//   (never touches live Discord entitlements or performs unauthorized API mutations).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "json.hpp"

namespace discord {

enum class DecorationStyle {
    GlowRing = 0,
    RaccoonEars = 1,
    CatEars = 2,
    OrbitalHalo = 3,
    SakuraPetals = 4,
    CyberBracket = 5,
    FlameWreath = 6,
    FrostCrystals = 7,
    RoyalCrown = 8,
    LightningArcs = 9,
    GalaxySwirl = 10,
    PixelHalo = 11,
    CustomPng = 12,
};

enum class DecorationAnim {
    Pulse = 0,
    Spin = 1,
    Orbit = 2,
    Sparkle = 3,
    Glitch = 4,
    Flame = 5,
};

struct AvatarDecorationItem {
    std::string id;
    std::string name;
    std::string category = "Animated";
    std::string description;
    DecorationStyle style = DecorationStyle::GlowRing;
    DecorationAnim anim = DecorationAnim::Pulse;
    uint32_t color1 = 0x5865F2;
    uint32_t color2 = 0x00F5D4;
    float speed = 1.0f;
    std::string png_path; // Optional local PNG file when style == CustomPng
    bool is_custom = false;
};

enum class ProfileEffectStyle {
    None = 0,
    Starfall = 1,
    SakuraDrift = 2,
    CyberGrid = 3,
    FloatingEmbers = 4,
    Snowfall = 5,
    AuroraWave = 6,
    MatrixRain = 7,
    SparkleBurst = 8,
};

struct ProfileEffectItem {
    std::string id;
    std::string name;
    std::string description;
    ProfileEffectStyle style = ProfileEffectStyle::None;
    uint32_t color1 = 0x5865F2;
    uint32_t color2 = 0xEB459E;
};

inline constexpr uint32_t kCreatorSwatchPalette[10] = {
    0x5865F2, // Blurple
    0x00F5D4, // Cyber Mint
    0xFF5FA2, // Sakura Pink
    0xF0B232, // Royal Gold
    0xFF6B00, // Ember Orange
    0x38BDF8, // Frost Cyan
    0xA855F7, // Nebula Purple
    0x23A55A, // Emerald Green
    0xF23F43, // Crimson Red
    0xE2E8F0, // Silver Frost
};

inline const char* DecorationStyleName(DecorationStyle s) {
    switch (s) {
        case DecorationStyle::GlowRing:      return "Glow Ring";
        case DecorationStyle::RaccoonEars:   return "Raccoon Ears";
        case DecorationStyle::CatEars:       return "Cat Ears";
        case DecorationStyle::OrbitalHalo:   return "Orbital Halo";
        case DecorationStyle::SakuraPetals:  return "Sakura Petals";
        case DecorationStyle::CyberBracket:  return "Cyber Frame";
        case DecorationStyle::FlameWreath:   return "Flame Aura";
        case DecorationStyle::FrostCrystals: return "Frost Crystals";
        case DecorationStyle::RoyalCrown:    return "Royal Crown";
        case DecorationStyle::LightningArcs: return "Lightning";
        case DecorationStyle::GalaxySwirl:   return "Galaxy Swirl";
        case DecorationStyle::PixelHalo:     return "Pixel Halo";
        case DecorationStyle::CustomPng:     return "Local PNG";
    }
    return "Glow Ring";
}

inline const char* DecorationAnimName(DecorationAnim a) {
    switch (a) {
        case DecorationAnim::Pulse:   return "Pulse";
        case DecorationAnim::Spin:    return "Spin";
        case DecorationAnim::Orbit:   return "Orbit";
        case DecorationAnim::Sparkle: return "Sparkle";
        case DecorationAnim::Glitch:  return "Glitch";
        case DecorationAnim::Flame:   return "Flame";
    }
    return "Pulse";
}

struct CustomizationState {
    int sub_tab = 0; // 0 = Avatar Decorations, 1 = Profile Effects, 2 = Create Custom
    std::string equipped_decoration_id;
    std::string equipped_effect_id;
    std::string hovered_decoration_id;
    std::string hovered_effect_id;
    std::string search_query;
    bool search_focused = false;
    float scroll_offset = 0.0f;
    float max_scroll = 0.0f;

    std::vector<AvatarDecorationItem> decorations;
    std::vector<ProfileEffectItem> effects;

    // Create Custom Studio draft state
    std::string draft_name = "My Custom Aura";
    int draft_style = 0;
    int draft_anim = 0;
    int draft_color1_idx = 1; // Cyber Mint
    int draft_color2_idx = 0; // Blurple
    float draft_speed = 1.0f;
    std::string draft_png_path;
    int creator_focus = 0; // 0=none, 1=name, 2=png_path
    std::string status_banner;
    int custom_seq = 1;

    static std::filesystem::path StoragePath() {
        const char* appdata = std::getenv("LOCALAPPDATA");
        std::filesystem::path dir = appdata ? std::filesystem::path(appdata) : std::filesystem::temp_directory_path();
        dir /= "DiscordNativeCpp";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir / "custom_decorations.json";
    }

    void PopulateDefaults() {
        decorations.clear();
        decorations.push_back({
            "dec_raccoon", "Alt Raccoon", "Critter",
            "Fluffy raccoon ears with silver piercings and a wagging striped tail.",
            DecorationStyle::RaccoonEars, DecorationAnim::Pulse, 0x8B909A, 0xD4D7DC, 1.0f, "", false
        });
        decorations.push_back({
            "dec_cat_ears", "Neon Cat Ears", "Critter",
            "Playful glowing cat ears with pastel inner highlights and whisker sparks.",
            DecorationStyle::CatEars, DecorationAnim::Sparkle, 0xFF5FA2, 0xFBCFE8, 1.0f, "", false
        });
        decorations.push_back({
            "dec_neon_ring", "Cyber Pulse Ring", "Sci-Fi",
            "Layered glowing neon ring with sweeping electric arc highlights.",
            DecorationStyle::GlowRing, DecorationAnim::Spin, 0x00F5D4, 0x5865F2, 1.2f, "", false
        });
        decorations.push_back({
            "dec_aurora_halo", "Aurora Halo", "Celestial",
            "Tilted double orbital halo with shimmering polar energy nodes.",
            DecorationStyle::OrbitalHalo, DecorationAnim::Orbit, 0x23A55A, 0x38BDF8, 1.0f, "", false
        });
        decorations.push_back({
            "dec_sakura", "Sakura Drift", "Nature",
            "Delicate cherry blossom petals swirling gently around your avatar.",
            DecorationStyle::SakuraPetals, DecorationAnim::Orbit, 0xFF85B3, 0xFFE4EE, 0.9f, "", false
        });
        decorations.push_back({
            "dec_cyber_glitch", "Glitch HUD Frame", "Sci-Fi",
            "Precision targeting brackets with chromatic RGB jitter on hover.",
            DecorationStyle::CyberBracket, DecorationAnim::Glitch, 0x00F5FF, 0xFF006E, 1.4f, "", false
        });
        decorations.push_back({
            "dec_ember_flame", "Ember Wreath", "Elemental",
            "Flickering flame wisps and rising glowing sparks.",
            DecorationStyle::FlameWreath, DecorationAnim::Flame, 0xFF6B00, 0xFFD60A, 1.3f, "", false
        });
        decorations.push_back({
            "dec_frost", "Frost Crystals", "Elemental",
            "Crystalline icy snowflake stars rotating around an arctic rim.",
            DecorationStyle::FrostCrystals, DecorationAnim::Spin, 0x7CE8FF, 0xE0F7FF, 0.8f, "", false
        });
        decorations.push_back({
            "dec_crown", "Royal Crown", "Fantasy",
            "Jeweled golden crown perched atop your avatar with twinkling stars.",
            DecorationStyle::RoyalCrown, DecorationAnim::Sparkle, 0xF0B232, 0xFFF3B0, 1.0f, "", false
        });
        decorations.push_back({
            "dec_lightning", "Storm Surge", "Elemental",
            "High-voltage crackling plasma arcs orbiting the frame.",
            DecorationStyle::LightningArcs, DecorationAnim::Glitch, 0x38BDF8, 0xA855F7, 1.6f, "", false
        });
        decorations.push_back({
            "dec_galaxy", "Nebula Swirl", "Celestial",
            "Deep cosmic spiral with orbiting starlight dust.",
            DecorationStyle::GalaxySwirl, DecorationAnim::Orbit, 0x7C3AED, 0xEC4899, 1.0f, "", false
        });
        decorations.push_back({
            "dec_pixel", "8-Bit Arcade Halo", "Retro",
            "Stepped retro pixel frame with bouncing arcade gems.",
            DecorationStyle::PixelHalo, DecorationAnim::Spin, 0x57F287, 0xFEE75C, 1.1f, "", false
        });

        effects.clear();
        effects.push_back({"fx_starfall", "Starfall Shower", "Diagonal shooting stars streaking across your profile card.", ProfileEffectStyle::Starfall, 0x7983F5, 0xFFFFFF});
        effects.push_back({"fx_sakura", "Sakura Breeze", "Soft cherry blossom petals drifting down your profile.", ProfileEffectStyle::SakuraDrift, 0xFF85B3, 0xFFD1E3});
        effects.push_back({"fx_cyber", "Cyber Scanlines", "Glowing holographic horizon grid and pulse sweep.", ProfileEffectStyle::CyberGrid, 0x00F5D4, 0x5865F2});
        effects.push_back({"fx_embers", "Rising Embers", "Warm glowing fire sparks floating upward from the card base.", ProfileEffectStyle::FloatingEmbers, 0xFF6B00, 0xFFD60A});
        effects.push_back({"fx_snow", "Winter Snowfall", "Gentle layered snow flurries twinkling across your profile.", ProfileEffectStyle::Snowfall, 0xBAE6FD, 0xFFFFFF});
        effects.push_back({"fx_aurora", "Northern Aurora", "Flowing translucent emerald and violet sky ribbons.", ProfileEffectStyle::AuroraWave, 0x23A55A, 0xA855F7});
        effects.push_back({"fx_matrix", "Digital Rain", "Cascading emerald code streaks with glowing heads.", ProfileEffectStyle::MatrixRain, 0x22C55E, 0x86EFAC});
        effects.push_back({"fx_sparkle", "Stardust Burst", "Twinkling four-point golden stars shimmering over your banner.", ProfileEffectStyle::SparkleBurst, 0xF0B232, 0xFFF3B0});
    }

    AvatarDecorationItem BuildDraftItem() const {
        AvatarDecorationItem item;
        item.id = "draft_preview";
        item.name = draft_name.empty() ? "Untitled Decoration" : draft_name;
        item.category = "Custom";
        item.description = "Custom decoration designed in Customization Studio.";
        int st = std::clamp(draft_style, 0, static_cast<int>(DecorationStyle::CustomPng));
        int an = std::clamp(draft_anim, 0, static_cast<int>(DecorationAnim::Flame));
        int c1 = std::clamp(draft_color1_idx, 0, 9);
        int c2 = std::clamp(draft_color2_idx, 0, 9);
        item.style = static_cast<DecorationStyle>(st);
        item.anim = static_cast<DecorationAnim>(an);
        item.color1 = kCreatorSwatchPalette[c1];
        item.color2 = kCreatorSwatchPalette[c2];
        item.speed = std::clamp(draft_speed, 0.3f, 3.0f);
        item.png_path = draft_png_path;
        item.is_custom = true;
        return item;
    }

    const AvatarDecorationItem* FindDecoration(const std::string& id) const {
        if (id.empty()) return nullptr;
        for (const auto& d : decorations) {
            if (d.id == id) return &d;
        }
        return nullptr;
    }

    const ProfileEffectItem* FindEffect(const std::string& id) const {
        if (id.empty()) return nullptr;
        for (const auto& e : effects) {
            if (e.id == id) return &e;
        }
        return nullptr;
    }

    std::string CreateCustomDecoration(bool persist) {
        AvatarDecorationItem item = BuildDraftItem();
        item.id = "custom_" + std::to_string(custom_seq++);
        while (FindDecoration(item.id) != nullptr) {
            item.id = "custom_" + std::to_string(custom_seq++);
        }
        decorations.insert(decorations.begin(), item);
        equipped_decoration_id = item.id;
        status_banner = "Created & equipped \"" + item.name + "\" locally!";
        if (persist) SaveToDisk();
        return item.id;
    }

    bool DeleteCustomDecoration(const std::string& id, bool persist) {
        for (auto it = decorations.begin(); it != decorations.end(); ++it) {
            if (it->id == id && it->is_custom) {
                std::string nm = it->name;
                decorations.erase(it);
                if (equipped_decoration_id == id) equipped_decoration_id.clear();
                if (hovered_decoration_id == id) hovered_decoration_id.clear();
                status_banner = "Deleted custom decoration \"" + nm + "\".";
                if (persist) SaveToDisk();
                return true;
            }
        }
        return false;
    }

    bool SaveToDisk() const {
        Json root = Json::MakeObject();
        root["equipped_decoration_id"] = equipped_decoration_id;
        root["equipped_effect_id"] = equipped_effect_id;
        root["custom_seq"] = custom_seq;

        Json arr = Json::MakeArray();
        for (const auto& d : decorations) {
            if (!d.is_custom) continue;
            Json dj = Json::MakeObject();
            dj["id"] = d.id;
            dj["name"] = d.name;
            dj["style"] = static_cast<int>(d.style);
            dj["anim"] = static_cast<int>(d.anim);
            dj["color1"] = static_cast<int64_t>(d.color1);
            dj["color2"] = static_cast<int64_t>(d.color2);
            dj["speed"] = static_cast<double>(d.speed);
            dj["png_path"] = d.png_path;
            arr.Push(std::move(dj));
        }
        root["custom_decorations"] = std::move(arr);

        std::ofstream ofs(StoragePath(), std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs << root.Dump();
        return ofs.good();
    }

    bool LoadFromDisk() {
        std::ifstream ifs(StoragePath(), std::ios::binary);
        if (!ifs) return false;
        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        Json root;
        if (!Json::Parse(raw, root) || !root.IsObject()) return false;

        if (root.Has("custom_seq")) custom_seq = (std::max)(1, static_cast<int>(root["custom_seq"].AsInt(1)));
        if (root.Has("custom_decorations") && root["custom_decorations"].IsArray()) {
            const auto& arr = root["custom_decorations"].AsArray();
            for (auto it = arr.rbegin(); it != arr.rend(); ++it) {
                const auto& dj = *it;
                if (!dj.IsObject()) continue;
                AvatarDecorationItem item;
                item.id = dj["id"].AsString();
                item.name = dj["name"].AsStringOr("Custom Decoration");
                item.category = "Custom";
                item.description = "Custom decoration designed in Customization Studio.";
                item.style = static_cast<DecorationStyle>(std::clamp(static_cast<int>(dj["style"].AsInt(0)), 0, static_cast<int>(DecorationStyle::CustomPng)));
                item.anim = static_cast<DecorationAnim>(std::clamp(static_cast<int>(dj["anim"].AsInt(0)), 0, static_cast<int>(DecorationAnim::Flame)));
                item.color1 = static_cast<uint32_t>(dj["color1"].AsInt(0x5865F2) & 0xFFFFFF);
                item.color2 = static_cast<uint32_t>(dj["color2"].AsInt(0x00F5D4) & 0xFFFFFF);
                item.speed = std::clamp(static_cast<float>(dj["speed"].AsDouble(1.0)), 0.3f, 3.0f);
                item.png_path = dj["png_path"].AsString();
                item.is_custom = true;
                if (!item.id.empty() && !FindDecoration(item.id)) {
                    decorations.insert(decorations.begin(), std::move(item));
                }
            }
        }
        std::string eq_dec = root["equipped_decoration_id"].AsString();
        if (eq_dec.empty() || FindDecoration(eq_dec)) equipped_decoration_id = eq_dec;
        std::string eq_fx = root["equipped_effect_id"].AsString();
        if (eq_fx.empty() || FindEffect(eq_fx)) equipped_effect_id = eq_fx;
        return true;
    }
};

} // namespace discord

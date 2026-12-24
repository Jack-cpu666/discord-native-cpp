// WIC + WinHTTP asynchronous image loader & Direct2D bitmap cache
// Loads local PNG assets (splash_anim.png, icons/*.png) and downloads real Discord CDN
// user avatars and guild icons (https://cdn.discordapp.com/...).
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace discord {

struct DecodedImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> bgra; // Premultiplied BGRA8 (PBGRA)
};

class ImageCache {
public:
    using NotifyCallback = std::function<void()>;

    ImageCache() = default;
    ~ImageCache() = default;

    bool Initialize(NotifyCallback on_loaded);
    void SetAssetsDir(const std::wstring& dir) { assets_dir_ = dir; }
    void ClearBitmaps(); // Call on D2D device loss

    // Load local asset relative to assets/ (e.g. L"splash_anim.png", L"icons\\mute.png")
    ID2D1Bitmap* GetLocalAsset(ID2D1RenderTarget* rt, const std::wstring& rel_path);

    // Load an arbitrary local image file by UTF-8 path (e.g. custom avatar decoration PNG)
    ID2D1Bitmap* GetFileImage(ID2D1RenderTarget* rt, const std::string& utf8_path);

    // Get cached CDN image by URL path (e.g. "/avatars/123/abc.png?size=64"); triggers async download if missing
    ID2D1Bitmap* GetCdnImage(ID2D1RenderTarget* rt, const std::string& cdn_path);

    // Get cached image from any full HTTPS URL (attachments, embed thumbnails, media.discordapp.net)
    ID2D1Bitmap* GetUrlImage(ID2D1RenderTarget* rt, const std::string& full_url);

    size_t CachedImageCount();

private:
    bool DecodeBytes(const uint8_t* data, size_t size, DecodedImage& out);
    bool DecodeFile(const std::wstring& full_path, DecodedImage& out);
    ID2D1Bitmap* CreateBitmapFromDecoded(ID2D1RenderTarget* rt, const DecodedImage& img);
    void DownloadUrlAsync(const std::string& key, const std::wstring& host, const std::wstring& path);

    NotifyCallback on_loaded_;
    std::wstring assets_dir_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;

    std::mutex mu_;
    std::map<std::string, DecodedImage> decoded_;
    std::set<std::string> pending_or_failed_;
    std::map<std::pair<ID2D1RenderTarget*, std::string>, Microsoft::WRL::ComPtr<ID2D1Bitmap>> bitmaps_;
};

} // namespace discord

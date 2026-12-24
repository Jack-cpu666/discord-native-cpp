// WIC + WinHTTP image loader & Direct2D bitmap cache implementation.
#include "image_cache.hpp"
#include "debug.hpp"
#include <winhttp.h>
#include <thread>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "winhttp.lib")

namespace discord {

namespace {

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

} // namespace

bool ImageCache::Initialize(NotifyCallback on_loaded) {
    on_loaded_ = std::move(on_loaded);
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(wic_.GetAddressOf()));
    return SUCCEEDED(hr);
}

void ImageCache::ClearBitmaps() {
    std::lock_guard<std::mutex> lock(mu_);
    bitmaps_.clear();
}

bool ImageCache::DecodeBytes(const uint8_t* data, size_t size, DecodedImage& out) {
    if (!wic_ || !data || size == 0) return false;

    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(wic_->CreateStream(stream.GetAddressOf()))) return false;
    if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size)))) return false;

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic_->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()))) {
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return false;

    Microsoft::WRL::ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic_->CreateFormatConverter(conv.GetAddressOf()))) return false;
    if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }

    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) return false;

    out.width = w;
    out.height = h;
    out.bgra.resize(static_cast<size_t>(w) * h * 4);
    if (FAILED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.bgra.size()), out.bgra.data()))) {
        return false;
    }
    return true;
}

bool ImageCache::DecodeFile(const std::wstring& full_path, DecodedImage& out) {
    HANDLE hFile = CreateFileW(full_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(hFile, &sz);
    if (sz.QuadPart <= 0 || sz.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(sz.QuadPart));
    DWORD read_bytes = 0;
    BOOL ok = ReadFile(hFile, bytes.data(), static_cast<DWORD>(bytes.size()), &read_bytes, nullptr);
    CloseHandle(hFile);
    if (!ok || read_bytes != bytes.size()) return false;
    return DecodeBytes(bytes.data(), bytes.size(), out);
}

ID2D1Bitmap* ImageCache::CreateBitmapFromDecoded(ID2D1RenderTarget* rt, const DecodedImage& img) {
    if (!rt || img.bgra.empty()) return nullptr;
    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
    if (FAILED(rt->CreateBitmap(D2D1::SizeU(img.width, img.height), img.bgra.data(), img.width * 4, props, bmp.GetAddressOf()))) {
        return nullptr;
    }
    return bmp.Detach();
}

ID2D1Bitmap* ImageCache::GetLocalAsset(ID2D1RenderTarget* rt, const std::wstring& rel_path) {
    if (!rt) return nullptr;
    std::string key = "local:" + WideToUtf8(rel_path);
    std::lock_guard<std::mutex> lock(mu_);
    auto bit = bitmaps_.find({rt, key});
    if (bit != bitmaps_.end()) return bit->second.Get();

    auto dit = decoded_.find(key);
    if (dit == decoded_.end()) {
        if (pending_or_failed_.count(key)) return nullptr;
        DecodedImage img;
        std::wstring full = assets_dir_.empty() ? rel_path : (assets_dir_ + L"\\" + rel_path);
        if (!DecodeFile(full, img)) {
            wchar_t exe_path[MAX_PATH]{};
            GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
            std::wstring exe_dir(exe_path);
            auto sl = exe_dir.find_last_of(L"\\/");
            if (sl != std::wstring::npos) exe_dir.resize(sl);
            if (!DecodeFile(exe_dir + L"\\assets\\" + rel_path, img)) {
                pending_or_failed_.insert(key);
                return nullptr;
            }
        }
        dit = decoded_.emplace(key, std::move(img)).first;
    }

    Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
    bmp.Attach(CreateBitmapFromDecoded(rt, dit->second));
    if (!bmp) return nullptr;
    auto* ptr = bmp.Get();
    bitmaps_.emplace(std::make_pair(rt, key), std::move(bmp));
    return ptr;
}

ID2D1Bitmap* ImageCache::GetFileImage(ID2D1RenderTarget* rt, const std::string& utf8_path) {
    if (!rt || utf8_path.empty()) return nullptr;
    std::string key = "file:" + utf8_path;
    std::lock_guard<std::mutex> lock(mu_);
    auto bit = bitmaps_.find({rt, key});
    if (bit != bitmaps_.end()) return bit->second.Get();

    auto dit = decoded_.find(key);
    if (dit == decoded_.end()) {
        if (pending_or_failed_.count(key)) return nullptr;
        DecodedImage img;
        if (!DecodeFile(Utf8ToWide(utf8_path), img)) {
            pending_or_failed_.insert(key);
            return nullptr;
        }
        dit = decoded_.emplace(key, std::move(img)).first;
    }

    Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
    bmp.Attach(CreateBitmapFromDecoded(rt, dit->second));
    if (!bmp) return nullptr;
    auto* ptr = bmp.Get();
    bitmaps_.emplace(std::make_pair(rt, key), std::move(bmp));
    return ptr;
}

size_t ImageCache::CachedImageCount() {
    std::lock_guard<std::mutex> lock(mu_);
    return decoded_.size();
}

ID2D1Bitmap* ImageCache::GetCdnImage(ID2D1RenderTarget* rt, const std::string& cdn_path) {
    if (!rt || cdn_path.empty()) return nullptr;
    return GetUrlImage(rt, "https://cdn.discordapp.com" + cdn_path);
}

ID2D1Bitmap* ImageCache::GetUrlImage(ID2D1RenderTarget* rt, const std::string& full_url) {
    if (!rt || full_url.empty()) return nullptr;
    std::string key = "url:" + full_url;
    {
        std::lock_guard<std::mutex> lock(mu_);
        auto bit = bitmaps_.find({rt, key});
        if (bit != bitmaps_.end()) return bit->second.Get();

        auto dit = decoded_.find(key);
        if (dit != decoded_.end()) {
            Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
            bmp.Attach(CreateBitmapFromDecoded(rt, dit->second));
            if (!bmp) return nullptr;
            auto* ptr = bmp.Get();
            bitmaps_.emplace(std::make_pair(rt, key), std::move(bmp));
            return ptr;
        }
        if (pending_or_failed_.count(key)) return nullptr;
        pending_or_failed_.insert(key);
    }

    // Parse https://host/path
    std::wstring wurl = Utf8ToWide(full_url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host_buf[256]{};
    wchar_t path_buf[2048]{};
    uc.lpszHostName = host_buf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path_buf;
    uc.dwUrlPathLength = 2048;
    if (WinHttpCrackUrl(wurl.c_str(), static_cast<DWORD>(wurl.size()), 0, &uc)) {
        std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
        if (uc.dwExtraInfoLength > 0 && uc.lpszExtraInfo) {
            path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
        }
        DownloadUrlAsync(key, std::wstring(uc.lpszHostName, uc.dwHostNameLength), path);
    }
    return nullptr;
}

void ImageCache::DownloadUrlAsync(const std::string& key, const std::wstring& host, const std::wstring& path) {
    std::thread([this, key, host, path]() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HINTERNET hSession = WinHttpOpen(L"Mozilla/5.0 DiscordNativeCpp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (hSession) {
            WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 12000);
            HINTERNET hConn = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
            if (hConn) {
                HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path.c_str(), nullptr,
                                                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
                if (hReq) {
                    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
                        WinHttpReceiveResponse(hReq, nullptr)) {
                        DWORD status = 0, sz = sizeof(status);
                        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
                        if (status == 200) {
                            std::vector<uint8_t> data;
                            DWORD avail = 0;
                            while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0 && data.size() < 8 * 1024 * 1024) {
                                size_t old = data.size();
                                data.resize(old + avail);
                                DWORD rd = 0;
                                if (!WinHttpReadData(hReq, data.data() + old, avail, &rd)) break;
                                data.resize(old + rd);
                            }
                            DecodedImage img;
                            if (DecodeBytes(data.data(), data.size(), img)) {
                                debug::Log("IMG", "Decoded " + key + " (" + std::to_string(img.width) + "x" + std::to_string(img.height) + ")");
                                {
                                    std::lock_guard<std::mutex> lock(mu_);
                                    decoded_[key] = std::move(img);
                                }
                                if (on_loaded_) on_loaded_();
                            }
                        }
                    }
                    WinHttpCloseHandle(hReq);
                }
                WinHttpCloseHandle(hConn);
            }
            WinHttpCloseHandle(hSession);
        }
        CoUninitialize();
    }).detach();
}

} // namespace discord

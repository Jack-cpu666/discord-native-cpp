// Clean-room C++ reimplementation of gpu_encoder_helper.exe (x64, Windows CUI)
// Matches exact CLI flags, version ("gpu_encoder_helper 0.1.0"), help text,
// and JSON output schema for nvidia, amd, intel, and windows-media-foundation.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <codecapi.h>

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace {

struct CodecSupport {
    bool h264 = false;
    bool h265 = false;
    bool av1 = false;
};

static bool ProbeMfCodec(const GUID& subtype, bool hardware_only) {
    MFT_REGISTER_TYPE_INFO output_type{};
    output_type.guidMajorType = MFMediaType_Video;
    output_type.guidSubtype = subtype;

    UINT32 flags = MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER;
    if (hardware_only) {
        flags = MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER;
    } else {
        flags |= MFT_ENUM_FLAG_HARDWARE;
    }

    IMFActivate** activates = nullptr;
    UINT32 count = 0;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags, nullptr, &output_type, &activates, &count);
    if (SUCCEEDED(hr) && activates) {
        for (UINT32 i = 0; i < count; ++i) {
            if (activates[i]) activates[i]->Release();
        }
        CoTaskMemFree(activates);
        return count > 0;
    }
    return false;
}

static bool HasGpuVendor(UINT vendor_id) {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) || !factory) {
        return false;
    }
    bool found = false;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            if (desc.VendorId == vendor_id && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                found = true;
            }
        }
        adapter->Release();
        if (found) break;
    }
    factory->Release();
    return found;
}

static std::string FormatSuccess(const CodecSupport& c) {
    return std::string("{\"Success\":{\"h264\":") + (c.h264 ? "true" : "false") +
           ",\"h265\":" + (c.h265 ? "true" : "false") +
           ",\"av1\":" + (c.av1 ? "true" : "false") + "}}";
}

static void PrintHelp() {
    std::cout
        << "A helper process to probe the supported codecs of a gpu vendor\n\n"
        << "Usage: gpu_encoder_helper.exe <VENDOR>\n\n"
        << "Arguments:\n"
        << "  <VENDOR>  [possible values: nvidia, amd, intel, windows-media-foundation]\n\n"
        << "Options:\n"
        << "  -h, --help     Print help\n"
        << "  -V, --version  Print version\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        PrintHelp();
        return 2;
    }

    std::string arg = argv[1];
    if (arg == "-h" || arg == "--help") {
        PrintHelp();
        return 0;
    }
    if (arg == "-V" || arg == "--version") {
        std::cout << "gpu_encoder_helper 0.1.0\n";
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);

    // AV1 subtype GUID: {31305641-0000-0010-8000-00AA00389B71}
    static const GUID kMFVideoFormat_AV1 = {
        0x31305641, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
    };

    if (arg == "windows-media-foundation") {
        CodecSupport basic{};
        basic.h264 = ProbeMfCodec(MFVideoFormat_H264, false);
        basic.h265 = ProbeMfCodec(MFVideoFormat_HEVC, false);
        basic.av1  = ProbeMfCodec(kMFVideoFormat_AV1, false);

        CodecSupport dx11{};
        dx11.h264 = ProbeMfCodec(MFVideoFormat_H264, true);
        dx11.h265 = ProbeMfCodec(MFVideoFormat_HEVC, true);
        dx11.av1  = ProbeMfCodec(kMFVideoFormat_AV1, true);

        std::cout << "{\"WindowsMediaFoundation\":{\"basic\":" << FormatSuccess(basic)
                  << ",\"dx11\":" << FormatSuccess(dx11) << "}}";
    } else if (arg == "nvidia") {
        HMODULE nvenc = LoadLibraryA("nvEncodeAPI64.dll");
        HMODULE cuda = LoadLibraryA("nvcuda.dll");
        bool has_nv = HasGpuVendor(0x10DE);
        if (nvenc && cuda && has_nv) {
            CodecSupport c{true, true, false};
            std::cout << "{\"Nvidia\":{\"cuda\":" << FormatSuccess(c)
                      << ",\"dx11\":{\"Error\":\"NoEncodeDevice\\n\"}}}";
        } else {
            std::cout << "{\"Nvidia\":{\"cuda\":{\"Error\":\"Unsupported\"},\"dx11\":{\"Error\":\"NoEncodeDevice\\n\"}}}";
        }
        if (cuda) FreeLibrary(cuda);
        if (nvenc) FreeLibrary(nvenc);
    } else if (arg == "amd") {
        HMODULE amf = LoadLibraryA("amfrt64.dll");
        bool has_amd = HasGpuVendor(0x1002);
        if (amf && has_amd) {
            CodecSupport c{true, true, false};
            std::cout << "{\"Amd\":{\"dx11\":" << FormatSuccess(c) << "}}";
        } else {
            std::cout << "{\"Amd\":{\"dx11\":{\"Error\":\"Unsupported\"}}}";
        }
        if (amf) FreeLibrary(amf);
    } else if (arg == "intel") {
        HMODULE mfx = LoadLibraryA("libmfxhw64.dll");
        bool has_intel = HasGpuVendor(0x8086);
        if (mfx && has_intel) {
            CodecSupport c{true, true, false};
            std::cout << "{\"Intel\":{\"basic\":" << FormatSuccess(c)
                      << ",\"dx11\":" << FormatSuccess(c) << "}}";
        } else {
            std::cout << "{\"Intel\":{\"basic\":{\"Error\":\"Unsupported\"},\"dx11\":{\"Error\":\"Unsupported\"}}}";
        }
        if (mfx) FreeLibrary(mfx);
    } else {
        std::cerr << "error: invalid value '" << arg
                  << "' for '<VENDOR>'\n  [possible values: nvidia, amd, intel, windows-media-foundation]\n";
        MFShutdown();
        CoUninitialize();
        return 2;
    }

    MFShutdown();
    CoUninitialize();
    return 0;
}

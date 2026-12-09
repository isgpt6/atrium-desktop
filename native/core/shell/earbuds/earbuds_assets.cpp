#include "shell/earbuds/earbuds_assets.h"

#include <windows.h>
#include <shlobj.h>
#include <wincodec.h>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <vector>

namespace json = winrt::Windows::Data::Json;

namespace atrium::earbuds {

namespace {

bool FileExists(const std::wstring& path)
{
    if (path.empty())
        return false;
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring JoinWinPath(const std::wstring& baseDir, std::wstring rel)
{
    if (rel.empty())
        return {};
    std::ranges::replace(rel, L'/', L'\\');
    if (baseDir.empty())
        return rel;
    std::wstring joined = baseDir;
    if (joined.back() != L'\\' && rel.front() != L'\\')
        joined += L'\\';
    joined += rel;
    return FileExists(joined) ? joined : std::wstring{};
}

std::wstring ReadUtf16TextFile(const std::wstring& path)
{
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return {};
    LARGE_INTEGER size{};
    std::string raw;
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= 1024LL * 1024LL) {
        raw.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        if (!ReadFile(h, raw.data(), static_cast<DWORD>(raw.size()), &read, nullptr))
            raw.clear();
        else
            raw.resize(read);
    }
    CloseHandle(h);
    if (raw.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, raw.data(), static_cast<int>(raw.size()), nullptr, 0);
    if (n <= 0)
        return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, raw.data(), static_cast<int>(raw.size()), out.data(), n);
    return out;
}

std::wstring LocalAppDataDir()
{
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) || !raw)
        return {};
    std::wstring out(raw);
    CoTaskMemFree(raw);
    return out;
}

EarbudsAssets TryLoadManifest(const std::wstring& manifestPath)
{
    if (!FileExists(manifestPath))
        return {};
    const size_t slash = manifestPath.find_last_of(L"\\/");
    const std::wstring baseDir = slash == std::wstring::npos ? std::wstring{} : manifestPath.substr(0, slash);
    return ParseEarbudsManifestJson(ReadUtf16TextFile(manifestPath), baseDir);
}

EarbudsAssets ScanSubdirsForManifest(const std::wstring& parentDir)
{
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileW((parentDir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return {};
    EarbudsAssets found;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            continue;
        const std::wstring name(fd.cFileName);
        if (name == L"." || name == L"..")
            continue;
        found = TryLoadManifest(parentDir + L"\\" + name + L"\\manifest.json");
        if (found.HasVideo() || found.HasImages())
            break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

} // namespace

EarbudsAssets ParseEarbudsManifestJson(const std::wstring& utf16Json, const std::wstring& baseDir)
{
    EarbudsAssets out;
    if (utf16Json.empty())
        return out;
    try {
        json::JsonObject root = nullptr;
        if (!json::JsonObject::TryParse(winrt::hstring(utf16Json), root))
            return out;
        const json::JsonArray models = root.GetNamedArray(L"models", nullptr);
        if (!models || models.Size() == 0)
            return out;
        const json::JsonObject model = models.GetObjectAt(0);
        const json::JsonObject res = model.GetNamedObject(L"resources", nullptr);
        if (!res)
            return out;
        out.detailPng = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"device", L"")));
        out.casePng = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"case", L"")));
        out.leftBudPng = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"leftBud", L"")));
        out.rightBudPng = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"rightBud", L"")));
        out.videoLightMp4 = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"popupAnimation", L"")));
        out.videoDarkMp4 = JoinWinPath(baseDir, std::wstring(res.GetNamedString(L"popupAnimationDark", L"")));
    } catch (const winrt::hresult_error&) {
    }
    return out;
}

EarbudsAssets FindLocalEarbudsAssets(const std::wstring& productId)
{
    const std::wstring local = LocalAppDataDir();
    if (local.empty() || productId.empty())
        return {};
    const std::wstring roots[] = {
        local + L"\\Atrium\\earbuds\\" + productId,
        local + L"\\EncoDeck\\Resources\\downloads\\" + productId,
    };
    for (const std::wstring& dir : roots) {
        if (EarbudsAssets direct = TryLoadManifest(dir + L"\\manifest.json"); direct.HasVideo() || direct.HasImages())
            return direct;
        if (EarbudsAssets sub = ScanSubdirsForManifest(dir); sub.HasVideo() || sub.HasImages())
            return sub;
    }
    return TryLoadManifest(local + L"\\Atrium\\earbuds\\manifest.json");
}

IconImage LoadPngImageWic(const std::wstring& path)
{
    if (!FileExists(path))
        return {};
    winrt::com_ptr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.put())))) {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.put()))))
            return {};
    }
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.put())))
        return {};
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put())))
        return {};
    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 2048 || h > 2048)
        return {};
    winrt::com_ptr<IWICFormatConverter> conv;
    if (FAILED(factory->CreateFormatConverter(conv.put())))
        return {};
    if (FAILED(conv->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
        return {};
    const UINT stride = w * 4;
    std::vector<uint8_t> pixels(static_cast<size_t>(stride) * h);
    if (FAILED(conv->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data())))
        return {};
    UINT minX = w, minY = h, maxX = 0, maxY = 0;
    for (UINT y = 0; y < h; ++y) {
        for (UINT x = 0; x < w; ++x) {
            if (pixels[static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 4 + 3] > 8) {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (minX > maxX || minY > maxY)
        return IconImage::FromBgra(static_cast<int>(w), static_cast<int>(h), std::move(pixels));
    const UINT tw = maxX - minX + 1;
    const UINT th = maxY - minY + 1;
    if (tw == w && th == h)
        return IconImage::FromBgra(static_cast<int>(w), static_cast<int>(h), std::move(pixels));
    const UINT tStride = tw * 4;
    std::vector<uint8_t> trimmed(static_cast<size_t>(tStride) * th);
    for (UINT y = 0; y < th; ++y) {
        const BYTE* srcRow = pixels.data() + static_cast<size_t>(minY + y) * stride + static_cast<size_t>(minX) * 4;
        std::copy_n(srcRow, tStride, trimmed.data() + static_cast<size_t>(y) * tStride);
    }
    return IconImage::FromBgra(static_cast<int>(tw), static_cast<int>(th), std::move(trimmed));
}

} // namespace atrium::earbuds

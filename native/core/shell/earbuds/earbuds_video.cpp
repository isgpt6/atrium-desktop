#include "shell/earbuds/earbuds_video.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <winrt/base.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace atrium::earbuds {

namespace {

constexpr GUID kMfMtMajorType{0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
constexpr GUID kMfMtSubtype{0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
constexpr GUID kMfMtFrameSize{0x1652c33d, 0xd6b2, 0x4012, {0xb8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xa3, 0x7d}};
constexpr GUID kMfMtFrameRate{0xc459a2e8, 0x3d2c, 0x4e44, {0xb1, 0x32, 0xfe, 0xe5, 0x15, 0x6c, 0x7b, 0xb0}};
constexpr GUID kMfMediaTypeVideo{0x73646976, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
constexpr GUID kMfVideoFormatRgb32{0x00000016, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};

using FnMfStartup = HRESULT(__stdcall*)(ULONG, DWORD);
using FnMfShutdown = HRESULT(__stdcall*)();
using FnMfCreateAttributes = HRESULT(__stdcall*)(IMFAttributes**, UINT32);
using FnMfCreateMediaType = HRESULT(__stdcall*)(IMFMediaType**);
using FnMfCreateSourceReaderFromUrl = HRESULT(__stdcall*)(LPCWSTR, IMFAttributes*, IMFSourceReader**);

struct MfApi {
    HMODULE mfplat = nullptr;
    HMODULE mfrw = nullptr;
    FnMfStartup startup = nullptr;
    FnMfShutdown shutdown = nullptr;
    FnMfCreateAttributes createAttributes = nullptr;
    FnMfCreateMediaType createMediaType = nullptr;
    FnMfCreateSourceReaderFromUrl createReader = nullptr;
    bool started = false;

    MfApi()
        : mfplat(LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)),
          mfrw(LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
    {
        if (!mfplat || !mfrw)
            return;
        startup = reinterpret_cast<FnMfStartup>(GetProcAddress(mfplat, "MFStartup"));
        shutdown = reinterpret_cast<FnMfShutdown>(GetProcAddress(mfplat, "MFShutdown"));
        createAttributes = reinterpret_cast<FnMfCreateAttributes>(GetProcAddress(mfplat, "MFCreateAttributes"));
        createMediaType = reinterpret_cast<FnMfCreateMediaType>(GetProcAddress(mfplat, "MFCreateMediaType"));
        createReader = reinterpret_cast<FnMfCreateSourceReaderFromUrl>(GetProcAddress(mfrw, "MFCreateSourceReaderFromURL"));
        if (!startup || !shutdown || !createAttributes || !createMediaType || !createReader)
            return;
        started = SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE));
    }

    ~MfApi()
    {
        if (started && shutdown)
            shutdown();
        if (mfrw)
            FreeLibrary(mfrw);
        if (mfplat)
            FreeLibrary(mfplat);
    }

    MfApi(const MfApi&) = delete;
    MfApi& operator=(const MfApi&) = delete;
    explicit operator bool() const { return started; }
};

bool CopySampleToBgra(IMFSample* sample, int width, int height, std::vector<uint8_t>& out, uint32_t& outStride)
{
    winrt::com_ptr<IMFMediaBuffer> buf;
    if (FAILED(sample->ConvertToContiguousBuffer(buf.put())) || !buf)
        return false;
    BYTE* src = nullptr;
    LONG pitch = static_cast<LONG>(width) * 4;
    DWORD maxLen = 0;
    DWORD curLen = 0;
    winrt::com_ptr<IMF2DBuffer> buf2d;
    const bool locked2d = SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(buf2d.put()))) && buf2d && SUCCEEDED(buf2d->Lock2D(&src, &pitch));
    if (!locked2d && FAILED(buf->Lock(&src, &maxLen, &curLen)))
        return false;

    const uint32_t dstStride = static_cast<uint32_t>(width) * 4;
    out.resize(static_cast<size_t>(dstStride) * static_cast<size_t>(height));
    const LONG absPitch = pitch < 0 ? -pitch : pitch;
    const bool ok = src && static_cast<uint32_t>(absPitch) >= dstStride && (locked2d || curLen >= static_cast<DWORD>(absPitch) * static_cast<DWORD>(height));
    if (ok) {
        const int sampleX = std::clamp(width * 30 / 100, 0, width - 1);
        const int sampleY = std::clamp(height * 25 / 100, 0, height - 1);
        const int mappedY = pitch < 0 ? (height - 1 - sampleY) : sampleY;
        const BYTE* bg = src + static_cast<size_t>(mappedY) * static_cast<size_t>(absPitch) + static_cast<size_t>(sampleX) * 4;
        const int bgB = bg[0], bgG = bg[1], bgR = bg[2];
        const float cx = static_cast<float>(width) * 0.50f;
        const float cy = static_cast<float>(height) * 0.34f;
        const float rx = static_cast<float>(width) * 0.155f;
        const float ry = static_cast<float>(height) * 0.215f;
        for (int y = 0; y < height; ++y) {
            const int srcY = pitch < 0 ? (height - 1 - y) : y;
            const BYTE* row = src + static_cast<size_t>(srcY) * static_cast<size_t>(absPitch);
            BYTE* dst = out.data() + static_cast<size_t>(y) * dstStride;
            const float dy = (static_cast<float>(y) - cy) / ry;
            for (int x = 0; x < width; ++x) {
                const float dx = (static_cast<float>(x) - cx) / rx;
                const float dist2 = dx * dx + dy * dy;
                if (dist2 >= 1.0f) {
                    dst[x * 4 + 0] = dst[x * 4 + 1] = dst[x * 4 + 2] = dst[x * 4 + 3] = 0;
                    continue;
                }
                const int b = row[x * 4 + 0], g = row[x * 4 + 1], r = row[x * 4 + 2];
                const int diff = std::max({std::abs(b - bgB), std::abs(g - bgG), std::abs(r - bgR)});
                int a = diff <= 16 ? 0 : diff >= 34 ? 255 : (diff - 16) * 255 / 18;
                if (dist2 > 0.64f && a > 0) {
                    const float edge = (1.0f - dist2) / 0.36f;
                    a = static_cast<int>(static_cast<float>(a) * edge);
                }
                dst[x * 4 + 0] = static_cast<BYTE>(b * a / 255);
                dst[x * 4 + 1] = static_cast<BYTE>(g * a / 255);
                dst[x * 4 + 2] = static_cast<BYTE>(r * a / 255);
                dst[x * 4 + 3] = static_cast<BYTE>(a);
            }
        }
        outStride = dstStride;
    }
    if (locked2d)
        buf2d->Unlock2D();
    else
        buf->Unlock();
    return ok;
}

} // namespace

struct EarbudsVideo::Impl {
    MfApi api;
    winrt::com_ptr<IMFSourceReader> reader;
    int width = 0;
    int height = 0;
    uint32_t stride = 0;
    double frameMs = 33.3;
    double lastStepMs = 0;
    std::vector<uint8_t> bgra;

    bool ReadNextFrame()
    {
        if (!reader || width <= 0 || height <= 0)
            return false;
        for (int pass = 0; pass < 2; ++pass) {
            DWORD flags = 0;
            LONGLONG ts = 0;
            winrt::com_ptr<IMFSample> sample;
            if (FAILED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, nullptr, &flags, &ts, sample.put())))
                return false;
            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                PROPVARIANT pos{};
                pos.vt = VT_I8;
                pos.hVal.QuadPart = 0;
                reader->SetCurrentPosition(GUID_NULL, pos);
                continue;
            }
            if (sample)
                return CopySampleToBgra(sample.get(), width, height, bgra, stride);
        }
        return false;
    }
};

EarbudsVideo::EarbudsVideo() : impl_(std::make_unique<Impl>()) {}

EarbudsVideo::~EarbudsVideo() { Close(); }

bool EarbudsVideo::Open(const std::wstring& path)
{
    Close();
    if (path.empty() || !impl_ || !impl_->api)
        return false;
    winrt::com_ptr<IMFAttributes> attrs;
    if (FAILED(impl_->api.createAttributes(attrs.put(), 1)))
        return false;
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    if (FAILED(impl_->api.createReader(path.c_str(), attrs.get(), impl_->reader.put())) || !impl_->reader)
        return false;

    winrt::com_ptr<IMFMediaType> type;
    if (FAILED(impl_->api.createMediaType(type.put())))
        return false;
    type->SetGUID(kMfMtMajorType, kMfMediaTypeVideo);
    type->SetGUID(kMfMtSubtype, kMfVideoFormatRgb32);
    if (FAILED(impl_->reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, type.get()))) {
        Close();
        return false;
    }

    winrt::com_ptr<IMFMediaType> actual;
    UINT64 frameSize = 0;
    if (FAILED(impl_->reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), actual.put())) ||
        FAILED(actual->GetUINT64(kMfMtFrameSize, &frameSize))) {
        Close();
        return false;
    }
    impl_->width = static_cast<int>(frameSize >> 32);
    impl_->height = static_cast<int>(frameSize & 0xFFFFFFFFULL);
    if (impl_->width <= 0 || impl_->height <= 0 || impl_->width > 2048 || impl_->height > 2048) {
        Close();
        return false;
    }
    UINT64 rate = 0;
    if (SUCCEEDED(actual->GetUINT64(kMfMtFrameRate, &rate))) {
        const auto num = static_cast<uint32_t>(rate >> 32);
        const auto den = static_cast<uint32_t>(rate & 0xFFFFFFFFULL);
        if (num > 0 && den > 0)
            impl_->frameMs = std::clamp(1000.0 * static_cast<double>(den) / static_cast<double>(num), 12.0, 100.0);
    }
    impl_->lastStepMs = 0;
    if (!impl_->ReadNextFrame()) {
        Close();
        return false;
    }
    return true;
}

void EarbudsVideo::Close()
{
    if (!impl_)
        return;
    impl_->reader = nullptr;
    impl_->width = 0;
    impl_->height = 0;
    impl_->stride = 0;
    impl_->lastStepMs = 0;
    std::vector<uint8_t>().swap(impl_->bgra);
}

bool EarbudsVideo::IsOpen() const { return impl_ && impl_->reader != nullptr && !impl_->bgra.empty(); }

bool EarbudsVideo::Step(double nowMs)
{
    if (!IsOpen())
        return false;
    if (impl_->lastStepMs == 0) {
        impl_->lastStepMs = nowMs;
        return true;
    }
    if (nowMs - impl_->lastStepMs < impl_->frameMs)
        return false;
    impl_->lastStepMs = nowMs;
    return impl_->ReadNextFrame();
}

int EarbudsVideo::Width() const { return impl_ ? impl_->width : 0; }
int EarbudsVideo::Height() const { return impl_ ? impl_->height : 0; }
uint32_t EarbudsVideo::Stride() const { return impl_ ? impl_->stride : 0; }
const uint8_t* EarbudsVideo::Data() const { return (impl_ && !impl_->bgra.empty()) ? impl_->bgra.data() : nullptr; }

} // namespace atrium::earbuds

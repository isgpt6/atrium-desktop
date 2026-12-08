#include "shell/hid_batteries.h"

#include "log.h"
#include "win32_path.h"

#include <windows.h>
#include <setupapi.h>
#include <shlobj.h>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <array>
#include <cwctype>
#include <memory>
#include <set>
#include <span>
#include <string_view>

namespace json = winrt::Windows::Data::Json;

namespace atrium {

namespace {

constexpr uint16_t kVidMchose = 0x3837;
constexpr uint16_t kVidMchoseAlt = 0x5253;
constexpr uint16_t kVidA5Ultra = 0x0BDA;
constexpr uint16_t kVidA5V2Ultra = 0x41E4;
constexpr uint16_t kPidG3Cable = 0x418C;
constexpr uint16_t kPidG3Receiver = 0x4245;
constexpr uint16_t kPidGlwKeyboard = 0x3033;
constexpr uint16_t kPidMix87Keyboard = 0x300D;
constexpr uint16_t kPidA5Ultra = 0x4762;
constexpr DWORD kHidIoTimeoutMs = 350;
constexpr DWORD kJsonHelperTimeoutMs = 2500;

constexpr LONG kHidpStatusSuccess = 0x00110000L;

struct HiddAttributes {
    ULONG size = sizeof(HiddAttributes);
    USHORT vendorId = 0;
    USHORT productId = 0;
    USHORT versionNumber = 0;
};
static_assert(sizeof(HiddAttributes) == 12);

struct HidpCaps {
    USHORT usage = 0;
    USHORT usagePage = 0;
    USHORT inputReportByteLength = 0;
    USHORT outputReportByteLength = 0;
    USHORT featureReportByteLength = 0;
    std::array<USHORT, 17> reserved{};
    USHORT numberLinkCollectionNodes = 0;
    USHORT numberInputButtonCaps = 0;
    USHORT numberInputValueCaps = 0;
    USHORT numberInputDataIndices = 0;
    USHORT numberOutputButtonCaps = 0;
    USHORT numberOutputValueCaps = 0;
    USHORT numberOutputDataIndices = 0;
    USHORT numberFeatureButtonCaps = 0;
    USHORT numberFeatureValueCaps = 0;
    USHORT numberFeatureDataIndices = 0;
};
static_assert(sizeof(HidpCaps) == 64);

using FnGetHidGuid = void(__stdcall*)(GUID*);
using FnGetAttributes = BOOLEAN(__stdcall*)(HANDLE, HiddAttributes*);
using FnGetPreparsedData = BOOLEAN(__stdcall*)(HANDLE, void**);
using FnFreePreparsedData = BOOLEAN(__stdcall*)(void*);
using FnGetCaps = LONG(__stdcall*)(void*, HidpCaps*);
using FnGetProductString = BOOLEAN(__stdcall*)(HANDLE, void*, ULONG);
using FnFlushQueue = BOOLEAN(__stdcall*)(HANDLE);
using FnGetFeature = BOOLEAN(__stdcall*)(HANDLE, void*, ULONG);
using FnSetFeature = BOOLEAN(__stdcall*)(HANDLE, void*, ULONG);

struct HidApi {
    HMODULE mod = nullptr;
    FnGetHidGuid getHidGuid = nullptr;
    FnGetAttributes getAttributes = nullptr;
    FnGetPreparsedData getPreparsedData = nullptr;
    FnFreePreparsedData freePreparsedData = nullptr;
    FnGetCaps getCaps = nullptr;
    FnGetProductString getProductString = nullptr;
    FnFlushQueue flushQueue = nullptr;
    FnGetFeature getFeature = nullptr;
    FnSetFeature setFeature = nullptr;

    HidApi() : mod(LoadLibraryExW(L"hid.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
    {
        if (!mod)
            return;
        getHidGuid = reinterpret_cast<FnGetHidGuid>(GetProcAddress(mod, "HidD_GetHidGuid"));
        getAttributes = reinterpret_cast<FnGetAttributes>(GetProcAddress(mod, "HidD_GetAttributes"));
        getPreparsedData = reinterpret_cast<FnGetPreparsedData>(GetProcAddress(mod, "HidD_GetPreparsedData"));
        freePreparsedData = reinterpret_cast<FnFreePreparsedData>(GetProcAddress(mod, "HidD_FreePreparsedData"));
        getCaps = reinterpret_cast<FnGetCaps>(GetProcAddress(mod, "HidP_GetCaps"));
        getProductString = reinterpret_cast<FnGetProductString>(GetProcAddress(mod, "HidD_GetProductString"));
        flushQueue = reinterpret_cast<FnFlushQueue>(GetProcAddress(mod, "HidD_FlushQueue"));
        getFeature = reinterpret_cast<FnGetFeature>(GetProcAddress(mod, "HidD_GetFeature"));
        setFeature = reinterpret_cast<FnSetFeature>(GetProcAddress(mod, "HidD_SetFeature"));
        if (!getHidGuid || !getAttributes || !getPreparsedData || !freePreparsedData || !getCaps || !getProductString || !flushQueue || !getFeature ||
            !setFeature) {
            FreeLibrary(mod);
            mod = nullptr;
        }
    }
    ~HidApi()
    {
        if (mod)
            FreeLibrary(mod);
    }
    HidApi(const HidApi&) = delete;
    HidApi& operator=(const HidApi&) = delete;
    explicit operator bool() const { return mod != nullptr; }
};

struct HandleCloser {
    void operator()(HANDLE h) const noexcept
    {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
};

struct DevInfoCloser {
    void operator()(HDEVINFO set) const noexcept
    {
        if (set && set != INVALID_HANDLE_VALUE)
            SetupDiDestroyDeviceInfoList(set);
    }
};

using UniqueHandle = std::unique_ptr<void, HandleCloser>;
using UniqueDevInfo = std::unique_ptr<void, DevInfoCloser>;

UniqueHandle WrapHandle(HANDLE h) { return UniqueHandle(h == INVALID_HANDLE_VALUE ? nullptr : h); }

struct UniquePreparsed {
    const HidApi& api;
    void* data = nullptr;
    explicit UniquePreparsed(const HidApi& a) : api(a) {}
    ~UniquePreparsed()
    {
        if (data && api.freePreparsedData)
            api.freePreparsedData(data);
    }
    UniquePreparsed(const UniquePreparsed&) = delete;
    UniquePreparsed& operator=(const UniquePreparsed&) = delete;
};

struct HidColl {
    std::wstring path;
    std::wstring product;
    uint16_t vid = 0;
    uint16_t pid = 0;
    uint16_t page = 0;
    uint16_t usage = 0;
    uint16_t inLen = 0;
    uint16_t outLen = 0;
    uint16_t featLen = 0;
};

std::wstring ToLower(std::wstring s)
{
    for (wchar_t& ch : s)
        ch = static_cast<wchar_t>(std::towlower(ch));
    return s;
}

bool ContainsInsensitive(const std::wstring& haystack, std::wstring_view needle)
{
    const std::wstring low = ToLower(haystack);
    return low.find(needle) != std::wstring::npos;
}

std::wstring Hex4(uint16_t v)
{
    constexpr std::wstring_view kDigits = L"0123456789abcdef";
    std::wstring out(4, L'0');
    for (int shift = 12, idx = 0; shift >= 0; shift -= 4, ++idx)
        out[static_cast<size_t>(idx)] = kDigits[(v >> shift) & 0xFU];
    return out;
}

// ATRIUM_HID_DEBUG=1 turns on a raw dump of every request and reply, so a report whose bytes do not
// mean what the decoder assumes can be matched against the vendor utility's own reading. Read per
// call, not cached, so the switch works without restarting the shell.
bool BatteryTraceEnabled()
{
    std::array<wchar_t, 8> value{};
    const DWORD n = GetEnvironmentVariableW(L"ATRIUM_HID_DEBUG", value.data(), static_cast<DWORD>(value.size()));
    return n > 0 && n < value.size() && std::wstring_view(value.data(), n) != L"0";
}

void AppendHexBytes(std::wstring& out, const uint8_t* data, size_t len)
{
    constexpr std::wstring_view kDigits = L"0123456789abcdef";
    for (size_t i = 0; i < len; ++i) {
        if (i)
            out.push_back(L' ');
        out.push_back(kDigits[(data[i] >> 4) & 0xFU]);
        out.push_back(kDigits[data[i] & 0xFU]);
    }
}

void TraceReport(const wchar_t* tag, const wchar_t* dir, const uint8_t* data, size_t len, size_t cap)
{
    if (!BatteryTraceEnabled())
        return;
    const size_t shown = len < cap ? len : cap;
    std::wstring hex;
    hex.reserve(shown * 3);
    AppendHexBytes(hex, data, shown);
    if (shown < len)
        hex += L" ...";
    Log(L"hid[%s] %s %u/%u: %s", tag, dir, static_cast<unsigned>(shown), static_cast<unsigned>(len), hex.c_str());
}

void TraceVerdict(const wchar_t* tag, const std::optional<std::pair<int, bool>>& res)
{
    if (!BatteryTraceEnabled())
        return;
    if (res)
        Log(L"hid[%s] -> %d%% charging=%d", tag, res->first, res->second ? 1 : 0);
    else
        Log(L"hid[%s] -> no reply", tag);
}

std::wstring Trim(std::wstring s)
{
    while (!s.empty() && std::iswspace(s.front()))
        s.erase(s.begin());
    while (!s.empty() && std::iswspace(s.back()))
        s.pop_back();
    return s;
}

std::wstring WideFromUtf8(std::string_view utf8)
{
    if (utf8.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0)
        return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
    return out;
}

BluetoothKind KindFromJsonString(const std::wstring& k)
{
    if (k == L"mouse")
        return BluetoothKind::Mouse;
    if (k == L"keyboard")
        return BluetoothKind::Keyboard;
    if (k == L"headset")
        return BluetoothKind::Headset;
    if (k == L"gamepad")
        return BluetoothKind::Gamepad;
    if (k == L"phone")
        return BluetoothKind::Phone;
    return BluetoothKind::Other;
}

bool WriteReportTimed(HANDLE h, const std::vector<uint8_t>& req)
{
    UniqueHandle evt = WrapHandle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!evt)
        return false;
    OVERLAPPED ov{};
    ov.hEvent = evt.get();
    DWORD written = 0;
    if (WriteFile(h, req.data(), static_cast<DWORD>(req.size()), &written, &ov))
        return true;
    if (GetLastError() != ERROR_IO_PENDING)
        return false;
    DWORD transferred = 0;
    if (GetOverlappedResultEx(h, &ov, &transferred, kHidIoTimeoutMs, FALSE))
        return true;
    CancelIoEx(h, &ov);
    return false;
}

bool ReadReportTimed(HANDLE h, std::vector<uint8_t>& buf, DWORD timeoutMs)
{
    UniqueHandle evt = WrapHandle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!evt)
        return false;
    OVERLAPPED ov{};
    ov.hEvent = evt.get();
    DWORD read = 0;
    if (ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &read, &ov))
        return read > 0;
    if (GetLastError() != ERROR_IO_PENDING)
        return false;
    DWORD transferred = 0;
    if (GetOverlappedResultEx(h, &ov, &transferred, timeoutMs, FALSE))
        return transferred > 0;
    CancelIoEx(h, &ov);
    return false;
}

std::vector<HidColl> EnumerateHidCollections(const HidApi& api)
{
    if (!api)
        return {};
    GUID hidGuid{};
    api.getHidGuid(&hidGuid);
    HDEVINFO set = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        return {};
    UniqueDevInfo guard(set);

    std::vector<HidColl> out;
    SP_DEVICE_INTERFACE_DATA did{};
    did.cbSize = sizeof(did);
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hidGuid, i, &did); ++i) {
        DWORD req = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &did, nullptr, 0, &req, nullptr);
        if (req < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || req > 4096)
            continue;
        std::vector<uint8_t> detBuf(req);
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detBuf.data());
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &did, det, req, nullptr, nullptr))
            continue;

        UniqueHandle h = WrapHandle(CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!h)
            continue;
        HiddAttributes attr{};
        if (!api.getAttributes(h.get(), &attr))
            continue;
        UniquePreparsed pp(api);
        HidpCaps caps{};
        if (!api.getPreparsedData(h.get(), &pp.data) || api.getCaps(pp.data, &caps) != kHidpStatusSuccess)
            continue;
        std::array<wchar_t, 128> prodBuf{};
        std::wstring prod;
        if (api.getProductString(h.get(), prodBuf.data(), static_cast<ULONG>(prodBuf.size() * sizeof(wchar_t))))
            prod = Trim(prodBuf.data());

        HidColl c;
        c.path = det->DevicePath;
        c.product = std::move(prod);
        c.vid = attr.vendorId;
        c.pid = attr.productId;
        c.page = caps.usagePage;
        c.usage = caps.usage;
        c.inLen = caps.inputReportByteLength;
        c.outLen = caps.outputReportByteLength;
        c.featLen = caps.featureReportByteLength;
        out.push_back(std::move(c));
    }
    return out;
}

UniqueHandle OpenHidRw(const std::wstring& path)
{
    const HANDLE raw =
        CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    return WrapHandle(raw);
}

std::optional<std::pair<int, bool>> QueryMchoseG3(const HidApi& api, const HidColl& c)
{
    UniqueHandle h = OpenHidRw(c.path);
    if (!h)
        return std::nullopt;
    api.flushQueue(h.get());
    const std::wstring tag = L"g3:" + Hex4(c.pid);
    std::vector<uint8_t> req(c.outLen, 0);
    constexpr std::array<uint8_t, 9> kFrame = {0x00, 0x55, 0x30, 0xA5, 0x0B, 0x2E, 0x01, 0x01, 0x01};
    std::ranges::copy(kFrame, req.begin());
    if (!WriteReportTimed(h.get(), req)) {
        TraceVerdict(tag.c_str(), std::nullopt);
        return std::nullopt;
    }
    TraceReport(tag.c_str(), L"tx", req.data(), req.size(), 12);
    std::vector<uint8_t> inBuf(c.inLen, 0);
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (!ReadReportTimed(h.get(), inBuf, kHidIoTimeoutMs))
            break;
        TraceReport(tag.c_str(), L"rx", inBuf.data(), inBuf.size(), 40);
        if (auto res = DecodeMchoseG3Reply(inBuf.data(), inBuf.size())) {
            TraceVerdict(tag.c_str(), res);
            return res;
        }
    }
    TraceVerdict(tag.c_str(), std::nullopt);
    return std::nullopt;
}

std::optional<std::pair<int, bool>> QueryMchoseGlw(const HidApi& api, const HidColl& c)
{
    UniqueHandle h = OpenHidRw(c.path);
    if (!h)
        return std::nullopt;
    api.flushQueue(h.get());
    const std::wstring tag = L"glw:" + Hex4(c.pid);
    std::vector<uint8_t> req(c.outLen, 0);
    constexpr std::array<uint8_t, 9> kFrame = {0x00, 0x55, 0x05, 0x00, 0x38, 0x38, 0x00, 0x00, 0x00};
    std::ranges::copy(kFrame, req.begin());
    if (!WriteReportTimed(h.get(), req)) {
        TraceVerdict(tag.c_str(), std::nullopt);
        return std::nullopt;
    }
    TraceReport(tag.c_str(), L"tx", req.data(), req.size(), 12);
    std::vector<uint8_t> inBuf(c.inLen, 0);
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (!ReadReportTimed(h.get(), inBuf, kHidIoTimeoutMs))
            break;
        // The level byte sits at payload[32], past the head a short read shows: dump the whole frame.
        TraceReport(tag.c_str(), L"rx", inBuf.data(), inBuf.size(), 48);
        if (auto res = DecodeMchoseGlwReply(inBuf.data(), inBuf.size())) {
            TraceVerdict(tag.c_str(), res);
            return res;
        }
    }
    TraceVerdict(tag.c_str(), std::nullopt);
    return std::nullopt;
}

std::optional<std::pair<int, bool>> QueryMchoseFeature(const HidApi& api, const HidColl& c, uint8_t reportId, bool isA5Ultra)
{
    UniqueHandle h = OpenHidRw(c.path);
    if (!h)
        return std::nullopt;
    const std::wstring tag = std::wstring(L"feature:") + Hex4(reportId);
    std::vector<uint8_t> feat(c.featLen, 0xFF);
    feat[0] = reportId;
    feat[1] = static_cast<uint8_t>(0x06 ^ 0xFF);
    if (!api.setFeature(h.get(), feat.data(), static_cast<ULONG>(feat.size()))) {
        TraceVerdict(tag.c_str(), std::nullopt);
        return std::nullopt;
    }
    TraceReport(tag.c_str(), L"tx", feat.data(), feat.size(), 16);

    UniqueHandle waitEvt = WrapHandle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (waitEvt)
        WaitForSingleObject(waitEvt.get(), 12);

    std::vector<uint8_t> reply(c.featLen, 0);
    reply[0] = reportId;
    if (!api.getFeature(h.get(), reply.data(), static_cast<ULONG>(reply.size()))) {
        TraceVerdict(tag.c_str(), std::nullopt);
        return std::nullopt;
    }
    TraceReport(tag.c_str(), L"rx", reply.data(), reply.size(), 16);
    const auto res = DecodeMchoseFeatureReply(reply.data(), reply.size(), isA5Ultra);
    TraceVerdict(tag.c_str(), res);
    return res;
}

void PollMchoseG3(const HidApi& api, const std::vector<HidColl>& colls, std::vector<HidBatteryReading>& out, std::set<uint32_t>& claimedVidPid)
{
    const std::wstring key = L"mchose:g3v2";
    for (uint16_t pid : {kPidG3Cable, kPidG3Receiver}) {
        const uint32_t vp = (static_cast<uint32_t>(kVidMchose) << 16) | pid;
        if (claimedVidPid.contains(vp))
            continue;
        bool hasMatchingColl = false;
        std::optional<std::pair<int, bool>> reading;
        for (const HidColl& c : colls) {
            if (c.vid == kVidMchose && c.pid == pid && c.page == 0xFF01 && c.usage == 0x0010 && c.outLen >= 65 && c.inLen >= 65) {
                hasMatchingColl = true;
                if (!reading)
                    reading = QueryMchoseG3(api, c);
            }
        }
        if (!hasMatchingColl)
            continue;
        claimedVidPid.insert(vp);
        const bool alreadyAdded = std::ranges::any_of(out, [&](const HidBatteryReading& r) { return r.key == key; });
        if (alreadyAdded)
            continue;
        if (pid == kPidG3Cable && !reading)
            continue; // receiver may still answer below

        HidBatteryReading r;
        r.key = key;
        r.name = L"MCHOSE G3 V2";
        r.kind = BluetoothKind::Mouse;
        r.present = true;
        if (reading) {
            r.percent = reading->first;
            r.charging = reading->second || (pid == kPidG3Cable);
        } else {
            r.percent = -1;
        }
        out.push_back(std::move(r));
    }
}

void PollMchoseGlwKeyboards(const HidApi& api, const std::vector<HidColl>& colls, std::vector<HidBatteryReading>& out, std::set<uint32_t>& claimedVidPid)
{
    for (uint16_t pid : {kPidGlwKeyboard, kPidMix87Keyboard}) {
        const uint32_t vp = (static_cast<uint32_t>(kVidMchose) << 16) | pid;
        if (claimedVidPid.contains(vp))
            continue;
        const HidColl* target = nullptr;
        for (const HidColl& c : colls) {
            if (c.vid != kVidMchose || c.pid != pid || c.outLen < 65 || c.inLen < 65)
                continue;
            if ((c.page == 0x0001 && c.usage == 0x0000) || (c.page == 0xFF31 && c.usage == 0x0074)) {
                target = &c;
                if (c.page == 0x0001)
                    break;
            }
        }
        if (!target)
            continue;
        const std::wstring fallback = pid == kPidMix87Keyboard ? L"MCHOSE Mix 87-III" : L"MCHOSE Keyboard";
        const std::wstring name = CleanHidProductName(target->product, fallback);
        if (ContainsInsensitive(name, L"k87s"))
            continue;
        claimedVidPid.insert(vp);
        const std::optional<std::pair<int, bool>> res = QueryMchoseGlw(api, *target);
        HidBatteryReading r;
        r.key = L"mchose:" + Hex4(kVidMchose) + L":" + Hex4(pid);
        r.name = name;
        r.kind = BluetoothKind::Keyboard;
        r.present = true;
        if (res) {
            r.percent = res->first;
            r.charging = res->second;
        }
        out.push_back(std::move(r));
    }
}

bool MatchesMchoseFeatureTarget(const HidColl& c, bool& outIsA5Ultra)
{
    outIsA5Ultra = false;
    if (c.page != 0xFF01 || c.usage != 0x0001 || c.featLen < 13)
        return false;
    if (c.vid == kVidMchoseAlt)
        return true;
    if (c.vid == kVidMchose) {
        return c.pid == 0x100C || c.pid == 0x100B || c.pid == 0x100A || c.pid == 0x1001 || c.pid == 0x1012;
    }
    if (c.vid == kVidA5V2Ultra)
        return c.pid == 0x1101 || c.pid == 0x1102;
    if (c.vid == kVidA5Ultra && c.pid == kPidA5Ultra) {
        if (ContainsInsensitive(c.product, L"a5 ultra") || ContainsInsensitive(c.product, L"g3 mouse 8k")) {
            outIsA5Ultra = true;
            return true;
        }
    }
    return false;
}

void PollMchoseFeatureMice(const HidApi& api, const std::vector<HidColl>& colls, std::vector<HidBatteryReading>& out, std::set<uint32_t>& claimedVidPid)
{
    for (const HidColl& c : colls) {
        bool isA5Ultra = false;
        if (!MatchesMchoseFeatureTarget(c, isA5Ultra))
            continue;
        const uint32_t vp = (static_cast<uint32_t>(c.vid) << 16) | c.pid;
        if (claimedVidPid.contains(vp))
            continue;
        claimedVidPid.insert(vp);

        std::optional<std::pair<int, bool>> res = QueryMchoseFeature(api, c, isA5Ultra ? 0x11 : 0x12, isA5Ultra);
        if (!res && !isA5Ultra)
            res = QueryMchoseFeature(api, c, 0x11, false);

        HidBatteryReading r;
        r.key = L"mchose:" + Hex4(c.vid) + L":" + Hex4(c.pid);
        r.name = CleanHidProductName(c.product, L"MCHOSE Mouse");
        r.kind = BluetoothKind::Mouse;
        r.present = true;
        if (res) {
            r.percent = res->first;
            r.charging = res->second;
        }
        out.push_back(std::move(r));
    }
}

std::wstring FindBatteryHubJsonExe()
{
    std::vector<std::wstring> candidates;
    if (const std::wstring exe = ModulePath(nullptr); !exe.empty()) {
        if (const size_t slash = exe.find_last_of(L"\\/"); slash != std::wstring::npos)
            candidates.push_back(exe.substr(0, slash) + L"\\batteryhub-json.exe");
    }
    PWSTR localApp = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localApp)) && localApp) {
        candidates.push_back(std::wstring(localApp) + L"\\Programs\\BatteryHub\\Taskbar\\batteryhub-json.exe");
        CoTaskMemFree(localApp);
    }
    for (const std::wstring& path : candidates) {
        const DWORD attrs = GetFileAttributesW(path.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
            return path;
    }
    return {};
}

int KindSortRank(BluetoothKind kind)
{
    switch (kind) {
    case BluetoothKind::Mouse: return 0;
    case BluetoothKind::Keyboard: return 1;
    case BluetoothKind::Headset: return 2;
    case BluetoothKind::Gamepad: return 3;
    case BluetoothKind::Pen: return 4;
    case BluetoothKind::Phone: return 5;
    default: return 6;
    }
}

void UpsertHidReading(const HidBatteryReading& r, std::map<std::wstring, BluetoothBattery>& byKey, std::set<std::wstring>& activeKeys,
                      std::map<std::wstring, BluetoothBattery>& sleepCache)
{
    if (r.key.empty() || r.name.empty())
        return;
    activeKeys.insert(r.key);
    if (r.percent >= 0) {
        BluetoothBattery entry{r.name, r.kind, std::clamp(r.percent, 0, 100), r.charging, false, r.key};
        sleepCache[r.key] = entry;
        byKey[r.key] = std::move(entry);
        return;
    }
    if (!r.present)
        return;
    if (auto it = sleepCache.find(r.key); it != sleepCache.end()) {
        BluetoothBattery cached = it->second;
        cached.name = r.name;
        cached.kind = r.kind;
        cached.charging = false;
        cached.asleep = true;
        cached.key = r.key;
        byKey[r.key] = std::move(cached);
    }
}

} // namespace

std::wstring CleanHidProductName(const std::wstring& product, const std::wstring& fallback)
{
    std::wstring s = Trim(product);
    for (std::wstring_view suffix : {L" 2.4G", L" Receiver", L" Dongle", L" 2.4GHz"}) {
        if (s.size() > suffix.size() && ToLower(s.substr(s.size() - suffix.size())) == ToLower(std::wstring(suffix)))
            s = Trim(s.substr(0, s.size() - suffix.size()));
    }
    return s.empty() ? fallback : s;
}

std::optional<std::pair<int, bool>> DecodeMchoseG3Reply(const uint8_t* data, size_t len)
{
    if (!data)
        return std::nullopt;
    if (len >= 65 && data[0] == 0x00) {
        ++data;
        --len;
    }
    if (len < 10 || data[0] != 0xAA || data[1] != 0x30)
        return std::nullopt;
    const int level = static_cast<int>(data[8]);
    if (level < 1 || level > 100)
        return std::nullopt;
    return std::make_pair(level, data[9] == 1);
}

std::optional<std::pair<int, bool>> DecodeMchoseGlwReply(const uint8_t* data, size_t len)
{
    if (!data)
        return std::nullopt;
    if (len >= 65 && data[0] == 0x00) {
        ++data;
        --len;
    }
    constexpr size_t kPayloadOffset = 8;
    constexpr size_t kBatteryIndex = 32;
    if (len < kPayloadOffset + kBatteryIndex + 1 || data[0] != 0xAA || data[1] != 0x05 || data[5] != 0 || data[6] != 0)
        return std::nullopt;
    const size_t size = data[4];
    if (size < kBatteryIndex + 1 || kPayloadOffset + size > len)
        return std::nullopt;
    uint8_t sum = 0;
    for (size_t i = 4; i < 8; ++i)
        sum = static_cast<uint8_t>(sum + data[i]);
    for (size_t i = 0; i < size; ++i)
        sum = static_cast<uint8_t>(sum + data[kPayloadOffset + i]);
    if (sum != data[3])
        return std::nullopt;
    const uint8_t b = data[kPayloadOffset + kBatteryIndex];
    const int level = static_cast<int>(b & 0x7F);
    if (level > 100)
        return std::nullopt;
    return std::make_pair(level, (b & 0x80) != 0);
}

std::optional<std::pair<int, bool>> DecodeMchoseFeatureReply(const uint8_t* data, size_t len, bool isA5Ultra)
{
    if (!data || len < 13)
        return std::nullopt;
    if (data[0] != 0x11 && data[0] != 0x12)
        return std::nullopt;
    if (isA5Ultra && data[0] != 0x11)
        return std::nullopt;
    if (data[1] != static_cast<uint8_t>(0x06 ^ 0xFF))
        return std::nullopt;
    const auto payload = std::span(data, len).subspan(2, 11);
    if (std::ranges::all_of(payload, [](uint8_t b) { return (b ^ 0xFF) == 0; }))
        return std::make_pair(-1, false);
    const auto vid = static_cast<uint16_t>((data[2] ^ 0xFF) | ((data[3] ^ 0xFF) << 8));
    if (isA5Ultra) {
        if (vid != 0x0001 && vid != 0x0BDA)
            return std::nullopt;
        const auto pid = static_cast<uint16_t>((data[4] ^ 0xFF) | ((data[5] ^ 0xFF) << 8));
        if (pid != kPidA5Ultra)
            return std::nullopt;
    } else if (vid != kVidMchose && vid != kVidMchoseAlt && vid != kVidA5V2Ultra) {
        return std::nullopt;
    }
    const int level = static_cast<int>(data[11] ^ 0xFF);
    if (isA5Ultra && level == 0)
        return std::make_pair(-1, false);
    if (level > 100)
        return std::nullopt;
    const uint8_t flags = static_cast<uint8_t>(data[10] ^ 0xFF);
    const uint8_t charge = static_cast<uint8_t>(data[12] ^ 0xFF);
    const bool charging = charge != 0 || flags == 0;
    return std::make_pair(level, charging);
}

std::vector<HidBatteryReading> ParseBatteryHubJson(const std::wstring& utf16Json)
{
    std::vector<HidBatteryReading> out;
    try {
        json::JsonArray arr = nullptr;
        if (!json::JsonArray::TryParse(winrt::hstring(utf16Json), arr))
            return out;
        for (const auto& item : arr) {
            if (item.ValueType() != json::JsonValueType::Object)
                continue;
            const json::JsonObject obj = item.GetObject();
            const std::wstring key(obj.GetNamedString(L"key", L""));
            const std::wstring name(obj.GetNamedString(L"name", L""));
            if (key.empty() || name.empty())
                continue;
            const bool connected = obj.GetNamedBoolean(L"connected", true);
            const bool asleep = obj.GetNamedBoolean(L"asleep", false);
            const int percent = static_cast<int>(obj.GetNamedNumber(L"percent", -1));
            if (!connected && !asleep && percent < 0)
                continue;
            HidBatteryReading r;
            r.key = key;
            r.name = CleanHidProductName(name, name);
            r.kind = KindFromJsonString(std::wstring(obj.GetNamedString(L"kind", L"other")));
            r.percent = asleep && percent < 0 ? -1 : std::clamp(percent, -1, 100);
            r.charging = obj.GetNamedBoolean(L"charging", false);
            r.present = connected || asleep;
            out.push_back(std::move(r));
        }
    } catch (const winrt::hresult_error&) {
    }
    return out;
}

std::vector<HidBatteryReading> ReadHidBatteries()
{
    const HidApi api;
    const std::vector<HidColl> colls = EnumerateHidCollections(api);
    std::vector<HidBatteryReading> out;
    std::set<uint32_t> claimedVidPid;
    PollMchoseG3(api, colls, out, claimedVidPid);
    PollMchoseGlwKeyboards(api, colls, out, claimedVidPid);
    PollMchoseFeatureMice(api, colls, out, claimedVidPid);
    if (BatteryTraceEnabled()) {
        Log(L"hid: %u collections, %u readings", static_cast<unsigned>(colls.size()), static_cast<unsigned>(out.size()));
        for (const HidBatteryReading& r : out)
            Log(L"hid: %s -> %d%% charging=%d present=%d", r.name.c_str(), r.percent, r.charging ? 1 : 0, r.present ? 1 : 0);
    }
    return out;
}

std::vector<HidBatteryReading> ReadOptionalBatteryHubJson()
{
    const std::wstring exePath = FindBatteryHubJsonExe();
    if (exePath.empty())
        return {};
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE readRaw = nullptr, writeRaw = nullptr;
    if (!CreatePipe(&readRaw, &writeRaw, &sa, 0))
        return {};
    UniqueHandle pipeRead = WrapHandle(readRaw), pipeWrite = WrapHandle(writeRaw);
    SetHandleInformation(pipeRead.get(), HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = pipeWrite.get();
    si.hStdError = pipeWrite.get();

    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + exePath + L"\"";
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return {};
    UniqueHandle proc = WrapHandle(pi.hProcess), th = WrapHandle(pi.hThread);
    pipeWrite.reset();

    std::string raw;
    std::array<char, 4096> buf{};
    DWORD bytes = 0;
    DWORD avail = 0;
    const ULONGLONG deadline = GetTickCount64() + kJsonHelperTimeoutMs;
    for (;;) {
        avail = 0;
        if (PeekNamedPipe(pipeRead.get(), nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            if (ReadFile(pipeRead.get(), buf.data(), static_cast<DWORD>(buf.size()), &bytes, nullptr) && bytes > 0)
                raw.append(buf.data(), bytes);
            continue;
        }
        if (WaitForSingleObject(proc.get(), 20) == WAIT_OBJECT_0)
            break;
        if (GetTickCount64() >= deadline) {
            TerminateProcess(proc.get(), 1);
            break;
        }
    }
    while (PeekNamedPipe(pipeRead.get(), nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        if (!ReadFile(pipeRead.get(), buf.data(), static_cast<DWORD>(buf.size()), &bytes, nullptr) || bytes == 0)
            break;
        raw.append(buf.data(), bytes);
    }
    return ParseBatteryHubJson(WideFromUtf8(raw));
}

std::vector<BluetoothBattery> MergePeripheralBatteries(const std::vector<BluetoothBattery>& bt, const std::vector<HidBatteryReading>& hid,
                                                       const std::vector<HidBatteryReading>& extraJson, std::map<std::wstring, BluetoothBattery>& sleepCache)
{
    std::map<std::wstring, BluetoothBattery> byKey;
    std::set<std::wstring> activeKeys;

    for (const HidBatteryReading& r : hid)
        UpsertHidReading(r, byKey, activeKeys, sleepCache);
    for (const HidBatteryReading& r : extraJson) {
        if (!byKey.contains(r.key))
            UpsertHidReading(r, byKey, activeKeys, sleepCache);
    }

    for (const BluetoothBattery& b : bt) {
        if (b.name.empty())
            continue;
        const std::wstring btKey = b.key.empty() ? (L"bt:" + ToLower(b.name)) : b.key;
        const std::wstring lowName = ToLower(b.name);
        const bool shadowedByHid = std::ranges::any_of(byKey, [&](const auto& kv) { return ToLower(kv.second.name) == lowName; });
        if (shadowedByHid)
            continue;
        activeKeys.insert(btKey);
        BluetoothBattery item = b;
        item.key = btKey;
        sleepCache[btKey] = item;
        byKey[btKey] = std::move(item);
    }

    for (auto it = sleepCache.begin(); it != sleepCache.end();) {
        if (!activeKeys.contains(it->first))
            it = sleepCache.erase(it);
        else
            ++it;
    }

    std::vector<BluetoothBattery> out;
    out.reserve(byKey.size());
    for (auto& kv : byKey)
        out.push_back(std::move(kv.second));
    std::ranges::sort(out, [](const BluetoothBattery& a, const BluetoothBattery& b) {
        const int ra = KindSortRank(a.kind), rb = KindSortRank(b.kind);
        if (ra != rb)
            return ra < rb;
        return a.name < b.name;
    });
    return out;
}

} // namespace atrium

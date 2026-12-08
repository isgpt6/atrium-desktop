#include "shell/ddc_brightness.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace atrium {
namespace {

constexpr BYTE kBrightnessVcp = 0x10;
constexpr size_t kEdidDescriptorStart = 54, kEdidDescriptorSize = 18, kEdidDescriptors = 4;
constexpr size_t kEdidModelOffset = 5, kEdidModelLength = 13;

// dxva2.dll, loaded on first use: a machine without it simply has no DDC/CI to offer. The physical
// monitor structure mirrors PHYSICAL_MONITOR, so the SDK header is not needed and neither is a lib.
struct PhysicalMonitor {
    HANDLE handle = nullptr;
    wchar_t description[128] = {};
};

struct Dxva2Api {
    using FnCount = BOOL(WINAPI*)(HMONITOR, LPDWORD);
    using FnOpen = BOOL(WINAPI*)(HMONITOR, DWORD, PhysicalMonitor*);
    using FnGet = BOOL(WINAPI*)(HANDLE, BYTE, LPDWORD, LPDWORD, LPDWORD);
    using FnSet = BOOL(WINAPI*)(HANDLE, BYTE, DWORD);
    using FnDestroy = BOOL(WINAPI*)(HANDLE);

    HMODULE mod = nullptr;
    FnCount count = nullptr;
    FnOpen open = nullptr;
    FnGet getVcp = nullptr;
    FnSet setVcp = nullptr;
    FnDestroy destroy = nullptr;

    Dxva2Api() : mod(LoadLibraryExW(L"dxva2.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
    {
        if (!mod)
            return;
        count = reinterpret_cast<FnCount>(GetProcAddress(mod, "GetNumberOfPhysicalMonitorsFromHMONITOR"));
        open = reinterpret_cast<FnOpen>(GetProcAddress(mod, "GetPhysicalMonitorsFromHMONITOR"));
        getVcp = reinterpret_cast<FnGet>(GetProcAddress(mod, "GetVCPFeatureAndVCPFeatureReply"));
        setVcp = reinterpret_cast<FnSet>(GetProcAddress(mod, "SetVCPFeature"));
        destroy = reinterpret_cast<FnDestroy>(GetProcAddress(mod, "DestroyPhysicalMonitor"));
        if (!count || !open || !getVcp || !setVcp || !destroy) {
            FreeLibrary(mod);
            mod = nullptr;
        }
    }

    bool Valid() const { return mod != nullptr; }
};

const Dxva2Api& Api()
{
    static const Dxva2Api kApi;
    return kApi;
}

// Enumerating and writing land on different workers, and one panel answers a single request at a
// time: the reads and writes take turns here rather than racing on the I2C bus.
std::mutex& DdcLock()
{
    static std::mutex lock;
    return lock;
}

// A level is always reported as a percentage of the display's own range: panels disagree on whether
// the top of the range is 100 or 255.
int PercentOf(DWORD current, DWORD maximum)
{
    const DWORD clamped = std::min(current, maximum);
    return int(std::lround(double(clamped) * 100.0 / double(maximum)));
}

int ReadPercent(const Dxva2Api& api, HANDLE handle)
{
    DWORD type = 0, current = 0, maximum = 0;
    if (!api.getVcp(handle, kBrightnessVcp, &type, &current, &maximum) || maximum == 0)
        return -1;
    return PercentOf(current, maximum);
}

// The monitor's device instance path, which survives a reconnect: "\\.\DISPLAY2" does not. Only the
// interface name spells the key the EDID sits under; asking without it yields a compatible-id path
// ("MONITOR\AOC2415\{class guid}\0001") that exists nowhere below HKLM\SYSTEM\...\Enum, so the read
// came back empty and every external display fell back to the generic title.
std::wstring DeviceIdOf(const std::wstring& deviceName)
{
    DISPLAY_DEVICEW named{};
    named.cb = sizeof(named);
    if (EnumDisplayDevicesW(deviceName.c_str(), 0, &named, EDD_GET_DEVICE_INTERFACE_NAME)) {
        if (const std::wstring path = MonitorInstancePath(named.DeviceID); !path.empty())
            return path;
    }
    DISPLAY_DEVICEW plain{};
    plain.cb = sizeof(plain);
    if (EnumDisplayDevicesW(deviceName.c_str(), 0, &plain, 0) && plain.DeviceID[0] != L'\0')
        return plain.DeviceID;
    return deviceName;
}

std::vector<uint8_t> ReadEdid(const std::wstring& deviceId)
{
    const std::wstring path = L"SYSTEM\\CurrentControlSet\\Enum\\" + deviceId + L"\\Device Parameters";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return {};
    DWORD type = 0, size = 0;
    std::vector<uint8_t> bytes;
    if (RegQueryValueExW(key, L"EDID", nullptr, &type, nullptr, &size) == ERROR_SUCCESS && type == REG_BINARY && size >= 128) {
        bytes.resize(size);
        if (RegQueryValueExW(key, L"EDID", nullptr, nullptr, bytes.data(), &size) != ERROR_SUCCESS)
            bytes.clear();
    }
    RegCloseKey(key);
    return bytes;
}

wchar_t EdidLetter(unsigned value) { return value >= 1 && value <= 26 ? wchar_t(L'A' + wchar_t(value) - 1) : L'\0'; }

// "AOC 24G15" where the EDID says so, empty otherwise: the caller falls back to its own wording.
std::wstring DisplayName(const std::wstring& deviceId)
{
    const std::vector<uint8_t> edid = ReadEdid(deviceId);
    const std::wstring model = EdidModelName(edid.data(), edid.size());
    if (model.empty())
        return {};
    const std::wstring vendor = EdidVendor(edid.data(), edid.size());
    return vendor.empty() ? model : vendor + L" " + model;
}

struct EnumState {
    const Dxva2Api* api = nullptr;
    std::vector<DdcDisplay> found;
};

BOOL CALLBACK CollectMonitors(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto* state = reinterpret_cast<EnumState*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, reinterpret_cast<LPMONITORINFO>(&info)))
        return TRUE;
    DWORD count = 0;
    if (!state->api->count(monitor, &count) || count == 0)
        return TRUE; // virtual, mirrored, or switched off: no hardware to ask
    std::vector<PhysicalMonitor> monitors(count);
    if (!state->api->open(monitor, count, monitors.data()))
        return TRUE;
    int percent = -1;
    for (size_t i = 0; i < monitors.size() && percent < 0; ++i)
        percent = ReadPercent(*state->api, monitors[i].handle);
    for (const PhysicalMonitor& m : monitors)
        state->api->destroy(m.handle);
    if (percent >= 0) {
        const std::wstring id = DeviceIdOf(info.szDevice);
        state->found.push_back({id, DisplayName(id), percent});
    }
    return TRUE;
}

struct MonitorMatch {
    const std::wstring* id = nullptr;
    HMONITOR monitor = nullptr;
};

BOOL CALLBACK MatchMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto* match = reinterpret_cast<MonitorMatch*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, reinterpret_cast<LPMONITORINFO>(&info)) || DeviceIdOf(info.szDevice) != *match->id)
        return TRUE;
    match->monitor = monitor;
    return FALSE;
}

// Writes one handle; false when the display would not tell us its range or refused the write.
bool WriteOne(const Dxva2Api& api, HANDLE handle, int percent, int* applied)
{
    DWORD type = 0, current = 0, maximum = 0;
    if (!api.getVcp(handle, kBrightnessVcp, &type, &current, &maximum) || maximum == 0)
        return false;
    const DWORD raw = DWORD(std::lround(double(percent) * double(maximum) / 100.0));
    if (!api.setVcp(handle, kBrightnessVcp, raw))
        return false;
    if (!applied)
        return true;
    DWORD typeAfter = 0, after = 0, maximumAfter = 0;
    *applied = api.getVcp(handle, kBrightnessVcp, &typeAfter, &after, &maximumAfter) && maximumAfter > 0 ? PercentOf(after, maximumAfter) : percent;
    return true;
}

} // namespace

std::wstring EdidVendor(const uint8_t* data, size_t size)
{
    if (!data || size < 10)
        return {};
    const unsigned packed = (unsigned(data[8]) << 8) | data[9];
    const wchar_t a = EdidLetter((packed >> 10) & 0x1F), b = EdidLetter((packed >> 5) & 0x1F), c = EdidLetter(packed & 0x1F);
    if (!a || !b || !c)
        return {};
    return {a, b, c};
}

std::wstring MonitorInstancePath(const std::wstring& interfaceName)
{
    const size_t slash = interfaceName.find_last_of(L'\\');
    const std::wstring name = slash == std::wstring::npos ? interfaceName : interfaceName.substr(slash + 1);
    const size_t enumerator = name.find(L'#');
    const size_t hardware = enumerator == std::wstring::npos ? std::wstring::npos : name.find(L'#', enumerator + 1);
    const size_t instance = hardware == std::wstring::npos ? std::wstring::npos : name.find(L'#', hardware + 1);
    if (enumerator == std::wstring::npos || hardware == std::wstring::npos || instance == std::wstring::npos)
        return {};
    const std::wstring path = name.substr(0, enumerator) + L"\\" + name.substr(enumerator + 1, hardware - enumerator - 1);
    const std::wstring tail = name.substr(hardware + 1, instance - hardware - 1);
    return path.empty() || tail.empty() ? std::wstring() : path + L"\\" + tail;
}

// The model name lives in the 0xFC descriptor; the panel's own menu shows the same string.
std::wstring EdidModelName(const uint8_t* data, size_t size)
{
    const size_t end = kEdidDescriptorStart + kEdidDescriptors * kEdidDescriptorSize;
    if (!data || size < end)
        return {};
    for (size_t i = 0; i < kEdidDescriptors; ++i) {
        const uint8_t* descriptor = data + kEdidDescriptorStart + i * kEdidDescriptorSize;
        if (descriptor[0] != 0 || descriptor[1] != 0 || descriptor[2] != 0 || descriptor[3] != 0xFC)
            continue;
        std::wstring name;
        for (size_t c = kEdidModelOffset; c < kEdidModelOffset + kEdidModelLength; ++c) {
            if (descriptor[c] == 0x0A || descriptor[c] == 0x00)
                break;
            name.push_back(wchar_t(descriptor[c]));
        }
        while (!name.empty() && name.back() == L' ')
            name.pop_back();
        return name;
    }
    return {};
}

std::vector<DdcDisplay> ListDdcDisplays()
{
    const Dxva2Api& api = Api();
    if (!api.Valid())
        return {};
    const std::lock_guard lock(DdcLock());
    EnumState state{&api, {}};
    EnumDisplayMonitors(nullptr, nullptr, &CollectMonitors, reinterpret_cast<LPARAM>(&state));
    return state.found;
}

bool SetDdcBrightness(const std::wstring& id, int percent, int* applied)
{
    const Dxva2Api& api = Api();
    if (!api.Valid())
        return false;
    const std::lock_guard lock(DdcLock());
    MonitorMatch match{&id, nullptr};
    EnumDisplayMonitors(nullptr, nullptr, &MatchMonitor, reinterpret_cast<LPARAM>(&match));
    if (!match.monitor)
        return false;
    DWORD count = 0;
    if (!api.count(match.monitor, &count) || count == 0)
        return false;
    std::vector<PhysicalMonitor> monitors(count);
    if (!api.open(match.monitor, count, monitors.data()))
        return false;
    const int value = std::clamp(percent, 0, 100);
    bool ok = false;
    for (size_t i = 0; i < monitors.size() && !ok; ++i)
        ok = WriteOne(api, monitors[i].handle, value, applied);
    for (const PhysicalMonitor& m : monitors)
        api.destroy(m.handle);
    return ok;
}

} // namespace atrium

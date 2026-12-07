// The batteries of the Bluetooth and wireless HID peripherals connected now: Windows' kept
// levels (SetupAPI) plus 2.4 GHz USB receiver HID queries and cached sleeping devices, read on
// a worker thread every 30 seconds while any consumer (widget or control centre) is active.
#pragma once

#include <windows.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace atrium {

enum class BluetoothKind { Other, Headset, Gamepad, Keyboard, Mouse, Pen, Phone };

struct BluetoothBattery {
    std::wstring name;
    BluetoothKind kind = BluetoothKind::Other;
    int percent = 0;
    bool charging = false;
    bool asleep = false;
    std::wstring key;
};

class BluetoothBatteries {
public:
    // `message` is posted to `notify` when Latest() changes.
    BluetoothBatteries(HWND notify, UINT message);
    ~BluetoothBatteries();
    BluetoothBatteries(const BluetoothBatteries&) = delete;
    BluetoothBatteries& operator=(const BluetoothBatteries&) = delete;

    void SetActive(bool on);
    void RefreshNow();
    std::vector<BluetoothBattery> Latest();
    bool Read(); // false until the first reading

private:
    void Run();

    HWND notify_;
    UINT message_;
    std::mutex lock_;
    std::condition_variable wake_;
    bool active_ = false, quit_ = false, read_ = false, forceRefresh_ = false;
    std::vector<BluetoothBattery> latest_;
    std::map<std::wstring, BluetoothBattery> sleepCache_;
    std::thread thread_;
};

// Concise label for compact rings ("MCHOSE G3 V2 2.4G" -> "G3 V2").
std::wstring ShortPeripheralName(const std::wstring& fullName);

inline const wchar_t* PeripheralGlyph(BluetoothKind k)
{
    switch (k) {
    case BluetoothKind::Headset: return L"\uE7F6";
    case BluetoothKind::Gamepad: return L"\uE7FC";
    case BluetoothKind::Keyboard: return L"\uE765";
    case BluetoothKind::Mouse: return L"\uE962";
    case BluetoothKind::Pen: return L"\uEDC6";
    case BluetoothKind::Phone: return L"\uE8EA";
    default: return L"\uE702";
    }
}

// The connected devices (Bluetooth + 2.4 GHz HID) that report a battery.
std::vector<BluetoothBattery> ReadBluetoothBatteries();

} // namespace atrium

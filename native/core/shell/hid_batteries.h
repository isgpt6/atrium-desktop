// 2.4 GHz and USB wireless peripheral battery reader over Win32 HID plus optional BatteryHub JSON bridge.
#pragma once

#include "shell/bluetooth_batteries.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace atrium {

struct HidBatteryReading {
    std::wstring key;
    std::wstring name;
    BluetoothKind kind = BluetoothKind::Other;
    int percent = -1; // -1 when the dongle is present but the peripheral is asleep
    bool charging = false;
    bool present = true;
};

std::wstring CleanHidProductName(const std::wstring& product, const std::wstring& fallback);

// MCHOSE G3 V2 (VID 3837, PID 418C cable / 4245 2.4G): vendor FF01:0010 64-byte input/output frames.
std::optional<std::pair<int, bool>> DecodeMchoseG3Reply(const uint8_t* data, size_t len);

// MCHOSE GLW keyboards (G75 V2 / G87 V2 / K99 V3 on 3837:3033, Mix 87-III on 3837:300D): 64-byte GLW frames.
std::optional<std::pair<int, bool>> DecodeMchoseGlwReply(const uint8_t* data, size_t len);

// MCHOSE K7/L7/M7/A7/A5 family XOR-0xFF feature reports (0x12 / 0x11): returns percent (-1 = asleep) and charging.
std::optional<std::pair<int, bool>> DecodeMchoseFeatureReply(const uint8_t* data, size_t len, bool isA5Ultra);

// Parses UTF-16 JSON output from `batteryhub-json.exe` when present as a whole-ecosystem fallback.
std::vector<HidBatteryReading> ParseBatteryHubJson(const std::wstring& utf16Json);

// Enumerates present HID receivers/peripherals and reads live battery levels without blocking on sleeping devices.
std::vector<HidBatteryReading> ReadHidBatteries();

// Merges Bluetooth SetupAPI, native HID, and optional BatteryHub JSON readings, retaining last values while sleeping.
std::vector<BluetoothBattery> MergePeripheralBatteries(const std::vector<BluetoothBattery>& bt,
                                                       const std::vector<HidBatteryReading>& hid,
                                                       const std::vector<HidBatteryReading>& extraJson,
                                                       std::map<std::wstring, BluetoothBattery>& sleepCache);

// Reads optional `batteryhub-json.exe` when available alongside Atrium or in BatteryHub's install directory.
std::vector<HidBatteryReading> ReadOptionalBatteryHubJson();

} // namespace atrium

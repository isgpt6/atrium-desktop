// External monitor brightness over DDC/CI: the VCP 0x10 feature, read and written through the
// physical monitor handles dxva2 hands out for an HMONITOR. A panel that is off, on another input,
// virtual, or set to refuse DDC/CI in its own menu yields no handle at all.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace atrium {

// The three-letter manufacturer id from EDID ("AOC"); empty when the block is too short or the
// letters do not decode.
std::wstring EdidVendor(const uint8_t* data, size_t size);

// The model name from EDID's 0xFC descriptor ("24G15"); empty when no such descriptor is present.
std::wstring EdidModelName(const uint8_t* data, size_t size);

// "\??\DISPLAY#AOC2415#5&37cb5b9b&0&UID4354#{guid}" -> "DISPLAY\AOC2415\5&37cb5b9b&0&UID4354", the
// registry key that carries the monitor's EDID. Empty when the string is not a device interface name.
std::wstring MonitorInstancePath(const std::wstring& interfaceName);

struct DdcDisplay {
    std::wstring id;    // the monitor's device instance path: the same display keeps it across reconnects
    std::wstring name;  // from EDID, e.g. "AOC 24G15"; empty when the EDID carries no model name
    int percent = -1;   // 0..100, -1 when the display did not answer the read
};

// The displays that answer DDC/CI, in Windows' order. Empty means none can be asked: nothing
// plugged in, every panel failing the feature, or dxva2 missing.
std::vector<DdcDisplay> ListDdcDisplays();

// Sets the brightness of the display `id` and reads the level back, since a panel may quantise it.
// `applied` is what the display reports afterwards, or the request when the read-back failed.
bool SetDdcBrightness(const std::wstring& id, int percent, int* applied = nullptr);

} // namespace atrium

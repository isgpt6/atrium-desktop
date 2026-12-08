// The control centre's main page measures (DIP), shared by its parts (control_center.cpp,
// control_modules.cpp) and mirrored by the settings app's StatusScene.
#pragma once

namespace atrium::control {

constexpr float kW = 340, kGap = 10, kTopH = 150, kPad = 14;
constexpr float kPeriphH = 84; // the top peripheral batteries bar when wireless devices are connected
constexpr float kEarbudsH = 108; // the earphones card above it, while a session with them is open
constexpr float kModuleH = 58; // a module's tile (Stage Manager, the system's switches)
constexpr float kRowH = 44;

} // namespace atrium::control

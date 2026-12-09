// The earphones' own control centre, opened by a press on their entry: the model, the three
// batteries and the noise switch — the one control the pair takes. Unlike the card that rises by
// itself when the case opens (a reading that is gone in four seconds), this panel stays until it
// is dismissed, and its switch really asks the device, then shows what it agreed to. It sits above
// the bar, right-aligned with the clock.
#pragma once

#include "motion.h"
#include "shell/earbuds/earbuds_view.h"
#include "ui/surface.h"

#include <windows.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace atrium {

class EarbudsPanel {
public:
    explicit EarbudsPanel(HINSTANCE instance);
    ~EarbudsPanel();
    EarbudsPanel(const EarbudsPanel&) = delete;
    EarbudsPanel& operator=(const EarbudsPanel&) = delete;

    // anchor: the earphones' entry on the bar; bar: the bar's glass shape.
    void Open(earbuds::View view, RECT anchor, RECT bar);
    // A new reading while the panel is up; a pair that dropped takes the panel with it.
    void Update(earbuds::View view);
    void Close();
    bool Visible() const { return surface_.Visible(); }
    ULONGLONG LastClosed() const { return lastClosed_; }
    std::function<void(earbuds::NoiseMode)> onNoise;

private:
    struct Hit {
        D2D1_RECT_F rect;
        std::wstring id;
    };
    void Paint(Canvas& c);
    void PaintBatteries(Canvas& c);
    void PaintNoiseSwitch(Canvas& c);
    bool Message(UINT m, WPARAM w, LPARAM l, LRESULT& result);
    std::wstring HitAt(POINT pt) const;
    void Activate(const std::wstring& id);
    void Place();
    float Hover(Canvas& c, const std::wstring& id, bool on);

    Surface surface_;
    earbuds::View view_;
    RECT anchor_{}, bar_{};
    std::vector<Hit> hits_;
    std::wstring hover_, pressed_;
    bool tracking_ = false;
    ULONGLONG lastClosed_ = 0;
    std::map<std::wstring, motion::Follow> hoverAnim_;
};

} // namespace atrium

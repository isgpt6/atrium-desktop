// Bottom-centered EncoDeck-style connection card for Bluetooth earbuds: rotating cached model
// animation (or crisp fallback artwork), three battery gauges, and direct noise-control pills.
// Decodes video/images only while visible and releases them immediately on Hide.
#pragma once

#include "icon_image.h"
#include "motion.h"
#include "shell/earbuds/earbuds_assets.h"
#include "shell/earbuds/earbuds_video.h"
#include "shell/earbuds/earbuds_view.h"
#include "ui/surface.h"

#include <d2d1_3.h>
#include <winrt/base.h>
#include <windows.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace atrium {

class EarbudsPopup {
public:
    explicit EarbudsPopup(HINSTANCE instance);
    ~EarbudsPopup();
    EarbudsPopup(const EarbudsPopup&) = delete;
    EarbudsPopup& operator=(const EarbudsPopup&) = delete;

    // `bar` is the bar's glass: the card sits centered above the bar at the bottom of the screen.
    // `budsShowcase` renders the two standalone earbuds rotating (e.g. on in-ear detection).
    void Show(earbuds::View view, RECT bar, bool budsShowcase = false);
    // A new reading while the card is up; a pair that dropped takes the card with it.
    void Update(earbuds::View view);
    void Hide();
    bool Visible() const { return surface_.Visible(); }
    ULONGLONG LastHidden() const { return lastHidden_; }

    std::function<void()> onOpen;                     // header/more pressed: opens the control panel
    std::function<void(earbuds::NoiseMode)> onNoise;  // noise pill pressed directly inside the popup

private:
    struct Hit {
        D2D1_RECT_F rect;
        std::wstring id;
    };

    static constexpr UINT_PTR kDwellTimer = 0x4542;
    static constexpr UINT kDwellMs = 5000;

    void LoadAssets();
    void ReleaseAssets();
    void Paint(Canvas& c);
    void PaintMedia(Canvas& c);
    void PaintBudsShowcase(Canvas& c, D2D1_RECT_F box);
    void PaintFallbackArtwork(Canvas& c, D2D1_RECT_F box);
    void PaintBatteries(Canvas& c);
    void PaintNoiseSwitch(Canvas& c);
    bool Message(UINT m, WPARAM w, LPARAM l, LRESULT& result);
    std::wstring HitAt(POINT pt) const;
    void Activate(const std::wstring& id);
    float Hover(Canvas& c, const std::wstring& id, bool on);
    void Place();
    bool PointerOver() const;
    void ResetDwellTimer();

    Surface surface_;
    earbuds::View view_;
    RECT bar_{};
    ULONGLONG lastHidden_ = 0;

    earbuds::EarbudsAssets assets_;
    earbuds::EarbudsVideo video_;
    winrt::com_ptr<ID2D1Bitmap> videoBmp_;
    bool assetsLoaded_ = false;
    bool budsShowcase_ = false;
    IconImage detailImg_, leftImg_, rightImg_, caseImg_;

    std::vector<Hit> hits_;
    std::wstring hover_, pressed_;
    bool tracking_ = false;
    std::map<std::wstring, motion::Follow> hoverAnim_;
};

} // namespace atrium

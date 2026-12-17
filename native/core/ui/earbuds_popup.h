// The earphones' capsule: a pill of the bar's own glass that opens above the bar when the pair is
// worn, carries the two buds' charge, and folds back into a dot when they come out or its three
// seconds are over. Everything in it is drawn: no video and no decoded image, so nothing here can
// take the render path that used to drop the process.
#pragma once

#include "motion.h"
#include "shell/earbuds/earbuds_view.h"
#include "ui/surface.h"

#include <d2d1_3.h>
#include <windows.h>

#include <functional>

namespace atrium {

class EarbudsPopup {
public:
    explicit EarbudsPopup(HINSTANCE instance);
    ~EarbudsPopup();
    EarbudsPopup(const EarbudsPopup&) = delete;
    EarbudsPopup& operator=(const EarbudsPopup&) = delete;

    // `anchor` is the bar's earbuds entry (the black headphone icon that appears while a pair is
    // connected): the capsule springs out of it, unfolding left and right, so it reads as the entry
    // itself blossoming instead of a separate bubble above the bar.
    void Show(earbuds::View view, RECT anchor);
    // A new reading while the capsule is up; a pair that dropped takes it with it.
    void Update(earbuds::View view);
    void Hide();
    bool Visible() const { return surface_.Visible() && !closing_; }
    ULONGLONG LastHidden() const { return lastHidden_; }

    std::function<void()> onOpen;                     // a press on the capsule: opens the control panel
    std::function<void(earbuds::NoiseMode)> onNoise;  // kept for the owner; the capsule has no switch of its own

private:
    static constexpr UINT_PTR kDwellTimer = 0x4542;
    static constexpr UINT_PTR kFoldTimer = 0x4543;
    static constexpr UINT kDwellMs = 3000;
    static constexpr float kDefaultH = 52; // fallback height when the entry's plate is unknown

    void Paint(Canvas& c);
    void PaintBuds(Canvas& c, D2D1_RECT_F box, float alpha);
    void PaintCell(Canvas& c, const earbuds::Cell& cell, float x);
    bool Message(UINT m, WPARAM w, LPARAM l, LRESULT& result);
    void Place();
    void ResetDwellTimer();
    bool PointerOver() const;

    Surface surface_;
    earbuds::View view_;
    RECT anchor_{};       // the bar entry the capsule unfolds from, screen px
    float h_ = kDefaultH; // the capsule's height this frame, content DIP (matches the entry's)
    D2D1_RECT_F shape_{}; // the capsule as it stands this frame, content DIP
    ULONGLONG lastHidden_ = 0;
    bool closing_ = false; // folding back: Visible() is already false
    bool worn_ = false;    // the last reading had the pair in an ear
    float open_ = 0;       // 0: a dot of glass, 1: the whole capsule
    float openV_ = 0;
    double lastMs_ = 0;
};

} // namespace atrium

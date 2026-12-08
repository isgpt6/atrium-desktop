// The card that rises from the bar's end when the earphones' case opens: the model, the three
// batteries and the mode the device is in. Four seconds, then gone; a pointer resting on it holds
// it, and a press opens the control centre. It is a reading only — the noise switch lives on the
// control centre's card — and it decides nothing about whether to appear: the layer that watches
// the link asks for it, and keeps quiet in a fullscreen app or a game as its own settings say.
#pragma once

#include "shell/earbuds/earbuds_view.h"
#include "ui/surface.h"

#include <windows.h>

#include <functional>

namespace atrium {

class EarbudsPopup {
public:
    explicit EarbudsPopup(HINSTANCE instance);
    ~EarbudsPopup();
    EarbudsPopup(const EarbudsPopup&) = delete;
    EarbudsPopup& operator=(const EarbudsPopup&) = delete;

    // `bar` is the bar's glass: the card sits inside it, at its end, as every popup does.
    void Show(earbuds::View view, RECT bar);
    // A new reading while the card is up; a pair that dropped takes the card with it.
    void Update(earbuds::View view);
    void Hide();
    bool Visible() const { return surface_.Visible(); }
    ULONGLONG LastHidden() const { return lastHidden_; }
    std::function<void()> onOpen; // pressed: the caller opens the control centre

private:
    static constexpr UINT_PTR kDwellTimer = 0x4542;
    static constexpr UINT kDwellMs = 4000;

    void Paint(Canvas& c);
    bool Message(UINT m, WPARAM w, LPARAM l, LRESULT& result);
    void Place();
    bool PointerOver() const;

    Surface surface_;
    earbuds::View view_;
    RECT bar_{};
    ULONGLONG lastHidden_ = 0;
};

} // namespace atrium

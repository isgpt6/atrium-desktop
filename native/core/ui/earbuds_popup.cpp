#include "ui/earbuds_popup.h"

#include "localization.h"
#include "ui/popup_theme.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace atrium {

namespace {

// Small on purpose: this is read in passing, not worked in. The same three rings as the control
// centre's card, larger, because here they are the whole card.
constexpr float kW = 284, kH = 184, kPad = 16, kRadius = 16;
constexpr float kRingR = 26, kRingW = 3.8f, kRingY = 88, kCountTop = 116;
constexpr float kPillH = 26;

D2D1_COLOR_F Alpha(D2D1_COLOR_F c, float a) { return D2D1::ColorF(c.r, c.g, c.b, c.a * a); }

} // namespace

EarbudsPopup::EarbudsPopup(HINSTANCE instance) : surface_(instance, L"Atrium Earphones", false)
{
    surface_.paint = [this](Canvas& c) { Paint(c); };
    surface_.message = [this](UINT m, WPARAM w, LPARAM l, LRESULT& r) { return Message(m, w, l, r); };
    surface_.onDismiss = [this] { Hide(); };
    surface_.SetRadius(kRadius);
}

EarbudsPopup::~EarbudsPopup()
{
    if (const HWND h = surface_.Hwnd())
        KillTimer(h, kDwellTimer);
}

void EarbudsPopup::Show(earbuds::View view, RECT bar)
{
    view_ = std::move(view);
    bar_ = bar;
    Place();
    if (const HWND h = surface_.Hwnd())
        SetTimer(h, kDwellTimer, kDwellMs, nullptr);
}

void EarbudsPopup::Update(earbuds::View view)
{
    if (earbuds::SameView(view, view_))
        return;
    view_ = std::move(view);
    if (!surface_.Visible())
        return;
    if (!view_.connected) { // back in the case while the card was up: it goes with them
        Hide();
        return;
    }
    surface_.Invalidate();
}

void EarbudsPopup::Hide()
{
    if (const HWND h = surface_.Hwnd())
        KillTimer(h, kDwellTimer);
    if (!surface_.Visible())
        return;
    surface_.Hide();
    lastHidden_ = GetTickCount64();
}

// Inside the bar's glass, at its end: the same place every popup takes (D32).
void EarbudsPopup::Place()
{
    const RECT r = PopupRect(bar_, D2D1::SizeF(kW, kH), PopupAlign::Right);
    surface_.Show(r, false, POINT{(r.left + r.right) / 2, r.bottom});
}

bool EarbudsPopup::PointerOver() const
{
    const HWND h = surface_.Hwnd();
    POINT p{};
    RECT r{};
    if (!h || !GetCursorPos(&p) || !GetWindowRect(h, &r))
        return false;
    return PtInRect(&r, p) != 0;
}

bool EarbudsPopup::Message(UINT m, WPARAM w, LPARAM, LRESULT&)
{
    if (m == WM_TIMER && w == kDwellTimer) {
        // A pointer resting on the card holds it: the four seconds start again when it leaves.
        if (PointerOver()) {
            if (const HWND h = surface_.Hwnd())
                SetTimer(h, kDwellTimer, kDwellMs, nullptr);
        } else {
            Hide();
        }
        return true;
    }
    if (m == WM_LBUTTONUP) {
        Hide();
        if (onOpen)
            onOpen();
        return true;
    }
    return false;
}

void EarbudsPopup::Paint(Canvas& c)
{
    const Theme& t = c.theme;
    const D2D1_RECT_F card = D2D1::RectF(0, 0, kW, kH);
    if (c.panel)
        c.Fill(card, kRadius, t.panel);

    const std::wstring name = view_.name.empty() ? std::wstring(Tr(L"Headphones")) : view_.name;
    c.Text(name, D2D1::RectF(kPad, kPad, kW - 92, kPad + 20), 13.5f, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    c.Text(view_.connected ? Tr(L"Connected") : Tr(L"Not connected"), D2D1::RectF(kW - 92, kPad, kW - kPad, kPad + 20), 11.5f,
           view_.connected ? t.accent : t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 2);

    // The three batteries: a ring each, the count under it. The case's last reading is greyed with a
    // clock beside it once the buds have left it, as on the control centre's card.
    const earbuds::Cell* cells[] = {&view_.cells.left, &view_.cells.right, &view_.cells.box};
    for (size_t i = 0; i < std::size(cells); ++i) {
        const earbuds::Cell& cell = *cells[i];
        const bool isCase = i == 2;
        const bool stale = isCase && !view_.cells.boxReported;
        const bool known = cell.known && cell.percent >= 0;
        const int pct = std::clamp(cell.percent, 0, 100);
        const float cx = 22.f + 80.f * (float(i) + 0.5f);
        const D2D1_COLOR_F ink = stale ? Alpha(t.text, 0.55f) : t.text;
        const D2D1_COLOR_F level = cell.charging ? D2D1::ColorF(0x30D158) : pct <= 20 ? D2D1::ColorF(0xFF453A) : stale ? Alpha(t.text, 0.5f) : t.text;
        c.Arc(cx, kRingY, kRingR, -90, 270, Alpha(t.text, 0.18f), kRingW);
        if (known && pct > 0)
            c.Arc(cx, kRingY, kRingR, -90, -90 + 360.f * float(pct) / 100.f, level, kRingW);
        if (isCase) { // a case: a rounded box with its lid
            c.Stroke(D2D1::RectF(cx - 10, kRingY - 7, cx + 10, kRingY + 8), 4, ink, 1.6f);
            c.Line(cx - 10, kRingY - 2, cx + 10, kRingY - 2, ink, 1.4f);
        } else {
            c.Text(i == 0 ? L"L" : L"R", D2D1::RectF(cx - kRingR, kRingY - kRingR, cx + kRingR, kRingY + kRingR), 15, ink, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        }
        const std::wstring text = known ? std::to_wstring(pct) + L"%" : std::wstring(L"\u2014");
        const float tw = c.TextWidth(text, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        const float clockW = stale ? 12.f : 0.f;
        const float left = cx - (tw + clockW) / 2.f;
        c.Text(text, D2D1::RectF(left, kCountTop, left + tw + 2, kCountTop + 18), 13, ink, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        if (stale) {
            const float hx = left + tw + 6, hy = kCountTop + 9;
            c.Arc(hx, hy, 4, 0, 360, Alpha(t.text, 0.55f), 1.3f);
            c.Line(hx, hy, hx, hy - 2.4f, Alpha(t.text, 0.55f), 1.2f);
            c.Line(hx, hy, hx + 2, hy, Alpha(t.text, 0.55f), 1.2f);
        }
    }

    // The mode, as one word in a pill: what the device said it is in, never what was asked for.
    for (const earbuds::NoiseChoice& choice : earbuds::kNoiseChoices) {
        if (choice.mode != view_.noise)
            continue;
        const std::wstring mode = Tr(choice.label, choice.context);
        const float w = c.TextWidth(mode, 11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 28;
        const D2D1_RECT_F pill = D2D1::RectF((kW - w) / 2, kH - kPad - kPillH, (kW + w) / 2, kH - kPad);
        c.Fill(pill, kPillH / 2, Alpha(t.text, view_.busy ? 0.06f : 0.1f));
        c.Text(mode, pill, 11.5f, view_.busy ? t.subtext : t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        break;
    }
}

} // namespace atrium

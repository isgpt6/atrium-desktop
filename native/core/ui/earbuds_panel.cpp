#include "ui/earbuds_panel.h"

#include "localization.h"
#include "log.h"
#include "ui/popup_theme.h"

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace atrium {

namespace {

// The panel is the control centre's earphones card on its own: the three rings, then the switch.
// The same size as the popup that rises by itself, so the two read as the same piece of glass.
constexpr float kW = 284, kH = 184, kPad = 16, kRadius = 16;
constexpr float kRingR = 26, kRingW = 3.8f, kRingY = 88, kCountTop = 116;
constexpr float kPillH = 26;

D2D1_COLOR_F Alpha(D2D1_COLOR_F c, float a) { return D2D1::ColorF(c.r, c.g, c.b, c.a * a); }

bool In(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

} // namespace

EarbudsPanel::EarbudsPanel(HINSTANCE instance) : surface_(instance, L"Atrium Earphones", true)
{
    surface_.paint = [this](Canvas& c) { Paint(c); };
    surface_.message = [this](UINT m, WPARAM w, LPARAM l, LRESULT& r) { return Message(m, w, l, r); };
    surface_.onDismiss = [this] { Close(); };
    surface_.SetRadius(kRadius);
}

EarbudsPanel::~EarbudsPanel() = default;

void EarbudsPanel::Open(earbuds::View view, RECT anchor, RECT bar)
{
    view_ = std::move(view);
    anchor_ = anchor;
    bar_ = bar;
    hover_.clear();
    pressed_.clear();
    hoverAnim_.clear();
    Place();
    Log(L"earbuds: panel opened");
}

void EarbudsPanel::Update(earbuds::View view)
{
    if (earbuds::SameView(view, view_))
        return;
    view_ = std::move(view);
    if (!surface_.Visible())
        return;
    if (!view_.connected) { // back in the case while the panel was up: it goes with them
        Close();
        return;
    }
    surface_.Invalidate();
}

void EarbudsPanel::Close()
{
    if (!surface_.Visible())
        return;
    surface_.Hide();
    lastClosed_ = GetTickCount64();
}

// Above the bar, right-aligned with the clock: the same place the popup that rises by itself takes.
void EarbudsPanel::Place()
{
    const RECT r = PopupRect(bar_, D2D1::SizeF(kW, kH), PopupAlign::Right);
    if (surface_.Visible())
        surface_.Move(r);
    else
        surface_.Show(r, true, PopupOrigin(bar_, r, anchor_));
}

float EarbudsPanel::Hover(Canvas& c, const std::wstring& id, bool on)
{
    auto& f = hoverAnim_[id];
    const float v = f.Step(on, c.now);
    if (f.moving)
        c.Continue();
    return v;
}

void EarbudsPanel::Paint(Canvas& c)
{
    const Theme& t = c.theme;
    hits_.clear();
    const D2D1_RECT_F card = D2D1::RectF(0, 0, kW, kH);
    if (c.panel)
        c.Fill(card, kRadius, t.panel);

    const std::wstring name = view_.name.empty() ? std::wstring(Tr(L"Headphones")) : view_.name;
    c.Text(name, D2D1::RectF(kPad, kPad, kW - 92, kPad + 20), 13.5f, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    c.Text(view_.connected ? Tr(L"Connected") : Tr(L"Not connected"), D2D1::RectF(kW - 92, kPad, kW - kPad, kPad + 20), 11.5f,
           view_.connected ? t.accent : t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 2);

    PaintBatteries(c);
    PaintNoiseSwitch(c);
}

// The three batteries, as the popup draws them: a ring each, the count under it, the case's
// last reading greyed with a clock beside it once the buds have left it.
void EarbudsPanel::PaintBatteries(Canvas& c)
{
    const Theme& t = c.theme;
    const earbuds::Cell* cells[] = {&view_.cells.left, &view_.cells.right, &view_.cells.box};
    const wchar_t* letters[] = {L"L", L"R", nullptr};
    for (size_t i = 0; i < std::size(cells); ++i) {
        const earbuds::Cell& cell = *cells[i];
        const bool stale = i == 2 && !view_.cells.boxReported;
        const bool known = cell.known && cell.percent >= 0;
        const int pct = std::clamp(cell.percent, 0, 100);
        const float cx = 22.f + 80.f * (float(i) + 0.5f);
        const D2D1_COLOR_F ink = stale ? Alpha(t.text, 0.55f) : t.text;
        const D2D1_COLOR_F level = cell.charging ? D2D1::ColorF(0x30D158) : pct <= 20 ? D2D1::ColorF(0xFF453A) : stale ? Alpha(t.text, 0.5f) : t.text;
        c.Arc(cx, kRingY, kRingR, -90, 270, Alpha(t.text, 0.18f), kRingW);
        if (known && pct > 0)
            c.Arc(cx, kRingY, kRingR, -90, -90 + 360.f * float(pct) / 100.f, level, kRingW);
        if (letters[i]) {
            c.Text(letters[i], D2D1::RectF(cx - kRingR, kRingY - kRingR, cx + kRingR, kRingY + kRingR), 15, ink, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        } else { // a case: a rounded box with its lid
            c.Stroke(D2D1::RectF(cx - 10, kRingY - 7, cx + 10, kRingY + 8), 4, ink, 1.6f);
            c.Line(cx - 10, kRingY - 2, cx + 10, kRingY - 2, ink, 1.4f);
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
}

// The noise switch: one pill, three modes, the one in use filled. A switch waiting for the
// device's answer stays faded, so the panel never shows a mode the earphones are not in.
void EarbudsPanel::PaintNoiseSwitch(Canvas& c)
{
    const Theme& t = c.theme;
    const D2D1_RECT_F seg = D2D1::RectF(kPad, kH - kPad - kPillH, kW - kPad, kH - kPad);
    c.Fill(seg, kPillH / 2, Alpha(t.text, 0.08f));
    const float segW = (seg.right - seg.left) / float(std::size(earbuds::kNoiseChoices));
    for (size_t i = 0; i < std::size(earbuds::kNoiseChoices); ++i) {
        const earbuds::NoiseChoice& choice = earbuds::kNoiseChoices[i];
        const D2D1_RECT_F slot = D2D1::RectF(seg.left + segW * float(i), seg.top, seg.left + segW * float(i + 1), seg.bottom);
        const D2D1_RECT_F inner = D2D1::RectF(slot.left + 2, slot.top + 2, slot.right - 2, slot.bottom - 2);
        const std::wstring id = L"noise:" + std::to_wstring(i);
        const float hv = Hover(c, id, hover_ == id);
        if (view_.noise == choice.mode) {
            c.Fill(inner, 10, view_.busy ? Alpha(t.text, 0.45f) : Alpha(t.text, 0.9f));
            const bool halo = c.halo;
            c.halo = false;
            const D2D1_COLOR_F onFill = c.DarkAt(inner) >= 0.5f ? D2D1::ColorF(1, 1, 1, 0.97f) : D2D1::ColorF(0.07f, 0.07f, 0.09f, 0.97f);
            c.Text(Tr(choice.label, choice.context), slot, 11, onFill, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
            c.halo = halo;
        } else {
            if (hv > 0.001f || pressed_ == id)
                c.Fill(inner, 10, pressed_ == id ? t.press : Alpha(t.hover, hv));
            c.Text(Tr(choice.label, choice.context), slot, 11, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 1);
        }
        hits_.push_back({slot, id});
    }
}

std::wstring EarbudsPanel::HitAt(POINT pt) const
{
    const float s = surface_.Scale(), x = float(pt.x) / s, y = float(pt.y) / s;
    for (const Hit& h : hits_)
        if (In(h.rect, x, y))
            return h.id;
    return {};
}

void EarbudsPanel::Activate(const std::wstring& id)
{
    if (!id.starts_with(L"noise:"))
        return;
    const size_t i = size_t(std::stoul(id.substr(6)));
    if (i >= std::size(earbuds::kNoiseChoices))
        return;
    if (onNoise)
        onNoise(earbuds::kNoiseChoices[i].mode);
}

bool EarbudsPanel::Message(UINT m, WPARAM w, LPARAM l, LRESULT& result)
{
    const POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (m) {
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE && surface_.Visible())
            Close();
        return false;
    case WM_MOUSEMOVE: {
        if (!tracking_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, surface_.Hwnd(), 0};
            tracking_ = TrackMouseEvent(&tme) != FALSE;
        }
        const std::wstring h = HitAt(pt);
        if (h != hover_) {
            hover_ = h;
            surface_.Invalidate();
        }
        return true;
    }
    case WM_MOUSELEAVE:
        tracking_ = false;
        hover_.clear();
        pressed_.clear();
        surface_.Invalidate();
        return true;
    case WM_LBUTTONDOWN:
        pressed_ = HitAt(pt);
        if (!pressed_.empty())
            surface_.Ripple(float(pt.x) / surface_.Scale(), float(pt.y) / surface_.Scale());
        surface_.Invalidate();
        return true;
    case WM_LBUTTONUP: {
        const std::wstring h = HitAt(pt);
        const bool same = !h.empty() && h == pressed_;
        pressed_.clear();
        surface_.Invalidate();
        if (same)
            Activate(h);
        return true;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) {
            Close();
            return true;
        }
        return false;
    default: break;
    }
    (void)result;
    return false;
}

} // namespace atrium

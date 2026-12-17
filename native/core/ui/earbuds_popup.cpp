#include "ui/earbuds_popup.h"

#include <windowsx.h>

#include <algorithm>
#include <string>

namespace atrium {

namespace {

constexpr float kPadX = 18; // the glass's own breathing room
constexpr float kIcon = 30; // the buds' square
constexpr float kIconGap = 12;
constexpr float kDividerGap = 12;
constexpr float kBatW = 26, kBatH = 13;
constexpr float kTextGap = 7, kTextW = 38, kTextSize = 14.5f;
constexpr float kCellGap = 16;
constexpr float kCellW = kBatW + kTextGap + kTextW;
constexpr float kDividerX = kPadX + kIcon + kIconGap;
constexpr float kCellsX = kDividerX + 1 + kDividerGap;
constexpr float kW = kCellsX + kCellW + kCellGap + kCellW + kPadX;

// The charge's colour, in the battery's own language: green while it is healthy, amber when it is
// running low, red when it is about to go, and the theme's grey while nothing is known.
D2D1_COLOR_F LevelInk(const earbuds::Cell& cell, const Theme& t)
{
    if (!cell.known || cell.percent < 0)
        return t.subtext;
    if (cell.percent < 10)
        return D2D1::ColorF(0xFF453A, 1.f);
    return cell.percent <= 20 ? D2D1::ColorF(0xFFD60A, 1.f) : D2D1::ColorF(0x30D158, 1.f);
}

// One bud's shell, in a square of side `s` whose corner is (ox, oy): the shadow it casts, the stem
// as a cylinder lit from the left, the metal the stem ends in, and the head. `dir` turns it to face
// the other way, so a pair's tips meet in the middle. The bud stands in x 0.10..0.60, y 0.10..0.94.
void DrawBudShell(ID2D1DeviceContext* d2d, float ox, float oy, float s, float dir, float alpha)
{
    const auto px = [&](float x) { return ox + dir * x * s; };
    const auto py = [&](float y) { return oy + y * s; };
    const auto ink = [alpha](uint32_t rgb, float a) { return D2D1::ColorF(rgb, a * alpha); };
    const auto span = [&](float x0, float y0, float x1, float y1) {
        const float a = px(x0), b = px(x1);
        return D2D1::RectF(std::min(a, b), py(y0), std::max(a, b), py(y1));
    };

    winrt::com_ptr<ID2D1SolidColorBrush> shade;
    if (SUCCEEDED(d2d->CreateSolidColorBrush(ink(0x000000, 0.22f), shade.put())))
        d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px(0.23f), py(0.965f)), 0.17f * s, 0.032f * s), shade.get());

    winrt::com_ptr<ID2D1GradientStopCollection> stops;
    winrt::com_ptr<ID2D1LinearGradientBrush> line;
    const D2D1_RECT_F stem = span(0.16f, 0.26f, 0.30f, 0.94f);
    const D2D1_GRADIENT_STOP stemStops[] = {{0.f, ink(0xFFFFFF, 1.f)}, {0.5f, ink(0xE6E6EC, 1.f)}, {1.f, ink(0xBDBDC7, 1.f)}};
    if (FAILED(d2d->CreateGradientStopCollection(stemStops, 3, stops.put())) ||
        FAILED(d2d->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(stem.left, 0), D2D1::Point2F(stem.right, 0)), stops.get(),
                                              line.put())))
        return;
    d2d->FillRoundedRectangle(D2D1::RoundedRect(stem, 0.07f * s, 0.07f * s), line.get());

    const D2D1_RECT_F cap = span(0.16f, 0.80f, 0.30f, 0.94f);
    const D2D1_GRADIENT_STOP capStops[] = {{0.f, ink(0xDADAE0, 1.f)}, {1.f, ink(0x8A8A94, 1.f)}};
    stops = nullptr;
    line = nullptr;
    if (SUCCEEDED(d2d->CreateGradientStopCollection(capStops, 2, stops.put())) &&
        SUCCEEDED(d2d->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(cap.left, 0), D2D1::Point2F(cap.right, 0)), stops.get(),
                                                 line.put())))
        d2d->FillRoundedRectangle(D2D1::RoundedRect(cap, 0.07f * s, 0.07f * s), line.get());

    const D2D1_POINT_2F head{px(0.30f), py(0.30f)};
    const D2D1_GRADIENT_STOP headStops[] = {{0.f, ink(0xFFFFFF, 1.f)}, {0.55f, ink(0xEDEDF2, 1.f)}, {1.f, ink(0xC2C2CC, 1.f)}};
    winrt::com_ptr<ID2D1RadialGradientBrush> glow;
    stops = nullptr;
    if (SUCCEEDED(d2d->CreateGradientStopCollection(headStops, 3, stops.put())) &&
        SUCCEEDED(d2d->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(head.x - 0.07f * s, head.y - 0.08f * s), D2D1::Point2F(0, 0), 0.30f * s, 0.30f * s), stops.get(),
            glow.put())))
        d2d->FillEllipse(D2D1::Ellipse(head, 0.20f * s, 0.20f * s), glow.get());
}

// What sits on that shell: the mesh on the head, the silicone tip with its nozzle, and the light
// falling across the lot.
void DrawBudFront(ID2D1DeviceContext* d2d, float ox, float oy, float s, float dir, float alpha)
{
    const auto px = [&](float x) { return ox + dir * x * s; };
    const auto py = [&](float y) { return oy + y * s; };
    const auto ink = [alpha](uint32_t rgb, float a) { return D2D1::ColorF(rgb, a * alpha); };

    winrt::com_ptr<ID2D1SolidColorBrush> brush;
    if (FAILED(d2d->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0), brush.put())))
        return;

    brush->SetColor(ink(0x34343A, 1.f));
    d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px(0.34f), py(0.19f)), 0.07f * s, 0.045f * s), brush.get());

    const D2D1_POINT_2F tip{px(0.47f), py(0.31f)};
    const D2D1_GRADIENT_STOP tipStops[] = {{0.f, ink(0xF6F6FA, 1.f)}, {0.6f, ink(0xDCDCE3, 1.f)}, {1.f, ink(0xB2B2BC, 1.f)}};
    winrt::com_ptr<ID2D1GradientStopCollection> stops;
    winrt::com_ptr<ID2D1RadialGradientBrush> glow;
    if (SUCCEEDED(d2d->CreateGradientStopCollection(tipStops, 3, stops.put())) &&
        SUCCEEDED(d2d->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(tip.x - 0.05f * s, tip.y - 0.06f * s), D2D1::Point2F(0, 0), 0.20f * s, 0.20f * s), stops.get(),
            glow.put())))
        d2d->FillEllipse(D2D1::Ellipse(tip, 0.13f * s, 0.13f * s), glow.get());

    brush->SetColor(ink(0x1E1E22, 1.f));
    d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px(0.545f), py(0.31f)), 0.04f * s, 0.055f * s), brush.get());

    brush->SetColor(ink(0xFFFFFF, 0.55f));
    d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px(0.30f) - 0.08f * s, py(0.30f) - 0.09f * s), 0.055f * s, 0.035f * s), brush.get());
}

} // namespace

EarbudsPopup::EarbudsPopup(HINSTANCE instance) : surface_(instance, L"Atrium Earphones Capsule", false)
{
    surface_.paint = [this](Canvas& c) { Paint(c); };
    surface_.message = [this](UINT m, WPARAM w, LPARAM l, LRESULT& r) { return Message(m, w, l, r); };
    surface_.onDismiss = [this] { Hide(); };
    surface_.SetRadius(kDefaultH / 2);
}

EarbudsPopup::~EarbudsPopup()
{
    if (const HWND h = surface_.Hwnd()) {
        KillTimer(h, kDwellTimer);
        KillTimer(h, kFoldTimer);
    }
}

void EarbudsPopup::Show(earbuds::View view, RECT anchor)
{
    view_ = std::move(view);
    anchor_ = anchor;
    worn_ = view_.connected && view_.wear.known && view_.wear.inEar;
    if (const HWND h = surface_.Hwnd())
        KillTimer(h, kFoldTimer);
    if (!surface_.Visible()) {
        open_ = 0;
        openV_ = 0;
        lastMs_ = 0;
    }
    closing_ = false;
    Place();
    ResetDwellTimer();
}

void EarbudsPopup::Update(earbuds::View view)
{
    if (earbuds::SameView(view, view_))
        return;
    view_ = std::move(view);
    if (!surface_.Visible())
        return;
    if (!view_.connected) {
        Hide(); // the pair went: the capsule goes with it
        return;
    }
    const bool worn = view_.wear.known && view_.wear.inEar;
    if (worn_ && view_.wear.known && !view_.wear.inEar) {
        worn_ = false;
        Hide(); // taken out of the ear: fold back at once
        return;
    }
    worn_ = worn;
    surface_.Invalidate();
}

void EarbudsPopup::Hide()
{
    if (const HWND h = surface_.Hwnd())
        KillTimer(h, kDwellTimer);
    if (!surface_.Visible() || closing_)
        return;
    lastHidden_ = GetTickCount64();
    closing_ = true; // Visible() is false from here; the fold finishes in the paint loop
    surface_.Invalidate();
}

void EarbudsPopup::Place()
{
    // The capsule sits inside the bar, exactly over the earbuds entry: same height as the icon's
    // plate and on the same line, so the entry itself reads as blossoming left and right (a Dynamic
    // Island on the dock) rather than a bubble above it. An empty anchor (the entry vanished) falls
    // back to the centre above the primary work area.
    RECT anchor = anchor_;
    if (IsRectEmpty(&anchor)) {
        HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(mon, &mi);
        const RECT& wa = mi.rcWork;
        anchor = RECT{(wa.left + wa.right) / 2, wa.bottom, (wa.left + wa.right) / 2 + 1, wa.bottom + 1};
    }
    const float s = PopupScale(anchor);
    const int anchorH = anchor.bottom - anchor.top;
    h_ = anchorH > 0 ? float(anchorH) / s : kDefaultH; // the plate's height, back in content DIP
    const int w = int(std::lround(kW * s));
    const int h = int(std::lround(h_ * s));
    const int cx = (anchor.left + anchor.right) / 2;
    const int cy = (anchor.top + anchor.bottom) / 2; // on the icon's own centre line, inside the bar
    const RECT r{RECT{cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h}};
    const POINT origin{cx, cy};
    surface_.Show(r, false, origin, false); // no DWM pop: the capsule opens out of its own middle
}

void EarbudsPopup::ResetDwellTimer()
{
    if (const HWND h = surface_.Hwnd())
        SetTimer(h, kDwellTimer, kDwellMs, nullptr);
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

bool EarbudsPopup::Message(UINT m, WPARAM w, LPARAM l, LRESULT&)
{
    if (m == WM_TIMER) {
        if (w == kDwellTimer) {
            if (PointerOver())
                ResetDwellTimer();
            else
                Hide();
            return true;
        }
        if (w == kFoldTimer) {
            if (const HWND h = surface_.Hwnd())
                KillTimer(h, kFoldTimer);
            if (closing_)
                surface_.Hide(false);
            closing_ = false;
            return true;
        }
        return false;
    }
    if (m == WM_LBUTTONUP && !closing_) {
        const float s = surface_.Scale();
        const float x = static_cast<float>(GET_X_LPARAM(l)) / s, y = static_cast<float>(GET_Y_LPARAM(l)) / s;
        if (s > 0 && x >= shape_.left && x < shape_.right && y >= shape_.top && y < shape_.bottom) {
            Hide();
            if (onOpen)
                onOpen();
        }
        return true;
    }
    return false;
}

void EarbudsPopup::PaintBuds(Canvas& c, D2D1_RECT_F box, float alpha)
{
    ID2D1DeviceContext* d2d = c.D2D();
    if (!d2d || alpha <= 0.01f)
        return;
    // A dark well under the pair: the shells are white, and have to read on a light glass too.
    c.Fill(D2D1::RectF(box.left - 5, box.top - 2, box.right + 5, box.bottom + 2), 13, D2D1::ColorF(0x000000, 0.24f * alpha));
    const float bw = box.right - box.left, bh = box.bottom - box.top;
    const float s = std::min(bw - 3, bh / 0.84f);
    const float oy = box.top + (bh - 0.84f * s) * 0.5f - 0.10f * s;
    DrawBudShell(d2d, box.left - 0.10f * s, oy, s, 1.f, alpha);
    DrawBudFront(d2d, box.left - 0.10f * s, oy, s, 1.f, alpha);
    DrawBudShell(d2d, box.right + 0.10f * s, oy, s, -1.f, alpha);
    DrawBudFront(d2d, box.right + 0.10f * s, oy, s, -1.f, alpha);
}

void EarbudsPopup::PaintCell(Canvas& c, const earbuds::Cell& cell, float x)
{
    const Theme& t = c.theme;
    const bool known = cell.known && cell.percent >= 0;
    const int pct = std::clamp(cell.percent, 0, 100);
    c.Battery(D2D1::RectF(x, h_ / 2 - kBatH / 2, x + kBatW, h_ / 2 + kBatH / 2), known ? pct : 0, cell.charging, LevelInk(cell, t));
    const std::wstring text = known ? std::to_wstring(pct) + L"%" : std::wstring(L"\u2014");
    c.Text(text, D2D1::RectF(x + kBatW + kTextGap, h_ / 2 - 11, x + kBatW + kTextGap + kTextW, h_ / 2 + 11), kTextSize, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

void EarbudsPopup::Paint(Canvas& c)
{
    const float target = closing_ ? 0.f : 1.f;
    const double dt = lastMs_ > 0 ? std::clamp(c.now - lastMs_, 0.0, 100.0) : 0.0;
    lastMs_ = c.now;
    motion::kPop.Step(open_, openV_, target, static_cast<float>(dt) / 1000.f);
    const bool moving = !motion::Spring::AtRest(open_, openV_, target, 0.004f);
    if (closing_ && !moving) { // folded away: the window goes on the next tick, not inside this paint
        if (const HWND h = surface_.Hwnd())
            SetTimer(h, kFoldTimer, 1, nullptr);
        return;
    }

    const float open = std::clamp(open_, 0.f, 1.06f);
    const float radius = h_ / 2;
    const float w = h_ + (kW - h_) * open;
    shape_ = D2D1::RectF((kW - w) / 2, 0, (kW + w) / 2, h_);
    ShapeDip glass{};
    glass.rect = shape_;
    glass.radius = radius;
    surface_.SetShapes({glass}, moving);
    surface_.SetRegion(shape_);

    const Theme& t = c.theme;
    if (c.panel)
        c.Fill(shape_, radius, t.panel);

    // The pair rides from the middle of the dot to the head of the capsule.
    const float iconCx = kW / 2 + (kPadX + kIcon / 2 - kW / 2) * std::min(open, 1.f);
    PaintBuds(c, D2D1::RectF(iconCx - kIcon / 2, (h_ - kIcon) / 2, iconCx + kIcon / 2, (h_ + kIcon) / 2), 1.f);

    // The charge follows once the glass has room for it.
    const float body = std::clamp((open - 0.45f) / 0.45f, 0.f, 1.f);
    if (body > 0.01f) {
        c.BeginGroup(body, 1.f, kW / 2, h_ / 2);
        c.Clip(shape_);
        c.Line(kDividerX + 0.5f, h_ / 2 - 11, kDividerX + 0.5f, h_ / 2 + 11, t.divider, 1);
        PaintCell(c, view_.cells.left, kCellsX);
        PaintCell(c, view_.cells.right, kCellsX + kCellW + kCellGap);
        c.Unclip();
        c.EndGroup();
    }
    if (moving)
        c.Continue();
}

} // namespace atrium

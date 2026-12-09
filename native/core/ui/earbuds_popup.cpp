#include "ui/earbuds_popup.h"

#include "localization.h"
#include "ui/popup_theme.h"

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace atrium {

namespace {

constexpr float kW = 360, kH = 336, kPad = 16, kRadius = 18;
constexpr float kMediaTop = 26, kMediaH = 228;
constexpr float kBatTop = 232, kBarH = 5, kBarW = 64;
constexpr float kPillH = 30;

D2D1_COLOR_F Alpha(D2D1_COLOR_F c, float a) { return D2D1::ColorF(c.r, c.g, c.b, c.a * a); }

bool In(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

D2D1_RECT_F FitAspect(D2D1_RECT_F box, float srcW, float srcH)
{
    if (srcW <= 0 || srcH <= 0)
        return box;
    const float bw = box.right - box.left;
    const float bh = box.bottom - box.top;
    const float s = std::min(bw / srcW, bh / srcH);
    const float w = srcW * s;
    const float h = srcH * s;
    const float x = box.left + (bw - w) * 0.5f;
    const float y = box.top + (bh - h) * 0.5f;
    return D2D1::RectF(x, y, x + w, y + h);
}

void DrawCenteredVideoFrame(Canvas& c, ID2D1Bitmap* bmp, D2D1_RECT_F box)
{
    ID2D1DeviceContext* d2d = c.D2D();
    if (!d2d || !bmp)
        return;
    const D2D1_SIZE_F sz = bmp->GetSize();
    const D2D1_RECT_F src = D2D1::RectF(sz.width * 0.24f, sz.height * 0.01f, sz.width * 0.76f, sz.height * 0.54f);
    const D2D1_RECT_F dest = FitAspect(box, src.right - src.left, src.bottom - src.top);
    d2d->DrawBitmap(bmp, c.Px(dest), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
}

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
    ReleaseAssets();
}

void EarbudsPopup::LoadAssets()
{
    if (assetsLoaded_)
        return;
    assetsLoaded_ = true;
    assets_ = earbuds::FindLocalEarbudsAssets(L"067C10");
    // Prefer the dark-backdrop video because white earbuds separate cleanly from black with zero feathering.
    const std::wstring& videoPath = assets_.videoDarkMp4.empty() ? assets_.videoLightMp4 : assets_.videoDarkMp4;
    if (!videoPath.empty())
        video_.Open(videoPath);
    if (!assets_.leftBudPng.empty())
        leftImg_ = earbuds::LoadPngImageWic(assets_.leftBudPng);
    if (!assets_.rightBudPng.empty())
        rightImg_ = earbuds::LoadPngImageWic(assets_.rightBudPng);
    if (!assets_.casePng.empty())
        caseImg_ = earbuds::LoadPngImageWic(assets_.casePng);
    if (!video_.IsOpen() && !assets_.detailPng.empty())
        detailImg_ = earbuds::LoadPngImageWic(assets_.detailPng);
}

void EarbudsPopup::ReleaseAssets()
{
    video_.Close();
    videoBmp_ = nullptr;
    detailImg_ = {};
    leftImg_ = {};
    rightImg_ = {};
    caseImg_ = {};
    assetsLoaded_ = false;
}

void EarbudsPopup::Show(earbuds::View view, RECT bar, bool budsShowcase)
{
    view_ = std::move(view);
    bar_ = bar;
    budsShowcase_ = budsShowcase;
    hover_.clear();
    pressed_.clear();
    hoverAnim_.clear();
    LoadAssets();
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
        Hide();
        return;
    }
    surface_.Invalidate();
}

void EarbudsPopup::Hide()
{
    if (const HWND h = surface_.Hwnd())
        KillTimer(h, kDwellTimer);
    if (surface_.Visible()) {
        surface_.Hide();
        lastHidden_ = GetTickCount64();
    }
    ReleaseAssets();
}

void EarbudsPopup::Place()
{
    const RECT r = PopupRect(bar_, D2D1::SizeF(kW, kH), PopupAlign::Center);
    const POINT origin{(r.left + r.right) / 2, r.bottom};
    surface_.Show(r, false, origin);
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

std::wstring EarbudsPopup::HitAt(POINT pt) const
{
    const float s = surface_.Scale();
    if (s <= 0)
        return {};
    const float x = static_cast<float>(pt.x) / s;
    const float y = static_cast<float>(pt.y) / s;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (In(it->rect, x, y))
            return it->id;
    }
    return {};
}

void EarbudsPopup::Activate(const std::wstring& id)
{
    if (id == L"close") {
        Hide();
        return;
    }
    if (id == L"header") {
        Hide();
        if (onOpen)
            onOpen();
        return;
    }
    for (const earbuds::NoiseChoice& choice : earbuds::kNoiseChoices) {
        if (id == choice.label) {
            if (onNoise)
                onNoise(choice.mode);
            ResetDwellTimer();
            surface_.Invalidate();
            return;
        }
    }
}

float EarbudsPopup::Hover(Canvas& c, const std::wstring& id, bool on)
{
    auto& f = hoverAnim_[id];
    const float v = f.Step(on, c.now);
    if (f.moving)
        c.Continue();
    return v;
}

bool EarbudsPopup::Message(UINT m, WPARAM w, LPARAM l, LRESULT&)
{
    if (m == WM_TIMER && w == kDwellTimer) {
        if (PointerOver())
            ResetDwellTimer();
        else
            Hide();
        return true;
    }
    if (m == WM_MOUSEMOVE) {
        if (!tracking_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, surface_.Hwnd(), 0};
            TrackMouseEvent(&tme);
            tracking_ = true;
        }
        const std::wstring next = HitAt(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (next != hover_) {
            hover_ = next;
            surface_.Invalidate();
        }
        return true;
    }
    if (m == WM_MOUSELEAVE) {
        tracking_ = false;
        if (!hover_.empty() || !pressed_.empty()) {
            hover_.clear();
            pressed_.clear();
            surface_.Invalidate();
        }
        return true;
    }
    if (m == WM_LBUTTONDOWN) {
        pressed_ = HitAt(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        surface_.Invalidate();
        return true;
    }
    if (m == WM_LBUTTONUP) {
        const std::wstring hit = HitAt(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        const std::wstring down = std::move(pressed_);
        pressed_.clear();
        if (!hit.empty() && hit == down)
            Activate(hit);
        surface_.Invalidate();
        return true;
    }
    return false;
}

void EarbudsPopup::PaintFallbackArtwork(Canvas& c, D2D1_RECT_F box)
{
    const Theme& t = c.theme;
    const float cx = (box.left + box.right) * 0.5f;
    const float cy = (box.top + box.bottom) * 0.5f;
    const float angle = static_cast<float>(std::sin(c.now * 0.0022)) * 0.08f;
    c.BeginGroup(1.0f, 1.0f, cx, cy, 0, 0, angle);
    const D2D1_RECT_F caseRect = D2D1::RectF(cx - 46, cy - 30, cx + 46, cy + 32);
    c.Gradient(caseRect, 20, Alpha(t.text, 0.16f), Alpha(t.text, 0.07f));
    c.Stroke(caseRect, 20, Alpha(t.text, 0.28f), 1.4f);
    c.Line(cx - 44, cy - 4, cx + 44, cy - 4, Alpha(t.text, 0.24f), 1.2f);
    c.Circle(cx, cy + 8, 3.2f, D2D1::ColorF(0x30D158));
    c.EndGroup();
    c.Continue();
}

void EarbudsPopup::PaintBudsShowcase(Canvas& c, D2D1_RECT_F box)
{
    const float cx = (box.left + box.right) * 0.5f;
    const float cy = (box.top + box.bottom) * 0.5f + 6.0f;
    const float budH = std::min(144.0f, (box.bottom - box.top) * 0.72f);
    const float budW = budH * 0.85f;
    const float gap = 14.0f;
    const float angleL = static_cast<float>(c.now * 0.0022);
    const float angleR = angleL + 0.35f;

    auto drawBud = [&](const wchar_t* key, const IconImage& img, float budCx, float angle, float phase) {
        const float sx = std::cos(angle);
        const float dy = static_cast<float>(std::sin(c.now * 0.0028 + phase)) * 4.0f;
        const float tilt = static_cast<float>(std::sin(angle)) * 0.06f;
        const D2D1_RECT_F slot = D2D1::RectF(budCx - budW * 0.5f, cy - budH * 0.5f, budCx + budW * 0.5f, cy + budH * 0.5f);
        const D2D1_RECT_F dest = FitAspect(slot, static_cast<float>(img.width), static_cast<float>(img.height));
        c.BeginGroup(sx, 1.0f, budCx, cy, 0, dy, tilt);
        c.Image(key, img, dest);
        c.EndGroup();
    };

    drawBud(L"earbuds:left-showcase", leftImg_, cx - budW * 0.5f - gap * 0.5f, angleL, 0.0f);
    drawBud(L"earbuds:right-showcase", rightImg_, cx + budW * 0.5f + gap * 0.5f, angleR, 0.9f);
    c.Continue();
}

void EarbudsPopup::PaintMedia(Canvas& c)
{
    const D2D1_RECT_F mediaBox = D2D1::RectF(kPad, kMediaTop, kW - kPad, kMediaTop + kMediaH);

    if (budsShowcase_ && !leftImg_.Empty() && !rightImg_.Empty()) {
        PaintBudsShowcase(c, mediaBox);
        return;
    }

    if (video_.IsOpen()) {
        video_.Step(c.now);
        ID2D1DeviceContext* d2d = c.D2D();
        const int vw = video_.Width();
        const int vh = video_.Height();
        const uint8_t* data = video_.Data();
        if (d2d && vw > 0 && vh > 0 && data) {
            const D2D1_SIZE_U want{static_cast<UINT32>(vw), static_cast<UINT32>(vh)};
            if (!videoBmp_ || videoBmp_->GetPixelSize().width != want.width || videoBmp_->GetPixelSize().height != want.height) {
                videoBmp_ = nullptr;
                const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
                d2d->CreateBitmap(want, props, videoBmp_.put());
            }
            if (videoBmp_) {
                videoBmp_->CopyFromMemory(nullptr, data, video_.Stride());
                DrawCenteredVideoFrame(c, videoBmp_.get(), mediaBox);
                c.Continue();
                return;
            }
        }
    }

    if (!detailImg_.Empty()) {
        c.Image(L"earbuds:detail", detailImg_, FitAspect(mediaBox, static_cast<float>(detailImg_.width), static_cast<float>(detailImg_.height)));
    } else {
        PaintFallbackArtwork(c, mediaBox);
    }
}

void EarbudsPopup::PaintBatteries(Canvas& c)
{
    const Theme& t = c.theme;
    const float colW = (kW - 2 * kPad) / 3.0f;
    const std::array<const earbuds::Cell*, 3> cells{&view_.cells.left, &view_.cells.right, &view_.cells.box};
    const std::array<const IconImage*, 3> imgs{&leftImg_, &rightImg_, &caseImg_};
    const std::array<const wchar_t*, 3> labels{L"L", L"R", L"Case"};

    for (size_t i = 0; i < cells.size(); ++i) {
        const earbuds::Cell& cell = *cells[i];
        const bool isCase = i == 2;
        const bool stale = isCase && !view_.cells.boxReported;
        const bool known = cell.known && cell.percent >= 0;
        const int pct = std::clamp(cell.percent, 0, 100);
        const float x0 = kPad + colW * static_cast<float>(i);
        const float cx = x0 + colW * 0.5f;
        const D2D1_COLOR_F ink = stale ? Alpha(t.text, 0.55f) : t.text;
        const D2D1_COLOR_F fillCol = cell.charging ? D2D1::ColorF(0x30D158) : pct <= 20 ? D2D1::ColorF(0xFF453A) : Alpha(ink, 0.88f);

        const IconImage* img = imgs[i];
        if (img && !img->Empty()) {
            const D2D1_RECT_F iconBox = D2D1::RectF(cx - 24, kBatTop, cx - 2, kBatTop + 22);
            c.Image(std::wstring(L"earbuds:cell:") + labels[i], *img, FitAspect(iconBox, static_cast<float>(img->width), static_cast<float>(img->height)),
                    stale ? 0.55f : 1.0f);
            c.Text(labels[i], D2D1::RectF(cx + 2, kBatTop + 2, x0 + colW - 2, kBatTop + 20), 12, stale ? t.subtext : t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        } else {
            c.Text(labels[i], D2D1::RectF(x0, kBatTop + 2, x0 + colW, kBatTop + 20), 12, stale ? t.subtext : t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        }

        const std::wstring pctText = known ? (std::to_wstring(pct) + (cell.charging ? L"% \u26A1" : L"%")) : std::wstring(L"\u2014");
        c.Text(pctText, D2D1::RectF(x0, kBatTop + 22, x0 + colW, kBatTop + 40), 13.5f, ink, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);

        const D2D1_RECT_F track = D2D1::RectF(cx - kBarW * 0.5f, kBatTop + 44, cx + kBarW * 0.5f, kBatTop + 44 + kBarH);
        c.Fill(track, kBarH * 0.5f, Alpha(t.text, 0.16f));
        if (known && pct > 0) {
            const float fw = std::max(kBarH, kBarW * static_cast<float>(pct) / 100.0f);
            c.Fill(D2D1::RectF(track.left, track.top, track.left + fw, track.bottom), kBarH * 0.5f, fillCol);
        }
    }
}

void EarbudsPopup::PaintNoiseSwitch(Canvas& c)
{
    const Theme& t = c.theme;
    const D2D1_RECT_F seg = D2D1::RectF(kPad, kH - kPad - kPillH, kW - kPad, kH - kPad);
    c.Fill(seg, kPillH * 0.5f, Alpha(t.text, 0.08f));
    const float pillW = (seg.right - seg.left - 4) / 3.0f;
    for (size_t i = 0; i < std::size(earbuds::kNoiseChoices); ++i) {
        const earbuds::NoiseChoice& choice = earbuds::kNoiseChoices[i];
        const float px = seg.left + 2 + pillW * static_cast<float>(i);
        const D2D1_RECT_F pill = D2D1::RectF(px, seg.top + 2, px + pillW, seg.bottom - 2);
        const bool active = view_.noise == choice.mode;
        const bool down = pressed_ == choice.label;
        const float h = Hover(c, choice.label, hover_ == choice.label);
        if (active)
            c.Fill(pill, (kPillH - 4) * 0.5f, Alpha(t.accent, view_.busy ? 0.45f : 0.92f));
        else if (down || h > 0.01f)
            c.Fill(pill, (kPillH - 4) * 0.5f, Alpha(t.text, down ? 0.18f : 0.10f * h));
        const D2D1_COLOR_F col = active ? t.accentText : view_.busy ? t.subtext : t.text;
        c.Text(Tr(choice.label, choice.context), pill, 11.5f, col, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        hits_.push_back({pill, choice.label});
    }
}

void EarbudsPopup::Paint(Canvas& c)
{
    hits_.clear();
    const Theme& t = c.theme;
    LoadAssets();

    const D2D1_RECT_F card = D2D1::RectF(0, 0, kW, kH);
    if (c.panel)
        c.Fill(card, kRadius, t.panel);

    const D2D1_RECT_F headerRect = D2D1::RectF(kPad, kPad - 2, kW - kPad - 28, kPad + 22);
    const std::wstring name = view_.name.empty() ? std::wstring(Tr(L"Headphones")) : view_.name;
    c.Text(name, D2D1::RectF(kPad, kPad, kW - kPad - 105, kPad + 20), 14.5f, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    c.Text(view_.connected ? Tr(L"Connected") : Tr(L"Not connected"), D2D1::RectF(kW - kPad - 102, kPad + 1, kW - kPad - 28, kPad + 19), 11.5f,
           view_.connected ? t.accent : t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 2);
    hits_.push_back({headerRect, L"header"});

    const D2D1_RECT_F closeRect = D2D1::RectF(kW - kPad - 22, kPad - 1, kW - kPad, kPad + 21);
    const float ch = Hover(c, L"close", hover_ == L"close");
    if (ch > 0.01f)
        c.Fill(closeRect, 11, Alpha(t.text, 0.14f * ch));
    c.Text(L"\u2715", closeRect, 11.5f, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 1);
    hits_.push_back({closeRect, L"close"});

    PaintMedia(c);
    PaintBatteries(c);
    PaintNoiseSwitch(c);
}

} // namespace atrium

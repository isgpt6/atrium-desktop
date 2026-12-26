#include "bar_extras_painter.h"

#include "continuous_corners.h"

#include <algorithm>
#include <cmath>

namespace atrium {

namespace {

// The square centred in r, `k` of its shorter side.
D2D1_RECT_F Square(D2D1_RECT_F r, float k)
{
    const float w = std::min(r.right - r.left, r.bottom - r.top) * k, cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    return D2D1::RectF(cx - w / 2, cy - w / 2, cx + w / 2, cy + w / 2);
}

// A closed rectangle with its own radius at each corner: top left, top right, bottom right, bottom left.
void AddRoundedSquare(ID2D1GeometrySink* sink, D2D1_RECT_F r, const float (&radii)[4])
{
    const auto arc = [&](float x, float y, float radius) {
        if (radius > 0)
            sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(x, y), D2D1::SizeF(radius, radius), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
    };
    sink->BeginFigure(D2D1::Point2F(r.left + radii[0], r.top), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLine(D2D1::Point2F(r.right - radii[1], r.top));
    arc(r.right, r.top + radii[1], radii[1]);
    sink->AddLine(D2D1::Point2F(r.right, r.bottom - radii[2]));
    arc(r.right - radii[2], r.bottom, radii[2]);
    sink->AddLine(D2D1::Point2F(r.left + radii[3], r.bottom));
    arc(r.left, r.bottom - radii[3], radii[3]);
    sink->AddLine(D2D1::Point2F(r.left, r.top + radii[0]));
    arc(r.left + radii[0], r.top, radii[0]);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
}

} // namespace

bool BarExtrasPainter::Draw(const std::wstring& key, ID2D1DeviceContext2* d2d, D2D1_RECT_F r, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink, float opacity,
                            const MusicBars& bars)
{
    D2D1_COLOR_F faded = ink;
    faded.a *= opacity;
    if (key == L"#start")
        DrawLogo(d2d, r, opacity);
    else if (key == L"#launchpad")
        DrawLaunchpad(d2d, r, brush, faded);
    else if (key == L"#spotlight")
        DrawSpotlight(d2d, r, brush, faded);
    else if (key == L"#music")
        DrawMusic(d2d, r, bars, brush, faded);
    else if (key == L"#stacks")
        DrawStacks(d2d, r, brush, faded);
    else if (key == L"#earbuds")
        DrawEarbuds(d2d, r, brush, faded);
    else
        return false;
    return true;
}

void BarExtrasPainter::DrawLogo(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, float opacity)
{
    const D2D1_RECT_F box = Square(r, 0.80f);
    const float w = box.right - box.left, left = box.left, top = box.top;
    const float gap = w * 0.08f, pane = (w - gap) / 2, corner = pane * 0.10f;
    if (!logoBlue_) {
        D2D1_GRADIENT_STOP stops[] = {{0.f, D2D1::ColorF(0x5CCBFF)}, {0.5f, D2D1::ColorF(0x1A9BF0)}, {1.f, D2D1::ColorF(0x0060C8)}};
        winrt::com_ptr<ID2D1GradientStopCollection> coll;
        if (FAILED(d2d->CreateGradientStopCollection(stops, 3, coll.put())) ||
            FAILED(d2d->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({}, {}), coll.get(), logoBlue_.put())) ||
            FAILED(d2d->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.16f), logoSheen_.put()))) {
            logoBlue_ = nullptr;
            return;
        }
    }
    ID2D1LinearGradientBrush* grad = logoBlue_.get();
    grad->SetStartPoint(D2D1::Point2F(left, top));
    grad->SetEndPoint(D2D1::Point2F(left + w, top + w));
    grad->SetOpacity(opacity);
    ID2D1SolidColorBrush* sheen = logoSheen_.get();
    sheen->SetOpacity(opacity);
    for (int i = 0; i < 4; ++i) {
        const float x = left + float(i % 2) * (pane + gap), y = top + float(i >> 1) * (pane + gap);
        FillContinuousRect(d2d, D2D1::RectF(x, y, x + pane, y + pane), corner, grad);
        // A faint lit edge on top of each pane.
        d2d->FillRectangle(D2D1::RectF(x + corner, y, x + pane - corner, y + std::max(0.6f, pane * 0.06f)), sheen);
    }
}

void BarExtrasPainter::DrawLaunchpad(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink)
{
    // Four squares in outline, as large as the Windows logo: the four corners of the whole are sharp, every
    // other corner round.
    const D2D1_RECT_F box = Square(r, 0.80f);
    const float s = box.right - box.left, stroke = std::max(1.f, s * 0.065f), gap = s * 0.12f, pane = (s - gap) / 2;
    const float round = pane * 0.32f - stroke / 2;
    winrt::com_ptr<ID2D1Factory> factory;
    d2d->GetFactory(factory.put());
    winrt::com_ptr<ID2D1PathGeometry> path;
    winrt::com_ptr<ID2D1GeometrySink> sink;
    if (!factory || FAILED(factory->CreatePathGeometry(path.put())) || FAILED(path->Open(sink.put())))
        return;
    for (int i = 0; i < 4; ++i) {
        const int col = i % 2, row = i / 2;
        const float x0 = box.left + float(col) * (pane + gap) + stroke / 2, y0 = box.top + float(row) * (pane + gap) + stroke / 2;
        const float x1 = x0 + pane - stroke, y1 = y0 + pane - stroke;
        // Top left, top right, bottom right, bottom left: the one at the whole's corner is sharp.
        const int sharp = row == 0 ? col : 3 - col;
        float radii[4] = {round, round, round, round};
        radii[sharp] = 0;
        AddRoundedSquare(sink.get(), D2D1::RectF(x0, y0, x1, y1), radii);
    }
    if (FAILED(sink->Close()))
        return;
    brush->SetColor(ink);
    d2d->DrawGeometry(path.get(), brush, stroke);
}

void BarExtrasPainter::DrawSpotlight(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink)
{
    if (!roundCap_) {
        winrt::com_ptr<ID2D1Factory> factory;
        d2d->GetFactory(factory.put());
        if (factory) {
            const auto props = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
            factory->CreateStrokeStyle(props, nullptr, 0, roundCap_.put());
        }
    }
    const D2D1_RECT_F box = Square(r, 0.76f);
    const float s = box.right - box.left;
    const float stroke = std::max(1.25f, s * 0.085f);
    const float radius = 0.33f * s;
    const float cx = box.left + 0.41f * s, cy = box.top + 0.41f * s;
    constexpr float kInvSqrt2 = 0.70710678f;
    brush->SetColor(ink);
    d2d->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush, stroke);
    d2d->DrawLine(D2D1::Point2F(cx + radius * kInvSqrt2, cy + radius * kInvSqrt2), D2D1::Point2F(box.left + 0.90f * s, box.top + 0.90f * s), brush, stroke,
                  roundCap_.get());
}

void BarExtrasPainter::DrawMusic(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, const MusicBars& bars, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink)
{
    const D2D1_RECT_F box = Square(r, 0.80f);
    const float side = box.right - box.left, bar = side * 0.11f, gap = side * 0.0925f;
    const float cy = (box.top + box.bottom) / 2;
    float x = (box.left + box.right) / 2 - (float(MusicBars::kCount) * bar + float(MusicBars::kCount - 1) * gap) / 2;
    brush->SetColor(ink);
    for (size_t i = 0; i < MusicBars::kCount; ++i, x += bar + gap) {
        const float h = std::max(bar, side * bars.Height(i));
        d2d->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, cy - h / 2, x + bar, cy + h / 2), bar / 2, bar / 2), brush);
    }
}

void BarExtrasPainter::DrawStacks(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink)
{
    winrt::com_ptr<ID2D1Factory> factory;
    d2d->GetFactory(factory.put());
    const D2D1_RECT_F box = Square(r, 0.74f);
    const float s = box.right - box.left, stroke = std::max(1.f, s * 0.075f);
    auto at = [&](float u, float v) { return D2D1::Point2F(box.left + u * s, box.top + v * s); };
    // The front folder: a body with a tab rising at its top left, rounded at every corner.
    winrt::com_ptr<ID2D1PathGeometry> folder;
    winrt::com_ptr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(folder.put())) || FAILED(folder->Open(sink.put())))
        return;
    const float rr = 0.07f;
    sink->BeginFigure(at(0.f, 0.34f + rr), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(at(0.f, 1.f - rr));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(at(0.f, 1.f), at(rr, 1.f)));
    sink->AddLine(at(0.86f - rr, 1.f));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(at(0.86f, 1.f), at(0.86f, 1.f - rr)));
    sink->AddLine(at(0.86f, 0.42f + rr));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(at(0.86f, 0.42f), at(0.86f - rr, 0.42f)));
    sink->AddLine(at(0.43f, 0.42f));
    sink->AddLine(at(0.34f, 0.26f));
    sink->AddLine(at(rr, 0.26f));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(at(0.f, 0.26f), at(0.f, 0.26f + rr)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close()))
        return;
    // The folder behind: only its top and right edges show, up and to the right of the front one.
    winrt::com_ptr<ID2D1PathGeometry> behind;
    sink = nullptr;
    if (FAILED(factory->CreatePathGeometry(behind.put())) || FAILED(behind->Open(sink.put())))
        return;
    sink->BeginFigure(at(0.30f, 0.12f), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLine(at(1.f - rr, 0.12f));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(at(1.f, 0.12f), at(1.f, 0.12f + rr)));
    sink->AddLine(at(1.f, 0.84f));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close()))
        return;
    winrt::com_ptr<ID2D1StrokeStyle> round;
    const auto props = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    if (FAILED(factory->CreateStrokeStyle(props, nullptr, 0, round.put())))
        return;
    brush->SetColor(ink);
    d2d->DrawGeometry(folder.get(), brush, stroke, round.get());
    D2D1_COLOR_F back = ink;
    back.a *= 0.55f;
    brush->SetColor(back);
    d2d->DrawGeometry(behind.get(), brush, stroke, round.get());
}

void BarExtrasPainter::DrawEarbuds(ID2D1DeviceContext2* d2d, D2D1_RECT_F r, ID2D1SolidColorBrush* brush, D2D1_COLOR_F ink)
{
    // A pair of buds, mirrored about the middle, each one solid silhouette at the buds' own proportions:
    // an oval head, its ear tip turned inward and cut off from the head by a hairline, and a slim stem
    // falling from its outer side. Built on the icon font's 24 grid (paths within 3..21).
    winrt::com_ptr<ID2D1Factory> factory;
    d2d->GetFactory(factory.put());
    if (!factory)
        return;
    const float side = std::min(r.right - r.left, r.bottom - r.top);
    const float live = side * 0.52f, k = live / 18.f; // the ink box, and the grid's scale at it
    const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    // The point `d` along `from`->`to`.
    auto along = [](D2D1_POINT_2F from, D2D1_POINT_2F to, float d) {
        const float len = std::hypot(to.x - from.x, to.y - from.y), t = len > 0.f ? std::min(1.f, d / len) : 0.f;
        return D2D1::Point2F(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t);
    };
    brush->SetColor(ink);
    for (int bud = 0; bud < 2; ++bud) {
        const bool mirrored = bud == 1;
        auto at = [&](float gx, float gy) { return D2D1::Point2F(cx + ((mirrored ? 24.f - gx : gx) - 12.f) * k, cy + (gy - 12.f) * k); };

        // The head: an oval, wider than tall.
        winrt::com_ptr<ID2D1EllipseGeometry> head;
        if (FAILED(factory->CreateEllipseGeometry(D2D1::Ellipse(at(6.0f, 8.5f), 3.0f * k, 2.8f * k), head.put())))
            return;

        // The ear tip: wide where it leaves the head, narrowing to a rounded end.
        const D2D1_POINT_2F ta = at(8.2f, 6.6f), tb = at(11.2f, 7.3f), tc = at(11.2f, 9.7f), td = at(8.2f, 10.4f);
        const float round = 0.7f * k;
        winrt::com_ptr<ID2D1PathGeometry> tip;
        winrt::com_ptr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(tip.put())) || FAILED(tip->Open(sink.put())))
            return;
        sink->BeginFigure(ta, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(along(ta, tb, round));
        sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(tb, along(tb, tc, round)));
        sink->AddLine(along(tc, td, round));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (FAILED(sink->Close()))
            return;
        sink = nullptr;

        // The stem: a slim round-ended bar laid along its axis, turned onto it.
        const D2D1_POINT_2F a = at(5.0f, 10.2f), b = at(4.3f, 17.3f);
        const float half = 1.0f * k, len = std::hypot(b.x - a.x, b.y - a.y), mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2;
        winrt::com_ptr<ID2D1RoundedRectangleGeometry> stem;
        if (FAILED(factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(mx - len / 2 - half, my - half, mx + len / 2 + half, my + half), half, half),
                                                         stem.put())))
            return;
        const D2D1_MATRIX_3X2_F turn = D2D1::Matrix3x2F::Rotation(std::atan2(b.y - a.y, b.x - a.x) * 180.f / 3.14159265f, D2D1::Point2F(mx, my));

        // The hairline where the tip meets the head: the tip reads as a part of its own.
        const D2D1_POINT_2F c0 = at(9.1f, 6.7f), c1 = at(9.1f, 10.3f);
        const float cut = 0.4f * k;
        winrt::com_ptr<ID2D1RoundedRectangleGeometry> seam;
        if (FAILED(factory->CreateRoundedRectangleGeometry(
                D2D1::RoundedRect(D2D1::RectF(std::min(c0.x, c1.x) - cut, c0.y - cut, std::max(c0.x, c1.x) + cut, c1.y + cut), cut, cut), seam.put())))
            return;

        winrt::com_ptr<ID2D1PathGeometry> headTip, whole, shaped;
        if (FAILED(factory->CreatePathGeometry(headTip.put())) || FAILED(headTip->Open(sink.put())))
            return;
        if (FAILED(head->CombineWithGeometry(tip.get(), D2D1_COMBINE_MODE_UNION, nullptr, sink.get())) || FAILED(sink->Close()))
            return;
        sink = nullptr;
        if (FAILED(factory->CreatePathGeometry(whole.put())) || FAILED(whole->Open(sink.put())))
            return;
        if (FAILED(headTip->CombineWithGeometry(stem.get(), D2D1_COMBINE_MODE_UNION, &turn, sink.get())) || FAILED(sink->Close()))
            return;
        sink = nullptr;
        if (FAILED(factory->CreatePathGeometry(shaped.put())) || FAILED(shaped->Open(sink.put())))
            return;
        if (FAILED(whole->CombineWithGeometry(seam.get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, sink.get())) || FAILED(sink->Close()))
            return;
        d2d->FillGeometry(shaped.get(), brush);
    }
}

} // namespace atrium

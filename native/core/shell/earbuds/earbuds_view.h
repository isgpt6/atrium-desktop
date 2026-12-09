// What the panels paint: a snapshot of a session, taken by the layer that owns the connection, so
// the control centre and the popup need neither a socket nor a clock. Everything here is a value:
// the panels compare two of them to decide whether to repaint.
#pragma once

#include "shell/earbuds/earbuds_messages.h"
#include "shell/earbuds/earbuds_session.h"

#include <chrono>
#include <optional>
#include <string>
#include <utility>

namespace atrium::earbuds {

struct View {
    bool connected = false;
    std::wstring name;                          // the model, as the panels title it
    Battery cells;                              // the three batteries as last reported
    Wear wear;                                  // out-of-case / in-ear detection state
    std::optional<std::chrono::seconds> boxAge; // how long ago the case last spoke; none: never
    NoiseMode noise = NoiseMode::Unknown;
    bool busy = false; // a switch is waiting for the device to agree
};

// The three modes the noise switch offers, in the order the panels lay them out: the two that do
// something first, off last. `label` is an English key for Tr, with the context that keeps "Off"
// from reading as the glass's off, or a mode from another page's word.
struct NoiseChoice {
    NoiseMode mode;
    const wchar_t* label;
    const wchar_t* context;
};

inline constexpr NoiseChoice kNoiseChoices[] = {
    {NoiseMode::Anc, L"Noise cancelling", nullptr},
    {NoiseMode::Transparency, L"Transparency mode", nullptr},
    {NoiseMode::Off, L"Off", L"noise"},
};

// The panels' reading of `session` at `now`.
inline View ViewOf(const Session& session, Session::Clock::time_point now, std::wstring name)
{
    View view;
    view.connected = session.Connected();
    view.name = std::move(name);
    view.cells = session.Cells();
    view.wear = session.Worn();
    view.boxAge = session.CaseAge(now);
    view.noise = session.Noise();
    view.busy = session.Busy();
    return view;
}

// Whether two snapshots would paint the same, so a repaint can be skipped. The case's age is
// compared in whole minutes: the card only tells fresh from stale, and a value that ticked a second
// older is not worth a repaint.
inline bool SameView(const View& a, const View& b)
{
    const auto sameCell = [](const Cell& x, const Cell& y) { return x.percent == y.percent && x.charging == y.charging && x.known == y.known; };
    const auto sameAge = [](const std::optional<std::chrono::seconds>& x, const std::optional<std::chrono::seconds>& y) {
        if (x.has_value() != y.has_value())
            return false;
        return !x || x->count() / 60 == y->count() / 60;
    };
    return a.connected == b.connected && a.name == b.name && a.noise == b.noise && a.busy == b.busy && a.cells.boxReported == b.cells.boxReported &&
           a.wear.known == b.wear.known && a.wear.inEar == b.wear.inEar && a.wear.outOfCase == b.wear.outOfCase && sameAge(a.boxAge, b.boxAge) &&
           sameCell(a.cells.left, b.cells.left) && sameCell(a.cells.right, b.cells.right) && sameCell(a.cells.box, b.cells.box);
}

} // namespace atrium::earbuds

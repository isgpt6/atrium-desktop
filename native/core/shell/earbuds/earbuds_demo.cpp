#include "shell/earbuds/earbuds_demo.h"

#include "shell/earbuds/earbuds_config.h"

#include <windows.h>

#include <thread>

namespace atrium::earbuds {

namespace {

// The pair as it looks when it is lifted out of the case: a little under full, the right bud on the
// charger, the case nearly full. A test that wants other numbers keeps its own FakeDevice.
constexpr int kLeftPercent = 72;
constexpr int kRightPercent = 68;
constexpr int kCasePercent = 96;

// The case stops speaking the moment the buds leave it, and that silence is what the panel draws as
// a greyed cell with an age beside it. Nobody can see that without taking a pair out, so the demo
// does it on a timer instead: two minutes in, the reading starts to age.
constexpr unsigned long long kCaseSpeaksFor = 120000;

constexpr const wchar_t* kName = L"Air4 Pro";

} // namespace

bool DemoChannel::Open()
{
    device_ = FakeDevice{};
    device_.battery.left = Cell{kLeftPercent, false, true};
    device_.battery.right = Cell{kRightPercent, true, true};
    device_.battery.box = Cell{kCasePercent, false, true};
    device_.battery.boxReported = true;
    device_.noiseIndex = DefaultConfig().noise.anc;
    pending_.clear();
    taken_ = 0;
    caseWent_ = false;
    openedAt_ = GetTickCount64();
    return true;
}

void DemoChannel::Close()
{
    pending_.clear();
    taken_ = 0;
}

bool DemoChannel::Write(const uint8_t* data, size_t size)
{
    if (size != 0)
        device_.Write(data, size, pending_);
    return true;
}

std::optional<size_t> DemoChannel::Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait)
{
    if (!caseWent_ && GetTickCount64() - openedAt_ >= kCaseSpeaksFor) {
        caseWent_ = true;
        device_.reportBox = false; // the buds are out: from here the case says nothing
    }
    if (taken_ < pending_.size()) {
        size_t count = pending_.size() - taken_;
        if (count > capacity)
            count = capacity;
        for (size_t i = 0; i < count; ++i)
            buffer[i] = pending_[taken_ + i];
        taken_ += count;
        if (taken_ == pending_.size()) {
            pending_.clear();
            taken_ = 0;
        }
        return count;
    }
    // Nothing to say yet. Waiting here rather than answering at once is what keeps the session's
    // loop from spinning, and it is what a real link does between readings.
    std::this_thread::sleep_for(wait);
    return size_t{0};
}

std::wstring DemoChannel::Name() const { return kName; }

} // namespace atrium::earbuds

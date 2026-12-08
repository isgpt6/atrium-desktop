#include "shell/earbuds/earbuds_host.h"

#include "log.h"
#include "shell/earbuds/earbuds_config.h"
#include "shell/earbuds/earbuds_link.h"

#include <utility>

namespace atrium::earbuds {

namespace {

// How long one read waits before the loop goes round anyway. Small enough that a switch pressed in
// the panel reaches the earphones while the finger is still on it, large enough not to spin.
constexpr auto kSlice = std::chrono::milliseconds(250);

constexpr size_t kBuffer = 2048;

} // namespace

Host::Host(Factory factory, Watcher watcher) : factory_(std::move(factory)), watcher_(std::move(watcher))
{
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

Host::~Host()
{
    Stop();
    if (wake_)
        CloseHandle(wake_);
}

void Host::Start()
{
    if (thread_.joinable())
        return;
    stopping_ = false;
    thread_ = std::thread([this] { Run(); });
}

void Host::Stop()
{
    stopping_ = true;
    if (wake_)
        SetEvent(wake_);
    if (thread_.joinable())
        thread_.join();
}

void Host::RequestNoise(NoiseMode mode)
{
    {
        std::lock_guard lock(mutex_);
        requested_ = mode;
    }
    if (wake_)
        SetEvent(wake_);
}

View Host::Snapshot() const
{
    std::lock_guard lock(mutex_);
    return view_;
}

void Host::Wait(std::chrono::milliseconds how)
{
    // The event is what makes Stop and a pending switch immediate; the timeout is the fallback.
    if (wake_)
        WaitForSingleObject(wake_, static_cast<DWORD>(how.count()));
}

void Host::Run()
{
    PrepareThreadForDevices();
    uint8_t buffer[kBuffer];
    int attempt = 0;
    while (!stopping_) {
        std::unique_ptr<IByteChannel> channel = factory_ ? factory_() : nullptr;
        if (!channel)
            break;
        if (!channel->Open()) {
            Wait(RetryDelay(++attempt));
            continue;
        }
        attempt = 0;
        name_ = channel->Name();
        session_.OnConnected(Session::Clock::now());
        Publish();
        while (!stopping_) {
            ApplyRequest();
            Flush(*channel);
            const std::optional<size_t> got = channel->Read(buffer, sizeof buffer, kSlice);
            if (!got)
                break; // the link has gone
            const auto now = Session::Clock::now();
            if (*got)
                session_.OnData(buffer, *got, now);
            session_.Tick(now);
            Flush(*channel);
            Publish();
            if (session_.Stalled())
                break; // asked twice and not answered: connect again rather than keep asking
        }
        channel->Close();
        session_.OnDisconnected();
        Publish();
        if (!stopping_)
            Wait(RetryDelay(++attempt));
    }
}

void Host::ApplyRequest()
{
    std::optional<NoiseMode> mode;
    {
        std::lock_guard lock(mutex_);
        mode.swap(requested_);
    }
    if (mode)
        session_.RequestNoise(*mode, Session::Clock::now());
}

void Host::Flush(IByteChannel& channel)
{
    const std::vector<uint8_t> out = session_.TakeOutgoing();
    if (!out.empty() && !channel.Write(out.data(), out.size()))
        channel.Close(); // the write is the first thing to fail when the pair goes away
}

void Host::Publish()
{
    const View next = ViewOf(session_, Session::Clock::now(), name_);
    View published;
    {
        std::lock_guard lock(mutex_);
        if (SameView(view_, next))
            return;
        view_ = next;
        published = view_;
    }
    if (watcher_)
        watcher_(published);
}

} // namespace atrium::earbuds

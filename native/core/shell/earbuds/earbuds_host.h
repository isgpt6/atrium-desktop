// The whole conversation, on a thread of its own: connect, introduce, poll, carry the panel's
// switch to the device, publish what changed. The panels never wait on any of it, and the session
// is only ever touched from this one thread, so there is no lock around it.
#pragma once

#include "shell/earbuds/earbuds_channel.h"
#include "shell/earbuds/earbuds_session.h"
#include "shell/earbuds/earbuds_view.h"

#include <windows.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace atrium::earbuds {

class Host {
public:
    // How a channel is made. The default one talks to the earphones; a test hands in a fake.
    using Factory = std::function<std::unique_ptr<IByteChannel>()>;
    using Watcher = std::function<void(const View&)>;

    Host(Factory factory, Watcher watcher);
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    // Safe to call twice. Starting with no pair in range is normal: it waits and asks again.
    void Start();
    // Wakes the retry loop immediately (e.g. on WM_DEVICECHANGE when Bluetooth connects).
    void Wake();
    // Joins the thread. An attempt already under way finishes first, so this can take as long as
    // Windows' own connect timeout when the pair was in range but silent.
    void Stop();

    // The switch in the panel. The device is asked; the view changes only when it has answered.
    void RequestNoise(NoiseMode mode);

    // What the panels paint, as of the last publish. Never blocks for long: it takes one lock.
    View Snapshot() const;

private:
    void Run();
    void ApplyRequest();
    void Flush(IByteChannel& channel);
    void Publish();
    void Wait(std::chrono::milliseconds how);

    Factory factory_;
    Watcher watcher_;
    mutable std::mutex mutex_;
    View view_;
    std::optional<NoiseMode> requested_;
    std::wstring name_; // only the thread below writes it
    bool trace_ = false; // ATRIUM_EARBUDS_TRACE: every frame both ways, in the log
    HANDLE wake_ = nullptr;
    std::thread thread_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> wakeRequested_{false};
    Session session_;
};

} // namespace atrium::earbuds

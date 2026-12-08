// The one part that touches a device: a duplex byte stream. Everything above it is pure logic,
// which is what lets the whole session be exercised without earphones.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace atrium::earbuds {

class IByteChannel {
public:
    IByteChannel() = default;
    IByteChannel(const IByteChannel&) = delete;
    IByteChannel& operator=(const IByteChannel&) = delete;
    virtual ~IByteChannel() = default;

    // Connects to the earphones. False when they are not reachable (off, out of range, or already
    // held by another host): the caller retries later, never in a tight loop.
    virtual bool Open() = 0;
    virtual void Close() = 0;
    virtual bool Write(const uint8_t* data, size_t size) = 0;

    // Called with whatever the device sent, from the channel's own thread; `onClosed` when the
    // link goes away (the device was put back in its case, went out of range, or the machine woke
    // from sleep without it).
    std::function<void(const uint8_t*, size_t)> onData;
    std::function<void()> onClosed;
};

} // namespace atrium::earbuds

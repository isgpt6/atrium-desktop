// The one part that touches a device: a duplex byte stream. Everything above it is pure logic,
// which is what lets the whole session be exercised without earphones.
//
// It is pulled rather than pushed: the owner asks for bytes and says how long it is willing to
// wait. One thread then does everything — read, write, tick, publish — so no lock guards the
// session and no callback arrives from a thread nobody owns.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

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

    // Waits up to `wait` for the device to say something, then puts at most `capacity` bytes in
    // `buffer`. No value at all means the link has gone: the device was put back in its case, went
    // out of range, or the machine woke from sleep without it.
    virtual std::optional<size_t> Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait) = 0;

    // The model, once the link is up: what the panel puts over the three batteries.
    virtual std::wstring Name() const { return {}; }
};

} // namespace atrium::earbuds

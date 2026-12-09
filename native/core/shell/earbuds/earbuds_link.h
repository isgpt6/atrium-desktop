// The channel that is not a fake: an RFCOMM socket to the service the earphones answer on.
//
// It is the same three calls EncoDeck makes, cut down to the one service this panel needs: ask
// Windows for a device that advertises the service, ask for that service, open a stream socket to
// it. Nothing is discovered by hand and no radio is scanned — a pair that is off simply is not in
// the list, which is exactly the answer wanted.
#pragma once

#include "shell/earbuds/earbuds_channel.h"

#include <memory>

namespace atrium::earbuds {

// Must be called once on any thread that will open a channel: the device APIs live in a COM
// apartment, and the thread that owns the session is not the one Windows made.
void PrepareThreadForDevices();

class RfcommChannel final : public IByteChannel {
public:
    RfcommChannel();
    ~RfcommChannel() override;
    RfcommChannel(const RfcommChannel&) = delete;
    RfcommChannel& operator=(const RfcommChannel&) = delete;

    bool Open() override;
    void Close() override;
    bool Write(const uint8_t* data, size_t size) override;
    std::optional<size_t> Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait) override;
    std::wstring Name() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace atrium::earbuds

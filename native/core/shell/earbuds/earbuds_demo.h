// A pair that is not there. Everything above the channel — the session, its thread, the panels,
// the card, the Dock entry — is exactly what ships; only the bytes come from memory instead of a
// socket. It exists so the whole thing can be looked at and driven on a machine with nothing
// paired, which is otherwise the one part of this feature nobody can check without a pair in hand.
#pragma once

#include "shell/earbuds/earbuds_channel.h"
#include "shell/earbuds/earbuds_fake.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace atrium::earbuds {

class DemoChannel final : public IByteChannel {
public:
    DemoChannel() = default;

    bool Open() override;
    void Close() override;
    bool Write(const uint8_t* data, size_t size) override;
    std::optional<size_t> Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait) override;
    std::wstring Name() const override;

private:
    FakeDevice device_;
    std::vector<uint8_t> pending_; // what the device has answered and nobody has read yet
    size_t taken_ = 0;
    unsigned long long openedAt_ = 0;
    bool caseWent_ = false;
};

} // namespace atrium::earbuds

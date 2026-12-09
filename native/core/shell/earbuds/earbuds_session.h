// One conversation with the earphones, with none of the plumbing: no threads, no sockets, no clock
// of its own. The caller hands it bytes and the time, takes the bytes it wants written, and reads
// the state — which is what lets the whole flow run against a fake device in a unit test.
//
// The flow follows the OPPO sequence EncoDeck works through, cut down to what this panel needs:
// introduce, ask the state, then a battery reading every 30 seconds. Events are subscribed but not
// relied on: on the Air4 Pro both subscribe and codec queries timed out on 24 of 24 attempts, so
// polling is the floor and a pushed event is only a bonus.
#pragma once

#include "shell/earbuds/earbuds_config.h"
#include "shell/earbuds/earbuds_frame.h"
#include "shell/earbuds/earbuds_messages.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace atrium::earbuds {

class Session {
public:
    using Clock = std::chrono::steady_clock;

    explicit Session(Config config = DefaultConfig());

    // The channel opened: the session introduces itself, subscribes and asks for the state.
    void OnConnected(Clock::time_point now);
    // The channel dropped: the buds went into their case, out of range, or the machine slept.
    void OnDisconnected();
    void OnData(const uint8_t* data, size_t size, Clock::time_point now);
    void Tick(Clock::time_point now);

    // The switch in the panel. The mode changes only once the device has answered: an unacknowledged
    // write is rolled back, so the panel never shows a mode the earphones are not in.
    void RequestNoise(NoiseMode mode, Clock::time_point now);

    std::vector<uint8_t> TakeOutgoing();

    bool Connected() const { return connected_; }
    const Battery& Cells() const { return battery_; }
    const Wear& Worn() const { return wear_; }
    NoiseMode Noise() const { return noise_; }
    bool Busy() const { return pendingNoise_.has_value(); }
    // The link stopped answering: drop the channel and connect again rather than keep asking.
    bool Stalled() const { return stalled_; }
    // How long ago the case last reported itself. The buds stop speaking about it once they leave,
    // so the panel greys the value out and says when it was read; nothing is fresh at zero.
    std::optional<std::chrono::seconds> CaseAge(Clock::time_point now) const;

private:
    void Send(uint16_t command, uint8_t seq, const std::vector<uint8_t>& payload);
    void AskState(Clock::time_point now);
    void Handle(const Packet& packet, Clock::time_point now);
    void Answered();
    void Settle();
    void Rollback();

    Config config_;
    Decoder decoder_;
    std::vector<uint8_t> outgoing_;
    Battery battery_;
    Wear wear_;
    NoiseMode noise_ = NoiseMode::Unknown;
    NoiseMode beforeWrite_ = NoiseMode::Unknown;
    std::optional<NoiseMode> pendingNoise_;
    std::optional<Clock::time_point> caseReadAt_;
    Clock::time_point polled_, deadline_;
    uint8_t seq_ = 0x10;
    int missed_ = 0;
    bool connected_ = false, stalled_ = false, awaiting_ = false;
};

} // namespace atrium::earbuds

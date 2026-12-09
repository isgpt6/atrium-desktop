// A stand-in for the earphones, in memory: it decodes what a session writes and answers the way
// the device does, including the two behaviours that make protocols awkward — a write that is
// acknowledged but not applied, and a device that has stopped answering altogether.
#pragma once

#include "shell/earbuds/earbuds_frame.h"
#include "shell/earbuds/earbuds_messages.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace atrium::earbuds {

class FakeDevice {
public:
    // Takes what was written, appends whatever the device would answer.
    void Write(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

    Battery battery;
    bool reportBox = true;  // false: the buds left the case, which is no longer spoken about
    int noiseIndex = 5;     // what a noise query answers: the Air4 Pro's ANC
    bool applyNoise = true; // false: answers success but keeps the mode it had
    bool answerNoise = true; // false: the write fails with a status
    bool silent = false;    // nothing answers at all
    int queries = 0;        // how many state queries it has seen

private:
    std::vector<uint8_t> BatteryPayload() const;
    std::vector<uint8_t> NoiseSetAnswer(const std::vector<uint8_t>& payload);
    void Handle(const Packet& packet, std::vector<uint8_t>& out);

    Decoder decoder_;
};

} // namespace atrium::earbuds

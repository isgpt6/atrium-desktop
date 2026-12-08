// What a session with the earphones can only learn from the device itself. Everything here is a
// placeholder for the OPPO Enco Air4 Pro (product id 0x067C10) until one capture reads it back:
// see section 2.3 of AI_COLLABORATION.md for the three commands that fill the table in.
#pragma once

#include <chrono>
#include <cstdint>

namespace atrium::earbuds {

// The noise-control indices the model reports and accepts (0x010C subtype 1 and 0x0404). The
// values below are the ones an Enco X4 reports, which is what a model should fall back to.
// stage0-air4pro: read 0x010C subtype 2 on the Air4 Pro and pin the three indices here.
struct NoiseIndices {
    uint8_t off = 3;
    uint8_t anc = 4;
    uint8_t transparency = 8;
};

struct Config {
    NoiseIndices noise;
    // How many cells 0x8106 reports: 2 when the buds are out of the case (left and right only),
    // 3 when it joins in. The count in the report itself is what decides; this only says what to
    // expect before the first reading. stage0-air4pro: confirm the Air4 Pro reports three.
    int batteryCells = 3;
    // A battery reading every 30 seconds while a consumer is on screen: the events that would
    // replace it were not subscribable on the Air4 Pro (24 of 24 attempts timed out).
    std::chrono::seconds poll{30};
    // A command unanswered this long counts as lost; two loses in a row and the link is dropped.
    std::chrono::seconds timeout{3};
};

const Config& DefaultConfig();

// How long to wait before the next attempt after `attempt` failed ones in a row: two seconds at
// first, then further apart, and no further than half a minute — a pair that is switched off must
// not be asked twenty times a second, and one that comes back must be found within a few seconds.
std::chrono::milliseconds RetryDelay(int attempt);

} // namespace atrium::earbuds

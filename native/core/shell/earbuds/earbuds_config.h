// What a session with the earphones can only learn from the device itself. Everything here is a
// placeholder for the OPPO Enco Air4 Pro (product id 0x067C10) until one capture reads it back:
// see section 2.3 of AI_COLLABORATION.md for the three commands that fill the table in.
#pragma once

#include <chrono>
#include <cstdint>

namespace atrium::earbuds {

// The noise-control indices the Air4 Pro reports and accepts (0x010C and 0x0404). The status mask
// is a single byte and the mode is the set bit's position: 0x01 (index 0) off, 0x20 (index 5) ANC,
// 0x04 (index 2) transparency — captured on the device and confirmed against three live switches.
struct NoiseIndices {
    uint8_t off = 0;
    uint8_t anc = 5;
    uint8_t transparency = 2;
};

struct Config {
    NoiseIndices noise;
    // How many cells 0x8106 reports: 2 when the buds are out of the case (left and right only),
    // 3 when it joins in. The count in the report itself is what decides; this only says what to
    // expect before the first reading. The Air4 Pro reports all three (left, right and case).
    int batteryCells = 3;
    // The state poll also drives the in-ear popup, and the Air4 Pro does not emit wear events
    // (24 of 24 subscribe attempts timed out), so a quick remove-and-reinsert can otherwise fall
    // between two reads and miss its rising edge. 3 seconds keeps that window tight while staying
    // light on the RFCOMM link.
    std::chrono::seconds poll{3};
    // A command unanswered this long counts as lost; two loses in a row and the link is dropped.
    std::chrono::seconds timeout{3};
};

const Config& DefaultConfig();

// How long to wait before the next attempt after `attempt` failed ones in a row: two seconds at
// first, then further apart, and no further than half a minute — a pair that is switched off must
// not be asked twenty times a second, and one that comes back must be found within a few seconds.
std::chrono::milliseconds RetryDelay(int attempt);

} // namespace atrium::earbuds

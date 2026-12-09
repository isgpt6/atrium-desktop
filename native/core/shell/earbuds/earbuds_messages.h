// The application layer: which command says what, and how the device's answers read. Every format
// here comes from the protocol notes in the EncoDeck repository (docs/PROTOCOL_FINDINGS.md), which
// were taken from a real Enco X4; the Air4 Pro shares the layout and only differs in the indices.
// No code from that project is used: this is the wire format reimplemented.
#pragma once

#include "shell/earbuds/earbuds_config.h"

#include <cstdint>
#include <vector>

namespace atrium::earbuds {

// Queries (group 01) and the two settings a session needs (group 04).
constexpr uint16_t kHandshake = 0x0100;
constexpr uint16_t kProductId = 0x0103;
constexpr uint16_t kFirmware = 0x0105;
constexpr uint16_t kBattery = 0x0106;
constexpr uint16_t kWear = 0x0109;
constexpr uint16_t kNoiseQuery = 0x010C;
constexpr uint16_t kEventQuery = 0x0200;
constexpr uint16_t kEventSubscribe = 0x0205;
constexpr uint16_t kNoiseSet = 0x0404;
// What the device itself sends: an event (event 01 battery, 02 wear, 03 noise) and the two requests
// it makes of the host once the channel opens (the time, and the host's capabilities).
constexpr uint16_t kEvent = 0x0204;
constexpr uint16_t kTimeRequest = 0x0500;
constexpr uint16_t kCapabilityRequest = 0x051C;
constexpr uint16_t kResponseBit = 0x8000;
// The sequence a state query conventionally carries; responses echo it.
constexpr uint8_t kStateSeq = 0xF0;

enum class NoiseMode { Unknown, Off, Anc, Transparency };

struct Cell {
    int percent = -1; // 0..100; -1 until the device reports it
    bool charging = false;
    bool known = false;
};

// The three batteries. The case stops being reported the moment the buds leave it, so its value is
// kept and `reported` says whether the last reading still spoke about it.
struct Battery {
    Cell left;
    Cell right;
    Cell box;
    bool boxReported = false;
};

struct Wear {
    bool outOfCase = false;
    bool inEar = false;
    bool lidOpen = false;
    bool known = false;
};

bool Succeeded(const std::vector<uint8_t>& payload);

// `[flag][n]{component, value}*n`: component 1 the left bud, 2 the right, 3 the case; the value's
// bit 7 is charging and bits 0-6 the percent. `flag` reads as the session status on most models
// and as the in-case state on others, so it is not interpreted here: the counts decide.
bool ParseBattery(const std::vector<uint8_t>& payload, Battery& out);

// `[n]{component, flag}*n`, the flag's bit 0 out of the case, bit 1 in the ear, bit 2 the lid open.
// stage0-air4pro: the Air4 Pro's wear report is not captured yet; the last byte is taken as the
// flags of the single component a headset reports, which fits the X4's three samples.
bool ParseWear(const std::vector<uint8_t>& payload, Wear& out);

// `[status][subtype][type][mask little endian]`: the mode in use is the index whose bit is set.
bool ParseNoise(const std::vector<uint8_t>& payload, int& index);

// An event 03 (`03 01 01 [mask…]`): the device switched noise control itself (a touch, the phone).
bool ParseNoiseEvent(const std::vector<uint8_t>& payload, int& index);

// Which mode an index stands for, and the single-bit mask that asks for it.
NoiseMode ModeOfIndex(int index, const Config& config);
std::vector<uint8_t> MaskOfIndex(int index);

// The payloads a session sends. The sequences are the caller's; 0xF0 is what a state query uses.
std::vector<uint8_t> SubscribePayload();
std::vector<uint8_t> NoiseQueryPayload();
std::vector<uint8_t> NoiseSetPayload(int index);
// `[00][seconds little endian]`, answering the device's own time request.
std::vector<uint8_t> TimeReplyPayload(uint32_t unixSeconds);
// `[00][capability bits]`: the Air4 Pro does not need them yet, an empty list is accepted.
std::vector<uint8_t> CapabilityReplyPayload(const std::vector<uint8_t>& bits);

} // namespace atrium::earbuds

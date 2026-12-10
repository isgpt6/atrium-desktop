#include "shell/earbuds/earbuds_messages.h"

namespace atrium::earbuds {

namespace {

// The mode in use is the index whose bit the answer's mask has set, counted from the mask's first
// byte; a well-behaved device sets exactly one.
bool IndexInMask(const std::vector<uint8_t>& payload, size_t offset, int& index)
{
    if (payload.size() <= offset)
        return false;
    int found = -1;
    for (size_t i = offset; i < payload.size(); ++i) {
        for (int bit = 0; bit < 8; ++bit) {
            if ((payload[i] & (1 << bit)) != 0) {
                const int candidate = int((i - offset) * 8) + bit;
                found = found < 0 || candidate < found ? candidate : found;
            }
        }
    }
    if (found < 0)
        return false;
    index = found;
    return true;
}

} // namespace

bool Succeeded(const std::vector<uint8_t>& payload) { return !payload.empty() && payload.front() == 0x00; }

bool ParseBattery(const std::vector<uint8_t>& payload, Battery& out)
{
    if (payload.size() < 2)
        return false;
    const size_t count = payload[1];
    if (count == 0 || payload.size() < 2 + count * 2)
        return false; // the report's own count disagrees with its length
    Battery battery;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t component = payload[2 + i * 2];
        const uint8_t value = payload[3 + i * 2];
        Cell* cell = component == 1 ? &battery.left : component == 2 ? &battery.right : component == 3 ? &battery.box : nullptr;
        if (!cell)
            continue; // a component this protocol does not know
        const int percent = int(value & 0x7F);
        cell->percent = percent > 100 ? 100 : percent;
        cell->charging = (value & 0x80) != 0;
        cell->known = true;
    }
    if (!battery.left.known && !battery.right.known && !battery.box.known)
        return false;
    battery.boxReported = battery.box.known;
    out = battery;
    return true;
}

bool ParseWear(const std::vector<uint8_t>& payload, Wear& out)
{
    // `[status][n]{component, flag}*n`: each bud reports its own flag (bit 0 out of the case,
    // bit 1 in the ear) and the case reports the lid (bit 2). A bud in the ear counts when either
    // one says so; the case's flag only speaks for the lid.
    if (payload.size() < 2)
        return false;
    const size_t count = payload[1];
    if (count == 0 || payload.size() < 2 + count * 2)
        return false;
    Wear wear;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t component = payload[2 + i * 2];
        const uint8_t flags = payload[3 + i * 2];
        if (component == 3) {
            wear.lidOpen = (flags & 0x04) != 0;
        } else {
            wear.outOfCase = wear.outOfCase || (flags & 0x01) != 0;
            wear.inEar = wear.inEar || (flags & 0x02) != 0;
        }
    }
    wear.known = true;
    out = wear;
    return true;
}

bool ParseNoise(const std::vector<uint8_t>& payload, int& index)
{
    // The status, the subtype asked for and the type of answer, then the mask.
    return IndexInMask(payload, 3, index);
}

bool ParseNoiseEvent(const std::vector<uint8_t>& payload, int& index)
{
    // `03 01 01` then the mask: the event id, its subtype and version.
    return IndexInMask(payload, 3, index);
}

NoiseMode ModeOfIndex(int index, const Config& config)
{
    if (index < 0)
        return NoiseMode::Unknown;
    if (index == config.noise.off)
        return NoiseMode::Off;
    if (index == config.noise.anc)
        return NoiseMode::Anc;
    if (index == config.noise.transparency)
        return NoiseMode::Transparency;
    // The rest of the tree OPPO models report: the three top-level indices and their children.
    switch (index) {
    case 0:
    case 3: return NoiseMode::Off;
    case 1:
    case 4:
    case 5:
    case 6:
    case 7:
    case 11:
    case 12:
    case 13:
    case 14: return NoiseMode::Anc;
    case 2:
    case 8: return NoiseMode::Transparency;
    default: return NoiseMode::Unknown;
    }
}

std::vector<uint8_t> MaskOfIndex(int index)
{
    if (index < 0 || index > 63)
        return {};
    std::vector<uint8_t> mask(size_t(index) / 8 + 1, 0x00);
    mask[size_t(index) / 8] = uint8_t(1u << (index % 8));
    return mask;
}

std::vector<uint8_t> SubscribePayload()
{
    // Only the events this session handles: battery, wear and noise control.
    return {0x03, 0x01, 0x02, 0x03};
}

std::vector<uint8_t> NoiseQueryPayload() { return {0x01, 0x01}; }

std::vector<uint8_t> NoiseSetPayload(int index)
{
    std::vector<uint8_t> payload{0x01, 0x01};
    const std::vector<uint8_t> mask = MaskOfIndex(index);
    payload.insert(payload.end(), mask.begin(), mask.end());
    return payload;
}

std::vector<uint8_t> TimeReplyPayload(uint32_t unixSeconds)
{
    std::vector<uint8_t> payload{0x00};
    payload.push_back(uint8_t(unixSeconds & 0xFF));
    payload.push_back(uint8_t((unixSeconds >> 8) & 0xFF));
    payload.push_back(uint8_t((unixSeconds >> 16) & 0xFF));
    payload.push_back(uint8_t((unixSeconds >> 24) & 0xFF));
    return payload;
}

std::vector<uint8_t> CapabilityReplyPayload(const std::vector<uint8_t>& bits)
{
    std::vector<uint8_t> payload{0x00};
    payload.insert(payload.end(), bits.begin(), bits.end());
    return payload;
}

} // namespace atrium::earbuds

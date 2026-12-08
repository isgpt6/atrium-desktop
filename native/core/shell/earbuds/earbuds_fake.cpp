#include "shell/earbuds/earbuds_fake.h"

namespace atrium::earbuds {

namespace {

int IndexFromMask(const std::vector<uint8_t>& payload, size_t offset)
{
    for (size_t i = offset; i < payload.size(); ++i)
        for (int bit = 0; bit < 8; ++bit)
            if ((payload[i] & (1 << bit)) != 0)
                return int((i - offset) * 8) + bit;
    return -1;
}

void AddCell(std::vector<uint8_t>& payload, uint8_t component, const Cell& cell)
{
    if (!cell.known)
        return;
    payload.push_back(component);
    payload.push_back(uint8_t((cell.charging ? 0x80 : 0x00) | (cell.percent & 0x7F)));
}

} // namespace

void FakeDevice::Write(const uint8_t* data, size_t size, std::vector<uint8_t>& out)
{
    if (silent)
        return;
    decoder_.Feed(data, size);
    Packet packet;
    while (decoder_.Next(packet))
        Handle(packet, out);
}

std::vector<uint8_t> FakeDevice::BatteryPayload() const
{
    const bool speakOfCase = reportBox && battery.box.known;
    uint8_t count = 0;
    if (battery.left.known)
        ++count;
    if (battery.right.known)
        ++count;
    if (speakOfCase)
        ++count;
    std::vector<uint8_t> payload{0x00, count};
    AddCell(payload, 1, battery.left);
    AddCell(payload, 2, battery.right);
    if (speakOfCase)
        AddCell(payload, 3, battery.box);
    return payload;
}

std::vector<uint8_t> FakeDevice::NoiseSetAnswer(const std::vector<uint8_t>& payload)
{
    const int index = IndexFromMask(payload, 2);
    if (index < 0 || !answerNoise)
        return {0x01};
    if (applyNoise)
        noiseIndex = index;
    return {0x00};
}

void FakeDevice::Handle(const Packet& packet, std::vector<uint8_t>& out)
{
    std::vector<uint8_t> payload;
    switch (packet.command) {
    case kHandshake:
        payload = {0x00, 0xFF, 0x77, 0x5A, 0xEE, 0xEE, 0x8F, 0xA6, 0x5F, 0x17, 0x00};
        break;
    case kProductId:
        payload = {0x00, 0x10, 0x6C, 0x06}; // 0x067C10: the Air4 Pro
        break;
    case kEventQuery:
        payload = {0x00, 0x09, 0x01, 0x02, 0x03, 0x04, 0x08, 0x0B, 0xF1, 0xF2, 0xF3};
        break;
    case kEventSubscribe:
        payload = {0x00};
        break;
    case kBattery:
        ++queries;
        payload = BatteryPayload();
        break;
    case kWear:
        payload = {0x01, 0x07}; // out of the case, in the ear, lid open
        break;
    case kNoiseQuery: {
        payload = {0x00, 0x01, 0x01};
        const std::vector<uint8_t> mask = MaskOfIndex(noiseIndex);
        payload.insert(payload.end(), mask.begin(), mask.end());
        break;
    }
    case kNoiseSet:
        payload = NoiseSetAnswer(packet.payload);
        break;
    default:
        return; // a command the device does not know is left unanswered, as a real one does
    }
    const std::vector<uint8_t> frame = EncodePacket(uint16_t(packet.command | kResponseBit), packet.seq, payload);
    out.insert(out.end(), frame.begin(), frame.end());
}

} // namespace atrium::earbuds

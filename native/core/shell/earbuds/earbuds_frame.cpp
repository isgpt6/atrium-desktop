#include "shell/earbuds/earbuds_frame.h"

#include <algorithm>

namespace atrium::earbuds {

namespace {

constexpr uint8_t kStart = 0xAA;
constexpr size_t kMaxLength = 660; // the widest frame a serial port profile link carries
constexpr size_t kHeaderSize = 5;  // command (2), sequence (1), payload length (2)
constexpr uint8_t kControlWhole = 0, kControlFirst = 1, kControlLast = 3;

bool Unpack(const std::vector<uint8_t>& packet, Packet& out)
{
    if (packet.size() < kHeaderSize)
        return false;
    const size_t declared = size_t(packet[3]) | (size_t(packet[4]) << 8);
    if (packet.size() != kHeaderSize + declared)
        return false; // the frame's length and the packet's disagree: not this protocol's frame
    out.command = uint16_t(packet[0] | (packet[1] << 8));
    out.seq = packet[2];
    out.payload.assign(packet.begin() + std::ptrdiff_t(kHeaderSize), packet.end());
    return true;
}

} // namespace

std::wstring HexDump(const uint8_t* data, size_t size)
{
    constexpr size_t kShown = 48; // one frame's worth; a longer read is cut with a note
    constexpr const wchar_t* kDigits = L"0123456789ABCDEF";
    const size_t shown = std::min(size, kShown);
    std::wstring out;
    out.reserve(shown * 3 + 24);
    for (size_t i = 0; i < shown; ++i) {
        if (i != 0)
            out.push_back(L' ');
        out.push_back(kDigits[data[i] >> 4]);
        out.push_back(kDigits[data[i] & 0x0F]);
    }
    if (size > shown)
        out += L" … (" + std::to_wstring(size - shown) + L" more)";
    return out;
}

std::vector<uint8_t> EncodePacket(uint16_t command, uint8_t seq, const std::vector<uint8_t>& payload)
{
    std::vector<uint8_t> out;
    out.reserve(payload.size() + 9);
    out.push_back(kStart);
    // The length counts everything after it: the control byte, the reserved zero and the packet.
    size_t rest = payload.size() + 7;
    do {
        const uint8_t b = uint8_t(rest & 0x7F);
        rest >>= 7;
        out.push_back(uint8_t(b | (rest ? 0x80 : 0x00)));
    } while (rest);
    out.push_back(0x00); // control: one whole packet
    out.push_back(0x00); // reserved
    out.push_back(uint8_t(command & 0xFF));
    out.push_back(uint8_t(command >> 8));
    out.push_back(seq);
    out.push_back(uint8_t(payload.size() & 0xFF));
    out.push_back(uint8_t(payload.size() >> 8));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

void Decoder::Feed(const uint8_t* data, size_t size)
{
    if (data && size)
        buffer_.insert(buffer_.end(), data, data + size);
}

void Decoder::Reset()
{
    buffer_.clear();
    fragments_.clear();
}

void Decoder::Resync()
{
    if (buffer_.empty())
        return;
    const auto next = std::find(buffer_.begin() + 1, buffer_.end(), kStart);
    buffer_.erase(buffer_.begin(), next);
}

bool Decoder::Next(Packet& out)
{
    Step step;
    do {
        step = Take(out);
    } while (step == Step::Again);
    return step == Step::Ready;
}

Decoder::Step Decoder::Take(Packet& out)
{
    if (buffer_.size() < 2)
        return Step::NeedMore;
    if (buffer_.front() != kStart) {
        Resync();
        return Step::Again;
    }
    size_t length = 0, used = 1, shift = 0;
    for (;;) {
        if (used >= buffer_.size())
            return Step::NeedMore;
        const uint8_t b = buffer_[used++];
        if (shift > 14) { // longer than this protocol's length ever is
            Resync();
            return Step::Again;
        }
        length |= size_t(b & 0x7F) << shift;
        shift += 7;
        if ((b & 0x80) == 0)
            break;
    }
    if (length < 2 || length > kMaxLength) {
        Resync();
        return Step::Again;
    }
    const size_t total = used + length;
    if (buffer_.size() < total)
        return Step::NeedMore;
    const uint8_t control = buffer_[used];
    size_t body = used + 2; // past the control byte and the reserved zero
    if ((control & 0x03) != 0)
        ++body; // a fragmented frame carries its number
    if (body > total) {
        Resync();
        return Step::Again;
    }
    const std::vector<uint8_t> packet(buffer_.begin() + std::ptrdiff_t(body), buffer_.begin() + std::ptrdiff_t(total));
    buffer_.erase(buffer_.begin(), buffer_.begin() + std::ptrdiff_t(total));
    return Accept(control & 0x03, packet, out);
}

Decoder::Step Decoder::Accept(uint8_t control, const std::vector<uint8_t>& packet, Packet& out)
{
    if (control == kControlWhole) {
        if (Unpack(packet, out))
            return Step::Ready;
        Resync(); // the payload length disagreed: the 0xAA it started on was not a frame
        return Step::Again;
    }
    if (control == kControlFirst) {
        fragments_ = packet;
        return Step::Again;
    }
    if (fragments_.empty())
        return Step::Again; // a middle or last fragment whose start was lost
    fragments_.insert(fragments_.end(), packet.begin(), packet.end());
    if (control != kControlLast)
        return Step::Again;
    std::vector<uint8_t> whole;
    whole.swap(fragments_);
    return Unpack(whole, out) ? Step::Ready : Step::Again;
}

} // namespace atrium::earbuds

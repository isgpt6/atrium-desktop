// The link frame the OPPO earphones speak over their control channel: 0xAA, a base-128 length,
// a control byte, a reserved zero, an optional fragment number, then the application packet.
// Deliberately only the wire format: no sockets, no threads, so the whole thing is a pure
// byte-to-byte transformation and can be unit tested without a device.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace atrium::earbuds {

// An application packet: the command, the sequence it answers, and its payload. A response
// carries the request's command with bit 15 set and its sequence echoed; payload[0] is then the
// status, 0 meaning success.
struct Packet {
    uint16_t command = 0;
    uint8_t seq = 0;
    std::vector<uint8_t> payload;
};

// A whole packet as one unfragmented frame.
std::vector<uint8_t> EncodePacket(uint16_t command, uint8_t seq, const std::vector<uint8_t>& payload);

// Bytes as the log shows them when the traffic is being read back: `AA 07 00 00 06`, and a tail
// saying how much was left out, because one line has to stay readable in a file that is otherwise
// prose.
std::wstring HexDump(const uint8_t* data, size_t size);

// Reassembles the channel's byte stream into packets. A stream carries half frames, several frames
// back to back, and long packets split over fragments, any of which can be followed by a byte to
// resynchronise on; the packet's own payload length is cross-checked against the frame's, so a
// 0xAA inside a payload cannot swallow the frame behind it.
class Decoder {
public:
    void Feed(const uint8_t* data, size_t size);
    void Feed(const std::vector<uint8_t>& bytes) { Feed(bytes.data(), bytes.size()); }
    bool Next(Packet& out);
    void Reset();

private:
    enum class Step { NeedMore, Ready, Again };
    Step Take(Packet& out);
    Step Accept(uint8_t control, const std::vector<uint8_t>& packet, Packet& out);
    void Resync();

    std::vector<uint8_t> buffer_;
    std::vector<uint8_t> fragments_;
};

} // namespace atrium::earbuds

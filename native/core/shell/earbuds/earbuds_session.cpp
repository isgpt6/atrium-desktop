#include "shell/earbuds/earbuds_session.h"

namespace atrium::earbuds {

Session::Session(Config config) : config_(config) {}

void Session::OnConnected(Clock::time_point now)
{
    connected_ = true;
    stalled_ = false;
    missed_ = 0;
    awaiting_ = false;
    pendingNoise_.reset();
    decoder_.Reset();
    battery_ = Battery{};
    wear_ = Wear{};
    noise_ = NoiseMode::Unknown;
    caseReadAt_.reset();
    Send(kHandshake, seq_++, {});
    Send(kProductId, seq_++, {});
    Send(kEventQuery, seq_++, {});
    Send(kEventSubscribe, seq_++, SubscribePayload());
    AskState(now);
}

void Session::OnDisconnected()
{
    connected_ = false;
    stalled_ = false;
    awaiting_ = false;
    missed_ = 0;
    pendingNoise_.reset();
    decoder_.Reset();
}

void Session::Send(uint16_t command, uint8_t seq, const std::vector<uint8_t>& payload)
{
    const std::vector<uint8_t> frame = EncodePacket(command, seq, payload);
    outgoing_.insert(outgoing_.end(), frame.begin(), frame.end());
}

void Session::AskState(Clock::time_point now)
{
    Send(kBattery, kStateSeq, {});
    Send(kWear, kStateSeq, {});
    Send(kNoiseQuery, kStateSeq, NoiseQueryPayload());
    polled_ = now;
    deadline_ = now + config_.timeout;
    awaiting_ = true;
}

void Session::OnData(const uint8_t* data, size_t size, Clock::time_point now)
{
    decoder_.Feed(data, size);
    Packet packet;
    while (decoder_.Next(packet))
        Handle(packet, now);
}

void Session::Answered()
{
    awaiting_ = false;
    missed_ = 0;
}

void Session::Settle()
{
    if (pendingNoise_) {
        noise_ = *pendingNoise_;
        pendingNoise_.reset();
    }
    Answered();
}

void Session::Rollback()
{
    if (pendingNoise_) {
        noise_ = beforeWrite_;
        pendingNoise_.reset();
    }
}

void Session::Handle(const Packet& packet, Clock::time_point now)
{
    switch (packet.command) {
    case uint16_t(kBattery | kResponseBit): {
        Battery report;
        if (ParseBattery(packet.payload, report)) {
            const Cell box = battery_.box;
            battery_ = report;
            if (report.boxReported)
                caseReadAt_ = now;
            else
                battery_.box = box; // the case is no longer reported: keep what was last said
        }
        Answered();
        break;
    }
    case uint16_t(kWear | kResponseBit):
        ParseWear(packet.payload, wear_);
        Answered();
        break;
    case uint16_t(kNoiseQuery | kResponseBit): {
        int index = -1;
        if (ParseNoise(packet.payload, index))
            noise_ = ModeOfIndex(index, config_);
        Answered();
        break;
    }
    case uint16_t(kNoiseSet | kResponseBit):
        if (Succeeded(packet.payload))
            Settle();
        else
            Rollback();
        Answered();
        break;
    case kEvent: {
        // Event 02 notifies of a wear state change (out-of-case / in-ear): re-query kWear immediately
        // so the popup can react without waiting for the next poll interval.
        // Event 03 is the device switching noise modes itself.
        int index = -1;
        if (!packet.payload.empty() && packet.payload.front() == 0x02)
            Send(kWear, kStateSeq, {});
        else if (!packet.payload.empty() && packet.payload.front() == 0x03 && ParseNoiseEvent(packet.payload, index))
            noise_ = ModeOfIndex(index, config_);
        break;
    }
    case kTimeRequest: {
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        Send(uint16_t(kTimeRequest | kResponseBit), packet.seq, TimeReplyPayload(uint32_t(seconds)));
        break;
    }
    case kCapabilityRequest: Send(uint16_t(kCapabilityRequest | kResponseBit), packet.seq, CapabilityReplyPayload({})); break;
    default: break; // a response this session does not use (the handshake's, the firmware's)
    }
}

void Session::Tick(Clock::time_point now)
{
    if (!connected_)
        return;
    if (awaiting_ && now >= deadline_) {
        awaiting_ = false;
        Rollback();
        if (++missed_ >= 2)
            stalled_ = true;
    }
    if (now - polled_ >= config_.poll)
        AskState(now);
}

void Session::RequestNoise(NoiseMode mode, Clock::time_point now)
{
    if (!connected_ || pendingNoise_ || mode == NoiseMode::Unknown || mode == noise_)
        return;
    int index = config_.noise.transparency;
    if (mode == NoiseMode::Off)
        index = config_.noise.off;
    else if (mode == NoiseMode::Anc)
        index = config_.noise.anc;
    beforeWrite_ = noise_;
    pendingNoise_ = mode;
    Send(kNoiseSet, seq_++, NoiseSetPayload(index));
    deadline_ = now + config_.timeout;
    awaiting_ = true;
}

std::vector<uint8_t> Session::TakeOutgoing()
{
    std::vector<uint8_t> out;
    out.swap(outgoing_);
    return out;
}

std::optional<std::chrono::seconds> Session::CaseAge(Clock::time_point now) const
{
    if (!caseReadAt_)
        return std::nullopt;
    if (battery_.boxReported)
        return std::chrono::seconds(0);
    return std::chrono::duration_cast<std::chrono::seconds>(now - *caseReadAt_);
}

} // namespace atrium::earbuds

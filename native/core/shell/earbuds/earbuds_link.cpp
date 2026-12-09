#include "shell/earbuds/earbuds_link.h"

// The Winsock Bluetooth headers must come before any header that pulls in windows.h; the WinRT
// device headers below do exactly that, and winsock2.h and windows.h fight if they arrive in the
// other order.
#include <winsock2.h>
#include <ws2bth.h>

#include "log.h"

#include <winrt/Windows.Devices.Bluetooth.Rfcomm.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace atrium::earbuds {

namespace {

namespace enumeration = winrt::Windows::Devices::Enumeration;
namespace bluetooth = winrt::Windows::Devices::Bluetooth;
namespace rfcomm = winrt::Windows::Devices::Bluetooth::Rfcomm;

// The service the earphones answer on, as EncoDeck declares it. It is no standard profile, so a
// device advertising it is the earphones: finding the service is finding the pair. The Air4 Pro
// advertises this exact UUID — it connected and answered every frame on the first capture.
const winrt::guid kServiceUuid{0x0000079A, 0xD102, 0x11E1, {0x9B, 0x23, 0x00, 0x02, 0x5B, 0x00, 0xA5, 0xA5}};

// How much one read asks for. The largest frame the protocol allows is 660 bytes, so one read is
// always at least one whole frame.
constexpr size_t kChunk = 1024;

// The RFCOMM channel number lives inside the SDP ProtocolDescriptorList (attribute 0x0004), a
// nested sequence of (UUID, parameters) pairs. Windows's RfcommDeviceService reports channel 0
// ("RFCOMM:00000000") here, which connects only to be dropped moments later. This walks the
// sequence for the RFCOMM UUID (0x0003) and reads its following channel byte.
//   Air4 Pro's list: 35 0C 35 03 19 01 00 35 05 19 00 03 08 0C  -> channel 0x0C = 12
std::optional<uint8_t> RfcommChannelFromSdp(const uint8_t* p, uint32_t len)
{
    for (uint32_t i = 0; i + 2 < len; ++i) {
        if (p[i] == 0x19) { // a UUID16 follows
            const uint16_t uuid = static_cast<uint16_t>(p[i + 1]) << 8 | p[i + 2];
            if (uuid == 0x0003 && i + 3 < len && p[i + 3] == 0x08) {
                return p[i + 4]; // RFCOMM UUID, then a uint8 channel
            }
        }
    }
    return std::nullopt;
}

} // namespace

struct RfcommChannel::Impl {
    SOCKET sock = INVALID_SOCKET;
    std::wstring name;
    bool open = false;
};

void PrepareThreadForDevices()
{
    // Multi-threaded: the session's thread also waits on the socket, and a single-threaded
    // apartment would have it pump a message loop it does not have.
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (const winrt::hresult_error& e) {
        // Already in an apartment: the device calls below still work.
        Log(L"earbuds: apartment left as it was (0x%08lX)", static_cast<unsigned long>(e.code().value));
    }
    // Winsock is process-wide and reference-counted; a single startup keeps the socket calls below
    // alive for the life of the process.
    static const bool winsock = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    (void)winsock;
}

RfcommChannel::RfcommChannel() : impl_(std::make_unique<Impl>()) {}
RfcommChannel::~RfcommChannel() { Close(); }

bool RfcommChannel::Open()
{
    Close();
    try {
        const auto serviceId = rfcomm::RfcommServiceId::FromUuid(kServiceUuid);
        // Walk the paired devices: the channel is only readable off a BluetoothDevice's service,
        // never off the pseudo-service that a plain DeviceInformation enumeration yields.
        const auto paired = enumeration::DeviceInformation::FindAllAsync(
            bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true)).get();
        for (const auto& devInfo : paired) {
            bluetooth::BluetoothDevice device{nullptr};
            try {
                device = bluetooth::BluetoothDevice::FromIdAsync(devInfo.Id()).get();
            } catch (const winrt::hresult_error&) {
                continue;
            }
            if (!device)
                continue;

            // The real RFCOMM channel, out of SDP.
            std::optional<uint8_t> channel;
            try {
                const auto result = device.GetRfcommServicesForIdAsync(serviceId).get();
                const auto services = result.Services();
                if (services.Size() > 0) {
                    const auto attrs = services.GetAt(0).GetSdpRawAttributesAsync().get();
                    if (attrs.HasKey(0x0004)) {
                        const auto buf = attrs.Lookup(0x0004);
                        channel = RfcommChannelFromSdp(buf.data(), buf.Length());
                    }
                }
            } catch (const winrt::hresult_error&) {
                // Not this device, or the service record is not there.
            }
            if (!channel)
                continue;

            const uint64_t btAddr = device.BluetoothAddress();
            if (!btAddr)
                continue;

            // EncoDeck connects over the raw Winsock Bluetooth socket — AF_BTH + RFCOMM, addressed
            // by the device's Bluetooth address and the channel — not the WinRT StreamSocket. The
            // StreamSocket reports a successful connect that the stack then drops a moment later;
            // the raw socket stays up.
            const SOCKET s = socket(AF_BTH, SOCK_STREAM, BTHPROTO_RFCOMM);
            if (s == INVALID_SOCKET) {
                Log(L"earbuds: socket() failed (Winsock %d)", WSAGetLastError());
                continue;
            }
            SOCKADDR_BTH addr{};
            addr.addressFamily = AF_BTH;
            addr.btAddr = btAddr;
            addr.port = *channel; // serviceClassId stays zero: btAddr alone names the device
            Log(L"earbuds: connecting '%s' addr=%012llX channel=%u", devInfo.Name().c_str(),
                static_cast<unsigned long long>(btAddr), static_cast<unsigned>(*channel));
            if (connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
                const int err = WSAGetLastError();
                Log(L"earbuds: %s did not answer (Winsock %d)", devInfo.Name().c_str(), err);
                closesocket(s);
                continue;
            }
            impl_->sock = s;
            impl_->name = devInfo.Name().c_str();
            impl_->open = true;
            Log(L"earbuds: connected to %s", impl_->name.c_str());
            return true;
        }
    } catch (const winrt::hresult_error& e) {
        Log(L"earbuds: could not look for the pair (0x%08lX)", static_cast<unsigned long>(e.code().value));
    }
    return false;
}

void RfcommChannel::Close()
{
    if (!impl_ || !impl_->open)
        return;
    impl_->open = false;
    if (impl_->sock != INVALID_SOCKET) {
        closesocket(impl_->sock);
        impl_->sock = INVALID_SOCKET;
    }
}

bool RfcommChannel::Write(const uint8_t* data, size_t size)
{
    if (!impl_->open || impl_->sock == INVALID_SOCKET)
        return false;
    if (!size)
        return true;
    size_t sent = 0;
    while (sent < size) {
        const int n = send(impl_->sock, reinterpret_cast<const char*>(data + sent),
                           static_cast<int>(size - sent), 0);
        if (n == SOCKET_ERROR) {
            Log(L"earbuds: write failed (Winsock %d)", WSAGetLastError());
            return false;
        }
        if (n == 0)
            return false; // the peer closed mid-write
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::optional<size_t> RfcommChannel::Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait)
{
    if (!impl_->open || impl_->sock == INVALID_SOCKET)
        return std::nullopt;
    if (!capacity)
        return 0;
    // One blocking read, capped at `wait` by the socket's receive timeout. A timeout is "nothing
    // yet, ask again"; a clean close (0) or an error is "the link has gone".
    const DWORD timeout = static_cast<DWORD>(wait.count());
    setsockopt(impl_->sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    const int n = recv(impl_->sock, reinterpret_cast<char*>(buffer),
                       static_cast<int>(std::min(capacity, kChunk)), 0);
    if (n > 0)
        return static_cast<size_t>(n);
    if (n == 0)
        return std::nullopt; // the other end closed cleanly
    const int err = WSAGetLastError();
    if (err == WSAETIMEDOUT)
        return 0; // no bytes within `wait`
    Log(L"earbuds: read failed (Winsock %d)", err);
    return std::nullopt;
}

std::wstring RfcommChannel::Name() const { return impl_->name; }

} // namespace atrium::earbuds

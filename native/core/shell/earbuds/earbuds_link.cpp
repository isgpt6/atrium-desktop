#include "shell/earbuds/earbuds_link.h"

#include "log.h"

#include <winrt/Windows.Devices.Bluetooth.Rfcomm.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Sockets.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>

namespace atrium::earbuds {

namespace {

namespace enumeration = winrt::Windows::Devices::Enumeration;
namespace foundation = winrt::Windows::Foundation;
namespace rfcomm = winrt::Windows::Devices::Bluetooth::Rfcomm;
namespace sockets = winrt::Windows::Networking::Sockets;
namespace streams = winrt::Windows::Storage::Streams;

// The service the earphones answer on, as EncoDeck declares it. It is no standard profile, so a
// device advertising it is the earphones: finding the service is finding the pair. The Air4 Pro
// advertises this exact UUID — it connected and answered every frame on the first capture.
const winrt::guid kServiceUuid{0x0000079A, 0xD102, 0x11E1, {0x9B, 0x23, 0x00, 0x02, 0x5B, 0x00, 0xA5, 0xA5}};

// How much one read asks for. The largest frame the protocol allows is 660 bytes, so one read is
// always at least one whole frame.
constexpr size_t kChunk = 1024;

} // namespace

struct RfcommChannel::Impl {
    // The service is kept for as long as the link: Windows ties the RFCOMM connection to it, so a
    // service that goes out of scope when Open() returns takes the socket down a moment later.
    rfcomm::RfcommDeviceService service{nullptr};
    sockets::StreamSocket socket{nullptr};
    streams::DataReader reader{nullptr};
    streams::DataWriter writer{nullptr};
    foundation::IAsyncOperation<uint32_t> pending{nullptr}; // a read that has been asked for and not yet answered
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
}

RfcommChannel::RfcommChannel() : impl_(std::make_unique<Impl>()) {}
RfcommChannel::~RfcommChannel() { Close(); }

bool RfcommChannel::Open()
{
    Close();
    try {
        const auto serviceId = rfcomm::RfcommServiceId::FromUuid(kServiceUuid);
        const auto found = enumeration::DeviceInformation::FindAllAsync(rfcomm::RfcommDeviceService::GetDeviceSelector(serviceId)).get();
        for (const auto& info : found) {
            rfcomm::RfcommDeviceService service{nullptr};
            try {
                service = rfcomm::RfcommDeviceService::FromIdAsync(info.Id()).get();
            } catch (const winrt::hresult_error&) {
                continue; // paired once and gone, or no longer advertising the service
            }
            if (!service)
                continue;
            sockets::StreamSocket socket;
            try {
                socket.ConnectAsync(service.ConnectionHostName(), service.ConnectionServiceName()).get();
            } catch (const winrt::hresult_error& e) {
                Log(L"earbuds: %s did not answer (0x%08lX)", info.Name().c_str(), static_cast<unsigned long>(e.code().value));
                continue;
            }
            impl_->service = service;
            impl_->socket = socket;
            impl_->reader = streams::DataReader(socket.InputStream());
            impl_->reader.InputStreamOptions(streams::InputStreamOptions::Partial);
            impl_->writer = streams::DataWriter(socket.OutputStream());
            impl_->name = info.Name().c_str();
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
    impl_->pending = nullptr;
    try {
        if (impl_->reader) {
            impl_->reader.Close();
            impl_->reader = nullptr;
        }
        if (impl_->writer) {
            impl_->writer.Close();
            impl_->writer = nullptr;
        }
        if (impl_->socket) {
            impl_->socket.Close();
            impl_->socket = nullptr;
        }
        impl_->service = nullptr;
    } catch (const winrt::hresult_error&) {
        // Closing is the way out of a link that is already broken: nothing here is worth a report.
    }
}

bool RfcommChannel::Write(const uint8_t* data, size_t size)
{
    if (!impl_->open || !impl_->writer)
        return false;
    if (!size)
        return true;
    try {
        impl_->writer.WriteBytes(winrt::array_view<uint8_t const>(data, data + size));
        impl_->writer.StoreAsync().get();
        return true;
    } catch (const winrt::hresult_error& e) {
        Log(L"earbuds: write failed (0x%08lX)", static_cast<unsigned long>(e.code().value));
        return false;
    }
}

std::optional<size_t> RfcommChannel::Read(uint8_t* buffer, size_t capacity, std::chrono::milliseconds wait)
{
    if (!impl_->open || !impl_->reader)
        return std::nullopt;
    if (!capacity)
        return 0;
    try {
        if (!impl_->pending)
            impl_->pending = impl_->reader.LoadAsync(static_cast<uint32_t>(std::min(capacity, kChunk)));
        // A read that is already standing is waited on again rather than asked for twice: the
        // reader allows one at a time, and abandoning it would make the next call fail.
        if (impl_->pending.wait_for(wait) != foundation::AsyncStatus::Completed)
            return 0;
        const uint32_t count = impl_->pending.GetResults();
        impl_->pending = nullptr;
        if (!count)
            return std::nullopt; // the other end closed
        impl_->reader.ReadBytes(winrt::array_view<uint8_t>(buffer, buffer + count));
        return count;
    } catch (const winrt::hresult_error& e) {
        Log(L"earbuds: read failed (0x%08lX)", static_cast<unsigned long>(e.code().value));
        return std::nullopt;
    }
}

std::wstring RfcommChannel::Name() const { return impl_->name; }

} // namespace atrium::earbuds

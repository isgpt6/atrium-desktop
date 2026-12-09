// Lightweight Media Foundation MP4 loop decoder for the earbuds popup animation (decoded only while visible).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace atrium::earbuds {

class EarbudsVideo {
public:
    EarbudsVideo();
    ~EarbudsVideo();
    EarbudsVideo(const EarbudsVideo&) = delete;
    EarbudsVideo& operator=(const EarbudsVideo&) = delete;

    bool Open(const std::wstring& path);
    void Close();
    bool IsOpen() const;

    // Advances playback to `nowMs`; returns true when a new frame buffer is ready.
    bool Step(double nowMs);

    int Width() const;
    int Height() const;
    uint32_t Stride() const;
    const uint8_t* Data() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace atrium::earbuds

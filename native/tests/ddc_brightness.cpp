#include "shell/ddc_brightness.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

using atrium::EdidModelName;
using atrium::EdidVendor;

namespace {

constexpr size_t kEdidSize = 128, kDescriptorStart = 54, kDescriptorSize = 18;

std::array<uint8_t, kEdidSize> BlankEdid()
{
    std::array<uint8_t, kEdidSize> edid{};
    edid[8] = 0x05; // "AOC": 1, 15, 3 packed as three five-bit letters
    edid[9] = 0xE3;
    return edid;
}

// The 0xFC descriptor holds thirteen bytes of ASCII, zero padded, ended by 0x0A.
void SetModel(std::array<uint8_t, kEdidSize>& edid, size_t slot, const std::string& name, bool terminate)
{
    const size_t at = kDescriptorStart + slot * kDescriptorSize;
    edid[at + 3] = 0xFC;
    for (size_t i = 0; i < name.size() && i < 13; ++i)
        edid[at + 5 + i] = uint8_t(name[i]);
    if (terminate)
        edid[at + 5 + std::min<size_t>(name.size(), 12)] = 0x0A;
}

std::wstring Model(const std::array<uint8_t, kEdidSize>& edid) { return EdidModelName(edid.data(), edid.size()); }

} // namespace

TEST(DdcBrightnessTest, ReadsVendorFromManufacturerId)
{
    const std::array<uint8_t, kEdidSize> edid = BlankEdid();
    EXPECT_EQ(EdidVendor(edid.data(), edid.size()), L"AOC");
}

TEST(DdcBrightnessTest, RejectsVendorOutsideTheBlockOrTheAlphabet)
{
    const std::array<uint8_t, kEdidSize> edid = BlankEdid();
    EXPECT_TRUE(EdidVendor(edid.data(), 8).empty());
    EXPECT_TRUE(EdidVendor(nullptr, edid.size()).empty());

    std::array<uint8_t, kEdidSize> zero{};
    EXPECT_TRUE(EdidVendor(zero.data(), zero.size()).empty());
}

TEST(DdcBrightnessTest, ReadsModelNameFromFirstDescriptor)
{
    std::array<uint8_t, kEdidSize> edid = BlankEdid();
    SetModel(edid, 0, "24G15", true);
    EXPECT_EQ(Model(edid), L"24G15");
}

TEST(DdcBrightnessTest, FindsModelNameInLaterDescriptor)
{
    std::array<uint8_t, kEdidSize> edid = BlankEdid();
    edid[kDescriptorStart + 3] = 0xFD; // a range-limits descriptor comes first
    SetModel(edid, 2, "XG27AQ", true);
    EXPECT_EQ(Model(edid), L"XG27AQ");
}

TEST(DdcBrightnessTest, TrimsPaddingAndStopsAtLineFeed)
{
    std::array<uint8_t, kEdidSize> edid = BlankEdid();
    SetModel(edid, 1, "24G15   ", true);
    EXPECT_EQ(Model(edid), L"24G15");
}

TEST(DdcBrightnessTest, StopsAtZeroWhenNoLineFeedFollows)
{
    std::array<uint8_t, kEdidSize> edid = BlankEdid();
    SetModel(edid, 0, "G87", false);
    EXPECT_EQ(Model(edid), L"G87");
}

TEST(DdcBrightnessTest, ReturnsEmptyWithoutModelDescriptorOrEnoughBytes)
{
    const std::array<uint8_t, kEdidSize> edid = BlankEdid();
    EXPECT_TRUE(Model(edid).empty());

    std::array<uint8_t, kEdidSize> shortEdid = BlankEdid();
    SetModel(shortEdid, 3, "24G15", true);
    EXPECT_TRUE(EdidModelName(shortEdid.data(), kDescriptorStart).empty());
    EXPECT_TRUE(EdidModelName(nullptr, shortEdid.size()).empty());
}

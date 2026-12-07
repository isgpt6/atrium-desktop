#include "shell/bluetooth_batteries.h"
#include "shell/hid_batteries.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <map>
#include <vector>

using atrium::BluetoothBattery;
using atrium::BluetoothKind;
using atrium::CleanHidProductName;
using atrium::DecodeMchoseFeatureReply;
using atrium::DecodeMchoseG3Reply;
using atrium::DecodeMchoseGlwReply;
using atrium::HidBatteryReading;
using atrium::MergePeripheralBatteries;
using atrium::ParseBatteryHubJson;
using atrium::ShortPeripheralName;

namespace {

TEST(PeripheralBatteriesTest, DecodesMchoseG3WithAndWithoutReportId)
{
    std::array<uint8_t, 64> raw{};
    raw[0] = 0xAA;
    raw[1] = 0x30;
    raw[8] = 43;
    raw[9] = 0;
    const auto a = DecodeMchoseG3Reply(raw.data(), raw.size());
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a->first, 43);
    EXPECT_FALSE(a->second);

    std::array<uint8_t, 65> prefixed{};
    prefixed[0] = 0x00;
    prefixed[1] = 0xAA;
    prefixed[2] = 0x30;
    prefixed[9] = 88;
    prefixed[10] = 1;
    const auto b = DecodeMchoseG3Reply(prefixed.data(), prefixed.size());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->first, 88);
    EXPECT_TRUE(b->second);

    raw[8] = 0;
    EXPECT_FALSE(DecodeMchoseG3Reply(raw.data(), raw.size()).has_value());
}

TEST(PeripheralBatteriesTest, DecodesMchoseGlwKeyboardWithChecksum)
{
    std::array<uint8_t, 65> buf{};
    buf[0] = 0x00;
    buf[1] = 0xAA;
    buf[2] = 0x05;
    buf[5] = 56;
    buf[9 + 32] = 0x80 | 14;
    uint8_t sum = 0;
    for (size_t i = 5; i < 9; ++i)
        sum = static_cast<uint8_t>(sum + buf[i]);
    for (size_t i = 0; i < 56; ++i)
        sum = static_cast<uint8_t>(sum + buf[9 + i]);
    buf[4] = sum;

    const auto ok = DecodeMchoseGlwReply(buf.data(), buf.size());
    ASSERT_TRUE(ok.has_value());
    EXPECT_EQ(ok->first, 14);
    EXPECT_TRUE(ok->second);

    buf[4] = static_cast<uint8_t>(sum ^ 0x01);
    EXPECT_FALSE(DecodeMchoseGlwReply(buf.data(), buf.size()).has_value());
}

TEST(PeripheralBatteriesTest, DecodesMchoseFeatureReportsAndSleep)
{
    std::array<uint8_t, 65> r{};
    r.fill(0xFF);
    r[0] = 0x12;
    r[1] = static_cast<uint8_t>(0x06 ^ 0xFF);
    EXPECT_EQ(DecodeMchoseFeatureReply(r.data(), r.size(), false), std::make_pair(-1, false));

    r[2] = static_cast<uint8_t>(0x37 ^ 0xFF);
    r[3] = static_cast<uint8_t>(0x38 ^ 0xFF);
    r[10] = static_cast<uint8_t>(0x09 ^ 0xFF);
    r[11] = static_cast<uint8_t>(76 ^ 0xFF);
    r[12] = static_cast<uint8_t>(0x00 ^ 0xFF);
    const auto active = DecodeMchoseFeatureReply(r.data(), r.size(), false);
    ASSERT_TRUE(active.has_value());
    EXPECT_EQ(active->first, 76);
    EXPECT_FALSE(active->second);
}

TEST(PeripheralBatteriesTest, ShortensNamesAndParsesJson)
{
    EXPECT_EQ(CleanHidProductName(L"MCHOSE G87 V2 2.4G", L"fallback"), L"MCHOSE G87 V2");
    EXPECT_EQ(ShortPeripheralName(L"MCHOSE G87 V2 2.4G"), L"G87 V2");
    EXPECT_EQ(ShortPeripheralName(L"MCHOSE G3 V2"), L"G3 V2");

    const std::wstring json =
        L"[{\"key\":\"k1\",\"name\":\"MCHOSE G3 V2\",\"kind\":\"mouse\",\"percent\":44,\"charging\":false,\"asleep\":false,\"connected\":true},"
        L"{\"key\":\"k2\",\"name\":\"Keychron Q1 Pro\",\"kind\":\"keyboard\",\"percent\":80,\"charging\":true,\"asleep\":false,\"connected\":true}]";
    const std::vector<HidBatteryReading> parsed = ParseBatteryHubJson(json);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].kind, BluetoothKind::Mouse);
    EXPECT_EQ(parsed[0].percent, 44);
    EXPECT_EQ(parsed[1].kind, BluetoothKind::Keyboard);
    EXPECT_TRUE(parsed[1].charging);
}

TEST(PeripheralBatteriesTest, MergesRetainsSleepCacheAndOrdersByKind)
{
    std::map<std::wstring, BluetoothBattery> cache;
    const std::vector<BluetoothBattery> bt = {{L"OPPO Enco Air4 Pro", BluetoothKind::Headset, 90}};
    const std::vector<HidBatteryReading> hid1 = {
        {L"mchose:g3v2", L"MCHOSE G3 V2", BluetoothKind::Mouse, 44, false, true},
        {L"mchose:3837:3033", L"MCHOSE G87 V2", BluetoothKind::Keyboard, 16, false, true},
    };
    const std::vector<BluetoothBattery> first = MergePeripheralBatteries(bt, hid1, {}, cache);
    ASSERT_EQ(first.size(), 3u);
    EXPECT_EQ(first[0].kind, BluetoothKind::Mouse);
    EXPECT_EQ(first[1].kind, BluetoothKind::Keyboard);
    EXPECT_EQ(first[2].kind, BluetoothKind::Headset);

    // Mouse enters 2.4 GHz sleep while dongle remains present: last battery 44% is preserved as asleep.
    const std::vector<HidBatteryReading> hidSleep = {
        {L"mchose:g3v2", L"MCHOSE G3 V2", BluetoothKind::Mouse, -1, false, true},
        {L"mchose:3837:3033", L"MCHOSE G87 V2", BluetoothKind::Keyboard, 15, true, true},
    };
    const std::vector<BluetoothBattery> second = MergePeripheralBatteries(bt, hidSleep, {}, cache);
    ASSERT_EQ(second.size(), 3u);
    EXPECT_EQ(second[0].percent, 44);
    EXPECT_TRUE(second[0].asleep);
    EXPECT_EQ(second[1].percent, 15);
    EXPECT_TRUE(second[1].charging);
}

} // namespace

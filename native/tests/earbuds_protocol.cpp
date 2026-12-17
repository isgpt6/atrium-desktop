#include "shell/earbuds/earbuds_assets.h"
#include "shell/earbuds/earbuds_demo.h"
#include "shell/earbuds/earbuds_fake.h"
#include "shell/earbuds/earbuds_frame.h"
#include "shell/earbuds/earbuds_messages.h"
#include "shell/earbuds/earbuds_session.h"
#include "shell/earbuds/earbuds_view.h"

#include <gtest/gtest.h>
#include <windows.h>

#include <chrono>
#include <cstdint>
#include <vector>

using atrium::earbuds::Battery;
using atrium::earbuds::Cell;
using atrium::earbuds::Decoder;
using atrium::earbuds::DefaultConfig;
using atrium::earbuds::DemoChannel;
using atrium::earbuds::EncodePacket;
using atrium::earbuds::FakeDevice;
using atrium::earbuds::HexDump;
using atrium::earbuds::MaskOfIndex;
using atrium::earbuds::NoiseMode;
using atrium::earbuds::Packet;
using atrium::earbuds::ParseBattery;
using atrium::earbuds::ParseNoise;
using atrium::earbuds::ParseWear;
using atrium::earbuds::SameView;
using atrium::earbuds::Session;
using atrium::earbuds::View;
using atrium::earbuds::ViewOf;
using atrium::earbuds::Wear;

namespace {

using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;

// The query the protocol notes recorded on an Enco X4, and the answer it drew.
const Bytes kQueryBattery{0xAA, 0x07, 0x00, 0x00, 0x06, 0x01, 0xF0, 0x00, 0x00};
const Bytes kAnswerBattery{0xAA, 0x0F, 0x00, 0x00, 0x06, 0x81, 0xF0, 0x08, 0x00, 0x00, 0x03, 0x01, 0xC6, 0x02, 0xC6, 0x03, 0x46};

Bytes Fragment(uint8_t control, uint8_t number, const Bytes& chunk)
{
    Bytes out{0xAA, uint8_t(chunk.size() + 3), control, 0x00, number};
    out.insert(out.end(), chunk.begin(), chunk.end());
    return out;
}

Bytes Concat(Bytes a, const Bytes& b)
{
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

} // namespace

TEST(EarbudsFrameTest, EncodesTheQueryTheNotesRecorded) { EXPECT_EQ(EncodePacket(0x0106, 0xF0, {}), kQueryBattery); }

TEST(EarbudsFrameTest, DecodesTheAnswerTheNotesRecorded)
{
    Decoder decoder;
    decoder.Feed(kAnswerBattery);
    Packet packet;
    ASSERT_TRUE(decoder.Next(packet));
    EXPECT_EQ(packet.command, 0x8106);
    EXPECT_EQ(packet.seq, 0xF0);
    const Bytes payload{0x00, 0x03, 0x01, 0xC6, 0x02, 0xC6, 0x03, 0x46};
    EXPECT_EQ(packet.payload, payload);
    EXPECT_FALSE(decoder.Next(packet)); // nothing else in the stream
}

TEST(EarbudsFrameTest, WaitsForAHalfArrivedFrame)
{
    Decoder decoder;
    for (size_t i = 0; i < kAnswerBattery.size(); ++i) {
        decoder.Feed(&kAnswerBattery[i], 1);
        Packet packet;
        if (i + 1 < kAnswerBattery.size())
            EXPECT_FALSE(decoder.Next(packet)) << "answered at byte " << i;
        else
            EXPECT_TRUE(decoder.Next(packet));
    }
}

TEST(EarbudsFrameTest, TakesTwoFramesFromOneRead)
{
    Decoder decoder;
    decoder.Feed(Concat(kAnswerBattery, kAnswerBattery));
    Packet packet;
    EXPECT_TRUE(decoder.Next(packet));
    EXPECT_TRUE(decoder.Next(packet));
    EXPECT_FALSE(decoder.Next(packet));
}

TEST(EarbudsFrameTest, FindsTheFrameBehindStrayBytes)
{
    Decoder decoder;
    decoder.Feed(Concat(Bytes{0x00, 0x13, 0x37}, kAnswerBattery));
    Packet packet;
    ASSERT_TRUE(decoder.Next(packet));
    EXPECT_EQ(packet.command, 0x8106);
}

TEST(EarbudsFrameTest, KeepsAPayloadThatContainsTheStartByte)
{
    const Bytes payload{0xAA, 0xAA, 0x00};
    Decoder decoder;
    decoder.Feed(Concat(EncodePacket(0x8106, 0x01, payload), kAnswerBattery));
    Packet packet;
    ASSERT_TRUE(decoder.Next(packet));
    EXPECT_EQ(packet.payload, payload);
    ASSERT_TRUE(decoder.Next(packet)); // the frame behind it was not swallowed
    EXPECT_EQ(packet.command, 0x8106);
    EXPECT_EQ(packet.seq, 0xF0);
}

TEST(EarbudsFrameTest, ReassemblesAFragmentedPacket)
{
    const Bytes payload{0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    const Bytes whole = EncodePacket(0x0106, 0xF0, payload);
    const Bytes packet(whole.begin() + 4, whole.end()); // the application packet alone
    const size_t half = packet.size() / 2;
    const Bytes first(packet.begin(), packet.begin() + std::ptrdiff_t(half));
    const Bytes second(packet.begin() + std::ptrdiff_t(half), packet.end());

    Decoder decoder;
    decoder.Feed(Concat(Fragment(0x01, 0, first), Fragment(0x03, 1, second)));
    Packet out;
    ASSERT_TRUE(decoder.Next(out));
    EXPECT_EQ(out.payload, payload);
    EXPECT_EQ(out.command, 0x0106);
}

TEST(EarbudsFrameTest, IgnoresAFragmentWhoseStartWasLost)
{
    const Bytes payload{0x01, 0x02};
    const Bytes whole = EncodePacket(0x0106, 0xF0, payload);
    const Bytes packet(whole.begin() + 4, whole.end());
    Decoder decoder;
    decoder.Feed(Fragment(0x03, 1, packet));
    Packet out;
    EXPECT_FALSE(decoder.Next(out));
}

TEST(EarbudsBatteryTest, ReadsTheCaseAndTheChargingBits)
{
    const Bytes payload{0x00, 0x03, 0x01, 0xC6, 0x02, 0xC6, 0x03, 0x46};
    Battery battery;
    ASSERT_TRUE(ParseBattery(payload, battery));
    EXPECT_EQ(battery.left.percent, 70);
    EXPECT_TRUE(battery.left.charging);
    EXPECT_EQ(battery.right.percent, 70);
    EXPECT_EQ(battery.box.percent, 70);
    EXPECT_FALSE(battery.box.charging);
    EXPECT_TRUE(battery.boxReported);
}

TEST(EarbudsBatteryTest, LeavesTheCaseUnspokenOfOnceTheBudsAreOut)
{
    const Bytes payload{0x01, 0x02, 0x01, 0x5A, 0x02, 0x5A};
    Battery battery;
    ASSERT_TRUE(ParseBattery(payload, battery));
    EXPECT_EQ(battery.left.percent, 90);
    EXPECT_EQ(battery.right.percent, 90);
    EXPECT_FALSE(battery.box.known);
    EXPECT_FALSE(battery.boxReported);
}

TEST(EarbudsBatteryTest, RefusesAReportWhoseCountDisagreesWithItsLength)
{
    const Bytes payload{0x00, 0x03, 0x01, 0xC6};
    Battery battery;
    EXPECT_FALSE(ParseBattery(payload, battery));
}

TEST(EarbudsMessagesTest, MasksAnIndexLeastBytesLittleEndian)
{
    EXPECT_EQ(MaskOfIndex(4), Bytes({0x10}));
    EXPECT_EQ(MaskOfIndex(3), Bytes({0x08}));
    EXPECT_EQ(MaskOfIndex(8), Bytes({0x00, 0x01}));
    EXPECT_EQ(MaskOfIndex(13), Bytes({0x00, 0x20})); // two bytes once past the eighth index
    EXPECT_TRUE(MaskOfIndex(-1).empty());
}

TEST(EarbudsMessagesTest, FindsTheModeInAMask)
{
    int index = -1;
    ASSERT_TRUE(ParseNoise(Bytes({0x00, 0x01, 0x01, 0x10}), index));
    EXPECT_EQ(index, 4);
    ASSERT_TRUE(ParseNoise(Bytes({0x00, 0x01, 0x01, 0x00, 0x20}), index));
    EXPECT_EQ(index, 13);
    EXPECT_FALSE(ParseNoise(Bytes({0x00, 0x01, 0x01, 0x00}), index));
}

TEST(EarbudsMessagesTest, NamesTheModesTheTreeHolds)
{
    const auto& config = DefaultConfig();
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(0, config), NoiseMode::Off); // the Air4 Pro's own indices
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(5, config), NoiseMode::Anc);
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(2, config), NoiseMode::Transparency);
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(3, config), NoiseMode::Off); // the X4 tree still reads back
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(4, config), NoiseMode::Anc);
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(8, config), NoiseMode::Transparency);
    EXPECT_EQ(atrium::earbuds::ModeOfIndex(42, config), NoiseMode::Unknown);
}

TEST(EarbudsMessagesTest, ReadsTheAir4ProWearReport)
{
    // Captured 0x8109: left bud in the ear, right bud out of the case, lid open.
    const Bytes payload{0x00, 0x03, 0x01, 0x03, 0x02, 0x01, 0x03, 0x04};
    Wear wear;
    ASSERT_TRUE(ParseWear(payload, wear));
    EXPECT_TRUE(wear.known);
    EXPECT_TRUE(wear.inEar);
    EXPECT_TRUE(wear.outOfCase);
    EXPECT_TRUE(wear.lidOpen);
}

TEST(EarbudsMessagesTest, ReadsTheAir4ProWearReportWhenNeitherBudIsIn)
{
    const Bytes payload{0x00, 0x03, 0x01, 0x01, 0x02, 0x01, 0x03, 0x04};
    Wear wear;
    ASSERT_TRUE(ParseWear(payload, wear));
    EXPECT_FALSE(wear.inEar);
    EXPECT_TRUE(wear.outOfCase);
    EXPECT_TRUE(wear.lidOpen);
}

namespace {

// A session wired to a fake device: everything the real one does between the socket and the panel.
struct Rig {
    FakeDevice device;
    Session session;
    Clock::time_point now = Clock::time_point(std::chrono::seconds(1000));

    void Pump()
    {
        for (int round = 0; round < 8; ++round) {
            const Bytes out = session.TakeOutgoing();
            if (out.empty())
                return;
            Bytes reply;
            device.Write(out.data(), out.size(), reply);
            if (!reply.empty())
                session.OnData(reply.data(), reply.size(), now);
        }
    }
    void Connect()
    {
        session.OnConnected(now);
        Pump();
    }
    void Advance(std::chrono::seconds by)
    {
        now += by;
        session.Tick(now);
        Pump();
    }
};

Cell Full(int percent, bool charging)
{
    Cell cell;
    cell.percent = percent;
    cell.charging = charging;
    cell.known = true;
    return cell;
}

} // namespace

TEST(EarbudsSessionTest, ReadsTheStateAsSoonAsTheChannelOpens)
{
    Rig rig;
    rig.device.battery.left = Full(87, false);
    rig.device.battery.right = Full(92, false);
    rig.device.battery.box = Full(18, false);
    rig.Connect();
    EXPECT_TRUE(rig.session.Connected());
    EXPECT_EQ(rig.session.Cells().left.percent, 87);
    EXPECT_EQ(rig.session.Cells().right.percent, 92);
    EXPECT_EQ(rig.session.Cells().box.percent, 18);
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Anc); // the fake reports index 5
    EXPECT_TRUE(rig.session.Worn().inEar);
}

TEST(EarbudsSessionTest, AsksAgainOnlyWhenThePollIsDue)
{
    Rig rig;
    rig.device.battery.left = Full(50, false);
    rig.Connect();
    const int asked = rig.device.queries;
    rig.Advance(std::chrono::seconds(2));
    EXPECT_EQ(rig.device.queries, asked); // never a poll per tick
    rig.device.battery.left = Full(49, false);
    rig.Advance(std::chrono::seconds(2)); // the 3 s poll is due by now
    EXPECT_EQ(rig.device.queries, asked + 1);
    EXPECT_EQ(rig.session.Cells().left.percent, 49);
}

TEST(EarbudsSessionTest, KeepsTheLastCaseReadingOnceItStopsBeingReported)
{
    Rig rig;
    rig.device.battery.left = Full(80, true);
    rig.device.battery.right = Full(80, true);
    rig.device.battery.box = Full(64, false);
    rig.Connect();
    rig.device.reportBox = false; // the buds came out
    rig.Advance(std::chrono::seconds(30));
    EXPECT_EQ(rig.session.Cells().box.percent, 64);
    EXPECT_FALSE(rig.session.Cells().boxReported);
    if (const auto age = rig.session.CaseAge(rig.now))
        EXPECT_GT(age->count(), 0);
    else
        ADD_FAILURE() << "the case reading lost its age";
}

TEST(EarbudsSessionTest, ShowsTheCaseAsFreshWhileItIsStillReported)
{
    Rig rig;
    rig.device.battery.left = Full(80, false);
    rig.device.battery.right = Full(80, false);
    rig.device.battery.box = Full(64, false);
    rig.Connect();
    if (const auto age = rig.session.CaseAge(rig.now))
        EXPECT_EQ(age->count(), 0);
    else
        ADD_FAILURE() << "a case reported just now has no age";
}

TEST(EarbudsSessionTest, SwitchesNoiseOnlyAfterTheDeviceAgreed)
{
    Rig rig;
    rig.Connect();
    rig.session.RequestNoise(NoiseMode::Transparency, rig.now);
    EXPECT_TRUE(rig.session.Busy()); // nothing is claimed before the answer
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Anc);
    rig.Pump();
    EXPECT_FALSE(rig.session.Busy());
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Transparency);
    EXPECT_EQ(rig.device.noiseIndex, 2);
}

TEST(EarbudsSessionTest, RollsBackANoiseWriteTheDeviceRefused)
{
    Rig rig;
    rig.device.answerNoise = false;
    rig.Connect();
    rig.session.RequestNoise(NoiseMode::Off, rig.now);
    rig.Pump();
    EXPECT_FALSE(rig.session.Busy());
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Anc); // what it was before the attempt
}

TEST(EarbudsSessionTest, ConvergesOnWhatTheDeviceReallyDoes)
{
    Rig rig;
    rig.device.applyNoise = false; // acknowledged, not applied: the awkward case
    rig.Connect();
    rig.session.RequestNoise(NoiseMode::Transparency, rig.now);
    rig.Pump();
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Transparency); // the answer said so
    rig.Advance(std::chrono::seconds(30));                  // the next reading tells the truth
    EXPECT_EQ(rig.session.Noise(), NoiseMode::Anc);
}

TEST(EarbudsSessionTest, GivesUpOnALinkThatStoppedAnswering)
{
    Rig rig;
    rig.device.silent = true;
    rig.Connect();
    EXPECT_FALSE(rig.session.Stalled());
    rig.Advance(std::chrono::seconds(3)); // the first answer never came
    EXPECT_FALSE(rig.session.Stalled());
    rig.Advance(std::chrono::seconds(30)); // the poll asks again
    rig.Advance(std::chrono::seconds(3));
    EXPECT_TRUE(rig.session.Stalled());
}

TEST(EarbudsSessionTest, ForgetsTheDeviceWhenTheChannelDrops)
{
    Rig rig;
    rig.device.battery.left = Full(70, false);
    rig.device.battery.right = Full(70, false);
    rig.Connect();
    rig.session.OnDisconnected();
    EXPECT_FALSE(rig.session.Connected());
    rig.session.RequestNoise(NoiseMode::Off, rig.now);
    rig.Pump();
    EXPECT_EQ(rig.device.noiseIndex, 5); // nothing was written to a closed channel
}

TEST(EarbudsViewTest, CarriesWhatThePanelsPaint)
{
    Rig rig;
    rig.device.battery.left = Full(80, true);
    rig.device.battery.right = Full(60, false);
    rig.device.battery.box = Full(64, false);
    rig.Connect();
    const View view = ViewOf(rig.session, rig.now, L"Enco Air4 Pro");
    EXPECT_TRUE(view.connected);
    EXPECT_EQ(view.name, L"Enco Air4 Pro");
    EXPECT_EQ(view.cells.left.percent, 80);
    EXPECT_TRUE(view.cells.left.charging);
    EXPECT_TRUE(view.cells.boxReported);
    EXPECT_FALSE(view.busy);
    EXPECT_TRUE(SameView(view, view));
}

TEST(EarbudsViewTest, AChangedReadingIsADifferentView)
{
    Rig rig;
    rig.device.battery.left = Full(80, false);
    rig.device.battery.right = Full(80, false);
    rig.Connect();
    const View before = ViewOf(rig.session, rig.now, L"Enco Air4 Pro");
    rig.device.battery.left = Full(70, false);
    rig.Advance(std::chrono::seconds(30));
    const View after = ViewOf(rig.session, rig.now, L"Enco Air4 Pro");
    EXPECT_FALSE(SameView(before, after));
    EXPECT_EQ(after.cells.left.percent, 70);
}

TEST(EarbudsViewTest, APairThatDroppedIsNotConnected)
{
    Rig rig;
    rig.Connect();
    rig.session.OnDisconnected();
    const View view = ViewOf(rig.session, rig.now, L"Enco Air4 Pro");
    EXPECT_FALSE(view.connected); // the card is not drawn at all
}

TEST(EarbudsRetryTest, BacksOffButNeverPastHalfAMinute)
{
    using atrium::earbuds::RetryDelay;
    EXPECT_EQ(RetryDelay(0).count(), 2000);
    EXPECT_EQ(RetryDelay(1).count(), 2000);
    EXPECT_EQ(RetryDelay(2).count(), 4000);
    EXPECT_EQ(RetryDelay(3).count(), 8000);
    EXPECT_EQ(RetryDelay(4).count(), 16000);
    EXPECT_EQ(RetryDelay(5).count(), 30000);
    EXPECT_EQ(RetryDelay(99).count(), 30000); // a pair away all evening is still asked every half minute
}

TEST(EarbudsViewTest, AnAgingCaseIsADifferentViewOnlyOnceAMinute)
{
    View a;
    a.connected = true;
    a.boxAge = std::chrono::seconds(10);
    View b = a;
    b.boxAge = std::chrono::seconds(59);
    EXPECT_TRUE(SameView(a, b)); // the card tells fresh from stale, not ten seconds from fifty
    b.boxAge = std::chrono::seconds(61);
    EXPECT_FALSE(SameView(a, b));
    b.boxAge.reset();
    EXPECT_FALSE(SameView(a, b)); // never reported is not the same as reported a minute ago
}

// A capture is read by eye, so the log line has to be the bytes and nothing else.
TEST(EarbudsFrameTest, WritesAFrameForALogLine)
{
    const Bytes bytes{0xAA, 0x0F, 0x00, 0x06};
    EXPECT_EQ(HexDump(bytes.data(), bytes.size()), L"AA 0F 00 06");
}

TEST(EarbudsFrameTest, CutsALongReadAndSaysHowMuchIsLeft)
{
    const Bytes bytes(60, 0xAA);
    const std::wstring line = HexDump(bytes.data(), bytes.size());
    EXPECT_NE(line.find(L"… (12 more)"), std::wstring::npos); // 48 shown, the rest counted
    EXPECT_EQ(line.size(), 48 * 3 - 1 + 12);
}

// The demo channel is what lets the panels be looked at without a pair, so it has to answer a
// session exactly as the device does: anything else would show something that does not ship.
TEST(EarbudsDemoTest, TheChannelNobodyPairedAnswersLikeAPair)
{
    DemoChannel channel;
    ASSERT_TRUE(channel.Open());
    EXPECT_EQ(channel.Name(), L"Air4 Pro");

    Session session;
    const Clock::time_point now = Clock::time_point(std::chrono::seconds(1000));
    session.OnConnected(now);

    const Bytes ask = session.TakeOutgoing();
    ASSERT_FALSE(ask.empty());
    ASSERT_TRUE(channel.Write(ask.data(), ask.size()));

    uint8_t buffer[512];
    const std::optional<size_t> got = channel.Read(buffer, sizeof buffer, std::chrono::milliseconds(0));
    ASSERT_TRUE(got.has_value()); // the link is up
    ASSERT_GT(*got, 0u);          // and it answered rather than making the session wait
    session.OnData(buffer, *got, now);

    const View view = ViewOf(session, now, channel.Name());
    EXPECT_TRUE(view.connected);
    EXPECT_TRUE(view.cells.left.known);
    EXPECT_TRUE(view.cells.right.known);
    EXPECT_TRUE(view.cells.boxReported); // the case still speaks: the buds have only just come out
    EXPECT_EQ(view.noise, NoiseMode::Anc);
}

TEST(EarbudsProtocol, ParsesEncoDeckManifestAndSkipsMissingFiles)
{
    const std::wstring json = LR"({"models":[{"productId":"067C10","resources":{"leftBud":"nonexistent/left.png","popupAnimation":"nonexistent/boot.mp4"}}]})";
    const atrium::earbuds::EarbudsAssets emptyAssets = atrium::earbuds::ParseEarbudsManifestJson(json, L"C:\\nonexistent_atrium_dir");
    EXPECT_FALSE(emptyAssets.HasImages());
    EXPECT_FALSE(emptyAssets.HasVideo());

    wchar_t tmpDir[MAX_PATH]{};
    ASSERT_GT(GetTempPathW(MAX_PATH, tmpDir), 0u);
    const std::wstring root = std::wstring(tmpDir) + L"atrium_earbuds_manifest_test";
    CreateDirectoryW(root.c_str(), nullptr);
    const std::wstring pngPath = root + L"\\left.png";
    const HANDLE h = CreateFileW(pngPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    ASSERT_NE(h, INVALID_HANDLE_VALUE);
    CloseHandle(h);

    const atrium::earbuds::EarbudsAssets found = atrium::earbuds::ParseEarbudsManifestJson(LR"({"models":[{"resources":{"leftBud":"left.png"}}]})", root);
    EXPECT_EQ(found.leftBudPng, pngPath);
    EXPECT_TRUE(found.HasImages());

    DeleteFileW(pngPath.c_str());
    RemoveDirectoryW(root.c_str());
}

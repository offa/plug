/*
 * PLUG - software to operate Fender Mustang amplifier
 *        Linux replacement for Fender FUSE software
 *
 * Copyright (C) 2017-2026  offa
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "com/Packet.h"
#include "com/PacketSerializer.h"
#include "core/DeviceState.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include "mustang/Profiles.h"
#include "mustang/ProtocolAdapter.h"
#include <gmock/gmock.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plug::test
{
    using namespace plug::core;
    using namespace plug::mustang;
    using namespace testing;

    namespace
    {
        template <class Container>
        ByteBuffer toBuffer(const Container& container)
        {
            return ByteBuffer{container.cbegin(), container.cend()};
        }


        ByteBuffer zeroPacket()
        {
            return toBuffer(com::PacketRawType{});
        }


        DeviceProfile profileFor(std::uint16_t productId)
        {
            const auto profile = mustang::matchProfile(DeviceInfo{"device", "Mustang", 0x1ed8, productId});
            return profile.value();
        }


        class FakeTransport final : public TransportConnection
        {
        public:
            Result<std::size_t> write(std::span<const Byte> data, const CancellationToken&) override
            {
                sent.emplace_back(data.begin(), data.end());
                if (!writes.empty())
                {
                    auto result = writes.front();
                    writes.pop_front();
                    return result;
                }
                return Result<std::size_t>::success(data.size());
            }


            Result<ByteBuffer> read(std::size_t maxSize, const CancellationToken&) override
            {
                ++readCalls;
                if (onRead)
                {
                    onRead(readCalls);
                }
                if (reads.empty())
                {
                    ADD_FAILURE() << "Unexpected read call";
                    return Result<ByteBuffer>::failure(Error{ErrorKind::internal, "Unexpected read"});
                }

                auto result = reads.front();
                reads.pop_front();
                if (result && result.value().size() > maxSize)
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::malformedResponse, "Unexpected oversized read"});
                }
                return result;
            }


            Status close() override
            {
                closed = true;
                open = false;
                return Status::success();
            }


            bool isOpen() const noexcept override
            {
                return open;
            }


            std::deque<Result<ByteBuffer>> reads;
            std::deque<Result<std::size_t>> writes;
            std::vector<ByteBuffer> sent;
            std::size_t readCalls{0};
            bool open{true};
            bool closed{false};
            std::function<void(std::size_t)> onRead;
        };


        void enqueueZeroReads(FakeTransport& transport, std::size_t count)
        {
            for (std::size_t index = 0; index < count; ++index)
            {
                transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
            }
        }


        std::array<ByteBuffer, 7> makeStatePackets(const std::string& name, const amp_settings& amp, const std::array<fx_pedal_settings, 4>& fx)
        {
            return {
                toBuffer(com::serializeName(0, name).getBytes()),
                toBuffer(com::serializeAmpSettings(amp).getBytes()),
                toBuffer(com::serializeEffectSettings(fx[0]).getBytes()),
                toBuffer(com::serializeEffectSettings(fx[1]).getBytes()),
                toBuffer(com::serializeEffectSettings(fx[2]).getBytes()),
                toBuffer(com::serializeEffectSettings(fx[3]).getBytes()),
                toBuffer(com::serializeAmpSettingsUsbGain(amp).getBytes()),
            };
        }


        void enqueueLoadReads(FakeTransport& transport, const DeviceProfile& profile, const std::array<ByteBuffer, 7>& statePackets)
        {
            transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
            transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));

            const std::size_t presetPackets = profile.presetLimit.has_value() ? (*profile.presetLimit * 2) : 48;
            enqueueZeroReads(transport, presetPackets);

            for (const auto& packet : statePackets)
            {
                transport.reads.push_back(Result<ByteBuffer>::success(packet));
            }
            transport.reads.push_back(Result<ByteBuffer>::success(ByteBuffer{}));
        }


        std::unique_ptr<ProtocolSession> openSession(MustangProtocolFamily& family, FakeTransport& transport, std::uint16_t productId)
        {
            const DeviceInfo device{"device", "Mustang", 0x1ed8, productId};
            const auto profile = profileFor(productId);
            const CancellationToken cancellation;
            auto result = family.openSession(device, profile, transport, cancellation, nullptr);
            if (!result)
            {
                ADD_FAILURE() << "Failed to open session: " << result.error().message;
                return nullptr;
            }
            return std::move(result.value());
        }


        const Diagnostic* findDiagnostic(const DeviceState& state, std::string_view control)
        {
            const auto itr = std::find_if(state.diagnostics.cbegin(), state.diagnostics.cend(), [control](const auto& diagnostic)
                                          { return diagnostic.control.has_value() && *diagnostic.control == control; });
            return itr == state.diagnostics.cend() ? nullptr : &*itr;
        }


        const ControlState* stateControl(const DeviceState& state, std::string_view key)
        {
            return core::findControl(state, key);
        }


        void expectInteger(const DeviceState& state, std::string_view key, int expected)
        {
            const auto* control = stateControl(state, key);
            ASSERT_THAT(control, NotNull()) << key;
            ASSERT_TRUE(std::holds_alternative<IntegerValue>(control->value)) << key;
            EXPECT_THAT(std::get<IntegerValue>(control->value).value, Eq(expected)) << key;
        }


        void expectBoolean(const DeviceState& state, std::string_view key, bool expected)
        {
            const auto* control = stateControl(state, key);
            ASSERT_THAT(control, NotNull()) << key;
            ASSERT_TRUE(std::holds_alternative<BooleanValue>(control->value)) << key;
            EXPECT_THAT(std::get<BooleanValue>(control->value).value, Eq(expected)) << key;
        }


        void expectChoice(const DeviceState& state, std::string_view key, std::string_view expected)
        {
            const auto* control = stateControl(state, key);
            ASSERT_THAT(control, NotNull()) << key;
            ASSERT_TRUE(std::holds_alternative<ChoiceValue>(control->value)) << key;
            EXPECT_THAT(std::get<ChoiceValue>(control->value).choice, Eq(std::string{expected})) << key;
        }


        void expectText(const DeviceState& state, std::string_view key, std::string_view expected)
        {
            const auto* control = stateControl(state, key);
            ASSERT_THAT(control, NotNull()) << key;
            ASSERT_TRUE(std::holds_alternative<TextValue>(control->value)) << key;
            EXPECT_THAT(std::get<TextValue>(control->value).text, Eq(std::string{expected})) << key;
        }
    }


    TEST(MustangProtocolFamilyTest, matchesSupportedDevicesAndRejectsUnknownDevices)
    {
        MustangProtocolFamily family;
        FakeTransport transport;
        const CancellationToken cancellation;

        const auto matched = family.matchProfile(DeviceInfo{"device", "Mustang", 0x1ed8, 0x0005});
        ASSERT_TRUE(matched.has_value());
        EXPECT_THAT(matched->id.family, StrEq("mustang"));

        EXPECT_FALSE(family.matchProfile(DeviceInfo{"device", "Unknown", 0x1ed8, 0x0037}).has_value());

        const auto unknownProfile = profileFor(0x0005);
        const auto unknownDevice = DeviceInfo{"device", "Unknown", 0x1ed8, 0x0037};
        const auto result = family.openSession(unknownDevice, unknownProfile, transport, cancellation, nullptr);
        EXPECT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::unsupportedDevice));

        const auto mismatchedResult = family.openSession(DeviceInfo{"device", "Mismatch", 0x1ed8, 0x0004}, unknownProfile, transport, cancellation, nullptr);
        EXPECT_FALSE(mismatchedResult.isSuccess());
        EXPECT_THAT(mismatchedResult.error().kind, Eq(ErrorKind::unsupportedDevice));
    }


    TEST(MustangProtocolAdapterTest, readsAndDecodesStateBehindTheCoreBoundary)
    {
        constexpr amp_settings amp{amps::BRITISH_60S, 17, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        constexpr std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 6},
            fx_pedal_settings{FxSlot{5}, effects::TAPE_DELAY, 7, 8, 9, 10, 11, 12},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{7}, effects::STEREO_TAPE_DELAY, 13, 14, 15, 16, 17, 18},
        };

        const auto profile = profileFor(0x0004);
        auto packets = makeStatePackets("Preset Alpha", amp, fx);
        FakeTransport transport;
        enqueueLoadReads(transport, profile, packets);

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        std::vector<ProgressUpdate> progress;
        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, [&](const ProgressUpdate& update)
                                               { progress.push_back(update); });

        ASSERT_TRUE(result.isSuccess());
        const auto& state = result.value();
        EXPECT_THAT(state.diagnostics, IsEmpty());
        expectText(state, "preset.name", "Preset Alpha");
        expectChoice(state, "amp.model", "british_60s");
        expectChoice(state, "amp.cabinet", "cabbssmn");
        expectInteger(state, "amp.gain", 17);
        expectInteger(state, "amp.volume", 23);
        expectInteger(state, "amp.treble", 31);
        expectInteger(state, "amp.middle", 37);
        expectInteger(state, "amp.bass", 41);
        expectInteger(state, "amp.noiseGate", 5);
        expectInteger(state, "amp.masterVolume", 63);
        expectInteger(state, "amp.gain2", 67);
        expectInteger(state, "amp.presence", 71);
        expectInteger(state, "amp.threshold", 8);
        expectInteger(state, "amp.depth", 128);
        expectInteger(state, "amp.bias", 83);
        expectInteger(state, "amp.sag", 2);
        expectBoolean(state, "amp.brightness", true);
        expectInteger(state, "amp.usbGain", 19);
        expectChoice(state, "effect.0.slot", "0");
        expectBoolean(state, "effect.0.enabled", true);
        expectChoice(state, "effect.0.model", "overdrive");
        expectInteger(state, "effect.0.knob5", 5);
        expectInteger(state, "effect.0.knob6", 0);
        expectChoice(state, "effect.1.slot", "5");
        expectChoice(state, "effect.1.model", "tape_delay");
        expectInteger(state, "effect.1.knob1", 7);
        expectInteger(state, "effect.1.knob6", 12);
        expectChoice(state, "effect.2.model", "empty");
        expectChoice(state, "effect.3.slot", "7");
        expectChoice(state, "effect.3.model", "stereo_tape_delay");
        expectInteger(state, "effect.3.knob6", 18);

        EXPECT_THAT(transport.sent.size(), Eq(3));
        EXPECT_THAT(transport.readCalls, Eq(2 + 48 + 7 + 1));
        ASSERT_FALSE(progress.empty());
        EXPECT_THAT(progress.front().phase, Eq(ProgressPhase::loadingState));
    }


    TEST(MustangProtocolAdapterTest, unknownIdsBecomeDiagnosticsWithoutFailingLoad)
    {
        constexpr amp_settings amp{amps::BRITISH_60S, 9, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 6},
            fx_pedal_settings{FxSlot{1}, effects::FUZZ, 7, 8, 9, 10, 11, 12},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
        };

        const auto profile = profileFor(0x0004);
        auto packets = makeStatePackets("Unknown IDs", amp, fx);

        packets[1][16] = 0x3f;
        packets[1][16 + 33] = 0x2f;

        packets[3][16] = 0x34;
        packets[3][17] = 0x12;

        packets[5][16] = 0xf4;
        packets[5][17] = 0x00;

        FakeTransport transport;
        enqueueLoadReads(transport, profile, packets);

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_TRUE(result.isSuccess());

        const auto& state = result.value();
        expectChoice(state, "amp.model", "unsupported:0x3f");
        expectChoice(state, "amp.cabinet", "unsupported:0x2f");
        expectChoice(state, "effect.0.model", "overdrive");
        expectChoice(state, "effect.1.model", "unsupported:0x1234");
        expectChoice(state, "effect.3.model", "unsupported:0x00f4");
        expectInteger(state, "amp.gain", 9);
        expectInteger(state, "effect.0.knob1", 1);
        expectInteger(state, "effect.1.knob1", 7);

        ASSERT_THAT(state.diagnostics.size(), Eq(4));
        const auto* ampDiagnostic = findDiagnostic(state, "amp.model");
        ASSERT_THAT(ampDiagnostic, NotNull());
        EXPECT_THAT(ampDiagnostic->code, Eq(std::string{diagnostics::unknownAmpId}));
        EXPECT_THAT(ampDiagnostic->message, HasSubstr("0x3f"));
        const auto* cabinetDiagnostic = findDiagnostic(state, "amp.cabinet");
        ASSERT_THAT(cabinetDiagnostic, NotNull());
        EXPECT_THAT(cabinetDiagnostic->code, Eq(std::string{diagnostics::unknownCabinetId}));
        EXPECT_THAT(cabinetDiagnostic->message, HasSubstr("0x2f"));
        const auto* effectDiagnostic = findDiagnostic(state, "effect.1.model");
        ASSERT_THAT(effectDiagnostic, NotNull());
        EXPECT_THAT(effectDiagnostic->code, Eq(std::string{diagnostics::unknownEffectId}));
        EXPECT_THAT(effectDiagnostic->message, HasSubstr("0x1234"));
        const auto* v2EffectDiagnostic = findDiagnostic(state, "effect.3.model");
        ASSERT_THAT(v2EffectDiagnostic, NotNull());
        EXPECT_THAT(v2EffectDiagnostic->code, Eq(std::string{diagnostics::unknownEffectId}));
        EXPECT_THAT(v2EffectDiagnostic->message, HasSubstr("0x00f4"));
    }


    TEST(MustangProtocolAdapterTest, shortResponseIsMalformedInsteadOfZeroPadded)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(ByteBuffer(10, 0x00)));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::malformedResponse));
        EXPECT_THAT(transport.sent.size(), Eq(1));
        EXPECT_THAT(transport.readCalls, Eq(1));
    }


    TEST(MustangProtocolAdapterTest, incompleteLoadResponseIsRejected)
    {
        constexpr amp_settings amp{amps::BRITISH_60S, 9, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        constexpr std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
        };
        const auto packets = makeStatePackets("Incomplete", amp, fx);

        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        enqueueZeroReads(transport, 48);
        for (std::size_t index = 0; index < 6; ++index)
        {
            transport.reads.push_back(Result<ByteBuffer>::success(packets[index]));
        }
        transport.reads.push_back(Result<ByteBuffer>::success(ByteBuffer{}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::malformedResponse));
        EXPECT_THAT(result.error().message, HasSubstr("Incomplete load response"));
    }


    TEST(MustangProtocolAdapterTest, loadAcceptsTrailingTimeoutAfterCompleteState)
    {
        constexpr amp_settings amp{amps::BRITISH_60S, 9, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        constexpr std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
        };
        const auto profile = profileFor(0x0004);
        const auto packets = makeStatePackets("Timeout Tail", amp, fx);

        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        enqueueZeroReads(transport, *profile.presetLimit * 2);
        for (const auto& packet : packets)
        {
            transport.reads.push_back(Result<ByteBuffer>::success(packet));
        }
        transport.reads.push_back(Result<ByteBuffer>::failure(Error{ErrorKind::timeout, "Transfer timed out"}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_TRUE(result.isSuccess());
        expectText(result.value(), "preset.name", "Timeout Tail");
        EXPECT_THAT(transport.readCalls, Eq(2 + (*profile.presetLimit * 2) + 7 + 1));
    }


    TEST(MustangProtocolAdapterTest, loadAcceptsExtraTrailingPacketBeforeTimeout)
    {
        constexpr amp_settings amp{amps::BRITISH_60S, 9, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        constexpr std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{1}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 6},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
        };
        const auto profile = profileFor(0x0004);
        const auto packets = makeStatePackets("Extra Tail", amp, fx);

        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        enqueueZeroReads(transport, *profile.presetLimit * 2);
        for (const auto& packet : packets)
        {
            transport.reads.push_back(Result<ByteBuffer>::success(packet));
        }
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::failure(Error{ErrorKind::timeout, "Transfer timed out"}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_TRUE(result.isSuccess());
        expectText(result.value(), "preset.name", "Extra Tail");
        expectChoice(result.value(), "effect.1.model", "overdrive");
        EXPECT_THAT(transport.readCalls, Eq(2 + (*profile.presetLimit * 2) + 7 + 1 + 1));
    }


    TEST(MustangProtocolAdapterTest, timeoutAfterPartialLoadFailsAsTimeout)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        enqueueZeroReads(transport, 10);
        transport.reads.push_back(Result<ByteBuffer>::failure(Error{ErrorKind::timeout, "Transfer timed out"}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(transport.readCalls, Eq(2 + 10 + 1));
    }


    TEST(MustangProtocolAdapterTest, timeoutDuringInitialReadIsExplicitAndStops)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::failure(Error{ErrorKind::timeout, "Transfer timed out"}));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(transport.sent.size(), Eq(3));
        EXPECT_THAT(transport.readCalls, Eq(3));
    }


    TEST(MustangProtocolAdapterTest, emptyCommandResponseIsMissingResponseTimeout)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(ByteBuffer{}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(result.error().message, HasSubstr("Missing command response"));
        EXPECT_THAT(transport.readCalls, Eq(1));
    }


    TEST(MustangProtocolAdapterTest, cancellationBeforeStartHasNoSideEffects)
    {
        FakeTransport transport;
        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        CancellationToken cancellation;
        cancellation.requestCancellation();

        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));
        EXPECT_THAT(transport.sent, IsEmpty());
        EXPECT_THAT(transport.readCalls, Eq(0));
    }


    TEST(MustangProtocolAdapterTest, cancellationDuringLoadStopsBeforeNextRead)
    {
        const auto profile = profileFor(0x0004);
        constexpr amp_settings amp{amps::BRITISH_60S, 9, 23, 31, 37, 41,
                                   cabinets::cabBSSMN, 5, 63, 67, 71, 8, 0x80, 83, 2, true, 19};
        constexpr std::array<fx_pedal_settings, 4> fx{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0},
        };
        const auto packets = makeStatePackets("Cancelled", amp, fx);

        FakeTransport transport;
        enqueueLoadReads(transport, profile, packets);

        CancellationToken cancellation;
        transport.onRead = [&cancellation](std::size_t count)
        {
            if (count == 3)
            {
                cancellation.requestCancellation();
            }
        };

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));
        EXPECT_THAT(transport.readCalls, Eq(3));
        EXPECT_THAT(transport.sent.size(), Eq(3));
    }


    TEST(MustangProtocolAdapterTest, disconnectDuringLoadStopsAndIsClassified)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.reads.push_back(Result<ByteBuffer>::failure(Error{ErrorKind::disconnected, "Device disconnected"}));
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0004);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;
        const auto result = session->readState(cancellation, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::disconnected));
        EXPECT_THAT(transport.readCalls, Eq(3));
        EXPECT_THAT(transport.sent.size(), Eq(3));
    }


    TEST(MustangProtocolAdapterTest, applyChangesSendsAmpAndEffectSequencesInOrder)
    {
        FakeTransport transport;
        enqueueZeroReads(transport, 8);

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const std::vector<ControlChange> changes{
            ControlChange{"amp.model", ChoiceValue{"british_60s"}},
            ControlChange{"amp.gain", IntegerValue{7}},
            ControlChange{"amp.brightness", BooleanValue{true}},
            ControlChange{"effect.1.enabled", BooleanValue{true}},
            ControlChange{"effect.1.slot", ChoiceValue{"5"}},
            ControlChange{"effect.1.model", ChoiceValue{"overdrive"}},
            ControlChange{"effect.1.knob1", IntegerValue{12}},
            ControlChange{"effect.1.knob3", IntegerValue{34}},
        };

        std::vector<ProgressUpdate> progress;
        const CancellationToken cancellation;
        const auto status = session->applyChanges(changes, cancellation, [&](const ProgressUpdate& update)
                                                  { progress.push_back(update); });

        ASSERT_TRUE(status.isSuccess());
        ASSERT_THAT(transport.sent.size(), Eq(8));
        EXPECT_THAT(transport.readCalls, Eq(8));
        ASSERT_FALSE(progress.empty());
        EXPECT_THAT(progress.front().phase, Eq(ProgressPhase::applying));

        constexpr amp_settings expectedAmp{amps::BRITISH_60S, 7, 0, 0, 0, 0,
                                           cabinets::OFF, 0, 0, 0, 0, 0, 0, 0, 0, true, 0};
        constexpr fx_pedal_settings expectedEffect{FxSlot{5}, effects::OVERDRIVE, 12, 0, 34, 0, 0, 0, true};

        const auto ampBytes = toBuffer(com::serializeAmpSettings(expectedAmp).getBytes());
        const auto applyBytes = toBuffer(com::serializeApplyCommand().getBytes());
        const auto usbGainBytes = toBuffer(com::serializeAmpSettingsUsbGain(expectedAmp).getBytes());
        const auto clearEffectBytes = toBuffer(com::serializeClearEffectSettings(expectedEffect).getBytes());
        const auto effectBytes = toBuffer(com::serializeEffectSettings(expectedEffect).getBytes());

        EXPECT_THAT(transport.sent[0], Eq(ampBytes));
        EXPECT_THAT(transport.sent[1], Eq(applyBytes));
        EXPECT_THAT(transport.sent[2], Eq(usbGainBytes));
        EXPECT_THAT(transport.sent[3], Eq(applyBytes));
        EXPECT_THAT(transport.sent[4], Eq(clearEffectBytes));
        EXPECT_THAT(transport.sent[5], Eq(applyBytes));
        EXPECT_THAT(transport.sent[6], Eq(effectBytes));
        EXPECT_THAT(transport.sent[7], Eq(applyBytes));
    }


    TEST(MustangProtocolAdapterTest, disabledEffectSendsOnlyClearAndApply)
    {
        FakeTransport transport;
        enqueueZeroReads(transport, 2);

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const std::vector<ControlChange> changes{
            ControlChange{"effect.2.enabled", BooleanValue{false}},
            ControlChange{"effect.2.model", ChoiceValue{"overdrive"}},
        };
        const CancellationToken cancellation;
        const auto status = session->applyChanges(changes, cancellation, nullptr);
        ASSERT_TRUE(status.isSuccess());
        ASSERT_THAT(transport.sent.size(), Eq(2));
        EXPECT_THAT(transport.readCalls, Eq(2));

        constexpr fx_pedal_settings expectedEffect{FxSlot{2}, effects::OVERDRIVE, 0, 0, 0, 0, 0, 0, false};
        EXPECT_THAT(transport.sent[0], Eq(toBuffer(com::serializeClearEffectSettings(expectedEffect).getBytes())));
        EXPECT_THAT(transport.sent[1], Eq(toBuffer(com::serializeApplyCommand().getBytes())));
    }


    TEST(MustangProtocolAdapterTest, invalidChangesFailBeforeAnyTransportCall)
    {
        FakeTransport transport;
        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const CancellationToken cancellation;

        const std::vector<ControlChange> outOfRange{
            ControlChange{"amp.gain", IntegerValue{300}},
        };
        const auto rangeStatus = session->applyChanges(outOfRange, cancellation, nullptr);
        ASSERT_FALSE(rangeStatus.isSuccess());
        EXPECT_THAT(rangeStatus.error().kind, Eq(ErrorKind::protocolRejected));

        const std::vector<ControlChange> unknownControl{
            ControlChange{"amp.missing", IntegerValue{1}},
        };
        const auto unknownStatus = session->applyChanges(unknownControl, cancellation, nullptr);
        ASSERT_FALSE(unknownStatus.isSuccess());
        EXPECT_THAT(unknownStatus.error().kind, Eq(ErrorKind::unsupportedOperation));

        const std::vector<ControlChange> v2OnV1{
            ControlChange{"amp.model", ChoiceValue{"studio_preamp"}},
        };
        const auto v2Status = session->applyChanges(v2OnV1, cancellation, nullptr);
        ASSERT_FALSE(v2Status.isSuccess());
        EXPECT_THAT(v2Status.error().kind, Eq(ErrorKind::unsupportedOperation));

        EXPECT_THAT(transport.sent, IsEmpty());
        EXPECT_THAT(transport.readCalls, Eq(0));
    }


    TEST(MustangProtocolAdapterTest, shortWriteStopsAmpSequenceWithoutContinuing)
    {
        FakeTransport transport;
        transport.writes.push_back(Result<std::size_t>::success(12));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const std::vector<ControlChange> changes{
            ControlChange{"amp.gain", IntegerValue{7}},
        };
        const CancellationToken cancellation;
        const auto status = session->applyChanges(changes, cancellation, nullptr);
        ASSERT_FALSE(status.isSuccess());
        EXPECT_THAT(status.error().kind, Eq(ErrorKind::transport));
        EXPECT_THAT(transport.sent.size(), Eq(1));
        EXPECT_THAT(transport.readCalls, Eq(0));
    }


    TEST(MustangProtocolAdapterTest, shortWriteStopsEffectSequenceWithoutLaterSends)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.writes.push_back(Result<std::size_t>::success(64));
        transport.writes.push_back(Result<std::size_t>::success(10));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const std::vector<ControlChange> changes{
            ControlChange{"effect.0.model", ChoiceValue{"overdrive"}},
        };
        const CancellationToken cancellation;
        const auto status = session->applyChanges(changes, cancellation, nullptr);
        ASSERT_FALSE(status.isSuccess());
        EXPECT_THAT(status.error().kind, Eq(ErrorKind::transport));
        EXPECT_THAT(transport.sent.size(), Eq(2));
        EXPECT_THAT(transport.readCalls, Eq(1));
    }


    TEST(MustangProtocolAdapterTest, disconnectDuringApplyStopsRemainingSequence)
    {
        FakeTransport transport;
        transport.reads.push_back(Result<ByteBuffer>::success(zeroPacket()));
        transport.writes.push_back(Result<std::size_t>::success(64));
        transport.writes.push_back(Result<std::size_t>::failure(Error{ErrorKind::disconnected, "Device disconnected"}));

        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        const std::vector<ControlChange> changes{
            ControlChange{"amp.gain", IntegerValue{7}},
        };
        const CancellationToken cancellation;
        const auto status = session->applyChanges(changes, cancellation, nullptr);
        ASSERT_FALSE(status.isSuccess());
        EXPECT_THAT(status.error().kind, Eq(ErrorKind::disconnected));
        EXPECT_THAT(transport.sent.size(), Eq(2));
        EXPECT_THAT(transport.readCalls, Eq(1));
    }


    TEST(MustangProtocolAdapterTest, closeDelegatesToTheTransport)
    {
        FakeTransport transport;
        MustangProtocolFamily family;
        auto session = openSession(family, transport, 0x0005);
        ASSERT_THAT(session, NotNull());

        EXPECT_TRUE(session->close().isSuccess());
        EXPECT_TRUE(transport.closed);
        EXPECT_FALSE(transport.isOpen());
    }
}

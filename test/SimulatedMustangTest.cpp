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

#include "app/ApplicationSession.h"
#include "app/Executor.h"
#include "com/PacketSerializer.h"
#include "core/Control.h"
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include "harness/SimulatedMustang.h"
#include "mustang/Profiles.h"
#include "mustang/ProtocolAdapter.h"
#include <gmock/gmock.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plug::test
{
    using namespace plug::app;
    using namespace plug::com;
    using namespace plug::core;
    using namespace plug::mustang;
    using namespace plug::test::sim;
    using namespace testing;

    namespace
    {
        amp_settings makeAmp(int gain, int volume)
        {
            amp_settings amp{};
            amp.amp_num = amps::BRITISH_60S;
            amp.gain = static_cast<std::uint8_t>(gain);
            amp.volume = static_cast<std::uint8_t>(volume);
            amp.treble = 31;
            amp.middle = 37;
            amp.bass = 41;
            amp.cabinet = cabinets::cabBSSMN;
            amp.noise_gate = 5;
            amp.master_vol = 63;
            amp.gain2 = 67;
            amp.presence = 71;
            amp.threshold = 8;
            amp.depth = 0x80;
            amp.bias = 83;
            amp.sag = 2;
            amp.brightness = true;
            amp.usb_gain = 19;
            return amp;
        }


        std::array<fx_pedal_settings, 4> makeEffects()
        {
            return {
                fx_pedal_settings{FxSlot{0}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 0, true},
                fx_pedal_settings{FxSlot{5}, effects::TAPE_DELAY, 7, 8, 9, 10, 11, 12, true},
                fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
                fx_pedal_settings{FxSlot{7}, effects::STEREO_TAPE_DELAY, 13, 14, 15, 16, 17, 18, true},
            };
        }


        ByteBuffer toBuffer(const PacketRawType& packet)
        {
            return ByteBuffer{packet.cbegin(), packet.cend()};
        }


        int stateInteger(const DeviceState& state, std::string_view key)
        {
            const auto* control = findControl(state, key);
            if (control == nullptr)
            {
                return -1;
            }
            const auto* integer = std::get_if<IntegerValue>(&control->value);
            return integer == nullptr ? -2 : integer->value;
        }


        std::string stateChoice(const DeviceState& state, std::string_view key)
        {
            const auto* control = findControl(state, key);
            if (control == nullptr)
            {
                return {};
            }
            const auto* choice = std::get_if<ChoiceValue>(&control->value);
            return choice == nullptr ? std::string{} : choice->choice;
        }


        std::string stateText(const DeviceState& state, std::string_view key)
        {
            const auto* control = findControl(state, key);
            if (control == nullptr)
            {
                return {};
            }
            const auto* text = std::get_if<TextValue>(&control->value);
            return text == nullptr ? std::string{} : text->text;
        }


        struct ProtocolRig
        {
            bool open()
            {
                const auto configuration = transport.profile().interfaceConfig.value_or(InterfaceConfig{});
                auto connectionResult = transport.open(transport.device(), configuration, token);
                if (!connectionResult)
                {
                    return false;
                }
                connection = std::move(connectionResult.value());
                record = transport.connections().back();

                auto sessionResult = family.openSession(transport.device(), transport.profile(), *connection, token, nullptr);
                if (!sessionResult)
                {
                    return false;
                }
                session = std::move(sessionResult.value());
                return true;
            }


            SimulatedMustangTransport transport;
            MustangProtocolFamily family;
            CancellationToken token;
            std::unique_ptr<TransportConnection> connection;
            std::unique_ptr<ProtocolSession> session;
            std::shared_ptr<ConnectionRecord> record;
        };


        struct RecordedEvents
        {
            std::vector<SessionSnapshot> snapshots;
            std::vector<SessionProgress> progress;
            std::vector<OperationResult> operations;

            ApplicationListener listener()
            {
                return ApplicationListener{
                    [this](const SessionSnapshot& snapshot)
                    { snapshots.push_back(snapshot); },
                    [this](const SessionProgress& update)
                    { progress.push_back(update); },
                    [this](const OperationResult& result)
                    { operations.push_back(result); }};
            }
        };
    }


    TEST(SimulatedMustangTransportTest, validatesDiscoveryAndConnectionLifecycle)
    {
        SimulatedMustangTransport transport;
        const CancellationToken cancellation;

        const auto discovered = transport.discover(cancellation);
        ASSERT_TRUE(discovered.isSuccess());
        ASSERT_THAT(discovered.value(), SizeIs(1));
        EXPECT_THAT(discovered.value()[0].vendorId, Eq(0x1ed8));
        EXPECT_THAT(discovered.value()[0].productId, Eq(0x0004));

        const DeviceInfo wrongDevice{"wrong", "Wrong", 0x1234, 0x0004};
        const auto wrong = transport.open(wrongDevice, InterfaceConfig{}, cancellation);
        ASSERT_FALSE(wrong.isSuccess());
        EXPECT_THAT(wrong.error().kind, Eq(ErrorKind::disconnected));

        const auto configuration = transport.profile().interfaceConfig.value_or(InterfaceConfig{});
        const auto opened = transport.open(transport.device(), configuration, cancellation);
        ASSERT_TRUE(opened.isSuccess());
        ASSERT_THAT(transport.connections(), SizeIs(1));
        EXPECT_THAT(transport.connections()[0]->configuration.endpointIn, Eq(configuration.endpointIn));
        EXPECT_TRUE(opened.value()->isOpen());
        EXPECT_TRUE(opened.value()->close().isSuccess());
        EXPECT_FALSE(opened.value()->isOpen());
        EXPECT_THAT(transport.connections()[0]->closeCalls, Eq(1));

        CancellationToken cancelled;
        cancelled.requestCancellation();
        EXPECT_FALSE(transport.discover(cancelled).isSuccess());
        EXPECT_FALSE(transport.open(transport.device(), configuration, cancelled).isSuccess());
        EXPECT_THAT(transport.connections(), SizeIs(1));
    }


    TEST(SimulatedMustangTransportTest, nominalReadAndApplyRoundTrip)
    {
        ProtocolRig rig;
        const auto initialAmp = makeAmp(17, 23);
        const auto initialEffects = makeEffects();
        rig.transport.setState(initialAmp, initialEffects, "Stage Preset");
        ASSERT_TRUE(rig.open());

        auto readResult = rig.session->readState(rig.token, nullptr);
        ASSERT_TRUE(readResult.isSuccess()) << readResult.error().message;
        const auto& state = readResult.value();
        EXPECT_THAT(state.diagnostics, IsEmpty());
        EXPECT_THAT(stateText(state, "preset.name"), StrEq("Stage Preset"));
        EXPECT_THAT(stateChoice(state, "amp.model"), StrEq("british_60s"));
        EXPECT_THAT(stateChoice(state, "amp.cabinet"), StrEq("cabbssmn"));
        EXPECT_THAT(stateInteger(state, "amp.gain"), Eq(17));
        EXPECT_THAT(stateInteger(state, "amp.usbGain"), Eq(19));
        EXPECT_THAT(stateChoice(state, "effect.0.model"), StrEq("overdrive"));
        EXPECT_THAT(stateInteger(state, "effect.0.knob1"), Eq(1));
        EXPECT_THAT(stateChoice(state, "effect.1.slot"), StrEq("5"));
        EXPECT_THAT(stateChoice(state, "effect.1.model"), StrEq("tape_delay"));
        EXPECT_THAT(stateInteger(state, "effect.1.knob6"), Eq(12));
        EXPECT_THAT(stateChoice(state, "effect.3.model"), StrEq("stereo_tape_delay"));
        EXPECT_THAT(stateInteger(state, "effect.3.knob6"), Eq(18));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(2 + 48 + 7 + 1));

        const std::vector<ControlChange> changes{
            ControlChange{"amp.gain", IntegerValue{7}},
            ControlChange{"effect.0.knob1", IntegerValue{9}},
        };
        const auto applyStatus = rig.session->applyChanges(changes, rig.token, nullptr);
        ASSERT_TRUE(applyStatus.isSuccess()) << applyStatus.error().message;
        EXPECT_THAT(rig.record->writeCalls, Eq(3 + 8));
        EXPECT_THAT(rig.record->readCalls, Eq(2 + 48 + 7 + 1 + 8));

        auto expectedAmp = initialAmp;
        expectedAmp.gain = 7;
        auto expectedEffect = initialEffects[0];
        expectedEffect.knob1 = 9;
        const auto applyBytes = toBuffer(serializeApplyCommand().getBytes());
        const auto& written = rig.record->writtenPackets;
        ASSERT_THAT(written, SizeIs(11));
        EXPECT_THAT(written[3], Eq(toBuffer(serializeAmpSettings(expectedAmp).getBytes())));
        EXPECT_THAT(written[4], Eq(applyBytes));
        EXPECT_THAT(written[5], Eq(toBuffer(serializeAmpSettingsUsbGain(expectedAmp).getBytes())));
        EXPECT_THAT(written[6], Eq(applyBytes));
        EXPECT_THAT(written[7], Eq(toBuffer(serializeClearEffectSettings(expectedEffect).getBytes())));
        EXPECT_THAT(written[8], Eq(applyBytes));
        EXPECT_THAT(written[9], Eq(toBuffer(serializeEffectSettings(expectedEffect).getBytes())));
        EXPECT_THAT(written[10], Eq(applyBytes));

        EXPECT_THAT(rig.transport.state().amp.gain, Eq(7));
        EXPECT_THAT(rig.transport.state().effects[0].knob1, Eq(9));

        const auto reloaded = rig.session->readState(rig.token, nullptr);
        ASSERT_TRUE(reloaded.isSuccess()) << reloaded.error().message;
        EXPECT_THAT(stateInteger(reloaded.value(), "amp.gain"), Eq(7));
        EXPECT_THAT(stateInteger(reloaded.value(), "effect.0.knob1"), Eq(9));
    }


    TEST(SimulatedMustangTransportTest, timeoutDuringReadIsExplicitAndStops)
    {
        ProtocolRig rig;
        rig.transport.setFault(TransferKind::read, 3, SimulatedFault{SimulatedFault::Kind::timeout, "timed out"});
        ASSERT_TRUE(rig.open());

        const auto result = rig.session->readState(rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(result.error().message, HasSubstr("timed out"));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(4));
    }


    TEST(SimulatedMustangTransportTest, shortReadIsMalformedInsteadOfPadded)
    {
        ProtocolRig rig;
        rig.transport.setFault(TransferKind::read, 2, SimulatedFault{SimulatedFault::Kind::shortTransfer, {}, 10});
        ASSERT_TRUE(rig.open());

        const auto result = rig.session->readState(rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::malformedResponse));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(3));
    }


    TEST(SimulatedMustangTransportTest, truncatedLoadResponseIsRejected)
    {
        ProtocolRig rig;
        rig.transport.setFault(TransferKind::read, 2, SimulatedFault{SimulatedFault::Kind::endOfData});
        ASSERT_TRUE(rig.open());

        const auto result = rig.session->readState(rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::malformedResponse));
        EXPECT_THAT(result.error().message, HasSubstr("Incomplete load response"));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(3));
    }


    TEST(SimulatedMustangTransportTest, malformedStatePacketFailsDecode)
    {
        ProtocolRig rig;
        const auto presetLimit = rig.transport.profile().presetLimit.value_or(24);
        const std::size_t effectPacketIndex = 2 + (presetLimit * 2) + 2;
        rig.transport.setFault(TransferKind::read, effectPacketIndex, SimulatedFault{SimulatedFault::Kind::malformedPacket});
        ASSERT_TRUE(rig.open());

        const auto result = rig.session->readState(rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::malformedResponse));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(2 + (presetLimit * 2) + 7 + 1));
    }


    TEST(SimulatedMustangTransportTest, disconnectDuringApplyStopsRemainingSequence)
    {
        ProtocolRig rig;
        rig.transport.setFault(TransferKind::write, 1, SimulatedFault{SimulatedFault::Kind::disconnected, "device removed"});
        ASSERT_TRUE(rig.open());

        const std::vector<ControlChange> changes{
            ControlChange{"amp.gain", IntegerValue{7}},
        };
        const auto result = rig.session->applyChanges(changes, rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::disconnected));
        EXPECT_THAT(result.error().message, HasSubstr("device removed"));
        EXPECT_THAT(rig.record->writeCalls, Eq(2));
        EXPECT_THAT(rig.record->readCalls, Eq(1));
        EXPECT_FALSE(rig.record->open);
    }


    TEST(SimulatedMustangTransportTest, shortWriteStopsApplySequence)
    {
        ProtocolRig rig;
        rig.transport.setFault(TransferKind::write, 0, SimulatedFault{SimulatedFault::Kind::shortTransfer, {}, 12});
        ASSERT_TRUE(rig.open());

        const std::vector<ControlChange> changes{
            ControlChange{"amp.gain", IntegerValue{7}},
        };
        const auto result = rig.session->applyChanges(changes, rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::transport));
        EXPECT_THAT(rig.record->writeCalls, Eq(1));
        EXPECT_THAT(rig.record->readCalls, Eq(0));
    }


    TEST(SimulatedMustangTransportTest, cancellationCheckpointDuringSlowReadStops)
    {
        ProtocolRig rig;
        rig.transport.setTransferHook([](TransferKind kind, std::size_t index, const CancellationToken& token)
                                      {
                                          if (kind == TransferKind::read && index == 3)
                                          {
                                              token.requestCancellation();
                                          } });
        ASSERT_TRUE(rig.open());

        const auto result = rig.session->readState(rig.token, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));
        EXPECT_THAT(rig.record->writeCalls, Eq(3));
        EXPECT_THAT(rig.record->readCalls, Eq(4));
    }


    TEST(SimulatedMustangTransportTest, cancellationBeforeStartHasNoTransferSideEffects)
    {
        ProtocolRig rig;
        ASSERT_TRUE(rig.open());
        CancellationToken cancelled;
        cancelled.requestCancellation();

        const auto result = rig.session->readState(cancelled, nullptr);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));
        EXPECT_THAT(rig.record->writeCalls, Eq(0));
        EXPECT_THAT(rig.record->readCalls, Eq(0));
    }


    TEST(SimulatedMustangApplicationTest, connectApplyReloadDisconnectAndReconnect)
    {
        SimulatedMustangTransport transport;
        transport.setState(makeAmp(0, 0), makeEffects(), "Application Preset");
        MustangProtocolFamily family;
        ManualExecutor executor;
        RecordedEvents events;
        ApplicationSession service(executor, transport, std::vector<ProtocolFamily*>{&family}, events.listener());

        service.connect(transport.device());
        executor.runAll();
        ASSERT_THAT(service.snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(stateInteger(*service.snapshot().deviceState, "amp.gain"), Eq(0));
        ASSERT_THAT(events.operations, SizeIs(1));
        EXPECT_THAT(events.operations[0].status.isSuccess(), IsTrue());
        EXPECT_THAT(events.operations[0].kind, Eq(OperationKind::connect));

        service.submitControlChange(ControlChange{"amp.gain", IntegerValue{1}});
        service.submitControlChange(ControlChange{"amp.gain", IntegerValue{9}});
        service.submitControlChange(ControlChange{"amp.volume", IntegerValue{5}});
        EXPECT_THAT(executor.pending(), Eq(1));
        executor.runAll();

        auto snapshot = service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_THAT(stateInteger(*snapshot.deviceState, "amp.gain"), Eq(9));
        EXPECT_THAT(stateInteger(*snapshot.deviceState, "amp.volume"), Eq(5));
        EXPECT_THAT(transport.state().amp.gain, Eq(9));
        EXPECT_THAT(transport.state().amp.volume, Eq(5));
        EXPECT_THAT(transport.connections(), SizeIs(1));
        EXPECT_THAT(transport.connections()[0]->writeCalls, Eq(3 + 4));
        EXPECT_THAT(transport.connections()[0]->readCalls, Eq(2 + 48 + 7 + 1 + 4));

        service.reload();
        executor.runAll();
        snapshot = service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_THAT(stateInteger(*snapshot.deviceState, "amp.gain"), Eq(9));
        EXPECT_THAT(stateInteger(*snapshot.deviceState, "amp.volume"), Eq(5));

        service.disconnect();
        executor.runAll();
        EXPECT_THAT(service.snapshot().state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(transport.connections()[0]->closeCalls, Eq(1));

        service.connect(transport.device());
        executor.runAll();
        snapshot = service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_THAT(stateInteger(*snapshot.deviceState, "amp.gain"), Eq(9));
        EXPECT_THAT(transport.connections(), SizeIs(2));
        EXPECT_THAT(transport.connections()[0]->closeCalls, Eq(1));
        EXPECT_THAT(transport.connections()[1]->closeCalls, Eq(0));

        bool sawLoading = false;
        bool sawApplying = false;
        bool sawDisconnecting = false;
        for (const auto& update : events.progress)
        {
            sawLoading = sawLoading || update.update.phase == ProgressPhase::loadingState;
            sawApplying = sawApplying || update.update.phase == ProgressPhase::applying;
            sawDisconnecting = sawDisconnecting || update.update.phase == ProgressPhase::disconnecting;
        }
        EXPECT_TRUE(sawLoading);
        EXPECT_TRUE(sawApplying);
        EXPECT_TRUE(sawDisconnecting);
    }


    TEST(SimulatedMustangApplicationTest, timeoutDuringConnectIsReportedAndClosed)
    {
        SimulatedMustangTransport transport;
        transport.setFault(TransferKind::read, 3, SimulatedFault{SimulatedFault::Kind::timeout, "connect timed out"});
        MustangProtocolFamily family;
        ManualExecutor executor;
        RecordedEvents events;
        ApplicationSession service(executor, transport, std::vector<ProtocolFamily*>{&family}, events.listener());

        service.connect(transport.device());
        executor.runAll();

        const auto snapshot = service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::timeout));
        ASSERT_THAT(transport.connections(), SizeIs(1));
        EXPECT_THAT(transport.connections()[0]->closeCalls, Eq(1));
        ASSERT_FALSE(events.operations.empty());
        EXPECT_THAT(events.operations.back().kind, Eq(OperationKind::connect));
        EXPECT_FALSE(events.operations.back().status.isSuccess());
    }


    TEST(SimulatedMustangApplicationTest, slowConnectCanBeCancelledByDisconnect)
    {
        SimulatedMustangTransport transport;
        MustangProtocolFamily family;
        ManualExecutor executor;
        RecordedEvents events;
        ApplicationSession service(executor, transport, std::vector<ProtocolFamily*>{&family}, events.listener());
        bool hookFired = false;
        transport.setTransferHook([&service, &hookFired](TransferKind kind, std::size_t index, const CancellationToken&)
                                  {
                                      if (kind == TransferKind::read && index == 3)
                                      {
                                          hookFired = true;
                                          service.disconnect();
                                      } });

        service.connect(transport.device());
        executor.runAll();

        EXPECT_TRUE(hookFired);
        EXPECT_THAT(service.snapshot().state, Eq(ConnectionState::disconnected));
        EXPECT_FALSE(service.snapshot().lastError.has_value());
        ASSERT_THAT(transport.connections(), SizeIs(1));
        EXPECT_THAT(transport.connections()[0]->closeCalls, Eq(1));
        for (const auto& snapshot : events.snapshots)
        {
            EXPECT_NE(snapshot.state, ConnectionState::ready);
        }
    }
}

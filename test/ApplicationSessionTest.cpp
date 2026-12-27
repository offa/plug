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
#include "core/Control.h"
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include "harness/FakeApplication.h"
#include <gmock/gmock.h>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace plug::test
{
    using namespace plug::app;
    using namespace plug::core;
    using namespace testing;

    namespace
    {
        DeviceState makeState(int gain, int volume = 0)
        {
            DeviceState state;
            state.sections.push_back(SectionState{"amp", "Amplifier", {ControlState{"amp.gain", IntegerValue{gain}}, ControlState{"amp.volume", IntegerValue{volume}}}});
            return state;
        }


        DeviceProfile makeProfile()
        {
            DeviceProfile profile;
            profile.id = ProfileId{"test", "device"};
            profile.displayName = "Test Device";
            profile.matches.push_back(DeviceMatch{0x1ed8, 0x0005});
            profile.interfaceConfig = InterfaceConfig{3, 0x83, 0x03, std::chrono::milliseconds{250}};
            return profile;
        }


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


        struct TestRig
        {
            TestRig()
                : profile(makeProfile()), family(profile, script), service(executor, transport, std::vector<ProtocolFamily*>{&family}, events.listener())
            {
                script->emitProgress = true;
                script->initialState = makeState(0);
            }


            ManualExecutor executor;
            FakeTransport transport;
            std::shared_ptr<FakeProtocolScript> script = std::make_shared<FakeProtocolScript>();
            DeviceInfo device{"usb:1ed8:0005:0", "Test Device", 0x1ed8, 0x0005};
            DeviceProfile profile;
            FakeProtocolFamily family;
            RecordedEvents events;
            ApplicationSession service;
        };


        void connectReady(TestRig& rig)
        {
            rig.service.connect(rig.device);
            rig.executor.runAll();
            ASSERT_EQ(rig.service.snapshot().state, ConnectionState::ready);
        }


        int integerValue(const ControlValue& value)
        {
            const auto* integer = std::get_if<IntegerValue>(&value);
            return integer == nullptr ? -1 : integer->value;
        }


        int deviceValue(const SessionSnapshot& snapshot, std::string_view key)
        {
            if (!snapshot.deviceState.has_value())
            {
                return -1;
            }
            const auto* control = core::findControl(*snapshot.deviceState, key);
            if (control == nullptr)
            {
                return -1;
            }
            return integerValue(control->value);
        }


        const ControlValue* pendingValue(const SessionSnapshot& snapshot, std::string_view key)
        {
            const auto itr = std::find_if(snapshot.unappliedChanges.cbegin(), snapshot.unappliedChanges.cend(), [key](const auto& change)
                                          { return change.key == key; });
            return itr == snapshot.unappliedChanges.cend() ? nullptr : &itr->value;
        }


        std::size_t countOperations(const RecordedEvents& events, OperationKind kind, bool success)
        {
            return static_cast<std::size_t>(std::count_if(events.operations.cbegin(), events.operations.cend(), [kind, success](const auto& result)
                                                          { return result.kind == kind && result.status.isSuccess() == success; }));
        }
    }


    TEST(ExecutorTest, manualExecutorRunsTasksInOrder)
    {
        ManualExecutor executor;
        std::vector<int> order;

        executor.post([&order]
                      { order.push_back(1); });
        executor.post([&order]
                      { order.push_back(2); });
        EXPECT_EQ(executor.pending(), 2u);
        executor.runAll();
        EXPECT_THAT(order, ElementsAre(1, 2));
        EXPECT_EQ(executor.pending(), 0u);
    }


    TEST(ExecutorTest, workerExecutorRunsOffThread)
    {
        WorkerExecutor executor;
        std::promise<std::thread::id> promise;
        auto future = promise.get_future();
        executor.post([&promise]
                      { promise.set_value(std::this_thread::get_id()); });

        EXPECT_NE(future.get(), std::this_thread::get_id());
    }


    TEST(ApplicationSessionTest, classifiesConnectionStates)
    {
        EXPECT_TRUE(isConnectedState(ConnectionState::ready));
        EXPECT_TRUE(isConnectedState(ConnectionState::applying));
        EXPECT_FALSE(isConnectedState(ConnectionState::disconnected));
        EXPECT_FALSE(isConnectedState(ConnectionState::connecting));
        EXPECT_FALSE(isConnectedState(ConnectionState::loading));
        EXPECT_FALSE(isConnectedState(ConnectionState::disconnecting));
        EXPECT_FALSE(isConnectedState(ConnectionState::error));

        EXPECT_TRUE(isTransitioningState(ConnectionState::connecting));
        EXPECT_TRUE(isTransitioningState(ConnectionState::loading));
        EXPECT_TRUE(isTransitioningState(ConnectionState::disconnecting));
        EXPECT_FALSE(isTransitioningState(ConnectionState::disconnected));
        EXPECT_FALSE(isTransitioningState(ConnectionState::ready));
        EXPECT_FALSE(isTransitioningState(ConnectionState::applying));
        EXPECT_FALSE(isTransitioningState(ConnectionState::error));
    }


    TEST(ApplicationSessionTest, connectLoadsStateAndDeliversProgressAndResults)
    {
        TestRig rig;
        rig.script->initialState = makeState(42);
        rig.service.connect(rig.device);

        EXPECT_EQ(rig.executor.pending(), 1u);
        EXPECT_EQ(rig.service.snapshot().state, ConnectionState::connecting);

        rig.executor.runAll();

        EXPECT_EQ(rig.transport.openCalls, 1);
        ASSERT_THAT(rig.transport.openedConfigurations, SizeIs(1));
        EXPECT_EQ(rig.transport.openedConfigurations[0].interfaceNumber, 3);
        EXPECT_EQ(rig.transport.openedConfigurations[0].endpointIn, 0x83);
        EXPECT_EQ(rig.transport.openedConfigurations[0].endpointOut, 0x03);
        EXPECT_EQ(rig.transport.openedConfigurations[0].transferTimeout.count(), 250);
        EXPECT_EQ(rig.family.openCalls, 1);
        EXPECT_EQ(rig.script->readCalls, 1);

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_NE(snapshot.session, 0u);
        EXPECT_TRUE(snapshot.device.has_value());
        EXPECT_TRUE(snapshot.profile.has_value());
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 42);

        ASSERT_FALSE(rig.events.snapshots.empty());
        EXPECT_EQ(rig.events.snapshots.front().state, ConnectionState::connecting);
        EXPECT_EQ(rig.events.snapshots.back().state, ConnectionState::ready);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, true), 1u);

        const std::size_t progressCount = rig.events.progress.size();
        ASSERT_GE(progressCount, 2u);
        EXPECT_EQ(rig.events.progress.front().update.phase, ProgressPhase::connecting);
        bool sawLoading = false;
        for (const auto& update : rig.events.progress)
        {
            sawLoading = sawLoading || update.update.phase == ProgressPhase::loadingState;
        }
        EXPECT_TRUE(sawLoading);
    }


    TEST(ApplicationSessionTest, connectRejectsUnsupportedDevice)
    {
        TestRig rig;
        rig.device.productId = 0x0037;
        rig.service.connect(rig.device);
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::unsupportedDevice);
        EXPECT_EQ(rig.transport.openCalls, 0);
        EXPECT_EQ(rig.family.openCalls, 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 1u);
    }


    TEST(ApplicationSessionTest, connectTransportFailurePublishesStructuredError)
    {
        TestRig rig;
        rig.transport.onOpen = []
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::transport, "open failed"});
        };
        rig.service.connect(rig.device);
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::transport);
        EXPECT_THAT(snapshot.lastError->message, HasSubstr("open failed"));
        EXPECT_EQ(rig.family.openCalls, 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 1u);
    }


    TEST(ApplicationSessionTest, connectReadFailureClosesResourcesAndPublishesError)
    {
        TestRig rig;
        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            return Result<DeviceState>::failure(Error{ErrorKind::timeout, "read timed out"});
        };
        rig.service.connect(rig.device);
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::timeout);
        EXPECT_EQ(rig.script->closeCalls, 1);
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 1u);
    }


    TEST(ApplicationSessionTest, coalescesRapidChangesAndPreservesLatestValue)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{1}});
        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{2}});
        rig.service.submitControlChange(ControlChange{"amp.volume", IntegerValue{5}});

        EXPECT_EQ(rig.executor.pending(), 1u);
        const auto pendingSnapshot = rig.service.snapshot();
        ASSERT_THAT(pendingSnapshot.unappliedChanges, SizeIs(2));
        ASSERT_THAT(pendingValue(pendingSnapshot, "amp.gain"), NotNull());
        EXPECT_EQ(integerValue(*pendingValue(pendingSnapshot, "amp.gain")), 2);

        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 1);
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        EXPECT_THAT(rig.script->appliedBatches[0], SizeIs(2));
        EXPECT_EQ(rig.script->appliedBatches[0][0].key, "amp.gain");
        EXPECT_EQ(integerValue(rig.script->appliedBatches[0][0].value), 2);
        EXPECT_EQ(rig.script->appliedBatches[0][1].key, "amp.volume");
        EXPECT_EQ(integerValue(rig.script->appliedBatches[0][1].value), 5);

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 2);
        EXPECT_EQ(deviceValue(snapshot, "amp.volume"), 5);
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, true), 1u);
    }


    TEST(ApplicationSessionTest, editDuringInFlightApplySchedulesSerializedFollowUp)
    {
        TestRig rig;
        connectReady(rig);

        int applyAttempt = 0;
        rig.script->onApply = [&rig, &applyAttempt](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            ++applyAttempt;
            if (applyAttempt == 1)
            {
                rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{9}});
            }
            return Status::success();
        };

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{2}});
        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 2);
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(2));
        EXPECT_EQ(integerValue(rig.script->appliedBatches[0][0].value), 2);
        EXPECT_EQ(integerValue(rig.script->appliedBatches[1][0].value), 9);

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 9);
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
    }


    TEST(ApplicationSessionTest, applyFailureRetainsEditsAndRetrySucceeds)
    {
        TestRig rig;
        connectReady(rig);

        int attempt = 0;
        rig.script->onApply = [&attempt](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            ++attempt;
            if (attempt == 1)
            {
                return Status::failure(Error{ErrorKind::transport, "write failed"});
            }
            return Status::success();
        };

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.executor.runAll();

        auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::transport);
        EXPECT_THAT(snapshot.unappliedChanges, SizeIs(1));
        ASSERT_THAT(pendingValue(snapshot, "amp.gain"), NotNull());
        EXPECT_EQ(integerValue(*pendingValue(snapshot, "amp.gain")), 7);
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, false), 1u);

        rig.service.retryPendingChanges();
        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 2);
        snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 7);
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, true), 1u);
    }


    TEST(ApplicationSessionTest, reloadDiscardsPendingEditsAndReplacesState)
    {
        TestRig rig;
        connectReady(rig);
        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            return Result<DeviceState>::success(makeState(42));
        };

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.service.reload();
        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 0);
        EXPECT_EQ(rig.script->readCalls, 2);
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 42);
        EXPECT_EQ(countOperations(rig.events, OperationKind::reload, true), 1u);
    }


    TEST(ApplicationSessionTest, reloadFailurePreservesDeviceStateAndReportsError)
    {
        TestRig rig;
        connectReady(rig);
        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            return Result<DeviceState>::failure(Error{ErrorKind::timeout, "reload timed out"});
        };

        rig.service.reload();
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::timeout);
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::reload, false), 1u);
    }


    TEST(ApplicationSessionTest, disconnectCancelsQueuedApplyAndRetainsEdits)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.service.disconnect();
        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 0);
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::disconnected);
        EXPECT_THAT(snapshot.unappliedChanges, SizeIs(1));
        ASSERT_THAT(pendingValue(snapshot, "amp.gain"), NotNull());
        EXPECT_EQ(integerValue(*pendingValue(snapshot, "amp.gain")), 7);
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, false), 0u);
        EXPECT_EQ(countOperations(rig.events, OperationKind::disconnect, true), 1u);
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
    }


    TEST(ApplicationSessionTest, cancelPendingChangesClearsEditsAndReportsCancellation)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.service.cancelPendingChanges();
        rig.executor.runAll();

        EXPECT_EQ(rig.script->applyCalls, 0);
        const auto snapshot = rig.service.snapshot();
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, false), 1u);
        const auto itr = std::find_if(rig.events.operations.cbegin(), rig.events.operations.cend(), [](const auto& result)
                                      { return result.kind == OperationKind::apply; });
        ASSERT_TRUE(itr != rig.events.operations.cend());
        EXPECT_EQ(itr->status.error().kind, ErrorKind::cancelled);
    }


    TEST(ApplicationSessionTest, disconnectDuringReadCancelsProtocolAndSuppressesReady)
    {
        TestRig rig;
        bool cancellationObserved = false;
        rig.script->onRead = [&rig, &cancellationObserved](const CancellationToken& cancellation, const ProgressCallback&)
        {
            rig.service.disconnect();
            cancellationObserved = cancellation.isCancellationRequested();
            return Result<DeviceState>::failure(Error{ErrorKind::cancelled, "cancelled"});
        };

        rig.service.connect(rig.device);
        rig.executor.runAll();

        EXPECT_TRUE(cancellationObserved);
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::disconnected);
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, true), 0u);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 0u);
        EXPECT_EQ(countOperations(rig.events, OperationKind::disconnect, true), 1u);
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
        for (const auto& event : rig.events.snapshots)
        {
            EXPECT_NE(event.state, ConnectionState::ready);
        }
    }


    TEST(ApplicationSessionTest, staleApplyResultAfterDisconnectAndReconnectIsIgnored)
    {
        TestRig rig;
        connectReady(rig);
        const auto firstSession = rig.service.snapshot().session;

        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            return Result<DeviceState>::success(makeState(55));
        };
        bool reconnected = false;
        rig.script->onApply = [&rig, &reconnected](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            rig.service.disconnect();
            rig.service.connect(rig.device);
            reconnected = true;
            return Status::success();
        };

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.executor.runAll();

        EXPECT_TRUE(reconnected);
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_NE(snapshot.session, firstSession);
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 55);
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_EQ(countOperations(rig.events, OperationKind::apply, true), 0u);
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(2));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, true), 2u);
    }


    TEST(ApplicationSessionTest, connectWithoutDeviceDiscoversAndConnectsSupportedDevice)
    {
        TestRig rig;
        const DeviceInfo unsupported{"usb:1ed8:0037:0", "Unsupported", 0x1ed8, 0x0037};
        rig.transport.onDiscover = [&rig, &unsupported]()
        {
            return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{unsupported, rig.device});
        };

        rig.service.connect();

        EXPECT_EQ(rig.service.snapshot().state, ConnectionState::connecting);
        EXPECT_EQ(rig.transport.discoverCalls, 0);
        EXPECT_EQ(rig.executor.pending(), 1u);

        rig.executor.runAll();

        EXPECT_EQ(rig.transport.discoverCalls, 1);
        EXPECT_EQ(rig.transport.openCalls, 1);
        EXPECT_EQ(rig.family.openCalls, 1);
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        ASSERT_TRUE(snapshot.device.has_value());
        EXPECT_EQ(snapshot.device->id, rig.device.id);
        EXPECT_TRUE(snapshot.profile.has_value());
        EXPECT_EQ(deviceValue(snapshot, "amp.gain"), 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, true), 1u);
    }


    TEST(ApplicationSessionTest, connectWithoutDeviceReportsNoSupportedDevice)
    {
        TestRig rig;
        rig.transport.onDiscover = []()
        {
            return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{});
        };

        rig.service.connect();
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::unsupportedDevice);
        EXPECT_EQ(rig.transport.discoverCalls, 1);
        EXPECT_EQ(rig.transport.openCalls, 0);
        EXPECT_EQ(rig.family.openCalls, 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 1u);
    }


    TEST(ApplicationSessionTest, connectWithoutDeviceReportsDiscoveryFailure)
    {
        TestRig rig;
        rig.transport.onDiscover = []()
        {
            return Result<std::vector<DeviceInfo>>::failure(Error{ErrorKind::transport, "discovery failed"});
        };

        rig.service.connect();
        rig.executor.runAll();

        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::error);
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_EQ(snapshot.lastError->kind, ErrorKind::transport);
        EXPECT_THAT(snapshot.lastError->message, HasSubstr("discovery failed"));
        EXPECT_EQ(rig.transport.discoverCalls, 1);
        EXPECT_EQ(rig.transport.openCalls, 0);
        EXPECT_EQ(countOperations(rig.events, OperationKind::connect, false), 1u);
    }


    TEST(ApplicationSessionTest, setListenerReplacesEventTarget)
    {
        TestRig rig;
        RecordedEvents replacement;
        rig.service.setListener(replacement.listener());

        rig.service.connect(rig.device);
        rig.executor.runAll();

        EXPECT_TRUE(rig.events.snapshots.empty());
        EXPECT_TRUE(rig.events.progress.empty());
        EXPECT_TRUE(rig.events.operations.empty());
        EXPECT_FALSE(replacement.snapshots.empty());
        EXPECT_FALSE(replacement.progress.empty());
        EXPECT_EQ(countOperations(replacement, OperationKind::connect, true), 1u);
    }


    TEST(ApplicationSessionTest, manualReconnectCreatesFreshSession)
    {
        TestRig rig;
        connectReady(rig);
        const auto firstSession = rig.service.snapshot().session;

        rig.service.disconnect();
        rig.executor.runAll();
        EXPECT_EQ(rig.service.snapshot().state, ConnectionState::disconnected);

        rig.service.connect(rig.device);
        rig.executor.runAll();
        const auto snapshot = rig.service.snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_NE(snapshot.session, firstSession);
        EXPECT_EQ(rig.transport.openCalls, 2);
        EXPECT_THAT(rig.transport.connectionStates, SizeIs(2));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
        EXPECT_FALSE(snapshot.lastError.has_value());
    }
}

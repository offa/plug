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
        struct FakeConnectionState
        {
            bool open{true};
            int closeCalls{0};
        };


        class FakeConnection final : public TransportConnection
        {
        public:
            explicit FakeConnection(std::shared_ptr<FakeConnectionState> state)
                : state_(std::move(state))
            {
            }


            Result<std::size_t> write(std::span<const Byte>, const CancellationToken&) override
            {
                return Result<std::size_t>::failure(Error{ErrorKind::internal, "unused"});
            }


            Result<ByteBuffer> read(std::size_t, const CancellationToken&) override
            {
                return Result<ByteBuffer>::failure(Error{ErrorKind::internal, "unused"});
            }


            Status close() override
            {
                ++state_->closeCalls;
                state_->open = false;
                return Status::success();
            }


            bool isOpen() const noexcept override
            {
                return state_->open;
            }


        private:
            std::shared_ptr<FakeConnectionState> state_;
        };


        class FakeTransport final : public Transport
        {
        public:
            Result<std::vector<DeviceInfo>> discover(const CancellationToken&) override
            {
                ++discoverCalls;
                if (onDiscover)
                {
                    return onDiscover();
                }
                return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{});
            }


            Result<std::unique_ptr<TransportConnection>> open(const DeviceInfo&, const InterfaceConfig& configuration, const CancellationToken&) override
            {
                ++openCalls;
                openedConfigurations.push_back(configuration);
                if (onOpen)
                {
                    return onOpen();
                }

                auto state = std::make_shared<FakeConnectionState>();
                connectionStates.push_back(state);
                std::unique_ptr<TransportConnection> connection = std::make_unique<FakeConnection>(state);
                return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
            }


            std::function<Result<std::vector<DeviceInfo>>()> onDiscover;
            std::function<Result<std::unique_ptr<TransportConnection>>()> onOpen;
            int discoverCalls{0};
            int openCalls{0};
            std::vector<InterfaceConfig> openedConfigurations;
            std::vector<std::shared_ptr<FakeConnectionState>> connectionStates;
        };


        struct ProtocolScript
        {
            std::function<Result<DeviceState>(const CancellationToken&, const ProgressCallback&)> onRead;
            std::function<Status(std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)> onApply;
            std::function<Status()> onClose;
            DeviceState initialState;
            int readCalls{0};
            int applyCalls{0};
            int closeCalls{0};
            std::vector<std::vector<ControlChange>> appliedBatches;
        };


        class FakeProtocolSession final : public ProtocolSession
        {
        public:
            explicit FakeProtocolSession(std::shared_ptr<ProtocolScript> script)
                : script_(std::move(script))
            {
            }


            Result<DeviceState> readState(const CancellationToken& cancellation, const ProgressCallback& progress) override
            {
                ++script_->readCalls;
                if (progress)
                {
                    progress(ProgressUpdate{ProgressPhase::loadingState, "fake read"});
                }
                if (script_->onRead)
                {
                    return script_->onRead(cancellation, progress);
                }
                return Result<DeviceState>::success(script_->initialState);
            }


            Status applyChanges(std::span<const ControlChange> changes, const CancellationToken& cancellation, const ProgressCallback& progress) override
            {
                ++script_->applyCalls;
                if (progress)
                {
                    progress(ProgressUpdate{ProgressPhase::applying, "fake apply"});
                }
                script_->appliedBatches.emplace_back(changes.begin(), changes.end());
                if (script_->onApply)
                {
                    return script_->onApply(changes, cancellation, progress);
                }
                return Status::success();
            }


            Status close() override
            {
                ++script_->closeCalls;
                if (script_->onClose)
                {
                    return script_->onClose();
                }
                return Status::success();
            }


        private:
            std::shared_ptr<ProtocolScript> script_;
        };


        class FakeProtocolFamily final : public ProtocolFamily
        {
        public:
            FakeProtocolFamily(DeviceProfile profileValue, std::shared_ptr<ProtocolScript> scriptValue)
                : profile(std::move(profileValue)), script(std::move(scriptValue))
            {
            }


            std::optional<DeviceProfile> matchProfile(const DeviceInfo& device) const override
            {
                if (core::matches(profile, device.vendorId, device.productId))
                {
                    return profile;
                }
                return std::nullopt;
            }


            Result<std::unique_ptr<ProtocolSession>> openSession(const DeviceInfo&, const DeviceProfile&, TransportConnection&, const CancellationToken&, const ProgressCallback&) override
            {
                ++openCalls;
                std::unique_ptr<ProtocolSession> session = std::make_unique<FakeProtocolSession>(script);
                return Result<std::unique_ptr<ProtocolSession>>::success(std::move(session));
            }


            DeviceProfile profile;
            std::shared_ptr<ProtocolScript> script;
            int openCalls{0};
        };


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
                script->initialState = makeState(0);
            }


            ManualExecutor executor;
            FakeTransport transport;
            std::shared_ptr<ProtocolScript> script = std::make_shared<ProtocolScript>();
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
            ASSERT_THAT(rig.service.snapshot().state, Eq(ConnectionState::ready));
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
        EXPECT_THAT(executor.pending(), Eq(2));
        executor.runAll();
        EXPECT_THAT(order, ElementsAre(1, 2));
        EXPECT_THAT(executor.pending(), Eq(0));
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


    TEST(ApplicationSessionTest, connectLoadsStateAndDeliversProgressAndResults)
    {
        TestRig rig;
        rig.script->initialState = makeState(42);
        rig.service.connect(rig.device);

        EXPECT_THAT(rig.executor.pending(), Eq(1));
        EXPECT_THAT(rig.service.snapshot().state, Eq(ConnectionState::connecting));

        rig.executor.runAll();

        EXPECT_THAT(rig.transport.openCalls, Eq(1));
        ASSERT_THAT(rig.transport.openedConfigurations, SizeIs(1));
        EXPECT_THAT(rig.transport.openedConfigurations[0].interfaceNumber, Eq(3));
        EXPECT_THAT(rig.transport.openedConfigurations[0].endpointIn, Eq(0x83));
        EXPECT_THAT(rig.transport.openedConfigurations[0].endpointOut, Eq(0x03));
        EXPECT_THAT(rig.transport.openedConfigurations[0].transferTimeout.count(), Eq(250));
        EXPECT_THAT(rig.family.openCalls, Eq(1));
        EXPECT_THAT(rig.script->readCalls, Eq(1));

        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_NE(snapshot.session, 0u);
        EXPECT_TRUE(snapshot.device.has_value());
        EXPECT_TRUE(snapshot.profile.has_value());
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(42));

        ASSERT_FALSE(rig.events.snapshots.empty());
        EXPECT_THAT(rig.events.snapshots.front().state, Eq(ConnectionState::connecting));
        EXPECT_THAT(rig.events.snapshots.back().state, Eq(ConnectionState::ready));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, true), Eq(1));

        const std::size_t progressCount = rig.events.progress.size();
        ASSERT_GE(progressCount, 2u);
        EXPECT_THAT(rig.events.progress.front().update.phase, Eq(ProgressPhase::connecting));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::unsupportedDevice));
        EXPECT_THAT(rig.transport.openCalls, Eq(0));
        EXPECT_THAT(rig.family.openCalls, Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::transport));
        EXPECT_THAT(snapshot.lastError->message, HasSubstr("open failed"));
        EXPECT_THAT(rig.family.openCalls, Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(rig.script->closeCalls, Eq(1));
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(1));
    }


    TEST(ApplicationSessionTest, coalescesRapidChangesAndPreservesLatestValue)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{1}});
        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{2}});
        rig.service.submitControlChange(ControlChange{"amp.volume", IntegerValue{5}});

        EXPECT_THAT(rig.executor.pending(), Eq(1));
        const auto pendingSnapshot = rig.service.snapshot();
        ASSERT_THAT(pendingSnapshot.unappliedChanges, SizeIs(2));
        ASSERT_THAT(pendingValue(pendingSnapshot, "amp.gain"), NotNull());
        EXPECT_THAT(integerValue(*pendingValue(pendingSnapshot, "amp.gain")), Eq(2));

        rig.executor.runAll();

        EXPECT_THAT(rig.script->applyCalls, Eq(1));
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        EXPECT_THAT(rig.script->appliedBatches[0], SizeIs(2));
        EXPECT_THAT(rig.script->appliedBatches[0][0].key, StrEq("amp.gain"));
        EXPECT_THAT(integerValue(rig.script->appliedBatches[0][0].value), Eq(2));
        EXPECT_THAT(rig.script->appliedBatches[0][1].key, StrEq("amp.volume"));
        EXPECT_THAT(integerValue(rig.script->appliedBatches[0][1].value), Eq(5));

        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(2));
        EXPECT_THAT(deviceValue(snapshot, "amp.volume"), Eq(5));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, true), Eq(1));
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

        EXPECT_THAT(rig.script->applyCalls, Eq(2));
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(2));
        EXPECT_THAT(integerValue(rig.script->appliedBatches[0][0].value), Eq(2));
        EXPECT_THAT(integerValue(rig.script->appliedBatches[1][0].value), Eq(9));

        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(9));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::transport));
        EXPECT_THAT(snapshot.unappliedChanges, SizeIs(1));
        ASSERT_THAT(pendingValue(snapshot, "amp.gain"), NotNull());
        EXPECT_THAT(integerValue(*pendingValue(snapshot, "amp.gain")), Eq(7));
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, false), Eq(1));

        rig.service.retryPendingChanges();
        rig.executor.runAll();

        EXPECT_THAT(rig.script->applyCalls, Eq(2));
        snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(7));
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, true), Eq(1));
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

        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        EXPECT_THAT(rig.script->readCalls, Eq(2));
        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(42));
        EXPECT_THAT(countOperations(rig.events, OperationKind::reload, true), Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::reload, false), Eq(1));
    }


    TEST(ApplicationSessionTest, disconnectCancelsQueuedApplyAndRetainsEdits)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.service.disconnect();
        rig.executor.runAll();

        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(snapshot.unappliedChanges, SizeIs(1));
        ASSERT_THAT(pendingValue(snapshot, "amp.gain"), NotNull());
        EXPECT_THAT(integerValue(*pendingValue(snapshot, "amp.gain")), Eq(7));
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, false), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::disconnect, true), Eq(1));
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
    }


    TEST(ApplicationSessionTest, cancelPendingChangesClearsEditsAndReportsCancellation)
    {
        TestRig rig;
        connectReady(rig);

        rig.service.submitControlChange(ControlChange{"amp.gain", IntegerValue{7}});
        rig.service.cancelPendingChanges();
        rig.executor.runAll();

        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        const auto snapshot = rig.service.snapshot();
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, false), Eq(1));
        const auto itr = std::find_if(rig.events.operations.cbegin(), rig.events.operations.cend(), [](const auto& result)
                                      { return result.kind == OperationKind::apply; });
        ASSERT_TRUE(itr != rig.events.operations.cend());
        EXPECT_THAT(itr->status.error().kind, Eq(ErrorKind::cancelled));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::disconnected));
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, true), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::disconnect, true), Eq(1));
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_NE(snapshot.session, firstSession);
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(55));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        EXPECT_FALSE(snapshot.lastError.has_value());
        EXPECT_THAT(countOperations(rig.events, OperationKind::apply, true), Eq(0));
        ASSERT_THAT(rig.transport.connectionStates, SizeIs(2));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, true), Eq(2));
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

        EXPECT_THAT(rig.service.snapshot().state, Eq(ConnectionState::connecting));
        EXPECT_THAT(rig.transport.discoverCalls, Eq(0));
        EXPECT_THAT(rig.executor.pending(), Eq(1));

        rig.executor.runAll();

        EXPECT_THAT(rig.transport.discoverCalls, Eq(1));
        EXPECT_THAT(rig.transport.openCalls, Eq(1));
        EXPECT_THAT(rig.family.openCalls, Eq(1));
        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        ASSERT_TRUE(snapshot.device.has_value());
        EXPECT_THAT(snapshot.device->id, StrEq(rig.device.id));
        EXPECT_TRUE(snapshot.profile.has_value());
        EXPECT_THAT(deviceValue(snapshot, "amp.gain"), Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, true), Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::unsupportedDevice));
        EXPECT_THAT(rig.transport.discoverCalls, Eq(1));
        EXPECT_THAT(rig.transport.openCalls, Eq(0));
        EXPECT_THAT(rig.family.openCalls, Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(1));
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
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::error));
        ASSERT_TRUE(snapshot.lastError.has_value());
        EXPECT_THAT(snapshot.lastError->kind, Eq(ErrorKind::transport));
        EXPECT_THAT(snapshot.lastError->message, HasSubstr("discovery failed"));
        EXPECT_THAT(rig.transport.discoverCalls, Eq(1));
        EXPECT_THAT(rig.transport.openCalls, Eq(0));
        EXPECT_THAT(countOperations(rig.events, OperationKind::connect, false), Eq(1));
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
        EXPECT_THAT(countOperations(replacement, OperationKind::connect, true), Eq(1));
    }


    TEST(ApplicationSessionTest, manualReconnectCreatesFreshSession)
    {
        TestRig rig;
        connectReady(rig);
        const auto firstSession = rig.service.snapshot().session;

        rig.service.disconnect();
        rig.executor.runAll();
        EXPECT_THAT(rig.service.snapshot().state, Eq(ConnectionState::disconnected));

        rig.service.connect(rig.device);
        rig.executor.runAll();
        const auto snapshot = rig.service.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_NE(snapshot.session, firstSession);
        EXPECT_THAT(rig.transport.openCalls, Eq(2));
        EXPECT_THAT(rig.transport.connectionStates, SizeIs(2));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
        EXPECT_FALSE(snapshot.lastError.has_value());
    }
}

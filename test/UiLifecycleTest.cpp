/*
 * PLUG - software to operate Fender Mustang amplifier
 *        Linux replacement for Fender FUSE software
 *
 * Copyright (C) 2017-2026  offa
 * Copyright (C) 2010-2016  piorekf <piorek@piorekf.org>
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
#include "ui/amplifier.h"
#include "ui/effect.h"
#include "ui/mainwindow.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDial>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QString>
#include <QVariant>
#include <QWidget>
#include <gmock/gmock.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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


            Result<std::unique_ptr<TransportConnection>> open(const DeviceInfo&, const InterfaceConfig&, const CancellationToken&) override
            {
                ++openCalls;
                auto state = std::make_shared<FakeConnectionState>();
                connectionStates.push_back(state);
                std::unique_ptr<TransportConnection> connection = std::make_unique<FakeConnection>(state);
                return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
            }


            std::function<Result<std::vector<DeviceInfo>>()> onDiscover;
            int discoverCalls{0};
            int openCalls{0};
            std::vector<std::shared_ptr<FakeConnectionState>> connectionStates;
        };


        struct ProtocolScript
        {
            std::function<Result<DeviceState>(const CancellationToken&, const ProgressCallback&)> onRead;
            std::function<Status(std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)> onApply;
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
                if (script_->onRead)
                {
                    return script_->onRead(cancellation, progress);
                }
                return Result<DeviceState>::success(script_->initialState);
            }


            Status applyChanges(std::span<const ControlChange> changes, const CancellationToken& cancellation, const ProgressCallback& progress) override
            {
                ++script_->applyCalls;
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


            std::optional<DeviceProfile> matchProfile(const DeviceInfo& deviceInfo) const override
            {
                if (core::matches(profile, deviceInfo.vendorId, deviceInfo.productId))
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


        DeviceProfile makeProfile()
        {
            DeviceProfile profile;
            profile.id = ProfileId{"mustang", "test.v1"};
            profile.displayName = "Mustang I/II (V1)";
            profile.matches.push_back(DeviceMatch{0x1ed8, 0x0005});
            profile.presetLimit = std::size_t{24};
            profile.sections = {
                {"preset", "Preset"},
                {"amp", "Amplifier"},
                {"effect.0", "Effect 1"},
                {"effect.1", "Effect 2"},
                {"effect.2", "Effect 3"},
                {"effect.3", "Effect 4"},
            };
            profile.slotDescriptors = {
                {"0", "Effect 1 (pre-amp)"},
                {"1", "Effect 2 (pre-amp)"},
                {"2", "Effect 3 (pre-amp)"},
                {"3", "Effect 4 (pre-amp)"},
            };
            profile.controls = {
                ControlDescriptor{"amp.model", "amp", "Amp model", ValueType::choice, std::nullopt, ChoiceCatalogKey{"amps"}},
                ControlDescriptor{"amp.gain", "amp", "Gain", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.volume", "amp", "Volume", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.treble", "amp", "Treble", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.middle", "amp", "Middle", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.bass", "amp", "Bass", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.cabinet", "amp", "Cabinet", ValueType::choice, std::nullopt, ChoiceCatalogKey{"cabinets"}},
                ControlDescriptor{"amp.noiseGate", "amp", "Noise gate", ValueType::integer, NumericRange{0, 5, 1}, std::nullopt, {"Off", "Low", "Mid", "High", "Super", "Custom"}},
                ControlDescriptor{"amp.masterVolume", "amp", "Master volume", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.gain2", "amp", "Gain 2", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.presence", "amp", "Presence", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.threshold", "amp", "Threshold", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.depth", "amp", "Depth", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.bias", "amp", "Bias", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
                ControlDescriptor{"amp.sag", "amp", "Sag", ValueType::integer, NumericRange{0, 2, 1}, std::nullopt},
                ControlDescriptor{"amp.brightness", "amp", "Brightness", ValueType::boolean, std::nullopt, std::nullopt},
                ControlDescriptor{"amp.usbGain", "amp", "USB gain", ValueType::integer, NumericRange{0, 255, 1}, std::nullopt},
            };
            profile.choiceCatalogs = {
                {"amps",
                 "Amplifiers",
                 {
                     {"fender_57_deluxe", "Fender '57 Deluxe", "", {}},
                     {"fender_59_bassman",
                      "Fender '59 Bassman",
                      "",
                      {{"amp.cabinet", "", std::nullopt, ChoiceValue{"cab57dlx"}, true},
                       {"amp.noiseGate", "", std::nullopt, IntegerValue{2}, true}}},
                 }},
                {"effects",
                 "Effects",
                 {
                     {"empty", "Empty", "", {}},
                     {"overdrive",
                      "Overdrive",
                      "gain",
                      {{"knob1", "&Level", NumericRange{0, 255, 1}, IntegerValue{11}, true},
                       {"knob2", "&Gain", NumericRange{0, 255, 1}, IntegerValue{12}, true},
                       {"knob3", "L&ow", NumericRange{0, 255, 1}, IntegerValue{13}, true},
                       {"knob4", "&Medium", NumericRange{0, 255, 1}, IntegerValue{14}, true},
                       {"knob5", "&High", NumericRange{0, 255, 1}, IntegerValue{15}, true},
                       {"knob6", "", NumericRange{0, 255, 1}, IntegerValue{0}, false}}},
                     {"compressor",
                      "Compressor",
                      "gain",
                      {{"knob1", "&Level", NumericRange{0, 255, 1}, IntegerValue{21}, true},
                       {"knob2", "&Threshold", NumericRange{0, 255, 1}, IntegerValue{22}, true},
                       {"knob3", "&Ratio", NumericRange{0, 255, 1}, IntegerValue{23}, true},
                       {"knob4", "Atta&ck", NumericRange{0, 255, 1}, IntegerValue{24}, true},
                       {"knob5", "&Release", NumericRange{0, 255, 1}, IntegerValue{25}, true},
                       {"knob6", "", NumericRange{0, 255, 1}, IntegerValue{0}, false}}},
                     {"sine_chorus",
                      "Sine Chorus",
                      "modulation",
                      {{"knob1", "&Level", NumericRange{0, 255, 1}, IntegerValue{0}, true},
                       {"knob2", "&Rate", NumericRange{0, 255, 1}, IntegerValue{0}, true},
                       {"knob3", "&Depth", NumericRange{0, 255, 1}, IntegerValue{0}, true},
                       {"knob4", "A&vr Delay", NumericRange{0, 255, 1}, IntegerValue{0}, true},
                       {"knob5", "LR &Phase", NumericRange{0, 255, 1}, IntegerValue{0}, true},
                       {"knob6", "", NumericRange{0, 255, 1}, IntegerValue{0}, false}}},
                 }},
                {"cabinets", "Cabinets", {{"off", "Off"}, {"cab57dlx", "57 Deluxe"}}},
            };
            return profile;
        }


        DeviceState makeInitialState()
        {
            DeviceState state;
            state.sections = {
                SectionState{
                    "preset",
                    "Preset",
                    {
                        ControlState{"preset.name", TextValue{"Test Preset"}},
                    }},
                SectionState{
                    "amp",
                    "Amplifier",
                    {
                        ControlState{"amp.model", ChoiceValue{"fender_59_bassman"}},
                        ControlState{"amp.gain", IntegerValue{42}},
                        ControlState{"amp.volume", IntegerValue{17}},
                        ControlState{"amp.treble", IntegerValue{5}},
                        ControlState{"amp.middle", IntegerValue{6}},
                        ControlState{"amp.bass", IntegerValue{7}},
                        ControlState{"amp.cabinet", ChoiceValue{"cab57dlx"}},
                        ControlState{"amp.noiseGate", IntegerValue{2}},
                        ControlState{"amp.masterVolume", IntegerValue{133}},
                        ControlState{"amp.gain2", IntegerValue{44}},
                        ControlState{"amp.presence", IntegerValue{45}},
                        ControlState{"amp.threshold", IntegerValue{46}},
                        ControlState{"amp.depth", IntegerValue{47}},
                        ControlState{"amp.bias", IntegerValue{48}},
                        ControlState{"amp.sag", IntegerValue{1}},
                        ControlState{"amp.brightness", BooleanValue{true}},
                        ControlState{"amp.usbGain", IntegerValue{9}},
                    }},
                SectionState{
                    "effect.0",
                    "Effect 1",
                    {
                        ControlState{"effect.0.slot", ChoiceValue{"0"}},
                        ControlState{"effect.0.enabled", BooleanValue{true}},
                        ControlState{"effect.0.model", ChoiceValue{"overdrive"}},
                        ControlState{"effect.0.knob1", IntegerValue{11}},
                        ControlState{"effect.0.knob2", IntegerValue{12}},
                        ControlState{"effect.0.knob3", IntegerValue{13}},
                        ControlState{"effect.0.knob4", IntegerValue{14}},
                        ControlState{"effect.0.knob5", IntegerValue{15}},
                        ControlState{"effect.0.knob6", IntegerValue{16}},
                    }},
                SectionState{
                    "effect.1",
                    "Effect 2",
                    {
                        ControlState{"effect.1.slot", ChoiceValue{"2"}},
                        ControlState{"effect.1.enabled", BooleanValue{true}},
                        ControlState{"effect.1.model", ChoiceValue{"compressor"}},
                        ControlState{"effect.1.knob1", IntegerValue{21}},
                        ControlState{"effect.1.knob2", IntegerValue{22}},
                        ControlState{"effect.1.knob3", IntegerValue{23}},
                        ControlState{"effect.1.knob4", IntegerValue{24}},
                        ControlState{"effect.1.knob5", IntegerValue{25}},
                        ControlState{"effect.1.knob6", IntegerValue{26}},
                    }},
                SectionState{
                    "effect.2",
                    "Effect 3",
                    {
                        ControlState{"effect.2.slot", ChoiceValue{"1"}},
                        ControlState{"effect.2.enabled", BooleanValue{true}},
                        ControlState{"effect.2.model", ChoiceValue{"empty"}},
                        ControlState{"effect.2.knob1", IntegerValue{0}},
                        ControlState{"effect.2.knob2", IntegerValue{0}},
                        ControlState{"effect.2.knob3", IntegerValue{0}},
                        ControlState{"effect.2.knob4", IntegerValue{0}},
                        ControlState{"effect.2.knob5", IntegerValue{0}},
                        ControlState{"effect.2.knob6", IntegerValue{0}},
                    }},
                SectionState{
                    "effect.3",
                    "Effect 4",
                    {
                        ControlState{"effect.3.slot", ChoiceValue{"3"}},
                        ControlState{"effect.3.enabled", BooleanValue{true}},
                        ControlState{"effect.3.model", ChoiceValue{"empty"}},
                        ControlState{"effect.3.knob1", IntegerValue{0}},
                        ControlState{"effect.3.knob2", IntegerValue{0}},
                        ControlState{"effect.3.knob3", IntegerValue{0}},
                        ControlState{"effect.3.knob4", IntegerValue{0}},
                        ControlState{"effect.3.knob5", IntegerValue{0}},
                        ControlState{"effect.3.knob6", IntegerValue{0}},
                    }},
            };
            return state;
        }


        struct UiRig
        {
            UiRig()
                : family(profile, script)
            {
                script->initialState = makeInitialState();
                session = std::make_unique<ApplicationSession>(executor, transport, std::vector<ProtocolFamily*>{&family});
                window = std::make_unique<MainWindow>(*session);
            }


            ~UiRig()
            {
                window.reset();
                session.reset();
            }


            QAction* connectAction() const
            {
                return window->findChild<QAction*>("actionConnect");
            }


            QAction* disconnectAction() const
            {
                return window->findChild<QAction*>("actionDisconnect");
            }


            QAction* retryAction() const
            {
                return window->findChild<QAction*>("actionRetry");
            }


            QAction* reloadAction() const
            {
                return window->findChild<QAction*>("actionReload");
            }


            QStatusBar* statusBar() const
            {
                return window->findChild<QStatusBar*>("statusBar");
            }


            Amplifier* amplifier() const
            {
                return window->findChild<Amplifier*>();
            }


            QPushButton* ampSetButton() const
            {
                auto* amp = amplifier();
                return amp == nullptr ? nullptr : amp->findChild<QPushButton*>("setButton");
            }


            bool ampSetEnabled() const
            {
                auto* amp = amplifier();
                if (amp == nullptr)
                {
                    return false;
                }
                auto* setButton = amp->findChild<QPushButton*>("setButton");
                return setButton != nullptr && setButton->isEnabled();
            }


            QWidget* ampCentralWidget() const
            {
                auto* amp = amplifier();
                return amp == nullptr ? nullptr : amp->findChild<QWidget*>("centralwidget");
            }


            QSpinBox* ampGainSpinBox() const
            {
                auto* central = ampCentralWidget();
                return central == nullptr ? nullptr : central->findChild<QSpinBox*>("spinBox");
            }


            QSpinBox* ampVolumeSpinBox() const
            {
                auto* central = ampCentralWidget();
                return central == nullptr ? nullptr : central->findChild<QSpinBox*>("spinBox_2");
            }


            QLabel* pendingIndicator() const
            {
                return window == nullptr ? nullptr : window->findChild<QLabel*>("pendingIndicator");
            }


            QLabel* diagnosticsIndicator() const
            {
                return window == nullptr ? nullptr : window->findChild<QLabel*>("diagnosticsIndicator");
            }


            void connectReady()
            {
                transport.onDiscover = [this]()
                {
                    return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{device});
                };
                connectAction()->trigger();
                QCoreApplication::processEvents();
                executor.runAll();
                QCoreApplication::processEvents();
                ASSERT_THAT(session->snapshot().state, Eq(ConnectionState::ready));
            }


            ManualExecutor executor;
            FakeTransport transport;
            DeviceProfile profile = makeProfile();
            std::shared_ptr<ProtocolScript> script = std::make_shared<ProtocolScript>();
            FakeProtocolFamily family;
            std::unique_ptr<ApplicationSession> session;
            std::unique_ptr<MainWindow> window;
            DeviceInfo device{"usb:1ed8:0005:0", "Test Device", 0x1ed8, 0x0005};
        };


        const ControlChange* findChange(const std::vector<ControlChange>& changes, std::string_view key)
        {
            const auto itr = std::find_if(changes.cbegin(), changes.cend(), [key](const auto& change)
                                          { return std::string_view{change.key} == key; });
            return itr == changes.cend() ? nullptr : &*itr;
        }
    }


    TEST(UiLifecycleTest, startsDisconnectedWithoutAutomaticConnection)
    {
        UiRig rig;

        ASSERT_THAT(rig.connectAction(), NotNull());
        ASSERT_THAT(rig.disconnectAction(), NotNull());
        ASSERT_THAT(rig.statusBar(), NotNull());
        ASSERT_THAT(rig.ampSetButton(), NotNull());

        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Disconnected"));
        EXPECT_THAT(rig.window->windowTitle().toStdString(), StrEq("PLUG"));
        EXPECT_THAT(rig.window->accessibleName().toStdString(), StrEq("Main window: NONE"));
        EXPECT_THAT(rig.transport.discoverCalls, Eq(0));
        EXPECT_THAT(rig.transport.openCalls, Eq(0));
        EXPECT_THAT(rig.executor.pending(), Eq(0));
        EXPECT_FALSE(rig.ampSetEnabled());

        for (const auto* actionName : {"actionSave_to_amplifier",
                                       "action_Load_from_amplifier",
                                       "actionSave_effects",
                                       "action_Library_view",
                                       "action_Update_firmware",
                                       "actionL_oad_from_file",
                                       "actionS_ave_to_file",
                                       "action_Check_for_Updates",
                                       "action_Options",
                                       "action_Default_effects",
                                       "action_Quick_presets"})
        {
            EXPECT_THAT(rig.window->findChild<QAction*>(actionName), IsNull());
        }
    }


    TEST(UiLifecycleTest, manualConnectPresentsLifecycleAndLoadsInitialState)
    {
        UiRig rig;
        const int initialWindowWidth = rig.window->width();
        const DeviceInfo unsupported{"usb:1ed8:0037:0", "Unsupported", 0x1ed8, 0x0037};
        rig.transport.onDiscover = [&rig, unsupported]()
        {
            return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{unsupported, rig.device});
        };

        auto* const connectAction = rig.connectAction();
        auto* const disconnectAction = rig.disconnectAction();
        auto* const statusBar = rig.statusBar();
        auto* const ampSetButton = rig.ampSetButton();
        ASSERT_THAT(connectAction, NotNull());
        ASSERT_THAT(disconnectAction, NotNull());
        ASSERT_THAT(statusBar, NotNull());
        ASSERT_THAT(ampSetButton, NotNull());

        QString loadingMessage;
        bool connectEnabledDuringLoading = true;
        bool disconnectEnabledDuringLoading = false;
        bool editingEnabledDuringLoading = true;
        rig.script->onRead = [&loadingMessage, &connectEnabledDuringLoading, &disconnectEnabledDuringLoading, &editingEnabledDuringLoading, connectAction, disconnectAction, statusBar, ampSetButton](const CancellationToken&, const ProgressCallback&)
        {
            QCoreApplication::processEvents();
            if (statusBar != nullptr)
            {
                loadingMessage = statusBar->currentMessage();
            }
            if (connectAction != nullptr)
            {
                connectEnabledDuringLoading = connectAction->isEnabled();
            }
            if (disconnectAction != nullptr)
            {
                disconnectEnabledDuringLoading = disconnectAction->isEnabled();
            }
            if (ampSetButton != nullptr)
            {
                editingEnabledDuringLoading = ampSetButton->isEnabled();
            }
            return Result<DeviceState>::success(makeInitialState());
        };

        connectAction->trigger();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::connecting));
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connecting..."));
        EXPECT_FALSE(rig.ampSetEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(loadingMessage.toStdString(), StrEq("Loading device state..."));
        EXPECT_FALSE(connectEnabledDuringLoading);
        EXPECT_TRUE(disconnectEnabledDuringLoading);
        EXPECT_FALSE(editingEnabledDuringLoading);

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_TRUE(rig.ampSetEnabled());
        EXPECT_THAT(rig.transport.discoverCalls, Eq(1));
        EXPECT_THAT(rig.transport.openCalls, Eq(1));
        EXPECT_THAT(rig.window->windowTitle().toStdString(), StrEq("PLUG - Mustang I/II (V1): Test Preset"));
        EXPECT_THAT(rig.window->accessibleName().toStdString(), StrEq("Main window: Test Preset"));

        auto* profileScrollArea = rig.window->findChild<QWidget*>("profileScrollArea");
        auto* profileView = rig.window->findChild<QWidget*>("profileView");
        ASSERT_THAT(profileScrollArea, NotNull());
        ASSERT_THAT(profileView, NotNull());
        EXPECT_TRUE(profileScrollArea->isHidden());
        EXPECT_TRUE(profileView->isHidden());
        EXPECT_LT(rig.window->minimumSizeHint().height(), 500);
        EXPECT_GE(rig.window->width(), rig.window->minimumSizeHint().width());
        EXPECT_THAT(rig.window->width(), Eq(initialWindowWidth));
        for (const auto* buttonName : {"EffectButton1", "EffectButton2", "EffectButton3", "EffectButton4"})
        {
            auto* button = rig.window->findChild<QPushButton*>(buttonName);
            ASSERT_THAT(button, NotNull());
            EXPECT_GE(button->minimumWidth(), button->sizeHint().width());
        }

        auto* amp = rig.amplifier();
        ASSERT_THAT(amp, NotNull());
        amp_settings ampSettings{};
        amp->get_settings(&ampSettings);
        EXPECT_THAT(ampSettings.amp_num, Eq(amps::FENDER_59_BASSMAN));
        EXPECT_THAT(static_cast<int>(ampSettings.gain), Eq(42));
        EXPECT_THAT(static_cast<int>(ampSettings.volume), Eq(17));
        EXPECT_THAT(ampSettings.cabinet, Eq(cabinets::cab57DLX));
        EXPECT_THAT(static_cast<int>(ampSettings.master_vol), Eq(133));
        EXPECT_TRUE(ampSettings.brightness);
        EXPECT_THAT(static_cast<int>(ampSettings.usb_gain), Eq(9));

        std::map<int, fx_pedal_settings> effectsBySlot;
        for (auto* effect : rig.window->findChildren<Effect*>())
        {
            const auto settings = effect->getSettings();
            effectsBySlot.emplace(settings.slot.id(), settings);

            auto* setButton = effect->findChild<QPushButton*>("setButton");
            ASSERT_THAT(setButton, NotNull());
            EXPECT_TRUE(setButton->isEnabled());
        }

        ASSERT_THAT(effectsBySlot.count(0), Eq(1u));
        EXPECT_THAT(effectsBySlot.at(0).effect_num, Eq(effects::OVERDRIVE));
        EXPECT_THAT(static_cast<int>(effectsBySlot.at(0).knob1), Eq(11));
        EXPECT_THAT(static_cast<int>(effectsBySlot.at(0).knob6), Eq(16));
        ASSERT_THAT(effectsBySlot.count(2), Eq(1u));
        EXPECT_THAT(effectsBySlot.at(2).effect_num, Eq(effects::COMPRESSOR));
        EXPECT_THAT(static_cast<int>(effectsBySlot.at(2).knob1), Eq(21));
        ASSERT_THAT(effectsBySlot.count(1), Eq(1u));
        EXPECT_THAT(effectsBySlot.at(1).effect_num, Eq(effects::EMPTY));
    }


    TEST(UiLifecycleTest, connectionErrorIsPresentedAndAllowsRetry)
    {
        UiRig rig;
        rig.transport.onDiscover = []()
        {
            return Result<std::vector<DeviceInfo>>::failure(Error{ErrorKind::transport, "discovery failed"});
        };

        ASSERT_THAT(rig.connectAction(), NotNull());
        ASSERT_THAT(rig.disconnectAction(), NotNull());
        ASSERT_THAT(rig.statusBar(), NotNull());
        ASSERT_THAT(rig.ampSetButton(), NotNull());

        rig.connectAction()->trigger();
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::error));
        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_FALSE(rig.ampSetEnabled());
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Transport error: discovery failed"));
    }


    TEST(UiLifecycleTest, manualDisconnectPresentsLifecycleAndClosesConnection)
    {
        UiRig rig;
        rig.connectReady();

        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(0));
        ASSERT_THAT(rig.disconnectAction(), NotNull());
        ASSERT_THAT(rig.statusBar(), NotNull());
        ASSERT_THAT(rig.ampSetButton(), NotNull());

        rig.disconnectAction()->trigger();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::disconnecting));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Disconnecting..."));
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_FALSE(rig.ampSetEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Disconnected"));
        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_THAT(rig.window->windowTitle().toStdString(), StrEq("PLUG"));
        EXPECT_THAT(rig.transport.connectionStates[0]->closeCalls, Eq(1));
    }


    TEST(UiLifecycleTest, controlEditsAreSubmittedThroughApplicationSession)
    {
        UiRig rig;
        rig.connectReady();

        auto* amp = rig.amplifier();
        ASSERT_THAT(amp, NotNull());
        amp_settings ampSettings{};
        amp->get_settings(&ampSettings);
        ampSettings.amp_num = amps::FENDER_57_DELUXE;
        ampSettings.cabinet = cabinets::cab57DLX;
        ampSettings.gain = 77;

        rig.window->set_amplifier(ampSettings);

        auto pending = rig.session->snapshot().unappliedChanges;
        const auto* gainChange = findChange(pending, "amp.gain");
        ASSERT_THAT(gainChange, NotNull());
        const auto* gainValue = std::get_if<IntegerValue>(&gainChange->value);
        ASSERT_THAT(gainValue, NotNull());
        EXPECT_THAT(gainValue->value, Eq(77));

        const auto* modelChange = findChange(pending, "amp.model");
        ASSERT_THAT(modelChange, NotNull());
        const auto* modelValue = std::get_if<ChoiceValue>(&modelChange->value);
        ASSERT_THAT(modelValue, NotNull());
        EXPECT_THAT(modelValue->choice, StrEq("fender_57_deluxe"));

        const fx_pedal_settings effect{FxSlot{0}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 6, true};
        rig.window->set_effect(effect);

        pending = rig.session->snapshot().unappliedChanges;
        const auto* effectChange = findChange(pending, "effect.0.model");
        ASSERT_THAT(effectChange, NotNull());
        const auto* effectValue = std::get_if<ChoiceValue>(&effectChange->value);
        ASSERT_THAT(effectValue, NotNull());
        EXPECT_THAT(effectValue->choice, StrEq("overdrive"));

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(1));
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        const auto& applied = rig.script->appliedBatches[0];
        const auto* appliedGain = findChange(applied, "amp.gain");
        ASSERT_THAT(appliedGain, NotNull());
        const auto* appliedGainValue = std::get_if<IntegerValue>(&appliedGain->value);
        ASSERT_THAT(appliedGainValue, NotNull());
        EXPECT_THAT(appliedGainValue->value, Eq(77));
        const auto* appliedEffectModel = findChange(applied, "effect.0.model");
        ASSERT_THAT(appliedEffectModel, NotNull());
        const auto* appliedEffectValue = std::get_if<ChoiceValue>(&appliedEffectModel->value);
        ASSERT_THAT(appliedEffectValue, NotNull());
        EXPECT_THAT(appliedEffectValue->choice, StrEq("overdrive"));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
    }


    TEST(UiLifecycleTest, immediateEditsCoalescePreserveOrderingAndShowPendingState)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* volumeSpinBox = rig.ampVolumeSpinBox();
        auto* indicator = rig.pendingIndicator();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(volumeSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());

        QString statusDuringApply;
        QString indicatorDuringApply;
        rig.script->onApply = [&rig, &statusDuringApply, &indicatorDuringApply](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback& progress)
        {
            progress(ProgressUpdate{ProgressPhase::applying, "Syncing gain"});
            QCoreApplication::processEvents();
            statusDuringApply = rig.statusBar()->currentMessage();
            if (auto* pending = rig.pendingIndicator(); pending != nullptr)
            {
                indicatorDuringApply = pending->text();
            }
            return Status::success();
        };

        gainSpinBox->setValue(10);
        volumeSpinBox->setValue(20);
        gainSpinBox->setValue(30);
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        EXPECT_THAT(rig.executor.pending(), Eq(1));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 2"));

        const auto pending = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(pending, SizeIs(2));
        EXPECT_THAT(pending[0].key, StrEq("amp.gain"));
        EXPECT_THAT(pending[1].key, StrEq("amp.volume"));
        const auto* pendingGain = std::get_if<IntegerValue>(&pending[0].value);
        const auto* pendingVolume = std::get_if<IntegerValue>(&pending[1].value);
        ASSERT_THAT(pendingGain, NotNull());
        ASSERT_THAT(pendingVolume, NotNull());
        EXPECT_THAT(pendingGain->value, Eq(30));
        EXPECT_THAT(pendingVolume->value, Eq(20));

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(1));
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        const auto& applied = rig.script->appliedBatches[0];
        ASSERT_THAT(applied, SizeIs(2));
        EXPECT_THAT(applied[0].key, StrEq("amp.gain"));
        EXPECT_THAT(applied[1].key, StrEq("amp.volume"));
        const auto* appliedGain = std::get_if<IntegerValue>(&applied[0].value);
        const auto* appliedVolume = std::get_if<IntegerValue>(&applied[1].value);
        ASSERT_THAT(appliedGain, NotNull());
        ASSERT_THAT(appliedVolume, NotNull());
        EXPECT_THAT(appliedGain->value, Eq(30));
        EXPECT_THAT(appliedVolume->value, Eq(20));

        EXPECT_THAT(statusDuringApply.toStdString(), StrEq("Syncing gain"));
        EXPECT_THAT(indicatorDuringApply.toStdString(), StrEq("Pending changes: 2"));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.session->snapshot().unappliedChanges, IsEmpty());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
    }


    TEST(UiLifecycleTest, applyFailureShowsClassifiedErrorAndRetainsPendingState)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* indicator = rig.pendingIndicator();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());

        rig.script->onApply = [](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            return Status::failure(Error{ErrorKind::timeout, "apply timed out"});
        };

        gainSpinBox->setValue(99);
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::error));
        ASSERT_TRUE(rig.session->snapshot().lastError.has_value());
        EXPECT_THAT(rig.session->snapshot().lastError->kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Timeout: apply timed out"));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 1"));
        const auto pending = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(pending, SizeIs(1));
        EXPECT_THAT(pending[0].key, StrEq("amp.gain"));
        const auto* pendingGain = std::get_if<IntegerValue>(&pending[0].value);
        ASSERT_THAT(pendingGain, NotNull());
        EXPECT_THAT(pendingGain->value, Eq(99));
    }


    TEST(UiLifecycleTest, immediateEffectEditSubmitsThroughSession)
    {
        UiRig rig;
        rig.connectReady();

        auto* effect = rig.window->findChild<Effect*>("Effect0");
        auto* indicator = rig.pendingIndicator();
        ASSERT_THAT(effect, NotNull());
        ASSERT_THAT(indicator, NotNull());
        auto* knob = effect->findChild<QDial*>("dial");
        ASSERT_THAT(knob, NotNull());

        knob->setValue(55);
        QCoreApplication::processEvents();

        const auto pending = rig.session->snapshot().unappliedChanges;
        const auto* knobChange = findChange(pending, "effect.0.knob1");
        ASSERT_THAT(knobChange, NotNull());
        const auto* knobValue = std::get_if<IntegerValue>(&knobChange->value);
        ASSERT_THAT(knobValue, NotNull());
        EXPECT_THAT(knobValue->value, Eq(55));
        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 9"));

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(1));
        const auto snapshot = rig.session->snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        ASSERT_TRUE(snapshot.deviceState.has_value());
        const auto* appliedKnob = core::findControl(*snapshot.deviceState, "effect.0.knob1");
        ASSERT_THAT(appliedKnob, NotNull());
        const auto* appliedValue = std::get_if<IntegerValue>(&appliedKnob->value);
        ASSERT_THAT(appliedValue, NotNull());
        EXPECT_THAT(appliedValue->value, Eq(55));
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
    }


    TEST(UiLifecycleTest, applyFailureRetainsEditsAndRetryActionRecovers)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* indicator = rig.pendingIndicator();
        auto* retryAction = rig.retryAction();
        auto* reloadAction = rig.reloadAction();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());
        ASSERT_THAT(retryAction, NotNull());
        ASSERT_THAT(reloadAction, NotNull());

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

        gainSpinBox->setValue(88);
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::error));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Transport error: write failed"));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 1"));
        EXPECT_TRUE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_FALSE(rig.ampSetEnabled());

        retryAction->trigger();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(2));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_TRUE(rig.ampSetEnabled());
        EXPECT_THAT(gainSpinBox->value(), Eq(88));
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
    }


    TEST(UiLifecycleTest, reloadActionDiscardsPendingAndLoadsDeviceState)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* indicator = rig.pendingIndicator();
        auto* retryAction = rig.retryAction();
        auto* reloadAction = rig.reloadAction();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());
        ASSERT_THAT(retryAction, NotNull());
        ASSERT_THAT(reloadAction, NotNull());
        EXPECT_TRUE(reloadAction->isEnabled());

        rig.script->onApply = [](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            return Status::failure(Error{ErrorKind::timeout, "apply timed out"});
        };
        gainSpinBox->setValue(91);
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::error));
        EXPECT_TRUE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());

        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            auto state = makeInitialState();
            if (auto* gain = core::findControl(state, "amp.gain"); gain != nullptr)
            {
                gain->value = IntegerValue{33};
            }
            return Result<DeviceState>::success(std::move(state));
        };

        reloadAction->trigger();
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->readCalls, Eq(2));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_TRUE(rig.ampSetEnabled());
        EXPECT_THAT(gainSpinBox->value(), Eq(33));
    }


    TEST(UiLifecycleTest, disconnectMidOperationRetainsEditsAndManualReconnectReenablesWorkflow)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* indicator = rig.pendingIndicator();
        auto* connectAction = rig.connectAction();
        auto* disconnectAction = rig.disconnectAction();
        auto* retryAction = rig.retryAction();
        auto* reloadAction = rig.reloadAction();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());
        ASSERT_THAT(connectAction, NotNull());
        ASSERT_THAT(disconnectAction, NotNull());
        ASSERT_THAT(retryAction, NotNull());
        ASSERT_THAT(reloadAction, NotNull());

        gainSpinBox->setValue(77);
        QCoreApplication::processEvents();
        disconnectAction->trigger();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::disconnecting));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 1"));
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_FALSE(reloadAction->isEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_THAT(rig.script->applyCalls, Eq(0));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Disconnected"));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Pending changes: 1"));
        EXPECT_TRUE(connectAction->isEnabled());
        EXPECT_FALSE(disconnectAction->isEnabled());
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_FALSE(reloadAction->isEnabled());
        EXPECT_FALSE(rig.ampSetEnabled());
        const auto retained = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(retained, SizeIs(1));
        EXPECT_THAT(retained[0].key, StrEq("amp.gain"));
        const auto* retainedGain = std::get_if<IntegerValue>(&retained[0].value);
        ASSERT_THAT(retainedGain, NotNull());
        EXPECT_THAT(retainedGain->value, Eq(77));

        rig.connectReady();

        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.statusBar()->currentMessage().toStdString(), StrEq("Connected"));
        EXPECT_TRUE(rig.ampSetEnabled());
        EXPECT_THAT(gainSpinBox->value(), Eq(42));
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
        EXPECT_TRUE(reloadAction->isEnabled());
    }


    TEST(UiLifecycleTest, staleApplyResultAfterReconnectDoesNotOverwriteNewState)
    {
        UiRig rig;
        rig.connectReady();

        auto* gainSpinBox = rig.ampGainSpinBox();
        auto* indicator = rig.pendingIndicator();
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(indicator, NotNull());

        rig.script->onRead = [](const CancellationToken&, const ProgressCallback&)
        {
            auto state = makeInitialState();
            if (auto* gain = core::findControl(state, "amp.gain"); gain != nullptr)
            {
                gain->value = IntegerValue{55};
            }
            return Result<DeviceState>::success(std::move(state));
        };
        bool reconnectTriggered = false;
        rig.script->onApply = [&rig, &reconnectTriggered](std::span<const ControlChange>, const CancellationToken&, const ProgressCallback&)
        {
            rig.session->disconnect();
            rig.session->connect();
            reconnectTriggered = true;
            return Status::success();
        };

        gainSpinBox->setValue(77);
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_TRUE(reconnectTriggered);
        EXPECT_THAT(rig.script->applyCalls, Eq(1));
        EXPECT_THAT(rig.session->snapshot().state, Eq(ConnectionState::ready));
        EXPECT_THAT(rig.transport.openCalls, Eq(2));
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
        EXPECT_THAT(gainSpinBox->value(), Eq(55));
        EXPECT_TRUE(rig.ampSetEnabled());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_THAT(indicator->text().toStdString(), StrEq("Applied"));
    }


    TEST(UiLifecycleTest, skippedIdDiagnosticsAreDisplayed)
    {
        UiRig rig;
        rig.script->initialState = makeInitialState();
        rig.script->initialState.diagnostics.push_back(Diagnostic{"unknownAmpId", "Skipped unknown amp ID", std::string{"amp.model"}});
        rig.script->initialState.diagnostics.push_back(Diagnostic{"unknownEffectId", "Skipped unknown effect ID", std::string{"effect.1.model"}});

        rig.connectReady();

        auto* diagnostics = rig.diagnosticsIndicator();
        ASSERT_THAT(diagnostics, NotNull());
        EXPECT_FALSE(diagnostics->isHidden());
        EXPECT_THAT(diagnostics->text().toStdString(), StrEq("Skipped items: 2"));
        const auto tooltip = diagnostics->toolTip().toStdString();
        EXPECT_THAT(tooltip, HasSubstr("unknownAmpId"));
        EXPECT_THAT(tooltip, HasSubstr("[amp.model]"));
        EXPECT_THAT(tooltip, HasSubstr("Skipped unknown amp ID"));
        EXPECT_THAT(tooltip, HasSubstr("unknownEffectId"));
    }


    TEST(UiLifecycleTest, controlsAndOptionsComeFromActiveProfile)
    {
        DeviceProfile profile;
        profile.id = ProfileId{"acme", "mini"};
        profile.displayName = "Acme Mini";
        profile.sections = {{"amp", "Amplifier"}, {"effect.0", "Effect 1"}};
        profile.controls = {
            ControlDescriptor{"amp.model", "amp", "Amp model", ValueType::choice, std::nullopt, ChoiceCatalogKey{"amps"}},
            ControlDescriptor{"amp.gain", "amp", "Gain", ValueType::integer, NumericRange{0, 10, 1}, std::nullopt},
            ControlDescriptor{"amp.cabinet", "amp", "Cabinet", ValueType::choice, std::nullopt, ChoiceCatalogKey{"cabinets"}},
            ControlDescriptor{"amp.noiseGate", "amp", "Noise gate", ValueType::integer, NumericRange{0, 1, 1}, std::nullopt, {"Off", "On"}},
        };
        profile.choiceCatalogs = {
            {"amps",
             "Amps",
             {
                 {"clean", "Clean", "", {}},
                 {"dirty",
                  "Dirty",
                  "",
                  {{"amp.cabinet", "", std::nullopt, ChoiceValue{"cab_big"}, true},
                   {"amp.noiseGate", "", std::nullopt, IntegerValue{1}, true}}},
             }},
            {"cabinets", "Cabinets", {{"off", "Off", "", {}}, {"cab_big", "Big Cab", "", {}}}},
            {"effects",
             "Effects",
             {
                 {"empty", "Empty", "", {}},
                 {"echo",
                  "Echo",
                  "delay",
                  {{"knob1", "&Time", NumericRange{0, 42, 1}, IntegerValue{7}, true},
                   {"knob2", "&Mix", NumericRange{0, 100, 1}, IntegerValue{9}, true},
                   {"knob3", "", NumericRange{0, 255, 1}, IntegerValue{0}, false},
                   {"knob4", "", NumericRange{0, 255, 1}, IntegerValue{0}, false},
                   {"knob5", "", NumericRange{0, 255, 1}, IntegerValue{0}, false},
                   {"knob6", "", NumericRange{0, 255, 1}, IntegerValue{0}, false}}},
             }},
        };

        Amplifier amplifier;
        amplifier.configureProfile(profile);

        QComboBox* ampCombo = nullptr;
        QComboBox* cabinetCombo = nullptr;
        QComboBox* noiseGateCombo = nullptr;
        for (auto* combo : amplifier.findChildren<QComboBox*>())
        {
            if (combo->findText("Clean") >= 0)
            {
                ampCombo = combo;
            }
            else if (combo->findText("Big Cab") >= 0)
            {
                cabinetCombo = combo;
            }
            else if (combo->findText("On") >= 0)
            {
                noiseGateCombo = combo;
            }
        }
        ASSERT_THAT(ampCombo, NotNull());
        ASSERT_THAT(cabinetCombo, NotNull());
        ASSERT_THAT(noiseGateCombo, NotNull());

        EXPECT_THAT(ampCombo->count(), Eq(2));
        EXPECT_THAT(ampCombo->itemText(0).toStdString(), StrEq("Clean"));
        EXPECT_THAT(ampCombo->itemText(1).toStdString(), StrEq("Dirty"));
        EXPECT_THAT(ampCombo->itemData(1).toString().toStdString(), StrEq("dirty"));

        auto* centralWidget = amplifier.findChild<QWidget*>("centralwidget");
        ASSERT_THAT(centralWidget, NotNull());
        auto* gainDial = centralWidget->findChild<QDial*>("dial");
        auto* gainSpinBox = centralWidget->findChild<QSpinBox*>("spinBox");
        auto* gainLabel = centralWidget->findChild<QLabel*>("label");
        ASSERT_THAT(gainDial, NotNull());
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(gainLabel, NotNull());
        EXPECT_THAT(gainDial->maximum(), Eq(10));
        EXPECT_THAT(gainSpinBox->maximum(), Eq(10));
        EXPECT_THAT(gainLabel->text().toStdString(), StrEq("Gain"));

        ampCombo->setCurrentIndex(1);
        EXPECT_THAT(cabinetCombo->currentText().toStdString(), StrEq("Big Cab"));
        EXPECT_THAT(noiseGateCombo->currentText().toStdString(), StrEq("On"));

        Effect effect(nullptr, FxSlot{0});
        effect.configureProfile(profile);
        auto* effectCombo = effect.findChild<QComboBox*>("comboBox");
        ASSERT_THAT(effectCombo, NotNull());
        EXPECT_THAT(effectCombo->count(), Eq(2));
        EXPECT_THAT(effectCombo->itemText(1).toStdString(), StrEq("Echo"));

        effectCombo->setCurrentIndex(1);
        auto* timeDial = effect.findChild<QDial*>("dial");
        auto* mixDial = effect.findChild<QDial*>("dial_2");
        auto* disabledDial = effect.findChild<QDial*>("dial_3");
        auto* timeLabel = effect.findChild<QLabel*>("label");
        auto* disabledLabel = effect.findChild<QLabel*>("label_3");
        ASSERT_THAT(timeDial, NotNull());
        ASSERT_THAT(mixDial, NotNull());
        ASSERT_THAT(disabledDial, NotNull());
        ASSERT_THAT(timeLabel, NotNull());
        ASSERT_THAT(disabledLabel, NotNull());
        EXPECT_THAT(timeDial->maximum(), Eq(42));
        EXPECT_THAT(mixDial->maximum(), Eq(100));
        EXPECT_TRUE(timeDial->isEnabled());
        EXPECT_TRUE(mixDial->isEnabled());
        EXPECT_FALSE(disabledDial->isEnabled());
        EXPECT_THAT(timeLabel->text().toStdString(), StrEq("&Time"));
        EXPECT_TRUE(disabledLabel->text().isEmpty());
        EXPECT_THAT(timeDial->value(), Eq(7));
        EXPECT_THAT(mixDial->value(), Eq(9));
    }
}


int main(int argc, char** argv)
{
    testing::InitGoogleMock(&argc, argv);
    QApplication app{argc, argv};
    static_cast<void>(app);
    return RUN_ALL_TESTS();
}

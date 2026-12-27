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


            bool ampEditingEnabled() const
            {
                auto* central = ampCentralWidget();
                return central != nullptr && central->isEnabled();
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
                ASSERT_EQ(session->snapshot().state, ConnectionState::ready);
            }


            ManualExecutor executor;
            FakeTransport transport;
            DeviceProfile profile = makeProfile();
            std::shared_ptr<FakeProtocolScript> script = std::make_shared<FakeProtocolScript>();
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
        ASSERT_THAT(rig.ampCentralWidget(), NotNull());
        ASSERT_THAT(rig.amplifier(), NotNull());
        EXPECT_THAT(rig.amplifier()->findChild<QPushButton*>("setButton"), IsNull());

        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Disconnected");
        EXPECT_EQ(rig.window->windowTitle().toStdString(), "PLUG");
        EXPECT_EQ(rig.window->accessibleName().toStdString(), "Main window: NONE");
        EXPECT_EQ(rig.transport.discoverCalls, 0);
        EXPECT_EQ(rig.transport.openCalls, 0);
        EXPECT_EQ(rig.executor.pending(), 0u);
        EXPECT_FALSE(rig.ampEditingEnabled());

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
        auto* const ampCentralWidget = rig.ampCentralWidget();
        ASSERT_THAT(connectAction, NotNull());
        ASSERT_THAT(disconnectAction, NotNull());
        ASSERT_THAT(statusBar, NotNull());
        ASSERT_THAT(ampCentralWidget, NotNull());

        QString loadingMessage;
        bool connectEnabledDuringLoading = true;
        bool disconnectEnabledDuringLoading = false;
        bool editingEnabledDuringLoading = true;
        rig.script->onRead = [&loadingMessage, &connectEnabledDuringLoading, &disconnectEnabledDuringLoading, &editingEnabledDuringLoading, connectAction, disconnectAction, statusBar, ampCentralWidget](const CancellationToken&, const ProgressCallback&)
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
            if (ampCentralWidget != nullptr)
            {
                editingEnabledDuringLoading = ampCentralWidget->isEnabled();
            }
            return Result<DeviceState>::success(makeInitialState());
        };

        connectAction->trigger();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::connecting);
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connecting...");
        EXPECT_FALSE(rig.ampEditingEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(loadingMessage.toStdString(), "Loading device state...");
        EXPECT_FALSE(connectEnabledDuringLoading);
        EXPECT_TRUE(disconnectEnabledDuringLoading);
        EXPECT_FALSE(editingEnabledDuringLoading);

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_TRUE(rig.ampEditingEnabled());
        EXPECT_EQ(rig.transport.discoverCalls, 1);
        EXPECT_EQ(rig.transport.openCalls, 1);
        EXPECT_EQ(rig.window->windowTitle().toStdString(), "PLUG - Mustang I/II (V1): Test Preset");
        EXPECT_EQ(rig.window->accessibleName().toStdString(), "Main window: Test Preset");

        auto* profileScrollArea = rig.window->findChild<QWidget*>("profileScrollArea");
        auto* profileView = rig.window->findChild<QWidget*>("profileView");
        ASSERT_THAT(profileScrollArea, NotNull());
        ASSERT_THAT(profileView, NotNull());
        EXPECT_TRUE(profileScrollArea->isHidden());
        EXPECT_TRUE(profileView->isHidden());
        EXPECT_LT(rig.window->minimumSizeHint().height(), 500);
        EXPECT_GE(rig.window->width(), rig.window->minimumSizeHint().width());
        EXPECT_EQ(rig.window->width(), initialWindowWidth);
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
        EXPECT_EQ(ampSettings.amp_num, amps::FENDER_59_BASSMAN);
        EXPECT_EQ(static_cast<int>(ampSettings.gain), 42);
        EXPECT_EQ(static_cast<int>(ampSettings.volume), 17);
        EXPECT_EQ(ampSettings.cabinet, cabinets::cab57DLX);
        EXPECT_EQ(static_cast<int>(ampSettings.master_vol), 133);
        EXPECT_TRUE(ampSettings.brightness);
        EXPECT_EQ(static_cast<int>(ampSettings.usb_gain), 9);

        EXPECT_THAT(amp->findChild<QPushButton*>("setButton"), IsNull());

        std::map<int, fx_pedal_settings> effectsBySlot;
        for (auto* effect : rig.window->findChildren<Effect*>())
        {
            const auto settings = effect->getSettings();
            effectsBySlot.emplace(settings.slot.id(), settings);

            EXPECT_THAT(effect->findChild<QPushButton*>("setButton"), IsNull());
            auto* effectCombo = effect->findChild<QComboBox*>("comboBox");
            ASSERT_THAT(effectCombo, NotNull());
            EXPECT_TRUE(effectCombo->isEnabled());
        }

        ASSERT_EQ(effectsBySlot.count(0), 1u);
        EXPECT_EQ(effectsBySlot.at(0).effect_num, effects::OVERDRIVE);
        EXPECT_EQ(static_cast<int>(effectsBySlot.at(0).knob1), 11);
        EXPECT_EQ(static_cast<int>(effectsBySlot.at(0).knob6), 16);
        ASSERT_EQ(effectsBySlot.count(2), 1u);
        EXPECT_EQ(effectsBySlot.at(2).effect_num, effects::COMPRESSOR);
        EXPECT_EQ(static_cast<int>(effectsBySlot.at(2).knob1), 21);
        ASSERT_EQ(effectsBySlot.count(1), 1u);
        EXPECT_EQ(effectsBySlot.at(1).effect_num, effects::EMPTY);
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
        ASSERT_THAT(rig.ampCentralWidget(), NotNull());

        rig.connectAction()->trigger();
        QCoreApplication::processEvents();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::error);
        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_TRUE(rig.disconnectAction()->isEnabled());
        EXPECT_FALSE(rig.ampEditingEnabled());
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Transport error: discovery failed");
    }


    TEST(UiLifecycleTest, manualDisconnectPresentsLifecycleAndClosesConnection)
    {
        UiRig rig;
        rig.connectReady();

        ASSERT_THAT(rig.transport.connectionStates, SizeIs(1));
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 0);
        ASSERT_THAT(rig.disconnectAction(), NotNull());
        ASSERT_THAT(rig.statusBar(), NotNull());
        ASSERT_THAT(rig.ampCentralWidget(), NotNull());

        rig.disconnectAction()->trigger();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::disconnecting);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Disconnecting...");
        EXPECT_FALSE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_FALSE(rig.ampEditingEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::disconnected);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Disconnected");
        EXPECT_TRUE(rig.connectAction()->isEnabled());
        EXPECT_FALSE(rig.disconnectAction()->isEnabled());
        EXPECT_EQ(rig.window->windowTitle().toStdString(), "PLUG");
        EXPECT_EQ(rig.transport.connectionStates[0]->closeCalls, 1);
        for (auto* effect : rig.window->findChildren<Effect*>())
        {
            auto* effectCombo = effect->findChild<QComboBox*>("comboBox");
            ASSERT_THAT(effectCombo, NotNull());
            EXPECT_FALSE(effectCombo->isEnabled());
            auto* effectToggle = effect->findChild<QPushButton*>("pushButton");
            ASSERT_THAT(effectToggle, NotNull());
            EXPECT_FALSE(effectToggle->isEnabled());
        }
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
        EXPECT_EQ(gainValue->value, 77);

        const auto* modelChange = findChange(pending, "amp.model");
        ASSERT_THAT(modelChange, NotNull());
        const auto* modelValue = std::get_if<ChoiceValue>(&modelChange->value);
        ASSERT_THAT(modelValue, NotNull());
        EXPECT_EQ(modelValue->choice, "fender_57_deluxe");

        const fx_pedal_settings effect{FxSlot{0}, effects::OVERDRIVE, 1, 2, 3, 4, 5, 6, true};
        rig.window->set_effect(effect);

        pending = rig.session->snapshot().unappliedChanges;
        const auto* effectChange = findChange(pending, "effect.0.model");
        ASSERT_THAT(effectChange, NotNull());
        const auto* effectValue = std::get_if<ChoiceValue>(&effectChange->value);
        ASSERT_THAT(effectValue, NotNull());
        EXPECT_EQ(effectValue->choice, "overdrive");

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.script->applyCalls, 1);
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        const auto& applied = rig.script->appliedBatches[0];
        const auto* appliedGain = findChange(applied, "amp.gain");
        ASSERT_THAT(appliedGain, NotNull());
        const auto* appliedGainValue = std::get_if<IntegerValue>(&appliedGain->value);
        ASSERT_THAT(appliedGainValue, NotNull());
        EXPECT_EQ(appliedGainValue->value, 77);
        const auto* appliedEffectModel = findChange(applied, "effect.0.model");
        ASSERT_THAT(appliedEffectModel, NotNull());
        const auto* appliedEffectValue = std::get_if<ChoiceValue>(&appliedEffectModel->value);
        ASSERT_THAT(appliedEffectValue, NotNull());
        EXPECT_EQ(appliedEffectValue->choice, "overdrive");
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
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

        EXPECT_EQ(rig.script->applyCalls, 0);
        EXPECT_EQ(rig.executor.pending(), 1u);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 2");

        const auto pending = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(pending, SizeIs(2));
        EXPECT_EQ(pending[0].key, "amp.gain");
        EXPECT_EQ(pending[1].key, "amp.volume");
        const auto* pendingGain = std::get_if<IntegerValue>(&pending[0].value);
        const auto* pendingVolume = std::get_if<IntegerValue>(&pending[1].value);
        ASSERT_THAT(pendingGain, NotNull());
        ASSERT_THAT(pendingVolume, NotNull());
        EXPECT_EQ(pendingGain->value, 30);
        EXPECT_EQ(pendingVolume->value, 20);

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.script->applyCalls, 1);
        ASSERT_THAT(rig.script->appliedBatches, SizeIs(1));
        const auto& applied = rig.script->appliedBatches[0];
        ASSERT_THAT(applied, SizeIs(2));
        EXPECT_EQ(applied[0].key, "amp.gain");
        EXPECT_EQ(applied[1].key, "amp.volume");
        const auto* appliedGain = std::get_if<IntegerValue>(&applied[0].value);
        const auto* appliedVolume = std::get_if<IntegerValue>(&applied[1].value);
        ASSERT_THAT(appliedGain, NotNull());
        ASSERT_THAT(appliedVolume, NotNull());
        EXPECT_EQ(appliedGain->value, 30);
        EXPECT_EQ(appliedVolume->value, 20);

        EXPECT_EQ(statusDuringApply.toStdString(), "Syncing gain");
        EXPECT_EQ(indicatorDuringApply.toStdString(), "Pending changes: 2");
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_THAT(rig.session->snapshot().unappliedChanges, IsEmpty());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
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

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::error);
        ASSERT_TRUE(rig.session->snapshot().lastError.has_value());
        EXPECT_EQ(rig.session->snapshot().lastError->kind, ErrorKind::timeout);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Timeout: apply timed out");
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 1");
        const auto pending = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(pending, SizeIs(1));
        EXPECT_EQ(pending[0].key, "amp.gain");
        const auto* pendingGain = std::get_if<IntegerValue>(&pending[0].value);
        ASSERT_THAT(pendingGain, NotNull());
        EXPECT_EQ(pendingGain->value, 99);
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
        EXPECT_EQ(knobValue->value, 55);
        EXPECT_EQ(rig.script->applyCalls, 0);
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 9");

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.script->applyCalls, 1);
        const auto snapshot = rig.session->snapshot();
        EXPECT_EQ(snapshot.state, ConnectionState::ready);
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        ASSERT_TRUE(snapshot.deviceState.has_value());
        const auto* appliedKnob = core::findControl(*snapshot.deviceState, "effect.0.knob1");
        ASSERT_THAT(appliedKnob, NotNull());
        const auto* appliedValue = std::get_if<IntegerValue>(&appliedKnob->value);
        ASSERT_THAT(appliedValue, NotNull());
        EXPECT_EQ(appliedValue->value, 55);
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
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

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::error);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Transport error: write failed");
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 1");
        EXPECT_TRUE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_FALSE(rig.ampEditingEnabled());

        retryAction->trigger();
        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.script->applyCalls, 2);
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_TRUE(rig.ampEditingEnabled());
        EXPECT_EQ(gainSpinBox->value(), 88);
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

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::error);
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

        EXPECT_EQ(rig.script->readCalls, 2);
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_TRUE(reloadAction->isEnabled());
        EXPECT_TRUE(rig.ampEditingEnabled());
        EXPECT_EQ(gainSpinBox->value(), 33);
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

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::disconnecting);
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 1");
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_FALSE(reloadAction->isEnabled());

        rig.executor.runAll();
        QCoreApplication::processEvents();

        EXPECT_EQ(rig.script->applyCalls, 0);
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::disconnected);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Disconnected");
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Pending changes: 1");
        EXPECT_TRUE(connectAction->isEnabled());
        EXPECT_FALSE(disconnectAction->isEnabled());
        EXPECT_FALSE(retryAction->isEnabled());
        EXPECT_FALSE(reloadAction->isEnabled());
        EXPECT_FALSE(rig.ampEditingEnabled());
        const auto retained = rig.session->snapshot().unappliedChanges;
        ASSERT_THAT(retained, SizeIs(1));
        EXPECT_EQ(retained[0].key, "amp.gain");
        const auto* retainedGain = std::get_if<IntegerValue>(&retained[0].value);
        ASSERT_THAT(retainedGain, NotNull());
        EXPECT_EQ(retainedGain->value, 77);

        rig.connectReady();

        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_EQ(rig.statusBar()->currentMessage().toStdString(), "Connected");
        EXPECT_TRUE(rig.ampEditingEnabled());
        EXPECT_EQ(gainSpinBox->value(), 42);
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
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
        EXPECT_EQ(rig.script->applyCalls, 1);
        EXPECT_EQ(rig.session->snapshot().state, ConnectionState::ready);
        EXPECT_EQ(rig.transport.openCalls, 2);
        EXPECT_TRUE(rig.session->snapshot().unappliedChanges.empty());
        EXPECT_EQ(gainSpinBox->value(), 55);
        EXPECT_TRUE(rig.ampEditingEnabled());
        EXPECT_FALSE(indicator->isHidden());
        EXPECT_EQ(indicator->text().toStdString(), "Applied");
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
        EXPECT_EQ(diagnostics->text().toStdString(), "Skipped items: 2");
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

        EXPECT_EQ(ampCombo->count(), 2);
        EXPECT_EQ(ampCombo->itemText(0).toStdString(), "Clean");
        EXPECT_EQ(ampCombo->itemText(1).toStdString(), "Dirty");
        EXPECT_EQ(ampCombo->itemData(1).toString().toStdString(), "dirty");

        auto* centralWidget = amplifier.findChild<QWidget*>("centralwidget");
        ASSERT_THAT(centralWidget, NotNull());
        auto* gainDial = centralWidget->findChild<QDial*>("dial");
        auto* gainSpinBox = centralWidget->findChild<QSpinBox*>("spinBox");
        auto* gainLabel = centralWidget->findChild<QLabel*>("label");
        ASSERT_THAT(gainDial, NotNull());
        ASSERT_THAT(gainSpinBox, NotNull());
        ASSERT_THAT(gainLabel, NotNull());
        EXPECT_EQ(gainDial->maximum(), 10);
        EXPECT_EQ(gainSpinBox->maximum(), 10);
        EXPECT_EQ(gainLabel->text().toStdString(), "Gain");

        ampCombo->setCurrentIndex(1);
        EXPECT_EQ(cabinetCombo->currentText().toStdString(), "Big Cab");
        EXPECT_EQ(noiseGateCombo->currentText().toStdString(), "On");

        Effect effect(nullptr, FxSlot{0});
        effect.configureProfile(profile);
        auto* effectCombo = effect.findChild<QComboBox*>("comboBox");
        ASSERT_THAT(effectCombo, NotNull());
        EXPECT_EQ(effectCombo->count(), 2);
        EXPECT_EQ(effectCombo->itemText(1).toStdString(), "Echo");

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
        EXPECT_EQ(timeDial->maximum(), 42);
        EXPECT_EQ(mixDial->maximum(), 100);
        EXPECT_TRUE(timeDial->isEnabled());
        EXPECT_TRUE(mixDial->isEnabled());
        EXPECT_FALSE(disabledDial->isEnabled());
        EXPECT_EQ(timeLabel->text().toStdString(), "&Time");
        EXPECT_TRUE(disabledLabel->text().isEmpty());
        EXPECT_EQ(timeDial->value(), 7);
        EXPECT_EQ(mixDial->value(), 9);
    }
}


int main(int argc, char** argv)
{
    testing::InitGoogleMock(&argc, argv);
    QApplication app{argc, argv};
    static_cast<void>(app);
    return RUN_ALL_TESTS();
}

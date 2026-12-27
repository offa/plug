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
#include "SourceDir.h"
#include "ui/ProfileView.h"
#include "ui/mainwindow.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QSpinBox>
#include <QStatusBar>
#include <QString>
#include <QVariant>
#include <QWidget>
#include <gmock/gmock.h>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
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
        DeviceInfo alternateDevice()
        {
            return DeviceInfo{"usb:2b01:0042:0", "ToneForge TF-2", 0x2b01, 0x0042};
        }


        DeviceProfile makeAlternateProfile()
        {
            DeviceProfile profile;
            profile.id = ProfileId{"toneforge", "tf-2"};
            profile.displayName = "ToneForge TF-2";
            profile.matches.push_back(DeviceMatch{0x2b01, 0x0042});
            profile.sections = {
                {"input", "Input Stage"},
                {"tone", "Tone Stack"},
                {"ambience", "Ambience"},
                {"patch", "Patch"},
            };
            profile.controls = {
                ControlDescriptor{"input.boost", "input", "Boost", ValueType::boolean, std::nullopt, std::nullopt},
                ControlDescriptor{"input.voice", "input", "Voice", ValueType::choice, std::nullopt, ChoiceCatalogKey{"voices"}},
                ControlDescriptor{"input.drive", "input", "Drive", ValueType::integer, NumericRange{-12, 12, 2}, std::nullopt},
                ControlDescriptor{"tone.bass", "tone", "Bass", ValueType::integer, NumericRange{0, 11, 1}, std::nullopt},
                ControlDescriptor{"tone.mid", "tone", "Mid", ValueType::integer, NumericRange{0, 11, 1}, std::nullopt},
                ControlDescriptor{"tone.treble", "tone", "Treble", ValueType::integer, NumericRange{0, 11, 1}, std::nullopt},
                ControlDescriptor{"tone.mode", "tone", "Mode", ValueType::choice, std::nullopt, ChoiceCatalogKey{"modes"}},
                ControlDescriptor{"ambience.kind", "ambience", "Ambience kind", ValueType::choice, std::nullopt, ChoiceCatalogKey{"ambienceKinds"}},
                ControlDescriptor{"ambience.mix", "ambience", "Mix", ValueType::integer, NumericRange{0, 100, 5}, std::nullopt},
                ControlDescriptor{"patch.title", "patch", "Patch title", ValueType::text, std::nullopt, std::nullopt},
            };
            profile.choiceCatalogs = {
                {"voices",
                 "Voices",
                 {
                     {"clean", "Clean", "", {}},
                     {"crunch", "Crunch", "", {}},
                 }},
                {"modes",
                 "Modes",
                 {
                     {"modern", "Modern", "", {}},
                     {"vintage", "Vintage", "", {}},
                 }},
                {"ambienceKinds",
                 "Ambience",
                 {
                     {"room", "Room", "", {}},
                     {"hall", "Hall", "", {}},
                     {"plate", "Plate", "", {}},
                 }},
            };
            profile.slotDescriptors = {
                {"A", "Phrase A"},
                {"B", "Phrase B"},
            };
            profile.useCases = {UseCase::connect, UseCase::readState, UseCase::applyChanges};
            profile.interfaceConfig = InterfaceConfig{2, 0x82, 0x02, std::chrono::milliseconds{250}};
            return profile;
        }


        DeviceState makeAlternateState()
        {
            DeviceState state;
            state.sections = {
                SectionState{
                    "input",
                    "Input Stage",
                    {
                        ControlState{"input.boost", BooleanValue{false}},
                        ControlState{"input.voice", ChoiceValue{"clean"}},
                        ControlState{"input.drive", IntegerValue{-4}},
                    }},
                SectionState{
                    "tone",
                    "Tone Stack",
                    {
                        ControlState{"tone.bass", IntegerValue{5}},
                        ControlState{"tone.mid", IntegerValue{6}},
                        ControlState{"tone.treble", IntegerValue{7}},
                        ControlState{"tone.mode", ChoiceValue{"vintage"}},
                    }},
                SectionState{
                    "ambience",
                    "Ambience",
                    {
                        ControlState{"ambience.kind", ChoiceValue{"plate"}},
                        ControlState{"ambience.mix", IntegerValue{35}},
                    }},
                SectionState{
                    "patch",
                    "Patch",
                    {
                        ControlState{"patch.title", TextValue{"Night Drive"}},
                    }},
            };
            state.diagnostics.push_back(Diagnostic{"unsupported-control", "Skipped unknown control", std::string{"tone.bass"}});
            return state;
        }


        struct AlternateConnectionState
        {
            bool open{true};
            int closeCalls{0};
        };


        class AlternateConnection final : public TransportConnection
        {
        public:
            explicit AlternateConnection(std::shared_ptr<AlternateConnectionState> state)
                : state_(std::move(state))
            {
            }


            Result<std::size_t> write(std::span<const Byte>, const CancellationToken&) override
            {
                return Result<std::size_t>::failure(Error{ErrorKind::unsupportedOperation, "unused"});
            }


            Result<ByteBuffer> read(std::size_t, const CancellationToken&) override
            {
                return Result<ByteBuffer>::failure(Error{ErrorKind::unsupportedOperation, "unused"});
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
            std::shared_ptr<AlternateConnectionState> state_;
        };


        class AlternateTransport final : public Transport
        {
        public:
            explicit AlternateTransport(DeviceInfo deviceValue)
                : device(std::move(deviceValue))
            {
            }


            Result<std::vector<DeviceInfo>> discover(const CancellationToken&) override
            {
                ++discoverCalls;
                return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{device});
            }


            Result<std::unique_ptr<TransportConnection>> open(const DeviceInfo&, const InterfaceConfig& configuration, const CancellationToken&) override
            {
                ++openCalls;
                lastConfiguration = configuration;
                auto state = std::make_shared<AlternateConnectionState>();
                connectionStates.push_back(state);
                std::unique_ptr<TransportConnection> connection = std::make_unique<AlternateConnection>(state);
                return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
            }


            DeviceInfo device;
            InterfaceConfig lastConfiguration;
            int discoverCalls{0};
            int openCalls{0};
            std::vector<std::shared_ptr<AlternateConnectionState>> connectionStates;
        };


        struct AlternateScript
        {
            DeviceState state;
            int readCalls{0};
            int applyCalls{0};
            int closeCalls{0};
            std::vector<std::vector<ControlChange>> appliedBatches;
        };


        class AlternateSession final : public ProtocolSession
        {
        public:
            explicit AlternateSession(std::shared_ptr<AlternateScript> script)
                : script_(std::move(script))
            {
            }


            Result<DeviceState> readState(const CancellationToken&, const ProgressCallback& progress) override
            {
                ++script_->readCalls;
                if (progress)
                {
                    progress(ProgressUpdate{ProgressPhase::loadingState, "reading alternate state"});
                }
                return Result<DeviceState>::success(script_->state);
            }


            Status applyChanges(std::span<const ControlChange> changes, const CancellationToken&, const ProgressCallback&) override
            {
                ++script_->applyCalls;
                script_->appliedBatches.emplace_back(changes.begin(), changes.end());
                for (const auto& change : changes)
                {
                    static_cast<void>(setControlValue(script_->state, change.key, change.value));
                }
                return Status::success();
            }


            Status close() override
            {
                ++script_->closeCalls;
                return Status::success();
            }


        private:
            std::shared_ptr<AlternateScript> script_;
        };


        class AlternateFamily final : public ProtocolFamily
        {
        public:
            AlternateFamily(DeviceProfile profileValue, std::shared_ptr<AlternateScript> scriptValue)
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
                std::unique_ptr<ProtocolSession> session = std::make_unique<AlternateSession>(script);
                return Result<std::unique_ptr<ProtocolSession>>::success(std::move(session));
            }


            DeviceProfile profile;
            std::shared_ptr<AlternateScript> script;
            int openCalls{0};
        };


        const ControlChange* findChange(const std::vector<ControlChange>& changes, std::string_view key)
        {
            const auto itr = std::find_if(changes.cbegin(), changes.cend(), [key](const auto& change)
                                          { return std::string_view{change.key} == key; });
            return itr == changes.cend() ? nullptr : &*itr;
        }


        bool isCommentLine(const std::string& line)
        {
            const auto first = line.find_first_not_of(" \t\r\n");
            if (first == std::string::npos)
            {
                return true;
            }
            const std::string_view rest{line.data() + first, line.size() - first};
            return rest.starts_with("//") || rest.starts_with("/*") || rest.starts_with("*");
        }


        void scanFile(const std::filesystem::path& file, const std::vector<std::string>& markers, std::vector<std::string>& violations)
        {
            std::ifstream input{file};
            std::string line;
            std::size_t lineNumber = 0;
            while (std::getline(input, line))
            {
                ++lineNumber;
                if (isCommentLine(line))
                {
                    continue;
                }
                for (const auto& marker : markers)
                {
                    if (line.find(marker) != std::string::npos)
                    {
                        violations.push_back(file.string() + ":" + std::to_string(lineNumber) + ": " + line);
                        break;
                    }
                }
            }
        }


        std::vector<std::string> findOffendingLines(const std::filesystem::path& directory, const std::vector<std::string>& markers)
        {
            std::vector<std::string> violations;
            if (!std::filesystem::exists(directory))
            {
                violations.push_back("missing directory: " + directory.string());
                return violations;
            }

            for (const auto& entry : std::filesystem::recursive_directory_iterator{directory})
            {
                if (!entry.is_regular_file())
                {
                    continue;
                }
                const auto extension = entry.path().extension();
                if (extension != ".cpp" && extension != ".h")
                {
                    continue;
                }
                scanFile(entry.path(), markers, violations);
            }
            std::sort(violations.begin(), violations.end());
            return violations;
        }


        std::vector<std::string> findOffendingLinesInFile(const std::filesystem::path& file, const std::vector<std::string>& markers)
        {
            std::vector<std::string> violations;
            if (!std::filesystem::exists(file))
            {
                violations.push_back("missing file: " + file.string());
                return violations;
            }
            scanFile(file, markers, violations);
            return violations;
        }


        void appendViolations(std::vector<std::string>& target, const std::vector<std::string>& source)
        {
            target.insert(target.end(), source.cbegin(), source.cend());
        }
    }


    TEST(ExtensibilityTest, alternateFamilyRunsThroughApplicationSession)
    {
        auto profile = makeAlternateProfile();
        auto script = std::make_shared<AlternateScript>();
        script->state = makeAlternateState();
        AlternateFamily family{profile, script};
        AlternateTransport transport{alternateDevice()};
        ManualExecutor executor;
        ApplicationSession session{executor, transport, std::vector<ProtocolFamily*>{&family}};

        session.connect();
        executor.runAll();

        auto snapshot = session.snapshot();
        ASSERT_THAT(snapshot.state, Eq(ConnectionState::ready));
        ASSERT_TRUE(snapshot.profile.has_value());
        ASSERT_TRUE(snapshot.deviceState.has_value());
        EXPECT_THAT(snapshot.profile->id.family, StrEq("toneforge"));
        EXPECT_THAT(snapshot.profile->id.model, StrEq("tf-2"));
        EXPECT_THAT(snapshot.profile->sections.size(), Eq(4));
        EXPECT_THAT(snapshot.deviceState->sections.size(), Eq(4));
        EXPECT_THAT(snapshot.deviceState->diagnostics.size(), Eq(1));
        EXPECT_THAT(transport.discoverCalls, Eq(1));
        EXPECT_THAT(transport.openCalls, Eq(1));
        EXPECT_THAT(transport.lastConfiguration.interfaceNumber, Eq(2));
        EXPECT_THAT(transport.lastConfiguration.endpointIn, Eq(0x82));
        EXPECT_THAT(transport.lastConfiguration.endpointOut, Eq(0x02));
        EXPECT_THAT(transport.lastConfiguration.transferTimeout.count(), Eq(250));
        EXPECT_THAT(script->readCalls, Eq(1));
        EXPECT_THAT(family.openCalls, Eq(1));

        session.submitControlChanges({
            ControlChange{"input.boost", BooleanValue{true}},
            ControlChange{"tone.mode", ChoiceValue{"modern"}},
            ControlChange{"ambience.mix", IntegerValue{80}},
            ControlChange{"patch.title", TextValue{"Sunset Drive"}},
        });
        executor.runAll();

        ASSERT_THAT(script->applyCalls, Eq(1));
        ASSERT_THAT(script->appliedBatches.size(), Eq(1));
        const auto& batch = script->appliedBatches.front();
        ASSERT_THAT(batch.size(), Eq(4));

        const auto* boostChange = findChange(batch, "input.boost");
        ASSERT_THAT(boostChange, NotNull());
        const auto* boostValue = std::get_if<BooleanValue>(&boostChange->value);
        ASSERT_THAT(boostValue, NotNull());
        EXPECT_TRUE(boostValue->value);

        const auto* modeChange = findChange(batch, "tone.mode");
        ASSERT_THAT(modeChange, NotNull());
        const auto* modeValue = std::get_if<ChoiceValue>(&modeChange->value);
        ASSERT_THAT(modeValue, NotNull());
        EXPECT_THAT(modeValue->choice, StrEq("modern"));

        const auto* mixChange = findChange(batch, "ambience.mix");
        ASSERT_THAT(mixChange, NotNull());
        const auto* mixChangeValue = std::get_if<IntegerValue>(&mixChange->value);
        ASSERT_THAT(mixChangeValue, NotNull());
        EXPECT_THAT(mixChangeValue->value, Eq(80));

        const auto* titleChange = findChange(batch, "patch.title");
        ASSERT_THAT(titleChange, NotNull());
        const auto* titleValue = std::get_if<TextValue>(&titleChange->value);
        ASSERT_THAT(titleValue, NotNull());
        EXPECT_THAT(titleValue->text, StrEq("Sunset Drive"));

        snapshot = session.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());
        ASSERT_TRUE(snapshot.deviceState.has_value());
        const auto* boostState = findControl(*snapshot.deviceState, "input.boost");
        ASSERT_THAT(boostState, NotNull());
        const auto* boostStateValue = std::get_if<BooleanValue>(&boostState->value);
        ASSERT_THAT(boostStateValue, NotNull());
        EXPECT_TRUE(boostStateValue->value);
        const auto* mixState = findControl(*snapshot.deviceState, "ambience.mix");
        ASSERT_THAT(mixState, NotNull());
        const auto* mixStateValue = std::get_if<IntegerValue>(&mixState->value);
        ASSERT_THAT(mixStateValue, NotNull());
        EXPECT_THAT(mixStateValue->value, Eq(80));
        const auto* titleState = findControl(*snapshot.deviceState, "patch.title");
        ASSERT_THAT(titleState, NotNull());
        const auto* titleStateValue = std::get_if<TextValue>(&titleState->value);
        ASSERT_THAT(titleStateValue, NotNull());
        EXPECT_THAT(titleStateValue->text, StrEq("Sunset Drive"));

        session.disconnect();
        executor.runAll();
        EXPECT_THAT(session.snapshot().state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(script->closeCalls, Eq(1));
        ASSERT_THAT(transport.connectionStates.size(), Eq(1));
        EXPECT_THAT(transport.connectionStates.front()->closeCalls, Eq(1));
    }


    TEST(ExtensibilityTest, alternateProfileRendersAndAppliesThroughMainWindow)
    {
        auto profile = makeAlternateProfile();
        auto script = std::make_shared<AlternateScript>();
        script->state = makeAlternateState();
        AlternateFamily family{profile, script};
        AlternateTransport transport{alternateDevice()};
        ManualExecutor executor;
        ApplicationSession session{executor, transport, std::vector<ProtocolFamily*>{&family}};
        MainWindow window{session};

        auto* connectAction = window.findChild<QAction*>("actionConnect");
        ASSERT_THAT(connectAction, NotNull());
        connectAction->trigger();
        QCoreApplication::processEvents();
        executor.runAll();
        QCoreApplication::processEvents();
        ASSERT_THAT(session.snapshot().state, Eq(ConnectionState::ready));

        auto* view = window.findChild<QWidget*>("profileView");
        ASSERT_THAT(view, NotNull());
        EXPECT_TRUE(view->isEnabled());
        EXPECT_FALSE(view->isHidden());
        auto* scrollArea = window.findChild<QScrollArea*>("profileScrollArea");
        ASSERT_THAT(scrollArea, NotNull());
        EXPECT_FALSE(scrollArea->isHidden());
        EXPECT_THAT(scrollArea->widget(), Eq(view));
        EXPECT_LT(window.minimumSizeHint().height(), 500);
        EXPECT_THAT(window.windowTitle().toStdString(), StrEq("PLUG - ToneForge TF-2"));
        EXPECT_THAT(window.accessibleName().toStdString(), StrEq("Main window: ToneForge TF-2"));

        auto* amplifierButton = window.findChild<QWidget*>("Amplifier");
        ASSERT_THAT(amplifierButton, NotNull());
        EXPECT_TRUE(amplifierButton->isHidden());
        for (const auto* buttonName : {"EffectButton1", "EffectButton2", "EffectButton3", "EffectButton4"})
        {
            auto* button = window.findChild<QWidget*>(buttonName);
            ASSERT_THAT(button, NotNull());
            EXPECT_TRUE(button->isHidden());
        }

        auto* inputSection = view->findChild<QGroupBox*>("section:input");
        auto* toneSection = view->findChild<QGroupBox*>("section:tone");
        auto* ambienceSection = view->findChild<QGroupBox*>("section:ambience");
        auto* patchSection = view->findChild<QGroupBox*>("section:patch");
        ASSERT_THAT(inputSection, NotNull());
        ASSERT_THAT(toneSection, NotNull());
        ASSERT_THAT(ambienceSection, NotNull());
        ASSERT_THAT(patchSection, NotNull());
        EXPECT_THAT(inputSection->title().toStdString(), StrEq("Input Stage"));
        EXPECT_THAT(toneSection->title().toStdString(), StrEq("Tone Stack"));
        EXPECT_THAT(ambienceSection->title().toStdString(), StrEq("Ambience"));
        EXPECT_THAT(patchSection->title().toStdString(), StrEq("Patch"));

        auto* boost = view->findChild<QCheckBox*>("control:input.boost");
        auto* voice = view->findChild<QComboBox*>("control:input.voice");
        auto* drive = view->findChild<QSpinBox*>("control:input.drive");
        auto* mode = view->findChild<QComboBox*>("control:tone.mode");
        auto* ambienceKind = view->findChild<QComboBox*>("control:ambience.kind");
        auto* mix = view->findChild<QSpinBox*>("control:ambience.mix");
        auto* title = view->findChild<QLineEdit*>("control:patch.title");
        auto* driveLabel = view->findChild<QLabel*>("label:input.drive");
        ASSERT_THAT(boost, NotNull());
        ASSERT_THAT(voice, NotNull());
        ASSERT_THAT(drive, NotNull());
        ASSERT_THAT(mode, NotNull());
        ASSERT_THAT(ambienceKind, NotNull());
        ASSERT_THAT(mix, NotNull());
        ASSERT_THAT(title, NotNull());
        ASSERT_THAT(driveLabel, NotNull());
        EXPECT_THAT(driveLabel->text().toStdString(), StrEq("Drive"));

        EXPECT_FALSE(boost->isChecked());
        EXPECT_THAT(drive->minimum(), Eq(-12));
        EXPECT_THAT(drive->maximum(), Eq(12));
        EXPECT_THAT(drive->singleStep(), Eq(2));
        EXPECT_THAT(drive->value(), Eq(-4));
        EXPECT_THAT(voice->count(), Eq(2));
        EXPECT_THAT(voice->itemText(0).toStdString(), StrEq("Clean"));
        EXPECT_THAT(voice->itemText(1).toStdString(), StrEq("Crunch"));
        EXPECT_THAT(voice->itemData(1).toString().toStdString(), StrEq("crunch"));
        EXPECT_THAT(voice->currentText().toStdString(), StrEq("Clean"));
        EXPECT_THAT(mode->currentText().toStdString(), StrEq("Vintage"));
        EXPECT_THAT(ambienceKind->count(), Eq(3));
        EXPECT_THAT(ambienceKind->currentText().toStdString(), StrEq("Plate"));
        EXPECT_THAT(mix->minimum(), Eq(0));
        EXPECT_THAT(mix->maximum(), Eq(100));
        EXPECT_THAT(mix->singleStep(), Eq(5));
        EXPECT_THAT(mix->value(), Eq(35));
        EXPECT_THAT(title->text().toStdString(), StrEq("Night Drive"));

        boost->setChecked(true);
        drive->setValue(8);
        voice->setCurrentIndex(1);
        mode->setCurrentIndex(0);
        ambienceKind->setCurrentIndex(1);
        mix->setValue(55);
        title->setText("Sunset Drive");
        QCoreApplication::processEvents();
        executor.runAll();
        QCoreApplication::processEvents();

        ASSERT_THAT(script->applyCalls, Eq(1));
        ASSERT_THAT(script->appliedBatches.size(), Eq(1));
        const auto& batch = script->appliedBatches.front();
        EXPECT_THAT(batch.size(), Eq(7));

        const auto* boostChange = findChange(batch, "input.boost");
        ASSERT_THAT(boostChange, NotNull());
        const auto* boostValue = std::get_if<BooleanValue>(&boostChange->value);
        ASSERT_THAT(boostValue, NotNull());
        EXPECT_TRUE(boostValue->value);

        const auto* driveChange = findChange(batch, "input.drive");
        ASSERT_THAT(driveChange, NotNull());
        const auto* driveValue = std::get_if<IntegerValue>(&driveChange->value);
        ASSERT_THAT(driveValue, NotNull());
        EXPECT_THAT(driveValue->value, Eq(8));

        const auto* voiceChange = findChange(batch, "input.voice");
        ASSERT_THAT(voiceChange, NotNull());
        const auto* voiceValue = std::get_if<ChoiceValue>(&voiceChange->value);
        ASSERT_THAT(voiceValue, NotNull());
        EXPECT_THAT(voiceValue->choice, StrEq("crunch"));

        const auto* modeChange = findChange(batch, "tone.mode");
        ASSERT_THAT(modeChange, NotNull());
        const auto* modeValue = std::get_if<ChoiceValue>(&modeChange->value);
        ASSERT_THAT(modeValue, NotNull());
        EXPECT_THAT(modeValue->choice, StrEq("modern"));

        const auto* ambienceChange = findChange(batch, "ambience.kind");
        ASSERT_THAT(ambienceChange, NotNull());
        const auto* ambienceValue = std::get_if<ChoiceValue>(&ambienceChange->value);
        ASSERT_THAT(ambienceValue, NotNull());
        EXPECT_THAT(ambienceValue->choice, StrEq("hall"));

        const auto* mixChange = findChange(batch, "ambience.mix");
        ASSERT_THAT(mixChange, NotNull());
        const auto* mixChangeValue = std::get_if<IntegerValue>(&mixChange->value);
        ASSERT_THAT(mixChangeValue, NotNull());
        EXPECT_THAT(mixChangeValue->value, Eq(55));

        const auto* titleChange = findChange(batch, "patch.title");
        ASSERT_THAT(titleChange, NotNull());
        const auto* titleValue = std::get_if<TextValue>(&titleChange->value);
        ASSERT_THAT(titleValue, NotNull());
        EXPECT_THAT(titleValue->text, StrEq("Sunset Drive"));

        const auto snapshot = session.snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::ready));
        EXPECT_TRUE(snapshot.unappliedChanges.empty());

        auto* diagnostics = window.findChild<QLabel*>("diagnosticsIndicator");
        ASSERT_THAT(diagnostics, NotNull());
        EXPECT_FALSE(diagnostics->isHidden());
        EXPECT_THAT(diagnostics->text().toStdString(), StrEq("Skipped items: 1"));
        auto* pending = window.findChild<QLabel*>("pendingIndicator");
        ASSERT_THAT(pending, NotNull());
        EXPECT_FALSE(pending->isHidden());
        EXPECT_THAT(pending->text().toStdString(), StrEq("Applied"));
        auto* statusBar = window.findChild<QStatusBar*>("statusBar");
        ASSERT_THAT(statusBar, NotNull());
        EXPECT_THAT(statusBar->currentMessage().toStdString(), StrEq("Connected"));
    }


    TEST(ExtensibilityTest, applicationAndUiHaveNoMustangSpecificBranches)
    {
        const std::filesystem::path sourceRoot{sourceDir};

        const std::vector<std::string> applicationMarkers{
            "Mustang",
            "mustang",
            "0x1ed8",
            "FxSlot",
            "amp_settings",
            "fx_pedal_settings",
            "Packet",
            "id.family",
            "profile.id",
            "ProfileId"};
        std::vector<std::string> applicationViolations = findOffendingLines(sourceRoot / "src" / "app", applicationMarkers);
        appendViolations(applicationViolations, findOffendingLines(sourceRoot / "include" / "app", applicationMarkers));

        const std::vector<std::string> uiIdentityMarkers{
            "id.family",
            "profile.id",
            "ProfileId",
            "DeviceModel",
            "isV2",
            "ampNames",
            "\"mustang\"",
            "\"Mustang\""};
        std::vector<std::string> uiViolations = findOffendingLines(sourceRoot / "src" / "ui", uiIdentityMarkers);
        appendViolations(uiViolations, findOffendingLines(sourceRoot / "include" / "ui", uiIdentityMarkers));

        const std::vector<std::string> profileViewMarkers{
            "Mustang",
            "mustang",
            "FxSlot",
            "amp_settings",
            "fx_pedal_settings",
            "Packet",
            "\"amps\"",
            "\"effects\"",
            "\"cabinets\"",
            "knob",
            "preset."};
        std::vector<std::string> profileViewViolations = findOffendingLinesInFile(sourceRoot / "src" / "ui" / "ProfileView.cpp", profileViewMarkers);
        appendViolations(profileViewViolations, findOffendingLinesInFile(sourceRoot / "include" / "ui" / "ProfileView.h", profileViewMarkers));

        for (const auto& violation : applicationViolations)
        {
            ADD_FAILURE() << "Application Mustang-specific reference: " << violation;
        }
        for (const auto& violation : uiViolations)
        {
            ADD_FAILURE() << "UI family identity branch: " << violation;
        }
        for (const auto& violation : profileViewViolations)
        {
            ADD_FAILURE() << "ProfileView Mustang-specific reference: " << violation;
        }
    }
}


int main(int argc, char** argv)
{
    testing::InitGoogleMock(&argc, argv);
    QApplication app{argc, argv};
    static_cast<void>(app);
    return RUN_ALL_TESTS();
}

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

#include "ui/mainwindow.h"
#include "ui/SessionStateAdapter.h"
#include "ui/ProfileView.h"
#include "ui/amplifier.h"
#include "ui/effect.h"
#include "ui_mainwindow.h"
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStringList>
#include <algorithm>
#include <array>
#include <utility>

namespace plug
{
    namespace
    {
        QString errorCategory(core::ErrorKind kind)
        {
            switch (kind)
            {
                case core::ErrorKind::cancelled:
                    return QStringLiteral("Cancelled");
                case core::ErrorKind::timeout:
                    return QStringLiteral("Timeout");
                case core::ErrorKind::disconnected:
                    return QStringLiteral("Disconnected");
                case core::ErrorKind::transport:
                    return QStringLiteral("Transport error");
                case core::ErrorKind::malformedResponse:
                    return QStringLiteral("Malformed response");
                case core::ErrorKind::protocolRejected:
                    return QStringLiteral("Protocol rejected");
                case core::ErrorKind::unsupportedOperation:
                    return QStringLiteral("Unsupported operation");
                case core::ErrorKind::unsupportedDevice:
                    return QStringLiteral("Unsupported device");
                case core::ErrorKind::internal:
                    return QStringLiteral("Internal error");
            }
            return QStringLiteral("Error");
        }


        QString formatError(const core::Error& error)
        {
            const QString category = errorCategory(error.kind);
            const QString message = QString::fromStdString(error.message);
            return message.isEmpty() ? category : QStringLiteral("%1: %2").arg(category, message);
        }


        std::string choiceValue(const core::DeviceState& state, std::string_view key)
        {
            const auto* control = core::findControl(state, key);
            if (control == nullptr)
            {
                return {};
            }
            if (const auto* value = std::get_if<core::ChoiceValue>(&control->value))
            {
                return value->choice;
            }
            return {};
        }


        int integerValue(const core::DeviceState& state, std::string_view key, int fallback = 0)
        {
            const auto* control = core::findControl(state, key);
            if (control == nullptr)
            {
                return fallback;
            }
            if (const auto* value = std::get_if<core::IntegerValue>(&control->value))
            {
                return value->value;
            }
            return fallback;
        }


        bool booleanValue(const core::DeviceState& state, std::string_view key, bool fallback = true)
        {
            const auto* control = core::findControl(state, key);
            if (control == nullptr)
            {
                return fallback;
            }
            if (const auto* value = std::get_if<core::BooleanValue>(&control->value))
            {
                return value->value;
            }
            return fallback;
        }


        std::uint8_t slotNumber(const std::string& id, std::size_t fallback)
        {
            if (!id.empty())
            {
                unsigned int value = 0;
                bool valid = true;
                for (const char character : id)
                {
                    if (character < '0' || character > '9')
                    {
                        valid = false;
                        break;
                    }
                    value = (value * 10U) + static_cast<unsigned int>(character - '0');
                }
                if (valid && value <= 7U)
                {
                    return static_cast<std::uint8_t>(value);
                }
            }
            return static_cast<std::uint8_t>(fallback <= 7U ? fallback : 0U);
        }


        EffectControlState effectStateForSlot(const core::DeviceState& state, const std::string& slotId)
        {
            EffectControlState result;
            result.slotId = slotId;
            result.modelId = "empty";

            for (const auto& section : state.sections)
            {
                if (!section.key.starts_with("effect."))
                {
                    continue;
                }
                const auto prefix = section.key + ".";
                if (choiceValue(state, prefix + "slot") != slotId)
                {
                    continue;
                }
                result.modelId = choiceValue(state, prefix + "model");
                result.enabled = booleanValue(state, prefix + "enabled", true);
                for (std::size_t index = 0; index < result.knobs.size(); ++index)
                {
                    result.knobs[index] = static_cast<unsigned char>(integerValue(state, prefix + "knob" + std::to_string(index + 1)));
                }
                return result;
            }

            return result;
        }


        std::size_t effectIndexForSlot(const core::DeviceState& state, const std::string& slotId)
        {
            const auto limit = state.sections.size() + 1;
            for (std::size_t index = 0; index < limit; ++index)
            {
                const auto prefix = "effect." + std::to_string(index) + ".";
                if (core::findControl(state, prefix + "slot") == nullptr)
                {
                    break;
                }
                if (choiceValue(state, prefix + "slot") == slotId)
                {
                    return index;
                }
            }

            for (std::size_t index = 0; index < limit; ++index)
            {
                const auto prefix = "effect." + std::to_string(index) + ".";
                if (core::findControl(state, prefix + "slot") == nullptr)
                {
                    break;
                }
                if (choiceValue(state, prefix + "model") == "empty")
                {
                    return index;
                }
            }

            return 0;
        }


        std::vector<core::ControlChange> effectChangesForState(const core::DeviceState& state, const EffectControlState& effect)
        {
            const auto index = effectIndexForSlot(state, effect.slotId);
            const auto prefix = "effect." + std::to_string(index) + ".";

            std::vector<core::ControlChange> changes;
            changes.reserve(9);
            changes.push_back(core::ControlChange{prefix + "slot", core::ChoiceValue{effect.slotId}});
            changes.push_back(core::ControlChange{prefix + "enabled", core::BooleanValue{effect.enabled}});
            changes.push_back(core::ControlChange{prefix + "model", core::ChoiceValue{effect.modelId}});
            for (std::size_t knob = 0; knob < effect.knobs.size(); ++knob)
            {
                changes.push_back(core::ControlChange{prefix + "knob" + std::to_string(knob + 1), core::IntegerValue{effect.knobs[knob]}});
            }
            return changes;
        }
    }


    MainWindow::MainWindow(app::ApplicationSession& sessionReference, QWidget* parent)
        : QMainWindow(parent),
          ui(std::make_unique<Ui::MainWindow>()),
          session(sessionReference)
    {
        ui->setupUi(this);

        pendingIndicator = new QLabel(this);
        pendingIndicator->setObjectName("pendingIndicator");
        pendingIndicator->setVisible(false);
        ui->statusBar->addPermanentWidget(pendingIndicator);

        diagnosticsIndicator = new QLabel(this);
        diagnosticsIndicator->setObjectName("diagnosticsIndicator");
        diagnosticsIndicator->setVisible(false);
        ui->statusBar->addPermanentWidget(diagnosticsIndicator);

        // create child objects
        amp = new Amplifier(this);
        profileView = new ProfileView(this);
        profileView->setObjectName("profileView");
        profileView->setVisible(false);
        profileView->setControlChangeHandler([this](core::ControlChange change)
                                             {
                                                 if (applyingSnapshot || !isConnected())
                                                 {
                                                     return;
                                                 }
                                                 session.submitControlChange(std::move(change)); });
        profileScrollArea = new QScrollArea(this);
        profileScrollArea->setObjectName("profileScrollArea");
        profileScrollArea->setWidgetResizable(true);
        profileScrollArea->setMinimumHeight(140);
        profileScrollArea->setWidget(profileView);
        profileScrollArea->setVisible(false);
        ui->verticalLayout->addWidget(profileScrollArea);

        const std::array effectButtons{
            ui->EffectButton1,
            ui->EffectButton2,
            ui->EffectButton3,
            ui->EffectButton4,
            ui->FxEffectButton1,
            ui->FxEffectButton2,
            ui->FxEffectButton3,
            ui->FxEffectButton4};
        for (auto* button : effectButtons)
        {
            button->setMinimumWidth(std::max(75, button->sizeHint().width()));
        }
        if (ui->centralWidget != nullptr && ui->centralWidget->layout() != nullptr)
        {
            ui->centralWidget->layout()->activate();
        }
        if (layout() != nullptr)
        {
            layout()->activate();
        }
        resize(std::max(width(), minimumSizeHint().width()), height());

        // connect buttons to slots
        connect(ui->Amplifier, SIGNAL(clicked()), amp, SLOT(showAndActivate()));
        connect(ui->EffectButton1, &QPushButton::clicked, this, [this]
                { showEffect(0); });
        connect(ui->EffectButton2, &QPushButton::clicked, this, [this]
                { showEffect(1); });
        connect(ui->EffectButton3, &QPushButton::clicked, this, [this]
                { showEffect(2); });
        connect(ui->EffectButton4, &QPushButton::clicked, this, [this]
                { showEffect(3); });
        connect(ui->FxEffectButton1, &QPushButton::clicked, this, [this]
                { showEffect(4); });
        connect(ui->FxEffectButton2, &QPushButton::clicked, this, [this]
                { showEffect(5); });
        connect(ui->FxEffectButton3, &QPushButton::clicked, this, [this]
                { showEffect(6); });
        connect(ui->FxEffectButton4, &QPushButton::clicked, this, [this]
                { showEffect(7); });
        connect(ui->actionConnect, SIGNAL(triggered()), this, SLOT(connectDevice()));
        connect(ui->actionDisconnect, SIGNAL(triggered()), this, SLOT(disconnectDevice()));
        connect(ui->actionRetry, SIGNAL(triggered()), this, SLOT(retryPendingChanges()));
        connect(ui->actionReload, SIGNAL(triggered()), this, SLOT(reloadDevice()));
        connect(ui->actionExit, SIGNAL(triggered()), this, SLOT(close()));
        connect(ui->actionAbout, SIGNAL(triggered()), this, SLOT(about()));

        QShortcut* showamp = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_A), this, nullptr, nullptr, Qt::ApplicationShortcut);
        connect(showamp, &QShortcut::activated, this, [this]
                { show_amp(); });

        // shortcut to activate buttons
        QShortcut* shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), this);
        connect(shortcut, &QShortcut::activated, this, [this]
                { enable_buttons(); });

        session.setListener(app::ApplicationListener{
            [this](const app::SessionSnapshot& snapshot)
            {
                QMetaObject::invokeMethod(this, [this, snapshot]
                                          { presentSnapshot(snapshot); }, Qt::QueuedConnection);
            },
            [this](const app::SessionProgress& progress)
            {
                const auto step = progress.update.step;
                QMetaObject::invokeMethod(this, [this, step]
                                          {
                    if (!step.empty() && sessionSnapshot.state != app::ConnectionState::disconnecting && sessionSnapshot.state != app::ConnectionState::disconnected)
                    {
                        ui->statusBar->showMessage(QString::fromStdString(step));
                    } }, Qt::QueuedConnection);
            },
            [this](const app::OperationResult& result)
            {
                const auto error = result.status.isSuccess() ? std::optional<core::Error>{} : std::optional<core::Error>{result.status.error()};
                QMetaObject::invokeMethod(this, [this, error]
                                          {
                    if (error.has_value())
                    {
                        ui->statusBar->showMessage(formatError(*error), 5000);
                    } }, Qt::QueuedConnection);
            }});

        // no automatic connection on startup; explicit Connect action only
        presentSnapshot(session.snapshot());
    }

    MainWindow::~MainWindow()
    {
        session.setListener({});
        for (auto* shortcut : effectShortcuts)
        {
            delete shortcut;
        }
        effectShortcuts.clear();
        for (auto* effect : effectComponents)
        {
            delete effect;
        }
        effectComponents.clear();
    }

    void MainWindow::about()
    {
        const QString title{tr("About %1").arg(QCoreApplication::applicationName())};
        const QString text{tr("<center>"
                              "<h2>%1</h2>"
                              "<i>v%2</i>"
                              "<p>%1 is a GPLv3 licensed program designed as a replacement for Fender FUSE to operate Fender Mustang amplifier and possibly some other models.</p>"
                              "<p><a href=\"https://github.com/offa/plug/\">Plug (GitHub)</a> / <a href=\"https://gitlab.com/offa/plug/\">Plug (GitLab)</a></p>"
                              "<hr>"
                              "<p>Copyright © 2017-2026 offa</p>"
                              "<p>Copyright © 2010-2016 piorekf <piorek@piorekf.org></p>"
                              "<p>License: <a href=\"https://www.gnu.org/licenses/gpl.txt\">GPLv3</a></p>"
                              "</center>")
                               .arg(QCoreApplication::applicationName(),
                                    QCoreApplication::applicationVersion())};

        QMessageBox::about(this, title, text);
    }


    void MainWindow::connectDevice()
    {
        session.connect();
    }

    void MainWindow::disconnectDevice()
    {
        session.disconnect();
    }


    void MainWindow::retryPendingChanges()
    {
        session.retryPendingChanges();
    }


    void MainWindow::reloadDevice()
    {
        session.reload();
    }


    void MainWindow::presentSnapshot(const app::SessionSnapshot& snapshot)
    {
        sessionSnapshot = snapshot;
        updatePendingIndicator(snapshot);
        updateDiagnostics(snapshot);

        switch (snapshot.state)
        {
            case app::ConnectionState::disconnected:
                stateLoaded = false;
                loadedSession = 0;
                ui->statusBar->showMessage(tr("Disconnected"), 5000);
                setWindowTitle(tr("PLUG"));
                setAccessibleName(tr("Main window: NONE"));
                ui->actionConnect->setEnabled(true);
                ui->actionDisconnect->setEnabled(false);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(false);
                setEditingEnabled(false);
                break;

            case app::ConnectionState::connecting:
                stateLoaded = false;
                ui->statusBar->showMessage(tr("Connecting..."));
                ui->actionConnect->setEnabled(false);
                ui->actionDisconnect->setEnabled(true);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(false);
                setEditingEnabled(false);
                break;

            case app::ConnectionState::loading:
                stateLoaded = false;
                ui->statusBar->showMessage(tr("Loading device state..."));
                ui->actionConnect->setEnabled(false);
                ui->actionDisconnect->setEnabled(true);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(false);
                setEditingEnabled(false);
                break;

            case app::ConnectionState::ready:
                applyReadySnapshot(snapshot);
                ui->statusBar->showMessage(tr("Connected"), 3000);
                ui->actionConnect->setEnabled(false);
                ui->actionDisconnect->setEnabled(true);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(true);
                setEditingEnabled(true);
                break;

            case app::ConnectionState::applying:
                ui->statusBar->showMessage(tr("Applying changes..."));
                ui->actionConnect->setEnabled(false);
                ui->actionDisconnect->setEnabled(true);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(false);
                setEditingEnabled(true);
                break;

            case app::ConnectionState::disconnecting:
                ui->statusBar->showMessage(tr("Disconnecting..."));
                ui->actionConnect->setEnabled(false);
                ui->actionDisconnect->setEnabled(false);
                ui->actionRetry->setEnabled(false);
                ui->actionReload->setEnabled(false);
                setEditingEnabled(false);
                break;

            case app::ConnectionState::error:
            {
                stateLoaded = false;
                const QString errorMessage = snapshot.lastError.has_value() ? formatError(*snapshot.lastError) : tr("Unknown error");
                ui->statusBar->showMessage(errorMessage, 5000);
                ui->actionConnect->setEnabled(true);
                ui->actionDisconnect->setEnabled(snapshot.session != 0);
                ui->actionRetry->setEnabled(!snapshot.unappliedChanges.empty());
                ui->actionReload->setEnabled(snapshot.session != 0 && snapshot.deviceState.has_value());
                setEditingEnabled(false);
                break;
            }
        }
    }

    void MainWindow::configureEffectWindows(const core::DeviceProfile& profile)
    {
        for (auto* shortcut : effectShortcuts)
        {
            delete shortcut;
        }
        effectShortcuts.clear();
        for (auto* effect : effectComponents)
        {
            delete effect;
        }
        effectComponents.clear();

        const auto& slotDescriptors = profile.slotDescriptors;
        const bool hasEffectCatalog = core::findChoiceCatalog(profile, "effects") != nullptr;
        const std::size_t slotCount = hasEffectCatalog ? slotDescriptors.size() : 0;
        for (std::size_t index = 0; index < slotCount && index < 8; ++index)
        {
            auto* effect = new Effect{this, FxSlot{slotNumber(slotDescriptors[index].id, index)}};
            effect->setObjectName(QString("Effect%1").arg(QString::fromStdString(slotDescriptors[index].id)));
            effect->configureProfile(profile);
            effectComponents.push_back(effect);

            auto* shortcut = new QShortcut(QKeySequence(Qt::CTRL | (Qt::Key_1 + static_cast<int>(index))), this, nullptr, nullptr, Qt::ApplicationShortcut);
            connect(shortcut, &QShortcut::activated, this, [this, index]
                    { showEffect(static_cast<std::uint8_t>(index)); });
            effectShortcuts.push_back(shortcut);
        }

        const std::array buttons{
            ui->EffectButton1,
            ui->EffectButton2,
            ui->EffectButton3,
            ui->EffectButton4,
            ui->FxEffectButton1,
            ui->FxEffectButton2,
            ui->FxEffectButton3,
            ui->FxEffectButton4};
        for (std::size_t index = 0; index < buttons.size(); ++index)
        {
            buttons[index]->setMinimumWidth(0);
            const bool available = index < slotCount;
            buttons[index]->setVisible(available);
            if (available)
            {
                const QString label = QString::fromStdString(slotDescriptors[index].label);
                buttons[index]->setText(label);
                buttons[index]->setAccessibleName(label);
                buttons[index]->setMinimumWidth(std::max(75, buttons[index]->sizeHint().width()));
            }
        }
        ui->labelFxLoop->setVisible(slotCount > 4);
    }


    void MainWindow::applyReadySnapshot(const app::SessionSnapshot& snapshot)
    {
        if (!snapshot.profile.has_value() || !snapshot.deviceState.has_value())
        {
            return;
        }
        const bool hasDedicatedControls = core::findChoiceCatalog(*snapshot.profile, "amps") != nullptr
                                          || core::findChoiceCatalog(*snapshot.profile, "effects") != nullptr;
        const bool showGenericProfile = !hasDedicatedControls;

        if (stateLoaded && snapshot.session == loadedSession)
        {
            if (snapshot.unappliedChanges.empty() && showGenericProfile)
            {
                profileView->setState(*snapshot.deviceState);
            }
            return;
        }

        applyingSnapshot = true;
        amp->configureProfile(*snapshot.profile);
        ui->Amplifier->setVisible(core::findChoiceCatalog(*snapshot.profile, "amps") != nullptr);
        configureEffectWindows(*snapshot.profile);
        amp->loadState(*snapshot.deviceState);
        profileScrollArea->setVisible(showGenericProfile);
        profileView->setVisible(showGenericProfile);
        if (showGenericProfile)
        {
            profileView->setProfile(*snapshot.profile);
            profileView->setState(*snapshot.deviceState);
        }

        for (auto* component : effectComponents)
        {
            const auto slotId = component->getControlState().slotId;
            component->loadControlState(effectStateForSlot(*snapshot.deviceState, slotId));
        }

        current_name = QString::fromStdString(plug::ui::presetName(*snapshot.deviceState));
        const QString deviceName = QString::fromStdString(snapshot.profile->displayName);
        if (current_name.isEmpty())
        {
            if (deviceName.isEmpty())
            {
                setWindowTitle(tr("PLUG: NONE"));
                setAccessibleName(tr("Main window: NONE"));
            }
            else
            {
                setWindowTitle(tr("PLUG - %1").arg(deviceName));
                setAccessibleName(QString(tr("Main window: %1")).arg(deviceName));
            }
        }
        else
        {
            setWindowTitle(tr("PLUG - %1: %2").arg(deviceName, current_name));
            setAccessibleName(QString(tr("Main window: %1")).arg(current_name));
        }

        stateLoaded = true;
        loadedSession = snapshot.session;
        applyingSnapshot = false;
    }

    void MainWindow::updatePendingIndicator(const app::SessionSnapshot& snapshot)
    {
        if (pendingIndicator == nullptr)
        {
            return;
        }

        if (!snapshot.unappliedChanges.empty())
        {
            pendingIndicator->setText(tr("Pending changes: %1").arg(static_cast<int>(snapshot.unappliedChanges.size())));
            pendingIndicator->setVisible(true);
        }
        else if (snapshot.state == app::ConnectionState::applying)
        {
            pendingIndicator->setText(tr("Applying..."));
            pendingIndicator->setVisible(true);
        }
        else if (snapshot.state == app::ConnectionState::ready)
        {
            pendingIndicator->setText(tr("Applied"));
            pendingIndicator->setVisible(true);
        }
        else
        {
            pendingIndicator->clear();
            pendingIndicator->setVisible(false);
        }
    }


    void MainWindow::updateDiagnostics(const app::SessionSnapshot& snapshot)
    {
        if (diagnosticsIndicator == nullptr)
        {
            return;
        }

        if (snapshot.state == app::ConnectionState::disconnected || snapshot.state == app::ConnectionState::connecting || snapshot.state == app::ConnectionState::loading || snapshot.state == app::ConnectionState::disconnecting || !snapshot.deviceState.has_value() || snapshot.deviceState->diagnostics.empty())
        {
            diagnosticsIndicator->clear();
            diagnosticsIndicator->setToolTip(QString{});
            diagnosticsIndicator->setVisible(false);
            return;
        }

        const auto& diagnostics = snapshot.deviceState->diagnostics;
        diagnosticsIndicator->setText(tr("Skipped items: %1").arg(static_cast<int>(diagnostics.size())));
        QStringList details;
        for (const auto& diagnostic : diagnostics)
        {
            QString line = QString::fromStdString(diagnostic.code);
            if (diagnostic.control.has_value())
            {
                line += QStringLiteral(" [%1]").arg(QString::fromStdString(*diagnostic.control));
            }
            if (!diagnostic.message.empty())
            {
                line += QStringLiteral(": %1").arg(QString::fromStdString(diagnostic.message));
            }
            details.append(line);
        }
        diagnosticsIndicator->setToolTip(details.join(QStringLiteral("\n")));
        diagnosticsIndicator->setVisible(true);
    }


    void MainWindow::setEditingEnabled(bool enabled)
    {
        amp->enable_set_button(enabled);
        if (profileView != nullptr)
        {
            profileView->setEnabled(enabled);
        }
        std::for_each(effectComponents.cbegin(), effectComponents.cend(), [enabled](const auto& effect)
                      { effect->enable_set_button(enabled); });
    }

    void MainWindow::showUnavailable(const QString& message)
    {
        ui->statusBar->showMessage(message, 5000);
    }

    bool MainWindow::isConnected() const noexcept
    {
        return sessionSnapshot.state == app::ConnectionState::ready || sessionSnapshot.state == app::ConnectionState::applying;
    }

    void MainWindow::submitEffect(const EffectControlState& effect)
    {
        if (applyingSnapshot || !isConnected())
        {
            return;
        }

        const auto snapshot = session.snapshot();
        if (!snapshot.profile.has_value() || !snapshot.deviceState.has_value())
        {
            return;
        }

        session.submitControlChanges(effectChangesForState(*snapshot.deviceState, effect));
    }


    // pass the message to the session
    void MainWindow::set_effect(fx_pedal_settings pedal)
    {
        submitEffect(EffectControlState{std::to_string(pedal.slot.id()), plug::ui::effectChoice(pedal.effect_num), {pedal.knob1, pedal.knob2, pedal.knob3, pedal.knob4, pedal.knob5, pedal.knob6}, pedal.enabled});
    }


    void MainWindow::submitAmpChanges(std::vector<core::ControlChange> changes)
    {
        if (applyingSnapshot || !isConnected())
        {
            return;
        }

        const auto snapshot = session.snapshot();
        if (!snapshot.profile.has_value() || !snapshot.deviceState.has_value())
        {
            return;
        }

        session.submitControlChanges(std::move(changes));
    }


    void MainWindow::set_amplifier(amp_settings amplifier)
    {
        if (applyingSnapshot || !isConnected())
        {
            return;
        }

        const auto snapshot = session.snapshot();
        if (!snapshot.profile.has_value() || !snapshot.deviceState.has_value())
        {
            return;
        }

        session.submitControlChanges(plug::ui::ampChanges(*snapshot.profile, amplifier));
    }

    void MainWindow::save_on_amp(char* name, int slot)
    {
        static_cast<void>(name);
        static_cast<void>(slot);
        showUnavailable(tr("Saving to amplifier is not available."));
    }

    void MainWindow::load_from_amp(int slot)
    {
        static_cast<void>(slot);
        showUnavailable(tr("Loading from amplifier is not available."));
    }

    // activate buttons
    void MainWindow::enable_buttons()
    {
        setEditingEnabled(isConnected());
    }

    void MainWindow::change_name(int slot, QString* name)
    {
        static_cast<void>(slot);
        static_cast<void>(name);
    }

    void MainWindow::set_index(int value)
    {
        static_cast<void>(value);
    }

    void MainWindow::save_effects(int slot, char* name, int fx_num, bool mod, bool dly, bool rev)
    {
        static_cast<void>(slot);
        static_cast<void>(name);
        static_cast<void>(fx_num);
        static_cast<void>(mod);
        static_cast<void>(dly);
        static_cast<void>(rev);
        showUnavailable(tr("Saving effects is not available."));
    }

    void MainWindow::loadfile(QString filename)
    {
        static_cast<void>(filename);
        showUnavailable(tr("Loading from file is not available."));
    }

    void MainWindow::get_settings(amp_settings* amplifier_settings, std::vector<fx_pedal_settings>& fx_settings)
    {
        if (amplifier_settings != nullptr)
        {
            amp->get_settings(amplifier_settings);
        }

        fx_settings = std::vector<fx_pedal_settings>{};

        std::for_each(effectComponents.cbegin(), effectComponents.cend(), [&fx_settings](const auto& comp)
                      { fx_settings.push_back(comp->getSettings()); });
    }

    void MainWindow::change_title(const QString& name)
    {
        current_name = name;

        if (current_name.isEmpty())
        {
            setWindowTitle(QString(tr("PLUG: NONE")));
            setAccessibleName(QString(tr("Main window: NONE")));
        }
        else
        {
            setWindowTitle(QString(tr("PLUG: %1")).arg(current_name));
            setAccessibleName(QString(tr("Main window: %1")).arg(name));
        }
    }

    void MainWindow::showEffect(std::uint8_t slot)
    {
        if (slot >= effectComponents.size())
        {
            return;
        }
        auto* comp = effectComponents.at(slot);

        if (!comp->isVisible())
        {
            comp->show();
        }
        comp->activateWindow();
    }


    void MainWindow::show_amp()
    {
        if (!amp->isVisible())
        {
            amp->show();
        }
        amp->activateWindow();
    }

    void MainWindow::show_library()
    {
        showUnavailable(tr("Library view is not available."));
    }

    void MainWindow::update_firmware()
    {
        showUnavailable(tr("Firmware update is not available."));
    }

    void MainWindow::show_default_effects()
    {
        showUnavailable(tr("Default effects are not available."));
    }

    void MainWindow::empty_other(const std::string& modelId, Effect* caller)
    {
        if (applyingSnapshot)
        {
            return;
        }

        const auto snapshot = session.snapshot();
        if (!snapshot.profile.has_value())
        {
            return;
        }
        const auto* effects = core::findChoiceCatalog(*snapshot.profile, "effects");
        const auto* selected = effects == nullptr ? nullptr : core::findChoice(*effects, modelId);
        if (selected == nullptr || selected->group.empty())
        {
            return;
        }

        for (auto* component : effectComponents)
        {
            if (component == caller)
            {
                continue;
            }
            const auto state = component->getControlState();
            const auto* other = core::findChoice(*effects, state.modelId);
            if (other != nullptr && other->group == selected->group)
            {
                component->choose_fx(0);
                component->send_fx();
            }
        }
    }

    void MainWindow::loadPreset(std::size_t number)
    {
        static_cast<void>(number);
    }

}

#include "ui/moc_mainwindow.moc"

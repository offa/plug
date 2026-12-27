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

#pragma once

#include "app/ApplicationSession.h"
#include "core/Control.h"
#include "core/Profile.h"
#include "data_structs.h"
#include <QMainWindow>
#include <QString>
#include <memory>
#include <string>
#include <vector>

class QLabel;
class QScrollArea;
class QShortcut;

namespace Ui
{
    class MainWindow;
}

namespace plug
{
    struct EffectControlState;
    class Effect;
    class Amplifier;
    class ProfileView;
}


namespace plug
{

    class MainWindow : public QMainWindow
    {
        Q_OBJECT

    public:
        explicit MainWindow(app::ApplicationSession& sessionReference, QWidget* parent = nullptr);
        MainWindow(const MainWindow&) = delete;
        ~MainWindow() override;

        MainWindow& operator=(const MainWindow&) = delete;

        void submitAmpChanges(std::vector<core::ControlChange> changes);
        void submitEffect(const EffectControlState& state);
        void empty_other(const std::string& modelId, Effect* caller);

    public slots:
        void connectDevice();
        void disconnectDevice();
        void retryPendingChanges();
        void reloadDevice();
        void set_effect(fx_pedal_settings);
        void set_amplifier(amp_settings);
        void save_on_amp(char*, int);
        void load_from_amp(int);
        void enable_buttons();
        void change_name(int, QString*);
        void save_effects(int, char*, int, bool, bool, bool);
        void set_index(int);
        void loadfile(QString filename = QString());
        void get_settings(amp_settings*, std::vector<fx_pedal_settings>&);
        void change_title(const QString&);
        void update_firmware();

    private:
        void presentSnapshot(const app::SessionSnapshot& snapshot);
        void applyReadySnapshot(const app::SessionSnapshot& snapshot);
        void configureEffectWindows(const core::DeviceProfile& profile);
        void updatePendingIndicator(const app::SessionSnapshot& snapshot);
        void updateDiagnostics(const app::SessionSnapshot& snapshot);
        void setEditingEnabled(bool enabled);
        void showUnavailable(const QString& message);
        [[nodiscard]] bool isConnected() const noexcept;

        const std::unique_ptr<Ui::MainWindow> ui;

        QString current_name;
        app::ApplicationSession& session;
        app::SessionSnapshot sessionSnapshot;
        app::SessionId loadedSession{0};
        bool stateLoaded{false};
        bool applyingSnapshot{false};
        Amplifier* amp;
        ProfileView* profileView{nullptr};
        QScrollArea* profileScrollArea{nullptr};
        QLabel* pendingIndicator{nullptr};
        QLabel* diagnosticsIndicator{nullptr};
        std::vector<Effect*> effectComponents;
        std::vector<QShortcut*> effectShortcuts;

    private slots:
        void about();
        void showEffect(std::uint8_t slot);
        void show_amp();
        void show_library();
        void show_default_effects();
        void loadPreset(std::size_t number);
    };
}

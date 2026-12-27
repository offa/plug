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

#include "core/Control.h"
#include "core/Profile.h"
#include "data_structs.h"
#include "effects_enum.h"
#include "FxSlot.h"
#include <QMainWindow>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace Ui
{
    class Effect;
}

namespace plug
{
    struct EffectControlState
    {
        std::string slotId;
        std::string modelId;
        std::array<unsigned char, 6> knobs{};
        bool enabled{true};
    };


    class Effect : public QMainWindow
    {
        Q_OBJECT

    public:
        Effect(QWidget* parent, FxSlot fxSlot);
        Effect(const Effect&) = delete;
        ~Effect() override;

        void set_changed(bool);
        bool get_changed() const;

        fx_pedal_settings getSettings() const;
        EffectControlState getControlState() const;
        void configureProfile(const core::DeviceProfile& profile);
        void loadControlState(const EffectControlState& settings);

        Effect& operator=(const Effect&) = delete;

    private:
        void setTitleTexts(int slotNumber, const QString& name);
        void applyChoice(const core::Choice* choice, bool applyDefaults);
        void updateKnobState();
        void updateEnabledState();

        const std::unique_ptr<Ui::Effect> ui;
        FxSlot slot;
        core::DeviceProfile profile;
        std::string model_choice;
        std::array<unsigned char, 6> knobs{};
        std::array<bool, 6> knob_enabled{};
        bool enabled;
        bool changed;
        bool editingEnabled{true};
        bool suppressNotifications{false};
        QString temp1;
        QString temp2;

    public slots:
        // functions to set variables
        void set_knob1(int);
        void set_knob2(int);
        void set_knob3(int);
        void set_knob4(int);
        void set_knob5(int);
        void set_knob6(int);
        void choose_fx(int);
        void off_switch(bool);
        void setEditingEnabled(bool);

        // send settings to the amplifier
        void send_fx();

        void load(fx_pedal_settings);

        void showAndActivate();
    };
}

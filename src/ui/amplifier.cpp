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

#include "ui/amplifier.h"
#include "ui/mainwindow.h"
#include "ui/SessionStateAdapter.h"
#include "ui_amplifier.h"
#include "ui/amp_advanced.h"
#include <QVariant>
#include <QShortcut>
#include <QComboBox>
#include <QLabel>
#include <QDial>
#include <QSpinBox>
#include <algorithm>
#include <string_view>
#include <utility>

namespace plug
{
    namespace
    {
        void applyBasicControl(const core::DeviceProfile& profile, std::string_view key, QDial* dial, QSpinBox* spinBox, QLabel* label)
        {
            const auto* control = core::findControl(profile, key);
            if (control == nullptr)
            {
                return;
            }
            if (label != nullptr)
            {
                label->setText(QString::fromStdString(control->label));
            }
            if (control->range.has_value())
            {
                dial->setMaximum(control->range->maximum);
                dial->setMinimum(control->range->minimum);
                spinBox->setMaximum(control->range->maximum);
                spinBox->setMinimum(control->range->minimum);
            }
        }


        int integerControl(const core::DeviceState& state, std::string_view key, int fallback = 0)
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


        bool booleanControl(const core::DeviceState& state, std::string_view key, bool fallback = false)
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


        std::string choiceControl(const core::DeviceState& state, std::string_view key)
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
    }

    Amplifier::Amplifier(QWidget* parent)
        : QMainWindow(parent),
          ui(std::make_unique<Ui::Amplifier>()),
          advanced(std::make_unique<Amp_Advanced>(this)),
          amp_choice(),
          cabinet_choice(),
          gain(0),
          volume(0),
          treble(0),
          middle(0),
          bass(0),
          noise_gate(0),
          presence(128),
          gain2(128),
          master_vol(128),
          threshold(0),
          depth(128),
          bias(128),
          sag(1),
          usb_gain(0),
          changed(false),
          brightness(false)
    {
        ui->setupUi(this);

        connect(ui->advancedButton, &QPushButton::clicked, advanced.get(), &Amp_Advanced::open);
        choose_amp(0);

        connect(ui->comboBox, &QComboBox::currentIndexChanged, this, &Amplifier::choose_amp);
        connect(ui->dial, &QDial::valueChanged, this, &Amplifier::set_gain);
        connect(ui->dial_2, &QDial::valueChanged, this, &Amplifier::set_volume);
        connect(ui->dial_3, &QDial::valueChanged, this, &Amplifier::set_treble);
        connect(ui->dial_4, &QDial::valueChanged, this, &Amplifier::set_middle);
        connect(ui->dial_5, &QDial::valueChanged, this, &Amplifier::set_bass);
        connect(ui->setButton, &QPushButton::clicked, this, &Amplifier::send_amp);

        auto* closeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        connect(closeShortcut, &QShortcut::activated, this, &QWidget::close);
    }

    Amplifier::~Amplifier() = default;

    void Amplifier::configureProfile(const core::DeviceProfile& profileValue)
    {
        profile = profileValue;

        ui->comboBox->blockSignals(true);
        ui->comboBox->clear();
        if (const auto* amps = core::findChoiceCatalog(profile, "amps"); amps != nullptr)
        {
            for (const auto& choice : amps->choices)
            {
                ui->comboBox->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.id));
            }
        }
        ui->comboBox->setCurrentIndex(-1);
        ui->comboBox->blockSignals(false);

        advanced->configureProfile(profile);

        applyBasicControl(profile, "amp.gain", ui->dial, ui->spinBox, ui->label);
        applyBasicControl(profile, "amp.volume", ui->dial_2, ui->spinBox_2, ui->label_2);
        applyBasicControl(profile, "amp.treble", ui->dial_3, ui->spinBox_3, ui->label_3);
        applyBasicControl(profile, "amp.middle", ui->dial_4, ui->spinBox_4, ui->label_4);
        applyBasicControl(profile, "amp.bass", ui->dial_5, ui->spinBox_5, ui->label_5);

        amp_choice.clear();
        cabinet_choice.clear();
    }

    void Amplifier::loadState(const core::DeviceState& state)
    {
        suppressNotifications = true;
        changed = true;

        amp_choice = choiceControl(state, "amp.model");
        const int comboIndex = ui->comboBox->findData(QString::fromStdString(amp_choice));
        ui->comboBox->blockSignals(true);
        ui->comboBox->setCurrentIndex(comboIndex >= 0 ? comboIndex : 0);
        ui->comboBox->blockSignals(false);
        if (ui->comboBox->currentIndex() >= 0)
        {
            amp_choice = ui->comboBox->itemData(ui->comboBox->currentIndex()).toString().toStdString();
        }

        gain = static_cast<unsigned char>(integerControl(state, "amp.gain"));
        volume = static_cast<unsigned char>(integerControl(state, "amp.volume"));
        treble = static_cast<unsigned char>(integerControl(state, "amp.treble"));
        middle = static_cast<unsigned char>(integerControl(state, "amp.middle"));
        bass = static_cast<unsigned char>(integerControl(state, "amp.bass"));
        ui->dial->setValue(gain);
        ui->dial_2->setValue(volume);
        ui->dial_3->setValue(treble);
        ui->dial_4->setValue(middle);
        ui->dial_5->setValue(bass);

        cabinet_choice = choiceControl(state, "amp.cabinet");
        advanced->selectCabinet(cabinet_choice);
        advanced->change_noise_gate(integerControl(state, "amp.noiseGate"));
        advanced->set_master_vol(integerControl(state, "amp.masterVolume"));
        advanced->set_gain2(integerControl(state, "amp.gain2"));
        advanced->set_presence(integerControl(state, "amp.presence"));
        advanced->set_depth(integerControl(state, "amp.depth"));
        advanced->set_threshold(integerControl(state, "amp.threshold"));
        advanced->set_bias(integerControl(state, "amp.bias"));
        advanced->set_sag(integerControl(state, "amp.sag"));
        advanced->set_brightness(booleanControl(state, "amp.brightness"));
        advanced->set_usb_gain(integerControl(state, "amp.usbGain"));
        noise_gate = static_cast<unsigned char>(integerControl(state, "amp.noiseGate"));
        master_vol = static_cast<unsigned char>(integerControl(state, "amp.masterVolume"));
        gain2 = static_cast<unsigned char>(integerControl(state, "amp.gain2"));
        presence = static_cast<unsigned char>(integerControl(state, "amp.presence"));
        depth = static_cast<unsigned char>(integerControl(state, "amp.depth"));
        threshold = static_cast<unsigned char>(integerControl(state, "amp.threshold"));
        bias = static_cast<unsigned char>(integerControl(state, "amp.bias"));
        sag = static_cast<unsigned char>(integerControl(state, "amp.sag"));
        brightness = booleanControl(state, "amp.brightness");
        usb_gain = static_cast<unsigned char>(integerControl(state, "amp.usbGain"));

        const auto* amps = core::findChoiceCatalog(profile, "amps");
        const auto* selected = amps == nullptr ? nullptr : core::findChoice(*amps, amp_choice);
        const QString title = selected == nullptr ? tr("Amplifier") : tr("Amplifier: %1").arg(QString::fromStdString(selected->label));
        setWindowTitle(title);
        setAccessibleName(title);
        changed = false;
        suppressNotifications = false;
    }

    std::vector<core::ControlChange> Amplifier::currentChanges() const
    {
        return {
            core::ControlChange{"amp.model", core::ChoiceValue{amp_choice}},
            core::ControlChange{"amp.gain", core::IntegerValue{gain}},
            core::ControlChange{"amp.volume", core::IntegerValue{volume}},
            core::ControlChange{"amp.treble", core::IntegerValue{treble}},
            core::ControlChange{"amp.middle", core::IntegerValue{middle}},
            core::ControlChange{"amp.bass", core::IntegerValue{bass}},
            core::ControlChange{"amp.cabinet", core::ChoiceValue{cabinet_choice}},
            core::ControlChange{"amp.noiseGate", core::IntegerValue{noise_gate}},
            core::ControlChange{"amp.masterVolume", core::IntegerValue{master_vol}},
            core::ControlChange{"amp.gain2", core::IntegerValue{gain2}},
            core::ControlChange{"amp.presence", core::IntegerValue{presence}},
            core::ControlChange{"amp.threshold", core::IntegerValue{threshold}},
            core::ControlChange{"amp.depth", core::IntegerValue{depth}},
            core::ControlChange{"amp.bias", core::IntegerValue{bias}},
            core::ControlChange{"amp.sag", core::IntegerValue{sag}},
            core::ControlChange{"amp.brightness", core::BooleanValue{brightness}},
            core::ControlChange{"amp.usbGain", core::IntegerValue{usb_gain}},
        };
    }

    void Amplifier::publishChanges(std::vector<core::ControlChange> changes)
    {
        if (suppressNotifications || changes.empty())
        {
            return;
        }
        if (auto* window = dynamic_cast<MainWindow*>(parent()); window != nullptr)
        {
            window->submitAmpChanges(std::move(changes));
        }
    }

    void Amplifier::set_gain(int value)
    {
        gain = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.gain", core::IntegerValue{gain}}});
    }

    void Amplifier::set_volume(int value)
    {
        volume = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.volume", core::IntegerValue{volume}}});
    }

    void Amplifier::set_treble(int value)
    {
        treble = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.treble", core::IntegerValue{treble}}});
    }

    void Amplifier::set_middle(int value)
    {
        middle = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.middle", core::IntegerValue{middle}}});
    }

    void Amplifier::set_bass(int value)
    {
        bass = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.bass", core::IntegerValue{bass}}});
    }

    void Amplifier::set_cabinet(int value)
    {
        const auto choice = advanced->cabinetChoice(value);
        if (!choice.empty())
        {
            cabinet_choice = choice;
            changed = true;
            publishChanges({core::ControlChange{"amp.cabinet", core::ChoiceValue{cabinet_choice}}});
        }
    }

    void Amplifier::set_noise_gate(int value)
    {
        noise_gate = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.noiseGate", core::IntegerValue{noise_gate}}});
    }

    void Amplifier::set_presence(int value)
    {
        presence = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.presence", core::IntegerValue{presence}}});
    }

    void Amplifier::set_gain2(int value)
    {
        gain2 = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.gain2", core::IntegerValue{gain2}}});
    }

    void Amplifier::set_master_vol(int value)
    {
        master_vol = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.masterVolume", core::IntegerValue{master_vol}}});
    }

    void Amplifier::set_threshold(int value)
    {
        threshold = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.threshold", core::IntegerValue{threshold}}});
    }

    void Amplifier::set_depth(int value)
    {
        depth = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.depth", core::IntegerValue{depth}}});
    }

    void Amplifier::set_bias(int value)
    {
        bias = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.bias", core::IntegerValue{bias}}});
    }

    void Amplifier::set_sag(int value)
    {
        sag = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.sag", core::IntegerValue{sag}}});
    }

    void Amplifier::set_brightness(bool value)
    {
        brightness = value;
        changed = true;
        publishChanges({core::ControlChange{"amp.brightness", core::BooleanValue{brightness}}});
    }

    void Amplifier::set_usb_gain(int value)
    {
        usb_gain = static_cast<std::uint8_t>(value);
        changed = true;
        publishChanges({core::ControlChange{"amp.usbGain", core::IntegerValue{usb_gain}}});
    }

    void Amplifier::choose_amp(int ampValue)
    {
        if (ampValue < 0 || ampValue >= ui->comboBox->count())
        {
            amp_choice.clear();
            const QString title = tr("Amplifier");
            setWindowTitle(title);
            setAccessibleName(title);
            return;
        }

        amp_choice = ui->comboBox->itemData(ampValue).toString().toStdString();
        changed = true;

        const auto* amps = core::findChoiceCatalog(profile, "amps");
        const auto* selected = amps == nullptr ? nullptr : core::findChoice(*amps, amp_choice);
        if (selected == nullptr)
        {
            return;
        }

        const QString title = tr("Amplifier: %1").arg(QString::fromStdString(selected->label));
        setWindowTitle(title);
        setAccessibleName(title);

        const bool wasSuppressed = suppressNotifications;
        suppressNotifications = true;
        std::vector<core::ControlChange> changes;
        changes.push_back(core::ControlChange{"amp.model", core::ChoiceValue{amp_choice}});

        if (const auto* cabinet = core::findChoiceSetting(*selected, "amp.cabinet"); cabinet != nullptr)
        {
            if (const auto* value = cabinet->defaultValue.has_value() ? std::get_if<core::ChoiceValue>(&*cabinet->defaultValue) : nullptr; value != nullptr)
            {
                cabinet_choice = value->choice;
                advanced->selectCabinet(cabinet_choice);
                changes.push_back(core::ControlChange{"amp.cabinet", core::ChoiceValue{cabinet_choice}});
            }
        }
        if (const auto* noise = core::findChoiceSetting(*selected, "amp.noiseGate"); noise != nullptr)
        {
            if (const auto* value = noise->defaultValue.has_value() ? std::get_if<core::IntegerValue>(&*noise->defaultValue) : nullptr; value != nullptr)
            {
                noise_gate = static_cast<unsigned char>(value->value);
                advanced->change_noise_gate(value->value);
                changes.push_back(core::ControlChange{"amp.noiseGate", core::IntegerValue{noise_gate}});
            }
        }
        suppressNotifications = wasSuppressed;
        publishChanges(std::move(changes));
    }

    // send settings to the amplifier
    void Amplifier::send_amp()
    {
        if (!changed)
        {
            return;
        }
        changed = false;
        if (auto* window = dynamic_cast<MainWindow*>(parent()); window != nullptr)
        {
            window->submitAmpChanges(currentChanges());
        }
    }

    void Amplifier::load(amp_settings settings)
    {
        suppressNotifications = true;
        changed = true;

        amp_choice = ui::ampChoice(settings.amp_num);
        cabinet_choice = ui::cabinetChoice(settings.cabinet);

        const int comboIndex = ui->comboBox->findData(QString::fromStdString(amp_choice));
        ui->comboBox->setCurrentIndex(comboIndex >= 0 ? comboIndex : 0);
        if (ui->comboBox->currentIndex() >= 0)
        {
            amp_choice = ui->comboBox->itemData(ui->comboBox->currentIndex()).toString().toStdString();
        }

        gain = settings.gain;
        volume = settings.volume;
        treble = settings.treble;
        middle = settings.middle;
        bass = settings.bass;
        ui->dial->setValue(settings.gain);
        ui->dial_2->setValue(settings.volume);
        ui->dial_3->setValue(settings.treble);
        ui->dial_4->setValue(settings.middle);
        ui->dial_5->setValue(settings.bass);

        advanced->selectCabinet(cabinet_choice);
        advanced->change_noise_gate(settings.noise_gate);

        noise_gate = settings.noise_gate;
        master_vol = settings.master_vol;
        gain2 = settings.gain2;
        presence = settings.presence;
        depth = settings.depth;
        threshold = settings.threshold;
        bias = settings.bias;
        sag = settings.sag;
        brightness = settings.brightness;
        usb_gain = settings.usb_gain;

        advanced->set_master_vol(settings.master_vol);
        advanced->set_gain2(settings.gain2);
        advanced->set_presence(settings.presence);
        advanced->set_depth(settings.depth);
        advanced->set_threshold(settings.threshold);
        advanced->set_bias(settings.bias);
        advanced->set_sag(settings.sag);
        advanced->set_brightness(settings.brightness);
        advanced->set_usb_gain(settings.usb_gain);
        suppressNotifications = false;
    }

    void Amplifier::get_settings(amp_settings* settings)
    {
        settings->amp_num = ui::legacyAmp(amp_choice).value_or(amps::FENDER_57_DELUXE);
        settings->gain = gain;
        settings->volume = volume;
        settings->treble = treble;
        settings->middle = middle;
        settings->bass = bass;
        settings->cabinet = ui::legacyCabinet(cabinet_choice).value_or(cabinets::OFF);
        settings->noise_gate = noise_gate;
        settings->master_vol = master_vol;
        settings->gain2 = gain2;
        settings->presence = presence;
        settings->threshold = threshold;
        settings->depth = depth;
        settings->bias = bias;
        settings->sag = sag;
        settings->brightness = brightness;
        settings->usb_gain = usb_gain;
    }

    void Amplifier::enable_set_button(bool value)
    {
        ui->setButton->setEnabled(value);
    }

    void Amplifier::showAndActivate()
    {
        show();
        activateWindow();
    }
}

#include "ui/moc_amplifier.moc"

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

#include "ui/amp_advanced.h"
#include "ui_amp_advanced.h"
#include <QComboBox>
#include <QLabel>
#include <QDial>
#include <QSpinBox>
#include <QVariant>
#include <cstddef>

namespace plug
{
    namespace
    {
        void applyNumericControl(const core::DeviceProfile& profile, const char* key, QDial* dial, QSpinBox* spinBox, QLabel* label)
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
    }

    Amp_Advanced::Amp_Advanced(QWidget* parent)
        : QDialog(parent),
          ui(std::make_unique<Ui::Amp_Advanced>())
    {
        ui->setupUi(this);

        connect(ui->comboBox, SIGNAL(currentIndexChanged(int)), parent, SLOT(set_cabinet(int)));
        connect(ui->comboBox_2, SIGNAL(currentIndexChanged(int)), parent, SLOT(set_noise_gate(int)));
        connect(ui->comboBox_2, SIGNAL(currentIndexChanged(int)), this, SLOT(activate_custom_ng(int)));
        connect(ui->dial, SIGNAL(valueChanged(int)), parent, SLOT(set_master_vol(int)));
        connect(ui->dial_2, SIGNAL(valueChanged(int)), parent, SLOT(set_gain2(int)));
        connect(ui->dial_3, SIGNAL(valueChanged(int)), parent, SLOT(set_presence(int)));
        connect(ui->dial_4, SIGNAL(valueChanged(int)), parent, SLOT(set_depth(int)));
        connect(ui->dial_5, SIGNAL(valueChanged(int)), parent, SLOT(set_threshold(int)));
        connect(ui->dial_6, SIGNAL(valueChanged(int)), parent, SLOT(set_bias(int)));
        connect(ui->dial_7, SIGNAL(valueChanged(int)), parent, SLOT(set_sag(int)));
        connect(ui->dial_8, SIGNAL(valueChanged(int)), parent, SLOT(set_usb_gain(int)));
        connect(ui->checkBox, SIGNAL(toggled(bool)), parent, SLOT(set_brightness(bool)));
    }

    Amp_Advanced::~Amp_Advanced() = default;

    void Amp_Advanced::configureProfile(const core::DeviceProfile& profile)
    {
        ui->comboBox->blockSignals(true);
        ui->comboBox->clear();
        if (const auto* cabinets = core::findChoiceCatalog(profile, "cabinets"); cabinets != nullptr)
        {
            for (const auto& choice : cabinets->choices)
            {
                ui->comboBox->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.id));
            }
        }
        ui->comboBox->setCurrentIndex(-1);
        ui->comboBox->blockSignals(false);

        ui->comboBox_2->blockSignals(true);
        ui->comboBox_2->clear();
        customNoiseGateIndex = -1;
        if (const auto* noiseGate = core::findControl(profile, "amp.noiseGate"); noiseGate != nullptr)
        {
            for (std::size_t index = 0; index < noiseGate->valueLabels.size(); ++index)
            {
                const auto& label = noiseGate->valueLabels[index];
                ui->comboBox_2->addItem(QString::fromStdString(label), static_cast<int>(index));
                if (label == "Custom")
                {
                    customNoiseGateIndex = static_cast<int>(index);
                }
            }
            if (ui->comboBox_2->count() == 0 && noiseGate->range.has_value())
            {
                for (int value = noiseGate->range->minimum; value <= noiseGate->range->maximum; ++value)
                {
                    ui->comboBox_2->addItem(QString::number(value), value);
                }
            }
        }
        ui->comboBox_2->setCurrentIndex(-1);
        ui->comboBox_2->blockSignals(false);

        applyNumericControl(profile, "amp.masterVolume", ui->dial, ui->spinBox, ui->label_3);
        applyNumericControl(profile, "amp.gain2", ui->dial_2, ui->spinBox_2, ui->label_4);
        applyNumericControl(profile, "amp.presence", ui->dial_3, ui->spinBox_3, ui->label_5);
        applyNumericControl(profile, "amp.depth", ui->dial_4, ui->spinBox_4, ui->label_6);
        applyNumericControl(profile, "amp.threshold", ui->dial_5, ui->spinBox_5, ui->label_7);
        applyNumericControl(profile, "amp.bias", ui->dial_6, ui->spinBox_6, ui->label_8);
        applyNumericControl(profile, "amp.sag", ui->dial_7, ui->spinBox_7, ui->label_9);
        applyNumericControl(profile, "amp.usbGain", ui->dial_8, ui->spinBox_8, ui->label_10);

        if (const auto* noiseGate = core::findControl(profile, "amp.noiseGate"); noiseGate != nullptr)
        {
            ui->label_2->setText(QString::fromStdString(noiseGate->label));
        }
    }

    void Amp_Advanced::selectCabinet(const std::string& choiceId)
    {
        ui->comboBox->blockSignals(true);
        const int index = ui->comboBox->findData(QString::fromStdString(choiceId));
        ui->comboBox->setCurrentIndex(index >= 0 ? index : -1);
        ui->comboBox->blockSignals(false);
    }

    std::string Amp_Advanced::cabinetChoice(int index) const
    {
        if (index < 0 || index >= ui->comboBox->count())
        {
            return {};
        }
        return ui->comboBox->itemData(index).toString().toStdString();
    }

    void Amp_Advanced::change_cabinet(int value)
    {
        ui->comboBox->setCurrentIndex(value);
    }

    void Amp_Advanced::change_noise_gate(int value)
    {
        ui->comboBox_2->setCurrentIndex(value);
    }

    void Amp_Advanced::activate_custom_ng(int value)
    {
        const bool disabled = (value != customNoiseGateIndex);
        ui->dial_5->setDisabled(disabled);
        ui->spinBox_5->setDisabled(disabled);
        ui->dial_4->setDisabled(disabled);
        ui->spinBox_4->setDisabled(disabled);
    }

    void Amp_Advanced::set_master_vol(int value)
    {
        ui->dial->setValue(value);
    }

    void Amp_Advanced::set_gain2(int value)
    {
        ui->dial_2->setValue(value);
    }

    void Amp_Advanced::set_presence(int value)
    {
        ui->dial_3->setValue(value);
    }

    void Amp_Advanced::set_depth(int value)
    {
        ui->dial_4->setValue(value);
    }

    void Amp_Advanced::set_threshold(int value)
    {
        ui->dial_5->setValue(value);
    }

    void Amp_Advanced::set_bias(int value)
    {
        ui->dial_6->setValue(value);
    }

    void Amp_Advanced::set_sag(int value)
    {
        ui->dial_7->setValue(value);
    }

    void Amp_Advanced::set_usb_gain(int value)
    {
        ui->dial_8->setValue(value);
    }

    void Amp_Advanced::set_brightness(bool value)
    {
        ui->checkBox->setChecked(value);
    }
}

#include "ui/moc_amp_advanced.moc"

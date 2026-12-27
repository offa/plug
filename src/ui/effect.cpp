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

#include "ui/effect.h"
#include "ui/mainwindow.h"
#include "ui/SessionStateAdapter.h"
#include "ui_effect.h"
#include <QComboBox>
#include <QDial>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QVariant>
#include <utility>

namespace plug
{
    namespace
    {
        struct KnobWidgets
        {
            QDial* dial;
            QSpinBox* spinBox;
            QLabel* label;
        };


        std::array<KnobWidgets, 6> knobWidgets(const Ui::Effect* ui)
        {
            return {KnobWidgets{ui->dial, ui->spinBox, ui->label},
                    KnobWidgets{ui->dial_2, ui->spinBox_2, ui->label_2},
                    KnobWidgets{ui->dial_3, ui->spinBox_3, ui->label_3},
                    KnobWidgets{ui->dial_4, ui->spinBox_4, ui->label_4},
                    KnobWidgets{ui->dial_5, ui->spinBox_5, ui->label_5},
                    KnobWidgets{ui->dial_6, ui->spinBox_6, ui->label_6}};
        }


        QString plainLabel(QString text)
        {
            text.remove(QLatin1Char('&'));
            return text;
        }


        int knobValue(const core::ChoiceSetting& setting, int index)
        {
            static_cast<void>(index);
            if (setting.defaultValue.has_value())
            {
                if (const auto* value = std::get_if<core::IntegerValue>(&*setting.defaultValue))
                {
                    return value->value;
                }
            }
            return 0;
        }
    }


    Effect::Effect(QWidget* parent, FxSlot fxSlot)
        : QMainWindow(parent),
          ui(std::make_unique<Ui::Effect>()),
          slot(fxSlot),
          model_choice(),
          knobs{},
          knob_enabled{},
          enabled(true),
          changed(false)
    {
        ui->setupUi(this);

        // set window title
        setTitleTexts(slot.id(), "EMPTY");

        const auto slotArg = slot.id() + 1;
        setAccessibleDescription(tr("Here you can choose which effect should be emulated on this slot and it's parameters"));
        ui->setButton->setAccessibleName(tr("Effect's %1 set button").arg(slotArg));
        ui->setButton->setAccessibleDescription(tr("Send effect's %1 settings to the amplifier").arg(slotArg));
        ui->pushButton->setAccessibleName(tr("Effect's %1 On/Off button").arg(slotArg));
        ui->pushButton->setAccessibleDescription(tr("Set effect %1 on or off").arg(slotArg));
        ui->comboBox->setAccessibleName(tr("Choose effect's %1 effect").arg(slotArg));
        ui->comboBox->setAccessibleDescription(tr("Allows you to choose which effect should be emulated on this slot"));

        if (slot.isFxLoop())
        {
            ui->labelPosition->setText("Fx Loop");
        }

        // connect elements to slots
        connect(ui->comboBox, SIGNAL(currentIndexChanged(int)), this, SLOT(choose_fx(int)));
        connect(ui->dial, SIGNAL(valueChanged(int)), this, SLOT(set_knob1(int)));
        connect(ui->dial_2, SIGNAL(valueChanged(int)), this, SLOT(set_knob2(int)));
        connect(ui->dial_3, SIGNAL(valueChanged(int)), this, SLOT(set_knob3(int)));
        connect(ui->dial_4, SIGNAL(valueChanged(int)), this, SLOT(set_knob4(int)));
        connect(ui->dial_5, SIGNAL(valueChanged(int)), this, SLOT(set_knob5(int)));
        connect(ui->dial_6, SIGNAL(valueChanged(int)), this, SLOT(set_knob6(int)));
        connect(ui->setButton, SIGNAL(clicked()), this, SLOT(send_fx()));
        connect(ui->pushButton, SIGNAL(toggled(bool)), this, SLOT(off_switch(bool)));

        QShortcut* close = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        connect(close, SIGNAL(activated()), this, SLOT(close()));

        QShortcut* off = new QShortcut(QKeySequence(QString("F%1").arg(slotArg)), this, nullptr, nullptr, Qt::ApplicationShortcut);
        connect(off, SIGNAL(activated()), ui->pushButton, SLOT(toggle()));

        applyChoice(nullptr, false);
        updateEnabledState();
    }

    Effect::~Effect() = default;

    void Effect::set_knob1(int value)
    {
        knobs[0] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::set_knob2(int value)
    {
        knobs[1] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::set_knob3(int value)
    {
        knobs[2] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::set_knob4(int value)
    {
        knobs[3] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::set_knob5(int value)
    {
        knobs[4] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::set_knob6(int value)
    {
        knobs[5] = static_cast<unsigned char>(value);
        set_changed(true);
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    void Effect::configureProfile(const core::DeviceProfile& profileValue)
    {
        profile = profileValue;

        ui->comboBox->blockSignals(true);
        ui->comboBox->clear();
        if (const auto* effects = core::findChoiceCatalog(profile, "effects"); effects != nullptr)
        {
            for (const auto& choice : effects->choices)
            {
                ui->comboBox->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.id));
            }
        }
        ui->comboBox->setCurrentIndex(-1);
        ui->comboBox->blockSignals(false);

        model_choice.clear();
        applyChoice(nullptr, false);
        updateEnabledState();
    }

    void Effect::applyChoice(const core::Choice* choice, bool applyDefaults)
    {
        const auto widgets = knobWidgets(ui.get());
        const auto slotArg = QString::number(slot.id() + 1);

        for (std::size_t index = 0; index < widgets.size(); ++index)
        {
            const auto& widget = widgets[index];
            const auto key = "knob" + std::to_string(index + 1);
            const auto* setting = choice == nullptr ? nullptr : core::findChoiceSetting(*choice, key);
            const bool isEnabled = setting != nullptr && setting->enabled;
            knob_enabled[index] = isEnabled;

            const int minimum = setting != nullptr && setting->range.has_value() ? setting->range->minimum : 0;
            const int maximum = setting != nullptr && setting->range.has_value() ? setting->range->maximum : 255;
            widget.dial->setMinimum(minimum);
            widget.dial->setMaximum(maximum);
            widget.spinBox->setMinimum(minimum);
            widget.spinBox->setMaximum(maximum);

            if (isEnabled)
            {
                const QString label = QString::fromStdString(setting->label);
                const QString plain = plainLabel(label);
                widget.label->setText(label);
                widget.dial->setAccessibleName(tr("Effect's %1 \"%2\" dial").arg(slotArg, plain));
                widget.dial->setAccessibleDescription(tr("Allows you to set \"%1\" parameter of this effect").arg(plain));
                widget.spinBox->setAccessibleName(tr("Effect's %1 \"%2\" box").arg(slotArg, plain));
                widget.spinBox->setAccessibleDescription(tr("Allows you to precisely set \"%1\" parameter of this effect").arg(plain));
            }
            else
            {
                widget.label->setText(QString{});
                widget.dial->setAccessibleName(tr("Disabled dial"));
                widget.dial->setAccessibleDescription(tr("This dial is disabled in this effect"));
                widget.spinBox->setAccessibleName(tr("Disabled box"));
                widget.spinBox->setAccessibleDescription(tr("This box is disabled in this effect"));
            }

            if (applyDefaults && setting != nullptr)
            {
                widget.dial->setValue(knobValue(*setting, static_cast<int>(index)));
            }
        }

        updateKnobState();
    }

    void Effect::updateKnobState()
    {
        const auto widgets = knobWidgets(ui.get());
        for (std::size_t index = 0; index < widgets.size(); ++index)
        {
            const bool active = enabled && knob_enabled[index];
            widgets[index].dial->setEnabled(active);
            widgets[index].spinBox->setEnabled(active);
            widgets[index].label->setEnabled(active);
        }
    }

    void Effect::updateEnabledState()
    {
        ui->comboBox->setEnabled(enabled);
        ui->setButton->setEnabled(enabled);
        ui->label_7->setEnabled(enabled);
        updateKnobState();
    }

    void Effect::choose_fx(int value)
    {
        if (value < 0 || value >= ui->comboBox->count())
        {
            return;
        }

        model_choice = ui->comboBox->itemData(value).toString().toStdString();
        set_changed(true);
        ui->comboBox->setCurrentIndex(value);

        const auto* effects = core::findChoiceCatalog(profile, "effects");
        const auto* selected = effects == nullptr ? nullptr : core::findChoice(*effects, model_choice);
        if (selected != nullptr && !selected->group.empty())
        {
            if (auto* window = dynamic_cast<MainWindow*>(parent()); window != nullptr)
            {
                window->empty_other(model_choice, this);
            }
        }

        const bool wasSuppressed = suppressNotifications;
        suppressNotifications = true;
        applyChoice(selected, true);
        suppressNotifications = wasSuppressed;
        setTitleTexts(slot.id(), selected == nullptr ? QStringLiteral("EMPTY") : QString::fromStdString(selected->label));
        if (!suppressNotifications)
        {
            send_fx();
        }
    }

    // send settings to the amplifier
    void Effect::send_fx()
    {
        if (!get_changed())
        {
            return;
        }
        set_changed(false);

        if (auto* window = dynamic_cast<MainWindow*>(parent()); window != nullptr)
        {
            window->submitEffect(getControlState());
        }
    }

    void Effect::loadControlState(const EffectControlState& settings)
    {
        suppressNotifications = true;
        set_changed(true);

        model_choice = settings.modelId;

        ui->comboBox->blockSignals(true);
        int idx = ui->comboBox->findData(QString::fromStdString(model_choice));
        if (idx < 0)
        {
            idx = ui->comboBox->findData(QStringLiteral("empty"));
        }
        if (idx < 0)
        {
            idx = 0;
        }
        ui->comboBox->setCurrentIndex(idx);
        ui->comboBox->blockSignals(false);
        if (ui->comboBox->currentIndex() >= 0)
        {
            model_choice = ui->comboBox->itemData(ui->comboBox->currentIndex()).toString().toStdString();
        }

        const auto* effects = core::findChoiceCatalog(profile, "effects");
        const auto* selected = effects == nullptr ? nullptr : core::findChoice(*effects, model_choice);
        applyChoice(selected, false);

        const auto widgets = knobWidgets(ui.get());
        for (std::size_t index = 0; index < widgets.size(); ++index)
        {
            widgets[index].dial->setValue(settings.knobs[index]);
            knobs[index] = static_cast<unsigned char>(widgets[index].dial->value());
        }

        enabled = settings.enabled;
        ui->pushButton->blockSignals(true);
        ui->pushButton->setChecked(!enabled);
        ui->pushButton->blockSignals(false);
        ui->pushButton->setText(enabled ? tr("Off") : tr("On"));
        updateEnabledState();
        setTitleTexts(slot.id(), selected == nullptr ? QStringLiteral("EMPTY") : QString::fromStdString(selected->label));
        changed = false;
        suppressNotifications = false;
    }

    void Effect::load(fx_pedal_settings settings)
    {
        loadControlState(EffectControlState{std::to_string(slot.id()), ui::effectChoice(settings.effect_num), {settings.knob1, settings.knob2, settings.knob3, settings.knob4, settings.knob5, settings.knob6}, settings.enabled});
        set_changed(true);
    }

    void Effect::off_switch(bool value)
    {
        if (value)
        {
            enabled = false;
            ui->pushButton->setText(tr("On"));
            ui->comboBox->setDisabled(true);
            ui->setButton->setDisabled(true);
            ui->label_7->setDisabled(true);
            temp1 = windowTitle();
            temp2 = accessibleName();
            setWindowTitle(tr("FX%1: OFF").arg(slot.id() + 1));
            setAccessibleName(tr("Effect's %1 window: OFF").arg(slot.id() + 1));
            updateKnobState();
        }
        else
        {
            enabled = true;
            ui->pushButton->setText(tr("Off"));
            updateEnabledState();
            setWindowTitle(temp1);
            setAccessibleName(temp2);
            activateWindow();
        }
        set_changed(true);
        send_fx();
    }

    void Effect::set_changed(bool value)
    {
        changed = value;
    }

    bool Effect::get_changed() const
    {
        return changed;
    }

    fx_pedal_settings Effect::getSettings() const
    {
        return {slot, ui::legacyEffect(model_choice).value_or(effects::EMPTY), knobs[0], knobs[1], knobs[2], knobs[3], knobs[4], knobs[5], enabled};
    }

    EffectControlState Effect::getControlState() const
    {
        return EffectControlState{std::to_string(slot.id()), model_choice, knobs, enabled};
    }

    void Effect::enable_set_button(bool value)
    {
        ui->setButton->setEnabled(value);
    }

    void Effect::showAndActivate()
    {
        show();
        activateWindow();
    }

    void Effect::setTitleTexts(int slotNumber, const QString& name)
    {
        setWindowTitle(tr("FX%1: %2").arg(slotNumber + 1).arg(name));
        setAccessibleName(tr("Effect's %1 window: %2").arg(slot.id() + 1).arg(name));
    }

}

#include "ui/moc_effect.moc"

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

#include "ui/ProfileView.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QString>
#include <QVBoxLayout>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace plug
{
    namespace
    {
        constexpr int defaultMaximum = 255;
    }


    struct ProfileView::Impl
    {
        struct Binding
        {
            core::ControlDescriptor descriptor;
            QWidget* widget{nullptr};
        };


        explicit Impl(ProfileView& view)
            : owner(view),
              layout(new QVBoxLayout(&view))
        {
            layout->setContentsMargins(0, 0, 0, 0);
        }


        void clear()
        {
            bindings.clear();
            while (auto* item = layout->takeAt(0))
            {
                delete item->widget();
                delete item;
            }
        }


        void setProfile(const core::DeviceProfile& profileValue)
        {
            clear();
            profile = profileValue;

            for (const auto& section : profile.sections)
            {
                auto* group = new QGroupBox(QString::fromStdString(section.label), &owner);
                group->setObjectName(QString::fromStdString("section:" + section.key));
                auto* form = new QFormLayout(group);

                bool hasControls = false;
                for (const auto& control : profile.controls)
                {
                    if (control.section != section.key)
                    {
                        continue;
                    }
                    auto* editor = createEditor(control, group);
                    if (editor == nullptr)
                    {
                        continue;
                    }
                    editor->setObjectName(QString::fromStdString("control:" + control.key));
                    auto* label = new QLabel(QString::fromStdString(control.label), group);
                    label->setObjectName(QString::fromStdString("label:" + control.key));
                    form->addRow(label, editor);
                    bindings.push_back(Binding{control, editor});
                    connectEditor(control, editor);
                    hasControls = true;
                }

                if (!hasControls)
                {
                    delete group;
                    continue;
                }
                layout->addWidget(group);
            }
            layout->addStretch();
        }


        void setState(const core::DeviceState& state)
        {
            updating = true;
            for (const auto& binding : bindings)
            {
                const auto* control = core::findControl(state, binding.descriptor.key);
                if (control == nullptr)
                {
                    continue;
                }
                applyValue(binding.descriptor, binding.widget, control->value);
            }
            updating = false;
        }


        QWidget* createEditor(const core::ControlDescriptor& control, QWidget* parent)
        {
            switch (control.type)
            {
                case core::ValueType::boolean:
                    return new QCheckBox(parent);
                case core::ValueType::integer:
                {
                    auto* spinBox = new QSpinBox(parent);
                    if (control.range.has_value())
                    {
                        spinBox->setRange(control.range->minimum, control.range->maximum);
                        spinBox->setSingleStep(control.range->step);
                    }
                    else
                    {
                        spinBox->setRange(0, defaultMaximum);
                    }
                    return spinBox;
                }
                case core::ValueType::choice:
                {
                    auto* comboBox = new QComboBox(parent);
                    const auto* catalog = control.choiceCatalog.has_value() ? core::findChoiceCatalog(profile, *control.choiceCatalog) : nullptr;
                    if (catalog != nullptr)
                    {
                        for (const auto& choice : catalog->choices)
                        {
                            comboBox->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.id));
                        }
                    }
                    return comboBox;
                }
                case core::ValueType::text:
                    return new QLineEdit(parent);
            }
            return nullptr;
        }


        void connectEditor(const core::ControlDescriptor& control, QWidget* editor)
        {
            switch (control.type)
            {
                case core::ValueType::boolean:
                {
                    auto* checkBox = static_cast<QCheckBox*>(editor);
                    QObject::connect(checkBox, &QCheckBox::toggled, &owner, [this, key = control.key](bool checked)
                                     { publish(core::ControlChange{key, core::BooleanValue{checked}}); });
                    break;
                }
                case core::ValueType::integer:
                {
                    auto* spinBox = static_cast<QSpinBox*>(editor);
                    QObject::connect(spinBox, &QSpinBox::valueChanged, &owner, [this, key = control.key](int value)
                                     { publish(core::ControlChange{key, core::IntegerValue{value}}); });
                    break;
                }
                case core::ValueType::choice:
                {
                    auto* comboBox = static_cast<QComboBox*>(editor);
                    QObject::connect(comboBox, &QComboBox::currentIndexChanged, &owner, [this, comboBox, key = control.key](int index)
                                     {
                                         if (index < 0)
                                         {
                                             return;
                                         }
                                         publish(core::ControlChange{key, core::ChoiceValue{comboBox->itemData(index).toString().toStdString()}}); });
                    break;
                }
                case core::ValueType::text:
                {
                    auto* lineEdit = static_cast<QLineEdit*>(editor);
                    QObject::connect(lineEdit, &QLineEdit::textChanged, &owner, [this, key = control.key](const QString& text)
                                     { publish(core::ControlChange{key, core::TextValue{text.toStdString()}}); });
                    break;
                }
            }
        }


        void applyValue(const core::ControlDescriptor& descriptor, QWidget* widget, const core::ControlValue& value)
        {
            switch (descriptor.type)
            {
                case core::ValueType::boolean:
                {
                    const auto* booleanValue = std::get_if<core::BooleanValue>(&value);
                    if (booleanValue != nullptr)
                    {
                        QSignalBlocker blocker(widget);
                        static_cast<QCheckBox*>(widget)->setChecked(booleanValue->value);
                    }
                    break;
                }
                case core::ValueType::integer:
                {
                    const auto* integerValue = std::get_if<core::IntegerValue>(&value);
                    if (integerValue != nullptr)
                    {
                        QSignalBlocker blocker(widget);
                        static_cast<QSpinBox*>(widget)->setValue(integerValue->value);
                    }
                    break;
                }
                case core::ValueType::choice:
                {
                    const auto* choiceValue = std::get_if<core::ChoiceValue>(&value);
                    if (choiceValue != nullptr)
                    {
                        auto* comboBox = static_cast<QComboBox*>(widget);
                        QSignalBlocker blocker(comboBox);
                        comboBox->setCurrentIndex(comboBox->findData(QString::fromStdString(choiceValue->choice)));
                    }
                    break;
                }
                case core::ValueType::text:
                {
                    const auto* textValue = std::get_if<core::TextValue>(&value);
                    if (textValue != nullptr)
                    {
                        QSignalBlocker blocker(widget);
                        static_cast<QLineEdit*>(widget)->setText(QString::fromStdString(textValue->text));
                    }
                    break;
                }
            }
        }


        void publish(core::ControlChange change)
        {
            if (updating || !handler)
            {
                return;
            }
            handler(std::move(change));
        }


        ProfileView& owner;
        QVBoxLayout* layout;
        core::DeviceProfile profile;
        std::vector<Binding> bindings;
        std::function<void(core::ControlChange)> handler;
        bool updating{false};
    };


    ProfileView::ProfileView(QWidget* parent)
        : QWidget(parent),
          impl_(std::make_unique<Impl>(*this))
    {
    }


    ProfileView::~ProfileView() = default;


    void ProfileView::setProfile(const core::DeviceProfile& profile)
    {
        impl_->setProfile(profile);
    }


    void ProfileView::setState(const core::DeviceState& state)
    {
        impl_->setState(state);
    }


    void ProfileView::setControlChangeHandler(std::function<void(core::ControlChange)> handler)
    {
        impl_->handler = std::move(handler);
    }
}

#include "ui/moc_ProfileView.moc"

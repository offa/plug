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

#include "ui/settings.h"
#include "ui_settings.h"

namespace plug
{

    Settings::Settings(QWidget* parent)
        : QDialog(parent),
          ui(std::make_unique<Ui::Settings>())
    {
        ui->setupUi(this);

        connect(ui->checkBox_2, &QCheckBox::toggled, this, &Settings::change_connect);
        connect(ui->checkBox_3, &QCheckBox::toggled, this, &Settings::change_oneset);
        connect(ui->checkBox_4, &QCheckBox::toggled, this, &Settings::change_keepopen);
        connect(ui->checkBox_5, &QCheckBox::toggled, this, &Settings::change_popupwindows);
        connect(ui->checkBox_6, &QCheckBox::toggled, this, &Settings::change_effectvalues);
    }

    void Settings::change_connect(bool value)
    {
        static_cast<void>(value);
    }

    void Settings::change_oneset(bool value)
    {
        static_cast<void>(value);
    }

    void Settings::change_keepopen(bool value)
    {
        static_cast<void>(value);
    }

    void Settings::change_popupwindows(bool value)
    {
        static_cast<void>(value);
    }

    void Settings::change_effectvalues(bool value)
    {
        static_cast<void>(value);
    }
}

#include "ui/moc_settings.moc"

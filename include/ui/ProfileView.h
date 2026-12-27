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
#include "core/DeviceState.h"
#include "core/Profile.h"
#include <QWidget>
#include <functional>
#include <memory>

namespace plug
{
    class ProfileView : public QWidget
    {
        Q_OBJECT

    public:
        explicit ProfileView(QWidget* parent = nullptr);
        ~ProfileView() override;

        ProfileView(const ProfileView&) = delete;
        ProfileView& operator=(const ProfileView&) = delete;

        void setProfile(const core::DeviceProfile& profile);
        void setState(const core::DeviceState& state);
        void setControlChangeHandler(std::function<void(core::ControlChange)> handler);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}

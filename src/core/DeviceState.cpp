/*
 * PLUG - software to operate Fender Mustang amplifier
 *        Linux replacement for Fender FUSE software
 *
 * Copyright (C) 2017-2026  offa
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

#include "core/DeviceState.h"
#include <utility>

namespace plug::core
{
    const ControlState* findControl(const DeviceState& state, std::string_view key) noexcept
    {
        for (const auto& section : state.sections)
        {
            for (const auto& control : section.controls)
            {
                if (std::string_view{control.key} == key)
                {
                    return &control;
                }
            }
        }
        return nullptr;
    }


    ControlState* findControl(DeviceState& state, std::string_view key) noexcept
    {
        for (auto& section : state.sections)
        {
            for (auto& control : section.controls)
            {
                if (std::string_view{control.key} == key)
                {
                    return &control;
                }
            }
        }
        return nullptr;
    }


    bool setControlValue(DeviceState& state, std::string_view key, ControlValue value)
    {
        auto* control = findControl(state, key);
        if (control == nullptr)
        {
            return false;
        }

        control->value = std::move(value);
        return true;
    }
}

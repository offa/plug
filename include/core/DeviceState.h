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

#pragma once

#include "core/Control.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plug::core
{
    struct Diagnostic
    {
        std::string code;
        std::string message;
        std::optional<ControlKey> control;
    };


    struct ControlState
    {
        ControlKey key;
        ControlValue value;
    };


    struct SectionState
    {
        SectionKey key;
        std::string label;
        std::vector<ControlState> controls;
    };


    struct DeviceState
    {
        std::vector<SectionState> sections;
        std::vector<Diagnostic> diagnostics;
    };


    [[nodiscard]] const ControlState* findControl(const DeviceState& state, std::string_view key) noexcept;
    [[nodiscard]] ControlState* findControl(DeviceState& state, std::string_view key) noexcept;
    [[nodiscard]] bool setControlValue(DeviceState& state, std::string_view key, ControlValue value);


    template <typename Value>
    [[nodiscard]] const Value* findControlValue(const DeviceState& state, std::string_view key) noexcept
    {
        const auto* control = findControl(state, key);
        if (control == nullptr)
        {
            return nullptr;
        }
        return std::get_if<Value>(&control->value);
    }
}

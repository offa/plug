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
#include "core/DeviceState.h"
#include "core/Profile.h"
#include "data_structs.h"
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plug::ui
{
    struct LegacyDeviceState
    {
        amp_settings amp{};
        std::array<fx_pedal_settings, 4> effects{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
        };
        std::string presetName;
    };


    [[nodiscard]] std::string presetName(const core::DeviceState& state);

    [[nodiscard]] std::optional<LegacyDeviceState> toLegacyState(const core::DeviceProfile& profile, const core::DeviceState& state);

    [[nodiscard]] std::vector<core::ControlChange> ampChanges(const core::DeviceProfile& profile, const amp_settings& amp);

    [[nodiscard]] std::vector<core::ControlChange> effectChanges(const core::DeviceProfile& profile, const core::DeviceState& state, const fx_pedal_settings& effect);

    [[nodiscard]] std::optional<amps> legacyAmp(std::string_view id);
    [[nodiscard]] std::optional<effects> legacyEffect(std::string_view id);
    [[nodiscard]] std::optional<cabinets> legacyCabinet(std::string_view id);

    [[nodiscard]] std::string ampChoice(amps value);
    [[nodiscard]] std::string effectChoice(effects value);
    [[nodiscard]] std::string cabinetChoice(cabinets value);
}

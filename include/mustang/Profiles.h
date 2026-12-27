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

#include "core/Profile.h"
#include "core/Transport.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace plug::mustang
{
    struct ModelDescriptor
    {
        std::string id;
        std::string displayName;
    };


    struct ProfileDefinition
    {
        core::DeviceProfile descriptor;
        std::vector<ModelDescriptor> models;
    };


    [[nodiscard]] const std::vector<ProfileDefinition>& profiles();
    [[nodiscard]] const ProfileDefinition* findProfile(std::uint16_t vendorId, std::uint16_t productId) noexcept;
    [[nodiscard]] const ProfileDefinition* findProfile(const core::DeviceInfo& device) noexcept;
    [[nodiscard]] std::optional<core::DeviceProfile> matchProfile(const core::DeviceInfo& device);
}

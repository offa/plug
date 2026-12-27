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
#include "core/Transport.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plug::core
{
    struct ProfileId
    {
        std::string family;
        std::string model;

        bool operator==(const ProfileId&) const = default;
    };


    struct DeviceMatch
    {
        std::uint16_t vendorId{0};
        std::uint16_t productId{0};
    };


    enum class UseCase
    {
        connect,
        readState,
        applyChanges,
        readPresets,
        writePresets,
        firmwareUpdate
    };


    struct SectionDescriptor
    {
        SectionKey key;
        std::string label;
    };


    struct SlotDescriptor
    {
        std::string id;
        std::string label;
    };


    struct DeviceProfile
    {
        ProfileId id;
        std::string displayName;
        std::vector<DeviceMatch> matches;
        std::optional<std::size_t> presetLimit;
        std::vector<SectionDescriptor> sections;
        std::vector<ControlDescriptor> controls;
        std::vector<ChoiceCatalog> choiceCatalogs;
        std::vector<SlotDescriptor> slotDescriptors;
        std::vector<UseCase> useCases;
        std::optional<InterfaceConfig> interfaceConfig;
    };


    [[nodiscard]] const ControlDescriptor* findControl(const DeviceProfile& profile, std::string_view key) noexcept;
    [[nodiscard]] const ChoiceCatalog* findChoiceCatalog(const DeviceProfile& profile, std::string_view key) noexcept;
    [[nodiscard]] const Choice* findChoice(const ChoiceCatalog& catalog, std::string_view id) noexcept;
    [[nodiscard]] const ChoiceSetting* findChoiceSetting(const Choice& choice, std::string_view key) noexcept;
    [[nodiscard]] bool supports(const DeviceProfile& profile, UseCase useCase) noexcept;
    [[nodiscard]] bool matches(const DeviceProfile& profile, std::uint16_t vendorId, std::uint16_t productId) noexcept;
}

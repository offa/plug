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

#include "core/Profile.h"
#include <algorithm>

namespace plug::core
{
    const ControlDescriptor* findControl(const DeviceProfile& profile, std::string_view key) noexcept
    {
        const auto itr = std::find_if(profile.controls.cbegin(), profile.controls.cend(), [key](const auto& control)
                                      { return std::string_view{control.key} == key; });
        return itr == profile.controls.cend() ? nullptr : &*itr;
    }


    const ChoiceCatalog* findChoiceCatalog(const DeviceProfile& profile, std::string_view key) noexcept
    {
        const auto itr = std::find_if(profile.choiceCatalogs.cbegin(), profile.choiceCatalogs.cend(), [key](const auto& catalog)
                                      { return std::string_view{catalog.key} == key; });
        return itr == profile.choiceCatalogs.cend() ? nullptr : &*itr;
    }


    const Choice* findChoice(const ChoiceCatalog& catalog, std::string_view id) noexcept
    {
        const auto itr = std::find_if(catalog.choices.cbegin(), catalog.choices.cend(), [id](const auto& choice)
                                      { return std::string_view{choice.id} == id; });
        return itr == catalog.choices.cend() ? nullptr : &*itr;
    }


    const ChoiceSetting* findChoiceSetting(const Choice& choice, std::string_view key) noexcept
    {
        const auto itr = std::find_if(choice.settings.cbegin(), choice.settings.cend(), [key](const auto& setting)
                                      { return std::string_view{setting.key} == key; });
        return itr == choice.settings.cend() ? nullptr : &*itr;
    }


    bool supports(const DeviceProfile& profile, UseCase useCase) noexcept
    {
        return std::find(profile.useCases.cbegin(), profile.useCases.cend(), useCase) != profile.useCases.cend();
    }


    bool matches(const DeviceProfile& profile, std::uint16_t vendorId, std::uint16_t productId) noexcept
    {
        return std::any_of(profile.matches.cbegin(), profile.matches.cend(), [vendorId, productId](const auto& match)
                           { return (match.vendorId == vendorId) && (match.productId == productId); });
    }
}

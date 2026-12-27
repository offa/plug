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

#include "core/Control.h"
#include <type_traits>

namespace plug::core
{
    ValueType valueType(const ControlValue& value) noexcept
    {
        return std::visit([](const auto& entry) -> ValueType
                          {
            using Entry = std::decay_t<decltype(entry)>;
            if constexpr (std::is_same_v<Entry, BooleanValue>)
            {
                return ValueType::boolean;
            }
            else if constexpr (std::is_same_v<Entry, IntegerValue>)
            {
                return ValueType::integer;
            }
            else if constexpr (std::is_same_v<Entry, ChoiceValue>)
            {
                return ValueType::choice;
            }
            else
            {
                return ValueType::text;
            } },
                          value);
    }
}

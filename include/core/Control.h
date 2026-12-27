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

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace plug::core
{
    using ControlKey = std::string;
    using SectionKey = std::string;
    using ChoiceCatalogKey = std::string;
    using ChoiceId = std::string;


    enum class ValueType
    {
        boolean,
        integer,
        choice,
        text
    };


    struct BooleanValue
    {
        bool value{false};
    };

    struct IntegerValue
    {
        int value{0};
    };

    struct ChoiceValue
    {
        ChoiceId choice;
    };

    struct TextValue
    {
        std::string text;
    };

    using ControlValue = std::variant<BooleanValue, IntegerValue, ChoiceValue, TextValue>;


    [[nodiscard]] ValueType valueType(const ControlValue& value) noexcept;


    struct NumericRange
    {
        int minimum{0};
        int maximum{0};
        int step{1};
    };


    struct ChoiceSetting
    {
        std::string key;
        std::string label;
        std::optional<NumericRange> range;
        std::optional<ControlValue> defaultValue;
        bool enabled{true};
    };


    struct Choice
    {
        Choice() = default;

        Choice(ChoiceId idValue, std::string labelValue)
            : id(std::move(idValue)), label(std::move(labelValue))
        {
        }

        Choice(ChoiceId idValue, std::string labelValue, std::string groupValue, std::vector<ChoiceSetting> settingsValue = {})
            : id(std::move(idValue)),
              label(std::move(labelValue)),
              group(std::move(groupValue)),
              settings(std::move(settingsValue))
        {
        }

        ChoiceId id;
        std::string label;
        std::string group{};
        std::vector<ChoiceSetting> settings{};
    };


    struct ChoiceCatalog
    {
        ChoiceCatalogKey key;
        std::string label;
        std::vector<Choice> choices;
    };


    struct ControlDescriptor
    {
        ControlDescriptor() = default;

        ControlDescriptor(ControlKey keyValue, SectionKey sectionValue, std::string labelValue, ValueType typeValue, std::optional<NumericRange> rangeValue, std::optional<ChoiceCatalogKey> catalogValue)
            : key(std::move(keyValue)),
              section(std::move(sectionValue)),
              label(std::move(labelValue)),
              type(typeValue),
              range(rangeValue),
              choiceCatalog(std::move(catalogValue))
        {
        }

        ControlDescriptor(ControlKey keyValue, SectionKey sectionValue, std::string labelValue, ValueType typeValue, std::optional<NumericRange> rangeValue, std::optional<ChoiceCatalogKey> catalogValue, std::vector<std::string> labelsValue)
            : key(std::move(keyValue)),
              section(std::move(sectionValue)),
              label(std::move(labelValue)),
              type(typeValue),
              range(rangeValue),
              choiceCatalog(std::move(catalogValue)),
              valueLabels(std::move(labelsValue))
        {
        }

        ControlKey key;
        SectionKey section;
        std::string label;
        ValueType type{ValueType::text};
        std::optional<NumericRange> range;
        std::optional<ChoiceCatalogKey> choiceCatalog;
        std::vector<std::string> valueLabels{};
    };


    struct ControlChange
    {
        ControlKey key;
        ControlValue value;
    };
}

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

#include "ui/SessionStateAdapter.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace plug::ui
{
    namespace
    {
        struct AmpChoiceMapping
        {
            std::string_view id;
            amps value;
        };


        struct EffectChoiceMapping
        {
            std::string_view id;
            effects value;
        };


        struct CabinetChoiceMapping
        {
            std::string_view id;
            cabinets value;
        };


        constexpr auto ampMappings = std::to_array<AmpChoiceMapping>({
            {"fender_57_deluxe", amps::FENDER_57_DELUXE},
            {"fender_59_bassman", amps::FENDER_59_BASSMAN},
            {"fender_57_champ", amps::FENDER_57_CHAMP},
            {"fender_65_deluxe_reverb", amps::FENDER_65_DELUXE_REVERB},
            {"fender_65_princeton", amps::FENDER_65_PRINCETON},
            {"fender_65_twin_reverb", amps::FENDER_65_TWIN_REVERB},
            {"fender_super_sonic", amps::FENDER_SUPER_SONIC},
            {"british_60s", amps::BRITISH_60S},
            {"british_70s", amps::BRITISH_70S},
            {"british_80s", amps::BRITISH_80S},
            {"american_90s", amps::AMERICAN_90S},
            {"metal_2000", amps::METAL_2000},
            {"studio_preamp", amps::STUDIO_PREAMP},
            {"fender_57_twin", amps::FENDER_57_TWIN},
            {"fender_60_thrift", amps::FENDER_60_THRIFT},
            {"british_colour", amps::BRITISH_COLOUR},
            {"british_watts", amps::BRITISH_WATTS},
        });


        constexpr auto effectMappings = std::to_array<EffectChoiceMapping>({
            {"empty", effects::EMPTY},
            {"overdrive", effects::OVERDRIVE},
            {"wah", effects::WAH},
            {"touch_wah", effects::TOUCH_WAH},
            {"fuzz", effects::FUZZ},
            {"fuzz_touch_wah", effects::FUZZ_TOUCH_WAH},
            {"simple_comp", effects::SIMPLE_COMP},
            {"compressor", effects::COMPRESSOR},
            {"ranger_boost", effects::RANGER_BOOST},
            {"greenbox", effects::GREENBOX},
            {"orangebox", effects::ORANGEBOX},
            {"blackbox", effects::BLACKBOX},
            {"big_fuzz", effects::BIG_FUZZ},
            {"sine_chorus", effects::SINE_CHORUS},
            {"triangle_chorus", effects::TRIANGLE_CHORUS},
            {"sine_flanger", effects::SINE_FLANGER},
            {"triangle_flanger", effects::TRIANGLE_FLANGER},
            {"vibratone", effects::VIBRATONE},
            {"vintage_tremolo", effects::VINTAGE_TREMOLO},
            {"sine_tremolo", effects::SINE_TREMOLO},
            {"ring_modulator", effects::RING_MODULATOR},
            {"step_filter", effects::STEP_FILTER},
            {"phaser", effects::PHASER},
            {"pitch_shifter", effects::PITCH_SHIFTER},
            {"wah_mod", effects::WAH_MOD},
            {"touch_wah_mod", effects::TOUCH_WAH_MOD},
            {"diatonic_pitch_shifter", effects::DIATONIC_PITCH_SHIFTER},
            {"mono_delay", effects::MONO_DELAY},
            {"mono_echo_filter", effects::MONO_ECHO_FILTER},
            {"stereo_echo_filter", effects::STEREO_ECHO_FILTER},
            {"multitap_delay", effects::MULTITAP_DELAY},
            {"ping_pong_delay", effects::PING_PONG_DELAY},
            {"ducking_delay", effects::DUCKING_DELAY},
            {"reverse_delay", effects::REVERSE_DELAY},
            {"tape_delay", effects::TAPE_DELAY},
            {"stereo_tape_delay", effects::STEREO_TAPE_DELAY},
            {"small_hall_reverb", effects::SMALL_HALL_REVERB},
            {"large_hall_reverb", effects::LARGE_HALL_REVERB},
            {"small_room_reverb", effects::SMALL_ROOM_REVERB},
            {"large_room_reverb", effects::LARGE_ROOM_REVERB},
            {"small_plate_reverb", effects::SMALL_PLATE_REVERB},
            {"large_plate_reverb", effects::LARGE_PLATE_REVERB},
            {"ambient_reverb", effects::AMBIENT_REVERB},
            {"arena_reverb", effects::ARENA_REVERB},
            {"fender_63_spring_reverb", effects::FENDER_63_SPRING_REVERB},
            {"fender_65_spring_reverb", effects::FENDER_65_SPRING_REVERB},
        });


        constexpr auto cabinetMappings = std::to_array<CabinetChoiceMapping>({
            {"off", cabinets::OFF},
            {"cab57dlx", cabinets::cab57DLX},
            {"cabbssmn", cabinets::cabBSSMN},
            {"cab65dlx", cabinets::cab65DLX},
            {"cab65prn", cabinets::cab65PRN},
            {"cabchamp", cabinets::cabCHAMP},
            {"cab4x12m", cabinets::cab4x12M},
            {"cab2x12c", cabinets::cab2x12C},
            {"cab4x12g", cabinets::cab4x12G},
            {"cab65twn", cabinets::cab65TWN},
            {"cab4x12v", cabinets::cab4x12V},
            {"cabss212", cabinets::cabSS212},
            {"cabss112", cabinets::cabSS112},
        });


        std::optional<amps> ampFromId(std::string_view id)
        {
            const auto itr = std::find_if(ampMappings.cbegin(), ampMappings.cend(), [id](const auto& mapping)
                                          { return mapping.id == id; });
            return itr == ampMappings.cend() ? std::nullopt : std::optional<amps>{itr->value};
        }


        std::optional<effects> effectFromId(std::string_view id)
        {
            const auto itr = std::find_if(effectMappings.cbegin(), effectMappings.cend(), [id](const auto& mapping)
                                          { return mapping.id == id; });
            return itr == effectMappings.cend() ? std::nullopt : std::optional<effects>{itr->value};
        }


        std::optional<cabinets> cabinetFromId(std::string_view id)
        {
            const auto itr = std::find_if(cabinetMappings.cbegin(), cabinetMappings.cend(), [id](const auto& mapping)
                                          { return mapping.id == id; });
            return itr == cabinetMappings.cend() ? std::nullopt : std::optional<cabinets>{itr->value};
        }


        std::string_view ampId(amps value)
        {
            const auto itr = std::find_if(ampMappings.cbegin(), ampMappings.cend(), [value](const auto& mapping)
                                          { return mapping.value == value; });
            return (itr == ampMappings.cend() ? ampMappings.front() : *itr).id;
        }


        std::string_view effectId(effects value)
        {
            const auto itr = std::find_if(effectMappings.cbegin(), effectMappings.cend(), [value](const auto& mapping)
                                          { return mapping.value == value; });
            return (itr == effectMappings.cend() ? effectMappings.front() : *itr).id;
        }


        std::string_view cabinetId(cabinets value)
        {
            const auto itr = std::find_if(cabinetMappings.cbegin(), cabinetMappings.cend(), [value](const auto& mapping)
                                          { return mapping.value == value; });
            return (itr == cabinetMappings.cend() ? cabinetMappings.front() : *itr).id;
        }


        const core::ControlState* find(const core::DeviceState& state, std::string_view key) noexcept
        {
            return core::findControl(state, key);
        }


        int integerOr(const core::DeviceState& state, std::string_view key, int fallback = 0)
        {
            const auto* control = find(state, key);
            if (control == nullptr)
            {
                return fallback;
            }
            if (const auto* value = std::get_if<core::IntegerValue>(&control->value))
            {
                return value->value;
            }
            return fallback;
        }


        bool booleanOr(const core::DeviceState& state, std::string_view key, bool fallback = false)
        {
            const auto* control = find(state, key);
            if (control == nullptr)
            {
                return fallback;
            }
            if (const auto* value = std::get_if<core::BooleanValue>(&control->value))
            {
                return value->value;
            }
            return fallback;
        }


        std::string textOr(const core::DeviceState& state, std::string_view key)
        {
            const auto* control = find(state, key);
            if (control == nullptr)
            {
                return {};
            }
            if (const auto* value = std::get_if<core::TextValue>(&control->value))
            {
                return value->text;
            }
            return {};
        }


        std::string choiceOr(const core::DeviceState& state, std::string_view key)
        {
            const auto* control = find(state, key);
            if (control == nullptr)
            {
                return {};
            }
            if (const auto* value = std::get_if<core::ChoiceValue>(&control->value))
            {
                return value->choice;
            }
            return {};
        }


        std::uint8_t effectSlotFromState(const core::DeviceState& state, std::size_t index)
        {
            const auto prefix = "effect." + std::to_string(index) + ".";
            const auto slotText = choiceOr(state, prefix + "slot");
            if (slotText.size() == 1 && slotText[0] >= '0' && slotText[0] <= '7')
            {
                return static_cast<std::uint8_t>(slotText[0] - '0');
            }
            return static_cast<std::uint8_t>(index <= 3 ? index : 0);
        }


        std::size_t effectIndexForSlot(const core::DeviceState& state, std::uint8_t slot)
        {
            for (std::size_t index = 0; index < 4; ++index)
            {
                if (effectSlotFromState(state, index) == slot)
                {
                    return index;
                }
            }

            for (std::size_t index = 0; index < 4; ++index)
            {
                const auto prefix = "effect." + std::to_string(index) + ".";
                if (choiceOr(state, prefix + "model") == "empty")
                {
                    return index;
                }
            }

            return 0;
        }


        void appendChoiceChange(std::vector<core::ControlChange>& changes, core::ControlKey key, std::string_view choice)
        {
            changes.push_back(core::ControlChange{std::move(key), core::ChoiceValue{std::string{choice}}});
        }


        void appendIntegerChange(std::vector<core::ControlChange>& changes, core::ControlKey key, int value)
        {
            changes.push_back(core::ControlChange{std::move(key), core::IntegerValue{value}});
        }


        void appendBooleanChange(std::vector<core::ControlChange>& changes, core::ControlKey key, bool value)
        {
            changes.push_back(core::ControlChange{std::move(key), core::BooleanValue{value}});
        }
    }


    std::string presetName(const core::DeviceState& state)
    {
        return textOr(state, "preset.name");
    }


    std::optional<LegacyDeviceState> toLegacyState(const core::DeviceProfile& profile, const core::DeviceState& state)
    {
        static_cast<void>(profile);
        LegacyDeviceState legacy;
        legacy.presetName = presetName(state);

        legacy.amp.amp_num = ampFromId(choiceOr(state, "amp.model")).value_or(amps::FENDER_57_DELUXE);
        legacy.amp.gain = static_cast<std::uint8_t>(integerOr(state, "amp.gain"));
        legacy.amp.volume = static_cast<std::uint8_t>(integerOr(state, "amp.volume"));
        legacy.amp.treble = static_cast<std::uint8_t>(integerOr(state, "amp.treble"));
        legacy.amp.middle = static_cast<std::uint8_t>(integerOr(state, "amp.middle"));
        legacy.amp.bass = static_cast<std::uint8_t>(integerOr(state, "amp.bass"));
        legacy.amp.cabinet = cabinetFromId(choiceOr(state, "amp.cabinet")).value_or(cabinets::OFF);
        legacy.amp.noise_gate = static_cast<std::uint8_t>(integerOr(state, "amp.noiseGate"));
        legacy.amp.master_vol = static_cast<std::uint8_t>(integerOr(state, "amp.masterVolume"));
        legacy.amp.gain2 = static_cast<std::uint8_t>(integerOr(state, "amp.gain2"));
        legacy.amp.presence = static_cast<std::uint8_t>(integerOr(state, "amp.presence"));
        legacy.amp.threshold = static_cast<std::uint8_t>(integerOr(state, "amp.threshold"));
        legacy.amp.depth = static_cast<std::uint8_t>(integerOr(state, "amp.depth"));
        legacy.amp.bias = static_cast<std::uint8_t>(integerOr(state, "amp.bias"));
        legacy.amp.sag = static_cast<std::uint8_t>(integerOr(state, "amp.sag"));
        legacy.amp.brightness = booleanOr(state, "amp.brightness");
        legacy.amp.usb_gain = static_cast<std::uint8_t>(integerOr(state, "amp.usbGain"));

        for (std::size_t index = 0; index < legacy.effects.size(); ++index)
        {
            const auto prefix = "effect." + std::to_string(index) + ".";
            const auto slot = effectSlotFromState(state, index);
            const auto model = effectFromId(choiceOr(state, prefix + "model")).value_or(effects::EMPTY);
            legacy.effects[index] = fx_pedal_settings{FxSlot{slot}, model,
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob1")),
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob2")),
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob3")),
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob4")),
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob5")),
                                                      static_cast<std::uint8_t>(integerOr(state, prefix + "knob6")),
                                                      booleanOr(state, prefix + "enabled", true)};
        }

        return legacy;
    }


    std::vector<core::ControlChange> ampChanges(const core::DeviceProfile& profile, const amp_settings& amp)
    {
        static_cast<void>(profile);
        std::vector<core::ControlChange> changes;
        changes.reserve(17);

        appendChoiceChange(changes, "amp.model", ampId(amp.amp_num));
        appendIntegerChange(changes, "amp.gain", amp.gain);
        appendIntegerChange(changes, "amp.volume", amp.volume);
        appendIntegerChange(changes, "amp.treble", amp.treble);
        appendIntegerChange(changes, "amp.middle", amp.middle);
        appendIntegerChange(changes, "amp.bass", amp.bass);
        appendChoiceChange(changes, "amp.cabinet", cabinetId(amp.cabinet));
        appendIntegerChange(changes, "amp.noiseGate", amp.noise_gate);
        appendIntegerChange(changes, "amp.masterVolume", amp.master_vol);
        appendIntegerChange(changes, "amp.gain2", amp.gain2);
        appendIntegerChange(changes, "amp.presence", amp.presence);
        appendIntegerChange(changes, "amp.threshold", amp.threshold);
        appendIntegerChange(changes, "amp.depth", amp.depth);
        appendIntegerChange(changes, "amp.bias", amp.bias);
        appendIntegerChange(changes, "amp.sag", amp.sag);
        appendBooleanChange(changes, "amp.brightness", amp.brightness);
        appendIntegerChange(changes, "amp.usbGain", amp.usb_gain);

        return changes;
    }


    std::vector<core::ControlChange> effectChanges(const core::DeviceProfile& profile, const core::DeviceState& state, const fx_pedal_settings& effect)
    {
        static_cast<void>(profile);
        const auto index = effectIndexForSlot(state, effect.slot.id());
        const auto prefix = "effect." + std::to_string(index) + ".";

        std::vector<core::ControlChange> changes;
        changes.reserve(9);
        changes.push_back(core::ControlChange{prefix + "slot", core::ChoiceValue{std::to_string(effect.slot.id())}});
        appendBooleanChange(changes, prefix + "enabled", effect.enabled);
        appendChoiceChange(changes, prefix + "model", effectId(effect.effect_num));
        appendIntegerChange(changes, prefix + "knob1", effect.knob1);
        appendIntegerChange(changes, prefix + "knob2", effect.knob2);
        appendIntegerChange(changes, prefix + "knob3", effect.knob3);
        appendIntegerChange(changes, prefix + "knob4", effect.knob4);
        appendIntegerChange(changes, prefix + "knob5", effect.knob5);
        appendIntegerChange(changes, prefix + "knob6", effect.knob6);

        return changes;
    }


    std::optional<amps> legacyAmp(std::string_view id)
    {
        return ampFromId(id);
    }


    std::optional<effects> legacyEffect(std::string_view id)
    {
        return effectFromId(id);
    }


    std::optional<cabinets> legacyCabinet(std::string_view id)
    {
        return cabinetFromId(id);
    }


    std::string ampChoice(amps value)
    {
        return std::string{ampId(value)};
    }


    std::string effectChoice(effects value)
    {
        return std::string{effectId(value)};
    }


    std::string cabinetChoice(cabinets value)
    {
        return std::string{cabinetId(value)};
    }
}

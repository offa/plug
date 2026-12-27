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

#include "mustang/Profiles.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <span>
#include <string>
#include <utility>

namespace plug::mustang
{
    namespace
    {
        struct ChoiceDefinition
        {
            const char* id;
            const char* label;
            bool v2Only;
        };


        constexpr auto ampChoices = std::to_array<ChoiceDefinition>({
            {"fender_57_deluxe", "Fender '57 Deluxe", false},
            {"fender_59_bassman", "Fender '59 Bassman", false},
            {"fender_57_champ", "Fender '57 Champ", false},
            {"fender_65_deluxe_reverb", "Fender '65 Deluxe Reverb", false},
            {"fender_65_princeton", "Fender '65 Princeton", false},
            {"fender_65_twin_reverb", "Fender '65 Twin Reverb", false},
            {"fender_super_sonic", "Fender Super-Sonic", false},
            {"british_60s", "British 60's", false},
            {"british_70s", "British 70's", false},
            {"british_80s", "British 80's", false},
            {"american_90s", "American 90's", false},
            {"metal_2000", "Metal 2000", false},
            {"studio_preamp", "Studio Preamp", true},
            {"fender_57_twin", "Fender '57 Twin", true},
            {"fender_60_thrift", "Fender '60s Thrift", true},
            {"british_colour", "British Colour", true},
            {"british_watts", "British Watts", true},
        });


        constexpr auto effectChoices = std::to_array<ChoiceDefinition>({
            {"empty", "Empty", false},
            {"overdrive", "Overdrive", false},
            {"wah", "Wah", false},
            {"touch_wah", "Touch Wah", false},
            {"fuzz", "Fuzz", false},
            {"fuzz_touch_wah", "Fuzz Touch Wah", false},
            {"simple_comp", "Simple Compressor", false},
            {"compressor", "Compressor", false},
            {"ranger_boost", "Ranger Boost", true},
            {"greenbox", "Greenbox", true},
            {"orangebox", "Orangebox", true},
            {"blackbox", "Blackbox", true},
            {"big_fuzz", "Big Fuzz", true},
            {"sine_chorus", "Sine Chorus", false},
            {"triangle_chorus", "Triangle Chorus", false},
            {"sine_flanger", "Sine Flanger", false},
            {"triangle_flanger", "Triangle Flanger", false},
            {"vibratone", "Vibratone", false},
            {"vintage_tremolo", "Vintage Tremolo", false},
            {"sine_tremolo", "Sine Tremolo", false},
            {"ring_modulator", "Ring Modulator", false},
            {"step_filter", "Step Filter", false},
            {"phaser", "Phaser", false},
            {"pitch_shifter", "Pitch Shifter", false},
            {"wah_mod", "Wah Mod", true},
            {"touch_wah_mod", "Touch Wah Mod", true},
            {"diatonic_pitch_shifter", "Diatonic Pitch Shifter", true},
            {"mono_delay", "Mono Delay", false},
            {"mono_echo_filter", "Mono Echo Filter", false},
            {"stereo_echo_filter", "Stereo Echo Filter", false},
            {"multitap_delay", "Multitap Delay", false},
            {"ping_pong_delay", "Ping Pong Delay", false},
            {"ducking_delay", "Ducking Delay", false},
            {"reverse_delay", "Reverse Delay", false},
            {"tape_delay", "Tape Delay", false},
            {"stereo_tape_delay", "Stereo Tape Delay", false},
            {"small_hall_reverb", "Small Hall Reverb", false},
            {"large_hall_reverb", "Large Hall Reverb", false},
            {"small_room_reverb", "Small Room Reverb", false},
            {"large_room_reverb", "Large Room Reverb", false},
            {"small_plate_reverb", "Small Plate Reverb", false},
            {"large_plate_reverb", "Large Plate Reverb", false},
            {"ambient_reverb", "Ambient Reverb", false},
            {"arena_reverb", "Arena Reverb", false},
            {"fender_63_spring_reverb", "Fender '63 Spring Reverb", false},
            {"fender_65_spring_reverb", "Fender '65 Spring Reverb", false},
        });


        constexpr auto cabinetChoices = std::to_array<ChoiceDefinition>({
            {"off", "Off", false},
            {"cab57dlx", "57 Deluxe", false},
            {"cabbssmn", "Bassman", false},
            {"cab65dlx", "65 Deluxe", false},
            {"cab65prn", "65 Princeton", false},
            {"cabchamp", "Champ", false},
            {"cab4x12m", "4x12 M", false},
            {"cab2x12c", "2x12 C", false},
            {"cab4x12g", "4x12 G", false},
            {"cab65twn", "65 Twin", false},
            {"cab4x12v", "4x12 V", false},
            {"cabss212", "Super-Sonic 2x12", false},
            {"cabss112", "Super-Sonic 1x12", false},
        });


        struct AmpSettingDefinition
        {
            const char* id;
            const char* cabinet;
            int noiseGate;
        };


        constexpr auto ampSettingDefinitions = std::to_array<AmpSettingDefinition>({
            {"fender_57_deluxe", "cab57dlx", 0},
            {"fender_59_bassman", "cabbssmn", 0},
            {"fender_57_champ", "cabchamp", 0},
            {"fender_65_deluxe_reverb", "cab65dlx", 0},
            {"fender_65_princeton", "cab65prn", 0},
            {"fender_65_twin_reverb", "cab65twn", 0},
            {"fender_super_sonic", "cabss112", 2},
            {"british_60s", "cab2x12c", 0},
            {"british_70s", "cab4x12g", 1},
            {"british_80s", "cab4x12m", 1},
            {"american_90s", "cab4x12v", 3},
            {"metal_2000", "cab4x12g", 2},
            {"studio_preamp", "cab4x12g", 0},
        });


        struct KnobDefinition
        {
            const char* label;
            int maximum;
            int defaultValue;
        };


        struct EffectDefinition
        {
            const char* id;
            const char* group;
            std::array<KnobDefinition, 6> knobs;

            constexpr EffectDefinition(const char* idValue, const char* groupValue, KnobDefinition k1, KnobDefinition k2, KnobDefinition k3, KnobDefinition k4, KnobDefinition k5, KnobDefinition k6)
                : id(idValue), group(groupValue), knobs{k1, k2, k3, k4, k5, k6}
            {
            }
        };


        constexpr KnobDefinition disabledKnob{"", 255, 0};


        constexpr EffectDefinition effectDefinitions[] = {
            {"empty", "", disabledKnob, disabledKnob, disabledKnob, disabledKnob, disabledKnob, disabledKnob},
            {"overdrive", "gain", {"&Level", 255, 0x80}, {"&Gain", 255, 0x80}, {"L&ow", 255, 0x80}, {"&Medium", 255, 0x80}, {"&High", 255, 0x80}, disabledKnob},
            {"wah", "gain", {"&Mix", 255, 0xff}, {"&Frequency", 255, 0x80}, {"&Heel Freq", 255, 0x00}, {"&Toe Freq", 255, 0xff}, {"High &Q", 255, 0x00}, disabledKnob},
            {"touch_wah", "gain", {"&Mix", 255, 0xff}, {"&Sensivity", 255, 0x80}, {"&Heel Freq", 255, 0x00}, {"&Toe Freq", 255, 0xff}, {"High &Q", 255, 0x00}, disabledKnob},
            {"fuzz", "gain", {"&Level", 255, 0x80}, {"&Gain", 255, 0x80}, {"&Octave", 255, 0x80}, {"L&ow", 255, 0x80}, {"&High", 255, 0x80}, disabledKnob},
            {"fuzz_touch_wah", "gain", {"&Level", 255, 0x80}, {"&Gain", 255, 0x80}, {"&Sensivity", 255, 0x80}, {"&Octave", 255, 0x80}, {"&Peak", 255, 0x80}, {"", 255, 0x80}},
            {"simple_comp", "gain", {"&Type", 3, 0x01}, disabledKnob, disabledKnob, disabledKnob, disabledKnob, disabledKnob},
            {"compressor", "gain", {"&Level", 255, 0x8d}, {"&Threshold", 255, 0x0f}, {"&Ratio", 255, 0x4f}, {"Atta&ck", 255, 0x7f}, {"&Release", 255, 0x7f}, disabledKnob},
            {"ranger_boost", "gain", {"&Level", 255, 0x64}, {"&Gain", 255, 0xba}, {"L&ow", 255, 0x01}, {"&Brightness", 255, 0x9b}, disabledKnob, disabledKnob},
            {"greenbox", "gain", {"&Level", 255, 0x81}, {"&Gain", 255, 0xb1}, {"&Tone", 255, 0x8c}, {"&Blend", 255, 0xff}, disabledKnob, disabledKnob},
            {"orangebox", "gain", {"&Level", 255, 0x81}, {"&Distortion", 255, 0x81}, {"&Tone", 255, 0x81}, disabledKnob, disabledKnob, disabledKnob},
            {"blackbox", "gain", {"&Level", 255, 0x81}, {"&Distortion", 255, 0x81}, {"&High", 255, 0x56}, disabledKnob, disabledKnob, disabledKnob},
            {"big_fuzz", "gain", {"&Level", 255, 0xac}, {"&Tone", 255, 0xac}, {"&Sustain", 255, 0x73}, disabledKnob, disabledKnob, disabledKnob},
            {"sine_chorus", "modulation", {"&Level", 255, 0xff}, {"&Rate", 255, 0x0e}, {"&Depth", 255, 0x19}, {"A&vr Delay", 255, 0x19}, {"LR &Phase", 255, 0x80}, disabledKnob},
            {"triangle_chorus", "modulation", {"&Level", 255, 0x5d}, {"&Rate", 255, 0x0e}, {"&Depth", 255, 0x19}, {"A&vr Delay", 255, 0x19}, {"LR &Phase", 255, 0x80}, disabledKnob},
            {"sine_flanger", "modulation", {"&Level", 255, 0xff}, {"&Rate", 255, 0x0e}, {"&Depth", 255, 0x80}, {"&Feedback", 255, 0x80}, {"LR &Phase", 255, 0x80}, disabledKnob},
            {"triangle_flanger", "modulation", {"&Level", 255, 0xff}, {"&Rate", 255, 0x00}, {"&Depth", 255, 0xff}, {"&Feedback", 255, 0x33}, {"LR &Phase", 255, 0x41}, disabledKnob},
            {"vibratone", "modulation", {"&Level", 255, 0xf4}, {"&Rotor", 255, 0xff}, {"&Depth", 255, 0x27}, {"&Feedback", 255, 0xad}, {"LR &Phase", 255, 0x82}, disabledKnob},
            {"vintage_tremolo", "modulation", {"&Level", 255, 0xdb}, {"&Rate", 255, 0xad}, {"&Duty Cycle", 255, 0x63}, {"Atta&ck", 255, 0xf4}, {"Relea&se", 255, 0xf1}, disabledKnob},
            {"sine_tremolo", "modulation", {"&Level", 255, 0xdb}, {"&Rate", 255, 0x99}, {"&Duty Cycle", 255, 0x7d}, {"LFO &Clipping", 255, 0x00}, {"&Shape", 255, 0x00}, disabledKnob},
            {"ring_modulator", "modulation", {"&Level", 255, 0xff}, {"&Frequency", 255, 0x80}, {"&Depth", 255, 0x80}, {"&Shape", 1, 0x80}, {"&Phase", 255, 0x80}, disabledKnob},
            {"step_filter", "modulation", {"&Level", 255, 0xff}, {"&Rate", 255, 0x80}, {"Re&sonance", 255, 0x80}, {"Mi&n Freq", 255, 0x80}, {"Ma&x Freq", 255, 0x80}, disabledKnob},
            {"phaser", "modulation", {"&Level", 255, 0xfd}, {"&Rate", 255, 0x00}, {"&Depth", 255, 0xfd}, {"&Feedback", 255, 0xb8}, {"&Shape", 1, 0x00}, disabledKnob},
            {"pitch_shifter", "modulation", {"&Level", 255, 0xc7}, {"&Pitch", 255, 0x3e}, {"&Detune", 255, 0x80}, {"&Feedback", 255, 0x00}, {"P&redelay", 255, 0x00}, disabledKnob},
            {"wah_mod", "modulation", {"&Mix", 255, 0xff}, {"&Frequency", 255, 0x81}, {"&Heel Freq", 255, 0x01}, {"&Toe Freq", 255, 0xff}, {"High &Q", 1, 0x00}, disabledKnob},
            {"touch_wah_mod", "modulation", {"&Mix", 255, 0xed}, {"&Sensivity", 255, 0x81}, {"Mi&n Freq", 255, 0x07}, {"Ma&x Freq", 255, 0xff}, {"High &Q", 1, 0x00}, disabledKnob},
            {"diatonic_pitch_shifter", "modulation", {"&Mix", 255, 0x56}, {"&Pitch", 21, 0x09}, {"&Key", 11, 0x04}, {"&Scale", 8, 0x05}, {"&Tone", 255, 0xc8}, disabledKnob},
            {"mono_delay", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x80}, {"&Brightness", 255, 0x80}, {"A&ttenuation", 255, 0x80}, disabledKnob},
            {"mono_echo_filter", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x80}, {"Fre&quency", 255, 0x80}, {"&Ressonance", 255, 0x80}, {"&In Level", 255, 0x80}},
            {"stereo_echo_filter", "delay", {"&Level", 255, 0x80}, {"&Delay", 255, 0xb3}, {"&Feedback", 255, 0x80}, {"Fre&quency", 255, 0x80}, {"&Ressonance", 255, 0x80}, {"&In Level", 255, 0x80}},
            {"multitap_delay", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x66}, {"&Brightness", 255, 0x80}, {"&Mode", 3, 0x80}, disabledKnob},
            {"ping_pong_delay", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x80}, {"&Brightness", 255, 0x80}, {"&Stereo", 255, 0x80}, disabledKnob},
            {"ducking_delay", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x80}, {"&Release", 255, 0x80}, {"&Threshold", 255, 0x80}, disabledKnob},
            {"reverse_delay", "delay", {"&Level", 255, 0xff}, {"&Delay", 255, 0x80}, {"&Feedback", 255, 0x80}, {"&RFDBK", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"tape_delay", "delay", {"&Level", 255, 0x7d}, {"&Delay", 255, 0x1c}, {"&Feedback", 255, 0x00}, {"Fl&utter", 255, 0x63}, {"&Brightness", 255, 0x80}, {"&Stereo", 255, 0x00}},
            {"stereo_tape_delay", "delay", {"&Level", 255, 0x7d}, {"&Delay", 255, 0x88}, {"&Feedback", 255, 0x1c}, {"Fl&utter", 255, 0x63}, {"&Separation", 255, 0xff}, {"&Brightness", 255, 0x80}},
            {"small_hall_reverb", "reverb", {"&Level", 255, 0x6e}, {"&Decay", 255, 0x5d}, {"D&well", 255, 0x6e}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x91}, disabledKnob},
            {"large_hall_reverb", "reverb", {"&Level", 255, 0x4f}, {"&Decay", 255, 0x3e}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x05}, {"&Tone", 255, 0xb0}, disabledKnob},
            {"small_room_reverb", "reverb", {"&Level", 255, 0x80}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"large_room_reverb", "reverb", {"&Level", 255, 0x80}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"small_plate_reverb", "reverb", {"&Level", 255, 0x80}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"large_plate_reverb", "reverb", {"&Level", 255, 0x38}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x91}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0xb6}, disabledKnob},
            {"ambient_reverb", "reverb", {"&Level", 255, 0xff}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"arena_reverb", "reverb", {"&Level", 255, 0xff}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"fender_63_spring_reverb", "reverb", {"&Level", 255, 0x80}, {"&Decay", 255, 0x80}, {"D&well", 255, 0x80}, {"D&iffusion", 255, 0x80}, {"&Tone", 255, 0x80}, disabledKnob},
            {"fender_65_spring_reverb", "reverb", {"&Level", 255, 0x80}, {"&Decay", 255, 0x8b}, {"D&well", 255, 0x49}, {"D&iffusion", 255, 0xff}, {"&Tone", 255, 0x80}, disabledKnob},
        };


        const EffectDefinition* findEffectDefinition(std::string_view id)
        {
            const auto itr = std::find_if(std::begin(effectDefinitions), std::end(effectDefinitions), [id](const auto& definition)
                                          { return std::string_view{definition.id} == id; });
            return itr == std::end(effectDefinitions) ? nullptr : &*itr;
        }


        const AmpSettingDefinition* findAmpSettingDefinition(std::string_view id)
        {
            const auto itr = std::find_if(ampSettingDefinitions.cbegin(), ampSettingDefinitions.cend(), [id](const auto& definition)
                                          { return std::string_view{definition.id} == id; });
            return itr == ampSettingDefinitions.cend() ? nullptr : &*itr;
        }


        std::vector<core::Choice> makeChoices(std::span<const ChoiceDefinition> definitions, bool includeV2)
        {
            std::vector<core::Choice> entries;
            entries.reserve(definitions.size());
            for (const auto& definition : definitions)
            {
                if (!definition.v2Only || includeV2)
                {
                    entries.push_back(core::Choice{definition.id, definition.label});
                }
            }
            return entries;
        }


        std::vector<core::Choice> makeAmpChoices(bool includeV2)
        {
            auto entries = makeChoices(ampChoices, includeV2);
            for (auto& entry : entries)
            {
                const auto* definition = findAmpSettingDefinition(entry.id);
                if (definition == nullptr)
                {
                    continue;
                }
                entry.settings.push_back(core::ChoiceSetting{"amp.cabinet", "", std::nullopt, core::ChoiceValue{definition->cabinet}, true});
                entry.settings.push_back(core::ChoiceSetting{"amp.noiseGate", "", std::nullopt, core::IntegerValue{definition->noiseGate}, true});
            }
            return entries;
        }


        std::vector<core::Choice> makeEffectChoices(bool includeV2)
        {
            auto entries = makeChoices(effectChoices, includeV2);
            for (auto& entry : entries)
            {
                const auto* definition = findEffectDefinition(entry.id);
                if (definition == nullptr)
                {
                    continue;
                }
                entry.group = definition->group;
                for (std::size_t index = 0; index < definition->knobs.size(); ++index)
                {
                    const auto& knob = definition->knobs[index];
                    const bool isEnabled = knob.label != nullptr && knob.label[0] != '\0';
                    entry.settings.push_back(core::ChoiceSetting{"knob" + std::to_string(index + 1), isEnabled ? knob.label : "", core::NumericRange{0, knob.maximum, 1}, core::IntegerValue{knob.defaultValue}, isEnabled});
                }
            }
            return entries;
        }


        std::vector<core::SlotDescriptor> makeSlots()
        {
            return {
                {"0", "Effect 1 (pre-amp)"},
                {"1", "Effect 2 (pre-amp)"},
                {"2", "Effect 3 (pre-amp)"},
                {"3", "Effect 4 (pre-amp)"},
                {"4", "Effect 5 (FX loop)"},
                {"5", "Effect 6 (FX loop)"},
                {"6", "Effect 7 (FX loop)"},
                {"7", "Effect 8 (FX loop)"},
            };
        }


        std::vector<core::Choice> makeSlotChoices()
        {
            const auto slots = makeSlots();
            std::vector<core::Choice> choices;
            choices.reserve(slots.size());
            for (const auto& slot : slots)
            {
                choices.push_back(core::Choice{slot.id, slot.label});
            }
            return choices;
        }


        std::vector<core::SectionDescriptor> makeSections()
        {
            return {
                {"preset", "Preset"},
                {"amp", "Amplifier"},
                {"effect.0", "Effect 1"},
                {"effect.1", "Effect 2"},
                {"effect.2", "Effect 3"},
                {"effect.3", "Effect 4"},
            };
        }


        core::ControlDescriptor textControl(core::ControlKey key, core::SectionKey section, std::string label)
        {
            return core::ControlDescriptor{std::move(key), std::move(section), std::move(label), core::ValueType::text, std::nullopt, std::nullopt};
        }


        core::ControlDescriptor integerControl(core::ControlKey key, core::SectionKey section, std::string label, int maximum = 255)
        {
            return core::ControlDescriptor{std::move(key), std::move(section), std::move(label), core::ValueType::integer, core::NumericRange{0, maximum, 1}, std::nullopt};
        }


        core::ControlDescriptor booleanControl(core::ControlKey key, core::SectionKey section, std::string label)
        {
            return core::ControlDescriptor{std::move(key), std::move(section), std::move(label), core::ValueType::boolean, std::nullopt, std::nullopt};
        }


        core::ControlDescriptor choiceControl(core::ControlKey key, core::SectionKey section, std::string label, core::ChoiceCatalogKey catalog)
        {
            return core::ControlDescriptor{std::move(key), std::move(section), std::move(label), core::ValueType::choice, std::nullopt, std::move(catalog)};
        }


        std::vector<core::ControlDescriptor> makeControls()
        {
            std::vector<core::ControlDescriptor> controls{
                textControl("preset.name", "preset", "Preset name"),
                choiceControl("amp.model", "amp", "Amp model", "amps"),
                integerControl("amp.gain", "amp", "Gain"),
                integerControl("amp.volume", "amp", "Volume"),
                integerControl("amp.treble", "amp", "Treble"),
                integerControl("amp.middle", "amp", "Middle"),
                integerControl("amp.bass", "amp", "Bass"),
                choiceControl("amp.cabinet", "amp", "Cabinet", "cabinets"),
                integerControl("amp.noiseGate", "amp", "Noise gate", 5),
                integerControl("amp.masterVolume", "amp", "Master volume"),
                integerControl("amp.gain2", "amp", "Gain 2"),
                integerControl("amp.presence", "amp", "Presence"),
                integerControl("amp.threshold", "amp", "Noise gate threshold"),
                integerControl("amp.depth", "amp", "Noise gate depth"),
                integerControl("amp.bias", "amp", "Bias"),
                integerControl("amp.sag", "amp", "Sag", 2),
                booleanControl("amp.brightness", "amp", "Brightness"),
                integerControl("amp.usbGain", "amp", "USB gain"),
            };

            for (std::size_t index = 0; index < 4; ++index)
            {
                const auto section = "effect." + std::to_string(index);
                const auto prefix = section + ".";

                controls.push_back(choiceControl(prefix + "slot", section, "Slot", "effectSlots"));
                controls.push_back(booleanControl(prefix + "enabled", section, "Enabled"));
                controls.push_back(choiceControl(prefix + "model", section, "Effect model", "effects"));
                controls.push_back(integerControl(prefix + "knob1", section, "Knob 1"));
                controls.push_back(integerControl(prefix + "knob2", section, "Knob 2"));
                controls.push_back(integerControl(prefix + "knob3", section, "Knob 3"));
                controls.push_back(integerControl(prefix + "knob4", section, "Knob 4"));
                controls.push_back(integerControl(prefix + "knob5", section, "Knob 5"));
                controls.push_back(integerControl(prefix + "knob6", section, "Knob 6"));
            }

            for (auto& control : controls)
            {
                if (control.key == "amp.noiseGate")
                {
                    control.valueLabels = {"Off", "Low", "Mid", "High", "Super", "Custom"};
                }
            }

            return controls;
        }


        std::vector<core::ChoiceCatalog> makeCatalogs(bool v2)
        {
            return {
                {"amps", "Amplifiers", makeAmpChoices(v2)},
                {"effects", "Effects", makeEffectChoices(v2)},
                {"cabinets", "Cabinets", makeChoices(cabinetChoices, v2)},
                {"effectSlots", "Effect slots", makeSlotChoices()},
            };
        }


        ProfileDefinition makeProfile(std::string model, std::string displayName, std::uint16_t productId, std::optional<std::size_t> presetLimit, bool v2, std::vector<ModelDescriptor> models)
        {
            core::DeviceProfile profile;
            profile.id = core::ProfileId{"mustang", std::move(model)};
            profile.displayName = std::move(displayName);
            profile.matches.push_back(core::DeviceMatch{0x1ed8, productId});
            profile.presetLimit = presetLimit;
            profile.sections = makeSections();
            profile.controls = makeControls();
            profile.choiceCatalogs = makeCatalogs(v2);
            profile.slotDescriptors = makeSlots();
            profile.useCases = {core::UseCase::connect, core::UseCase::readState, core::UseCase::applyChanges};
            profile.interfaceConfig = core::InterfaceConfig{0, 0x81, 0x01, std::chrono::milliseconds{500}};

            return ProfileDefinition{std::move(profile), std::move(models)};
        }


        std::vector<ProfileDefinition> buildProfiles()
        {
            return {
                makeProfile("i-ii.v1", "Mustang I/II (V1)", 0x0004, std::size_t{24}, false,
                            {{"mustang.i.v1", "Mustang I"},
                             {"mustang.ii.v1", "Mustang II"}}),
                makeProfile("iii-iv-v.v1", "Mustang III/IV/V (V1)", 0x0005, std::size_t{100}, false,
                            {{"mustang.iii.v1", "Mustang III"},
                             {"mustang.iv.v1", "Mustang IV"},
                             {"mustang.v.v1", "Mustang V"}}),
                makeProfile("bronco.v1", "Mustang Bronco (V1)", 0x000a, std::nullopt, false,
                            {{"mustang.bronco.v1", "Mustang Bronco"}}),
                makeProfile("mini.v1", "Mustang Mini (V1)", 0x0010, std::nullopt, false,
                            {{"mustang.mini.v1", "Mustang Mini"}}),
                makeProfile("floor.v1", "Mustang Floor (V1)", 0x0012, std::nullopt, false,
                            {{"mustang.floor.v1", "Mustang Floor"}}),
                makeProfile("i-ii.v2", "Mustang I/II (V2)", 0x0014, std::size_t{24}, true,
                            {{"mustang.i.v2", "Mustang I V2"},
                             {"mustang.ii.v2", "Mustang II V2"}}),
                makeProfile("iii-iv-v.v2", "Mustang III/IV/V (V2)", 0x0016, std::size_t{100}, true,
                            {{"mustang.iii.v2", "Mustang III V2"},
                             {"mustang.iv.v2", "Mustang IV V2"},
                             {"mustang.v.v2", "Mustang V V2"}}),
            };
        }
    }


    const std::vector<ProfileDefinition>& profiles()
    {
        static const auto definitions = buildProfiles();
        return definitions;
    }


    const ProfileDefinition* findProfile(std::uint16_t vendorId, std::uint16_t productId) noexcept
    {
        const auto& definitions = profiles();
        const auto itr = std::find_if(definitions.cbegin(), definitions.cend(), [vendorId, productId](const auto& definition)
                                      { return core::matches(definition.descriptor, vendorId, productId); });
        return itr == definitions.cend() ? nullptr : &*itr;
    }


    const ProfileDefinition* findProfile(const core::DeviceInfo& device) noexcept
    {
        return findProfile(device.vendorId, device.productId);
    }


    std::optional<core::DeviceProfile> matchProfile(const core::DeviceInfo& device)
    {
        const auto* definition = findProfile(device);
        if (definition == nullptr)
        {
            return std::nullopt;
        }
        return definition->descriptor;
    }
}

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

#include "mustang/ProtocolAdapter.h"
#include "SignalChain.h"
#include "com/Packet.h"
#include "com/PacketSerializer.h"
#include "mustang/Profiles.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plug::mustang
{
    namespace
    {
        using core::ControlChange;
        using core::ControlValue;
        using core::DeviceProfile;
        using core::DeviceState;
        using core::Error;
        using core::ErrorKind;
        using core::Result;
        using core::Status;


        struct AmpMapping
        {
            std::uint8_t wire;
            const char* id;
            amps value;
        };


        struct EffectMapping
        {
            std::uint16_t wire;
            const char* id;
            effects value;
        };


        struct CabinetMapping
        {
            std::uint8_t wire;
            const char* id;
            cabinets value;
        };


        constexpr auto ampMappings = std::to_array<AmpMapping>({
            {0x67, "fender_57_deluxe", amps::FENDER_57_DELUXE},
            {0x64, "fender_59_bassman", amps::FENDER_59_BASSMAN},
            {0x7c, "fender_57_champ", amps::FENDER_57_CHAMP},
            {0x53, "fender_65_deluxe_reverb", amps::FENDER_65_DELUXE_REVERB},
            {0x6a, "fender_65_princeton", amps::FENDER_65_PRINCETON},
            {0x75, "fender_65_twin_reverb", amps::FENDER_65_TWIN_REVERB},
            {0x72, "fender_super_sonic", amps::FENDER_SUPER_SONIC},
            {0x61, "british_60s", amps::BRITISH_60S},
            {0x79, "british_70s", amps::BRITISH_70S},
            {0x5e, "british_80s", amps::BRITISH_80S},
            {0x5d, "american_90s", amps::AMERICAN_90S},
            {0x6d, "metal_2000", amps::METAL_2000},
            {0xf1, "studio_preamp", amps::STUDIO_PREAMP},
            {0xf6, "fender_57_twin", amps::FENDER_57_TWIN},
            {0xf9, "fender_60_thrift", amps::FENDER_60_THRIFT},
            {0xfc, "british_colour", amps::BRITISH_COLOUR},
            {0xff, "british_watts", amps::BRITISH_WATTS},
        });


        constexpr auto effectMappings = std::to_array<EffectMapping>({
            {0x0000, "empty", effects::EMPTY},
            {0x003c, "overdrive", effects::OVERDRIVE},
            {0x0049, "wah", effects::WAH},
            {0x004a, "touch_wah", effects::TOUCH_WAH},
            {0x001a, "fuzz", effects::FUZZ},
            {0x001c, "fuzz_touch_wah", effects::FUZZ_TOUCH_WAH},
            {0x0088, "simple_comp", effects::SIMPLE_COMP},
            {0x0007, "compressor", effects::COMPRESSOR},
            {0x0103, "ranger_boost", effects::RANGER_BOOST},
            {0x00ba, "greenbox", effects::GREENBOX},
            {0x0110, "orangebox", effects::ORANGEBOX},
            {0x0111, "blackbox", effects::BLACKBOX},
            {0x010f, "big_fuzz", effects::BIG_FUZZ},
            {0x0012, "sine_chorus", effects::SINE_CHORUS},
            {0x0013, "triangle_chorus", effects::TRIANGLE_CHORUS},
            {0x0018, "sine_flanger", effects::SINE_FLANGER},
            {0x0019, "triangle_flanger", effects::TRIANGLE_FLANGER},
            {0x002d, "vibratone", effects::VIBRATONE},
            {0x0040, "vintage_tremolo", effects::VINTAGE_TREMOLO},
            {0x0041, "sine_tremolo", effects::SINE_TREMOLO},
            {0x0022, "ring_modulator", effects::RING_MODULATOR},
            {0x0029, "step_filter", effects::STEP_FILTER},
            {0x004f, "phaser", effects::PHASER},
            {0x001f, "pitch_shifter", effects::PITCH_SHIFTER},
            {0x00f4, "wah_mod", effects::WAH_MOD},
            {0x00f5, "touch_wah_mod", effects::TOUCH_WAH_MOD},
            {0x101f, "diatonic_pitch_shifter", effects::DIATONIC_PITCH_SHIFTER},
            {0x0016, "mono_delay", effects::MONO_DELAY},
            {0x0043, "mono_echo_filter", effects::MONO_ECHO_FILTER},
            {0x0048, "stereo_echo_filter", effects::STEREO_ECHO_FILTER},
            {0x0044, "multitap_delay", effects::MULTITAP_DELAY},
            {0x0045, "ping_pong_delay", effects::PING_PONG_DELAY},
            {0x0015, "ducking_delay", effects::DUCKING_DELAY},
            {0x0046, "reverse_delay", effects::REVERSE_DELAY},
            {0x002b, "tape_delay", effects::TAPE_DELAY},
            {0x002a, "stereo_tape_delay", effects::STEREO_TAPE_DELAY},
            {0x0024, "small_hall_reverb", effects::SMALL_HALL_REVERB},
            {0x003a, "large_hall_reverb", effects::LARGE_HALL_REVERB},
            {0x0026, "small_room_reverb", effects::SMALL_ROOM_REVERB},
            {0x003b, "large_room_reverb", effects::LARGE_ROOM_REVERB},
            {0x004e, "small_plate_reverb", effects::SMALL_PLATE_REVERB},
            {0x004b, "large_plate_reverb", effects::LARGE_PLATE_REVERB},
            {0x004c, "ambient_reverb", effects::AMBIENT_REVERB},
            {0x004d, "arena_reverb", effects::ARENA_REVERB},
            {0x0021, "fender_63_spring_reverb", effects::FENDER_63_SPRING_REVERB},
            {0x000b, "fender_65_spring_reverb", effects::FENDER_65_SPRING_REVERB},
        });


        constexpr auto cabinetMappings = std::to_array<CabinetMapping>({
            {0x00, "off", cabinets::OFF},
            {0x01, "cab57dlx", cabinets::cab57DLX},
            {0x02, "cabbssmn", cabinets::cabBSSMN},
            {0x03, "cab65dlx", cabinets::cab65DLX},
            {0x04, "cab65prn", cabinets::cab65PRN},
            {0x05, "cabchamp", cabinets::cabCHAMP},
            {0x06, "cab4x12m", cabinets::cab4x12M},
            {0x07, "cab2x12c", cabinets::cab2x12C},
            {0x08, "cab4x12g", cabinets::cab4x12G},
            {0x09, "cab65twn", cabinets::cab65TWN},
            {0x0a, "cab4x12v", cabinets::cab4x12V},
            {0x0b, "cabss212", cabinets::cabSS212},
            {0x0c, "cabss112", cabinets::cabSS112},
        });


        const AmpMapping* findAmpByWire(std::uint8_t wire) noexcept
        {
            const auto itr = std::find_if(ampMappings.cbegin(), ampMappings.cend(), [wire](const auto& mapping)
                                          { return mapping.wire == wire; });
            return itr == ampMappings.cend() ? nullptr : &*itr;
        }


        const AmpMapping* findAmpById(std::string_view id) noexcept
        {
            const auto itr = std::find_if(ampMappings.cbegin(), ampMappings.cend(), [id](const auto& mapping)
                                          { return std::string_view{mapping.id} == id; });
            return itr == ampMappings.cend() ? nullptr : &*itr;
        }


        const EffectMapping* findEffectByWire(std::uint16_t wire) noexcept
        {
            const auto itr = std::find_if(effectMappings.cbegin(), effectMappings.cend(), [wire](const auto& mapping)
                                          { return mapping.wire == wire; });
            return itr == effectMappings.cend() ? nullptr : &*itr;
        }


        const EffectMapping* findEffectById(std::string_view id) noexcept
        {
            const auto itr = std::find_if(effectMappings.cbegin(), effectMappings.cend(), [id](const auto& mapping)
                                          { return std::string_view{mapping.id} == id; });
            return itr == effectMappings.cend() ? nullptr : &*itr;
        }


        const CabinetMapping* findCabinetByWire(std::uint8_t wire) noexcept
        {
            const auto itr = std::find_if(cabinetMappings.cbegin(), cabinetMappings.cend(), [wire](const auto& mapping)
                                          { return mapping.wire == wire; });
            return itr == cabinetMappings.cend() ? nullptr : &*itr;
        }


        const CabinetMapping* findCabinetById(std::string_view id) noexcept
        {
            const auto itr = std::find_if(cabinetMappings.cbegin(), cabinetMappings.cend(), [id](const auto& mapping)
                                          { return std::string_view{mapping.id} == id; });
            return itr == cabinetMappings.cend() ? nullptr : &*itr;
        }


        std::string hexValue(std::uint32_t value, int width)
        {
            std::ostringstream out;
            out << "0x" << std::hex << std::setw(width) << std::setfill('0') << value;
            return out.str();
        }


        std::string unsupportedChoice(std::uint32_t wire, int width)
        {
            return "unsupported:" + hexValue(wire, width);
        }


        bool catalogContains(const DeviceProfile& profile, std::string_view catalogKey, std::string_view id)
        {
            const auto* catalog = core::findChoiceCatalog(profile, catalogKey);
            return catalog != nullptr && core::findChoice(*catalog, id) != nullptr;
        }


        core::ControlValue defaultValue(const core::ControlDescriptor& descriptor)
        {
            switch (descriptor.type)
            {
                case core::ValueType::boolean:
                    return core::BooleanValue{false};
                case core::ValueType::integer:
                    return core::IntegerValue{descriptor.range.has_value() ? descriptor.range->minimum : 0};
                case core::ValueType::choice:
                    return core::ChoiceValue{core::ChoiceId{}};
                case core::ValueType::text:
                    return core::TextValue{std::string{}};
            }
            return core::TextValue{std::string{}};
        }


        void setStateControl(DeviceState& state, std::string_view key, core::ControlValue value)
        {
            static_cast<void>(core::setControlValue(state, key, std::move(value)));
        }


        DeviceState makeStateSkeleton(const DeviceProfile& profile)
        {
            DeviceState state;

            for (const auto& section : profile.sections)
            {
                core::SectionState sectionState{section.key, section.label, {}};
                for (const auto& control : profile.controls)
                {
                    if (control.section == section.key)
                    {
                        sectionState.controls.push_back(core::ControlState{control.key, defaultValue(control)});
                    }
                }
                state.sections.push_back(std::move(sectionState));
            }

            return state;
        }


        SignalChain makeInitialChain()
        {
            SignalChain chain;
            chain.setAmp(amp_settings{});

            std::vector<fx_pedal_settings> fxList;
            fxList.reserve(4);
            for (std::uint8_t slot = 0; slot < 4; ++slot)
            {
                fxList.push_back(fx_pedal_settings{FxSlot{slot}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true});
            }
            chain.setEffects(fxList);
            return chain;
        }


        struct DecodeResult
        {
            DeviceState state;
            SignalChain chain;
        };


        Result<DecodeResult> decodeStatePackets(const DeviceProfile& profile, const std::array<com::PacketRawType, 7>& packets)
        {
            DeviceState state = makeStateSkeleton(profile);
            SignalChain chain;

            const auto namePacket = com::fromRawData<com::NamePayload>(packets[0]);
            const auto ampPacket = com::fromRawData<com::AmpPayload>(packets[1]);
            const auto usbGainPacket = com::fromRawData<com::AmpPayload>(packets[6]);
            const auto name = namePacket.getPayload().getName();
            const auto ampPayload = ampPacket.getPayload();

            chain.setName(name);
            setStateControl(state, "preset.name", core::TextValue{name});

            amp_settings amp{};
            amp.gain = ampPayload.getGain();
            amp.volume = ampPayload.getVolume();
            amp.treble = ampPayload.getTreble();
            amp.middle = ampPayload.getMiddle();
            amp.bass = ampPayload.getBass();
            amp.noise_gate = ampPayload.getNoiseGate();
            amp.master_vol = ampPayload.getMasterVolume();
            amp.gain2 = ampPayload.getGain2();
            amp.presence = ampPayload.getPresence();
            amp.threshold = ampPayload.getThreshold();
            amp.depth = ampPayload.getDepth();
            amp.bias = ampPayload.getBias();
            amp.sag = ampPayload.getSag();
            amp.brightness = ampPayload.getBrightness() != 0;
            amp.usb_gain = usbGainPacket.getPayload().getUsbGain();

            if (const auto* mapping = findAmpByWire(ampPayload.getModel()); mapping != nullptr && catalogContains(profile, "amps", mapping->id))
            {
                amp.amp_num = mapping->value;
                setStateControl(state, "amp.model", core::ChoiceValue{mapping->id});
            }
            else
            {
                const auto raw = ampPayload.getModel();
                amp.amp_num = amps::FENDER_57_DELUXE;
                setStateControl(state, "amp.model", core::ChoiceValue{unsupportedChoice(raw, 2)});
                state.diagnostics.push_back(core::Diagnostic{std::string{diagnostics::unknownAmpId}, "Unknown amp id: " + hexValue(raw, 2), core::ControlKey{"amp.model"}});
            }

            if (const auto* mapping = findCabinetByWire(ampPayload.getCabinet()); mapping != nullptr && catalogContains(profile, "cabinets", mapping->id))
            {
                amp.cabinet = mapping->value;
                setStateControl(state, "amp.cabinet", core::ChoiceValue{mapping->id});
            }
            else
            {
                const auto raw = ampPayload.getCabinet();
                amp.cabinet = cabinets::OFF;
                setStateControl(state, "amp.cabinet", core::ChoiceValue{unsupportedChoice(raw, 2)});
                state.diagnostics.push_back(core::Diagnostic{std::string{diagnostics::unknownCabinetId}, "Unknown cabinet id: " + hexValue(raw, 2), core::ControlKey{"amp.cabinet"}});
            }

            setStateControl(state, "amp.gain", core::IntegerValue{amp.gain});
            setStateControl(state, "amp.volume", core::IntegerValue{amp.volume});
            setStateControl(state, "amp.treble", core::IntegerValue{amp.treble});
            setStateControl(state, "amp.middle", core::IntegerValue{amp.middle});
            setStateControl(state, "amp.bass", core::IntegerValue{amp.bass});
            setStateControl(state, "amp.noiseGate", core::IntegerValue{amp.noise_gate});
            setStateControl(state, "amp.masterVolume", core::IntegerValue{amp.master_vol});
            setStateControl(state, "amp.gain2", core::IntegerValue{amp.gain2});
            setStateControl(state, "amp.presence", core::IntegerValue{amp.presence});
            setStateControl(state, "amp.threshold", core::IntegerValue{amp.threshold});
            setStateControl(state, "amp.depth", core::IntegerValue{amp.depth});
            setStateControl(state, "amp.bias", core::IntegerValue{amp.bias});
            setStateControl(state, "amp.sag", core::IntegerValue{amp.sag});
            setStateControl(state, "amp.brightness", core::BooleanValue{amp.brightness});
            setStateControl(state, "amp.usbGain", core::IntegerValue{amp.usb_gain});
            chain.setAmp(amp);

            std::vector<fx_pedal_settings> fxList;
            fxList.reserve(4);
            for (std::size_t index = 0; index < 4; ++index)
            {
                const auto effectPacket = com::fromRawData<com::EffectPayload>(packets[2 + index]);
                const auto payload = effectPacket.getPayload();
                const auto slot = payload.getSlot();
                if (slot > 7)
                {
                    return Result<DecodeResult>::failure(Error{ErrorKind::malformedResponse, "Invalid effect slot id: " + std::to_string(slot)});
                }

                const auto prefix = "effect." + std::to_string(index) + ".";
                const auto modelKey = prefix + "model";
                setStateControl(state, prefix + "slot", core::ChoiceValue{std::to_string(slot)});
                setStateControl(state, prefix + "enabled", core::BooleanValue{true});
                setStateControl(state, prefix + "knob1", core::IntegerValue{payload.getKnob1()});
                setStateControl(state, prefix + "knob2", core::IntegerValue{payload.getKnob2()});
                setStateControl(state, prefix + "knob3", core::IntegerValue{payload.getKnob3()});
                setStateControl(state, prefix + "knob4", core::IntegerValue{payload.getKnob4()});
                setStateControl(state, prefix + "knob5", core::IntegerValue{payload.getKnob5()});
                setStateControl(state, prefix + "knob6", core::IntegerValue{payload.getKnob6()});

                effects effect = effects::EMPTY;
                if (const auto* mapping = findEffectByWire(payload.getModel()); mapping != nullptr && catalogContains(profile, "effects", mapping->id))
                {
                    effect = mapping->value;
                    setStateControl(state, modelKey, core::ChoiceValue{mapping->id});
                }
                else
                {
                    const auto raw = payload.getModel();
                    setStateControl(state, modelKey, core::ChoiceValue{unsupportedChoice(raw, 4)});
                    state.diagnostics.push_back(core::Diagnostic{std::string{diagnostics::unknownEffectId}, "Unknown effect id: " + hexValue(raw, 4), core::ControlKey{modelKey}});
                }

                fxList.push_back(fx_pedal_settings{FxSlot{slot}, effect, payload.getKnob1(), payload.getKnob2(), payload.getKnob3(), payload.getKnob4(), payload.getKnob5(), payload.getKnob6(), true});
            }
            chain.setEffects(fxList);

            return Result<DecodeResult>::success(DecodeResult{std::move(state), std::move(chain)});
        }


        Status cancelledStatus()
        {
            return Status::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
        }


        Status ensureNotCancelled(const core::CancellationToken& cancellation)
        {
            if (cancellation.isCancellationRequested())
            {
                return cancelledStatus();
            }
            return Status::success();
        }


        std::optional<Error> validateInteger(const core::ControlDescriptor& descriptor, const ControlValue& value, int& result)
        {
            const auto* integer = std::get_if<core::IntegerValue>(&value);
            if (integer == nullptr)
            {
                return Error{ErrorKind::unsupportedOperation, "Invalid value type for control: " + descriptor.key};
            }

            if (descriptor.range.has_value() && (integer->value < descriptor.range->minimum || integer->value > descriptor.range->maximum))
            {
                return Error{ErrorKind::protocolRejected, "Value out of range for control: " + descriptor.key};
            }

            result = integer->value;
            return std::nullopt;
        }


        std::optional<Error> validateChoice(const DeviceProfile& profile, const core::ControlDescriptor& descriptor, const ControlValue& value, std::string& result)
        {
            const auto* choice = std::get_if<core::ChoiceValue>(&value);
            if (choice == nullptr)
            {
                return Error{ErrorKind::unsupportedOperation, "Invalid value type for control: " + descriptor.key};
            }

            if (descriptor.choiceCatalog.has_value() && !catalogContains(profile, *descriptor.choiceCatalog, choice->choice))
            {
                return Error{ErrorKind::unsupportedOperation, "Unsupported choice '" + choice->choice + "' for control: " + descriptor.key};
            }

            result = choice->choice;
            return std::nullopt;
        }


        std::optional<std::size_t> effectIndexFromKey(std::string_view key) noexcept
        {
            if (key.size() < 10 || key[7] < '0' || key[7] > '3' || key[8] != '.')
            {
                return std::nullopt;
            }
            return static_cast<std::size_t>(key[7] - '0');
        }


        struct ChangeApplication
        {
            bool ampChanged{false};
            std::array<bool, 4> effectChanged{};
        };


        Result<ChangeApplication> applyToChain(const DeviceProfile& profile, SignalChain& chain, std::span<const ControlChange> changes)
        {
            ChangeApplication application;
            auto amp = chain.amp();
            auto fxList = chain.effects();
            while (fxList.size() < 4)
            {
                fxList.push_back(fx_pedal_settings{FxSlot{static_cast<std::uint8_t>(fxList.size())}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true});
            }

            for (const auto& change : changes)
            {
                const auto* descriptor = core::findControl(profile, change.key);
                if (descriptor == nullptr)
                {
                    return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                }

                if (core::valueType(change.value) != descriptor->type)
                {
                    return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Invalid value type for control: " + change.key});
                }

                const std::string_view key{change.key};
                if (key.starts_with("amp."))
                {
                    const std::string_view field = key.substr(4);
                    if (field == "model")
                    {
                        std::string choice;
                        if (const auto error = validateChoice(profile, *descriptor, change.value, choice))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        const auto* mapping = findAmpById(choice);
                        if (mapping == nullptr)
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unsupported amp choice: " + choice});
                        }
                        amp.amp_num = mapping->value;
                        application.ampChanged = true;
                    }
                    else if (field == "cabinet")
                    {
                        std::string choice;
                        if (const auto error = validateChoice(profile, *descriptor, change.value, choice))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        const auto* mapping = findCabinetById(choice);
                        if (mapping == nullptr)
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unsupported cabinet choice: " + choice});
                        }
                        amp.cabinet = mapping->value;
                        application.ampChanged = true;
                    }
                    else if (field == "brightness")
                    {
                        const auto* boolean = std::get_if<core::BooleanValue>(&change.value);
                        if (boolean == nullptr)
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Invalid value type for control: " + change.key});
                        }
                        amp.brightness = boolean->value;
                        application.ampChanged = true;
                    }
                    else
                    {
                        int value = 0;
                        if (const auto error = validateInteger(*descriptor, change.value, value))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        if (field == "gain")
                        {
                            amp.gain = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "volume")
                        {
                            amp.volume = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "treble")
                        {
                            amp.treble = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "middle")
                        {
                            amp.middle = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "bass")
                        {
                            amp.bass = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "noiseGate")
                        {
                            amp.noise_gate = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "masterVolume")
                        {
                            amp.master_vol = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "gain2")
                        {
                            amp.gain2 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "presence")
                        {
                            amp.presence = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "threshold")
                        {
                            amp.threshold = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "depth")
                        {
                            amp.depth = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "bias")
                        {
                            amp.bias = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "sag")
                        {
                            amp.sag = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "usbGain")
                        {
                            amp.usb_gain = static_cast<std::uint8_t>(value);
                        }
                        else
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                        }
                        application.ampChanged = true;
                    }
                }
                else if (key.starts_with("effect."))
                {
                    const auto index = effectIndexFromKey(key);
                    if (!index.has_value())
                    {
                        return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                    }
                    const std::string_view field = key.substr(9);
                    auto& effect = fxList[*index];

                    if (field == "slot")
                    {
                        std::string choice;
                        if (const auto error = validateChoice(profile, *descriptor, change.value, choice))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        if (choice.size() != 1 || choice[0] < '0' || choice[0] > '7')
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::protocolRejected, "Invalid effect slot: " + choice});
                        }
                        effect.slot = FxSlot{static_cast<std::uint8_t>(choice[0] - '0')};
                    }
                    else if (field == "enabled")
                    {
                        const auto* boolean = std::get_if<core::BooleanValue>(&change.value);
                        if (boolean == nullptr)
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Invalid value type for control: " + change.key});
                        }
                        effect.enabled = boolean->value;
                    }
                    else if (field == "model")
                    {
                        std::string choice;
                        if (const auto error = validateChoice(profile, *descriptor, change.value, choice))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        const auto* mapping = findEffectById(choice);
                        if (mapping == nullptr)
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unsupported effect choice: " + choice});
                        }
                        effect.effect_num = mapping->value;
                    }
                    else if (field.starts_with("knob"))
                    {
                        int value = 0;
                        if (const auto error = validateInteger(*descriptor, change.value, value))
                        {
                            return Result<ChangeApplication>::failure(*error);
                        }
                        if (field == "knob1")
                        {
                            effect.knob1 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "knob2")
                        {
                            effect.knob2 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "knob3")
                        {
                            effect.knob3 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "knob4")
                        {
                            effect.knob4 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "knob5")
                        {
                            effect.knob5 = static_cast<std::uint8_t>(value);
                        }
                        else if (field == "knob6")
                        {
                            effect.knob6 = static_cast<std::uint8_t>(value);
                        }
                        else
                        {
                            return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                        }
                    }
                    else
                    {
                        return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                    }

                    application.effectChanged[*index] = true;
                }
                else
                {
                    return Result<ChangeApplication>::failure(Error{ErrorKind::unsupportedOperation, "Unknown control: " + change.key});
                }
            }

            chain.setAmp(amp);
            chain.setEffects(fxList);
            return Result<ChangeApplication>::success(application);
        }


        class MustangProtocolSession final : public core::ProtocolSession
        {
        public:
            MustangProtocolSession(DeviceProfile profile, core::TransportConnection& transport)
                : profile_(std::move(profile)), transport_(transport), chain_(makeInitialChain())
            {
            }


            Result<DeviceState> readState(const core::CancellationToken& cancellation, const core::ProgressCallback& progress) override
            {
                if (const auto status = ensureNotCancelled(cancellation); !status)
                {
                    return Result<DeviceState>::failure(status.error());
                }

                if (!transport_.isOpen())
                {
                    return Result<DeviceState>::failure(Error{ErrorKind::disconnected, "Transport is not open"});
                }

                notify(progress, core::ProgressPhase::loadingState, "initialize");
                const auto initStatus = initializeAmp(cancellation);
                if (!initStatus)
                {
                    return Result<DeviceState>::failure(initStatus.error());
                }

                notify(progress, core::ProgressPhase::loadingState, "read state");
                const auto loadCommand = com::serializeLoadCommand();
                const auto loadBytes = loadCommand.getBytes();
                if (const auto status = writePacket(loadBytes, cancellation); !status)
                {
                    return Result<DeviceState>::failure(status.error());
                }

                std::vector<core::ByteBuffer> received;
                std::optional<Error> readTimeout;
                for (;;)
                {
                    if (const auto status = ensureNotCancelled(cancellation); !status)
                    {
                        return Result<DeviceState>::failure(status.error());
                    }

                    const auto packet = readBytes(com::packetRawTypeSize, cancellation);
                    if (!packet)
                    {
                        if (packet.error().kind == ErrorKind::timeout)
                        {
                            readTimeout = packet.error();
                            break;
                        }
                        return Result<DeviceState>::failure(packet.error());
                    }
                    if (packet.value().empty())
                    {
                        break;
                    }
                    if (packet.value().size() != com::packetRawTypeSize)
                    {
                        return Result<DeviceState>::failure(Error{ErrorKind::malformedResponse, "Short packet response: " + std::to_string(packet.value().size()) + " bytes"});
                    }
                    received.push_back(packet.value());
                }

                if (const auto status = ensureNotCancelled(cancellation); !status)
                {
                    return Result<DeviceState>::failure(status.error());
                }

                const std::size_t presetPackets = profile_.presetLimit.has_value() ? (*profile_.presetLimit * 2) : (received.size() > 143 ? 200 : 48);
                const std::size_t expectedPackets = presetPackets + 7;
                if (received.size() < expectedPackets)
                {
                    if (readTimeout.has_value())
                    {
                        return Result<DeviceState>::failure(*readTimeout);
                    }
                    return Result<DeviceState>::failure(Error{ErrorKind::malformedResponse, "Incomplete load response: expected " + std::to_string(expectedPackets) + " packets, received " + std::to_string(received.size())});
                }

                std::array<com::PacketRawType, 7> statePackets{};
                for (std::size_t index = 0; index < statePackets.size(); ++index)
                {
                    std::copy(received[presetPackets + index].cbegin(), received[presetPackets + index].cend(), statePackets[index].begin());
                }

                auto decoded = decodeStatePackets(profile_, statePackets);
                if (!decoded)
                {
                    return Result<DeviceState>::failure(decoded.error());
                }

                chain_ = std::move(decoded.value().chain);
                notify(progress, core::ProgressPhase::loadingState, "state loaded");
                return Result<DeviceState>::success(std::move(decoded.value().state));
            }


            Status applyChanges(std::span<const ControlChange> changes, const core::CancellationToken& cancellation, const core::ProgressCallback& progress) override
            {
                if (const auto status = ensureNotCancelled(cancellation); !status)
                {
                    return status;
                }

                if (!transport_.isOpen())
                {
                    return Status::failure(Error{ErrorKind::disconnected, "Transport is not open"});
                }

                auto working = chain_;
                auto application = applyToChain(profile_, working, changes);
                if (!application)
                {
                    return Status::failure(application.error());
                }

                const auto& applied = application.value();
                const bool anyEffectChanged = std::any_of(applied.effectChanged.cbegin(), applied.effectChanged.cend(), [](const auto changed)
                                                          { return changed; });
                if (!applied.ampChanged && !anyEffectChanged)
                {
                    notify(progress, core::ProgressPhase::applying, "no changes");
                    return Status::success();
                }

                notify(progress, core::ProgressPhase::applying, "apply");
                if (applied.ampChanged)
                {
                    notify(progress, core::ProgressPhase::applying, "amp");
                    const auto amp = working.amp();
                    if (const auto status = sendCommand(com::serializeAmpSettings(amp).getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                    if (const auto status = sendCommand(com::serializeApplyCommand().getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                    if (const auto status = sendCommand(com::serializeAmpSettingsUsbGain(amp).getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                    if (const auto status = sendCommand(com::serializeApplyCommand().getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                }

                const auto workingEffects = working.effects();
                for (std::size_t index = 0; index < applied.effectChanged.size(); ++index)
                {
                    if (!applied.effectChanged[index])
                    {
                        continue;
                    }

                    const auto& effect = workingEffects[index];
                    notify(progress, core::ProgressPhase::applying, "effect." + std::to_string(index));
                    if (const auto status = sendCommand(com::serializeClearEffectSettings(effect).getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                    if (const auto status = sendCommand(com::serializeApplyCommand().getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                    if (effect.enabled && effect.effect_num != effects::EMPTY)
                    {
                        if (const auto status = sendCommand(com::serializeEffectSettings(effect).getBytes(), cancellation); !status)
                        {
                            return status;
                        }
                        if (const auto status = sendCommand(com::serializeApplyCommand().getBytes(), cancellation); !status)
                        {
                            return status;
                        }
                    }
                }

                chain_ = std::move(working);
                return Status::success();
            }


            Status close() override
            {
                return transport_.close();
            }


        private:
            static void notify(const core::ProgressCallback& progress, core::ProgressPhase phase, std::string step)
            {
                if (progress)
                {
                    progress(core::ProgressUpdate{phase, std::move(step)});
                }
            }


            Status writePacket(std::span<const core::Byte> bytes, const core::CancellationToken& cancellation)
            {
                if (const auto status = ensureNotCancelled(cancellation); !status)
                {
                    return status;
                }

                const auto result = transport_.write(bytes, cancellation);
                if (!result)
                {
                    return Status::failure(result.error());
                }
                if (result.value() != bytes.size())
                {
                    return Status::failure(Error{ErrorKind::transport, "Short write: " + std::to_string(result.value()) + " of " + std::to_string(bytes.size()) + " bytes"});
                }
                return Status::success();
            }


            Result<core::ByteBuffer> readBytes(std::size_t maxSize, const core::CancellationToken& cancellation)
            {
                if (const auto status = ensureNotCancelled(cancellation); !status)
                {
                    return Result<core::ByteBuffer>::failure(status.error());
                }

                auto result = transport_.read(maxSize, cancellation);
                if (!result)
                {
                    return result;
                }
                if (result.value().size() > maxSize)
                {
                    return Result<core::ByteBuffer>::failure(Error{ErrorKind::malformedResponse, "Transport returned more bytes than requested"});
                }
                return result;
            }


            Status sendCommand(const com::PacketRawType& packet, const core::CancellationToken& cancellation)
            {
                if (const auto status = writePacket(packet, cancellation); !status)
                {
                    return status;
                }

                const auto response = readBytes(com::packetRawTypeSize, cancellation);
                if (!response)
                {
                    return Status::failure(response.error());
                }
                if (response.value().empty())
                {
                    return Status::failure(Error{ErrorKind::timeout, "Missing command response"});
                }
                if (response.value().size() != com::packetRawTypeSize)
                {
                    return Status::failure(Error{ErrorKind::malformedResponse, "Short command response: " + std::to_string(response.value().size()) + " bytes"});
                }
                return Status::success();
            }


            Status initializeAmp(const core::CancellationToken& cancellation)
            {
                const auto packets = com::serializeInitCommand();
                for (const auto& packet : packets)
                {
                    if (const auto status = sendCommand(packet.getBytes(), cancellation); !status)
                    {
                        return status;
                    }
                }
                return Status::success();
            }


            DeviceProfile profile_;
            core::TransportConnection& transport_;
            SignalChain chain_;
        };
    }


    std::optional<core::DeviceProfile> MustangProtocolFamily::matchProfile(const core::DeviceInfo& device) const
    {
        return plug::mustang::matchProfile(device);
    }


    Result<std::unique_ptr<core::ProtocolSession>> MustangProtocolFamily::openSession(const core::DeviceInfo& device, const core::DeviceProfile& profile, core::TransportConnection& transport, const core::CancellationToken& cancellation, const core::ProgressCallback&)
    {
        if (const auto status = ensureNotCancelled(cancellation); !status)
        {
            return Result<std::unique_ptr<core::ProtocolSession>>::failure(status.error());
        }

        if (plug::mustang::findProfile(device) == nullptr || profile.id.family != "mustang" || !core::matches(profile, device.vendorId, device.productId))
        {
            return Result<std::unique_ptr<core::ProtocolSession>>::failure(Error{ErrorKind::unsupportedDevice, "Unsupported or mismatched device: " + device.displayName});
        }

        return Result<std::unique_ptr<core::ProtocolSession>>::success(std::make_unique<MustangProtocolSession>(profile, transport));
    }
}

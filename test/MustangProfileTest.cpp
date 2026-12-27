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
#include "mustang/Profiles.h"
#include <gmock/gmock.h>
#include <array>
#include <cstdint>


namespace plug::test
{
    using namespace plug::core;
    using namespace plug::mustang;
    using namespace testing;


    TEST(MustangProfileTest, matchesEverySupportedPidAndRejectsUnknownDevices)
    {
        constexpr std::array<std::uint16_t, 7> supportedPids{
            0x0004, 0x0005, 0x000a, 0x0010, 0x0012, 0x0014, 0x0016};

        for (const auto pid : supportedPids)
        {
            const auto* definition = findProfile(0x1ed8, pid);
            ASSERT_THAT(definition, NotNull()) << "Missing profile for PID " << pid;
            EXPECT_THAT(definition->descriptor.id.family, StrEq("mustang"));

            const auto matched = matchProfile(DeviceInfo{"device", "Mustang", 0x1ed8, pid});
            ASSERT_TRUE(matched.has_value());
            EXPECT_THAT(matched->id, Eq(definition->descriptor.id));
        }

        EXPECT_THAT(findProfile(0x1ed8, 0x0037), IsNull());
        EXPECT_THAT(findProfile(0x1234, 0x0005), IsNull());
        EXPECT_FALSE(matchProfile(DeviceInfo{"device", "Unknown", 0x1ed8, 0x0037}).has_value());
    }


    TEST(MustangProfileTest, listsEverySupportedModelInExplicitProfiles)
    {
        std::vector<std::string> modelIds;

        for (const auto& definition : profiles())
        {
            for (const auto& model : definition.models)
            {
                modelIds.push_back(model.id);
            }
        }

        EXPECT_THAT(modelIds,
                    UnorderedElementsAre("mustang.i.v1",
                                         "mustang.ii.v1",
                                         "mustang.iii.v1",
                                         "mustang.iv.v1",
                                         "mustang.v.v1",
                                         "mustang.bronco.v1",
                                         "mustang.mini.v1",
                                         "mustang.floor.v1",
                                         "mustang.i.v2",
                                         "mustang.ii.v2",
                                         "mustang.iii.v2",
                                         "mustang.iv.v2",
                                         "mustang.v.v2"));
    }


    TEST(MustangProfileTest, v1ProfilesExcludeV2OnlyChoices)
    {
        for (const auto& definition : profiles())
        {
            const auto v2 = definition.descriptor.id.model.find(".v2") != std::string::npos;

            const auto* amps = findChoiceCatalog(definition.descriptor, "amps");
            const auto* effects = findChoiceCatalog(definition.descriptor, "effects");
            ASSERT_THAT(amps, NotNull());
            ASSERT_THAT(effects, NotNull());

            EXPECT_THAT(findChoice(*amps, "studio_preamp") != nullptr, Eq(v2));
            EXPECT_THAT(findChoice(*effects, "ranger_boost") != nullptr, Eq(v2));
            EXPECT_THAT(findChoice(*amps, "fender_57_deluxe"), NotNull());
            EXPECT_THAT(findChoice(*effects, "overdrive"), NotNull());
        }
    }


    TEST(MustangProfileTest, recordsPresetLimitsFromTheReference)
    {
        EXPECT_THAT(findProfile(0x1ed8, 0x0004)->descriptor.presetLimit, Optional(Eq(std::size_t{24})));
        EXPECT_THAT(findProfile(0x1ed8, 0x0005)->descriptor.presetLimit, Optional(Eq(std::size_t{100})));
        EXPECT_FALSE(findProfile(0x1ed8, 0x000a)->descriptor.presetLimit.has_value());
        EXPECT_FALSE(findProfile(0x1ed8, 0x0010)->descriptor.presetLimit.has_value());
        EXPECT_FALSE(findProfile(0x1ed8, 0x0012)->descriptor.presetLimit.has_value());
        EXPECT_THAT(findProfile(0x1ed8, 0x0014)->descriptor.presetLimit, Optional(Eq(std::size_t{24})));
        EXPECT_THAT(findProfile(0x1ed8, 0x0016)->descriptor.presetLimit, Optional(Eq(std::size_t{100})));
    }


    TEST(MustangProfileTest, v2AddsOnlyTheV2ChoiceSets)
    {
        const auto* v1 = findProfile(0x1ed8, 0x0004);
        const auto* v2 = findProfile(0x1ed8, 0x0014);
        ASSERT_THAT(v1, NotNull());
        ASSERT_THAT(v2, NotNull());

        const auto* v1Amps = findChoiceCatalog(v1->descriptor, "amps");
        const auto* v2Amps = findChoiceCatalog(v2->descriptor, "amps");
        ASSERT_THAT(v1Amps, NotNull());
        ASSERT_THAT(v2Amps, NotNull());
        EXPECT_THAT(findChoice(*v1Amps, "studio_preamp"), IsNull());
        EXPECT_THAT(findChoice(*v2Amps, "studio_preamp"), NotNull());
        EXPECT_THAT(findChoice(*v1Amps, "fender_57_deluxe"), NotNull());
        EXPECT_THAT(findChoice(*v2Amps, "fender_57_deluxe"), NotNull());

        const auto* v1Effects = findChoiceCatalog(v1->descriptor, "effects");
        const auto* v2Effects = findChoiceCatalog(v2->descriptor, "effects");
        ASSERT_THAT(v1Effects, NotNull());
        ASSERT_THAT(v2Effects, NotNull());
        EXPECT_THAT(findChoice(*v1Effects, "ranger_boost"), IsNull());
        EXPECT_THAT(findChoice(*v2Effects, "ranger_boost"), NotNull());
        EXPECT_THAT(findChoice(*v1Effects, "overdrive"), NotNull());
        EXPECT_THAT(findChoice(*v2Effects, "overdrive"), NotNull());

        const auto* v1Cabinets = findChoiceCatalog(v1->descriptor, "cabinets");
        const auto* v2Cabinets = findChoiceCatalog(v2->descriptor, "cabinets");
        ASSERT_THAT(v1Cabinets, NotNull());
        ASSERT_THAT(v2Cabinets, NotNull());
        EXPECT_THAT(v1Cabinets->choices.size(), Eq(v2Cabinets->choices.size()));
    }


    TEST(MustangProfileTest, exposesAmpAndFourEffectEntriesWithResolvableCatalogs)
    {
        const auto* definition = findProfile(0x1ed8, 0x0005);
        ASSERT_THAT(definition, NotNull());
        const auto& profile = definition->descriptor;

        EXPECT_THAT(profile.sections.size(), Eq(6));
        EXPECT_THAT(profile.slotDescriptors.size(), Eq(8));
        EXPECT_THAT(profile.slotDescriptors[4].label, StrEq("Effect 5 (FX loop)"));

        const auto* presetName = findControl(profile, "preset.name");
        ASSERT_THAT(presetName, NotNull());
        EXPECT_THAT(presetName->type, Eq(ValueType::text));

        const auto* ampModel = findControl(profile, "amp.model");
        ASSERT_THAT(ampModel, NotNull());
        EXPECT_THAT(ampModel->type, Eq(ValueType::choice));
        EXPECT_THAT(ampModel->choiceCatalog, Optional(Eq(ChoiceCatalogKey{"amps"})));

        const auto* noiseGate = findControl(profile, "amp.noiseGate");
        ASSERT_THAT(noiseGate, NotNull());
        ASSERT_TRUE(noiseGate->range.has_value());
        EXPECT_THAT(noiseGate->range->maximum, Eq(5));

        const auto* effectModel = findControl(profile, "effect.3.model");
        ASSERT_THAT(effectModel, NotNull());
        EXPECT_THAT(effectModel->choiceCatalog, Optional(Eq(ChoiceCatalogKey{"effects"})));
        EXPECT_THAT(findControl(profile, "effect.3.knob6"), NotNull());
        EXPECT_THAT(findControl(profile, "effect.0.enabled")->type, Eq(ValueType::boolean));

        const auto* slots = findChoiceCatalog(profile, "effectSlots");
        ASSERT_THAT(slots, NotNull());
        EXPECT_THAT(slots->choices.size(), Eq(8));
        EXPECT_THAT(findChoice(*slots, "7"), NotNull());

        for (const auto& control : profile.controls)
        {
            if (control.choiceCatalog.has_value())
            {
                EXPECT_THAT(findChoiceCatalog(profile, *control.choiceCatalog), NotNull()) << control.key;
            }
        }

        EXPECT_TRUE(supports(profile, UseCase::connect));
        EXPECT_TRUE(supports(profile, UseCase::readState));
        EXPECT_TRUE(supports(profile, UseCase::applyChanges));
        EXPECT_FALSE(supports(profile, UseCase::readPresets));
        EXPECT_FALSE(supports(profile, UseCase::firmwareUpdate));

        ASSERT_TRUE(profile.interfaceConfig.has_value());
        EXPECT_THAT(profile.interfaceConfig->interfaceNumber, Eq(0));
        EXPECT_THAT(profile.interfaceConfig->endpointIn, Eq(0x81));
        EXPECT_THAT(profile.interfaceConfig->endpointOut, Eq(0x01));
        EXPECT_THAT(profile.interfaceConfig->transferTimeout.count(), Eq(500));
    }


    TEST(MustangProfileTest, exposesProfileDrivenChoiceSettings)
    {
        const auto* definition = findProfile(0x1ed8, 0x0004);
        ASSERT_THAT(definition, NotNull());
        const auto& profile = definition->descriptor;

        const auto* amps = findChoiceCatalog(profile, "amps");
        const auto* effects = findChoiceCatalog(profile, "effects");
        ASSERT_THAT(amps, NotNull());
        ASSERT_THAT(effects, NotNull());

        const auto* superSonic = findChoice(*amps, "fender_super_sonic");
        ASSERT_THAT(superSonic, NotNull());
        const auto* cabinet = findChoiceSetting(*superSonic, "amp.cabinet");
        const auto* noiseGate = findChoiceSetting(*superSonic, "amp.noiseGate");
        ASSERT_THAT(cabinet, NotNull());
        ASSERT_THAT(noiseGate, NotNull());
        ASSERT_TRUE(cabinet->defaultValue.has_value());
        ASSERT_TRUE(noiseGate->defaultValue.has_value());
        EXPECT_THAT(std::get<ChoiceValue>(*cabinet->defaultValue).choice, StrEq("cabss112"));
        EXPECT_THAT(std::get<IntegerValue>(*noiseGate->defaultValue).value, Eq(2));

        const auto* overdrive = findChoice(*effects, "overdrive");
        ASSERT_THAT(overdrive, NotNull());
        EXPECT_THAT(overdrive->group, StrEq("gain"));
        EXPECT_THAT(overdrive->settings.size(), Eq(6));
        const auto* level = findChoiceSetting(*overdrive, "knob1");
        ASSERT_THAT(level, NotNull());
        EXPECT_TRUE(level->enabled);
        EXPECT_THAT(level->label, StrEq("&Level"));
        EXPECT_TRUE(level->range.has_value());
        EXPECT_THAT(level->range->maximum, Eq(255));
        ASSERT_TRUE(level->defaultValue.has_value());
        EXPECT_THAT(std::get<IntegerValue>(*level->defaultValue).value, Eq(0x80));
        const auto* disabled = findChoiceSetting(*overdrive, "knob6");
        ASSERT_THAT(disabled, NotNull());
        EXPECT_FALSE(disabled->enabled);

        const auto* simpleComp = findChoice(*effects, "simple_comp");
        ASSERT_THAT(simpleComp, NotNull());
        const auto* type = findChoiceSetting(*simpleComp, "knob1");
        ASSERT_THAT(type, NotNull());
        EXPECT_TRUE(type->range.has_value());
        EXPECT_THAT(type->range->maximum, Eq(3));

        const auto* ampNoiseGate = findControl(profile, "amp.noiseGate");
        ASSERT_THAT(ampNoiseGate, NotNull());
        EXPECT_THAT(ampNoiseGate->valueLabels, ElementsAre("Off", "Low", "Mid", "High", "Super", "Custom"));

        const auto* v2 = findProfile(0x1ed8, 0x0016);
        ASSERT_THAT(v2, NotNull());
        const auto* v2Effects = findChoiceCatalog(v2->descriptor, "effects");
        ASSERT_THAT(v2Effects, NotNull());
        for (const auto& choice : v2Effects->choices)
        {
            EXPECT_THAT(choice.settings.size(), Eq(6)) << choice.id;
            if (choice.id != "empty")
            {
                EXPECT_FALSE(choice.group.empty()) << choice.id;
            }
        }
    }
}

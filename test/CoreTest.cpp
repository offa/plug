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
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include <gmock/gmock.h>
#include <type_traits>


namespace plug::test
{
    using namespace plug::core;
    using namespace testing;


    TEST(CoreResultTest, successCarriesAValue)
    {
        const auto result = Result<int>::success(42);

        EXPECT_TRUE(result.isSuccess());
        EXPECT_TRUE(static_cast<bool>(result));
        EXPECT_THAT(result.value(), Eq(42));
    }


    TEST(CoreResultTest, failureCarriesAnError)
    {
        const auto result = Result<int>::failure(Error{ErrorKind::timeout, "no response"});

        EXPECT_FALSE(result.isSuccess());
        EXPECT_FALSE(static_cast<bool>(result));
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(result.error().message, StrEq("no response"));
    }


    TEST(CoreResultTest, statusDistinguishesSuccessAndFailure)
    {
        const auto success = Status::success();
        const auto failure = Status::failure(Error{ErrorKind::disconnected, "device removed"});

        EXPECT_TRUE(success.isSuccess());
        EXPECT_FALSE(failure.isSuccess());
        EXPECT_THAT(failure.error().kind, Eq(ErrorKind::disconnected));
    }


    TEST(CoreCancellationTest, copiesShareCancellationState)
    {
        const CancellationToken source;
        const auto copy = source;

        EXPECT_FALSE(source.isCancellationRequested());
        copy.requestCancellation();
        EXPECT_TRUE(source.isCancellationRequested());
        EXPECT_TRUE(copy.isCancellationRequested());
    }


    TEST(CoreCancellationTest, independentTokensDoNotShareCancellation)
    {
        const CancellationToken first;
        const CancellationToken second;

        first.requestCancellation();

        EXPECT_TRUE(first.isCancellationRequested());
        EXPECT_FALSE(second.isCancellationRequested());
    }


    TEST(CoreControlTest, valueTypeMatchesTheStoredVariant)
    {
        EXPECT_THAT(valueType(ControlValue{BooleanValue{true}}), Eq(ValueType::boolean));
        EXPECT_THAT(valueType(ControlValue{IntegerValue{3}}), Eq(ValueType::integer));
        EXPECT_THAT(valueType(ControlValue{ChoiceValue{"clean"}}), Eq(ValueType::choice));
        EXPECT_THAT(valueType(ControlValue{TextValue{"preset"}}), Eq(ValueType::text));
    }


    TEST(CoreDeviceStateTest, findsAndUpdatesControlsAcrossSections)
    {
        DeviceState state;
        state.sections.push_back(SectionState{"amp", "Amplifier", {ControlState{"amp.gain", IntegerValue{4}}}});
        state.sections.push_back(SectionState{"effect.0", "Effect 1", {ControlState{"effect.0.enabled", BooleanValue{true}}}});

        const auto* gain = findControl(state, "amp.gain");
        ASSERT_THAT(gain, NotNull());
        ASSERT_TRUE(std::holds_alternative<IntegerValue>(gain->value));
        EXPECT_THAT(std::get<IntegerValue>(gain->value).value, Eq(4));

        EXPECT_TRUE(setControlValue(state, "amp.gain", IntegerValue{7}));
        EXPECT_THAT(std::get<IntegerValue>(findControl(state, "amp.gain")->value).value, Eq(7));
        EXPECT_FALSE(setControlValue(state, "amp.missing", IntegerValue{1}));
    }


    TEST(CoreProfileTest, resolvesControlsCatalogsChoicesAndCapabilities)
    {
        DeviceProfile profile;
        profile.id = ProfileId{"mustang", "v1"};
        profile.displayName = "Mustang V1";
        profile.matches.push_back(DeviceMatch{0x1ed8, 0x0005});
        profile.presetLimit = 100;
        profile.sections.push_back(SectionDescriptor{"amp", "Amplifier"});
        profile.controls.push_back(ControlDescriptor{"amp.model", "amp", "Amp model", ValueType::choice, std::nullopt, ChoiceCatalogKey{"amps"}});
        profile.choiceCatalogs.push_back(ChoiceCatalog{"amps", "Amplifiers", {Choice{"clean", "Clean Amp"}}});
        profile.slotDescriptors.push_back(SlotDescriptor{"0", "Effect 1"});
        profile.useCases = {UseCase::connect, UseCase::readState};

        const auto* control = findControl(profile, "amp.model");
        ASSERT_THAT(control, NotNull());
        EXPECT_THAT(control->choiceCatalog, Optional(Eq(ChoiceCatalogKey{"amps"})));

        const auto* catalog = findChoiceCatalog(profile, "amps");
        ASSERT_THAT(catalog, NotNull());
        const auto* choice = findChoice(*catalog, "clean");
        ASSERT_THAT(choice, NotNull());
        EXPECT_THAT(choice->label, StrEq("Clean Amp"));

        EXPECT_TRUE(supports(profile, UseCase::readState));
        EXPECT_FALSE(supports(profile, UseCase::firmwareUpdate));
        EXPECT_TRUE(matches(profile, 0x1ed8, 0x0005));
        EXPECT_FALSE(matches(profile, 0x1ed8, 0x0016));
    }


    static_assert(std::is_abstract_v<Transport>);
    static_assert(std::is_abstract_v<TransportConnection>);
    static_assert(std::is_abstract_v<ProtocolFamily>);
    static_assert(std::is_abstract_v<ProtocolSession>);
}

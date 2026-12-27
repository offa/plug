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

#include "app/ApplicationSession.h"
#include "composition/ApplicationRuntime.h"
#include "core/Progress.h"
#include <gmock/gmock.h>
#include <vector>

namespace plug::test
{
    using namespace plug::app;
    using namespace plug::composition;
    using namespace testing;

    TEST(CompositionRootTest, constructsWiredDisconnectedSession)
    {
        ApplicationRuntime runtime;
        const auto snapshot = runtime.session().snapshot();
        EXPECT_THAT(snapshot.state, Eq(ConnectionState::disconnected));
        EXPECT_THAT(snapshot.session, Eq(0u));
        EXPECT_FALSE(snapshot.device.has_value());
        EXPECT_FALSE(snapshot.profile.has_value());
        EXPECT_FALSE(snapshot.deviceState.has_value());
    }


    TEST(CompositionRootTest, acceptsApplicationListener)
    {
        std::vector<SessionSnapshot> snapshots;
        ApplicationRuntime runtime{ApplicationListener{
            [&snapshots](const SessionSnapshot& snapshot)
            { snapshots.push_back(snapshot); },
            {},
            {}}};
        EXPECT_TRUE(snapshots.empty());
        EXPECT_THAT(runtime.session().snapshot().state, Eq(ConnectionState::disconnected));
    }
}

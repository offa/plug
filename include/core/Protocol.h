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
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Transport.h"
#include <memory>
#include <optional>
#include <span>

namespace plug::core
{
    class ProtocolSession
    {
    public:
        virtual ~ProtocolSession() = default;

        virtual Result<DeviceState> readState(const CancellationToken& cancellation, const ProgressCallback& progress) = 0;
        virtual Status applyChanges(std::span<const ControlChange> changes, const CancellationToken& cancellation, const ProgressCallback& progress) = 0;
        virtual Status close() = 0;
    };


    class ProtocolFamily
    {
    public:
        virtual ~ProtocolFamily() = default;

        [[nodiscard]] virtual std::optional<DeviceProfile> matchProfile(const DeviceInfo& device) const = 0;
        virtual Result<std::unique_ptr<ProtocolSession>> openSession(const DeviceInfo& device, const DeviceProfile& profile, TransportConnection& transport, const CancellationToken& cancellation, const ProgressCallback& progress) = 0;
    };
}
